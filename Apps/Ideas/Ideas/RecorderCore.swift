import Foundation

struct RecorderAddress: Sendable {
    let url: URL

    init(_ input: String) throws {
        let address = input.trimmingCharacters(in: .whitespacesAndNewlines)
        let candidate = address.contains("://") ? address : "http://\(address)"
        guard let parts = URLComponents(string: candidate), parts.scheme == "http",
              let host = parts.host?.lowercased(), Self.isLocal(host),
              parts.percentEncodedHost?.lowercased() == host,
              parts.user == nil, parts.password == nil, parts.query == nil, parts.fragment == nil,
              parts.path.isEmpty || parts.path == "/",
              parts.port.map({ 1...65535 ~= $0 }) ?? true,
              let url = parts.url else { throw RecorderError.invalidAddress }
        self.url = url
    }

    private static func isLocal(_ host: String) -> Bool {
        if host.hasSuffix(".local") {
            return host.split(separator: ".", omittingEmptySubsequences: false).allSatisfy {
                $0.range(of: "^[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?$", options: .regularExpression) != nil
            }
        }
        let parts = host.split(separator: ".", omittingEmptySubsequences: false)
        let bytes = parts.compactMap { UInt8($0) }
        guard parts.count == 4, bytes.count == 4,
              bytes.map(String.init).joined(separator: ".") == host else { return false }
        return bytes[0] == 10 || bytes[0] == 127
            || (bytes[0] == 192 && bytes[1] == 168)
            || (bytes[0] == 172 && 16...31 ~= bytes[1])
            || (bytes[0] == 169 && bytes[1] == 254)
    }

    func endpoint(_ path: String, query: [URLQueryItem]) -> URL {
        url.appending(path: path).appending(queryItems: query)
    }
}

enum RecorderError: LocalizedError {
    case invalidAddress, unexpectedResponse, invalidIndex, invalidTranscript, invalidAudio
    case httpStatus(Int)
    /// The Recorder's own explanation, e.g. "No room for another network".
    case message(String)
    /// Addresses move between devices: this one belongs to another Recorder now.
    case otherRecorder(String)

    var errorDescription: String? {
        switch self {
        case .message(let text): text
        case .otherRecorder(let name): "Another Recorder, “\(name)”, answered at this address."
        case .invalidAddress: "Enter the local IP address shown on the Recorder’s Connect screen."
        case .unexpectedResponse: "The address didn’t return a Recorder response."
        case .invalidIndex: "The Recorder’s note list changed during sync. Try syncing again."
        case .invalidTranscript: "The Recorder returned a transcript that couldn’t be read."
        case .invalidAudio: "The Recorder returned an invalid WAV file."
        case .httpStatus(let code): "The Recorder returned HTTP \(code)."
        }
    }
}

struct RemoteNote: Codable, Equatable, Sendable {
    let num: Int
    let hasText: Bool
    let createdUtc: String
    /// Transcription model(s), "gpt-transcribe+gpt-4o-transcribe-diarize"; nil before the Recorder recorded it.
    var model: String? = nil
    /// Detected languages, "de,en".
    var languages: String? = nil
    var makesInsights: Bool? = nil
    var insights: RecorderInsights? = nil
    /// The Recorder's Markdown version of the transcript, when it made one.
    var markdown: RemoteMarkdown? = nil
    /// Transcribed, and nothing was said: it will never get a transcript.
    var noSpeech: Bool? = nil
}

/// How the Recorder made a note's Markdown; `skipped` when it kept the plain text.
struct RemoteMarkdown: Codable, Equatable, Sendable {
    var model: String? = nil
    var estimatedCostUSD: Double? = nil
    var skipped: String? = nil
    /// It is a translation: the note was spoken in neither German nor English.
    var translated: Bool? = nil
}

struct RecorderInsights: Codable, Equatable, Sendable {
    let title: String
    let takeaways: [String]
    let topic: String
    let mindMapCenter: String
    let mindMapBranches: [String]
    var visualMark: NoteVisualMark? = nil
    let madeBy: String
    let estimatedCostUSD: Double?
    /// The note's category and payload, sorted by the Recorder; nil from older firmware.
    var actions: RecorderActions? = nil
    /// The reflection's four parts, written by the Recorder; this device only speaks them.
    var reflection: RecorderReflection? = nil

    func libraryInsights(transcript: String) -> NoteInsights {
        NoteInsights(title: title, takeaways: takeaways, topic: topic,
                     mindMapPrompt: visualMark.map { NoteInsights.prompt(mark: $0) }
                         ?? NoteInsights.prompt(center: mindMapCenter, branches: mindMapBranches),
                     mindMapCenter: mindMapCenter, mindMapBranches: mindMapBranches,
                     visualMark: visualMark,
                     source: NoteInsights.fingerprint(transcript), madeBy: madeBy,
                     fromRecorder: true, estimatedCostUSD: estimatedCostUSD, reflection: reflection)
    }
}

/// A reflection's parts as the Recorder wrote them, from the perspective picked in Settings.
struct RecorderReflection: Codable, Equatable, Sendable {
    var opening: String
    var insight: String
    var nextSteps: [String]
    var question: String
    var perspective: String? = nil
    var madeBy: String? = nil
    var estimatedCostUSD: Double? = nil

    var draft: ReflectionDraft {
        ReflectionDraft(opening: opening, insight: insight, nextSteps: nextSteps, question: question)
    }
}

/// The Recorder's sorting of a note, in the same shape as `NoteClassification`.
/// Strict output leaves unused parts empty rather than absent.
struct RecorderActions: Codable, Equatable, Sendable {
    let category: String
    var tasks: [NoteClassification.ListItem] = []
    var groceries: [NoteClassification.ListItem] = []
    var places: [NoteClassification.Place] = []
    var writing: NoteClassification.Writing? = nil
    var meeting: NoteClassification.Meeting? = nil

