import XCTest
@testable import LivePenKit

/// 固定的美式配置,讓結果不受執行測試的電腦影響
private let us: KeyLabel.Translator = { code, shift in
    let table: [UInt16: (String, String)] = [0: ("a", "A"), 1: ("s", "S"), 8: ("c", "C"), 18: ("1", "!"), 44: ("/", "?"), 49: (" ", " "), 84: ("2", "2")]
    return table[code].map { shift ? $0.1 : $0.0 }
}

final class KeyLabelTests: XCTestCase {
    private func text(_ code: UInt16, _ mods: Mods = [], _ scope: KeyScope = .shortcuts) -> String? {
        KeyLabel.text(keyCode: code, mods: mods, scope: scope, translate: us)
    }
    func testShortcuts() {
        XCTAssertEqual(text(1, [.command, .shift]), "⌘⇧S")
        XCTAssertEqual(text(0, [.control, .option, .command, .shift]), "⌃⌥⌘⇧A")
        XCTAssertEqual(text(44, .command), "⌘/")
        XCTAssertEqual(text(49, .command), "⌘Space")
        XCTAssertEqual(text(3, .fn), nil, "翻不出字元時不顯示亂碼")
        XCTAssertEqual(text(0, .fn), "fn A")
    }
    func testFunctionKeys() {
        XCTAssertEqual(text(36), "Return")
        XCTAssertEqual([123, 124, 125, 126].map { text($0, .fn) }, ["←", "→", "↓", "↑"])
        XCTAssertEqual(text(48, .shift), "⇧Tab")
        XCTAssertEqual(text(122, .fn), "F1")
        XCTAssertEqual(text(53), "Esc")
    }
    func testDefaultScopeHidesTyping() {
        for mods: Mods in [[], .shift, .capsLock, .option, [.option, .shift]] {
            XCTAssertNil(text(0, mods), "預設範圍不得顯示打字內容 \(mods)")
            XCTAssertNil(text(18, mods))
            XCTAssertNil(text(49, mods))
            XCTAssertNil(text(84, mods), "數字鍵盤也是打字")
        }
    }
    func testAllScopeShowsTyping() {
        XCTAssertEqual(text(0, [], .all), "a")
        XCTAssertEqual(text(0, .shift, .all), "A")
        XCTAssertEqual(text(0, .capsLock, .all), "A")
        XCTAssertEqual(text(18, .shift, .all), "!")
        XCTAssertEqual(text(49, [], .all), "Space")
        XCTAssertEqual(text(0, .option, .all), "⌥A")
    }
    func testRealLayoutTranslates() {
        let layout = KeyboardLayout()
        XCTAssertNotNil(layout.translate(0, false))
    }
}

final class KeyHistoryTests: XCTestCase {
    func testMergeCounts() {
        var h = KeyHistory()
        XCTAssertEqual(h.push("←", at: 0, dwell: 2), .restarted)
        XCTAssertEqual(h.push("←", at: 0.2, dwell: 2), .merged)
        XCTAssertEqual(h.push("←", at: 0.4, dwell: 2), .merged)
        XCTAssertEqual(h.entries.map(\.text), ["← ×3"])
        XCTAssertEqual(h.push("→", at: 0.6, dwell: 2), .appended(dropped: 0))
        XCTAssertEqual(h.push("←", at: 0.8, dwell: 2), .appended(dropped: 0))
        XCTAssertEqual(h.entries.map(\.text), ["← ×3", "→", "←"], "中間隔了別的鍵就不合併")
    }
    func testRestartAfterDwell() {
        var h = KeyHistory()
        _ = h.push("A", at: 0, dwell: 2)
        XCTAssertEqual(h.push("A", at: 2.5, dwell: 2), .restarted)
        XCTAssertEqual(h.entries.map(\.text), ["A"])
    }
    func testAutoRepeatExtendsWithoutCounting() {
        var h = KeyHistory()
        _ = h.push("A", at: 0, dwell: 2)
        h.extend(at: 1.9)
        XCTAssertEqual(h.push("A", at: 3, dwell: 2), .merged)
        XCTAssertEqual(h.entries.first?.count, 2)
    }
    func testLimitAndClear() {
        var h = KeyHistory()
        for i in 0..<KeyHistory.maxEntries { _ = h.push("k\(i)", at: 0, dwell: 2) }
        XCTAssertEqual(h.push("new", at: 0, dwell: 2), .appended(dropped: 1))
        XCTAssertEqual(h.entries.count, KeyHistory.maxEntries)
        h.clear()
        XCTAssertTrue(h.entries.isEmpty)
        XCTAssertEqual(h.push("new", at: 0, dwell: 2), .restarted)
    }
}

