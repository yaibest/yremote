#!/bin/bash
# yremote-kit's examples (third_party/yremote-kit/examples) on a simulator and an emulator, let in by one-time grants alone: the
# picture, a click, a file each way, only watching, the files without a picture, a grant used before told apart. The host is
# the lab's as a program that makes grants runs it (yremote-lab desk: a drawn screen, nothing put into this Mac), the grants
# come from the example's grant-server.py.
#   tools/lab/kit-check.sh [ios] [android] [number]     (no system: both)     SHOTS=dir: the pictures
#     straight to the host's port; with "number" by its number, on a platform of its own on 127.0.0.1 (skipped without
#     ycode-platform's program)
# It builds the engine and the examples. Needs build-rel's yremote-lab.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
K=$ROOT/third_party/yremote-kit
L=$ROOT/build-rel/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform
WANT= NUMBER=
for a in "$@"; do case $a in ios|android) WANT="$WANT $a" ;; number) NUMBER=1 ;; *) sed -n '2,10p' "$0"; exit 2 ;; esac; done
WANT=${WANT:- ios android}
[ -z "$NUMBER" ] || [ -x "$P" ] || { echo "kit-check: skipped (no ycode-platform program)"; exit 0; }
A=$(mktemp -d "${TMPDIR:-/tmp}/kit-check.XXXXXX")
trap 'kill $(jobs -p) 2>/dev/null; wait 2>/dev/null; rm -rf "$A"' EXIT
export YREMOTE_NO_CLIP=1 YREMOTE_LAB_UNLOCKED=1   # (this Mac's own lock is not the host's: a locked computer shows no files)

