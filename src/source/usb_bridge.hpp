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
inline State readStatus() {
    std::string t;
    if (!readText(kStatus, t, 256)) return State::None;
    t = trim(t);
    if (t == "connected") return State::Connected;
    if (t == "paused") return State::Paused;
    if (t == "standby") return State::Standby;
    return State::None;
}
// Writes the status file only when the state changes.
inline bool publish(State& last, State s) {
    if (last == s) return false;
    if (!writeText(kStatus, std::string(stateName(s)) + "\n")) return false;
    last = s;
    return true;
}
inline std::string label(bool running) {
    if (!installed()) return "Not installed";
    if (paused()) return "Paused";
    if (!running) return "Off";
    return readStatus() == State::Connected ? "Connected" : "Standby";
}

} // namespace usbb
