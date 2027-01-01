#include "input.hpp"
#include <uiautomation.h>

namespace lp {

// ---- 鍵盤配置 ----

HKL foregroundLayout() { return GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), nullptr)); }

static std::string toUnicode(HKL layout, uint16_t vk, bool shift, bool altGr) {
    BYTE state[256]{};
    if (shift) state[VK_SHIFT] = state[VK_LSHIFT] = 0x80;
    if (altGr) state[VK_CONTROL] = state[VK_LCONTROL] = state[VK_MENU] = state[VK_RMENU] = 0x80;
    wchar_t buf[8]{};
    // 4：不改動系統的鍵盤狀態，否則會弄壞使用者正在輸入的組合字（Windows 10 1607 以上）
    int n = ToUnicodeEx(vk, MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout), state, buf, 8, 4, layout);
    if (n == -1) n = 1; // 組合用的符號鍵
    return n > 0 && buf[0] >= 32 ? utf8({buf, size_t(n)}) : std::string();
}

std::string translateKey(HKL layout, uint16_t vk, bool shift, bool altGr) {
    if (!shift && !altGr) {
        // 快捷鍵與鍵帽用英數字鍵名，俄文、希臘文等配置也看得懂
        if ((vk >= 'A' && vk <= 'Z')) {
            auto s = toUnicode(layout, vk, false, false);
            return s.size() == 1 ? s : std::string(1, char(vk + 32));
        }
        UINT c = MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) & 0x7FFFFFFF;
        if (c > 32 && vk > '9') return utf8(std::wstring(1, wchar_t(c)));
    }
    return toUnicode(layout, vk, shift, altGr);
}

static constexpr uint16_t charKeys[] = {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P', 'Q', 'R', 'S', 'T',
                                        'U', 'V', 'W', 'X', 'Y', 'Z', 0xBA, 0xBB, 0xBC, 0xBD, 0xBE, 0xBF, 0xC0, 0xDB, 0xDC, 0xDD, 0xDE, 0xDF, 0xE2};

bool layoutHasAltGr(HKL layout) {
    static std::map<HKL, bool> cache;
    auto i = cache.find(layout);
    if (i != cache.end()) return i->second;
    bool has = false;
    for (auto vk : charKeys) if (!toUnicode(layout, vk, false, true).empty()) { has = true; break; }
    return cache[layout] = has;
}

std::string altGrCharacter(uint16_t vk, bool shift) {
    HKL list[64];
    int n = GetKeyboardLayoutList(64, list);
    for (int i = 0; i < n; i++)
        if (auto s = toUnicode(list[i], vk, shift, true); !s.empty()) return s;
    return {};
}

// ---- KeyListener ----

bool KeyListener::start(HWND h) {
    if (running_) return true;
    RAWINPUTDEVICE d{1, 6, RIDEV_INPUTSINK, h}; // 一般桌面／鍵盤
    running_ = RegisterRawInputDevices(&d, 1, sizeof d);
    tracker_.reset(GetKeyState(VK_CAPITAL) & 1, GetKeyState(VK_NUMLOCK) & 1);
    return running_;
}
void KeyListener::stop() {
    if (!running_) return;
    RAWINPUTDEVICE d{1, 6, RIDEV_REMOVE, nullptr};
    RegisterRawInputDevices(&d, 1, sizeof d);
    running_ = false;
}
void KeyListener::onInput(LPARAM l) {
    RAWINPUT in;
    UINT n = sizeof in;
    if (!running_ || GetRawInputData(HRAWINPUT(l), RID_INPUT, &in, &n, sizeof(RAWINPUTHEADER)) == UINT(-1) || in.header.dwType != RIM_TYPEKEYBOARD) return;
    auto& k = in.data.keyboard;
    HKL layout = foregroundLayout();
    uint32_t time = uint32_t(GetMessageTime());
    RawKey raw{k.VKey, k.MakeCode, (k.Flags & RI_KEY_E0) != 0, (k.Flags & RI_KEY_E1) != 0, (k.Flags & RI_KEY_BREAK) != 0, time};
    auto p = tracker_.feed(raw, layoutHasAltGr(layout), [](uint16_t vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; });
    if (p) handler_(*p, layout, time);
}

