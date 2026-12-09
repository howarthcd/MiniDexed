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

Landscape. The menu is shown as 20 x 2 large characters. The panel has two touch zones, split at the line above
`<< SWIPE >>` (y = 256 of 320).

| Zone | Gesture | Does | Encoder equivalent |
|---|---|---|---|
| Bottom strip (swipe only) | Swipe right / left | next / previous (longer swipe = more steps) | turn |
| Bottom strip | Hold, then swipe | change tone generator | press and turn |
| Upper area | Tap | select | click |
| Upper area | Hold, then lift | back | long press |
| Upper area | Double tap | home | double click |

A touch belongs to the zone where it starts. In the strip a plain tap or hold does nothing. The bar at the top of the strip
turns blue when a touch is seen and amber when it counts as a hold. A single tap acts after `DoubleClickTimeout`, once
a second tap can no longer follow. The hint for the upper area is drawn at the top of the screen.

Settings in `minidexed.ini` (`hwconfig/tonivo-rp.override` has the hardware's values): `TouchSwipePixels`,
`TouchRepeatPixels` (0 = one step per swipe), `LongPressTimeout`, `DoubleClickTimeout`, `TFTRotate180`,
`TFTSPIClockKHz`. A touch calibration written by tonivo-rp (`TOUCH480.CAL` on the card) is used if present.

## The web page

Open `http://192.168.1.250/` (also on port 8080). No password: trusted LAN only.

- **Screen:** the panel's picture, rebuilt from the pixels last sent (the panel cannot be read back). `./tonivo/deploy.sh screen`
  saves the same picture as a PNG.
- **Tone generators:** MIDI channel (off / 1-16 / omni) and volume per TG, applied at once; voice bank and voice
  (needs voice banks on the card); **Save as default** writes `performance.ini`.
- **Performance:** pick one from the card's performance folder.
- **Touch and screen:** swipe distance, repeat distance, hold and double-tap times, rotate 180. **Save** writes
  `minidexed.ini` (the rest of the file is kept); **Restart** applies it.

## Boot splash

If the card has `SPLASH.RAW` (480 x 320, RGB565, 307200 bytes) it is shown for 2.5 s at start-up. Make it from any picture with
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

Gesture test on a PC: `g++ -Isrc test/swipegesture_test.cpp src/swipegesture.cpp -o swipetest && ./swipetest`
