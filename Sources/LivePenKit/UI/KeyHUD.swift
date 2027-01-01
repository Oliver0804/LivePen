import AppKit
import Carbon
import QuartzCore

public enum HUDLayout {
    public static let margin: CGFloat = 32

    public static func frame(in area: CGRect, position: HUDPosition, fontSize: CGFloat) -> CGRect {
        let m = min(margin, area.width * 0.05)
        let size = CGSize(width: area.width - m * 2, height: ceil(fontSize * 1.9))
        let top: Bool
        switch position {
        case .topLeft, .topCenter, .topRight: top = true
        default: top = false
        }
        return CGRect(x: area.minX + m, y: top ? area.maxY - m - size.height : area.minY + m, width: size.width, height: size.height)
    }
}

final class KeyHUD {
    private var panel: OverlayPanel?
    private let row = KeyRowLayer()
    private var history = KeyHistory()
    private let settings: () -> Settings
    private let secureInput: () -> Bool
    private var watchdog: Timer?
    private var generation = 0

    init(settings: @escaping () -> Settings, secureInput: @escaping () -> Bool = { IsSecureEventInputEnabled() }) {
        self.settings = settings
        self.secureInput = secureInput
    }

    var entries: [String] { history.entries }
    /// 測試用:正在淡出的圖層數
    var fadingLayers: Int { ([row] + (row.sublayers ?? [])).filter { $0.animation(forKey: "fade") != nil }.count }
    var isVisible: Bool { panel?.shown ?? false }
    var isWatching: Bool { watchdog != nil }

    func show(_ text: String) {
        let s = settings()
        let restarted = history.push(text, at: CACurrentMediaTime(), dwell: s.keyDwell)
        if restarted { place(s) }
        guard let panel else { return }
        withoutActions {
            history.dropOldest(row.append(text, restart: restarted, fontSize: s.keyFontSize, scale: panel.backingScaleFactor, position: s.keyPosition))
        }
        panel.present()
        restartFade(s)
        watchSecureInput()
    }

    /// 按住不放:只延長停留
    func extend() {
        guard isVisible, !history.entries.isEmpty else { return }
        history.extend(at: CACurrentMediaTime())
        restartFade(settings())
    }

    func clear() {
        generation += 1
        watchdog?.invalidate()
        watchdog = nil
        history.clear()
        withoutActions {
            row.removeAllAnimations()
            row.clear()
        }
        panel?.dismiss()
    }

    func close() {
        clear()
        panel?.close()
        panel = nil
    }

    private func restartFade(_ s: Settings) {
        generation += 1
        let g = generation
        row.fadeOut(hold: s.keyDwell, duration: 0.4) { [weak self] _ in
            guard let self, g == generation else { return } // 已被新的按鍵取代
            clear()
        }
    }

    /// 系統沒有「安全輸入開始」的通知,開始後也收不到按鍵,只能主動查。
    /// 只在畫面上有按鍵時才查(最多幾秒),沒內容就停掉,閒置時不喚醒。
    private func watchSecureInput() {
        guard watchdog == nil else { return }
        let t = Timer(timeInterval: 0.2, repeats: true) { [weak self] _ in
            guard let self, secureInput() else { return }
            clear()
        }
        t.tolerance = 0.05
        RunLoop.main.add(t, forMode: .common)
        watchdog = t
    }

    private func place(_ s: Settings) {
        guard let screen = Self.screen(for: s.keyScreen) else { return }
        let frame = HUDLayout.frame(in: screen.visibleFrame, position: s.keyPosition, fontSize: s.keyFontSize)
        let p = panel ?? OverlayPanel(frame: frame)
        if panel == nil {
            p.root.addSublayer(row)
            panel = p
        }
        if p.frame != frame { p.setFrame(frame, display: false) }
        withoutActions { row.frame = CGRect(origin: .zero, size: frame.size) }
    }

    static func screen(for id: String) -> NSScreen? {
        let screens = NSScreen.screens
        let main = screens.first // 第一個是含選單列的主螢幕;NSScreen.main 會跟著焦點跑
        switch id {
        case "main": return main
        case "mouse": return screens.first { NSMouseInRect(NSEvent.mouseLocation, $0.frame, false) } ?? main
        default: return screens.first { $0.uuid == id } ?? main
        }
    }
}

extension NSScreen {
    var uuid: String? {
        guard let n = deviceDescription[NSDeviceDescriptionKey("NSScreenNumber")] as? NSNumber,
              let u = CGDisplayCreateUUIDFromDisplayID(n.uint32Value)?.takeRetainedValue() else { return nil }
        return CFUUIDCreateString(nil, u) as String
    }
}
