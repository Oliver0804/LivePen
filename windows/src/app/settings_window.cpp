#include "settings_window.hpp"
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>

namespace lp {

static constexpr int W = 560, H = 520, labelW = 130, fieldX = 160;

HBITMAP renderPreview(const Settings& s, bool keys, int w, int h, double k) {
    return gfx::renderBitmap(w, h, [&](ID2D1RenderTarget* rt) {
        Com<ID2D1SolidColorBrush> light, dark;
        D2D1_COLOR_F a{0.96f, 0.96f, 0.96f, 1}, b{0.13f, 0.13f, 0.13f, 1};
        rt->CreateSolidColorBrush(a, light.out());
        rt->CreateSolidColorBrush(b, dark.out());
        auto l = gfx::rectF({0, 0, w / 2.0, double(h)}), r = gfx::rectF({w / 2.0, 0, w / 2.0, double(h)});
        rt->FillRectangle(&l, light.get());
        rt->FillRectangle(&r, dark.get());
        if (!keys) {
            for (double x : {0.0, w / 2.0}) {
                Pt from{x + 36 * k, h - 30 * k}, to{x + w / 2.0 - 40 * k, 28 * k};
                StrokeModel m(s.tool, s.lineWidth * k, k, from);
                if (s.tool == Tool::freehand)
                    for (int i = 1; i <= 60; i++) m.move({from.x + (to.x - from.x) * i / 60, h / 2.0 + std::sin(i / 6.0) * 22 * k});
                else m.move(to);
                gfx::drawStroke(rt, m, s.color);
            }
            return;
        }
        double font = std::min(s.keyFontSize, 40.0) * k, maxW = w - 32 * k;
        std::vector<std::string> texts = s.keyScope == KeyScope::all ? std::vector<std::string>{"Ctrl+C", "h", "i", "→", "→"} : std::vector<std::string>{"Ctrl+C", "Ctrl+Z", "→", "→"};
        std::vector<gfx::Pill> pills;
        std::vector<double> widths;
        for (auto& t : texts) { pills.push_back(gfx::makePill(t, font)); widths.push_back(pills.back().w); }
        auto layout = layoutRow(widths, font * 0.3, maxW, s.keyPosition);
        for (size_t i = 0; i < layout.xs.size(); i++) gfx::drawPill(rt, pills[i + layout.dropped], 16 * k + layout.xs[i], (h - pills[0].h) / 2);
    });
}

SettingsWindow::SettingsWindow(App& app, int tab) : app_(app), tab_(tab) {
    INITCOMMONCONTROLSEX ic{sizeof ic, ICC_TAB_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    POINT p{};
    GetCursorPos(&p);
    Screen sc = screenAt(p);
    scale_ = sc.scale;
    RECT r{0, 0, px(W), px(H)};
    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    AdjustWindowRectExForDpi(&r, style, FALSE, WS_EX_CONTROLPARENT, UINT(scale_ * 96));
    int w = r.right - r.left, h = r.bottom - r.top;
    Pt c = sc.work.center();
    int top = std::max(int(sc.work.y), int(c.y) - h / 2); // 螢幕較矮時標題列仍要看得到
    create(L"LivePen.Settings", L"LivePen 設定", WS_EX_CONTROLPARENT, style, {int(c.x) - w / 2, top, int(c.x) - w / 2 + w, top + h});
    rebuildWindow();
}

SettingsWindow::~SettingsWindow() {
    if (recording_) { recording_.reset(); app_.registerHotkeys(); }
    if (font_) DeleteObject(font_);
    if (small_) DeleteObject(small_);
}

void SettingsWindow::rebuildWindow() {
    clearPage();
    if (tabs_) DestroyWindow(tabs_);
    if (font_) DeleteObject(font_);
    if (small_) DeleteObject(small_);
    NONCLIENTMETRICSW m{};
    m.cbSize = sizeof m;
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, UINT(scale_ * 96));
    LOGFONTW f = m.lfMessageFont;
    wcscpy(f.lfFaceName, L"Microsoft JhengHei UI");
    f.lfHeight = -px(13);
    font_ = CreateFontIndirectW(&f);
    f.lfHeight = -px(12);
    small_ = CreateFontIndirectW(&f);
    tabs_ = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS, px(8), px(8), px(W - 16), px(30), hwnd_, nullptr, nullptr, nullptr);
    SendMessageW(tabs_, WM_SETFONT, WPARAM(font_), FALSE);
    const wchar_t* names[] = {L"畫筆", L"鍵盤顯示", L"快捷鍵", L"浮動工具列", L"一般"};
    for (int i = 0; i < tabCount; i++) {
        TCITEMW t{};
        t.mask = TCIF_TEXT;
        t.pszText = const_cast<wchar_t*>(names[i]);
        SendMessageW(tabs_, TCM_INSERTITEMW, WPARAM(i), LPARAM(&t));
    }
    select(tab_);
}

