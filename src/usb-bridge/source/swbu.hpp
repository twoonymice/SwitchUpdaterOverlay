#pragma once
// switchupdater-usb 1.0.0: SWBU / SWBR v1 protocol handler. Platform independent.
#include "usb_bridge.hpp"
#include <functional>
#include <fcntl.h>

namespace swbu {
using namespace sdio;

static constexpr uint32_t kReqMagic = 0x55425753;  // "SWBU"
static constexpr uint32_t kRespMagic = 0x52425753; // "SWBR"
static constexpr uint16_t kProto = 1;
static constexpr size_t kHdr = 16;
static constexpr uint32_t kMaxChunk = 256 * 1024;
static constexpr size_t kMaxPath = 512;
static constexpr uint32_t kMaxPayload = kMaxChunk + 16 + kMaxPath;
static constexpr size_t kBufSize = 0x42000; // 264 KB, page multiple
static const char* const kPart = ".swbu-part";
static const char* const kUsers = "ultimate/autoupdater/user_names.json";
static const char* const kHeartbeat = "ultimate/autoupdater/smash_heartbeat.txt";

enum Status : uint16_t { OK = 0, ERR_IO = 1, ERR_NOT_FOUND = 2, ERR_SMASH_RUNNING = 3, ERR_PAUSED = 4, ERR_BAD_ARG = 5, ERR_UNSUPPORTED = 6 };
enum Cmd : uint16_t { PING = 0x0001, GET_USERS = 0x0002, LIST_DIR = 0x0010, STAT = 0x0011, READ_FILE = 0x0012, WRITE_FILE = 0x0013, MKDIR = 0x0014, DELETE_ = 0x0015 };
static constexpr uint8_t kTrunc = 1, kFinal = 2;

inline uint16_t r16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t r32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
inline uint64_t r64(const uint8_t* p) { return uint64_t(r32(p)) | (uint64_t(r32(p + 4)) << 32); }
inline void w16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void w32(uint8_t* p, uint32_t v) { for (int i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i)); }
inline void w64(uint8_t* p, uint64_t v) { w32(p, uint32_t(v)); w32(p + 4, uint32_t(v >> 32)); }

struct Header { uint32_t magic = 0; uint16_t version = 0, code = 0; uint32_t seq = 0, len = 0; };
inline Header parseHeader(const uint8_t* b) { return {r32(b), r16(b + 4), r16(b + 6), r32(b + 8), r32(b + 12)}; }
inline void putHeader(uint8_t* b, const Header& h) { w32(b, h.magic); w16(b + 4, h.version); w16(b + 6, h.code); w32(b + 8, h.seq); w32(b + 12, h.len); }

