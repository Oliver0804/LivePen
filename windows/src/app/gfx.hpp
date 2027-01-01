// Direct2D 繪圖。螢幕上的覆蓋層、工具列與設定預覽共用同一套畫法。
#pragma once
#include "win.hpp"
#include <d2d1_1.h>
#include <dwrite.h>

namespace lp::gfx {

ID2D1Factory1* d2d();
IDWriteFactory* dwrite();
inline D2D1_COLOR_F color(Rgb c, double a = 1) { return {float(c.r), float(c.g), float(c.b), float(a)}; }
inline D2D1_RECT_F rectF(const Rect& r) { return {float(r.x), float(r.y), float(r.right()), float(r.bottom())}; }

/// 只畫與 clip 相交的段落；clip 為空時全部畫
void drawStroke(ID2D1RenderTarget* rt, const StrokeModel& s, Color c, const Rect& clip = {});

/// 圓角文字膠囊，按鍵與提示共用
struct Pill {
    Com<IDWriteTextLayout> layout;
    double font = 0, leading = 0, w = 0, h = 0, textW = 0, textH = 0;
    bool round = false;
};
Pill makePill(const std::string& text, double fontPx, double leading = 0);
Pill makeHint(const std::string& text, double scale);
/// 左上角畫在 (x, y)。dot：提示左側的顏色圓點
void drawPill(ID2D1RenderTarget* rt, const Pill& p, double x, double y, const Color* dot = nullptr);

enum class Icon { pen, arrow, line, freehand, trash, keyboard, gear, close, eyeOff };
void drawIcon(ID2D1RenderTarget* rt, Icon i, const Rect& box, D2D1_COLOR_F c);
void drawSwatch(ID2D1RenderTarget* rt, Color c, const Rect& box, bool ring, D2D1_COLOR_F ringColor);

/// 用軟體算圖畫到 32 位元、預乘透明度的點陣圖。用於工具列、圖示與預覽，不需要顯示卡資源。
HBITMAP renderBitmap(int w, int h, const std::function<void(ID2D1RenderTarget*)>& draw);
HICON iconFromBitmap(HBITMAP bmp, int size); // 接管 bmp
void drawAppIcon(ID2D1RenderTarget* rt, double size);

} // namespace lp::gfx
