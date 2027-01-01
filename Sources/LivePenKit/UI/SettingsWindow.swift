import AppKit
import Carbon

/// 用 closure 接收控制項動作
final class Handler: NSObject {
    private let run: (NSControl) -> Void
    init(_ run: @escaping (NSControl) -> Void) { self.run = run }
    @objc func fire(_ sender: NSControl) { run(sender) }
}

public final class SettingsWindowController: NSWindowController, NSWindowDelegate {
    private unowned let app: AppController
    private let onClose: () -> Void
    private var handlers: [Handler] = []
    private let tabs = NSTabViewController()
    private var previews: [PreviewView] = []
    private var recorders: [HotkeyAction: HotkeyRecorder] = [:]
    private let hotkeyNote = NSTextField(wrappingLabelWithString: "")

    public init(app: AppController, onClose: @escaping () -> Void) {
        self.app = app
        self.onClose = onClose
        tabs.tabStyle = .toolbar
        let w = NSWindow(contentViewController: tabs)
        w.styleMask = [.titled, .closable]
        w.toolbarStyle = .preference
        w.isReleasedWhenClosed = false
        super.init(window: w)
        w.delegate = self
        let pages: [(String, String, NSView)] = [
            ("畫筆", "pencil.tip", penTab()), ("鍵盤顯示", "keyboard", keyTab()), ("快捷鍵", "command", hotkeyTab()),
            ("浮動工具列", "rectangle.and.hand.point.up.left", barTab()), ("一般", "gearshape", generalTab()),
        ]
        for (title, symbol, view) in pages {
            let page = NSViewController()
            let box = NSView()
            view.translatesAutoresizingMaskIntoConstraints = false
            box.addSubview(view)
            NSLayoutConstraint.activate([
                box.widthAnchor.constraint(equalToConstant: 548),
                view.topAnchor.constraint(equalTo: box.topAnchor, constant: 24),
                view.leadingAnchor.constraint(equalTo: box.leadingAnchor, constant: 24),
                view.trailingAnchor.constraint(lessThanOrEqualTo: box.trailingAnchor, constant: -24),
                view.bottomAnchor.constraint(equalTo: box.bottomAnchor, constant: -24),
            ])
            page.view = box
            page.title = title
            page.preferredContentSize = box.fittingSize // 每頁依內容調整高度,不留大片空白
            let item = NSTabViewItem(viewController: page)
            item.label = title
            item.image = NSImage(systemSymbolName: symbol, accessibilityDescription: title)
            tabs.addTabViewItem(item)
        }
        w.center()
    }
    required init?(coder: NSCoder) { fatalError("不使用 nib") }

    public func select(_ i: Int) { tabs.selectedTabViewItemIndex = i }
    /// 說明文件用:目前分頁的內容
    public var pageView: NSView { tabs.tabViewItems[tabs.selectedTabViewItemIndex].viewController!.view }
    public static var tabCount: Int { 5 }

    public func windowWillClose(_ notification: Notification) {
        recorders.values.forEach { $0.cancel() }
        onClose()
    }

    // MARK: 元件

    private func bind<C: NSControl>(_ c: C, _ run: @escaping (C) -> Void) -> C {
        let h = Handler { [weak self] in
            run($0 as! C)
            self?.previews.forEach { $0.needsDisplay = true }
        }
        handlers.append(h)
        c.target = h
        c.action = #selector(Handler.fire(_:))
        return c
    }

    private func slider(_ path: WritableKeyPath<Settings, Double>, _ range: ClosedRange<Double>, step: Double, unit: String, changed: @escaping () -> Void = {}) -> NSView {
        let label = NSTextField(labelWithString: "")
        label.font = .monospacedDigitSystemFont(ofSize: 13, weight: .regular)
        func text(_ v: Double) -> String { (step < 1 ? String(format: "%.1f", v) : String(Int(v))) + unit }
        label.stringValue = text(app.store.value[keyPath: path])
        let s = bind(NSSlider(value: app.store.value[keyPath: path], minValue: range.lowerBound, maxValue: range.upperBound, target: nil, action: nil)) { [unowned self] (s: NSSlider) in
            let v = min(max((s.doubleValue / step).rounded() * step, range.lowerBound), range.upperBound)
            label.stringValue = text(v)
            guard app.store.value[keyPath: path] != v else { return }
            app.store.value[keyPath: path] = v
            changed()
        }
        s.widthAnchor.constraint(equalToConstant: 240).isActive = true
        label.widthAnchor.constraint(equalToConstant: 64).isActive = true
        return NSStackView(views: [s, label])
    }

