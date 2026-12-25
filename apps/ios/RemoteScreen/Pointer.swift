// The other computer's pointer, drawn here (no delay): its kind as the host says (YR_CK_*), the tip at the layer's place.
import UIKit

final class Pointer: CAShapeLayer {
    private var kind: Int32 = 0

    override init() {
        super.init()
        fillColor = UIColor.white.cgColor
        strokeColor = UIColor.black.cgColor
        lineWidth = 1
        lineJoin = .round
        shadowOpacity = 0.35
        shadowRadius = 1.5
        shadowOffset = CGSize(width: 0, height: 1)
        isHidden = true
        show(1)
    }
    override init(layer: Any) { super.init(layer: layer) }
    required init?(coder: NSCoder) { fatalError() }

    func show(_ k: Int32) {
        guard k != kind else { return }
        kind = k
        let p = UIBezierPath()
        func line(_ pts: [(CGFloat, CGFloat)]) {
            p.move(to: CGPoint(x: pts[0].0, y: pts[0].1))
            for q in pts.dropFirst() { p.addLine(to: CGPoint(x: q.0, y: q.1)) }
            p.close()
        }
        switch k {
        case 3:   // text: an I
            line([(-3.5, -9), (3.5, -9), (3.5, -7), (1, -7), (1, 7), (3.5, 7), (3.5, 9), (-3.5, 9), (-3.5, 7), (-1, 7), (-1, -7), (-3.5, -7)])
        case 4, 5, 6:   // to a side, up and down, every way
            func arrows(_ up: Bool) {
                let a: [(CGFloat, CGFloat)] = [(-10, 0), (-5, -5), (-5, -1.5), (5, -1.5), (5, -5), (10, 0), (5, 5), (5, 1.5), (-5, 1.5), (-5, 5)]
                line(up ? a.map { ($0.1, $0.0) } : a)
            }
            if k != 5 { arrows(false) }
            if k != 4 { arrows(true) }
        case 7:   // not allowed
            p.append(UIBezierPath(arcCenter: .zero, radius: 8, startAngle: 0, endAngle: .pi * 2, clockwise: true))
            p.append(UIBezierPath(rect: CGRect(x: -5, y: -1.5, width: 10, height: 3)))
        default:   // the arrow (and the hand: a filled one)
            line([(0, 0), (0, 16.5), (3.8, 13), (6.3, 18.8), (8.9, 17.7), (6.4, 12), (11.7, 12)])
        }
        fillColor = (k == 2 ? UIColor.systemYellow : .white).cgColor
        path = p.cgPath
    }
}
