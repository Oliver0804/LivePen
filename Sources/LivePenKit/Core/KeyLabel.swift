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

/// 在指定 App 裡顯示全部按鍵。項目可以是完整識別碼,或「org.kicad」這種涵蓋整組 App 的前段。
public enum AppRule {
    public static let kicad = "org.kicad"

    public static func match(_ bundleID: String?, in list: [String]) -> String? {
        guard let bundleID else { return nil }
        return list.first { !$0.isEmpty && (bundleID == $0 || bundleID.hasPrefix($0 + ".")) }
    }
    /// 加入清單時用的項目:KiCad 的各個編輯器合成一項
    public static func entry(for bundleID: String) -> String { match(bundleID, in: [kicad]) ?? bundleID }

    public static func toggled(_ bundleID: String, in list: [String]) -> [String] {
        match(bundleID, in: list) != nil ? list.filter { match(bundleID, in: [$0]) == nil } : list + [entry(for: bundleID)]
    }
}