# the host, its grants, and (number) its platform. <first port>: HTTP; +1 the host's; +2.. the platform's
serve() {
    local p=$1 more=()
    mkdir -p "$S/folder" "$S/h"
    echo "hello from the computer" > "$S/folder/hello.txt"
    if [ -n "$NUMBER" ]; then
        local t=$((p + 2)) u=$((p + 3))
        "$P" init --data "$S/p" --public 127.0.0.1 --port $t --udp-port $u --name "Test platform" --no-tls > "$S/init.log" 2>&1 || return 1
        "$P" serve --data "$S/p" --listen 127.0.0.1:$t --public 127.0.0.1 --port $t --udp-port $u --udp 127.0.0.1:$u --probe-udp 127.0.0.1:$((p + 4)) --no-tls > "$S/serve.log" 2>&1 &
        PIDS+=($!)
        for _ in $(seq 50); do nc -z 127.0.0.1 $t 2>/dev/null && break; sleep 0.1; done
        "$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log" || return 1
        more=(--platform "$S/platform.json")
    fi
    # (by number: the host has no port of its own, so the way there is the number's)
    local port=$((p + 1)); [ -z "$NUMBER" ] || port=0
    YREMOTE_DATA_DIR="$S/h" "$K/examples/grant-server.py" --port "$p" --secret kit-check ${more[@]+"${more[@]}"} -- \
        "$L" desk --port $port --key "kit-check $RANDOM$RANDOM" --dir "$S/h" --files-dir "$S/folder" > "$S/server.log" 2> "$S/host.log" &
    PIDS+=($!)
    for _ in $(seq 100); do grep -q "^grants:" "$S/server.log" 2>/dev/null && break; sleep 0.1; done
    for _ in $(seq 60); do           # (until it gives: by number its node goes to the platform first, and says no till it is there)
        curl -fsS -m 25 "http://127.0.0.1:$p/kit-check/grant?perms=1" > "$S/first.json" 2>> "$S/server.log" || return 1
        grep -q '"token"' "$S/first.json" && return 0
        sleep 0.25
    done
    return 1
}
# what the host was told and what is in its folder
look() {
    want() { if [ "$2" = "$3" ]; then echo "kit-check: $N: $1: ok"; else echo "kit-check: $N: $1: FAILED ($2)"; RC=1; fi; }
    want "one click, none while only watching" "$(grep -c "button 1 down" "$S/host.log")" 1
    want "a file sent there" "$(cat "$S/folder/note.txt" 2>/dev/null)" "written on the phone"
    if [ -n "$NUMBER" ]; then want "its number was the way" "$(python3 -c 'import json,sys; g=json.load(open(sys.argv[1]))["give"]; print(bool(g.get("number")) and not g.get("port"))' "$S/first.json")" True; fi
}
keep() { [ -z "${SHOTS:-}" ] || { mkdir -p "$SHOTS/$N"; cp "$S"/*.log "$SHOTS/$N/"; }; }
fail() { echo "kit-check: $N: $1"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; keep; exit 1; }

ios() (
    N=ios S=$A/ios RC=0 PIDS=()
    mkdir -p "$S"
    U=$(xcrun simctl list devices available | grep "yremote-ui (" | grep -oE '[0-9A-F-]{36}' | head -1)
    [ -n "$U" ] || U=$(xcrun simctl create yremote-ui "iPhone 16 Pro")
    trap 'kill ${PIDS[@]+"${PIDS[@]}"} 2>/dev/null; wait 2>/dev/null; xcrun simctl shutdown "$U" 2>/dev/null' EXIT
    xcrun simctl bootstatus "$U" -b > /dev/null &
    "$K/tools/build-engine.sh" --ident "$K/examples/ident.c" --out "$K/build-engine" ios > "$S/engine.log" 2>&1 || fail "no engine"
    (cd "$K/examples/ios" && xcodegen generate -q && xcodebuild build-for-testing -project Viewer.xcodeproj -scheme Viewer -destination "generic/platform=iOS Simulator" ARCHS=arm64 \
        -derivedDataPath "$K/build-engine/dd") > "$S/build.log" 2>&1 || { grep "error:" "$S/build.log" | sort -u | head -8; fail "the example does not build"; }
    serve 7320 || fail "no host"
    TEST_RUNNER_SERVER=http://127.0.0.1:7320/kit-check/grant TEST_RUNNER_FOLDER=$S/folder xcodebuild test-without-building -project "$K/examples/ios/Viewer.xcodeproj" -scheme Viewer \
        -destination "platform=iOS Simulator,id=$U,arch=arm64" -derivedDataPath "$K/build-engine/dd" -resultBundlePath "$S/r.xcresult" > "$S/x.log" 2>&1 || RC=1
    grep -E "error:|Executed .* test" "$S/x.log" | sort -u | cut -c1-300 | head -8
    [ -z "${SHOTS:-}" ] || "$ROOT/tools/lab/phone-shots.sh" "$S/r.xcresult" "$SHOTS/$N"
    look
    want "a file from there" "$(cat "$(xcrun simctl get_app_container "$U" org.example.kitviewer data)/Documents/hello.txt" 2>/dev/null)" "hello from the computer"
    xcrun simctl uninstall "$U" org.example.kitviewer
    keep
    exit $RC
)
android() (
    N=android S=$A/android RC=0 PIDS=()
    mkdir -p "$S"
    . "$ROOT/tools/lab/android-dev.sh"
    trap 'kill ${PIDS[@]+"${PIDS[@]}"} 2>/dev/null; adb_ reverse --remove-all > /dev/null 2>&1; dev_stop; wait 2>/dev/null' EXIT
    "$K/tools/build-engine.sh" --ident "$K/examples/ident.c" --out "$K/build-engine" android > "$S/engine.log" 2>&1 & local e=$!
    dev_start || fail "no device"
    wait $e || fail "no engine"
    (cd "$K/examples/android" && ./gradlew -q :app:assembleDebug :uitest:assembleDebug) > "$S/gradle.log" 2>&1 || fail "the example does not build"
    for m in app uitest; do adb_ install -r "$K/examples/android/$m/build/outputs/apk/debug/$m-debug.apk" > "$S/install.log" 2>&1 || fail "not installed"; done
    serve 7330 || fail "no host"
    local ip=10.0.2.2 D=/sdcard/Android/media/org.example.kitviewer.uitest
    if [ -n "$NUMBER" ]; then ip=127.0.0.1; for q in 7330 7332; do adb_ reverse tcp:$q tcp:$q > /dev/null; done; fi       # (the platform is at 127.0.0.1 there too)
    adb_ shell "rm -rf $D/*.png /sdcard/Download/Kit*Viewer"
    for t in watch work files; do
        adb_ shell am instrument -w -e class "org.example.kitviewer.uitest.ViewerTest#$t" -e server "http://$ip:7330/kit-check/grant" -e folder "$S/folder" \
            org.example.kitviewer.uitest/androidx.test.runner.AndroidJUnitRunner > "$S/test-$t.log" 2>&1
        if grep -q "^OK (1 test)" "$S/test-$t.log"; then echo "kit-check: android: $t: ok"; else
            echo "kit-check: android: $t: FAILED"; RC=1; grep -vE "^\s+at (android|java|androidx|org.junit|com.android)|^$" "$S/test-$t.log" | cut -c1-240 | head -12
            adb_ logcat -d | grep -A12 "FATAL EXCEPTION\|Fatal signal" | cut -c1-200 | tail -30
        fi
    done
    [ -z "${SHOTS:-}" ] || { mkdir -p "$SHOTS/$N"; adb_ pull "$D/." "$SHOTS/$N/" > /dev/null 2>&1; }
    look
    want "a file from there" "$(adb_ shell "cat /sdcard/Download/Kit*Viewer/hello.txt" 2>/dev/null | tr -d '\r')" "hello from the computer"
    adb_ shell "rm -rf /sdcard/Download/Kit*Viewer"
    for x in org.example.kitviewer org.example.kitviewer.uitest; do adb_ uninstall $x > /dev/null 2>&1; done
    keep
    exit $RC
)
for w in $WANT; do $w > "$A/$w.txt" 2>&1 & eval "pid_$w=$!"; done
rc=0
for w in $WANT; do eval "wait \$pid_$w" || rc=1; cat "$A/$w.txt"; done
[ $rc = 0 ] && echo "kit-check ok"
exit $rc
