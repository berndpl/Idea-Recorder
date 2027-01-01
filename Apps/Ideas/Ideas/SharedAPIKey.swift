import Foundation
import Security

/// The OpenAI key entered last in Ideas, so that every Recorder can run on it. A Recorder only
/// tells its last four characters, so the key itself has to stay on this Mac: in its Keychain,
/// never synced elsewhere. Tests keep it in memory instead.
final class SharedAPIKey: @unchecked Sendable {
    private let keychain: Bool
    private var memory: String?
    private static let service = "de.plontsch.ideas.openai-key"

    private init(keychain: Bool) { self.keychain = keychain }
    static let keychain = SharedAPIKey(keychain: true)
    static func inMemory() -> SharedAPIKey { SharedAPIKey(keychain: false) }

    private var query: [String: Any] {
        [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: Self.service,
         kSecAttrAccount as String: "all recorders", kSecAttrSynchronizable as String: false]
    }

    func read() -> String? {
        guard keychain else { return memory }
        var found: AnyObject?
        var ask = query
        ask[kSecReturnData as String] = true
        guard SecItemCopyMatching(ask as CFDictionary, &found) == errSecSuccess, let data = found as? Data else { return nil }
        return String(data: data, encoding: .utf8)
    }

    func write(_ key: String) {
        guard keychain else { memory = key; return }
        let data = Data(key.utf8)
        if SecItemUpdate(query as CFDictionary, [kSecValueData as String: data] as CFDictionary) == errSecItemNotFound {
            var add = query
            add[kSecValueData as String] = data
            add[kSecAttrAccessible as String] = kSecAttrAccessibleWhenUnlocked
            SecItemAdd(add as CFDictionary, nil)
        }
    }

    func remove() {
        guard keychain else { memory = nil; return }
        SecItemDelete(query as CFDictionary)
    }

    /// What a Recorder shows of this key.
    static func hint(of key: String) -> String { String(key.suffix(4)) }
}
