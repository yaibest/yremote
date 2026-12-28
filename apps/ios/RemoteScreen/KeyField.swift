// The phone's keyboard: an unseen text view, so that every input method works as in any app. What it finishes goes to the
// other computer and the field is empty again. Above the keys a bar with what a phone's keyboard lacks.
import UIKit

final class KeyField: UITextView, UITextViewDelegate {
    weak var session: RemoteSession?
    var onMarked: ((String) -> Void)?    // what is being composed: shown by the screen (the field is not seen)
    private let bar: KeyBar
    /// Only a real keyboard types in it: nothing of a keyboard on the glass.
    var barless = false {
        didSet {
            guard barless != oldValue else { return }
            inputAccessoryView = barless ? nil : bar
            if isFirstResponder { reloadInputViews() }
        }
    }

    init(_ w: BoardWords) {
        bar = KeyBar(w)
        super.init(frame: CGRect(x: 0, y: 0, width: 1, height: 1), textContainer: nil)
        delegate = self
        alpha = 0.02                     // (hidden, it could not be the first responder)
        autocorrectionType = .no
        autocapitalizationType = .none
        spellCheckingType = .no
        smartQuotesType = .no
        smartDashesType = .no
        smartInsertDeleteType = .no
        inlinePredictionType = .no
        keyboardAppearance = .dark       // (the screen is black around the picture, whatever the phone's looks)
        bar.overrideUserInterfaceStyle = .dark
        inputAccessoryView = bar
        inputAssistantItem.leadingBarButtonGroups = []       // (a tablet's row of undo and paste)
        inputAssistantItem.trailingBarButtonGroups = []
        isAccessibilityElement = false
        bar.tap = { [weak self] k in
            guard let s = self?.session else { return }
            if k.usage >= 0xe0 { s.mod(k.usage) } else { s.tapKey(k.usage) }
        }
        bar.hide = { [weak self] in self?.session?.keyboard = false }
        bar.tabs?.pick = { [weak self] in self?.session?.board = $0 }
    }
    required init?(coder: NSCoder) { fatalError() }

    func bar(mods m: UInt32, locked l: UInt32, mac: Bool, page: Int) { bar.mods = m; bar.locked = l; bar.mac = mac; bar.tabs?.page = page }

    func textViewDidChange(_ v: UITextView) {
        if v.markedTextRange != nil { onMarked?(v.text); return }
        onMarked?("")
        guard let s = v.text, !s.isEmpty else { return }
        v.text = ""
        session?.text(s)
    }
    override func deleteBackward() {
        if hasText { super.deleteBackward() } else { session?.tapKey(0x2a) }
    }

    /// A tablet's keyboard has a key that puts it away: then it is not wanted any more. (Not when another page took its place.)
    func textViewDidEndEditing(_ v: UITextView) {
        DispatchQueue.main.async { [weak self] in if let s = self?.session, s.keyboard, s.board == BoardPage.typing, self?.isFirstResponder == false { s.keyboard = false } }
    }
    override func canPerformAction(_ a: Selector, withSender s: Any?) -> Bool { false }     // (⌘V and the others are the other computer's)

    // a real keyboard: its keys as they are, but for what this device's input method is to have (the engine says which)
    private var composing: Bool { markedTextRange != nil }
    override func pressesBegan(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, true, session, composing) { super.pressesBegan(p, with: e) } }
    override func pressesEnded(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session, composing) { super.pressesEnded(p, with: e) } }
    override func pressesCancelled(_ p: Set<UIPress>, with e: UIPressesEvent?) { if !HardKeys.send(p, false, session, composing) { super.pressesCancelled(p, with: e) } }
}

enum HardKeys {
    /// UIKit names a key by its HID usage, as the wire does. False: the system is to have them (none is a key, or the input
    /// method's).
    @MainActor static func send(_ p: Set<UIPress>, _ down: Bool, _ s: RemoteSession?, _ composing: Bool = false) -> Bool {
        var any = false
        for k in p.compactMap({ $0.key }) where k.keyCode.rawValue > 0 && k.keyCode.rawValue < 256 {
            if s?.key(UInt16(k.keyCode.rawValue), down, composing: composing) != false { any = true }
        }
        return any
    }
}

public struct BarKey { public let name: String, usage: UInt16 }

/// The keys a phone's keyboard lacks; over the picture's keyboard, there with the pages' names (the other keys are on those),
/// and an app's terminals have the same.
public final class KeyBar: UIInputView {
    public var tap: ((BarKey) -> Void)?
    public var hide: (() -> Void)?
    public var mods: UInt32 = 0 { didSet { if mods != oldValue { paint() } } }
    var locked: UInt32 = 0 { didSet { if locked != oldValue { paint() } } }
    let tabs: BoardTabs?
    private let lines = UIStackView()
    /// The other computer is a Mac: what its keyboard has between Alt and Space is ⌘, elsewhere the Windows key.
    public var mac = true { didSet { if mac != oldValue { for b in buttons where Self.keys[b.tag].usage == 0xe3 { b.configuration?.title = mac ? "⌘" : "win" } } } }
    private static let keys = [BarKey(name: "esc", usage: 0x29), BarKey(name: "tab", usage: 0x2b), BarKey(name: "ctrl", usage: 0xe0), BarKey(name: "alt", usage: 0xe2),
                               BarKey(name: "⌘", usage: 0xe3), BarKey(name: "⇧", usage: 0xe1), BarKey(name: "←", usage: 0x50), BarKey(name: "↓", usage: 0x51),
                               BarKey(name: "↑", usage: 0x52), BarKey(name: "→", usage: 0x4f), BarKey(name: "del", usage: 0x4c), BarKey(name: "home", usage: 0x4a),
                               BarKey(name: "end", usage: 0x4d), BarKey(name: "pgup", usage: 0x4b), BarKey(name: "pgdn", usage: 0x4e)]
        + (1...12).map { BarKey(name: "F\($0)", usage: UInt16(0x39 + $0)) }
    private var buttons = [UIButton]()

