import XCTest
@testable import LivePenKit

/// 視窗行為,但不真的顯示,也不送出任何系統事件
final class OverlayTests: XCTestCase {
    override func setUp() { OverlayPanel.suppressDisplay = true }

    private func event(_ t: NSEvent.EventType, _ x: CGFloat, _ y: CGFloat) -> NSEvent {
        NSEvent.mouseEvent(with: t, location: CGPoint(x: x, y: y), modifierFlags: [], timestamp: 0, windowNumber: 0, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)!
    }
    private func overlay() -> ScreenOverlay { ScreenOverlay(frame: CGRect(x: 0, y: 0, width: 400, height: 300)) { Settings() } }

    func testPassThroughUnlessDrawing() {
        let o = overlay()
        XCTAssertTrue(o.panel.ignoresMouseEvents)
        o.setDrawing(true, color: .red)
        XCTAssertFalse(o.panel.ignoresMouseEvents)
        XCTAssertTrue(o.panel.shown)
        o.setDrawing(false, color: .red)
        XCTAssertTrue(o.panel.ignoresMouseEvents)
        XCTAssertFalse(o.panel.shown, "沒內容就收起視窗")
        XCTAssertFalse(o.panel.canBecomeKey)
        XCTAssertFalse(o.panel.canBecomeMain)
    }
    func testDragDrawsAndStaysAfterLeavingMode() {
        let o = overlay()
        o.setDrawing(true, color: .red)
        o.panel.sendEvent(event(.leftMouseDown, 10, 10))
        o.panel.sendEvent(event(.leftMouseDragged, 200, 100))
        o.setDrawing(false, color: .red) // 拖到一半放開按住鍵
        XCTAssertTrue(o.panel.ignoresMouseEvents, "立刻恢復穿透")
        XCTAssertFalse(o.isIdle, "筆跡仍在淡出")
        XCTAssertTrue(o.panel.shown)
        o.clear()
        XCTAssertTrue(o.isIdle)
        XCTAssertFalse(o.panel.shown)
    }
    func testControlClickAlsoDraws() {
        let o = overlay()
        o.setDrawing(true, color: .red)
        o.panel.sendEvent(event(.rightMouseDown, 10, 10))
        o.panel.sendEvent(event(.rightMouseDragged, 200, 100))
        o.panel.sendEvent(event(.rightMouseUp, 200, 100))
        o.setDrawing(false, color: .red)
        XCTAssertFalse(o.isIdle)
    }
    func testClickWithoutDragLeavesNothing() {
        let o = overlay()
        o.setDrawing(true, color: .red)
        o.panel.sendEvent(event(.leftMouseDown, 10, 10))
        o.panel.sendEvent(event(.leftMouseUp, 10, 10))
        o.setDrawing(false, color: .red)
        XCTAssertTrue(o.isIdle)
    }
}

final class KeyHUDTests: XCTestCase {
    override func setUp() { OverlayPanel.suppressDisplay = true }

    func testSecureInputPurgesContentAlreadyOnScreen() {
        var secure = false
        let hud = KeyHUD(settings: { Settings() }, secureInput: { secure })
        hud.show("⌘C")
        XCTAssertEqual(hud.entries, ["⌘C"])
        XCTAssertTrue(hud.isVisible)
        secure = true // 之後不再有任何按鍵事件
        RunLoop.main.run(until: Date().addingTimeInterval(0.5))
        XCTAssertTrue(hud.entries.isEmpty)
        XCTAssertFalse(hud.isVisible)
        XCTAssertFalse(hud.isWatching, "沒內容時不得留下計時器")
    }
    func testClearStopsWatching() {
        let hud = KeyHUD(settings: { Settings() }, secureInput: { false })
        hud.show("Return"); hud.show("Return")
        XCTAssertEqual(hud.entries, ["Return", "Return"])
        XCTAssertTrue(hud.isWatching)
        hud.clear()
        XCTAssertFalse(hud.isWatching)
    }
    func testFrameStaysInsideScreen() {
        let area = CGRect(x: -1080, y: 200, width: 1080, height: 1895)
        for p in HUDPosition.allCases {
            let f = HUDLayout.frame(in: area, position: p, fontSize: 72)
            XCTAssertTrue(area.contains(f), p.title)
        }
        XCTAssertLessThan(HUDLayout.frame(in: area, position: .bottomLeft, fontSize: 32).midY, area.midY)
        XCTAssertGreaterThan(HUDLayout.frame(in: area, position: .topRight, fontSize: 32).midY, area.midY)
    }
}

