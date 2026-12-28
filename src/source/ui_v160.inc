// SwitchUpdater.ovl 1.6.0 menus. Included inside main.cpp's anonymous namespace.


static constexpr u64 kSmashTitleId = 0x01006A800016E000ULL;

static size_t freeHeapBytes() {
    struct mallinfo mi = mallinfo();
    size_t heap = fake_heap_end > fake_heap_start ? static_cast<size_t>(fake_heap_end - fake_heap_start) : 0;
    size_t arena = static_cast<size_t>(mi.arena);
    return static_cast<size_t>(mi.fordblks) + (heap > arena ? heap - arena : 0);
}

static void commitSd() { fsdevCommitDevice("sdmc"); }

static void flash(const std::string& msg, u64 ns = 2'500'000'000ULL) {
    g_hold.confirm = msg;
    g_hold.confirmUntilNs = armTicksToNs(armGetSystemTick()) + ns;
}

// Smash is treated as running when its process exists or the heartbeat is live.
static bool smashRunning() {
    HomeMenuCheck h = checkHomeMenuStatus();
    if (h.serviceError) return true;
    if (h.onHomeMenu) return false;
    if (h.runningPid != 0) {
        u64 tid = 0;
        if (R_FAILED(pminfoInitialize())) return true;
        Result rc = pminfoGetProgramId(&tid, h.runningPid);
        pminfoExit();
        if (R_FAILED(rc) || tid == kSmashTitleId) return true;
    }
    return updater::readHeartbeatStatus(0, false, currentSwitchUnixTime()).active;
}

static prelude::Boot bootType() {
    u64 v = 0;
    if (R_FAILED(splGetConfig(static_cast<SplConfigItem>(65007), &v))) return prelude::Boot::Unknown;
    return v ? prelude::Boot::Emummc : prelude::Boot::Sysmmc;
}

static std::string readSsbuVersion() {
    if (R_FAILED(nsInitialize())) return "";
    std::string out;
    auto* data = static_cast<NsApplicationControlData*>(std::malloc(sizeof(NsApplicationControlData)));
    if (data) {
        u64 actual = 0;
        if (R_SUCCEEDED(nsGetApplicationControlData(NsApplicationControlSource_Storage, kSmashTitleId, data, sizeof(NsApplicationControlData), &actual))) {
            char v[0x11] = {};
            std::memcpy(v, data->nacp.display_version, 0x10);
            out = v;
        }
        std::free(data);
    }
    nsExit();
    return out;
}

static HekateRebootResult rebootToAtmosphere() {
    HekateRebootResult res;
    commitSd();
    Result rc = spsmInitialize();
    if (R_FAILED(rc)) { res.message = "spsm unavailable (" + resultHex(rc) + ")"; return res; }
    rc = spsmShutdown(true);
    spsmExit();
    if (R_FAILED(rc)) { res.message = "Reboot request failed (" + resultHex(rc) + ")"; return res; }
    res.ok = true;
    res.message = "Rebooting into Atmosph\xC3\xA8re...";
    return res;
}

static void addNote(tsl::elm::List* list, const std::string& text, tsl::Color col = tsl::Color(0xD, 0xD, 0xD, 0xF)) {
    std::vector<std::string> lines;
    for (const auto& para : sdio::split(text, '\n'))
        for (auto& l : updater::wrapText(para, 40)) lines.push_back(l);
    const s32 h = static_cast<s32>(12 + lines.size() * 19);
    list->addItem(new tsl::elm::CustomDrawer([lines, col](tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32 hh) {
        (void)w; (void)hh;
        s32 cy = y + 20;
        for (const auto& l : lines) { r->drawString(l, false, x + 10, cy, 15, r->a(col)); cy += 19; }
    }), h);
}
static tsl::Color kWarn(0xF, 0xC, 0x3, 0xF), kGood(0x4, 0xF, 0x6, 0xF), kBad(0xF, 0x7, 0x7, 0xF), kInfo(0x4, 0xD, 0xF, 0xF);

