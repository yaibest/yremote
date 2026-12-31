#!/bin/bash
# The Android app from its first page (apps/android/uitest) against a platform and two computers of the lab's on this Mac:
# the account, a connection by number, the files, a shell. Its emulator is yremote-ui, made and started when it is not
# there, and stopped again; SERIAL=... another one, or a device. SHOTS=dir: the pictures; ONLY=link: that one, else both; TYPE=lab: the release as it is (R8), else debug.
# Skipped without ycode-platform's program. Build first: tools/build-phone.sh android, build-rel.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/lab/android-dev.sh"
B=$ROOT/build-rel/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform
[ -x "$P" ] || { echo "android-app: skipped (no ycode-platform program)"; exit 0; }
S=$(mktemp -d "${TMPDIR:-/tmp}/android-app.XXXXXX")
T=${PORT:-7560}
pids=()
trap 'kill ${pids[@]+"${pids[@]}"} 2>/dev/null; adb_ reverse --remove tcp:$T 2>/dev/null; dev_stop; wait 2>/dev/null; rm -rf "$S"' EXIT
fail() { echo "android-app: $1"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
dev_start || fail "no device"
dev_install || fail "the app does not build or install"
"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $((T+1)) --name "Test platform" --no-tls > "$S/init.log" 2>&1 || fail "no platform"
"$P" account add --data "$S/p" --login lab --password pass1234 > "$S/add.log" 2>&1 || fail "no account"
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $((T+1)) --udp 127.0.0.1:$((T+1)) \
    --probe-udp 127.0.0.1:$((T+2)) --no-tls > "$S/serve.log" 2>&1 &
pids+=($!)
for i in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep 0.1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log" || fail "no config"
adb_ reverse tcp:$T tcp:$T > /dev/null          # (the device's own 127.0.0.1:$T is this Mac's)
mkdir -p "$S/folder" "$S/h" "$S/o"
echo "hello from the computer" > "$S/folder/hello.txt"
"$B" account --platform "$S/platform.json" --dir "$S/o" --host --login lab:pass1234 --seconds 400 > "$S/other.log" 2>&1 &
pids+=($!)
YREMOTE_LAB_UNLOCKED=1 YREMOTE_NO_CLIP=1 "$B" host --platform "$S/platform.json" --port $((T+4)) --dir "$S/h" --files-dir "$S/folder" --password "lab password 1" --tools 1984 \
    --size 1280x800 --motion 1 --seconds 400 > "$S/host.log" 2>&1 &
pids+=($!)
for i in $(seq 100); do grep -q "on the platform as" "$S/host.log" && grep -q "computer .* online 1" "$S/other.log" && break; sleep 0.2; done
number=$(sed -n 's/.*on the platform as \([0-9]*\).*/\1/p' "$S/host.log" | head -1)
code=$(sed -n 's/.*pairing password \([^ ]*\).*/\1/p' "$S/host.log" | head -1)
other=$(sed -n 's/.*computer \([0-9]*\) online.*/\1/p' "$S/other.log" | head -1)
[ -n "$number" ] && [ -n "$code" ] && [ -n "$other" ] || fail "the computers are not on the platform"
echo "hello from the phone" > "$S/from-phone.txt"
adb_ push "$S/from-phone.txt" /sdcard/Download/from-phone.txt > /dev/null
# (the picker lists what the system has looked at: a file pushed is not among it until then)
adb_ shell content call --uri content://media --method scan_file --arg /sdcard/Download/from-phone.txt > /dev/null
adb_ shell rm -f /sdcard/Download/YRemote/hello.txt          # (a run before this one's)
RC=0
for t in ${ONLY:-fromTheFirstPage link}; do
    dev_test "$t" platform "http://127.0.0.1:$T" login pass1234 number "$number" code "$code" other "$other" password "lab password 1" folder "$S/folder" proof "$S/proof" || RC=1
done
[ -z "${SHOTS:-}" ] || cp "$S"/*.log "$SHOTS/"
want() { if [ "$2" = "$3" ]; then echo "android-app: $1: ok"; else echo "android-app: $1: FAILED ($2)"; RC=1; fi; }
if [ "${ONLY:-fromTheFirstPage}" = fromTheFirstPage ]; then
    want "a folder made there" "$([ -d "$S/folder/made on the phone" ] && echo yes)" yes
    want "a file from there" "$(adb_ shell cat /sdcard/Download/YRemote/hello.txt 2>/dev/null | tr -d '\r')" "hello from the computer"
    want "a file sent there" "$(cat "$S/folder/from-phone.txt" 2>/dev/null)" "hello from the phone"
    want "a line typed in its shell" "$(cat "$S/proof" 2>/dev/null)" from-the-phone
fi
adb_ shell rm -f /sdcard/Download/from-phone.txt /sdcard/Download/YRemote/hello.txt
[ $RC = 0 ] && echo "android-app ok"
exit $RC
