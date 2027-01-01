// 與平台無關的單元測試；Mac、Wine、Windows 都能跑。
#include "../src/core/settings.hpp"
#include <cstdio>
#include <limits>
using namespace lp;

static int failures = 0, checks = 0;
static const char* current = "";
#define CHECK(c) do { checks++; if (!(c)) { failures++; printf("  失敗 %s:%d %s\n", current, __LINE__, #c); } } while (0)
#define TEST(name) static void name(); static Reg reg_##name{#name, name}; static void name()
struct Reg { Reg(const char* n, void (*f)()); };
static std::vector<std::pair<const char*, void (*)()>>& all() { static std::vector<std::pair<const char*, void (*)()>> v; return v; }
Reg::Reg(const char* n, void (*f)()) { all().push_back({n, f}); }
static bool near(double a, double b, double e = 0.001) { return std::fabs(a - b) < e; }

// 固定的美式配置；AltGr 只有 Q 會打出 @（模擬德文）
static std::string us(uint16_t vk, bool shift, bool altGr) {
    if (altGr) return vk == 'Q' ? "@" : "";
    if (vk >= 'A' && vk <= 'Z') return std::string(1, char(shift ? vk : vk + 32));
    if (vk == '1') return shift ? "!" : "1";
    if (vk == 0xBF) return shift ? "?" : "/";
    return "";
}
static std::string txt(uint16_t vk, Mods m = 0, KeyScope s = KeyScope::shortcuts, bool keycap = false, bool numpad = false) {
    auto t = label::text({vk, numpad}, m, s, keycap, us);
    return t ? t->text : "∅";
}
constexpr Mods C = mod::ctrl, A = mod::alt, W = mod::win, S = mod::shift;

TEST(shortcutLabels) {
    CHECK(txt('S', C | S) == "Ctrl+Shift+S");
    CHECK(txt('A', C | A | W | S) == "Win+Ctrl+Alt+Shift+A");
    CHECK(txt('F', A) == "Alt+F");
    CHECK(txt(0xBF, C) == "Ctrl+/");
    CHECK(txt(0x20, C) == "Ctrl+Space");
    CHECK(txt('2', C) == "∅"); // 翻不出字元時不顯示亂碼
}
TEST(functionKeyLabels) {
    CHECK(txt(0x0D) == "Enter");
    CHECK(txt(0x25) + txt(0x26) + txt(0x27) + txt(0x28) == "←↑→↓");
    CHECK(txt(0x09, S) == "Shift+Tab");
    CHECK(txt(0x70) == "F1");
    CHECK(txt(0x87) == "F24");
    CHECK(txt(0x1B) == "Esc");
    CHECK(txt(0x73, A) == "Alt+F4");
}
TEST(defaultScopeHidesTyping) {
    for (Mods m : {Mods(0), S, mod::caps, mod::altGr, Mods(mod::altGr | S)})
        for (uint16_t k : {0x41, 0x31, 0x51, 0x20, 0x62, 0x6B}) CHECK(txt(k, m) == "∅");
    CHECK(txt(0x62, A) == "∅");                                   // Alt+數字鍵盤是在輸入字元碼
    CHECK(txt(0x28, 0, KeyScope::shortcuts, false, true) == "∅"); // 分不清是 ↓ 還是 2 時不顯示
}
TEST(allScope) {
    auto a = KeyScope::all;
    CHECK(txt('A', 0, a) == "a");
    CHECK(txt('A', S, a) == "A");
    CHECK(txt('A', mod::caps, a) == "A");
    CHECK(txt('1', S, a) == "!");
    CHECK(txt(0x20, 0, a) == "Space");
    CHECK(txt('Q', mod::altGr, a) == "@");
    CHECK(txt(0x62, 0, a) == "2");
}
TEST(keycapStyle) {
    auto a = KeyScope::all;
    CHECK(txt('R', 0, a, true) == "R");
    CHECK(txt('R', S, a, true) == "Shift+R");
    CHECK(txt(0x20, 0, a, true) == "Space");
}
TEST(neverShowsModifiersOrMediaKeys) {
    for (uint16_t k : {0x10, 0x11, 0x12, 0x14, 0x5B, 0x90, 0xA0, 0xAD, 0xAF, 0xB3, 0xE5, 0xE7, 0x1C}) CHECK(txt(k, C, KeyScope::all) == "∅");
}