// ---------- paths ----------
inline bool validPath(const std::string& p, bool allowRoot) {
    if (p.empty()) return allowRoot;
    if (p.size() > kMaxPath || !safeRel(p)) return false;
    for (unsigned char c : p) if (c < 0x20 || c == 0x7F || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
    for (const auto& part : split(p, '/')) {
        // FAT ignores trailing dots and spaces, which could alias a protected name.
        if (part.back() == '.' || part.back() == ' ' || part.front() == ' ') return false;
    }
    return true;
}
inline bool under(const std::string& l, const char* dir) {
    std::string d = dir;
    return l == d || starts(l, d + "/");
}
inline bool secretPath(const std::string& p) {
    std::string l = lower(p), f = nameOf(l);
    return ends(f, ".keys") || f == "ftpsrv_config.ini" || under(l, "config/ftpsrv") || under(l, "nintendo") ||
           f == "prodinfo.bin" || starts(l, "backup/");
}
inline bool protectedPath(const std::string& p) {
    std::string l = lower(p), f = nameOf(l);
    if (secretPath(p) || under(l, "backup")) return true;
    if (f == "hekate_ipl.ini" || f == "exosphere.ini" || f == "emummc.txt" || f == "sysmmc.txt") return true;
    if (f == "config.ini" && (starts(l, "config/") || starts(l, "atmosphere/"))) return true;
    if (under(l, "atmosphere/config") || under(l, "atmosphere/hosts") || under(l, "bootloader/ini") || under(l, "switch/prelude_hosts_backup")) return true;
    if (l == usbb::kStatus || l == usbb::kPause) return true;
    if (ends(f, kPart)) return true;
    return false;
}
inline bool undeletable(const std::string& p) {
    if (protectedPath(p)) return true;
    std::string l = lower(p);
    if (l.find('/') == std::string::npos) return true; // never remove a top-level entry
    static const char* const keep[] = {
        "atmosphere/contents", "atmosphere/exefs_patches", "atmosphere/kip_patches", "atmosphere/nro_patches",
        "atmosphere/package3", "atmosphere/stratosphere.romfs", "atmosphere/reboot_payload.bin",
        "atmosphere/contents/01006a800016e000", "atmosphere/contents/01006a800016e000/romfs",
        "atmosphere/contents/01006a800016e000/romfs/skyline", "atmosphere/contents/01006a800016e000/romfs/skyline/plugins",
        "bootloader/sys", "bootloader/update.bin", "bootloader/payloads",
        "switch/.overlays", "ultimate/mods", "ultimate/arcropolis", "ultimate/arcropolis/config", "ultimate/autoupdater",
        "config/switch_updater"};
    for (const char* k : keep) if (l == k) return true;
    static const char* const sys[] = {
        "atmosphere/contents/0100000000005755", "atmosphere/contents/420000000007e51a", "atmosphere/contents/420000000007e51b",
        "atmosphere/contents/420000000000000b", "atmosphere/contents/420000000000011b", "atmosphere/contents/00ff0000a11ce0ff"};
    for (const char* k : sys) if (under(l, k)) return true;
    return false;
}

// ---------- users ----------
using Users = std::vector<std::pair<std::string, std::string>>;
inline std::string uidKey(uint64_t a, uint64_t b) { return std::to_string((unsigned long long)a) + "/" + std::to_string((unsigned long long)b); }
inline std::string nickname(const char* buf, size_t cap) {
    size_t n = 0;
    while (n < cap && buf[n]) ++n;
    std::string s(buf, n);
    for (auto& c : s) if (static_cast<unsigned char>(c) < 0x20) c = ' ';
    return trim(s);
}
inline void jesc(std::string& o, const std::string& s) {
    o += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += char(c); }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += char(c);
    }
    o += '"';
}
inline std::string usersJson(Users u) {
    std::sort(u.begin(), u.end());
    std::string o = "{";
    for (size_t i = 0; i < u.size(); ++i) { if (i) o += ','; jesc(o, u[i].first); o += ':'; jesc(o, u[i].second); }
    return o + "}";
}

// ---------- platform ----------
struct Platform {
    std::string fw = "unknown", ams = "unknown";
    std::function<bool()> smashProcess;      // true when Smash's process is alive
    std::function<int64_t()> now;            // unix seconds
    std::function<bool(Users&)> users;       // true when every account was read
    std::function<void()> commit;
};

struct Handler {
    Platform pf;
    bool hasHb = false;
    unsigned long long lastHb = 0;

    bool smashRunning() {
        if (pf.smashProcess && pf.smashProcess()) return true;
        std::string t;
        if (!readText(kHeartbeat, t, 512)) return false;
        unsigned long long cnt = 0; long long ts = 0;
        int n = std::sscanf(t.c_str(), "%llu %lld", &cnt, &ts);
        if (n < 1) return false;
        bool advanced = hasHb && cnt != lastHb;
        hasHb = true; lastHb = cnt;
        if (advanced) return true;
        int64_t now = pf.now ? pf.now() : 0;
        if (n >= 2 && ts > 0 && now > 0) {
            int64_t d = now - ts; if (d < 0) d = -d;
            return d <= 10;
        }
        return false;
    }

