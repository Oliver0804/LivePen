#include "settings.hpp"
#include <cstdio>
#include <cstdlib>

namespace lp {

// ---- JSON ----

static void quote(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += char(c);
    }
    out += '"';
}

std::string Json::dump(int ind) const {
    std::string out, pad(size_t(ind + 2), ' '), end(size_t(ind), ' ');
    switch (type) {
        case null: return "null";
        case boolean: return b ? "true" : "false";
        case number: { char t[32]; snprintf(t, sizeof t, "%.10g", n); return t; }
        case string: quote(out, s); return out;
        case array: {
            out = "[";
            for (auto& v : a) out += (out.size() > 1 ? ", " : "") + v.dump(ind + 2);
            return out + "]";
        }
        case object: {
            out = "{\n";
            bool first = true;
            for (auto& [k, v] : o) {
                if (!first) out += ",\n";
                first = false;
                out += pad;
                quote(out, k);
                out += ": " + v.dump(ind + 2);
            }
            return out + "\n" + end + "}";
        }
    }
    return out;
}

namespace {
struct Parser {
    const char *p, *e;
    int depth = 0;
    void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; }
    bool lit(const char* t) {
        const char* q = p;
        for (; *t; t++, q++) if (q >= e || *q != *t) return false;
        p = q;
        return true;
    }
    static void utf8(std::string& s, uint32_t c) {
        if (c < 0x80) s += char(c);
        else if (c < 0x800) { s += char(0xC0 | c >> 6); s += char(0x80 | (c & 63)); }
        else if (c < 0x10000) { s += char(0xE0 | c >> 12); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
        else { s += char(0xF0 | c >> 18); s += char(0x80 | (c >> 12 & 63)); s += char(0x80 | (c >> 6 & 63)); s += char(0x80 | (c & 63)); }
    }
    bool hex(uint32_t& v) {
        if (e - p < 4) return false;
        v = 0;
        for (int i = 0; i < 4; i++) {
            char c = *p++;
            int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) return false;
            v = v * 16 + uint32_t(d);
        }
        return true;
    }
    bool str(std::string& s) {
        if (p >= e || *p != '"') return false;
        for (p++; p < e && *p != '"';) {
            if (*p != '\\') { s += *p++; continue; }
            if (++p >= e) return false;
            char c = *p++;
            switch (c) {
                case 'n': s += '\n'; break;
                case 't': s += '\t'; break;
                case 'r': s += '\r'; break;
                case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;
                case 'u': {
                    uint32_t v, lo;
                    if (!hex(v)) return false;
                    if (v >= 0xD800 && v < 0xDC00) {
                        if (!lit("\\u") || !hex(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
                        v = 0x10000 + ((v - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8(s, v);
                    break;
                }
                default: s += c;
            }
        }
        if (p >= e) return false;
        p++;
        return true;
    }
    bool value(Json& j) {
        if (++depth > 32) return false;
        ws();
        bool ok = body(j);
        ws();
        depth--;
        return ok;
    }
    bool body(Json& j) {
        if (p >= e) return false;
        if (*p == '{') {
            j.type = Json::object;
            p++; ws();
            if (lit("}")) return true;
            do {
                std::string k;
                ws();
                if (!str(k)) return false;
                ws();
                if (!lit(":") || !value(j.o[k])) return false;
            } while (lit(","));
            return lit("}");
        }
        if (*p == '[') {
            j.type = Json::array;
            p++; ws();
            if (lit("]")) return true;
            do { j.a.emplace_back(); if (!value(j.a.back())) return false; } while (lit(","));
            return lit("]");
        }
        if (*p == '"') { j.type = Json::string; return str(j.s); }
        if (lit("true")) { j = Json(true); return true; }
        if (lit("false")) { j = Json(false); return true; }
        if (lit("null")) { j = Json(); return true; }
        std::string t;
        while (p < e && t.size() < 40 && (isdigit((unsigned char)*p) || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E')) t += *p++;
        char* end = nullptr;
        double v = strtod(t.c_str(), &end);
        if (t.empty() || *end || !std::isfinite(v)) return false;
        j = Json(v);
        return true;
    }
};
}

std::optional<Json> Json::parse(const std::string& t) {
    Parser p{t.data(), t.data() + t.size()};
    if (t.rfind("\xEF\xBB\xBF", 0) == 0) p.p += 3;
    Json j;
    if (!p.value(j) || p.p != p.e) return {};
    return j;
}

// ---- App 清單 ----
namespace apps {

static std::string lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

std::string identify(const std::string& path) {
    size_t i = path.find_last_of("\\/");
    return lower(i == std::string::npos ? path : path.substr(i + 1));
}

static bool inGroup(const std::string& id, const std::string& group) {
    if (group == "group:kicad")
        for (const char* n : {"kicad.exe", "eeschema.exe", "pcbnew.exe", "gerbview.exe", "pl_editor.exe", "pcb_calculator.exe", "bitmap2component.exe"})
            if (id == n) return true;
    // 官方版是 freecad.exe；攜帶版與每週版有時帶版號
    if (group == "group:freecad") return id.rfind("freecad", 0) == 0 && id.size() > 4 && id.substr(id.size() - 4) == ".exe";
    return false;
}

std::string entryFor(const std::string& id) {
    for (auto& d : defaults) if (inGroup(id, d)) return d;
    return id;
}
const char* groupName(const std::string& e) { return e == "group:kicad" ? "KiCad" : e == "group:freecad" ? "FreeCAD" : nullptr; }

std::string match(const std::string& id, const std::vector<std::string>& list) {
    if (!id.empty()) for (auto& e : list) if (!e.empty() && (e == id || inGroup(id, e))) return e;
    return {};
}
std::vector<std::string> adding(const std::string& id, std::vector<std::string> list) {
    if (!id.empty() && match(id, list).empty()) list.push_back(entryFor(id));
    return list;
}
std::vector<std::string> removing(const std::string& id, std::vector<std::string> list) {
    std::erase_if(list, [&](auto& e) { return !match(id, {e}).empty(); });
    return list;
}
}

// ---- 設定 ----

template <class E, size_t N> static void readEnum(const Json* j, const std::array<Name, N>& names, E& out) {
    if (j && j->type == Json::string) for (size_t i = 0; i < N; i++) if (j->s == names[i].id) out = E(i);
}
static void readNum(const Json* j, Range r, double& out) { if (j && j->type == Json::number) out = r.clamp(j->n); }
static void readBool(const Json* j, bool& out) { if (j && j->type == Json::boolean) out = j->b; }

Settings Settings::parse(const std::string& text) {
    Settings s;
    auto root = Json::parse(text);
    if (!root || root->type != Json::object) return s;
    auto g = [&](const char* k) { return root->get(k); };
    readEnum(g("tool"), toolNames, s.tool);
    readEnum(g("color"), colorNames, s.color);
    readNum(g("lineWidth"), lineWidthRange, s.lineWidth);
    readNum(g("holdSeconds"), holdRange, s.holdSeconds);
    readNum(g("fadeSeconds"), fadeRange, s.fadeSeconds);
    readBool(g("keysEnabled"), s.keysEnabled);
    readEnum(g("keyScope"), keyScopeNames, s.keyScope);
    if (auto j = g("allKeysApps"); j && j->type == Json::array) {
        s.allKeysApps.clear();
        for (auto& v : j->a) if (v.type == Json::string && !v.s.empty()) s.allKeysApps.push_back(v.s);
    }
    readEnum(g("keyPosition"), hudPosNames, s.keyPosition);
    readNum(g("keyFontSize"), fontRange, s.keyFontSize);
    readNum(g("keyDwell"), dwellRange, s.keyDwell);
    if (auto j = g("keyScreen"); j && j->type == Json::string && !j->s.empty()) s.keyScreen = j->s;
    readBool(g("welcomed"), s.welcomed);
    readBool(g("barEnabled"), s.barEnabled);
    readEnum(g("barMode"), barModeNames, s.barMode);
    if (auto j = g("barPinned"); j && j->type == Json::array) {
        s.barPinned.clear();
        for (size_t i = 0; i < barItemNames.size(); i++)
            for (auto& v : j->a) if (v.type == Json::string && v.s == barItemNames[i].id) { s.barPinned.push_back(BarItem(i)); break; }
    }
    if (auto j = g("barEdge"); j && j->type == Json::string)
        for (size_t i = 0; i < barEdgeNames.size(); i++) if (j->s == barEdgeNames[i].id) s.barEdge = BarEdge(i);
    if (auto x = g("barX"), y = g("barY"); x && y && x->type == Json::number && y->type == Json::number) s.barCenter = Pt{x->n, y->n};
    if (auto j = g("hotkeys"); j && j->type == Json::object)
        for (size_t i = 0; i < actionNames.size(); i++)
            if (auto h = j->get(actionNames[i].id)) {
                auto vk = h->get("vk"), m = h->get("mods");
                if (vk && m && vk->type == Json::number && m->type == Json::number && vk->n >= 1 && vk->n <= 254 && m->n >= 0 && m->n <= 15)
                    s.hotkeys[Action(i)] = KeyCombo(uint16_t(vk->n), Mods(m->n));
            }
    return s;
}

std::string Settings::serialize() const {
    Json j = Json::obj();
    auto& o = j.o;
    o["tool"] = toolNames[size_t(tool)].id;
    o["color"] = colorNames[size_t(color)].id;
    o["lineWidth"] = lineWidth;
    o["holdSeconds"] = holdSeconds;
    o["fadeSeconds"] = fadeSeconds;
    o["keysEnabled"] = keysEnabled;
    o["keyScope"] = keyScopeNames[size_t(keyScope)].id;
    Json list = Json::arr();
    for (auto& e : allKeysApps) list.a.emplace_back(e);
    o["allKeysApps"] = list;
    o["appDefaultsVersion"] = apps::defaultsVersion; // 之後新增預設 App 時，用來只補一次
    o["keyPosition"] = hudPosNames[size_t(keyPosition)].id;
    o["keyFontSize"] = keyFontSize;
    o["keyDwell"] = keyDwell;
    o["keyScreen"] = keyScreen;
    o["welcomed"] = welcomed;
    o["barEnabled"] = barEnabled;
    o["barMode"] = barModeNames[size_t(barMode)].id;
    Json pins = Json::arr();
    for (auto i : barPinned) pins.a.emplace_back(barItemNames[size_t(i)].id);
    o["barPinned"] = pins;
    if (barEdge) o["barEdge"] = barEdgeNames[size_t(*barEdge)].id;
    if (barCenter) { o["barX"] = barCenter->x; o["barY"] = barCenter->y; }
    Json h = Json::obj();
    for (auto& [a, c] : hotkeys) {
        Json v = Json::obj();
        v.o["vk"] = int(c.vk);
        v.o["mods"] = int(c.mods);
        h.o[actionNames[size_t(a)].id] = v;
    }
    o["hotkeys"] = h;
    return j.dump() + "\n";
}

} // namespace lp