// Shared D-pad hold handling for the 1.6.0 pages.
static bool dpadHold(u64 keysDown, u64 keysHeld, bool allowScroll, const std::function<void()>& onRight, const std::function<void()>& onLeft) {
    constexpr u64 kFace = HidNpadButton_A | HidNpadButton_B | HidNpadButton_X | HidNpadButton_Y;
    if ((keysDown | keysHeld) & kFace) { resetHold(); return true; }
    const bool right = (keysHeld & HidNpadButton_Right) != 0;
    const bool left = (keysHeld & HidNpadButton_Left) != 0;
    const bool updown = (keysHeld & (HidNpadButton_Up | HidNpadButton_Down)) != 0;
    const u64 others = keysHeld & ~(HidNpadButton_Right | HidNpadButton_Left) & 0xFFFF;
    const u64 now = armTicksToNs(armGetSystemTick());
    DpadHoldDir dir = DpadHoldDir::None;
    if (right && !left && !updown && others == 0) dir = DpadHoldDir::Right;
    else if (left && !right && !updown && others == 0) dir = DpadHoldDir::Left;
    if (dir == DpadHoldDir::None) { resetHold(); return !allowScroll; }
    if (g_hold.dir != dir) { g_hold.dir = dir; g_hold.startNs = now; g_hold.fired = false; g_hold.progress = 0.0f; }
    if (!g_hold.fired) {
        const u64 elapsed = now >= g_hold.startNs ? now - g_hold.startNs : 0ULL;
        g_hold.progress = std::min(1.0f, static_cast<float>(elapsed) / static_cast<float>(kDpadHoldNs));
        if (elapsed >= kDpadHoldNs) {
            g_hold.fired = true;
            g_hold.progress = 1.0f;
            if (dir == DpadHoldDir::Right) onRight(); else onLeft();
        }
    }
    return true;
}

static bool g_v160Dirty = false;

class MenuGui : public tsl::Gui {
public:
    using Builder = std::function<void(MenuGui&, tsl::elm::List*)>;
    MenuGui(std::string title, Builder b) : m_title(std::move(title)), m_build(std::move(b)) {}

    tsl::elm::ListItem* add(tsl::elm::List* list, const std::string& label, const std::string& value, std::function<void()> fn) {
        auto* it = new tsl::elm::ListItem(label, value);
        it->setClickListener([](u64) { return false; });
        list->addItem(it);
        m_actions.push_back({it, std::move(fn)});
        return it;
    }

    virtual tsl::elm::Element* createUI() override {
        auto* frame = new DpadOverlayFrame(m_title, kOverlayVersion);
        auto* list = new tsl::elm::List();
        m_seen = g_v160Gen;
        m_build(*this, list);
        frame->setContent(list);
        return frame;
    }
    std::function<void()> onTick;
    virtual void update() override {
        if (onTick && m_seen == g_v160Gen) {
            u64 now = armGetSystemTick();
            if (armTicksToNs(now - m_tick) > 1'000'000'000ULL) { m_tick = now; onTick(); }
        }
        if (m_seen != g_v160Gen) {
            std::string t = m_title; Builder b = m_build;
            tsl::swapTo<MenuGui>(t, b);
        }
    }
    virtual bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState&, HidAnalogStickState, HidAnalogStickState) override {
        return dpadHold(keysDown, keysHeld, true, [this]() {
            tsl::elm::Element* f = this->getFocusedElement();
            for (auto& a : m_actions) if (a.first == f) { auto fn = a.second; if (fn) fn(); return; }
            flash("Nothing to select here", kDpadConfirmNs);
        }, []() { g_hold.confirm.clear(); tsl::goBack(); });
    }
    static int g_v160Gen;
private:
    std::string m_title;
    Builder m_build;
    std::vector<std::pair<tsl::elm::Element*, std::function<void()>>> m_actions;
    int m_seen = 0;
    u64 m_tick = 0;
};
int MenuGui::g_v160Gen = 0;

static void clearPreludeCache();
static void markChanged() { ++MenuGui::g_v160Gen; g_v160Dirty = true; clearPreludeCache(); }

static void openMenu(const std::string& title, MenuGui::Builder b) {
    tsl::changeTo<MenuGui>(title, std::move(b));
}

