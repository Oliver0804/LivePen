// 鍵盤輸入、快捷鍵與密碼欄判斷
#pragma once
#include "win.hpp"

namespace lp {

/// 目前軟體使用的鍵盤配置
HKL foregroundLayout();
std::string translateKey(HKL layout, uint16_t vk, bool shift, bool altGr);
bool layoutHasAltGr(HKL layout);
/// 已安裝的任何配置中，AltGr 加這個鍵會打出的字
std::string altGrCharacter(uint16_t vk, bool shift);

/// Raw Input：系統非同步送一份副本過來，不會拖慢或改動其他軟體的輸入。關閉鍵盤顯示時完全取消註冊。
class KeyListener {
public:
    explicit KeyListener(std::function<void(const Press&, HKL, uint32_t)> f) : handler_(std::move(f)) {}
    bool start(HWND h);
    void stop();
    bool running() const { return running_; }
    void onInput(LPARAM l);
private:
    std::function<void(const Press&, HKL, uint32_t)> handler_;
    KeyTracker tracker_;
    bool running_ = false;
};

/// 在背景執行緒查詢焦點是不是密碼欄，結果以訊息送回主執行緒。
class FocusChecker {
public:
    struct Result { uint32_t seq, started; Focus focus; };
    static constexpr UINT message = WM_APP + 1; // lParam 是 Result*，由接收端刪除
    void start(HWND notify);
    void stop();
    void request(uint32_t seq);
    ~FocusChecker() { stop(); }
private:
    static DWORD WINAPI threadMain(void* self);
    void run();
    HWND notify_ = nullptr;
    HANDLE thread_ = nullptr, wake_ = nullptr;
    volatile LONG seq_ = 0, quit_ = 0;
};

class Hotkeys {
public:
    void attach(HWND h) { hwnd_ = h; }
    /// 回傳被系統拒絕的項目
    std::vector<Action> registerAll(const Bindings& b);
    void unregisterAll();
    void setEscape(bool on); // 只在畫圖時攔截
    bool escapeReady() const { return escape_; } // Esc 被其他程式佔用時為 false
    static constexpr int escapeId = 50;
private:
    HWND hwnd_ = nullptr;
    std::vector<int> ids_;
    bool escape_ = false;
};
bool comboIsDown(const KeyCombo& c, bool modsOnly = false);

} // namespace lp
