// 需要 Windows（或 Wine）的檢查工具。不註冊快捷鍵、不監聽真實鍵盤，也不送出任何滑鼠或鍵盤事件。
//   livepen-lab selftest          自我檢查
//   livepen-lab drawtest          只檢查繪圖，不開任何視窗
//   livepen-lab render <資料夾>   把圖示、預覽、工具列存成 BMP，不開任何視窗
//   livepen-lab pages <資料夾>    開啟設定視窗並把每一頁存成 BMP
//   livepen-lab measure           量測閒置、畫圖、打字時的 CPU 與記憶體（會在螢幕上顯示）
#include "../src/app/app.hpp"
#include "../src/app/settings_window.hpp"
#include <cstdio>
#include <commctrl.h>
#include <psapi.h>
using namespace lp;

static int failures = 0, skipped = 0;
static void check(bool ok, const char* what) { printf("%s %s\n", ok ? "通過" : "失敗", what); if (!ok) failures++; fflush(stdout); }
static void skip(const char* what) { printf("略過 %s\n", what); skipped++; }

static void pump(double seconds) {
    double end = now() + seconds;
    MSG m;
    while (now() < end) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, DWORD(std::max(1.0, (end - now()) * 1000)), QS_ALLINPUT);
    }
}

static uint32_t pixel(HBITMAP b, int x, int y) {
    DIBSECTION d{};
    GetObjectW(b, sizeof d, &d);
    return static_cast<uint32_t*>(d.dsBm.bmBits)[y * d.dsBm.bmWidth + x];
}

static bool saveBmp(HBITMAP b, const std::wstring& path) {
    DIBSECTION d{};
    if (!b || !GetObjectW(b, sizeof d, &d)) return false;
    int w = d.dsBm.bmWidth, h = d.dsBm.bmHeight;
    BITMAPV4HEADER v{};
    v.bV4Size = sizeof v;
    v.bV4Width = w; v.bV4Height = -h; v.bV4Planes = 1; v.bV4BitCount = 32; v.bV4V4Compression = BI_BITFIELDS;
    v.bV4RedMask = 0xFF0000; v.bV4GreenMask = 0xFF00; v.bV4BlueMask = 0xFF; v.bV4AlphaMask = 0xFF000000;
    DWORD size = DWORD(w * h * 4);
    BITMAPFILEHEADER f{0x4D42, DWORD(sizeof f + sizeof v + size), 0, 0, DWORD(sizeof f + sizeof v)};
    FILE* out = _wfopen(path.c_str(), L"wb");
    if (!out) return false;
    fwrite(&f, sizeof f, 1, out); fwrite(&v, sizeof v, 1, out); fwrite(d.dsBm.bmBits, size, 1, out);
    fclose(out);
    return true;
}

static HBITMAP captureWindow(HWND h) {
    RECT r;
    GetClientRect(h, &r);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), r.right, -r.bottom, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits;
    HBITMAP b = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, b);
    SendMessageW(h, WM_ERASEBKGND, WPARAM(dc), 0);
    // 逐一畫每個元件再貼上，不受父視窗列印方式影響；由最底層往上
    std::vector<HWND> kids;
    for (HWND c = GetWindow(h, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) kids.insert(kids.begin(), c);
    for (HWND c : kids) {
        RECT q;
        GetWindowRect(c, &q);
        MapWindowPoints(nullptr, h, reinterpret_cast<POINT*>(&q), 2);
        int w = q.right - q.left, t = q.bottom - q.top;
        HDC one = CreateCompatibleDC(dc);
        HBITMAP cb = CreateCompatibleBitmap(dc, w, t);
        HGDIOBJ o2 = SelectObject(one, cb);
        PrintWindow(c, one, 0);
        wchar_t cls[32];
        GetClassNameW(c, cls, 32);
        if (!wcscmp(cls, L"Static") && (GetWindowLongPtrW(c, GWL_STYLE) & SS_TYPEMASK) == SS_OWNERDRAW) {
            DRAWITEMSTRUCT d{ODT_STATIC, UINT(GetDlgCtrlID(c)), 0, ODA_DRAWENTIRE, 0, c, one, {0, 0, w, t}, 0};
            SendMessageW(h, WM_DRAWITEM, d.CtlID, LPARAM(&d));
        }
        BitBlt(dc, q.left, q.top, w, t, one, 0, 0, SRCCOPY);
        SelectObject(one, o2);
        DeleteObject(cb);
        DeleteDC(one);
    }
    SelectObject(dc, old);
    DeleteDC(dc);
    for (int i = 0; i < r.right * r.bottom; i++) static_cast<uint32_t*>(bits)[i] |= 0xFF000000;
    return b;
}

