import Foundation

/// 畫面上目前的按鍵,一次按下就是一格,完全依先後順序。只存在記憶體,清空後不留任何內容。
public struct KeyHistory {
    public private(set) var entries: [String] = []
    private var lastTime: TimeInterval = -.infinity

    public init() {}

    /// 加在最後面。距上次超過 dwell(整列已開始淡出)就重新開始一列,並回傳 true。
    public mutating func push(_ label: String, at time: TimeInterval, dwell: TimeInterval) -> Bool {
        let restarted = entries.isEmpty || time - lastTime > dwell
        if restarted { entries.removeAll() }
        entries.append(label)
        lastTime = time
        return restarted
    }

    /// 畫面放不下時,從最舊的開始移除
    public mutating func dropOldest(_ n: Int) { entries.removeFirst(min(n, entries.count)) }

    /// 按住不放的自動重複:只延長顯示,不增加格數。
    public mutating func extend(at time: TimeInterval) { lastTime = time }

    public mutating func clear() {
        entries.removeAll()
        lastTime = -.infinity
    }
}

/// 一次按鍵要不要顯示的最終判斷。安全輸入永遠優先。
public enum KeyGate {
    public enum Decision: Equatable { case show(String), ignore, purge }

    public static func decide(keyCode: UInt16, mods: Mods, scope: KeyScope, keycap: Bool = false, secureInput: Bool,
                              ownHotkeys: Set<KeyCombo>, translate: KeyLabel.Translator) -> Decision {
        if secureInput { return .purge }
        // LivePen 自己的快捷鍵對觀眾是雜訊
        if ownHotkeys.contains(KeyCombo(keyCode: keyCode, mods: mods)) { return .ignore }
        guard let text = KeyLabel.text(keyCode: keyCode, mods: mods, scope: scope, keycap: keycap, translate: translate) else { return .ignore }
        return .show(text)
    }
}
