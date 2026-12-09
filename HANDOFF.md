# MiniDexed on Tonivo hardware: handoff

Branch `development` of the fork `howarthcd/MiniDexed`. Started 8 Dec 2026. Keep this file current.
Usage, wiring, gestures and the update scheme are in [tonivo/README.md](tonivo/README.md).

## Goal and owner's requirements
- Run MiniDexed on the `tonivo-rp` hardware, **same GPIO mapping**, backlight switched.
- Screen output for the 4.0 inch panel, **landscape**.
- No rotary encoder: a **touch strip across the bottom** that reacts to swipe left / right.
- A **stub firmware** on the SD card, then updates over **WiFi** like tonivo, **same IP 192.168.1.250**.
- Bring over relevant Circle patches; document as you go; this handoff in the project root; push to `development`.

## State: running on the Pi (9 Dec 2026)
- SD card written, stub answers at 192.168.1.250, MiniDexed trial-booted, then installed to the card (`deploy.sh install`)
  and confirmed on 3 of 3 repeat reboots. Owner reports the screen, swipes, sound and MIDI keyboard work.
- `src/performance.ini` now enables TG1 only (Omni); TG2 to TG8 have MIDI channel off. Sent with `deploy.sh file`.
- One boot after the config upload failed ("minidexed.img failed to start") and needed a power cycle
  (`deploy.sh recover`, Tapo plug); not reproduced. Watch for it.
- Touch zones (as installed on 9 Dec): bottom strip (from y = 256) swipes only; tap / double tap / hold above it. Web page at
  `http://192.168.1.250/` (see tonivo/README.md), `deploy.sh screen` takes screenshots. Installed 9 Dec 2026, build 18:31:46.
- Seen 4 times: the first start straight after the stub wrote to the card (config upload, trial after a stub session, install)
  failed ("failed to start", Pi stays in the stub); `./tonivo/deploy.sh reboot` or a power cycle then worked. Cause unknown;
  the stub (19:05 build) now retries once after a reset before it stays (`BootRetry`); that path has not been seen to fire yet.
- FTP (`NetworkFTPEnabled=1`) logs in but a listing or upload resets the Pi: do not use. Voice banks go through the stub:
  `deploy.sh voices F.syx` (files are numbered from 000001 = bank 0; the stub keeps one file per number),
  `deploy.sh voices-delete N.syx`. On the card now: ROM1A to ROM4B as 000001 to 000008.
- Owner saw voice Prev / Next sometimes not step (highlight shown, no change). Likely cause: one noisy XPT2046 reading
  past the 12 px slop (often at the lift) cancelled the tap. Fixed in `src/touchui.cpp` (settled anchor, 3 readings in a
  row to count as moved, lift grace, outlier drop, steppers act on the settled press) and `tfttouchdevice.cpp` (pen-up
  counts double: 16 ms lift). PC tests feed noisy streams. Not yet confirmed with a finger. The voice step path itself
  (menu -> SetTGParameter -> ProgramChange -> loadVoiceParameters) is synchronous, with no busy flag or lock.
- Touch redesign (9 Dec 2026, uncommitted, RAM trial only, not installed): the bottom strip, hint row and tap-anywhere /
  double-tap / hold gestures are gone. Touch now works on the controls drawn (`src/touchui.*`): back and home buttons, a
  tappable TG badge, rows (tap only, no drag scroll), Back and Home side by side at the left with a dead gap, a wide scroller column (56 px, 48 on 240), - / + (hold repeats), the bar, segments, OK, an `< OP / Bank / Cursor >` stepper,
  voice Prev / Next and a swipe on the voice name. Table in tonivo/README.md. Checked on the Pi in portrait (320 x 480)
  and landscape (480 x 320, forced for one trial only) by injected touches and frame-buffer screenshots; not yet by a
  finger or by eye on the glass, and not turned 180 degrees.
- Testing: `/api/tap?x=&y=&dx=&dy=&ms=` injects a touch (tap, hold: ms=700, drag: dx/dy), `/api/touch?p=x,y,x,y,...&ms=`
  a path; `deploy.sh screen` shows the result.
- Not yet checked: WiFi password-less update from a cold start, long-run audio stability.

## Check first on hardware
- Touch accuracy and swipe direction. The built-in calibration is tonivo's 320 x 240 one stretched; if the strip is
  off, run tonivo's calibration (`/page?n=3`) and keep the `TOUCH480.CAL` it writes.
- Screen the right way up (else `TFTRotate180=1`).
- That the chain boot starts MiniDexed's secondary cores (the stub bypasses Circle's multi-core refusal,
  `tonivo/stub/chainboot_single.cpp`). If it does not, `deploy.sh` reports a revert.
- Whether menu redraws or touch polling disturb audio or MIDI timing (drawn one character per main-loop pass).

## Design notes
- `src/tfttouchdevice.*`: still a Circle `CCharDevice` (other displays unchanged), but it draws a graphic UI
  (`src/uirender.*`, hardware-free, previewed by `test/ui_preview.py`) from `TUIScreen` (`src/uiscreen.h`), which
  `CUIMenu::Describe` fills in at every `DisplayWrite`. Sends only changed rectangles (at most 2048 px per main-loop pass).
  Panel, orientation: `TFTPanel`, `TFTPortrait`, `TFTRotate180`. Clock: `src/clock.*` (from tonivo-rp). Trial of 9 Dec
  (UI redesign, uncommitted): landscape and portrait checked by screenshots; portrait not seen on the glass, touch in
  portrait (calibration rotation) not tried by hand. `src/touchui.*` turns touches on the zones `CUIRender` lists
  (`TUILayout`) into the encoder's events (no hardware; `test/touchui_test.cpp`); `src/swipegesture.*` is now only
  the event names and the old strip rules. `Describe` also says what the touch screen may offer (back, home, how the TG
  badge cycles, OK, the press-and-step label).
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