final class RecorderTests: XCTestCase {
    private func key(_ code: UInt16, _ flags: NSEvent.ModifierFlags) -> NSEvent {
        NSEvent.keyEvent(with: .keyDown, location: .zero, modifierFlags: flags, timestamp: 0, windowNumber: 0, context: nil, characters: "x", charactersIgnoringModifiers: "x", isARepeat: false, keyCode: code)!
    }
    func testCaptureAndCancel() {
        let r = HotkeyRecorder { _, _ in "v" }
        var results: [KeyCombo?] = []
        r.onEnd = { results.append($0) }
        r.performClick(nil)
        XCTAssertTrue(r.performKeyEquivalent(with: key(9, [.control, .option])))
        r.performClick(nil)
        r.keyDown(with: key(53, []))
        XCTAssertEqual(results, [KeyCombo(keyCode: 9, mods: [.control, .option]), nil])
    }
}

final class AppControllerTests: XCTestCase {
    override func setUp() { OverlayPanel.suppressDisplay = true }

    func testHideAllBlocksEverythingUntilRestored() {
        let app = AppController(store: SettingsStore(defaults: nil))
        app.store.value.keysEnabled = false // 不啟動鍵盤監聽
        app.perform(.toggleDraw)
        XCTAssertTrue(app.state.isDrawing)
        app.perform(.hideAll)
        XCTAssertFalse(app.state.isDrawing)
        XCTAssertFalse(app.demoOverlays.anyVisible)
        let color = app.store.value.color
        app.perform(.toggleDraw); app.perform(.nextColor); app.perform(.toggleKeys)
        XCTAssertFalse(app.state.isDrawing)
        XCTAssertEqual(app.store.value.color, color)
        XCTAssertFalse(app.demoOverlays.anyVisible)
        app.perform(.hideAll)
        app.perform(.nextColor); app.perform(.nextTool)
        XCTAssertEqual(app.store.value.color, color.next)
        XCTAssertEqual(app.store.value.tool, .line)
        app.demoOverlays.clear()
    }
    func testHideAllPurgesKeys() {
        let app = AppController(store: SettingsStore(defaults: nil))
        app.store.value.keysEnabled = false
        app.demoHUD.show("⌘C")
        app.perform(.hideAll)
        XCTAssertTrue(app.demoHUD.entries.isEmpty)
    }
    func testMenuListsEverything() {
        let app = AppController(store: SettingsStore(defaults: nil))
        let menu = NSMenu()
        app.buildMenu(menu)
        let titles = menu.items.map(\.title)
        for t in ["持續畫圖模式", "工具：箭頭", "顏色：紅", "清除全部筆跡", "顯示鍵盤操作", "浮動工具列", "全部隱藏", "設定…", "結束 LivePen"] {
            XCTAssertTrue(titles.contains(t), t)
        }
    }
    func testFloatingBarTogglesAndFollowsHideAll() {
        let app = AppController(store: SettingsStore(defaults: nil))
        app.store.value.keysEnabled = false
        app.bar.refresh()
        XCTAssertTrue(app.bar.isVisible)
        app.perform(.hideAll)
        XCTAssertFalse(app.bar.isVisible)
        app.perform(.hideAll)
        XCTAssertTrue(app.bar.isVisible)
        app.perform(.toggleBar)
        XCTAssertFalse(app.bar.isVisible)
        XCTAssertFalse(app.store.value.barEnabled)
        app.perform(.toggleBar)
        XCTAssertTrue(app.bar.isVisible)
    }
    func testBarCollapsesToEdgeAndPinned() throws {
        let app = AppController(store: SettingsStore(defaults: nil))
        app.store.value.keysEnabled = false
        app.bar.refresh()
        let full = try XCTUnwrap(app.bar.frame)
        app.bar.collapseNow()
        let strip = try XCTUnwrap(app.bar.frame)
        XCTAssertEqual(strip.width, 8)
        XCTAssertTrue(full.contains(strip), "展開後要蓋住把手,滑鼠才不會一展開就跑到外面而閃爍")
        app.bar.pointerEntered()
        XCTAssertEqual(app.bar.frame, full)
        app.store.value.barMode = .pinned
        app.bar.collapseNow()
        let pinned = try XCTUnwrap(app.bar.frame)
        XCTAssertLessThan(pinned.height, full.height)
        app.store.value.barPinned = BarItem.allCases // 最多的情況也要被展開後蓋住
        app.bar.refresh()
        let most = try XCTUnwrap(app.bar.frame)
        app.bar.pointerEntered()
        XCTAssertTrue(try XCTUnwrap(app.bar.frame).contains(most), "\(app.bar.frame!) \(most)")
        app.store.value.barPinned = []
        app.bar.collapseNow()
        XCTAssertGreaterThan(try XCTUnwrap(app.bar.frame).width, 30)
    }
}

