// switchupdater-usb 1.0.0: USB file bridge for Switch Mods Auto-Updater.
#include <switch.h>
#include <malloc.h>
#include "swbu.hpp"

extern "C" {
u32 __nx_applet_type = AppletType_None;
u32 __nx_fs_num_sessions = 1;

// 384 KB total: 264 KB transfer buffer + 120 KB malloc heap.
alignas(0x1000) static u8 g_buf[swbu::kBufSize];
alignas(0x1000) static u8 g_rx[0x1000];
static u8 g_heap[0x1E000];

void __libnx_initheap(void) {
    extern void* fake_heap_start;
    extern void* fake_heap_end;
    fake_heap_start = g_heap;
    fake_heap_end = g_heap + sizeof(g_heap);
}

static bool g_time = false;

void __appInit(void) {
    Result rc = smInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_SM));
    if (R_SUCCEEDED(setsysInitialize())) {
        SetSysFirmwareVersion fw;
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
        setsysExit();
    }
    rc = fsInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_FS));
    fsdevMountSdmc();
    g_time = R_SUCCEEDED(timeInitialize());
}

void __appExit(void) {
    if (g_time) timeExit();
    fsdevUnmountAll();
    fsExit();
    smExit();
}
}

static constexpr u64 kMs = 1000000ULL;
static constexpr u64 kSmash = 0x01006A800016E000ULL;

static const char* g_setupStage = "usb_ds_setup_failed";
static UsbDsInterface* g_if = nullptr;
static UsbDsEndpoint* g_in = nullptr;
static UsbDsEndpoint* g_out = nullptr;