static Press press(uint16_t vk, Mods m = 0, bool repeat = false) { return {{vk, false}, m, repeat}; }
/// 模擬一次按鍵並假設焦點查詢結果，走完整的顯示流程
static void key(App& a, uint16_t vk, Mods m, Focus f, uint32_t& seq, bool repeat = false) {
    uint32_t t = GetTickCount();
    a.keyDown(press(vk, m, repeat), GetKeyboardLayout(0), t);
    a.focusResult({++seq, t, f});
}

/// 不建立任何視窗的繪圖檢查。回傳這個環境能不能用 Direct2D
static bool drawtest() {
    HBITMAP probe = gfx::renderBitmap(4, 4, [](ID2D1RenderTarget*) {});
    auto narrow = gfx::makePill("→", 32), wideP = gfx::makePill("Ctrl+Shift+S", 32);
    check(narrow.w > 0 && wideP.w > narrow.w * 2 && std::fabs(narrow.h - wideP.h) < 0.01, "每格寬度依文字，高度一致");
    if (!probe) { skip("繪圖（這個環境沒有 Direct2D）"); return false; }
    DeleteObject(probe);
    HBITMAP b = gfx::renderBitmap(200, 100, [](ID2D1RenderTarget* rt) {
        StrokeModel s(Tool::arrow, 10, 1, {20, 50});
        s.move({180, 50});
        gfx::drawStroke(rt, s, Color::green);
    });
    check(b && (pixel(b, 100, 50) & 0xFF00) > 0xC000 && pixel(b, 100, 10) == 0, "箭頭本色正確，周圍透明");
    check(b && (pixel(b, 100, 44) >> 24) > 0, "箭頭有描邊");
    DeleteObject(b);
    // 分段重畫的結果必須和一次畫完相同，否則長筆跡會出現缺口
    StrokeModel s(Tool::freehand, 8, 1, {20, 60});
    std::vector<Rect> dirty{s.bounds()};
    auto at = [](int i) { return Pt{20 + i * 2.0, 60 + std::sin(i / 20.0) * 30}; };
    for (int i = 1; i <= 180; i++) dirty.push_back(s.move(at(i)));
    HBITMAP whole = gfx::renderBitmap(420, 120, [&](ID2D1RenderTarget* rt) { gfx::drawStroke(rt, s, Color::red); });
    HBITMAP parts = gfx::renderBitmap(420, 120, [&](ID2D1RenderTarget* rt) {
        StrokeModel m(Tool::freehand, 8, 1, {20, 60});
        for (int i = 0; i <= 180; i++) {
            Rect d = i ? m.move(at(i)) : m.bounds();
            RECT r = toRECT(d);
            D2D1_RECT_F clip{float(r.left), float(r.top), float(r.right), float(r.bottom)};
            D2D1_COLOR_F none{0, 0, 0, 0};
            rt->PushAxisAlignedClip(&clip, D2D1_ANTIALIAS_MODE_ALIASED);
            rt->Clear(&none);
            gfx::drawStroke(rt, m, Color::red, toRect(r));
            rt->PopAxisAlignedClip();
        }
    });
    int different = 0;
    for (int y = 0; y < 120 && whole && parts; y++) for (int x = 0; x < 420; x++)
        for (int k = 0; k < 32; k += 8) if (std::abs(int(pixel(whole, x, y) >> k & 255) - int(pixel(parts, x, y) >> k & 255)) > 40) { different++; break; }
    printf("  分段與整筆相差 %d 個像素\n", different);
    if (GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version")) skip("分段重畫的像素比對（Wine 忽略圓角接合設定，外緣會有突刺）");
    else check(whole && parts && different < 20, "自由筆跡分段重畫沒有缺口");
    DeleteObject(whole);
    DeleteObject(parts);
    return true;
}

static int selftest() {
    App a({false, false, false});
    a.settings.welcomed = true;
    check(a.start(), "主視窗建立");

    // 選單
    auto m = a.menu();
    bool toggle = false, quit = false, kicad = false;
    for (auto& i : m) { toggle |= i.text.rfind(L"持續畫圖模式\tCtrl+Alt+F2", 0) == 0; quit |= i.text == L"結束 LivePen"; }
    check(toggle && quit, "選單含畫圖模式與快捷鍵文字");
    a.setLastAppForTest("pcbnew.exe");
    for (auto& i : a.menu()) kicad |= i.text == L"在「KiCad」顯示每個按鍵" && i.checked;
    check(kicad, "選單認得 KiCad，且預設已勾選");

    // 鍵盤配置
    HKL us = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL), de = LoadKeyboardLayoutW(L"00000407", KLF_NOTELLSHELL);
    check(translateKey(us, 'A', false, false) == "a" && translateKey(us, '1', true, false) == "!", "美式配置翻譯");
    check(translateKey(us, VK_OEM_2, false, false) == "/", "符號鍵翻譯");
    check(!layoutHasAltGr(us), "美式配置沒有 AltGr");
    if (LOWORD(de) == 0x407 && HIWORD(de) == 0x407 && translateKey(de, 'Q', false, true) == "@") {
        check(layoutHasAltGr(de), "德文配置有 AltGr");
        check(altGrCharacter('Q', false) == "@" && altGrCharacter(VK_F1, false).empty(), "AltGr 衝突查詢");
    } else skip("德文配置（這個環境沒有）");

    bool canDraw = drawtest();

    // 工具列
    if (canDraw) check(a.bar.shown() && a.bar.expanded(), "工具列剛出現時展開");
    a.bar.collapseNow();
    Rect strip = a.bar.frame();
    a.bar.expand();
    if (canDraw) check(a.bar.frame().contains(strip), "展開後蓋住原本的把手");
    check(a.bar.buttons().size() == 15, "展開後有全部按鈕與顏色");
    a.bar.buttons()[2].run();
    check(a.settings.tool == Tool::line, "工具列按鈕有作用");
    LONG_PTR ex = GetWindowLongPtrW(a.bar.hwnd(), GWL_EXSTYLE);
    if (canDraw) check((ex & WS_EX_NOACTIVATE) && (ex & WS_EX_TOPMOST) && (ex & WS_EX_TOOLWINDOW), "工具列不搶焦點、在最上層、不在工作列");
    Rect f = a.bar.frame();
    if (!canDraw) skip("工具列視窗（需要 Direct2D）");
    a.bar.snap({a.bar.frame().x - 600, 0, f.w, f.h});
    check(a.settings.barEdge == BarEdge::top || a.settings.barEdge == BarEdge::left, "工具列吸附最近的邊");
    a.setBarEnabled(false);
    check(!a.bar.shown(), "工具列可關閉");
    a.setBarEnabled(true);

    // 設定視窗：每頁都能建立
    a.openSettings();
    for (int i = 0; i < SettingsWindow::tabCount; i++) a.openSettings(i);
    HWND sw = FindWindowW(L"LivePen.Settings", nullptr);
    check(sw != nullptr, "設定視窗五個分頁都能開啟");
    RECT client{};
    GetClientRect(sw, &client);
    bool fits = true;
    for (int i = 0; i < SettingsWindow::tabCount; i++) {
        a.openSettings(i);
        for (HWND c = GetWindow(sw, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
            RECT r, t;
            wchar_t cls[32];
            GetClassNameW(c, cls, 32);
            GetWindowRect(c, &r);
            MapWindowPoints(nullptr, sw, reinterpret_cast<POINT*>(&r), 2);
            if (!IntersectRect(&t, &r, &client) || !EqualRect(&t, &r)) { fits = false; printf("  第 %d 頁的 %ls 超出視窗：%ld %ld %ld %ld\n", i, cls, r.left, r.top, r.right, r.bottom); }
        }
    }
    if (screens()[0].work.h < 560 * screens()[0].scale) skip("設定頁的元件都在視窗內（螢幕太矮，視窗會被系統縮小）");
    else check(fits, "設定頁的元件都在視窗內");
    SendMessageW(sw, WM_CLOSE, 0, 0);
    pump(0.1);
    check(!FindWindowW(L"LivePen.Settings", nullptr), "設定視窗關閉後釋放");

    HWND fgBefore = GetForegroundWindow(); // 設定視窗本來就會取得焦點，所以從它關閉後開始比

    // 需要 DirectComposition 的部分
    if (!comp().ensure()) {
        a.perform(Action::toggleDraw);
        check(!a.state().drawing(), "無法合成畫面時自動離開畫圖模式，滑鼠不會被卡住");
        skip("覆蓋層、按鍵列與淡出（這個環境沒有 DirectComposition）");
    } else {
        a.perform(Action::toggleDraw);
        check(a.state().drawing() && !a.overlays.all().empty(), "進入畫圖模式");
        auto& o = *a.overlays.all()[0];
        POINT center{LONG(o.screen().frame.center().x), LONG(o.screen().frame.center().y)};
        check(!(GetWindowLongPtrW(o.hwnd(), GWL_EXSTYLE) & WS_EX_TRANSPARENT), "畫圖時接收滑鼠");
        check(WindowFromPoint(center) == o.hwnd(), "畫圖時點擊落在覆蓋層");
        Pt bc = a.bar.frame().center();
        check(WindowFromPoint({LONG(bc.x), LONG(bc.y)}) == a.bar.hwnd(), "畫圖時工具列仍按得到");
        a.settings.holdSeconds = 0.2;
        a.settings.fadeSeconds = 0.3;
        o.begin({200, 200});
        o.move({500, 400});
        o.end();
        check(o.strokes() == 1, "放開後筆跡停留");
        a.perform(Action::toggleDraw);
        check((GetWindowLongPtrW(o.hwnd(), GWL_EXSTYLE) & WS_EX_TRANSPARENT) && o.shown(), "離開後立刻穿透，筆跡仍在");
        check(WindowFromPoint(center) != o.hwnd(), "離開後點擊不落在覆蓋層");
        pump(0.9);
        check(o.strokes() == 0 && !o.shown(), "淡出後移除筆跡並收起視窗");

        uint32_t seq = 0;
        a.setLastAppForTest("notepad.exe");
        key(a, 'C', mod::ctrl, Focus::safe, seq);
        key(a, VK_RIGHT, 0, Focus::safe, seq);
        key(a, VK_RIGHT, 0, Focus::safe, seq, true);
        key(a, VK_RIGHT, 0, Focus::safe, seq);
        check(a.hud.entries() == std::vector<std::string>({"Ctrl+C", "→", "→"}), "依序一格一鍵，按住只算一次");
        key(a, VK_TAB, 0, Focus::password, seq);
        check(a.hud.entries().empty() && !a.hud.visible(), "焦點在密碼欄時清空畫面");
        pump(0.5);
        a.settings.keyDwell = 0.5;
        key(a, 'Z', mod::ctrl, Focus::safe, seq);
        check(a.hud.visible(), "離開密碼欄後恢復");
        a.settings.keyFontSize = 72;
        a.hud.clear();
        for (int i = 0; i < 60; i++) key(a, 'Z', mod::ctrl, Focus::safe, seq);
        check(a.hud.entries().size() < 60 && !a.hud.entries().empty(), "放不下時移除最舊的");
        a.perform(Action::hideAll);
        check(!a.hud.visible() && !a.bar.shown() && !a.overlays.all()[0]->shown(), "全部隱藏");
        a.perform(Action::hideAll);
        pump(2.5);
        check(timers().active() == 0, "沒有內容後不留下任何計時器");
        check(GetForegroundWindow() == fgBefore || !fgBefore, "前景軟體沒有改變");
    }
    printf("%d 項失敗，%d 項略過\n", failures, skipped);
    return failures != 0;
}

static int render(const std::wstring& dir) {
    bool ok = true;
    auto save = [&](HBITMAP b, const std::wstring& name) { ok &= saveBmp(b, dir + L"\\" + name + L".bmp"); DeleteObject(b); };
    for (int n : {16, 20, 24, 32, 40, 48, 64, 256}) save(gfx::renderBitmap(n, n, [n](ID2D1RenderTarget* rt) { gfx::drawAppIcon(rt, n); }), L"icon-" + std::to_wstring(n));
    App a({false, false, false});
    SIZE z;
    a.settings.barEdge = BarEdge::top;
    save(a.bar.preview(true, 2, z), L"bar-expanded");
    a.settings.barMode = BarMode::pinned;
    save(a.bar.preview(false, 2, z), L"bar-pinned");
    a.settings.barMode = BarMode::edgeHide;
    a.settings.barEdge = BarEdge::right;
    save(a.bar.preview(true, 2, z), L"bar-vertical");
    Settings s;
    for (int t = 0; t < 3; t++) { s.tool = Tool(t); s.color = Color(t * 2); save(renderPreview(s, false, 1024, 200, 2), L"pen-" + std::to_wstring(t)); }
    save(renderPreview(s, true, 1024, 200, 2), L"keys");
    save(gfx::renderBitmap(1600, 900, [](ID2D1RenderTarget* rt) { // 效果示意：自製背景
        Com<ID2D1SolidColorBrush> b1, b2;
        D2D1_COLOR_F c1{0.94f, 0.95f, 0.97f, 1}, c2{0.16f, 0.18f, 0.22f, 1};
        rt->CreateSolidColorBrush(c1, b1.out());
        rt->CreateSolidColorBrush(c2, b2.out());
        D2D1_RECT_F l{0, 0, 800, 900}, r{800, 0, 1600, 900};
        rt->FillRectangle(&l, b1.get());
        rt->FillRectangle(&r, b2.get());
        for (int i = 0; i < 7; i++) {
            StrokeModel m(i % 3 == 2 ? Tool::freehand : Tool::arrow, 14, 1, {120, 150.0 + i * 80});
            if (i % 3 == 2) for (int k = 1; k <= 200; k++) m.move({120 + k * 6.6, 150.0 + i * 80 + std::sin(k / 9.0) * 24});
            else m.move({1440, 120.0 + i * 80});
            gfx::drawStroke(rt, m, Color(i));
        }
        double x = 40;
        for (auto* t : {"Ctrl+Shift+S", "G", "G", "→", "Win+Shift+S", "Enter"}) {
            auto p = gfx::makePill(t, 44);
            gfx::drawPill(rt, p, x, 780);
            x += p.w + 13;
        }
        Color c = Color::red;
        gfx::drawPill(rt, gfx::makeHint("畫圖中 · 箭頭 · 紅色 · 按 Esc 離開", 1.5), 560, 30, &c);
    }), L"effect");
    return ok ? 0 : 1;
}

static int pages(const std::wstring& dir) {
    App a({false, false, false});
    a.start();
    bool ok = true;
    auto save = [&](HBITMAP b, const std::wstring& name) { ok &= saveBmp(b, dir + L"\\" + name + L".bmp"); DeleteObject(b); };
    for (int i = 0; i < SettingsWindow::tabCount; i++) {
        a.openSettings(i);
        pump(0.1);
        if (HWND h = FindWindowW(L"LivePen.Settings", nullptr)) save(captureWindow(h), L"settings-" + std::to_wstring(i));
    }
    return ok ? 0 : 1;
}

static int measure() {
    App a({false, false, false});
    a.settings.welcomed = true;
    a.settings.keyScope = KeyScope::all;
    if (!a.start() || !comp().ensure()) { printf("這個環境無法量測\n"); return 1; }
    a.setLastAppForTest("kicad.exe");
    auto cpu = [] {
        FILETIME c, e, k, u;
        GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u);
        auto t = [](FILETIME f) { return double((uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime) / 1e7; };
        return t(k) + t(u);
    };
    auto run = [&](const char* name, double seconds, double every, const std::function<void(int)>& f) {
        double c0 = cpu(), t0 = now();
        for (int i = 0; now() - t0 < seconds; i++) { if (f) f(i); pump(every); }
        double used = cpu() - c0, t = now() - t0;
        PROCESS_MEMORY_COUNTERS_EX pm{};
        GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pm), sizeof pm);
        printf("%s：CPU %.2f%%（單核心 100%%），私有記憶體 %.1f MB，%.0f 秒\n", name, used / t * 100, double(pm.PrivateUsage) / 1048576, t);
    };
    pump(3);
    run("閒置", 15, 15, nullptr);
    uint32_t seq = 0;
    run("打字，每秒 8 鍵", 8, 0.125, [&](int i) { key(a, uint16_t('A' + i % 26), 0, Focus::safe, seq); });
    a.perform(Action::toggleDraw);
    auto& o = *a.overlays.all()[0];
    run("畫圖，每秒約 60 次移動", 8, 0.016, [&](int i) {
        if (i % 60 == 0) o.begin({200, 200});
        o.move({200.0 + i % 60 * 12, 200.0 + i % 60 * 7});
        if (i % 60 == 59) o.end();
    });
    return 0;
}

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    std::string c = argc > 1 ? argv[1] : "";
    int r = 2;
    if (c == "selftest") r = selftest();
    else if (c == "render" && argc > 2) r = render(wide(argv[2]));
    else if (c == "pages" && argc > 2) r = pages(wide(argv[2]));
    else if (c == "drawtest") { drawtest(); r = failures != 0; }
    else if (c == "measure") r = measure();
    else printf("用法：livepen-lab selftest | drawtest | render <資料夾> | pages <資料夾> | measure\n");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), UINT(r)); // 測試工具，不等 COM 收尾
}
