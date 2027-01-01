import AppKit
import QuartzCore

final class AnimationEnd: NSObject, CAAnimationDelegate {
    private let handler: (Bool) -> Void
    init(_ handler: @escaping (Bool) -> Void) { self.handler = handler }
    func animationDidStop(_ anim: CAAnimation, finished flag: Bool) { handler(flag) }
}

extension CALayer {
    /// 停留 hold 秒後淡出。整段交給 Core Animation,App 端沒有計時器也不重繪。
    func fadeOut(hold: Double, duration: Double, completion: @escaping (_ finished: Bool) -> Void) {
        let a = CABasicAnimation(keyPath: "opacity")
        a.fromValue = 1
        a.toValue = 0
        a.beginTime = convertTime(CACurrentMediaTime(), from: nil) + hold
        a.duration = max(duration, 0.05)
        a.fillMode = .both
        a.isRemovedOnCompletion = false
        a.timingFunction = CAMediaTimingFunction(name: .easeIn)
        // 淡出 30fps 就夠順,高更新率螢幕不必跑滿
        a.preferredFrameRateRange = CAFrameRateRange(minimum: 20, maximum: 30, preferred: 30)
        a.delegate = AnimationEnd(completion)
        add(a, forKey: "fade")
    }
}

public func withoutActions(_ body: () -> Void) {
    CATransaction.begin()
    CATransaction.setDisableActions(true)
    body()
    CATransaction.commit()
}

/// 一筆:底層深色描邊、上層本色,分兩組讓長筆跡分段後接縫看不見。
public final class Stroke {
    public let root = CALayer()
    private let outlineGroup = CALayer(), colorGroup = CALayer()
    private let tool: PenTool, color: CGColor, width: CGFloat, outlineWidth: CGFloat, scale: CGFloat
    private let start: CGPoint
    private var points: [CGPoint]
    private var fromMid = false
    private var outlineShape: CAShapeLayer, colorShape: CAShapeLayer
    public private(set) var isVisible = false

    /// 每段點數上限,讓「每次滑鼠移動」的成本固定,不隨筆跡變長而增加
    private static let chunkSize = 40
    private static let minimumStep: CGFloat = 1.5

    public init(tool: PenTool, color: PenColor, width: CGFloat, scale: CGFloat, at p: CGPoint) {
        self.tool = tool
        self.color = color.rgb.cgColor
        self.width = width
        self.scale = scale
        outlineWidth = max(1.5, width * 0.18)
        start = p
        points = [p]
        outlineShape = CAShapeLayer()
        colorShape = CAShapeLayer()
        root.addSublayer(outlineGroup)
        root.addSublayer(colorGroup)
        addShapes()
        if tool == .freehand { redrawFreehand() }
    }

    private func addShapes() {
        outlineShape = make(PenColor.outline.cgColor, in: outlineGroup, stroke: tool == .arrow ? outlineWidth * 2 : width + outlineWidth * 2)
        colorShape = make(color, in: colorGroup, stroke: tool == .arrow ? 0 : width)
    }

    private func make(_ c: CGColor, in group: CALayer, stroke: CGFloat) -> CAShapeLayer {
        let s = CAShapeLayer()
        s.contentsScale = scale
        s.fillColor = tool == .arrow ? c : nil
        s.strokeColor = stroke > 0 ? c : nil
        s.lineWidth = stroke
        s.lineCap = .round
        s.lineJoin = .round
        group.addSublayer(s)
        return s
    }

    public func move(to p: CGPoint) {
        switch tool {
        case .arrow:
            set(ArrowGeometry(from: start, to: p, lineWidth: width)?.path)
        case .line:
            set(hypot(p.x - start.x, p.y - start.y) >= Geometry.minimumLength ? Geometry.smoothPath([start, p]) : nil)
        case .freehand:
            guard let last = points.last, hypot(p.x - last.x, p.y - last.y) >= Self.minimumStep else { return }
            points.append(p)
            if points.count >= Self.chunkSize {
                set(Geometry.smoothPath(points, fromMid: fromMid, toMid: true))
                points.removeFirst(points.count - 2)
                fromMid = true
                addShapes()
            }
            redrawFreehand()
        }
    }

    private func redrawFreehand() { set(Geometry.smoothPath(points, fromMid: fromMid)) }