// Result / confirmation page. Hold Right runs the action (if any); Hold Left goes back.
class PromptGui : public tsl::Gui {
public:
    PromptGui(std::string title, std::string body, std::string action, std::function<std::string()> fn)
        : m_title(std::move(title)), m_body(std::move(body)), m_action(std::move(action)), m_fn(std::move(fn)) {}
    virtual tsl::elm::Element* createUI() override {
        auto* frame = new DpadOverlayFrame(m_title, kOverlayVersion);
        auto* list = new tsl::elm::List();
        if (m_fn) addNote(list, "Hold D-Pad RIGHT (0.6s): " + m_action, kInfo);
        addNote(list, m_fn ? "Hold D-Pad LEFT (0.6s): Not now / Go Back" : "Hold D-Pad LEFT (0.6s): Go Back", kGood);
        addNote(list, m_body);
        frame->setContent(list);
        return frame;
    }
    virtual bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState&, HidAnalogStickState, HidAnalogStickState) override {
        return dpadHold(keysDown, keysHeld, false, [this]() {
            if (!m_fn) return;
            auto fn = m_fn;
            std::string err = fn();
            if (!err.empty()) flash(err, 4'000'000'000ULL);
        }, []() { tsl::goBack(); });
    }
private:
    std::string m_title, m_body, m_action;
    std::function<std::string()> m_fn;
};

static void showResult(const std::string& title, const std::string& body, bool reboot, bool replace = false) {
    std::string text = body;
    std::string action;
    std::function<std::string()> fn;
    if (reboot) {
        text = "Reboot into Atmosph\xC3\xA8re now to apply these changes?\n\n" + text;
        action = "Reboot into Atmosph\xC3\xA8re";
        fn = []() { HekateRebootResult r = rebootToAtmosphere(); return r.ok ? std::string() : r.message; };
    }
    if (replace) tsl::swapTo<PromptGui>(title, text, action, fn);
    else tsl::changeTo<PromptGui>(title, text, action, fn);
}
static void confirm(const std::string& title, const std::string& body, const std::string& action, std::function<void()> run) {
    tsl::changeTo<PromptGui>(title, body, action, std::function<std::string()>([run]() { run(); return std::string(); }));
}

// ---------------- Prelude ----------------
static std::string g_preludeCache;
static void clearPreludeCache() { g_preludeCache.clear(); }
static std::string preludeSummary() {
    if (!g_preludeCache.empty()) return g_preludeCache;
    prelude::State s = prelude::detect(bootType());
    g_preludeCache = !s.installed ? "Not installed" : prelude::modeName(s.mode);
    return g_preludeCache;
}
static void openPrelude() {
    openMenu("Prelude / Nextendo", [](MenuGui& m, tsl::elm::List* list) {
        prelude::State s = prelude::detect(bootType());
        if (!s.installed) {
            list->addItem(new tsl::elm::ListItem("Prelude", "Not installed"));
            addNote(list, s.reason, kWarn);
            return;
        }
        list->addItem(new tsl::elm::ListItem("Active network", prelude::modeName(s.mode)));
        list->addItem(new tsl::elm::ListItem("Prelude", s.version.empty() ? "Installed" : s.version));
        if (!s.canToggle) { addNote(list, s.reason, kWarn); return; }
        prelude::Mode target = s.mode == prelude::Mode::Nextendo ? prelude::Mode::Nintendo : prelude::Mode::Nextendo;
        std::string tn = prelude::modeName(target);
        if (smashRunning()) {
            addNote(list, "Smash is running. Close Smash before switching networks.", kBad);
            return;
        }
        m.add(list, "Switch to " + tn, "", [target, tn]() {
            std::string body = "Switch to " + tn + " mode?";
            if (target == prelude::Mode::Nintendo) body += "\n\nPrelude's Nintendo mode disconnects Nextendo and keeps official Nintendo DNS blocked.";
            body += "\n\nA reboot is needed afterwards.";
            confirm("Prelude / Nextendo", body, "Switch to " + tn, [target]() {
                if (smashRunning()) { showResult("Prelude / Nextendo", "Smash is running. Nothing was changed.", false, true); return; }
                prelude::Result r = prelude::setMode(bootType(), target);
                commitSd(); markChanged();
                showResult("Prelude / Nextendo", r.message, r.changed, true);
            });
        });
        addNote(list, "Uses the files Prelude already set up. Run the Prelude app for first-time setup and server updates.");
    });
}

