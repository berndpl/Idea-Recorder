import CoreBluetooth
import Foundation

// The app's own client, library, Bluetooth decoder and Wi‑Fi setup against the
// firmware's own servers, with invented notes, on this computer only. The
// Bluetooth radio is a local socket (Device/Firmware/tests/contract/LINK.md);
// CoreBluetooth, pairing by the system and Bonjour need a real Recorder.
//
// KNOWN lines are gaps we know of; when one is closed, turn it into a check.
//
// Build the server first (Device/Firmware: tools/validate.py test), then here:
// xcrun swiftc -parse-as-library tests/FirmwareSmoke.swift Ideas/{RecorderCore,NoteActions,NoteRoute,Reflection,VoiceAddOn,BluetoothNoteTransfer,RecorderWiFiSetup,RecorderPresence,RecorderBook,WiredRecorder}.swift \
//   -o /tmp/FirmwareSmoke && /tmp/FirmwareSmoke ../../Device/Firmware/build-host/{contract_server,recorder_sim}
//
// recorder_sim is the whole firmware; its USB cable is a pseudo terminal, so no real serial port is opened.

nonisolated(unsafe) var failures = 0
func check(_ ok: Bool, _ what: String) { print(ok ? "ok    \(what)" : "FAIL  \(what)"); if !ok { failures += 1 } }
func known(_ gap: Bool, _ what: String) { print(gap ? "KNOWN \(what)" : "GONE  \(what)") }