final class KeyGateTests: XCTestCase {
    private let own: Set<KeyCombo> = [KeyCombo(keyCode: 1, mods: [.control, .option])]
    private func decide(_ code: UInt16, _ mods: Mods, secure: Bool = false, scope: KeyScope = .shortcuts) -> KeyGate.Decision {
        KeyGate.decide(keyCode: code, mods: mods, scope: scope, secureInput: secure, ownHotkeys: own, translate: us)
    }
    func testSecureInputAlwaysPurges() {
        for scope in KeyScope.allCases {
            XCTAssertEqual(decide(8, .command, secure: true, scope: scope), .purge)
            XCTAssertEqual(decide(36, [], secure: true, scope: scope), .purge)
            XCTAssertEqual(decide(0, [], secure: true, scope: scope), .purge)
        }
    }
    func testNormal() {
        XCTAssertEqual(decide(8, .command), .show("⌘C"))
        XCTAssertEqual(decide(0, []), .ignore)
        XCTAssertEqual(decide(0, [], scope: .all), .show("a"))
        XCTAssertEqual(decide(1, [.control, .option, .capsLock], scope: .all), .ignore, "不顯示 LivePen 自己的快捷鍵")
    }
}

final class HotkeyTests: XCTestCase {
    private let d = HotkeyAction.defaults
    private func check(_ c: KeyCombo, _ a: HotkeyAction = .clear, system: Set<KeyCombo> = []) -> HotkeyConflict? {
        HotkeyConflict.check(c, for: a, in: d, system: system)
    }
    func testDefaultsAreCompleteAndConflictFree() {
        XCTAssertEqual(Set(d.keys), Set(HotkeyAction.allCases))
        XCTAssertEqual(Set(d.values).count, d.count)
        for (a, c) in d { XCTAssertNil(check(c, a), a.title) }
    }
    func testConflicts() {
        XCTAssertEqual(check(d[.toggleDraw]!), .duplicate(.toggleDraw))
        XCTAssertEqual(check(KeyCombo(keyCode: 8, mods: .command)), .tooSimple)
        XCTAssertEqual(check(KeyCombo(keyCode: 8, mods: [.command, .shift])), .tooSimple)
        XCTAssertEqual(check(KeyCombo(keyCode: 36, mods: [])), .tooSimple, "Return 不是 F 鍵")
        XCTAssertNil(check(KeyCombo(keyCode: 100, mods: [])), "F8 可單獨使用")
        if case .system = check(KeyCombo(keyCode: 49, mods: [.control, .option])) {} else { XCTFail("⌃⌥Space 應衝突") }
        let free = KeyCombo(keyCode: 9, mods: [.control, .option])
        XCTAssertNil(check(free))
        if case .system = check(free, system: [free]) {} else { XCTFail("應採用系統清單") }
    }
    func testTitle() {
        XCTAssertEqual(d[.toggleDraw]!.title(us), "⌃⌥S")
        XCTAssertEqual(KeyCombo(keyCode: 0, mods: [.option, .command]).title(us), "⌥⌘A")
        XCTAssertEqual(KeyCombo(keyCode: 100, mods: []).title(us), "F8")
    }
}