    private func set(_ path: CGPath?) {
        outlineShape.path = path
        colorShape.path = path
        isVisible = path != nil || fromMid
    }
    var segmentCount: Int { colorGroup.sublayers?.count ?? 0 }
}

/// 圓角文字膠囊,按鍵與提示共用。
public final class PillLayer: CALayer {
    private let textLayer = CATextLayer()

    public override init() { super.init() }
    public override init(layer: Any) { super.init(layer: layer) }
    required init?(coder: NSCoder) { fatalError("不使用 nib") }

    public static func attributed(_ text: String, suffix: String = "", size: CGFloat, color: CGColor = .white) -> NSAttributedString {
        let font = NSFont.systemFont(ofSize: size, weight: .semibold)
        let s = NSMutableAttributedString(string: text, attributes: [.font: font, .foregroundColor: NSColor(cgColor: color) ?? .white])
        if !suffix.isEmpty {
            s.append(NSAttributedString(string: suffix, attributes: [.font: font, .foregroundColor: NSColor(cgColor: PenColor.yellow.rgb.cgColor) ?? .yellow]))
        }
        return s
    }

    /// 設定文字並回傳膠囊大小
    @discardableResult
    public func set(_ text: NSAttributedString, fontSize: CGFloat, scale: CGFloat, leading: CGFloat = 0) -> CGSize {
        let t = text.size()
        let padX = fontSize * 0.5, padY = fontSize * 0.28
        let size = CGSize(width: ceil(max(t.width + padX * 2 + leading, t.height + padY * 2)), height: ceil(t.height + padY * 2))
        backgroundColor = CGColor(srgbRed: 0.07, green: 0.07, blue: 0.1, alpha: 0.88)
        borderColor = CGColor(srgbRed: 1, green: 1, blue: 1, alpha: 0.35)
        borderWidth = max(1, fontSize / 24)
        cornerRadius = fontSize * 0.35
        bounds.size = size
        if textLayer.superlayer == nil { addSublayer(textLayer) }
        textLayer.contentsScale = scale
        textLayer.string = text
        textLayer.frame = CGRect(x: leading + (size.width - leading - ceil(t.width)) / 2, y: padY, width: ceil(t.width) + 1, height: ceil(t.height))
        return size
    }
}

/// 按鍵列:只更新有變動的膠囊。
public final class KeyRowLayer: CALayer {
    private var pills: [PillLayer] = []

    public func update(_ entries: [KeyHistory.Entry], change: KeyHistory.Change, fontSize: CGFloat, scale: CGFloat, position: HUDPosition) {
        switch change {
        case .restarted:
            pills.forEach { $0.removeFromSuperlayer() }
            pills = entries.map { _ in addPill() }
        case .merged: break
        case .appended(let dropped):
            pills.prefix(dropped).forEach { $0.removeFromSuperlayer() }
            pills.removeFirst(min(dropped, pills.count))
            pills.append(addPill())
        }
        guard let last = entries.last, let pill = pills.last else { return }
        pill.set(PillLayer.attributed(last.label, suffix: last.count > 1 ? " ×\(last.count)" : "", size: fontSize), fontSize: fontSize, scale: scale)
        layoutRow(gap: fontSize * 0.3, position: position)
    }

    public func clear() {
        pills.forEach { $0.removeFromSuperlayer() }
        pills.removeAll()
    }

    private func addPill() -> PillLayer {
        let p = PillLayer()
        p.anchorPoint = .zero
        addSublayer(p)
        return p
    }

    private func layoutRow(gap: CGFloat, position: HUDPosition) {
        let total = pills.reduce(0) { $0 + $1.bounds.width } + gap * CGFloat(max(0, pills.count - 1))
        var x: CGFloat
        switch position {
        case .bottomLeft, .topLeft: x = 0
        case .bottomCenter, .topCenter: x = (bounds.width - total) / 2
        case .bottomRight, .topRight: x = bounds.width - total
        }
        // 太寬時寧可裁掉舊的,也要留住最新的
        if total > bounds.width { x = bounds.width - total }
        for p in pills {
            p.position = CGPoint(x: x.rounded(), y: 0)
            x += p.bounds.width + gap
        }
    }
    var pillCount: Int { pills.count }
}
