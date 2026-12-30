#if os(macOS)
import Foundation
import Darwin
import Synchronization

/// A local project a note can be routed to.
struct RoutingProject: Codable, Equatable, Hashable, Sendable {
    var path: String
    var name: String
    /// Words that name it when said: its folder, Xcode products and parts.
    /// Strong ones name only it; weak ones are its parts ("recorder").
    var strongAliases: [String]
    var weakAliases: [String]
    /// What it is, from its README, AGENTS, CLAUDE or PRD.
    var summary: String
    /// Matches a note's transcript to the project's documentation, not only its name.
    var keywords: [String]
}

/// A recent agent session inside one of the projects.
struct RoutingSession: Codable, Equatable, Sendable {
    var id: String
    var tool: NoteRoute.Tool
    var cwd: String
    var projectPath: String
    var name: String
    /// Its name, checkpoint titles and first prompt: what it is about.
    var text: String
    var updated: Date
    var running: Bool
}

struct RoutingIndex: Codable, Equatable, Sendable {
    var projects: [RoutingProject] = []
    var sessions: [RoutingSession] = []
    var tool: NoteRoute.Tool = .copilot
    var built: Date = .distantPast

    /// Bumped when matching changes, so every note is routed again.
    static let routerVersion = 4

    /// Changes when a project or session comes or goes, a session is renamed,
    /// or matching changes.
    var signature: String {
        let parts = projects.map(\.path) + sessions.map { "\($0.id)|\($0.name)|\($0.projectPath)" }
        return "\(tool.rawValue)-r\(Self.routerVersion)-" + String(format: "%016llx", parts.joined(separator: "\n").stableHash)
    }

    func project(at path: String) -> RoutingProject? { projects.first { $0.path == path } }
}

/// The folders routing looks for projects in, and the real home folder (the
/// sandbox points `homeDirectoryForCurrentUser` at the app's container).
enum RoutingSources {
    static var home: String {
        guard let entry = getpwuid(getuid()), let dir = entry.pointee.pw_dir else { return NSHomeDirectory() }
        return String(cString: dir)
    }

    private static let bookmarksKey = "routing.sourceBookmarks"
    private static let pathsKey = "routing.sourcePaths"

    /// The folders added in Processing. None at first: Ideas looks nowhere on
    /// its own, and the sandbox only opens what the user picked.
    static var paths: [String] { UserDefaults.standard.stringArray(forKey: pathsKey) ?? [] }

    /// Whether a folder was ever added or removed here.
    static var isConfigured: Bool { UserDefaults.standard.object(forKey: pathsKey) != nil }

    /// Opened once and kept open until the app quits: project icons are read
    /// long after a scan, and each folder counts only once.
    private static let opened = Mutex<[String: URL]>([:])

    @discardableResult static func openFolders() -> [URL] {
        let bookmarks = UserDefaults.standard.dictionary(forKey: bookmarksKey) as? [String: Data] ?? [:]
        return opened.withLock { opened in
            paths.map { path in
                if let url = opened[path] { return url }
                var stale = false
                guard let data = bookmarks[path],
                      let url = try? URL(resolvingBookmarkData: data, options: .withSecurityScope,
                                         relativeTo: nil, bookmarkDataIsStale: &stale),
                      url.startAccessingSecurityScopedResource() else { return URL(fileURLWithPath: path) }
                opened[path] = url
                return url
            }
        }
    }

    /// Adds a folder picked in an open panel, keeping access across launches.
    static func add(_ url: URL) {
        var list = paths
        guard !list.contains(url.path) else { return }
        list.append(url.path)
        UserDefaults.standard.set(list, forKey: pathsKey)
        if let data = try? url.bookmarkData(options: [.withSecurityScope, .securityScopeAllowOnlyReadAccess],
                                            includingResourceValuesForKeys: nil, relativeTo: nil) {
            var bookmarks = UserDefaults.standard.dictionary(forKey: bookmarksKey) as? [String: Data] ?? [:]
            bookmarks[url.path] = data
            UserDefaults.standard.set(bookmarks, forKey: bookmarksKey)
        }
    }

    static func remove(_ path: String) {
        UserDefaults.standard.set(paths.filter { $0 != path }, forKey: pathsKey)
        var bookmarks = UserDefaults.standard.dictionary(forKey: bookmarksKey) as? [String: Data] ?? [:]
        bookmarks[path] = nil
        UserDefaults.standard.set(bookmarks, forKey: bookmarksKey)
        opened.withLock { $0.removeValue(forKey: path)?.stopAccessingSecurityScopedResource() }
    }
}

