// One computer looked at: the engine's yr_phone (libyremote viewer/phone.h) for Swift. The main thread's; the engine's
// news comes from its threads and is brought here once at a time.
import Foundation
import UIKit
import YRemoteEngine

public struct RemoteTarget {
    public var host = "", port: UInt16 = 0, key = "", password = ""
    public init(host: String, port: UInt16, key: String, password: String) { self.host = host; self.port = port; self.key = key; self.password = password }
}

public enum RemoteState: Int32 { case connecting = 0, asking, live, refused, closed }

/// Milliseconds, the middle of the last ones (0: none measured).
public struct RemoteFigures {
    public var fps = 0.0, rtt = 0, decode = 0.0, show = 0.0, input = 0.0, kbps = 0.0
    public var width = 0, height = 0
    public var decoded: UInt64 = 0, failed: UInt64 = 0
}

/// The figures apart from the session: what follows them is made anew each second, and an open menu must not be.
@MainActor public final class RemoteMeter: ObservableObject {
    @Published public fileprivate(set) var figures = RemoteFigures()
}

@MainActor public final class RemoteSession: ObservableObject {
    @Published public private(set) var state = RemoteState.connecting
    @Published public private(set) var why = ""
    @Published public private(set) var hostName = ""
    @Published public private(set) var displays = 0
    @Published public private(set) var display = 0
    @Published public private(set) var canControl = false
    @Published public private(set) var mods: UInt32 = 0
    public let meter = RemoteMeter()
    public private(set) var figures: RemoteFigures { get { meter.figures } set { meter.figures = newValue } }
    @Published public var keyboard = false
    @Published public var direct: Bool { didSet { if let p { yr_phone_touch_mode(p, Int32(direct ? YR_TOUCH_DIRECT : YR_TOUCH_PAD)) } } }
    @Published public private(set) var seen = false    // a picture came

    private(set) var p: OpaquePointer?
    var cursor: Int32 = 1
    var onNews: (() -> Void)?          // the screen's: look for a picture
    private var box: Unmanaged<NewsBox>?
    private var asked = (at: 0.0, frames: UInt64(0), bytes: UInt64(0))
    private var shows = Ring(), inputs = Ring()

    private static let started: Void = { yremote_phone_start() }()

    public init(_ t: RemoteTarget, sound: Bool = true) throws {
        _ = Self.started
        direct = UIDevice.current.userInterfaceIdiom == .pad
        let dir = FileManager.default.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("view", isDirectory: true)
        try FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        let b = NewsBox()
        let u = Unmanaged.passRetained(b)
        var err = [CChar](repeating: 0, count: 256)
        let mode = Int32(direct ? YR_TOUCH_DIRECT : YR_TOUCH_PAD)
        // (the engine copies what it keeps before yr_phone_open returns)
        let opened: OpaquePointer? = withCStrings([dir.path, UIDevice.current.name, t.host, t.key, t.password]) { s in
            var c = yr_phone_cfg()
            c.data_dir = s[0]
            c.name = s[1]
            c.host = s[2]
            c.port = t.port
            c.key = s[3]
            c.access_password = s[4]
            c.touch = mode
            c.sound = sound
            c.u = u.toOpaque()
            c.news = { u in Unmanaged<NewsBox>.fromOpaque(u!).takeUnretainedValue().post() }
            c.sign = { u, what in Unmanaged<NewsBox>.fromOpaque(u!).takeUnretainedValue().sign(what) }
            c.clip = { u, text, len in
                guard let u, let text, let s = String(data: Data(bytes: text, count: len), encoding: .utf8) else { return }
                Unmanaged<NewsBox>.fromOpaque(u).takeUnretainedValue().clip(s)
            }
            return yr_phone_open(&c, &err, err.count)
        }
        guard let opened else {
            u.release()
            throw NSError(domain: "yremote", code: 1, userInfo: [NSLocalizedDescriptionKey: String(cString: err)])
        }
        p = opened
        box = u
        b.session = self
        news()
    }

    public func close() {
        guard let q = p else { return }
        p = nil
        onNews = nil
        yr_phone_close(q)          // (no news after this)
        box?.release()
        box = nil
    }

    // MARK: the engine's news

    fileprivate func news() {
        guard let p else { return }
        var l = yr_phone_looks()
        yr_phone_look(p, &l)
        cursor = l.cursor
        let st = RemoteState(rawValue: l.state) ?? .closed
        if st != state { state = st }
        let w = withUnsafeBytes(of: l.why) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
        if w != why { why = w }
        let n = withUnsafeBytes(of: l.host_name) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
        if n != hostName { hostName = n }
        if Int(l.ndisplays) != displays { displays = Int(l.ndisplays) }
        if Int(l.display) != display { display = Int(l.display) }
        let control = l.grant & UInt32(YR_PERM_CONTROL) != 0
        if control != canControl { canControl = control }
        if l.mods != mods { mods = l.mods }
        onNews?()
    }