    func classification(transcript: String, madeBy: String) -> NoteClassification? {
        guard var kind = NoteClassification.Category(rawValue: category) else { return nil }
        func trimmed(_ text: String) -> String { text.trimmingCharacters(in: .whitespacesAndNewlines) }
        let tasks = tasks.filter { !trimmed($0.title).isEmpty }
        let groceries = groceries.filter { !trimmed($0.title).isEmpty }
        let places = places.filter { !trimmed($0.name).isEmpty }
        let writing = writing.flatMap { trimmed($0.title).isEmpty && trimmed($0.draft).isEmpty ? nil : $0 }
        let meeting = meeting.flatMap { trimmed($0.topic).isEmpty && $0.agenda.isEmpty ? nil : $0 }
        // As on this device: a category with nothing to act on is a plain idea.
        switch kind {
        case .tasks where tasks.isEmpty, .groceries where groceries.isEmpty, .places where places.isEmpty,
             .writing where writing == nil, .meeting where meeting == nil:
            kind = .idea
        default:
            break
        }
        var result = NoteClassification(category: kind, source: NoteInsights.fingerprint(transcript),
                                        madeBy: madeBy, created: .now)
        result.tasks = tasks
        result.groceries = groceries
        result.places = places
        result.writing = writing
        result.meeting = meeting
        result.fromRecorder = true
        return result
    }
}

struct NoteVisualPoint: Codable, Equatable, Sendable {
    let x: Int
    let y: Int

    var isValid: Bool { (14...186).contains(x) && (14...186).contains(y) }
}

struct NoteVisualStroke: Codable, Equatable, Sendable {
    let width: Int
    let points: [Int]

    var path: [NoteVisualPoint] {
        stride(from: 0, to: points.count - points.count % 2, by: 2).map {
            NoteVisualPoint(x: points[$0], y: points[$0 + 1])
        }
    }

    var isValid: Bool {
        width == 3 && (4...14).contains(points.count) &&
        points.count.isMultiple(of: 2) && path.allSatisfy(\.isValid)
    }
}

struct NoteVisualDot: Codable, Equatable, Sendable {
    let x: Int
    let y: Int
    let radius: Int

    var isValid: Bool {
        (19...181).contains(x) && (19...181).contains(y) && (3...7).contains(radius)
    }
}

struct NoteVisualMark: Codable, Equatable, Sendable {
    let version: Int
    let metaphor: String
    let strokes: [NoteVisualStroke]
    let dots: [NoteVisualDot]

    var isValid: Bool {
        version == 1 && !metaphor.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty &&
        metaphor.utf8.count <= 120 && (1...3).contains(strokes.count) &&
        strokes.allSatisfy(\.isValid) && dots.count <= 4 && dots.allSatisfy(\.isValid)
    }
}

/// What was made from a transcript: its title, takeaways, topic and visual signature.
struct NoteInsights: Codable, Equatable, Sendable {
    var title: String
    var takeaways: [String]
    var topic: String
    var mindMapPrompt: String
    /// The mind map's ideas, for drawing it: the central one and its branches.
    var mindMapCenter: String? = nil
    var mindMapBranches: [String]? = nil
    var visualMark: NoteVisualMark? = nil
    /// Fingerprint of the transcript they were made from.
    var source: String
    /// Who made them, e.g. "Apple on-device model".
    var madeBy: String
    var fromRecorder: Bool? = nil
    var estimatedCostUSD: Double? = nil
    /// The Recorder's reflection of the same transcript; nil from older firmware.
    var reflection: RecorderReflection? = nil

    static func prompt(center: String, branches: [String]) -> String {
        let labels = branches.map { "\"\($0)\"" }.joined(separator: ", ")
        return """
            A simplified mind map drawn only as dots connected by thin straight lines. \
            One larger central dot labelled "\(center)", connected to smaller dots labelled \(labels). \
            Minimal and flat, black on white, small sans-serif labels beside each dot, \
            generous white space, no icons, shading or other decoration.
            """
    }

    static func prompt(mark: NoteVisualMark) -> String {
        "A text-free note emblem: \(mark.metaphor)"
    }

    /// Raise when the instructions change so every note is made again.
    static let version = 4

    /// A stable FNV-1a hash of the transcript and `version`: Swift's
    /// `hashValue` changes between launches.
    static func fingerprint(_ text: String) -> String {
        var hash: UInt64 = 0xcbf29ce484222325
        for byte in "v\(version)\n\(text)".utf8 {
            hash ^= UInt64(byte)
            hash &*= 0x100000001b3
        }
        return String(hash, radix: 16)
    }
}

struct RemoteScreenshot: Decodable, Equatable, Sendable {
    let name: String
    let size: Int

    /// Only names the Recorder itself writes ("screenshot-0001.png",
    /// "screenshot-0015-20261217-1352-note-16-menu.png"), so a name is always a safe file name.
    static func isValid(_ name: String) -> Bool {
        name.count <= 63
            && name.range(of: "^screenshot-[0-9]{4,20}(-[a-z0-9]+)*\\.png$", options: .regularExpression) != nil
    }
}

/// What a screenshot's file name says: its number, when it was taken on the
/// Recorder (local time) and which screen it shows.
struct ScreenshotInfo: Equatable, Sendable {
    let number: Int
    let captured: Date?
    /// "notes", "note-16-menu", "settings-sound" … (empty for older names).
    let context: String

    init(fileName: String) {
        var parts = fileName.replacingOccurrences(of: ".png", with: "").split(separator: "-").map(String.init)
        if parts.first == "screenshot" { parts.removeFirst() }
        number = parts.isEmpty ? 0 : Int(parts.removeFirst()) ?? 0
        var date: Date?
        if parts.count >= 2, parts[0].count == 8, parts[1].count == 4,
           Int(parts[0]) != nil, Int(parts[1]) != nil {
            var components = DateComponents()
            components.year = Int(parts[0].prefix(4))
            components.month = Int(parts[0].dropFirst(4).prefix(2))
            components.day = Int(parts[0].suffix(2))
            components.hour = Int(parts[1].prefix(2))
            components.minute = Int(parts[1].suffix(2))
            date = Calendar.current.date(from: components)
            parts.removeFirst(2)
        }
        captured = date
        context = parts.joined(separator: "-")
    }

