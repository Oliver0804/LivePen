import AppKit

/// 可拖動、可吸附邊緣的浮動工具列。不搶焦點;層級高於畫圖覆蓋層,所以畫圖模式中也按得到。
/// 靠近偵測用系統的 tracking area,滑鼠沒碰到時完全不被喚醒。
final class FloatingBar {
    final class Button: NSButton {
        private let run: () -> Void
        private let base: CGColor?
        init(_ image: NSImage?, _ tip: String, on: Bool = false, tint: NSColor = .controlAccentColor, _ run: @escaping () -> Void) {
            self.run = run
            base = on ? tint.cgColor : nil
            super.init(frame: .zero)
            self.image = image
            imagePosition = .imageOnly
            isBordered = false
            toolTip = tip
            setAccessibilityLabel(tip)
            setAccessibilityValue(on ? "開" : "關")
            contentTintColor = on ? .white : .labelColor
            wantsLayer = true
            layer?.cornerRadius = 7
            layer?.backgroundColor = base
            target = self
            action = #selector(fire)
            widthAnchor.constraint(equalToConstant: 30).isActive = true
            heightAnchor.constraint(equalToConstant: 28).isActive = true
        }
        required init?(coder: NSCoder) { fatalError("不使用 nib") }
        override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
        // 滑鼠指到時變亮,知道會按到哪一顆
        override func updateTrackingAreas() {
            super.updateTrackingAreas()
            trackingAreas.forEach(removeTrackingArea)
            addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseEnteredAndExited, .activeAlways, .inVisibleRect], owner: self))
        }
        override func mouseEntered(with e: NSEvent) { if base == nil { layer?.backgroundColor = NSColor.labelColor.withAlphaComponent(0.14).cgColor } }
        override func mouseExited(with e: NSEvent) { layer?.backgroundColor = base }
        // 動作可能重建整個工具列,等按鈕自己處理完再執行
        @objc private func fire() { DispatchQueue.main.async(execute: run) }
    }

    /// 底板:負責拖曳與滑鼠進出
    final class Back: NSVisualEffectView {
        weak var bar: FloatingBar?
        private var grab: CGPoint?
        override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
        override func hitTest(_ p: NSPoint) -> NSView? { super.hitTest(p).map { $0 is Button ? $0 : self } }
        override func updateTrackingAreas() {
            super.updateTrackingAreas()
            trackingAreas.forEach(removeTrackingArea)
            addTrackingArea(NSTrackingArea(rect: .zero, options: [.mouseEnteredAndExited, .activeAlways, .inVisibleRect], owner: self))
        }
        override func mouseEntered(with e: NSEvent) { bar?.pointerEntered() }
        override func mouseExited(with e: NSEvent) { bar?.scheduleCollapse(after: 0.6) }
        override func mouseDown(with e: NSEvent) { grab = e.locationInWindow }
        override func mouseDragged(with e: NSEvent) {
            guard let grab, let window else { return }
            bar?.dragging = true
            let m = NSEvent.mouseLocation
            window.setFrameOrigin(CGPoint(x: m.x - grab.x, y: m.y - grab.y))
        }
        override func mouseUp(with e: NSEvent) {
            grab = nil
            if bar?.dragging == true { bar?.dropped() }
        }
    }

    private unowned let app: AppController
    private var panel: OverlayPanel?
    private var collapse: DispatchWorkItem?
    fileprivate(set) var dragging = false
    private(set) var expanded = false

    init(app: AppController) { self.app = app }

    var isVisible: Bool { panel?.shown ?? false }
    var frame: CGRect? { panel?.frame }
    var contentView: NSView? { panel?.contentView }

    /// 狀態改變時呼叫;平常不做任何事。
    func refresh() {
        guard app.store.value.barEnabled, !app.state.hidden else {
            collapse?.cancel()
            panel?.dismiss()
            return
        }
        if !isVisible {
            // 剛出現時先展開一下,讓人看到它收去哪裡
            expanded = true
            scheduleCollapse(after: 2)
        }
        render()
        panel?.present()
    }

    func screensChanged() { if isVisible { render() } }

    /// 換模式時重新吸附並示範一次收合
    func modeChanged() {
        if let f = panel?.frame { snap(f) }
        expanded = true
        scheduleCollapse(after: 2)
        refresh()
    }

    func pointerEntered() {
        collapse?.cancel()
        guard !expanded else { return }
        expanded = true
        render()
        animateIn()
    }

    func scheduleCollapse(after seconds: Double) {
        collapse?.cancel()
        let item = DispatchWorkItem { [weak self] in
            guard let self, !dragging, let f = panel?.frame, !NSMouseInRect(NSEvent.mouseLocation, f, false) else { return }
            collapseNow()
        }
        collapse = item
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: item)
    }

    func collapseNow() {
        expanded = false
        if isVisible {
            render()
            animateIn()
        }
    }

    /// 短暫淡入,只跑一次,由 Core Animation 負責
    private func animateIn() {
        guard !NSWorkspace.shared.accessibilityDisplayShouldReduceMotion, let layer = panel?.contentView?.subviews.first?.layer else { return }
        let a = CABasicAnimation(keyPath: "opacity")
        a.fromValue = 0
        a.duration = 0.16
        layer.add(a, forKey: "in")
    }

    fileprivate func dropped() {
        dragging = false
        if let f = panel?.frame { snap(f) }
        render()
        scheduleCollapse(after: 0.6)
    }

    private func screen(at p: CGPoint) -> NSScreen? { NSScreen.screens.first { NSMouseInRect(p, $0.frame, false) } }

    func snap(_ f: CGRect) {
        let c = CGPoint(x: f.midX, y: f.midY)
        guard let area = (screen(at: c) ?? NSScreen.screens.first)?.visibleFrame else { return }
        var s = app.store.value
        s.barX = c.x
        s.barY = c.y
        s.barEdge = BarLayout.edge(for: f, in: area, force: s.barMode == .edgeHide)
        app.store.value = s
    }

    // MARK: 畫面

    private func render() {
        let s = app.store.value
        let edge = s.barEdge ?? (s.barMode == .edgeHide ? .right : nil)
        let saved = s.barX.flatMap { x in s.barY.map { CGPoint(x: x, y: $0) } }
        let screen = saved.flatMap { screen(at: $0) }
        guard let area = (screen ?? NSScreen.screens.first)?.visibleFrame else { return }
        let center = screen != nil ? saved! : CGPoint(x: area.maxX, y: area.midY)

        let vertical = edge?.isVertical ?? false
        let content: NSView
        let strip = !expanded && s.barMode == .edgeHide
        if strip {
            content = NSView(frame: CGRect(origin: .zero, size: vertical ? CGSize(width: 8, height: 90) : CGSize(width: 90, height: 8)))
            content.wantsLayer = true
            // 把手中間的線條用目前的畫筆顏色
            let grip = CALayer()
            grip.frame = content.bounds.insetBy(dx: vertical ? 2 : 24, dy: vertical ? 24 : 2)
            grip.cornerRadius = 2
            grip.backgroundColor = s.color.rgb.cgColor
            content.layer?.addSublayer(grip)
        } else {
            let all = expanded || s.barMode == .full
            let main = (all ? BarItem.allCases.filter { $0 != .color } : BarItem.allCases.filter(s.barPinned.contains)).map(button)
            var lines = [main + (all ? [closeButton()] : [])]
            if all { lines.append(PenColor.allCases.map(colorButton)) }
            if lines[0].isEmpty { lines[0] = [button(.draw)] } // 一顆都沒勾時至少留一顆
            let stacks = lines.map { views in
                let v = NSStackView(views: views)
                v.orientation = vertical ? .vertical : .horizontal
                v.spacing = 4
                return v
            }
            let stack = NSStackView(views: stacks)
            stack.orientation = vertical ? .horizontal : .vertical
            stack.alignment = vertical ? .top : .leading
            stack.spacing = 4
            stack.edgeInsets = NSEdgeInsets(top: 8, left: 8, bottom: 8, right: 8)
            // NSStackView 的 fittingSize 會漏算另一側內距,直接由每一列的大小計算
            let sizes = stacks.map(\.fittingSize)
            let gap = 4 * CGFloat(stacks.count - 1) + 16
            let width = vertical ? sizes.reduce(gap) { $0 + $1.width } : sizes.map(\.width).max()! + 16
            let height = vertical ? sizes.map(\.height).max()! + 16 : sizes.reduce(gap) { $0 + $1.height }
            stack.frame = CGRect(x: 0, y: 0, width: width, height: height)
            stack.wantsLayer = true
            content = stack
        }
        let f = BarLayout.frame(size: content.frame.size, center: center, edge: edge, in: area)
        let p = panel ?? makePanel(f)
        panel = p
        let back = p.contentView as! Back
        back.subviews.forEach { $0.removeFromSuperview() }
        p.setFrame(f, display: false)
        content.frame = back.bounds
        back.addSubview(content)
        back.layer?.cornerRadius = strip ? 4 : 12
        back.layer?.borderWidth = strip ? 1 : 0
        back.layer?.borderColor = NSColor.systemGray.cgColor
        p.invalidateShadow()
    }

    private func makePanel(_ f: CGRect) -> OverlayPanel {
        let p = OverlayPanel(frame: f)
        p.level = NSWindow.Level(rawValue: NSWindow.Level.screenSaver.rawValue + 1)
        p.ignoresMouseEvents = false
        p.allowsToolTipsWhenApplicationIsInactive = true
        p.hasShadow = true
        let back = Back(frame: CGRect(origin: .zero, size: f.size))
        back.bar = self
        back.material = .popover
        back.state = .active
        back.wantsLayer = true
        back.layer?.masksToBounds = true
        p.contentView = back
        return p
    }

    private func symbol(_ name: String) -> NSImage? {
        NSImage(systemSymbolName: name, accessibilityDescription: nil)?.withSymbolConfiguration(.init(pointSize: 15, weight: .medium))
    }
    private func tip(_ text: String, _ a: HotkeyAction) -> String {
        text + (app.store.value.hotkeys[a].map { "（\($0.title(app.layout.translate))）" } ?? "")
    }

    private func button(_ item: BarItem) -> NSView {
        let s = app.store.value
        func tool(_ t: PenTool) -> Button { Button(symbol(t.symbolName), t.title, on: s.tool == t) { [unowned self] in app.setTool(t) } }
        switch item {
        case .draw:
            return Button(symbol("pencil.tip.crop.circle"), tip(item.title, .toggleDraw), on: app.state.toggled, tint: .systemRed) { [unowned self] in app.perform(.toggleDraw) }
        case .arrow: return tool(.arrow)
        case .line: return tool(.line)
        case .freehand: return tool(.freehand)
        case .color:
            return Button(AppController.swatch(s.color, size: 20), tip(item.title, .nextColor)) { [unowned self] in app.perform(.nextColor) }
        case .clear: return Button(symbol("trash"), tip(item.title, .clear)) { [unowned self] in app.perform(.clear) }
        case .keys: return Button(symbol("keyboard"), tip(item.title, .toggleKeys), on: s.keysEnabled) { [unowned self] in app.perform(.toggleKeys) }
        case .settings: return Button(symbol("gearshape"), item.title) { [unowned self] in app.openSettings() }
        }
    }
    private func colorButton(_ c: PenColor) -> NSView {
        Button(AppController.swatch(c, size: 20, ring: app.store.value.color == c), c.title + "色") { [unowned self] in app.setColor(c) }
    }
    private func closeButton() -> NSView {
        Button(symbol("xmark"), tip("關閉浮動工具列", .toggleBar)) { [unowned self] in app.perform(.toggleBar) }
    }
}
