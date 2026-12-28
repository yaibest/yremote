// The keyboard's three pages: this phone's own (KeyField), the shortcuts, a computer's keyboard drawn on the glass. Which keys
// lie where, what is written on them and what they do is the engine's (libyremote viewer/keypad.h).
import SwiftUI
import UIKit
import YRemoteEngine

/// Which page the keyboard shows (RemoteSession.board).
public enum BoardPage { public static let typing = 0, shortcuts = 1, keys = 2 }

/// The words on it, the app's: the three pages', what puts it away, the shortcuts' by their number (YR_SC_*).
public struct BoardWords {
    let pages: [String], hide: String, shortcuts: [String]
    public init(pages: [String], hide: String, shortcuts: [String]) { self.pages = pages; self.hide = hide; self.shortcuts = shortcuts }
}

/// The pages' names in a row, and what puts the keyboard away.
final class BoardTabs: UIView {
    var pick: ((Int) -> Void)?, hide: (() -> Void)?
    var page = 0 { didSet { if page != oldValue { paint() } } }
    private var tabs = [UIButton]()

    init(_ w: BoardWords) {
        super.init(frame: .zero)
        let row = UIStackView()
        row.distribution = .fillEqually
        for (i, n) in w.pages.enumerated() {
            let b = UIButton(type: .system)
            b.setTitle(n, for: .normal)
            b.titleLabel?.adjustsFontSizeToFitWidth = true
            b.accessibilityIdentifier = "board-\(i)"
            b.addAction(UIAction { [weak self] _ in self?.pick?(i) }, for: .touchUpInside)
            tabs.append(b)
            row.addArrangedSubview(b)
        }
        let down = UIButton(type: .system)
        down.setImage(UIImage(systemName: "keyboard.chevron.compact.down"), for: .normal)
        down.tintColor = .white
        down.accessibilityLabel = w.hide
        down.accessibilityIdentifier = "key-hide"
        down.addAction(UIAction { [weak self] _ in self?.hide?() }, for: .touchUpInside)
        for v in [row, down] { v.translatesAutoresizingMaskIntoConstraints = false; addSubview(v) }
        NSLayoutConstraint.activate([
            row.leadingAnchor.constraint(equalTo: leadingAnchor, constant: 6), row.topAnchor.constraint(equalTo: topAnchor), row.bottomAnchor.constraint(equalTo: bottomAnchor),
            row.trailingAnchor.constraint(equalTo: down.leadingAnchor), down.trailingAnchor.constraint(equalTo: trailingAnchor, constant: -4),
            down.topAnchor.constraint(equalTo: topAnchor), down.bottomAnchor.constraint(equalTo: bottomAnchor), down.widthAnchor.constraint(equalToConstant: 46),
        ])
        paint()
    }
    required init?(coder: NSCoder) { fatalError() }
    private func paint() {
        for (i, b) in tabs.enumerated() {
            b.setTitleColor(i == page ? .tintColor : UIColor(white: 1, alpha: 0.7), for: .normal)
            b.titleLabel?.font = .systemFont(ofSize: 14, weight: i == page ? .semibold : .regular)
            b.accessibilityTraits = i == page ? [.button, .selected] : .button
        }
    }
}

private struct Tabs: UIViewRepresentable {
    @ObservedObject var session: RemoteSession
    let words: BoardWords
    func makeUIView(context: Context) -> BoardTabs {
        let v = BoardTabs(words)
        v.pick = { [weak session] in session?.board = $0 }
        v.hide = { [weak session] in session?.keyboard = false }
        return v
    }
    func updateUIView(_ v: BoardTabs, context: Context) { v.page = session.board }
}

/// The shortcuts or the drawn keyboard, as large as it is given. glass: what is under it is seen through.
public struct Board: View {
    @ObservedObject var session: RemoteSession
    let words: BoardWords, glass: Bool
    public init(_ s: RemoteSession, words: BoardWords, glass: Bool = false) { session = s; self.words = words; self.glass = glass }

    public var body: some View {
        VStack(spacing: 0) {
            Tabs(session: session, words: words).frame(height: glass ? 34 : 40)
            if session.board == BoardPage.keys {
                GeometryReader { g in Keypad(session: session, page: g.size.width < 600 ? nil : g.size.width < 1000 ? Int(YR_KP_WIDE) : Int(YR_KP_FULL), glass: glass) }
                    .padding(.horizontal, 5).padding(.bottom, 4)
            } else {
                Shortcuts(session: session, names: words.shortcuts, glass: glass).padding(.horizontal, 8).padding(.top, 3)
            }
        }
        .background(Color(white: 0.09).opacity(glass ? 0.35 : 1))
        .environment(\.colorScheme, .dark)
        .accessibilityElement(children: .contain).accessibilityIdentifier("board")
    }
}

