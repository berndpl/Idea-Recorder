import CoreBluetooth
import Foundation

// The phone's offline path against an awake Recorder, through the app's own
// BluetoothNoteLink: list (with dates and transcript flags), the newest
// transcript, the newest MP3, then on-device transcription of that MP3.
// Build with Ideas/BluetoothNoteTransfer.swift and Ideas/LocalTranscriber.swift
// and the embedded Info.plist, then: probe [out-dir], or probe delete <num>
@MainActor
final class Probe: NSObject, @preconcurrency CBCentralManagerDelegate, @preconcurrency CBPeripheralDelegate {
    typealias T = BluetoothNoteTransfer
    let outDir: URL
    var central: CBCentralManager!
    var peripheral: CBPeripheral?
    var link: BluetoothNoteLink?
    let started = Date()

    init(outDir: URL) {
        self.outDir = outDir
        super.init()
        central = CBCentralManager(delegate: self, queue: .main)
    }

    func log(_ text: String) { print(String(format: "[%6.2f] ", Date().timeIntervalSince(started)) + text) }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        guard central.state == .poweredOn else { log("Bluetooth state \(central.state.rawValue)"); return }
        if let linked = central.retrieveConnectedPeripherals(withServices: [T.service]).first {
            log("already linked: \(linked.name ?? "?")")
            connect(linked)
        } else {
            log("scanning…")
            central.scanForPeripherals(withServices: [T.service])
        }
    }

    func connect(_ p: CBPeripheral) {
        central.stopScan()
        peripheral = p
        p.delegate = self
        central.connect(p)
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi: NSNumber) {
        log("found \(advertisementData[CBAdvertisementDataLocalNameKey] ?? peripheral.name ?? "?")")
        connect(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        log("connected")
        let link = BluetoothNoteLink(recorderID: peripheral.identifier)
        self.link = link
        link.attach(peripheral)
        Task { await run(link) }
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral, error: Error?) {
        log("disconnected \(String(describing: error))")
        link?.linkDropped()
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        link?.didDiscoverServices(peripheral)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService, error: Error?) {
        link?.didDiscoverCharacteristics(peripheral, for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic,
                    error: Error?) {
        link?.didUpdateNotificationState(characteristic, error: error)
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic, error: Error?) {
        link?.didWrite(characteristic, error: error)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic, error: Error?) {
        link?.didUpdateValue(characteristic)
    }

    /// probe delete <num>: the app's deletion path, step by step.
    func runDelete(_ link: BluetoothNoteLink, note: Int) async throws {
        let before = try await link.request(T.listCommand()).recordings()
        guard let target = before.first(where: { $0.note == note }) else { throw BluetoothNoteLink.Failure.incomplete }
        // Only ever the one-second silent note from the TESTNOTE serial command.
        guard target.wavBytes == 44 + 63 * 512 else {  // TESTNOTE writes 512-byte blocks.
            log("REFUSED: note \(note) is \(target.wavBytes) B, not a TESTNOTE recording"); exit(2)
        }
        log("deleting note \(note) '\(target.createdUTC)'")
        do {
            _ = try await link.request(T.deleteCommand(note: note, createdUTC: "2000-01-01T00:00:00Z"))
            log("FAIL: another recording's date must not delete"); exit(1)
        } catch BluetoothNoteLink.Failure.recorder(let reason) {
            guard reason == "changed" else { log("FAIL: wrong date gave '\(reason)', expected changed"); exit(1) }
            log("wrong date refused: changed")
        }
        guard try await link.request(T.listCommand()).recordings().contains(where: { $0.note == note }) else {
            log("FAIL: refused delete still removed it"); exit(1)
        }
        let t = Date()
        _ = try await link.request(T.deleteCommand(note: note, createdUTC: target.createdUTC))
        log(String(format: "deleted in %.2f s", Date().timeIntervalSince(t)))
        let after = try await link.request(T.listCommand()).recordings()
        guard !after.contains(where: { $0.note == note }), after.count == before.count - 1 else {
            log("FAIL: still listed"); exit(1)
        }
        log("listing no longer has it (\(before.count) → \(after.count))")
        do {
            _ = try await link.request(T.deleteCommand(note: note, createdUTC: target.createdUTC))
            log("FAIL: second delete should say not found"); exit(1)
        } catch BluetoothNoteLink.Failure.recorder(let reason) {
            guard reason == "not found" else { log("FAIL: repeat gave '\(reason)', expected not found"); exit(1) }
            log("repeat: not found")
        }
        log("PASS"); exit(0)
    }

    func run(_ link: BluetoothNoteLink) async {
        do {
            try await link.open()
            log("open")
            if CommandLine.arguments.count > 2, CommandLine.arguments[1] == "delete", let note = Int(CommandLine.arguments[2]) {
                try await runDelete(link, note: note)
            }
            var t = Date()
            let list = try await link.request(T.listCommand()).recordings()
            log(String(format: "list: %d recordings in %.2f s", list.count, Date().timeIntervalSince(t)))
            for r in list.sorted(by: { $0.note > $1.note }).prefix(5) {
                log("  note \(r.note) · \(r.wavBytes) B · '\(r.createdUTC)' · transcript \(r.hasTranscript)")
            }
            guard list.allSatisfy({ !$0.createdUTC.isEmpty || $0.note > 0 }), !list.isEmpty else {
                throw BluetoothNoteLink.Failure.incomplete
            }
            if let withText = list.filter(\.hasTranscript).max(by: { $0.note < $1.note }) {
                t = Date()
                let text = try await link.request(T.textCommand(note: withText.note)).text() ?? ""
                log(String(format: "text %d: %d chars in %.2f s: %@", withText.note, text.count,
                           Date().timeIntervalSince(t), String(text.prefix(80))))
            }
            do {
                _ = try await link.request(T.textCommand(note: 9999))
                log("FAIL: missing note should error")
            } catch BluetoothNoteLink.Failure.recorder(let reason) {
                log("missing note: \(reason) (expected)")
            }
            let newest = list.filter { $0.wavBytes > 44 }.max { $0.note < $1.note }!
            t = Date()
            var reply: T.Receiver
            do {
                reply = try await link.request(T.getCommand(note: newest.note, codec: .mp3))
            } catch BluetoothNoteLink.Failure.recorder("not ready") {
                log("mp3 not ready; retrying in 20 s")
                try await Task.sleep(for: .seconds(20))
                reply = try await link.request(T.getCommand(note: newest.note, codec: .mp3))
            }
            guard let mp3 = reply.mp3() else { throw BluetoothNoteLink.Failure.incomplete }
            let seconds = Double(reply.header!.samples) / Double(reply.header!.sampleRate)
            log(String(format: "mp3 %d: %d KB for %.0f s audio in %.1f s", newest.note, mp3.count / 1000, seconds,
                       Date().timeIntervalSince(t)))
            let file = outDir.appending(component: "ble_note_\(newest.note).mp3")
            try mp3.write(to: file)
            t = Date()
            if let result = try await LocalTranscriber.transcribe(file, languages: []) {
                log(String(format: "on-device: %@ · %.2f · %.1f s: %@", result.language, result.confidence,
                           Date().timeIntervalSince(t), String(result.text.prefix(120))))
            } else {
                log("on-device: no speech")
            }
            log("PASS")
            exit(0)
        } catch {
            log("FAIL: \(error)")
            exit(1)
        }
    }
}

setlinebuf(stdout)
let args = CommandLine.arguments
let probe = MainActor.assumeIsolated {
    Probe(outDir: URL(fileURLWithPath: args.count > 1 && args[1] != "delete" ? args[1] : NSTemporaryDirectory()))
}
DispatchQueue.main.asyncAfter(deadline: .now() + 240) { print("timed out"); exit(3) }
RunLoop.main.run()
withExtendedLifetime(probe) {}
