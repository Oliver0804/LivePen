import AppKit
import QuartzCore

/// 不會成為 key、不會啟動 App 的透明面板,所以永遠不搶目前軟體的焦點。
class OverlayPanel: NSPanel {
    init(frame: CGRect) {
        super.init(contentRect: frame, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: true)
        isOpaque = false
        backgroundColor = .clear
        hasShadow = false
        hidesOnDeactivate = false
        isReleasedWhenClosed = false
        animationBehavior = .none
        ignoresMouseEvents = true
        level = .screenSaver // 蓋過選單列與其他 App 的全螢幕
        collectionBehavior = [.canJoinAllSpaces, .canJoinAllApplications, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        let view = NSView(frame: CGRect(origin: .zero, size: frame.size))
        view.layer = CALayer()
        view.wantsLayer = true
        contentView = view
        setFrame(frame, display: false)
    }
    override var canBecomeKey: Bool { false }
    override var canBecomeMain: Bool { false }
    override func constrainFrameRect(_ frameRect: NSRect, to screen: NSScreen?) -> NSRect { frameRect }
    var root: CALayer { contentView!.layer! }

    /// 單元測試用:只記錄狀態,不真的出現在螢幕上(跑測試時可能正在直播)
    static var suppressDisplay = false
    private(set) var shown = false
    func present() {
        guard !shown else { return }
        shown = true
        if !Self.suppressDisplay { orderFrontRegardless() }
    }
    func dismiss() {
        guard shown else { return }
        shown = false
        orderOut(nil)
    }
}

/// 一個螢幕一片。沒有內容也不在畫圖時就收起來。
final class ScreenOverlay {
    final class Panel: OverlayPanel {
        weak var overlay: ScreenOverlay?
        // ⌃+左鍵會被系統當成右鍵,所以左右鍵都算畫圖
        override func sendEvent(_ e: NSEvent) {
            switch e.type {
            case .leftMouseDown, .rightMouseDown: overlay?.mouse(.down, e)
            case .leftMouseDragged, .rightMouseDragged: overlay?.mouse(.drag, e)
            case .leftMouseUp, .rightMouseUp: overlay?.mouse(.up, e)
            case .scrollWheel, .otherMouseDown, .otherMouseUp, .otherMouseDragged, .mouseMoved: break
            default: super.sendEvent(e)
            }
        }
    }
    enum Phase { case down, drag, up }

    let panel: Panel
    private let border = CALayer(), strokes = CALayer(), hint = CALayer()
    private var current: Stroke?
    private var live = 0 // 正在停留或淡出的筆數
    private(set) var drawing = false
    var settings: () -> Settings
    var onMouse: ((NSEvent) -> Bool)?

    init(frame: CGRect, settings: @escaping () -> Settings) {
        self.settings = settings
        panel = Panel(frame: frame)
        panel.overlay = self
        [border, strokes, hint].forEach { panel.root.addSublayer($0) }
        border.frame = CGRect(origin: .zero, size: frame.size)
        border.borderWidth = 4
        border.isHidden = true
    }

    var isIdle: Bool { !drawing && live == 0 && current == nil && hint.sublayers?.isEmpty ?? true }

    func setDrawing(_ on: Bool, color: PenColor) {
        if !on { end() }
        drawing = on
        withoutActions {
            border.isHidden = !on
            border.borderColor = color.rgb.cgColor.copy(alpha: 0.75)
            // 幾乎看不見的底色,確保整片都接得到滑鼠
            panel.root.backgroundColor = on ? CGColor(gray: 0, alpha: 0.01) : nil
        }
        panel.ignoresMouseEvents = !on
        on ? show() : hideIfIdle()
    }

    private func mouse(_ phase: Phase, _ e: NSEvent) {
        guard onMouse?(e) ?? true else { return }
        switch phase {
        case .down: begin(at: e.locationInWindow)
        case .drag: move(to: e.locationInWindow)
        case .up: end()
        }
    }

    func begin(at p: CGPoint) {
        end()
        let s = settings()
        withoutActions {
            let stroke = Stroke(tool: s.tool, color: s.color, width: s.lineWidth, scale: panel.backingScaleFactor, at: p)
            strokes.addSublayer(stroke.root)
            current = stroke
        }
        show()
    }

    func move(to p: CGPoint) {
        guard let current else { return }
        withoutActions { current.move(to: p) }
    }