// ---------------- ARCropolis ----------------
// Reads Switch user nicknames through acc:u1 and keeps user_names.json current.
static users::Map syncUserNames() {
    users::Map live;
    bool complete = false;
    if (R_SUCCEEDED(accountInitialize(AccountServiceType_System))) {
        AccountUid uids[ACC_USER_LIST_SIZE] = {};
        s32 total = 0;
        if (R_SUCCEEDED(accountListAllUsers(uids, ACC_USER_LIST_SIZE, &total))) {
            complete = total > 0;
            for (s32 i = 0; i < total && i < ACC_USER_LIST_SIZE; ++i) {
                AccountProfile prof{};
                if (R_FAILED(accountGetProfile(&prof, uids[i]))) { complete = false; continue; }
                AccountProfileBase base{};
                Result rc = accountProfileGet(&prof, nullptr, &base);
                accountProfileClose(&prof);
                if (R_FAILED(rc)) { complete = false; continue; }
                users::put(live, users::key(uids[i].uid[0], uids[i].uid[1]), users::nickname(base.nickname, sizeof(base.nickname)));
            }
        }
        accountExit();
    }
    if (complete) { if (users::sync(live)) commitSd(); return live; }
    users::Map saved = users::load();
    for (const auto& p : live) users::put(saved, p.first, p.second);
    return saved;
}

static std::string arcSummary() {
    auto cs = arc::listChoices();
    const arc::Choice* c = arc::pick(cs);
    return c ? c->workspace : "None found";
}
static void openArc() {
    auto names = std::make_shared<users::Map>(syncUserNames());
    openMenu("ARCropolis Workspace", [names](MenuGui& m, tsl::elm::List* list) {
        auto cs = arc::listChoices();
        if (cs.empty()) { addNote(list, "No ARCropolis workspaces found in /ultimate/arcropolis/config/. Launch Smash with ARCropolis once to create them.", kWarn); return; }
        bool running = smashRunning();
        if (running) addNote(list, "Smash is running. Close Smash to switch workspaces.", kBad);
        int last = 0;
        for (const auto& c : cs) {
            if (c.rank != last) { last = c.rank; list->addItem(new tsl::elm::CategoryHeader(users::display(*names, c))); }
            arc::Choice copy = c;
            auto* it = m.add(list, c.workspace, c.active ? "Active" : "", [copy]() {
                if (copy.active) { flash("Already active"); return; }
                if (smashRunning()) { flash("Close Smash first"); return; }
                bool ok = arc::activate(copy);
                commitSd(); markChanged();
                showResult("ARCropolis Workspace", ok ? "Workspace set to " + copy.workspace + ".\n\nIt applies the next time you start Smash. No Switch reboot is needed."
                                                      : "Could not update the ARCropolis workspace file.", false);
            });
            if (c.active) it->setValueColor(kGood);
        }
    });
}

// ---------------- Profiles ----------------
static std::string profileSummary() { return profiles::load().active; }

