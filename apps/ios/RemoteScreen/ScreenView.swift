// The screen: the picture, the pointer over it, the fingers and the keyboard. No rule here: the fingers go to the engine,
// which says where the picture and the pointer are (libyremote viewer/touch.h).
import SwiftUI
import UIKit
import YRemoteEngine

public struct RemoteScreen: UIViewRepresentable {
    @ObservedObject var session: RemoteSession
    public init(_ s: RemoteSession) { session = s }
    public func makeUIView(context: Context) -> ScreenView { ScreenView(session) }
    public func updateUIView(_ v: ScreenView, context: Context) { v.follow() }
    public static func dismantleUIView(_ v: ScreenView, coordinator: ()) { v.end() }
}

public final class ScreenView: UIView {
    public override class var layerClass: AnyClass { CAMetalLayer.self }
    private let session: RemoteSession
    private var painter: Painter?
    private let pointer = Pointer()
    private let field = KeyField()
    private let marked = UILabel()
    private var link: CADisplayLink?
    private var dirty = true
    private var meta: yr_pic_meta?       // of a picture not drawn yet
    private var ids = [ObjectIdentifier: Int32](), nextID: Int32 = 1
    private var cover: CGFloat = 0
    private var idle = 0

    init(_ s: RemoteSession) {
        session = s
        super.init(frame: .zero)
        isMultipleTouchEnabled = true
        isAccessibilityElement = true
        accessibilityIdentifier = "screen"
        accessibilityTraits = .allowsDirectInteraction
        backgroundColor = .black
        painter = Painter(layer: layer as! CAMetalLayer)
        layer.addSublayer(pointer)
        field.session = s
        field.onMarked = { [weak self] t in self?.composing(t) }
        addSubview(field)
        marked.backgroundColor = .secondarySystemBackground
        marked.font = .systemFont(ofSize: 20)
        marked.layer.cornerRadius = 6
        marked.clipsToBounds = true
        marked.isHidden = true
        addSubview(marked)
        s.onNews = { [weak self] in self?.news() }
        NotificationCenter.default.addObserver(self, selector: #selector(keys(_:)), name: UIResponder.keyboardWillChangeFrameNotification, object: nil)
        let l = CADisplayLink(target: self, selector: #selector(frame(_:)))
        l.preferredFrameRateRange = CAFrameRateRange(minimum: 60, maximum: 120, preferred: 120)
        l.add(to: .main, forMode: .common)
        link = l
    }
    required init?(coder: NSCoder) { fatalError() }

    func end() {
        link?.invalidate()
        link = nil
        session.onNews = nil
        NotificationCenter.default.removeObserver(self)
    }

    public override var canBecomeFirstResponder: Bool { true }
    public override func didMoveToWindow() { if window != nil { becomeFirstResponder() } }   // (a real keyboard's keys)

    /// SwiftUI's news: the keyboard wanted or not, the bar's modifiers.
    func follow() {
        field.bar(mods: session.mods, mac: Int(session.hostOS) <= YR_OS_MAC)
        if session.keyboard != field.isFirstResponder {
            if session.keyboard { field.becomeFirstResponder() } else { becomeFirstResponder() }
        }
    }

    // MARK: drawing

    public override func layoutSubviews() {
        super.layoutSubviews()
        let k = window?.screen.nativeScale ?? 3
        (layer as! CAMetalLayer).contentsScale = k
        (layer as! CAMetalLayer).drawableSize = CGSize(width: bounds.width * k, height: bounds.height * k)
        area()
    }

    private func area() {
        guard let p = session.p, bounds.width > 0 else { return }
        yr_phone_area(p, Float(bounds.width), Float(bounds.height), Float(window?.screen.nativeScale ?? 3), Float(cover))
        wake()
    }

    private func wake() { dirty = true; idle = 0; link?.isPaused = false }

    private func news() {
        guard let p = session.p else { return }
        var pic = yr_vpic(), m = yr_pic_meta()
        if yr_phone_picture(p, &pic, &m), let img = pic.image {
            let b = Unmanaged<CVPixelBuffer>.fromOpaque(img).takeRetainedValue()   // (ours now: yr_vdec_release's part)
            painter?.take(b)
            meta = m
            session.size(Int(pic.w), Int(pic.h))
            session.firstPicture()
            wake()
            draw()       // (at once, not at the next frame's beginning: it is on the glass one frame sooner)
        } else { wake() }
    }

    private func draw() {
        guard let p = session.p, let painter else { return }
        var r = yr_phone_place_t()
        yr_phone_place(p, &r)
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        pointer.isHidden = painter.picture == nil || !session.canControl
        pointer.show(session.cursor)
        pointer.position = CGPoint(x: CGFloat(r.px), y: CGFloat(r.py))
        CATransaction.commit()
        let m = meta
        let ok = painter.draw(CGRect(x: CGFloat(r.x), y: CGFloat(r.y), width: CGFloat(r.w), height: CGFloat(r.h)), shown: m.map { m in
            { [weak session] at in
                guard at > 0 else { return }
                DispatchQueue.main.async { MainActor.assumeIsolated { session?.shown(m, at: UInt64(at * 1e6)) } }
            }
        })
        if ok { dirty = false; meta = nil }
    }

    @objc private func frame(_ l: CADisplayLink) {
        guard let p = session.p else { return }
        if yr_phone_tick(p, CACurrentMediaTime()) { dirty = true; idle = 0 }
        if dirty { draw() } else { idle += 1 }
        if idle > 30 { l.isPaused = true }    // (nothing for half a second: no frame until something happens)
    }

    // MARK: fingers

    private func give(_ what: Int, _ t: Set<UITouch>, _ e: UIEvent?) {
        guard let p = session.p else { return }
        var f = [yr_finger]()
        for x in t {
            let k = ObjectIdentifier(x), at = x.location(in: self)
            if what == YR_TP_DOWN { ids[k] = nextID; nextID &+= 1 }
            guard let id = ids[k] else { continue }
            f.append(yr_finger(id: id, x: Float(at.x), y: Float(at.y)))
            if what == YR_TP_UP || what == YR_TP_CANCEL { ids[k] = nil }
        }
        yr_phone_fingers(p, Int32(what), f, Int32(f.count), e?.timestamp ?? CACurrentMediaTime())
        wake()
    }
    public override func touchesBegan(_ t: Set<UITouch>, with e: UIEvent?) { give(Int(YR_TP_DOWN), t, e) }
    public override func touchesMoved(_ t: Set<UITouch>, with e: UIEvent?) { give(Int(YR_TP_MOVE), t, e) }
    public override func touchesEnded(_ t: Set<UITouch>, with e: UIEvent?) { give(Int(YR_TP_UP), t, e) }
    public override func touchesCancelled(_ t: Set<UITouch>, with e: UIEvent?) { ids.removeAll(); give(Int(YR_TP_CANCEL), t, e) }

    // MARK: keys

    public override func pressesBegan(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, true, session) { super.pressesBegan(p, with: e) } }
    public override func pressesEnded(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session) { super.pressesEnded(p, with: e) } }
    public override func pressesCancelled(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session) { super.pressesCancelled(p, with: e) } }

    @objc private func keys(_ n: Notification) {
        guard let end = n.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? CGRect, let window else { return }
        let r = convert(window.convert(end, from: nil), from: window)
        cover = max(0, bounds.maxY - r.minY)
        area()
    }

    private func composing(_ t: String) {
        marked.isHidden = t.isEmpty
        marked.text = " \(t) "
        marked.sizeToFit()
        marked.center = CGPoint(x: bounds.midX, y: bounds.height - cover - marked.bounds.height)
    }
}