// ---- 按鍵追蹤 ----
struct Kb {
    KeyTracker t;
    uint32_t now = 1000;
    bool altGr = false;
    std::function<bool(uint16_t)> isDown = [](uint16_t) { return true; };
    std::optional<Press> key(uint16_t vk, uint16_t scan, bool up = false, bool e0 = false, uint32_t dt = 20) {
        now += dt;
        return t.feed({vk, scan, e0, false, up, now}, altGr, isDown);
    }
};
TEST(trackerModsAndRepeat) {
    Kb k;
    CHECK(!k.key(0x11, 0x1D));
    auto p = k.key('C', 0x2E);
    CHECK(p && p->mods == C && !p->repeat);
    p = k.key('C', 0x2E, false, false, 500);
    CHECK(p && p->repeat);
    k.key('C', 0x2E, true);
    p = k.key('C', 0x2E);
    CHECK(p && !p->repeat && p->mods == C); // 放開再按算新的一次
    k.key(0x11, 0x1D, true);
    p = k.key('V', 0x2F);
    CHECK(p && p->mods == 0);
}
TEST(trackerLeftRightMods) {
    Kb k;
    k.key(0x10, 0x2A); k.key(0x10, 0x36);
    k.key(0x10, 0x2A, true);
    CHECK(k.key('A', 0x1E)->mods == S); // 另一側的 Shift 還按著
    k.key(0x10, 0x36, true);
    CHECK(k.key('B', 0x30)->mods == 0);
    k.key(0x5B, 0x5B, false, true);
    CHECK(k.key('D', 0x20)->mods == W);
}
TEST(trackerAltGr) {
    Kb k;
    k.altGr = true;
    k.key(0x11, 0x1D); k.key(0x12, 0x38, false, true); // 系統會補一個左 Ctrl
    CHECK(k.key('Q', 0x10)->mods == mod::altGr);
    Kb u;
    u.key(0x12, 0x38, false, true);
    CHECK(u.key('Q', 0x10)->mods == A); // 美式配置的右 Alt 就是 Alt
}
TEST(trackerRecoversFromLostKeyUp) {
    Kb k;
    k.key(0x11, 0x1D); // 之後焦點跑到系統管理員視窗，沒收到放開
    k.isDown = [](uint16_t) { return false; };
    CHECK(k.key('A', 0x1E, false, false, 5000)->mods == 0);
    Kb q; // 快速連按時即使查詢較慢，也不可誤判成已放開
    q.key(0x11, 0x1D);
    q.isDown = [](uint16_t) { return false; };
    CHECK(q.key('C', 0x2E)->mods == C);
}
TEST(trackerNumpad) {
    Kb k;
    k.t.reset(false, true);
    auto p = k.key(0x28, 0x50);
    CHECK(p && p->key.numpad && p->key.vk == 0x62);
    p = k.key(0x28, 0x50, false, true);
    CHECK(p && !p->key.numpad && p->key.vk == 0x28); // 真正的方向鍵
    p = k.key(0x0D, 0x1C, false, true);
    CHECK(p && txt(p->key.vk) == "Enter");
}
TEST(trackerIgnoresFakeKeys) {
    Kb k;
    CHECK(!k.key(0xFF, 0x2A, false, true));
    CHECK(!k.key(0x10, 0x2A, false, true));
    CHECK(k.key(0x25, 0x4B, false, true)->mods == 0);
}

