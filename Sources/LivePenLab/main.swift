// 開發工具,不會放進 .app。
//   LivePenLab render <資料夾>              以自製背景離屏產生效果圖(不顯示任何視窗)
//   LivePenLab icon <檔案.png>              產生 App 圖示
//   LivePenLab conflicts                    檢查預設快捷鍵與這台 Mac 的系統快捷鍵
//   LivePenLab measure <LivePen.app> <模式> <秒>   量 CPU/記憶體/喚醒
//   LivePenLab capture <LivePen.app>        以 ScreenCaptureKit 查證三種擷取方式
import AppKit
import LivePenKit
import ScreenCaptureKit

func fail(_ s: String) -> Never { FileHandle.standardError.write(Data((s + "\n").utf8)); exit(1) }
func requireNoOBS() {
    if !NSRunningApplication.runningApplications(withBundleIdentifier: "com.obsproject.obs-studio").isEmpty { fail("OBS 正在執行,不在螢幕上顯示任何東西。") }
}
func launch(_ app: String, _ args: [String]) -> Process {
    let p = Process()
    p.executableURL = URL(fileURLWithPath: app + "/Contents/MacOS/LivePen")
    p.arguments = args
    do { try p.run() } catch { fail("無法啟動:\(error)") }
    return p
}

// MARK: 離屏繪圖

func bitmap(_ size: CGSize, scale: CGFloat, _ draw: (CGContext) -> Void) -> CGImage {
    let c = CGContext(data: nil, width: Int(size.width * scale), height: Int(size.height * scale), bitsPerComponent: 8, bytesPerRow: 0,
                      space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    c.scaleBy(x: scale, y: scale)
    draw(c)
    return c.makeImage()!
}
func save(_ image: CGImage, _ path: String) {
    let data = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])!
    do { try data.write(to: URL(fileURLWithPath: path)) } catch { fail("寫入失敗:\(error)") }
    print(path)
}
func label(_ s: String, _ p: CGPoint, _ size: CGFloat, _ color: NSColor, mono: Bool = false) {
    NSAttributedString(string: s, attributes: [.font: mono ? NSFont.monospacedSystemFont(ofSize: size, weight: .regular) : .systemFont(ofSize: size, weight: .medium), .foregroundColor: color]).draw(at: p)
}
/// 自製的假軟體畫面
func fakeApp(_ c: CGContext, _ r: CGRect, dark: Bool) {
    NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false)
    (dark ? NSColor(white: 0.11, alpha: 1) : NSColor(white: 0.97, alpha: 1)).setFill(); r.fill()
    (dark ? NSColor(white: 0.17, alpha: 1) : NSColor(white: 0.9, alpha: 1)).setFill()
    CGRect(x: r.minX, y: r.maxY - 44, width: r.width, height: 44).fill()
    CGRect(x: r.minX, y: r.minY, width: 170, height: r.height - 44).fill()
    for (i, col) in [NSColor.systemRed, .systemYellow, .systemGreen].enumerated() {
        col.setFill(); NSBezierPath(ovalIn: CGRect(x: r.minX + 16 + CGFloat(i) * 20, y: r.maxY - 28, width: 12, height: 12)).fill()
    }
    let fg = dark ? NSColor(white: 0.8, alpha: 1) : NSColor(white: 0.25, alpha: 1)
    label("示範軟體", CGPoint(x: r.minX + 90, y: r.maxY - 31), 14, fg)
    for (i, t) in ["專案", "素材", "時間軸", "匯出"].enumerated() { label(t, CGPoint(x: r.minX + 22, y: r.maxY - 86 - CGFloat(i) * 34), 14, fg) }
    for (i, t) in ["let title = \"直播教學\"", "func export() {", "    render(quality: .high)", "    save(to: folder)", "}", "", "// 按下匯出就完成了"].enumerated() {
        label(t, CGPoint(x: r.minX + 200, y: r.maxY - 90 - CGFloat(i) * 26), 15, fg, mono: true)
    }
    NSColor.systemBlue.setFill()
    NSBezierPath(roundedRect: CGRect(x: r.maxX - 130, y: r.maxY - 104, width: 100, height: 34), xRadius: 8, yRadius: 8).fill()
    label("匯出", CGPoint(x: r.maxX - 95, y: r.maxY - 96), 14, .white)
}
func stroke(_ tool: PenTool, _ color: PenColor, _ pts: [CGPoint], width: CGFloat = 8) -> CALayer {
    let s = Stroke(tool: tool, color: color, width: width, scale: 2, at: pts[0])
    pts.dropFirst().forEach { s.move(to: $0) }
    return s.root
}
func circle(_ c: CGPoint, _ rx: CGFloat, _ ry: CGFloat) -> [CGPoint] {
    (0...70).map { let a = Double($0) / 70 * 2 * .pi * 1.04 + 1.2; return CGPoint(x: c.x + cos(a) * (rx + CGFloat($0) * 0.06), y: c.y + sin(a) * ry) }
}
func keyRow(_ keys: [String], width: CGFloat, font: CGFloat, position: HUDPosition) -> CALayer {
    let row = KeyRowLayer()
    row.bounds = CGRect(x: 0, y: 0, width: width, height: font * 1.9)
    row.anchorPoint = .zero
    var h = KeyHistory()
    for k in keys { row.update({ let c = h.push(k, at: 0, dwell: 2); change = c; return h.entries }(), change: change, fontSize: font, scale: 2, position: position) }
    return row
}
var change: KeyHistory.Change = .restarted

