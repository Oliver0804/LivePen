import Foundation

public struct Mods: OptionSet, Codable, Hashable, Sendable {
    public let rawValue: Int
    public init(rawValue: Int) { self.rawValue = rawValue }
    public static let control = Mods(rawValue: 1)
    public static let option = Mods(rawValue: 2)
    public static let command = Mods(rawValue: 4)
    public static let shift = Mods(rawValue: 8)
    public static let fn = Mods(rawValue: 16)
    public static let capsLock = Mods(rawValue: 32)

    /// 依 ⌃⌥⌘⇧ 排列(例如「⌘⇧S」)
    public var symbols: String {
        (contains(.control) ? "⌃" : "") + (contains(.option) ? "⌥" : "")
            + (contains(.command) ? "⌘" : "") + (contains(.shift) ? "⇧" : "")
    }
}

public enum KeyScope: String, Codable, CaseIterable, Sendable {
    case shortcuts, all
    public var title: String {
        self == .shortcuts ? "只顯示快捷鍵和功能鍵" : "顯示全部按鍵"
    }
}

/// 按鍵代碼 → 觀眾看得懂的文字
public enum KeyLabel {
    /// (keyCode, 是否按住 Shift) → 該鍵盤配置下的字元
    public typealias Translator = (UInt16, Bool) -> String?

    public static let functionKeys: [UInt16: String] = [
        36: "Return", 48: "Tab", 51: "Delete", 53: "Esc", 71: "Clear", 76: "Enter", 117: "⌦",
        123: "←", 124: "→", 125: "↓", 126: "↑",
        115: "Home", 119: "End", 116: "Page Up", 121: "Page Down", 114: "Help",
        122: "F1", 120: "F2", 99: "F3", 118: "F4", 96: "F5", 97: "F6", 98: "F7", 100: "F8",
        101: "F9", 109: "F10", 103: "F11", 111: "F12", 105: "F13", 107: "F14", 113: "F15",
        106: "F16", 64: "F17", 79: "F18", 80: "F19", 90: "F20",
        102: "英數", 104: "かな",
    ]
    static let space: UInt16 = 49

    /// 回傳 nil 表示在這個範圍下不該顯示。
    /// keycap:單一字母就是指令的軟體(如 KiCad),以大寫鍵帽樣式顯示,例如 R、⇧R。
    public static func text(keyCode: UInt16, mods: Mods, scope: KeyScope, keycap: Bool = false, translate: Translator) -> String? {
        let isCommand = !mods.isDisjoint(with: [.control, .command])
        if let name = functionKeys[keyCode] {
            return mods.symbols + name
        }
        // 以下都是會打出文字的鍵;⌥+字母與 Shift+字母也算打字,預設範圍不顯示
        let isShortcut = isCommand || mods.contains(.fn)
        guard isShortcut || scope == .all else { return nil }
        if keyCode == space { return mods.symbols + "Space" }
        let prefix = mods.contains(.fn) ? "fn " : ""
        if isShortcut || keycap || mods.contains(.option) {
            guard let base = printable(translate(keyCode, false)) else { return nil }
            return prefix + mods.symbols + base.uppercased()
        }
        guard let typed = printable(translate(keyCode, mods.contains(.shift))) else { return nil }
        return mods.contains(.capsLock) ? typed.uppercased() : typed
    }

    private static func printable(_ s: String?) -> String? {
        guard let s, !s.isEmpty, s.unicodeScalars.allSatisfy({ $0.value > 32 && $0.value != 127 }) else { return nil }
        return s
    }
}

/// 在指定 App 裡顯示全部按鍵。項目可以是:
/// - 完整識別碼,或「org.kicad」這種涵蓋整組 App 的前段
/// - 「app:名稱.app」,用於沒有識別碼的 App(例如自行編譯的 FreeCAD)
public enum AppRule {
    public static let kicad = "org.kicad"
    public static let freecad = "org.freecad"
    public static let defaults = [kicad, freecad]
    /// 預設清單的版次。每次新增預設 App 時加一,舊設定只會補上一次。
    public static let defaultsVersion = 1

    public static func groupName(_ entry: String) -> String? { [kicad: "KiCad", freecad: "FreeCAD"][entry] }

    /// App 的辨識字串:優先用識別碼,沒有才用檔名。
    public static func identify(bundleID: String?, path: String?) -> String? {
        if let bundleID, !bundleID.isEmpty { return bundleID }
        // 取最外層的 .app;FreeCAD 的啟動器會換成套件內部的執行檔
        guard let name = path?.split(separator: "/").first(where: { $0.hasSuffix(".app") }) else { return nil }
        return name.lowercased().hasPrefix("freecad") ? freecad + ".FreeCAD" : "app:" + name
    }

    public static func match(_ id: String?, in list: [String]) -> String? {
        guard let id, !id.isEmpty else { return nil }
        return list.first { !$0.isEmpty && (id == $0 || id.hasPrefix($0 + ".")) }
    }
    /// 加入清單時用的項目:同一套軟體的各個 App 合成一項
    public static func entry(for id: String) -> String { match(id, in: defaults) ?? id }

    public static func adding(_ id: String, to list: [String]) -> [String] {
        id.isEmpty || match(id, in: list) != nil ? list : list + [entry(for: id)]
    }
    public static func removing(_ id: String, from list: [String]) -> [String] { list.filter { match(id, in: [$0]) == nil } }

    /// 從舊版升級:補上當時還沒有的預設 App,保留使用者原有的清單。
    static func upgrade(_ list: [String], from version: Int) -> [String] {
        version < 1 ? adding(freecad + ".FreeCAD", to: list) : list
    }
}