// ---- FocusChecker ----

void FocusChecker::start(HWND h) {
    if (thread_) return;
    notify_ = h;
    quit_ = 0;
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    thread_ = CreateThread(nullptr, 256 * 1024, threadMain, this, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
}
void FocusChecker::stop() {
    if (!thread_) return;
    InterlockedExchange(&quit_, 1);
    SetEvent(wake_);
    // 對方軟體沒有回應時不無限等待；程式本來就要結束或暫停顯示
    if (WaitForSingleObject(thread_, 1500) == WAIT_OBJECT_0) { CloseHandle(wake_); CloseHandle(thread_); }
    thread_ = wake_ = nullptr;
}
void FocusChecker::request(uint32_t seq) {
    InterlockedExchange(&seq_, LONG(seq));
    if (wake_) SetEvent(wake_);
}
DWORD WINAPI FocusChecker::threadMain(void* self) { static_cast<FocusChecker*>(self)->run(); return 0; }

static std::string className(HWND h) {
    wchar_t b[128];
    return utf8({b, size_t(GetClassNameW(h, b, 128))});
}

/// 原生編輯框：直接看樣式，快又可靠。不是編輯框時沒有值。
static std::optional<Focus> checkNative(HWND h) {
    if (!h) return {};
    std::string c = className(h), lower = apps::identify(c);
    if (lower.find("edit") == std::string::npos) return {};
    if (GetWindowLongPtrW(h, GWL_STYLE) & ES_PASSWORD) return Focus::password;
    DWORD_PTR ch = 0;
    SetLastError(0);
    if (!SendMessageTimeoutW(h, EM_GETPASSWORDCHAR, 0, 0, SMTO_ABORTIFHUNG, 50, &ch)) return Focus::unknown;
    if (ch) return Focus::password;
    if (lower == "edit" || lower.rfind("richedit", 0) == 0 || lower.rfind("windowsforms10.edit", 0) == 0 || lower.rfind("windowsforms10.richedit", 0) == 0) return Focus::safe;
    return {};
}

static Focus checkAutomation(IUIAutomation* ui) {
    Com<IUIAutomationElement> e;
    if (!ui || FAILED(ui->GetFocusedElement(e.out())) || !e) return Focus::unknown;
    VARIANT v;
    VariantInit(&v);
    if (FAILED(e->GetCurrentPropertyValueEx(UIA_IsPasswordPropertyId, TRUE, &v))) return Focus::unknown;
    bool stated = v.vt == VT_BOOL, password = stated && v.boolVal != VARIANT_FALSE;
    VariantClear(&v);
    if (password) return Focus::password;
    // 只提供舊式無障礙介面的軟體
    if (SUCCEEDED(e->GetCurrentPropertyValueEx(UIA_LegacyIAccessibleStatePropertyId, TRUE, &v))) {
        bool isProtected = v.vt == VT_I4 && (v.lVal & 0x20000000 /* STATE_SYSTEM_PROTECTED */);
        VariantClear(&v);
        if (isProtected) return Focus::password;
    }
    if (!stated) return Focus::unspecified;
    // 瀏覽器剛開始提供無障礙資訊時，可能只回報整個頁面或視窗，不能據此認定安全
    CONTROLTYPEID type = 0;
    if (FAILED(e->get_CurrentControlType(&type))) return Focus::unknown;
    if (type == UIA_EditControlTypeId || type == UIA_ComboBoxControlTypeId || type == UIA_ButtonControlTypeId || type == UIA_ListItemControlTypeId || type == UIA_TreeItemControlTypeId ||
        type == UIA_DataItemControlTypeId || type == UIA_MenuItemControlTypeId || type == UIA_TabItemControlTypeId || type == UIA_CheckBoxControlTypeId) return Focus::safe;
    if (type == UIA_DocumentControlTypeId) {
        BSTR f = nullptr;
        bool web = true;
        if (SUCCEEDED(e->get_CurrentFrameworkId(&f)) && f) web = !wcscmp(f, L"Chrome") || !wcscmp(f, L"Gecko") || !wcscmp(f, L"InternetExplorer");
        SysFreeString(f);
        return web ? Focus::unspecified : Focus::safe;
    }
    return Focus::unspecified;
}

static Focus checkFocus(IUIAutomation* ui) {
    HWND fg = GetForegroundWindow();
    if (!fg) return Focus::unknown;
    if (isTerminalClass(className(fg))) return Focus::unspecified;
    GUITHREADINFO g{};
    g.cbSize = sizeof g;
    bool got = GetGUIThreadInfo(GetWindowThreadProcessId(fg, nullptr), &g);
    std::optional<Focus> r = got ? checkNative(g.hwndFocus) : std::nullopt;
    Focus f = r ? *r : checkAutomation(ui);
    // 查詢途中換了視窗，結果不算數
    return f != Focus::password && GetForegroundWindow() != fg ? Focus::unknown : f;
}

void FocusChecker::run() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        Com<IUIAutomation> ui;
        CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), ui.outVoid());
        if (!ui) CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), ui.outVoid());
        Com<IUIAutomation2> ui2;
        if (ui && SUCCEEDED(ui->QueryInterface(__uuidof(IUIAutomation2), ui2.outVoid())) && ui2) {
            ui2->put_ConnectionTimeout(250);
            ui2->put_TransactionTimeout(250);
            ui2->put_AutoSetFocus(FALSE);
        }
        HANDLE wake = wake_;
        while (WaitForSingleObject(wake, INFINITE) == WAIT_OBJECT_0 && !quit_) {
            auto* r = new Result{uint32_t(InterlockedCompareExchange(&seq_, 0, 0)), uint32_t(GetTickCount()), Focus::unknown};
            r->focus = checkFocus(ui.get());
            if (quit_ || !PostMessageW(notify_, message, 0, LPARAM(r))) delete r;
        }
    }
    CoUninitialize();
}