    private func popup(_ titles: [String], selected: Int, _ run: @escaping (Int) -> Void) -> NSPopUpButton {
        let p = NSPopUpButton()
        p.addItems(withTitles: titles)
        p.selectItem(at: selected)
        return bind(p) { run($0.indexOfSelectedItem) }
    }

    private func note(_ text: String) -> NSTextField {
        let t = NSTextField(wrappingLabelWithString: text)
        t.font = .systemFont(ofSize: 12)
        t.textColor = .secondaryLabelColor
        t.preferredMaxLayoutWidth = 470
        t.widthAnchor.constraint(lessThanOrEqualToConstant: 480).isActive = true
        return t
    }

    private func grid(_ rows: [(String, NSView)], header: PreviewView? = nil, notes: [NSView] = []) -> NSView {
        if let header { previews.append(header) }
        let g = NSGridView(views: rows.map { [NSTextField(labelWithString: $0.0), $0.1] })
        g.column(at: 0).xPlacement = .trailing
        g.rowSpacing = 14
        g.columnSpacing = 12
        for i in 0..<g.numberOfRows { g.row(at: i).yPlacement = .center }
        let stack = NSStackView(views: [header, g].compactMap { $0 } + notes)
        stack.orientation = .vertical
        stack.alignment = .leading
        stack.spacing = 14
        return stack
    }

    // MARK: 分頁

    private func penTab() -> NSView {
        let s = app.store.value
        let color = popup(PenColor.allCases.map(\.title), selected: PenColor.allCases.firstIndex(of: s.color)!) { [unowned self] in app.setColor(PenColor.allCases[$0]) }
        for (i, c) in PenColor.allCases.enumerated() { color.item(at: i)?.image = AppController.swatch(c) }
        return grid([
            ("工具", popup(PenTool.allCases.map(\.title), selected: PenTool.allCases.firstIndex(of: s.tool)!) { [unowned self] in app.setTool(PenTool.allCases[$0]) }),
            ("顏色", color),
            ("粗細", slider(\.lineWidth, Settings.lineWidthRange, step: 1, unit: " 點")),
            ("停留時間", slider(\.holdSeconds, Settings.holdRange, step: 0.1, unit: " 秒")),
            ("淡出時間", slider(\.fadeSeconds, Settings.fadeRange, step: 0.1, unit: " 秒")),
        ], header: .pen { [unowned self] in app.store.value }, notes: [note("放開滑鼠後，先停留再慢慢淡出。畫圖模式中螢幕會有彩色外框和提示，按 Esc 離開。")])
    }

    private func keyTab() -> NSView {
        let s = app.store.value
        var screens = [("main", "主要螢幕（有選單列）"), ("mouse", "滑鼠所在的螢幕")]
        screens += NSScreen.screens.compactMap { sc in sc.uuid.map { ($0, sc.localizedName) } }
        if !screens.contains(where: { $0.0 == s.keyScreen }) { screens.append((s.keyScreen, "未連接的螢幕（暫用主要螢幕）")) }
        let changed: () -> Void = { [unowned self] in app.keySettingsChanged() }
        let enable = bind(NSButton(checkboxWithTitle: "在螢幕上顯示我按的鍵", target: nil, action: nil)) { [unowned self] (b: NSButton) in app.setKeysEnabled(b.state == .on) }
        enable.state = s.keysEnabled ? .on : .off
        return grid([
            ("鍵盤顯示", enable),
            ("顯示範圍", popup(KeyScope.allCases.map(\.title), selected: KeyScope.allCases.firstIndex(of: s.keyScope)!) { [unowned self] in
                app.store.value.keyScope = KeyScope.allCases[$0]; changed()
            }),
            ("全部按鍵的 App", appList()),
            ("位置", popup(HUDPosition.allCases.map(\.title), selected: HUDPosition.allCases.firstIndex(of: s.keyPosition)!) { [unowned self] in
                app.store.value.keyPosition = HUDPosition.allCases[$0]; changed()
            }),
            ("螢幕", popup(screens.map(\.1), selected: screens.firstIndex { $0.0 == s.keyScreen }!) { [unowned self] in
                app.store.value.keyScreen = screens[$0].0; changed()
            }),
            ("文字大小", slider(\.keyFontSize, Settings.fontRange, step: 2, unit: " 點", changed: changed)),
            ("停留時間", slider(\.keyDwell, Settings.dwellRange, step: 0.1, unit: " 秒")),
        ], header: .keys { [unowned self] in app.store.value }, notes: [note("KiCad 這類用單一字母當指令的軟體，加進「全部按鍵的 App」後，只有它在最前面時才會顯示字母。在那些 App 裡打的文字也會顯示。"), note("⚠️「顯示全部按鍵」會把你打的私訊和搜尋內容也給觀眾看到。密碼欄會自動停止顯示，但終端機、部分網頁或 App 的密碼輸入不一定會通知系統，直播時建議維持預設。")])
    }