func render(_ dir: String) {
    let size = CGSize(width: 960, height: 540), full = CGRect(origin: .zero, size: size)
    func scene(_ name: String, background: (CGContext) -> Void, _ layers: [CALayer]) {
        save(bitmap(size, scale: 2) { c in
            background(c)
            for l in layers {
                c.saveGState()
                c.translateBy(x: l.frame.minX, y: l.frame.minY)
                if l.opacity < 1 { c.setAlpha(CGFloat(l.opacity)); c.beginTransparencyLayer(auxiliaryInfo: nil) }
                l.render(in: c)
                if l.opacity < 1 { c.endTransparencyLayer() }
                c.restoreGState()
            }
        }, dir + "/" + name)
    }
    let keys = keyRow(["⌘C", "⌘V", "→", "→", "→", "Return", "⌘⇧S"], width: 900, font: 30, position: .bottomLeft)
    keys.position = CGPoint(x: 28, y: 24)
    let hint = HintLayer.make("畫圖中 · 箭頭 · 紅色 · 按 Esc 離開", color: .red, scale: 2)
    hint.position = CGPoint(x: 480, y: 506)
    let border = CALayer()
    border.frame = full; border.borderWidth = 4; border.borderColor = PenColor.red.rgb.cgColor.copy(alpha: 0.75)
    scene("效果-畫圖與按鍵.png", background: { fakeApp($0, full, dark: true) }, [
        border, stroke(.arrow, .red, [CGPoint(x: 610, y: 290), CGPoint(x: 822, y: 438)]),
        stroke(.freehand, .yellow, circle(CGPoint(x: 325, y: 411), 150, 30), width: 6), hint, keys,
    ])
    let half = CGRect(x: 0, y: 0, width: 480, height: 540)
    var all: [CALayer] = []
    for (i, c) in PenColor.allCases.enumerated() {
        let y = 490 - CGFloat(i) * 68
        for x in [CGFloat(30), 510] {
            all.append(stroke(.arrow, c, [CGPoint(x: x, y: y - 12), CGPoint(x: x + 130, y: y + 12)]))
            all.append(stroke(.line, c, [CGPoint(x: x + 160, y: y - 12), CGPoint(x: x + 280, y: y + 12)]))
            all.append(stroke(.freehand, c, (0...60).map { CGPoint(x: x + 310 + CGFloat($0) * 2, y: y + sin(Double($0) / 6) * 14) }))
        }
    }
    scene("效果-顏色與工具.png", background: { c in
        c.setFillColor(CGColor(gray: 1, alpha: 1)); c.fill(half)
        c.setFillColor(CGColor(gray: 0.06, alpha: 1)); c.fill(half.offsetBy(dx: 480, dy: 0))
    }, all)
    var fades: [CALayer] = []
    for (i, o) in [Float(1), 0.66, 0.33, 0.1].enumerated() {
        let l = stroke(.arrow, .green, [CGPoint(x: 40 + i * 230, y: 200), CGPoint(x: 200 + i * 230, y: 320)], width: 10)
        l.opacity = o
        fades.append(l)
    }
    scene("效果-淡出過程.png", background: { c in
        c.setFillColor(CGColor(gray: 0.93, alpha: 1)); c.fill(full)
        NSGraphicsContext.current = NSGraphicsContext(cgContext: c, flipped: false)
        for (i, t) in ["剛放開", "開始淡出", "快消失", "即將結束"].enumerated() { label(t, CGPoint(x: 90 + i * 230, y: 150), 16, .darkGray) }
    }, fades)

    // 設定視窗:離屏繪製,不顯示
    let controller = AppController(store: SettingsStore(defaults: nil))
    let w = SettingsWindowController(app: controller) {}
    w.window!.appearance = NSAppearance(named: .aqua)
    for (i, name) in ["畫筆", "鍵盤", "快捷鍵", "浮動工具列", "一般"].enumerated() {
        w.select(i)
        let v = w.pageView
        v.layoutSubtreeIfNeeded()
        let rep = v.bitmapImageRepForCachingDisplay(in: v.bounds)!
        v.cacheDisplay(in: v.bounds, to: rep)
        save(bitmap(v.bounds.size, scale: 2) { c in
            c.setFillColor(CGColor(gray: 0.93, alpha: 1)); c.fill(v.bounds)
            c.draw(rep.cgImage!, in: v.bounds)
        }, dir + "/設定-\(name).png")
    }
}

