#!/bin/bash
# Builds MiniDexed and the update stub for the Tonivo hardware and assembles build/sdcard.
#   ./tonivo/build.sh          app and stub (builds the libraries first if they are missing)
#   ./tonivo/build.sh --libs   rebuild the libraries too
# Needs: git, make, python, an aarch64-none-elf toolchain, and a tonivo-rp checkout set up with its scripts/setup.sh
# (toolchain, Pi and WiFi firmware, WiFi settings). TONIVO_REPO=<path> if it is not at ../tonivo-rp.
set -e
cd "$(dirname "$0")/.."
ROOT=$PWD
TONIVO_REPO=${TONIVO_REPO:-$ROOT/../tonivo-rp}
STDLIB=circle-stdlib
CIRCLE=$STDLIB/libs/circle

[ -d "$TONIVO_REPO/deps/toolchain/bin" ] && export PATH="$(cd "$TONIVO_REPO/deps/toolchain/bin" && pwd):$PATH"
command -v aarch64-none-elf-gcc >/dev/null || { echo "aarch64-none-elf-gcc not found" >&2; exit 1; }
for f in deps/firmware/start.elf deps/wlanfw/brcmfmac43430-sdio.bin; do
	[ -f "$TONIVO_REPO/$f" ] || { echo "missing $TONIVO_REPO/$f: run tonivo-rp's scripts/setup.sh" >&2; exit 1; }
done

if [ ! -f $CIRCLE/Rules.mk ] || [ ! -f CMSIS_5/CMSIS/DSP/Include/arm_math.h ] || [ ! -d Synth_Dexed/src ]; then
	# LF endings everywhere, or the library build and the patch fail on Windows
	export GIT_CONFIG_COUNT=1 GIT_CONFIG_KEY_0=core.autocrlf GIT_CONFIG_VALUE_0=false
	sh submod.sh
	unset GIT_CONFIG_COUNT GIT_CONFIG_KEY_0 GIT_CONFIG_VALUE_0
fi

