import AppKit

/// 設定視窗裡的即時預覽:只在設定改變時重畫一次,沒有動畫也沒有計時器。
final class PreviewView: NSView {
    private let drawing: (CGContext, CGRect, CGFloat) -> Void
    init(height: CGFloat, _ drawing: @escaping (CGContext, CGRect, CGFloat) -> Void) {
        self.drawing = drawing
        super.init(frame: .zero)
        translatesAutoresizingMaskIntoConstraints = false
        widthAnchor.constraint(equalToConstant: 500).isActive = true
        heightAnchor.constraint(equalToConstant: height).isActive = true
        setAccessibilityLabel("預覽")
    }
    required init?(coder: NSCoder) { fatalError("不使用 nib") }

    override func draw(_ dirtyRect: NSRect) {
        guard let c = NSGraphicsContext.current?.cgContext else { return }
        c.addPath(CGPath(roundedRect: bounds, cornerWidth: 10, cornerHeight: 10, transform: nil))
        c.clip()
        // 左淺右深,一眼看出兩種背景上的效果
        c.setFillColor(CGColor(gray: 0.96, alpha: 1))
        c.fill(bounds)
        c.setFillColor(CGColor(gray: 0.13, alpha: 1))
        c.fill(CGRect(x: bounds.midX, y: 0, width: bounds.width / 2, height: bounds.height))
        drawing(c, bounds, window?.backingScaleFactor ?? 2)
    }

    static func pen(_ settings: @escaping () -> Settings) -> PreviewView {
        PreviewView(height: 104) { c, r, scale in
            let s = settings()
            for x in [r.minX, r.midX] {
                let a = CGPoint(x: x + 36, y: 30), b = CGPoint(x: x + r.width / 2 - 40, y: r.height - 28)
                let stroke = Stroke(tool: s.tool, color: s.color, width: s.lineWidth, scale: scale, at: a)
                if s.tool == .freehand {
                    for i in 1...60 {
                        let t = Double(i) / 60
                        stroke.move(to: CGPoint(x: a.x + (b.x - a.x) * t, y: r.midY + sin(t * 10) * 22))
                    }
                } else { stroke.move(to: b) }
                stroke.root.render(in: c)
            }
        }
    }

    static func keys(_ settings: @escaping () -> Settings) -> PreviewView {
        PreviewView(height: 104) { c, r, scale in
            let s = settings()
            let size = min(s.keyFontSize, 44) // 預覽區有限,太大時縮到放得下
            let row = KeyRowLayer()
            row.bounds = CGRect(x: 0, y: 0, width: r.width - 32, height: size * 1.9)
            var history = KeyHistory()
            for key in s.keyScope == .all ? ["⌘C", "h", "i", "→", "→"] : ["⌘C", "⌘⇧S", "→", "→"] {
                let change = history.push(key, at: 0, dwell: 1)
                row.update(history.entries, change: change, fontSize: size, scale: scale, position: s.keyPosition)
            }
            c.translateBy(x: 16, y: (r.height - size * 1.75) / 2)
            row.render(in: c)
        }
    }
}
