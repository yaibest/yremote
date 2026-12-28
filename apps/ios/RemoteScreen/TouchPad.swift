// The lower half of a phone held upright: the drawn pad and the mouse's buttons. The pad is only a picture of one: the
// fingers on it are the screen's under it (ScreenView), so that one may begin on the pad and end above it.
import SwiftUI
import UIKit
import YRemoteEngine

public struct TouchPad: View {
    let session: RemoteSession
    let hints: [String], names: [String]?
    /// hints: lines in the pad's middle, none once they are known. names: the left, the middle, the right button's; nil: no buttons.
    public init(_ s: RemoteSession, hints: [String], names: [String]?) { session = s; self.hints = hints; self.names = names }
    public var body: some View {
        VStack(spacing: 8) {
            RoundedRectangle(cornerRadius: 16).fill(Color(white: 0.12)).overlay(RoundedRectangle(cornerRadius: 16).strokeBorder(Color(white: 0.2)))
                .overlay {
                    VStack(spacing: 6) { ForEach(hints, id: \.self) { Text($0) } }
                        .font(.footnote).foregroundStyle(Color(white: 0.5)).multilineTextAlignment(.center).padding(16)
                }
                .allowsHitTesting(false)
            if let names { MouseKeys(session, names: names).frame(height: 50) }
        }
        .padding(.horizontal, 10).padding(.top, 8)
    }
}

/// The left, the middle and the right button: held with one thumb while another finger moves the pointer.
public struct MouseKeys: UIViewRepresentable {
    let session: RemoteSession, names: [String]
    public init(_ s: RemoteSession, names: [String]) { session = s; self.names = names }
    public func makeUIView(context: Context) -> UIView {
        let row = UIStackView()
        row.spacing = 8
        let keys = zip([Int(YR_BTN_LEFT), Int(YR_BTN_MIDDLE), Int(YR_BTN_RIGHT)], ["mouse-left", "mouse-middle", "mouse-right"]).enumerated().map { i, k in
            MouseKey(session, k.0, i < names.count ? names[i] : "", k.1)
        }
        keys.forEach(row.addArrangedSubview)
        NSLayoutConstraint.activate([keys[2].widthAnchor.constraint(equalTo: keys[0].widthAnchor), keys[1].widthAnchor.constraint(equalTo: keys[0].widthAnchor, multiplier: 0.6)])
        return row
    }
    public func updateUIView(_ v: UIView, context: Context) {}
}

private final class MouseKey: UIView {
    private weak var session: RemoteSession?
    private let button: Int
    private var down = false { didSet { if down != oldValue { session?.button(button, down); backgroundColor = down ? .tintColor : UIColor(white: 0.22, alpha: 0.92) } } }
    private let feel = UIImpactFeedbackGenerator(style: .light)

    init(_ s: RemoteSession, _ b: Int, _ name: String, _ id: String) {
        session = s
        button = b
        super.init(frame: .zero)
        backgroundColor = UIColor(white: 0.22, alpha: 0.92)
        layer.cornerRadius = 12
        isAccessibilityElement = true
        accessibilityLabel = name
        accessibilityIdentifier = id
        accessibilityTraits = [.button, .allowsDirectInteraction]
        let l = UILabel()
        l.text = name
        l.font = .systemFont(ofSize: 13)
        l.textColor = UIColor(white: 1, alpha: 0.75)
        l.adjustsFontSizeToFitWidth = true
        l.translatesAutoresizingMaskIntoConstraints = false
        addSubview(l)
        NSLayoutConstraint.activate([l.centerXAnchor.constraint(equalTo: centerXAnchor), l.centerYAnchor.constraint(equalTo: centerYAnchor), l.widthAnchor.constraint(lessThanOrEqualTo: widthAnchor, constant: -8)])
    }
    required init?(coder: NSCoder) { fatalError() }

    override func touchesBegan(_ t: Set<UITouch>, with e: UIEvent?) { down = true; feel.impactOccurred() }
    override func touchesEnded(_ t: Set<UITouch>, with e: UIEvent?) { down = false }
    override func touchesCancelled(_ t: Set<UITouch>, with e: UIEvent?) { down = false }
    override func willMove(toWindow w: UIWindow?) { super.willMove(toWindow: w); if w == nil { down = false } }   // (nothing stays held)
}
