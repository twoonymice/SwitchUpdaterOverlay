#pragma once
// SwitchUpdater.ovl 1.6.0: ARCropolis workspaces and Switch Mods profiles.
// Profile JSON matches SwitchModsAutoUpdater 1.9.0 / 2.0.0 profiles.json
// ("format": "SwitchModsAutoUpdater-profiles", "version": 1).
#include "prelude.hpp"
#include "cJSON.h"

namespace arc {
using namespace sdio;
static const char* const kRoot = "ultimate/arcropolis/config";

struct Choice {
    std::string dir, workspace, preset, uidTail;
    bool active = false, legacy = false, hasPreset = false;
    int rank = 0, userNo = 0;
    long long modified = 0;
    std::string key() const { return dir + "|" + workspace; }
    std::string label() const { return "Profile " + std::to_string(rank) + " (\xE2\x80\xA6" + uidTail + ") \xC2\xB7 " + workspace; }
};

inline std::string unquote(std::string s) {
    s = trim(s);
    while (!s.empty() && s.front() == '"') s.erase(0, 1);
    while (!s.empty() && s.back() == '"') s.pop_back();
    return s;
}

// workspace_list is a JSON object { "name": "preset_file" }. Keep raw (escaped) text like the desktop app.
inline std::vector<std::pair<std::string, std::string>> parseList(const std::string& s) {
    std::vector<std::pair<std::string, std::string>> out;
    size_t i = 0;
    auto q = [&](std::string& v) -> bool {
        if (i >= s.size() || s[i] != '"') return false;
        size_t a = ++i;
        while (i < s.size() && s[i] != '"') { if (s[i] == '\\') ++i; ++i; }
        if (i >= s.size()) return false;
        v = s.substr(a, i - a); ++i; return true;
    };
    while (i < s.size()) {
        if (s[i] != '"') { ++i; continue; }
        std::string k, v;
        if (!q(k)) break;
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (i >= s.size() || s[i] != ':') continue;
        ++i;
        while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
        if (!q(v)) continue;
        bool dup = false;
        for (auto& p : out) if (p.first == k) { p.second = v; dup = true; }
        if (!dup) out.push_back({k, v});
        if (out.size() >= 64) break;
    }
    return out;
}

inline std::vector<Choice> listChoices() {
    std::vector<Choice> res;
    std::vector<std::pair<std::string, long long>> order;
    for (const auto& a : list(kRoot, 64)) {
        if (!a.dir) continue;
        for (const auto& b : list(std::string(kRoot) + "/" + a.name, 64)) {
            if (!b.dir) continue;
            std::string d = std::string(kRoot) + "/" + a.name + "/" + b.name;
            if (!exists(d + "/presets") && !exists(d + "/workspace_list") && !exists(d + "/workspace")) continue;
            long long newest = 0;
            for (const auto& e : list(d, 256)) if (!e.dir) newest = std::max(newest, mtime(d + "/" + e.name));
            std::string raw, lst;
            readText(d + "/workspace", raw, 4096);
            std::string ws = unquote(raw);
            readText(d + "/workspace_list", lst, 32 * 1024);
            auto map = parseList(lst);
            if (map.empty()) map.push_back({"Default", "presets"});
            auto has = [&](const std::string& k) { for (auto& p : map) if (p.first == k) return true; return false; };
            if (ws.empty()) ws = has("Default") ? "Default" : map[0].first;
            if (!has(ws)) map.push_back({ws, ws == "Default" ? "presets" : ws});
            std::stable_sort(map.begin(), map.end(), [&](const auto& x, const auto& y) {
                bool xa = x.first == ws, ya = y.first == ws;
                if (xa != ya) return xa;
                return lower(x.first) < lower(y.first);
            });
            bool legacy = exists(d + "/legacy_discovery");
            std::string tail = b.name.size() > 4 ? b.name.substr(b.name.size() - 4) : b.name;
            order.push_back({d, newest});
            for (auto& p : map) {
                Choice c;
                c.dir = d; c.workspace = p.first; c.preset = p.second.empty() ? "presets" : p.second;
                c.uidTail = tail; c.active = p.first == ws; c.legacy = legacy; c.modified = newest;
                c.hasPreset = (safeRel(c.preset) && isFile(d + "/" + c.preset)) || isFile(d + "/presets");
                res.push_back(c);
            }
        }
    }
    std::sort(order.begin(), order.end(), [](const auto& x, const auto& y) { return x.second != y.second ? x.second > y.second : x.first < y.first; });
    for (auto& c : res) for (size_t i = 0; i < order.size(); ++i) if (order[i].first == c.dir) c.rank = static_cast<int>(i + 1);
    // Same stable numbering as Switch Mods Auto-Updater 2.0.2: by UID folder, case-insensitive.
    std::vector<std::string> ids;
    for (auto& o : order) ids.push_back(o.first);
    std::sort(ids.begin(), ids.end(), [](const std::string& a, const std::string& b) { std::string x = lower(a), y = lower(b); return x != y ? x < y : a < b; });
    for (auto& c : res) for (size_t i = 0; i < ids.size(); ++i) if (ids[i] == c.dir) c.userNo = static_cast<int>(i + 1);
    std::stable_sort(res.begin(), res.end(), [](const Choice& x, const Choice& y) { return x.rank < y.rank; });
    return res;
}

inline const Choice* pick(const std::vector<Choice>& cs, const std::string& key = "") {
    if (cs.empty()) return nullptr;
    if (!key.empty()) for (const auto& c : cs) if (c.key() == key) return &c;
    for (const auto& c : cs) if (c.rank == 1 && c.active) return &c;
    return &cs[0];
}

inline bool activate(const Choice& c) {
    std::string rel = c.dir + "/workspace", before;
    readText(rel, before, 4096);
    std::string b = trim(before);
    std::string body = (b.size() >= 2 && b.front() == '"' && b.back() == '"') ? "\"" + c.workspace + "\"" : c.workspace;
    if (!writeText(rel, body)) return false;
    std::string after;
    return readText(rel, after, 4096) && unquote(after) == c.workspace;
}

inline uint32_t crc32(const std::string& s) {
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char ch : s) {
        c ^= ch;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return c ^ 0xFFFFFFFFu;
}
inline uint64_t hash40(const std::string& s) { return (static_cast<uint64_t>(s.size() & 0xFF) << 32) | crc32(s); }

inline std::vector<uint64_t> tokens(const std::string& body) {
    std::vector<uint64_t> out;
    size_t i = 0;
    while (i < body.size()) {
        if (!std::isdigit(static_cast<unsigned char>(body[i]))) { ++i; continue; }
        uint64_t v = 0;
        while (i < body.size() && std::isdigit(static_cast<unsigned char>(body[i]))) v = v * 10 + (body[i++] - '0');
        out.push_back(v);
    }
    return out;
}
inline std::string formatPreset(const std::vector<uint64_t>& t) {
    std::string s = "[";
    for (size_t i = 0; i < t.size(); ++i) { if (i) s += ','; s += std::to_string(t[i]); }
    return s + "]";
}
inline bool listed(const std::vector<uint64_t>& t, const std::string& folder) {
    uint64_t a = hash40("sd:/ultimate/mods/" + folder), b = hash40("sd:/ultimate/mods/" + folder + "/"), c = hash40("ultimate/mods/" + folder);
    for (uint64_t v : t) { v &= 0xFFFFFFFFFFull; if (v == a || v == b || v == c) return true; }
    return false;
}
} // namespace arc

