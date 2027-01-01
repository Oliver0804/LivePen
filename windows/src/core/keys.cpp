#include "keys.hpp"

namespace lp {

namespace {
enum : uint16_t {
    VkBack = 0x08, VkTab = 0x09, VkClear = 0x0C, VkReturn = 0x0D, VkShift = 0x10, VkControl = 0x11, VkMenu = 0x12, VkCapital = 0x14,
    VkSpace = 0x20, VkPrior = 0x21, VkNext, VkEnd, VkHome, VkLeft, VkUp, VkRight, VkDown, VkInsert = 0x2D, VkDelete = 0x2E,
    VkLWin = 0x5B, VkRWin = 0x5C, VkNumpad0 = 0x60, VkNumpad9 = 0x69, VkNumLock = 0x90,
    VkLShift = 0xA0, VkRShift, VkLControl, VkRControl, VkLMenu, VkRMenu,
};

/// 數字鍵盤上兼作方向鍵的鍵 → 對應的數字鍵；不是則為 0
uint16_t numpadTwin(uint16_t vk) {
    switch (vk) {
        case VkInsert: return 0x60; case VkEnd: return 0x61; case VkDown: return 0x62; case VkNext: return 0x63; case VkLeft: return 0x64;
        case VkClear: return 0x65; case VkRight: return 0x66; case VkHome: return 0x67; case VkUp: return 0x68; case VkPrior: return 0x69;
        case VkDelete: return 0x6E;
        default: return 0;
    }
}
bool isModifier(uint16_t vk) { return (vk >= VkLShift && vk <= VkRMenu) || vk == VkLWin || vk == VkRWin || (vk >= VkShift && vk <= VkMenu); }

std::string upper(std::string s) {
    if (s.size() == 1 && s[0] >= 'a' && s[0] <= 'z') s[0] = char(s[0] - 32);
    // 拉丁字母補充（à–þ）：UTF-8 為 C3 A0–C3 BE，大寫是減 0x20；÷（C3 B7）除外
    if (s.size() == 2 && uint8_t(s[0]) == 0xC3 && uint8_t(s[1]) >= 0xA0 && uint8_t(s[1]) <= 0xBE && uint8_t(s[1]) != 0xB7) s[1] = char(uint8_t(s[1]) - 0x20);
    return s;
}
bool printable(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) if (c <= 32 || c == 127) return false;
    return true;
}
}

namespace label {

const char* functionKey(uint16_t vk) {
    static const char* const f[] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
                                    "F13", "F14", "F15", "F16", "F17", "F18", "F19", "F20", "F21", "F22", "F23", "F24"};
    if (vk >= 0x70 && vk <= 0x87) return f[vk - 0x70];
    switch (vk) {
        case 0x03: return "Break";
        case VkBack: return "Backspace";
        case VkTab: return "Tab";
        case VkClear: return "Clear";
        case VkReturn: return "Enter";
        case 0x13: return "Pause";
        case 0x1B: return "Esc";
        case VkPrior: return "Page Up";
        case VkNext: return "Page Down";
        case VkEnd: return "End";
        case VkHome: return "Home";
        case VkLeft: return "←";
        case VkUp: return "↑";
        case VkRight: return "→";
        case VkDown: return "↓";
        case 0x2C: return "Print Screen";
        case VkInsert: return "Insert";
        case VkDelete: return "Delete";
        case 0x2F: return "Help";
        case 0x5D: return "選單鍵";
        case 0x91: return "Scroll Lock";
        default: return nullptr;
    }
}

std::string modPrefix(Mods m) {
    std::string s;
    if (m & mod::win) s += "Win+";
    if (m & mod::ctrl) s += "Ctrl+";
    if (m & mod::alt) s += "Alt+";
    if (m & mod::shift) s += "Shift+";
    return s;
}