    fileprivate func sign(_ what: Int32) {
        if what == Int32(YR_TS_KEYS) { keyboard.toggle() }
        else { UIImpactFeedbackGenerator(style: .light).impactOccurred() }
    }

    fileprivate func clip(_ s: String) { UIPasteboard.general.string = s }

    /// A picture was on the glass at `at` (the engine's clock, microseconds): decoded -> shown, an input -> its picture shown.
    func shown(_ m: yr_pic_meta, at: UInt64) {
        guard at > m.t_decoded else { return }
        let ms = Double(at - m.t_decoded) / 1000
        shows.add(ms)
        if m.input_ms > 0 { inputs.add(m.input_ms + ms) }
    }
    func firstPicture() { if !seen { seen = true } }

    /// Once a second or so, while somebody looks at the figures.
    public func measure() {
        guard let p else { return }
        var s = yr_viewer_stats()
        yr_phone_stats(p, &s)
        let now = CACurrentMediaTime(), dt = now - asked.at
        var f = figures
        if asked.at > 0, dt > 0 {
            f.fps = Double(s.decoded &- asked.frames) / dt
            f.kbps = Double(s.bytes_in &- asked.bytes) * 8 / 1000 / dt
        }
        asked = (now, s.decoded, s.bytes_in)
        f.rtt = Int(s.rtt_ms)
        f.decode = s.decode_p50
        f.show = shows.middle
        f.input = inputs.middle
        f.decoded = s.decoded
        f.failed = s.decode_failed
        figures = f
    }
    func size(_ w: Int, _ h: Int) { if figures.width != w || figures.height != h { figures.width = w; figures.height = h } }

    // MARK: what the person does

    public func text(_ s: String) { if let p { yr_phone_text(p, s) } }
    public func tapKey(_ usage: UInt16) { if let p { yr_phone_tap_key(p, usage) } }
    public func key(_ usage: UInt16, _ down: Bool) { if let p { yr_phone_key(p, usage, down) } }
    public func mod(_ usage: UInt16) { if let p { yr_phone_mod(p, usage) } }
    public func paste() { if let p, let s = UIPasteboard.general.string { yr_phone_clip(p, s) } }
    public func show(display i: Int) { if let p { yr_phone_display(p, Int32(i)) } }
    public func zoom(_ z: Float) { if let p { yr_phone_zoom(p, z); onNews?() } }
    public func away() { if let p { yr_phone_away(p) } }
    public func back(after s: Double) { if let p { yr_phone_back(p, s) } }
    /// A finger that is not there (the measuring run).
    public func pretend(_ what: Int, _ x: Float, _ y: Float) {
        guard let p else { return }
        var f = yr_finger(id: 9999, x: x, y: y)
        yr_phone_fingers(p, Int32(what), &f, 1, CACurrentMediaTime())
        onNews?()
    }
    public func networkChanged() { if let p { yr_phone_network_changed(p) } }
}

/// What the engine's threads hold: one trip to the main thread at a time, whatever comes meanwhile is seen by it.
private final class NewsBox: @unchecked Sendable {
    @MainActor weak var session: RemoteSession?
    private let lock = NSLock()
    private var due = false

    func post() {
        lock.lock()
        let go = !due
        due = true
        lock.unlock()
        guard go else { return }
        DispatchQueue.main.async {
            self.lock.lock()
            self.due = false
            self.lock.unlock()
            MainActor.assumeIsolated { self.session?.news() }
        }
    }
    func sign(_ what: Int32) { DispatchQueue.main.async { MainActor.assumeIsolated { self.session?.sign(what) } } }
    func clip(_ s: String) { DispatchQueue.main.async { MainActor.assumeIsolated { self.session?.clip(s) } } }
}

private struct Ring {
    private var v = [Double](), at = 0
    mutating func add(_ x: Double) { if v.count < 128 { v.append(x) } else { v[at % 128] = x }; at += 1 }
    var middle: Double { v.isEmpty ? 0 : v.sorted()[v.count / 2] }
}

private func withCStrings<R>(_ s: [String], _ body: ([UnsafePointer<CChar>?]) -> R) -> R {
    let c = s.map { strdup($0) }
    defer { c.forEach { free($0) } }
    return body(c.map { UnsafePointer($0) })
}