namespace profiles {
using namespace sdio;

static const char* const kPath = "config/switch_updater/profiles.json";
static const char* const kAltPath = "ultimate/autoupdater/profiles.json";
static const char* const kPluginDir = "atmosphere/contents/01006A800016E000/romfs/skyline/plugins";
static const char* const kDisabledPlugins = "temporarily disabled";
static const char* const kOverlayOff = "switch/.overlays/disabled";
static const char* const kHomebrewOff = "switch/disabled";
static const char* const kCosmeticOff = "ultimate/disabled_mods";
static constexpr size_t kMaxJson = 384 * 1024;

struct Item { std::string path, name, kind; bool enabled = true; };
struct Profile {
    std::string name, arcWorkspace, arcLabel, preludeMode; // preludeMode: "", "nextendo", "nintendo"
    std::vector<Item> plugins, cosmetics;
};
struct Store {
    std::vector<Profile> list;
    std::string active = "Main";
    std::string path = kPath;
    bool fromDisk = false;
    std::string error;
    int index(const std::string& n) const { for (size_t i = 0; i < list.size(); ++i) if (ieq(list[i].name, n)) return static_cast<int>(i); return -1; }
};

inline bool validPath(const std::string& kind, const std::string& path) {
    if (!safeRel(path)) return false;
    std::string l = lower(path);
    size_t parts = split(path, '/').size();
    if (kind == "Plugin") return starts(l, "atmosphere/contents/") && ends(l, ".nro") && ends(dirOf(l), "/skyline/plugins");
    if (kind == "Sysmodule") return starts(l, "atmosphere/contents/") && parts == 3;
    if (kind == "Overlay") return starts(l, "switch/.overlays/") && parts == 3 && ends(l, ".ovl");
    if (kind == "Homebrew") return starts(l, "switch/") && parts == 2 && !starts(l, "switch/.") && l != kHomebrewOff;
    if (kind == "Cosmetic") return starts(l, "ultimate/mods/") && parts == 3;
    return false;
}
inline bool validWorkspace(const std::string& key) {
    size_t bar = key.find('|');
    if (bar == std::string::npos || bar == 0 || bar == key.size() - 1) return false;
    std::string d = key.substr(0, bar);
    return safeRel(d) && starts(lower(d), std::string(arc::kRoot) + "/");
}
inline std::string disabledPath(const Item& i) {
    std::string f = nameOf(i.path);
    if (i.kind == "Plugin") return dirOf(i.path) + "/" + kDisabledPlugins + "/" + f;
    if (i.kind == "Sysmodule") return i.path + "/flags/boot2.flag.disabled";
    if (i.kind == "Overlay") return std::string(kOverlayOff) + "/" + f;
    if (i.kind == "Homebrew") return std::string(kHomebrewOff) + "/" + f;
    if (i.kind == "Cosmetic") return std::string(kCosmeticOff) + "/" + f;
    return "";
}
// Never switched off by a profile from the overlay.
inline bool protectedItem(const Item& i) {
    std::string l = lower(i.path);
    return l == "atmosphere/contents/420000000007e51a" || l == "atmosphere/contents/420000000007e51b" ||
           l == "atmosphere/contents/420000000000000b" || l == "atmosphere/contents/420000000000011b" ||
           l == "atmosphere/contents/00ff0000a11ce0ff" || l == "switch/.overlays/switchupdater.ovl" ||
           l == "switch/.overlays/ovlmenu.ovl" || l == "switch/prelude_hosts_backup" ||
           l == "switch/daybreak.nro" || l == "switch/haze.nro" || l == "switch/reboot_to_payload.nro";
}

inline std::string jstr(const cJSON* o, const char* k) {
    const cJSON* v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) && v->valuestring ? v->valuestring : "";
}
// Streaming reader so a profiles file never needs a full JSON tree in the overlay heap.
struct Jr {
    const std::string& s; size_t i = 0; bool ok = true;
    explicit Jr(const std::string& b) : s(b) {}
    void ws() { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i; }
    char peek() { ws(); return i < s.size() ? s[i] : '\0'; }
    bool eat(char c) { if (peek() == c) { ++i; return true; } return false; }
    void need(char c) { if (!eat(c)) ok = false; }
    unsigned hex4() {
        unsigned v = 0;
        for (int k = 0; k < 4; ++k) {
            if (i >= s.size() || !std::isxdigit(static_cast<unsigned char>(s[i]))) { ok = false; return 0; }
            char c = s[i++]; v = v * 16 + (c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
        }
        return v;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += static_cast<char>(c);
        else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 63)); }
        else if (c < 0x10000) { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 63)); o += static_cast<char>(0x80 | (c & 63)); }
        else { o += static_cast<char>(0xF0 | (c >> 18)); o += static_cast<char>(0x80 | ((c >> 12) & 63)); o += static_cast<char>(0x80 | ((c >> 6) & 63)); o += static_cast<char>(0x80 | (c & 63)); }
    }
    std::string str() {
        std::string o;
        need('"');
        while (ok) {
            if (i >= s.size()) { ok = false; break; }
            char c = s[i++];
            if (c == '"') break;
            if (c != '\\') { o += c; continue; }
            if (i >= s.size()) { ok = false; break; }
            char e = s[i++];
            switch (e) {
                case 'n': o += '\n'; break; case 'r': o += '\r'; break; case 't': o += '\t'; break;
                case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case 'u': {
                    unsigned u = hex4();
                    if (u >= 0xD800 && u < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
                        i += 2; unsigned l = hex4();
                        u = (l >= 0xDC00 && l < 0xE000) ? 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00) : 0xFFFD;
                    }
                    utf8(o, u); break;
                }
                default: o += e;
            }
        }
        return o;
    }
    void skip(int depth = 0) {
        if (depth > 16) { ok = false; return; }
        char c = peek();
        if (c == '"') { str(); return; }
        if (c == '{' || c == '[') {
            char close = c == '{' ? '}' : ']';
            ++i;
            if (eat(close)) return;
            while (ok) {
                if (c == '{') { str(); need(':'); }
                skip(depth + 1);
                if (eat(',')) continue;
                need(close); return;
            }
            return;
        }
        size_t b = i;
        while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '-' || s[i] == '+' || s[i] == '.')) ++i;
        if (i == b) ok = false;
    }
    std::string strOrSkip() { if (peek() == '"') return str(); skip(); return ""; }
    template <class F> void obj(F f) {
        need('{');
        if (eat('}')) return;
        while (ok) {
            std::string k = str(); need(':');
            if (!ok) return;
            f(k);
            if (eat(',')) continue;
            need('}'); return;
        }
    }
    template <class F> void arr(F f) {
        if (peek() != '[') { skip(); return; }
        ++i;
        if (eat(']')) return;
        while (ok) {
            f();
            if (eat(',')) continue;
            need(']'); return;
        }
    }
};