/// Reads the projects under the routing folders and the recent sessions of
/// the chosen agent. Only file metadata and the first lines of each file are
/// read; nothing leaves this Mac.
enum RoutingScanner {
    static func build(folders: [URL], tool: NoteRoute.Tool, recentDays: Int, now: Date = .now) -> RoutingIndex {
        var projects: [RoutingProject] = []
        for folder in folders { findProjects(in: folder, depth: 0, insideProject: 0, into: &projects) }
        // Deepest first, so a nested repository wins over its parent.
        let byDepth = projects.sorted { $0.path.count > $1.path.count }
        let since = now.addingTimeInterval(-Double(recentDays) * 86_400)
        var sessions: [RoutingSession]
        switch tool {
        case .copilot: sessions = copilotSessions(since: since, projects: byDepth)
        case .claude: sessions = claudeSessions(since: since, projects: byDepth)
        case .codex: sessions = codexSessions(since: since, now: now)
        }
        sessions = sessions.compactMap { session in
            guard let project = byDepth.first(where: { session.cwd == $0.path || session.cwd.hasPrefix($0.path + "/") })
            else { return nil }
            var session = session
            session.projectPath = project.path
            return session
        }
        .sorted { $0.updated > $1.updated }
        return RoutingIndex(projects: projects.sorted { $0.name.localizedStandardCompare($1.name) == .orderedAscending },
                            sessions: sessions, tool: tool, built: now)
    }

    // MARK: Projects

    private static let skipped: Set<String> = ["node_modules", "build", "dist", "DerivedData", "Pods", "vendor",
                                               "venv", "__pycache__", "Carthage", "target", "out", "tmp"]

    private static func findProjects(in folder: URL, depth: Int, insideProject: Int, into projects: inout [RoutingProject]) {
        let fm = FileManager.default
        guard depth <= 5, let entries = try? fm.contentsOfDirectory(atPath: folder.path) else { return }
        var inside = insideProject
        if entries.contains(".git") {
            projects.append(project(at: folder, entries: entries))
            inside += 1
        }
        // Inside a project only a nested repository counts, close below it.
        if inside > 0, insideProject > 0 || depth > 0, inside > 1 { return }
        for entry in entries.sorted() where !entry.hasPrefix(".") && !skipped.contains(entry)
            && !entry.contains(".") {
            let child = folder.appending(component: entry)
            var isDirectory: ObjCBool = false
            guard fm.fileExists(atPath: child.path, isDirectory: &isDirectory), isDirectory.boolValue else { continue }
            if inside > 0 {
                // Nested repositories sit a level or two below the project.
                if depth - insideProject < 2 { findProjects(in: child, depth: depth + 1, insideProject: inside, into: &projects) }
            } else {
                findProjects(in: child, depth: depth + 1, insideProject: 0, into: &projects)
            }
        }
    }

    private static func project(at folder: URL, entries: [String]) -> RoutingProject {
        let fm = FileManager.default
        let name = folder.lastPathComponent
        var strong: [String] = [RoutingText.normalized(name)]
        var weak: [String] = []
        // "Ideas-Recorder" → "ideas recorder", and its parts weakly.
        let spaced = RoutingText.spacedWords(name)
        if spaced != strong[0] { strong.append(spaced) }
        let parts = spaced.split(separator: " ").map(String.init)
        if parts.count > 1 { weak += parts }
        // Xcode projects and top-level folders name its apps and parts.
        for entry in entries {
            if entry.hasSuffix(".xcodeproj") || entry.hasSuffix(".xcworkspace") {
                let product = RoutingText.normalized((entry as NSString).deletingPathExtension)
                if !strong.contains(product) { strong.append(product) }
            }
        }
        for entry in entries where !entry.hasPrefix(".") && !entry.contains(".") && !skipped.contains(entry) {
            var isDirectory: ObjCBool = false
            guard fm.fileExists(atPath: folder.appending(component: entry).path, isDirectory: &isDirectory),
                  isDirectory.boolValue else { continue }
            let word = RoutingText.spacedWords(entry)
            if word.count >= 4, !RoutingText.genericFolders.contains(word), !strong.contains(word), !weak.contains(word) {
                weak.append(word)
            }
        }
        let summary = describe(folder, entries: entries)
        if let heading = summary.heading {
            let normalized = RoutingText.normalized(heading)
            if normalized.count >= 4, normalized.split(separator: " ").count <= 3, !strong.contains(normalized) {
                strong.append(normalized)
            }
        }
        return RoutingProject(path: folder.path, name: name, strongAliases: strong, weakAliases: weak,
                              summary: summary.text, keywords: RoutingText.keywords(summary.text, limit: 40))
    }

