#!/bin/bash
# A file being downloaded and a shell with a program running, on a path of RATE Mbit/s (120), when the phone's app is put
# away for AWAY seconds (45: longer than iOS lets it go on) and comes back: the file must be the same, byte for byte, and the
# shell the same one (apps/ios/UITests/AppTests.swift testAway). SIZE: MiB (1024). SHOTS=dir: the pictures; SIM=id.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L=$ROOT/build-rel/yremote-lab
P=${PORT:-7280}
own() { xcrun simctl list devices available | grep "yremote-ui (" | grep -oE '[0-9A-F-]{36}' | head -1; }
U=${SIM:-$(own)}
[ -n "$U" ] || { xcrun simctl create yremote-ui "iPhone 16 Pro" > /dev/null; U=$(own); }
xcrun simctl bootstatus "$U" -b > /dev/null
S=$(mktemp -d "${TMPDIR:-/tmp}/phone-away.XXXXXX")
F=lab-$$.bin
docs() { echo "$(xcrun simctl get_app_container "$U" best.yai.yremote.ios data 2>/dev/null)/Documents"; }
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null; rm -f "$(docs)/$F"; rm -rf "$S"; [ -n "${SIM:-}" ] || xcrun simctl shutdown "$U"' EXIT
mkdir -p "$S/folder" "$S/h"
head -c $((${SIZE:-1024} * 1048576)) /dev/urandom > "$S/folder/$F"
KEY=$(openssl rand -hex 16)
YREMOTE_LAB_UNLOCKED=1 YREMOTE_NO_CLIP=1 "$L" host --port $P --key "$KEY" --dir "$S/h" --files-dir "$S/folder" --password "lab password 1" --tools 1984 --size 1280x800 --seconds 600 > "$S/host.log" 2>&1 &
pids+=($!)
"$L" netem --listen $((P + 1)) --to $P --delay 10 --rate "${RATE:-120}" > "$S/netem.log" 2>&1 &
pids+=($!)
v() { export "TEST_RUNNER_YREMOTE_$1=$2"; }
v DIRECT "127.0.0.1:$((P + 1))"; v KEY "$KEY"; v PASSWORD "lab password 1"; v FOLDER "$S/folder"; v FILE "$F"; v PROOF "$S/proof"; v AWAY "${AWAY:-45}"
xcodebuild test -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote -destination "platform=iOS Simulator,id=$U,arch=arm64" -skipPackagePluginValidation \
    -skipMacroValidation -derivedDataPath "${DD:-$ROOT/build-phone/dd-ui}" -resultBundlePath "$S/r.xcresult" -only-testing:YRemoteUITests/AppTests/testAway > "$S/x.log" 2>&1
RC=$?
grep -E "error:|Executed .* test" "$S/x.log" | sort -u | cut -c1-300 | head -8
[ -z "${SHOTS:-}" ] || { "$ROOT/tools/lab/phone-shots.sh" "$S/r.xcresult" "$SHOTS"; cp "$S"/*.log "$SHOTS/"; }
want() { if [ "$2" = "$3" ]; then echo "phone-away: $1: ok"; else echo "phone-away: $1: FAILED ($2)"; RC=1; fi; }
want "the file is the same (${SIZE:-1024} MiB)" "$(cmp "$S/folder/$F" "$(docs)/$F" 2>&1 && echo same)" same
want "the program there ran on, the shell is the same" "$(tr '\n' ' ' < "$S/proof" 2>/dev/null)" "ran same "
[ $RC = 0 ] && echo "phone-away ok"
exit $RC