inline void itemsIn(Jr& j, bool cosmetic, std::vector<Item>& out) {
    j.arr([&]() {
        if (j.peek() != '{') { j.skip(); return; }
        Item it;
        j.obj([&](const std::string& k) {
            if (k == "path") it.path = j.strOrSkip();
            else if (k == "name") it.name = j.strOrSkip();
            else if (k == "kind") it.kind = j.strOrSkip();
            else if (k == "enabled") { it.enabled = !(j.peek() == 'f'); j.skip(); }
            else j.skip();
        });
        if (cosmetic) it.kind = "Cosmetic";
        if (!validPath(it.kind, it.path)) return;
        for (const auto& x : out) if (x.path.size() == it.path.size() && ieq(x.path, it.path)) return;
        if (it.name.empty()) it.name = nameOf(it.path);
        out.push_back(std::move(it));
    });
}

inline Store load() {
    Store st;
    if (!isFile(kPath) && isFile(kAltPath)) st.path = kAltPath;
    if (isFile(st.path)) {
        std::string body;
        if (!readText(st.path, body, kMaxJson)) st.error = "profiles.json is too large for the overlay (limit 384 KB).";
        else {
            Jr j(body);
            j.obj([&](const std::string& k) {
                if (k == "active") st.active = j.strOrSkip();
                else if (k == "profiles") j.arr([&]() {
                    if (j.peek() != '{') { j.skip(); return; }
                    if (st.list.size() >= 64) { j.ok = false; return; }
                    Profile pr;
                    j.obj([&](const std::string& f) {
                        if (f == "name") pr.name = trim(j.strOrSkip());
                        else if (f == "arc_workspace") pr.arcWorkspace = j.strOrSkip();
                        else if (f == "arc_workspace_label") pr.arcLabel = j.strOrSkip();
                        else if (f == "prelude_mode") pr.preludeMode = lower(j.strOrSkip());
                        else if (f == "plugins") itemsIn(j, false, pr.plugins);
                        else if (f == "cosmetic_mods") itemsIn(j, true, pr.cosmetics);
                        else j.skip();
                    });
                    if (pr.name.empty() || st.index(pr.name) >= 0) return;
                    if (ieq(pr.name, "Main")) pr.name = "Main";
                    if (!validWorkspace(pr.arcWorkspace)) { pr.arcWorkspace.clear(); pr.arcLabel.clear(); }
                    if (pr.preludeMode != "nextendo" && pr.preludeMode != "nintendo") pr.preludeMode.clear();
                    st.list.push_back(std::move(pr));
                });
                else j.skip();
            });
            if (j.peek() != '\0') j.ok = false;
            if (!j.ok) { st.list.clear(); st.active = "Main"; st.error = "profiles.json could not be read."; }
            else st.fromDisk = true;
        }
    }
    int m = st.index("Main");
    if (m < 0) { Profile pr; pr.name = "Main"; st.list.insert(st.list.begin(), pr); }
    else if (m > 0) std::rotate(st.list.begin(), st.list.begin() + m, st.list.begin() + m + 1);
    int a = st.index(st.active);
    st.active = a >= 0 ? st.list[a].name : "Main";
    return st;
}

