import CoreGraphics

public enum BarMode: String, Codable, CaseIterable, Sendable {
    case edgeHide, pinned, full
    public var title: String {
        switch self {
        case .edgeHide: return "靠邊隱藏，滑鼠靠近再出現"
        case .pinned: return "只留常用按鈕，滑鼠移上去再展開"
        case .full: return "一直全部顯示"
        }
    }
}

public enum BarItem: String, Codable, CaseIterable, Sendable {
    case draw, arrow, line, freehand, color, clear, keys, settings
    public var title: String {
        switch self {
        case .draw: return "持續畫圖模式"
        case .arrow: return "箭頭"
        case .line: return "直線"
        case .freehand: return "自由筆跡"
        case .color: return "切換顏色"
        case .clear: return "清除全部筆跡"
        case .keys: return "顯示鍵盤操作"
        case .settings: return "設定"
        }
    }
    public static let defaultPinned: [BarItem] = [.draw, .arrow, .freehand, .color, .clear]
}

public enum BarEdge: String, Codable, CaseIterable, Sendable {
    case left, right, top, bottom
    var isVertical: Bool { self == .left || self == .right }
}

public enum BarLayout {
    public static let snapDistance: CGFloat = 40

    /// 放開拖曳後要吸附哪一邊;force 時一定吸附最近的邊。
    public static func edge(for f: CGRect, in area: CGRect, force: Bool) -> BarEdge? {
        let distances: [(BarEdge, CGFloat)] = [(.left, f.minX - area.minX), (.right, area.maxX - f.maxX), (.top, area.maxY - f.maxY), (.bottom, f.minY - area.minY)]
        let nearest = distances.min { $0.1 < $1.1 }!
        return force || nearest.1 <= snapDistance ? nearest.0 : nil
    }

    /// 以中心點定位、貼齊邊緣、不超出螢幕。收起與展開共用同一中心,所以展開後一定蓋住原本的把手。
    public static func frame(size: CGSize, center: CGPoint, edge: BarEdge?, in area: CGRect) -> CGRect {
        var x = min(max(center.x - size.width / 2, area.minX), max(area.minX, area.maxX - size.width))
        var y = min(max(center.y - size.height / 2, area.minY), max(area.minY, area.maxY - size.height))
        switch edge {
        case .left: x = area.minX
        case .right: x = area.maxX - size.width
        case .top: y = area.maxY - size.height
        case .bottom: y = area.minY
        case nil: break
        }
        return CGRect(x: x, y: y, width: size.width, height: size.height)
    }
}