func renderBar(_ dir: String, _ name: String, _ mode: BarMode, expanded: Bool) {
    let app = AppController(store: SettingsStore(defaults: nil))
    guard let v = app.barPreview(mode, expanded: expanded) else { fail("沒有浮動工具列") }
    v.appearance = NSAppearance(named: .darkAqua)
    v.layoutSubtreeIfNeeded()
    let rep = v.bitmapImageRepForCachingDisplay(in: v.bounds)!
    v.cacheDisplay(in: v.bounds, to: rep)
    let r = v.bounds.insetBy(dx: -24, dy: -20)
    save(bitmap(r.size, scale: 3) { c in
        c.setFillColor(CGColor(gray: 0.2, alpha: 1)); c.fill(CGRect(origin: .zero, size: r.size))
        c.draw(rep.cgImage!, in: v.bounds.offsetBy(dx: 24, dy: 20))
    }, dir + "/\(name).png")
}

func icon(_ path: String) {
    save(bitmap(CGSize(width: 1024, height: 1024), scale: 1) { c in
        let r = CGRect(x: 100, y: 100, width: 824, height: 824)
        c.addPath(CGPath(roundedRect: r, cornerWidth: 185, cornerHeight: 185, transform: nil)); c.clip()
        let g = CGGradient(colorsSpace: nil, colors: [CGColor(srgbRed: 0.16, green: 0.18, blue: 0.27, alpha: 1), CGColor(srgbRed: 0.07, green: 0.08, blue: 0.13, alpha: 1)] as CFArray, locations: [0, 1])!
        c.drawLinearGradient(g, start: CGPoint(x: 512, y: 924), end: CGPoint(x: 512, y: 100), options: [])
        stroke(.freehand, .yellow, (0...80).map { CGPoint(x: 240 + CGFloat($0) * 6.8, y: 290 + sin(Double($0) / 9) * 45) }, width: 34).render(in: c)
        stroke(.arrow, .red, [CGPoint(x: 270, y: 430), CGPoint(x: 765, y: 780)], width: 78).render(in: c)
    }, path)
}