std::optional<Text> text(Key key, Mods mods, KeyScope scope, bool keycap, const Translator& tr) {
    const uint16_t vk = key.vk;
    const bool numpadChar = key.numpad || (vk >= VkNumpad0 && vk <= 0x6F);
    const char* name = functionKey(vk);
    if (name && !key.numpad) return Text{modPrefix(mods) + name, false};

    // Alt 加數字鍵盤是在輸入字元碼，也算打字；AltGr 一律算打字
    bool command = (mods & (mod::ctrl | mod::win)) || ((mods & mod::alt) && !numpadChar);
    if (mods & mod::altGr) command = false;
    if (!command && scope != KeyScope::all) return {};

    if (name) return Text{modPrefix(mods) + name, !command};
    if (vk == VkSpace) return Text{modPrefix(mods) + "Space", !command};
    if (numpadChar) {
        static const char* const ops[] = {"*", "+", ",", "-", ".", "/"};
        std::string s = vk <= VkNumpad9 ? std::string(1, char('0' + vk - VkNumpad0)) : ops[vk - 0x6A];
        return Text{modPrefix(mods & Mods(~mod::shift)) + s, !command};
    }
    // 修飾鍵本身、媒體鍵、輸入法控制鍵與模擬輸入：不顯示
    bool charKey = (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= 0xBA && vk <= 0xC0) || (vk >= 0xC1 && vk <= 0xC2) || (vk >= 0xDB && vk <= 0xDF) || vk == 0xE2;
    if (!charKey) return {};

    if (mods & mod::altGr) {
        auto s = tr(vk, mods & mod::shift, true);
        return printable(s) ? std::optional(Text{s, true}) : std::nullopt;
    }
    if (command || keycap || (mods & mod::alt)) {
        auto s = tr(vk, false, false);
        if (!printable(s)) return {};
        return Text{modPrefix(mods) + upper(s), !command};
    }
    auto s = tr(vk, mods & mod::shift, false);
    if (!printable(s)) return {};
    return Text{mods & mod::caps ? upper(s) : s, true};
}

std::string comboTitle(const KeyCombo& c, const Translator& tr) {
    auto t = text({c.vk, false}, c.mods | mod::ctrl, KeyScope::all, false, tr);
    if (!t) return modPrefix(c.mods) + "鍵碼 " + std::to_string(c.vk);
    std::string full = t->text, pre = modPrefix(c.mods | mod::ctrl);
    return modPrefix(c.mods) + full.substr(std::min(pre.size(), full.size()));
}

} // namespace label

// ---- KeyTracker ----

void KeyTracker::reset(bool capsOn, bool numOn) {
    held_.clear();
    any_ = false;
    caps_ = capsOn;
    num_ = numOn;
}

bool KeyTracker::down(uint16_t vk) const {
    for (auto& [id, v] : held_) if (v == vk) return true;
    return false;
}

std::optional<Press> KeyTracker::feed(const RawKey& k, bool hasAltGr, const IsDown& isDown) {
    // 255 是多碼鍵的填充碼；E0 2A／E0 36 是系統自動補的假 Shift
    if (k.vk == 0 || k.vk >= 0xFF || (k.e0 && (k.scan == 0x2A || k.scan == 0x36))) return {};

    uint16_t vk = k.vk;
    if (vk == VkShift) vk = k.scan == 0x36 ? VkRShift : VkLShift;
    if (vk == VkControl) vk = k.e0 ? VkRControl : VkLControl;
    if (vk == VkMenu) vk = k.e0 ? VkRMenu : VkLMenu;
    // 沒有掃描碼的（其他軟體模擬的按鍵）改用 vk 辨識
    uint16_t id = k.scan ? uint16_t((k.scan & 0xFF) | (k.e0 ? 0x100 : 0) | (k.e1 ? 0x200 : 0)) : uint16_t(0x400 | vk);

    if (k.up) {
        held_.erase(id);
        last_ = k.time;
        any_ = true;
        return {};
    }
    // 焦點在系統管理員視窗或安全桌面時收不到「放開」。隔了一陣子才有新按鍵時，核對一次實際狀態。
    if (any_ && k.time - last_ > 700 && isDown)
        std::erase_if(held_, [&](auto& p) { return p.first != id && !isDown(p.second); });
    bool repeat = held_.count(id) > 0;
    if (repeat && k.time - last_ > 1200 && any_) repeat = false; // 系統的自動重複間隔最長約 1 秒
    held_[id] = vk;
    last_ = k.time;
    any_ = true;

    if (!repeat && vk == VkCapital) caps_ = !caps_;
    if (!repeat && vk == VkNumLock) num_ = !num_;
    if (isModifier(vk) || vk == VkCapital || vk == VkNumLock) return {};

    Mods m = 0;
    if (down(VkLControl) || down(VkRControl)) m |= mod::ctrl;
    if (down(VkLMenu) || down(VkRMenu)) m |= mod::alt;
    if (down(VkLWin) || down(VkRWin)) m |= mod::win;
    if (down(VkLShift) || down(VkRShift)) m |= mod::shift;
    if (caps_) m |= mod::caps;
    if (hasAltGr && down(VkRMenu)) m = Mods((m & ~(mod::ctrl | mod::alt)) | mod::altGr);

    Key key{vk, false};
    if (uint16_t twin = numpadTwin(vk); twin && !k.e0 && k.scan) {
        key.numpad = true;
        if (num_) key.vk = twin;
    }
    return Press{key, m, repeat};
}