    // buf holds the request frame and is overwritten with the response frame.
    // Returns the response frame length, or 0 when the stream is out of sync.
    size_t handle(uint8_t* buf, size_t cap) {
        Header h = parseHeader(buf);
        if (h.magic != kReqMagic || h.len > kMaxPayload || kHdr + h.len > cap) return 0;
        uint8_t* pl = buf + kHdr;
        uint32_t outLen = 0;
        Status st;
        if (h.version != kProto) st = ERR_UNSUPPORTED;
        else if (usbb::paused()) st = ERR_PAUSED;
        else st = dispatch(h.code, pl, h.len, cap - kHdr, outLen);
        if (st != OK) outLen = 0;
        putHeader(buf, {kRespMagic, kProto, st, h.seq, outLen});
        return kHdr + outLen;
    }

    static Status text(uint8_t* pl, size_t room, uint32_t& outLen, const std::string& s) {
        if (s.size() > room) return ERR_IO;
        std::memcpy(pl, s.data(), s.size());
        outLen = uint32_t(s.size());
        return OK;
    }
    static std::string statLine(const struct stat& st) {
        bool d = S_ISDIR(st.st_mode);
        return std::string(d ? "D|" : "F|") + std::to_string(d ? 0LL : (long long)st.st_size) + "|" + std::to_string((long long)st.st_mtime);
    }
    void commit() { if (pf.commit) pf.commit(); }

    Status writeGuard(const std::string& p) {
        if (!validPath(p, false) || protectedPath(p)) return ERR_BAD_ARG;
        if (smashRunning()) return ERR_SMASH_RUNNING;
        return OK;
    }