final class DrawStateTests: XCTestCase {
    func testHoldAndToggle() {
        var s = DrawState()
        XCTAssertFalse(s.isDrawing)
        s.holdBegan(); XCTAssertTrue(s.isDrawing)
        s.holdEnded(); XCTAssertFalse(s.isDrawing)
        s.toggle(); s.holdBegan(); s.holdEnded()
        XCTAssertTrue(s.isDrawing, "持續模式不受按住鍵影響")
        s.exit(); XCTAssertFalse(s.isDrawing)
    }
    func testHiddenBlocksDrawing() {
        var s = DrawState()
        s.toggle(); s.toggleHidden()
        XCTAssertFalse(s.isDrawing)
        s.holdBegan(); s.toggle()
        XCTAssertFalse(s.isDrawing)
        s.toggleHidden()
        XCTAssertFalse(s.isDrawing, "恢復後不會突然進入畫圖模式")
    }
}

final class GeometryTests: XCTestCase {
    func testHorizontalArrow() throws {
        let a = try XCTUnwrap(ArrowGeometry(from: .zero, to: CGPoint(x: 200, y: 0), lineWidth: 10))
        XCTAssertEqual(a.tip, CGPoint(x: 200, y: 0))
        XCTAssertEqual(a.leftWing.x, 160, accuracy: 0.001)
        XCTAssertEqual(a.leftWing.y, 22, accuracy: 0.001)
        XCTAssertEqual(a.rightWing.y, -22, accuracy: 0.001)
        XCTAssertEqual(a.leftNeck.y, 5, accuracy: 0.001)
    }
    func testSymmetryInAnyDirection() throws {
        for deg in stride(from: 0.0, to: 360, by: 30) {
            let r = deg * .pi / 180
            let tip = CGPoint(x: 50 + cos(r) * 150, y: 50 + sin(r) * 150)
            let a = try XCTUnwrap(ArrowGeometry(from: CGPoint(x: 50, y: 50), to: tip, lineWidth: 8))
            let l = hypot(a.leftWing.x - tip.x, a.leftWing.y - tip.y), q = hypot(a.rightWing.x - tip.x, a.rightWing.y - tip.y)
            XCTAssertEqual(l, q, accuracy: 0.001)
            XCTAssertTrue(a.path.contains(CGPoint(x: 50 + cos(r) * 140, y: 50 + sin(r) * 140)))
        }
    }
    func testShortArrowHeadStaysShorterThanArrow() throws {
        let a = try XCTUnwrap(ArrowGeometry(from: .zero, to: CGPoint(x: 10, y: 0), lineWidth: 24))
        XCTAssertGreaterThan(a.leftWing.x, 0)
        XCTAssertNil(ArrowGeometry(from: .zero, to: CGPoint(x: 2, y: 0), lineWidth: 8), "誤點不留下箭頭")
        XCTAssertNil(ArrowGeometry(from: .zero, to: .zero, lineWidth: 8))
    }
    func testFreehandChunksKeepPerMoveCostBounded() {
        let s = Stroke(tool: .freehand, color: .red, width: 8, scale: 2, at: .zero)
        for i in 1...400 { s.move(to: CGPoint(x: i * 3, y: i % 20)) }
        XCTAssertGreaterThan(s.segmentCount, 8)
        XCTAssertLessThan(s.segmentCount, 14)
    }
    func testEveryColorReadableOnBlackAndWhite() {
        let black = RGB(0, 0, 0), white = RGB(1, 1, 1)
        XCTAssertGreaterThanOrEqual(PenColor.allCases.count, 5)
        XCTAssertGreaterThan(PenColor.outline.contrast(with: white), 7)
        for c in PenColor.allCases {
            XCTAssertGreaterThan(c.rgb.contrast(with: black), 4.5, c.title)
            XCTAssertGreaterThan(c.rgb.contrast(with: PenColor.outline), 4.5, c.title)
        }
    }
}

