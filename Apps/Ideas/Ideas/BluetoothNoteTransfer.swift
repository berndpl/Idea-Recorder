import CoreBluetooth
import Foundation
import Observation

/// Pulls notes from the Recorder over Bluetooth LE, for when the app and the
/// Recorder share no Wi‑Fi. Protocol: `presence.h` in the firmware.
/// Foundation and CoreBluetooth only, so macOS and iOS share it. The UUIDs are
/// never mutated, so sharing them across isolation domains is safe.
enum BluetoothNoteTransfer {
    nonisolated(unsafe) static let service = CBUUID(string: "C3CFF7A9-DCF0-401E-869A-E3E898F3E5E6")
    nonisolated(unsafe) static let control = CBUUID(string: "C3CFF7AD-DCF0-401E-869A-E3E898F3E5E6")
    nonisolated(unsafe) static let data = CBUUID(string: "C3CFF7AE-DCF0-401E-869A-E3E898F3E5E6")

    /// pcm: the WAV as is; adpcm: a quarter of it, decoded here; mp3: an
    /// quarter (64 kbps), made by the Recorder after recording, saved as is.
    enum Codec: String { case pcm, adpcm, mp3 }

    static func listCommand() -> Data { Data("list".utf8) }
    static func textCommand(note: Int) -> Data { Data("text \(note)".utf8) }
    /// Deletes the note only while it is still this recording (same date).
    static func deleteCommand(note: Int, createdUTC: String) -> Data {
        Data("delete \(note) \(createdUTC.isEmpty ? "-" : createdUTC)".utf8)
    }
    static func getCommand(note: Int, offset: Int = 0, codec: Codec = .adpcm) -> Data {
        Data("get \(note) \(offset) \(codec.rawValue)".utf8)
    }

    struct Header: Equatable {
        let kind: String
        let note: Int
        let payloadBytes: Int
        let samples: Int
        let sampleRate: Int
        let start: Int
    }

    /// A saved recording as listed by the Recorder. Older firmware lists only
    /// the number and size.
    struct Recording: Equatable {
        let note: Int
        let wavBytes: Int
        /// As in the Wi‑Fi listing, so both find the same library note; empty when unknown.
        var createdUTC = ""
        var hasTranscript = false
    }

    enum TransferError: Error, Equatable {
        case recorder(String)
        case malformed
        case incomplete(received: Int, expected: Int)
    }

    /// Collects one reply from the 'H' / 'D' / 'E' notifications.
    struct Receiver {
        private(set) var header: Header?
        private(set) var payload = Data()
        /// Bytes from the header's start offset onward that have arrived in order.
        private(set) var received = 0

        enum Event: Equatable {
            case started(Header)
            case progress(Int)
            case finished
            case failed(TransferError)
        }

        mutating func feed(_ packet: Data) -> Event? {
            guard let kind = packet.first else { return nil }
            let body = packet.dropFirst()
            switch kind {
            case UInt8(ascii: "H"):
                let fields = String(decoding: body, as: UTF8.self).split(separator: " ")
                guard fields.count == 6, let note = Int(fields[1]), let bytes = Int(fields[2]),
                      let samples = Int(fields[3]), let rate = Int(fields[4]), let start = Int(fields[5])
                else { return .failed(.malformed) }
                let header = Header(kind: String(fields[0]), note: note, payloadBytes: bytes,
                                    samples: samples, sampleRate: rate, start: start)
                self.header = header
                payload = Data(count: bytes)
                received = 0
                return .started(header)
            case UInt8(ascii: "D"):
                guard let header, body.count >= 4 else { return .failed(.malformed) }
                let bytes = [UInt8](body.prefix(4))
                let offset = Int(bytes[0]) | Int(bytes[1]) << 8 | Int(bytes[2]) << 16 | Int(bytes[3]) << 24
                let chunk = body.dropFirst(4)
                // Notifications arrive in order; a gap means one was lost.
                guard offset == header.start + received, offset + chunk.count <= header.payloadBytes
                else { return .failed(.incomplete(received: received, expected: header.payloadBytes - header.start)) }
                payload.replaceSubrange(offset ..< offset + chunk.count, with: chunk)
                received += chunk.count
                return .progress(received)
            case UInt8(ascii: "E"):
                let text = String(decoding: body, as: UTF8.self)
                guard text == "ok" else {
                    return .failed(.recorder(text.hasPrefix("error ") ? String(text.dropFirst(6)) : text))
                }
                // A command with nothing to send back ("delete") answers with "ok" alone.
                guard let header else { return .finished }
                let expected = header.payloadBytes - header.start
                return received == expected ? .finished : .failed(.incomplete(received: received, expected: expected))
            default:
                return nil
            }
        }