// ---- KeyHistory ----

bool KeyHistory::push(std::string label, double now, double dwell) {
    bool restarted = entries_.empty() || now - last_ > dwell;
    if (restarted) entries_.clear();
    entries_.push_back(std::move(label));
    last_ = now;
    return restarted;
}
void KeyHistory::dropOldest(size_t n) { entries_.erase(entries_.begin(), entries_.begin() + long(std::min(n, entries_.size()))); }
void KeyHistory::clear() { entries_.clear(); last_ = -1e18; }

// ---- 密碼保護 ----

Verdict judge(Focus f, bool typing, bool listed, uint32_t startDelay, uint32_t age) {
    if (f == Focus::password) return Verdict::purge;
    if (f == Focus::unknown || startDelay > KeyQueue::maxStartDelay || age > KeyQueue::maxAge) return Verdict::drop;
    // 會打出文字的鍵，只有在明確不是密碼欄，或使用者指定了這個 App 時才顯示
    if (f == Focus::unspecified && typing && !listed) return Verdict::drop;
    return Verdict::show;
}

uint32_t KeyQueue::add(label::Text t, bool listed, bool repeat, uint32_t now) {
    q_.push_back({std::move(t.text), t.typing, listed, repeat, now, ++next_});
    return next_;
}

KeyQueue::Result KeyQueue::resolve(uint32_t seq, Focus f, uint32_t started, uint32_t now) {
    Result r;
    if (f == Focus::password) {
        r.purge = true;
        latched_ = true;
        lastSecret_ = now;
        q_.clear(); // 還在等的也一併丟掉
        return r;
    }
    if (latched_ && now - lastSecret_ > latch) latched_ = false;
    while (!q_.empty() && int32_t(q_.front().seq - seq) <= 0) {
        Pending p = std::move(q_.front());
        q_.pop_front();
        uint32_t delay = int32_t(started - p.time) > 0 ? started - p.time : 0;
        uint32_t age = int32_t(now - p.time) > 0 ? now - p.time : 0;
        // 剛離開密碼欄的短時間內仍不顯示，避免最後一個字漏出
        if (!latched_ && judge(f, p.typing, p.listed, delay, age) == Verdict::show) r.show.push_back(std::move(p));
    }
    return r;
}

bool isTerminalClass(const std::string& c) {
    for (const char* t : {"ConsoleWindowClass", "CASCADIA_HOSTING_WINDOW_CLASS", "PseudoConsoleWindow", "mintty", "PuTTY", "KiTTY", "VirtualConsoleClass",
                          "org.wezfurlong.wezterm", "Alacritty", "TMobaXtermForm", "TTermWindow", "VTWin32"})
        if (c == t) return true;
    return false;
}

} // namespace lp
