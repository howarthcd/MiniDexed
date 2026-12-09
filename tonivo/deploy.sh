#!/bin/bash
# Updates the running Pi over WiFi. See README.md here.
#   ./tonivo/deploy.sh               run build/minidexed.img once; the card is not changed and a failure reverts
#   ./tonivo/deploy.sh install       after that has confirmed: make it the MiniDexed on the card
#   ./tonivo/deploy.sh stub          update the stub itself (tried from RAM first, then installed)
#   ./tonivo/deploy.sh file F...     write settings files (minidexed.ini, performance.ini) to the card, then restart
#   ./tonivo/deploy.sh voices F.syx...  copy DX7 voice banks to the card's sysex/voice (needs a stub that has /voice)
#   ./tonivo/deploy.sh voices-delete N.syx...   remove bank files from the card (names only)
#   ./tonivo/deploy.sh screen [f.png] save what the panel shows as a PNG (rebuilt from the pixels last sent)
#   ./tonivo/deploy.sh status | reboot | rollback | log | recover
# Address: 192.168.1.250, or TONIVO_HOST=<ip>.
# Exit code: 0 done; 1 refused; 2 the new kernel failed (the Pi is back on the old one); 3 no answer in time.
cd "$(dirname "$0")/.."
HOST=${TONIVO_HOST:-192.168.1.250}
TONIVO_REPO=${TONIVO_REPO:-../tonivo-rp}

STATUS() { curl -s -m 4 "http://$HOST:8080/status"; }
POST() { curl -s -m 10 -d confirm=1 "http://$HOST:8080/$1"; }
STAMP() { grep -a -o "MiniDexed-Tonivo $2 [A-Z][a-z][a-z] [ 0-9][0-9] 20[0-9][0-9] [0-9:]*" "$1" | head -1 | sed "s/^MiniDexed-Tonivo $2 //"; }

# UPLOAD endpoint file expected-first-word
UPLOAD() {
	local reply
	reply=$(curl -s -m 180 -F "kernelimg=@$2;filename=upload" "http://$HOST:8080/$1")
	echo "${reply:-no reply}"
	case "$reply" in "$3"*) return 0 ;; *) return 1 ;; esac
}

# Waits for a status line matching the pattern. A different kernel answering for long means failure.
WAIT() {
	local s=
	for i in $(seq 1 80); do
		sleep 3; s=$(STATUS)
		case "$s" in
			$1) echo "$s"; return 0 ;;
			*"trial pending"*|"") ;;
			*) [ $i -gt 15 ] && { echo "$s"; echo "FAILED: the Pi came back with something else" >&2; return 2; } ;;
		esac
	done
	echo "${s:-no answer}"; echo "FAILED: no confirmed kernel in time" >&2; return 3
}

TO_STUB() {
	local s; s=$(STATUS)
	case "$s" in
		"stub "*) return 0 ;;
		"app "*) POST stub; echo "waiting for the stub..." ;;
		*) echo "neither MiniDexed nor the stub answers at $HOST:8080 (${s:-no reply})" >&2; exit 3 ;;
	esac
	for i in $(seq 1 40); do sleep 3; case "$(STATUS)" in "stub "*) return 0 ;; esac; done
	echo "the stub did not appear" >&2; exit 3
}

IMAGE() { [ -f "$1" ] || { echo "no such image: $1 (run ./tonivo/build.sh)" >&2; exit 1; }; }

case "$1" in
	""|run|*.img)
		IMG=${1:-build/minidexed.img}; [ "$1" = run ] && IMG=${2:-build/minidexed.img}
		IMAGE "$IMG"; S=$(STAMP "$IMG" app); [ -n "$S" ] || { echo "$IMG is not a MiniDexed image" >&2; exit 1; }
		TO_STUB
		UPLOAD run "$IMG" ACCEPTED || exit 1
		WAIT "app build $S | source ram | trial confirmed*" ;;
	install)
		IMG=${2:-build/minidexed.img}; IMAGE "$IMG"; S=$(STAMP "$IMG" app)
		case "$(STATUS)" in
			"app build $S | source ram | trial confirmed"*) ;;
			*) echo "the Pi is not running this build as a confirmed trial: run ./tonivo/deploy.sh first" >&2; exit 1 ;;
		esac
		TO_STUB
		UPLOAD install "$IMG" INSTALLED || exit 1
		WAIT "app build $S | source card | trial confirmed*" ;;
	stub)
		IMG=${2:-build/stub.img}; IMAGE "$IMG"; S=$(STAMP "$IMG" stub); [ -n "$S" ] || { echo "$IMG is not a stub image" >&2; exit 1; }
		TO_STUB
		UPLOAD run "$IMG" ACCEPTED || exit 1
		WAIT "stub build $S | source ram | trial confirmed*" || exit $?
		UPLOAD install-stub "$IMG" INSTALLED || exit 1
		WAIT "stub build $S | source card*" || exit $?
		POST reboot ;;
	file)
		shift; [ $# -gt 0 ] || { echo "which files?" >&2; exit 1; }
		TO_STUB
		for f in "$@"; do UPLOAD "file?name=$(basename "$f")" "$f" SAVED || exit 1; done
		POST reboot ;;
	voices)
		shift; [ $# -gt 0 ] || { echo "which .syx files?" >&2; exit 1; }
		TO_STUB
		for f in "$@"; do UPLOAD "voice?name=$(basename "$f")" "$f" SAVED || exit 1; done
		POST reboot ;;
	voices-delete)
		shift; [ $# -gt 0 ] || { echo "which file names?" >&2; exit 1; }
		TO_STUB
		for f in "$@"; do UPLOAD "voice-delete?name=$f" tonivo/deploy.sh DELETED || exit 1; done
		POST reboot ;;
	status) STATUS; echo ;;
	reboot) POST reboot ;;
	rollback) TO_STUB; POST rollback ;;
	log) TO_STUB; curl -s -m 10 "http://$HOST:8080/log"; echo "(the Pi stays in the stub: ./tonivo/deploy.sh reboot)" ;;
	recover)
		[ -x "$TONIVO_REPO/scripts/power.sh" ] || { echo "no smart plug script: power-cycle the Pi by hand" >&2; exit 1; }
		"$TONIVO_REPO/scripts/power.sh" cycle
		for i in $(seq 1 40); do sleep 3; s=$(STATUS) && [ -n "$s" ] && { echo "$s"; exit 0; }; done
		echo "no answer after the power cycle" >&2; exit 3 ;;
	screen) python -I tonivo/screenshot.py "${@:2}" --host "$HOST"; exit $? ;;
	*) sed -n 2,13p "$0"; exit 1 ;;
esac