// ---- 快捷鍵 ----

static UINT winMods(Mods m) { return UINT((m & mod::ctrl ? MOD_CONTROL : 0) | (m & mod::alt ? MOD_ALT : 0) | (m & mod::shift ? MOD_SHIFT : 0) | (m & mod::win ? MOD_WIN : 0) | MOD_NOREPEAT); }

std::vector<Action> Hotkeys::registerAll(const Bindings& b) {
    bool esc = escape_;
    unregisterAll();
    std::vector<Action> failed;
    for (auto& [a, c] : b) {
        int id = int(a) + 1;
        if (RegisterHotKey(hwnd_, id, winMods(c.mods), c.vk)) ids_.push_back(id);
        else failed.push_back(a);
    }
    setEscape(esc);
    return failed;
}
void Hotkeys::unregisterAll() {
    for (int id : ids_) UnregisterHotKey(hwnd_, id);
    ids_.clear();
    setEscape(false);
}
void Hotkeys::setEscape(bool on) {
    if (on == escape_) return;
    if (on) escape_ = RegisterHotKey(hwnd_, escapeId, MOD_NOREPEAT, VK_ESCAPE);
    else { UnregisterHotKey(hwnd_, escapeId); escape_ = false; }
}

bool comboIsDown(const KeyCombo& c, bool modsOnly) {
    auto d = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
    return (modsOnly || d(c.vk)) && (!(c.mods & mod::ctrl) || d(VK_CONTROL)) && (!(c.mods & mod::alt) || d(VK_MENU)) && (!(c.mods & mod::shift) || d(VK_SHIFT)) &&
           (!(c.mods & mod::win) || d(VK_LWIN) || d(VK_RWIN));
}

} // namespace lp