    private static func describe(_ folder: URL, entries: [String]) -> (heading: String?, text: String) {
        let candidates = ["README.md", "AGENTS.md", "CLAUDE.md", "PRD.md"]
            + entries.filter { $0.lowercased().contains("prd") && $0.hasSuffix(".md") }.sorted()
        var heading: String?
        var text = ""
        for file in candidates where entries.contains(file) && text.count < 900 {
            guard let content = readHead(folder.appending(component: file).path, bytes: 6_000) else { continue }
            var inCode = false
            for line in content.split(separator: "\n", omittingEmptySubsequences: true) {
                let trimmed = line.trimmingCharacters(in: .whitespaces)
                if trimmed.hasPrefix("```") { inCode.toggle(); continue }
                if inCode || trimmed.hasPrefix("<!--") || trimmed.hasPrefix("|") || trimmed.hasPrefix("![") { continue }
                if trimmed.hasPrefix("#") {
                    let title = trimmed.drop { $0 == "#" }.trimmingCharacters(in: .whitespaces)
                    if heading == nil, trimmed.hasPrefix("# ") { heading = title }
                    text += title + ". "
                } else {
                    text += trimmed + " "
                }
                if text.count >= 900 { break }
            }
        }
        return (heading, String(text.prefix(900)))
    }

    // MARK: Sessions

    /// `~/.copilot/session-state/<id>/workspace.yaml`, checkpoints and first prompt.
    private static func copilotSessions(since: Date, projects: [RoutingProject]) -> [RoutingSession] {
        let root = RoutingSources.home + "/.copilot/session-state"
        let fm = FileManager.default
        guard let ids = try? fm.contentsOfDirectory(atPath: root) else { return [] }
        var sessions: [RoutingSession] = []
        for id in ids {
            let folder = root + "/" + id
            let workspace = folder + "/workspace.yaml"
            // Cheap first: most of thousands of sessions are old.
            guard let modified = modificationDate(workspace), modified >= since,
                  let yaml = readHead(workspace, bytes: 4_000) else { continue }
            let fields = simpleYAML(yaml)
            // Only sessions in a project are read further: most run elsewhere.
            guard let cwd = fields["cwd"], !cwd.isEmpty,
                  projects.contains(where: { cwd == $0.path || cwd.hasPrefix($0.path + "/") }) else { continue }
            let updated = fields["updated_at"].flatMap(isoDate) ?? modified
            guard updated >= since else { continue }
            var name = fields["name"] ?? ""
            if name == "New session" { name = "" }
            let checkpoints = checkpointTitles(folder + "/checkpoints/index.md")
            let prompt = firstCopilotPrompt(folder + "/events.jsonl")
            if name.isEmpty { name = checkpoints.last ?? String(prompt.prefix(60)) }
            guard !name.isEmpty || !prompt.isEmpty else { continue }
            let running = (try? fm.contentsOfDirectory(atPath: folder))?.contains { entry in
                entry.hasPrefix("inuse.") && entry.hasSuffix(".lock")
                    && Int(entry.dropFirst(6).dropLast(5)).map(processIsRunning) == true
            } ?? false
            sessions.append(RoutingSession(id: fields["id"] ?? id, tool: .copilot, cwd: cwd, projectPath: "",
                                           name: name.isEmpty ? "Untitled session" : name,
                                           text: ([name] + checkpoints + [prompt]).joined(separator: ". "),
                                           updated: updated, running: running))
        }
        return sessions
    }

    private static func firstCopilotPrompt(_ path: String) -> String {
        guard let head = readHead(path, bytes: 400_000) else { return "" }
        for line in head.split(separator: "\n") where line.contains("\"type\":\"user.message\"") {
            guard let data = line.data(using: .utf8),
                  let event = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                  let content = (event["data"] as? [String: Any])?["content"] as? String else { continue }
            return String(content.prefix(400))
        }
        return ""
    }