static void openProfiles() {
    openMenu("Switch Mods Profiles", [](MenuGui& m, tsl::elm::List* list) {
        auto st = std::make_shared<profiles::Store>(profiles::load());
        if (!st->error.empty()) { addNote(list, st->error, kBad); return; }
        list->addItem(new tsl::elm::ListItem("Mod Profile", st->active));
        if (!st->fromDisk) {
            addNote(list, "No profiles on the SD card yet. Save the current setup below, or copy profiles.json from Switch Mods Auto-Updater to /config/switch_updater/profiles.json.");
        } else {
            list->addItem(new tsl::elm::CategoryHeader("Profiles"));
            for (size_t i = 0; i < st->list.size(); ++i) {
                const auto& p = st->list[i];
                bool act = p.name == st->active;
                std::string val = act ? "Active" : (p.preludeMode == "nextendo" ? "Nextendo" : p.preludeMode == "nintendo" ? "Nintendo" : "");
                auto* it = m.add(list, p.name, val, [st, i]() {
                    if (smashRunning()) { flash("Close Smash first"); return; }
                    const profiles::Profile& p = st->list[i];
                    std::string body = "Switch to profile " + p.name + "?";
                    if (!p.arcWorkspace.empty()) {
                        auto cs = arc::listChoices();
                        const arc::Choice* c = nullptr;
                        for (const auto& x : cs) if (x.key() == p.arcWorkspace) c = &x;
                        body += "\nARCropolis: " + (c ? users::display(users::load(), *c) + " / " + c->workspace
                                                       : p.arcWorkspace.substr(p.arcWorkspace.find('|') + 1));
                    }
                    body += "\n" + std::to_string(p.plugins.size()) + " plugin/app entries, " + std::to_string(p.cosmetics.size()) + " mods";
                    if (!p.preludeMode.empty()) body += std::string("\nNetwork: ") + (p.preludeMode == "nextendo" ? "Nextendo" : "Nintendo");
                    confirm("Switch Profile", body, "Apply profile", [st, i]() {
                        if (smashRunning()) { showResult("Switch Profile", "Smash is running. Nothing was changed.", false, true); return; }
                        const profiles::Profile& p = st->list[i];
                        profiles::ApplyResult r = profiles::apply(p, bootType());
                        st->active = p.name;
                        bool saved = profiles::save(*st);
                        commitSd(); markChanged();
                        std::string msg = "Profile " + p.name + " is active (" + std::to_string(r.applied) + " change" + (r.applied == 1 ? "" : "s") + ").";
                        for (const auto& n : r.notes) msg += "\n- " + n;
                        if (!saved) msg += "\n- Could not save the Mod Profile name.";
                        if (!r.reboot) msg += r.applied ? "\n\nStart or restart Smash to use it. No Switch reboot is needed." : "\n\nEverything already matched.";
                        showResult("Switch Profile", msg, r.reboot, true);
                    });
                });
                if (act) it->setValueColor(kGood);
            }
        }
        list->addItem(new tsl::elm::CategoryHeader("Save"));
        if (!st->fromDisk) {
            m.add(list, "Save current setup as Main", "", [st]() {
                st->list[0] = profiles::snapshot("Main", bootType());
                st->active = "Main";
                bool ok = profiles::save(*st); commitSd(); markChanged();
                flash(ok ? "Saved Main" : "Could not save profile");
            });
        } else {
            m.add(list, "Update " + st->active + " from current", "", [st]() {
                confirm("Update Profile", "Replace the saved contents of " + st->active + " with the current setup?", "Update", [st]() {
                    int i = st->index(st->active);
                    st->list[i] = profiles::snapshot(st->active, bootType());
                    bool ok = profiles::save(*st); commitSd(); markChanged();
                    showResult("Update Profile", ok ? "Profile updated." : "Could not save profile.", false, true);
                });
            });
            m.add(list, "New profile from current", "", [st]() {
                if (st->list.size() >= 32) { flash("Profile limit reached"); return; }
                int n = 2; std::string name;
                do { name = "Profile " + std::to_string(n++); } while (st->index(name) >= 0);
                st->list.push_back(profiles::snapshot(name, bootType()));
                st->active = name;
                bool ok = profiles::save(*st); commitSd(); markChanged();
                flash(ok ? "Saved " + name : "Could not save profile");
            });
        }
    });
}

