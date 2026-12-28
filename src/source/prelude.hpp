#pragma once
// SwitchUpdater.ovl 1.6.0: Prelude / Nextendo Network mode toggle.
// Follows Prelude 4.0.13+ layout. No certificates, patches or server addresses are embedded here:
// resources come from the installed Prelude .nro's own RomFS (sd/) and hosts come from files
// Prelude already wrote on the SD card.
#include "nroinfo.hpp"

namespace prelude {
using namespace sdio;

static const char* const kHostsDir = "atmosphere/hosts";
static const char* const kSysmmc = "atmosphere/hosts/sysmmc.txt";
static const char* const kEmummc = "atmosphere/hosts/emummc.txt";
static const char* const kDefault = "atmosphere/hosts/default.txt";
static const char* const kSettings = "atmosphere/config/system_settings.ini";
static const char* const kBackupDir = "switch/prelude_hosts_backup";
static const char* const kBackupCfg = "switch/prelude_backup.cfg";
static const char* const kCapture = "switch/prelude_capture_mode.flag";
static const char* const kAccountLink = "atmosphere/contents/4200000000000666";
static const char* const kStash = "config/switch_updater/prelude";
static const char* const kMark = "NEXTENDO NETWORK";
static const char* const kBlockMark = "PRELUDE NINTENDO DNS BLOCK";
static const char* const kBlockRules =
    "\n# PRELUDE NINTENDO DNS BLOCK - official Nintendo network disabled\n"
    "127.0.0.1 nintendo.*\n127.0.0.1 *.nintendo.*\n"
    "127.0.0.1 nintendo-europe.com\n127.0.0.1 *.nintendo-europe.com\n"
    "127.0.0.1 nintendowifi.net\n127.0.0.1 *.nintendowifi.net\n"
    "127.0.0.1 nintendoswitch.*\n127.0.0.1 *.nintendoswitch.*\n"
    "127.0.0.1 nintendods.cz\n127.0.0.1 *.nintendods.cz\n";

enum class Mode { Nextendo, Nintendo, Capture };
enum class Boot { Unknown, Sysmmc, Emummc };

struct State {
    bool installed = false;
    std::string nro;
    std::string version;
    Mode mode = Mode::Nintendo;
    std::string activeHosts;
    bool canToggle = false;
    std::string reason;
};

inline bool isPreludeNro(const std::string& rel, nroinfo::Identity* out = nullptr) {
    if (!isFile(rel)) return false;
    nroinfo::Identity id = nroinfo::identity(rel);
    if (!id.valid) return false;
    std::string t = lower(id.title), a = lower(id.author);
    bool hit = (t.find("prelude") != std::string::npos || t.find("nextendo") != std::string::npos) &&
               a.find("nextendo") != std::string::npos;
    if (hit && out) *out = id;
    return hit;
}

inline std::string findNro(nroinfo::Identity* out = nullptr) {
    static const char* const known[] = {
        "switch/nextendo.nro", "switch/prelude.nro", "switch/Prelude.nro", "switch/prelude/prelude.nro",
        "switch/Prelude-Nextendo.nro", "switch/nextendo/nextendo.nro", "switch/prelude/nextendo.nro",
        "switch/Prelude/Prelude.nro"};
    for (const char* k : known) if (isPreludeNro(k, out)) return k;
    int scanned = 0;
    for (const auto& e : list("switch", 512)) {
        std::string p = "switch/" + e.name;
        if (!e.dir) {
            if (ends(lower(e.name), ".nro") && scanned++ < 200 && isPreludeNro(p, out)) return p;
        } else if (e.name[0] != '.' && !ieq(e.name, "disabled") && !ieq(e.name, "prelude_hosts_backup")) {
            for (const auto& c : list(p, 128)) {
                if (c.dir || !ends(lower(c.name), ".nro")) continue;
                std::string q = p + "/" + c.name;
                if (scanned++ < 200 && isPreludeNro(q, out)) return q;
            }
        }
    }
    return "";
}

inline bool isNextendoHosts(const std::string& rel) { return fileContains(rel, kMark); }

inline std::string activeHostsFor(Boot b) {
    if (b == Boot::Sysmmc) return kSysmmc;
    if (b != Boot::Emummc) return "";
    // Read-only lookup of the emuMMC id so the status matches the hosts file Atmosphere uses.
    std::string ini;
    if (readText("emuMMC/emummc.ini", ini, 16 * 1024)) {
        bool sec = false;
        for (auto line : split(ini, '\n')) {
            line = trim(line);
            if (line.empty()) continue;
            if (line[0] == '[') { sec = starts(line, "[emummc]"); continue; }
            if (sec && starts(line, "id")) {
                size_t eq = line.find('=');
                if (eq == std::string::npos) continue;
                unsigned long idv = std::strtoul(line.c_str() + eq + 1, nullptr, 16);
                char buf[64];
                std::snprintf(buf, sizeof buf, "atmosphere/hosts/emummc_%04lx.txt", idv);
                if (isFile(buf)) return buf;
                break;
            }
        }
    }
    return kEmummc;
}

inline std::string stashHosts(const char* which) { return std::string(kStash) + "/" + which; }

inline std::string savedNextendoHosts(const std::string& active) {
    std::string a = stashHosts("nextendo_hosts.txt");
    if (isNextendoHosts(a)) return a;
    std::string b = active + ".prelude-backup";
    if (isNextendoHosts(b)) return b;
    return "";
}

inline State detect(Boot boot) {
    State s;
    nroinfo::Identity id;
    s.nro = findNro(&id);
    s.installed = !s.nro.empty();
    s.version = id.version;
    s.activeHosts = activeHostsFor(boot);
    std::string probe = s.activeHosts.empty() ? std::string(kSysmmc) : s.activeHosts;
    std::string sel = isFile(probe) ? probe : std::string(kDefault);
    if (isNextendoHosts(sel)) s.mode = Mode::Nextendo;
    else if (exists(kCapture) && isDir("atmosphere/exefs_patches/disable_ca_verification")) s.mode = Mode::Capture;
    else s.mode = Mode::Nintendo;
    if (!s.installed) {
        bool leftover = exists(kBackupCfg) || isDir(kBackupDir) || s.mode == Mode::Nextendo;
        s.reason = leftover ? "Prelude .nro not found in /switch/. Put nextendo.nro back in /switch/ to toggle here."
                            : "Install Prelude from Smasher's Kit > Optional, then run it once from the Homebrew Menu.";
        return s;
    }
    if (boot == Boot::Unknown) { s.reason = "Could not tell which NAND is running. Use the Prelude app."; return s; }
    if (boot == Boot::Emummc) { s.reason = "On emuMMC, switch modes in the Prelude app so its emuMMC settings are applied together."; return s; }
    if (s.mode == Mode::Capture) { s.reason = "Prelude is in a special mode. Change it in the Prelude app."; return s; }
    if (exists(std::string(kAccountLink) + "/exefs.nsp") || exists(std::string(kAccountLink) + "/flags/boot2.flag")) {
        s.reason = "Prelude's account-link module is installed. Switch modes in the Prelude app."; return s;
    }
    if (s.mode == Mode::Nintendo && savedNextendoHosts(s.activeHosts).empty()) {
        s.reason = "Run Prelude once from the Homebrew Menu and choose Nextendo. After that this toggle can switch modes.";
        return s;
    }
    if (!id.romfsSize) { s.reason = "This Prelude .nro has no embedded resources. Use the Prelude app."; return s; }
    s.canToggle = true;
    return s;
}

inline const char* modeName(Mode m) { return m == Mode::Nextendo ? "Nextendo" : m == Mode::Capture ? "Special" : "Nintendo"; }

// Same edit Prelude makes: [atmosphere] enable_dns_mitm / add_defaults_to_dns_hosts.
inline std::string editDnsSettings(const std::string& in, bool enable, bool defaults) {
    std::string v1 = std::string("enable_dns_mitm = u8!0x") + (enable ? "1" : "0") + "\n";
    std::string v2 = std::string("add_defaults_to_dns_hosts = u8!0x") + (defaults ? "1" : "0") + "\n";
    std::string out; out.reserve(in.size() + 128);
    bool inA = false, sawA = false, k1 = false, k2 = false;
    auto flush = [&]() {
        if (!out.empty() && out.back() != '\n') out += '\n';
        if (!k1) { out += v1; k1 = true; }
        if (!k2) { out += v2; k2 = true; }
    };
    size_t pos = 0;
    while (pos < in.size()) {
        size_t nl = in.find('\n', pos);
        size_t end = nl == std::string::npos ? in.size() : nl + 1;
        std::string line = in.substr(pos, end - pos);
        pos = end;
        std::string t = trim(line);
        if (!t.empty() && t[0] == '[') {
            if (inA) flush();
            inA = starts(t, "[atmosphere]");
            if (inA) sawA = true;
            out += line;
        } else if (inA) {
            std::string k = t;
            if (!k.empty() && (k[0] == ';' || k[0] == '#')) k = trim(k.substr(1));
            if (starts(k, "enable_dns_mitm")) { if (!k1) out += v1; k1 = true; }
            else if (starts(k, "add_defaults_to_dns_hosts")) { if (!k2) out += v2; k2 = true; }
            else out += line;
        } else out += line;
    }
    if (inA) flush();
    if (!sawA) {
        if (!out.empty() && out.back() != '\n') out += '\n';
        out += "[atmosphere]\n" + v1 + v2;
    }
    return out;
}

inline bool setDns(bool enable, bool defaults) {
    std::string cur;
    if (exists(kSettings) && !readText(kSettings, cur, 128 * 1024)) return false;
    return writeText(kSettings, editDnsSettings(cur, enable, defaults));
}

inline bool allowedResource(const std::string& p) {
    std::string l = lower(p);
    return starts(l, "atmosphere/exefs_patches/") || starts(l, "atmosphere/nro_patches/") ||
           starts(l, "atmosphere/contents/0100000000000803/") || l == "rootca.pem";
}

inline std::string nintendoHosts(const std::string& active) {
    std::string body;
    std::string prev = active + ".prelude-backup";
    if (isFile(prev) && readText(prev, body) && body.find(kMark) == std::string::npos && body.find(kBlockMark) != std::string::npos) return body;
    body.clear();
    std::string cfg;
    if (readText(kBackupCfg, cfg, 1024)) {
        size_t i = cfg.find("use_for_nintendo=");
        if (i != std::string::npos && std::atoi(cfg.c_str() + i + 17) != 0) {
            std::string b = std::string(kBackupDir) + "/" + nameOf(active);
            if (readText(b, body) && body.find(kMark) != std::string::npos) body.clear();
        }
    }
    if (body.find(kBlockMark) == std::string::npos) body += kBlockRules;
    return body;
}

struct Result { bool ok = false; bool changed = false; std::string message; };

inline Result setMode(Boot boot, Mode target) {
    Result r;
    State s = detect(boot);
    if (!s.installed) { r.message = "Prelude is not installed."; return r; }
    if (s.mode == target) { r.ok = true; r.message = std::string("Already on ") + modeName(target) + "."; return r; }
    if (!s.canToggle) { r.message = s.reason; return r; }

    nroinfo::Identity id = nroinfo::identity(s.nro);
    std::vector<nroinfo::RomFile> res;
    if (!nroinfo::listRomfs(s.nro, id, "sd", res)) { r.message = "Could not read Prelude's resource list. Use the Prelude app."; return r; }
    for (const auto& f : res) if (!allowedResource(f.path)) { r.message = "Prelude has a resource this overlay does not manage (" + f.path + "). Use the Prelude app."; return r; }
    if (exists(kSettings)) { std::string t; if (!readText(kSettings, t, 128 * 1024)) { r.message = "Could not read system_settings.ini. Nothing was changed."; return r; } }

    std::string resStash = std::string(kStash) + "/sd/";
    if (!mkdirs(kStash) || !mkdirs(kHostsDir)) { r.message = "Could not create folders on the SD card."; return r; }

    if (target == Mode::Nintendo) {
        std::string src = isFile(s.activeHosts) ? s.activeHosts : std::string(kDefault);
        std::string cur;
        if (!readText(src, cur)) { r.message = "Could not read the Nextendo hosts file. Nothing was changed."; return r; }
        std::string next = nintendoHosts(s.activeHosts);
        if (!writeText(stashHosts("nextendo_hosts.txt"), cur)) { r.message = "Could not save the Nextendo hosts. Nothing was changed."; return r; }
        r.changed = true;
        removeTree(std::string(kStash) + "/sd");
        for (const auto& f : res) {
            if (isFile(f.path) && !move(f.path, resStash + f.path)) { r.message = "Could not move " + f.path + ". Open Prelude to finish the switch."; return r; }
            removeFile(f.path + ".prelude-new");
            removeFile(f.path + ".prelude-backup");
        }
        for (const auto& f : res) {
            std::string d = dirOf(f.path);
            while (d.find('/') != std::string::npos && d != "atmosphere/exefs_patches" && d != "atmosphere/nro_patches" && d != "atmosphere/contents") {
                removeEmptyDir(d); d = dirOf(d);
            }
        }
        if (!setDns(true, true)) { r.message = "Could not update system_settings.ini. Open Prelude to finish the switch."; return r; }
        if (!writeText(s.activeHosts, next)) { r.message = "Could not write the hosts file. Open Prelude to finish the switch."; return r; }
        r.ok = true;
        r.message = "Switched to Nintendo mode. Prelude keeps official Nintendo DNS blocked in this mode.";
        return r;
    }

    std::string saved = savedNextendoHosts(s.activeHosts);
    std::string next;
    if (saved.empty() || !readText(saved, next)) { r.message = "No saved Nextendo hosts. Run Prelude once first."; return r; }
    // Keep the user's own hosts the way Prelude does, before replacing them.
    std::string backup = std::string(kBackupDir) + "/" + nameOf(s.activeHosts);
    if (isFile(s.activeHosts) && !isFile(backup) && !isNextendoHosts(s.activeHosts)) {
        if (!copyFile(s.activeHosts, backup)) { r.message = "Could not back up the current hosts. Nothing was changed."; return r; }
    }
    r.changed = true;
    for (const auto& f : res) {
        std::string st = resStash + f.path;
        bool ok;
        if (isFile(st)) ok = replaceFile(st, f.path);
        else ok = nroinfo::extractRomFile(s.nro, f, f.path);
        if (!ok) { r.message = "Could not restore " + f.path + ". Open Prelude to finish the switch."; return r; }
    }
    removeTree(std::string(kStash) + "/sd");
    if (!writeText(s.activeHosts, next)) { r.message = "Could not write the hosts file. Open Prelude to finish the switch."; return r; }
    if (!setDns(true, false)) { r.message = "Could not update system_settings.ini. Open Prelude to finish the switch."; return r; }
    r.ok = true;
    r.message = "Switched to Nextendo mode.";
    return r;
}

} // namespace prelude
