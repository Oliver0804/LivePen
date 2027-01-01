/// 畫圖／隱藏的狀態機。只有 isDrawing 時覆蓋視窗才會接收滑鼠。
public struct DrawState: Equatable {
    public private(set) var toggled = false
    public private(set) var holding = false
    public private(set) var hidden = false
    public init() {}

    public var isDrawing: Bool { !hidden && (toggled || holding) }

    public mutating func toggle() { if !hidden { toggled.toggle() } }
    public mutating func holdBegan() { if !hidden { holding = true } }
    public mutating func holdEnded() { holding = false }
    public mutating func exit() { toggled = false; holding = false }
    public mutating func toggleHidden() { exit(); hidden.toggle() }
}