    func end() {
        guard let stroke = current else { return }
        current = nil
        guard stroke.isVisible else {
            stroke.root.removeFromSuperlayer()
            hideIfIdle()
            return
        }
        live += 1
        let s = settings()
        stroke.root.fadeOut(hold: s.holdSeconds, duration: s.fadeSeconds) { [weak self, root = stroke.root] _ in
            guard let self, root.superlayer != nil else { return } // 已被清除全部處理過
            root.removeFromSuperlayer()
            live -= 1
            hideIfIdle()
        }
    }

    func clear() {
        withoutActions {
            strokes.sublayers?.forEach { $0.removeFromSuperlayer() }
        }
        current = nil
        live = 0
        hideIfIdle()
    }

    /// persistent 為 false 時短暫顯示後淡出
    func showHint(_ text: String, color: PenColor, persistent: Bool) {
        let scale = panel.backingScaleFactor
        withoutActions {
            hint.sublayers?.forEach { $0.removeFromSuperlayer() }
            let pill = HintLayer.make(text, color: color, scale: scale)
            let size = panel.frame.size
            pill.position = CGPoint(x: size.width / 2, y: size.height - pill.bounds.height / 2 - 48)
            hint.addSublayer(pill)
            if !persistent {
                pill.fadeOut(hold: 0.9, duration: 0.3) { [weak self, pill] _ in
                    guard let self, pill.superlayer != nil else { return }
                    pill.removeFromSuperlayer()
                    hideIfIdle()
                }
            }
        }
        show()
    }

    func removeHint() {
        withoutActions { hint.sublayers?.forEach { $0.removeFromSuperlayer() } }
        hideIfIdle()
    }

    private func show() { panel.present() }
    private func hideIfIdle() { if isIdle { panel.dismiss() } }

    func close() {
        clear()
        panel.dismiss()
        panel.close()
    }
}

public enum HintLayer {
    public static func make(_ text: String, color: PenColor, scale: CGFloat) -> CALayer {
        let size: CGFloat = 16
        let pill = PillLayer()
        pill.set(PillLayer.attributed(text, size: size), fontSize: size, scale: scale, leading: 20)
        pill.cornerRadius = pill.bounds.height / 2
        let dot = CALayer()
        dot.frame = CGRect(x: 11, y: (pill.bounds.height - 12) / 2, width: 12, height: 12)
        dot.cornerRadius = 6
        dot.backgroundColor = color.rgb.cgColor
        dot.borderColor = CGColor(gray: 1, alpha: 0.8)
        dot.borderWidth = 1
        pill.addSublayer(dot)
        return pill
    }
}

/// 管理所有螢幕的覆蓋層。視窗到第一次需要時才建立。
final class OverlayController {
    private(set) var overlays: [ScreenOverlay] = []
    private let settings: () -> Settings
    var onMouse: ((NSEvent) -> Bool)?
    private var drawingHint: String?

    init(settings: @escaping () -> Settings) { self.settings = settings }

    private func ensure() {
        guard overlays.isEmpty else { return }
        overlays = NSScreen.screens.map { screen in
            let o = ScreenOverlay(frame: screen.frame, settings: settings)
            o.onMouse = { [weak self] in self?.onMouse?($0) ?? true }
            return o
        }
    }

    func setDrawing(hint: String?) {
        guard hint != nil || drawingHint != nil else { return }
        drawingHint = hint
        ensure()
        let color = settings().color
        for o in overlays {
            o.setDrawing(hint != nil, color: color)
            if let hint { o.showHint(hint, color: color, persistent: true) } else { o.removeHint() }
        }
    }

    /// 沒在畫圖時的短提示,只出現在滑鼠所在螢幕
    func flash(_ text: String) {
        ensure()
        overlay(at: NSEvent.mouseLocation)?.showHint(text, color: settings().color, persistent: false)
    }

    func overlay(at p: CGPoint) -> ScreenOverlay? {
        ensure()
        return overlays.first { NSMouseInRect(p, $0.panel.frame, false) } ?? overlays.first
    }

    func clear() { overlays.forEach { $0.clear() } }

    /// 螢幕增減、解析度或縮放改變
    func screensChanged() {
        overlays.forEach { $0.close() }
        overlays = []
        let hint = drawingHint
        drawingHint = nil
        if let hint { setDrawing(hint: hint) }
    }
    var anyVisible: Bool { overlays.contains { $0.panel.shown } }
}
