// 按鍵：追蹤按下狀態、轉成文字、決定要不要顯示。只在記憶體處理，不寫入任何地方。
#pragma once
#include <bitset>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace lp {

using Mods = uint8_t;
namespace mod {
inline constexpr Mods ctrl = 1, alt = 2, win = 4, shift = 8, caps = 16, altGr = 32;
inline constexpr Mods combo = ctrl | alt | win | shift; // 會影響快捷鍵判斷的
}

/// 鍵盤的一個鍵。vk 是 Windows virtual-key code。
struct Key {
    uint16_t vk = 0;
    /// 數字鍵盤上兼作方向鍵的鍵。NumLock 狀態無法保證讀得準，所以一律當成「可能是數字」。
    bool numpad = false;
    bool operator==(const Key&) const = default;
};

struct KeyCombo {
    uint16_t vk = 0;
    Mods mods = 0;
    KeyCombo() = default;
    KeyCombo(uint16_t v, Mods m) : vk(v), mods(m & mod::combo) {}
    bool isFunctionRow() const { return vk >= 0x70 && vk <= 0x87; }
    auto operator<=>(const KeyCombo&) const = default;
};

enum class KeyScope { shortcuts, all };

namespace label {
/// (vk, shift, altGr) → 目前鍵盤配置下的字元（UTF-8），沒有則為空字串
using Translator = std::function<std::string(uint16_t, bool, bool)>;
struct Text { std::string text; bool typing = false; }; // typing：這個鍵會打出文字

const char* functionKey(uint16_t vk);
std::string modPrefix(Mods m); // 「Win+Ctrl+Alt+Shift+」
/// 沒有值代表在這個範圍下不該顯示。keycap：單一字母就是指令的軟體（如 KiCad），以大寫鍵帽顯示。
std::optional<Text> text(Key key, Mods mods, KeyScope scope, bool keycap, const Translator& tr);
std::string comboTitle(const KeyCombo& c, const Translator& tr);
}

// ---- 原始輸入 → 按下事件 ----
struct RawKey { uint16_t vk, scan; bool e0, e1, up; uint32_t time; };
struct Press { Key key; Mods mods; bool repeat; };

class KeyTracker {
public:
    using IsDown = std::function<bool(uint16_t vk)>;
    /// 監聽開始時呼叫
    void reset(bool capsOn, bool numOn);
    /// layoutHasAltGr：目前鍵盤配置的右 Alt 是 AltGr。isDown：查詢實際按住狀態，用來清掉漏收的「放開」。
    std::optional<Press> feed(const RawKey& k, bool layoutHasAltGr, const IsDown& isDown);
private:
    bool down(uint16_t vk) const;
    std::map<uint16_t, uint16_t> held_; // 實體鍵 → vk
    uint32_t last_ = 0;
    bool any_ = false, caps_ = false, num_ = false;
};

// ---- 畫面上的按鍵 ----
/// 一次按下就是一格，完全依先後順序。
class KeyHistory {
public:
    /// 距上次超過 dwell（整列已開始淡出）就重新開始一列並回傳 true
    bool push(std::string label, double now, double dwell);
    void dropOldest(size_t n);
    void extend(double now) { last_ = now; } // 按住不放：只延長顯示
    void clear();
    const std::vector<std::string>& entries() const { return entries_; }
private:
    std::vector<std::string> entries_;
    double last_ = -1e18;
};

// ---- 密碼保護 ----
/// 目前焦點的判斷結果
enum class Focus {
    safe,        // 明確不是密碼欄
    password,    // 密碼欄
    unspecified, // 軟體沒有說明，或是終端機這類無法判斷的地方
    unknown,     // 查詢失敗或逾時
};
enum class Verdict { show, drop, purge };

struct Pending { std::string text; bool typing, listed, repeat; uint32_t time; uint32_t seq; };

/// startDelay：按下到開始查詢的毫秒數；太久表示焦點可能已經換過，查到的結果不算數。
Verdict judge(Focus f, bool typing, bool listed, uint32_t startDelay, uint32_t age);

/// 先查焦點、再依原順序放行的佇列
class KeyQueue {
public:
    static constexpr uint32_t maxStartDelay = 60, maxAge = 400, latch = 400;
    uint32_t add(label::Text t, bool listed, bool repeat, uint32_t now);
    struct Result { bool purge = false; std::vector<Pending> show; };
    /// 一次查詢涵蓋 seq 以前（含）的按鍵
    Result resolve(uint32_t seq, Focus f, uint32_t started, uint32_t now);
    void clear() { q_.clear(); }
    size_t size() const { return q_.size(); }
private:
    std::deque<Pending> q_;
    uint32_t next_ = 0, lastSecret_ = 0;
    bool latched_ = false;
};

/// 依視窗類別判斷：終端機無法得知是否正在輸入密碼
bool isTerminalClass(const std::string& cls);

} // namespace lp
