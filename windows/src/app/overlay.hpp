// 每個螢幕一片的畫圖覆蓋層，以及按鍵列
#pragma once
#include "comp.hpp"
#include <memory>

namespace lp {

using GetSettings = std::function<const Settings&()>;

class ScreenOverlay : public Window {
public:
    ScreenOverlay(const Screen& s, GetSettings settings);
    bool ok() const { return ok_; }
    const Screen& screen() const { return screen_; }
    void setDrawing(bool on, Color c);
    void capture();
    void begin(Pt p);
    void move(Pt p);
    void end();
    void clear();
    /// persistent 為 false 時短暫顯示後淡出
    void showHint(const std::string& text, Color c, bool persistent);
    void removeHint();
    bool shown() const { return shown_; }
    bool drawing() const { return drawing_; }
    size_t strokes() const { return strokes_.size() + (current_ ? 1 : 0); }
    /// 每次滑鼠動作前詢問；回傳 false 就不畫
    std::function<bool()> allow;
protected:
    LRESULT handle(UINT m, WPARAM w, LPARAM l) override;
private:
    struct Live { Visual visual; UINT_PTR timer = 0; };
    void flush();
    void show();
    void hideIfIdle();
    int w() const { return int(screen_.frame.w); }
    int h() const { return int(screen_.frame.h); }

    Screen screen_;
    GetSettings settings_;
    Com<IDCompositionTarget> target_;
    Visual root_, border_, strokeRoot_, hintRoot_, hint_;
    bool ok_ = false, drawing_ = false, shown_ = false;
    int borderColor_ = -1;
    // 正在畫的一筆
    std::unique_ptr<StrokeModel> current_;
    Color currentColor_{};
    Visual currentVisual_;
    Com<IDCompositionSurface> currentSurface_;
    Rect dirty_;
    double lastDraw_ = 0;
    UINT_PTR flushTimer_ = 0, hintTimer_ = 0;
    std::map<int, Live> strokes_; // 正在停留或淡出
    int nextStroke_ = 0;
    bool buttonDown_ = false;
};

class Overlays {
public:
    explicit Overlays(GetSettings s) : settings_(std::move(s)) {}
    /// hint 有值代表進入畫圖模式。無法建立畫面時回傳 false，呼叫端必須離開畫圖模式。
    bool setDrawing(const std::string* hint);
    void flash(const std::string& text); // 只出現在滑鼠所在螢幕
    void clear();
    void rebuild(); // 螢幕增減、解析度或縮放改變、顯示卡重設
    std::function<bool()> allow;
    std::function<void()> raised; // 覆蓋層升到最上面之後，讓工具列回到它上面
    const std::vector<std::unique_ptr<ScreenOverlay>>& all() const { return list_; }
private:
    bool ensure();
    GetSettings settings_;
    std::vector<std::unique_ptr<ScreenOverlay>> list_;
    std::string hint_;
    bool drawing_ = false;
};

class KeyHud : public Window {
public:
    explicit KeyHud(GetSettings s) : settings_(std::move(s)) {}
    void show(const std::string& text);
    void extend();
    void clear();
    void close(); // 連同視窗一起釋放
    bool visible() const { return shown_; }
    const std::vector<std::string>& entries() const { return history_.entries(); }
    std::function<void(bool)> visibleChanged;
private:
    struct Cell { Visual visual; double w = 0; };
    bool place();
    void restartFade();
    GetSettings settings_;
    Com<IDCompositionTarget> target_;
    Visual root_, row_;
    std::vector<Cell> cells_;
    KeyHistory history_;
    Rect frame_;
    double scale_ = 1;
    bool shown_ = false;
    UINT_PTR timer_ = 0;
};

} // namespace lp
