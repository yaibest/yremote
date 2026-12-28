// The screen: the picture, the pointer over it, the fingers, a mouse and the keyboards. No rule here: what they do goes to
// the engine, which says where the picture and the pointer are (libyremote viewer/touch.h).
import GameController
import SwiftUI
import UIKit
import YRemoteEngine

public struct RemoteScreen: UIViewRepresentable {
    @ObservedObject var session: RemoteSession
    let low: CGFloat, fill: Bool, split: Bool, front: Bool, words: BoardWords
    /// low: how much of its lower part something else is drawn over (a pad): the picture is above it, the fingers there are the
    /// screen's all the same. fill: the picture as high as what is left (yr_touch_fill). split: a pad is under it, and the picture's fingers are its own
    /// (yr_touch_split). front: a real keyboard's keys are its.
    public init(_ s: RemoteSession, words: BoardWords, low: CGFloat = 0, fill: Bool = false, split: Bool = false, front: Bool = true) {
        session = s; self.words = words; self.low = low; self.fill = fill; self.split = split; self.front = front
    }
    public func makeUIView(context: Context) -> ScreenView { ScreenView(session, words) }
    public func updateUIView(_ v: ScreenView, context: Context) { v.follow(low: low, fill: fill, split: split, front: front) }
    public static func dismantleUIView(_ v: ScreenView, coordinator: ()) { v.end() }
}

public final class ScreenView: UIView, UIGestureRecognizerDelegate, UIPointerInteractionDelegate {
    public override class var layerClass: AnyClass { CAMetalLayer.self }
    private let session: RemoteSession
    private var painter: Painter?
    private let pointer = Pointer()
    private let field: KeyField
    private let marked = UILabel()
    private var link: CADisplayLink?
    private var dirty = true
    private var meta: yr_pic_meta?       // of a picture not drawn yet
    private var ids = [ObjectIdentifier: Int32](), nextID: Int32 = 1
    private var low: CGFloat = 0, keyboard: CGFloat = 0     // (both from the bottom: the larger one covers)
    private var cover: CGFloat { max(low, keyboard) }
    private var fill = false, split = false, front = false
    private var idle = 0
    private var hard = GCKeyboard.coalesced != nil          // a real keyboard is there
    private var held: UIEvent.ButtonMask = []               // the mouse's
    private var over = CGRect.zero                          // where the picture is seen: the mouse's own pointer is not shown on it
    private lazy var hides = UIPointerInteraction(delegate: self)

