# SwitchUpdater USB Bridge 1.0.0

Title ID `0100000000005755`.

## USB identity
- VID `0x057E`, PID `0x3010`
- Interface class `0xFF`, subclass `0x53`, protocol `0x55`, string `SwitchUpdater USB Bridge`
- Bulk OUT `0x01` and bulk IN `0x81`: 64 bytes at full speed, 512 at high speed, 1024 at SuperSpeed

### Windows driver
Horizon's `usb:ds` assigns string descriptor indexes itself, so the Microsoft OS 1.0 string at index `0xEE` cannot be created. Microsoft OS 2.0 needs a device-recipient vendor control request, and no known `usb:ds` homebrew answers one, so this build does not advertise MS OS descriptors.
Windows therefore needs WinUSB bound to `USB\VID_057E&PID_3010` once (for example with Zadig or a signed INF). If an INF is used, set `DeviceInterfaceGUIDs` to `{8E7A4C10-571C-4B8F-9A2E-6F31B02D1600}`. The host should find the device by VID/PID and check the interface class, subclass and protocol.

## Framing
All integers are little-endian. One request is outstanding at a time.

| Offset | Request | Response |
| --- | --- | --- |
| 0 | u32 magic `0x55425753` ("SWBU") | u32 magic `0x52425753` ("SWBR") |
| 4 | u16 version = 1 | u16 version = 1 |
| 6 | u16 cmd | u16 status |
| 8 | u32 seq | u32 seq (echoed) |
| 12 | u32 payload_len | u32 payload_len |

The payload follows the header. The host may send a request as one transfer or split it.
The device sends each response as one transfer with no zero-length packet. Read one max-size packet to get the header, then read the rest of the payload rounded up to a multiple of the max packet size.

Status: 0 OK, 1 ERR_IO, 2 ERR_NOT_FOUND, 3 ERR_SMASH_RUNNING, 4 ERR_PAUSED, 5 ERR_BAD_ARG, 6 ERR_UNSUPPORTED. Error responses have no payload.

## Commands
Paths are UTF-8, relative to the SD root, use `/`, and are at most 512 bytes. An empty path means the SD root for LIST_DIR and STAT.

- `0x0001 PING`: no payload. Returns `{"proto":1,"ovl":"1.6.0","sysmod":"1.0.0","fw":"...","ams":"...","smash_running":bool,"paused":bool}`.
- `0x0002 GET_USERS`: no payload. Returns `{"<decimal uid0>/<decimal uid1>":"<nickname>"}` and updates `ultimate/autoupdater/user_names.json` when it changed.
- `0x0010 LIST_DIR`: path. Returns lines `D|<size>|<mtime>|<name>` or `F|<size>|<mtime>|<name>`. mtime is Unix seconds (0 for directories).
- `0x0011 STAT`: path. Returns `D|<size>|<mtime>` or `F|<size>|<mtime>`.
- `0x0012 READ_FILE`: u64 offset, u32 max_len, u16 path_len, path. Returns u64 total_size followed by up to 256 KB.
- `0x0013 WRITE_FILE`: u64 offset, u8 flags, u8 reserved, u16 path_len, path, up to 256 KB of data. bit0 starts a new file at offset 0. bit1 finishes it. Data is staged in `<path>.swbu-part` and replaces `<path>` only when bit1 is sent. Later chunks omit bit0.
- `0x0014 MKDIR`: path, created recursively.
- `0x0015 DELETE`: path of a file or directory, removed recursively.

## Guards
- WRITE_FILE, MKDIR and DELETE return ERR_SMASH_RUNNING while Smash is running or its heartbeat is active.
- Traversal, absolute paths and emuMMC are refused.
- Personal configs (hekate_ipl.ini, exosphere.ini, ftpsrv config, atmosphere/config, atmosphere/hosts, bootloader/ini), keys and the Nintendo folder cannot be written or deleted. Keys, ftpsrv config and the Nintendo folder cannot be read.
- DELETE also refuses top-level entries and core system folders.

## Pause and status
- `config/switch_updater/usb_bridge_paused`: while present, `usb:ds` is fully closed.
- `config/switch_updater/usb_bridge_status.txt`: `connected`, `standby` or `paused`, written only on changes.
- USB collision alert: the status file keeps the state on line 1 and adds `conflict=0|1`, `conflict_reason=...` and `sys_dvr=0|1`.
  - `conflict=1` after 2 failed `usb:ds` claims in a row (reasons `usb_ds_init_failed_0x...`, `usb_ds_register_failed_0x...`, `usb_ds_enable_failed_0x...`, `usb_ds_setup_failed_0x...`), or right away when `usbDsGetState` fails while the bridge holds `usb:ds` (`usb_ds_preempted`). If the sys-dvr process (`0100000000000D50`) is present at that moment, the reason is `sys_dvr`.
  - Cleared (`conflict=0`) when the bridge claims `usb:ds` again, when a host configures it, or while paused.
  - sys-dvr running by itself is only recorded in `sys_dvr`; it is not a conflict, because sys-dvr is a boot sysmodule that only uses USB while streaming.
  - SwitchUpdater.ovl shows the warning banner and `Pause USB Bridge Now` only when the bridge is installed, running, not paused, and `conflict=1`.

## Tests
`g++ -std=c++17 -Isrc/usb-bridge/source -Isrc/source tests/test_usb.cpp -o test_usb && ./test_usb`
