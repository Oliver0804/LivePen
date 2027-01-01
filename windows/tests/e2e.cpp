// 端對端測試：啟動真正的 LivePen.exe，用模擬的鍵盤滑鼠操作它，再從外部觀察視窗。
// 會送出鍵盤滑鼠事件，只能在沒有人使用的環境執行（CI 的 Windows，或沒有畫面輸出的 Wine）。必須明確加上 --inject。

#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <commctrl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <string>

static int failures = 0;
static void check(bool ok, const char* what) { printf("%s %s\n", ok ? "通過" : "失敗", what); fflush(stdout); if (!ok) failures++; }

static HWND clickTarget = nullptr; // 計算這個視窗真正收到幾次點擊
static int clicks = 0;

static void pump(DWORD ms) {
    DWORD end = GetTickCount() + ms;
    MSG m;
    for (;;) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { if (m.message == WM_LBUTTONDOWN && m.hwnd == clickTarget) clicks++; TranslateMessage(&m); DispatchMessageW(&m); }
        int left = int(end - GetTickCount());
        if (left <= 0) return;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, DWORD(left), QS_ALLINPUT);
    }
}
template <class F> static bool until(DWORD ms, F f) {
    for (DWORD t = GetTickCount(); GetTickCount() - t < ms; pump(20)) if (f()) return true;
    return f();
}
static void key(WORD vk, bool up) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    i.ki.wScan = WORD(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    i.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | (vk >= VK_PRIOR && vk <= VK_DOWN ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &i, sizeof i);
    pump(15);
}
static void chord(std::initializer_list<WORD> keys) {
    for (WORD k : keys) key(k, false);
    for (auto i = keys.end(); i != keys.begin();) key(*--i, true);
}
static void mouse(int x, int y, DWORD flags) {
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi.dx = MulDiv(x, 65536, GetSystemMetrics(SM_CXSCREEN)) + 1;
    i.mi.dy = MulDiv(y, 65536, GetSystemMetrics(SM_CYSCREEN)) + 1;
    i.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | flags;
    SendInput(1, &i, sizeof i);
    pump(15);
}
static bool visible(const wchar_t* cls) { HWND h = FindWindowW(cls, nullptr); return h && IsWindowVisible(h); }
static bool capturing() { HWND h = FindWindowW(L"LivePen.Overlay", nullptr); return h && IsWindowVisible(h) && !(GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TRANSPARENT); }

/// 從螢幕畫面數接近純紅的像素
static int redPixels(RECT r) {
    HDC s = GetDC(nullptr), dc = CreateCompatibleDC(s);
    int w = r.right - r.left, h = r.bottom - r.top;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    DWORD* bits = nullptr;
    HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0);
    HGDIOBJ old = SelectObject(dc, b);
    BitBlt(dc, 0, 0, w, h, s, r.left, r.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    int n = 0;
    for (int i = 0; i < w * h; i++) if (GetBValue(bits[i]) > 220 && GetGValue(bits[i]) < 110 && GetRValue(bits[i]) < 110) n++; // DIB 是 BGR 順序
    SelectObject(dc, old);
    DeleteObject(b);
    DeleteDC(dc);
    ReleaseDC(nullptr, s);
    return n;
}

static std::wstring shotDir;
/// 把整個螢幕存成 BMP，供人檢視
static void shot(const wchar_t* name) {
    if (shotDir.empty()) return;
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    HDC s = GetDC(nullptr), dc = CreateCompatibleDC(s);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, b);
    BitBlt(dc, 0, 0, w, h, s, 0, 0, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    BITMAPFILEHEADER f{0x4D42, DWORD(54 + w * h * 4), 0, 0, 54};
    if (FILE* out = _wfopen((shotDir + L"\\screen-" + name + L".bmp").c_str(), L"wb")) {
        fwrite(&f, sizeof f, 1, out);
        fwrite(&bi.bmiHeader, 40, 1, out);
        fwrite(bits, size_t(w) * h * 4, 1, out);
        fclose(out);
    }
    SelectObject(dc, old);
    DeleteObject(b);
    DeleteDC(dc);
    ReleaseDC(nullptr, s);
}
static COLORREF screenPixel(int x, int y) { HDC s = GetDC(nullptr); COLORREF c = GetPixel(s, x, y); ReleaseDC(nullptr, s); return c; }

