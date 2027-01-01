#include "app.hpp"
#include <commctrl.h>
#include <windowsx.h>

namespace lp {

static constexpr double buttonW = 30, buttonH = 28, gap = 4, pad = 8;

static bool darkTheme() {
    DWORD v = 1, n = sizeof v;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n);
    return v == 0;
}

std::vector<std::vector<FloatingBar::Cell>> FloatingBar::cells() const {
    auto& s = app_.settings;
    bool all = expanded_ || s.barMode == BarMode::full;
    std::vector<std::vector<Cell>> lines(1);
    for (size_t i = 0; i < barItemNames.size(); i++) {
        auto item = BarItem(i);
        if (all ? item != BarItem::color : s.pinned(item)) lines[0].push_back({0, item, {}});
    }
    if (lines[0].empty()) lines[0].push_back({0, BarItem::draw, {}}); // 一顆都沒勾時至少留一顆
    if (all) {
        lines[0].push_back({2, {}, {}});
        lines.emplace_back();
        for (size_t i = 0; i < colorNames.size(); i++) lines[1].push_back({1, {}, Color(i)});
    }
    return lines;
}

HBITMAP FloatingBar::draw(std::optional<BarEdge> edge, double k, Sz& size) {
    auto& s = app_.settings;
    bool vertical = edge && bar::vertical(*edge), dark = darkTheme();
    buttons_.clear();
    D2D1_COLOR_F surface = dark ? D2D1_COLOR_F{0.15f, 0.15f, 0.17f, 1} : D2D1_COLOR_F{0.97f, 0.97f, 0.98f, 1};
    D2D1_COLOR_F ink = dark ? D2D1_COLOR_F{0.93f, 0.93f, 0.95f, 1} : D2D1_COLOR_F{0.13f, 0.13f, 0.16f, 1};
    D2D1_COLOR_F line{0.5f, 0.5f, 0.5f, 0.7f};
    auto box = [&](ID2D1RenderTarget* rt, double r) {
        Com<ID2D1SolidColorBrush> b, e;
        rt->CreateSolidColorBrush(surface, b.out());
        rt->CreateSolidColorBrush(line, e.out());
        D2D1_ROUNDED_RECT rr{gfx::rectF({k / 2, k / 2, size.w - k, size.h - k}), float(r * k), float(r * k)};
        rt->FillRoundedRectangle(&rr, b.get());
        rt->DrawRoundedRectangle(&rr, e.get(), float(k), nullptr);
    };

    if (!expanded_ && s.barMode == BarMode::edgeHide) { // 收起時只留一條把手，線條用目前的畫筆顏色
        size = vertical ? Sz{std::round(8 * k), std::round(90 * k)} : Sz{std::round(90 * k), std::round(8 * k)};
        return gfx::renderBitmap(int(size.w), int(size.h), [&](ID2D1RenderTarget* rt) {
            box(rt, 4);
            Com<ID2D1SolidColorBrush> b;
            rt->CreateSolidColorBrush(gfx::color(rgb(s.color)), b.out());
            double dx = (vertical ? 2 : 24) * k, dy = (vertical ? 24 : 2) * k;
            D2D1_ROUNDED_RECT g{gfx::rectF({dx, dy, size.w - 2 * dx, size.h - 2 * dy}), float(2 * k), float(2 * k)};
            rt->FillRoundedRectangle(&g, b.get());
        });
    }

    auto lines = cells();
    size_t longest = 0;
    for (auto& l : lines) longest = std::max(longest, l.size());
    double along = vertical ? buttonH : buttonW, across = vertical ? buttonW : buttonH;
    double length = pad * 2 + double(longest) * along + double(longest - 1) * gap, depth = pad * 2 + double(lines.size()) * across + double(lines.size() - 1) * gap;
    size = vertical ? Sz{std::round(depth * k), std::round(length * k)} : Sz{std::round(length * k), std::round(depth * k)};

    struct Item { Cell c; Rect r; bool on = false, red = false; gfx::Icon icon{}; };
    std::vector<Item> items;
    for (size_t row = 0; row < lines.size(); row++)
        for (size_t i = 0; i < lines[row].size(); i++) {
            Cell c = lines[row][i];
            double a = pad + double(i) * (along + gap), b = pad + double(row) * (across + gap);
            Rect r = vertical ? Rect{b * k, a * k, buttonW * k, buttonH * k} : Rect{a * k, b * k, buttonW * k, buttonH * k};
            Item it{c, r};
            auto tip = [&](const std::string& t, Action act) { return t + "（" + app_.hotkeyTitle(act) + "）"; };
            Button btn{r, "", {}};
            auto& app = app_;
            if (c.kind == 1) {
                btn.tip = std::string(colorNames[size_t(c.color)].title) + "色";
                btn.run = [&app, c] { app.setColor(c.color); };
            } else if (c.kind == 2) {
                it.icon = gfx::Icon::close;
                btn.tip = tip("關閉浮動工具列", Action::toggleBar);
                btn.run = [&app] { app.perform(Action::toggleBar); };
            } else {
                btn.tip = barItemNames[size_t(c.item)].title;
                auto act = [&](gfx::Icon ic, Action a2, bool on) {
                    it.icon = ic;
                    it.on = on;
                    btn.tip = tip(btn.tip, a2);
                    btn.run = [&app, a2] { app.perform(a2); };
                };
                auto tool = [&](gfx::Icon ic, Tool t) {
                    it.icon = ic;
                    it.on = s.tool == t;
                    btn.run = [&app, t] { app.setTool(t); };
                };
                switch (c.item) {
                    case BarItem::draw: act(gfx::Icon::pen, Action::toggleDraw, app_.state().toggled); it.red = true; break;
                    case BarItem::arrow: tool(gfx::Icon::arrow, Tool::arrow); break;
                    case BarItem::line: tool(gfx::Icon::line, Tool::line); break;
                    case BarItem::freehand: tool(gfx::Icon::freehand, Tool::freehand); break;
                    case BarItem::color: act(gfx::Icon::pen, Action::nextColor, false); break;
                    case BarItem::clear: act(gfx::Icon::trash, Action::clear, false); break;
                    case BarItem::keys: act(gfx::Icon::keyboard, Action::toggleKeys, s.keysEnabled); break;
                    case BarItem::settings: it.icon = gfx::Icon::gear; btn.run = [&app] { app.openSettings(); }; break;
                }
            }
            items.push_back(it);
            buttons_.push_back(std::move(btn));
        }
    return gfx::renderBitmap(int(size.w), int(size.h), [&](ID2D1RenderTarget* rt) {
        box(rt, 12);
        for (size_t i = 0; i < items.size(); i++) {
            auto& it = items[i];
            if (it.on || int(i) == hover_) {
                Com<ID2D1SolidColorBrush> b;
                D2D1_COLOR_F bg = it.on ? (it.red ? D2D1_COLOR_F{0.86f, 0.16f, 0.16f, 1} : D2D1_COLOR_F{0.0f, 0.40f, 0.80f, 1}) : D2D1_COLOR_F{ink.r, ink.g, ink.b, 0.14f};
                rt->CreateSolidColorBrush(bg, b.out());
                D2D1_ROUNDED_RECT rr{gfx::rectF(it.r), float(7 * k), float(7 * k)};
                rt->FillRoundedRectangle(&rr, b.get());
            }
            Pt c = it.r.center();
            Rect icon{c.x - 10 * k, c.y - 10 * k, 20 * k, 20 * k};
            if (it.c.kind == 1) gfx::drawSwatch(rt, it.c.color, icon, s.color == it.c.color, ink);
            else if (it.c.kind == 0 && it.c.item == BarItem::color) gfx::drawSwatch(rt, s.color, icon, false, ink);
            else gfx::drawIcon(rt, it.icon, icon, it.on ? D2D1_COLOR_F{1, 1, 1, 1} : ink);
        }
    });
}