private struct Shortcuts: UIViewRepresentable {
    @ObservedObject var session: RemoteSession
    let names: [String], glass: Bool
    func makeUIView(context: Context) -> ShortcutsView { ShortcutsView() }
    func updateUIView(_ v: ShortcutsView, context: Context) {
        v.show(names, os: session.hostOS, sas: session.sas, glass: glass, keys: session.shortcutKeys) { [weak session] i in
            if i < names.count { session?.shortcut(i) } else { session?.sendSAS() }
        }
    }
}

/// All of them seen at once, in as few columns as leave a row a finger's height. (Drawn by SwiftUI they were beside the screen
/// when this was the first page a keyboard showed.)
private final class ShortcutsView: UIView {
    private var all = [UIButton](), was: (Int32, Bool)?
    func show(_ names: [String], os: Int32, sas: Bool, glass: Bool, keys: (Int) -> String, act: @escaping (Int) -> Void) {
        if let was, was == (os, sas) { return }
        was = (os, sas)
        all.forEach { $0.removeFromSuperview() }
        all = (0..<names.count + (sas ? 1 : 0)).map { i in
            var c = UIButton.Configuration.plain()
            let own = i < names.count, small = NSMutableParagraphStyle()
            small.alignment = .center
            var t = AttributedString(own ? names[i] : "Ctrl+Alt+Del", attributes: AttributeContainer([.font: UIFont.systemFont(ofSize: 13), .foregroundColor: UIColor.white, .paragraphStyle: small]))
            if own { t += AttributedString("\n" + keys(i), attributes: AttributeContainer([.font: UIFont.systemFont(ofSize: 11), .foregroundColor: UIColor(white: 1, alpha: 0.6), .paragraphStyle: small])) }
            c.attributedTitle = t
            c.titleAlignment = .center
            c.contentInsets = NSDirectionalEdgeInsets(top: 0, leading: 3, bottom: 0, trailing: 3)
            c.background.cornerRadius = 10
            let b = UIButton(configuration: c, primaryAction: UIAction { _ in act(i) })
            b.configurationUpdateHandler = { b in b.configuration?.background.backgroundColor = UIColor(white: b.isHighlighted ? 0.45 : 0.2, alpha: glass ? 0.75 : 1) }
            b.titleLabel?.numberOfLines = 2
            b.titleLabel?.adjustsFontSizeToFitWidth = true
            b.accessibilityIdentifier = own ? "shortcut-\(i)" : "shortcut-sas"
            addSubview(b)
            return b
        }
        setNeedsLayout()
    }
    override func layoutSubviews() {
        super.layoutSubviews()
        let gap: CGFloat = 6, n = all.count
        guard n > 0, bounds.width > 0 else { return }
        var across = max(3, Int(bounds.width / 170))
        func tall(_ c: Int) -> CGFloat { bounds.height / CGFloat((n + c - 1) / c) - gap }
        while tall(across) < 38, bounds.width / CGFloat(across + 1) >= 84 { across += 1 }
        let w = (bounds.width + gap) / CGFloat(across), h = min(max(1, tall(across)), 60)
        for (i, b) in all.enumerated() { b.frame = CGRect(x: CGFloat(i % across) * w, y: CGFloat(i / across) * (h + gap), width: w - gap, height: h) }
    }
}

private struct Keypad: UIViewRepresentable {
    @ObservedObject var session: RemoteSession
    let page: Int?, glass: Bool          // nil: a phone held upright, its two pages
    func makeUIView(context: Context) -> KeypadView { KeypadView(session, glass) }
    func updateUIView(_ v: KeypadView, context: Context) {
        v.show(page)
        v.looks(session.mods, session.locked, session.hostOS)
    }
}

/// Each key a view, so that the system gives each its own finger: several may be held at once, and one on the picture beside.
private final class KeypadView: UIView {
    private weak var session: RemoteSession?
    private let glass: Bool
    private var fixed: Int?, page = -1, rows = [[(KeyCap?, CGFloat)]]()
    private var mods: UInt32 = 0, locked: UInt32 = 0, os: Int32 = -1

    init(_ s: RemoteSession, _ g: Bool) {
        session = s
        glass = g
        super.init(frame: .zero)
        isMultipleTouchEnabled = true
    }
    required init?(coder: NSCoder) { fatalError() }