// ---- 歷史 ----
using V = std::vector<std::string>;
TEST(historyOrder) {
    KeyHistory h;
    CHECK(h.push("G", 0, 2));
    CHECK(!h.push("G", 0.1, 2));
    h.push("R", 0.2, 2); h.push("G", 0.3, 2);
    CHECK(h.entries() == (V{"G", "G", "R", "G"}));
}
TEST(historyRestart) {
    KeyHistory h;
    h.push("A", 0, 2); h.push("B", 1.9, 2); h.push("C", 3.8, 2);
    CHECK(h.entries() == (V{"A", "B", "C"}));
    CHECK(h.push("D", 6, 2));
    CHECK(h.entries() == V{"D"});
}
TEST(historyExtendDropClear) {
    KeyHistory h;
    h.push("→", 0, 2); h.extend(1.9);
    CHECK(h.entries().size() == 1);
    CHECK(!h.push("→", 3, 2));
    h.push("x", 3, 2);
    h.dropOldest(1);
    CHECK(h.entries() == (V{"→", "x"}));
    h.dropOldest(9);
    CHECK(h.entries().empty());
    h.clear();
    CHECK(h.push("4", 0, 2));
}
TEST(rowLayout) {
    auto r = layoutRow({50, 50, 50}, 10, 200, HudPos::bottomLeft);
    CHECK(r.dropped == 0 && r.xs == (std::vector<double>{0, 60, 120}));
    r = layoutRow({50, 50, 50}, 10, 120, HudPos::bottomLeft);
    CHECK(r.dropped == 1 && r.xs == (std::vector<double>{0, 60}));
    r = layoutRow({50, 50}, 10, 200, HudPos::topRight);
    CHECK(r.xs == (std::vector<double>{90, 150}));
    r = layoutRow({50, 50}, 10, 200, HudPos::topCenter);
    CHECK(r.xs == (std::vector<double>{45, 105}));
    r = layoutRow({50, 500}, 10, 200, HudPos::bottomRight);
    CHECK(r.dropped == 1 && r.xs == std::vector<double>{0}); // 至少留下最新一格，且不跑到左邊外面
}

// ---- 密碼保護 ----
TEST(judgeRules) {
    CHECK(judge(Focus::password, false, true, 0, 0) == Verdict::purge);
    CHECK(judge(Focus::unknown, false, true, 0, 0) == Verdict::drop);
    CHECK(judge(Focus::safe, true, false, 0, 0) == Verdict::show);
    CHECK(judge(Focus::unspecified, true, false, 0, 0) == Verdict::drop);
    CHECK(judge(Focus::unspecified, true, true, 0, 0) == Verdict::show);  // KiCad 的畫布
    CHECK(judge(Focus::unspecified, false, false, 0, 0) == Verdict::show); // 快捷鍵不含文字
    CHECK(judge(Focus::safe, true, false, 61, 70) == Verdict::drop);
    CHECK(judge(Focus::safe, true, false, 0, 401) == Verdict::drop);
}
TEST(queueKeepsOrder) {
    KeyQueue q;
    auto a = q.add({"Ctrl+A", false}, false, false, 100);
    auto b = q.add({"Ctrl+B", false}, false, false, 110);
    q.add({"Ctrl+C", false}, false, false, 120);
    CHECK(q.resolve(a, Focus::safe, 101, 105).show.size() == 1);
    auto r = q.resolve(b, Focus::safe, 111, 121);
    CHECK(r.show.size() == 1 && r.show[0].text == "Ctrl+B");
    CHECK(q.size() == 1);
}
TEST(queuePurgesAndLatches) {
    KeyQueue q;
    auto a = q.add({"p", true}, false, false, 1000);
    q.add({"w", true}, false, false, 1010);
    auto r = q.resolve(a, Focus::password, 1001, 1005);
    CHECK(r.purge && r.show.empty() && q.size() == 0);
    auto b = q.add({"Enter", false}, false, false, 1100);
    CHECK(q.resolve(b, Focus::safe, 1101, 1105).show.empty()); // 剛離開密碼欄
    auto c = q.add({"Ctrl+S", false}, false, false, 2000);
    CHECK(q.resolve(c, Focus::safe, 2001, 2005).show.size() == 1);
}
TEST(queueDropsStale) {
    KeyQueue q;
    q.add({"x", true}, false, false, 1000); // 查詢開始時已經過了 100 毫秒，焦點可能換過
    auto b = q.add({"Tab", false}, false, false, 1095);
    auto r = q.resolve(b, Focus::safe, 1100, 1110);
    CHECK(r.show.size() == 1 && r.show[0].text == "Tab");
}
TEST(terminals) {
    CHECK(isTerminalClass("ConsoleWindowClass") && isTerminalClass("CASCADIA_HOSTING_WINDOW_CLASS"));
    CHECK(!isTerminalClass("Notepad"));
}