HBITMAP FloatingBar::preview(bool expanded, double scale, SIZE& size) {
    bool old = expanded_;
    expanded_ = expanded;
    Sz s;
    auto b = draw(app_.settings.barEdge, scale, s);
    expanded_ = old;
    size = {LONG(s.w), LONG(s.h)};
    return b;
}

void FloatingBar::render() {
    auto& s = app_.settings;
    std::optional<BarEdge> edge = s.barEdge;
    if (!edge && s.barMode == BarMode::edgeHide) edge = BarEdge::right;
    auto all = screens();
    if (all.empty()) return;
    Screen sc = all[0];
    bool found = false;
    if (s.barCenter) for (auto& x : all) if (x.frame.contains(*s.barCenter)) { sc = x; found = true; break; }
    Pt center = found ? *s.barCenter : Pt{sc.work.right(), sc.work.center().y};

    Sz size;
    HBITMAP bmp = draw(edge, sc.scale, size);
    if (!bmp) return;
    frame_ = bar::frame(size, center, edge, sc.work);
    if (!hwnd_) {
        if (!create(L"LivePen.Bar", L"LivePen 工具列", overlayExStyle | WS_EX_LAYERED, WS_POPUP, toRECT(frame_))) { DeleteObject(bmp); return; }
        tips_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TRANSPARENT, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, hwnd_, nullptr, nullptr, nullptr);
    }
    HDC dc = CreateCompatibleDC(nullptr);
    HGDIOBJ old = SelectObject(dc, bmp);
    POINT at{LONG(frame_.x), LONG(frame_.y)}, zero{};
    SIZE sz{LONG(size.w), LONG(size.h)};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, nullptr, &at, &sz, dc, &zero, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old);
    DeleteDC(dc);
    DeleteObject(bmp);

    // 滑過按鈕時顯示說明
    for (size_t i = 0; i < std::max(toolCount_, buttons_.size()); i++) {
        TOOLINFOW t{};
        t.cbSize = sizeof t;
        t.uFlags = TTF_SUBCLASS;
        t.hwnd = hwnd_;
        t.uId = i + 1;
        if (i >= buttons_.size()) { SendMessageW(tips_, TTM_DELTOOLW, 0, LPARAM(&t)); continue; }
        std::wstring text = wide(buttons_[i].tip);
        t.rect = toRECT(buttons_[i].box);
        t.lpszText = text.data();
        if (i >= toolCount_) SendMessageW(tips_, TTM_ADDTOOLW, 0, LPARAM(&t));
        else SendMessageW(tips_, TTM_SETTOOLINFOW, 0, LPARAM(&t));
    }
    toolCount_ = buttons_.size();
}