    /// 下拉選單:打勾的是已加入的 App,點一下移除;下方是執行中的 App,點一下加入
    private func appList() -> NSView {
        let p = NSPopUpButton(frame: .zero, pullsDown: true)
        func rebuild() {
            let list = app.store.value.allKeysApps
            let names = list.map { AppController.appName($0) ?? $0 }
            p.removeAllItems()
            p.addItem(withTitle: names.isEmpty ? "沒有（點此加入）" : names.joined(separator: "、"))
            func add(_ title: String, _ id: String, on: Bool) {
                let item = ActionMenuItem(title) { [weak self] in
                    self?.app.toggleAllKeys(id)
                    DispatchQueue.main.async { rebuild() }
                }
                item.state = on ? .on : .off
                p.menu?.addItem(item)
            }
            for (id, name) in zip(list, names) { add(name, id, on: true) }
            let running = NSWorkspace.shared.runningApplications.filter { $0.activationPolicy == .regular }
            let others = Set(running.compactMap(\.bundleIdentifier)).union([AppRule.kicad]).map(AppRule.entry)
                .filter { AppRule.match($0, in: list) == nil }
            p.menu?.addItem(.separator())
            for (name, id) in Set(others).map({ (AppController.appName($0) ?? $0, $0) }).sorted(by: { $0.0 < $1.0 }) { add(name, id, on: false) }
        }
        rebuild()
        p.widthAnchor.constraint(lessThanOrEqualToConstant: 320).isActive = true
        return p
    }

    private func hotkeyTab() -> NSView {
        let rows: [(String, NSView)] = HotkeyAction.allCases.map { action in
            let r = HotkeyRecorder(translate: app.layout.translate)
            r.combo = app.store.value.hotkeys[action]
            r.onBegin = { [unowned self] in
                recorders.values.filter { $0 !== r }.forEach { $0.cancel() }
                app.suspendHotkeys()
                hotkeyNote.stringValue = "請按下新的快捷鍵，按 Esc 取消。"
                hotkeyNote.textColor = .secondaryLabelColor
            }
            r.onEnd = { [unowned self] combo in finishRecording(action, combo) }
            recorders[action] = r
            return (action.title, r)
        }
        let reset = bind(NSButton(title: "恢復預設快捷鍵", target: nil, action: nil)) { [unowned self] (_: NSButton) in
            recorders.values.forEach { $0.cancel() }
            app.store.value.hotkeys = HotkeyAction.defaults
            app.registerHotkeys()
            reloadHotkeys()
        }
        hotkeyNote.preferredMaxLayoutWidth = 470
        hotkeyNote.widthAnchor.constraint(equalToConstant: 480).isActive = true
        let v = grid(rows, notes: [hotkeyNote, reset])
        reloadHotkeys()
        return v
    }

    private func finishRecording(_ action: HotkeyAction, _ combo: KeyCombo?) {
        defer { recorders[action]?.combo = app.store.value.hotkeys[action] }
        guard let combo else {
            app.registerHotkeys()
            reloadHotkeys()
            return
        }
        let old = app.store.value.hotkeys[action]
        var problem = HotkeyConflict.check(combo, for: action, in: app.store.value.hotkeys, system: HotkeyCenter.systemHotkeys())
        if problem == nil {
            app.store.value.hotkeys[action] = combo
            app.registerHotkeys()
            if app.failedHotkeys.contains(action) {
                problem = .refused
                app.store.value.hotkeys[action] = old
            }
        }
        if let problem {
            app.registerHotkeys()
            hotkeyNote.stringValue = "⚠️ \(combo.title(app.layout.translate)) 沒有套用：\(problem.message)"
            hotkeyNote.textColor = .systemRed
        } else {
            reloadHotkeys()
        }
    }

    private func reloadHotkeys() {
        for (a, r) in recorders { r.combo = app.store.value.hotkeys[a] }
        let problems = HotkeyAction.allCases.compactMap { a in app.hotkeyProblem(a).map { "⚠️「\(a.title)」\($0.message)" } }
        hotkeyNote.stringValue = problems.isEmpty ? "點一下欄位再按新的組合鍵就能更改。其他軟體（例如 OBS）自訂的快捷鍵無法自動偵測，請自行避開。" : problems.joined(separator: "\n")
        hotkeyNote.textColor = problems.isEmpty ? .secondaryLabelColor : .systemRed
    }

