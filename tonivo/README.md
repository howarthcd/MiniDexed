# MiniDexed on the Tonivo hardware

Raspberry Pi 3 B, MSP4021 (4.0 inch ILI9488, 480 x 320, XPT2046 touch), ES9023 I2S DAC, USB MIDI keyboard.
The same wiring as [tonivo-rp](https://github.com/howarthcd/tonivo-rp), unchanged.

## Wiring (SoC GPIO, header pin)

| Signal | GPIO (pin) | Signal | GPIO (pin) |
|---|---|---|---|
| Display CS | 8 (24) | Touch T_CS | 7 (26) |
| SCK / T_CLK | 11 (23) | Touch T_IRQ | 17 (11) |
| MOSI / T_DIN | 10 (19) | Touch T_DO (MISO) | 9 (21) |
| DC | 24 (18) | Display SDO | 23 (16), not used by MiniDexed |
| RESET | 25 (22) | Backlight | 22 (15), low = on, through the PNP |
| DAC BCK | 18 (12) | DAC LRCK | 19 (35) |
| DAC DATA | 21 (40) | MIDI serial in/out | 15 / 14 (10 / 8) |

The backlight stays off until the first picture is drawn, and goes off at a reset.

## The screen and the touch zones

A dark theme with one accent colour, drawn by `src/uirender.*` from the parts the menu describes (`CUIMenu::Describe`):
a header (Back, a dead gap, Home at the left; clock and WiFi symbol always at the top right; breadcrumb and tone
generator badge, which in portrait have a second line under them, so the buttons' row has room), then a list with up and down buttons, a value with its bar or choices and - / + buttons, the voice (bank:voice,
bank name, voice name on a grey LCD) with Prev / Next, or a message. The layout follows the screen's size: 480 x 320 or
320 x 240, landscape or portrait. Font: Barlow Semi Condensed (SIL OFL, `tonivo/fonts`), built into `src/uifonts.*` by
`python tonivo/make_fonts.py`. Preview on a PC (g++, Pillow): `python test/ui_preview.py [folder]` renders every layout at
every size, some with a control pressed, and each again with its touch zones outlined (`*-zones.png`).

Touch works on what is drawn (`src/touchui.*`; the renderer lists each control's rectangle). Controls are at least about
9 mm (48 px on 320-high panels, 40 px on 240); a control is drawn lit while pressed. The panel's readings are noisy, so
the control is chosen from the median of the first three readings, a touch counts as moved only after three readings in
a row outside, a move in the last two readings before the lift is ignored, and a single reading that jumps far is
dropped. Buttons act when the finger lifts while still on them; the steppers (- / +, Prev / Next, `< OP >`) act as
soon as the press settles (about 24 ms) and repeat when held (`LongPressTimeout`, 700 ms here); a held - / + on a
wide range goes by 1, then 2, then 5. A lift counts after 40 ms, so a momentary loss of contact does not make one
press two. The control where a touch settles keeps it to the end: a swipe on a row is no tap, even a
short one that ends inside the row (a drag on the rows does nothing), and the bar keeps following the finger wherever it goes, without
touching anything else. Rows end a gutter before the buttons' column (`TFTListSwipe=1`, or "long lists" on
the web page, brings back the swipe scroller, a third of the short side wide); no two controls overlap and the header's
buttons are at least 24 px apart (20 on the 240 panel); the PC test checks both at all four sizes. Everything becomes the encoder's events, so the menu works as before.

| Where | Gesture | Does | Encoder equivalent |
|---|---|---|---|
| Back button (header, far left, the wider one) | Tap | back | long press |
| Home button (after a 28 px dead gap, 20 on 240) | Tap | main menu | double click |
| TG badge (teal = can change) | Tap | next tone generator (wraps) | press and turn / back, turn, click |
| List row | Tap | select that item (steps to it, then click) | turn, click |
| Up / down buttons (a long list's right-hand column, 72 px; 54 on 240) | Tap / hold | selection one up or down / repeats (stops at the ends) | turn |
| - / + buttons | Tap / hold | one step / repeat (after `LongPressTimeout`) | turn |
| Bar | Touch or drag | the value under the finger (a few steps per poll) | turn |
| Choices (segments) | Tap | that choice | turn |
| OK (load, save, delete, bank) | Tap | select | click |
| `< OP1 >`, `< Bank 1 >`, `< Cursor >` | Tap / hold | operator, performance bank, cursor | press and turn |
| Voice: Prev / Next | Tap / hold | previous / next voice (repeats) | turn |
| Voice name (LCD) | Swipe left / right | next / previous, one per `TouchSwipePixels` (at least 48 px) | turn |

Settings in `minidexed.ini` (`hwconfig/tonivo-rp.override` has the hardware's values): `TouchSwipePixels` (the voice
swipe), `LongPressTimeout` (hold to repeat), `TFTRotate180`, `TFTSPIClockKHz`, `TFTPanel` (`MSP4021` = ILI9488 480 x 320,
`MSP2807` = ILI9341 320 x 240), `TFTPortrait`, `TFTListSwipe`. `TouchRepeatPixels` and `DoubleClickTimeout` no longer affect the touch
screen. A touch calibration written by tonivo-rp (`TOUCH480.CAL`, or `TOUCH.CAL` for the 320 x 240 panel; the landscape
map) is used if present; portrait and 180 degrees follow from it. `/screensize` gives the size as shown; touch tests over
WiFi use screen pixels as shown (after the orientation):
`/api/tap?x=&y=[&dx=][&dy=][&ms=]` (a tap, a hold with `ms=700`, a drag with `dx`/`dy`) and
`/api/touch?p=x,y,x,y,...&ms=` (a finger along up to 16 points, equal time per leg; repeat the last point to hold).

The clock (header) is set by NTP once the network is up (`src/clock.*`, ported from tonivo-rp): `NTPServer`
(default pool.ntp.org, empty = no clock) and `ClockTimeZone` (tonivo-rp's zone numbers, 0 = UK GMT/BST; a `TZ.TXT` from
tonivo-rp on the card wins). It shows `--:--` until the first answer; after four failed tries at start-up it stays so until a restart.

## The web page

Open `http://192.168.1.250/` (also on port 8080). No password: trusted LAN only.

- **Screen:** the panel's picture, rebuilt from the pixels last sent (the panel cannot be read back). `./tonivo/deploy.sh screen`
  saves the same picture as a PNG.
- **Tone generators:** MIDI channel (off / 1-16 / omni) and volume per TG, applied at once; voice bank and voice
  (needs voice banks on the card); **Save as default** writes `performance.ini`.
- **Performance:** pick one from the card's performance folder.
- **Touch and screen:** voice swipe distance, hold-to-repeat time, orientation. **Save** writes
  `minidexed.ini` (the rest of the file is kept); **Restart** applies it.

## Boot splash

If the card has `SPLASH.RAW` (480 x 320, RGB565, 307200 bytes) it is shown for 2.5 s at start-up in landscape; other sizes and portrait
(where `SPLASH.RAW` has the right number of bytes but the wrong shape, so it is never used)
use `splash_WxH.raw` (as shown, e.g. `splash_320x480.raw`; `make_splash.py --size 320x480`). A file of the wrong size is ignored. Make it from any picture with
`python tonivo/make_splash.py photo.jpg splash.raw --preview preview.png` (needs Pillow) and send it with
`./tonivo/deploy.sh file splash.raw`. `python tonivo/draw_dx7.py dx7.png` draws a DX7 illustration (no photo, so no licence question) to feed to `make_splash.py`.
The picture is not in this repository: check that you may use the one you pick.

## The SD card and WiFi updates

The card boots a small **stub** (`kernel8.img`). The stub starts MiniDexed (`minidexed.img`) when there is one, and
otherwise stays and takes uploads. Both answer at `http://192.168.1.250/status` (ports 80 and 8080). WiFi and IP
settings come from `wpa_supplicant.conf` and `minidexed.ini`. **No password: trusted LAN only.**

```sh
./tonivo/build.sh              # build/minidexed.img, build/stub.img, build/sdcard
# copy build/sdcard to a FAT32 (MBR) card once, put it in the Pi; the screen says "MiniDexed update stub"
./tonivo/deploy.sh             # send MiniDexed and run it once; the card is not changed
./tonivo/deploy.sh install     # make that confirmed build the one the card starts
```

Also: `status`, `reboot`, `rollback` (previous MiniDexed), `file minidexed.ini performance.ini`, `stub` (update the
stub itself), `log` (the stub's boot diary), `recover` (power cycle through tonivo-rp's smart-plug script).

### What protects against a bad build

- An uploaded kernel runs once. A hardware watchdog (15 s) is armed; MiniDexed confirms itself only when its main loop
  has run and it has been on the network for 10 s. A crash, hang or no network (90 s) resets into the card's version.
- `install` accepts only the exact image that confirmed itself since the last power cycle.
- If the installed `minidexed.img` ever fails to start, the stub stays up for a new upload.
- **Touch the screen while powering on** to stay in the stub.
- Starting from the card does not require WiFi, so MiniDexed plays without it (it just cannot be updated then).

### How it works

MiniDexed runs on all four cores and Circle cannot chain-boot from a multi-core kernel, so MiniDexed never uploads
anything: `deploy.sh` asks it to reboot into the stub, which is single-core. The stub writes an upload to the card
(`trial.img`, run once; or `minidexed.img`), reboots, and chain-boots it from a clean start. A few words of RAM at
`0x7E000` carry the state across the reboot (`src/bootinfo.h`).

## Build requirements (Windows, Git Bash)

A `tonivo-rp` checkout next to this one (or `TONIVO_REPO=<path>`) that has had `scripts/setup.sh` run: its toolchain,
Pi firmware, WiFi firmware and `boot/wpa_supplicant.conf` are reused. Also `make` and Python. `build/` holds the WiFi
password and is git-ignored. `tonivo/patches` holds the Circle patch (USB keyboard hot-plug on the Pi 3);
`build.sh` applies it. The CI build (`build.sh` in the root) does not use it.

Voice banks: the card gets none, so only the built-in voice plays until a `sysex/` folder (see `getsysex.sh`) and
optionally `performance/` are copied to it.

Touch test on a PC: `g++ -O2 -Isrc test/touchui_test.cpp src/touchui.cpp src/uirender.cpp src/uifonts.cpp -o touchuitest && ./touchuitest`
(taps, no list drag, scroller column and capture, slider capture, segments, hold-repeat, slop, badge, no overlapping
zones, at all four sizes). The old strip gestures
(`src/swipegesture.*`, no longer used by the screen; its header still defines the event names):
`g++ -Isrc test/swipegesture_test.cpp src/swipegesture.cpp -o swipetest && ./swipetest`
