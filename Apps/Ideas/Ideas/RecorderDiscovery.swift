import Foundation
import Observation

struct DiscoveredRecorder: Identifiable {
    let id: String
    let name: String
    let address: String
}

@MainActor @Observable
final class RecorderDiscovery: NSObject, @preconcurrency NetServiceBrowserDelegate, @preconcurrency NetServiceDelegate {
    private let browser = NetServiceBrowser()
    private var services: [String: NetService] = [:]
    private(set) var recorders: [DiscoveredRecorder] = []
    private(set) var message = "Looking for a Recorder…"
    private var watchdog: Task<Void, Never>?

    func start() {
        browser.delegate = self
        message = "Looking for a Recorder…"
        browser.searchForServices(ofType: "_ideas._tcp.", inDomain: "local.")
        // A Recorder waking from sleep can announce itself before its address
        // resolves, and a resolve that fails is never retried by Bonjour. So look
        // again: resolve those still without an address, or browse anew if none is known.
        watchdog?.cancel()
        watchdog = Task { [weak self] in
            while !Task.isCancelled {
                try? await Task.sleep(for: .seconds(15))
                self?.lookAgainIfNeeded()
            }
        }
    }

    /// Tries every service without an address again, or restarts the browse.
    func lookAgainIfNeeded() {
        if services.isEmpty {
            browser.stop()
            browser.searchForServices(ofType: "_ideas._tcp.", inDomain: "local.")
        } else {
            for (id, service) in services where !recorders.contains(where: { $0.id == id }) {
                service.stop()
                service.resolve(withTimeout: 5)
            }
        }
    }

    func stop() {
        watchdog?.cancel()
        watchdog = nil
        browser.stop()
        services.values.forEach { $0.stop() }
        services.removeAll()
        recorders.removeAll()
    }

    func netServiceBrowser(_ browser: NetServiceBrowser, didFind service: NetService, moreComing: Bool) {
        let id = key(service)
        services[id]?.stop()
        services[id] = service
        service.delegate = self
        service.resolve(withTimeout: 5)
    }

    func netServiceBrowser(_ browser: NetServiceBrowser, didRemove service: NetService, moreComing: Bool) {
        let id = key(service)
        services.removeValue(forKey: id)?.stop()
        recorders.removeAll { $0.id == id }
        if recorders.isEmpty { message = "No Recorder online" }
    }

    func netServiceBrowser(_ browser: NetServiceBrowser, didNotSearch errorDict: [String: NSNumber]) {
        message = "Discovery unavailable. Check Local Network access or enter the IP."
    }

    func netServiceDidResolveAddress(_ service: NetService) {
        let id = key(service)
        guard services[id] === service, service.port > 0 else { return }
        // The resolved IPv4 address: every request by .local name costs a
        // multicast lookup (seconds), and a renamed host can linger in caches.
        guard let host = Self.ipv4(service.addresses ?? []) ?? service.hostName.map({
            $0.hasSuffix(".") ? String($0.dropLast()) : $0
        }) else { return }
        let address = service.port == 80 ? host : "\(host):\(service.port)"
        guard (try? RecorderAddress(address)) != nil else { return }
        recorders.removeAll { $0.id == id }
        recorders.append(DiscoveredRecorder(id: id, name: service.name, address: address))
        recorders.sort { $0.name.localizedStandardCompare($1.name) == .orderedAscending }
    }

    private static func ipv4(_ addresses: [Data]) -> String? {
        for data in addresses where data.count >= MemoryLayout<sockaddr_in>.size {
            let ip: String? = data.withUnsafeBytes { raw in
                var socket = raw.loadUnaligned(as: sockaddr_in.self)
                guard socket.sin_family == sa_family_t(AF_INET) else { return nil }
                var buffer = [CChar](repeating: 0, count: Int(INET_ADDRSTRLEN))
                guard inet_ntop(AF_INET, &socket.sin_addr, &buffer, socklen_t(buffer.count)) != nil else { return nil }
                return String(cString: buffer)
            }
            if let ip { return ip }
        }
        return nil
    }

    func netService(_ service: NetService, didNotResolve errorDict: [String: NSNumber]) {
        guard services[key(service)] === service, recorders.isEmpty else { return }
        message = "Recorder found, but its address couldn’t be resolved."
    }

    private func key(_ service: NetService) -> String {
        "\(service.name)|\(service.type)|\(service.domain)"
    }
}