static Result usbSetup() {
    u8 iMan = 0, iProd = 0, iSer = 0, iIf = 0;
    static const u16 langs[1] = {0x0409};
    Result rc = usbDsAddUsbLanguageStringDescriptor(nullptr, langs, 1);
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&iMan, "Switch Mods Auto-Updater");
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&iProd, "SwitchUpdater USB Bridge");
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&iSer, "SWBU0100");
    if (R_SUCCEEDED(rc)) rc = usbDsAddUsbStringDescriptor(&iIf, "SwitchUpdater USB Bridge");
    if (R_FAILED(rc)) return rc;

    struct usb_device_descriptor dd = {};
    dd.bLength = USB_DT_DEVICE_SIZE; dd.bDescriptorType = USB_DT_DEVICE;
    dd.bcdUSB = 0x0110; dd.bMaxPacketSize0 = 0x40;
    dd.idVendor = 0x057E; dd.idProduct = 0x3010; dd.bcdDevice = 0x0100;
    dd.iManufacturer = iMan; dd.iProduct = iProd; dd.iSerialNumber = iSer; dd.bNumConfigurations = 1;
    rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Full, &dd);
    dd.bcdUSB = 0x0200;
    if (R_SUCCEEDED(rc)) rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_High, &dd);
    dd.bcdUSB = 0x0300; dd.bMaxPacketSize0 = 0x09;
    if (R_SUCCEEDED(rc)) rc = usbDsSetUsbDeviceDescriptor(UsbDeviceSpeed_Super, &dd);
    static const u8 bos[0x16] = {
        0x05, USB_DT_BOS, 0x16, 0x00, 0x02,
        0x07, USB_DT_DEVICE_CAPABILITY, 0x02, 0x02, 0x00, 0x00, 0x00,
        0x0A, USB_DT_DEVICE_CAPABILITY, 0x03, 0x00, 0x0E, 0x00, 0x03, 0x00, 0x00, 0x00};
    if (R_SUCCEEDED(rc)) rc = usbDsSetBinaryObjectStore(bos, sizeof(bos));
    g_setupStage = "usb_ds_register_failed";
    if (R_SUCCEEDED(rc)) rc = usbDsRegisterInterface(&g_if);
    if (R_FAILED(rc)) return rc;

    struct usb_interface_descriptor id = {};
    id.bLength = USB_DT_INTERFACE_SIZE; id.bDescriptorType = USB_DT_INTERFACE;
    id.bInterfaceNumber = g_if->interface_index; id.bNumEndpoints = 2;
    id.bInterfaceClass = 0xFF; id.bInterfaceSubClass = 0x53; id.bInterfaceProtocol = 0x55;
    id.iInterface = iIf;

    struct usb_endpoint_descriptor out = {}, in = {};
    out.bLength = in.bLength = USB_DT_ENDPOINT_SIZE;
    out.bDescriptorType = in.bDescriptorType = USB_DT_ENDPOINT;
    out.bEndpointAddress = USB_ENDPOINT_OUT | (id.bInterfaceNumber + 1);
    in.bEndpointAddress = USB_ENDPOINT_IN | (id.bInterfaceNumber + 1);
    out.bmAttributes = in.bmAttributes = USB_TRANSFER_TYPE_BULK;
    struct usb_ss_endpoint_companion_descriptor ss = {};
    ss.bLength = sizeof(ss); ss.bDescriptorType = USB_DT_SS_ENDPOINT_COMPANION; ss.bMaxBurst = 0x0F;

    struct { UsbDeviceSpeed s; u16 mps; } speeds[] = {{UsbDeviceSpeed_Full, 0x40}, {UsbDeviceSpeed_High, 0x200}, {UsbDeviceSpeed_Super, 0x400}};
    for (auto& sp : speeds) {
        out.wMaxPacketSize = in.wMaxPacketSize = sp.mps;
        rc = usbDsInterface_AppendConfigurationData(g_if, sp.s, &id, USB_DT_INTERFACE_SIZE);
        if (R_SUCCEEDED(rc)) rc = usbDsInterface_AppendConfigurationData(g_if, sp.s, &out, USB_DT_ENDPOINT_SIZE);
        if (R_SUCCEEDED(rc) && sp.s == UsbDeviceSpeed_Super) rc = usbDsInterface_AppendConfigurationData(g_if, sp.s, &ss, USB_DT_SS_ENDPOINT_COMPANION_SIZE);
        if (R_SUCCEEDED(rc)) rc = usbDsInterface_AppendConfigurationData(g_if, sp.s, &in, USB_DT_ENDPOINT_SIZE);
        if (R_SUCCEEDED(rc) && sp.s == UsbDeviceSpeed_Super) rc = usbDsInterface_AppendConfigurationData(g_if, sp.s, &ss, USB_DT_SS_ENDPOINT_COMPANION_SIZE);
        if (R_FAILED(rc)) return rc;
    }
    rc = usbDsInterface_RegisterEndpoint(g_if, &g_out, out.bEndpointAddress);
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_RegisterEndpoint(g_if, &g_in, in.bEndpointAddress);
    if (R_SUCCEEDED(rc)) usbDsEndpoint_SetZlt(g_in, false);
    if (R_SUCCEEDED(rc)) g_setupStage = "usb_ds_enable_failed";
    if (R_SUCCEEDED(rc)) rc = usbDsInterface_EnableInterface(g_if);
    if (R_SUCCEEDED(rc)) rc = usbDsEnable();
    return rc;
}

// Last failed usb:ds claim, for conflict_reason in usb_bridge_status.txt.
static std::string g_failStage;
static Result g_failRc = 0;

