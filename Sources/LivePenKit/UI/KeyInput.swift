import AppKit
import Carbon

/// 把鍵碼翻成目前鍵盤配置的字元(注音等輸入法時用對應的英文配置)。
public final class KeyboardLayout {
    private var data: Data?
    private var observer: NSObjectProtocol?

    public init() {
        observer = DistributedNotificationCenter.default().addObserver(
            forName: NSNotification.Name(kTISNotifySelectedKeyboardInputSourceChanged as String), object: nil, queue: .main
        ) { [weak self] _ in self?.data = nil }
    }
    deinit { observer.map(DistributedNotificationCenter.default().removeObserver) }

    private func load() -> Data? {
        if let data { return data }
        guard let source = TISCopyCurrentASCIICapableKeyboardLayoutInputSource()?.takeRetainedValue(),
              let p = TISGetInputSourceProperty(source, kTISPropertyUnicodeKeyLayoutData) else { return nil }
        data = Unmanaged<CFData>.fromOpaque(p).takeUnretainedValue() as Data
        return data
    }

    public func translate(_ keyCode: UInt16, _ shift: Bool) -> String? {
        guard let data = load() else { return nil }
        return data.withUnsafeBytes { raw -> String? in
            guard let layout = raw.bindMemory(to: UCKeyboardLayout.self).baseAddress else { return nil }
            var dead: UInt32 = 0, length = 0
            var chars = [UniChar](repeating: 0, count: 4)
            let status = UCKeyTranslate(layout, keyCode, UInt16(kUCKeyActionDown), shift ? UInt32(shiftKey >> 8) : 0,
                                        UInt32(LMGetKbdType()), OptionBits(kUCKeyTranslateNoDeadKeysMask), &dead, 4, &length, &chars)
            return status == noErr && length > 0 ? String(utf16CodeUnits: chars, count: length) : nil
        }
    }
}

extension Mods {
    init(_ f: CGEventFlags) {
        self = []
        if f.contains(.maskControl) { insert(.control) }
        if f.contains(.maskAlternate) { insert(.option) }
        if f.contains(.maskCommand) { insert(.command) }
        if f.contains(.maskShift) { insert(.shift) }
        if f.contains(.maskSecondaryFn) { insert(.fn) }
        if f.contains(.maskAlphaShift) { insert(.capsLock) }
    }
    init(_ f: NSEvent.ModifierFlags) { self.init(CGEventFlags(rawValue: UInt64(f.rawValue))) }

    var carbon: UInt32 {
        UInt32((contains(.control) ? controlKey : 0) | (contains(.option) ? optionKey : 0)
            | (contains(.command) ? cmdKey : 0) | (contains(.shift) ? shiftKey : 0))
    }
    init(carbon m: Int) {
        self = []
        if m & controlKey != 0 { insert(.control) }
        if m & optionKey != 0 { insert(.option) }
        if m & cmdKey != 0 { insert(.command) }
        if m & shiftKey != 0 { insert(.shift) }
    }
}

/// 只聽不改的鍵盤監聽,只需要「輸入監控」權限。關閉鍵盤顯示時整個拆掉。
final class KeyTap {
    private var port: CFMachPort?
    private var source: CFRunLoopSource?
    private let handler: (_ keyCode: UInt16, _ mods: Mods, _ isRepeat: Bool) -> Void

    static var isAuthorized: Bool { CGPreflightListenEventAccess() }
    var isRunning: Bool { port != nil }

    init(handler: @escaping (UInt16, Mods, Bool) -> Void) { self.handler = handler }
    deinit { stop() }

    @discardableResult
    func start() -> Bool {
        if port != nil { return true }
        guard Self.isAuthorized else { return false } // 沒授權就不嘗試,避免系統自己跳視窗
        let callback: CGEventTapCallBack = { _, type, event, info in
            let tap = Unmanaged<KeyTap>.fromOpaque(info!).takeUnretainedValue()
            if type == .tapDisabledByTimeout || type == .tapDisabledByUserInput {
                if let port = tap.port { CGEvent.tapEnable(tap: port, enable: true) }
            } else if type == .keyDown {
                tap.handler(UInt16(event.getIntegerValueField(.keyboardEventKeycode)), Mods(event.flags),
                            event.getIntegerValueField(.keyboardEventAutorepeat) != 0)
            }
            return Unmanaged.passUnretained(event)
        }
        guard let p = CGEvent.tapCreate(tap: .cgSessionEventTap, place: .tailAppendEventTap, options: .listenOnly,
                                        eventsOfInterest: 1 << CGEventType.keyDown.rawValue, callback: callback,
                                        userInfo: Unmanaged.passUnretained(self).toOpaque()) else { return false }
        port = p
        source = CFMachPortCreateRunLoopSource(nil, p, 0)
        CFRunLoopAddSource(CFRunLoopGetMain(), source, .commonModes)
        return true
    }

