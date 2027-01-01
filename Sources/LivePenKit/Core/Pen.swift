import CoreGraphics

public enum PenTool: String, Codable, CaseIterable, Sendable {
    case arrow, line, freehand

    public var title: String {
        switch self {
        case .arrow: return "箭頭"
        case .line: return "直線"
        case .freehand: return "自由筆跡"
        }
    }
    public var symbolName: String {
        switch self {
        case .arrow: return "arrow.up.right"
        case .line: return "line.diagonal"
        case .freehand: return "scribble"
        }
    }
}

public struct RGB: Equatable, Sendable {
    public let r, g, b: Double
    public init(_ r: Double, _ g: Double, _ b: Double) { self.r = r; self.g = g; self.b = b }

    public var cgColor: CGColor { CGColor(srgbRed: r, green: g, blue: b, alpha: 1) }

    /// WCAG 相對亮度
    var luminance: Double {
        func f(_ c: Double) -> Double { c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4) }
        return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)
    }
    public func contrast(with other: RGB) -> Double {
        let a = luminance, b = other.luminance
        return (max(a, b) + 0.05) / (min(a, b) + 0.05)
    }
}

public enum PenColor: String, Codable, CaseIterable, Sendable {
    case red, orange, yellow, green, cyan, magenta, white

    public var title: String {
        switch self {
        case .red: return "紅"
        case .orange: return "橘"
        case .yellow: return "黃"
        case .green: return "綠"
        case .cyan: return "藍"
        case .magenta: return "桃紅"
        case .white: return "白"
        }
    }
    public var rgb: RGB {
        switch self {
        case .red: return RGB(1.00, 0.23, 0.19)
        case .orange: return RGB(1.00, 0.58, 0.00)
        case .yellow: return RGB(1.00, 0.90, 0.00)
        case .green: return RGB(0.19, 0.90, 0.35)
        case .cyan: return RGB(0.10, 0.70, 1.00)
        case .magenta: return RGB(1.00, 0.28, 0.75)
        case .white: return RGB(1.00, 1.00, 1.00)
        }
    }
    /// 所有顏色共用的深色描邊:淺色背景靠描邊、深色背景靠本色,兩邊都看得清楚。
    public static let outline = RGB(0.05, 0.05, 0.08)
}

public extension CaseIterable where Self: Equatable, AllCases.Index == Int {
    var next: Self {
        let all = Self.allCases
        return all[(all.firstIndex(of: self)! + 1) % all.count]
    }
}
