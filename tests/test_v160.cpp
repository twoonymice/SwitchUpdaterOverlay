#include "kits.hpp"
#include "usb_bridge.hpp"
#include "net.hpp"
#include <cassert>
using namespace sdio;
static int fails = 0, passes = 0;
#define CHECK(x) do { if (x) ++passes; else { ++fails; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)
static std::string T(const std::string& p) { std::string s; readText(p, s, 1 << 20); return s; }

int main(int argc, char** argv) {
    root() = "/tmp/su160/";
    std::system("rm -rf /tmp/su160 && mkdir -p /tmp/su160/switch");

    // ---- Prelude
    auto st = prelude::detect(prelude::Boot::Sysmmc);
    CHECK(!st.installed);
    mkdirs("switch/tools");
    std::system("cp /tmp/dkp/nextendo.nro /tmp/su160/switch/tools/renamed.nro");
    st = prelude::detect(prelude::Boot::Sysmmc);
    CHECK(st.installed && st.nro == "switch/tools/renamed.nro");
    CHECK(!st.canToggle && st.mode == prelude::Mode::Nintendo);
    auto id = nroinfo::identity(st.nro);
    std::vector<nroinfo::RomFile> res;
    CHECK(nroinfo::listRomfs(st.nro, id, "sd", res));
    std::printf("prelude %s resources %zu\n", id.version.c_str(), res.size());
    bool ca = false, rootca = false, nrop = false;
    for (auto& r : res) {
        CHECK(prelude::allowedResource(r.path));
        if (starts(r.path, "atmosphere/exefs_patches/disable_ca_verification/")) ca = true;
        if (r.path == "rootCA.pem") rootca = true;
        if (starts(r.path, "atmosphere/nro_patches/")) nrop = true;
        nroinfo::extractRomFile(st.nro, r, r.path);
    }
    CHECK(ca && rootca && nrop);
    std::string nx = "# NEXTENDO NETWORK - Atmosphere DNS-MITM\n1.2.3.4 *.nintendo.*\n";
    writeText(prelude::kSysmmc, nx);
    writeText(prelude::kEmummc, "other nand\n");
    writeText(prelude::kDefault, "shared\n");
    writeText(prelude::kSettings, "[eupld]\nupload_enabled = u8!0x0\n[atmosphere]\n;enable_dns_mitm = u8!0x1\nenable_dns_mitm = u8!0x1\nadd_defaults_to_dns_hosts = u8!0x0\nfoo = u8!0x1\n[lm]\nx=1\n");
    writeText("switch/prelude_backup.cfg", "prompt_build=90\nuse_for_nintendo=1\n");
    writeText("switch/prelude_hosts_backup/sysmmc.txt", "9.9.9.9 example.com\n");
    writeText("atmosphere/exefs_patches/userpatch/a.ips", "x");
    st = prelude::detect(prelude::Boot::Sysmmc);
    CHECK(st.mode == prelude::Mode::Nextendo && st.canToggle);
    CHECK(!prelude::detect(prelude::Boot::Emummc).canToggle);
    auto r = prelude::setMode(prelude::Boot::Sysmmc, prelude::Mode::Nintendo);
    CHECK(r.ok && r.changed);
    std::string h = T(prelude::kSysmmc);
    CHECK(starts(h, "9.9.9.9 example.com") && h.find(prelude::kBlockMark) != std::string::npos);
    CHECK(T(prelude::kEmummc) == "other nand\n" && T(prelude::kDefault) == "shared\n");
    CHECK(!exists("rootCA.pem") && !isDir("atmosphere/exefs_patches/disable_ca_verification"));
    CHECK(exists("atmosphere/exefs_patches/userpatch/a.ips"));
    std::string ini = T(prelude::kSettings);
    CHECK(ini.find("add_defaults_to_dns_hosts = u8!0x1") != std::string::npos && ini.find("foo = u8!0x1") != std::string::npos && ini.find("[lm]") != std::string::npos);
    r = prelude::setMode(prelude::Boot::Sysmmc, prelude::Mode::Nextendo);
    CHECK(r.ok && T(prelude::kSysmmc) == nx);
    for (auto& f : res) CHECK(size(f.path) == (long long)f.size);
    CHECK(T(prelude::kSettings).find("add_defaults_to_dns_hosts = u8!0x0") != std::string::npos);
    // Prelude itself switched to Nintendo: only .prelude-backup remains.
    writeText(std::string(prelude::kSysmmc) + ".prelude-backup", nx);
    writeText(prelude::kSysmmc, prelude::kBlockRules);
    for (auto& f : res) removeFile(f.path);
    removeTree(prelude::kStash);
    r = prelude::setMode(prelude::Boot::Sysmmc, prelude::Mode::Nextendo);
    CHECK(r.ok && T(prelude::kSysmmc) == nx && exists("rootCA.pem"));
    CHECK(prelude::editDnsSettings("", true, false) == "[atmosphere]\nenable_dns_mitm = u8!0x1\nadd_defaults_to_dns_hosts = u8!0x0\n");

    // ---- ARCropolis
    std::string d = "ultimate/arcropolis/config/1111/abcdef12";
    writeText(d + "/workspace", "\"Default\"");
    writeText(d + "/workspace_list", "{\"Default\":\"presets\",\"Tournament\":\"presets_t\"}");
    uint64_t h1 = arc::hash40("sd:/ultimate/mods/ModA");
    writeText(d + "/presets", "[" + std::to_string(h1) + "]");
    writeText(d + "/presets_t", "[]");
    mkdirs("ultimate/mods/ModA"); mkdirs("ultimate/mods/ModB");
    auto cs = arc::listChoices();
    CHECK(cs.size() == 2 && cs[0].workspace == "Default" && cs[0].active);
    CHECK(arc::activate(cs[1]) && T(d + "/workspace") == "\"Tournament\"");
    cs = arc::listChoices();
    CHECK(arc::pick(cs)->workspace == "Tournament");
    arc::activate(cs[1]);
    std::printf("hash40 %llu\n", (unsigned long long)arc::hash40("fighter/mario"));

    // ---- Profiles
    std::string P = profiles::kPluginDir;
    writeText(P + "/libfoo.nro", "x"); writeText(P + "/temporarily disabled/libbar.nro", "y");
    writeText("atmosphere/contents/420000000000011B/exefs.nsp", "z");
    writeText("atmosphere/contents/420000000000011B/flags/boot2.flag", "");
    writeText("atmosphere/contents/4200000000001234/exefs.nsp", "z");
    writeText("atmosphere/contents/4200000000001234/flags/boot2.flag", "");
    writeText("atmosphere/contents/420000000007E51A/exefs.nsp", "z");
    writeText("atmosphere/contents/420000000007E51A/flags/boot2.flag", "");
    auto store = profiles::load();
    CHECK(store.list.size() == 1 && store.active == "Main");
    store.list[0] = profiles::snapshot("Main", prelude::Boot::Sysmmc);
    profiles::Profile b = store.list[0]; b.name = "Tourney";
    for (auto& i : b.plugins) if (i.kind == "Plugin") i.enabled = !i.enabled;
    b.arcWorkspace = d + "|Tournament";
    for (auto& i : b.cosmetics) i.enabled = i.path == "ultimate/mods/ModB";
    store.list.push_back(b);
    CHECK(profiles::save(store));
    auto s2 = profiles::load();
    CHECK(s2.fromDisk && s2.list.size() == 2 && s2.list[1].preludeMode == "nextendo");
    CHECK(s2.list[1].plugins.size() == b.plugins.size());
    auto ar = profiles::apply(s2.list[1], prelude::Boot::Sysmmc);
    CHECK(ar.errors == 0 && !ar.reboot && ar.smashChanged);
    CHECK(exists(P + "/libbar.nro") && exists(P + "/temporarily disabled/libfoo.nro"));
    CHECK(T(d + "/workspace") == "\"Tournament\"");
    CHECK(arc::listed(arc::tokens(T(d + "/presets_t")), "ModB"));
    profiles::Profile c = s2.list[0];
    for (auto& i : c.plugins) if (i.kind == "Sysmodule") i.enabled = false;
    c.plugins.push_back({"atmosphere/contents/420000000007E51A", "nx-ovlloader", "Sysmodule", false});
    c.plugins.push_back({"atmosphere/contents/420000000000011B", "ftpsrv", "Sysmodule", false});
    ar = profiles::apply(c, prelude::Boot::Sysmmc);
    CHECK(ar.reboot && exists("atmosphere/contents/4200000000001234/flags/boot2.flag.disabled"));
    CHECK(exists("atmosphere/contents/420000000000011B/flags/boot2.flag"));
    CHECK(exists("atmosphere/contents/420000000007E51A/flags/boot2.flag"));
    profiles::Profile e = s2.list[0]; e.preludeMode = "nintendo";
    ar = profiles::apply(e, prelude::Boot::Sysmmc);
    CHECK(ar.reboot && prelude::detect(prelude::Boot::Sysmmc).mode == prelude::Mode::Nintendo);
    CHECK(!profiles::validPath("Homebrew", "switch/../emuMMC"));
    CHECK(!profiles::validPath("Sysmodule", "atmosphere/contents/emuMMC"));
    writeText(profiles::kPath, "{\"format\":\"SwitchModsAutoUpdater-profiles\",\"version\":1,\"active\":\"Caf\\u00e9\",\"profiles\":[{\"name\":\"Caf\\u00e9\",\"arc_workspace\":\"\",\"enabled_plugins\":[\"x\"],\"plugins\":[{\"path\":\"switch/a.nro\",\"name\":\"A \\\"q\\\"\",\"kind\":\"Homebrew\",\"enabled\":false}],\"cosmetic_mods\":[]}]}");
    auto u = profiles::load();
    CHECK(u.error.empty() && u.active == "Caf\xC3\xA9" && u.list.size() == 2 && u.list[1].plugins.size() == 1 && !u.list[1].plugins[0].enabled && u.list[1].plugins[0].name == "A \"q\"");
    writeText(profiles::kPath, "{broken");
    auto bad = profiles::load();
    CHECK(!bad.error.empty() && !profiles::save(bad) && T(profiles::kPath) == "{broken");

    // ---- User names
    CHECK(users::key(1234567890123456789ULL, 42) == "1234567890123456789/42");
    CHECK(users::key(0xFFFFFFFFFFFFFFFFULL, 0x10) == "18446744073709551615/16");
    CHECK(users::keyForDir("ultimate/arcropolis/config/111/222") == "111/222");
    CHECK(users::keyForDir("elsewhere/1/2").empty());
    char nb[0x20] = {}; std::memcpy(nb, "MoonySB", 7);
    CHECK(users::nickname(nb, sizeof nb) == "MoonySB");
    char full[0x20]; std::memset(full, 'a', sizeof full);
    CHECK(users::nickname(full, sizeof full).size() == 0x20);
    users::Map um;
    users::put(um, "9/8", "Zo\xC3\xAB \"Q\"");
    users::put(um, "1/2", "MoonySB");
    users::put(um, "5/6", "");
    CHECK(um.size() == 2);
    std::string uj = users::serialize(um);
    CHECK(uj == "{\"1/2\":\"MoonySB\",\"9/8\":\"Zo\xC3\xAB \\\"Q\\\"\"}");
    users::Map back;
    CHECK(users::parse(uj, back) && back.size() == 2 && users::serialize(back) == uj);
    CHECK(users::parse("{ \"1/2\" : \"Caf\\u00e9\", \"3/4\": 7 }", back) && back.size() == 1 && back[0].second == "Caf\xC3\xA9");
    CHECK(!users::parse("{oops", back) && back.empty());
    removeFile(users::kPath);
    CHECK(users::load().empty());
    CHECK(!users::sync(users::Map{}) && !exists(users::kPath));
    CHECK(users::sync(um) && T(users::kPath) == uj);
    CHECK(!users::sync(um));
    users::put(um, "1/2", "Eric");
    CHECK(users::sync(um) && users::load()[0].second == "Eric");
    arc::Choice u1; u1.dir = "ultimate/arcropolis/config/1/2"; u1.rank = 1;
    arc::Choice u2; u2.dir = "ultimate/arcropolis/config/3/4"; u2.rank = 2;
    CHECK(users::display(um, u1) == "Eric");
    CHECK(users::display(um, u2) == "User 2");
    CHECK(users::display(users::Map{}, u1) == "User 1");
    CHECK(users::display(users::Map{}, u2) == "User 2");

    {
        writeText("ultimate/arcropolis/config/0001/1/workspace", "Default");
        auto all = arc::listChoices();
        for (auto& c : all) if (c.dir == "ultimate/arcropolis/config/0001/1") CHECK(users::display(users::Map{}, c) == "User 1");
        for (auto& c : all) if (c.dir == d) CHECK(users::display(users::Map{}, c) == "User 2");
        removeTree("ultimate/arcropolis/config/0001");
    }

    // ---- Kits
    CHECK(kits::compatGate(true, "23.6.0", "13.0.5").empty());
    CHECK(!kits::compatGate(true, "23.6.0", "13.0.6").empty());
    CHECK(!kits::compatGate(false, "24.0.0", "").empty());
    std::system("rm -rf /tmp/su160/atmosphere /tmp/su160/ultimate");
    auto find = [](const char* i) { for (auto& k : kits::kSmasher) if (!strcmp(k.id, i)) return &k; for (auto& k : kits::kStarter) if (!strcmp(k.id, i)) return &k; return (const kits::Def*)nullptr; };
    kits::Net n;
    n.latestTag = [](const std::string& repo) { return repo.find("params") != std::string::npos ? std::string("v13.0.5") : std::string("v1.0.0"); };
    n.download = [](const std::string& url, const std::string& dst) {
        std::string a = nameOf(url);
        std::string src = "/tmp/dkp/kits/" + a;
        if (a == "release.zip") src = "/tmp/dkp/kits/arc.zip";
        if (a == "libnro_hook.nro") src = "/workspace/switch_updater_research/nrohook.nro";
        if (a == "libparam_hook.nro") src = "/workspace/switch_updater_research/param1305.nro";
        if (a == "geoip.bin") src = "/tmp/dkp/kits/ozone.zip";
        if (a == "libssbu_pia_manager.nro" && getenv("OLDPIA")) src = "/workspace/switch_updater_research/pia130.nro";
        return std::system(("cp '" + src + "' '" + abs(dst) + "'").c_str()) == 0;
    };
    auto o = kits::install({find("online-deluxe")}, "23.6.0", "13.0.5", n);
    CHECK(o.failed == 1 && o.installed == 0);
    std::printf("%s\n", o.lines[0].c_str());
    setenv("OLDPIA", "1", 1);
    o = kits::install({find("online-deluxe"), find("pia-manager"), find("imgui-smash")}, "23.6.0", "13.0.5", n);
    CHECK(o.installed == 2 && o.failed == 1);
    for (auto& l : o.lines) std::printf("%s\n", l.c_str());
    unsetenv("OLDPIA");
    removeFile(P + "/libssbu_pia_manager.nro");
    std::vector<const kits::Def*> allk;
    for (auto& k : kits::kSmasher) if (k.kind != kits::Kind::Hud) allk.push_back(&k);
    allk.push_back(find("ftpsrv")); allk.push_back(find("atmosphere"));
    o = kits::install(allk, "23.6.0", "13.0.5", n);
    for (auto& l : o.lines) std::printf("%s\n", l.c_str());
    CHECK(o.failed == 0 && o.reboot && o.smash);
    CHECK(exists("atmosphere/contents/01006A800016E000/exefs/main.npdm"));
    CHECK(exists("ultimate/arcropolis/resources/config.json"));
    CHECK(exists("ultimate/moonydetect/geoip.bin"));
    CHECK(!exists(kits::kWork));
    for (auto& k : kits::kSmasher) if (kits::installable(k) && k.kind != kits::Kind::Hud) CHECK(kits::installed(k));

    if (argc > 1) {
        curl_global_init(CURL_GLOBAL_DEFAULT);
        net::Ctx ctx;
        std::string tag = net::latestTag(ctx, "ultimate-research/nro-hook-plugin");
        std::printf("live tag %s %s\n", tag.c_str(), ctx.lastError.c_str());
        CHECK(!tag.empty());
        CHECK(net::download(ctx, kits::assetUrl("ultimate-research/nro-hook-plugin", tag, "libnro_hook.nro"), "live.nro"));
        CHECK(kits::isNro("live.nro"));
        CHECK(net::download(ctx, "https://raw.githubusercontent.com/twoonymice/SwitchUpdaterOverlay/main/hud/libswitch_updater_hud.nro", "hud.nro"));
        CHECK(kits::isNro("hud.nro"));
        curl_global_cleanup();
    }

    // ---- USB Bridge collision alert (overlay banner visibility)
    {
        mkdirs("config/switch_updater");
        writeText(usbb::kStatus, "standby\nconflict=1\nconflict_reason=usb_ds_register_failed_0x00000000\nsys_dvr=0\n");
        usbb::StatusInfo si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Standby && si.conflict && si.reason == "usb_ds_register_failed_0x00000000");
        CHECK(usbb::bannerVisible(true, true, false, si, false));
        writeText(usbb::kPause, "1\n");
        CHECK(usbb::paused() && !usbb::bannerVisible(true, true, usbb::paused(), si, false));
        removeFile(usbb::kPause);
        writeText(usbb::kStatus, "connected\nconflict=0\nconflict_reason=\nsys_dvr=1\n");
        si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Connected && !si.conflict && si.sysDvr);
        CHECK(!usbb::bannerVisible(true, true, false, si, true));   // sys-dvr present, bridge fine: no warning
        writeText(usbb::kStatus, "standby\n");                     // legacy status file
        si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Standby && !usbb::bannerVisible(true, true, false, si, false));
        removeFile(usbb::kStatus);
    }


    std::printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