final class SettingsTests: XCTestCase {
    private func suite() -> UserDefaults {
        let name = "livepen.test.\(UUID().uuidString)"
        let d = UserDefaults(suiteName: name)!
        addTeardownBlock { d.removePersistentDomain(forName: name) }
        return d
    }
    func testDefaults() {
        let s = Settings()
        XCTAssertEqual(s.keyScope, .shortcuts)
        XCTAssertEqual(s.holdSeconds + s.fadeSeconds, 2, accuracy: 0.001)
    }
    func testRoundTrip() {
        let d = suite()
        let store = SettingsStore(defaults: d)
        store.value.tool = .freehand
        store.value.color = .cyan
        store.value.lineWidth = 12
        store.value.keyPosition = .topRight
        store.value.keyScope = .all
        store.value.hotkeys[.clear] = KeyCombo(keyCode: 100, mods: [])
        XCTAssertEqual(SettingsStore(defaults: d).value, store.value)
    }
    func testBadValuesFallBack() throws {
        let json = #"{"tool":"laser","color":"green","lineWidth":9999,"fadeSeconds":-3,"keyDwell":"x","hotkeys":{"nope":{"keyCode":1,"mods":3}}}"#
        let s = try JSONDecoder().decode(Settings.self, from: Data(json.utf8))
        XCTAssertEqual(s.tool, .arrow)
        XCTAssertEqual(s.color, .green)
        XCTAssertEqual(s.lineWidth, Settings.lineWidthRange.upperBound)
        XCTAssertEqual(s.fadeSeconds, Settings.fadeRange.lowerBound)
        XCTAssertEqual(s.keyDwell, 2)
        XCTAssertEqual(s.hotkeys, HotkeyAction.defaults)
    }
    func testCorruptDataFallsBack() {
        let d = suite()
        d.set(Data("壞掉".utf8), forKey: "settings.v1")
        XCTAssertEqual(SettingsStore(defaults: d).value, Settings())
    }
}

final class BarLayoutTests: XCTestCase {
    private let area = CGRect(x: 1920, y: -720, width: 1080, height: 1900)
    func testSnap() {
        let mid = CGRect(x: 2300, y: 0, width: 200, height: 80)
        XCTAssertNil(BarLayout.edge(for: mid, in: area, force: false))
        XCTAssertEqual(BarLayout.edge(for: mid, in: area, force: true), .left)
        XCTAssertEqual(BarLayout.edge(for: mid.offsetBy(dx: 470, dy: 0), in: area, force: false), .right)
        XCTAssertEqual(BarLayout.edge(for: CGRect(x: 2300, y: 1090, width: 200, height: 80), in: area, force: false), .top)
    }
    func testFrameStaysOnScreenAndContainsStrip() {
        for edge in BarEdge.allCases {
            for c in [CGPoint(x: 1920, y: -720), CGPoint(x: 3000, y: 1180), CGPoint(x: 2400, y: 300)] {
                let strip = edge == .left || edge == .right ? CGSize(width: 8, height: 90) : CGSize(width: 90, height: 8)
                let big = BarLayout.frame(size: CGSize(width: 290, height: 290), center: c, edge: edge, in: area)
                XCTAssertTrue(area.contains(big))
                XCTAssertTrue(big.contains(BarLayout.frame(size: strip, center: c, edge: edge, in: area)))
            }
        }
    }
    func testSettingsRoundTrip() throws {
        var s = Settings()
        s.barMode = .pinned; s.barPinned = [.draw]; s.barEdge = .top; s.barX = 5; s.barY = 6
        XCTAssertEqual(try JSONDecoder().decode(Settings.self, from: JSONEncoder().encode(s)), s)
    }
}

