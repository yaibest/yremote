// One computer looked at: the engine's yr_phone (libyremote viewer/phone.h) for Swift. The main thread's; the engine's
// news comes from its threads and is brought here once at a time.
import Foundation
import UIKit
import YRemoteEngine

public enum RemoteState: Int32 { case connecting = 0, asking, live, refused, closed }

/// Milliseconds, the middle of the last ones (0: none measured).
public struct RemoteFigures {
    public var fps = 0.0, rtt = 0, decode = 0.0, show = 0.0, input = 0.0, kbps = 0.0
    public var width = 0, height = 0
    public var decoded: UInt64 = 0, failed: UInt64 = 0
}

/// What the display over there can show: its own setting, what it shows now, the one that fits this screen best, all of them.
public struct RemoteSizes {
    public struct Size: Hashable { public let w, h: Int }
    public let own: Size, now: Size, fit: Size?, all: [Size]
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
    @Published public private(set) var mods: UInt32 = 0        // the drawn modifiers down; those that stay so
    @Published public private(set) var locked: UInt32 = 0
    public let meter = RemoteMeter()
    public private(set) var figures: RemoteFigures { get { meter.figures } set { meter.figures = newValue } }
    @Published public var keyboard = false
    @Published public var board = BoardPage.typing             // which page of it
    @Published public var direct: Bool { didSet { if let p { yr_phone_touch_mode(p, Int32(direct ? YR_TOUCH_DIRECT : YR_TOUCH_PAD)) } } }
    @Published public private(set) var seen = false    // a picture came
    @Published public private(set) var hostOS: Int32 = 0       // YR_OS_*, 0 not known yet
    @Published public private(set) var files = false           // the tools granted, and the host has them
    @Published public private(set) var terminals = false
    @Published public private(set) var sas = false
    @Published public private(set) var modes = false           // the display can be given another resolution (sizes, size)
    @Published public private(set) var zoomed = false          // larger than whole here
    /// Only watched: nothing is sent, the fingers move the picture here.
    @Published public var lookOnly = false { didSet { if let p, lookOnly != oldValue { yr_phone_look_only(p, lookOnly); onNews?() } } }
    /// What the fingers and keys do reaches the other computer.
    public var acts: Bool { canControl && !lookOnly }
    public var speed: Float = 1 { didSet { if let p { yr_phone_speed(p, speed) } } }           // the pad's pointer: YR_TOUCH_SPEED_*
    public var keymap = Int32(YR_KM_AUTO) { didSet { if let p { yr_phone_keymap(p, keymap) } } }   // a real keyboard's: YR_KM_*
    /// With a real keyboard: what types goes through this device's input method, and as text.
    @Published public var typing = false
    @Published public private(set) var picture: Bool           // false: opened for the tools only, so far
    @Published public var muted = false { didSet { if let v = viewer { yr_viewer_volume(v, muted ? 0 : 1) } } }
    @Published public var quality: Int32 = 1 { didSet { if let v = viewer { yr_viewer_mode(v, quality) } } }   // YR_Q_*
    /// The tools' own (an app that has them): what came, lent for the call; the tasks' list changed.
    public var onFiles: ((yr_fs_reply) -> Void)?
    public var onTerminal: ((yr_term_ev) -> Void)?
    public var onTasks: (() -> Void)?
    public var viewer: OpaquePointer? { p.flatMap { yr_phone_viewer($0) } }

    private(set) var p: OpaquePointer?
    var cursor: Int32 = 1
    var onNews: (() -> Void)?          // the screen's: look for a picture
    private var box: Unmanaged<NewsBox>?
    private var asked = (at: 0.0, frames: UInt64(0), bytes: UInt64(0))
    private var shows = Ring(), inputs = Ring()

