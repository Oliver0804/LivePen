#include "win.hpp"
#include <shellscalingapi.h>

namespace lp {

std::wstring wide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}
std::string utf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string s(size_t(n), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), n, nullptr, nullptr);
    return s;
}
double now() {
    static const double freq = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return double(f.QuadPart); }();
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return double(c.QuadPart) / freq;
}

// ---- Window ----

LRESULT CALLBACK Window::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCCREATE) {
        auto* self = static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->hwnd_ = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, LONG_PTR(self));
    }
    auto* self = reinterpret_cast<Window*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    return self ? self->handle(m, w, l) : DefWindowProcW(h, m, w, l);
}

bool Window::create(const wchar_t* cls, const wchar_t* title, DWORD ex, DWORD style, const RECT& r, HWND parent) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    if (!GetClassInfoExW(inst, cls, &wc)) {
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.lpszClassName = cls;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        wc.hbrBackground = nullptr;
        RegisterClassExW(&wc);
    }
    return CreateWindowExW(ex, cls, title, style, r.left, r.top, r.right - r.left, r.bottom - r.top, parent, nullptr, inst, this) != nullptr;
}

// ---- Timers ----

UINT_PTR Timers::after(double seconds, std::function<void()> f) {
    UINT_PTR id = next_++;
    map_[id] = std::move(f);
    UINT ms = UINT(std::max(seconds * 1000, 1.0));
    // 允許系統把喚醒合併在一起，較省電
    SetCoalescableTimer(hwnd_, id, ms, nullptr, ms >= 200 ? 32 : TIMERV_DEFAULT_COALESCING);
    return id;
}
void Timers::cancel(UINT_PTR& id) {
    if (!id) return;
    KillTimer(hwnd_, id);
    map_.erase(id);
    id = 0;
}
void Timers::fire(UINT_PTR id) {
    KillTimer(hwnd_, id);
    auto i = map_.find(id);
    if (i == map_.end()) return;
    auto f = std::move(i->second);
    map_.erase(i);
    f();
}
Timers& timers() { static Timers t; return t; }

// ---- 螢幕 ----

static Screen describe(HMONITOR m) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(m, &mi);
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(m, MDT_EFFECTIVE_DPI, &dx, &dy);
    Screen s{m, toRect(mi.rcMonitor), toRect(mi.rcWork), dx / 96.0, (mi.dwFlags & MONITORINFOF_PRIMARY) != 0, utf8(mi.szDevice), {}};
    DISPLAY_DEVICEW d{};
    d.cb = sizeof d;
    // 裝置介面路徑在重新開機後仍相同，不像 \\.\DISPLAY1 會換
    if (EnumDisplayDevicesW(mi.szDevice, 0, &d, EDD_GET_DEVICE_INTERFACE_NAME) && d.DeviceID[0]) s.id = utf8(d.DeviceID);
    return s;
}

std::vector<Screen> screens() {
    std::vector<Screen> v;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM p) -> BOOL {
        reinterpret_cast<std::vector<Screen>*>(p)->push_back(describe(m));
        return TRUE;
    }, LPARAM(&v));
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.primary > b.primary; });
    for (size_t i = 0; i < v.size(); i++)
        v[i].name = L"螢幕 " + std::to_wstring(i + 1) + L"（" + std::to_wstring(int(v[i].frame.w)) + L"×" + std::to_wstring(int(v[i].frame.h)) + L"）";
    return v;
}
Screen screenAt(POINT p) { return describe(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST)); }

void setPassThrough(HWND h, DWORD base, bool on) {
    SetWindowLongPtrW(h, GWL_EXSTYLE, LONG_PTR(base | (on ? passThroughExStyle : 0)));
    if (on) SetLayeredWindowAttributes(h, 0, 255, LWA_ALPHA); // 沒設定過屬性的 layered 視窗可能不會顯示
    SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

void markNotFullscreen(HWND h) { SetPropW(h, L"NonRudeHWND", HANDLE(TRUE)); }

// ---- 程式 ----

std::wstring exePath() {
    std::wstring s(32768, 0);
    s.resize(GetModuleFileNameW(nullptr, s.data(), DWORD(s.size())));
    return s;
}

std::string processPath(DWORD pid) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return {};
    wchar_t buf[2048];
    DWORD n = 2048;
    bool ok = QueryFullProcessImageNameW(p, 0, buf, &n);
    CloseHandle(p);
    return ok ? utf8({buf, n}) : std::string();
}

std::string appIdOf(HWND h) {
    DWORD pid = 0;
    if (!h || !GetWindowThreadProcessId(h, &pid)) return {};
    std::string id = apps::identify(processPath(pid));
    if (id == "applicationframehost.exe") {
        struct Ctx { DWORD frame, inner; } c{pid, 0};
        EnumChildWindows(h, [](HWND w, LPARAM p) -> BOOL {
            auto& c = *reinterpret_cast<Ctx*>(p);
            DWORD id = 0;
            GetWindowThreadProcessId(w, &id);
            if (id == c.frame) return TRUE;
            c.inner = id;
            return FALSE;
        }, LPARAM(&c));
        if (c.inner) id = apps::identify(processPath(c.inner));
    }
    return id;
}

std::wstring describeExe(const std::string& path) {
    std::wstring w = wide(path);
    DWORD ignored, n = GetFileVersionInfoSizeW(w.c_str(), &ignored);
    std::vector<char> data(n);
    if (n && GetFileVersionInfoW(w.c_str(), 0, n, data.data())) {
        struct { WORD lang, page; }* tr;
        UINT len;
        if (VerQueryValueW(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&tr), &len) && len >= 4) {
            wchar_t key[64];
            wsprintfW(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", tr->lang, tr->page);
            wchar_t* s;
            if (VerQueryValueW(data.data(), key, reinterpret_cast<void**>(&s), &len) && len > 1 && *s) return s;
        }
    }
    return wide(apps::identify(path));
}

static DWORD integrity(HANDLE process, bool& denied) {
    HANDLE t;
    denied = false;
    if (!OpenProcessToken(process, TOKEN_QUERY, &t)) { denied = GetLastError() == ERROR_ACCESS_DENIED; return 0; }
    alignas(TOKEN_MANDATORY_LABEL) char buf[128];
    DWORD n = 0, level = 0;
    if (GetTokenInformation(t, TokenIntegrityLevel, buf, sizeof buf, &n)) {
        PSID sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buf)->Label.Sid;
        level = *GetSidSubAuthority(sid, DWORD(*GetSidSubAuthorityCount(sid) - 1));
    }
    CloseHandle(t);
    return level;
}

bool isElevatedAboveUs(HWND h) {
    DWORD pid = 0;
    if (!h || !GetWindowThreadProcessId(h, &pid)) return false;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return GetLastError() == ERROR_ACCESS_DENIED;
    bool denied, ignored;
    DWORD theirs = integrity(p, denied);
    CloseHandle(p);
    return denied || theirs > integrity(GetCurrentProcess(), ignored);
}

} // namespace lp
