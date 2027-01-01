#include "model.hpp"

namespace lp {

Rect Rect::united(const Rect& r) const {
    if (empty()) return r;
    if (r.empty()) return *this;
    double l = std::min(x, r.x), t = std::min(y, r.y);
    return {l, t, std::max(right(), r.right()) - l, std::max(bottom(), r.bottom()) - t};
}

Rect Rect::around(const std::vector<Pt>& pts) {
    if (pts.empty()) return {};
    double l = pts[0].x, t = pts[0].y, r = l, b = t;
    for (auto p : pts) { l = std::min(l, p.x); t = std::min(t, p.y); r = std::max(r, p.x); b = std::max(b, p.y); }
    return {l, t, r - l, b - t};
}

double Rgb::luminance() const {
    auto f = [](double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b);
}
double Rgb::contrast(const Rgb& o) const {
    double a = luminance(), b2 = o.luminance();
    return (std::max(a, b2) + 0.05) / (std::min(a, b2) + 0.05);
}

Rgb rgb(Color c) {
    static constexpr Rgb table[] = {{1.00, 0.23, 0.19}, {1.00, 0.58, 0.00}, {1.00, 0.90, 0.00}, {0.19, 0.90, 0.35},
                                    {0.10, 0.70, 1.00}, {1.00, 0.28, 0.75}, {1.00, 1.00, 1.00}};
    return table[size_t(c)];
}

std::optional<std::array<Pt, 7>> arrowOutline(Pt s, Pt e, double w, double scale) {
    double dx = e.x - s.x, dy = e.y - s.y, len = std::hypot(dx, dy);
    if (len < minimumLength * scale) return {};
    double ux = dx / len, uy = dy / len;
    // 短箭頭等比縮小頭部，避免頭比整支還長
    double head = std::min(w * 4, len * 0.6), headHalf = head * 0.55, shaft = std::min(w / 2, headHalf * 0.5);
    auto p = [&](double along, double side) { return Pt{s.x + ux * along - uy * side, s.y + uy * along + ux * side}; };
    double neck = len - head * 0.85, wing = len - head;
    // 尾端收細，方向更明顯
    return std::array<Pt, 7>{p(0, shaft * 0.45), p(neck, shaft), p(wing, headHalf), e, p(wing, -headHalf), p(neck, -shaft), p(0, -shaft * 0.45)};
}

static Pt mid(Pt a, Pt b) { return {(a.x + b.x) / 2, (a.y + b.y) / 2}; }

std::vector<Quad> smoothPath(const std::vector<Pt>& pts, bool fromMid, bool toMid) {
    std::vector<Quad> out;
    if (pts.empty()) return out;
    if (pts.size() == 1) {
        Pt q{pts[0].x + 0.01, pts[0].y};
        out.push_back({pts[0], mid(pts[0], q), q});
        return out;
    }
    Pt cur = fromMid ? mid(pts[0], pts[1]) : pts[0];
    for (size_t i = 1; i + 1 < pts.size(); i++) {
        Pt m = mid(pts[i], pts[i + 1]);
        out.push_back({cur, pts[i], m});
        cur = m;
    }
    if (!toMid) out.push_back({cur, mid(cur, pts.back()), pts.back()});
    return out;
}

StrokeModel::StrokeModel(Tool tool, double width, double scale, Pt start)
    : tool_(tool), width_(width), outline_(std::max(1.5 * scale, width * 0.18)), scale_(scale), start_(start), points_{start} {
    if (tool == Tool::freehand) { chunks_.push_back(makeChunk(false)); visible_ = true; }
}

StrokeModel::Chunk StrokeModel::makeChunk(bool toMid) const {
    // 二次曲線不會超出控制點的外框
    return {smoothPath(points_, fromMid_, toMid), Rect::around(points_).inflated(pad())};
}

Rect StrokeModel::bounds() const {
    if (arrow_) return Rect::around({arrow_->begin(), arrow_->end()}).inflated(outline_ + 2);
    Rect r;
    for (auto& c : chunks_) r = r.united(c.bounds);
    return r;
}

Rect StrokeModel::move(Pt p) {
    if (tool_ == Tool::freehand) {
        if (std::hypot(p.x - points_.back().x, p.y - points_.back().y) < 1.5 * scale_) return {};
        points_.push_back(p);
        // 只有最後三點附近的曲線會改變
        size_t n = points_.size(), from = n > 4 ? n - 4 : 0;
        Rect dirty = Rect::around({points_.begin() + long(from), points_.end()}).inflated(pad());
        if (n >= chunkSize) {
            chunks_.back() = makeChunk(true);
            points_.erase(points_.begin(), points_.end() - 2);
            fromMid_ = true;
            chunks_.push_back(makeChunk(false));
        } else {
            chunks_.back() = makeChunk(false);
        }
        return dirty;
    }
    Rect old = bounds();
    if (tool_ == Tool::arrow) {
        arrow_ = arrowOutline(start_, p, width_, scale_);
        visible_ = arrow_.has_value();
    } else {
        visible_ = std::hypot(p.x - start_.x, p.y - start_.y) >= minimumLength * scale_;
        chunks_.clear();
        if (visible_) {
            points_ = {start_, p};
            chunks_.push_back(makeChunk(false));
        }
    }
    return old.united(bounds());
}

Rect hudFrame(const Rect& a, HudPos pos, double fontPx, double scale) {
    double m = std::min(32 * scale, a.w * 0.05), h = std::ceil(fontPx * 1.9);
    bool top = pos >= HudPos::topLeft;
    return {std::floor(a.x + m), std::floor(top ? a.y + m : a.bottom() - m - h), std::floor(a.w - m * 2), h};
}

RowLayout layoutRow(const std::vector<double>& w, double gap, double maxW, HudPos pos) {
    RowLayout r;
    double total = -gap;
    for (double v : w) total += v + gap;
    while (total > maxW && r.dropped + 1 < w.size()) total -= w[r.dropped++] + gap;
    double x = 0;
    if (pos == HudPos::bottomCenter || pos == HudPos::topCenter) x = std::floor((maxW - total) / 2);
    if (pos == HudPos::bottomRight || pos == HudPos::topRight) x = std::floor(maxW - total);
    x = std::max(0.0, x);
    for (size_t i = r.dropped; i < w.size(); i++) { r.xs.push_back(x); x += w[i] + gap; }
    return r;
}

namespace bar {
std::optional<BarEdge> edgeFor(const Rect& f, const Rect& a, bool force, double scale) {
    const double d[] = {f.x - a.x, a.right() - f.right(), f.y - a.y, a.bottom() - f.bottom()};
    size_t i = size_t(std::min_element(d, d + 4) - d);
    if (force || d[i] <= 40 * scale) return BarEdge(i);
    return {};
}
Rect frame(Sz s, Pt c, std::optional<BarEdge> edge, const Rect& a) {
    double x = std::min(std::max(c.x - s.w / 2, a.x), std::max(a.x, a.right() - s.w));
    double y = std::min(std::max(c.y - s.h / 2, a.y), std::max(a.y, a.bottom() - s.h));
    if (edge) switch (*edge) {
        case BarEdge::left: x = a.x; break;
        case BarEdge::right: x = a.right() - s.w; break;
        case BarEdge::top: y = a.y; break;
        case BarEdge::bottom: y = a.bottom() - s.h; break;
    }
    return {std::round(x), std::round(y), s.w, s.h};
}
}

} // namespace lp
