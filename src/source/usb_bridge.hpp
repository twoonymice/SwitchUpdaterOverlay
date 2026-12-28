#pragma once
// Shared paths and state for the switchupdater-usb companion sysmodule and SwitchUpdater.ovl.
#include "sdio.hpp"

namespace usbb {
using namespace sdio;

static const char* const kTid = "0100000000005755";
static constexpr uint64_t kTidNum = 0x0100000000005755ULL;
static const char* const kDir = "atmosphere/contents/0100000000005755";
static const char* const kNsp = "atmosphere/contents/0100000000005755/exefs.nsp";
static const char* const kBoot = "atmosphere/contents/0100000000005755/flags/boot2.flag";
static const char* const kBootOff = "atmosphere/contents/0100000000005755/flags/boot2.flag.disabled";
static const char* const kPause = "config/switch_updater/usb_bridge_paused";
static const char* const kStatus = "config/switch_updater/usb_bridge_status.txt";
static const char* const kVersion = "1.0.0";
// sys-dvr sysmodule (USB video streaming). Checked by program ID only.
static constexpr uint64_t kSysDvrTid = 0x0100000000000D50ULL;

enum class State { None, Standby, Connected, Paused };

inline const char* stateName(State s) {
    switch (s) {
        case State::Connected: return "connected";
        case State::Paused: return "paused";
        case State::Standby: return "standby";
        default: return "";
    }
}
inline bool installed() { return isFile(kNsp); }
inline bool paused() { return exists(kPause); }
inline bool setPaused(bool p) { return p ? (paused() || writeText(kPause, "1\n")) : removeFile(kPause); }
inline bool bootEnabled() { return isFile(kBoot); }
inline bool setBootEnabled(bool on) {
    if (on) {
        if (bootEnabled()) return true;
        if (isFile(kBootOff)) return move(kBootOff, kBoot);
        return writeText(kBoot, "");
    }
    if (!bootEnabled()) return true;
    removeFile(kBootOff);
    return move(kBoot, kBootOff);
}

// usb_bridge_status.txt (1.0.0 collision alert):
//   line 1: connected | standby | paused   (unchanged from the first 1.0.0 build)
//   conflict=0|1
//   conflict_reason=<short reason, empty when conflict=0>
//   sys_dvr=0|1                            (sys-dvr process present, informational)
struct StatusInfo {
    State state = State::None;
    bool conflict = false;
    std::string reason;
    bool sysDvr = false;
};

inline State parseState(const std::string& line) {
    std::string t = trim(line);
    if (t == "connected") return State::Connected;
    if (t == "paused") return State::Paused;
    if (t == "standby") return State::Standby;
    return State::None;
}
inline StatusInfo parseStatus(const std::string& text) {
    StatusInfo s;
    std::vector<std::string> lines = split(text, '\n');
    if (lines.empty()) return s;
    s.state = parseState(lines[0]);
    for (size_t i = 1; i < lines.size(); ++i) {
        std::string l = trim(lines[i]);
        size_t eq = l.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(l.substr(0, eq)), v = trim(l.substr(eq + 1));
        if (k == "conflict") s.conflict = (v == "1");
        else if (k == "conflict_reason") s.reason = v.substr(0, 64);
        else if (k == "sys_dvr") s.sysDvr = (v == "1");
    }
    if (!s.conflict) s.reason.clear();
    return s;
}
inline StatusInfo readStatusInfo() {
    std::string t;
    if (!readText(kStatus, t, 512)) return StatusInfo{};
    return parseStatus(t);
}
inline State readStatus() { return readStatusInfo().state; }

inline std::string statusText(State s, bool conflict, const std::string& reason, bool sysDvr) {
    std::string o = std::string(stateName(s)) + "\n";
    o += conflict ? "conflict=1\n" : "conflict=0\n";
    o += "conflict_reason=" + (conflict ? reason : std::string()) + "\n";
    o += sysDvr ? "sys_dvr=1\n" : "sys_dvr=0\n";
    return o;
}
// Writes the status file only when the state or the conflict fields change.
inline bool publish(State& last, State s) {
    if (last == s) return false;
    if (!writeText(kStatus, std::string(stateName(s)) + "\n")) return false;
    last = s;
    return true;
}
struct Published {
    bool valid = false;
    State state = State::None;
    bool conflict = false;
    std::string reason;
    bool sysDvr = false;
};
inline bool publish(Published& last, State s, bool conflict, const std::string& reason, bool sysDvr) {
    if (s == State::Paused) conflict = false;
    std::string why = conflict ? reason : std::string();
    if (last.valid && last.state == s && last.conflict == conflict && last.reason == why && last.sysDvr == sysDvr) return false;
    if (!writeText(kStatus, statusText(s, conflict, why, sysDvr))) return false;
    last.valid = true; last.state = s; last.conflict = conflict; last.reason = why; last.sysDvr = sysDvr;
    return true;
}
inline std::string label(bool running) {
    if (!installed()) return "Not installed";
    if (paused()) return "Paused";
    if (!running) return "Off";
    return readStatus() == State::Connected ? "Connected" : "Standby";
}

// Overlay banner rule. Shown only when the USB Bridge is installed, running and not paused,
// and the sysmodule reported a USB conflict. sys-dvr merely running is not a conflict by
// itself (it is a boot sysmodule and only uses USB while streaming), so it never warns alone.
inline bool bannerVisible(bool installed_, bool running, bool paused_, const StatusInfo& st, bool sysDvrLive) {
    (void)sysDvrLive;
    if (!installed_ || !running || paused_) return false;
    if (st.state == State::Paused) return false;
    return st.conflict;
}
inline std::string bannerText(const StatusInfo& st, bool sysDvrLive) {
    std::string who = "Sphaira / DBI / Tinfoil / sys-dvr";
    std::string o = "USB conflict detected with another USB tool (" + who + ").";
    if (sysDvrLive || st.sysDvr || st.reason == "sys_dvr") o += " sys-dvr is running.";
    o += " Pause USB Bridge with the manual toggle below to free the USB port.";
    return o;
}

} // namespace usbb
