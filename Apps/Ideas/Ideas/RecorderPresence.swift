import CoreBluetooth
import Foundation
import Observation
import os

private let presenceLog = Logger(subsystem: "notes-app", category: "presence")

struct NearbyRecorder: Identifiable {
    let id: UUID
    let name: String
    let signal: Int
    let lastSeen: Date
    /// Connected over an encrypted (paired) link; the Recorder shows a Bluetooth symbol.
    var paired = false
}

/// Finds awake Recorders by their Bluetooth LE advertisement and stays
/// connected to them over a paired link, so the Recorder shows the app is there.
/// It reconnects by itself when the Recorder wakes; without shared Wi‑Fi,
/// notes come over it (`noteLink`).
@MainActor @Observable
final class RecorderPresence: NSObject, @preconcurrency CBCentralManagerDelegate,
    @preconcurrency CBPeripheralDelegate {
    static let service = CBUUID(string: "C3CFF7A9-DCF0-401E-869A-E3E898F3E5E6")
    /// An encrypted characteristic: reading it succeeds only once the link is paired.
    private static let pairingCheck = CBUUID(string: "C3CFF7AC-DCF0-401E-869A-E3E898F3E5E6")
    /// Settings beyond the network, such as the time zone; missing on older firmware.
    private static let settings = CBUUID(string: "C3CFF7AF-DCF0-401E-869A-E3E898F3E5E6")
    /// The Recorder advertises about once a second; a few missed ones mean it slept.
    private static let timeout: TimeInterval = 12

    private var central: CBCentralManager?
    private var pruner: Timer?
    private var peripherals: [UUID: CBPeripheral] = [:]
    private var paired: Set<UUID> = []
    /// The open Wi‑Fi setup sheet, if any; it shares this link.
    private var activeSetup: RecorderWiFiSetup?
    /// The links notes are pulled over when a Recorder has no Wi‑Fi in common with this device,
    /// one per Recorder: asking for one must not close another that is busy.
    private var noteLinks: [UUID: BluetoothNoteLink] = [:]
    private(set) var recorders: [NearbyRecorder] = []
    private(set) var message: String?

    func start() {
        guard central == nil else { return }
        central = CBCentralManager(delegate: self, queue: .main)
        pruner = Timer.scheduledTimer(withTimeInterval: 3, repeats: true) { [weak self] _ in
            MainActor.assumeIsolated { self?.prune() }
        }
    }

    func stop() {
        noteLinks.values.forEach { $0.close() }
        noteLinks.removeAll()
        central?.stopScan()
        for peripheral in peripherals.values { central?.cancelPeripheralConnection(peripheral) }
        peripherals.removeAll()
        paired.removeAll()
        central = nil
        pruner?.invalidate()
        pruner = nil
        recorders.removeAll()
    }

    /// Starts Wi‑Fi setup over the link this class keeps to the Recorder.
    func wifiSetup(for id: UUID, name: String) -> RecorderWiFiSetup {
        activeSetup?.close()
        let setup = RecorderWiFiSetup(recorderID: id, recorderName: name)
        activeSetup = setup
        if let peripheral = peripherals[id], peripheral.state == .connected { setup.attach(peripheral) }
        else { setupWaiting(setup) }
        return setup
    }

    func endWiFiSetup() {
        activeSetup?.close()
        activeSetup = nil
    }

    private func setupWaiting(_ setup: RecorderWiFiSetup) { setup.linkDropped() }

    /// A request/reply link over the paired connection; nil while the Recorder
    /// isn't connected and paired.
    func noteLink(for id: UUID) -> BluetoothNoteLink? {
        guard let peripheral = peripherals[id], peripheral.state == .connected, paired.contains(id) else { return nil }
        if let link = noteLinks[id] {
            if !link.isOpen { link.attach(peripheral) }
            return link
        }
        let link = BluetoothNoteLink(recorderID: id)
        noteLinks[id] = link
        link.attach(peripheral)
        return link
    }

    private func link(for peripheral: CBPeripheral) -> BluetoothNoteLink? {
        noteLinks[peripheral.identifier]
    }

    private func setup(for peripheral: CBPeripheral) -> RecorderWiFiSetup? {
        activeSetup?.recorderID == peripheral.identifier ? activeSetup : nil
    }

    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        switch central.state {
        case .poweredOn:
            message = nil
            central.scanForPeripherals(withServices: [Self.service],
                                       options: [CBCentralManagerScanOptionAllowDuplicatesKey: true])
        case .unauthorized:
            message = "Allow Bluetooth for Ideas in System Settings to see nearby Recorders."
        case .poweredOff:
            message = "Turn on Bluetooth to see nearby Recorders."
        case .unsupported:
            message = "This Mac doesn’t support Bluetooth LE."
        default:
            message = nil
        }
        if central.state != .poweredOn {
            recorders.removeAll()
            peripherals.removeAll()
            paired.removeAll()
        }
    }

    func centralManager(_ central: CBCentralManager, didDiscover peripheral: CBPeripheral,
                        advertisementData: [String: Any], rssi: NSNumber) {
        // The system's own name can be an old one, from before a reset. It serves only until
        // the Recorder has announced itself: the name decides whose notes these are.
        let name = advertisementData[CBAdvertisementDataLocalNameKey] as? String
            ?? recorders.first { $0.id == peripheral.identifier }?.name ?? peripheral.name
        guard let name, name.hasPrefix("Ideas Recorder") else { return }
        if peripherals[peripheral.identifier] == nil {
            peripherals[peripheral.identifier] = peripheral
            presenceLog.info("connect \(name, privacy: .public)")
            peripheral.delegate = self
            central.connect(peripheral)
            retryIfStuck(peripheral)
        }
        let seen = NearbyRecorder(id: peripheral.identifier, name: name, signal: rssi.intValue,
                                  lastSeen: .now, paired: paired.contains(peripheral.identifier))
        if let index = recorders.firstIndex(where: { $0.id == seen.id }) {
            recorders[index] = seen
        } else {
            recorders.append(seen)
            recorders.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
        }
    }

    func centralManager(_ central: CBCentralManager, didConnect peripheral: CBPeripheral) {
        presenceLog.info("connected")
        peripheral.discoverServices([Self.service])
        setup(for: peripheral)?.attach(peripheral)
    }

    func centralManager(_ central: CBCentralManager, didFailToConnect peripheral: CBPeripheral, error: Error?) {
        presenceLog.error("connect failed: \(String(describing: error), privacy: .public)")
        // Try again the next time it advertises.
        peripherals[peripheral.identifier] = nil
    }

    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral peripheral: CBPeripheral,
                        error: Error?) {
        presenceLog.info("disconnected: \(String(describing: error), privacy: .public)")
        setPaired(false, for: peripheral.identifier)
        setup(for: peripheral)?.linkDropped()
        link(for: peripheral)?.linkDropped()
        // A pending connection completes as soon as the Recorder wakes and advertises again.
        if peripherals[peripheral.identifier] != nil { central.connect(peripheral) }
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverServices error: Error?) {
        setup(for: peripheral)?.didDiscoverServices(peripheral)
        link(for: peripheral)?.didDiscoverServices(peripheral)
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.service }) else { return }
        peripheral.discoverCharacteristics([Self.pairingCheck, Self.settings], for: service)
    }

    func peripheral(_ peripheral: CBPeripheral, didDiscoverCharacteristicsFor service: CBService,
                    error: Error?) {
        setup(for: peripheral)?.didDiscoverCharacteristics(peripheral, for: service)
        link(for: peripheral)?.didDiscoverCharacteristics(peripheral, for: service)
        guard let check = service.characteristics?.first(where: { $0.uuid == Self.pairingCheck }) else { return }
        peripheral.readValue(for: check)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateValueFor characteristic: CBCharacteristic,
                    error: Error?) {
        setup(for: peripheral)?.didUpdateValue(peripheral, for: characteristic, error: error)
        link(for: peripheral)?.didUpdateValue(characteristic)
        if characteristic.uuid == Self.settings, let value = characteristic.value {
            presenceLog.info("settings: \(String(decoding: value, as: UTF8.self), privacy: .public)")
        }
        guard characteristic.uuid == Self.pairingCheck else { return }
        presenceLog.info("pairing check: \(String(describing: error), privacy: .public)")
        if error == nil {
            if !paired.contains(peripheral.identifier) { setClock(of: peripheral) }
            setPaired(true, for: peripheral.identifier)
            return
        }
        // macOS is still pairing; ask again shortly.
        Task { [weak self] in
            try? await Task.sleep(for: .seconds(2))
            guard self?.peripherals[peripheral.identifier] != nil, peripheral.state == .connected else { return }
            peripheral.readValue(for: characteristic)
        }
    }

    func peripheral(_ peripheral: CBPeripheral, didWriteValueFor characteristic: CBCharacteristic,
                    error: Error?) {
        setup(for: peripheral)?.didWriteValue(for: characteristic, error: error)
        link(for: peripheral)?.didWrite(characteristic, error: error)
    }

    func peripheral(_ peripheral: CBPeripheral, didUpdateNotificationStateFor characteristic: CBCharacteristic,
                    error: Error?) {
        link(for: peripheral)?.didUpdateNotificationState(characteristic, error: error)
    }

    /// At each connection, so that a journey to another zone or a new rule for the clock
    /// arrives too. The Recorder stores the zone only if it differs. Reading afterwards
    /// says in the log whether it has one.
    private func setClock(of peripheral: CBPeripheral) {
        guard let service = peripheral.services?.first(where: { $0.uuid == Self.service }),
              let settings = service.characteristics?.first(where: { $0.uuid == Self.settings }) else { return }
        peripheral.writeValue(RecorderClock.time(.now), for: settings, type: .withResponse)
        peripheral.writeValue(RecorderClock.zone(.current, from: .now), for: settings, type: .withResponse)
        peripheral.readValue(for: settings)
    }

    /// A connect that never lands (e.g. the Recorder restarted mid-attempt) stays
    /// pending forever; drop it so the next advertisement starts a fresh one.
    private func retryIfStuck(_ peripheral: CBPeripheral) {
        Task { [weak self] in
            try? await Task.sleep(for: .seconds(30))
            guard let self, self.peripherals[peripheral.identifier] === peripheral,
                  peripheral.state == .connecting else { return }
            presenceLog.info("connect timed out; retrying")
            self.peripherals[peripheral.identifier] = nil
            self.central?.cancelPeripheralConnection(peripheral)
        }
    }

    private func setPaired(_ isPaired: Bool, for id: UUID) {
        if isPaired { paired.insert(id) } else { paired.remove(id) }
        if let index = recorders.firstIndex(where: { $0.id == id }) { recorders[index].paired = isPaired }
    }

    private func prune() {
        let cutoff = Date.now.addingTimeInterval(-Self.timeout)
        recorders.removeAll { $0.lastSeen < cutoff }
    }
}