    /// The note it shows, if any.
    var noteNumber: Int? {
        let parts = context.split(separator: "-")
        guard parts.count >= 2, parts[0] == "note" else { return nil }
        return Int(parts[1])
    }

    /// A readable title: "Settings · Sound", "Note 16 · Menu". `noteTitle` names a note.
    func title(noteTitle: (Int) -> String? = { _ in nil }) -> String {
        let parts = context.split(separator: "-").map(String.init)
        guard let first = parts.first else { return "Screenshot \(number)" }
        func words(_ rest: ArraySlice<String>) -> String {
            rest.joined(separator: " ").capitalized(with: Locale(identifier: "en"))
        }
        switch first {
        case "notes": return "Notes"
        case "connect": return "Connect"
        case "recording": return "Recording"
        case "settings":
            return parts.count > 1 ? "Settings · \(words(parts.dropFirst()))" : "Settings"
        case "note":
            guard let number = noteNumber else { return words(parts[...]) }
            let name = noteTitle(number) ?? "Note \(number)"
            let rest = parts.dropFirst(2)
            return rest.isEmpty ? name : "\(name) · \(words(rest))"
        default:
            return words(parts[...])
        }
    }
}

private struct ScreenshotList: Decodable, Sendable {
    let items: [RemoteScreenshot]
}

/// The Recorder's own details for the device view: `/api/device`.
struct RecorderDevice: Codable, Equatable, Sendable {
    struct Storage: Codable, Equatable, Sendable {
        let total: Int64
        let used: Int64
        let card: Int64?
        /// By kind: what was recorded (the source), what was made from it,
        /// screenshots, and the rest (indexes, logs, file system).
        let audio: Int64?
        let generated: Int64?
        let screenshots: Int64?
        let other: Int64?
        /// What each kind is made of, by the Recorder's part keys.
        let parts: [String: Int64]?
        var free: Int64 { max(0, total - used) }

        enum Kind { case recordings, generated, screenshots, other }

        /// A kind's parts, largest first, titled for display.
        func parts(of kind: Kind) -> [(title: String, bytes: Int64)] {
            let titles: [(String, Kind, String)] = [
                ("wav", .recordings, "Original audio (WAV)"),
                ("moments", .recordings, "Marked moments"),
                ("mp3", .generated, "MP3 copies"),
                ("transcript", .generated, "Transcripts"),
                ("formatted", .generated, "Formatted text"),
                ("insights", .generated, "Titles, visuals & insights"),
                ("search", .generated, "Search index"),
                ("waveform", .generated, "Waveforms"),
                ("details", .generated, "Note details"),
                ("screenshots", .screenshots, "Screenshots"),
                ("index", .other, "Note list"),
                ("system", .other, "Settings & logs"),
                ("filesystem", .other, "File system"),
            ]
            return titles.compactMap { key, partKind, title in
                guard partKind == kind, let bytes = parts?[key], bytes > 0 else { return nil }
                return (title, bytes)
            }
            .sorted { $0.bytes > $1.bytes }
        }
    }
    struct WiFi: Codable, Equatable, Sendable {
        let ssid: String?
        let rssi: Int?
        let ip: String?
        let saved: [String]
    }
    /// The radio station and the choices; nil on firmware without a choice.
    struct Radio: Codable, Equatable, Sendable {
        let station: Int
        let stations: [String]
    }
    let name: String
    let battery: Int?
    let storage: Storage
    let wifi: WiFi
    let radio: Radio?
    /// The perspective the Recorder reflects new notes from; nil on older firmware.
    var reflection: ReflectionSetting? = nil
    struct ReflectionSetting: Codable, Equatable, Sendable {
        let perspective: String
    }
    /// Whether the Recorder has an OpenAI API key, and its last four
    /// characters; nil on older firmware. The key itself never leaves it.
    var openai: OpenAIKey? = nil
    struct OpenAIKey: Codable, Equatable, Sendable {
        let configured: Bool
        let hint: String?
        /// What OpenAI last answered on this key; nil on older firmware.
        var status: Status? = nil
        /// When it answered, in Unix seconds; nil when unknown.
        var checked: Double? = nil
        /// True while the Recorder is asking OpenAI.
        var checking: Bool? = nil

        enum Status: String, Codable, Sendable {
            case unknown, working, invalid, nocredit, ratelimited
        }
    }
}

private struct NotePage: Decodable, Sendable {
    let total: Int
    let offset: Int
    let items: [RemoteNote]
}

typealias FileDownloadUpdate = @Sendable (FileDownloadProgress) -> Void

private final class NoRedirects: NSObject, URLSessionTaskDelegate {
    func urlSession(_ session: URLSession, task: URLSessionTask,
                    willPerformHTTPRedirection response: HTTPURLResponse,
                    newRequest request: URLRequest,
                    completionHandler: @escaping @Sendable (URLRequest?) -> Void) {
        completionHandler(nil)
    }
}

struct FileDownloadProgress: Sendable {
    var received: Int64 = 0
    var total: Int64? = nil

    var fraction: Double? {
        total.map { min(1, Double(received) / Double($0)) }
    }
}

struct RecorderClient: Sendable {
    private static let session: URLSession = {
        let config = URLSessionConfiguration.ephemeral
        config.timeoutIntervalForRequest = 10
        config.urlCache = nil
        config.httpShouldSetCookies = false
        return URLSession(configuration: config, delegate: NoRedirects(), delegateQueue: nil)
    }()

    let address: RecorderAddress

