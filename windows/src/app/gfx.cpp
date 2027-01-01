#include "gfx.hpp"
#include <wincodec.h>

namespace lp::gfx {

ID2D1Factory1* d2d() {
    static Com<ID2D1Factory1> f = [] {
        Com<ID2D1Factory1> p;
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), nullptr, p.outVoid());
        return p;
    }();
    return f.get();
}
IDWriteFactory* dwrite() {
    static Com<IDWriteFactory> f = [] {
        Com<IDWriteFactory> p;
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(p.out()));
        return p;
    }();
    return f.get();
}
static ID2D1StrokeStyle* roundStyle() {
    static Com<ID2D1StrokeStyle> s = [] {
        Com<ID2D1StrokeStyle> p;
        D2D1_STROKE_STYLE_PROPERTIES sp{D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND, 10, D2D1_DASH_STYLE_SOLID, 0};
        static_cast<ID2D1Factory*>(d2d())->CreateStrokeStyle(sp, nullptr, 0, p.out());
        return p;
    }();
    return s.get();
}
static D2D1_POINT_2F pf(Pt p) { return {float(p.x), float(p.y)}; }
static Com<ID2D1SolidColorBrush> brush(ID2D1RenderTarget* rt, D2D1_COLOR_F c) {
    Com<ID2D1SolidColorBrush> b;
    rt->CreateSolidColorBrush(c, b.out());
    return b;
}
static Com<ID2D1PathGeometry> geometry(const std::function<void(ID2D1GeometrySink*)>& f) {
    Com<ID2D1PathGeometry> g;
    Com<ID2D1GeometrySink> sink;
    static_cast<ID2D1Factory*>(d2d())->CreatePathGeometry(g.out());
    if (g && SUCCEEDED(g->Open(sink.out()))) { f(sink.get()); sink->Close(); }
    return g;
}

void drawStroke(ID2D1RenderTarget* rt, const StrokeModel& s, Color c, const Rect& clip) {
    if (!s.visible()) return;
    auto dark = brush(rt, color(outlineColor)), main = brush(rt, color(rgb(c)));
    if (!dark || !main) return;
    if (auto& a = s.arrow()) {
        auto g = geometry([&](ID2D1GeometrySink* k) {
            k->BeginFigure(pf((*a)[0]), D2D1_FIGURE_BEGIN_FILLED);
            for (int i = 1; i < 7; i++) k->AddLine(pf((*a)[size_t(i)]));
            k->EndFigure(D2D1_FIGURE_END_CLOSED);
        });
        rt->DrawGeometry(g.get(), dark.get(), float(s.outlineWidth() * 2), roundStyle());
        rt->FillGeometry(g.get(), dark.get());
        rt->FillGeometry(g.get(), main.get());
        return;
    }
    std::vector<Com<ID2D1PathGeometry>> parts;
    for (auto& chunk : s.chunks())
        if (!chunk.path.empty() && (clip.empty() || chunk.bounds.intersects(clip)))
            parts.push_back(geometry([&](ID2D1GeometrySink* k) {
                k->BeginFigure(pf(chunk.path[0].from), D2D1_FIGURE_BEGIN_HOLLOW);
                for (auto& q : chunk.path) {
                    D2D1_QUADRATIC_BEZIER_SEGMENT b{pf(q.ctrl), pf(q.to)};
                    k->AddQuadraticBezier(&b);
                }
                k->EndFigure(D2D1_FIGURE_END_OPEN);
            }));
    // 先畫完全部描邊再畫本色，分段的接縫才看不出來
    for (auto& g : parts) rt->DrawGeometry(g.get(), dark.get(), float(s.width() + s.outlineWidth() * 2), roundStyle());
    for (auto& g : parts) rt->DrawGeometry(g.get(), main.get(), float(s.width()), roundStyle());
}

Pill makePill(const std::string& text, double font, double leading) {
    Pill p;
    p.font = font;
    p.leading = leading;
    Com<IDWriteTextFormat> f;
    // 中文與箭頭由 DirectWrite 自動改用系統的對應字型
    dwrite()->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, float(font), L"zh-TW", f.out());
    if (!f) return p;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    // 固定行高，混用不同字型時每一格仍一樣高
    f->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM, float(font * 1.2), float(font * 0.95));
    auto w = wide(text);
    dwrite()->CreateTextLayout(w.data(), UINT32(w.size()), f.get(), 100000, 1000, p.layout.out());
    if (!p.layout) return p;
    DWRITE_TEXT_METRICS m{};
    p.layout->GetMetrics(&m);
    p.textW = m.widthIncludingTrailingWhitespace;
    p.textH = font * 1.2;
    p.h = std::ceil(p.textH + font * 0.56);
    p.w = std::ceil(std::max(p.textW + font + leading, p.h));
    return p;
}
Pill makeHint(const std::string& text, double scale) {
    Pill p = makePill(text, 16 * scale, 20 * scale);
    p.round = true;
    return p;
}