    init(_ s: RemoteSession, _ w: BoardWords) {
        session = s
        field = KeyField(w)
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
        let c = NotificationCenter.default
        c.addObserver(self, selector: #selector(keys(_:)), name: UIResponder.keyboardWillChangeFrameNotification, object: nil)
        c.addObserver(self, selector: #selector(hardKeys), name: .GCKeyboardDidConnect, object: nil)
        c.addObserver(self, selector: #selector(hardKeys), name: .GCKeyboardDidDisconnect, object: nil)
        mouse()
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
    public override func didMoveToWindow() { focus() }

    /// SwiftUI's news: the keyboard wanted or not, the bar's modifiers, what is around the picture.
    func follow(low l: CGFloat, fill f: Bool, split s: Bool, front t: Bool) {
        field.bar(mods: session.mods, locked: session.locked, mac: Int(session.hostOS) <= YR_OS_MAC, page: session.board)
        front = t
        focus()
        if s != split, let p = session.p { split = s; yr_phone_split(p, s) }
        if f != fill, let p = session.p { fill = f; yr_phone_fill(p, f); wake() }
        if l != low { low = l; area() }
    }

    /// Who gets a real keyboard's keys: this view, or the unseen field, when its input method is to type (or the keyboard on
    /// the glass is wanted). Again when another page was in front.
    private func focus() {
        guard front, window != nil else { return }
        let types = session.typing && hard && session.acts
        let own = session.keyboard && session.board == BoardPage.typing
        let wanted = own || types
        session.types(session.typing && wanted)
        field.barless = !own
        if wanted { if !field.isFirstResponder { field.becomeFirstResponder() } } else if !isFirstResponder { becomeFirstResponder() }
    }
    @objc private func hardKeys() { hard = GCKeyboard.coalesced != nil; focus() }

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
        session.zoom(is: r.zoom)
        let seen = CGRect(x: CGFloat(r.x), y: CGFloat(r.y), width: CGFloat(r.w), height: CGFloat(r.h)).intersection(CGRect(x: 0, y: 0, width: bounds.width, height: bounds.height - cover))
        let shows = pointer.isHidden || seen.isNull ? .zero : seen
        if shows != over { over = shows; hides.invalidate() }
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

    private func give(_ what: Int, _ all: Set<UITouch>, _ e: UIEvent?) {
        guard let p = session.p else { return }
        let t = all.filter { $0.type != .indirectPointer }
        if t.count < all.count { clicks(all.filter { $0.type == .indirectPointer }, what, e) }
        if t.isEmpty { return }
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

    // MARK: a mouse, a trackpad

    private func mouse() {
        addGestureRecognizer(UIHoverGestureRecognizer(target: self, action: #selector(hover(_:))))
        for (kind, act) in [(UIScrollTypeMask.discrete, #selector(wheel(_:))), (.continuous, #selector(swipe(_:)))] {
            let g = UIPanGestureRecognizer(target: self, action: act)
            g.allowedScrollTypesMask = kind
            g.allowedTouchTypes = []          // (the fingers on the glass are the engine's)
            g.delegate = self
            addGestureRecognizer(g)
        }
        let g = UIPinchGestureRecognizer(target: self, action: #selector(pinch(_:)))
        g.allowedTouchTypes = []
        g.delegate = self
        addGestureRecognizer(g)
        addInteraction(hides)
    }
    public func gestureRecognizer(_ g: UIGestureRecognizer, shouldReceive e: UIEvent) -> Bool { e.type == .scroll || e.type == .transform }
    public func gestureRecognizer(_ g: UIGestureRecognizer, shouldRecognizeSimultaneouslyWith o: UIGestureRecognizer) -> Bool { true }

    private static let buttons: [(UIEvent.ButtonMask, Int32)] = [(.primary, Int32(YR_BTN_LEFT)), (.secondary, Int32(YR_BTN_RIGHT)), (.button(3), Int32(YR_BTN_MIDDLE)),
                                                                 (.button(4), Int32(YR_BTN_BACK)), (.button(5), Int32(YR_BTN_FORWARD))]
    /// UIKit gives a mouse's press as one touch, from the first button down to the last one up; which are down is the event's to say.
    private func clicks(_ t: Set<UITouch>, _ what: Int, _ e: UIEvent?) {
        guard let p = session.p, let at = t.first?.location(in: self) else { return }
        let over = what == YR_TP_UP || what == YR_TP_CANCEL
        let now: UIEvent.ButtonMask = over ? [] : e?.buttonMask ?? .primary
        yr_phone_mouse(p, Float(at.x), Float(at.y))
        for (m, b) in Self.buttons where now.contains(m) != held.contains(m) { yr_phone_mouse_button(p, b, now.contains(m), Float(at.x), Float(at.y)) }
        held = now
        wake()
    }
    @objc private func hover(_ g: UIHoverGestureRecognizer) {
        guard let p = session.p else { return }
        let at = g.location(in: self)
        if g.state == .began || g.state == .changed { yr_phone_mouse(p, Float(at.x), Float(at.y)) } else { yr_phone_mouse_gone(p) }
        wake()
    }
    /// Its wheel's notches: the system says how far a page is to go for them (its own speed and direction), as for a trackpad.
    @objc private func wheel(_ g: UIPanGestureRecognizer) { scroll(g, runs: false) }
    @objc private func swipe(_ g: UIPanGestureRecognizer) { scroll(g, runs: true) }
    private func scroll(_ g: UIPanGestureRecognizer, runs: Bool) {
        guard let p = session.p else { return }
        let d = g.translation(in: self)
        g.setTranslation(.zero, in: self)
        if d != .zero { yr_phone_wheel(p, Float(d.x), Float(d.y), false) }
        if runs, g.state == .ended { let v = g.velocity(in: self); yr_phone_wheel_run(p, Float(v.x), Float(v.y), CACurrentMediaTime()) }
        wake()
    }
    @objc private func pinch(_ g: UIPinchGestureRecognizer) {
        guard let p = session.p, g.state == .began || g.state == .changed else { return }
        let at = g.location(in: self)
        yr_phone_pinch(p, Float(g.scale), Float(at.x), Float(at.y))
        g.scale = 1
        wake()
    }
    public func pointerInteraction(_ i: UIPointerInteraction, regionFor r: UIPointerRegionRequest, defaultRegion: UIPointerRegion) -> UIPointerRegion? {
        over.contains(r.location) ? UIPointerRegion(rect: over) : nil
    }
    public func pointerInteraction(_ i: UIPointerInteraction, styleFor r: UIPointerRegion) -> UIPointerStyle? { .hidden() }

    // MARK: keys

    public override func pressesBegan(_ p: Set<UIPress>, with e: UIPressesEvent?) {
        if !hard, p.contains(where: { $0.key != nil }) { hard = true; focus() }     // (GameController did not know of it)
        if !HardKeys.send(p, true, session) { super.pressesBegan(p, with: e) }
    }
    public override func pressesEnded(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session) { super.pressesEnded(p, with: e) } }
    public override func pressesCancelled(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session) { super.pressesCancelled(p, with: e) } }

    @objc private func keys(_ n: Notification) {
        guard let end = n.userInfo?[UIResponder.keyboardFrameEndUserInfoKey] as? CGRect, let screen = n.object as? UIScreen ?? window?.screen else { return }
        let r = screen.coordinateSpace.convert(end, to: self)
        let docked = r.maxY >= bounds.maxY - 1 && r.width >= bounds.width * 0.9      // (a tablet's may float: nothing is under it for good)
        keyboard = docked ? max(0, bounds.maxY - r.minY) : 0
        area()
    }

    private func composing(_ t: String) {
        marked.isHidden = t.isEmpty
        marked.text = " \(t) "
        marked.sizeToFit()
        marked.center = CGPoint(x: bounds.midX, y: bounds.height - cover - marked.bounds.height)
        field.frame.origin = CGPoint(x: marked.frame.minX, y: marked.frame.maxY)     // (its input method's words are offered beside it)
    }
}