    func notes() async throws -> [RemoteNote] {
        var result: [RemoteNote] = []
        var numbers: Set<Int> = []
        var expectedTotal: Int?
        // Each request costs the Recorder one pass over its notes folder, so ask for
        // its largest page; older firmware needs up to ~1 s per note, hence the timeout.
        let pageSize = 50
        repeat {
            let url = address.endpoint("api/notes", query: [
                URLQueryItem(name: "offset", value: String(result.count)),
                URLQueryItem(name: "limit", value: String(pageSize)),
            ])
            var request = URLRequest(url: url)
            request.timeoutInterval = 60
            var attempt = 0
            var reply: (Data, URLResponse)
            // 503: a note file couldn't be read this time; the Recorder asks to try again.
            while true {
                reply = try await Self.session.data(for: request)
                attempt += 1
                guard (reply.1 as? HTTPURLResponse)?.statusCode == 503, attempt < 3 else { break }
                try await Task.sleep(for: .seconds(2))
            }
            let (data, response) = reply
            try check(response, type: "application/json")
            let page = try JSONDecoder().decode(NotePage.self, from: data)
            guard page.total >= 0, page.offset == result.count,
                  expectedTotal == nil || expectedTotal == page.total,
                  page.items.count == min(pageSize, page.total - result.count) else { throw RecorderError.invalidIndex }
            for note in page.items {
                guard note.num > 0, numbers.insert(note.num).inserted else { throw RecorderError.invalidIndex }
                result.append(note)
            }
            expectedTotal = page.total
        } while result.count < (expectedTotal ?? 0)
        return result
    }

    func markdown(for number: Int) async throws -> String {
        let (data, response) = try await Self.session.data(from: file("md", number))
        try check(response, type: "text/markdown")
        guard let text = String(data: data, encoding: .utf8) else { throw RecorderError.invalidTranscript }
        return text
    }

    func transcript(for number: Int) async throws -> String {
        let (data, response) = try await Self.session.data(from: file("txt", number))
        try check(response, type: "text/plain")
        guard let text = String(data: data, encoding: .utf8) else { throw RecorderError.invalidTranscript }
        return text
    }

    func downloadAudio(for number: Int, to destination: URL, progress: FileDownloadUpdate? = nil) async throws {
        // Recordings are megabytes and the Recorder shares its radio with Bluetooth;
        // allow longer pauses than the 10 s used for small requests.
        var request = URLRequest(url: file("wav", number))
        request.timeoutInterval = 30
        let temporary = try await download(request, type: "audio/wav", progress: progress)
        defer { try? FileManager.default.removeItem(at: temporary) }
        let handle = try FileHandle(forReadingFrom: temporary)
        defer { try? handle.close() }
        guard let header = try handle.read(upToCount: 12), header.count == 12,
              header.prefix(4) == Data("RIFF".utf8),
              header.suffix(4) == Data("WAVE".utf8) else { throw RecorderError.invalidAudio }
        try FileManager.default.moveItem(at: temporary, to: destination)
    }

    /// The MP3 the Recorder makes after recording: a quarter of the WAV, for
    /// playing soon. 404 until it exists (or on older firmware).
    func downloadCompactAudio(for number: Int, to destination: URL, progress: FileDownloadUpdate? = nil) async throws {
        var request = URLRequest(url: file("mp3", number))
        request.timeoutInterval = 30
        let temporary = try await download(request, type: "audio/mpeg", progress: progress)
        defer { try? FileManager.default.removeItem(at: temporary) }
        let handle = try FileHandle(forReadingFrom: temporary)
        defer { try? handle.close() }
        // An MPEG frame sync, or an ID3 tag before it.
        guard let start = try handle.read(upToCount: 3), start.count == 3,
              start.prefix(3) == Data("ID3".utf8) || (start[0] == 0xFF && start[1] & 0xE0 == 0xE0)
        else { throw RecorderError.invalidAudio }
        try FileManager.default.moveItem(at: temporary, to: destination)
    }

    func screenshots() async throws -> [RemoteScreenshot] {
        // Older Recorder firmware takes seconds to list its screenshots.
        var request = URLRequest(url: address.endpoint("api/screenshots", query: []))
        request.timeoutInterval = 30
        let (data, response) = try await Self.session.data(for: request)
        try check(response, type: "application/json")
        return try JSONDecoder().decode(ScreenshotList.self, from: data).items
            .filter { RemoteScreenshot.isValid($0.name) && $0.size > 0 }
    }

    func device() async throws -> RecorderDevice {
        let (data, response) = try await Self.session.data(from: address.endpoint("api/device", query: []))
        try check(response, type: "application/json")
        return try JSONDecoder().decode(RecorderDevice.self, from: data)
    }

    /// Makes sure that this is the Recorder meant, before anything is read from or written to it.
    /// Older firmware without `/api/device` can't say; its Bonjour name then has to do.
    @discardableResult func verify(is recorder: String) async throws -> RecorderDevice? {
        do {
            let device = try await device()
            guard device.name == recorder else { throw RecorderError.otherRecorder(device.name) }
            return device
        } catch RecorderError.httpStatus(404) {
            return nil
        }
    }

    /// Chooses the Recorder's radio station (an index into `Radio.stations`).
    func setReflectionPerspective(_ id: String) async throws {
        var request = URLRequest(url: address.endpoint("api/reflection", query: [URLQueryItem(name: "perspective", value: id)]))
        request.httpMethod = "POST"
        let (_, response) = try await Self.session.data(for: request)
        try check(response, type: "application/json")
    }

    func setRadioStation(_ station: Int) async throws {
        var request = URLRequest(url: address.endpoint("api/radio", query: [URLQueryItem(name: "station", value: String(station))]))
        request.httpMethod = "POST"
        let (_, response) = try await Self.session.data(for: request)
        try check(response, type: "application/json")
    }

