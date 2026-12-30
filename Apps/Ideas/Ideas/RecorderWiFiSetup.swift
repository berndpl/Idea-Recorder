import CoreBluetooth
import Foundation
import Observation

/// Gives a nearby Recorder a Wi‑Fi network over its paired Bluetooth link.
///
/// Uses the connection `RecorderPresence` keeps open (which forwards the
/// peripheral's callbacks here). Reads the networks the Recorder itself sees
/// (2.4 GHz only, so every one is joinable). The Recorder accepts credentials
/// only while its Connect screen is open, and only over an encrypted link.
@MainActor @Observable
final class RecorderWiFiSetup: Identifiable {
    enum Phase: Equatable {
        case idle, connecting, ready, sending, joining
        case joined(address: String?)
        case failed(String)
    }

    static let wifi = CBUUID(string: "C3CFF7AA-DCF0-401E-869A-E3E898F3E5E6")
    static let status = CBUUID(string: "C3CFF7AB-DCF0-401E-869A-E3E898F3E5E6")
    static let networks = CBUUID(string: "C3CFF7AC-DCF0-401E-869A-E3E898F3E5E6")
    /// Joining can take a scan plus several association attempts on the Recorder.
    private static let joinTimeout: Duration = .seconds(75)
    private static let networkTries = 5

    let recorderID: UUID
    let recorderName: String
    private(set) var phase: Phase = .idle
    /// Networks the Recorder found when Connect opened, strongest first.
    private(set) var nearbyNetworks: [String] = []
    /// Nil until the Recorder reports whether its Connect screen is open.
    private(set) var connectOpen: Bool?
    /// Why Connect couldn't be opened over the USB cable, if that was tried.
    var cableProblem: String?

    private var peripheral: CBPeripheral?
    private var wifiCharacteristic: CBCharacteristic?
    private var statusCharacteristic: CBCharacteristic?
    private var networksCharacteristic: CBCharacteristic?
    private var readingNetworks = false
    private var networkRetries = 0
    private var ssid = ""
    private var deadline: Task<Void, Never>?

    init(recorderID: UUID, recorderName: String) {
        self.recorderID = recorderID
        self.recorderName = recorderName
    }

    var isConnected: Bool { wifiCharacteristic != nil }

    var isWorking: Bool {
        switch phase {
        case .connecting, .sending, .joining: true
        default: false
        }
    }

    /// Called by `RecorderPresence` whenever its link to this Recorder is up.
    func attach(_ peripheral: CBPeripheral) {
        guard self.peripheral == nil || !isConnected else { return }
        self.peripheral = peripheral
        phase = .connecting
        if let service = peripheral.services?.first(where: { $0.uuid == RecorderPresence.service }) {
            peripheral.discoverCharacteristics([Self.wifi, Self.status, Self.networks], for: service)
        } else {
            peripheral.discoverServices([RecorderPresence.service])
        }
    }

    func linkDropped() {
        wifiCharacteristic = nil
        statusCharacteristic = nil
        networksCharacteristic = nil
        peripheral = nil
        connectOpen = nil
        if case .joined = phase { return }
        deadline?.cancel()
        phase = .connecting
    }

    func send(ssid: String, password: String) {
        let ssid = ssid.trimmingCharacters(in: .whitespacesAndNewlines)
        guard let message = Self.validate(ssid: ssid, password: password) else {
            phase = .failed("Enter the network name and a password of 8–63 characters (or none for an open network).")
            return
        }
        guard let peripheral, let wifiCharacteristic else {
            phase = .failed("The Recorder isn’t connected. Wake it and try again.")
            return
        }
        self.ssid = ssid
        phase = .sending
        peripheral.writeValue(message, for: wifiCharacteristic, type: .withResponse)
        deadline?.cancel()
        deadline = Task { [weak self] in
            try? await Task.sleep(for: Self.joinTimeout)
            guard !Task.isCancelled else { return }
            self?.fail("The Recorder didn’t answer. Keep Connect open and try again.")
        }
    }

    /// Stops listening; the paired link itself stays open.
    func close() {
        deadline?.cancel()
        deadline = nil
        if let peripheral {
            for characteristic in [statusCharacteristic, networksCharacteristic].compactMap({ $0 }) {
                peripheral.setNotifyValue(false, for: characteristic)
            }
        }
        peripheral = nil
        wifiCharacteristic = nil
        phase = .idle
    }