    private static func checkpointTitles(_ path: String) -> [String] {
        guard let index = readHead(path, bytes: 20_000) else { return [] }
        return index.split(separator: "\n").compactMap { line in
            let cells = line.split(separator: "|").map { $0.trimmingCharacters(in: .whitespaces) }
            guard cells.count >= 3, Int(cells[0]) != nil else { return nil }
            return cells[1]
        }
    }

    /// `~/.claude/projects/<path with / and . as ->/<id>.jsonl`, one folder per project.
    private static func claudeSessions(since: Date, projects: [RoutingProject]) -> [RoutingSession] {
        let root = RoutingSources.home + "/.claude/projects"
        let fm = FileManager.default
        guard let folders = try? fm.contentsOfDirectory(atPath: root) else { return [] }
        var sessions: [RoutingSession] = []
        for folder in folders {
            let path = root + "/" + folder
            guard let files = try? fm.contentsOfDirectory(atPath: path) else { continue }
            for file in files where file.hasSuffix(".jsonl") {
                let filePath = path + "/" + file
                guard let modified = modificationDate(filePath), modified >= since,
                      let head = readHead(filePath, bytes: 200_000) else { continue }
                var cwd = "", prompt = "", summary = ""
                for line in head.split(separator: "\n") {
                    guard let data = line.data(using: .utf8),
                          let event = try? JSONSerialization.jsonObject(with: data) as? [String: Any] else { continue }
                    if summary.isEmpty, event["type"] as? String == "summary" { summary = event["summary"] as? String ?? "" }
                    if cwd.isEmpty, let value = event["cwd"] as? String { cwd = value }
                    if prompt.isEmpty, event["type"] as? String == "user",
                       let message = event["message"] as? [String: Any], let content = message["content"] as? String,
                       !content.hasPrefix("<") {
                        prompt = String(content.prefix(400))
                    }
                    if !cwd.isEmpty, !prompt.isEmpty { break }
                }
                guard !cwd.isEmpty, !prompt.isEmpty || !summary.isEmpty else { continue }
                let name = summary.isEmpty ? String(prompt.prefix(60)) : summary
                sessions.append(RoutingSession(id: (file as NSString).deletingPathExtension, tool: .claude, cwd: cwd,
                                               projectPath: "", name: name, text: "\(summary). \(prompt)",
                                               updated: modified, running: false))
            }
        }
        _ = projects
        return sessions
    }

    /// `~/.codex/sessions/YYYY/MM/DD/rollout-…-<id>.jsonl`: meta first, then events.
    private static func codexSessions(since: Date, now: Date) -> [RoutingSession] {
        let root = RoutingSources.home + "/.codex/sessions"
        let fm = FileManager.default
        var sessions: [RoutingSession] = []
        var day = since
        let calendar = Calendar(identifier: .gregorian)
        while day <= now {
            let parts = calendar.dateComponents([.year, .month, .day], from: day)
            let folder = String(format: "%@/%04d/%02d/%02d", root, parts.year ?? 0, parts.month ?? 0, parts.day ?? 0)
            for file in (try? fm.contentsOfDirectory(atPath: folder)) ?? [] where file.hasSuffix(".jsonl") {
                let path = folder + "/" + file
                guard let head = readHead(path, bytes: 200_000) else { continue }
                var id = "", cwd = "", prompt = ""
                for line in head.split(separator: "\n") {
                    guard let data = line.data(using: .utf8),
                          let event = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
                          let payload = event["payload"] as? [String: Any] else { continue }
                    if event["type"] as? String == "session_meta" {
                        id = payload["id"] as? String ?? ""
                        cwd = payload["cwd"] as? String ?? ""
                    } else if payload["type"] as? String == "user_message", let message = payload["message"] as? String {
                        prompt = String(message.prefix(400))
                        break
                    }
                }
                guard !id.isEmpty, !cwd.isEmpty, !prompt.isEmpty else { continue }
                sessions.append(RoutingSession(id: id, tool: .codex, cwd: cwd, projectPath: "",
                                               name: String(prompt.prefix(60)), text: prompt,
                                               updated: modificationDate(path) ?? day, running: false))
            }
            day = day.addingTimeInterval(86_400)
        }
        return sessions
    }