    /// Adds a network to the Recorder, or changes a saved one's password.
    func saveWiFi(ssid: String, password: String) async throws {
        try await postForm("api/wifi", ["ssid": ssid, "password": password])
    }

    /// Forgets a saved network; the Recorder keeps at least one.
    func removeWiFi(ssid: String) async throws {
        try await postForm("api/wifi/remove", ["ssid": ssid])
    }

    /// Saves the OpenAI API key the Recorder transcribes and writes with.
    func saveOpenAIKey(_ key: String) async throws {
        try await postForm("api/openai-key", ["key": key])
    }

    func removeOpenAIKey() async throws {
        try await postForm("api/openai-key/remove", [:])
    }

    /// Has the Recorder ask OpenAI one tiny billable question, so its answer
    /// shows whether the key works and the account has credit.
    func checkOpenAIKey() async throws {
        try await postForm("api/openai-key/check", [:])
    }

    /// Form fields in the body, so a password stays out of the URL.
    private func postForm(_ path: String, _ fields: [String: String]) async throws {
        var request = URLRequest(url: address.endpoint(path, query: []))
        request.httpMethod = "POST"
        request.setValue("application/x-www-form-urlencoded", forHTTPHeaderField: "Content-Type")
        request.httpBody = Self.formBody(fields)
        let (data, response) = try await Self.session.data(for: request)
        if let http = response as? HTTPURLResponse, !(200..<300).contains(http.statusCode),
           let message = String(data: data, encoding: .utf8), !message.isEmpty {
            throw RecorderError.message(message)
        }
        try check(response, type: "application/json")
    }

    /// `application/x-www-form-urlencoded`, escaping everything but unreserved
    /// characters (so "+", "&" and "=" survive inside values).
    static func formBody(_ fields: [String: String]) -> Data {
        var allowed = CharacterSet(charactersIn: "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
        allowed.insert(charactersIn: "-._~")
        return Data(fields.sorted { $0.key < $1.key }
            .map { "\($0.key)=\($0.value.addingPercentEncoding(withAllowedCharacters: allowed) ?? "")" }
            .joined(separator: "&").utf8)
    }

    func downloadScreenshot(_ name: String, to destination: URL, progress: FileDownloadUpdate? = nil) async throws {
        guard RemoteScreenshot.isValid(name) else { throw RecorderError.unexpectedResponse }
        let url = address.endpoint("screenshot", query: [URLQueryItem(name: "name", value: name)])
        let temporary = try await download(URLRequest(url: url), type: "image/png", progress: progress)
        defer { try? FileManager.default.removeItem(at: temporary) }
        let handle = try FileHandle(forReadingFrom: temporary)
        defer { try? handle.close() }
        guard try handle.read(upToCount: 8) == Data([0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A]) else {
            throw RecorderError.unexpectedResponse
        }
        try FileManager.default.moveItem(at: temporary, to: destination)
    }

    // @concurrent: off the caller's actor. On the main actor this byte loop
    // stalls whenever the UI is busy, and the Recorder drops a reader that
    // stops for 15 s.
    @concurrent
    private func download(_ request: URLRequest, type: String, progress: FileDownloadUpdate?) async throws -> URL {
        progress?(FileDownloadProgress())
        // 503: the Recorder sends one large file at a time (another app, or a
        // download it hasn't yet noticed was abandoned). Wait as it asks, then retry.
        var attempt = 0
        var reply = try await Self.session.bytes(for: request)
        while let busy = reply.1 as? HTTPURLResponse, busy.statusCode == 503, attempt < 6 {
            attempt += 1
            let wait = Double(busy.value(forHTTPHeaderField: "Retry-After") ?? "").map { min(max($0, 1), 10) } ?? 5
            try await Task.sleep(for: .seconds(wait))
            reply = try await Self.session.bytes(for: request)
        }
        let (bytes, response) = reply
        try check(response, type: type)
        let total = response.expectedContentLength > 0 ? response.expectedContentLength : nil
        let temporary = FileManager.default.temporaryDirectory.appending(component: UUID().uuidString)
        try Data().write(to: temporary, options: .withoutOverwriting)
        do {
            let handle = try FileHandle(forWritingTo: temporary)
            defer { try? handle.close() }
            let chunkSize = 32 * 1024
            var chunk = Data(capacity: chunkSize)
            var received: Int64 = 0
            let clock = ContinuousClock()
            var nextUpdate = clock.now
            progress?(FileDownloadProgress(total: total))
            for try await byte in bytes {
                chunk.append(byte)
                if chunk.count == chunkSize {
                    try handle.write(contentsOf: chunk)
                    received += Int64(chunk.count)
                    chunk.removeAll(keepingCapacity: true)
                    if let progress, clock.now >= nextUpdate {
                        progress(FileDownloadProgress(received: received, total: total))
                        nextUpdate = clock.now + .milliseconds(100)
                    }
                }
            }
            try handle.write(contentsOf: chunk)
            received += Int64(chunk.count)
            try Task.checkCancellation()
            // The Recorder closes the connection when it leaves Home or resets;
            // a cut-off file must not be kept as complete.
            if let total, received != total { throw RecorderError.unexpectedResponse }
            try handle.close()
            progress?(FileDownloadProgress(received: received, total: total))
            return temporary
        } catch {
            try? FileManager.default.removeItem(at: temporary)
            throw error
        }
    }

    private func file(_ path: String, _ number: Int) -> URL {
        address.endpoint(path, query: [URLQueryItem(name: "num", value: String(number))])
    }

    private func check(_ response: URLResponse, type: String) throws {
        guard let response = response as? HTTPURLResponse else { throw RecorderError.unexpectedResponse }
        guard response.statusCode == 200 else { throw RecorderError.httpStatus(response.statusCode) }
        guard response.mimeType == type else { throw RecorderError.unexpectedResponse }
    }
}

/// OpenAI list prices for audio transcription, in US dollars per minute of audio.
/// Estimates only: the bill also depends on rounding and any account discounts.
enum TranscriptionPricing {
    static let dollarsPerMinute: [String: Double] = [
        "gpt-transcribe": 0.006,  // Assumed to match gpt-4o-transcribe.
        "gpt-4o-transcribe": 0.006,
        "gpt-4o-mini-transcribe": 0.003,
        "gpt-4o-transcribe-diarize": 0.006,
        "whisper-1": 0.006,
    ]
}

struct LibraryNote: Identifiable, Codable, Equatable, Sendable {
    let id: UUID
    let number: Int
    /// Empty (or unreadable) when a sync got the note without it; the next one fills it in.
    var createdUTC: String
    var transcript: String?
    var onRecorder: Bool
    /// As the Recorder reports it; nil for notes transcribed before it kept track.
    var model: String? = nil
    var languages: String? = nil
    var insights: NoteInsights? = nil
    var recorderMakesInsights: Bool? = nil
    /// The transcript formatted as Markdown on the Recorder; shown instead of the plain text.
    var markdown: String? = nil
    var markdownModel: String? = nil
    var markdownCostUSD: Double? = nil
    /// `markdown` is a translation; `transcript` stays as it was spoken.
    var translated: Bool? = nil
    /// The Recorder found no speech in it; nil (not false) for older libraries.
    var noSpeech: Bool? = nil
    /// Made on this Mac only; never synced back to the Recorder.
    var reflection: NoteReflection? = nil
    /// Its category and what can be done with it; made on this device.
    var classification: NoteClassification? = nil
    /// Transcribed on this device because the Recorder had none; the
    /// Recorder's transcript replaces it when a Wi‑Fi sync brings one.
    var transcribedHere: Bool? = nil
    /// On-device transcription found nothing to write; nil for older libraries.
    var silentHere: Bool? = nil
    /// Marked for deletion. The Recorder holds the master copy: it deletes the
    /// note at the next sync, and the note leaves the library only once the
    /// Recorder no longer lists it.
    var deletionRequested: Date? = nil
    /// The project and session it is work for; made on the Mac from its
    /// projects and agent sessions, nil until routed.
    var route: NoteRoute? = nil
    /// The announced name of the Recorder it came from (`KnownRecorder.id`);
    /// nil in libraries from before Ideas knew several.
    var recorder: String? = nil