inline void esc(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += static_cast<char>(c); }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
    o += '"';
}
inline void itemsOut(std::string& o, const std::vector<Item>& v) {
    o += '[';
    for (size_t i = 0; i < v.size(); ++i) {
        if (i) o += ',';
        o += "{\"path\":"; esc(o, v[i].path);
        o += ",\"name\":"; esc(o, v[i].name);
        o += ",\"kind\":"; esc(o, v[i].kind);
        o += v[i].enabled ? ",\"enabled\":true}" : ",\"enabled\":false}";
    }
    o += ']';
}
inline std::string serialize(const Store& st) {
    std::string o = "{\"format\":\"SwitchModsAutoUpdater-profiles\",\"version\":1,\"active\":";
    esc(o, st.active);
    o += ",\"profiles\":[";
    for (size_t i = 0; i < st.list.size(); ++i) {
        const Profile& p = st.list[i];
        if (i) o += ',';
        o += "{\"name\":"; esc(o, p.name);
        o += ",\"arc_workspace\":"; esc(o, p.arcWorkspace);
        o += ",\"arc_workspace_label\":"; esc(o, p.arcLabel);
        if (!p.preludeMode.empty()) { o += ",\"prelude_mode\":"; esc(o, p.preludeMode); }
        o += ",\"enabled_plugins\":[";
        bool first = true;
        for (const auto& it : p.plugins) if (it.enabled) { if (!first) o += ','; first = false; esc(o, it.path); }
        o += "],\"disabled_plugins\":[";
        first = true;
        for (const auto& it : p.plugins) if (!it.enabled) { if (!first) o += ','; first = false; esc(o, disabledPath(it)); }
        o += "],\"plugins\":"; itemsOut(o, p.plugins);
        o += ",\"cosmetic_mods\":"; itemsOut(o, p.cosmetics);
        o += '}';
    }
    return o + "]}";
}
inline bool save(const Store& st) {
    if (!st.error.empty()) return false; // never overwrite a file we could not read
    std::string body = serialize(st);
    if (body.size() > kMaxJson) return false;
    return writeText(st.path, body);
}