    func stop() {
        if let source { CFRunLoopRemoveSource(CFRunLoopGetMain(), source, .commonModes) }
        if let port {
            CGEvent.tapEnable(tap: port, enable: false)
            CFMachPortInvalidate(port)
        }
        port = nil
        source = nil
    }
}

/// Carbon 全域快捷鍵:不需要任何權限,系統直接派送,平時零成本。
public final class HotkeyCenter {
    enum Event { case pressed(HotkeyAction), released(HotkeyAction), escape }
    private var refs: [UInt32: EventHotKeyRef] = [:]
    private var handlerRef: EventHandlerRef?
    private let handler: (Event) -> Void
    private static let signature: OSType = 0x4C50_454E // "LPEN"
    private static let escapeID: UInt32 = 1000

    init(handler: @escaping (Event) -> Void) {
        self.handler = handler
        var specs = [
            EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyPressed)),
            EventTypeSpec(eventClass: OSType(kEventClassKeyboard), eventKind: UInt32(kEventHotKeyReleased)),
        ]
        InstallEventHandler(GetEventDispatcherTarget(), { _, event, info in
            var id = EventHotKeyID()
            guard let event, let info,
                  GetEventParameter(event, EventParamName(kEventParamDirectObject), EventParamType(typeEventHotKeyID), nil,
                                    MemoryLayout<EventHotKeyID>.size, nil, &id) == noErr,
                  id.signature == HotkeyCenter.signature else { return OSStatus(eventNotHandledErr) }
            let center = Unmanaged<HotkeyCenter>.fromOpaque(info).takeUnretainedValue()
            let pressed = GetEventKind(event) == UInt32(kEventHotKeyPressed)
            if id.id == HotkeyCenter.escapeID {
                if pressed { center.handler(.escape) }
            } else if Int(id.id) < HotkeyAction.allCases.count {
                let action = HotkeyAction.allCases[Int(id.id)]
                center.handler(pressed ? .pressed(action) : .released(action))
            }
            return noErr
        }, 2, &specs, Unmanaged.passUnretained(self).toOpaque(), &handlerRef)
    }
    deinit {
        unregisterAll()
        if let handlerRef { RemoveEventHandler(handlerRef) }
    }

    /// 回傳系統拒絕註冊的項目
    func register(_ bindings: [HotkeyAction: KeyCombo]) -> Set<HotkeyAction> {
        unregisterAll()
        var failed: Set<HotkeyAction> = []
        for (i, action) in HotkeyAction.allCases.enumerated() {
            guard let combo = bindings[action] else { continue }
            if !add(UInt32(i), combo) { failed.insert(action) }
        }
        return failed
    }

    /// Esc 只在畫圖時攔截,平常完全不碰
    func setEscape(_ on: Bool) {
        if on, refs[Self.escapeID] == nil {
            _ = add(Self.escapeID, KeyCombo(keyCode: 53, mods: []))
        } else if !on, let ref = refs.removeValue(forKey: Self.escapeID) {
            UnregisterEventHotKey(ref)
        }
    }

    func unregisterAll() {
        refs.values.forEach { UnregisterEventHotKey($0) }
        refs.removeAll()
    }

    private func add(_ id: UInt32, _ combo: KeyCombo) -> Bool {
        var ref: EventHotKeyRef?
        let status = RegisterEventHotKey(UInt32(combo.keyCode), combo.mods.carbon, EventHotKeyID(signature: Self.signature, id: id),
                                         GetEventDispatcherTarget(), 0, &ref)
        guard status == noErr, let ref else { return false }
        refs[id] = ref
        return true
    }

    /// 目前系統啟用中的快捷鍵(唯讀查詢)
    public static func systemHotkeys() -> Set<KeyCombo> {
        var list: Unmanaged<CFArray>?
        guard CopySymbolicHotKeys(&list) == noErr, let items = list?.takeRetainedValue() as? [[String: Any]] else { return [] }
        return Set(items.compactMap { d in
            guard (d[kHISymbolicHotKeyEnabled as String] as? Bool) == true,
                  let code = d[kHISymbolicHotKeyCode as String] as? Int, code >= 0, code < 0xFFFF,
                  let mods = d[kHISymbolicHotKeyModifiers as String] as? Int else { return nil }
            return KeyCombo(keyCode: UInt16(code), mods: Mods(carbon: mods))
        })
    }
}