    Status dispatch(uint16_t cmd, uint8_t* pl, uint32_t len, size_t room, uint32_t& outLen) {
        auto arg = [&]() { return std::string(reinterpret_cast<const char*>(pl), len); };
        switch (cmd) {
            case PING: {
                if (len) return ERR_BAD_ARG;
                std::string o = "{\"proto\":1,\"ovl\":\"1.6.0\",\"sysmod\":\"1.0.0\",\"fw\":";
                jesc(o, pf.fw); o += ",\"ams\":"; jesc(o, pf.ams);
                o += smashRunning() ? ",\"smash_running\":true" : ",\"smash_running\":false";
                o += usbb::paused() ? ",\"paused\":true}" : ",\"paused\":false}";
                return text(pl, room, outLen, o);
            }
            case GET_USERS: {
                if (len) return ERR_BAD_ARG;
                Users u;
                if (!pf.users || !pf.users(u)) return ERR_IO;
                std::string body = usersJson(u), cur;
                if (!u.empty() && !(readText(kUsers, cur, 8 * 1024) && cur == body) && writeText(kUsers, body)) commit();
                return text(pl, room, outLen, body);
            }
            case STAT: {
                std::string p = arg();
                if (!validPath(p, true)) return ERR_BAD_ARG;
                struct stat st;
                if (stat(abs(p).c_str(), &st) != 0) return ERR_NOT_FOUND;
                return text(pl, room, outLen, statLine(st));
            }
            case LIST_DIR: {
                std::string p = arg();
                if (!validPath(p, true)) return ERR_BAD_ARG;
                if (!p.empty() && under(lower(p), "nintendo")) return ERR_BAD_ARG;
                if (!exists(p)) return ERR_NOT_FOUND;
                if (!isDir(p)) return ERR_BAD_ARG;
                DIR* d = opendir(abs(p).c_str());
                if (!d) return ERR_IO;
                size_t n = 0; Status res = OK;
                while (struct dirent* e = readdir(d)) {
                    std::string name = e->d_name;
                    if (name == "." || name == ".." || ieq(name, "emuMMC")) continue;
                    std::string c = p.empty() ? name : p + "/" + name;
                    struct stat st;
                    if (stat(abs(c).c_str(), &st) != 0) continue;
                    std::string line = statLine(st) + "|" + name + "\n";
                    if (n + line.size() > kMaxChunk) { res = ERR_IO; break; }
                    std::memcpy(pl + n, line.data(), line.size());
                    n += line.size();
                }
                closedir(d);
                outLen = uint32_t(n);
                return res;
            }
            case READ_FILE: {
                if (len < 14) return ERR_BAD_ARG;
                uint64_t off = r64(pl); uint32_t want = r32(pl + 8); uint16_t plen = r16(pl + 12);
                if (len != 14u + plen) return ERR_BAD_ARG;
                std::string p(reinterpret_cast<const char*>(pl + 14), plen);
                if (!validPath(p, false) || secretPath(p)) return ERR_BAD_ARG;
                if (!exists(p)) return ERR_NOT_FOUND;
                if (!isFile(p)) return ERR_BAD_ARG;
                int fd = open(abs(p).c_str(), O_RDONLY);
                if (fd < 0) return ERR_IO;
                struct stat st;
                if (fstat(fd, &st) != 0) { close(fd); return ERR_IO; }
                uint64_t total = uint64_t(st.st_size);
                if (off > total) { close(fd); return ERR_BAD_ARG; }
                uint32_t n = uint32_t(std::min<uint64_t>(std::min(want, kMaxChunk), total - off));
                w64(pl, total);
                bool ok = lseek(fd, off_t(off), SEEK_SET) == off_t(off);
                uint32_t got = 0;
                while (ok && got < n) {
                    ssize_t r = read(fd, pl + 8 + got, n - got);
                    if (r <= 0) ok = false; else got += uint32_t(r);
                }
                close(fd);
                if (!ok) return ERR_IO;
                outLen = 8 + n;
                return OK;
            }
            case WRITE_FILE: {
                if (len < 12) return ERR_BAD_ARG;
                uint64_t off = r64(pl); uint8_t flags = pl[8]; uint16_t plen = r16(pl + 10);
                if ((flags & ~(kTrunc | kFinal)) || len < 12u + plen) return ERR_BAD_ARG;
                std::string p(reinterpret_cast<const char*>(pl + 12), plen);
                const uint8_t* data = pl + 12 + plen;
                uint32_t n = len - 12 - plen;
                if (n > kMaxChunk) return ERR_BAD_ARG;
                Status g = writeGuard(p);
                if (g != OK) return g;
                if (isDir(p)) return ERR_BAD_ARG;
                std::string tmp = p + kPart;
                int fd;
                if (flags & kTrunc) {
                    if (off != 0) return ERR_BAD_ARG;
                    if (!mkdirs(dirOf(p))) return ERR_IO;
                    fd = open(abs(tmp).c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0666);
                } else {
                    if (!isFile(tmp)) return ERR_NOT_FOUND;
                    fd = open(abs(tmp).c_str(), O_WRONLY);
                }
                if (fd < 0) return ERR_IO;
                struct stat st;
                if (fstat(fd, &st) != 0) { close(fd); return ERR_IO; }
                if (off > uint64_t(st.st_size)) { close(fd); return ERR_BAD_ARG; }
                bool ok = lseek(fd, off_t(off), SEEK_SET) == off_t(off);
                uint32_t put = 0;
                while (ok && put < n) {
                    ssize_t w = write(fd, data + put, n - put);
                    if (w <= 0) ok = false; else put += uint32_t(w);
                }
                if (close(fd) != 0) ok = false;
                if (!ok) { removeFile(tmp); return ERR_IO; }
                if (flags & kFinal) {
                    if (!replaceFile(tmp, p)) { removeFile(tmp); return ERR_IO; }
                    commit();
                }
                return OK;
            }
            case MKDIR: {
                std::string p = arg();
                Status g = writeGuard(p);
                if (g != OK) return g;
                if (isFile(p)) return ERR_BAD_ARG;
                if (!mkdirs(p)) return ERR_IO;
                commit();
                return OK;
            }
            case DELETE_: {
                std::string p = arg();
                if (!validPath(p, false) || undeletable(p)) return ERR_BAD_ARG;
                if (smashRunning()) return ERR_SMASH_RUNNING;
                if (!exists(p)) return ERR_NOT_FOUND;
                Status s = scanTree(p, 0);
                if (s != OK) return s;
                bool ok = dropTree(p);
                commit();
                return ok ? OK : ERR_IO;
            }
            default: return ERR_UNSUPPORTED;
        }
    }

