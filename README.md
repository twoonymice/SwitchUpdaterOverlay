# SwitchUpdaterOverlay

Companion overlay for [Switch Mods Auto-Updater](https://github.com/twoonymice/SwitchModsAutoUpdater), versioned independently so app releases don't trigger overlay update prompts.

- `switch/.overlays/SwitchUpdater.ovl` — Home Menu overlay (1.6.0)
- `hud/libswitch_updater_hud.nro` — optional Smash in-game HUD plugin (v1.4.0)
- `atmosphere/contents/0100000000005755/` — SwitchUpdater USB Bridge sysmodule (1.0.0)
- `src/` — overlay source (`src/usb-bridge/` for the USB Bridge)
- `version.json` — current ovl/hud versions; the app checks this file for updates

Releases here only happen when the overlay or HUD itself changes.

## SwitchUpdater.ovl 1.6.0
- **Prelude / Nextendo toggle:** shows Not installed when Prelude is missing; otherwise switches between Nextendo and Nintendo modes using Prelude's own files, blocks while Smash is running, and asks to reboot into Atmosphère.
- **Starter Kit and Smasher's Kit:** Essentials and Optional installers matching Switch Mods Auto-Updater 2.0.0. Downloads stream to the SD card.
- **ARCropolis workspace switcher:** switches the active workspace in `/ultimate/arcropolis/config/`, labeled with each Switch user's nickname (or User 1, User 2, ...). Nicknames are synced to `/ultimate/autoupdater/user_names.json`.
- **Mod Profile:** reads and writes `/config/switch_updater/profiles.json` in the Switch Mods Auto-Updater 1.9.0 / 2.0.0 format.
- **USB Bridge:** companion sysmodule `0100000000005755` for file access over USB. The Switch tab shows its status and can pause it or change whether it starts at boot. See `src/usb-bridge/PROTOCOL.md`.

## Disclaimer

SwitchUpdater Overlay is an independent, community-made open-source tool and is not affiliated with, endorsed by, or sponsored by Nintendo, Bandai Namco, Sora Ltd., or any emulator, mod, or homebrew team (including Atmosphère, Hekate, ARCropolis, GameBanana, Nextendo, Ryujinx, Citron, Eden, Yuzu, or Sudachi). All trademarks belong to their respective owners; this project distributes no copyrighted game files, console keys, or Nintendo firmware.
