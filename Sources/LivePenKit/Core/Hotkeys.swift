import Foundation

public struct KeyCombo: Codable, Hashable, Sendable {
    public let keyCode: UInt16
    public let mods: Mods
    /// 只保留會影響快捷鍵判斷的修飾鍵
    public init(keyCode: UInt16, mods: Mods) {
        self.keyCode = keyCode
        self.mods = mods.intersection([.control, .option, .command, .shift])
    }
    public var isFunctionRow: Bool { KeyLabel.functionKeys[keyCode]?.range(of: #"^F\d+$"#, options: .regularExpression) != nil }

    public func title(_ translate: KeyLabel.Translator) -> String {
        KeyLabel.text(keyCode: keyCode, mods: mods.union(.control), scope: .all, translate: translate)
            .map { mods.contains(.control) ? $0 : String($0.dropFirst()) } ?? "鍵碼 \(keyCode)"
    }
}

public enum HotkeyAction: String, Codable, CaseIterable, Sendable {
    case holdToDraw, toggleDraw, nextTool, nextColor, clear, toggleKeys, toggleBar, hideAll

    public var title: String {
        switch self {
        case .holdToDraw: return "按住才能畫"
        case .toggleDraw: return "開關持續畫圖模式"
        case .nextTool: return "切換工具"
        case .nextColor: return "切換顏色"
        case .clear: return "清除全部筆跡"
        case .toggleKeys: return "開關鍵盤顯示"
        case .toggleBar: return "開關浮動工具列"
        case .hideAll: return "一鍵全部隱藏／恢復"
        }
    }

    /// 全部用 ⌃⌥ 加左手可及的字母:macOS 內建只用到 ⌃⌥Space,OBS 沒有預設全域快捷鍵,
    /// 也避開 Rectangle 的 ⌃⌥ 預設(U I J K D F G E T C、方向鍵、Return)。
    public static let defaults: [HotkeyAction: KeyCombo] = [
        .holdToDraw: KeyCombo(keyCode: 0, mods: [.control, .option]),   // A
        .toggleDraw: KeyCombo(keyCode: 1, mods: [.control, .option]),   // S
        .nextTool: KeyCombo(keyCode: 13, mods: [.control, .option]),    // W
        .nextColor: KeyCombo(keyCode: 12, mods: [.control, .option]),   // Q
        .clear: KeyCombo(keyCode: 7, mods: [.control, .option]),        // X
        .toggleKeys: KeyCombo(keyCode: 6, mods: [.control, .option]),   // Z
        .toggleBar: KeyCombo(keyCode: 11, mods: [.control, .option]),   // B
        .hideAll: KeyCombo(keyCode: 4, mods: [.control, .option]),      // H
    ]
}

public enum HotkeyConflict: Equatable {
    case tooSimple
    case duplicate(HotkeyAction)
    case system(String)
    case refused

    public var message: String {
        switch self {
        case .tooSimple: return "請至少搭配 ⌃⌥⌘ 其中兩個，或單獨使用 F1–F20，才不會和一般軟體的快捷鍵衝突。"
        case .duplicate(let a): return "已經用在「\(a.title)」。"
        case .system(let name): return "和 macOS 的快捷鍵衝突（\(name)）。"
        case .refused: return "系統拒絕註冊這組快捷鍵，請換一組。"
        }
    }

    static let wellKnown: [KeyCombo: String] = [
        KeyCombo(keyCode: 49, mods: [.control, .option]): "切換輸入方式",
        KeyCombo(keyCode: 49, mods: [.control, .command]): "表情符號與符號",
        KeyCombo(keyCode: 49, mods: [.option, .command]): "Finder 搜尋",
        KeyCombo(keyCode: 3, mods: [.control, .command]): "進入全螢幕",
        KeyCombo(keyCode: 12, mods: [.control, .command]): "鎖定螢幕",
        KeyCombo(keyCode: 12, mods: [.command, .shift]): "登出",
        KeyCombo(keyCode: 2, mods: [.control, .command]): "查詢字典",
        KeyCombo(keyCode: 53, mods: [.option, .command]): "強制結束",
        KeyCombo(keyCode: 2, mods: [.option, .command]): "隱藏 Dock",
        KeyCombo(keyCode: 4, mods: [.option, .command]): "隱藏其他 App",
        KeyCombo(keyCode: 13, mods: [.option, .command]): "關閉所有視窗",
        KeyCombo(keyCode: 46, mods: [.option, .command]): "縮小所有視窗",
    ]

    /// system 由呼叫端提供目前系統啟用中的快捷鍵。
    public static func check(_ combo: KeyCombo, for action: HotkeyAction,
                             in bindings: [HotkeyAction: KeyCombo], system: Set<KeyCombo>) -> HotkeyConflict? {
        let strong = [Mods.control, .option, .command].filter { combo.mods.contains($0) }.count
        guard strong >= 2 || combo.isFunctionRow else { return .tooSimple }
        if let other = HotkeyAction.allCases.first(where: { $0 != action && bindings[$0] == combo }) { return .duplicate(other) }
        if let name = wellKnown[combo] { return .system(name) }
        if system.contains(combo) { return .system("「系統設定 › 鍵盤 › 鍵盤快速鍵」中已啟用") }
        return nil
    }
}