    /// No transcript, and none is coming: nothing was said.
    var hasNoSpeech: Bool { (noSpeech == true || silentHere == true) && transcript == nil }

    /// No transcript from the Recorder yet, so this device can make one from the audio.
    var needsLocalTranscript: Bool { transcript == nil && noSpeech != true && silentHere != true }

    /// The language a translated note was spoken in, "ja"; nil for every other note.
    var translatedFrom: String? {
        guard translated == true, formattedTranscript != nil else { return nil }
        return languages?.split(separator: ",").first.map(String.init)
    }

    /// The Markdown version when there is one with content.
    var formattedTranscript: String? {
        guard let markdown, !markdown.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return nil }
        return markdown
    }

    /// Transcribed, and without insights for this exact transcript.
    var needsInsights: Bool {
        guard canMakeLocalInsights, let transcript,
              !transcript.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty else { return false }
        return insights?.source != NoteInsights.fingerprint(transcript)
    }

    /// Transcribed, and not yet classified for this exact transcript. Short
    /// notes count: "milk, eggs, butter" is a fine grocery list.
    var needsClassification: Bool {
        guard let transcript, transcript.split(whereSeparator: \.isWhitespace).count >= 2,
              classification?.fromRecorder != true else { return false }
        // The Recorder sorts the notes it makes insights for: wait for its own.
        if onRecorder, recorderMakesInsights == true, insights == nil, transcribedHere != true { return false }
        return classification?.source != NoteInsights.fingerprint(transcript)
    }

    /// Not routed for this transcript and these projects and sessions yet.
    /// A route picked by hand stays until the transcript changes.
    func needsRouting(signature: String) -> Bool {
        guard let transcript, deletionRequested == nil,
              transcript.split(whereSeparator: \.isWhitespace).count >= 3 else { return false }
        guard let route, route.source == NoteInsights.fingerprint(transcript) else { return true }
        guard route.corrected != true else { return false }
        return route.indexSignature != signature || route.category != classification?.category.rawValue
    }

    /// The route to show: of this transcript, and sure enough or picked by hand.
    func shownRoute(threshold: Double) -> NoteRoute? {
        guard let route, let transcript, route.source == NoteInsights.fingerprint(transcript),
              route.isShown(threshold: threshold) else { return nil }
        return route
    }

    /// What can be done with the note now, primary first.
    var actions: [NoteAction] {
        guard let classification, let transcript,
              classification.source == NoteInsights.fingerprint(transcript) else { return [] }
        return classification.actions(transcript: transcript)
    }

    /// Long enough to reflect on, and without a reflection of this exact transcript.
    var needsReflection: Bool {
        guard let transcript, NoteReflection.worthReflecting(transcript) else { return false }
        let fingerprint = NoteInsights.fingerprint(transcript)
        // The Recorder's own reflection is the master copy: speak it, replacing one made here.
        if recorderReflection != nil {
            return reflection?.fromRecorder != true || reflection?.source != fingerprint
        }
        // The Recorder writes reflections with its insights: wait for its own.
        if onRecorder, recorderMakesInsights == true, insights == nil, transcribedHere != true { return false }
        guard let reflection, reflection.source == fingerprint else { return true }
        // A reflection from another perspective is remade in the one picked in Settings.
        return reflection.fromRecorder != true
            && (reflection.perspective ?? "classic") != ReflectionPerspective.selected.id
    }

    /// The Recorder's reflection of the current transcript, to be spoken here.
    var recorderReflection: RecorderReflection? {
        guard let transcript, let insights, insights.fromRecorder == true,
              insights.source == NoteInsights.fingerprint(transcript) else { return nil }
        return insights.reflection
    }