// ---- 快捷鍵 ----
static std::optional<Conflict> chk(KeyCombo c, Action a = Action::clear) {
    return checkHotkey(c, a, defaultBindings(), [](uint16_t vk, bool) { return us(vk, false, true); });
}
TEST(defaultHotkeys) {
    auto& d = defaultBindings();
    CHECK(d.size() == actionNames.size());
    for (auto& [a, c] : d) {
        CHECK(!chk(c, a));
        CHECK(c.vk != 0x73 && c.vk != 0x7B && !(c.mods & mod::win));
        CHECK(c.isFunctionRow()); // AltGr 加功能鍵打不出字
    }
    CHECK(label::comboTitle(d.at(Action::toggleDraw), us) == "Ctrl+Alt+F2");
}
TEST(hotkeyConflicts) {
    CHECK(chk({0x71, C | A})->kind == Conflict::duplicate);
    CHECK(chk({'C', C})->kind == Conflict::tooSimple);
    CHECK(chk({'C', C | S})->kind == Conflict::tooSimple);
    CHECK(chk({0x0D, 0})->kind == Conflict::tooSimple);
    CHECK(!chk({0x77, 0})); // F8 可單獨使用
    CHECK(chk({0x7B, C | A})->kind == Conflict::debugger);
    CHECK(chk({'Q', C | A})->kind == Conflict::altGr);
    CHECK(!chk({'V', C | A}));
    CHECK(chk({0x73, A})->kind == Conflict::system);
    CHECK(chk({'D', C | W})->kind == Conflict::system);
}
TEST(comboTitles) {
    CHECK(label::comboTitle({0x77, 0}, us) == "F8");
    CHECK(label::comboTitle({'A', A | W}, us) == "Win+Alt+A");
}

