#pragma once
#include "input.hpp"
#include "overlay.hpp"
#include <shellapi.h>

namespace lp {

class App;

/// 浮動工具列。只在狀態改變時重畫一次；滑鼠沒碰到時完全不被喚醒。
class FloatingBar : public Window {
public:
    explicit FloatingBar(App& a) : app_(a) {}
    void refresh();
    void screensChanged() { if (shown_) render(); }
    void modeChanged(); // 換模式時重新吸附並示範一次收合
    void raise();
    void snap(Rect f);
    void expand();
    void collapseNow();
    bool shown() const { return shown_; }
    bool expanded() const { return expanded_; }
    Rect frame() const { return frame_; }
    struct Button { Rect box; std::string tip; std::function<void()> run; };
    const std::vector<Button>& buttons() const { return buttons_; }
    /// 畫出指定狀態的工具列，供說明文件與測試使用
    HBITMAP preview(bool expanded, double scale, SIZE& size);
protected:
    LRESULT handle(UINT m, WPARAM w, LPARAM l) override;
private:
    struct Cell { int kind; BarItem item; Color color; }; // kind：0 按鈕、1 顏色、2 關閉
    std::vector<std::vector<Cell>> cells() const;
    HBITMAP draw(std::optional<BarEdge> edge, double scale, Sz& size);
    void render();
    void scheduleCollapse(double seconds);
    bool pointerInside() const;
    int hit(Pt p) const;
    App& app_;
    HWND tips_ = nullptr;
    std::vector<Button> buttons_;
    Rect frame_;
    bool shown_ = false, expanded_ = false, tracking_ = false, dragging_ = false, moved_ = false;
    int hover_ = -1, pressed_ = -1;
    POINT grab_{};
    size_t toolCount_ = 0;
    UINT_PTR collapse_ = 0;
};

class SettingsWindow;

struct AppOptions {
    bool persistent = true;  // 讀寫設定檔
    bool listen = true;      // 監聽真實鍵盤與註冊快捷鍵
    bool tray = true;
};

class App : public Window {
public:
    explicit App(AppOptions o);
    ~App() override;
    bool start();
    int run();

    Settings settings;
    void save(); // 稍後一次寫入，拉動滑桿時不會一直寫檔
    void saveNow();

    const DrawState& state() const { return state_; }
    void change(const std::function<void(DrawState&)>& f);
    void perform(Action a);
    void setTool(Tool t);
    void setColor(Color c);
    void setBarEnabled(bool on);
    void setKeysEnabled(bool on);
    void setAllKeysApps(std::vector<std::string> list);
    void keySettingsChanged() { hud.clear(); queue_.clear(); }

    std::vector<Action> failedHotkeys;
    void registerHotkeys();
    void suspendHotkeys() { hotkeys_.unregisterAll(); }
    std::optional<Conflict> hotkeyProblem(Action a) const;
    std::string hotkeyTitle(Action a) const;
    void openSettings(int tab = 0);

    Overlays overlays;
    KeyHud hud;
    FloatingBar bar;

    /// 處理一次按下。正式執行時由 KeyListener 呼叫
    void keyDown(const Press& p, HKL layout, uint32_t time);
    void focusResult(const FocusChecker::Result& r);
    struct MenuItem { std::wstring text; std::function<void()> run; bool checked = false, enabled = true, separator = false; std::vector<MenuItem> sub; int swatch = -1; };
    std::vector<MenuItem> menu();
    std::string lastApp() const { return lastApp_; }
    void setLastAppForTest(std::string id) { lastApp_ = std::move(id); }

protected:
    LRESULT handle(UINT m, WPARAM w, LPARAM l) override;
private:
    void refreshDrawing();
    void refreshIcon();
    void penChanged(const std::string& text);
    void syncListener();
    void stopEverything();
    void checkHold();
    void showMenu(POINT p);
    void welcome();
    std::string drawingHint() const;

    AppOptions options_;
    DrawState state_;
    KeyListener listener_;
    FocusChecker focus_;
    KeyQueue queue_;
    Hotkeys hotkeys_;
    NOTIFYICONDATAW tray_{};
    UINT taskbarCreated_ = 0, showSettings_ = 0;
    HWINEVENTHOOK foregroundHook_ = nullptr, focusHook_ = nullptr;
    HWND lastWindow_ = nullptr;
    std::string lastApp_, lastAppPath_;
    bool lastElevated_ = false;
    UINT_PTR holdTimer_ = 0, saveTimer_ = 0, rebuildTimer_ = 0;
    std::unique_ptr<SettingsWindow> window_;
    friend class SettingsWindow;
};

std::wstring settingsPath();
bool autostartEnabled();
/// 成功時回傳空字串，否則是要給使用者看的說明
std::wstring setAutostart(bool on);

extern const wchar_t* const mainClass;
extern const wchar_t* const showSettingsMessage;

} // namespace lp
