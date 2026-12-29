// Several fingers along curves, each at its own time: what XCUIElement's straight drags cannot do. By the event records the
// UI tests themselves are made of (XCTest's, not in its public headers); for the website's takes only.
import XCTest

final class Hand {
    private var paths: [(from: Double, path: NSObject)] = []
    private let turned: CGFloat?
    /// turned: the phone lies on its side (its home bar right), and this is the glass's shorter side: a record's places are
    /// the upright glass's whatever way it is held.
    init(turned t: CGFloat? = nil) { turned = t }

    func also(_ f: (Hand) -> Void) -> Hand { f(self); return self }

    private static func imp<T>(_ o: AnyObject, _ s: Selector, _ t: T.Type) -> T { unsafeBitCast((o as! NSObject).method(for: s)!, to: T.self) }

    /// One finger, down at a time and up at another; where it is between them, by 0...1 (eased: it starts and stops softly).
    func finger(_ from: Double, _ to: Double, _ of: (Double) -> CGPoint) {
        func at(_ u: Double) -> CGPoint { let p = of(u); return turned.map { CGPoint(x: $0 - p.y, y: p.x) } ?? p }
        let c = NSClassFromString("XCPointerEventPath") as! NSObject.Type
        let raw = c.perform(NSSelectorFromString("alloc"))!.takeUnretainedValue()
        let made = NSSelectorFromString("initForTouchAtPoint:offset:"), move = NSSelectorFromString("moveToPoint:atOffset:"), up = NSSelectorFromString("liftUpAtOffset:")
        let p = Self.imp(raw, made, (@convention(c) (AnyObject, Selector, CGPoint, Double) -> NSObject).self)(raw, made, at(0), 0)
        let n = max(1, Int((to - from) * 60))
        for i in 1...n {
            let u = Double(i) / Double(n)
            Self.imp(p, move, (@convention(c) (AnyObject, Selector, CGPoint, Double) -> Void).self)(p, move, at(u * u * (3 - 2 * u)), (to - from) * u)
        }
        Self.imp(p, up, (@convention(c) (AnyObject, Selector, Double) -> Void).self)(p, up, to - from + 0.02)
        paths.append((from, p))
    }
    func tap(_ t: Double, _ p: CGPoint) { finger(t, t + 0.09) { _ in p } }
    /// Through these places, smoothly.
    func along(_ from: Double, _ to: Double, _ pts: [CGPoint]) {
        finger(from, to) { u in
            let x = u * Double(pts.count - 1), i = min(Int(x), pts.count - 2), t = x - Double(i)
            let a = pts[max(i - 1, 0)], b = pts[i], c = pts[i + 1], d = pts[min(i + 2, pts.count - 1)]
            func f(_ a: Double, _ b: Double, _ c: Double, _ d: Double) -> Double { b + 0.5 * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a))) }
            return CGPoint(x: f(a.x, b.x, c.x, d.x), y: f(a.y, b.y, c.y, d.y))
        }
    }
    /// Two fingers about a middle that goes from one place to another, so far apart at first and at last.
    func pinch(_ from: Double, _ to: Double, _ m0: CGPoint, _ m1: CGPoint, _ d0: Double, _ d1: Double, angle: Double = -0.9) {
        for s in [-1.0, 1.0] {
            finger(from, to) { u in
                let d = (d0 + (d1 - d0) * u) / 2 * s, x = m0.x + (m1.x - m0.x) * u, y = m0.y + (m1.y - m0.y) * u
                return CGPoint(x: x + d * cos(angle), y: y + d * sin(angle))
            }
        }
    }
    /// All of it, and back when it is over. (A record's paths all begin at once, whatever they say: one for each time.)
    func play() {
        let t0 = Date()
        for t in Set(paths.map(\.from)).sorted() {
            let r = record(paths.filter { $0.from == t }.map(\.path))
            Thread.sleep(forTimeInterval: max(0, t + t0.timeIntervalSinceNow))
            let go = NSSelectorFromString("synthesizeWithError:")
            var e: NSError?
            let ok = withUnsafeMutablePointer(to: &e) { Self.imp(r, go, (@convention(c) (AnyObject, Selector, UnsafeMutablePointer<NSError?>) -> Bool).self)(r, go, $0) }
            XCTAssertTrue(ok, "\(String(describing: e))")
        }
        paths = []
    }
    private func record(_ of: [NSObject]) -> NSObject {
        let c = NSClassFromString("XCSynthesizedEventRecord") as! NSObject.Type
        let raw = c.perform(NSSelectorFromString("alloc"))!.takeUnretainedValue()
        let made = NSSelectorFromString("initWithName:interfaceOrientation:"), add = NSSelectorFromString("addPointerEventPath:")
        let r = Self.imp(raw, made, (@convention(c) (AnyObject, Selector, NSString, Int) -> NSObject).self)(raw, made, "hand", UIInterfaceOrientation.portrait.rawValue)
        for p in of { r.perform(add, with: p) }
        return r
    }
}
