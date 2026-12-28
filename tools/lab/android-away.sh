#!/bin/bash
# A file being downloaded and a shell with a program running, on a path of RATE Mbit/s (120), when the Android app is put
# away for AWAY seconds (45) and comes back: the file must be the same, byte for byte, and the shell the same one
# (apps/android/uitest AppTest away). SIZE: MiB (1024). First the back key over the picture. SHOTS, SERIAL, TYPE as in
# android-app.sh; a device that is no emulator: HOST=this Mac's address.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/lab/android-dev.sh"
L=$ROOT/build-rel/yremote-lab
P=${PORT:-7310}      # (7300 is the program's own: a YRemote that runs here has it)
S=$(mktemp -d "${TMPDIR:-/tmp}/android-away.XXXXXX")
F=lab-$$.bin
there() { adb_ "$@" 2>/dev/null | tr -d '\r'; }
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; adb_ shell rm -f "/sdcard/Download/YRemote/$F"; dev_stop; wait 2>/dev/null; rm -rf "$S"' EXIT
fail() { echo "android-away: $1"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
dev_start || fail "no device"
dev_install || fail "the app does not build or install"
mkdir -p "$S/folder" "$S/h"
head -c $((${SIZE:-1024} * 1048576)) /dev/urandom > "$S/folder/$F"
KEY=$(openssl rand -hex 16)
YREMOTE_LAB_UNLOCKED=1 YREMOTE_NO_CLIP=1 "$L" host --port $P --key "$KEY" --dir "$S/h" --files-dir "$S/folder" --password "lab password 1" --tools 1984 --size 1280x800 --seconds 600 > "$S/host.log" 2>&1 &
pids+=($!)
"$L" netem --listen $((P + 1)) --to $P --delay 10 --rate "${RATE:-120}" > "$S/netem.log" 2>&1 &
pids+=($!)
RC=0
for t in ${ONLY:-back away}; do
    dev_test "$t" direct "${HOST:-10.0.2.2}:$((P + 1))" key "$KEY" password "lab password 1" folder "$S/folder" file "$F" proof "$S/proof" away "${AWAY:-45}" || RC=1
done
[ -z "${SHOTS:-}" ] || cp "$S"/*.log "$SHOTS/"
want() { if [ "$2" = "$3" ]; then echo "android-away: $1: ok"; else echo "android-away: $1: FAILED ($2)"; RC=1; fi; }
if [ "${ONLY:-away}" = away ]; then
    want "the file is the same (${SIZE:-1024} MiB)" "$(there shell sha256sum "/sdcard/Download/YRemote/$F" | cut -d' ' -f1)" "$(shasum -a 256 "$S/folder/$F" | cut -d' ' -f1)"
    want "the program there ran on, the shell is the same" "$(tr '\n' ' ' < "$S/proof" 2>/dev/null)" "ran same "
fi
[ $RC = 0 ] && echo "android-away ok"
exit $RC