/// The firmware's servers as a program: one command per line, one answer each.
final class Firmware {
    let process = Process(), input = Pipe(), output = Pipe()
    private(set) var http = 0, ble = 0
    init(_ path: String) throws {
        process.executableURL = URL(fileURLWithPath: realpath(path, nil).map { String(cString: $0) } ?? path)
        process.standardInput = input
        process.standardOutput = output
        try process.run()
        let ready = line().split(separator: " ")
        precondition(ready.first == "ready", "The server did not start")
        http = Int(ready[1])!; ble = Int(ready[2])!
    }
    private func line() -> String {
        var text = Data()
        while let byte = try? output.fileHandleForReading.read(upToCount: 1), byte != Data("\n".utf8) { text += byte }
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

/// The whole simulated Recorder, with a pseudo terminal as its USB cable.
final class WholeRecorder {
    let process = Process(), input = Pipe(), output = Pipe()
    private(set) var ble = 0, cable = ""
    init(_ path: String) throws {
        process.executableURL = URL(fileURLWithPath: realpath(path, nil).map { String(cString: $0) } ?? path)
        process.arguments = ["--no-window", "--script", "-", "--notes", "3", "--ble"]
        process.standardInput = input
        process.standardOutput = output
        try process.run()
        func line() -> [String] {
            var text = Data()
            while let byte = try? output.fileHandleForReading.read(upToCount: 1), !byte.isEmpty, byte != Data("\n".utf8) { text += byte }
            return String(decoding: text, as: UTF8.self).split(separator: " ").map(String.init)
        }
        let first = line(), second = line()
        precondition(first.first == "terminal" && second.first == "bluetooth", "The simulator did not start: \(first) \(second)")
        cable = first[1]; ble = Int(second[1])!
    }
    func end() { try? input.fileHandleForWriting.close(); process.waitUntilExit() }
}

/// One phone near the Recorder.
final class Phone {
    typealias Transfer = BluetoothNoteTransfer
    private let fd: Int32
    private var waiting: [(UInt8, Data)] = []
    private(set) var name = ""
    init(port: Int, mtu: Int = 185) {
        fd = socket(AF_INET, SOCK_STREAM, 0)
        var limit = timeval(tv_sec: 15, tv_usec: 0)
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, socklen_t(MemoryLayout<timeval>.size))
        var to = sockaddr_in()
        to.sin_family = sa_family_t(AF_INET); to.sin_port = in_port_t(port).bigEndian; to.sin_addr.s_addr = inet_addr("127.0.0.1")
        let ok = withUnsafePointer(to: &to) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) { connect(fd, $0, socklen_t(MemoryLayout<sockaddr_in>.size)) } }
        precondition(ok == 0, "No Bluetooth link")
        send("I", Data("probe".utf8)); _ = answer("E")
        send("M", Data([UInt8(mtu & 255), UInt8(mtu >> 8)])); _ = answer("m")
    }
    func send(_ kind: Character, _ rest: Data) {
        let frame = Data([kind.asciiValue!, UInt8(rest.count & 255), UInt8(rest.count >> 8)]) + rest
        _ = frame.withUnsafeBytes { Darwin.send(fd, $0.baseAddress!, frame.count, 0) }
    }
    private func take(_ count: Int) -> Data {
        var data = Data()
        var buffer = [UInt8](repeating: 0, count: max(count, 1))
        while data.count < count {
            let got = recv(fd, &buffer, count - data.count, 0)
            precondition(got > 0, "The link was lost or silent for 15 s")
            data += buffer[0..<got]
        }
        return data
    }
    private func frame() -> (UInt8, Data) {
        let head = [UInt8](take(3))
        let rest = take(Int(head[1]) | Int(head[2]) << 8)
        if head[0] == UInt8(ascii: "A") { name = String(decoding: rest.dropFirst(), as: UTF8.self) }
        return (head[0], Data(rest))
    }
    func answer(_ kind: Character) -> Data {
        while true { let f = frame(); if f.0 == kind.asciiValue! { return f.1 }; if f.0 == UInt8(ascii: "N") { waiting.append(f) } }
    }
    func notification(_ from: CBUUID) -> Data {
        let id = Self.short(from)
        if let at = waiting.firstIndex(where: { $0.1.first == id }) { return Data(waiting.remove(at: at).1.dropFirst()) }
        while true { let f = frame(); if f.0 == UInt8(ascii: "N") { if f.1.first == id { return Data(f.1.dropFirst()) }; waiting.append(f) } }
    }
    /// The last byte of the first group: "C3CFF7AD-…" → 0xAD.
    static func short(_ id: CBUUID) -> UInt8 { [UInt8](id.data)[3] }
    func write(_ to: CBUUID, _ value: Data) -> UInt8 { send("W", Data([Self.short(to)]) + value); return [UInt8](answer("w"))[1] }
    func read(_ from: CBUUID) -> (status: UInt8, value: Data) {
        send("R", Data([Self.short(from)])); let a = answer("r"); return ([UInt8](a)[1], Data(a.dropFirst(2)))
    }
    func listen(_ to: CBUUID) -> UInt8 { send("C", Data([Self.short(to), 1])); return [UInt8](answer("c"))[1] }
    func pair() -> UInt8 { send("P", Data([1])); let r = [UInt8](answer("p"))[0]; if r == 0 { _ = answer("E") }; return r }

    /// As `BluetoothNoteLink.request`: feeds the app's own receiver.
    func request(_ command: Data) -> Result<Transfer.Receiver, Transfer.TransferError> {
        _ = write(Transfer.control, command)
        var receiver = Transfer.Receiver()
        while true {
            switch receiver.feed(notification(Transfer.data)) {
            case .finished: return .success(receiver)
            case .failed(let error): return .failure(error)
            default: continue
            }
        }
    }
    deinit { close(fd) }
}

