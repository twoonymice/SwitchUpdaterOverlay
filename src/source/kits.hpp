#pragma once
// SwitchUpdater.ovl 1.6.0: Starter Kit and Smasher's Kit installer.
// Item lists mirror SwitchModsAutoUpdater 2.0.0 (StarterEssentials.cs, SmashStarterKit.cs).
// Downloads stream to the SD card and archives are unpacked with fixed 16 KB buffers.
#include "profiles.hpp"
#include <functional>
#include <zlib.h>

namespace kits {
using namespace sdio;

static const char* const kWork = "ultimate/autoupdater/kit_tmp";
static const char* const kPlugins = "atmosphere/contents/01006A800016E000/romfs/skyline/plugins";
static const char* const kExefs = "atmosphere/contents/01006A800016E000/exefs";
static const char* const kKnownHos = "23.6.0";
static const char* const kKnownSsbu = "13.0.5";

enum class Kind { Defer, File, Zip, Ozone, Moony, Hud, Prelude };
struct Def {
    const char* id; const char* name; bool core; bool smash; bool reboot;
    Kind kind; const char* repo; const char* asset; const char* target;
    const char* detect; const char* detect2; const char* note;
};

static const char* const kDesktop = "Install or update this from Switch Mods Auto-Updater on your PC.";

static const Def kStarter[] = {
    {"atmosphere", "Atmosph\xC3\xA8re", true, false, true, Kind::Defer, "Atmosphere-NX/Atmosphere", "", "", "atmosphere/package3", "atmosphere/fusee-secondary.bin", kDesktop},
    {"hekate", "Hekate", true, false, true, Kind::Defer, "CTCaer/hekate", "", "", "bootloader/update.bin", "bootloader/sys/nyx.bin", kDesktop},
    {"sys-patch", "sys-patch", true, false, true, Kind::Defer, "", "", "", "atmosphere/contents/420000000000000B/exefs.nsp", "switch/.overlays/sys-patch-overlay.ovl", kDesktop},
    {"ftpsrv", "ftpsrv", true, false, true, Kind::Zip, "ITotalJustice/ftpsrv", "switch_sysmod.zip", "", "atmosphere/contents/420000000000011B/exefs.nsp", "switch/ftpsrv/ftpsrv.nro", ""},
    {"nx-ovlloader", "nx-ovlloader", true, false, true, Kind::Defer, "ppkantorski/nx-ovlloader", "", "", "atmosphere/contents/420000000007E51A/exefs.nsp", "", "nx-ovlloader runs this overlay. Update it from the PC app."},
    {"ultrahand", "Ultrahand Overlay", true, false, true, Kind::File, "ppkantorski/Ultrahand-Overlay", "ovlmenu.ovl", "switch/.overlays/ovlmenu.ovl", "switch/.overlays/ovlmenu.ovl", "", ""},
    {"switchupdater-ovl", "SwitchUpdater.ovl", true, false, true, Kind::Defer, "twoonymice/SwitchUpdaterOverlay", "", "", "switch/.overlays/SwitchUpdater.ovl", "", "This overlay is running now. Update it from the PC app."},
    {"nx-shell", "NX-Shell", false, false, false, Kind::File, "joel16/NX-Shell", "NX-Shell.nro", "switch/NX-Shell.nro", "switch/NX-Shell.nro", "switch/NX-Shell/NX-Shell.nro", ""},
    {"checkpoint", "Checkpoint", false, false, false, Kind::File, "FlagBrew/Checkpoint", "Checkpoint.nro", "switch/Checkpoint.nro", "switch/Checkpoint.nro", "switch/Checkpoint/Checkpoint.nro", ""},
};

#define PD "atmosphere/contents/01006A800016E000/romfs/skyline/plugins/"
static const Def kSmasher[] = {
    {"ozone", "Ozone / Skyline", true, true, false, Kind::Ozone, "WuBoytH/ozone", "ozone.zip", "", "atmosphere/contents/01006A800016E000/exefs/subsdk9", "", ""},
    {"arcropolis", "ARCropolis", true, true, false, Kind::Zip, "Raytwo/ARCropolis", "release.zip", "", PD "libarcropolis.nro", "", ""},
    {"nro-hook", "NRO Hook", true, true, false, Kind::File, "ultimate-research/nro-hook-plugin", "libnro_hook.nro", PD "libnro_hook.nro", PD "libnro_hook.nro", "", ""},
    {"param-hook", "Param Hook", true, true, false, Kind::File, "ultimate-research/params-hook-plugin", "libparam_hook.nro", PD "libparam_hook.nro", PD "libparam_hook.nro", "", ""},
    {"smashline", "Smashline", true, true, false, Kind::File, "HDR-Development/smashline", "libsmashline_plugin.nro", PD "libsmashline_plugin.nro", PD "libsmashline_plugin.nro", "", ""},
    {"online-deluxe", "SSBU Online Deluxe", false, true, false, Kind::File, "saad-script/ssbu-online-deluxe", "libssbu_online_deluxe.nro", PD "libssbu_online_deluxe.nro", PD "libssbu_online_deluxe.nro", "", ""},
    {"pia-manager", "SSBU PIA Manager", false, true, false, Kind::File, "project-ultelier/ssbu-pia-interface", "libssbu_pia_manager.nro", PD "libssbu_pia_manager.nro", PD "libssbu_pia_manager.nro", "", ""},
    {"imgui-smash", "imgui-smash", false, true, false, Kind::File, "Coolsonickirby/imgui-smash", "libimgui_smash.nro", PD "libimgui_smash.nro", PD "libimgui_smash.nro", "", ""},
    {"training-modpack", "Training Modpack", false, true, false, Kind::Zip, "jugeeya/UltimateTrainingModpack", "TrainingModpack.zip", "", PD "libtraining_modpack.nro", "", ""},
    {"moonydetect", "MoonyDetect (+ GeoIP DB)", false, true, false, Kind::Moony, "twoonymice/MoonyDetect", "libmoonydetect.nro", PD "libmoonydetect.nro", PD "libmoonydetect.nro", "", ""},
    {"switchupdater-hud", "Switch Updater HUD", false, true, false, Kind::Hud, "twoonymice/SwitchUpdaterOverlay", "libswitch_updater_hud.nro", PD "libswitch_updater_hud.nro", PD "libswitch_updater_hud.nro", "", ""},
    {"prelude-nextendo", "Prelude for Nextendo Network", false, true, true, Kind::Prelude, "", "", "", "switch/nextendo.nro", "switch/prelude.nro",
     "Download nextendo.nro from the official Nextendo releases (git.nextendo.network/NextendoNetwork/Prelude-Nextendo/releases), copy it to /switch/ and run it once from the Homebrew Menu."},
};
#undef PD

inline bool installable(const Def& d) { return d.kind != Kind::Defer && d.kind != Kind::Prelude; }

inline bool present(const std::string& p) {
    if (p.empty()) return false;
    if (exists(p)) return true;
    std::string dir = dirOf(p);
    if (dir == kPlugins) return exists(dir + "/" + profiles::kDisabledPlugins + "/" + nameOf(p));
    return false;
}

inline bool installed(const Def& d) {
    std::string id = d.id;
    if (d.kind == Kind::Prelude) return !prelude::findNro().empty();
    if (id == "online-deluxe" || id == "moonydetect") {
        bool hit = false;
        for (int pass = 0; pass < 2 && !hit; ++pass) {
            std::string dir = pass ? std::string(kPlugins) + "/" + profiles::kDisabledPlugins : std::string(kPlugins);
            for (const auto& e : list(dir, 512)) {
                if (e.dir) continue;
                std::string n = lower(e.name);
                if (id == "online-deluxe" ? (n.find("online_deluxe") != std::string::npos || n.find("onlinedeluxe") != std::string::npos)
                                          : (n.find("moony") != std::string::npos && ends(n, ".nro"))) { hit = true; break; }
            }
        }
        if (hit && id == "moonydetect") return isFile("ultimate/moonydetect/geoip.bin");
        return hit;
    }
    if (id == "hekate" && exists("bootloader/hekate_ipl.ini")) return true;
    return present(d.detect) || present(d.detect2);
}

inline int cmpVer(const std::string& a, const std::string& b) {
    auto pa = split(a, '.'), pb = split(b, '.');
    for (size_t i = 0; i < std::max(pa.size(), pb.size()); ++i) {
        int x = i < pa.size() ? std::atoi(pa[i].c_str()) : 0, y = i < pb.size() ? std::atoi(pb[i].c_str()) : 0;
        if (x != y) return x < y ? -1 : 1;
    }
    return 0;
}
inline std::string verOf(const std::string& tag) {
    size_t i = 0;
    while (i < tag.size() && !std::isdigit(static_cast<unsigned char>(tag[i]))) ++i;
    size_t j = i;
    while (j < tag.size() && (std::isdigit(static_cast<unsigned char>(tag[j])) || tag[j] == '.')) ++j;
    return tag.substr(i, j - i);
}

// Returns a blocking reason, or "" when the kit may install.
inline std::string compatGate(bool smash, const std::string& hos, const std::string& ssbu) {
    if (hos.empty() || hos == "unknown") return "Could not read the Switch firmware version. Use the PC app.";
    if (cmpVer(hos, kKnownHos) > 0) return "Firmware " + hos + " is newer than the " + kKnownHos + " this overlay was checked against. Use the PC app to confirm support.";
    if (smash) {
        if (ssbu.empty()) return "Could not read the installed Smash Ultimate version. Use the PC app.";
        if (cmpVer(ssbu, kKnownSsbu) > 0) return "Smash Ultimate " + ssbu + " is newer than " + kKnownSsbu + ". Wait until Ozone, ARCropolis and Smashline support it, then use the PC app.";
    }
    return "";
}

inline bool protectedPath(const std::string& rel) {
    std::string p = lower(rel), f = nameOf(p);
    if (f == "config.ini" || f == "hekate_ipl.ini" || f == "override_config.ini" || f == "settings.ini" || f == "exosphere.ini" ||
        f == "emummc.txt" || f == "ftpsrv_config.ini" || ends(f, ".keys")) return true;
    if (starts(p, "config/ftpsrv/") && f != "config.ini.template") return true;
    if (starts(p, "atmosphere/config/") || starts(p, "atmosphere/hosts/") || starts(p, "bootloader/")) return true;
    if (starts(p, "ultimate/mods/") || starts(p, "ultimate/autoupdater/") || starts(p, "ultimate/arcropolis/config/")) return true;
    return false;
}

// ---------------- streaming zip reader ----------------
struct ZipEntry { std::string name; uint32_t crc, csize, usize, local; uint16_t method, flags; };
inline uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t le32(const uint8_t* p) { return nroinfo::u32at(p); }

inline bool zipList(FILE* f, std::vector<ZipEntry>& out) {
    out.clear();
    std::fseek(f, 0, SEEK_END);
    long len = std::ftell(f);
    if (len < 22) return false;
    long tail = std::min<long>(len, 65557);
    std::vector<uint8_t> buf(tail);
    if (!nroinfo::rd(f, len - tail, buf.data(), tail)) return false;
    long eocd = -1;
    for (long i = tail - 22; i >= 0; --i) if (le32(&buf[i]) == 0x06054b50) { eocd = i; break; }
    if (eocd < 0) return false;
    uint16_t count = le16(&buf[eocd + 10]);
    uint32_t cdOff = le32(&buf[eocd + 16]);
    buf.clear(); buf.shrink_to_fit();
    if (count > 2000) return false;
    uint64_t pos = cdOff;
    for (uint16_t i = 0; i < count; ++i) {
        uint8_t h[46];
        if (!nroinfo::rd(f, pos, h, 46) || le32(h) != 0x02014b50) return false;
        uint16_t nl = le16(h + 28), xl = le16(h + 30), cl = le16(h + 32);
        if (nl == 0 || nl > 512) return false;
        ZipEntry e;
        e.name.resize(nl);
        if (std::fread(&e.name[0], 1, nl, f) != nl) return false;
        std::replace(e.name.begin(), e.name.end(), '\\', '/');
        e.flags = le16(h + 8); e.method = le16(h + 10); e.crc = le32(h + 16);
        e.csize = le32(h + 20); e.usize = le32(h + 24); e.local = le32(h + 42);
        pos += 46 + nl + xl + cl;
        if (e.name.back() == '/') continue;
        out.push_back(std::move(e));
    }
    return true;
}

inline bool zipExtract(FILE* f, const ZipEntry& e, const std::string& dst) {
    if (e.flags & 1) return false;
    if (e.method != 0 && e.method != 8) return false;
    if (e.usize > 64u * 1024 * 1024) return false;
    uint8_t h[30];
    if (!nroinfo::rd(f, e.local, h, 30) || le32(h) != 0x04034b50) return false;
    uint64_t data = static_cast<uint64_t>(e.local) + 30 + le16(h + 26) + le16(h + 28);
    if (std::fseek(f, static_cast<long>(data), SEEK_SET) != 0 || !mkdirs(dirOf(dst))) return false;
    FILE* o = std::fopen(abs(dst).c_str(), "wb");
    if (!o) return false;
    const size_t B = 16 * 1024;
    std::vector<uint8_t> in(B), out(B);
    uLong crc = crc32(0L, Z_NULL, 0);
    uint32_t left = e.csize; uint64_t total = 0; bool ok = true;
    auto emit = [&](const uint8_t* p, size_t n) {
        total += n;
        if (total > e.usize) return false;
        crc = crc32(crc, p, static_cast<uInt>(n));
        return std::fwrite(p, 1, n, o) == n;
    };
    if (e.method == 0) {
        while (left && ok) {
            size_t n = std::min<size_t>(left, B);
            ok = std::fread(in.data(), 1, n, f) == n && emit(in.data(), n);
            left -= static_cast<uint32_t>(n);
        }
    } else {
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) ok = false;
        else {
            int rc = Z_OK;
            while (ok && rc != Z_STREAM_END) {
                if (z.avail_in == 0) {
                    if (!left) { ok = false; break; }
                    size_t n = std::min<size_t>(left, B);
                    if (std::fread(in.data(), 1, n, f) != n) { ok = false; break; }
                    left -= static_cast<uint32_t>(n);
                    z.next_in = in.data(); z.avail_in = static_cast<uInt>(n);
                }
                do {
                    z.next_out = out.data(); z.avail_out = static_cast<uInt>(B);
                    rc = inflate(&z, Z_NO_FLUSH);
                    if (rc == Z_BUF_ERROR && z.avail_in == 0) break;
                    if (rc != Z_OK && rc != Z_STREAM_END) { ok = false; break; }
                    size_t got = B - z.avail_out;
                    if (got && !emit(out.data(), got)) { ok = false; break; }
                } while (z.avail_out == 0 && rc != Z_STREAM_END);
            }
            inflateEnd(&z);
        }
    }
    if (std::fclose(o) != 0) ok = false;
    if (!ok || total != e.usize || static_cast<uint32_t>(crc) != e.crc) { removeFile(dst); return false; }
    return true;
}

