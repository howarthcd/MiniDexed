# MiniDexed on Tonivo hardware: handoff

Branch `development` of the fork `howarthcd/MiniDexed`. Started 8 Dec 2026. Keep this file current.
Usage, wiring, gestures and the update scheme are in [tonivo/README.md](tonivo/README.md).

## Goal and owner's requirements
- Run MiniDexed on the `tonivo-rp` hardware, **same GPIO mapping**, backlight switched.
- Screen output for the 4.0 inch panel, **landscape**.
- No rotary encoder: a **touch strip across the bottom** that reacts to swipe left / right.
- A **stub firmware** on the SD card, then updates over **WiFi** like tonivo, **same IP 192.168.1.250**.
- Bring over relevant Circle patches; document as you go; this handoff in the project root; push to `development`.

## State: running on the Pi (10 Dec 2026)
- **Installed on the card:** MiniDexed build 10 Dec 2026 12:20:05 (steps of 1; **rolled back** from the sleeping-cores build 12:30:55, see Heat). The other build may be kept as
  `minidexed.bak` on the card (`./tonivo/deploy.sh rollback`). The stub on the Pi is the 9 Dec 19:05 build; the stub
  *source* has since changed for the new display code but is **not deployed** (`./tonivo/deploy.sh stub` when wanted).
- **Settings on the card:** `TFTPortrait=1` (portrait 320 x 480; the web page at `http://192.168.1.250/` has an Orientation
  chooser that saves and restarts), TG1 only in `performance.ini` (TG2 to TG8 MIDI off).
- **UI (src/uirender.*, uifonts.*, uiscreen.h, touchui.*):** dark DX7 colours (warm black, teal, red LED voice number, grey LCD
  voice name), Barlow Semi Condensed (OFL, `tonivo/fonts/`), header with Back and Home side by side at the left (28 px gap),
  WiFi and clock at the top right, TG badge under them in portrait (NTP, `NTPServer`, `ClockTimeZone`, `TZ.TXT`). Layout is computed from panel size and orientation
  (MSP4021 480 x 320, MSP2807 320 x240 via `TFTPanel`). Touch acts on what is drawn: tap a row, wide scroller column,
  - / + (hold repeats), slider, voice Prev / Next, TG badge cycles the tone generator. Table in tonivo/README.md.
  A full resend follows every screen change (repairs stray pixels). Preview tool: `python -I test/ui_preview.py <dir>`.
- **Settings reset (10 Dec):** at the owner's request (latency suspicion: effects), `performance.ini` (repo default:
  TG1 only, reverb and compressor on) and `minidexed.ini` (default + `tonivo-rp.override`, `TFTPortrait=1`) were
  rewritten on the card. The Pi had also dropped off the network on 12:20:05 once (cause unknown; power cycled with
  `deploy.sh recover`). `deploy.sh log` leaves the Pi in the silent stub: do not run it while the owner is playing.
- **Latency, unresolved (10 Dec):** key-to-sound lag, all voices. Not cured by: rollback to 12:20, a cold power cycle,
  default settings, or `f62e830` (9 Dec code, rebuilt, run from RAM). So the app code is unlikely. Not yet checked:
  how the keyboard is connected (USB or network MIDI), what the DAC output feeds, power supply, constant or varying lag.
- **Voice banks on the card (`sysex/voice`):** ROM1A to ROM4B = 000001 to 000008, Yamaha VRC101b to VRC112b = 000009 to
  000031 (31 banks; downloaded from yamahablackboxes.com as in `getsysex.sh`; not in the repo). Files are numbered from
  1 = bank 0. Add with `deploy.sh voices F.syx`, remove with `deploy.sh voices-delete N.syx` (the stub keeps one file per number).
- **Splash:** the card has `SPLASH.RAW` (drawn DX7, 480 x 320, landscape only) and `splash_320x480.raw` (portrait;
  the owner has seen it and it looks fine). Make them with `tonivo/draw_dx7.py` + `tonivo/make_splash.py`.
