// Direct keys and access passwords, kept in this device's Keychain only (never in a backup or iCloud), each by the
// computer it is for.
import Foundation
import Security

enum Secrets {
    enum Kind: String { case key, password }

    private static func query(_ kind: Kind?, _ target: String?) -> [String: Any] {
        var q: [String: Any] = [kSecClass as String: kSecClassGenericPassword, kSecAttrService as String: "best.yai.yremote.secrets"]
        if let kind, let target { q[kSecAttrAccount as String] = "\(kind.rawValue):\(target)" }
        return q
    }
    static func put(_ kind: Kind, _ target: String, _ value: String) {
        let q = query(kind, target)
        SecItemDelete(q as CFDictionary)
        guard !value.isEmpty else { return }
        SecItemAdd(q.merging([kSecValueData as String: Data(value.utf8), kSecAttrAccessible as String: kSecAttrAccessibleWhenUnlockedThisDeviceOnly]) { $1 } as CFDictionary, nil)
    }
    static func get(_ kind: Kind, _ target: String) -> String {
        var out: CFTypeRef?
        let q = query(kind, target).merging([kSecReturnData as String: true, kSecMatchLimit as String: kSecMatchLimitOne]) { $1 }
        guard SecItemCopyMatching(q as CFDictionary, &out) == errSecSuccess, let d = out as? Data else { return "" }
        return String(decoding: d, as: UTF8.self)
    }
    static func forget(_ target: String) { put(.key, target, ""); put(.password, target, "") }
    static func clear() { SecItemDelete(query(nil, nil) as CFDictionary) }
}
