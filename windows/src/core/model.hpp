// 與平台無關的資料與計算。座標一律是 Windows 慣例：y 向下、單位為實體像素。
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace lp {

struct Pt { double x = 0, y = 0; bool operator==(const Pt&) const = default; };
struct Sz { double w = 0, h = 0; };
struct Rect {
    double x = 0, y = 0, w = 0, h = 0;
    double right() const { return x + w; }
    double bottom() const { return y + h; }
    Pt center() const { return {x + w / 2, y + h / 2}; }
    bool empty() const { return w <= 0 || h <= 0; }
    bool contains(Pt p) const { return p.x >= x && p.x < right() && p.y >= y && p.y < bottom(); }
    bool contains(const Rect& r) const { return r.x >= x && r.y >= y && r.right() <= right() && r.bottom() <= bottom(); }
    bool intersects(const Rect& r) const { return x < r.right() && r.x < right() && y < r.bottom() && r.y < bottom(); }
    Rect inflated(double d) const { return {x - d, y - d, w + 2 * d, h + 2 * d}; }
    Rect united(const Rect& r) const;
    static Rect around(const std::vector<Pt>& pts);
};

// ---- 列舉。id 存進設定檔，title 給人看 ----
struct Name { const char* id; const char* title; };

enum class Tool { arrow, line, freehand };
inline constexpr std::array<Name, 3> toolNames{{{"arrow", "箭頭"}, {"line", "直線"}, {"freehand", "自由筆跡"}}};

enum class Color { red, orange, yellow, green, cyan, magenta, white };
inline constexpr std::array<Name, 7> colorNames{{{"red", "紅"}, {"orange", "橘"}, {"yellow", "黃"}, {"green", "綠"}, {"cyan", "藍"}, {"magenta", "桃紅"}, {"white", "白"}}};

enum class HudPos { bottomLeft, bottomCenter, bottomRight, topLeft, topCenter, topRight };
inline constexpr std::array<Name, 6> hudPosNames{{{"bottomLeft", "左下角"}, {"bottomCenter", "下方中間"}, {"bottomRight", "右下角"}, {"topLeft", "左上角"}, {"topCenter", "上方中間"}, {"topRight", "右上角"}}};

enum class BarMode { edgeHide, pinned, full };
inline constexpr std::array<Name, 3> barModeNames{{{"edgeHide", "靠邊隱藏，滑鼠靠近再出現"}, {"pinned", "只留常用按鈕，滑鼠移上去再展開"}, {"full", "一直全部顯示"}}};

enum class BarItem { draw, arrow, line, freehand, color, clear, keys, settings };
inline constexpr std::array<Name, 8> barItemNames{{{"draw", "持續畫圖模式"}, {"arrow", "箭頭"}, {"line", "直線"}, {"freehand", "自由筆跡"}, {"color", "切換顏色"}, {"clear", "清除全部筆跡"}, {"keys", "顯示鍵盤操作"}, {"settings", "設定"}}};

enum class BarEdge { left, right, top, bottom };
inline constexpr std::array<Name, 4> barEdgeNames{{{"left", "左"}, {"right", "右"}, {"top", "上"}, {"bottom", "下"}}};

template <class E, size_t N> E nextOf(E e, const std::array<Name, N>&) { return E((size_t(e) + 1) % N); }

// ---- 顏色 ----
struct Rgb {
    double r, g, b;
    double luminance() const;               // WCAG 相對亮度
    double contrast(const Rgb& o) const;
};
Rgb rgb(Color c);
/// 所有顏色共用的深色描邊：淺色背景靠描邊、深色背景靠本色
inline constexpr Rgb outlineColor{0.05, 0.05, 0.08};

// ---- 畫圖／隱藏狀態機。只有 drawing() 時覆蓋視窗才接收滑鼠 ----
struct DrawState {
    bool toggled = false, holding = false, hidden = false;
    bool drawing() const { return !hidden && (toggled || holding); }
    void toggle() { if (!hidden) toggled = !toggled; }
    void holdBegan() { if (!hidden) holding = true; }
    void holdEnded() { holding = false; }
    void exit() { toggled = holding = false; }
    void toggleHidden() { exit(); hidden = !hidden; }
    bool operator==(const DrawState&) const = default;
};

// ---- 幾何 ----
inline constexpr double minimumLength = 6; // 96 DPI 下，拖曳短於此距離視為誤點

/// 箭頭輪廓，依序：左尾、左頸、左翼、尖端、右翼、右頸、右尾。太短時沒有值。
std::optional<std::array<Pt, 7>> arrowOutline(Pt start, Pt end, double width, double scale = 1);

/// 二次貝茲曲線段；直線時 ctrl 在中點
struct Quad { Pt from, ctrl, to; };
/// 以中點二次曲線平滑。fromMid/toMid 讓長筆跡分段後接縫連續。
std::vector<Quad> smoothPath(const std::vector<Pt>& pts, bool fromMid = false, bool toMid = false);

/// 一筆的資料。自由筆跡切成固定大小的段落，讓每次滑鼠移動的成本不隨長度增加。
class StrokeModel {
public:
    struct Chunk { std::vector<Quad> path; Rect bounds; };
    static constexpr size_t chunkSize = 40;

    StrokeModel(Tool tool, double width, double scale, Pt start);
    /// 回傳需要重畫的範圍；沒有變化時為空
    Rect move(Pt p);
    bool visible() const { return visible_; }
    Tool tool() const { return tool_; }
    double width() const { return width_; }
    double outlineWidth() const { return outline_; }
    const std::optional<std::array<Pt, 7>>& arrow() const { return arrow_; }
    const std::vector<Chunk>& chunks() const { return chunks_; }
    Rect bounds() const;
private:
    Chunk makeChunk(bool toMid) const;
    double pad() const { return width_ / 2 + outline_ + 2; }
    Tool tool_;
    double width_, outline_, scale_;
    Pt start_;
    std::vector<Pt> points_;
    bool fromMid_ = false, visible_ = false;
    std::optional<std::array<Pt, 7>> arrow_;
    std::vector<Chunk> chunks_;
};

// ---- 版面 ----
Rect hudFrame(const Rect& work, HudPos pos, double fontPx, double scale);

struct RowLayout { size_t dropped = 0; std::vector<double> xs; };
/// 由左到右排列；放不下時從最舊的開始捨棄，但至少留下最新一格。xs 只含留下的。
RowLayout layoutRow(const std::vector<double>& widths, double gap, double maxWidth, HudPos pos);

namespace bar {
inline bool vertical(BarEdge e) { return e == BarEdge::left || e == BarEdge::right; }
/// 放開拖曳後吸附哪一邊；force 時一定吸附最近的邊
std::optional<BarEdge> edgeFor(const Rect& f, const Rect& area, bool force, double scale = 1);
/// 收起與展開共用同一個中心，所以展開後一定蓋住原本的把手
Rect frame(Sz size, Pt center, std::optional<BarEdge> edge, const Rect& area);
}

} // namespace lp