// ---- 狀態與幾何 ----
TEST(drawState) {
    DrawState s;
    s.holdBegan(); CHECK(s.drawing());
    s.holdEnded(); CHECK(!s.drawing());
    s.toggle(); s.holdBegan(); s.holdEnded(); CHECK(s.drawing());
    s.toggleHidden(); CHECK(!s.drawing());
    s.holdBegan(); s.toggle(); CHECK(!s.drawing());
    s.toggleHidden(); CHECK(!s.drawing()); // 恢復後不會突然進入畫圖模式
}
TEST(arrowShape) {
    auto a = arrowOutline({0, 0}, {200, 0}, 10);
    CHECK(a && (*a)[3] == (Pt{200, 0}));
    CHECK(near((*a)[2].x, 160) && near((*a)[2].y, 22) && near((*a)[4].y, -22) && near((*a)[1].y, 5));
    CHECK(!arrowOutline({0, 0}, {2, 0}, 8) && !arrowOutline({0, 0}, {0, 0}, 8));
    CHECK(!arrowOutline({0, 0}, {10, 0}, 8, 2)); // 200% 縮放時門檻也加倍
    CHECK((*arrowOutline({0, 0}, {10, 0}, 24))[2].x > 0);
    for (int d = 0; d < 360; d += 30) {
        double r = d * 3.14159265 / 180;
        Pt tip{50 + cos(r) * 150, 50 + sin(r) * 150};
        auto b = *arrowOutline({50, 50}, tip, 8);
        CHECK(near(std::hypot(b[2].x - tip.x, b[2].y - tip.y), std::hypot(b[4].x - tip.x, b[4].y - tip.y)));
    }
}
TEST(freehandStaysBounded) {
    StrokeModel s(Tool::freehand, 8, 1, {0, 0});
    Rect biggest;
    for (int i = 1; i <= 400; i++) {
        Rect d = s.move({i * 3.0, double(i % 20)});
        CHECK(!d.empty() && s.bounds().contains(d));
        if (d.w > biggest.w) biggest = d;
    }
    CHECK(s.chunks().size() > 8 && s.chunks().size() < 14);
    CHECK(biggest.w < 60); // 每次只重畫筆尖附近
    for (size_t i = 1; i < s.chunks().size(); i++) CHECK(s.chunks()[i - 1].path.back().to == s.chunks()[i].path.front().from); // 接縫連續
    CHECK(s.move({1200, 0}).empty()); // 幾乎沒動
}
TEST(partialRedrawMatchesWhole) {
    // 用「到曲線的距離」模擬筆跡像素：只重畫回報的範圍，最後必須和整筆一次畫完完全相同
    constexpr int W = 440, H = 130;
    for (double width : {4.0, 12.0}) {
        StrokeModel s(Tool::freehand, width, 1, {20, 65});
        std::vector<char> grid(W * H, 0);
        auto covered = [&](double x, double y) {
            double best = 1e9;
            for (auto& c : s.chunks()) {
                if (!c.bounds.inflated(1).contains(Pt{x, y})) continue;
                for (auto& q : c.path) for (int i = 0; i <= 4; i++) {
                    double t = i / 4.0, u = 1 - t;
                    best = std::min(best, std::hypot(u * u * q.from.x + 2 * u * t * q.ctrl.x + t * t * q.to.x - x, u * u * q.from.y + 2 * u * t * q.ctrl.y + t * t * q.to.y - y));
                }
            }
            return best <= s.width() / 2 + s.outlineWidth();
        };
        auto redraw = [&](Rect d) {
            for (int y = std::max(0, int(std::floor(d.y))); y < std::min(H, int(std::ceil(d.bottom()))); y++)
                for (int x = std::max(0, int(std::floor(d.x))); x < std::min(W, int(std::ceil(d.right()))); x++) grid[size_t(y * W + x)] = covered(x + 0.5, y + 0.5);
        };
        redraw(s.bounds());
        for (int i = 1; i <= 190; i++) redraw(s.move({20 + i * 2.0, 65 + std::sin(i / 6.0) * 40}));
        int wrong = 0, painted = 0;
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { bool c = covered(x + 0.5, y + 0.5); painted += c; wrong += c != bool(grid[size_t(y * W + x)]); }
        CHECK(painted > 1000 && wrong == 0);
    }
}
TEST(shortDragInvisible) {
    StrokeModel a(Tool::arrow, 8, 1, {0, 0});
    CHECK(!a.visible());
    a.move({3, 0}); CHECK(!a.visible());
    a.move({100, 0}); CHECK(a.visible());
    Rect d = a.move({10, 50});
    CHECK(d.right() > 100 && d.bottom() > 50); // 舊位置也要擦掉
    StrokeModel l(Tool::line, 8, 1, {0, 0});
    l.move({100, 0}); CHECK(l.visible() && l.chunks().size() == 1);
    l.move({1, 0}); CHECK(!l.visible() && l.chunks().empty());
}
TEST(colorsReadable) {
    Rgb black{0, 0, 0}, white{1, 1, 1};
    CHECK(outlineColor.contrast(white) > 7);
    for (size_t i = 0; i < colorNames.size(); i++) {
        CHECK(rgb(Color(i)).contrast(black) > 4.5);
        CHECK(rgb(Color(i)).contrast(outlineColor) > 4.5);
    }
}
TEST(hudPlacement) {
    Rect work{-1920, 40, 1920, 1000};
    for (double scale : {1.0, 1.5, 2.0})
        for (int p = 0; p < 6; p++) {
            Rect f = hudFrame(work, HudPos(p), 72 * scale, scale);
            CHECK(work.contains(f));
            CHECK(p < 3 ? f.bottom() > 1000 - 32 * scale * 2 : f.y < 40 + 64 * scale);
        }
}

// ---- 工具列 ----
TEST(barSnap) {
    Rect area{1920, -720, 1080, 1900}, m{2300, 200, 200, 80};
    CHECK(!bar::edgeFor(m, area, false));
    CHECK(bar::edgeFor(m, area, true) == BarEdge::left);
    m.x += 470;
    CHECK(bar::edgeFor(m, area, false) == BarEdge::right);
    CHECK(bar::edgeFor({2300, -700, 200, 80}, area, false) == BarEdge::top);
    CHECK(bar::edgeFor({2300, 1090, 200, 80}, area, false) == BarEdge::bottom);
}
TEST(barStaysOnScreenAndCoversStrip) {
    Rect area{1920, -720, 1080, 1900};
    for (int e = 0; e < 4; e++)
        for (Pt c : {Pt{1920, -720}, Pt{3000, 1180}, Pt{2400, 300}}) {
            Sz strip = bar::vertical(BarEdge(e)) ? Sz{8, 90} : Sz{90, 8};
            Rect big = bar::frame({290, 290}, c, BarEdge(e), area);
            CHECK(area.contains(big));
            CHECK(big.contains(bar::frame(strip, c, BarEdge(e), area)));
        }
}