        /// The finished recording as a 16-bit PCM WAV file.
        func wav() -> Data? {
            guard let header, header.start == 0 else { return nil }
            switch header.kind {
            case "pcm": return payload
            case "adpcm":
                return BluetoothNoteTransfer.wav(samples: decodeADPCM(payload, samples: header.samples),
                                                 sampleRate: header.sampleRate)
            default: return nil
            }
        }

        /// The Recorder's transcript, from "text <num>".
        func text() -> String? {
            guard let header, header.kind == "text" else { return nil }
            return String(data: payload, encoding: .utf8)
        }

        /// The finished MP3 file, which AVFoundation and the transcription API read directly.
        func mp3() -> Data? {
            guard let header, header.start == 0, header.kind == "mp3" else { return nil }
            return payload
        }

        func recordings() -> [Recording] {
            guard header?.kind == "list" else { return [] }
            return String(decoding: payload, as: UTF8.self).split(separator: "\n").compactMap { line in
                let parts = line.split(separator: " ")
                guard parts.count >= 2, let note = Int(parts[0]), let bytes = Int(parts[1]) else { return nil }
                var recording = Recording(note: note, wavBytes: bytes)
                if parts.count >= 4 {
                    recording.createdUTC = parts[2] == "-" ? "" : String(parts[2])
                    recording.hasTranscript = parts[3] == "1"
                }
                return recording
            }
        }
    }

    // MARK: IMA ADPCM, matching ble_audio_codec.h

    static let blockSamples = 256
    static let blockHeader = 4
    static let blockBytes = blockHeader + blockSamples / 2

    private static let indexTable: [Int] = [-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8]
    private static let stepTable: [Int] = [
        7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80,
        88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544,
        598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749,
        3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635,
        13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
    ]

    static func decodeADPCM(_ data: Data, samples: Int) -> [Int16] {
        let bytes = [UInt8](data)
        var out = [Int16]()
        out.reserveCapacity(samples)
        var block = 0
        while out.count < samples {
            let base = block * blockBytes
            guard base + blockHeader <= bytes.count else { break }
            var predictor = Int(Int16(bitPattern: UInt16(bytes[base]) | UInt16(bytes[base + 1]) << 8))
            var index = min(max(Int(bytes[base + 2]), 0), 88)
            let count = min(blockSamples, samples - out.count)
            for i in 0 ..< count {
                let at = base + blockHeader + i / 2
                guard at < bytes.count else { return out }
                let nibble = Int(i & 1 == 1 ? bytes[at] >> 4 : bytes[at] & 0x0f)
                let step = stepTable[index]
                var diff = step >> 3
                if nibble & 4 != 0 { diff += step }
                if nibble & 2 != 0 { diff += step >> 1 }
                if nibble & 1 != 0 { diff += step >> 2 }
                predictor = min(max(nibble & 8 != 0 ? predictor - diff : predictor + diff, -32768), 32767)
                index = min(max(index + indexTable[nibble], 0), 88)
                out.append(Int16(predictor))
            }
            block += 1
        }
        return out
    }

    static func wav(samples: [Int16], sampleRate: Int) -> Data {
        var data = Data()
        func append<T: FixedWidthInteger>(_ value: T) { withUnsafeBytes(of: value.littleEndian) { data.append(contentsOf: $0) } }
        let pcmBytes = samples.count * 2
        data.append(contentsOf: Array("RIFF".utf8)); append(UInt32(36 + pcmBytes))
        data.append(contentsOf: Array("WAVEfmt ".utf8)); append(UInt32(16))
        append(UInt16(1)); append(UInt16(1)); append(UInt32(sampleRate)); append(UInt32(sampleRate * 2))
        append(UInt16(2)); append(UInt16(16))
        data.append(contentsOf: Array("data".utf8)); append(UInt32(pcmBytes))
        samples.withUnsafeBytes { data.append(contentsOf: $0) }
        return data
    }
}

/// One request at a time over the Recorder's transfer characteristics, as
/// async calls: `open()`, then `request(_:)` for each reply. The owner of the
/// link forwards the peripheral delegate calls.
@MainActor
final class BluetoothNoteLink: NoteTransport {
    typealias Transfer = BluetoothNoteTransfer

    enum Failure: LocalizedError, Equatable {
        case dropped, timedOut, unsupported, busy
        case recorder(String)
        case incomplete

        var errorDescription: String? {
            switch self {
            case .dropped: "The Recorder went to sleep or out of range."
            case .timedOut: "The Recorder stopped answering over Bluetooth."
            case .unsupported: "This Recorder’s firmware can’t send notes over Bluetooth yet."
            case .busy: "Another Bluetooth transfer is running."
            case .recorder(let reason): "The Recorder said: \(reason)."
            case .incomplete: "A Bluetooth transfer arrived incomplete."
            }
        }
    }

    /// No packet for this long means the Recorder is gone or stuck.
    static let silence: Duration = .seconds(15)