// ---------------- USB Bridge ----------------
static bool usbBridgeRunning() {
    u64 pid = 0;
    if (R_FAILED(pmdmntInitialize())) return false;
    Result rc = pmdmntGetProcessId(&pid, usbb::kTidNum);
    pmdmntExit();
    return R_SUCCEEDED(rc) && pid != 0;
}
static std::string usbBridgeSummary() { return usbb::label(usbb::installed() && usbBridgeRunning()); }
static bool sysDvrRunning() {
    u64 pid = 0;
    if (R_FAILED(pmdmntInitialize())) return false;
    Result rc = pmdmntGetProcessId(&pid, usbb::kSysDvrTid);
    pmdmntExit();
    return R_SUCCEEDED(rc) && pid != 0;
}
// Live check: USB Bridge installed, running and not paused, and a USB conflict is reported.
static bool usbConflictActive(usbb::StatusInfo& st, bool& dvr) {
    st = usbb::readStatusInfo();
    bool installed = usbb::installed();
    bool running = installed && usbBridgeRunning();
    bool paused = usbb::paused();
    dvr = false;
    if (!installed || !running || paused || !st.conflict) return false;
    dvr = sysDvrRunning();
    return usbb::bannerVisible(installed, running, paused, st, dvr);
}
static void addUsbConflictBanner(tsl::elm::List* list, const usbb::StatusInfo& st, bool dvr) {
    std::string text = usbb::bannerText(st, dvr);
    std::vector<std::string> lines;
    for (auto& l : updater::wrapText(text, 38)) lines.push_back(l);
    const s32 h = static_cast<s32>(16 + lines.size() * 19);
    list->addItem(new tsl::elm::CustomDrawer([lines, h](tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32 hh) {
        (void)hh;
        const s32 bx = x + 4, by = y + 3, bw = w - 8, bh = h - 6;
        r->drawRect(bx, by, bw, bh, r->a(tsl::Color(0x6, 0x2, 0x1, 0xE)));
        r->drawRect(bx, by, 4, bh, r->a(kBad));
        s32 cy = y + 22;
        for (const auto& l : lines) { r->drawString(l, false, bx + 12, cy, 15, r->a(tsl::Color(0xF, 0xD, 0x8, 0xF))); cy += 19; }
    }), h);
}
static void pauseUsbBridgeNow() {
    bool ok = usbb::setPaused(true);
    commitSd(); markChanged();
    flash(ok ? "USB Bridge paused. USB port freed." : "Could not pause USB Bridge");
}
static void openUsbBridge() {
    openMenu("USB Bridge", [](MenuGui& m, tsl::elm::List* list) {
        if (!usbb::installed()) {
            list->addItem(new tsl::elm::ListItem("USB Bridge", "Not installed"));
            addNote(list, "Copy atmosphere/contents/0100000000005755 from the SwitchUpdater 1.6.0 release to the SD card, then reboot.", kWarn);
            return;
        }
        bool running = usbBridgeRunning();
        usbb::StatusInfo cst;
        bool cdvr = false;
        bool conflict = usbConflictActive(cst, cdvr);
        if (conflict) {
            addUsbConflictBanner(list, cst, cdvr);
            m.add(list, "Pause USB Bridge Now", "", []() { pauseUsbBridgeNow(); });
        }
        std::string st = usbb::label(running);
        auto* s = new tsl::elm::ListItem("Status", st);
        if (st == "Connected") s->setValueColor(kGood);
        list->addItem(s);
        m.onTick = [s, st]() mutable {
            std::string now = usbBridgeSummary();
            if (now == st) return;
            st = now;
            s->setValue(now);
            s->setValueColor(now == "Connected" ? kGood : tsl::Color(0xD, 0xD, 0xD, 0xF));
        };
        m.onTick = [prev = m.onTick, conflict]() mutable {
            if (prev) prev();
            usbb::StatusInfo c2; bool d2 = false;
            if (usbConflictActive(c2, d2) != conflict) markChanged();
        };
        bool p = usbb::paused();
        m.add(list, p ? "Resume USB Bridge" : "Pause USB Bridge", "", [p]() {
            bool ok = usbb::setPaused(!p);
            commitSd(); markChanged();
            flash(!ok ? "Could not update USB Bridge" : p ? "USB Bridge resumed" : "USB Bridge paused");
        });
        bool boot = usbb::bootEnabled();
        m.add(list, "Start at boot", boot ? "On" : "Off", [boot]() {
            bool ok = usbb::setBootEnabled(!boot);
            commitSd(); markChanged();
            flash(!ok ? "Could not change boot setting" : boot ? "Won't start next boot" : "Starts next boot");
        });
        if (!running) addNote(list, "The USB Bridge is not running. Turn on Start at boot and reboot.", kWarn);
        addNote(list, "Pause it before using Sphaira or DBI MTP, or sys-dvr over USB. Pausing frees the USB port.");
    });
}

// ---------------- Kits ----------------
struct KitJob {
    Thread thread{};
    bool started = false;
    std::atomic<bool> done{false};
    Mutex mtx{};
    std::string status = "Starting...";
    net::Ctx net;
    std::vector<const kits::Def*> items;
    std::string hos, ssbu;
    kits::Outcome out;
};
static KitJob* g_job = nullptr;

static void jobStatus(KitJob* j, const std::string& s) { mutexLock(&j->mtx); j->status = s; mutexUnlock(&j->mtx); }

