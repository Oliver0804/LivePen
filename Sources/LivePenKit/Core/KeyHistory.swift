import Foundation

/// 畫面上目前的按鍵。只存在記憶體,清空後不留任何內容。
public struct KeyHistory {
    public struct Entry: Equatable {
        public let label: String
        public var count: Int
        public var text: String { count > 1 ? "\(label) ×\(count)" : label }
    }
    public enum Change: Equatable { case merged, appended(dropped: Int), restarted }

    public static let maxEntries = 6
    public private(set) var entries: [Entry] = []
    private var lastTime: TimeInterval = -.infinity

    public init() {}

    /// 距上次超過 dwell(已開始淡出)就重新開始一列。
    public mutating func push(_ label: String, at time: TimeInterval, dwell: TimeInterval) -> Change {
        let expired = time - lastTime > dwell
        lastTime = time
        if expired || entries.isEmpty {
            entries = [Entry(label: label, count: 1)]
            return .restarted
        }
        if entries[entries.count - 1].label == label {
            entries[entries.count - 1].count += 1
            return .merged
        }
        entries.append(Entry(label: label, count: 1))
        let dropped = max(0, entries.count - Self.maxEntries)
        entries.removeFirst(dropped)
        return .appended(dropped: dropped)
    }

    /// 按住不放的自動重複:只延長顯示,不增加次數。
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
