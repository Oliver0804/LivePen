import Foundation

public enum HUDPosition: String, Codable, CaseIterable, Sendable {
    case bottomLeft, bottomCenter, bottomRight, topLeft, topCenter, topRight
    public var title: String {
        switch self {
        case .bottomLeft: return "左下角"
        case .bottomCenter: return "下方中間"
        case .bottomRight: return "右下角"
        case .topLeft: return "左上角"
        case .topCenter: return "上方中間"
        case .topRight: return "右上角"
        }
    }
}

public struct Settings: Codable, Equatable {
    public var tool: PenTool = .arrow
    public var color: PenColor = .red
    public var lineWidth: Double = 8
    public var holdSeconds: Double = 0.8
    public var fadeSeconds: Double = 1.2
    public var keysEnabled = true
    public var keyScope: KeyScope = .shortcuts
    /// 這些 App 在最前面時顯示全部按鍵(單一字母就是指令的軟體)
    public var allKeysApps = AppRule.defaults
    /// 已套用過的預設清單版次;1.0.0 沒有這個欄位,視為 0
    public private(set) var appDefaultsVersion = AppRule.defaultsVersion
    public var keyPosition: HUDPosition = .bottomLeft
    public var keyFontSize: Double = 32
    public var keyDwell: Double = 2
    /// "main"、"mouse" 或螢幕 UUID
    public var keyScreen = "main"
    public var hotkeys = HotkeyAction.defaults
    public var welcomed = false
    public var barEnabled = true
    public var barMode: BarMode = .edgeHide
    public var barPinned = BarItem.defaultPinned
    public var barEdge: BarEdge?
    /// 浮動工具列中心點;nil 表示還沒拖動過
    public var barX: Double?
    public var barY: Double?

    public static let lineWidthRange = 3.0...24.0
    public static let holdRange = 0.0...10.0
    public static let fadeRange = 0.2...10.0
    public static let fontRange = 16.0...72.0
    public static let dwellRange = 0.5...10.0

    public init() {}

    /// 缺欄位或壞值一律退回預設,單一欄位壞掉不影響其他設定。
    public init(from decoder: Decoder) throws {
        let c = try decoder.container(keyedBy: CodingKeys.self)
        func get<T: Decodable>(_ key: CodingKeys, _ fallback: T) -> T {
            ((try? c.decodeIfPresent(T.self, forKey: key)) ?? nil) ?? fallback
        }
        func num(_ key: CodingKeys, _ fallback: Double, _ range: ClosedRange<Double>) -> Double {
            let v = get(key, fallback)
            return v.isFinite ? min(max(v, range.lowerBound), range.upperBound) : fallback
        }
        let d = Settings()
        tool = get(.tool, d.tool)
        color = get(.color, d.color)
        lineWidth = num(.lineWidth, d.lineWidth, Self.lineWidthRange)
        holdSeconds = num(.holdSeconds, d.holdSeconds, Self.holdRange)
        fadeSeconds = num(.fadeSeconds, d.fadeSeconds, Self.fadeRange)
        keysEnabled = get(.keysEnabled, d.keysEnabled)
        keyScope = get(.keyScope, d.keyScope)
        allKeysApps = AppRule.upgrade(get(.allKeysApps, d.allKeysApps), from: get(.appDefaultsVersion, 0))
        keyPosition = get(.keyPosition, d.keyPosition)
        keyFontSize = num(.keyFontSize, d.keyFontSize, Self.fontRange)
        keyDwell = num(.keyDwell, d.keyDwell, Self.dwellRange)
        keyScreen = get(.keyScreen, d.keyScreen)
        welcomed = get(.welcomed, d.welcomed)
        barEnabled = get(.barEnabled, d.barEnabled)
        barMode = get(.barMode, d.barMode)
        barPinned = get(.barPinned, d.barPinned)
        barEdge = (try? c.decodeIfPresent(BarEdge.self, forKey: .barEdge)) ?? nil
        barX = (try? c.decodeIfPresent(Double.self, forKey: .barX)) ?? nil
        barY = (try? c.decodeIfPresent(Double.self, forKey: .barY)) ?? nil
        let saved: [String: KeyCombo] = get(.hotkeys, [:])
        for (name, combo) in saved { if let a = HotkeyAction(rawValue: name) { hotkeys[a] = combo } }
    }

    public func encode(to encoder: Encoder) throws {
        var c = encoder.container(keyedBy: CodingKeys.self)
        try c.encode(tool, forKey: .tool)
        try c.encode(color, forKey: .color)
        try c.encode(lineWidth, forKey: .lineWidth)
        try c.encode(holdSeconds, forKey: .holdSeconds)
        try c.encode(fadeSeconds, forKey: .fadeSeconds)
        try c.encode(keysEnabled, forKey: .keysEnabled)
        try c.encode(keyScope, forKey: .keyScope)
        try c.encode(allKeysApps, forKey: .allKeysApps)
        try c.encode(appDefaultsVersion, forKey: .appDefaultsVersion)
        try c.encode(keyPosition, forKey: .keyPosition)
        try c.encode(keyFontSize, forKey: .keyFontSize)
        try c.encode(keyDwell, forKey: .keyDwell)
        try c.encode(keyScreen, forKey: .keyScreen)
        try c.encode(welcomed, forKey: .welcomed)
        try c.encode(barEnabled, forKey: .barEnabled)
        try c.encode(barMode, forKey: .barMode)
        try c.encode(barPinned, forKey: .barPinned)
        try c.encodeIfPresent(barEdge, forKey: .barEdge)
        try c.encodeIfPresent(barX, forKey: .barX)
        try c.encodeIfPresent(barY, forKey: .barY)
        try c.encode(Dictionary(uniqueKeysWithValues: hotkeys.map { ($0.key.rawValue, $0.value) }), forKey: .hotkeys)
    }
    enum CodingKeys: String, CodingKey {
        case tool, color, lineWidth, holdSeconds, fadeSeconds, keysEnabled, keyScope, allKeysApps, appDefaultsVersion, keyPosition
        case keyFontSize, keyDwell, keyScreen, hotkeys, welcomed, barEnabled, barMode, barPinned, barEdge, barX, barY
    }
}

public final class SettingsStore {
    private let defaults: UserDefaults?
    private static let key = "settings.v1"

    /// defaults 傳 nil 時只存在記憶體(測試與示範用)。
    public init(defaults: UserDefaults?) {
        self.defaults = defaults
        if let data = defaults?.data(forKey: Self.key), let s = try? JSONDecoder().decode(Settings.self, from: data) {
            value = s
        } else {
            value = Settings()
        }
    }
    public var value: Settings {
        didSet {
            guard value != oldValue, let defaults, let data = try? JSONEncoder().encode(value) else { return }
            defaults.set(data, forKey: Self.key)
        }
    }
}