static bool usbOpen() {
    g_failStage.clear();
    g_failRc = 0;
    g_setupStage = "usb_ds_setup_failed";
    if (!hosversionAtLeast(5, 0, 0)) { g_failStage = "unsupported_hos"; return false; }
    Result rc = usbDsInitialize();
    if (R_FAILED(rc)) { g_failStage = "usb_ds_init_failed"; g_failRc = rc; return false; }
    rc = usbSetup();
    if (R_FAILED(rc)) {
        g_failStage = g_setupStage;
        g_failRc = rc;
        usbDsExit();
        g_if = nullptr; g_in = g_out = nullptr;
        return false;
    }
    return true;
}
static std::string usbFailReason() {
    if (g_failStage.empty()) return "usb_ds_busy";
    char b[48];
    std::snprintf(b, sizeof b, "%s_0x%08x", g_failStage.c_str(), unsigned(g_failRc));
    return b;
}
static void usbClose() { usbDsExit(); g_if = nullptr; g_in = g_out = nullptr; }
static bool usbConfigured() {
    UsbState s = UsbState_Detached;
    return R_SUCCEEDED(usbDsGetState(&s)) && s == UsbState_Configured;
}
// While we hold usb:ds, GetState only fails if our session was reset or taken away.
static bool usbLost() {
    UsbState s = UsbState_Detached;
    return R_FAILED(usbDsGetState(&s));
}
// sys-dvr (0100000000000D50): pm:dmnt / pm:info are already permitted for the Smash check.
static bool sysDvrRunning() {
    u64 pid = 0;
    if (R_FAILED(pmdmntInitialize())) return false;
    Result rc = pmdmntGetProcessId(&pid, usbb::kSysDvrTid);
    pmdmntExit();
    return R_SUCCEEDED(rc) && pid != 0;
}
static u32 maxPacket() {
    UsbDeviceSpeed s = UsbDeviceSpeed_High;
    if (hosversionAtLeast(8, 0, 0)) usbDsGetSpeed(&s);
    return s == UsbDeviceSpeed_Super ? 1024 : s == UsbDeviceSpeed_Full ? 64 : 512;
}

enum class X { Ok, Stop, Fail };

// One endpoint transfer. While idle, re-checks pause and cable state every 500 ms.
static X xfer(UsbDsEndpoint* ep, u8* buf, u32 size, u32& done, u64 limitMs) {
    done = 0;
    u32 urb = 0;
    eventClear(&ep->CompletionEvent);
    if (R_FAILED(usbDsEndpoint_PostBufferAsync(ep, buf, size, &urb))) return X::Fail;
    u64 waited = 0;
    for (;;) {
        if (R_SUCCEEDED(eventWait(&ep->CompletionEvent, 500 * kMs))) break;
        waited += 500;
        bool stop = usbb::paused() || !usbConfigured();
        if (stop || (limitMs && waited >= limitMs)) {
            usbDsEndpoint_Cancel(ep);
            eventWait(&ep->CompletionEvent, 500 * kMs);
            eventClear(&ep->CompletionEvent);
            UsbDsReportData rd = {};
            if (R_SUCCEEDED(usbDsEndpoint_GetReportData(ep, &rd))) usbDsParseReportData(&rd, urb, nullptr, &done);
            if (!stop && done > 0) return X::Ok;
            return stop ? X::Stop : X::Fail;
        }
    }
    eventClear(&ep->CompletionEvent);
    UsbDsReportData rd = {};
    if (R_FAILED(usbDsEndpoint_GetReportData(ep, &rd)) || R_FAILED(usbDsParseReportData(&rd, urb, nullptr, &done))) return X::Fail;
    return X::Ok;
}

// Reads exactly one request frame into g_buf. Works whether the host sends the header
// and payload together or separately.
static X readFrame() {
    u32 mps = maxPacket();
    size_t have = 0, need = swbu::kHdr;
    bool parsed = false;
    while (have < need) {
        u32 want = u32(need - have);
        u32 chunk = ((want + mps - 1) / mps) * mps;
        u8* dst = g_buf + have;
        bool direct = (reinterpret_cast<uintptr_t>(dst) & 0xFFF) == 0 && have + chunk <= sizeof(g_buf);
        if (!direct) { dst = g_rx; if (chunk > sizeof(g_rx)) chunk = sizeof(g_rx); }
        u32 got = 0;
        X r = xfer(g_out, dst, chunk, got, have ? 10000 : 0);
        if (r != X::Ok) return r;
        if (got == 0) continue; // zero-length packet
        if (have + got > sizeof(g_buf)) return X::Fail;
        if (!direct) std::memcpy(g_buf + have, g_rx, got);
        have += got;
        if (!parsed && have >= swbu::kHdr) {
            swbu::Header h = swbu::parseHeader(g_buf);
            if (h.magic != swbu::kReqMagic || h.len > swbu::kMaxPayload) return X::Fail;
            need = swbu::kHdr + h.len;
            parsed = true;
        }
    }
    return have == need ? X::Ok : X::Fail;
}

