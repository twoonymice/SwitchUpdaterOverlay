#include "swbu.hpp"
#include <cstdlib>
using namespace swbu;

static int pass = 0, fail = 0;
#define CHECK(x) do { if (x) ++pass; else { ++fail; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); } } while (0)

static std::vector<uint8_t> buf(kBufSize);
static Handler H;
struct R { uint16_t st; uint32_t seq; std::string body; };
static R call(uint16_t cmd, const std::string& payload = "", uint16_t ver = 1) {
    static uint32_t seq = 100;
    putHeader(buf.data(), {kReqMagic, ver, cmd, ++seq, uint32_t(payload.size())});
    std::memcpy(buf.data() + kHdr, payload.data(), payload.size());
    size_t n = H.handle(buf.data(), buf.size());
    Header h = parseHeader(buf.data());
    CHECK(n == kHdr + h.len && h.magic == kRespMagic && h.version == 1 && h.seq == seq);
    return {h.code, h.seq, std::string(reinterpret_cast<char*>(buf.data() + kHdr), h.len)};
}
static std::string rd(uint64_t off, uint32_t max, const std::string& p) {
    uint8_t b[14]; w64(b, off); w32(b + 8, max); w16(b + 12, uint16_t(p.size()));
    return std::string((char*)b, 14) + p;
}
static std::string wr(uint64_t off, uint8_t fl, const std::string& p, const std::string& d) {
    uint8_t b[12]; w64(b, off); b[8] = fl; b[9] = 0; w16(b + 10, uint16_t(p.size()));
    return std::string((char*)b, 12) + p + d;
}
static bool ST(const char* st) { return usbb::readStatus() == usbb::parseState(st) && !usbb::readStatusInfo().conflict; }
static std::string T(const std::string& p) { std::string s; readText(p, s, 1 << 20); return s; }