    func show(_ p: Int?) {
        if page >= 0, p == fixed { return }
        fixed = p
        turn(to: p ?? Int(YR_KP_MAIN))
    }
    private func turn(to p: Int) {
        page = p
        rows.joined().forEach { $0.0?.removeFromSuperview() }
        rows = (0..<Int(YR_KP_ROWS)).map { r in
            var k = [yr_kp_key](repeating: yr_kp_key(), count: Int(YR_KP_KEYS))
            let n = Int(yr_kp_row(Int32(p), Int32(r), &k))
            return k.prefix(n).map { k in
                guard k.usage != YR_KP_GAP else { return (nil, CGFloat(k.width)) }
                let c = KeyCap(k.usage, glass)
                c.act = { [weak self] down in
                    guard let self else { return }
                    if k.usage != YR_KP_FLIP { self.session?.padKey(k.usage, down) }
                    else if !down { self.turn(to: self.page == Int(YR_KP_MAIN) ? Int(YR_KP_MORE) : Int(YR_KP_MAIN)) }
                }
                addSubview(c)
                return (c, CGFloat(k.width))
            }
        }
        paint()
        setNeedsLayout()
    }
    func looks(_ m: UInt32, _ l: UInt32, _ o: Int32) {
        if m == mods, l == locked, o == os { return }
        (mods, locked, os) = (m, l, o)
        paint()
    }
    private func paint() {
        let shift = mods & UInt32(YR_HID_MODS_SHIFT) != 0
        for c in rows.joined().compactMap(\.0) {
            var b = [CChar](repeating: 0, count: 32)
            yr_kp_label(c.usage, shift, Int32(page), os, &b, 32)
            let bit = c.usage >= 0xe0 ? UInt32(1) << (UInt32(c.usage) - 0xe0) : 0
            c.look(String(cString: b), on: mods & bit != 0, locked: locked & bit != 0)
        }
    }
    override func layoutSubviews() {
        super.layoutSubviews()
        let gap: CGFloat = 5, h = bounds.height / CGFloat(max(1, rows.count))
        for (r, row) in rows.enumerated() {
            let all = row.reduce(0) { $0 + $1.1 }
            var x: CGFloat = 0
            for (c, w) in row {
                let to = x + bounds.width * w / all
                c?.frame = CGRect(x: x, y: CGFloat(r) * h, width: to - x, height: h)     // (all of the room is the key's: none is missed between two)
                c?.face.frame = CGRect(x: 0, y: 0, width: to - x, height: h).insetBy(dx: gap / 2, dy: gap / 2)
                x = to
            }
        }
    }
}

private final class KeyCap: UIView {
    let usage: UInt16, face = UILabel()
    var act: ((Bool) -> Void)?
    private let line = UIView()
    private let rest: UIColor
    private var on = false
    private var down = false { didSet { if down != oldValue { paint(); act?(down) } } }
    private static let feel = UISelectionFeedbackGenerator()

    init(_ u: UInt16, _ glass: Bool) {
        usage = u
        let types = (0x04...0x38).contains(u) && !(0x28...0x2b).contains(u)
        rest = UIColor(white: types ? 0.27 : 0.19, alpha: glass ? 0.7 : 1)
        super.init(frame: .zero)
        face.textAlignment = .center
        face.textColor = .white
        face.layer.cornerRadius = 7
        face.clipsToBounds = true
        face.adjustsFontSizeToFitWidth = true
        face.minimumScaleFactor = 0.6
        face.baselineAdjustment = .alignCenters
        addSubview(face)
        line.backgroundColor = .white
        line.isHidden = true
        face.addSubview(line)
        isAccessibilityElement = true
        accessibilityTraits = [.keyboardKey, .allowsDirectInteraction]
        accessibilityIdentifier = String(format: "pad-%02x", u)
        paint()
    }
    required init?(coder: NSCoder) { fatalError() }
    func look(_ t: String, on: Bool, locked: Bool) {
        face.text = t
        face.font = .systemFont(ofSize: t.count == 1 ? 19 : 13)
        accessibilityLabel = t
        self.on = on
        line.isHidden = !locked
        paint()
    }
    private func paint() { face.backgroundColor = on ? .tintColor : down ? UIColor(white: 0.5, alpha: 1) : rest }
    override func layoutSubviews() { super.layoutSubviews(); line.frame = CGRect(x: face.bounds.midX - 9, y: face.bounds.maxY - 6, width: 18, height: 2) }

    override func touchesBegan(_ t: Set<UITouch>, with e: UIEvent?) { down = true; Self.feel.selectionChanged() }
    override func touchesEnded(_ t: Set<UITouch>, with e: UIEvent?) { down = false }
    override func touchesCancelled(_ t: Set<UITouch>, with e: UIEvent?) { down = false }
    override func willMove(toWindow w: UIWindow?) { super.willMove(toWindow: w); if w == nil { down = false } }     // (nothing stays held)
}