// MARK: 量測

struct Sample { var cpu: Double; var footprint: Double; var idleWakeups: UInt64; var interrupts: UInt64; var ws: Double; var at: Double }
func psSeconds(_ name: String) -> Double {
    let p = Process(), out = Pipe()
    p.executableURL = URL(fileURLWithPath: "/bin/sh")
    p.arguments = ["-c", "ps -axo time=,comm= | grep '/\(name)$' | head -1 | awk '{print $1}'"]
    p.standardOutput = out
    try? p.run()
    let s = String(decoding: out.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self).trimmingCharacters(in: .whitespacesAndNewlines)
    return s.split(separator: ":").reduce(0) { $0 * 60 + (Double($1) ?? 0) }
}
func sample(_ pid: pid_t) -> Sample? {
    var info = rusage_info_v4()
    let r = withUnsafeMutablePointer(to: &info) { $0.withMemoryRebound(to: rusage_info_t?.self, capacity: 1) { proc_pid_rusage(pid, RUSAGE_INFO_V4, $0) } }
    guard r == 0 else { return nil }
    var tb = mach_timebase_info_data_t(); mach_timebase_info(&tb)
    let ns = Double(info.ri_user_time + info.ri_system_time) * Double(tb.numer) / Double(tb.denom)
    return Sample(cpu: ns / 1e9, footprint: Double(info.ri_phys_footprint) / 1_048_576, idleWakeups: info.ri_pkg_idle_wkups, interrupts: info.ri_interrupt_wkups,
                  ws: psSeconds("WindowServer"), at: ProcessInfo.processInfo.systemUptime)
}
func measure(_ app: String, _ mode: String, _ seconds: Double, _ extra: [String]) {
    requireNoOBS() // 浮動工具列預設會出現
    let w0 = (psSeconds("WindowServer"), ProcessInfo.processInfo.systemUptime)
    Thread.sleep(forTimeInterval: 3)
    let base = (psSeconds("WindowServer") - w0.0) / (ProcessInfo.processInfo.systemUptime - w0.1) * 100
    let warm = 2.0
    let p = launch(app, ["--demo", mode, "--seconds", String(seconds + warm + 2)] + extra)
    Thread.sleep(forTimeInterval: warm) // 不計啟動
    guard let a = sample(p.processIdentifier) else { fail("量不到行程") }
    Thread.sleep(forTimeInterval: seconds)
    guard let b = sample(p.processIdentifier) else { fail("行程提早結束") }
    p.terminate(); p.waitUntilExit()
    let t = b.at - a.at
    print(String(format: "%@ %.1f 秒 | LivePen CPU %.3f%% | 記憶體 %.1f MB | 閒置喚醒 %.2f/秒 | 中斷喚醒 %.2f/秒 | WindowServer %.1f%%(啟動前 %.1f%%)",
                 mode, t, (b.cpu - a.cpu) / t * 100, b.footprint, Double(b.idleWakeups - a.idleWakeups) / t, Double(b.interrupts - a.interrupts) / t, (b.ws - a.ws) / t * 100, base))
}

// MARK: 擷取查證

