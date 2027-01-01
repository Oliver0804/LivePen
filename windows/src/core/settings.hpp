#pragma once
#include "hotkeys.hpp"

namespace lp {

// ---- 最小的 JSON，只供設定檔使用 ----
struct Json {
    enum Type { null, boolean, number, string, array, object } type = null;
    bool b = false;
    double n = 0;
    std::string s;
    std::vector<Json> a;
    std::map<std::string, Json> o;
    Json() = default;
    Json(bool v) : type(boolean), b(v) {}
    Json(double v) : type(number), n(v) {}
    Json(int v) : type(number), n(v) {}
    Json(std::string v) : type(string), s(std::move(v)) {}
    Json(const char* v) : type(string), s(v) {}
    static Json arr() { Json j; j.type = array; return j; }
    static Json obj() { Json j; j.type = object; return j; }
    const Json* get(const std::string& k) const { auto i = o.find(k); return type == object && i != o.end() ? &i->second : nullptr; }
    std::string dump(int indent = 0) const;
    static std::optional<Json> parse(const std::string& text);
};

/// 在指定 App 裡顯示全部按鍵。Windows 沒有 bundle ID，用執行檔名稱辨識。
/// 項目是「group:kicad」這種整組，或小寫的執行檔名稱。
namespace apps {
inline const std::vector<std::string> defaults{"group:kicad", "group:freecad"};
/// 每次新增預設 App 時加一，舊設定只會補上一次
inline constexpr int defaultsVersion = 1;
/// 路徑 → 辨識字串（小寫檔名）
std::string identify(const std::string& path);
std::string entryFor(const std::string& id);
const char* groupName(const std::string& entry);
/// 回傳符合的項目；沒有則為空
std::string match(const std::string& id, const std::vector<std::string>& list);
std::vector<std::string> adding(const std::string& id, std::vector<std::string> list);
std::vector<std::string> removing(const std::string& id, std::vector<std::string> list);
}

struct Range { double lo, hi; double clamp(double v) const { return std::min(std::max(v, lo), hi); } };

struct Settings {
    Tool tool = Tool::arrow;
    Color color = Color::red;
    double lineWidth = 8, holdSeconds = 0.8, fadeSeconds = 1.2;
    bool keysEnabled = true;
    KeyScope keyScope = KeyScope::shortcuts;
    std::vector<std::string> allKeysApps = apps::defaults;
    HudPos keyPosition = HudPos::bottomLeft;
    double keyFontSize = 32, keyDwell = 2;
    std::string keyScreen = "main"; // "main"、"mouse" 或螢幕識別字串
    Bindings hotkeys = defaultBindings();
    bool welcomed = false, barEnabled = true;
    BarMode barMode = BarMode::edgeHide;
    std::vector<BarItem> barPinned{BarItem::draw, BarItem::arrow, BarItem::freehand, BarItem::color, BarItem::clear};
    std::optional<BarEdge> barEdge;
    std::optional<Pt> barCenter; // 還沒拖動過時沒有值

    static constexpr Range lineWidthRange{3, 24}, holdRange{0, 10}, fadeRange{0.2, 10}, fontRange{16, 72}, dwellRange{0.5, 10};

    bool pinned(BarItem i) const { return std::find(barPinned.begin(), barPinned.end(), i) != barPinned.end(); }
    bool operator==(const Settings&) const = default;
    std::string serialize() const;
    /// 缺欄位或壞值一律退回預設，單一欄位壞掉不影響其他設定
    static Settings parse(const std::string& text);
};
inline constexpr std::array<Name, 2> keyScopeNames{{{"shortcuts", "只顯示快捷鍵和功能鍵"}, {"all", "顯示全部按鍵"}}};

} // namespace lp