final class AppRuleTests: XCTestCase {
    func testKiCadEditorsMatchAsGroup() {
        let list = Settings().allKeysApps
        for id in ["org.kicad.kicad", "org.kicad.pcbnew", "org.kicad.eeschema"] { XCTAssertNotNil(AppRule.match(id, in: list), id) }
        for id in ["org.kicadx.app", "com.apple.MobileSMS", nil] { XCTAssertNil(AppRule.match(id, in: list)) }
        XCTAssertNil(AppRule.match("com.a", in: [""]), "空項目不可變成全部符合")
    }
    func testDefaultsIncludeKiCadAndFreeCAD() {
        XCTAssertEqual(Settings().allKeysApps, ["org.kicad", "org.freecad"])
        XCTAssertNotNil(AppRule.match("org.freecad.FreeCAD", in: Settings().allKeysApps))
    }
    func testIdentify() {
        XCTAssertEqual(AppRule.identify(bundleID: "com.a", path: "/Applications/B.app"), "com.a")
        XCTAssertEqual(AppRule.identify(bundleID: nil, path: "/Applications/Tool.app/Contents/MacOS/Tool"), "app:Tool.app")
        for id in [nil, ""] { // 自行編譯的 FreeCAD 識別碼是空的
            XCTAssertEqual(AppRule.identify(bundleID: id, path: "/Applications/FreeCAD_0.20.app/Contents/Resources/bin/freecad"), "org.freecad.FreeCAD")
        }
        XCTAssertNil(AppRule.identify(bundleID: nil, path: "/usr/bin/vim"))
    }
    func testAddIsIdempotentAndGroups() {
        XCTAssertEqual(AppRule.adding("org.kicad.pcbnew", to: []), ["org.kicad"])
        XCTAssertEqual(AppRule.adding("org.freecad.FreeCAD", to: ["org.freecad"]), ["org.freecad"], "重複加入不會多一項")
        XCTAssertEqual(AppRule.adding("com.a", to: AppRule.adding("com.a", to: ["com.b"])), ["com.b", "com.a"])
        XCTAssertEqual(AppRule.adding("", to: ["com.b"]), ["com.b"])
        XCTAssertEqual(AppRule.removing("org.kicad.pcbnew", from: ["org.kicad", "com.b"]), ["com.b"])
        XCTAssertEqual(AppRule.removing("com.a", from: ["com.a", "com.a.b"]), ["com.a.b"])
    }
    func testUpgradeAddsFreeCADOnceAndKeepsUserList() {
        let name = "livepen.test.\(UUID().uuidString)"
        let d = UserDefaults(suiteName: name)!
        defer { d.removePersistentDomain(forName: name) }
        // 1.0.0 存的格式:沒有 appDefaultsVersion;這位使用者移除過 KiCad、自己加了別的
        d.set(Data(#"{"allKeysApps":["com.user.cad"],"color":"green"}"#.utf8), forKey: "settings.v1")
        let store = SettingsStore(defaults: d)
        XCTAssertEqual(store.value.allKeysApps, ["com.user.cad", "org.freecad"], "只補 FreeCAD,不把移除過的 KiCad 加回來")
        XCTAssertEqual(store.value.color, .green)
        XCTAssertEqual(SettingsStore(defaults: d).value.allKeysApps, ["com.user.cad", "org.freecad"], "重開不重複")
        store.value.allKeysApps = AppRule.removing("org.freecad.FreeCAD", from: store.value.allKeysApps)
        XCTAssertEqual(SettingsStore(defaults: d).value.allKeysApps, ["com.user.cad"], "使用者移除後不再加回")
    }
    func testUpgradeDoesNotDuplicateExistingFreeCAD() throws {
        let s = try JSONDecoder().decode(Settings.self, from: Data(#"{"allKeysApps":["org.kicad","org.freecad.FreeCAD"]}"#.utf8))
        XCTAssertEqual(s.allKeysApps.filter { $0.hasPrefix("org.freecad") }.count, 1)
    }
    func testKeycapStyleAndSecureInput() {
        func gate(_ code: UInt16, _ mods: Mods, secure: Bool = false) -> KeyGate.Decision {
            KeyGate.decide(keyCode: code, mods: mods, scope: .all, keycap: true, secureInput: secure, ownHotkeys: [], translate: us)
        }
        XCTAssertEqual(gate(0, []), .show("A"))
        XCTAssertEqual(gate(0, .shift), .show("⇧A"))
        XCTAssertEqual(gate(49, []), .show("Space"))
        XCTAssertEqual(gate(0, [], secure: true), .purge, "指定 App 裡仍以安全輸入優先")
    }
    func testListIsSaved() throws {
        var s = Settings()
        s.allKeysApps = []
        XCTAssertEqual(try JSONDecoder().decode(Settings.self, from: JSONEncoder().encode(s)).allKeysApps, [])
        XCTAssertEqual(try JSONDecoder().decode(Settings.self, from: Data("{}".utf8)).allKeysApps, AppRule.defaults, "更早的設定升級後有完整預設")
    }
}
