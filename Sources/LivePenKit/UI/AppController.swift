import AppKit
import Carbon
import ServiceManagement
import UniformTypeIdentifiers

public final class AppController: NSObject, NSApplicationDelegate, NSMenuDelegate {
    let store: SettingsStore
    private(set) var state = DrawState()
    private(set) var failedHotkeys: Set<HotkeyAction> = []
    let layout = KeyboardLayout()
    private let demo: Demo?

    private lazy var overlays = OverlayController(settings: { [unowned self] in store.value })
    private lazy var hud = KeyHUD(settings: { [unowned self] in store.value })
    private(set) lazy var bar = FloatingBar(app: self)
    private lazy var hotkeys = HotkeyCenter { [unowned self] in handle($0) }
    private lazy var tap = KeyTap { [unowned self] in keyDown($0, $1, $2) }
    private var ownHotkeys: Set<KeyCombo> = []
    private var statusItem: NSStatusItem?
    private var settingsWindow: SettingsWindowController?

    public init(store: SettingsStore, demo: Demo? = nil) {
        self.store = store
        self.demo = demo
    }

    // MARK: 啟動

    public func applicationDidFinishLaunching(_ note: Notification) {
        if demo == nil { startWhenAlone(retries: 30) } else { start() }
    }

    /// App 已在執行時再次打開:直接給設定視窗,選單列圖示被擠掉時也找得到入口
    public func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        if demo == nil { openSettings() }
        return false
    }

    /// 同時開兩份會重複顯示按鍵,後開的要結束。但「重新開啟」時舊的那份要等新的啟動完成才會離開,
    /// 所以檢查必須在啟動完成後進行,並給它幾秒時間。
    private func startWhenAlone(retries: Int) {
        let others = Bundle.main.bundleIdentifier.map {
            NSRunningApplication.runningApplications(withBundleIdentifier: $0).filter { $0 != .current && !$0.isTerminated }
        } ?? []
        if others.isEmpty { return start() }
        if retries == 0 { return NSApp.terminate(nil) }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.1) { [self] in startWhenAlone(retries: retries - 1) }
    }

    private func start() {
        let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        let menu = NSMenu()
        menu.delegate = self
        menu.autoenablesItems = false
        item.menu = menu
        statusItem = item
        registerHotkeys()
        refreshIcon()
        overlays.onMouse = { [unowned self] in allowMouse($0) }
        observeSystem()

        if let demo {
            demo.run(self)
            return
        }
        syncKeyTap()
        if store.value.keysEnabled, !KeyTap.isAuthorized, !store.value.welcomed {
            store.value.welcomed = true
            explainPermission(firstLaunch: true)
        }
    }

    private func observeSystem() {
        NotificationCenter.default.addObserver(forName: NSApplication.didChangeScreenParametersNotification, object: nil, queue: .main) { [unowned self] _ in
            hud.clear()
            overlays.screensChanged()
            bar.screensChanged()
        }
        let ws = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.sessionDidResignActiveNotification] {
            ws.addObserver(forName: name, object: nil, queue: .main) { [unowned self] _ in stopEverything() }
        }
        // 螢幕鎖定時一定要離開畫圖模式,否則解鎖後會以為滑鼠壞掉
        DistributedNotificationCenter.default().addObserver(forName: Notification.Name("com.apple.screenIsLocked"), object: nil, queue: .main) { [unowned self] _ in
            stopEverything()
        }
        // 使用者從系統設定授權回來時補啟動監聽;切換 App 時清掉可能外洩的內容
        ws.addObserver(forName: NSWorkspace.didActivateApplicationNotification, object: nil, queue: .main) { [unowned self] _ in
            if IsSecureEventInputEnabled() { hud.clear() }
            if store.value.keysEnabled, !tap.isRunning { syncKeyTap() }
        }
    }

    private func stopEverything() {
        guard demo == nil else { return }
        change { $0.exit() }
        overlays.clear()
        hud.clear()
    }

    // MARK: 快捷鍵

    func registerHotkeys() {
        failedHotkeys = hotkeys.register(store.value.hotkeys)
        ownHotkeys = Set(store.value.hotkeys.values)
        hotkeys.setEscape(state.isDrawing)
    }
    func suspendHotkeys() { hotkeys.unregisterAll() }

    private func handle(_ e: HotkeyCenter.Event) {
        switch e {
        case .escape: change { $0.exit() }
        case .pressed(let a): perform(a)
        case .released(.holdToDraw): change { $0.holdEnded() }
        case .released: break
        }
    }

    func perform(_ action: HotkeyAction) {
        if state.hidden, action != .hideAll { return } // 全部隱藏時不讓任何東西跑出來
        switch action {
        case .holdToDraw: change { $0.holdBegan() }
        case .toggleDraw: change { $0.toggle() }
        case .nextTool: setTool(store.value.tool.next)
        case .nextColor: setColor(store.value.color.next)
        case .clear: overlays.clear()
        case .toggleKeys: setKeysEnabled(!store.value.keysEnabled)
        case .toggleBar: setBarEnabled(!store.value.barEnabled)
        case .hideAll:
            change { $0.toggleHidden() }
            overlays.clear()
            hud.clear()
            syncKeyTap()
        }
    }

    // MARK: 狀態

    func change(_ body: (inout DrawState) -> Void) {
        let old = state
        body(&state)
        guard state != old else { return }
        if state.isDrawing != old.isDrawing || state.toggled != old.toggled { refreshDrawing() }
        refreshIcon()
    }

    private func refreshDrawing() {
        overlays.setDrawing(hint: state.isDrawing ? drawingHint : nil)
        hotkeys.setEscape(state.isDrawing)
    }

    private var drawingHint: String {
        let s = store.value
        return "畫圖中 · \(s.tool.title) · \(s.color.title)色 · " + (state.toggled ? "按 Esc 離開" : "放開按鍵結束")
    }

    /// 雙重保險:若系統漏送「放開」事件,滑鼠一動就會發現修飾鍵已放開並立刻離開。
    private func allowMouse(_ e: NSEvent) -> Bool {
        guard state.holding, !state.toggled, let combo = store.value.hotkeys[.holdToDraw], !combo.mods.isEmpty,
              e.type != .leftMouseUp, e.type != .rightMouseUp else { return true }
        let now = KeyCombo(keyCode: 0, mods: Mods(e.modifierFlags)).mods
        if now.isSuperset(of: combo.mods) { return true }
        change { $0.holdEnded() }
        return false
    }

    func setTool(_ t: PenTool) {
        store.value.tool = t
        penChanged("工具：\(t.title)")
    }
    func setColor(_ c: PenColor) {
        store.value.color = c
        penChanged("顏色：\(c.title)")
    }
    private func penChanged(_ text: String) {
        if state.isDrawing { refreshDrawing() } else if !state.hidden { overlays.flash(text) }
        refreshIcon()
    }

    func setBarEnabled(_ on: Bool) {
        store.value.barEnabled = on
        bar.refresh()
    }

    func setKeysEnabled(_ on: Bool) {
        store.value.keysEnabled = on
        bar.refresh()
        if !on { hud.close() }
        syncKeyTap()
        if on, !KeyTap.isAuthorized {
            explainPermission(firstLaunch: false)
        } else if !state.hidden {
            overlays.flash(on ? "鍵盤顯示：開" : "鍵盤顯示：關")
        }
    }

    func addAllKeysApp(_ id: String) { setAllKeysApps(AppRule.adding(id, to: store.value.allKeysApps)) }
    func removeAllKeysApp(_ id: String) { setAllKeysApps(AppRule.removing(id, from: store.value.allKeysApps)) }
    private func setAllKeysApps(_ list: [String]) {
        store.value.allKeysApps = list
        hud.clear()
        settingsWindow?.appListChanged()
    }

    static func ruleID(of r: NSRunningApplication?) -> String? {
        r.flatMap { AppRule.identify(bundleID: $0.bundleIdentifier, path: ($0.bundleURL ?? $0.executableURL)?.path) }
    }

    /// 清單項目的名稱與圖示
    static func appInfo(_ entry: String) -> (name: String, icon: NSImage, installed: Bool) {
        let ids = [AppRule.kicad: "org.kicad.kicad", AppRule.freecad: "org.freecad.FreeCAD"]
        let url: URL?
        if entry.hasPrefix("app:") {
            let candidate = URL(fileURLWithPath: "/Applications/" + entry.dropFirst(4))
            url = FileManager.default.fileExists(atPath: candidate.path) ? candidate : nil
        } else {
            url = NSWorkspace.shared.urlForApplication(withBundleIdentifier: ids[entry] ?? entry)
        }
        let file = url?.deletingPathExtension().lastPathComponent ?? (entry.hasPrefix("app:") ? String(entry.dropFirst(4).dropLast(4)) : entry)
        let name = AppRule.groupName(entry) ?? url.map { FileManager.default.displayName(atPath: $0.path).replacingOccurrences(of: ".app", with: "") } ?? file
        return (name, url.map { NSWorkspace.shared.icon(forFile: $0.path) } ?? NSWorkspace.shared.icon(for: .application), url != nil)
    }

    /// 鍵盤設定(位置、大小、範圍)改變後,舊內容直接清掉
    func keySettingsChanged() { hud.clear() }

    func syncKeyTap() {
        guard demo == nil else { return } // 示範模式絕不監聽真實鍵盤
        if store.value.keysEnabled, !state.hidden { tap.start() } else { tap.stop() }
    }

    func keyDown(_ keyCode: UInt16, _ mods: Mods, _ isRepeat: Bool) {
        // Esc 正用來離開畫圖模式時不顯示
        if state.isDrawing, keyCode == 53 { return }
        let listed = AppRule.match(Self.ruleID(of: NSWorkspace.shared.frontmostApplication), in: store.value.allKeysApps) != nil
        switch KeyGate.decide(keyCode: keyCode, mods: mods, scope: listed ? .all : store.value.keyScope, keycap: listed, secureInput: demo == nil && IsSecureEventInputEnabled(),
                              ownHotkeys: ownHotkeys, translate: layout.translate) {
        case .purge: hud.clear()
        case .ignore: break
        case .show(let text): isRepeat ? hud.extend() : hud.show(text)
        }
    }

    // MARK: 權限

    func explainPermission(firstLaunch: Bool) {
        let a = NSAlert()
        a.messageText = firstLaunch ? "歡迎使用 LivePen 直播畫筆" : "鍵盤顯示需要「輸入監控」權限"
        a.informativeText = (firstLaunch ? "畫筆現在就能用：按住 \(store.value.hotkeys[.holdToDraw]?.title(layout.translate) ?? "") 再拖曳滑鼠。\n\n" : "")
            + "要把你按的快捷鍵顯示給觀眾看，macOS 規定必須由你允許「輸入監控」。\n\n"
            + "LivePen 只用它在畫面上顯示按鍵，不會儲存，也不會上網；輸入密碼時會自動停止顯示。不允許的話，畫筆功能仍可正常使用。\n\n"
            + "請在接下來的系統設定頁打開 LivePen 的開關。打開後如果系統要求「結束並重新打開」，請照做；沒有顯示按鍵時，也請重新開啟 LivePen 一次。"
        a.addButton(withTitle: "前往系統設定")
        a.addButton(withTitle: "先不用")
        NSApp.activate()
        guard a.runModal() == .alertFirstButtonReturn else { return }
        openPermissionSettings()
    }

    func openPermissionSettings() {
        CGRequestListenEventAccess() // 讓 LivePen 出現在系統的清單中
        NSWorkspace.shared.open(URL(string: "x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension?Privacy_ListenEvent")!)
    }

    func relaunch(arguments: [String] = []) {
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        config.arguments = arguments
        NSWorkspace.shared.openApplication(at: Bundle.main.bundleURL, configuration: config) { _, error in
            DispatchQueue.main.async { if error == nil { NSApp.terminate(nil) } else { NSSound.beep() } }
        }
    }

    var loginItemEnabled: Bool { SMAppService.mainApp.status == .enabled }
    func setLoginItem(_ on: Bool) -> String? {
        do {
            if on { try SMAppService.mainApp.register() } else { try SMAppService.mainApp.unregister() }
            return SMAppService.mainApp.status == .requiresApproval ? "請到「系統設定 › 一般 › 登入項目」允許 LivePen。" : nil
        } catch {
            return "設定失敗：\(error.localizedDescription)"
        }
    }

    /// 目前有問題的快捷鍵說明
    func hotkeyProblem(_ action: HotkeyAction) -> HotkeyConflict? {
        if failedHotkeys.contains(action) { return .refused }
        guard let combo = store.value.hotkeys[action] else { return nil }
        return HotkeyConflict.check(combo, for: action, in: store.value.hotkeys, system: HotkeyCenter.systemHotkeys())
    }

    // MARK: 選單

    private func refreshIcon() {
        bar.refresh()
        guard let button = statusItem?.button else { return }
        let name = state.hidden ? "eye.slash" : state.isDrawing ? "pencil.tip.crop.circle.fill" : "pencil.tip.crop.circle"
        let image = NSImage(systemSymbolName: name, accessibilityDescription: "LivePen")
        if state.isDrawing {
            button.image = image?.withSymbolConfiguration(.init(paletteColors: [.white, NSColor(cgColor: store.value.color.rgb.cgColor) ?? .red]))
            button.image?.isTemplate = false
        } else {
            image?.isTemplate = true
            button.image = image
        }
        button.toolTip = state.hidden ? "LivePen（已全部隱藏）" : state.isDrawing ? "LivePen（畫圖中）" : "LivePen"
    }

    public func menuNeedsUpdate(_ menu: NSMenu) {
        syncKeyTap()
        buildMenu(menu)
    }

    func buildMenu(_ menu: NSMenu) {
        menu.removeAllItems()
        let s = store.value
        func add(_ title: String, _ action: HotkeyAction? = nil, on: Bool? = nil, enabled: Bool = true, to m: NSMenu? = nil, _ run: @escaping () -> Void) {
            let item = ActionMenuItem(title, run)
            item.state = on == true ? .on : .off
            item.isEnabled = enabled
            if let action, let combo = s.hotkeys[action] { item.badge = NSMenuItemBadge(string: combo.title(layout.translate)) }
            (m ?? menu).addItem(item)
        }
        func note(_ text: String) {
            let item = NSMenuItem(title: text, action: nil, keyEquivalent: "")
            item.isEnabled = false
            menu.addItem(item)
        }
        func submenu(_ title: String, _ action: HotkeyAction) -> NSMenu {
            let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
            let m = NSMenu()
            m.autoenablesItems = false
            item.submenu = m
            menu.addItem(item)
            return m
        }
        let active = !state.hidden
        add("持續畫圖模式", .toggleDraw, on: state.toggled, enabled: active) { [unowned self] in perform(.toggleDraw) }
        note("按住 \(s.hotkeys[.holdToDraw]?.title(layout.translate) ?? "") 也能暫時畫圖")
        let tools = submenu("工具：\(s.tool.title)", .nextTool)
        for t in PenTool.allCases {
            add(t.title, on: t == s.tool, to: tools) { [unowned self] in setTool(t) }
            tools.items.last?.image = NSImage(systemSymbolName: t.symbolName, accessibilityDescription: nil)
        }
        tools.addItem(.separator())
        add("切換到下一個", .nextTool, to: tools) { [unowned self] in perform(.nextTool) }
        let colors = submenu("顏色：\(s.color.title)", .nextColor)
        for c in PenColor.allCases {
            add(c.title, on: c == s.color, to: colors) { [unowned self] in setColor(c) }
            colors.items.last?.image = Self.swatch(c)
        }
        colors.addItem(.separator())
        add("切換到下一個", .nextColor, to: colors) { [unowned self] in perform(.nextColor) }
        add("清除全部筆跡", .clear, enabled: active) { [unowned self] in perform(.clear) }
        menu.addItem(.separator())
        add("顯示鍵盤操作", .toggleKeys, on: s.keysEnabled, enabled: active) { [unowned self] in perform(.toggleKeys) }
        if s.keyScope == .shortcuts, let front = NSWorkspace.shared.frontmostApplication, front != .current, let id = Self.ruleID(of: front) {
            let name = AppRule.groupName(AppRule.entry(for: id)) ?? front.localizedName ?? id
            let listed = AppRule.match(id, in: s.allKeysApps) != nil
            add("在「\(name)」顯示每個按鍵", on: listed, enabled: active && s.keysEnabled) { [unowned self] in
                listed ? removeAllKeysApp(id) : addAllKeysApp(id)
            }
        }
        add("浮動工具列", .toggleBar, on: s.barEnabled, enabled: active) { [unowned self] in perform(.toggleBar) }
        if s.keysEnabled {
            if !KeyTap.isAuthorized {
                add("⚠️ 鍵盤顯示尚未授權，按此設定…") { [unowned self] in explainPermission(firstLaunch: false) }
            } else if !tap.isRunning, active {
                add("⚠️ 授權後需重新開啟 LivePen，按此重開") { [unowned self] in relaunch() }
            } else if IsSecureEventInputEnabled() {
                note("🔒 系統正在輸入密碼，暫停顯示按鍵")
            }
        }
        menu.addItem(.separator())
        add(state.hidden ? "恢復顯示" : "全部隱藏", .hideAll, on: state.hidden) { [unowned self] in perform(.hideAll) }
        menu.addItem(.separator())
        let bad = HotkeyAction.allCases.filter { hotkeyProblem($0) != nil }
        if !bad.isEmpty {
            add("⚠️ 快捷鍵衝突：\(bad.map(\.title).joined(separator: "、"))") { [unowned self] in openSettings(tab: 2) }
        }
        add("設定…") { [unowned self] in openSettings() }
        add("結束 LivePen") { NSApp.terminate(nil) }
    }

    static func swatch(_ c: PenColor, size: CGFloat = 14, ring: Bool = false) -> NSImage {
        NSImage(size: NSSize(width: size, height: size), flipped: false) { r in
            if ring {
                let outer = NSBezierPath(ovalIn: r.insetBy(dx: 1, dy: 1))
                outer.lineWidth = 2
                NSColor.labelColor.setStroke()
                outer.stroke()
            }
            let inset: CGFloat = ring ? 4 : size > 16 ? 2.5 : 1
            let p = NSBezierPath(ovalIn: r.insetBy(dx: inset, dy: inset))
            NSColor(cgColor: c.rgb.cgColor)?.setFill()
            p.fill()
            NSColor(cgColor: PenColor.outline.cgColor)?.withAlphaComponent(0.5).setStroke()
            p.stroke()
            return true
        }
    }

    func openSettings(tab: Int = 0) {
        let w = settingsWindow ?? SettingsWindowController(app: self) { [weak self] in self?.settingsWindow = nil }
        settingsWindow = w
        w.select(tab)
        NSApp.activate()
        w.window?.makeKeyAndOrderFront(nil)
    }

    // MARK: 示範與自我檢查用(只注入自己的程式)

    var demoOverlays: OverlayController { overlays }
    var demoHUD: KeyHUD { hud }
    var demoStatusDescription: String {
        guard let w = statusItem?.button?.window else { return "沒有視窗" }
        return "位置 \(w.frame) 螢幕 \(w.screen?.localizedName ?? "無") 看得到 \(w.occlusionState.contains(.visible)) isVisible \(statusItem!.isVisible)"
    }
    var demoStatusFrame: CGRect? { statusItem?.button?.window?.frame }
    /// 說明文件用:取得浮動工具列畫面(不顯示)
    public func barPreview(_ mode: BarMode, expanded: Bool) -> NSView? {
        OverlayPanel.suppressDisplay = true
        store.value.barMode = mode
        store.value.barEdge = .top
        bar.refresh()
        expanded ? bar.pointerEntered() : bar.collapseNow()
        return bar.contentView
    }
}

final class ActionMenuItem: NSMenuItem {
    private let run: () -> Void
    init(_ title: String, _ run: @escaping () -> Void) {
        self.run = run
        super.init(title: title, action: #selector(fire), keyEquivalent: "")
        target = self
    }
    required init(coder: NSCoder) { fatalError("不使用 nib") }
    @objc private func fire() { run() }
}
