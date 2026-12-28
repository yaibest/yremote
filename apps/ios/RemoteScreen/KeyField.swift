// The phone's keyboard: an unseen text view, so that every input method works as in any app. What it finishes goes to the
// other computer and the field is empty again. Above the keys a bar with what a phone's keyboard lacks.
import UIKit

final class KeyField: UITextView, UITextViewDelegate {
    weak var session: RemoteSession?
    var onMarked: ((String) -> Void)?    // what is being composed: shown by the screen (the field is not seen)
    private let bar = KeyBar()
    /// Only a real keyboard types in it: nothing of a keyboard on the glass.
    var barless = false {
        didSet {
            guard barless != oldValue else { return }
            inputAccessoryView = barless ? nil : bar
            if isFirstResponder { reloadInputViews() }
        }
    }

    init() {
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
    }
    required init?(coder: NSCoder) { fatalError() }

    func bar(mods m: UInt32, mac: Bool) { bar.mods = m; bar.mac = mac }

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

    /// A tablet's keyboard has a key that puts it away: then it is not wanted any more.
    func textViewDidEndEditing(_ v: UITextView) {
        DispatchQueue.main.async { [weak self] in if let s = self?.session, s.keyboard, self?.isFirstResponder == false { s.keyboard = false } }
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

/// The keys a phone's keyboard lacks; over the picture's keyboard, and an app's terminals have the same.
public final class KeyBar: UIInputView {
    public var tap: ((BarKey) -> Void)?
    public var hide: (() -> Void)?
    public var mods: UInt32 = 0 { didSet { if mods != oldValue { paint() } } }
    /// The other computer is a Mac: what its keyboard has between Alt and Space is ⌘, elsewhere the Windows key.
    public var mac = true { didSet { if mac != oldValue { for b in buttons where Self.keys[b.tag].usage == 0xe3 { b.configuration?.title = mac ? "⌘" : "win" } } } }
    private static let keys = [BarKey(name: "esc", usage: 0x29), BarKey(name: "tab", usage: 0x2b), BarKey(name: "ctrl", usage: 0xe0), BarKey(name: "alt", usage: 0xe2),
                               BarKey(name: "⌘", usage: 0xe3), BarKey(name: "⇧", usage: 0xe1), BarKey(name: "←", usage: 0x50), BarKey(name: "↓", usage: 0x51),
                               BarKey(name: "↑", usage: 0x52), BarKey(name: "→", usage: 0x4f), BarKey(name: "del", usage: 0x4c), BarKey(name: "home", usage: 0x4a),
                               BarKey(name: "end", usage: 0x4d), BarKey(name: "pgup", usage: 0x4b), BarKey(name: "pgdn", usage: 0x4e)]
        + (1...12).map { BarKey(name: "F\($0)", usage: UInt16(0x39 + $0)) }
    private var buttons = [UIButton]()

    public init() {
        super.init(frame: CGRect(x: 0, y: 0, width: 320, height: 44), inputViewStyle: .keyboard)
        allowsSelfSizing = true          // (with a real keyboard the bar is alone at the bottom: above the home indicator)
        translatesAutoresizingMaskIntoConstraints = false
        let row = UIStackView()
        row.spacing = 6
        for (i, k) in Self.keys.enumerated() {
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
        let down = UIButton(type: .system)
        down.setImage(UIImage(systemName: "keyboard.chevron.compact.down"), for: .normal)
        down.accessibilityIdentifier = "key-hide"
        down.addAction(UIAction { [weak self] _ in self?.hide?() }, for: .touchUpInside)
        for v in [scroll, down] { v.translatesAutoresizingMaskIntoConstraints = false; addSubview(v) }
        row.translatesAutoresizingMaskIntoConstraints = false
        NSLayoutConstraint.activate([
            down.trailingAnchor.constraint(equalTo: safeAreaLayoutGuide.trailingAnchor, constant: -8), down.centerYAnchor.constraint(equalTo: scroll.centerYAnchor), down.widthAnchor.constraint(equalToConstant: 40),
            scroll.leadingAnchor.constraint(equalTo: safeAreaLayoutGuide.leadingAnchor), scroll.trailingAnchor.constraint(equalTo: down.leadingAnchor, constant: -4),
            scroll.topAnchor.constraint(equalTo: topAnchor), scroll.heightAnchor.constraint(equalToConstant: 44), scroll.bottomAnchor.constraint(equalTo: safeAreaLayoutGuide.bottomAnchor),
            row.leadingAnchor.constraint(equalTo: scroll.contentLayoutGuide.leadingAnchor, constant: 8), row.trailingAnchor.constraint(equalTo: scroll.contentLayoutGuide.trailingAnchor, constant: -8),
            row.centerYAnchor.constraint(equalTo: scroll.frameLayoutGuide.centerYAnchor), row.heightAnchor.constraint(equalToConstant: 34),
            scroll.contentLayoutGuide.heightAnchor.constraint(equalTo: scroll.frameLayoutGuide.heightAnchor),
        ])
    }
    required init?(coder: NSCoder) { fatalError() }

    private func paint() {
        for b in buttons {
            let u = Self.keys[b.tag].usage
            guard u >= 0xe0 else { continue }
            let on = mods >> (u - 0xe0) & 1 != 0
            b.configuration?.baseBackgroundColor = on ? .tintColor : nil
            b.configuration?.baseForegroundColor = on ? .white : nil
        }
    }
}