@main struct FirmwareSmoke {
    @MainActor static func main() async throws {
        setbuf(stdout, nil)
        let firmware = try Firmware(CommandLine.arguments[1])
        let folder = FileManager.default.temporaryDirectory.appending(component: "FirmwareSmoke-\(UUID().uuidString)")
        defer { try? FileManager.default.removeItem(at: folder) }
        let client = RecorderClient(address: try RecorderAddress("127.0.0.1:\(firmware.http)"))
        func library(_ name: String) -> NoteLibrary { NoteLibrary(folder: folder.appending(component: name)) }

        print("== Wi‑Fi")
        firmware("notes 120 full"); firmware("online on")
        let first = library("first")
        let notes = try await first.sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: [])
        check(notes.count == 120 && notes.map(\.number) == (1...120).reversed().map { $0 * 2 }, "120 notes over three pages, newest first")
        check(notes.allSatisfy { $0.created != nil && $0.transcript != nil }, "every note has its date and transcript")
        check(notes.allSatisfy { $0.insights?.fromRecorder == true && $0.classification?.fromRecorder == true && $0.recorderReflection != nil }, "insights, category and reflection are taken over")
        check(notes.allSatisfy { $0.insights?.visualMark?.isValid == true }, "the topic drawing is valid for the app")
        check(notes.allSatisfy { $0.formattedTranscript != nil }, "formatted text arrives")
        let again = try await first.sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: notes)
        check(again.map(\.id) == notes.map(\.id), "a second sync makes no copies")

        try await client.downloadAudio(for: 240, to: folder.appending(component: "a.wav"))
        check(true, "the original recording downloads as WAV")
        do { try await client.downloadCompactAudio(for: 240, to: folder.appending(component: "a.mp3")); check(false, "without MP3: 404") }
        catch RecorderError.httpStatus(404) { check(true, "without MP3 the app is told 404 and uses the WAV") }
        firmware("compact 240")
        try await client.downloadCompactAudio(for: 240, to: folder.appending(component: "a.mp3"))
        check(true, "an MP3 copy downloads when there is one")
        firmware("screenshot screenshot-0001-20300102-0405-notes.png 3000")
        let shots = try await first.syncScreenshots(with: client, of: "Ideas Recorder Test", legacy: nil), shotsAgain = try await first.syncScreenshots(with: client, of: "Ideas Recorder Test", legacy: nil)
        check(shots == 1 && shotsAgain == 0, "a screenshot comes once")

        var device = try await client.device()
        check(device.name.hasPrefix("Ideas Recorder"), "device details are understood; the name fits")
        check(device.radio?.stations.isEmpty == false && device.storage.total > 0, "storage and radio stations are listed")
        for perspective in ReflectionPerspective.all {
            try await client.setReflectionPerspective(perspective.id)
            device = try await client.device()
            check(device.reflection?.perspective == perspective.id, "reflection style \(perspective.id) is kept")
        }
        try await client.setRadioStation(1)
        device = try await client.device()
        check(device.radio?.station == 1, "the radio station is kept")
        try await client.saveWiFi(ssid: "Café & Co + 1=2", password: "p&ss=w+rd %20")
        device = try await client.device()
        check(device.wifi.saved.contains("Café & Co + 1=2"), "a network with special characters is saved")
        check(firmware("holds p&ss=w+rd %20") == "yes", "its password arrives unchanged")
        try await client.removeWiFi(ssid: "Café & Co + 1=2")
        do { try await client.removeWiFi(ssid: "Example Net"); check(false, "the last network stays") }
        catch RecorderError.message(let text) { check(true, "the last network stays, the app shows: \(text)") }
        do { try await client.saveOpenAIKey("nonsense"); check(false, "a wrong key is refused") }
        catch RecorderError.message(let text) { check(true, "a wrong key is refused, the app shows: \(text)") }
        try await client.saveOpenAIKey("sk-invented-QWXZKVJP-9876543210-wxyz")
        device = try await client.device()
        check(device.openai?.configured == true && device.openai?.hint == "wxyz", "a key is saved; only its end is shown")

        firmware("online off"); firmware("notes 1 minimal")
        let plain = try await library("plain").sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: [])
        check(plain[0].recorderMakesInsights != true && plain[0].canMakeLocalInsights, "online processing off: the app doesn't wait for insights")

        print("== A Recorder that starts again at 1, with an older library in the app")
        func old(_ number: Int) -> LibraryNote {
            LibraryNote(id: UUID(), number: number, createdUTC: "2029-05-05T05:05:05Z", transcript: "Old note \(number)", onRecorder: true)
        }
        firmware("notes 0 minimal"); firmware("add 1 1893553445 1600 minimal")
        var merged = try await library("m1").sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: [old(2), old(1)])
        check(merged.count == 3 && merged.filter(\.onRecorder).count == 1, "a new note with a date is added beside the old ones")
        firmware("notes 0 minimal"); firmware("add 1 0 1600 minimal")
        let olds = [old(2), old(1)]
        merged = try await library("m2").sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: olds)
        known(!merged.contains { note in !olds.contains { $0.id == note.id } }, "a new note WITHOUT a date is hidden behind the old note with its number")
        firmware("notes 0 minimal")
        let emptied = try await library("m3").sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: olds)
        firmware("add 1 0 1600 minimal")
        merged = try await library("m3").sync(with: client, of: "Ideas Recorder Test", legacy: "Ideas Recorder Test", previous: emptied)
        check(merged.count == 3, "after one sync with the empty Recorder it is added")

        print("== Bluetooth")
        typealias Transfer = BluetoothNoteTransfer
        firmware("notes 3 full")
        let phone = Phone(port: firmware.ble)
        check(phone.name == device.name && firmware("announced").contains(device.name), "one name on Bluetooth and Wi‑Fi")
        check(phone.read(RecorderWiFiSetup.networks).status == 5, "unpaired: the pairing check is refused in the way that starts pairing")
        check(phone.pair() == 1, "with Connect closed a new pairing is refused")
        firmware("connect on")
        check(phone.pair() == 0 && phone.read(RecorderWiFiSetup.networks).status == 0, "with Connect open it pairs, and the check succeeds")
        firmware("connect off")
        check(phone.listen(Transfer.data) == 0, "the app can listen for replies")
        let listed = try phone.request(Transfer.listCommand()).get().recordings()
        let remote = try await client.notes()
        check(listed.map(\.note).sorted() == [2, 4, 6] && listed.allSatisfy { r in r.hasTranscript && r.wavBytes > 44 && remote.contains { $0.num == r.note && $0.createdUtc == r.createdUTC } },
              "the list has the same numbers and dates as over Wi‑Fi")
        let text = try phone.request(Transfer.textCommand(note: 6)).get().text(), textByWiFi = try await client.transcript(for: 6)
        check(text == textByWiFi, "a transcript arrives, the same as over Wi‑Fi")
        let mp3 = phone.request(Transfer.getCommand(note: 6, codec: .mp3))
        if case .failure(.recorder("not ready")) = mp3 { known(true, "audio: the app asks only for MP3 and is told “not ready”. It skips the note, with its transcript") } else { known(false, "audio as MP3 only") }
        let best = try phone.request(Data("get 6 0 best".utf8)).get()
        try await client.downloadAudio(for: 6, to: folder.appending(component: "b.wav"))
        let original = try Data(contentsOf: folder.appending(component: "b.wav"))
        check(best.header?.kind == "pcm" && best.wav() == original, "asked for “best”, the app's decoder gets the original, byte for byte")
        let half = original.count / 2 & ~1
        let rest = try phone.request(Data("get 6 \(half) best".utf8)).get()
        check(rest.header?.start == half && rest.received == original.count - half && rest.payload.suffix(original.count - half) == original.suffix(original.count - half), "a transfer can go on from the middle")
        firmware("compact 4")
        check(try phone.request(Transfer.getCommand(note: 4, codec: .mp3)).get().mp3() != nil, "a note with an MP3 copy arrives as today")

        func created(_ n: Int) -> String { listed.first { $0.note == n }!.createdUTC }
        if case .failure(.recorder("changed")) = phone.request(Transfer.deleteCommand(note: 6, createdUTC: "2029-01-01T00:00:00Z")) { check(true, "a deletion with another date is refused") } else { check(false, "a deletion with another date is refused") }
        for n in [2, 4, 6] { if case .failure(let e) = phone.request(Transfer.deleteCommand(note: n, createdUTC: created(n))) { check(false, "deletion of \(n): \(e)") } }
        let empty = try phone.request(Transfer.listCommand()).get()
        check(empty.header?.kind == "list" && empty.recordings().isEmpty, "after deleting all, the list is empty and complete")
        known(!empty.recordings().contains { !$0.createdUTC.isEmpty }, "the app doesn't take an empty list as proof: the last deleted note stays crossed out until a Wi‑Fi sync")
        check(phone.read(CBUUID(string: "C3CFF7AF-DCF0-401E-869A-E3E898F3E5E6")).status == 0, "the Recorder offers time, zone, language, place and key over Bluetooth")
        known(true, "the app doesn't use that yet")

        print("== Wi‑Fi setup over Bluetooth")
        firmware("connect on")
        check(phone.listen(RecorderWiFiSetup.status) == 0, "the app can listen for the status")
        func status(_ wanted: Set<String>) -> String {
            while true { let s = String(decoding: phone.notification(RecorderWiFiSetup.status), as: UTF8.self); if wanted.contains(String(s.prefix { $0 != " " })) { return s } }
        }
        var names: [String] = []
        for _ in 0..<50 where names.isEmpty { names = RecorderWiFiSetup.parseNetworks(phone.read(RecorderWiFiSetup.networks).value); try await Task.sleep(for: .milliseconds(100)) }
        check(names.first == "Example Net" && names.contains("Open Net"), "nearby networks, strongest first: \(names.count)")
        _ = phone.write(RecorderWiFiSetup.wifi, RecorderWiFiSetup.validate(ssid: "Open Net", password: "")!)
        check(status(["failed", "joined", "saved", "invalid"]).hasPrefix("saved"), "already online: another network is saved without trying it")
        firmware("connect off"); firmware("forget"); firmware("connect on")
        _ = phone.write(RecorderWiFiSetup.wifi, RecorderWiFiSetup.validate(ssid: "Café \"4\" <b>", password: "wrong-password")!)
        check(status(["failed", "joined", "saved", "invalid"]).hasPrefix("failed"), "a wrong password is reported as failed")
        _ = phone.write(RecorderWiFiSetup.wifi, RecorderWiFiSetup.validate(ssid: "Café \"4\" <b>", password: "another-password")!)
        let joined = status(["failed", "joined", "saved", "invalid"])
        check(joined.hasPrefix("joined") || joined.hasPrefix("saved"), "the right one joins; the app gets “\(joined.prefix { $0 != " " })” and an address: \(joined.contains(" "))")
        print("== Connect over the USB cable")
        let recorder = try WholeRecorder(CommandLine.arguments[2])
        try await Task.sleep(for: .seconds(6))          // the start and its first picture
        let stranger = Phone(port: recorder.ble)
        check(stranger.pair() != 0, "without the cable's request, pairing is refused")
        let asked = Date.now
        let answer = await WiredRecorder.ask("IDEAS CONNECT", at: recorder.cable)
        guard case .open(let cableName) = answer else { check(false, "the Recorder opens Connect: \(answer)"); exit(1) }
        check(true, "the app asks, Connect opens after \(Int(Date.now.timeIntervalSince(asked) * 1000)) ms, no button pressed")
        let wiredPhone = Phone(port: recorder.ble)
        check(wiredPhone.name == cableName, "cable and Bluetooth give the same name")
        check(wiredPhone.pair() == 0, "now pairing works")
        check(wiredPhone.listen(RecorderWiFiSetup.status) == 0, "the app can listen for the status")
        let wiredStatus = String(decoding: wiredPhone.read(RecorderWiFiSetup.status).value, as: UTF8.self)
        check(wiredStatus.hasPrefix("ready"), "the Wi‑Fi sheet can send: \(wiredStatus)")
        let doneAnswer = await WiredRecorder.ask("IDEAS DONE", at: recorder.cable)
        check(doneAnswer == .done, "setup over: the Recorder agrees to close")
        try await Task.sleep(for: .milliseconds(500))
        check(Phone(port: recorder.ble).pair() != 0, "closed again: another phone is refused")
        recorder.end()

        var near: Int32 = -1, far: Int32 = -1
        var name = [CChar](repeating: 0, count: 128)
        openpty(&near, &far, &name, nil, nil)
        let silent = await WiredRecorder.ask("IDEAS CONNECT", at: String(cString: name), limit: 1)
        check(silent == .silent, "another device on the cable, or older firmware: the app gives up and says so")
        close(far)
        let name2 = String(cString: name)
        async let leaving = WiredRecorder.ask("IDEAS CONNECT", at: name2, limit: 4)
        try await Task.sleep(for: .milliseconds(500))
        close(near)
        let left = await leaving
        check(left == .gone, "the Recorder leaves the cable meanwhile: \(left)")
        let gone = await WiredRecorder.ask("IDEAS CONNECT", at: "/dev/cu.not-there")
        check(gone == .unavailable, "an unplugged cable is reported")

        firmware.end()
        print(failures == 0 ? "FirmwareSmoke passed" : "\(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
