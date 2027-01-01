import CoreBluetooth
import Foundation

// The app's own model with two simulated Recorders at once. Both have notes with the SAME
// numbers and the SAME times but other contents: whatever gets mixed up shows here.
// Invented notes, this computer only, a temporary library and preferences of its own.
//
// Build the server first (Device/Firmware: tools/validate.py test), then here:
// xcrun swiftc -parse-as-library -swift-version 6 -enable-upcoming-feature NonisolatedNonsendingByDefault \
//   -enable-upcoming-feature InferIsolatedConformances tests/SeveralRecordersSmoke.swift \
//   $(ls Ideas/*.swift | grep -vE 'MyApp|ContentView|WiFiSetupSheet|VisualLabView|SelfEdit') \
//   -o /tmp/Several && /tmp/Several ../../Device/Firmware/build-host/contract_server

/// ContentView needs the app's pictures and stays out; one view compiled along asks for this.
enum DetailLayout { static let titleTop: CGFloat = 0 }

nonisolated(unsafe) var failures = 0
func check(_ ok: Bool, _ what: String) { print(ok ? "ok    \(what)" : "FAIL  \(what)"); if !ok { failures += 1 } }

/// One Recorder: the firmware's own servers as a program.
@MainActor final class Server {
    let process = Process(), input = Pipe(), output = Pipe(), name: String
    private(set) var http = 0, ble = 0
    var address: String { "127.0.0.1:\(http)" }
    init(_ path: String, _ name: String) throws {
        self.name = name
        process.executableURL = URL(fileURLWithPath: realpath(path, nil).map { String(cString: $0) } ?? path)
        process.arguments = ["0", "0", name]
        process.standardInput = input
        process.standardOutput = output
        try process.run()
        let ready = line().split(separator: " ")
        precondition(ready.first == "ready", "The server did not start")
        http = Int(ready[1])!; ble = Int(ready[2])!
    }
    private func line() -> String {
        var text = Data()
        while let byte = try? output.fileHandleForReading.read(upToCount: 1), !byte.isEmpty, byte != Data("\n".utf8) { text += byte }
        return String(decoding: text, as: UTF8.self)
    }
    @discardableResult func callAsFunction(_ command: String) -> String {
        input.fileHandleForWriting.write(Data((command + "\n").utf8))
        let answer = line()
        precondition(answer.hasPrefix("ok"), "\(command): \(answer)")
        return String(answer.dropFirst(3))
    }
    func end() { try? input.fileHandleForWriting.close(); process.waitUntilExit() }
}

/// The paired deletion link over the simulated radio (Device/Firmware/tests/contract/LINK.md).
final class SimulatedLink: NoteTransport {
    private let fd: Int32
    private var waiting: [Data] = []
    init(_ server: Server) {
        fd = socket(AF_INET, SOCK_STREAM, 0)
        var limit = timeval(tv_sec: 15, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, socklen_t(MemoryLayout<timeval>.size))
        var to = sockaddr_in()
        to.sin_family = sa_family_t(AF_INET); to.sin_port = in_port_t(server.ble).bigEndian; to.sin_addr.s_addr = inet_addr("127.0.0.1")
        let ok = withUnsafePointer(to: &to) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) } }
        precondition(ok == 0, "No Bluetooth link")
        send("I", Data(server.name.utf8)); _ = answer("E")
        send("M", Data([185, 0])); _ = answer("m")
        server("connect on")
        send("P", Data([1])); precondition(answer("p").first == 0, "not paired"); _ = answer("E")
        server("connect off")
        send("C", Data([Self.short(BluetoothNoteTransfer.data), 1])); precondition(answer("c").last == 0, "not listening")
    }
    deinit { close(fd) }
    private static func short(_ id: CBUUID) -> UInt8 { [UInt8](id.data)[3] }
    private func send(_ kind: Character, _ rest: Data) {
        let frame = Data([kind.asciiValue!, UInt8(rest.count & 255), UInt8(rest.count >> 8)]) + rest
        _ = frame.withUnsafeBytes { Darwin.send(fd, $0.baseAddress!, frame.count, 0) }
    }
    private func take(_ count: Int) -> Data {
        var data = Data(), buffer = [UInt8](repeating: 0, count: max(count, 1))
        while data.count < count {
            let got = recv(fd, &buffer, count - data.count, 0)
            precondition(got > 0, "The link was lost or silent for 15 s")
            data += buffer[0..<got]
        }
        return data
    }
    private func frame() -> (UInt8, Data) { let head = [UInt8](take(3)); return (head[0], take(Int(head[1]) | Int(head[2]) << 8)) }
    private func answer(_ kind: Character) -> Data {
        while true { let f = frame(); if f.0 == kind.asciiValue! { return f.1 }; if f.0 == UInt8(ascii: "N") { waiting.append(f.1) } }
    }
    func open() async throws {}
    func request(_ command: Data, progress: ((Int, Int) -> Void)?) async throws -> BluetoothNoteTransfer.Receiver {
        send("W", Data([Self.short(BluetoothNoteTransfer.control)]) + command); _ = answer("w")
        var receiver = BluetoothNoteTransfer.Receiver()
        while true {
            let next = waiting.isEmpty ? answer("N") : waiting.removeFirst()
            guard next.first == Self.short(BluetoothNoteTransfer.data) else { continue }
            switch receiver.feed(Data(next.dropFirst())) {
            case .finished: return receiver
            case .failed(.recorder(let reason)): throw BluetoothNoteLink.Failure.recorder(reason)
            case .failed: throw BluetoothNoteLink.Failure.incomplete
            default: continue
            }
        }
    }
}

