#include "hotkeys.hpp"

namespace lp {

const Bindings& defaultBindings() {
    constexpr Mods m = mod::ctrl | mod::alt;
    static const Bindings b{
        {Action::holdToDraw, {0x70, m}}, {Action::toggleDraw, {0x71, m}}, {Action::nextTool, {0x72, m}}, {Action::nextColor, {0x74, m}},
        {Action::clear, {0x75, m}},      {Action::toggleKeys, {0x76, m}}, {Action::toggleBar, {0x77, m}}, {Action::hideAll, {0x78, m}},
    };
    return b;
}

std::string Conflict::message() const {
    switch (kind) {
        case tooSimple: return "請至少搭配 Ctrl、Alt、Win 其中兩個，或使用 F1–F24，才不會和一般軟體的快捷鍵衝突。";
        case duplicate: return "已經用在「" + detail + "」。";
        case system: return "和 Windows 或常見軟體的快捷鍵衝突（" + detail + "）。";
        case altGr: return "部分鍵盤配置會用它打出「" + detail + "」（AltGr 等於 Ctrl+Alt）。";
        case debugger: return "F12 由 Windows 保留給除錯工具，請換一個。";
        case refused: return "已被其他程式或 Windows 使用，請換一組，或關閉佔用它的程式。";
    }
    return {};
}

static const char* wellKnown(const KeyCombo& c) {
    using namespace mod;
    static const std::map<KeyCombo, const char*> t{
        {{0x73, alt}, "關閉視窗"}, {{0x73, ctrl}, "關閉分頁"}, {{0x79, shift}, "開啟右鍵選單"},
        {{0x2E, ctrl | alt}, "安全性選項"}, {{0x09, ctrl | alt}, "切換視窗"}, {{0x0D, ctrl | win}, "朗讀程式"}, {{0x20, ctrl | win}, "切換輸入法"},
        {{'D', ctrl | win}, "新增虛擬桌面"}, {{0x73, ctrl | win}, "關閉虛擬桌面"}, {{0x25, ctrl | win}, "切換虛擬桌面"}, {{0x27, ctrl | win}, "切換虛擬桌面"},
        {{'O', ctrl | win}, "螢幕小鍵盤"}, {{'C', ctrl | win}, "色彩濾鏡"}, {{'Q', ctrl | win}, "快速助手"}, {{'V', ctrl | win}, "音效輸出"},
        {{'M', ctrl | win}, "放大鏡設定"}, {{'N', ctrl | win}, "朗讀程式設定"}, {{'S', ctrl | win}, "語音辨識"}, {{'F', ctrl | win}, "搜尋電腦"},
        {{'L', ctrl | win}, "即時輔助字幕"}, {{'B', ctrl | win | shift}, "重設顯示卡"}, {{'B', win | shift}, "重設顯示卡"},
        {{'R', alt | win}, "Xbox 遊戲列錄影"}, {{'G', alt | win}, "Xbox 遊戲列錄製"}, {{'M', alt | win}, "Xbox 遊戲列麥克風"}, {{'B', alt | win}, "切換 HDR"},
        {{'W', alt | win}, "Xbox 遊戲列攝影機"}, {{'T', alt | win}, "Xbox 遊戲列計時"}, {{0x2C, alt | win}, "Xbox 遊戲列截圖"}, {{'D', alt | win}, "日期與時間"},
        {{'K', alt | win}, "通話靜音"}, {{0x25, ctrl | alt}, "旋轉螢幕（部分顯示卡）"}, {{0x26, ctrl | alt}, "旋轉螢幕（部分顯示卡）"},
        {{0x27, ctrl | alt}, "旋轉螢幕（部分顯示卡）"}, {{0x28, ctrl | alt}, "旋轉螢幕（部分顯示卡）"},
        {{0x70, 0}, "說明"}, {{0x70, win}, "Windows 說明"}, {{0x78, alt}, "NVIDIA 錄影"}, {{0x79, alt}, "NVIDIA 即時重播"}, {{0x70, alt}, "NVIDIA 截圖"},
    };
    auto i = t.find(c);
    return i == t.end() ? nullptr : i->second;
}

std::optional<Conflict> checkHotkey(const KeyCombo& c, Action a, const Bindings& all, const AltGrLookup& altGr) {
    int strong = !!(c.mods & mod::ctrl) + !!(c.mods & mod::alt) + !!(c.mods & mod::win);
    if (c.vk == 0 || (strong < 2 && !c.isFunctionRow())) return Conflict{Conflict::tooSimple, {}};
    if (c.vk == 0x7B) return Conflict{Conflict::debugger, {}};
    for (auto& [other, combo] : all)
        if (other != a && combo == c) return Conflict{Conflict::duplicate, actionNames[size_t(other)].title};
    if (auto* n = wellKnown(c)) return Conflict{Conflict::system, n};
    if ((c.mods & mod::ctrl) && (c.mods & mod::alt) && !(c.mods & mod::win) && altGr)
        if (auto s = altGr(c.vk, c.mods & mod::shift); !s.empty()) return Conflict{Conflict::altGr, s};
    return {};
}

} // namespace lp
