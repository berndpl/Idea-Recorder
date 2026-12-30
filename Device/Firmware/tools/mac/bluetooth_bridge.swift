// A real Bluetooth link behind the socket of tests/contract/LINK.md, so that the strict test client of the simulator
// talks to a real Recorder unchanged. For phase 2 only: tools/deploy.py verify --only bluetooth
// Build: swiftc -O bluetooth_bridge.swift -o bridge -Xlinker -sectcreate -Xlinker __TEXT -Xlinker __info_plist -Xlinker Info.plist
// Use:   bridge <service number> <start of the name>   prints "ready <port>" once a Recorder was found.
// macOS asks once for permission, and at the first protected read whether to pair. Both are for a person to accept.
import CoreBluetooth
import Foundation

setvbuf(stdout, nil, _IOLBF, 0)
guard CommandLine.arguments.count == 3 else { print("usage: bridge <service number> <start of the name>"); exit(2) }
let service = CBUUID(string: CommandLine.arguments[1]), nameStart = CommandLine.arguments[2]

func quit(_ why: String) -> Never { print("stopped \(why)"); exit(1) }

final class Bridge: NSObject, CBCentralManagerDelegate, CBPeripheralDelegate {
  private var central: CBCentralManager!
  private var recorder: CBPeripheral?
  private var name = "", client: Int32 = -1, listener: Int32 = -1
  private var parts: [UInt8: CBCharacteristic] = [:]
  private var pairing = false, reading: [UInt8] = [], announced = false

  override init() {
    super.init()
    central = CBCentralManager(delegate: self, queue: .main)
    DispatchQueue.main.asyncAfter(deadline: .now() + 40) { if !self.announced { quit("no Recorder found within 40 seconds") } }
  }

  // ---- Radio -----------------------------------------------------------------------------
  func centralManagerDidUpdateState(_ c: CBCentralManager) {
    switch c.state {
    case .poweredOn: c.scanForPeripherals(withServices: [service])
    case .unauthorized: quit("Bluetooth is not allowed for this program")
    case .poweredOff: quit("Bluetooth is off")
    case .unsupported: quit("this Mac has no Bluetooth LE")
    default: break
    }
  }
  func centralManager(_ c: CBCentralManager, didDiscover p: CBPeripheral, advertisementData a: [String: Any], rssi: NSNumber) {
    let told = a[CBAdvertisementDataLocalNameKey] as? String ?? p.name ?? ""
    guard recorder == nil, told.hasPrefix(nameStart) else { return }
    recorder = p; name = told; p.delegate = self
    c.stopScan(); c.connect(p)
  }
  func centralManager(_ c: CBCentralManager, didConnect p: CBPeripheral) { p.discoverServices([service]) }
  func centralManager(_ c: CBCentralManager, didFailToConnect p: CBPeripheral, error: Error?) { quit("cannot connect") }
  func centralManager(_ c: CBCentralManager, didDisconnectPeripheral p: CBPeripheral, error: Error?) { quit("the link is gone") }
  func peripheral(_ p: CBPeripheral, didDiscoverServices error: Error?) {
    guard let s = p.services?.first(where: { $0.uuid == service }) else { quit("the service is missing") }
    p.discoverCharacteristics(nil, for: s)
  }
  func peripheral(_ p: CBPeripheral, didDiscoverCharacteristicsFor s: CBService, error: Error?) {
    for c in s.characteristics ?? [] { parts[[UInt8](c.uuid.data)[3]] = c }     // AA to AF, see LINK.md
    guard (0xAA...0xAE).allSatisfy({ parts[$0] != nil }) else { quit("a characteristic is missing") }
    listen()
  }

