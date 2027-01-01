#include "app.hpp"
#include "settings_window.hpp"
#include <shlobj.h>
#include <wtsapi32.h>

namespace lp {

const wchar_t* const mainClass = L"LivePen.Main";
const wchar_t* const showSettingsMessage = L"LivePen.ShowSettings";
static constexpr UINT trayMessage = WM_APP + 2, settingsClosed = WM_APP + 3;
static App* theApp = nullptr;

// ---- 設定檔與自動啟動 ----

std::wstring settingsPath() {
    PWSTR dir = nullptr;
    std::wstring p;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &dir))) p = std::wstring(dir) + L"\\LivePen\\settings.json";
    CoTaskMemFree(dir);
    return p;
}

static std::string readFile(const std::wstring& path) {
    std::string s;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return s;
    char buf[4096];
    DWORD n;
    while (s.size() < 1 << 20 && ReadFile(f, buf, sizeof buf, &n, nullptr) && n) s.append(buf, n);
    CloseHandle(f);
    return s;
}
static void writeFile(const std::wstring& path, const std::string& s) {
    if (path.empty()) return;
    CreateDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr);
    std::wstring tmp = path + L".tmp"; // 先寫暫存檔再換過去，中途斷電也不會弄壞設定
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD n = 0;
    bool ok = WriteFile(f, s.data(), DWORD(s.size()), &n, nullptr) && n == s.size();
    CloseHandle(f);
    if (ok) MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

static const wchar_t* const runKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
static const wchar_t* const approvedKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run";
static std::wstring runCommand() { return L"\"" + exePath() + L"\""; }