static void kitWorker(void* arg) {
    KitJob* j = static_cast<KitJob*>(arg);
    static constexpr SocketInitConfig cfg = {
        .tcp_tx_buf_size = 16 * 1024, .tcp_rx_buf_size = 32 * 1024,
        .tcp_tx_buf_max_size = 64 * 1024, .tcp_rx_buf_max_size = 128 * 1024,
        .udp_tx_buf_size = 512, .udp_rx_buf_size = 512,
        .sb_efficiency = 1, .num_bsd_sessions = 1, .bsd_service_type = BsdServiceType_Auto,
    };
    if (R_FAILED(socketInitialize(&cfg))) {
        j->out.failed = 1; j->out.lines.push_back("Could not start networking.");
        j->done = true; return;
    }
    curl_global_init(CURL_GLOBAL_DEFAULT);
    kits::Net n;
    n.latestTag = [j](const std::string& repo) { return net::latestTag(j->net, repo); };
    n.download = [j](const std::string& url, const std::string& dst) { return net::download(j->net, url, dst); };
    n.progress = [j](const std::string& s) { jobStatus(j, s); };
    n.cancelled = [j]() { return j->net.cancel.load(); };
    j->out = kits::install(j->items, j->hos, j->ssbu, n);
    if (j->out.failed && !j->net.lastError.empty()) j->out.lines.push_back("Last network error: " + j->net.lastError);
    curl_global_cleanup();
    socketExit();
    commitSd();
    j->done = true;
}

static void finishJob() {
    if (!g_job) return;
    if (g_job->started) { threadWaitForExit(&g_job->thread); threadClose(&g_job->thread); }
    delete g_job; g_job = nullptr;
}
static void abortJob() { if (g_job) { g_job->net.cancel = true; finishJob(); } }

class KitProgressGui : public tsl::Gui {
public:
    virtual tsl::elm::Element* createUI() override {
        auto* frame = new DpadOverlayFrame("Installing Kit", kOverlayVersion);
        auto* list = new tsl::elm::List();
        list->addItem(new tsl::elm::CustomDrawer([](tsl::gfx::Renderer* r, s32 x, s32 y, s32 w, s32 h) {
            (void)h;
            if (!g_job) return;
            mutexLock(&g_job->mtx); std::string s = g_job->status; mutexUnlock(&g_job->mtx);
            if (g_job->net.cancel) s = "Cancelling...";
            if (s.size() > 40) s = s.substr(0, 39) + "~";
            r->drawString(s, false, x + 10, y + 24, 16, r->a(kInfo));
            int pct = g_job->net.percent.load();
            const s32 bw = w - 20;
            r->drawRect(x + 10, y + 40, bw, 8, r->a(tsl::Color(0x4, 0x4, 0x4, 0xF)));
            if (pct > 0) r->drawRect(x + 10, y + 40, bw * std::min(pct, 100) / 100, 8, r->a(kGood));
            if (pct >= 0) r->drawString(std::to_string(pct) + "%", false, x + 10, y + 68, 14, r->a(tsl::Color(0xD, 0xD, 0xD, 0xF)));
        }), 80);
        addNote(list, "Keep the overlay open and do not sleep the Switch.", kWarn);
        addNote(list, "Hold D-Pad LEFT (0.6s): Cancel", kGood);
        frame->setContent(list);
        return frame;
    }
    virtual void update() override {
        if (g_job && g_job->done) {
            kits::Outcome o = g_job->out;
            finishJob();
            markChanged();
            std::string msg = std::to_string(o.installed) + " installed, " + std::to_string(o.failed) + " failed.";
            size_t shown = 0;
            for (const auto& l : o.lines) { if (shown++ >= 6) { msg += "\n..."; break; } msg += "\n- " + l; }
            if (o.smash && !o.reboot) msg += "\n\nStart Smash to use the new plugins.";
            showResult("Kit Install", msg, o.reboot, true);
        }
    }
    virtual bool handleInput(u64 keysDown, u64 keysHeld, const HidTouchState&, HidAnalogStickState, HidAnalogStickState) override {
        return dpadHold(keysDown, keysHeld, false, []() {}, []() { if (g_job) g_job->net.cancel = true; });
    }
};