/// 真實瀏覽器的密碼欄：一般欄位要顯示快捷鍵，密碼欄要完全不顯示
static void browser(const std::string& n, const wchar_t* relative) {
    std::wstring label(n.begin(), n.end());
    wchar_t exe[1024] = L"", temp[1024];
    for (const wchar_t* base : {L"%ProgramFiles%\\", L"%ProgramFiles(x86)%\\"}) {
        ExpandEnvironmentStringsW((std::wstring(base) + relative).c_str(), exe, 1024);
        if (GetFileAttributesW(exe) != INVALID_FILE_ATTRIBUTES) break;
        *exe = 0;
    }
    if (!*exe) { printf("略過 %s 的密碼欄（沒有安裝）\n", n.c_str()); return; }
    GetTempPathW(1024, temp);
    std::wstring dir = std::wstring(temp) + L"livepen-e2e-" + label, page = dir + L".html";
    if (FILE* f = _wfopen(page.c_str(), L"wb")) {
        fputs("<!doctype html><title>LivePenTest</title><input id=a autofocus><input id=b type=password>"
              "<script>setInterval(()=>document.title='LivePenTest-'+(document.hasFocus()?document.activeElement.id:'none'),50)</script>", f);
        fclose(f);
    }
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --no-first-run --no-default-browser-check --disable-sync --user-data-dir=\"" + dir + L"\" --window-position=50,50 --window-size=600,400 \"--app=file:///" + page + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION p{};
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
    limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit);
    CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, nullptr, &si, &p);
    AssignProcessToJobObject(job, p.hProcess);
    ResumeThread(p.hThread);
    auto focused = [](const wchar_t* id) { wchar_t t[128] = L""; GetWindowTextW(GetForegroundWindow(), t, 128); return wcsstr(t, (std::wstring(L"LivePenTest-") + id).c_str()) != nullptr; };
    static HWND found;
    bool ready = until(40000, [&] {
        if (focused(L"a")) return true;
        found = nullptr;
        EnumWindows([](HWND h, LPARAM) -> BOOL { wchar_t t[128] = L""; GetWindowTextW(h, t, 128); if (IsWindowVisible(h) && wcsstr(t, L"LivePenTest")) found = h; return !found; }, 0);
        if (found) SetForegroundWindow(found);
        return false;
    });
    if (!ready) printf("略過 %s 的密碼欄（瀏覽器沒有就緒）\n", n.c_str());
    else {
        pump(1500);
        auto keys = [] { return visible(L"LivePen.Keys"); };
        // 無障礙樹第一次查詢時才建立，前幾次允許不顯示
        bool shown = false;
        int tries = 0;
        DWORD began = GetTickCount();
        for (; tries < 20 && !shown; tries++) { chord({VK_CONTROL, 'C'}); shown = until(1000, keys); }
        printf("  %s：第 %d 次按下才顯示，%lu 毫秒\n", n.c_str(), tries, GetTickCount() - began);
        check(shown, (n + "：一般欄位會顯示 Ctrl+C").c_str());
        bool moved = false;
        for (int i = 0; i < 5 && !moved && focused(L"a"); i++) { chord({VK_TAB}); moved = until(2000, [&] { return focused(L"b"); }); }
        check(moved, (n + "：焦點移到密碼欄").c_str());
        check(until(1000, [&] { return !keys(); }), (n + "：移到密碼欄後畫面清空").c_str());
        bool leaked = false;
        for (int i = 0; i < 10 && moved; i++) { if (i % 2) chord({VK_CONTROL, 'C'}); else chord({VK_BACK}); leaked |= until(300, keys); }
        check(moved && !leaked && focused(L"b"), (n + "：密碼欄內連按 10 次都不顯示").c_str());
        shot((L"browser-" + label).c_str());
    }
    TerminateProcess(p.hProcess, 0);
    CloseHandle(job);
    pump(1000);
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    if (argc == 2 && !strcmp(argv[1], "--settle")) { // 新開機的桌面可能自己打開開始功能表，先關掉並等它安定
        int calm = 0;
        for (int i = 0; i < 40 && calm < 6; i++) {
            wchar_t cls[64] = L"";
            GetClassNameW(WindowFromPoint({GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2}), cls, 64);
            printf("畫面中央的視窗：%ls\n", cls);
            if (wcsstr(cls, L"CoreWindow")) { calm = 0; chord({VK_ESCAPE}); } else calm++;
            pump(1000);
        }
        return calm < 6;
    }
    if (argc < 3 || strcmp(argv[1], "--inject")) { printf("用法：e2e --inject <LivePen.exe>（會送出鍵盤滑鼠事件）\n"); return 2; }
    bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    wchar_t path[1024], again[1024];
    MultiByteToWideChar(CP_ACP, 0, argv[2], -1, path, 1024);
    wcscpy(again, path);
    if (argc > 3) { wchar_t d[1024]; MultiByteToWideChar(CP_ACP, 0, argv[3], -1, d, 1024); shotDir = d; }
    wchar_t saved[1024];
    ExpandEnvironmentStringsW(L"%LOCALAPPDATA%\\LivePen\\settings.json", saved, 1024);
    bool fresh = GetFileAttributesW(saved) == INVALID_FILE_ATTRIBUTES;
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION p{}, second{};
    if (!CreateProcessW(nullptr, path, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &p)) { printf("無法啟動\n"); return 1; }
    DWORD launched = GetTickCount();
    HWND welcome = nullptr;
    // 忙碌的電腦啟動較慢，等到真的就緒才往下，不靠固定秒數
    until(20000, [&] {
        welcome = FindWindowW(L"#32770", L"歡迎使用 LivePen 直播畫筆");
        return fresh ? welcome && IsWindowVisible(welcome) : visible(L"LivePen.Bar");
    });
    printf("  啟動花了 %lu 毫秒\n", GetTickCount() - launched);
    if (fresh) check(welcome != nullptr, "第一次啟動顯示說明");
    else check(!welcome, "已有設定檔時不再顯示說明");
    pump(300);
    shot(L"welcome");
    if (welcome) {
        PostMessageW(welcome, WM_CLOSE, 0, 0);
        check(until(5000, [&] { return !IsWindow(welcome); }), "說明視窗可以關閉");
    }
    pump(500);
    check(FindWindowW(L"LivePen.Main", nullptr) && visible(L"LivePen.Bar"), "啟動完成，工具列出現");
    if (FindWindowW(L"Shell_TrayWnd", nullptr)) {
        NOTIFYICONIDENTIFIER id{};
        id.cbSize = sizeof id;
        id.hWnd = FindWindowW(L"LivePen.Main", nullptr);
        id.uID = 1;
        RECT r;
        check(SUCCEEDED(Shell_NotifyIconGetRect(&id, &r)), "系統匣有 LivePen 圖示");
    } else printf("略過 系統匣圖示（沒有工作列）\n");

    HWND w = CreateWindowExW(0, L"STATIC", L"LivePen 測試", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 100, 100, 500, 300, nullptr, nullptr, nullptr, nullptr);
    HWND plain = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE, 10, 10, 200, 24, w, nullptr, nullptr, nullptr);
    HWND secret = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_PASSWORD, 10, 50, 200, 24, w, nullptr, nullptr, nullptr);
    HWND button = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE, 10, 90, 400, 150, w, nullptr, nullptr, nullptr);
    SetForegroundWindow(w);
    SetFocus(plain);
    pump(500);
    check(GetForegroundWindow() == w, "測試視窗在最前面");

    // 工具列：移開就縮成把手，碰到把手就展開
    auto barWidth = [] { RECT r{}; GetWindowRect(FindWindowW(L"LivePen.Bar", nullptr), &r); return r.right - r.left; };
    mouse(300, 650, 0);
    check(until(6000, [&] { return barWidth() < 30; }), "滑鼠不在時工具列縮成把手");
    RECT strip{};
    GetWindowRect(FindWindowW(L"LivePen.Bar", nullptr), &strip);
    mouse((strip.left + strip.right) / 2, (strip.top + strip.bottom) / 2, 0);
    check(until(2000, [&] { return barWidth() > 40; }), "滑鼠碰到把手，工具列展開");
    pump(300);
    shot(L"toolbar");
    check(GetForegroundWindow() == w, "操作工具列不搶焦點");
    mouse(300, 650, 0);
    until(6000, [&] { return barWidth() < 30; });

    // 第一次進入要建立繪圖資源，最慢。滑鼠一被接管，Esc 就必須有用
    DWORD began = GetTickCount();
    chord({VK_CONTROL, VK_MENU, VK_F2});
    check(until(15000, capturing), "第一次進入畫圖模式");
    printf("  第一次進入花了 %lu 毫秒\n", GetTickCount() - began);
    bool escaped = true;
    for (int i = 0; i < 6 && escaped; i++) {
        if (i) { chord({VK_CONTROL, VK_MENU, VK_F2}); escaped = until(1500, capturing); }
        chord({VK_ESCAPE});
        escaped = escaped && until(1000, [] { return !capturing(); });
    }
    check(escaped, "一進入就按 Esc，連續 6 次都能離開");

    // 畫圖
    chord({VK_CONTROL, VK_MENU, VK_F2});
    check(until(1500, capturing), "Ctrl+Alt+F2 進入畫圖模式");
    check(GetForegroundWindow() == w, "進入畫圖模式不搶焦點");
    RECT area{620, 430, 900, 620};
    int before = redPixels(area);
    COLORREF background = screenPixel(740, 530);
    mouse(640, 450, 0);
    mouse(640, 450, MOUSEEVENTF_LEFTDOWN);
    for (int i = 1; i <= 10; i++) mouse(640 + i * 20, 450 + i * 16, 0);
    mouse(840, 610, MOUSEEVENTF_LEFTUP);
    DWORD released = GetTickCount();
    pump(100);
    int drawn = redPixels(area);
    COLORREF line = screenPixel(740, 530);
    shot(L"drawing");
    if (wine) printf("略過 螢幕上真的看得到箭頭（Wine 沒有畫面輸出）\n");
    else { printf("  箭頭區域的紅色像素：畫之前 %d，畫之後 %d\n", before, drawn); check(drawn > before + 500, "螢幕上真的看得到箭頭"); }
    chord({VK_ESCAPE});
    check(until(1000, [] { return !capturing(); }), "Esc 離開畫圖模式");
    check(GetForegroundWindow() == w, "畫完後焦點仍在原本的軟體");
    // 筆跡還在螢幕上時，點擊要落到底下的按鈕
    clicks = 0;
    clickTarget = button;
    mouse(300, 280, 0);
    mouse(300, 280, MOUSEEVENTF_LEFTDOWN);
    mouse(300, 280, MOUSEEVENTF_LEFTUP);
    check(until(500, [] { return clicks == 1; }) && visible(L"LivePen.Overlay"), "筆跡還在時，點擊穿透到底下的軟體");
    SetFocus(plain);
    // 沿途取樣同一點，確認是漸漸變淡而不是突然消失
    int steps = 0;
    COLORREF last = line;
    bool closed = until(4000, [&] {
        COLORREF c = screenPixel(740, 530);
        if (c != last && c != background) steps++;
        last = c;
        return !visible(L"LivePen.Overlay");
    });
    check(closed, "筆跡淡出後覆蓋層收起");
    printf("  放開後 %lu 毫秒收起，淡出途中看到 %d 種中間顏色\n", GetTickCount() - released, steps);
    if (!wine) {
        check(steps >= 5, "螢幕上看得到逐漸淡出");
        pump(100);
        int after = redPixels(area);
        check(std::abs(after - before) < 20 && screenPixel(740, 530) == background, "淡出後螢幕恢復");
        shot(L"after-fade");
    }

    // 按住才能畫
    key(VK_CONTROL, false); key(VK_MENU, false); key(VK_F1, false);
    check(until(1000, capturing), "按住 Ctrl+Alt+F1 可以畫");
    pump(400);
    check(capturing(), "持續按住時維持畫圖");
    key(VK_F1, true); key(VK_MENU, true); key(VK_CONTROL, true);
    check(until(1000, [] { return !capturing(); }), "放開就離開");

    // 按鍵顯示
    SetForegroundWindow(w);
    SetFocus(plain);
    pump(1200);
    key('A', false); key('A', true);
    pump(600);
    check(!visible(L"LivePen.Keys"), "一般打字不顯示");
    chord({VK_CONTROL, 'C'});
    check(until(1500, [] { return visible(L"LivePen.Keys"); }), "Ctrl+C 會顯示");
    pump(200);
    shot(L"keys");
    SetFocus(secret);
    check(until(700, [] { return !visible(L"LivePen.Keys"); }), "焦點移到密碼欄，畫面上的按鍵立刻清掉");
    chord({VK_CONTROL, 'C'});
    chord({VK_BACK});
    pump(600);
    check(!visible(L"LivePen.Keys"), "密碼欄內完全不顯示");
    SetFocus(plain);
    pump(700);
    chord({VK_F8});
    check(until(1500, [] { return visible(L"LivePen.Keys"); }), "離開密碼欄後恢復");
    check(until(4000, [] { return !visible(L"LivePen.Keys"); }), "停手後淡出並收起");

    // 全部隱藏
    chord({VK_CONTROL, VK_MENU, VK_F9});
    check(until(1000, [] { return !visible(L"LivePen.Bar"); }), "Ctrl+Alt+F9 全部隱藏");
    chord({VK_CONTROL, 'C'});
    pump(600);
    check(!visible(L"LivePen.Keys"), "隱藏期間不顯示按鍵");
    chord({VK_CONTROL, VK_MENU, VK_F9});
    check(until(1000, [] { return visible(L"LivePen.Bar"); }), "再按一次恢復");

    // 重複開啟
    CreateProcessW(nullptr, again, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &second);
    DWORD code = 99;
    WaitForSingleObject(second.hProcess, 5000);
    GetExitCodeProcess(second.hProcess, &code);
    check(code == 0 && until(2000, [] { return visible(L"LivePen.Settings"); }), "再開一次只會叫出設定視窗");
    if (HWND s = FindWindowW(L"LivePen.Settings", nullptr)) {
        HWND tabs = FindWindowExW(s, nullptr, WC_TABCONTROLW, nullptr);
        for (int i = 0; i < 5; i++) {
            DWORD_PTR ignored;
            SendMessageTimeoutW(tabs, TCM_SETCURFOCUS, WPARAM(i), 0, 0, 2000, &ignored);
            pump(400);
            shot((L"settings-" + std::to_wstring(i)).c_str());
        }
        PostMessageW(s, WM_CLOSE, 0, 0);
        check(until(2000, [&] { return !IsWindow(s); }), "設定視窗可以關閉");
    }

    if (!wine) {
        browser("Edge", L"Microsoft\\Edge\\Application\\msedge.exe");
        browser("Chrome", L"Google\\Chrome\\Application\\chrome.exe");
    }

    // 閒置
    pump(3000);
    auto cpu = [&] { FILETIME a, b, k, u; GetProcessTimes(p.hProcess, &a, &b, &k, &u); return ((ULONGLONG(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (ULONGLONG(u.dwHighDateTime) << 32 | u.dwLowDateTime)) / 1e7; };
    double c0 = cpu();
    pump(10000);
    double idle = (cpu() - c0) / 10 * 100;
    PROCESS_MEMORY_COUNTERS_EX m{};
    GetProcessMemoryInfo(p.hProcess, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
    printf("  閒置 10 秒：CPU %.2f%%（單核心 100%%），私有記憶體 %.1f MB\n", idle, double(m.PrivateUsage) / 1048576);
    check(idle < 0.5, "閒置 CPU 低於 0.5%");

    PostMessageW(FindWindowW(L"LivePen.Main", nullptr), WM_CLOSE, 0, 0);
    bool ended = WaitForSingleObject(p.hProcess, 5000) == WAIT_OBJECT_0;
    GetExitCodeProcess(p.hProcess, &code);
    check(ended && code == 0, "正常結束");
    if (!ended) TerminateProcess(p.hProcess, 1);
    printf("%d 項失敗\n", failures);
    return failures != 0;
}
