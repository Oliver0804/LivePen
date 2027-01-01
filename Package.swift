// swift-tools-version: 5.10
import PackageDescription

let package = Package(
    name: "LivePen",
    platforms: [.macOS(.v14)],
    targets: [
        // 全部邏輯與介面;App、測試與開發工具共用同一份程式
        .target(name: "LivePenKit"),
        .executableTarget(name: "LivePen", dependencies: ["LivePenKit"]),
        // 開發用:產生效果圖、量測效能、查證擷取方式。不會放進 .app
        .executableTarget(name: "LivePenLab", dependencies: ["LivePenKit"]),
        .testTarget(name: "LivePenKitTests", dependencies: ["LivePenKit"]),
    ]
)
