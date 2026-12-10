# MiniDexed on Tonivo hardware: handoff

Branch `development` of the fork `howarthcd/MiniDexed`. Started 8 Dec 2026. Keep this file current.
Usage, wiring, touch controls and the update scheme are in [tonivo/README.md](tonivo/README.md).

## Goal and owner's requirements
- Run MiniDexed on the `tonivo-rp` hardware, **same GPIO mapping**, backlight switched, on the 4.0 inch panel.
- A **stub firmware** on the SD card, then updates over **WiFi** like tonivo, **same IP 192.168.1.250**.
- Bring over relevant Circle patches; document as you go; this handoff in the project root; push to `development`.
- No rotary encoder: touch. The first brief (landscape, a swipe strip) has since changed: the owner uses **portrait**,
  direct touch on what is drawn, and **up / down buttons** instead of swiping (resistive panel, not good at swipes).
- **Only TG1 enabled.** Clock and WiFi symbol always top right, TG badge under them. Steps of 1.

## State: end of 10 Dec 2026
- **Installed on the card:** MiniDexed build 10 Dec 2026 12:30:55 (code = `b468998`; later commits change only
  documents and `src/performance.ini`). The previous build (12:20:05, same without the core sleeping and temperature
  readout) is `minidexed.bak` (`./tonivo/deploy.sh rollback`).
- **Stub on the Pi:** the 9 Dec 19:05 build. The stub *source* has changed since (display code) but is **not
  deployed** (`./tonivo/deploy.sh stub` when wanted).
- **Settings on the card** (rewritten 10 Dec, so default + override apart from the following): `TFTPortrait=1`,
  `LongPressTimeout=700`, `TFTListSwipe=0`; `performance.ini` = `src/performance.ini` (TG1 only, centred, no detune;
  reverb at the heavy default, send 99 and level 99).
- **Owner's last word:** the cooler build "seems fine on one TG".

## What was done on 10 Dec
- **Splash:** the landscape `SPLASH.RAW` has the same byte count as a portrait picture and showed corrupted; portrait
  now uses only `splash_320x480.raw` (on the card, owner confirmed fine). Make them with `tonivo/draw_dx7.py` +
  `tonivo/make_splash.py`.
- **Lists:** a swipe on a row, however short, no longer selects it. A long list has up / down buttons (72 px column,
  hold repeats, stops at the ends). The swipe scroller is **kept on purpose** (107 px): `TFTListSwipe=1`, or "long
  lists" on the web page. The voice name can still be swiped.
- **Steps:** volume, pan and master volume went by 8 (stock MiniDexed); now 1. A held - / + goes 1, then 2, then 5,
  after 700 ms; a lift counts after 40 ms. Master volume is rounded when read back, or a step of 1 sticks.
- **Heat:** the Pi runs at 600 MHz (Circle's low clock; no `fast=true`). Settled 56 °C with every core spinning,
  51 °C with cores 2 and 3 sleeping until core 1 sends an event. Napping cores 0 and 1 too gave 50 °C: not worth it,
  left out. The web page and `/api/state` show temperature, MHz and late sound refills (1 at start-up is normal).
  Not tried with TG3 to TG8 playing (they render on the sleeping cores).
- **Reported "dreadful latency" was TG1's pan**, not code. The stock `performance.ini` has `Pan1=0` (hard left, a
  stereo pair with TG2), so with TG1 alone the dry note came from one side and the other had only the slow reverb. It
  came back at every restart and affected every voice and build. If lag is reported again, check pan and reverb first.

## Known problems and not verified
- The Pi dropped off the network once on build 12:20:05 (cause unknown; power cycled with `deploy.sh recover`).
- The first start after the stub wrote to the card sometimes fails ("failed to start", Pi stays in the stub);
  `deploy.sh reboot`, a retry or `deploy.sh recover` works. The stub retries once by itself (`BootRetry`; never seen
  to fire). RAM trials are not covered.
- FTP (`NetworkFTPEnabled=1`) logs in but a listing or upload resets the Pi: do not use it.
- Stray pixels were once seen on the glass but not in a screenshot: probably the SPI link; not confirmed.
- Not confirmed by the owner's finger: voice Prev / Next stepping reliably, the new step and repeat behaviour.
- Not verified: 180 degree rotation, landscape and the 320 x 240 panel on the glass, long-run stability.

## Working with the Pi
- `./tonivo/build.sh`, then `./tonivo/deploy.sh [image]` runs it from RAM (card unchanged; power off and on goes
  back), then `./tonivo/deploy.sh install [image]` puts that same image on the card.
- **Tell the owner before anything that restarts the Pi.** `deploy.sh log` also restarts it and leaves it in the
  stub, which makes no sound.
- `build.sh` empties `build/`, and a failed build can leave an older `build/minidexed.img`: check it succeeded.
  After deleting a header, remove the `src/*.d` files that name it.
- UI tests: `/api/tap?x=&y=&dx=&dy=&ms=` injects a touch (ms=700 holds), `/api/touch?p=x,y,...&ms=` a path,
  `deploy.sh screen` saves what was sent to the panel, `/api/set?tg=0&p=ch|vol|pan|bank|prog&v=` sets a TG without
  saving. PC: `test/touchui_test.cpp`, `test/swipegesture_test.cpp`, `python -I test/ui_preview.py <dir>`.
- Voice banks on the card (`sysex/voice`): ROM1A to ROM4B = 000001 to 000008, Yamaha VRC101b to VRC112b = 000009 to
  000031 (from yamahablackboxes.com as in `getsysex.sh`; not in the repo). Files are numbered from 1 = bank 0.
  `deploy.sh voices F.syx` adds, `deploy.sh voices-delete N.syx` removes (one file per number).

## Design notes
- `src/tfttouchdevice.*`: still a Circle `CCharDevice` (other displays unchanged), drawing a graphic UI
  (`src/uirender.*`, hardware-free) from `TUIScreen` (`src/uiscreen.h`), which `CUIMenu::Describe` fills in at every
  `DisplayWrite`. Layout follows panel size and orientation (`TFTPanel`, `TFTPortrait`, `TFTRotate180`). Only changed
  rectangles are sent (at most 2048 px per main-loop pass), then a full resend repairs stray pixels.
- `src/touchui.*` turns touches on the zones `CUIRender` lists (`TUILayout`) into the encoder's events;
  `src/swipegesture.*` is now only the event names and the old strip rules.
- Dark DX7 colours, Barlow Semi Condensed (OFL, `tonivo/fonts/`), clock by NTP (`NTPServer`, `ClockTimeZone`,
  `TZ.TXT`; `src/clock.*` from tonivo-rp).
- `src/bootinfo.*`, `src/bootguard.*`, `src/net/updateweb.*`, `tonivo/stub/`: the update scheme. The stub bypasses
  Circle's multi-core refusal (`tonivo/stub/chainboot_single.cpp`).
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
- Reverb is heavy by default: the owner was offered less, no answer yet.
- Optional look of a real LCD (backlight colour, dot-matrix font): raised with the owner, not asked for.
- Only the ROM and VRC voice banks are on the card; no extra performances. The stub writes voice files via `/voice`,
  other files only in the card's root.
- The update server has no password (trusted LAN only), as in tonivo.