    private func barTab() -> NSView {
        let s = app.store.value
        let show = bind(NSButton(checkboxWithTitle: "顯示浮動工具列", target: nil, action: nil)) { [unowned self] (b: NSButton) in app.setBarEnabled(b.state == .on) }
        show.state = s.barEnabled ? .on : .off
        let checks = BarItem.allCases.map { item in
            let b = bind(NSButton(checkboxWithTitle: item.title, target: nil, action: nil)) { [unowned self] (b: NSButton) in
                app.store.value.barPinned.removeAll { $0 == item }
                if b.state == .on { app.store.value.barPinned.append(item) }
                app.bar.refresh()
            }
            b.state = s.barPinned.contains(item) ? .on : .off
            return b
        }
        let columns = NSStackView(views: [Array(checks.prefix(4)), Array(checks.suffix(4))].map { views in
            let v = NSStackView(views: views)
            v.orientation = .vertical
            v.alignment = .leading
            return v
        })
        columns.spacing = 24
        return grid([
            ("工具列", show),
            ("平常怎麼顯示", popup(BarMode.allCases.map(\.title), selected: BarMode.allCases.firstIndex(of: s.barMode)!) { [unowned self] in
                app.store.value.barMode = BarMode.allCases[$0]
                app.bar.modeChanged()
            }),
            ("常用按鈕", columns),
        ], notes: [note("拖曳空白處可以移動，靠近螢幕邊緣放開會自動吸附。「常用按鈕」用在「只留常用按鈕」模式。用 OBS 擷取整個螢幕時，觀眾也看得到工具列。")])
    }

    private func generalTab() -> NSView {
        let message = note("把 LivePen 放進「應用程式」資料夾後再開啟這個選項，移動位置後需重新設定。")
        let login = bind(NSButton(checkboxWithTitle: "登入 Mac 時自動啟動", target: nil, action: nil)) { [unowned self] (b: NSButton) in
            if let text = app.setLoginItem(b.state == .on) { message.stringValue = text }
            b.state = app.loginItemEnabled ? .on : .off
        }
        login.state = app.loginItemEnabled ? .on : .off
        let ok = KeyTap.isAuthorized
        let status = NSTextField(labelWithString: ok ? "✅ 已允許" : "尚未允許（畫筆不受影響）")
        let open = bind(NSButton(title: "打開系統設定…", target: nil, action: nil)) { [unowned self] (_: NSButton) in app.openPermissionSettings() }
        let relaunch = bind(NSButton(title: "重新開啟 LivePen", target: nil, action: nil)) { [unowned self] (_: NSButton) in app.relaunch() }
        return grid([
            ("啟動", login),
            ("輸入監控權限", status),
            ("", NSStackView(views: [open, relaunch])),
        ], notes: [message, note("「輸入監控」只用來在畫面上顯示按鍵：不儲存、不記錄、不上網。授權後若仍未顯示按鍵，請重新開啟 LivePen。")])
    }
}

/// 點一下後等待新組合鍵的按鈕
final class HotkeyRecorder: NSButton {
    private let translate: KeyLabel.Translator
    private var recording = false
    var onBegin: () -> Void = {}
    var onEnd: (KeyCombo?) -> Void = { _ in }
    var combo: KeyCombo? { didSet { if !recording { refresh() } } }

    init(translate: @escaping KeyLabel.Translator) {
        self.translate = translate
        super.init(frame: .zero)
        bezelStyle = .rounded
        target = self
        action = #selector(begin)
        widthAnchor.constraint(equalToConstant: 160).isActive = true
    }
    required init?(coder: NSCoder) { fatalError("不使用 nib") }
    override var acceptsFirstResponder: Bool { true }

    private func refresh() { title = combo?.title(translate) ?? "未設定" }

    @objc private func begin() {
        guard !recording else { return cancel() }
        recording = true
        title = "請按快捷鍵…"
        window?.makeFirstResponder(self)
        onBegin()
    }
    func cancel() { if recording { finish(nil) } }

    private func finish(_ c: KeyCombo?) {
        recording = false
        refresh()
        onEnd(c)
    }
    private func capture(_ e: NSEvent) {
        let c = KeyCombo(keyCode: e.keyCode, mods: Mods(e.modifierFlags))
        finish(c.keyCode == 53 && c.mods.isEmpty ? nil : c)
    }
    override func performKeyEquivalent(with e: NSEvent) -> Bool {
        guard recording else { return super.performKeyEquivalent(with: e) }
        capture(e)
        return true
    }
    override func keyDown(with e: NSEvent) { recording ? capture(e) : super.keyDown(with: e) }
    override func resignFirstResponder() -> Bool {
        cancel()
        return super.resignFirstResponder()
    }
}
