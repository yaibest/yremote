// The fingers drawn, for the website's takes (site/tools/phone.sh): -fingers <file>. At the first touch the whole window is
// magenta for a moment and the time goes to that file: a recording's clock is set by it. Only in debug builds.
#if DEBUG
import UIKit

@MainActor enum Fingers {
    private static var dots = [ObjectIdentifier: CALayer]()
    private static var log: String?
    static func start() {
        let a = ProcessInfo.processInfo.arguments
        log = a.firstIndex(of: "-fingers").flatMap { $0 + 1 < a.count ? a[$0 + 1] : nil }
        guard log != nil,
              let a = class_getInstanceMethod(UIApplication.self, #selector(UIApplication.sendEvent(_:))),
              let b = class_getInstanceMethod(UIApplication.self, #selector(UIApplication.fingers_sendEvent(_:))) else { return }
        method_exchangeImplementations(a, b)
    }
    private static func flash(_ w: UIWindow, _ file: String) {
        let l = CALayer()
        l.frame = w.bounds
        l.zPosition = 2e6
        l.backgroundColor = UIColor(red: 1, green: 0, blue: 1, alpha: 1).cgColor
        w.layer.addSublayer(l)
        try? String(format: "flash %.3f\n", Date().timeIntervalSince1970).write(toFile: file, atomically: true, encoding: .utf8)
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.15) { l.removeFromSuperlayer() }
    }
    fileprivate static func see(_ e: UIEvent) {
        if let f = log, !f.isEmpty, let w = e.allTouches?.first?.window { log = ""; flash(w, f) }
        for t in e.allTouches ?? [] {
            guard let w = t.window else { continue }
            let id = ObjectIdentifier(t), p = t.location(in: w)
            CATransaction.begin()
            CATransaction.setDisableActions(true)
            switch t.phase {
            case .began:
                dots[id]?.removeFromSuperlayer()
                let d = CALayer()
                d.bounds = CGRect(x: 0, y: 0, width: 46, height: 46)
                d.cornerRadius = 23
                d.backgroundColor = UIColor(white: 1, alpha: 0.38).cgColor
                d.borderColor = UIColor(white: 1, alpha: 0.85).cgColor
                d.borderWidth = 2
                d.shadowOpacity = 0.4
                d.shadowRadius = 5
                d.shadowOffset = .zero
                d.zPosition = 1e6
                d.position = p
                w.layer.addSublayer(d)
                dots[id] = d
            case .moved, .stationary: dots[id]?.position = p
            case .ended, .cancelled:
                if let d = dots.removeValue(forKey: id) {
                    CATransaction.setCompletionBlock { d.removeFromSuperlayer() }
                    let f = CABasicAnimation(keyPath: "opacity"), s = CABasicAnimation(keyPath: "transform.scale")
                    f.fromValue = 1; f.toValue = 0
                    s.fromValue = 1; s.toValue = 1.35
                    for x in [f, s] { x.duration = 0.28; x.fillMode = .forwards; x.isRemovedOnCompletion = false }
                    d.add(f, forKey: nil)
                    d.add(s, forKey: nil)
                }
            default: break
            }
            CATransaction.commit()
        }
    }
}
extension UIApplication {
    @objc fileprivate func fingers_sendEvent(_ e: UIEvent) {
        fingers_sendEvent(e)      // (the system's own: they were exchanged)
        if e.type == .touches { Fingers.see(e) }
    }
}
#endif
