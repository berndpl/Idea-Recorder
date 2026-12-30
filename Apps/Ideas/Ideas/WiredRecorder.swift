#if os(macOS)
import Foundation
import IOKit
import IOKit.serial
import Observation

/// A Recorder on this Mac's USB cable. Whoever can plug it in holds it, so over the
/// cable Ideas may open the Recorder's Connect screen: nobody has to hold buttons.
/// Pairing, networks and notes still go over Bluetooth and Wi‑Fi; the cable carries
/// only these two requests (Device/Firmware/app/cable.cpp):
///
///     IDEAS CONNECT  ->  IDEAS OK <Bluetooth name>  or  IDEAS BUSY
///     IDEAS DONE     ->  IDEAS OK
///
/// The port is opened only for a request, never just because something is plugged in:
/// other boards look the same on USB, and other programs may need the port.
@MainActor @Observable
final class WiredRecorder {
    enum Answer: Equatable, Sendable {
        case open(name: String), done, busy
        /// Something else is on the cable, or a Recorder whose firmware can't do this yet.
        case silent
        /// Another program uses the port, or macOS refuses it.
        case unavailable
        /// The port went away meanwhile: unplugged, asleep, or the Recorder restarted.
        case gone
    }

    /// Serial ports that could be a Recorder.
    private(set) var ports: [String] = []
    /// The port on which Connect was opened, to close it there again.
    private var opened: String?
    private var watcher: Timer?

    func start() {
        guard watcher == nil else { return }
        ports = Self.find()
        // Reads the system's device list and opens nothing.
        watcher = Timer.scheduledTimer(withTimeInterval: 3, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated {
                guard let self else { return }
                let found = Self.find()
                if found != self.ports { self.ports = found }
            }
        }
    }

    func stop() {
        watcher?.invalidate()
        watcher = nil
        ports = []
    }

    /// Opens Connect on this Recorder at the cable. With several there, the others that
    /// answer close it again; without it, the last one's name tells which is plugged in.
    func connect(to name: String) async -> Answer {
        var result = Answer.silent
        for port in Self.find() {
            let answer = await Self.ask("IDEAS CONNECT", at: port)
            if case .open(let found) = answer {
                opened = port
                if found == name { return answer }
                done()
            }
            if answer != .silent { result = answer }
        }
        return result
    }

    /// Setup is over: closes Connect again, unless a person had opened it.
    func done() {
        guard let port = opened else { return }
        opened = nil
        Task { _ = await Self.ask("IDEAS DONE", at: port) }
    }

    /// The ESP32‑S3's own USB port: Espressif's vendor number and the chip's product number.
    nonisolated static func find() -> [String] {
        var iterator = io_iterator_t()
        guard IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(kIOSerialBSDServiceValue), &iterator)
                == KERN_SUCCESS else { return [] }
        defer { IOObjectRelease(iterator) }
        var found: [String] = []
        while case let service = IOIteratorNext(iterator), service != 0 {
            defer { IOObjectRelease(service) }
            func number(_ key: String) -> Int? {
                IORegistryEntrySearchCFProperty(service, kIOServicePlane, key as CFString, kCFAllocatorDefault,
                    IOOptionBits(kIORegistryIterateRecursively | kIORegistryIterateParents)) as? Int
            }
            guard number("idVendor") == 0x303A, number("idProduct") == 0x1001,
                  let path = IORegistryEntryCreateCFProperty(service, kIOCalloutDeviceKey as CFString,
                                                             kCFAllocatorDefault, 0)?.takeRetainedValue() as? String
            else { continue }
            found.append(path)
        }
        return found.sorted()
    }

    /// One line there, one line back. Off the main thread, because the port may keep silent.
    nonisolated static func ask(_ request: String, at path: String, limit: TimeInterval = 4) async -> Answer {
        await withCheckedContinuation { continuation in
            DispatchQueue.global(qos: .userInitiated).async {
                continuation.resume(returning: talk(request, at: path, limit: limit))
            }
        }
    }

    private nonisolated static func talk(_ request: String, at path: String, limit: TimeInterval) -> Answer {
        let port = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK)
        guard port >= 0 else { return .unavailable }
        defer { close(port) }
        guard ioctl(port, TIOCEXCL) == 0 else { return .unavailable }
        defer { _ = ioctl(port, TIOCNXCL) }
        var line = termios()
        guard tcgetattr(port, &line) == 0 else { return .unavailable }
        cfmakeraw(&line)
        // The control lines can restart this chip, so they aren't dropped at the end or used for flow control.
        line.c_cflag |= tcflag_t(CLOCAL | CREAD)
        line.c_cflag &= ~tcflag_t(HUPCL | CRTSCTS)
        guard tcsetattr(port, TCSANOW, &line) == 0 else { return .unavailable }
        // The empty line ends whatever another program left unfinished.
        let bytes = Array("\n\(request)\n".utf8)
        guard write(port, bytes, bytes.count) == bytes.count else { return .unavailable }

        let end = Date.now.addingTimeInterval(limit)
        var received = Data()
        while Date.now < end {
            var ready = pollfd(fd: port, events: Int16(POLLIN), revents: 0)
            guard poll(&ready, 1, 100) >= 0 else { return .gone }
            var buffer = [UInt8](repeating: 0, count: 256)
            let count = read(port, &buffer, buffer.count)
            if count > 0 { received.append(contentsOf: buffer[..<count]) }
            if count < 0, errno != EAGAIN, errno != EINTR { return .gone }
            if count <= 0, ready.revents & Int16(POLLHUP | POLLERR | POLLNVAL) != 0 { return .gone }
            while let newline = received.firstIndex(of: 10) {
                let text = String(decoding: received[received.startIndex..<newline], as: UTF8.self)
                received = Data(received[received.index(after: newline)...])
                if let answer = parse(text) { return answer }   // log lines in between are skipped
            }
            if received.count > 4096 { received.removeAll() }
        }
        return .silent
    }

    nonisolated static func parse(_ line: String) -> Answer? {
        let line = line.trimmingCharacters(in: .whitespacesAndNewlines)
        if line == "IDEAS BUSY" { return .busy }
        if line == "IDEAS OK" { return .done }
        let start = "IDEAS OK "
        return line.hasPrefix(start) ? .open(name: String(line.dropFirst(start.count))) : nil
    }
}
#endif