// ---------------- network seam ----------------
struct Net {
    // Returns the latest release tag for owner/repo, or "".
    std::function<std::string(const std::string& repo)> latestTag;
    // Streams url into SD-relative dst.
    std::function<bool(const std::string& url, const std::string& dst)> download;
    std::function<void(const std::string& msg)> progress;
    std::function<bool()> cancelled;
};

inline std::string assetUrl(const std::string& repo, const std::string& tag, const std::string& asset) {
    std::string t;
    for (char c : tag) { if (c == '/') t += "%2F"; else if (c == ' ') t += "%20"; else t += c; }
    return "https://github.com/" + repo + "/releases/download/" + t + "/" + asset;
}

struct Staged { std::string tmp, dst; };

inline bool isNro(const std::string& rel) { return nroinfo::identity(rel).valid; }

// Shared-ABI check: every ssbu_pia_manager_* / imgui_* / smashline_* import must be exported by the library.
inline std::string abiCheck(const std::string& plugin, const std::vector<Staged>& staged) {
    struct Lib { const char* prefix; const char* file; const char* label; };
    static const Lib libs[] = {
        {"ssbu_pia_manager_", "libssbu_pia_manager.nro", "SSBU PIA Manager"},
        {"imgui_", "libimgui_smash.nro", "imgui-smash"},
        {"smashline_", "libsmashline_plugin.nro", "Smashline"},
    };
    nroinfo::Symbols mine;
    if (!nroinfo::symbols(plugin, {"ssbu_pia_manager_", "imgui_", "smashline_"}, mine)) return "";
    for (const auto& l : libs) {
        std::vector<std::string> need;
        for (const auto& s : mine.imports) if (starts(s, l.prefix)) need.push_back(s);
        if (need.empty()) continue;
        std::string dst = std::string(kPlugins) + "/" + l.file, src;
        for (const auto& s : staged) if (s.dst == dst) src = s.tmp;
        if (src.empty() && isFile(dst)) src = dst;
        if (src.empty()) return std::string("needs ") + l.label + " installed and enabled";
        nroinfo::Symbols theirs;
        if (!nroinfo::symbols(src, {l.prefix}, theirs)) return std::string("could not check ") + l.label + " compatibility";
        for (const auto& n : need)
            if (std::find(theirs.exports.begin(), theirs.exports.end(), n) == theirs.exports.end())
                return std::string("does not match the installed ") + l.label + " (shared ABI)";
    }
    return "";
}