    static func validate(ssid: String, password: String) -> Data? {
        let name = Data(ssid.utf8), secret = Data(password.utf8)
        guard (1...32).contains(name.count), !ssid.contains("\n"), !password.contains("\n"),
              secret.isEmpty || (8...63).contains(secret.count) else { return nil }
        return name + Data("\n".utf8) + secret
    }

    static func parseNetworks(_ data: Data) -> [String] {
        var seen = Set<String>()
        return String(decoding: data, as: UTF8.self)
            .split(separator: "\n", omittingEmptySubsequences: true)
            .map(String.init)
            .filter { seen.insert($0).inserted }
    }

    private func fail(_ message: String) {
        deadline?.cancel()
        deadline = nil
        phase = .failed(message)
    }

    // MARK: Forwarded peripheral callbacks

    func didDiscoverServices(_ peripheral: CBPeripheral) {
        guard let service = peripheral.services?.first(where: { $0.uuid == RecorderPresence.service }) else { return }
        peripheral.discoverCharacteristics([Self.wifi, Self.status, Self.networks], for: service)
    }

    func didDiscoverCharacteristics(_ peripheral: CBPeripheral, for service: CBService) {
        let characteristics = service.characteristics ?? []
        guard let wifi = characteristics.first(where: { $0.uuid == Self.wifi }),
              let status = characteristics.first(where: { $0.uuid == Self.status }) else { return }
        guard wifiCharacteristic == nil else { return }
        wifiCharacteristic = wifi
        statusCharacteristic = status
        peripheral.setNotifyValue(true, for: status)
        peripheral.readValue(for: status)
        if let networks = characteristics.first(where: { $0.uuid == Self.networks }) {
            networksCharacteristic = networks
            peripheral.setNotifyValue(true, for: networks)
            readingNetworks = true
            peripheral.readValue(for: networks)
        }
        if phase == .connecting || phase == .idle { phase = .ready }
    }

    func didWriteValue(for characteristic: CBCharacteristic, error: Error?) {
        guard characteristic.uuid == Self.wifi, let error else { return }
        fail("The Recorder refused the network (\(error.localizedDescription)). Try again.")
    }

    func didUpdateValue(_ peripheral: CBPeripheral, for characteristic: CBCharacteristic, error: Error?) {
        switch characteristic.uuid {
        case Self.networks:
            // A notification only carries the first packet; read the whole list after it.
            if readingNetworks {
                readingNetworks = false
                if error != nil {
                    retryNetworksRead()
                } else if let value = characteristic.value {
                    nearbyNetworks = Self.parseNetworks(value)
                }
            } else {
                readingNetworks = true
                peripheral.readValue(for: characteristic)
            }
        case Self.status:
            guard let value = characteristic.value else { return }
            handle(status: String(decoding: value, as: UTF8.self))
        default:
            break
        }
    }

    /// The first protected read can fail while macOS is still pairing; try again shortly.
    private func retryNetworksRead() {
        guard networkRetries < Self.networkTries else { return }
        networkRetries += 1
        Task { [weak self] in
            try? await Task.sleep(for: .seconds(2))
            guard let self, let peripheral = self.peripheral,
                  let characteristic = self.networksCharacteristic else { return }
            self.readingNetworks = true
            peripheral.readValue(for: characteristic)
        }
    }

    private func handle(status: String) {
        let parts = status.split(separator: " ", maxSplits: 1).map(String.init)
        let address = parts.count > 1 ? parts[1] : nil
        let waiting = phase == .sending || phase == .joining
        switch parts.first {
        case "ready":
            connectOpen = true
            cableProblem = nil
            // Opened over the cable, Connect may come after the first tries to read the networks.
            if nearbyNetworks.isEmpty, networkRetries >= Self.networkTries {
                networkRetries = 0
                retryNetworksRead()
            }
        case "closed":
            connectOpen = false
            if waiting { fail("Open Settings → Connect on the Recorder first, then try again.") }
        case "joining" where waiting: phase = .joining
        case "joined" where waiting, "saved" where waiting:
            deadline?.cancel()
            phase = .joined(address: address)
        case "invalid" where waiting: fail("The Recorder rejected that network name or password.")
        case "failed" where waiting:
            fail("The Recorder couldn’t join “\(ssid)”. Check the password and try again.")
        default: break
        }
    }
}