/// 使用者可以在工作管理員停用啟動項目，那裡的狀態另外存放
static bool disabledInTaskManager() {
    BYTE b[32];
    DWORD n = sizeof b;
    return RegGetValueW(HKEY_CURRENT_USER, approvedKey, L"LivePen", RRF_RT_REG_BINARY, nullptr, b, &n) == ERROR_SUCCESS && n > 0 && (b[0] & 1);
}
bool autostartEnabled() {
    wchar_t v[4096];
    DWORD n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, runKey, L"LivePen", RRF_RT_REG_SZ, nullptr, v, &n) == ERROR_SUCCESS && CompareStringOrdinal(v, -1, runCommand().c_str(), -1, TRUE) == CSTR_EQUAL && !disabledInTaskManager();
}
std::wstring setAutostart(bool on) {
    if (!on) {
        LSTATUS r = RegDeleteKeyValueW(HKEY_CURRENT_USER, runKey, L"LivePen");
        return r == ERROR_SUCCESS || r == ERROR_FILE_NOT_FOUND ? L"" : L"設定失敗，請稍後再試。";
    }
    auto c = runCommand();
    if (RegSetKeyValueW(HKEY_CURRENT_USER, runKey, L"LivePen", REG_SZ, c.c_str(), DWORD((c.size() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS) return L"設定失敗，請稍後再試。";
    return disabledInTaskManager() ? L"LivePen 先前在工作管理員被停用。請到「設定 › 應用程式 › 啟動」把它打開。" : L"";
}

// ---- 啟動與結束 ----

App::App(AppOptions o)
    : overlays([this]() -> const Settings& { return settings; }), hud([this]() -> const Settings& { return settings; }), bar(*this), options_(o),
      listener_([this](const Press& p, HKL l, uint32_t t) { keyDown(p, l, t); }) {
    theApp = this;
    if (o.persistent) settings = Settings::parse(readFile(settingsPath()));
}

App::~App() {
    if (foregroundHook_) UnhookWinEvent(foregroundHook_);
    if (focusHook_) UnhookWinEvent(focusHook_);
    listener_.stop();
    focus_.stop();
    if (hwnd_) {
        hotkeys_.unregisterAll();
        if (options_.tray) Shell_NotifyIconW(NIM_DELETE, &tray_);
        WTSUnRegisterSessionNotification(hwnd_);
    }
    window_.reset();
    saveNow();
    theApp = nullptr;
}

static void CALLBACK onWinEvent(HWINEVENTHOOK, DWORD event, HWND h, LONG, LONG, DWORD, DWORD) {
    if (theApp) PostMessageW(theApp->hwnd(), WM_APP + 4, event, LPARAM(h));
}

bool App::start() {
    // 一般的隱藏視窗才收得到螢幕與工作列的廣播訊息，不能用 message-only 視窗
    if (!create(mainClass, L"LivePen", WS_EX_TOOLWINDOW, WS_POPUP, {0, 0, 0, 0})) return false;
    timers().attach(hwnd_);
    hotkeys_.attach(hwnd_);
    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    showSettings_ = RegisterWindowMessageW(showSettingsMessage);
    overlays.allow = [this] { checkHold(); return state_.drawing(); };
    overlays.raised = [this] { bar.raise(); };
    comp().onLost = [this] {
        hud.close();
        overlays.rebuild();
    };
    hud.visibleChanged = [this](bool on) {
        if (!options_.listen) return;
        // 畫面上有按鍵時才留意焦點是否移到密碼欄；沒有內容就取消，閒置時不喚醒
        if (on && !focusHook_) focusHook_ = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, nullptr, onWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (!on && focusHook_) { UnhookWinEvent(focusHook_); focusHook_ = nullptr; }
    };
    if (options_.tray) {
        tray_.cbSize = sizeof tray_;
        tray_.hWnd = hwnd_;
        tray_.uID = 1;
        tray_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
        tray_.uCallbackMessage = trayMessage;
        refreshIcon();
    }
    if (options_.listen) {
        WTSRegisterSessionNotification(hwnd_, NOTIFY_FOR_THIS_SESSION);
        foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, onWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        registerHotkeys();
    }
    syncListener();
    bar.refresh();
    return true;
}

void App::welcome() {
    settings.welcomed = true;
    save();
    std::wstring bad;
    for (auto a : failedHotkeys) bad += L"\n⚠「" + wide(actionNames[size_t(a)].title) + L"」的快捷鍵已被其他程式使用，請到設定更換。";
    MessageBoxW(hwnd_, (L"按住 " + wide(hotkeyTitle(Action::holdToDraw)) + L" 再拖曳滑鼠，就能在螢幕上畫箭頭。\n\n"
                        L"你按的快捷鍵會顯示在螢幕上給觀眾看。LivePen 不會儲存按鍵，也不會連上網路。\n"
                        L"密碼欄會盡量自動避開，但不是每個軟體都偵測得到。輸入密碼前，請先按 " + wide(hotkeyTitle(Action::hideAll)) + L" 全部隱藏。\n\n"
                        L"LivePen 的鉛筆圖示在右下角的系統匣；看不到時按「^」展開。" + bad).c_str(),
                L"歡迎使用 LivePen 直播畫筆", MB_OK | MB_ICONINFORMATION | MB_SETFOREGROUND);
}

int App::run() {
    if (!settings.welcomed) welcome();
    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (window_ && window_->filter(m)) continue;
        if (window_ && window_->open() && IsDialogMessageW(window_->hwnd(), &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return int(m.wParam);
}

void App::save() {
    if (!options_.persistent || saveTimer_) return;
    saveTimer_ = timers().after(0.5, [this] { saveTimer_ = 0; writeFile(settingsPath(), settings.serialize()); });
}
void App::saveNow() {
    if (!saveTimer_) return;
    timers().cancel(saveTimer_);
    writeFile(settingsPath(), settings.serialize());
}

// ---- 狀態 ----

void App::change(const std::function<void(DrawState&)>& f) {
    DrawState old = state_;
    f(state_);
    if (state_ == old) return;
    if (!state_.holding) timers().cancel(holdTimer_);
    if (state_.drawing() != old.drawing() || state_.toggled != old.toggled) refreshDrawing();
    refreshIcon();
    bar.refresh();
}

void App::refreshDrawing() {
    bool on = state_.drawing();
    // 先備妥 Esc 再接管滑鼠。第一次建立畫面較久，順序相反時會有一段按 Esc 沒反應的空檔
    if (on && options_.listen) hotkeys_.setEscape(true);
    std::string h = drawingHint();
    if (!overlays.setDrawing(on ? &h : nullptr)) {
        // 畫面建立失敗時一定要離開，否則會以為正在畫卻什麼都看不到
        state_.exit();
        timers().cancel(holdTimer_);
        on = false;
        if (options_.tray) {
            tray_.uFlags |= NIF_INFO;
            wcscpy(tray_.szInfoTitle, L"無法開始畫圖");
            wcscpy(tray_.szInfo, L"Windows 沒有提供畫面合成功能，請更新顯示卡驅動程式後再試。");
        }
    }
    if (options_.listen) hotkeys_.setEscape(on);
}

std::string App::drawingHint() const {
    return std::string("畫圖中 · ") + toolNames[size_t(settings.tool)].title + " · " + colorNames[size_t(settings.color)].title + "色 · " + (!state_.toggled ? "放開按鍵結束" : !options_.listen || hotkeys_.escapeReady() ? "按 Esc 離開" : "再按一次 " + hotkeyTitle(Action::toggleDraw) + " 離開");
}

/// RegisterHotKey 只通知「按下」，不通知「放開」。按住期間才每 30 毫秒查一次，放開就停。
void App::checkHold() {
    if (!state_.holding || !options_.listen) return;
    if (!comboIsDown(settings.hotkeys[Action::holdToDraw])) change([](DrawState& s) { s.holdEnded(); });
}

void App::perform(Action a) {
    if (state_.hidden && a != Action::hideAll) return; // 全部隱藏時不讓任何東西跑出來
    switch (a) {
        case Action::holdToDraw: {
            change([](DrawState& s) { s.holdBegan(); });
            timers().cancel(holdTimer_);
            static std::function<void()> poll;
            poll = [this] {
                holdTimer_ = 0;
                checkHold();
                if (state_.holding) holdTimer_ = timers().after(0.03, poll);
            };
            if (state_.holding && options_.listen) holdTimer_ = timers().after(0.03, poll);
            break;
        }
        case Action::toggleDraw: change([](DrawState& s) { s.toggle(); }); break;
        case Action::nextTool: setTool(nextOf(settings.tool, toolNames)); break;
        case Action::nextColor: setColor(nextOf(settings.color, colorNames)); break;
        case Action::clear: overlays.clear(); break;
        case Action::toggleKeys: setKeysEnabled(!settings.keysEnabled); break;
        case Action::toggleBar: setBarEnabled(!settings.barEnabled); break;
        case Action::hideAll:
            change([](DrawState& s) { s.toggleHidden(); });
            overlays.clear();
            for (auto& o : overlays.all()) o->removeHint();
            keySettingsChanged();
            syncListener();
            break;
    }
}

void App::setTool(Tool t) { settings.tool = t; penChanged(std::string("工具：") + toolNames[size_t(t)].title); }
void App::setColor(Color c) { settings.color = c; penChanged(std::string("顏色：") + colorNames[size_t(c)].title); }
void App::penChanged(const std::string& text) {
    save();
    if (state_.drawing()) refreshDrawing();
    else if (!state_.hidden) overlays.flash(text);
    refreshIcon();
    bar.refresh();
}
void App::setBarEnabled(bool on) { settings.barEnabled = on; save(); bar.refresh(); }
void App::setKeysEnabled(bool on) {
    settings.keysEnabled = on;
    save();
    bar.refresh();
    if (!on) { queue_.clear(); hud.close(); }
    syncListener();
    if (!state_.hidden) overlays.flash(on ? "鍵盤顯示：開" : "鍵盤顯示：關");
}
void App::setAllKeysApps(std::vector<std::string> list) {
    settings.allKeysApps = std::move(list);
    save();
    keySettingsChanged();
    if (window_) window_->appListChanged();
}

void App::stopEverything() {
    change([](DrawState& s) { s.exit(); });
    overlays.clear();
    keySettingsChanged();
}

// ---- 按鍵 ----

void App::syncListener() {
    if (!options_.listen) return; // 測試與示範時絕不監聽真實鍵盤
    if (settings.keysEnabled && !state_.hidden) {
        focus_.start(hwnd_);
        listener_.start(hwnd_);
    } else {
        listener_.stop();
        focus_.stop();
    }
}

void App::keyDown(const Press& p, HKL layout, uint32_t time) {
    if (state_.hidden || !settings.keysEnabled) return;
    if (state_.drawing() && p.key.vk == VK_ESCAPE) return; // 正用來離開畫圖模式
    KeyCombo combo(p.key.vk, p.mods);
    for (auto& [a, c] : settings.hotkeys) if (c == combo) return; // LivePen 自己的快捷鍵對觀眾是雜訊
    HWND fg = GetForegroundWindow();
    if (fg && fg != lastWindow_ && options_.listen) { lastWindow_ = fg; lastApp_ = appIdOf(fg); }
    bool listed = !apps::match(lastApp_, settings.allKeysApps).empty();
    auto t = label::text(p.key, p.mods, listed ? KeyScope::all : settings.keyScope, listed, [layout](uint16_t vk, bool s, bool g) { return translateKey(layout, vk, s, g); });
    if (!t) return;
    // 先查焦點是不是密碼欄，確認後才顯示
    uint32_t seq = queue_.add(std::move(*t), listed, p.repeat, time);
    if (options_.listen) focus_.request(seq);
}

void App::focusResult(const FocusChecker::Result& r) {
    auto out = queue_.resolve(r.seq, r.focus, r.started, uint32_t(GetTickCount()));
    if (out.purge) { hud.clear(); return; }
    for (auto& k : out.show) { if (k.repeat) hud.extend(); else hud.show(k.text); }
}

// ---- 快捷鍵 ----

void App::registerHotkeys() {
    if (!options_.listen) return;
    failedHotkeys = hotkeys_.registerAll(settings.hotkeys);
    hotkeys_.setEscape(state_.drawing());
}
std::optional<Conflict> App::hotkeyProblem(Action a) const {
    if (std::find(failedHotkeys.begin(), failedHotkeys.end(), a) != failedHotkeys.end()) return Conflict{Conflict::refused, {}};
    return checkHotkey(settings.hotkeys.at(a), a, settings.hotkeys, altGrCharacter);
}
std::string App::hotkeyTitle(Action a) const {
    HKL l = GetKeyboardLayout(0);
    return label::comboTitle(settings.hotkeys.at(a), [l](uint16_t vk, bool s, bool g) { return translateKey(l, vk, s, g); });
}

void App::openSettings(int tab) {
    if (!window_) window_ = std::make_unique<SettingsWindow>(*this, tab);
    else window_->select(tab);
    ShowWindow(window_->hwnd(), SW_SHOWNORMAL);
    SetForegroundWindow(window_->hwnd());
}

// ---- 系統匣 ----

static bool lightTaskbar() {
    DWORD v = 0, n = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n);
    return v != 0;
}

void App::refreshIcon() {
    if (!options_.tray || !hwnd_) return;
    int n = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForWindow(hwnd_));
    bool drawing = state_.drawing(), hidden = state_.hidden, light = lightTaskbar();
    HICON old = tray_.hIcon;
    tray_.hIcon = gfx::iconFromBitmap(gfx::renderBitmap(n, n, [&](ID2D1RenderTarget* rt) {
        D2D1_COLOR_F ink = light && !drawing ? D2D1_COLOR_F{0.1f, 0.1f, 0.1f, 1} : D2D1_COLOR_F{1, 1, 1, 1};
        Rect box{0, 0, double(n), double(n)};
        if (drawing) { // 畫圖中：用目前顏色當底
            Com<ID2D1SolidColorBrush> b;
            rt->CreateSolidColorBrush(gfx::color(rgb(settings.color)), b.out());
            D2D1_ELLIPSE e{{float(n / 2.0), float(n / 2.0)}, float(n / 2.0), float(n / 2.0)};
            rt->FillEllipse(&e, b.get());
            box = box.inflated(-n * 0.14);
            if (rgb(settings.color).luminance() > 0.5) ink = {0.1f, 0.1f, 0.1f, 1};
        }
        gfx::drawIcon(rt, hidden ? gfx::Icon::eyeOff : gfx::Icon::pen, box, ink);
    }), n);
    wcscpy(tray_.szTip, hidden ? L"LivePen（已全部隱藏）" : drawing ? L"LivePen（畫圖中）" : L"LivePen");
    if (!Shell_NotifyIconW(NIM_MODIFY, &tray_)) {
        Shell_NotifyIconW(NIM_ADD, &tray_);
        tray_.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &tray_);
    }
    tray_.uFlags &= ~UINT(NIF_INFO);
    if (old) DestroyIcon(old);
}

std::vector<App::MenuItem> App::menu() {
    auto& s = settings;
    bool active = !state_.hidden;
    std::vector<MenuItem> m;
    auto key = [&](Action a) { return L"\t" + wide(hotkeyTitle(a)); };
    auto act = [&](const std::wstring& t, Action a, bool on, bool enabled) { m.push_back({t + key(a), [this, a] { perform(a); }, on, enabled, false, {}, -1}); };
    auto line = [&] { m.push_back({{}, {}, false, true, true, {}, -1}); };
    auto text = [&](const std::wstring& t) { m.push_back({t, {}, false, false, false, {}, -1}); };

    act(L"持續畫圖模式", Action::toggleDraw, state_.toggled, active);
    text(L"按住 " + wide(hotkeyTitle(Action::holdToDraw)) + L" 也能暫時畫圖");
    MenuItem tools{L"工具：" + wide(toolNames[size_t(s.tool)].title), {}, false, true, false, {}, -1}, colors{L"顏色：" + wide(colorNames[size_t(s.color)].title), {}, false, true, false, {}, -1};
    for (size_t i = 0; i < toolNames.size(); i++) tools.sub.push_back({wide(toolNames[i].title), [this, i] { setTool(Tool(i)); }, s.tool == Tool(i), true, false, {}, -1});
    for (size_t i = 0; i < colorNames.size(); i++) colors.sub.push_back({wide(colorNames[i].title), [this, i] { setColor(Color(i)); }, s.color == Color(i), true, false, {}, int(i)});
    for (auto* p : {&tools, &colors}) {
        Action a = p == &tools ? Action::nextTool : Action::nextColor;
        p->sub.push_back({{}, {}, false, true, true, {}, -1});
        p->sub.push_back({L"切換到下一個" + key(a), [this, a] { perform(a); }, false, active, false, {}, -1});
        m.push_back(*p);
    }
    act(L"清除全部筆跡", Action::clear, false, active);
    line();
    act(L"顯示鍵盤操作", Action::toggleKeys, s.keysEnabled, active);
    if (s.keyScope == KeyScope::shortcuts && !lastApp_.empty() && lastApp_ != "explorer.exe") {
        auto* g = apps::groupName(apps::entryFor(lastApp_));
        std::wstring name = g ? wide(g) : lastAppPath_.empty() ? wide(lastApp_) : describeExe(lastAppPath_);
        bool listed = !apps::match(lastApp_, s.allKeysApps).empty();
        std::string id = lastApp_;
        m.push_back({L"在「" + name + L"」顯示每個按鍵", [this, id, listed] { setAllKeysApps(listed ? apps::removing(id, settings.allKeysApps) : apps::adding(id, settings.allKeysApps)); }, listed, active && s.keysEnabled, false, {}, -1});
    }
    act(L"浮動工具列", Action::toggleBar, s.barEnabled, active);
    if (s.keysEnabled && active && options_.listen && !listener_.running()) text(L"⚠ 無法讀取鍵盤，請重新啟動 LivePen");
    if (s.keysEnabled && active && lastElevated_) text(L"⚠ 目前的軟體以系統管理員身分執行，收不到它的按鍵");
    line();
    act(active ? L"全部隱藏" : L"恢復顯示", Action::hideAll, state_.hidden, true);
    line();
    std::wstring bad;
    for (size_t i = 0; i < actionNames.size(); i++) if (hotkeyProblem(Action(i))) bad += (bad.empty() ? L"" : L"、") + wide(actionNames[i].title);
    if (!bad.empty()) m.push_back({L"⚠ 快捷鍵衝突：" + bad, [this] { openSettings(2); }, false, true, false, {}, -1});
    m.push_back({L"設定…", [this] { openSettings(); }, false, true, false, {}, -1});
    m.push_back({L"結束 LivePen", [] { PostQuitMessage(0); }, false, true, false, {}, -1});
    return m;
}

void App::showMenu(POINT p) {
    std::vector<std::function<void()>> runs;
    std::vector<HBITMAP> bitmaps;
    int n = GetSystemMetricsForDpi(SM_CXMENUCHECK, GetDpiForWindow(hwnd_));
    std::function<HMENU(const std::vector<MenuItem>&)> build = [&](const std::vector<MenuItem>& items) {
        HMENU h = CreatePopupMenu();
        for (auto& i : items) {
            MENUITEMINFOW mi{};
            mi.cbSize = sizeof mi;
            mi.fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID;
            if (i.separator) mi.fType = MFT_SEPARATOR;
            else {
                mi.fMask |= MIIM_STRING;
                mi.dwTypeData = const_cast<wchar_t*>(i.text.c_str());
                mi.fState = UINT((i.checked ? MFS_CHECKED : 0) | (i.enabled ? 0 : MFS_DISABLED));
                runs.push_back(i.run);
                mi.wID = UINT(runs.size());
                if (!i.sub.empty()) { mi.fMask |= MIIM_SUBMENU; mi.hSubMenu = build(i.sub); }
                if (i.swatch >= 0) {
                    HBITMAP b = gfx::renderBitmap(n, n, [&](ID2D1RenderTarget* rt) { gfx::drawSwatch(rt, Color(i.swatch), {0, 0, double(n), double(n)}, false, {}); });
                    if (b) { bitmaps.push_back(b); mi.fMask |= MIIM_BITMAP; mi.hbmpItem = b; }
                }
            }
            InsertMenuItemW(h, UINT(GetMenuItemCount(h)), TRUE, &mi);
        }
        return h;
    };
    HMENU h = build(menu());
    // 沒有先取得前景，點選單外面時選單不會關閉（Windows 的既有行為）
    SetForegroundWindow(hwnd_);
    UINT id = UINT(TrackPopupMenu(h, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(h);
    for (auto b : bitmaps) DeleteObject(b);
    if (id && id <= runs.size() && runs[id - 1]) runs[id - 1]();
}

// ---- 訊息 ----

LRESULT App::handle(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_INPUT: listener_.onInput(l); break; // 交給 DefWindowProc 釋放
        case FocusChecker::message: {
            std::unique_ptr<FocusChecker::Result> r(reinterpret_cast<FocusChecker::Result*>(l));
            focusResult(*r);
            return 0;
        }
        case WM_TIMER: timers().fire(w); return 0;
        case WM_HOTKEY:
            if (w == WPARAM(Hotkeys::escapeId)) change([](DrawState& s) { s.exit(); });
            else if (w >= 1 && w <= actionNames.size()) perform(Action(w - 1));
            return 0;
        case trayMessage:
            if (LOWORD(l) == WM_CONTEXTMENU || LOWORD(l) == NIN_SELECT || LOWORD(l) == NIN_KEYSELECT) showMenu({short(LOWORD(w)), short(HIWORD(w))});
            return 0;
        case settingsClosed: window_.reset(); return 0;
        case WM_APP + 4:
            if (w == EVENT_SYSTEM_FOREGROUND) {
                HWND h = HWND(l);
                wchar_t cls[64] = L"";
                GetClassNameW(h, cls, 64);
                lastWindow_ = h;
                // 點系統匣時工作列會變成前景，仍要記得原本的軟體
                if (wcscmp(cls, L"Shell_TrayWnd") && wcscmp(cls, L"NotifyIconOverflowWindow") && wcscmp(cls, L"TopLevelWindowForOverflowXamlIsland") && wcscmp(cls, L"XamlExplorerHostIslandWindow")) {
                    DWORD pid = 0;
                    GetWindowThreadProcessId(h, &pid);
                    lastAppPath_ = processPath(pid);
                    lastApp_ = appIdOf(h);
                    if (apps::identify(lastAppPath_) != lastApp_) lastAppPath_.clear();
                    lastElevated_ = isElevatedAboveUs(h);
                }
            }
            if (hud.visible()) focus_.request(0); // 只用來偵測密碼欄，不放行任何按鍵
            return 0;
        case WM_DISPLAYCHANGE:
        case WM_DPICHANGED:
        case WM_SETTINGCHANGE:
            if (m == WM_SETTINGCHANGE && w != SPI_SETWORKAREA && !(l && !wcscmp(reinterpret_cast<wchar_t*>(l), L"ImmersiveColorSet"))) break;
            // 一次變更會送來好幾個訊息，合併處理
            timers().cancel(rebuildTimer_);
            rebuildTimer_ = timers().after(0.3, [this] {
                rebuildTimer_ = 0;
                hud.close();
                overlays.rebuild();
                bar.screensChanged();
                refreshIcon();
            });
            break;
        case WM_WTSSESSION_CHANGE:
            // 鎖定時一定要離開畫圖模式，否則解鎖後會以為滑鼠壞掉
            if (w == WTS_SESSION_LOCK || w == WTS_CONSOLE_DISCONNECT || w == WTS_REMOTE_DISCONNECT) stopEverything();
            return 0;
        case WM_POWERBROADCAST:
            if (w == PBT_APMSUSPEND) stopEverything();
            return TRUE;
        case WM_QUERYENDSESSION: return TRUE;
        case WM_ENDSESSION: if (w) saveNow(); return 0;
        case WM_CLOSE: PostQuitMessage(0); return 0;
    }
    if (m == taskbarCreated_ && m) { refreshIcon(); return 0; }
    if (m == showSettings_ && m) { openSettings(); return 0; }
    return Window::handle(m, w, l);
}

} // namespace lp
