#include "overlay.hpp"
#include <windowsx.h>

namespace lp {

static constexpr DWORD compositionEx = overlayExStyle | WS_EX_NOREDIRECTIONBITMAP;

ScreenOverlay::ScreenOverlay(const Screen& s, GetSettings settings) : screen_(s), settings_(std::move(settings)) {
    if (!create(L"LivePen.Overlay", L"LivePen 畫筆", compositionEx | passThroughExStyle, WS_POPUP, toRECT(s.frame))) return;
    markNotFullscreen(hwnd_);
    setPassThrough(hwnd_, compositionEx, true);
    target_ = comp().target(hwnd_);
    root_ = comp().visual();
    border_ = comp().visual();
    strokeRoot_ = comp().visual();
    hintRoot_ = comp().visual();
    if (!target_ || !root_ || !border_ || !strokeRoot_ || !hintRoot_) return;
    // referenceVisual 為空時，FALSE 才是「疊在所有兄弟之上」
    root_->AddVisual(border_.get(), FALSE, nullptr);
    root_->AddVisual(strokeRoot_.get(), FALSE, nullptr);
    root_->AddVisual(hintRoot_.get(), FALSE, nullptr);
    target_->SetRoot(root_.get());
    ok_ = true;
}

void ScreenOverlay::setDrawing(bool on, Color c) {
    if (!on) end();
    drawing_ = on;
    border_->RemoveAllVisuals();
    if (on) {
        int t = int(std::lround(4 * screen_.scale));
        const Rect edges[] = {{0, 0, double(w()), double(t)}, {0, double(h() - t), double(w()), double(t)},
                              {0, double(t), double(t), double(h() - 2 * t)}, {double(w() - t), double(t), double(t), double(h() - 2 * t)}};
        for (auto& e : edges) {
            auto v = comp().visual();
            auto s = comp().surface(int(e.w), int(e.h));
            if (!v || !s) continue;
            comp().draw(s.get(), int(e.w), int(e.h), {0, 0, e.w, e.h}, [&](ID2D1RenderTarget* rt) {
                auto fill = gfx::color(rgb(c), 0.75);
                rt->Clear(&fill);
            });
            v->SetContent(s.get());
            v->SetOffsetX(float(e.x));
            v->SetOffsetY(float(e.y));
            border_->AddVisual(v.get(), FALSE, nullptr);
        }
    } else if (GetCapture() == hwnd_) {
        ReleaseCapture();
    }
    if (!on) setPassThrough(hwnd_, compositionEx, true); // 離開時立刻穿透；進入時由 capture() 最後才接管
    comp().commit();
    if (on) show(); else hideIfIdle();
}

/// 畫圖時整個視窗接收滑鼠。外框與提示都準備好才呼叫，避免準備期間滑鼠被還沒反應的視窗攔住。
void ScreenOverlay::capture() { setPassThrough(hwnd_, compositionEx, false); }

void ScreenOverlay::begin(Pt p) {
    end();
    auto& s = settings_();
    current_ = std::make_unique<StrokeModel>(s.tool, s.lineWidth * screen_.scale, screen_.scale, p);
    currentColor_ = s.color;
    currentVisual_ = comp().visual();
    currentSurface_ = comp().sparseSurface(w(), h());
    if (!currentVisual_ || !currentSurface_) { current_.reset(); return; }
    currentVisual_->SetContent(currentSurface_.get());
    strokeRoot_->AddVisual(currentVisual_.get(), FALSE, nullptr);
    dirty_ = current_->bounds();
    flush();
    show();
}

void ScreenOverlay::move(Pt p) {
    if (!current_) return;
    dirty_ = dirty_.united(current_->move(p));
    if (dirty_.empty() || flushTimer_) return;
    // 高回報率滑鼠每秒可送上千次移動，合併成最多約每秒 140 次重畫
    if (now() - lastDraw_ >= 0.007) flush();
    else flushTimer_ = timers().after(0.007, [this] { flushTimer_ = 0; flush(); });
}

void ScreenOverlay::flush() {
    timers().cancel(flushTimer_);
    if (!current_ || dirty_.empty()) return;
    Rect area = toRect(toRECT(dirty_));
    dirty_ = {};
    lastDraw_ = now();
    comp().draw(currentSurface_.get(), w(), h(), area, [&](ID2D1RenderTarget* rt) { gfx::drawStroke(rt, *current_, currentColor_, area); });
    comp().commit();
}

void ScreenOverlay::end() {
    if (!current_) return;
    flush();
    bool visible = current_->visible();
    Visual v = currentVisual_;
    current_.reset();
    currentVisual_.reset();
    currentSurface_.reset();
    if (!visible) {
        strokeRoot_->RemoveVisual(v.get());
        comp().commit();
        hideIfIdle();
        return;
    }
    auto& s = settings_();
    double fade = s.fadeSeconds;
    int id = nextStroke_++;
    // 停留期間畫面完全不變；到時間才把淡出交給系統，結束後再移除。每筆只喚醒兩次。
    strokes_[id] = {v, timers().after(s.holdSeconds, [this, id, fade] {
        auto& live = strokes_[id];
        comp().fade(live.visual.get(), fade);
        comp().commit();
        live.timer = timers().after(fade + 0.05, [this, id] {
            strokeRoot_->RemoveVisual(strokes_[id].visual.get());
            strokes_.erase(id);
            comp().commit();
            hideIfIdle();
        });
    })};
}

void ScreenOverlay::clear() {
    timers().cancel(flushTimer_);
    for (auto& [id, s] : strokes_) timers().cancel(s.timer);
    strokes_.clear();
    current_.reset();
    currentVisual_.reset();
    currentSurface_.reset();
    if (strokeRoot_) strokeRoot_->RemoveAllVisuals();
    comp().commit();
    hideIfIdle();
}

void ScreenOverlay::showHint(const std::string& text, Color c, bool persistent) {
    timers().cancel(hintTimer_);
    hintRoot_->RemoveAllVisuals();
    auto pill = gfx::makeHint(text, screen_.scale);
    hint_ = comp().visual();
    auto s = comp().surface(int(pill.w), int(pill.h));
    if (!hint_ || !s) return;
    comp().draw(s.get(), int(pill.w), int(pill.h), {0, 0, pill.w, pill.h}, [&](ID2D1RenderTarget* rt) { gfx::drawPill(rt, pill, 0, 0, &c); });
    hint_->SetContent(s.get());
    hint_->SetOffsetX(float(std::floor((w() - pill.w) / 2)));
    hint_->SetOffsetY(float(std::floor(48 * screen_.scale)));
    hintRoot_->AddVisual(hint_.get(), FALSE, nullptr);
    comp().commit();
    show();
    if (!persistent) hintTimer_ = timers().after(0.9, [this] {
        comp().fade(hint_.get(), 0.3);
        comp().commit();
        hintTimer_ = timers().after(0.35, [this] { hintTimer_ = 0; removeHint(); });
    });
}

void ScreenOverlay::removeHint() {
    timers().cancel(hintTimer_);
    hintRoot_->RemoveAllVisuals();
    hint_.reset();
    comp().commit();
    hideIfIdle();
}

void ScreenOverlay::show() {
    if (shown_) return;
    shown_ = true;
    SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
void ScreenOverlay::hideIfIdle() {
    if (!shown_ || drawing_ || current_ || !strokes_.empty() || hint_) return;
    shown_ = false;
    ShowWindow(hwnd_, SW_HIDE);
}

LRESULT ScreenOverlay::handle(UINT m, WPARAM w, LPARAM l) {
    Pt p{double(GET_X_LPARAM(l)), double(GET_Y_LPARAM(l))};
    switch (m) {
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (!drawing_ || (allow && !allow())) return 0;
            buttonDown_ = true;
            SetCapture(hwnd_);
            begin(p);
            return 0;
        case WM_MOUSEMOVE:
            if (drawing_ && (!allow || allow()) && buttonDown_) move(p);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            buttonDown_ = false;
            end();
            if (GetCapture() == hwnd_) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            buttonDown_ = false;
            end();
            return 0;
        case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: ValidateRect(hwnd_, nullptr); return 0;
        case WM_CLOSE: return 0;
    }
    return Window::handle(m, w, l);
}

// ---- Overlays ----

bool Overlays::ensure() {
    if (!list_.empty()) return true;
    if (!comp().ensure()) return false;
    for (auto& s : screens()) {
        auto o = std::make_unique<ScreenOverlay>(s, settings_);
        if (!o->ok()) continue;
        o->allow = [this] { return !allow || allow(); };
        list_.push_back(std::move(o));
    }
    return !list_.empty();
}

bool Overlays::setDrawing(const std::string* hint) {
    if (!hint && !drawing_) return true;
    drawing_ = hint != nullptr;
    hint_ = hint ? *hint : "";
    if (!ensure()) { drawing_ = false; return false; }
    for (auto& o : list_) {
        o->setDrawing(drawing_, settings_().color);
        if (drawing_) o->showHint(hint_, settings_().color, true);
        else o->removeHint();
    }
    if (drawing_) for (auto& o : list_) o->capture();
    if (drawing_ && raised) raised();
    return true;
}

void Overlays::flash(const std::string& text) {
    if (!ensure()) return;
    POINT p{};
    GetCursorPos(&p);
    ScreenOverlay* best = list_[0].get();
    for (auto& o : list_) if (o->screen().frame.contains(Pt{double(p.x), double(p.y)})) best = o.get();
    best->showHint(text, settings_().color, false);
}

void Overlays::clear() { for (auto& o : list_) o->clear(); }

void Overlays::rebuild() {
    for (auto& o : list_) if (o->ok()) { o->clear(); o->removeHint(); }
    list_.clear();
    if (drawing_) {
        std::string h = hint_;
        setDrawing(&h);
    }
}

// ---- KeyHud ----

bool KeyHud::place() {
    if (!comp().ensure()) return false;
    auto& s = settings_();
    auto all = screens();
    if (all.empty()) return false;
    Screen sc = all[0];
    if (s.keyScreen == "mouse") {
        POINT p{};
        GetCursorPos(&p);
        sc = screenAt(p);
    } else {
        for (auto& x : all) if (x.id == s.keyScreen) sc = x;
    }
    Rect f = hudFrame(sc.work, s.keyPosition, s.keyFontSize * sc.scale, sc.scale);
    if (!hwnd_) {
        if (!create(L"LivePen.Keys", L"LivePen 按鍵", compositionEx | passThroughExStyle, WS_POPUP, toRECT(f))) return false;
        markNotFullscreen(hwnd_);
        setPassThrough(hwnd_, compositionEx, true);
        target_ = comp().target(hwnd_);
        root_ = comp().visual();
        row_ = comp().visual();
        if (!target_ || !root_ || !row_) { close(); return false; }
        root_->AddVisual(row_.get(), FALSE, nullptr);
        target_->SetRoot(root_.get());
    }
    scale_ = sc.scale;
    frame_ = f;
    SetWindowPos(hwnd_, HWND_TOPMOST, int(f.x), int(f.y), int(f.w), int(f.h), SWP_NOACTIVATE);
    return true;
}

void KeyHud::show(const std::string& text) {
    auto& s = settings_();
    bool restarted = history_.push(text, now(), s.keyDwell);
    if (restarted || !hwnd_) {
        if (!place()) { history_.clear(); return; }
        row_->RemoveAllVisuals();
        cells_.clear();
    }
    double font = s.keyFontSize * scale_;
    auto pill = gfx::makePill(text, font);
    // 單獨一格就放不下（超小螢幕配超大字）：縮小這一格
    if (pill.w > frame_.w) pill = gfx::makePill(text, font * frame_.w / pill.w * 0.97);
    Cell c{comp().visual(), pill.w};
    auto surface = comp().surface(int(pill.w), int(pill.h));
    if (!c.visual || !surface) { clear(); return; }
    comp().draw(surface.get(), int(pill.w), int(pill.h), {0, 0, pill.w, pill.h}, [&](ID2D1RenderTarget* rt) { gfx::drawPill(rt, pill, 0, 0); });
    c.visual->SetContent(surface.get());
    c.visual->SetOffsetY(float(std::floor((frame_.h - pill.h) / 2)));
    row_->AddVisual(c.visual.get(), FALSE, nullptr);
    cells_.push_back(c);

    // 只畫新增的一格，其餘最多平移
    std::vector<double> widths;
    for (auto& x : cells_) widths.push_back(x.w);
    auto layout = layoutRow(widths, font * 0.3, frame_.w, s.keyPosition);
    for (size_t i = 0; i < layout.dropped; i++) row_->RemoveVisual(cells_[i].visual.get());
    cells_.erase(cells_.begin(), cells_.begin() + long(layout.dropped));
    history_.dropOldest(layout.dropped);
    for (size_t i = 0; i < cells_.size(); i++) cells_[i].visual->SetOffsetX(float(layout.xs[i]));
    restartFade();
    if (!shown_) {
        shown_ = true;
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (visibleChanged) visibleChanged(true);
    }
}

void KeyHud::extend() {
    if (!shown_ || history_.entries().empty()) return;
    history_.extend(now());
    restartFade();
}

void KeyHud::restartFade() {
    timers().cancel(timer_);
    comp().show(row_.get());
    comp().commit();
    timer_ = timers().after(settings_().keyDwell, [this] {
        comp().fade(row_.get(), 0.4);
        comp().commit();
        timer_ = timers().after(0.45, [this] { timer_ = 0; clear(); });
    });
}

void KeyHud::clear() {
    timers().cancel(timer_);
    history_.clear();
    cells_.clear();
    if (row_) {
        row_->RemoveAllVisuals();
        comp().commit();
    }
    if (shown_) {
        shown_ = false;
        ShowWindow(hwnd_, SW_HIDE);
        if (visibleChanged) visibleChanged(false);
    }
}

void KeyHud::close() {
    clear();
    target_.reset();
    root_.reset();
    row_.reset();
    destroy();
}

} // namespace lp