    // MARK: Helpers

    static func readHead(_ path: String, bytes: Int) -> String? {
        guard let handle = FileHandle(forReadingAtPath: path) else { return nil }
        defer { try? handle.close() }
        guard let data = try? handle.read(upToCount: bytes) else { return nil }
        return String(decoding: data, as: UTF8.self)
    }

    private static func modificationDate(_ path: String) -> Date? {
        (try? FileManager.default.attributesOfItem(atPath: path))?[.modificationDate] as? Date
    }

    private static func simpleYAML(_ text: String) -> [String: String] {
        var fields: [String: String] = [:]
        for line in text.split(separator: "\n") {
            guard let colon = line.firstIndex(of: ":"), !line.hasPrefix(" ") else { continue }
            let key = line[..<colon].trimmingCharacters(in: .whitespaces)
            var value = line[line.index(after: colon)...].trimmingCharacters(in: .whitespaces)
            if value.count >= 2, value.hasPrefix("\""), value.hasSuffix("\"") { value = String(value.dropFirst().dropLast()) }
            fields[key] = value
        }
        return fields
    }

    nonisolated(unsafe) private static let isoFormatter: ISO8601DateFormatter = {
        let formatter = ISO8601DateFormatter()
        formatter.formatOptions = [.withInternetDateTime, .withFractionalSeconds]
        return formatter
    }()

    private static func isoDate(_ text: String) -> Date? {
        isoFormatter.date(from: text) ?? ISO8601DateFormatter().date(from: text)
    }

    /// Whether a process with this PID exists (the lock outlives a crash).
    static func processIsRunning(_ pid: Int) -> Bool {
        var info = kinfo_proc()
        var size = MemoryLayout<kinfo_proc>.stride
        var mib: [Int32] = [CTL_KERN, KERN_PROC, KERN_PROC_PID, Int32(pid)]
        guard sysctl(&mib, 4, &info, &size, nil, 0) == 0 else { return false }
        return size > 0 && info.kp_proc.p_pid == Int32(pid)
    }

    /// The terminal device a process writes to ("/dev/ttys004"), for bringing its window forward.
    static func terminalDevice(of pid: Int) -> String? {
        var info = kinfo_proc()
        var size = MemoryLayout<kinfo_proc>.stride
        var mib: [Int32] = [CTL_KERN, KERN_PROC, KERN_PROC_PID, Int32(pid)]
        guard sysctl(&mib, 4, &info, &size, nil, 0) == 0, size > 0 else { return nil }
        let device = info.kp_eproc.e_tdev
        guard device != -1, let name = devname(device, S_IFCHR) else { return nil }
        return "/dev/" + String(cString: name)
    }

    /// The PID holding a Copilot session open, from its `inuse.<pid>.lock`.
    static func copilotSessionPID(_ id: String) -> Int? {
        let folder = RoutingSources.home + "/.copilot/session-state/" + id
        for entry in (try? FileManager.default.contentsOfDirectory(atPath: folder)) ?? []
        where entry.hasPrefix("inuse.") && entry.hasSuffix(".lock") {
            if let pid = Int(entry.dropFirst(6).dropLast(5)), processIsRunning(pid) { return pid }
        }
        return nil
    }
}

/// Text handling shared by the index and the router.
enum RoutingText {
    /// Folder names that say nothing about a project.
    static let genericFolders: Set<String> = [
        "assets", "docs", "doc", "src", "source", "sources", "test", "tests", "scripts", "tools", "lib", "libs",
        "images", "resources", "public", "config", "data", "examples", "example", "licenses", "certs", "files",
        "output", "results", "archive", "templates", "shared", "common", "utils", "models", "preview", "static",
        "fixtures", "dist", "packages", "include", "firmware", "device", "app", "apps", "web", "site", "notes",
        "test results", "media", "fonts", "icons",
    ]

    /// Lowercased, without accents; "ß" → "ss".
    static func normalized(_ text: String) -> String {
        text.folding(options: [.caseInsensitive, .diacriticInsensitive], locale: nil)
            .replacingOccurrences(of: "ß", with: "ss")
            .trimmingCharacters(in: .whitespacesAndNewlines)
    }