# our Circle patches
for f in tonivo/patches/*.patch; do
	p=../../../$f
	if git -C $CIRCLE apply --check -R "$p" 2>/dev/null; then
		:
	else
		git -C $CIRCLE apply "$p"
		echo "applied $(basename "$f")"
		rm -f $CIRCLE/lib/usb/usbstandardhub.o $CIRCLE/lib/usb/libusb.a
	fi
done

# libraries (the options are build.sh's for RPI=3)
if [ "$1" = "--libs" ] || [ ! -f $STDLIB/install/aarch64-none-circle/lib/libc.a ]; then
	(
	cd $STDLIB
	OPTIONS="-o USE_PWM_AUDIO_ON_ZERO -o SAVE_VFP_REGS_ON_IRQ -o REALTIME -o SCREEN_DMA_BURST_LENGTH=1 -o ARM_ALLOW_MULTI_CORE -o USE_SDHOST -o KERNEL_MAX_SIZE=0x400000"
	case "$(uname -s)" in
	MINGW*|MSYS*)
		# The native Windows make cannot read /e/... paths, a shell or install path with a space, quotes in
		# Config.mk, newlib's top-level wrapper (more quoting) or its archive rules (command line too long).
		# So: configure with E:/ paths, let circle-stdlib configure newlib, then build newlib's two parts directly.
		SH=C:/PROGRA~1/Git/usr/bin/sh.exe
		[ -f $SH ] || { echo "Git's sh.exe not found at $SH" >&2; exit 1; }
		rm -rf build install Config.mk
		mkdir -p build/circle-newlib install
		sed 's|^TOPDIR="\$PWD"|TOPDIR="$(pwd -W)"|' configure > configure.win
		INC=$(dirname "$(aarch64-none-elf-gcc -print-file-name=include/stddef.h)")
		CONFIG_SHELL=$SH SHELL=$SH $SH ./configure.win -r 3 --prefix aarch64-none-elf- -s "$INC" $OPTIONS
		rm configure.win
		sed -i '/FLAGS_FOR_TARGET/ s/"//g' Config.mk
		python -I - <<'PY'
s = open('Makefile').read()
build = '$(MAKE) -C $(NEWLIB_BUILD_DIR) && '
install = '$(MAKE) -C $(NEWLIB_BUILD_DIR) install'
a, b = s.index(build), s.index(install) + len(install)
assert s.count(build) == 1 and s.count(install) == 1
s = s[:a] + '$(MAKE) -C $(NEWLIB_BUILD_DIR) configure-target-newlib configure-target-libgloss' + s[b:]
open('Makefile.win', 'w', newline='\n').write(s)
PY
		make -f Makefile.win circle SHELL=$SH
		make -f Makefile.win newlib SHELL=$SH CONFIG_SHELL=$SH
		rm Makefile.win
		cd build/circle-newlib/aarch64-none-circle
		# a bare 'install': a full path would reach sub-makes as 'C:/Program Files/...'
		make -C newlib -k -j8 all SHELL=$SH || true		# stops only at the archives
		make -C newlib -f "$(cd "$ROOT" && pwd -W)/tonivo/newlib-windows.mk" libc.a libm.a SHELL=$SH
		make -C newlib -j8 all SHELL=$SH
		make -C newlib install SHELL=$SH INSTALL='install -c' INSTALL_DATA='install -c -m 644'
		make -C libgloss -j8 SHELL=$SH MAKEINFO=true
		make -C libgloss install SHELL=$SH MAKEINFO=true INSTALL='install -c' INSTALL_DATA='install -c -m 644'
		cd ../../..
		;;
	*)
		make mrproper || true
		./configure -r 3 --prefix aarch64-none-elf- $OPTIONS
		make -j8
		;;
	esac
	for d in display sensor Properties; do make -C libs/circle/addon/$d clean >/dev/null; make -C libs/circle/addon/$d -j8; done
	make -C libs/circle/addon/wlan -j8
	)
fi
[ -f $CIRCLE/lib/usb/libusb.a ] || make -C $CIRCLE/lib/usb -j8

touch src/bootguard.cpp tonivo/stub/server.cpp		# fresh build stamps
make -C src -j8 TONIVO=1
make -C tonivo/stub -j8

OUT=build/sdcard
rm -rf build; mkdir -p $OUT/firmware
cp src/kernel8.img build/minidexed.img
cp tonivo/stub/kernel8.img build/stub.img
cp build/stub.img $OUT/kernel8.img
cp tonivo/boot/config.txt tonivo/boot/cmdline.txt src/performance.ini $OUT/
cp "$TONIVO_REPO"/deps/firmware/{bootcode.bin,start.elf,fixup.dat} $OUT/
cp "$TONIVO_REPO"/deps/wlanfw/brcmfmac43430-sdio.* $OUT/firmware/

# minidexed.ini = the default with the hardware's settings (the same rules as hwconfig/customize.sh)
cp src/minidexed.ini $OUT/minidexed.ini
tr -d '\r' < hwconfig/tonivo-rp.override | while IFS='=' read -r key value; do
	case "$key" in ''|\#*) continue ;; esac
	grep -q "^$key=" $OUT/minidexed.ini || { echo "tonivo-rp.override: no $key in src/minidexed.ini" >&2; exit 1; }
	sed -i "s/^$key=.*/$key=$value/" $OUT/minidexed.ini
done

# the WiFi settings (a password: build/ is not tracked)
if [ -f "$TONIVO_REPO/boot/wpa_supplicant.conf" ]; then
	cp "$TONIVO_REPO/boot/wpa_supplicant.conf" $OUT/
else
	echo "WARNING: add wpa_supplicant.conf to $OUT before writing the card" >&2
fi
echo "built:"; ls -l build/minidexed.img build/stub.img | awk '{print "  " $9 " " $5}'
echo "SD card files: $OUT (MiniDexed itself is not on it: ./tonivo/deploy.sh sends it over WiFi)"