int main() {
    char tmpl[] = "/tmp/swbuXXXXXX";
    std::string root = std::string(mkdtemp(tmpl)) + "/";
    sdio::root() = root;
    bool smash = false; int64_t now = 1000000; int commits = 0; bool usersOk = true;
    H.pf.fw = "23.6.0"; H.pf.ams = "1.12.3";
    H.pf.smashProcess = [&]() { return smash; };
    H.pf.now = [&]() { return now; };
    H.pf.commit = [&]() { ++commits; };
    H.pf.users = [&](Users& u) { u.push_back({uidKey(9, 8), "B\"q"}); u.push_back({uidKey(1, 2), "MoonySB"}); return usersOk; };

    // header layout
    uint8_t hb[16]; putHeader(hb, {kReqMagic, 1, READ_FILE, 0x04030201, 0x10});
    CHECK(std::memcmp(hb, "SWBU", 4) == 0 && hb[4] == 1 && hb[6] == 0x12 && hb[8] == 1 && hb[12] == 0x10);
    putHeader(hb, {kRespMagic, 1, 0, 0, 0});
    CHECK(std::memcmp(hb, "SWBR", 4) == 0);
    CHECK(H.handle((std::memset(buf.data(), 0, 16), buf.data()), buf.size()) == 0);
    putHeader(buf.data(), {kReqMagic, 1, PING, 1, kMaxPayload + 1});
    CHECK(H.handle(buf.data(), buf.size()) == 0);
    CHECK(call(PING, "", 2).st == ERR_UNSUPPORTED);
    CHECK(call(0x7777).st == ERR_UNSUPPORTED);

    // PING
    R r = call(PING);
    CHECK(r.st == OK && r.body == "{\"proto\":1,\"ovl\":\"1.6.0\",\"sysmod\":\"1.0.0\",\"fw\":\"23.6.0\",\"ams\":\"1.12.3\",\"smash_running\":false,\"paused\":false}");
    CHECK(call(PING, "x").st == ERR_BAD_ARG);
    smash = true; CHECK(call(PING).body.find("\"smash_running\":true") != std::string::npos); smash = false;

    // GET_USERS
    r = call(GET_USERS);
    CHECK(r.st == OK && r.body == "{\"1/2\":\"MoonySB\",\"9/8\":\"B\\\"q\"}");
    CHECK(T(kUsers) == r.body && commits == 1);
    call(GET_USERS); CHECK(commits == 1);
    usersOk = false; CHECK(call(GET_USERS).st == ERR_IO); usersOk = true;
    CHECK(nickname("abc\0zz", 6) == "abc");

    // WRITE / READ
    std::string f = "ultimate/mods/Test/a.bin";
    CHECK(call(WRITE_FILE, wr(0, kTrunc, f, "hello")).st == OK);
    CHECK(!exists(f) && exists(f + kPart));
    CHECK(call(WRITE_FILE, wr(5, kFinal, f, " world")).st == OK);
    CHECK(T(f) == "hello world" && !exists(f + kPart));
    CHECK(call(WRITE_FILE, wr(0, kTrunc | kFinal, f, "new")).st == OK && T(f) == "new");
    CHECK(call(WRITE_FILE, wr(0, kFinal, f, "x")).st == ERR_NOT_FOUND);
    CHECK(call(WRITE_FILE, wr(4, kTrunc, f, "x")).st == ERR_BAD_ARG);
    CHECK(call(WRITE_FILE, wr(0, 0x80, f, "x")).st == ERR_BAD_ARG);
    CHECK(call(WRITE_FILE, "short").st == ERR_BAD_ARG);
    CHECK(call(WRITE_FILE, wr(0, kTrunc, "ultimate/mods/Test", "x")).st == ERR_BAD_ARG);
    CHECK(call(WRITE_FILE, wr(0, kTrunc, f, "")).st == OK);
    CHECK(call(WRITE_FILE, wr(10, 0, f, "x")).st == ERR_BAD_ARG);
    CHECK(call(WRITE_FILE, wr(0, kFinal, f, "new")).st == OK);

    r = call(READ_FILE, rd(1, 100, f));
    CHECK(r.st == OK && r64((const uint8_t*)r.body.data()) == 3 && r.body.substr(8) == "ew");
    r = call(READ_FILE, rd(3, 100, f));
    CHECK(r.st == OK && r.body.size() == 8);
    CHECK(call(READ_FILE, rd(4, 1, f)).st == ERR_BAD_ARG);
    CHECK(call(READ_FILE, rd(0, 1, "nope")).st == ERR_NOT_FOUND);
    CHECK(call(READ_FILE, rd(0, 1, "ultimate")).st == ERR_BAD_ARG);
    CHECK(call(READ_FILE, rd(0, 1, f) + "z").st == ERR_BAD_ARG);
    std::string big(kMaxChunk, 'q');
    CHECK(call(WRITE_FILE, wr(0, kTrunc, "big.bin", big)).st == OK);
    CHECK(call(WRITE_FILE, wr(kMaxChunk, kFinal, "big.bin", "tail")).st == OK);
    r = call(READ_FILE, rd(0, 0xFFFFFFFF, "big.bin"));
    CHECK(r.st == OK && r.body.size() == 8 + kMaxChunk && r64((const uint8_t*)r.body.data()) == kMaxChunk + 4);
    CHECK(call(WRITE_FILE, wr(0, kTrunc, "big2.bin", big + "x")).st == ERR_BAD_ARG);

    // STAT / LIST_DIR / MKDIR
    r = call(STAT, f); CHECK(r.st == OK && starts(r.body, "F|3|"));
    r = call(STAT, "ultimate"); CHECK(r.st == OK && starts(r.body, "D|0|"));
    CHECK(call(STAT, "").st == OK);
    CHECK(call(STAT, "missing").st == ERR_NOT_FOUND);
    r = call(LIST_DIR, "ultimate/mods/Test");
    CHECK(r.st == OK && starts(r.body, "F|3|") && ends(r.body, "|a.bin\n"));
    r = call(LIST_DIR, "");
    CHECK(r.st == OK && r.body.find("|ultimate\n") != std::string::npos && r.body.find("|big.bin\n") != std::string::npos);
    CHECK(call(LIST_DIR, "missing").st == ERR_NOT_FOUND);
    CHECK(call(LIST_DIR, f).st == ERR_BAD_ARG);
    CHECK(call(MKDIR, "x/y/z").st == OK && isDir("x/y/z"));
    CHECK(call(MKDIR, f).st == ERR_BAD_ARG);

    // traversal
    for (std::string p : {"../x", "a/../b", "/abs", "a//b", "a/", "./a", "a\\b", "sdmc:/a", "emuMMC/x", "a/EMUMMC/b", "a/b.", "a/b ", "a|b"}) {
        CHECK(call(STAT, p).st == ERR_BAD_ARG);
        CHECK(call(LIST_DIR, p).st == ERR_BAD_ARG);
        CHECK(call(READ_FILE, rd(0, 1, p)).st == ERR_BAD_ARG);
        CHECK(call(WRITE_FILE, wr(0, kTrunc | kFinal, p, "x")).st == ERR_BAD_ARG);
        CHECK(call(MKDIR, p).st == ERR_BAD_ARG);
        CHECK(call(DELETE_, p).st == ERR_BAD_ARG);
    }
    CHECK(call(STAT, std::string("a\0b", 3)).st == ERR_BAD_ARG);
    CHECK(call(STAT, std::string(600, 'a')).st == ERR_BAD_ARG);

    // protected
    for (std::string p : {"ftpsrv_config.ini", "config/ftpsrv/config.ini", "bootloader/hekate_ipl.ini", "exosphere.ini",
                          "atmosphere/hosts/sysmmc.txt", "Atmosphere/Hosts/x", "atmosphere/config/system_settings.ini",
                          "bootloader/ini/a.ini", "switch/prod.keys", "Nintendo/x", "config/foo/config.ini",
                          "config/switch_updater/usb_bridge_status.txt", "a.swbu-part"}) {
        CHECK(call(WRITE_FILE, wr(0, kTrunc | kFinal, p, "x")).st == ERR_BAD_ARG);
        CHECK(call(DELETE_, p).st == ERR_BAD_ARG);
    }
    CHECK(call(MKDIR, "atmosphere/hosts").st == ERR_BAD_ARG);
    writeText("config/ftpsrv/config.ini", "secret");
    CHECK(call(READ_FILE, rd(0, 10, "config/ftpsrv/config.ini")).st == ERR_BAD_ARG);
    writeText("exosphere.ini", "e");
    CHECK(call(READ_FILE, rd(0, 10, "exosphere.ini")).st == OK);
    writeText("atmosphere/config_templates/x.ini", "t");
    CHECK(call(WRITE_FILE, wr(0, kTrunc | kFinal, "atmosphere/config_templates/x.ini", "u")).st == OK);

    // DELETE
    CHECK(call(DELETE_, "").st == ERR_BAD_ARG);
    CHECK(call(DELETE_, "ultimate").st == ERR_BAD_ARG);
    CHECK(call(DELETE_, "ultimate/mods").st == ERR_BAD_ARG);
    CHECK(call(DELETE_, "atmosphere/contents/0100000000005755/exefs.nsp").st == ERR_BAD_ARG);
    CHECK(call(DELETE_, "x/none").st == ERR_NOT_FOUND);
    writeText("x/y/z/exosphere.ini", "e");
    CHECK(call(DELETE_, "x/y").st == ERR_BAD_ARG && exists("x/y/z/exosphere.ini"));
    removeFile("x/y/z/exosphere.ini");
    writeText("x/y/z/f", "1");
    CHECK(call(DELETE_, "x/y").st == OK && !exists("x/y"));
    CHECK(call(DELETE_, f).st == OK && !exists(f));

    // Smash guards
    smash = true;
    CHECK(call(WRITE_FILE, wr(0, kTrunc | kFinal, "s/a", "x")).st == ERR_SMASH_RUNNING && !exists("s/a"));
    CHECK(call(MKDIR, "s/b").st == ERR_SMASH_RUNNING && !exists("s/b"));
    CHECK(call(DELETE_, "ultimate/mods/Test").st == ERR_SMASH_RUNNING && exists("ultimate/mods/Test"));
    CHECK(call(STAT, "ultimate").st == OK);
    smash = false;
    writeText(kHeartbeat, "5 " + std::to_string(now - 3));
    CHECK(call(MKDIR, "s/c").st == ERR_SMASH_RUNNING);
    now += 100;
    CHECK(call(MKDIR, "s/c").st == OK);
    writeText(kHeartbeat, "6 " + std::to_string(now - 500));
    CHECK(call(MKDIR, "s/d").st == ERR_SMASH_RUNNING); // counter advanced
    CHECK(call(MKDIR, "s/d").st == OK);

    // pause
    CHECK(usbb::label(true) == "Not installed");
    writeText(usbb::kNsp, "nsp");
    CHECK(usbb::label(false) == "Off");
    CHECK(!usbb::bootEnabled() && usbb::setBootEnabled(true) && usbb::bootEnabled());
    CHECK(usbb::setBootEnabled(false) && !usbb::bootEnabled() && exists(usbb::kBootOff));
    CHECK(usbb::setBootEnabled(true) && usbb::bootEnabled() && !exists(usbb::kBootOff));

    int opens = 0, closes = 0; bool cfg = false, canOpen = true;
    Bridge b;
    b.open = [&]() { ++opens; return canOpen; };
    b.close = [&]() { ++closes; };
    b.configured = [&]() { return cfg; };
    CHECK(b.tick() && opens == 1 && ST("standby") && usbb::label(true) == "Standby");
    writeText(usbb::kStatus, "sentinel");
    b.tick(); CHECK(T(usbb::kStatus) == "sentinel"); // no rewrite without a transition
    cfg = true; b.tick(); CHECK(ST("connected") && usbb::label(true) == "Connected");
    CHECK(usbb::setPaused(true) && usbb::label(true) == "Paused");
    CHECK(call(PING).st == ERR_PAUSED);
    CHECK(!b.tick() && closes == 1 && ST("paused"));
    CHECK(!b.tick() && closes == 1 && opens == 1);
    CHECK(usbb::setPaused(false) && !exists(usbb::kPause));
    CHECK(b.tick() && opens == 2 && ST("connected"));
    CHECK(call(PING).st == OK);
    b.drop(); CHECK(closes == 2);
    canOpen = false;
    for (int i = 0; i < 5; ++i) CHECK(!b.tick());
    CHECK(opens == 3 && ST("standby"));

    // ---- USB collision alert (1.0.0)
    {
        usbb::StatusInfo si = usbb::parseStatus("standby\nconflict=1\nconflict_reason=usb_ds_init_failed_0x00000000\nsys_dvr=1\n");
        CHECK(si.state == usbb::State::Standby && si.conflict && si.reason == "usb_ds_init_failed_0x00000000" && si.sysDvr);
        si = usbb::parseStatus("standby\n");  // legacy 1.0.0 file
        CHECK(si.state == usbb::State::Standby && !si.conflict && si.reason.empty() && !si.sysDvr);
        si = usbb::parseStatus("connected\r\nconflict=0\r\nconflict_reason=stale\r\n");
        CHECK(si.state == usbb::State::Connected && !si.conflict && si.reason.empty());
        si = usbb::parseStatus("paused\nconflict=1\nconflict_reason=x\n");
        CHECK(si.state == usbb::State::Paused && si.conflict);
        si = usbb::parseStatus("garbage\nconflict=yes\n");
        CHECK(si.state == usbb::State::None && !si.conflict);
        CHECK(usbb::parseStatus("").state == usbb::State::None);

        // banner visibility
        usbb::StatusInfo c; c.state = usbb::State::Standby; c.conflict = true; c.reason = "usb_ds_busy";
        usbb::StatusInfo ok; ok.state = usbb::State::Connected;
        usbb::StatusInfo pz; pz.state = usbb::State::Paused;
        CHECK(usbb::bannerVisible(true, true, false, c, false));
        CHECK(!usbb::bannerVisible(true, true, true, c, false));    // paused: hidden
        CHECK(!usbb::bannerVisible(true, false, false, c, false));   // bridge not running
        CHECK(!usbb::bannerVisible(false, true, false, c, false));   // not installed
        CHECK(!usbb::bannerVisible(true, true, false, ok, false));   // no conflict
        CHECK(!usbb::bannerVisible(true, true, false, ok, true));    // sys-dvr running alone: no false positive
        CHECK(!usbb::bannerVisible(true, true, false, pz, false));
        CHECK(usbb::bannerText(c, false).find("Pause USB Bridge") != std::string::npos);
        CHECK(usbb::bannerText(c, false).find("Sphaira / DBI / Tinfoil / sys-dvr") != std::string::npos);
        CHECK(usbb::bannerText(c, true).find("sys-dvr is running") != std::string::npos);

        // state machine: conflict flag set / cleared
        removeFile(usbb::kPause);
        bool canOpen2 = true, lostNow = false, dvrNow = false; int opens2 = 0;
        std::string why = "usb_ds_init_failed_0x00001234";
        Bridge c2;
        c2.open = [&]() { ++opens2; return canOpen2; };
        c2.close = [&]() {};
        c2.configured = [&]() { return false; };
        c2.lost = [&]() { return lostNow; };
        c2.failReason = [&]() { return why; };
        c2.sysDvr = [&]() { return dvrNow; };
        canOpen2 = false;
        CHECK(!c2.tick() && !usbb::readStatusInfo().conflict);          // first failure: not yet a conflict
        for (int i = 0; i < 10; ++i) c2.tick();
        CHECK(!c2.tick() && opens2 == 2);
        si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Standby && si.conflict && si.reason == why && !si.sysDvr);
        CHECK(usbb::bannerVisible(true, true, false, si, false));
        std::string snap = T(usbb::kStatus);
        c2.tick(); CHECK(T(usbb::kStatus) == snap);                     // no rewrite without change
        dvrNow = true;
        for (int i = 0; i < 11; ++i) c2.tick();
        si = usbb::readStatusInfo();
        CHECK(si.conflict && si.reason == "sys_dvr" && si.sysDvr);
        dvrNow = false;
        CHECK(usbb::setPaused(true));
        CHECK(!c2.tick());
        si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Paused && !si.conflict && si.reason.empty());
        CHECK(!usbb::bannerVisible(true, true, usbb::paused(), si, false));
        CHECK(usbb::setPaused(false));
        canOpen2 = true;
        CHECK(c2.tick());
        si = usbb::readStatusInfo();
        CHECK(si.state == usbb::State::Standby && !si.conflict && si.reason.empty());

        // preemption while holding usb:ds
        lostNow = true;
        CHECK(!c2.tick());
        si = usbb::readStatusInfo();
        CHECK(si.conflict && si.reason == "usb_ds_preempted");
        lostNow = false;
        c2.tick(); c2.tick();
        CHECK(c2.tick() && c2.up && !usbb::readStatusInfo().conflict);

        // host configured clears a conflict
        c2.drop();
        canOpen2 = false;
        for (int i = 0; i < 30; ++i) c2.tick();
        CHECK(usbb::readStatusInfo().conflict);
        canOpen2 = true;
        c2.configured = [&]() { return true; };
        for (int i = 0; i < 12; ++i) c2.tick();
        si = usbb::readStatusInfo();
        CHECK(c2.up && si.state == usbb::State::Connected && !si.conflict);

        // unsupported firmware is not reported as a USB conflict
        why = "unsupported_hos";
        canOpen2 = false;
        Bridge c3;
        c3.open = [&]() { return canOpen2; }; c3.close = [&]() {}; c3.configured = [&]() { return false; };
        c3.failReason = [&]() { return why; };
        for (int i = 0; i < 40; ++i) c3.tick();
        CHECK(!usbb::readStatusInfo().conflict);
    }

    std::system(("rm -rf " + root).c_str());
    std::printf("%d passed, %d failed\n", pass, fail);
    return fail ? 1 : 0;
}