    /// "Ideas-Recorder" or "RoomBlender_iOS" → "ideas recorder", "room blender ios".
    static func spacedWords(_ name: String) -> String {
        var out = ""
        var previous: Character?
        for char in name {
            if char == "-" || char == "_" || char == "." || char == " " {
                out += " "
            } else {
                if char.isUppercase, let previous, previous.isLowercase { out += " " }
                out.append(char)
            }
            previous = char
        }
        return normalized(out).split(separator: " ").joined(separator: " ")
    }

    /// Words of the text, normalized; the stopwords of English and German dropped.
    static func words(_ text: String) -> [String] {
        normalized(text)
            .split { !$0.isLetter && !$0.isNumber }
            .map(String.init)
            .filter { $0.count >= 3 && !stopwords.contains($0) }
    }

    /// The most frequent content words, for a project's or session's profile.
    static func keywords(_ text: String, limit: Int) -> [String] {
        var counts: [String: Int] = [:]
        for word in words(text) where word.count >= 4 { counts[word, default: 0] += 1 }
        return counts.sorted { $0.value == $1.value ? $0.key < $1.key : $0.value > $1.value }
            .prefix(limit).map(\.key)
    }

    /// Whole-word, whole-phrase occurrence ("recorder" in "the recorder's hero", not in "recorders").
    static func contains(_ phrase: String, in normalizedText: String) -> Bool {
        var searchRange = normalizedText.startIndex..<normalizedText.endIndex
        while let range = normalizedText.range(of: phrase, range: searchRange) {
            let before = range.lowerBound == normalizedText.startIndex
                || !(normalizedText[normalizedText.index(before: range.lowerBound)].isLetter)
            let after = range.upperBound == normalizedText.endIndex
                || !(normalizedText[range.upperBound].isLetter)
                || (normalizedText[range.upperBound] == "s" && phrase.count >= 5
                    && (normalizedText.index(after: range.upperBound) == normalizedText.endIndex
                        || !normalizedText[normalizedText.index(after: range.upperBound)].isLetter))
            if before && after { return true }
            searchRange = range.upperBound..<normalizedText.endIndex
        }
        return false
    }

    static let stopwords: Set<String> = [
        // English
        "the", "and", "for", "are", "but", "not", "you", "all", "any", "can", "had", "her", "was", "one", "our",
        "out", "has", "have", "him", "his", "how", "its", "may", "new", "now", "old", "see", "two", "way", "who",
        "did", "get", "let", "put", "say", "she", "too", "use", "that", "this", "with", "from", "they", "will",
        "would", "there", "their", "what", "about", "which", "when", "make", "like", "just", "into", "than",
        "them", "then", "some", "could", "other", "more", "also", "only", "very", "should", "want", "need",
        "maybe", "think", "really", "something", "thing", "things", "okay", "yeah", "well", "kind", "sort",
        "going", "know", "right", "here", "where", "these", "those", "being", "been", "were", "does", "doing",
        "because", "while", "still", "even", "much", "many", "each", "every", "after", "before", "over",
        "under", "again", "once", "same", "both", "such", "own", "most", "your", "yours", "mine", "it's",
        "i'm", "don't", "let's", "that's", "there's", "gonna", "actually", "basically", "little", "bit",
        // German
        "der", "die", "das", "und", "ist", "ich", "nicht", "sie", "mit", "sich", "des", "auf", "für", "fur",
        "ein", "eine", "einen", "einem", "einer", "dem", "den", "von", "zu", "auch", "als", "wie", "noch",
        "nach", "aus", "bei", "wir", "was", "wenn", "dann", "oder", "aber", "mal", "schon", "jetzt", "hier",
        "da", "ja", "nein", "doch", "nur", "so", "mir", "mich", "dich", "dir", "uns", "euch", "ihr", "ihm",
        "ihn", "sein", "seine", "habe", "hat", "haben", "wird", "werden", "kann", "konnen", "muss", "mussen",
        "soll", "sollte", "ware", "eigentlich", "vielleicht", "also", "genau", "einfach", "irgendwie", "halt",
        "dass", "weil", "denn", "durch", "uber", "unter", "vor", "zum", "zur", "beim", "im", "am", "um",
    ]
}

extension String {
    /// FNV-1a: stable across launches, unlike `hashValue`.
    var stableHash: UInt64 {
        var hash: UInt64 = 0xcbf29ce484222325
        for byte in utf8 { hash = (hash ^ UInt64(byte)) &* 0x100000001b3 }
        return hash
    }
}
#endif