static void startKit(const std::vector<const kits::Def*>& items, bool smash) {
    if (!checkHomeMenuStatus().onHomeMenu || smashRunning()) { showResult("Kit Install", "Close any running game and return to the Home Menu first.", false, true); return; }
    NifmInternetConnectionType type; u32 strength; NifmInternetConnectionStatus status;
    if (!g_nifmOk || R_FAILED(nifmGetInternetConnectionStatus(&type, &strength, &status)) || status != NifmInternetConnectionStatus_Connected) {
        showResult("Kit Install", "The Switch is not connected to the internet.", false, true); return;
    }
    std::string hos = readHosVersion(), ssbu = smash ? readSsbuVersion() : "";
    std::string gate = kits::compatGate(smash, hos, ssbu);
    if (!gate.empty()) { showResult("Compatibility Check", gate, false, true); return; }
    if (freeHeapBytes() < 1280 * 1024) { showResult("Kit Install", "Not enough free overlay memory for a download. Use the PC app instead.", false, true); return; }
    abortJob();
    g_job = new KitJob();
    mutexInit(&g_job->mtx);
    g_job->items = items; g_job->hos = hos; g_job->ssbu = ssbu;
    if (R_FAILED(threadCreate(&g_job->thread, kitWorker, g_job, nullptr, 0x20000, 0x2C, -2))) {
        finishJob(); showResult("Kit Install", "Could not start the installer.", false, true); return;
    }
    if (R_FAILED(threadStart(&g_job->thread))) {
        threadClose(&g_job->thread); finishJob(); showResult("Kit Install", "Could not start the installer.", false, true); return;
    }
    g_job->started = true;
    tsl::swapTo<KitProgressGui>();
}

struct KitSel { std::vector<const kits::Def*> defs; std::vector<bool> on; bool smash; };

static void openKit(bool smash) {
    auto sel = std::make_shared<KitSel>();
    sel->smash = smash;
    const kits::Def* arr = smash ? kits::kSmasher : kits::kStarter;
    size_t n = smash ? std::size(kits::kSmasher) : std::size(kits::kStarter);
    for (size_t i = 0; i < n; ++i) {
        sel->defs.push_back(&arr[i]);
        sel->on.push_back(arr[i].core && kits::installable(arr[i]) && !kits::installed(arr[i]));
    }
    openMenu(smash ? "Smasher's Kit" : "Starter Kit", [sel](MenuGui& m, tsl::elm::List* list) {
        m.add(list, "Install selected", "", [sel]() {
            std::vector<const kits::Def*> items;
            std::string names;
            for (size_t i = 0; i < sel->defs.size(); ++i) if (sel->on[i]) { items.push_back(sel->defs[i]); if (items.size() <= 6) names += "\n- " + std::string(sel->defs[i]->name); }
            if (items.size() > 6) names += "\n+ " + std::to_string(items.size() - 6) + " more";
            if (items.empty()) { flash("Select an item first"); return; }
            bool smash = sel->smash;
            std::string body = "Download and install:" + names + "\n\n" + (smash
                ? "Shared plugin compatibility (PIA Manager, imgui-smash, Smashline, Param Hook) is checked before writing."
                : "Firmware compatibility is checked first. Personal configs are never overwritten.");
            confirm(smash ? "Smasher's Kit" : "Starter Kit", body, "Install", [items, smash]() { startKit(items, smash); });
        });
        for (int pass = 0; pass < 2; ++pass) {
            bool core = pass == 0;
            list->addItem(new tsl::elm::CategoryHeader(core ? "Essentials" : (sel->smash ? "Optional" : "Optional homebrew")));
            for (size_t i = 0; i < sel->defs.size(); ++i) {
                const kits::Def* d = sel->defs[i];
                if (d->core != core) continue;
                bool have = kits::installed(*d);
                if (have) sel->on[i] = false;
                if (have || !kits::installable(*d)) {
                    std::string v = have ? "Installed" : (d->kind == kits::Kind::Prelude ? "Manual" : "PC app");
                    auto* it = m.add(list, d->name, v, [d, have]() {
                        std::string msg = have ? std::string(d->name) + " is already installed. Updates are handled by the PC app." : std::string(d->note);
                        showResult(d->name, msg, false);
                    });
                    if (have) it->setValueColor(kGood);
                    continue;
                }
                auto holder = std::make_shared<tsl::elm::ListItem*>(nullptr);
                *holder = m.add(list, d->name, sel->on[i] ? "[x] Install" : "[ ] Skip", [sel, i, holder]() {
                    sel->on[i] = !sel->on[i];
                    (*holder)->setValue(sel->on[i] ? "[x] Install" : "[ ] Skip");
                });
            }
        }
        addNote(list, "Only missing items are installed. Do not update Switch firmware or Smash Ultimate until Atmosph\xC3\xA8re, Hekate/Nyx, sys-patch, nx-ovlloader, Ozone, ARCropolis and Smashline support it.", kWarn);
    });
}
