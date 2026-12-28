// The phone's computers, its platform and account: the engine's yr_book (libyremote viewer/book.h) for SwiftUI. The main
// thread's; no rule of its own.
import Foundation
import RemoteScreen
import UIKit
import YRemoteEngine

struct Computer: Identifiable, Hashable {
    var id: String { target }
    let target: String, name: String, sub: String, group: Int, online: Int, os: Int, saved: Bool, paired: Bool, last: Date?
    var isNumber: Bool { yr_target_number(target) }
}

struct Platform: Equatable { var id = "", name = "", address = "", busy = false, why: Int32 = 0, text = "" }
struct Account: Equatable { var number: UInt64 = 0, login = "", busy = false, linking = false, url = "", code = "", why: Int32 = 0, text = "" }

/// A computer's QR code or link (proto/invite.h).
struct Invite: Equatable {
    let number: UInt64, code: String, platform: String, address: String
    init?(_ text: String) {
        var v = yr_invite()
        guard text.utf8.count < Int(YR_INVITE_MAX), yr_invite_parse(text, text.utf8.count, &v) else { return nil }
        number = v.number
        code = cText(v.code)
        platform = cText(v.platform)
        address = cText(v.address)
    }
}

/// A C array of characters ending with NUL.
func cText<T>(_ a: T) -> String { withUnsafeBytes(of: a) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) } }

func numberText(_ n: UInt64) -> String {
    var b = [CChar](repeating: 0, count: 32)
    yr_number_text(n, &b, b.count)
    return String(cString: b)
}

@MainActor final class Book: ObservableObject {
    @Published private(set) var computers = [Computer]()
    @Published private(set) var more = false
    @Published private(set) var platform = Platform()
    @Published private(set) var account = Account()

    private var b: OpaquePointer?
    private let bell = Bell()
    private var room = [yr_home_entry](repeating: yr_home_entry(), count: Int(YR_CARDS_MAX) + 16 + Int(YR_ACCOUNT_DEVICES))

    init(dir: URL? = nil) {
        yremote_phone_start()
        let dir = dir ?? FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("yremote", isDirectory: true)
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        var kept = dir     // (the identities in it are this device's own: never in a backup)
        var v = URLResourceValues()
        v.isExcludedFromBackup = true
        try? kept.setResourceValues(v)
        var c = yr_book_cfg()
        c.u = Unmanaged.passUnretained(bell).toOpaque()        // (as long as the app)
        c.news = { u in Unmanaged<Bell>.fromOpaque(u!).takeUnretainedValue().ring() }
        b = dir.path.withCString { d in UIDevice.current.name.withCString { n in c.data_dir = d; c.name = n; return yr_book_open(&c) } }
        bell.heard = { [weak self] in self?.look() }
        look()
    }

    func look() {
        guard let b else { return }
        var others = false
        let n = Int(yr_book_list(b, &room, Int32(room.count), &others))
        let list = room[..<n].map { e in
            Computer(target: cText(e.target), name: cText(e.name), sub: cText(e.sub), group: Int(e.group), online: Int(e.online), os: Int(e.os), saved: e.pinned,
                     paired: e.recent >= 0, last: e.last > 0 ? Date(timeIntervalSince1970: TimeInterval(e.last)) : nil)
        }
        if list != computers { computers = list }
        if more != others { more = others }
        var p = yr_book_platform()
        yr_book_platform_look(b, &p)
        let pl = Platform(id: cText(p.id), name: cText(p.name), address: cText(p.address), busy: p.busy, why: p.why, text: cText(p.text))
        if pl != platform { platform = pl }
        var s = yr_account_state()
        yr_account_look(yr_book_account(b), &s)
        let ac = Account(number: s.account, login: cText(s.login), busy: s.busy, linking: s.linking, url: cText(s.url), code: cText(s.code), why: s.why, text: cText(s.text))
        if ac != account { account = ac }
    }

    // MARK: the platform and the account

    func usePlatform(_ address: String, id: String = "") { yr_book_platform_use(b, address, id); look() }
    func removePlatform() { yr_book_platform_clear(b); look() }
    func login(_ name: String, _ password: String) { yr_account_login(yr_book_account(b), name, password); look() }
    func link() { yr_account_link(yr_book_account(b)); look() }
    func linkStop() { yr_account_link_stop(yr_book_account(b)); look() }
    func logout() { yr_account_logout(yr_book_account(b)); look() }
    func refresh() { yr_account_list(yr_book_account(b)); look() }

    // MARK: the computers

    static func target(_ typed: String) -> String? {
        var out = [CChar](repeating: 0, count: 128)
        return yr_book_target(typed, &out, out.count) == Int32(YR_TARGET_BAD) ? nil : String(cString: out)
    }
    func computer(_ target: String) -> Computer? { computers.first { $0.target == target } }
    func save(_ c: Computer, _ on: Bool) -> Bool { defer { look() }; return yr_book_save(b, c.target, c.name, on) }
    func rename(_ target: String, _ note: String) { _ = yr_book_rename(b, target, note); look() }
    func forget(_ target: String) { yr_book_forget(b, target); Secrets.forget(target); look() }
    func clear() { yr_book_clear(b); Secrets.clear(); look() }

    /// The engine started for it: the session's own to close.
    func connect(_ target: String, secret: String, password: String, toolsOnly: Bool, sound: Bool) throws -> RemoteSession {
        try RemoteSession(sound: sound, toolsOnly: toolsOnly) { c, err, cap in
            password.withCString { pw in
                c.access_password = pw
                return yr_book_connect(b, target, secret, &c, err, cap)
            }
        }
    }
    func reached(_ target: String, name: String, os: Int32, path: Int32) { yr_book_reached(b, target, name, os, path); look() }
}

/// The engine's threads ring it; the main thread hears it once, however often.
private final class Bell: @unchecked Sendable {
    var heard: (@MainActor () -> Void)?
    private let lock = NSLock()
    private var due = false
    func ring() {
        lock.lock()
        let go = !due
        due = true
        lock.unlock()
        guard go else { return }
        DispatchQueue.main.async {
            self.lock.lock()
            self.due = false
            self.lock.unlock()
            MainActor.assumeIsolated { self.heard?() }
        }
    }
}