void SettingsWindow::select(int tab) {
    if (recording_) finishRecording({});
    tab_ = tab;
    SendMessageW(tabs_, TCM_SETCURSEL, WPARAM(tab), 0);
    build(tab);
}

void SettingsWindow::clearPage() {
    for (auto& c : controls_) DestroyWindow(c.h);
    controls_.clear();
    recorders_.clear();
    apps_ = removeButton_ = hotkeyNote_ = preview_ = nullptr;
    noteRed_ = false;
}

// ---- 元件 ----

HWND SettingsWindow::add(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, std::function<void(HWND, int)> changed) {
    HWND c = CreateWindowExW(0, cls, text.c_str(), WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), hwnd_, HMENU(INT_PTR(1000 + controls_.size())), nullptr, nullptr);
    SendMessageW(c, WM_SETFONT, WPARAM(font_), FALSE);
    controls_.push_back({c, std::move(changed)});
    return c;
}
void SettingsWindow::row(const wchar_t* label, int height) {
    if (*label) add(L"STATIC", label, SS_RIGHT | SS_NOPREFIX, 16, y_ + 4, labelW, 20);
    y_ += height + 12;
}
void SettingsWindow::note(const std::wstring& text, int lines) {
    HWND h = add(L"STATIC", text, SS_LEFT | SS_NOPREFIX, 24, y_, W - 48, (lines + 1) * 18); // 多留一行，字型行高不同時也不會截掉
    SendMessageW(h, WM_SETFONT, WPARAM(small_), FALSE);
    y_ += (lines + 1) * 18;
}
HWND SettingsWindow::combo(const std::vector<std::wstring>& items, int selected, std::function<void(int)> f) {
    HWND h = add(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, fieldX, y_, 320, 300, [f](HWND c, int code) {
        if (code == CBN_SELCHANGE) f(int(SendMessageW(c, CB_GETCURSEL, 0, 0)));
    });
    for (auto& t : items) SendMessageW(h, CB_ADDSTRING, 0, LPARAM(t.c_str()));
    SendMessageW(h, CB_SETCURSEL, WPARAM(selected), 0);
    return h;
}
template <size_t N> void SettingsWindow::choice(const wchar_t* label, const std::array<Name, N>& names, size_t selected, std::function<void(size_t)> f) {
    std::vector<std::wstring> items;
    for (auto& n : names) items.push_back(wide(n.title));
    combo(items, int(selected), [f](int i) { if (i >= 0) f(size_t(i)); });
    row(label);
}
HWND SettingsWindow::check(const std::wstring& text, bool on, int x, int y, int w, std::function<void(bool)> f) {
    HWND h = add(L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, x, y, w, 24, [f](HWND c, int code) {
        if (code == BN_CLICKED) f(SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED);
    });
    SendMessageW(h, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    return h;
}
void SettingsWindow::slider(const wchar_t* label, double Settings::* field, Range r, double step, const wchar_t* unit, bool clearsKeys) {
    auto text = [=](double v) {
        wchar_t b[32];
        int tenths = int(std::lround(v * 10));
        if (step < 1) wsprintfW(b, L"%d.%d%s", tenths / 10, tenths % 10, unit);
        else wsprintfW(b, L"%d%s", tenths / 10, unit);
        return std::wstring(b);
    };
    double v = app_.settings.*field;
    HWND value = add(L"STATIC", text(v), SS_LEFT, fieldX + 260, y_ + 4, 80, 20);
    HWND s = add(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, fieldX - 6, y_, 256, 28, [=, this](HWND c, int) {
        double n = r.clamp(r.lo + double(SendMessageW(c, TBM_GETPOS, 0, 0)) * step);
        if (std::fabs(app_.settings.*field - n) < 1e-9) return;
        app_.settings.*field = n;
        SetWindowTextW(value, text(n).c_str());
        if (clearsKeys) app_.keySettingsChanged();
        app_.save();
    });
    SendMessageW(s, TBM_SETRANGE, FALSE, MAKELPARAM(0, int(std::lround((r.hi - r.lo) / step))));
    SendMessageW(s, TBM_SETPOS, TRUE, LPARAM(std::lround((v - r.lo) / step)));
    row(label);
}
void SettingsWindow::preview(bool keys) {
    previewKeys_ = keys;
    preview_ = add(L"STATIC", L"預覽", SS_OWNERDRAW, 24, y_, W - 48, 92);
    y_ += 104;
}

// ---- 分頁 ----

void SettingsWindow::build(int tab) {
    SendMessageW(hwnd_, WM_SETREDRAW, FALSE, 0);
    clearPage();
    y_ = 52;
    auto& s = app_.settings;
    switch (tab) {
        case 0:
            preview(false);
            choice(L"工具", toolNames, size_t(s.tool), [this](size_t i) { app_.setTool(Tool(i)); });
            choice(L"顏色", colorNames, size_t(s.color), [this](size_t i) { app_.setColor(Color(i)); });
            slider(L"粗細", &Settings::lineWidth, Settings::lineWidthRange, 1, L" 點");
            slider(L"停留時間", &Settings::holdSeconds, Settings::holdRange, 0.1, L" 秒");
            slider(L"淡出時間", &Settings::fadeSeconds, Settings::fadeRange, 0.1, L" 秒");
            note(L"放開滑鼠後，先停留再慢慢淡出。畫圖模式中螢幕會有彩色外框和提示，按 Esc 離開。", 2);
            break;
        case 1: {
            preview(true);
            check(L"在螢幕上顯示我按的鍵", s.keysEnabled, fieldX, y_, 320, [this](bool on) { app_.setKeysEnabled(on); });
            row(L"鍵盤顯示");
            choice(L"顯示範圍", keyScopeNames, size_t(s.keyScope), [this](size_t i) { app_.settings.keyScope = KeyScope(i); app_.keySettingsChanged(); app_.save(); });
            apps_ = add(L"LISTBOX", L"", LBS_NOTIFY | WS_BORDER | WS_VSCROLL | WS_TABSTOP, fieldX, y_, 200, 70, [this](HWND c, int code) {
                if (code == LBN_SELCHANGE) EnableWindow(removeButton_, SendMessageW(c, LB_GETCURSEL, 0, 0) >= 0);
            });
            add(L"BUTTON", L"＋ 加入 App…", WS_TABSTOP, fieldX + 210, y_, 110, 28, [this](HWND b, int code) { if (code == BN_CLICKED) addAppMenu(b); });
            removeButton_ = add(L"BUTTON", L"－ 移除", WS_TABSTOP, fieldX + 210, y_ + 34, 110, 28, [this](HWND, int code) {
                if (code != BN_CLICKED) return;
                auto i = SendMessageW(apps_, LB_GETCURSEL, 0, 0);
                auto& list = app_.settings.allKeysApps;
                if (i >= 0 && size_t(i) < list.size()) app_.setAllKeysApps(apps::removing(list[size_t(i)], list));
            });
            row(L"顯示每個按鍵的 App", 62);
            fillApps();
            choice(L"位置", hudPosNames, size_t(s.keyPosition), [this](size_t i) { app_.settings.keyPosition = HudPos(i); app_.keySettingsChanged(); app_.save(); });
            std::vector<std::string> ids{"main", "mouse"};
            std::vector<std::wstring> names{L"主要螢幕", L"滑鼠所在的螢幕"};
            for (auto& x : screens()) { ids.push_back(x.id); names.push_back(x.name); }
            auto at = std::find(ids.begin(), ids.end(), s.keyScreen);
            if (at == ids.end()) { ids.push_back(s.keyScreen); names.push_back(L"未連接的螢幕（暫用主要螢幕）"); at = ids.end() - 1; }
            combo(names, int(at - ids.begin()), [this, ids](int i) { if (i >= 0) { app_.settings.keyScreen = ids[size_t(i)]; app_.keySettingsChanged(); app_.save(); } });
            row(L"螢幕");
            slider(L"文字大小", &Settings::keyFontSize, Settings::fontRange, 2, L" 點", true);
            slider(L"停留時間", &Settings::keyDwell, Settings::dwellRange, 0.1, L" 秒");
            note(L"輸入密碼前，請先按「全部隱藏」。密碼欄會盡量自動避開，但終端機、部分網頁和自製介面偵測不到。在清單裡的 App 打的文字，觀眾也看得到。", 2);
            break;
        }
        case 2: {
            for (size_t i = 0; i < actionNames.size(); i++) {
                auto a = Action(i);
                recorders_[a] = add(L"BUTTON", L"", WS_TABSTOP, fieldX, y_ - 2, 190, 28, [this, a](HWND, int code) {
                    if (code == BN_CLICKED) { if (recording_ == a) finishRecording({}); else beginRecording(a); }
                });
                row(wide(actionNames[i].title).c_str(), 26);
            }
            add(L"BUTTON", L"恢復預設快捷鍵", WS_TABSTOP, fieldX, y_, 190, 28, [this](HWND, int code) {
                if (code != BN_CLICKED) return;
                recording_.reset();
                app_.settings.hotkeys = defaultBindings();
                app_.save();
                app_.registerHotkeys();
                showHotkeys();
            });
            y_ += 42;
            hotkeyNote_ = add(L"STATIC", L"", SS_LEFT | SS_NOPREFIX, 24, y_, W - 48, 110);
            SendMessageW(hotkeyNote_, WM_SETFONT, WPARAM(small_), FALSE);
            showHotkeys();
            break;
        }
        case 3:
            check(L"顯示浮動工具列", s.barEnabled, fieldX, y_, 320, [this](bool on) { app_.setBarEnabled(on); });
            row(L"工具列");
            choice(L"平常怎麼顯示", barModeNames, size_t(s.barMode), [this](size_t i) { app_.settings.barMode = BarMode(i); app_.save(); app_.bar.modeChanged(); });
            for (size_t i = 0; i < barItemNames.size(); i++) {
                auto item = BarItem(i);
                check(wide(barItemNames[i].title), s.pinned(item), fieldX + int(i / 4) * 160, y_ + int(i % 4) * 28, 150, [this, item](bool on) {
                    auto& p = app_.settings.barPinned;
                    std::erase(p, item);
                    if (on) p.push_back(item);
                    std::sort(p.begin(), p.end());
                    app_.save();
                    app_.bar.refresh();
                });
            }
            row(L"常用按鈕", 112);
            note(L"拖曳空白處可以移動，靠近螢幕邊緣放開會自動吸附。「常用按鈕」用在「只留常用按鈕」模式。用 OBS 擷取整個螢幕時，觀眾也看得到工具列。", 3);
            break;
        case 4: {
            auto box = std::make_shared<HWND>(nullptr);
            auto message = std::make_shared<HWND>(nullptr);
            *box = check(L"登入 Windows 時自動啟動", autostartEnabled(), fieldX, y_, 320, [=](bool on) {
                auto text = setAutostart(on);
                if (!text.empty()) SetWindowTextW(*message, text.c_str());
                SendMessageW(*box, BM_SETCHECK, autostartEnabled() ? BST_CHECKED : BST_UNCHECKED, 0);
            });
            row(L"啟動");
            size_t n = controls_.size();
            note(L"先把 LivePen.exe 放到固定的位置再開啟這個選項，移動檔案後需要重新設定。", 2);
            *message = controls_[n].h;
            note(L"LivePen 不會儲存你按了什麼，也不會連上網路。", 1);
            note(L"以系統管理員身分執行的軟體在最前面時，Windows 不會把按鍵交給一般權限的 LivePen，所以不會顯示。畫筆不受影響。", 2);
            add(L"BUTTON", L"打開設定檔所在資料夾", WS_TABSTOP, 24, y_, 200, 28, [](HWND h, int code) {
                if (code != BN_CLICKED) return;
                std::wstring p = settingsPath();
                ShellExecuteW(h, L"open", p.substr(0, p.find_last_of(L'\\')).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            });
            break;
        }
    }
    SendMessageW(hwnd_, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// ---- App 清單 ----

void SettingsWindow::fillApps() {
    if (!apps_) return;
    SendMessageW(apps_, LB_RESETCONTENT, 0, 0);
    for (auto& e : app_.settings.allKeysApps) {
        auto* g = apps::groupName(e);
        SendMessageW(apps_, LB_ADDSTRING, 0, LPARAM(wide(g ? g : e).c_str()));
    }
    EnableWindow(removeButton_, FALSE);
}
void SettingsWindow::appListChanged() { fillApps(); }

void SettingsWindow::addAppMenu(HWND button) {
    struct Found { std::string id; std::wstring name; };
    struct Ctx { std::vector<Found> v; const std::vector<std::string>& list; } c{{}, app_.settings.allKeysApps};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        auto& c = *reinterpret_cast<Ctx*>(p);
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        int cloaked = 0;
        DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        if (!IsWindowVisible(h) || cloaked || pid == GetCurrentProcessId() || GetWindowTextLengthW(h) == 0 || GetWindow(h, GW_OWNER) || (GetWindowLongPtrW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
        std::string id = appIdOf(h), entry = apps::entryFor(id);
        if (id.empty() || id == "explorer.exe" || !apps::match(id, c.list).empty()) return TRUE;
        for (auto& f : c.v) if (apps::entryFor(f.id) == entry) return TRUE;
        auto* g = apps::groupName(entry);
        std::string path = processPath(pid);
        c.v.push_back({id, g ? wide(g) : apps::identify(path) == id ? describeExe(path) : wide(id)});
        return TRUE;
    }, LPARAM(&c));
    std::sort(c.v.begin(), c.v.end(), [](auto& a, auto& b) { return CompareStringOrdinal(a.name.c_str(), -1, b.name.c_str(), -1, TRUE) == CSTR_LESS_THAN; });
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | MF_DISABLED, 0, c.v.empty() ? L"目前開著的 App 都已加入" : L"目前開著的 App");
    for (size_t i = 0; i < c.v.size(); i++) AppendMenuW(m, MF_STRING, 10 + i, c.v[i].name.c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 1, L"選擇程式檔案（.exe）…");
    RECT r;
    GetWindowRect(button, &r);
    UINT_PTR id = UINT_PTR(TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0, hwnd_, nullptr));
    DestroyMenu(m);
    if (id == 1) chooseFile();
    else if (id >= 10) app_.setAllKeysApps(apps::adding(c.v[id - 10].id, app_.settings.allKeysApps));
}

void SettingsWindow::chooseFile() {
    wchar_t path[4096] = L"";
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o;
    o.hwndOwner = hwnd_;
    o.lpstrFilter = L"程式 (*.exe)\0*.exe\0";
    o.lpstrFile = path;
    o.nMaxFile = 4096;
    o.lpstrTitle = L"選擇要顯示每個按鍵的 App";
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_DONTADDTORECENT;
    if (GetOpenFileNameW(&o)) app_.setAllKeysApps(apps::adding(apps::identify(utf8(path)), app_.settings.allKeysApps));
}

// ---- 快捷鍵錄製 ----

void SettingsWindow::showHotkeys() {
    if (!hotkeyNote_) return;
    std::wstring problems;
    for (auto& [a, h] : recorders_) {
        SetWindowTextW(h, wide(app_.hotkeyTitle(a)).c_str());
        if (auto p = app_.hotkeyProblem(a)) problems += L"⚠「" + wide(actionNames[size_t(a)].title) + L"」" + wide(p->message()) + L"\n";
    }
    noteRed_ = !problems.empty();
    SetWindowTextW(hotkeyNote_, noteRed_ ? problems.c_str() : L"點一下欄位再按新的組合鍵就能更改。已被其他程式用 Windows 正式註冊的組合會提示；有些軟體（例如 OBS）用別的方式偵測按鍵，LivePen 查不到，請自行避開。筆電的 F1–F12 可能要同時按 Fn。");
    InvalidateRect(hotkeyNote_, nullptr, TRUE);
}

void SettingsWindow::beginRecording(Action a) {
    if (recording_) showHotkeys();
    recording_ = a;
    app_.suspendHotkeys();
    SetWindowTextW(recorders_[a], L"請按快捷鍵…");
    SetFocus(recorders_[a]);
    noteRed_ = false;
    SetWindowTextW(hotkeyNote_, L"請按下新的快捷鍵，按 Esc 取消。");
}

void SettingsWindow::finishRecording(std::optional<KeyCombo> c) {
    if (!recording_) return;
    Action a = *recording_;
    recording_.reset();
    std::optional<Conflict> problem;
    auto& all = app_.settings.hotkeys;
    if (c) {
        KeyCombo old = all[a];
        problem = checkHotkey(*c, a, all, altGrCharacter);
        if (!problem) {
            all[a] = *c;
            app_.registerHotkeys();
            auto& f = app_.failedHotkeys;
            if (std::find(f.begin(), f.end(), a) != f.end()) { problem = Conflict{Conflict::refused, {}}; all[a] = old; }
            else app_.save();
        }
    }
    app_.registerHotkeys();
    showHotkeys();
    if (problem) {
        HKL l = GetKeyboardLayout(0);
        std::string title = label::comboTitle(*c, [l](uint16_t vk, bool s, bool g) { return translateKey(l, vk, s, g); });
        noteRed_ = true;
        SetWindowTextW(hotkeyNote_, (L"注意：" + wide(title) + L" 沒有套用：" + wide(problem->message())).c_str());
        InvalidateRect(hotkeyNote_, nullptr, TRUE);
    }
}

bool SettingsWindow::filter(const MSG& m) {
    if (!recording_ || !hwnd_ || !(m.hwnd == hwnd_ || IsChild(hwnd_, m.hwnd))) return false;
    if (m.message == WM_KEYUP || m.message == WM_SYSKEYUP || m.message == WM_CHAR || m.message == WM_SYSCHAR) return true;
    if (m.message != WM_KEYDOWN && m.message != WM_SYSKEYDOWN) return false;
    auto vk = uint16_t(m.wParam);
    if (vk == VK_PROCESSKEY) vk = uint16_t(MapVirtualKeyW(UINT(m.lParam >> 16) & 0xFF, MAPVK_VSC_TO_VK)); // 輸入法攔下的鍵
    if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN || vk == VK_CAPITAL || vk == VK_NUMLOCK) return true;
    auto d = [](int k) { return GetKeyState(k) < 0; };
    Mods mods = Mods((d(VK_CONTROL) ? mod::ctrl : 0) | (d(VK_MENU) ? mod::alt : 0) | (d(VK_SHIFT) ? mod::shift : 0) | (d(VK_LWIN) || d(VK_RWIN) ? mod::win : 0));
    if (vk == VK_ESCAPE && !mods) finishRecording({});
    else finishRecording(KeyCombo(vk, mods));
    return true;
}

LRESULT SettingsWindow::handle(UINT m, WPARAM w, LPARAM l) {
    switch (m) {
        case WM_COMMAND: {
            size_t i = size_t(LOWORD(w)) - 1000;
            if (LOWORD(w) >= 1000 && i < controls_.size() && controls_[i].changed && l) {
                auto f = controls_[i].changed; // 可能重建整頁
                f(HWND(l), HIWORD(w));
                if (preview_) InvalidateRect(preview_, nullptr, FALSE);
            }
            return 0;
        }
        case WM_HSCROLL:
            for (size_t i = 0; i < controls_.size(); i++)
                if (controls_[i].h == HWND(l) && controls_[i].changed) { controls_[i].changed(HWND(l), 0); break; }
            if (preview_) InvalidateRect(preview_, nullptr, FALSE);
            return 0;
        case WM_NOTIFY:
            if (reinterpret_cast<NMHDR*>(l)->hwndFrom == tabs_ && reinterpret_cast<NMHDR*>(l)->code == UINT(TCN_SELCHANGE)) select(int(SendMessageW(tabs_, TCM_GETCURSEL, 0, 0)));
            return 0;
        case WM_DRAWITEM: {
            auto* d = reinterpret_cast<DRAWITEMSTRUCT*>(l);
            if (d->hwndItem != preview_) break;
            int pw = d->rcItem.right, ph = d->rcItem.bottom;
            if (HBITMAP b = renderPreview(app_.settings, previewKeys_, pw, ph, scale_)) {
                HDC dc = CreateCompatibleDC(d->hDC);
                HGDIOBJ old = SelectObject(dc, b);
                BitBlt(d->hDC, 0, 0, pw, ph, dc, 0, 0, SRCCOPY);
                SelectObject(dc, old);
                DeleteDC(dc);
                DeleteObject(b);
            }
            return TRUE;
        }
        case WM_CTLCOLORSTATIC: {
            HDC dc = HDC(w);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, noteRed_ && HWND(l) == hotkeyNote_ ? RGB(190, 30, 30) : GetSysColor(COLOR_WINDOWTEXT));
            return LRESULT(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_ERASEBKGND: {
            RECT r;
            GetClientRect(hwnd_, &r);
            FillRect(HDC(w), &r, GetSysColorBrush(COLOR_WINDOW));
            return 1;
        }
        case WM_ACTIVATE:
            if (LOWORD(w) == WA_INACTIVE && recording_) finishRecording({});
            break;
        case WM_DPICHANGED: {
            scale_ = LOWORD(w) / 96.0;
            auto* r = reinterpret_cast<RECT*>(l);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            rebuildWindow();
            return 0;
        }
        case WM_CLOSE:
            if (recording_) finishRecording({});
            app_.saveNow();
            PostMessageW(app_.hwnd(), WM_APP + 3, 0, 0); // 由主程式釋放，避免在自己的訊息裡刪除自己
            ShowWindow(hwnd_, SW_HIDE);
            return 0;
    }
    return Window::handle(m, w, l);
}

} // namespace lp
