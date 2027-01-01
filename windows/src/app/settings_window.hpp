#pragma once
#include "app.hpp"

namespace lp {

class SettingsWindow : public Window {
public:
    SettingsWindow(App& app, int tab);
    ~SettingsWindow() override;
    void select(int tab);
    void appListChanged();
    /// 錄製快捷鍵時先攔下按鍵；回傳 true 表示已處理
    bool filter(const MSG& m);
    bool open() const { return hwnd_ != nullptr; }
    static constexpr int tabCount = 5;
protected:
    LRESULT handle(UINT m, WPARAM w, LPARAM l) override;
private:
    HWND add(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, std::function<void(HWND, int)> changed = {});
    void row(const wchar_t* label, int height = 24);
    void note(const std::wstring& text, int lines);
    void slider(const wchar_t* label, double Settings::* field, Range r, double step, const wchar_t* unit, bool clearsKeys = false);
    template <size_t N> void choice(const wchar_t* label, const std::array<Name, N>& names, size_t selected, std::function<void(size_t)> f);
    HWND combo(const std::vector<std::wstring>& items, int selected, std::function<void(int)> f);
    HWND check(const std::wstring& text, bool on, int x, int y, int w, std::function<void(bool)> f);
    void preview(bool keys);
    void build(int tab);
    void clearPage();
    void rebuildWindow();
    void fillApps();
    void addAppMenu(HWND button);
    void chooseFile();
    void beginRecording(Action a);
    void finishRecording(std::optional<KeyCombo> c);
    void showHotkeys();
    int px(double v) const { return int(std::lround(v * scale_)); }

    App& app_;
    int tab_ = 0, y_ = 0;
    double scale_ = 1;
    HFONT font_ = nullptr, small_ = nullptr;
    HWND tabs_ = nullptr, apps_ = nullptr, removeButton_ = nullptr, hotkeyNote_ = nullptr, preview_ = nullptr;
    bool previewKeys_ = false, noteRed_ = false;
    std::map<Action, HWND> recorders_;
    std::optional<Action> recording_;
    struct Control { HWND h; std::function<void(HWND, int)> changed; };
    std::vector<Control> controls_;
};

/// 設定頁的即時預覽：左淺右深，一眼看出兩種背景上的效果
HBITMAP renderPreview(const Settings& s, bool keys, int w, int h, double scale);

} // namespace lp