struct Outcome {
    int installed = 0, failed = 0, files = 0;
    bool reboot = false, smash = false;
    std::vector<std::string> lines;
};

inline Outcome install(std::vector<const Def*> items, const std::string& hos, const std::string& ssbu, Net& net) {
    Outcome out;
    auto fail = [&](const Def* d, const std::string& why) { ++out.failed; out.lines.push_back(std::string(d->name) + ": " + why); };
    auto say = [&](const std::string& m) { if (net.progress) net.progress(m); };
    auto stop = [&]() { return net.cancelled && net.cancelled(); };

    // Libraries first so dependents can be checked against them.
    auto rank = [](const Def* d) { std::string i = d->id; return (i == "pia-manager" || i == "imgui-smash" || i == "smashline" || i == "ozone" || i == "nro-hook" || i == "param-hook") ? 0 : 1; };
    std::stable_sort(items.begin(), items.end(), [&](const Def* a, const Def* b) { return rank(a) < rank(b); });

    removeTree(kWork);
    if (!mkdirs(kWork)) { out.failed = 1; out.lines.push_back("Could not create a work folder on the SD card."); return out; }
    std::vector<Staged> all;
    int seq = 0;
    auto tmpName = [&]() { return std::string(kWork) + "/f" + std::to_string(seq++); };

    for (const Def* d : items) {
        if (stop()) { out.lines.push_back("Cancelled."); break; }
        if (!installable(*d)) { out.lines.push_back(std::string(d->name) + ": " + d->note); continue; }
        if (installed(*d)) { out.lines.push_back(std::string(d->name) + ": already installed, left as is."); continue; }
        std::string gate = compatGate(d->smash, hos, ssbu);
        if (!gate.empty()) { fail(d, gate); continue; }
        say(std::string("Downloading ") + d->name);
        std::vector<Staged> mine;
        std::string tag, err;
        auto fetch = [&](const std::string& url, const std::string& dst, bool nro) -> bool {
            std::string t = tmpName();
            if (!net.download(url, t) || size(t) <= 0) { removeFile(t); err = "download failed"; return false; }
            if (nro && !isNro(t)) { removeFile(t); err = "downloaded file is not a valid .nro"; return false; }
            mine.push_back({t, dst});
            return true;
        };
        if (d->kind == Kind::Hud) {
            fetch("https://raw.githubusercontent.com/twoonymice/SwitchUpdaterOverlay/main/hud/libswitch_updater_hud.nro", d->target, true);
        } else {
            tag = net.latestTag(d->repo);
            if (tag.empty()) err = "could not find the latest release";
            else if (std::string(d->id) == "param-hook" && verOf(tag) != ssbu) err = "latest build is for Smash " + verOf(tag) + ", console has " + ssbu;
            else if (d->kind == Kind::File) fetch(assetUrl(d->repo, tag, d->asset), d->target, true);
            else if (d->kind == Kind::Moony) {
                if (fetch(assetUrl(d->repo, tag, "geoip.bin"), "ultimate/moonydetect/geoip.bin", false))
                    fetch(assetUrl(d->repo, tag, d->asset), d->target, true);
            } else {
                std::string z = tmpName();
                if (!net.download(assetUrl(d->repo, tag, d->asset), z)) err = "download failed";
                else {
                    say(std::string("Unpacking ") + d->name);
                    FILE* f = std::fopen(abs(z).c_str(), "rb");
                    std::vector<ZipEntry> es;
                    if (!f || !zipList(f, es)) err = "could not read the archive";
                    else for (const auto& e : es) {
                        if (stop()) { err = "cancelled"; break; }
                        std::string dst;
                        if (d->kind == Kind::Ozone) {
                            std::string n = nameOf(e.name);
                            if (n != "subsdk9" && n != "main.npdm") continue;
                            dst = std::string(kExefs) + "/" + n;
                        } else {
                            dst = e.name;
                            std::string l = lower(dst);
                            bool allowed = d->smash ? (starts(l, "atmosphere/contents/01006a800016e000/") || starts(l, "ultimate/arcropolis/resources/"))
                                                    : (starts(l, "atmosphere/contents/420000000000011b/") || starts(l, "config/ftpsrv/"));
                            if (!allowed || !safeRel(dst) || protectedPath(dst)) continue;
                            // Companion plugins bundled in an archive (Training Modpack ships its own hooks)
                            // are left to their own kit entries so versions stay matched.
                            if (!ieq(dst, d->detect) && dirOf(dst) == kPlugins) continue;
                        }
                        std::string t = tmpName();
                        if (!zipExtract(f, e, t)) { err = "archive entry failed: " + nameOf(e.name); break; }
                        if (ends(lower(dst), ".nro") && !isNro(t)) { removeFile(t); err = "archive holds an invalid .nro"; break; }
                        mine.push_back({t, dst});
                    }
                    if (f) std::fclose(f);
                    if (err.empty()) {
                        bool main = false;
                        for (const auto& s : mine) if (ieq(s.dst, d->detect)) main = true;
                        if (!main) err = "archive did not contain the expected file";
                        if (d->kind == Kind::Ozone && mine.size() != 2) err = "ozone.zip layout changed";
                    }
                }
                removeFile(z);
            }
        }
        if (err.empty() && std::string(d->id) == "training-modpack" &&
            (!isFile(std::string(kPlugins) + "/libnro_hook.nro") || !isFile(std::string(kPlugins) + "/libparam_hook.nro")))
            err = "needs NRO Hook and Param Hook installed and enabled";
        if (err.empty() && d->smash) {
            std::vector<Staged> pool = all; pool.insert(pool.end(), mine.begin(), mine.end());
            for (const auto& s : mine) if (ends(lower(s.dst), ".nro")) { err = abiCheck(s.tmp, pool); if (!err.empty()) break; }
        }
        if (!err.empty()) { for (const auto& s : mine) removeFile(s.tmp); fail(d, err); continue; }
        all.insert(all.end(), mine.begin(), mine.end());
        // Commit this item now.
        bool ok = true;
        for (auto& s : all) {
            if (s.tmp.empty()) continue;
            if (replaceFile(s.tmp, s.dst)) { ++out.files; s.tmp.clear(); }
            else { ok = false; removeFile(s.tmp); s.tmp.clear(); }
        }
        if (!ok) { fail(d, "could not write to the SD card"); if (d->reboot) out.reboot = true; continue; }
        ++out.installed;
        if (d->reboot) out.reboot = true;
        if (d->smash) out.smash = true;
        out.lines.push_back(std::string(d->name) + ": installed" + (tag.empty() ? "" : " " + verOf(tag)));
    }
    removeTree(kWork);
    return out;
}

} // namespace kits
