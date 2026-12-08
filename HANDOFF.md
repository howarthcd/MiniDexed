# MiniDexed on Tonivo hardware: handoff

Branch `development` of the fork `howarthcd/MiniDexed`. Started 8 Dec 2026. Keep this file current.
Usage, wiring, gestures and the update scheme are in [tonivo/README.md](tonivo/README.md).

## Goal and owner's requirements
- Run MiniDexed on the `tonivo-rp` hardware, **same GPIO mapping**, backlight switched.
- Screen output for the 4.0 inch panel, **landscape**.
- No rotary encoder: a **touch strip across the bottom** that reacts to swipe left / right.
- A **stub firmware** on the SD card, then updates over **WiFi** like tonivo, **same IP 192.168.1.250**.
- Bring over relevant Circle patches; document as you go; this handoff in the project root; push to `development`.

## State: builds, never run on hardware
- `./tonivo/build.sh --libs` from scratch produces `build/minidexed.img` (3.4 MB), `build/stub.img` (1.0 MB) and `build/sdcard`.
- Tested on the PC only: gesture logic (`test/swipegesture_test.cpp`), `deploy.sh` against a mock Pi.
- **Not tested at all:** display, touch, backlight, I2S sound, WiFi, the stub's chain boot, the watchdog fallback.
- The SD card has not been written. The Pi currently still runs tonivo-rp.

## Start here (stopped 8 Dec 2026: no SD card available)

All work is committed and pushed. Nothing is waiting except hardware testing. The next step needs a card in the PC.

1. **Build** (if `build/sdcard` is gone or the source changed): `./tonivo/build.sh` in Git Bash. `--libs` is only
   needed after a fresh clone or a change of build options.
2. **Card:** ask the owner to insert one and say which drive. A spare is safer: tonivo's own card would have its
   `kernel8.img` replaced by the stub. It must be MBR FAT32. Formatting erases it, so ask first
   (`../tonivo-rp/scripts/format-sd.ps1 -Drive X:`, Administrator).
3. **Write:** copy the *contents* of `build/sdcard` to the card's root (tonivo's `write-sd.bat` copies tonivo's own
   build, so do not use it). Then flush (`Write-VolumeCache X`), eject, and say it is safe to remove.
4. **Boot the Pi** with the card: expect "MiniDexed update stub" on the screen after a few seconds, then
   `./tonivo/deploy.sh status` should answer `stub build ...`.
5. `./tonivo/deploy.sh`, check screen, swipes, sound and the MIDI keyboard; then `./tonivo/deploy.sh install`.

If nothing appears: the card's `BOOT.LOG` records what the stub did. Putting tonivo's card back restores the piano.

## Check first on hardware
- Touch accuracy and swipe direction. The built-in calibration is tonivo's 320 x 240 one stretched; if the strip is
  off, run tonivo's calibration (`/page?n=3`) and keep the `TOUCH480.CAL` it writes.
- Screen the right way up (else `TFTRotate180=1`).
- That the chain boot starts MiniDexed's secondary cores (the stub bypasses Circle's multi-core refusal,
  `tonivo/stub/chainboot_single.cpp`). If it does not, `deploy.sh` reports a revert.
- Whether menu redraws or touch polling disturb audio or MIDI timing (drawn one character per main-loop pass).

## Design notes
- `src/tfttouchdevice.*`: a Circle `CCharDevice`, so MiniDexed's menu code is unchanged; 20 x 2 characters of
  24 x 64 pixels, strip from y = 208. `src/swipegesture.*` holds the gesture rules (no hardware).
- `src/bootinfo.*`, `src/bootguard.*`, `src/net/updateweb.*`, `tonivo/stub/`: the update scheme.
- Hardware settings: `hwconfig/tonivo-rp.override` (new keys are in `src/minidexed.ini`, off by default).

## Circle patches
Only `circle-usb-hub-polling` is carried (`tonivo/patches`): it fixes keyboard hot-plug on the Pi 3 and is used when
building with `TONIVO=1`. tonivo's other three patches are USB hang diagnostics and were left out. tonivo's USB
hot-plug hang guard (in its kernel, not a patch) is not ported either.

## Lessons from building on Windows
- Fetch submodules with `core.autocrlf=false`.
- newlib does not build with the native Windows `make` without the workarounds in `tonivo/build.sh`
  (Windows-style paths, 8.3 shell path, no quotes in `Config.mk`, response files in `tonivo/newlib-windows.mk`).
- Building leaves `circle-stdlib` showing as modified (checked out at v17.2 by `submod.sh`): do not commit it.

## Open items
- Optional look of a real LCD (backlight colour, dot-matrix font): raised with the owner, not asked for yet.
- No voice banks or performances on the card (see `getsysex.sh`); the stub only writes files in the card's root.
- The update server has no password (trusted LAN only), as in tonivo.