void FloatingBar::refresh() {
    if (!app_.settings.barEnabled || app_.state().hidden) {
        timers().cancel(collapse_);
        if (shown_) ShowWindow(hwnd_, SW_HIDE);
        shown_ = false;
        return;
    }
    bool first = !shown_;
    if (first) { // 剛出現時先展開一下，讓人看到它收去哪裡
        expanded_ = true;
        scheduleCollapse(2);
    }
    render();
    if (first && hwnd_) {
        shown_ = true;
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}
void FloatingBar::raise() { if (shown_) SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }

void FloatingBar::modeChanged() {
    if (shown_) snap(frame_);
    expanded_ = true;
    scheduleCollapse(2);
    refresh();
}

void FloatingBar::expand() {
    timers().cancel(collapse_);
    if (expanded_) return;
    expanded_ = true;
    hover_ = -1;
    if (shown_) render();
}
void FloatingBar::collapseNow() {
    expanded_ = false;
    hover_ = -1;
    if (shown_) render();
}
bool FloatingBar::pointerInside() const {
    POINT p{};
    return GetCursorPos(&p) && frame_.contains(Pt{double(p.x), double(p.y)});
}
void FloatingBar::scheduleCollapse(double seconds) {
    timers().cancel(collapse_);
    collapse_ = timers().after(seconds, [this] {
        collapse_ = 0;
        if (!dragging_ && !pointerInside()) collapseNow();
    });
}

void FloatingBar::snap(Rect f) {
    Pt c = f.center();
    Screen sc = screenAt({LONG(c.x), LONG(c.y)});
    auto& s = app_.settings;
    s.barEdge = bar::edgeFor(f, sc.work, s.barMode == BarMode::edgeHide, sc.scale);
    // 中心留在螢幕內，下次才找得到同一個螢幕
    s.barCenter = Pt{std::min(std::max(c.x, sc.frame.x), sc.frame.right() - 1), std::min(std::max(c.y, sc.frame.y), sc.frame.bottom() - 1)};
    app_.save();
}

int FloatingBar::hit(Pt p) const {
    for (size_t i = 0; i < buttons_.size(); i++) if (buttons_[i].box.contains(p)) return int(i);
    return -1;
}

LRESULT FloatingBar::handle(UINT m, WPARAM w, LPARAM l) {
    Pt p{double(GET_X_LPARAM(l)), double(GET_Y_LPARAM(l))};
    switch (m) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            if (!tracking_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                tracking_ = TrackMouseEvent(&t);
                expand();
            }
            if (dragging_) {
                POINT c{};
                GetCursorPos(&c);
                if (!moved_ && std::hypot(double(c.x - LONG(frame_.x) - grab_.x), double(c.y - LONG(frame_.y) - grab_.y)) < 3) return 0;
                moved_ = true;
                frame_.x = c.x - grab_.x;
                frame_.y = c.y - grab_.y;
                SetWindowPos(hwnd_, nullptr, int(frame_.x), int(frame_.y), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            int h = hit(p);
            if (h != hover_) { hover_ = h; render(); }
            return 0;
        }
        case WM_MOUSELEAVE:
            tracking_ = false;
            if (hover_ >= 0) { hover_ = -1; render(); }
            scheduleCollapse(0.6);
            return 0;
        case WM_LBUTTONDOWN:
            pressed_ = hit(p);
            SetCapture(hwnd_);
            if (pressed_ < 0) { dragging_ = true; moved_ = false; grab_ = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}; }
            return 0;
        case WM_LBUTTONUP: {
            int down = pressed_;
            bool dropped = dragging_ && moved_;
            pressed_ = -1;
            dragging_ = false;
            ReleaseCapture();
            if (dropped) {
                snap(frame_);
                render();
                scheduleCollapse(0.6);
            } else if (down >= 0 && hit(p) == down) {
                auto run = buttons_[size_t(down)].run; // 動作可能重建整個工具列，先複製
                run();
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            if (dragging_) { dragging_ = false; snap(frame_); render(); scheduleCollapse(0.6); }
            pressed_ = -1;
            return 0;
        case WM_ERASEBKGND: return 1;
        case WM_CLOSE: return 0;
    }
    return Window::handle(m, w, l);
}

} // namespace lp