    // Lists children without holding a DIR open across recursion.
    static bool children(const std::string& p, std::vector<std::string>& out) {
        out.clear();
        DIR* d = opendir(abs(p).c_str());
        if (!d) return false;
        while (struct dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n == "." || n == "..") continue;
            out.push_back(p + "/" + n);
            if (out.size() > 1024) { closedir(d); return false; }
        }
        closedir(d);
        return true;
    }
    static Status scanTree(const std::string& p, int depth) {
        if (depth > 16) return ERR_BAD_ARG;
        if (undeletable(p) || !safeRel(p)) return ERR_BAD_ARG;
        if (!isDir(p)) return OK;
        std::vector<std::string> cs;
        if (!children(p, cs)) return ERR_IO;
        for (const auto& c : cs) { Status s = scanTree(c, depth + 1); if (s != OK) return s; }
        return OK;
    }
    static bool dropTree(const std::string& p) {
        if (!isDir(p)) return std::remove(abs(p).c_str()) == 0;
        std::vector<std::string> cs;
        if (!children(p, cs)) return false;
        for (const auto& c : cs) if (!dropTree(c)) return false;
        return rmdir(abs(p).c_str()) == 0;
    }
};

// ---------- pause / connection state machine ----------
struct Bridge {
    std::function<bool()> open;       // init usbDs
    std::function<void()> close;      // usbDsExit
    std::function<bool()> configured; // host has configured the device
    std::function<bool()> lost;       // optional: usb:ds session was taken away / reset
    std::function<std::string()> failReason; // optional: why the last open() failed
    std::function<bool()> sysDvr;     // optional: sys-dvr process present
    bool up = false;
    usbb::Published last;
    int retry = 0;
    int fails = 0;          // consecutive failed open() calls
    bool conflict = false;
    std::string reason;
    bool dvr = false;
    int dvrTick = 0;

    static constexpr int kConflictAfter = 2; // failed claims in a row before reporting

    void checkDvr(bool force) {
        if (!sysDvr) return;
        if (force || dvrTick <= 0) { dvr = sysDvr(); dvrTick = 10; }
        else --dvrTick;
    }
    void setConflict(bool c, const std::string& why) {
        conflict = c;
        reason = c ? why : std::string();
    }
    std::string whyFailed() {
        if (dvr) return "sys_dvr";
        std::string r = failReason ? failReason() : std::string();
        return r.empty() ? std::string("usb_ds_busy") : r;
    }
    void out(usbb::State s) { usbb::publish(last, s, conflict, reason, dvr); }

    // Call periodically. Returns true while USB is up.
    bool tick() {
        if (usbb::paused()) {
            if (up) { close(); up = false; }
            retry = 0;
            fails = 0;
            setConflict(false, "");
            checkDvr(false);
            out(usbb::State::Paused);
            return false;
        }
        if (up && lost && lost()) {
            // Another USB tool reset or took over usb:ds while we held it.
            close();
            up = false;
            retry = 2;
            checkDvr(true);
            setConflict(true, dvr ? "sys_dvr" : "usb_ds_preempted");
        }
        if (!up) {
            if (retry > 0) { --retry; checkDvr(false); out(usbb::State::Standby); return false; }
            up = open();
            if (!up) {
                retry = 10;
                if (fails < 1000) ++fails;
                checkDvr(true);
                std::string why = whyFailed();
                if (fails >= kConflictAfter && why != "unsupported_hos") setConflict(true, why);
            } else {
                fails = 0;
                setConflict(false, "");
            }
        }
        checkDvr(false);
        bool cfg = up && configured();
        if (cfg && conflict) setConflict(false, ""); // host configured us: we hold the port
        out(cfg ? usbb::State::Connected : usbb::State::Standby);
        return up;
    }
    void drop() { if (up) { close(); up = false; } retry = 2; }
};

} // namespace swbu