inline std::string sysmoduleName(const std::string& dir) {
    std::string id = lower(nameOf(dir));
    if (id == "420000000000011b") return "ftpsrv";
    if (id == "00ff0000a11ce0ff") return "Horizon-OC";
    if (id == "420000000000000b") return "sys-patch";
    if (id == "0100000000005755") return "SwitchUpdater USB Bridge";
    std::string tb;
    if (readText(dir + "/toolbox.json", tb, 4096)) {
        cJSON* j = cJSON_ParseWithLength(tb.c_str(), tb.size());
        std::string n = j ? jstr(j, "name") : "";
        cJSON_Delete(j);
        if (!n.empty()) return n;
    }
    return nameOf(dir);
}

// Current on-card state, in the same shape the desktop app stores.
inline Profile snapshot(const std::string& name, prelude::Boot boot) {
    Profile p; p.name = name;
    auto add = [&](std::vector<Item>& v, const std::string& path, const std::string& kind, bool en, const std::string& nm = "") {
        Item it{path, nm.empty() ? nameOf(path) : nm, kind, en};
        if (!validPath(kind, path) || protectedItem(it)) return;
        for (const auto& x : v) if (ieq(x.path, path)) return;
        v.push_back(std::move(it));
    };
    for (const auto& e : list("atmosphere/contents", 1024)) {
        if (!e.dir) continue;
        std::string d = "atmosphere/contents/" + e.name;
        if (!isFile(d + "/exefs.nsp")) continue;
        bool on = isFile(d + "/flags/boot2.flag"), off = isFile(d + "/flags/boot2.flag.disabled");
        if (!on && !off) continue;
        add(p.plugins, d, "Sysmodule", on, sysmoduleName(d));
    }
    for (int pass = 0; pass < 2; ++pass) {
        std::string d = pass ? kOverlayOff : "switch/.overlays";
        for (const auto& e : list(d, 256)) if (!e.dir) add(p.plugins, "switch/.overlays/" + e.name, "Overlay", pass == 0);
    }
    for (int pass = 0; pass < 2; ++pass) {
        std::string d = pass ? kHomebrewOff : "switch";
        for (const auto& e : list(d, 512)) {
            bool app = !e.dir && ends(lower(e.name), ".nro");
            if (e.dir && e.name[0] != '.' && !ieq(e.name, "disabled"))
                for (const auto& c : list(d + "/" + e.name, 128)) if (!c.dir && ends(lower(c.name), ".nro")) { app = true; break; }
            if (app) add(p.plugins, "switch/" + e.name, "Homebrew", pass == 0);
        }
    }
    for (int pass = 0; pass < 2; ++pass) {
        std::string d = pass ? std::string(kPluginDir) + "/" + kDisabledPlugins : std::string(kPluginDir);
        for (const auto& e : list(d, 512)) if (!e.dir) add(p.plugins, std::string(kPluginDir) + "/" + e.name, "Plugin", pass == 0);
    }
    auto choices = arc::listChoices();
    const arc::Choice* c = arc::pick(choices);
    std::vector<uint64_t> toks; bool preset = false;
    if (c) {
        p.arcWorkspace = c->key(); p.arcLabel = c->label();
        if (c->hasPreset && !c->legacy) {
            std::string rel = c->dir + "/" + c->preset, body;
            if (!safeRel(rel) || !isFile(rel)) rel = c->dir + "/presets";
            if (readText(rel, body, 128 * 1024)) { toks = arc::tokens(body); preset = true; }
        }
    }
    for (const auto& e : list("ultimate/mods", 1500)) {
        if (!e.dir || ends(lower(e.name), ".disabled")) continue;
        bool dot = e.name[0] == '.';
        std::string clean = e.name;
        while (!clean.empty() && clean[0] == '.') clean.erase(0, 1);
        bool en = !dot && (!preset || arc::listed(toks, e.name));
        add(p.cosmetics, "ultimate/mods/" + clean, "Cosmetic", en);
    }
    for (const auto& e : list(kCosmeticOff, 1500)) if (e.dir) add(p.cosmetics, "ultimate/mods/" + e.name, "Cosmetic", false);
    prelude::State ps = prelude::detect(boot);
    if (ps.installed && ps.mode != prelude::Mode::Capture) p.preludeMode = ps.mode == prelude::Mode::Nextendo ? "nextendo" : "nintendo";
    return p;
}

