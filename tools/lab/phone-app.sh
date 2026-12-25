#!/bin/bash
# The phone app from its first page (apps/ios/UITests/AppTests.swift) against a platform and two computers of the lab's on
# this Mac: the account, a connection by number, the files, a shell. SHOTS=dir: the pictures; ONLY=testLink: that one, else both; SIM=id.
# Skipped without ycode-platform's program (account-check.sh). Build first: tools/build-phone.sh ios, build-rel.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=$ROOT/build-rel/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform
[ -x "$P" ] || { echo "phone-app: skipped (no ycode-platform program)"; exit 0; }
own() { xcrun simctl list devices available | grep "yremote-ui (" | grep -oE '[0-9A-F-]{36}' | head -1; }
U=${SIM:-$(own)}
[ -n "$U" ] || { xcrun simctl create yremote-ui "iPhone 16 Pro" > /dev/null; U=$(own); }
xcrun simctl bootstatus "$U" -b > /dev/null
S=$(mktemp -d "${TMPDIR:-/tmp}/phone-app.XXXXXX")
T=7540
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null; rm -rf "$S"; [ -n "${SIM:-}" ] || xcrun simctl shutdown "$U"' EXIT
fail() { echo "phone-app: $1"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $((T+1)) --name "Test platform" --no-tls > "$S/init.log" 2>&1 || fail "no platform"
"$P" account add --data "$S/p" --login lab --password pass1234 > "$S/add.log" 2>&1 || fail "no account"
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $((T+1)) --udp 127.0.0.1:$((T+1)) \
    --probe-udp 127.0.0.1:$((T+2)) --no-tls > "$S/serve.log" 2>&1 &
pids+=($!)
for i in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep 0.1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log" || fail "no config"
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
# (what a run before this one downloaded, on this simulator of ours)
D=$(xcrun simctl get_app_container "$U" best.yai.yremote.ios data 2>/dev/null) && rm -f "$D/Documents/hello.txt" && echo "hello from the phone" > "$D/Documents/from-phone.txt"
v() { export "TEST_RUNNER_YREMOTE_$1=$2"; }
v PLATFORM "http://127.0.0.1:$T"; v LOGIN pass1234; v NUMBER "$number"; v CODE "$code"; v OTHER "$other"; v PASSWORD "lab password 1"; v FOLDER "$S/folder"; v PROOF "$S/proof"
only=
for t in ${ONLY:-testFromTheFirstPage testLink}; do only="$only -only-testing:YRemoteUITests/AppTests/$t"; done
xcodebuild test -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote -destination "platform=iOS Simulator,id=$U,arch=arm64" -skipPackagePluginValidation \
    -skipMacroValidation -derivedDataPath "${DD:-$ROOT/build-phone/dd-ui}" -resultBundlePath "$S/r.xcresult" $only > "$S/x.log" 2>&1
RC=$?
grep -E "error:|Executed .* test" "$S/x.log" | sort -u | cut -c1-300 | head -8
[ -z "${SHOTS:-}" ] || { "$ROOT/tools/lab/phone-shots.sh" "$S/r.xcresult" "$SHOTS"; cp "$S"/*.log "$SHOTS/"; }
want() { if [ "$2" = "$3" ]; then echo "phone-app: $1: ok"; else echo "phone-app: $1: FAILED ($2)"; RC=1; fi; }
if [ "${ONLY:-testFromTheFirstPage}" = testFromTheFirstPage ]; then
    want "a folder made there" "$([ -d "$S/folder/made on the phone" ] && echo yes)" yes
    want "a file sent there" "$(cat "$S/folder/from-phone.txt" 2>/dev/null)" "hello from the phone"
    want "a line typed in its shell" "$(cat "$S/proof" 2>/dev/null)" from-the-phone
fi
[ $RC = 0 ] && echo "phone-app ok"
exit $RC