- **Known problems:**
  - The first start right after the stub wrote to the card sometimes fails ("failed to start", Pi stays in the stub);
    `deploy.sh reboot`, a retry or `deploy.sh recover` (Tapo plug) works. The stub now retries once by itself (`BootRetry`);
    that path has never been seen to fire. RAM trials are not covered by the retry.
  - FTP (`NetworkFTPEnabled=1`) logs in but a listing or upload resets the Pi: do not use it.
  - The owner once saw stray pixels on the glass that were not in the screenshot (screenshots are a copy of what was sent):
    probably the SPI link; the refresh pass was the answer; not confirmed.
  - Voice Prev / Next sometimes did not step: noisy XPT2046 readings cancelled the tap. Fixed in `src/touchui.cpp` and
    `tfttouchdevice.cpp`; not yet confirmed with a finger.
- **Not verified:** a real finger on the new touch UI, 180 degree rotation, landscape and the small panel on the glass
  (landscape was driven with injected touches for one trial), audio / MIDI timing with the new drawing, long-run stability.
- **Testing:** `/api/tap?x=&y=&dx=&dy=&ms=` injects a touch (ms=700 hold), `/api/touch?p=x,y,x,y,...&ms=` a path,
  `./tonivo/deploy.sh screen` takes a screenshot (what was sent, not the glass), `/api/state` shows the TGs.
  Gesture and touch tests: `g++ -Isrc test/swipegesture_test.cpp src/swipegesture.cpp` and `test/touchui_test.cpp`.

- **Accidental TG selection (owner's report, 10 Dec):** a short swipe inside a row counted as a tap; now any movement
  beyond 1.5 x the slop cancels it. That was not enough, so the swipe (scroller) column is now a third of the short
  side (107 px of 320, the same in either orientation), as the owner asked.
- **Up / down buttons (10 Dec):** the owner found the swipe clunky; the column is now two buttons (hold repeats). The
  swipe scroller is **kept on purpose**: `TFTListSwipe=1` or "long lists" on the web page (saves and restarts). The
  button column is 72 px (the owner did not want it as wide as the swipe's third); the swipe's stays 107 px.
- **Not yet confirmed by the owner:** the up / down buttons and the new header on the glass.

- **Steps (10 Dec):** volume, pan and master volume stepped by 8 (stock MiniDexed); now 1, with - / + speeding up
  while held, a 700 ms hold before repeating, and a 40 ms lift debounce. Not yet confirmed by the owner's finger.

- **Heat (10 Dec):** 600 MHz (Circle's low clock; no `fast=true`). Settled SoC temperature 56 °C with every core
  spinning; 51 °C once cores 2 and 3 sleep (WFE, woken by SEV from core 1). Also napping cores 0 and 1 on the timer's
  event stream measured 50 °C, no real gain, so it was left out. The web page and `/api/state` now show temperature,
  MHz and late sound refills (1 at start-up is normal). **The owner reported dreadful key-to-sound latency on the
  sleeping build (10 Dec 12:30:55)**, with the late refill count not rising. Rolled back to 12:20:05 for the owner to
  compare. The source on `development` (`b468998`) still has the sleeping: revert it if the lag goes away.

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
  Panel, orientation: `TFTPanel`, `TFTPortrait`, `TFTRotate180`. Clock: `src/clock.*` (from tonivo-rp). Committed
  9 Dec (`f62e830`): landscape and portrait checked by screenshots; touch in portrait (calibration rotation) not tried
  by hand. `src/touchui.*` turns touches on the zones `CUIRender` lists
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
- Only the ROM and VRC voice banks are on the card (see `getsysex.sh` for more); no extra performances. The stub writes
  voice files via `/voice`, other files only in the card's root.
- The update server has no password (trusted LAN only), as in tonivo.