@main struct SeveralRecordersSmoke {
    @MainActor static func main() async throws {
        setbuf(stdout, nil)
        let folder = FileManager.default.temporaryDirectory.appending(component: "Several-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: folder) }
        let suite = "SeveralRecordersSmoke-\(UUID().uuidString)"
        let defaults = UserDefaults(suiteName: suite)!
        defer { defaults.removePersistentDomain(forName: suite) }
        func model(_ name: String) -> NotesModel { NotesModel(folder: folder.appending(component: name), defaults: defaults, processes: false) }
        func size(_ url: URL?) -> Int { url.flatMap { try? Data(contentsOf: $0).count } ?? 0 }

        let a = try Server(CommandLine.arguments[1], "Ideas Recorder AAAA"), b = try Server(CommandLine.arguments[1], "Ideas Recorder BBBB")
        // The same numbers and times, other lengths; A has one more.
        for n in 1...3 { a("add \(n) \(1893553445 + n * 60) 1600 full"); b("add \(n) \(1893553445 + n * 60) 4800 full") }
        a("add 4 1893554445 1600 full")
        a("screenshot screenshot-0001-20300102-0405-notes.png 3000"); b("screenshot screenshot-0001-20300102-0405-notes.png 3000")

        print("== Two Recorders over Wi‑Fi, by turns")
        let m = model("wifi")
        for _ in 1...2 { await m.sync(a.name, from: a.address); await m.sync(b.name, from: b.address) }
        check(m.errorMessage == nil, "no error: \(m.errorMessage ?? "")")
        check(m.notes(of: a.name).map(\.number) == [4, 3, 2, 1] && m.notes(of: b.name).map(\.number) == [3, 2, 1], "each has its own notes, in its own order")
        check(m.notes.count == 7 && Set(m.notes.map(\.id)).count == 7, "nothing twice, nothing missing")
        check(m.notes.allSatisfy(\.onRecorder), "syncing one doesn't mark the other's notes as gone")
        let sizes = { (r: String) in Set(m.notes(of: r).map { size(m.localAudio(for: $0)) }) }
        check(sizes(a.name).count == 1 && sizes(b.name).count == 1 && sizes(a.name).isDisjoint(with: sizes(b.name)), "each note has the audio of its own Recorder: \(sizes(a.name)) and \(sizes(b.name)) bytes")
        check(m.screenshots[a.name]?.count == 1 && m.screenshots[b.name]?.count == 1 && m.screenshots[a.name] != m.screenshots[b.name], "a screenshot with the same name is kept for each")
        check(m.book[a.name]?.device?.name == a.name && m.book[b.name]?.device?.name == b.name, "each has its own details")

        let liveWiFi = m.wifiReading(for: a.name, at: a.address)
        check(liveWiFi?.current(at: .now) != nil, "a verified Wi-Fi reading is current for the responding address")
        check(liveWiFi.flatMap { $0.current(at: $0.time.addingTimeInterval(120)) } == nil,
              "an old Wi-Fi reading cannot mark a network as connected")
        check(m.wifiReading(for: a.name, at: nil) == nil && m.wifiReading(for: a.name, at: b.address) == nil,
              "a missing or different address cannot show a current Wi-Fi reading")

        print("== Addresses that moved")
        let before = m.notes
        await m.sync(a.name, from: b.address, quiet: true)
        check(m.notes == before && m.syncProblems[a.name] != nil, "B answers at A's address: nothing is synced. \(m.syncProblems[a.name]?.reason ?? "")")
        check(m.syncProblems[a.name]?.title == "Wi-Fi sync failed" && m.syncProblems[a.name]?.mayNeedSameNetwork == false,
              "a wrong Recorder is identified as a Wi-Fi failure without guessing a network mismatch")
        m.recordSyncProblem(URLError(.cannotConnectToHost), for: a.name)
        check(m.syncProblems[a.name]?.mayNeedSameNetwork == true, "an unreachable Recorder gets local-network guidance")
        check(m.wifiReading(for: a.name, at: a.address) == nil && m.book[a.name]?.device != nil,
              "a failed connection clears live Wi-Fi status while keeping saved details")
        let refused = await m.saveWiFi(ssid: "Only For A", password: "invented-password", on: a.name, at: b.address)
        check(refused != nil && b("holds invented-password") == "no", "a password for A doesn't reach B")
        let keyRefused = await m.saveOpenAIKey("sk-invented-QWXZKVJP-9876543210-wxyz", on: a.name, at: b.address)
        check(keyRefused != nil && b("holds sk-invented-QWXZKVJP-9876543210-wxyz") == "no", "an API key for A doesn't reach B")

        print("== One API key for all Recorders")
        let shared = "sk-invented-SHARED-1234567890-abcd"
        let keySaved = await m.saveOpenAIKey(shared, on: a.name, at: a.address)
        check(keySaved == nil && a("holds \(shared)") == "yes" && b("holds \(shared)") == "no", "the key is saved on A only: \(keySaved ?? "")")
        await m.refreshDevice(b.name, from: b.address)
        check(b("holds \(shared)") == "yes" && m.book[b.name]?.device?.openai?.hint == "abcd", "B gets the same key once Ideas reads it")
        await m.removeOpenAIKey(on: b.name, at: b.address)
        await m.refreshDevice(b.name, from: b.address)
        check(b("holds \(shared)") == "no" && m.book[b.name]?.device?.openai?.configured == false, "removed on B, it doesn't come back")
        check(a("holds \(shared)") == "yes", "A keeps its key")

        print("== Deleting")
        m.markForDeletion(m.notes(of: a.name).first { $0.number == 2 }!.id)
        check(m.pendingDeletions(of: a.name) == 1 && m.pendingDeletions(of: b.name) == 0, "the deletion waits for A only")
        await m.sync(b.name, from: b.address, link: SimulatedLink(b))
        check(m.notes(of: b.name).count == 3 && m.pendingDeletions(of: a.name) == 1, "syncing B deletes nothing, though it has the same number and time")
        await m.sync(a.name, from: b.address, quiet: true, link: SimulatedLink(a))
        check(m.pendingDeletions(of: a.name) == 1, "deletion waits for the right Recorder over Wi-Fi")
        await m.sync(a.name, from: a.address)
        check(m.pendingDeletions(of: a.name) == 1, "deletion waits for the paired Bluetooth authorization link")
        await m.sync(a.name, from: a.address, link: SimulatedLink(a))
        check(m.notes(of: a.name).map(\.number) == [4, 3, 1] && m.notes(of: b.name).map(\.number) == [3, 2, 1], "syncing A deletes its note, and only that")
        let left = try await RecorderClient(address: try RecorderAddress(b.address)).notes().map(\.num)
        check(left == [3, 2, 1], "B itself still has all its notes")

        print("== Names")
        m.rename(a.name, to: "  Kitchen  ")
        check(m.book.name(of: a.name) == "Kitchen" && m.notes(of: a.name).count == 3, "renamed; its notes stay")
        m.rename(b.name, to: "kitchen")
        check(m.book.name(of: b.name) == b.name && m.errorMessage != nil, "the same name twice is refused: \(m.errorMessage ?? "")")
        await m.sync(a.name, from: a.address)
        let later = model("wifi")
        check(later.book.name(of: a.name) == "Kitchen" && later.notes(of: a.name).count == 3 && later.notes(of: b.name).count == 3, "after a sync and a restart all is as before")
        later.rename(a.name, to: "")
        check(later.book.name(of: a.name) == a.name, "an empty name brings back its own")

        print("== A library from the version for one Recorder")
        let old = folder.appending(component: "old")
        func made(_ n: Int, _ created: String, _ on: Bool) -> LibraryNote { LibraryNote(id: UUID(), number: n, createdUTC: created, transcript: "Old \(n)", onRecorder: on) }
        let olds = [made(9, "2029-05-05T05:05:05Z", true), made(3, "", true), made(2, "2029-04-05T05:05:05Z", false), made(1, "2030-01-02T03:05:05Z", true)]
        try NoteLibrary(folder: old).save(olds)
        let screens = old.appending(component: "Screenshots")
        try FileManager.default.createDirectory(at: screens, withIntermediateDirectories: true)
        try Data("invented".utf8).write(to: screens.appending(component: "screenshot-0001-20290102-0405-notes.png"))
        let details = try JSONSerialization.data(withJSONObject: ["name": "Ideas Recorder OLD1", "storage": ["total": 10, "used": 1], "wifi": ["saved": []]])
        defaults.set(details, forKey: "recorderDevice"); defaults.set(Date.now, forKey: "recorderDeviceRead")
        let o = model("old")
        check(o.notes == olds && o.notes(of: "Ideas Recorder OLD1").count == 4 && o.screenshots["Ideas Recorder OLD1"]?.count == 1, "all notes and screenshots belong to the Recorder known then")
        check(FileManager.default.fileExists(atPath: old.appending(component: "library-before-several-recorders.json").path), "the old note list is kept as a copy")
        await o.sync(b.name, from: b.address)
        check(o.notes(of: b.name).map(\.number) == [3, 2, 1], "a new Recorder starts with its own notes only")
        check(o.notes(of: b.name).last?.id == olds[3].id, "an older note that B really lists, to the second, is recognized as B's")
        let kept = o.notes(of: "Ideas Recorder OLD1")
        check(kept == Array(olds.prefix(3)), "all others stay unchanged with the old Recorder, also the one without a date")
        check(o.screenshots["Ideas Recorder OLD1"]?.count == 1 && o.screenshots[b.name]?.count == 1, "screenshots stay apart")

        try Data("broken".utf8).write(to: RecorderBook.file(in: old))
        let broken = model("old"), saved = try Data(contentsOf: old.appending(component: "library.json"))
        await broken.sync(a.name, from: a.address)
        let after = try Data(contentsOf: old.appending(component: "library.json"))
        check(broken.errorMessage != nil && saved == after, "an unreadable list of Recorders: nothing syncs, nothing is overwritten")

        print("== What saving a key or network says")
        let worked = await saveProblem({ nil }, offline: "offline"), reason = await saveProblem({ "refused" }, offline: "offline")
        let away = await saveProblem(nil, offline: "offline")
        check(worked == nil && reason == "refused" && away == "offline", "no problem once saved, the Recorder's own reason, or that it is away")

        print("== Whose turn")
        var turns = SyncSchedule()
        let start = Date.now
        let both = [SyncSchedule.Target(recorder: "A", address: "1"), .init(recorder: "B", address: "2")]
        check(turns.next(both, now: start)?.recorder == "A" && turns.next(both, now: start + 1)?.recorder == "B",
              "each Recorder with a Wi-Fi address gets a turn")
        check(turns.next([], now: start + 9) == nil, "no Recorder can sync without a Wi-Fi target")
        check(turns.next(both, now: start + 500)?.recorder == "A" && turns.next(both, now: start + 501)?.recorder == "B",
              "after one long sync both get a turn, the longest waiting first")
        let marked = [SyncSchedule.Target(recorder: "A", address: "1", canDelete: true)]
        check(turns.next(marked, now: start + 510)?.recorder == "A" && turns.next(marked, now: start + 511) == nil,
              "a deletion goes at once, but isn't repeated every second")
        a.end(); b.end()
        print(failures == 0 ? "All passed" : "\(failures) failed"); exit(failures == 0 ? 0 : 1)
    }
}
