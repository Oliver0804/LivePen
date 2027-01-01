import AppKit

/// 量測與展示用:`LivePen --demo <模式> --seconds N`。
/// 事件只送進自己的程式;不碰真實滑鼠鍵盤、不監聽真實按鍵、不讀寫使用者設定、永遠不攔截滑鼠。
public final class Demo {
    enum Mode: String { case idle, draw, type, still, hittest, fade, relaunch, icon }
    private let mode: Mode
    private let seconds: Double
    private let point: CGPoint?
    private let hz: Double
    private var timer: Timer?
    private var activity: NSObjectProtocol?

    public init?(arguments a: [String]) {
        func value(_ name: String) -> String? { a.firstIndex(of: name).flatMap { $0 + 1 < a.count ? a[$0 + 1] : nil } }
        guard let m = value("--demo").flatMap(Mode.init) else { return nil }
        mode = m
        seconds = min(max(value("--seconds").flatMap(Double.init) ?? 5, 0.2), 120)
        hz = min(max(value("--hz").flatMap(Double.init) ?? 60, 1), 240)
        let xy = value("--at")?.split(separator: ",").compactMap { Double($0) } ?? []
        point = xy.count == 2 ? CGPoint(x: xy[0], y: xy[1]) : nil
    }

    func run(_ app: AppController) {
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds) { NSApp.terminate(nil) }
        switch mode {
        case .idle: break
        case .draw: draw(app)
        case .type: type(app)
        case .still: still(app)
        case .hittest: hittest(app)
        case .fade: fade(app)
        case .icon: icon(app)
        case .relaunch: app.relaunch(arguments: ["-settings.v1", "<7b2277656c636f6d6564223a747275657d>"]) // {"welcomed":true},只在未沙盒的測試副本有效
        }
    }

    private func every(_ interval: Double, _ body: @escaping () -> Void) {
        activity = ProcessInfo.processInfo.beginActivity(options: .userInitiated, reason: "量測")
        let t = Timer(timeInterval: interval, repeats: true) { _ in body() }
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }

    /// 每 1.2 秒一筆,三種工具輪流,幾乎不間斷
    private func draw(_ app: AppController) {
        let origin = point ?? CGPoint(x: NSScreen.screens[0].frame.midX - 300, y: NSScreen.screens[0].frame.midY)
        guard let o = app.demoOverlays.overlay(at: origin) else { return }
        let local = CGPoint(x: origin.x - o.panel.frame.minX, y: origin.y - o.panel.frame.minY)
        let perStroke = Int(hz * 1.2)
        var n = 0
        every(1 / hz) {
            let i = n % perStroke, t = Double(i) / Double(perStroke)
            let p = CGPoint(x: local.x + 600 * t, y: local.y + sin(t * 12) * 90)
            if i == 0 {
                app.store.value.tool = PenTool.allCases[n / perStroke % 3]
                o.begin(at: p)
            } else if i == perStroke - 1 { o.end() } else { o.move(to: p) }
            n += 1
        }
    }

    /// 每秒 8 鍵,全部顯示模式(最耗的情況)
    private func type(_ app: AppController) {
        app.store.value.keyScope = .all
        let keys: [UInt16] = [0, 1, 2, 2, 2, 3, 36, 5, 4, 38, 51, 51, 40, 37]
        var n = 0
        every(1.0 / 8) {
            app.keyDown(keys[n % keys.count], n % 9 == 0 ? .command : [], false)
            n += 1
        }
    }

    /// 靜止的一支箭頭與按鍵列,用來查證擷取方式
    private func still(_ app: AppController) {
        app.store.value.holdSeconds = 10
        app.store.value.keyDwell = 10
        let p = point ?? CGPoint(x: NSScreen.screens[0].frame.midX, y: NSScreen.screens[0].frame.midY)
        guard let o = app.demoOverlays.overlay(at: p) else { return }
        let l = CGPoint(x: p.x - o.panel.frame.minX, y: p.y - o.panel.frame.minY)
        o.begin(at: l)
        o.move(to: CGPoint(x: l.x + 200, y: l.y + 80))
        o.end()
    }

    /// 選單列圖示是否真的排進選單列(剛啟動時系統還沒給位置)
    private func icon(_ app: AppController) {
        for t in [0.3, 1, 2, 3.5] {
            DispatchQueue.main.asyncAfter(deadline: .now() + t) {
                print(t, "秒:", app.demoStatusDescription)
                fflush(stdout)
            }
        }
    }

    /// 確認 Core Animation 淡出結束後,視窗與計時器都自己收掉
    private func fade(_ app: AppController) {
        let o = app.demoOverlays.overlay(at: NSScreen.screens[0].frame.origin)!
        o.begin(at: CGPoint(x: 300, y: 300)); o.move(to: CGPoint(x: 500, y: 400)); o.end()
        app.keyDown(36, [], false)
        print("開始:筆跡視窗 =", o.panel.shown, " 按鍵視窗 =", app.demoHUD.isVisible)
        DispatchQueue.main.asyncAfter(deadline: .now() + 3) {
            print("3 秒後(應全為 false):筆跡視窗 =", o.panel.shown, " 按鍵視窗 =", app.demoHUD.isVisible, " 安全輸入檢查 =", app.demoHUD.isWatching)
            NSApp.terminate(nil)
        }
    }

    /// 詢問視窗伺服器:某一點的點擊會落在哪個視窗(不送出任何點擊)
    private func hittest(_ app: AppController) {
        let p = point ?? CGPoint(x: NSScreen.screens[0].frame.midX, y: NSScreen.screens[0].frame.midY)
        guard let o = app.demoOverlays.overlay(at: p) else { return }
        func hit() -> Bool { NSWindow.windowNumber(at: p, belowWindowWithWindowNumber: 0) == o.panel.windowNumber }
        let front = NSWorkspace.shared.frontmostApplication?.processIdentifier
        func settle(_ then: @escaping () -> Void) { DispatchQueue.main.asyncAfter(deadline: .now() + 0.15, execute: then) }
        o.begin(at: CGPoint(x: p.x - o.panel.frame.minX - 50, y: p.y - o.panel.frame.minY))
        o.move(to: CGPoint(x: p.x - o.panel.frame.minX + 50, y: p.y - o.panel.frame.minY))
        settle {
            print("有筆跡、沒在畫圖:點擊落在覆蓋層 =", hit(), "(應為 false)")
            app.change { $0.toggle() }
            settle {
                print("畫圖模式:點擊落在覆蓋層 =", hit(), "(應為 true)")
                if let f = app.bar.frame {
                    print("畫圖模式:浮動工具列仍按得到 =", NSWindow.windowNumber(at: CGPoint(x: f.midX, y: f.midY), belowWindowWithWindowNumber: 0) != o.panel.windowNumber, "(應為 true)")
                }
                app.change { $0.exit() }
                settle {
                    print("離開畫圖模式:點擊落在覆蓋層 =", hit(), "(應為 false)")
                    print("選單列圖示位置 =", app.demoStatusFrame.map { "\($0)" } ?? "沒有", " 浮動工具列顯示 =", app.bar.isVisible)
                    print("前景 App 沒有改變 =", NSWorkspace.shared.frontmostApplication?.processIdentifier == front, " LivePen 為前景 =", NSApp.isActive)
                    app.demoOverlays.clear()
                    settle {
                        print("清除後覆蓋視窗已收起 =", !app.demoOverlays.anyVisible)
                        NSApp.terminate(nil)
                    }
                }
            }
        }
    }
}