struct ApplyResult {
    int applied = 0, errors = 0;
    bool reboot = false, smashChanged = false;
    std::vector<std::string> notes;
    void err(const std::string& s) { ++errors; if (notes.size() < 6) notes.push_back(s); }
    void note(const std::string& s) { if (notes.size() < 6) notes.push_back(s); }
};

inline ApplyResult apply(const Profile& p, prelude::Boot boot) {
    ApplyResult r;
    auto choices = arc::listChoices();
    const arc::Choice* choice = nullptr;
    if (validWorkspace(p.arcWorkspace)) {
        for (const auto& c : choices) if (c.key() == p.arcWorkspace) choice = &c;
        if (!choice) r.err("ARCropolis workspace not found on the SD card.");
        else if (!choice->active) {
            if (arc::activate(*choice)) { ++r.applied; r.smashChanged = true; }
            else r.err("Could not switch the ARCropolis workspace.");
        }
    }
    if (!choice) choice = arc::pick(choices);

    for (const auto& it : p.plugins) {
        if (!validPath(it.kind, it.path)) continue;
        if (!it.enabled && protectedItem(it)) { r.note("Kept " + it.name + " enabled (required)."); continue; }
        std::string dis = disabledPath(it);
        if (it.kind == "Sysmodule") {
            if (!isDir(it.path)) continue;
            std::string on = it.path + "/flags/boot2.flag";
            bool isOff = isFile(dis) && !isFile(on);
            if (it.enabled && isOff) {
                if (move(dis, on)) { ++r.applied; r.reboot = true; } else r.err("Could not enable " + it.name + ".");
            } else if (!it.enabled && !isOff) {
                bool ok;
                if (isFile(on)) { removeFile(dis); ok = move(on, dis); }
                else ok = writeText(dis, "");
                if (ok) { ++r.applied; r.reboot = true; } else r.err("Could not disable " + it.name + ".");
            }
            continue;
        }
        std::string want = it.enabled ? it.path : dis, other = it.enabled ? dis : it.path;
        if (!exists(other)) continue;
        if (move(other, want)) { ++r.applied; if (it.kind == "Plugin") r.smashChanged = true; }
        else r.err("Could not " + std::string(it.enabled ? "enable " : "disable ") + it.name + ".");
    }

    if (!p.cosmetics.empty()) {
        bool preset = choice && choice->hasPreset && !choice->legacy;
        bool skipCosmetics = false;
        std::string rel; std::vector<uint64_t> toks;
        if (preset) {
            rel = choice->dir + "/" + choice->preset;
            if (!safeRel(rel)) preset = false;
            else {
                if (!isFile(rel)) rel = choice->dir + "/presets";
                std::string body;
                if (readText(rel, body, 128 * 1024)) toks = arc::tokens(body);
                else { r.err("Could not read the ARCropolis preset; cosmetic mods were left alone."); skipCosmetics = true; }
            }
        }
        if (!skipCosmetics) {
            int changes = 0;
            for (const auto& m : p.cosmetics) {
                if (!validPath("Cosmetic", m.path)) continue;
                std::string folder = nameOf(m.path), on = m.path, off = disabledPath(m), dot = "ultimate/mods/." + folder;
                bool hasOn = isDir(on), hasDot = !hasOn && isDir(dot), hasOff = !hasOn && !hasDot && isDir(off);
                if (!hasOn && !hasDot && !hasOff) continue;
                std::string actual = hasOn ? on : hasDot ? dot : off;
                if (m.enabled && !hasOn) {
                    if (move(actual, on)) { ++r.applied; r.smashChanged = true; }
                    else { r.err("Could not enable " + m.name + "."); continue; }
                }
                if (preset) {
                    bool in = arc::listed(toks, folder);
                    if (m.enabled && !in) { toks.push_back(arc::hash40("sd:/ultimate/mods/" + folder)); ++changes; }
                    else if (!m.enabled && in) {
                        uint64_t a = arc::hash40("sd:/ultimate/mods/" + folder), b = arc::hash40("sd:/ultimate/mods/" + folder + "/"), c = arc::hash40("ultimate/mods/" + folder);
                        toks.erase(std::remove_if(toks.begin(), toks.end(), [&](uint64_t v) { v &= 0xFFFFFFFFFFull; return v == a || v == b || v == c; }), toks.end());
                        ++changes;
                    }
                } else if (!m.enabled && hasOn) {
                    if (move(on, off)) { ++r.applied; r.smashChanged = true; } else r.err("Could not disable " + m.name + ".");
                }
            }
            if (changes) {
                if (writeText(rel, arc::formatPreset(toks))) { r.applied += changes; r.smashChanged = true; }
                else r.err("Could not update cosmetic mod toggles.");
            }
        }
    }
    if (!p.preludeMode.empty()) {
        prelude::State ps = prelude::detect(boot);
        prelude::Mode want = p.preludeMode == "nextendo" ? prelude::Mode::Nextendo : prelude::Mode::Nintendo;
        if (!ps.installed) r.note("Prelude is not installed; network mode unchanged.");
        else if (ps.mode != want) {
            prelude::Result pr = prelude::setMode(boot, want);
            if (pr.changed) r.reboot = true;
            if (pr.ok) ++r.applied; else r.err("Prelude: " + pr.message);
        }
    }
    return r;
}

} // namespace profiles