/// 只擷取自己背景板所在的小範圍,像素只在記憶體中計數,不看也不存桌面內容。
@MainActor func capture(_ app: String) async throws {
    requireNoOBS()
    guard CGPreflightScreenCaptureAccess() else { fail("執行這個工具的終端機沒有螢幕錄製權限;不主動要求,列為未測。") }
    if (CGSessionCopyCurrentDictionary() as? [String: Any])?["CGSSessionScreenIsLocked"] as? Bool == true { fail("螢幕鎖定中,擷取結果不具代表性,未執行。") }
    let screen = NSScreen.screens[0]
    let board = CGRect(x: screen.visibleFrame.maxX - 420, y: screen.visibleFrame.maxY - 220, width: 400, height: 200) // 角落,少打擾
    let win = { () -> NSPanel in
        let w = NSPanel(contentRect: board, styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        w.backgroundColor = NSColor(srgbRed: 0.1, green: 0.1, blue: 0.9, alpha: 1)
        w.level = .statusBar; w.ignoresMouseEvents = true; w.hidesOnDeactivate = false
        w.orderFrontRegardless()
        return w
    }()
    let p = launch(app, ["--demo", "still", "--seconds", "4", "--at", "\(board.minX + 100),\(board.minY + 60)"])
    defer { p.terminate() }
    try await Task.sleep(for: .seconds(1))
    let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
    guard let display = content.displays.first(where: { $0.displayID == CGMainDisplayID() }),
          let mine = content.windows.first(where: { Int($0.windowID) == win.windowNumber }), let me = mine.owningApplication else { fail("找不到自己的視窗") }
    let crop = CGRect(x: board.minX - screen.frame.minX, y: screen.frame.maxY - board.maxY, width: board.width, height: board.height)
    let tests: [(String, SCContentFilter, Bool)] = [
        ("整個顯示器(OBS:顯示器擷取)", SCContentFilter(display: display, excludingWindows: []), true),
        ("單一視窗(OBS:視窗擷取)", SCContentFilter(desktopIndependentWindow: mine), false),
        ("單一 App(OBS:應用程式擷取)", SCContentFilter(display: display, including: [me], exceptingWindows: []), true),
    ]
    for (name, filter, cropped) in tests {
        let c = SCStreamConfiguration()
        c.width = 400; c.height = 200; c.showsCursor = false
        if cropped { c.sourceRect = crop }
        let img = try await SCScreenshotManager.captureImage(contentFilter: filter, configuration: c)
        var px = [UInt8](repeating: 0, count: 400 * 200 * 4)
        CGContext(data: &px, width: 400, height: 200, bitsPerComponent: 8, bytesPerRow: 1600, space: CGColorSpace(name: CGColorSpace.sRGB)!, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
            .draw(img, in: CGRect(x: 0, y: 0, width: 400, height: 200))
        var red = 0, blue = 0
        for i in stride(from: 0, to: px.count, by: 4) {
            if px[i] > 200, px[i + 2] < 120 { red += 1 } else if px[i + 2] > 180, px[i] < 90 { blue += 1 }
        }
        print("\(name):背景板 \(blue) 像素、紅色箭頭 \(red) 像素 → \(blue < 1000 ? "無法判定" : red > 300 ? "錄得到 LivePen" : "錄不到 LivePen")")
    }
    win.close()
}

let args = CommandLine.arguments
switch args.count > 1 ? args[1] : "" {
case "render" where args.count == 3: _ = NSApplication.shared; render(args[2]); renderBar(args[2], "浮動工具列-展開", .edgeHide, expanded: true); renderBar(args[2], "浮動工具列-常用", .pinned, expanded: false)
case "icon" where args.count == 3: icon(args[2])
case "conflicts":
    let system = HotkeyCenter.systemHotkeys()
    print("系統啟用中的快捷鍵 \(system.count) 組")
    let t = KeyboardLayout().translate
    for a in HotkeyAction.allCases {
        let c = HotkeyAction.defaults[a]!
        print(c.title(t), a.title, HotkeyConflict.check(c, for: a, in: HotkeyAction.defaults, system: system)?.message ?? "沒有衝突")
    }
case "measure" where args.count >= 5: measure(args[2], args[3], Double(args[4]) ?? 5, Array(args.dropFirst(5)))
case "capture" where args.count == 3:
    let a = NSApplication.shared
    a.setActivationPolicy(.accessory)
    Task { @MainActor in do { try await capture(args[2]) } catch { fail("擷取失敗:\(error)") }; exit(0) }
    a.run()
default: fail("用法見原始碼開頭")
}