  // ---- Answers ---------------------------------------------------------------------------
  private func status(_ e: Error?) -> UInt8 {
    guard let e = e as NSError? else { return 0 }
    // 5 stands for every refusal that pairing would lift: authentication, encryption, key length.
    if e.domain == CBATTErrorDomain { return [5, 12, 15].contains(e.code) ? 5 : UInt8(clamping: e.code) }
    return 5
  }
  private func number(_ c: CBCharacteristic) -> UInt8 { [UInt8](c.uuid.data)[3] }
  func peripheral(_ p: CBPeripheral, didUpdateValueFor c: CBCharacteristic, error: Error?) {
    let n = number(c)
    if let i = reading.firstIndex(of: n) {          // the client never reads a characteristic that also notifies while it waits for one
      reading.remove(at: i)
      if pairing {
        pairing = false
        send("p", [error == nil ? 0 : 2])
        if error == nil { send("E", [1]) }
      } else { send("r", [n, status(error)] + (c.value ?? Data())) }
    } else if let v = c.value { send("N", [n] + v) }
  }
  func peripheral(_ p: CBPeripheral, didWriteValueFor c: CBCharacteristic, error: Error?) { send("w", [number(c), status(error)]) }
  func peripheral(_ p: CBPeripheral, didUpdateNotificationStateFor c: CBCharacteristic, error: Error?) { send("c", [number(c), status(error)]) }

  // ---- Socket, on this computer only -----------------------------------------------------
  private func listen() {
    listener = socket(AF_INET, SOCK_STREAM, 0)
    var a = sockaddr_in()
    a.sin_family = sa_family_t(AF_INET); a.sin_addr.s_addr = inet_addr("127.0.0.1")
    var size = socklen_t(MemoryLayout<sockaddr_in>.size)
    let ok = withUnsafeMutablePointer(to: &a) { $0.withMemoryRebound(to: sockaddr.self, capacity: 1) {
      bind(listener, $0, size) == 0 && Darwin.listen(listener, 1) == 0 && getsockname(listener, $0, &size) == 0 } }
    guard ok else { quit("no local port") }
    announced = true
    print("ready \(UInt16(bigEndian: a.sin_port))")
    Thread.detachNewThread { self.serve() }
  }
  private func serve() {
    while true {
      let s = accept(listener, nil, nil)
      guard s >= 0 else { continue }
      DispatchQueue.main.sync { client = s; send("A", [0] + Array(name.utf8)) }
      while let head = take(s, 3), let rest = take(s, Int(head[1]) | Int(head[2]) << 8) {
        DispatchQueue.main.async { self.obey(head[0], rest) }
      }
      DispatchQueue.main.sync { client = -1 }
      close(s)
    }
  }
  private func take(_ s: Int32, _ n: Int) -> [UInt8]? {
    var b = [UInt8](repeating: 0, count: n), at = 0
    while at < n {
      let got = b.withUnsafeMutableBytes { recv(s, $0.baseAddress! + at, n - at, 0) }
      if got <= 0 { return nil }
      at += got
    }
    return b
  }
  private func send(_ kind: Character, _ rest: [UInt8]) {
    guard client >= 0 else { return }
    let b = [kind.asciiValue!, UInt8(rest.count & 255), UInt8(rest.count >> 8)] + rest
    _ = b.withUnsafeBytes { Darwin.send(client, $0.baseAddress!, b.count, 0) }
  }
  private func obey(_ kind: UInt8, _ rest: [UInt8]) {
    guard let p = recorder else { return }
    let c = rest.first.flatMap { parts[$0] }
    switch Character(UnicodeScalar(kind)) {
    case "I": send("E", [0])                         // macOS does not tell whether it is paired; "P" finds out
    case "P": pairing = true; reading.append(0xAC); p.readValue(for: parts[0xAC]!)   // protected: macOS pairs if it must
    case "M":                                        // macOS chooses the packet size itself
      let mtu = p.maximumWriteValueLength(for: .withoutResponse) + 3
      send("m", [UInt8(mtu & 255), UInt8(mtu >> 8)])
    case "W": if let c { p.writeValue(Data(rest.dropFirst()), for: c, type: .withResponse) } else { send("w", [rest.first ?? 0, 10]) }
    case "R": if let c { reading.append(rest[0]); p.readValue(for: c) } else { send("r", [rest.first ?? 0, 10]) }
    case "C": if let c { p.setNotifyValue(rest.last == 1, for: c) } else { send("c", [rest.first ?? 0, 10]) }
    default: break                                   // "Z" cannot be done with a real radio
    }
  }
}

let bridge = Bridge()
RunLoop.main.run()