// Switch user nicknames keyed by ARCropolis's per-user folder: decimal uid[0] "/" decimal uid[1].
namespace users {
using namespace sdio;
static const char* const kPath = "ultimate/autoupdater/user_names.json";
static constexpr size_t kMaxJson = 8 * 1024;
using Map = std::vector<std::pair<std::string, std::string>>;

inline std::string key(uint64_t uid0, uint64_t uid1) {
    return std::to_string(static_cast<unsigned long long>(uid0)) + "/" + std::to_string(static_cast<unsigned long long>(uid1));
}
// Key for an ARCropolis config dir "ultimate/arcropolis/config/<uid0>/<uid1>".
inline std::string keyForDir(const std::string& dir) {
    std::string pre = std::string(arc::kRoot) + "/";
    return starts(dir, pre) ? dir.substr(pre.size()) : std::string();
}
// AccountProfileBase.nickname is a 0x20-byte UTF-8 field that may fill the whole array.
inline std::string nickname(const char* buf, size_t cap) {
    size_t n = 0;
    while (n < cap && buf[n]) ++n;
    std::string s(buf, n);
    for (auto& c : s) if (static_cast<unsigned char>(c) < 0x20) c = ' ';
    return trim(s);
}
inline void put(Map& m, const std::string& k, const std::string& v) {
    if (k.empty() || v.empty()) return;
    for (auto& p : m) if (p.first == k) { p.second = v; return; }
    if (m.size() < 32) m.push_back({k, v});
}
inline std::string serialize(Map m) {
    std::sort(m.begin(), m.end());
    std::string o = "{";
    for (size_t i = 0; i < m.size(); ++i) {
        if (i) o += ',';
        profiles::esc(o, m[i].first); o += ':'; profiles::esc(o, m[i].second);
    }
    return o + "}";
}
inline bool parse(const std::string& body, Map& out) {
    out.clear();
    profiles::Jr j(body);
    j.obj([&](const std::string& k) {
        std::string v = j.strOrSkip();
        if (v.size() <= 128) put(out, k, nickname(v.data(), v.size()));
    });
    if (!j.ok || j.peek() != '\0') { out.clear(); return false; }
    return true;
}
inline Map load() {
    Map m; std::string body;
    if (readText(kPath, body, kMaxJson)) parse(body, m);
    return m;
}
// Writes only when the content differs. Returns true if the file was rewritten.
inline bool sync(const Map& m) {
    if (m.empty()) return false;
    std::string body = serialize(m), cur;
    if (readText(kPath, cur, kMaxJson) && cur == body) return false;
    return writeText(kPath, body);
}
inline std::string display(const Map& m, const arc::Choice& c) {
    std::string k = keyForDir(c.dir);
    for (const auto& p : m) if (ieq(p.first, k) && !p.second.empty()) return p.second;
    int n = c.userNo > 0 ? c.userNo : (c.rank > 0 ? c.rank : 1);
    return "User " + std::to_string(n);
}
} // namespace users
