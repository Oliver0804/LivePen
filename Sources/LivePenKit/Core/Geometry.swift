import CoreGraphics

/// 箭頭的七個頂點:箭身兩側四點、箭頭兩翼與尖端。
public struct ArrowGeometry: Equatable {
    public let tip, leftWing, rightWing: CGPoint
    public let leftNeck, rightNeck, leftTail, rightTail: CGPoint

    /// 太短(看不出方向)時回傳 nil。
    public init?(from start: CGPoint, to end: CGPoint, lineWidth w: CGFloat) {
        let dx = end.x - start.x, dy = end.y - start.y
        let length = hypot(dx, dy)
        guard length >= Geometry.minimumLength else { return nil }
        let u = CGVector(dx: dx / length, dy: dy / length)
        let n = CGVector(dx: -u.dy, dy: u.dx)
        // 短箭頭等比縮小頭部,避免頭比整支還長
        let headLength = min(w * 4.0, length * 0.6)
        let headHalf = headLength * 0.55
        let shaftHalf = min(w / 2, headHalf * 0.5)
        func p(_ along: CGFloat, _ side: CGFloat) -> CGPoint {
            CGPoint(x: start.x + u.dx * along + n.dx * side, y: start.y + u.dy * along + n.dy * side)
        }
        tip = end
        leftWing = p(length - headLength, headHalf)
        rightWing = p(length - headLength, -headHalf)
        leftNeck = p(length - headLength * 0.85, shaftHalf)
        rightNeck = p(length - headLength * 0.85, -shaftHalf)
        // 尾端收細,方向更明顯
        leftTail = p(0, shaftHalf * 0.45)
        rightTail = p(0, -shaftHalf * 0.45)
    }

    public var path: CGPath {
        let path = CGMutablePath()
        path.addLines(between: [leftTail, leftNeck, leftWing, tip, rightWing, rightNeck, rightTail])
        path.closeSubpath()
        return path
    }
}

public enum Geometry {
    /// 拖曳短於此距離視為誤點
    public static let minimumLength: CGFloat = 6

    static func mid(_ a: CGPoint, _ b: CGPoint) -> CGPoint { CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2) }

    /// 以中點二次曲線平滑。fromMid/toMid 讓長筆跡能分段而接縫連續。
    public static func smoothPath(_ pts: [CGPoint], fromMid: Bool = false, toMid: Bool = false) -> CGPath {
        let path = CGMutablePath()
        guard let first = pts.first else { return path }
        guard pts.count > 1 else {
            path.move(to: first)
            path.addLine(to: CGPoint(x: first.x + 0.01, y: first.y))
            return path
        }
        path.move(to: fromMid ? mid(pts[0], pts[1]) : first)
        for i in 1..<(pts.count - 1) {
            path.addQuadCurve(to: mid(pts[i], pts[i + 1]), control: pts[i])
        }
        if !toMid { path.addLine(to: pts[pts.count - 1]) }
        return path
    }
}