    let recorderID: UUID
    private weak var peripheral: CBPeripheral?
    private var control: CBCharacteristic?
    private var data: CBCharacteristic?
    private var subscribed = false
    private var opening: CheckedContinuation<Void, Error>?
    private var reply: CheckedContinuation<Transfer.Receiver, Error>?
    private var receiver = Transfer.Receiver()
    private var progress: ((Int, Int) -> Void)?
    private var lastPacket = ContinuousClock.now
    private var watchdog: Task<Void, Never>?

    init(recorderID: UUID) { self.recorderID = recorderID }

    var isOpen: Bool { subscribed && peripheral?.state == .connected }

    func attach(_ peripheral: CBPeripheral) {
        self.peripheral = peripheral
        if let service = peripheral.services?.first(where: { $0.uuid == Transfer.service }) {
            didDiscoverCharacteristics(peripheral, for: service)
            if control == nil { peripheral.discoverCharacteristics([Transfer.control, Transfer.data], for: service) }
        } else {
            peripheral.discoverServices([Transfer.service])
        }
    }

    /// Waits until the link can carry requests.
    func open() async throws {
        if isOpen { return }
        guard opening == nil else { throw Failure.busy }
        lastPacket = .now
        startWatchdog()
        try await withCheckedThrowingContinuation { opening = $0 }
    }

    /// Sends one command and returns its complete reply. `progress` hears
    /// (bytes received, bytes expected).
    func request(_ command: Data, progress: ((Int, Int) -> Void)? = nil) async throws -> Transfer.Receiver {
        guard isOpen, let control, let peripheral else { throw Failure.dropped }
        guard reply == nil else { throw Failure.busy }
        receiver = Transfer.Receiver()
        self.progress = progress
        lastPacket = .now
        startWatchdog()
        peripheral.writeValue(command, for: control, type: .withResponse)
        return try await withCheckedThrowingContinuation { reply = $0 }
    }

    func close() {
        if reply != nil, let control { peripheral?.writeValue(Data("stop".utf8), for: control, type: .withResponse) }
        if let data, let peripheral, peripheral.state == .connected, subscribed {
            peripheral.setNotifyValue(false, for: data)
        }
        subscribed = false
        fail(.dropped)
    }

    func linkDropped() {
        subscribed = false
        control = nil
        data = nil
        fail(.dropped)
    }

    func didDiscoverServices(_ peripheral: CBPeripheral) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Transfer.service }) else { return }
        peripheral.discoverCharacteristics([Transfer.control, Transfer.data], for: service)
    }

    func didDiscoverCharacteristics(_ peripheral: CBPeripheral, for service: CBService) {
        guard control == nil, service.uuid == Transfer.service,
              let characteristics = service.characteristics else { return }
        control = characteristics.first { $0.uuid == Transfer.control }
        data = characteristics.first { $0.uuid == Transfer.data }
        guard control != nil, let data else { return fail(.unsupported) }
        if data.isNotifying {
            subscribed = true
            resumeOpening()
        } else {
            peripheral.setNotifyValue(true, for: data)
        }
    }

    func didUpdateNotificationState(_ characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == Transfer.data else { return }
        if error != nil { return fail(.unsupported) }
        subscribed = characteristic.isNotifying
        if subscribed { resumeOpening() }
    }

    func didWrite(_ characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == Transfer.control, let error else { return }
        fail(.recorder(error.localizedDescription))
    }

    func didUpdateValue(_ characteristic: CBCharacteristic) {
        guard characteristic.uuid == Transfer.data, reply != nil, let value = characteristic.value else { return }
        lastPacket = .now
        switch receiver.feed(value) {
        case .progress(let bytes):
            if let header = receiver.header { progress?(bytes, header.payloadBytes - header.start) }
        case .finished:
            let done = receiver
            reply?.resume(returning: done)
            reply = nil
        case .failed(.recorder(let reason)):
            fail(.recorder(reason))
        case .failed:
            fail(.incomplete)
        default:
            break
        }
    }

    private func resumeOpening() {
        opening?.resume()
        opening = nil
    }

    private func fail(_ failure: Failure) {
        opening?.resume(throwing: failure)
        opening = nil
        reply?.resume(throwing: failure)
        reply = nil
        progress = nil
    }

    private func startWatchdog() {
        guard watchdog == nil else { return }
        watchdog = Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for: .seconds(2))
                guard let self else { return }
                guard self.opening != nil || self.reply != nil else { self.watchdog = nil; return }
                if ContinuousClock.now - self.lastPacket > Self.silence { self.fail(.timedOut) }
            }
        }
    }
}

/// What a sync over Bluetooth needs from a link; tests use the simulated Recorder's.
@MainActor protocol NoteTransport: AnyObject {
    func open() async throws
    func request(_ command: Data, progress: ((Int, Int) -> Void)?) async throws -> BluetoothNoteTransfer.Receiver
}

extension NoteTransport {
    func request(_ command: Data) async throws -> BluetoothNoteTransfer.Receiver { try await request(command, progress: nil) }
}