    /// Insights made on this device rather than by the Recorder.
    var hasLocalInsights: Bool { insights != nil && insights?.fromRecorder != true }

    var canMakeLocalInsights: Bool {
        insights?.fromRecorder != true && (!onRecorder || recorderMakesInsights != true)
    }

    /// Each model that wrote the transcript, in order.
    var models: [String] { model?.split(separator: "+").map(String.init) ?? [] }

    /// What the cloud transcription likely cost: each model processed the whole recording.
    /// Nil when a model's rate is unknown or the length isn't known.
    func estimatedCost(durationSeconds: Double) -> Double? {
        guard durationSeconds > 0, !models.isEmpty else { return nil }
        var total = 0.0
        for name in models {
            guard let rate = TranscriptionPricing.dollarsPerMinute[name] else { return nil }
            total += rate * durationSeconds / 60
        }
        return total
    }

    /// Language names in the Mac's language, "German, English".
    var languageNames: [String] {
        (languages ?? "").split(separator: ",").map {
            let code = $0.trimmingCharacters(in: .whitespaces)
            return Locale.current.localizedString(forLanguageCode: code) ?? code
        }
    }

    var recorderTitle: String? {
        guard let insights, insights.fromRecorder == true else { return nil }
        let title = insights.title.trimmingCharacters(in: .whitespacesAndNewlines)
        return title.isEmpty ? nil : title
    }

    var title: String {
        if let recorderTitle { return recorderTitle }
        if let line = transcript?.split(whereSeparator: \.isNewline).first(where: {
            !$0.trimmingCharacters(in: .whitespaces).isEmpty
        }) {
            return String(line.trimmingCharacters(in: .whitespaces).prefix(100))
        }
        return "Note \(number)"
    }

    var created: Date? {
        (try? Date(createdUTC, strategy: .iso8601))
            ?? (try? Date(createdUTC, strategy: .iso8601.time(includingFractionalSeconds: true)))
    }
}

struct NoteLibrary: Sendable {
    let folder: URL
    private var index: URL { folder.appending(component: "library.json") }

    func prepare() throws {
        try FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
    }

    func load() throws -> [LibraryNote] {
        do {
            return try JSONDecoder().decode([LibraryNote].self, from: Data(contentsOf: index))
        } catch CocoaError.fileReadNoSuchFile {
            return []
        }
    }

    func save(_ notes: [LibraryNote]) throws {
        try prepare()
        try JSONEncoder().encode(notes).write(to: index, options: .atomic)
    }

    /// Each Recorder numbers its screenshots itself, so each has its own folder.
    /// Those saved before that stay where they are, in the folder above.
    func screenshotsFolder(of recorder: String, legacy: String?) -> URL {
        let all = folder.appending(component: "Screenshots", directoryHint: .isDirectory)
        guard recorder != legacy else { return all }
        // The name comes from the network: nothing in it may lead to another folder.
        let safe = String(recorder.map { $0.isASCII && ($0.isLetter || $0.isNumber || $0 == " " || $0 == "-") ? $0 : "_" })
        return all.appending(component: safe, directoryHint: .isDirectory)
    }

    /// Saved screenshots of one Recorder, newest first.
    func screenshots(of recorder: String, legacy: String?) -> [URL] {
        let screenshotsFolder = screenshotsFolder(of: recorder, legacy: legacy)
        let files = (try? FileManager.default.contentsOfDirectory(
            at: screenshotsFolder, includingPropertiesForKeys: [.creationDateKey])) ?? []
        return files.filter { $0.pathExtension == "png" }.sorted {
            $0.lastPathComponent.localizedStandardCompare($1.lastPathComponent) == .orderedDescending
        }
    }

    /// Copies screenshots this Mac doesn't have yet. The Recorder numbers them
    /// again after its card is wiped, so a same-named file of another size is kept
    /// under a new name. Returns how many were added.
    func syncScreenshots(with client: RecorderClient, of recorder: String, legacy: String?,
                         progress: FileDownloadUpdate? = nil) async throws -> Int {
        let screenshotsFolder = screenshotsFolder(of: recorder, legacy: legacy)
        try FileManager.default.createDirectory(at: screenshotsFolder, withIntermediateDirectories: true)
        var added = 0
        for item in try await client.screenshots() {
            var destination = screenshotsFolder.appending(component: item.name)
            if let size = try? destination.resourceValues(forKeys: [.fileSizeKey]).fileSize {
                let stem = destination.deletingPathExtension().lastPathComponent
                let kept = screenshots(of: recorder, legacy: legacy).contains {
                    $0.lastPathComponent.hasPrefix(stem)
                        && (try? $0.resourceValues(forKeys: [.fileSizeKey]).fileSize) == item.size
                }
                if size == item.size || kept { continue }
                destination = screenshotsFolder.appending(component: "\(stem)-\(Int(Date.now.timeIntervalSince1970)).png")
            }
            try await client.downloadScreenshot(item.name, to: destination, progress: progress)
            added += 1
        }
        return added
    }

    /// The note's audio to play: the WAV once it is here, else the MP3.
    func audio(for id: UUID) -> URL {
        hasWAV(id) || !hasMP3(id) ? wav(for: id) : mp3(for: id)
    }

    /// The original recording, kept beside the MP3 so nothing is lost to compression.
    func wav(for id: UUID) -> URL {
        folder.appending(component: id.uuidString).appendingPathExtension("wav")
    }

    func mp3(for id: UUID) -> URL {
        folder.appending(component: id.uuidString).appendingPathExtension("mp3")
    }

    /// Where a note's spoken reflection goes, without its extension (.m4a or .caf).
    func reflectionAudioBase(for id: UUID) -> URL {
        folder.appending(component: "\(id.uuidString)-reflection")
    }