void drawPill(ID2D1RenderTarget* rt, const Pill& p, double x, double y, const Color* dot) {
    double line = std::max(1.0, p.font / 24), r = p.round ? p.h / 2 : p.font * 0.35;
    auto bg = brush(rt, {0.07f, 0.07f, 0.1f, 0.88f}), edge = brush(rt, {1, 1, 1, 0.35f}), fg = brush(rt, {1, 1, 1, 1});
    if (!bg || !edge || !fg || !p.layout) return;
    D2D1_ROUNDED_RECT outer{rectF({x, y, p.w, p.h}), float(r), float(r)};
    D2D1_ROUNDED_RECT inner{rectF({x + line / 2, y + line / 2, p.w - line, p.h - line}), float(r - line / 2), float(r - line / 2)};
    rt->FillRoundedRectangle(&outer, bg.get());
    rt->DrawRoundedRectangle(&inner, edge.get(), float(line), nullptr);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->DrawTextLayout({float(x + p.leading + (p.w - p.leading - p.textW) / 2), float(y + (p.h - p.textH) / 2)}, p.layout.get(), fg.get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
    if (dot) {
        double s = p.font / 16;
        D2D1_ELLIPSE e{{float(x + 17 * s), float(y + p.h / 2)}, float(6 * s), float(6 * s)};
        auto c = brush(rt, color(rgb(*dot))), ring = brush(rt, {1, 1, 1, 0.8f});
        rt->FillEllipse(&e, c.get());
        rt->DrawEllipse(&e, ring.get(), float(s), nullptr);
    }
}

/// 圖示以 24×24 的格子描述
void drawIcon(ID2D1RenderTarget* rt, Icon icon, const Rect& box, D2D1_COLOR_F c) {
    auto b = brush(rt, c);
    if (!b) return;
    double k = box.w / 24;
    auto P = [&](double x, double y) { return D2D1_POINT_2F{float(box.x + x * k), float(box.y + y * k)}; };
    float w = float(1.9 * k);
    auto poly = [&](std::initializer_list<Pt> pts, bool close = false, bool fill = false) {
        auto g = geometry([&](ID2D1GeometrySink* s) {
            auto i = pts.begin();
            s->BeginFigure(P(i->x, i->y), fill ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
            for (++i; i != pts.end(); ++i) s->AddLine(P(i->x, i->y));
            s->EndFigure(close ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
        });
        if (fill) rt->FillGeometry(g.get(), b.get());
        rt->DrawGeometry(g.get(), b.get(), w, roundStyle());
    };
    auto rounded = [&](double x, double y, double ww, double hh, double r) {
        D2D1_ROUNDED_RECT rr{{P(x, y).x, P(x, y).y, P(x + ww, y + hh).x, P(x + ww, y + hh).y}, float(r * k), float(r * k)};
        rt->DrawRoundedRectangle(&rr, b.get(), w, nullptr);
    };
    auto curve = [&](Pt from, std::initializer_list<std::array<Pt, 3>> beziers) {
        auto g = geometry([&](ID2D1GeometrySink* s) {
            s->BeginFigure(P(from.x, from.y), D2D1_FIGURE_BEGIN_HOLLOW);
            for (auto& z : beziers) {
                D2D1_BEZIER_SEGMENT seg{P(z[0].x, z[0].y), P(z[1].x, z[1].y), P(z[2].x, z[2].y)};
                s->AddBezier(&seg);
            }
            s->EndFigure(D2D1_FIGURE_END_OPEN);
        });
        rt->DrawGeometry(g.get(), b.get(), w, roundStyle());
    };
    switch (icon) {
        case Icon::pen:
            poly({{4, 20}, {5.2, 15}, {16, 4.2}, {19.8, 8}, {9, 18.8}}, true);
            poly({{13.2, 7}, {17, 10.8}});
            break;
        case Icon::arrow: poly({{5, 19}, {18.5, 5.5}}); poly({{9.5, 5}, {19, 5}, {19, 14.5}}); break;
        case Icon::line: poly({{5, 19}, {19, 5}}); break;
        case Icon::freehand: curve({3.5, 15}, {{{{6, 4}, {11, 4}, {10, 12}}}, {{{9, 20}, {14, 20}, {15, 13}}}, {{{16, 7}, {19, 7}, {20.5, 11}}}}); break;
        case Icon::trash:
            poly({{4, 6.5}, {20, 6.5}});
            poly({{9, 6.5}, {9.6, 3.8}, {14.4, 3.8}, {15, 6.5}});
            poly({{6, 6.5}, {7, 20.2}, {17, 20.2}, {18, 6.5}});
            poly({{10.2, 10.5}, {10.5, 16.5}});
            poly({{13.8, 10.5}, {13.5, 16.5}});
            break;
        case Icon::keyboard:
            rounded(2.5, 6, 19, 12.5, 2.2);
            for (double x : {6.3, 10.1, 13.9, 17.7}) poly({{x, 10}, {x + 0.01, 10}});
            poly({{8, 14.6}, {16, 14.6}});
            break;
        case Icon::gear: {
            for (int i = 0; i < 8; i++) {
                double a = i * 0.7853981634;
                poly({{12 + 7.2 * std::cos(a), 12 + 7.2 * std::sin(a)}, {12 + 9.3 * std::cos(a), 12 + 9.3 * std::sin(a)}});
            }
            D2D1_ELLIPSE big{P(12, 12), float(6.6 * k), float(6.6 * k)}, hole{P(12, 12), float(2.4 * k), float(2.4 * k)};
            rt->DrawEllipse(&big, b.get(), w, nullptr);
            rt->DrawEllipse(&hole, b.get(), w, nullptr);
            break;
        }
        case Icon::close: poly({{6, 6}, {18, 18}}); poly({{18, 6}, {6, 18}}); break;
        case Icon::eyeOff: {
            curve({2.5, 12}, {{{{6, 5}, {18, 5}, {21.5, 12}}}, {{{18, 19}, {6, 19}, {2.5, 12}}}});
            D2D1_ELLIPSE e{P(12, 12), float(2.8 * k), float(2.8 * k)};
            rt->DrawEllipse(&e, b.get(), w, nullptr);
            poly({{4, 20}, {20, 4}});
            break;
        }
    }
}

void drawSwatch(ID2D1RenderTarget* rt, Color c, const Rect& box, bool ring, D2D1_COLOR_F ringColor) {
    auto fill = brush(rt, color(rgb(c))), edge = brush(rt, color(outlineColor, 0.5)), rb = brush(rt, ringColor);
    double k = box.w / 20;
    auto oval = [&](double inset) {
        return D2D1_ELLIPSE{{float(box.x + box.w / 2), float(box.y + box.h / 2)}, float(box.w / 2 - inset * k), float(box.h / 2 - inset * k)};
    };
    auto e = oval(ring ? 4 : 2.5);
    if (ring) { auto o = oval(1); rt->DrawEllipse(&o, rb.get(), float(2 * k), nullptr); }
    rt->FillEllipse(&e, fill.get());
    rt->DrawEllipse(&e, edge.get(), float(k), nullptr);
}

HBITMAP renderBitmap(int w, int h, const std::function<void(ID2D1RenderTarget*)>& draw) {
    static Com<IWICImagingFactory> wic = [] {
        Com<IWICImagingFactory> p;
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), p.outVoid());
        return p;
    }();
    Com<IWICBitmap> bmp;
    Com<ID2D1RenderTarget> rt;
    if (!wic || w <= 0 || h <= 0 || FAILED(wic->CreateBitmap(UINT(w), UINT(h), GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, bmp.out()))) return nullptr;
    D2D1_RENDER_TARGET_PROPERTIES rp{D2D1_RENDER_TARGET_TYPE_SOFTWARE, {DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED}, 96, 96, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT};
    if (FAILED(static_cast<ID2D1Factory*>(d2d())->CreateWicBitmapRenderTarget(bmp.get(), &rp, rt.out()))) return nullptr;
    rt->BeginDraw();
    D2D1_COLOR_F clear{0, 0, 0, 0};
    rt->Clear(&clear);
    draw(rt.get());
    if (FAILED(rt->EndDraw(nullptr, nullptr))) return nullptr;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP out = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (out) bmp->CopyPixels(nullptr, UINT(w * 4), UINT(w * h * 4), static_cast<BYTE*>(bits));
    return out;
}

HICON iconFromBitmap(HBITMAP bmp, int size) {
    if (!bmp) return nullptr;
    HBITMAP mask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii{TRUE, 0, 0, mask, bmp};
    HICON i = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(bmp);
    return i;
}

void drawAppIcon(ID2D1RenderTarget* rt, double n) {
    auto bg = brush(rt, {0.10f, 0.11f, 0.16f, 1});
    D2D1_ROUNDED_RECT r{rectF({n * 0.03, n * 0.03, n * 0.94, n * 0.94}), float(n * 0.22), float(n * 0.22)};
    rt->FillRoundedRectangle(&r, bg.get());
    StrokeModel s(Tool::arrow, n * 0.13, n / 256, {n * 0.22, n * 0.78});
    s.move({n * 0.78, n * 0.22});
    drawStroke(rt, s, Color::red);
}

} // namespace lp::gfx