// ---- 設定 ----
TEST(settingsDefaults) {
    Settings s;
    CHECK(s.keyScope == KeyScope::shortcuts && near(s.holdSeconds + s.fadeSeconds, 2));
    CHECK(s.allKeysApps == (V{"group:kicad", "group:freecad"}));
    CHECK(Settings::parse("") == s && Settings::parse("壞掉") == s && Settings::parse("[1]") == s && Settings::parse("{\"a\":") == s);
}
TEST(settingsRoundTrip) {
    Settings s;
    s.tool = Tool::freehand; s.color = Color::cyan; s.lineWidth = 12; s.holdSeconds = 1.3; s.keyPosition = HudPos::topRight;
    s.keyScope = KeyScope::all; s.hotkeys[Action::clear] = {0x77, 0}; s.barMode = BarMode::pinned; s.barPinned = {BarItem::draw};
    s.barEdge = BarEdge::top; s.barCenter = Pt{-5, 6}; s.allKeysApps = {"測試\"工具\\.exe"}; s.keyScreen = "\\\\?\\DISPLAY#X"; s.welcomed = true;
    CHECK(Settings::parse(s.serialize()) == s);
    s.allKeysApps = {}; s.barPinned = {};
    CHECK(Settings::parse(s.serialize()) == s); // 全部移除後不可自己加回來
}
TEST(settingsBadValues) {
    auto s = Settings::parse(R"({"tool":"laser","color":"green","lineWidth":9999,"fadeSeconds":-3,"keyDwell":"x","barX":1,"hotkeys":{"nope":{"vk":1,"mods":3},"clear":{"vk":99999,"mods":3}},"allKeysApps":["a.exe",5,""]})");
    CHECK(s.tool == Tool::arrow && s.color == Color::green && s.lineWidth == 24 && near(s.fadeSeconds, 0.2) && s.keyDwell == 2);
    CHECK(s.hotkeys == defaultBindings() && !s.barCenter && s.allKeysApps == V{"a.exe"});
}
TEST(jsonParser) {
    auto j = Json::parse("\xEF\xBB\xBF {\"k\":[1,-2.5e1,true,null,\"\\u4e2d\\ud83d\\ude00\\n\"]} ");
    CHECK(j && j->get("k")->a.size() == 5 && j->get("k")->a[1].n == -25 && j->get("k")->a[4].s == "中😀\n");
    for (const char* bad : {"{", "{}x", "[1,]", "\"\\u12\"", "nul", "1e999", "{\"a\" 1}"}) CHECK(!Json::parse(bad));
    CHECK(!Json::parse(std::string(1000, '['))); // 過深不會當掉
}

// ---- App 清單 ----
TEST(appGroups) {
    auto& d = apps::defaults;
    for (const char* p : {"C:\\Program Files\\KiCad\\9.0\\bin\\kicad.exe", "D:\\pcbnew.exe", "C:/x/EESCHEMA.EXE", "C:\\FreeCAD\\bin\\FreeCAD.exe", "C:\\f\\FreeCAD_weekly.exe"})
        CHECK(!apps::match(apps::identify(p), d).empty());
    for (const char* p : {"chrome.exe", "mykicad.exe", "freecad.txt", ""}) CHECK(apps::match(apps::identify(p), d).empty());
    CHECK(apps::match("a.exe", {""}).empty());
}
TEST(appAddRemove) {
    CHECK(apps::adding("pcbnew.exe", {}) == V{"group:kicad"});
    CHECK(apps::adding("freecad.exe", {"group:freecad"}) == V{"group:freecad"});
    CHECK(apps::adding("a.exe", apps::adding("a.exe", {"b.exe"})) == (V{"b.exe", "a.exe"}));
    CHECK(apps::adding("", {"b.exe"}) == V{"b.exe"});
    CHECK(apps::removing("pcbnew.exe", {"group:kicad", "b.exe"}) == V{"b.exe"});
    CHECK(apps::removing("group:kicad", {"group:kicad", "b.exe"}) == V{"b.exe"});
}

int main() {
    for (auto& [n, f] : all()) {
        current = n;
        int before = failures;
        f();
        printf("%s %s\n", failures == before ? "通過" : "失敗", n);
    }
    printf("%zu 項測試，%d 個檢查，%d 個失敗\n", all().size(), checks, failures);
    return failures != 0;
}