    func reflectionAudio(for note: LibraryNote) -> URL? {
        guard let name = note.reflection?.audioFile else { return nil }
        let url = folder.appending(component: name)
        return FileManager.default.fileExists(atPath: url.path) ? url : nil
    }

    /// Removes the note's audio and spoken reflection from this device.
    func removeFiles(for note: LibraryNote) {
        for url in [wav(for: note.id), mp3(for: note.id)] + [reflectionAudio(for: note)].compactMap({ $0 }) {
            try? FileManager.default.removeItem(at: url)
        }
    }

    func hasWAV(_ id: UUID) -> Bool { FileManager.default.fileExists(atPath: wav(for: id).path) }
    func hasMP3(_ id: UUID) -> Bool { FileManager.default.fileExists(atPath: mp3(for: id).path) }

    /// `arrived` hears each note that is new or just got its transcript, with
    /// the note before it in the Recorder's order (nil: first), as it comes in.
    /// Only notes of `recorder` can change; those of every other Recorder come back as they were.
    func sync(with client: RecorderClient, of recorder: String, legacy: String?, previous all: [LibraryNote],
              arrived: (@Sendable (LibraryNote, UUID?) async -> Void)? = nil) async throws -> [LibraryNote] {
        let previous = all.filter { $0.belongs(to: recorder, legacy: legacy) }
        let remote = try await client.notes()
        var imported: [LibraryNote] = []
        var seen: Set<UUID> = []
        for item in remote {
            // A Recorder too busy to read a note's files leaves out its date
            // (and insights). Keep the dated copy we have rather than import
            // it as a new, untitled note. (Notes recorded before the clock was
            // set have no date at all and import as usual.)
            if item.createdUtc.isEmpty,
               let kept = previous.first(where: { $0.number == item.num && $0.onRecorder && $0.created != nil
                                                  && !seen.contains($0.id) }) {
                var kept = kept
                kept.recorder = recorder
                imported.append(kept)
                seen.insert(kept.id)
                continue
            }
            let existing = all.match(number: item.num, created: item.createdUtc, on: recorder, legacy: legacy)
            // Repairs a note an earlier sync stored without its date.
            let undated = existing == nil && !item.createdUtc.isEmpty
                ? previous.first { $0.number == item.num && $0.created == nil && !seen.contains($0.id) }
                : nil
            let isNew = existing == nil && undated == nil
            var note = existing ?? undated ?? LibraryNote(id: UUID(), number: item.num, createdUTC: item.createdUtc,
                                                                transcript: nil, onRecorder: true)
            note.createdUTC = item.createdUtc
            note.recorder = recorder
            let hadTranscript = note.transcript != nil
            let incomingInsights = item.insights?.libraryInsights(transcript: note.transcript ?? "")
            if item.hasText && (note.transcript == nil || note.transcribedHere == true
                                || (incomingInsights != nil && incomingInsights != note.insights)) {
                let transcript = try await client.transcript(for: item.num)
                // A new transcript makes any earlier Markdown stale.
                if transcript != note.transcript { note.markdown = nil }
                if note.transcribedHere == true { note.model = nil; note.languages = nil }
                note.transcript = transcript
                note.transcribedHere = nil
                note.silentHere = nil
            }
            if let format = item.markdown {
                // The Recorder translates older notes later: that text replaces the Markdown fetched before.
                if format.translated != note.translated { note.markdown = nil }
                if note.markdown == nil {
                    // Best effort: a failed fetch is retried on the next sync.
                    note.markdown = format.skipped == nil ? try? await client.markdown(for: item.num) : ""
                }
                note.markdownModel = format.model.flatMap { $0.isEmpty ? nil : $0 }
                // Kept only with its text, so a failed fetch is tried again.
                note.translated = note.markdown == nil ? nil : format.translated
                note.markdownCostUSD = format.estimatedCostUSD
            } else if item.hasText && note.onRecorder {
                note.markdown = nil
                note.markdownModel = nil
                note.markdownCostUSD = nil
                note.translated = nil
            }
            note.onRecorder = true
            note.noSpeech = item.noSpeech == true ? true : nil
            // The Recorder found nothing said: its verdict replaces anything made here from the audio.
            if item.noSpeech == true, note.transcribedHere == true {
                note.transcript = nil
                note.transcribedHere = nil
                note.model = nil
                note.languages = nil
                note.classification = nil
                note.reflection = nil
                if note.insights?.fromRecorder != true { note.insights = nil }
            }
            if let model = item.model { note.model = model }
            if let languages = item.languages { note.languages = languages }
            note.recorderMakesInsights = item.makesInsights
            if let insights = item.insights, let transcript = note.transcript {
                note.insights = insights.libraryInsights(transcript: transcript)
                // The Recorder's sorting replaces one made on this device.
                if var sorted = insights.actions?.classification(transcript: transcript, madeBy: insights.madeBy) {
                    // Unchanged on the Recorder: keep when it first arrived.
                    if let kept = note.classification, kept.fromRecorder == true { sorted.created = kept.created }
                    note.classification = sorted
                }
            } else if item.makesInsights == true && note.insights?.fromRecorder == true && !item.hasText {
                // Only a note that lost its transcript drops the Recorder's
                // insights; a busy Recorder may leave them out for one sync.
                note.insights = nil
            }
            if isNew || (!hadTranscript && note.transcript != nil) {
                await arrived?(note, imported.last?.id)
            }
            imported.append(note)
            seen.insert(note.id)
        }
        for var archived in previous where !seen.contains(archived.id) {
            // An undated copy of a note this sync brought in whole is a leftover.
            if archived.created == nil,
               imported.contains(where: { $0.number == archived.number && $0.transcript == archived.transcript }) {
                continue
            }
            archived.onRecorder = false
            imported.append(archived)
        }
        imported += all.filter { !seen.contains($0.id) && !$0.belongs(to: recorder, legacy: legacy) }
        try save(imported)
        return imported
    }
}
