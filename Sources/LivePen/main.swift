import AppKit
import LivePenKit

let demo = Demo(arguments: CommandLine.arguments)
let app = NSApplication.shared
app.setActivationPolicy(.accessory)
let controller = AppController(store: SettingsStore(defaults: demo == nil ? .standard : nil), demo: demo)
app.delegate = controller
app.run()