final class AppListTests: XCTestCase {
    func testAddAndRemoveFromSettings() {
        OverlayPanel.suppressDisplay = true
        let app = AppController(store: SettingsStore(defaults: nil))
        let list = AppListView(app: app)
        list.add("com.example.cad")
        list.add("com.example.cad")
        XCTAssertEqual(list.rows, ["org.kicad", "org.freecad", "com.example.cad"])
        list.removeSelected() // 剛加入的會被選取
        XCTAssertEqual(app.store.value.allKeysApps, ["org.kicad", "org.freecad"])
        list.removeSelected()
        XCTAssertEqual(list.rows.count, 2, "沒選取時不會誤刪")
        list.select(row: 1)
        list.removeSelected()
        XCTAssertEqual(list.rows, ["org.kicad"])
    }
}

final class KeyRowTests: XCTestCase {
    private func row(_ width: CGFloat) -> KeyRowLayer {
        let r = KeyRowLayer()
        r.bounds = CGRect(x: 0, y: 0, width: width, height: 140)
        return r
    }
    /// 直式 1080 螢幕與很窄的螢幕、最大字、每個位置:都在範圍內、由左到右、最新的一定在
    func testNeverOverflowsAndKeepsNewest() {
        for width in [CGFloat(1016), 400] {
            for position in HUDPosition.allCases {
                let r = row(width)
                var h = KeyHistory()
                for i in 0..<60 {
                    let label = i % 7 == 0 ? "⌃⌥⌘⇧Page Down" : "K\(i)"
                    let restart = h.push(label, at: 0, dwell: 2)
                    h.dropOldest(r.append(label, restart: restart, fontSize: 72, scale: 1, position: position))
                    let f = r.pillFrames
                    XCTAssertEqual(f.count, h.entries.count)
                    XCTAssertEqual(h.entries.last, label)
                    XCTAssertGreaterThanOrEqual(f.first!.minX, 0)
                    XCTAssertLessThanOrEqual(f.last!.maxX, width)
                    for (a, b) in zip(f, f.dropFirst()) { XCTAssertLessThan(a.maxX, b.minX, "不可重疊或對調") }
                }
            }
        }
    }
    func testShownKeysDoNotMoveWhileThereIsRoom() {
        let r = row(1856)
        _ = r.append("→", restart: true, fontSize: 32, scale: 1, position: .bottomLeft)
        let first = r.pillFrames[0]
        for _ in 0..<5 { XCTAssertEqual(r.append("→", restart: false, fontSize: 32, scale: 1, position: .bottomLeft), 0) }
        XCTAssertEqual(r.pillFrames.count, 6, "連按六次就是六格")
        XCTAssertEqual(r.pillFrames[0], first)
    }
    func testOnlyOldestIsDropped() {
        let r = row(300)
        var h = KeyHistory(), all: [String] = []
        for i in 0..<20 {
            all.append("\(i)")
            h.dropOldest(r.append("\(i)", restart: h.push("\(i)", at: 0, dwell: 2), fontSize: 32, scale: 1, position: .bottomRight))
            XCTAssertEqual(h.entries, Array(all.suffix(h.entries.count)))
        }
        XCTAssertLessThan(h.entries.count, 20)
    }
    func testWholeRowFadesTogether() {
        OverlayPanel.suppressDisplay = true
        let hud = KeyHUD(settings: { Settings() }, secureInput: { false })
        for k in ["G", "G", "R"] { hud.show(k) }
        XCTAssertEqual(hud.fadingLayers, 1, "只有整列一個淡出動畫,個別按鍵沒有")
        hud.extend() // 按住不放
        XCTAssertEqual(hud.entries, ["G", "G", "R"])
        hud.clear()
    }
}