    public convenience init() { self.init(nil) }
    init(_ w: BoardWords?) {
        tabs = w.map { BoardTabs($0) }
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: w == nil ? 44 : 80), inputViewStyle: .keyboard)
        allowsSelfSizing = true          // (with a real keyboard the bar is alone at the bottom: above the home indicator)
        translatesAutoresizingMaskIntoConstraints = false
        let row = UIStackView()
        row.spacing = 6
        for (i, k) in Self.keys.enumerated() where w == nil || !(0x3a...0x45).contains(k.usage) {
            let b = UIButton(configuration: .gray())
            b.configuration?.title = k.name
            b.configuration?.contentInsets = NSDirectionalEdgeInsets(top: 6, leading: 11, bottom: 6, trailing: 11)
            b.addAction(UIAction { [weak self] _ in self?.tap?(k) }, for: .touchDown)
            b.tag = i
            buttons.append(b)
            row.addArrangedSubview(b)
        }
        let scroll = UIScrollView()
        scroll.showsHorizontalScrollIndicator = false
        scroll.addSubview(row)
        row.translatesAutoresizingMaskIntoConstraints = false
        lines.translatesAutoresizingMaskIntoConstraints = false
        addSubview(lines)
        if let tabs {
            tabs.hide = { [weak self] in self?.hide?() }
            lines.addArrangedSubview(tabs)
            lines.addArrangedSubview(scroll)
            tabs.heightAnchor.constraint(greaterThanOrEqualToConstant: 36).isActive = true
            narrow = tabs.widthAnchor.constraint(equalToConstant: 330)
        } else {
            let down = UIButton(type: .system)
            down.setImage(UIImage(systemName: "keyboard.chevron.compact.down"), for: .normal)
            down.accessibilityIdentifier = "key-hide"
            down.addAction(UIAction { [weak self] _ in self?.hide?() }, for: .touchUpInside)
            down.widthAnchor.constraint(equalToConstant: 48).isActive = true
            lines.addArrangedSubview(scroll)
            lines.addArrangedSubview(down)
        }
        NSLayoutConstraint.activate([
            lines.leadingAnchor.constraint(equalTo: safeAreaLayoutGuide.leadingAnchor), lines.trailingAnchor.constraint(equalTo: safeAreaLayoutGuide.trailingAnchor),
            lines.topAnchor.constraint(equalTo: topAnchor), lines.bottomAnchor.constraint(equalTo: safeAreaLayoutGuide.bottomAnchor), scroll.heightAnchor.constraint(equalToConstant: 44),
            row.leadingAnchor.constraint(equalTo: scroll.contentLayoutGuide.leadingAnchor, constant: 8), row.trailingAnchor.constraint(equalTo: scroll.contentLayoutGuide.trailingAnchor, constant: -8),
            row.centerYAnchor.constraint(equalTo: scroll.frameLayoutGuide.centerYAnchor), row.heightAnchor.constraint(equalToConstant: 34),
            scroll.contentLayoutGuide.heightAnchor.constraint(equalTo: scroll.frameLayoutGuide.heightAnchor),
        ])
        fold()
    }
    private var narrow: NSLayoutConstraint?
    /// The pages' names over the keys; beside them where there is room (a phone on its side has no height to give).
    private func fold() {
        guard tabs != nil else { return }
        let beside = bounds.width >= 600, axis: NSLayoutConstraint.Axis = beside ? .horizontal : .vertical
        if lines.axis != axis || narrow?.isActive != beside {
            lines.axis = axis
            narrow?.isActive = beside
            backgroundColor = beside ? UIColor(white: 0.09, alpha: 0.8) : nil     // (the system draws nothing under one so wide)
        }
    }
    public override func layoutSubviews() { fold(); super.layoutSubviews() }
    required init?(coder: NSCoder) { fatalError() }

    private func paint() {
        for b in buttons {
            let u = Self.keys[b.tag].usage
            guard u >= 0xe0 else { continue }
            let on = mods >> (u - 0xe0) & 1 != 0
            b.configuration?.baseBackgroundColor = on ? .tintColor : nil
            b.configuration?.baseForegroundColor = on ? .white : nil
            b.configuration?.background.strokeColor = locked >> (u - 0xe0) & 1 != 0 ? .white : nil     // (stays so)
            b.configuration?.background.strokeWidth = locked >> (u - 0xe0) & 1 != 0 ? 1.5 : 0
        }
    }
}