    /// open: which computer and how is the caller's to say; it gets the hooks, the touch mode, the sound filled in, and calls
    /// yr_phone_open or yr_book_connect (its last two: where a failure's words go).
    public init(sound: Bool = true, toolsOnly: Bool = false, open: (inout yr_phone_cfg, UnsafeMutablePointer<CChar>, Int) -> OpaquePointer?) throws {
        direct = UIDevice.current.userInterfaceIdiom == .pad
        picture = !toolsOnly
        let b = NewsBox()
        let u = Unmanaged.passRetained(b)
        var err = [CChar](repeating: 0, count: 256)
        let mode = Int32(direct ? YR_TOUCH_DIRECT : YR_TOUCH_PAD)
        var c = yr_phone_cfg()
        c.touch = mode
        c.sound = sound
        c.tools_only = toolsOnly
        c.u = u.toOpaque()
        c.news = { u in Unmanaged<NewsBox>.fromOpaque(u!).takeUnretainedValue().post() }
        c.sign = { u, what in Unmanaged<NewsBox>.fromOpaque(u!).takeUnretainedValue().sign(what) }
        c.clip = { u, text, len in
            guard let u, let text, let s = String(data: Data(bytes: text, count: len), encoding: .utf8) else { return }
            Unmanaged<NewsBox>.fromOpaque(u).takeUnretainedValue().clip(s)
        }
        let opened = open(&c, &err, err.count)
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
        if l.locked != locked { locked = l.locked }
        if l.host_os != hostOS { hostOS = l.host_os }
        if l.files != files { files = l.files }
        if l.terms != terminals { terminals = l.terms }
        if l.sas != sas { sas = l.sas }
        if l.modes != modes { modes = l.modes }
        while let q = self.p, let e = yr_phone_next(q) {
            if e.pointee.is_fs { onFiles?(e.pointee.fs) } else { onTerminal?(e.pointee.term) }
            yr_phone_ev_free(e)
        }
        if l.tasks { onTasks?() }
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
    func zoom(is z: Float) { if zoomed != (z > 1.01) { zoomed = z > 1.01 } }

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
    /// A real keyboard's. False: it is this device's input method's.
    public func key(_ usage: UInt16, _ down: Bool, composing: Bool = false) -> Bool {
        guard let p else { return true }
        defer { onNews?() }                       // (a key held is sent again by the frames)
        return yr_phone_key(p, usage, down, composing)
    }
    func types(_ on: Bool) { if let p { yr_phone_typing(p, on) } }
    /// A button on the screen (YR_BTN_*), where the pointer is.
    public func button(_ b: Int, _ down: Bool) { if let p { yr_phone_button(p, Int32(b), down); onNews?() } }
    /// Every window side by side, or the bare desktop.
    public func windows() { if let p { yr_phone_desk(p, Int32(YR_PD_WINDOWS)) } }
    public func desktop() { if let p { yr_phone_desk(p, Int32(YR_PD_DESKTOP)) } }
    public func sizes() -> RemoteSizes? {
        var d = yr_dmodes(), fit = yr_dmode()
        guard let p, yr_phone_modes(p, &d, &fit) else { return nil }
        func of(_ m: yr_dmode) -> RemoteSizes.Size { .init(w: Int(m.w), h: Int(m.h)) }
        let n = Int(d.n), all = withUnsafeBytes(of: d.m) { $0.bindMemory(to: yr_dmode.self).prefix(n).map(of) }
        return RemoteSizes(own: of(d.own), now: of(d.now), fit: fit.w > 0 ? of(fit) : nil, all: all)
    }
    /// nil: the computer's own again.
    public func size(_ s: RemoteSizes.Size?) { if let p { yr_phone_mode(p, UInt16(s?.w ?? 0), UInt16(s?.h ?? 0)) } }
    /// A finger on a key of the drawn keyboard, or off it.
    func padKey(_ usage: UInt16, _ down: Bool) { if let p { yr_phone_pad_key(p, usage, down); onNews?() } }
    /// YR_SC_*: its keys pressed; how they are written over there.
    func shortcut(_ i: Int) { if let p { yr_phone_shortcut(p, Int32(i)) } }
    func shortcutKeys(_ i: Int) -> String {
        var b = [CChar](repeating: 0, count: 48)
        yr_sc_label(Int32(i), hostOS, &b, 48)
        return String(cString: b)
    }
    public func mod(_ usage: UInt16) { if let p { yr_phone_mod(p, usage) } }
    public func paste() { if let p, let s = UIPasteboard.general.string { yr_phone_clip(p, s) } }
    public func show(display i: Int) { if let p { yr_phone_display(p, Int32(i)) } }
    public func zoom(_ z: Float) { if let p { yr_phone_zoom(p, z); onNews?() } }
    /// As high as what is left of the screen above a pad (yr_touch_fill), or whole; until the person chooses a size.
    public func fill(_ on: Bool) { if let p { yr_phone_fill(p, on); onNews?() } }
    /// The picture too, of a session opened for its tools.
    public func showPicture() { if let p, !picture { picture = true; yr_phone_picture_on(p) } }
    /// Another page in front: the picture stops meanwhile, the connection and the tools go on.
    public func cover(_ on: Bool) { if let p { yr_phone_cover(p, on) } }
    public func sendSAS() { if let v = viewer { yr_viewer_sas(v) } }
    /// The path it took (YR_PATH_*). Waits for the engine a moment: not each frame.
    public var path: Int32 { guard let p else { return 0 }; var s = yr_viewer_stats(); yr_phone_stats(p, &s); return s.path }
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