static X writeFrame(size_t n) {
    u32 done = 0;
    X r = xfer(g_in, g_buf, u32(n), done, 10000);
    if (r != X::Ok) return r;
    if (done != n) return X::Fail;
    return X::Ok;
}

static bool smashProcess() {
    u64 pid = 0;
    if (R_FAILED(pmdmntInitialize())) return true;
    Result rc = pmdmntGetApplicationProcessId(&pid);
    pmdmntExit();
    if (R_FAILED(rc)) return !(R_MODULE(rc) == 15 && R_DESCRIPTION(rc) == 1);
    if (!pid) return false;
    u64 tid = 0;
    if (R_FAILED(pminfoInitialize())) return true;
    rc = pminfoGetProgramId(&tid, pid);
    pminfoExit();
    return R_FAILED(rc) || tid == kSmash;
}

static int64_t nowUnix() {
    u64 ts = 0;
    if (!g_time) return 0;
    Result rc = timeGetCurrentTime(TimeType_UserSystemClock, &ts);
    return R_SUCCEEDED(rc) ? int64_t(ts) : 0;
}

static bool readUsers(swbu::Users& out) {
    if (R_FAILED(accountInitialize(AccountServiceType_System))) return false;
    AccountUid uids[ACC_USER_LIST_SIZE] = {};
    s32 total = 0;
    bool ok = R_SUCCEEDED(accountListAllUsers(uids, ACC_USER_LIST_SIZE, &total));
    for (s32 i = 0; ok && i < total && i < ACC_USER_LIST_SIZE; ++i) {
        AccountProfile prof = {};
        if (R_FAILED(accountGetProfile(&prof, uids[i]))) { ok = false; break; }
        AccountProfileBase base = {};
        Result rc = accountProfileGet(&prof, nullptr, &base);
        accountProfileClose(&prof);
        if (R_FAILED(rc)) { ok = false; break; }
        std::string n = swbu::nickname(base.nickname, sizeof(base.nickname));
        if (!n.empty()) out.push_back({swbu::uidKey(uids[i].uid[0], uids[i].uid[1]), n});
    }
    accountExit();
    return ok;
}

int main(int, char**) {
    swbu::Handler h;
    u32 v = hosversionGet();
    char b[32];
    std::snprintf(b, sizeof b, "%u.%u.%u", unsigned(HOSVER_MAJOR(v)), unsigned(HOSVER_MINOR(v)), unsigned(HOSVER_MICRO(v)));
    h.pf.fw = b;
    if (R_SUCCEEDED(splInitialize())) {
        u64 a = 0;
        if (R_SUCCEEDED(splGetConfig(static_cast<SplConfigItem>(65000), &a)) && a) {
            std::snprintf(b, sizeof b, "%u.%u.%u", unsigned((a >> 56) & 0xFF), unsigned((a >> 48) & 0xFF), unsigned((a >> 40) & 0xFF));
            h.pf.ams = b;
        }
        splExit();
    }
    h.pf.smashProcess = smashProcess;
    h.pf.now = nowUnix;
    h.pf.users = readUsers;
    h.pf.commit = []() { fsdevCommitDevice("sdmc"); };

    swbu::Bridge br;
    br.open = usbOpen; br.close = usbClose; br.configured = usbConfigured;
    br.lost = usbLost; br.failReason = usbFailReason; br.sysDvr = sysDvrRunning;

    svcSleepThread(3000 * kMs); // let boot settle before claiming USB
    for (;;) {
        if (!br.tick() || !usbConfigured()) { svcSleepThread(500 * kMs); continue; }
        X r = readFrame();
        if (r == X::Ok) {
            size_t n = h.handle(g_buf, sizeof(g_buf));
            r = n ? writeFrame(n) : X::Fail;
        }
        if (r == X::Fail) { br.drop(); svcSleepThread(500 * kMs); }
    }
    return 0;
}
