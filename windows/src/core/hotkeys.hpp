#pragma once
#include "keys.hpp"
#include "model.hpp"
#include <functional>
#include <map>

namespace lp {

enum class Action { holdToDraw, toggleDraw, nextTool, nextColor, clear, toggleKeys, toggleBar, hideAll };
inline constexpr std::array<Name, 8> actionNames{{{"holdToDraw", "按住才能畫"}, {"toggleDraw", "開關持續畫圖模式"}, {"nextTool", "切換工具"}, {"nextColor", "切換顏色"},
                                                  {"clear", "清除全部筆跡"}, {"toggleKeys", "開關鍵盤顯示"}, {"toggleBar", "開關浮動工具列"}, {"hideAll", "一鍵全部隱藏／恢復"}}};

using Bindings = std::map<Action, KeyCombo>;

/// 全部用 Ctrl+Alt 加功能鍵。不用 Ctrl+Alt 加字母，因為許多鍵盤配置的 AltGr 就等於 Ctrl+Alt；
/// 跳過 F4，漏按 Ctrl 時才不會變成 Alt+F4 關掉軟體；也不用系統保留的 F12。
const Bindings& defaultBindings();

struct Conflict {
    enum Kind { tooSimple, duplicate, system, altGr, debugger, refused } kind;
    std::string detail;
    std::string message() const;
};

/// (vk, shift) → 目前已安裝的鍵盤配置中，AltGr 加這個鍵會打出的字；沒有則為空
using AltGrLookup = std::function<std::string(uint16_t, bool)>;

std::optional<Conflict> checkHotkey(const KeyCombo& c, Action a, const Bindings& all, const AltGrLookup& altGr);

} // namespace lp
