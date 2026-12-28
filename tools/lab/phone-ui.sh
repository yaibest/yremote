#!/bin/bash
# The phone app's screen (apps/ios/UITests/ScreenTests.swift) against the lab's host, on a phone and on a tablet at once:
# what each host was told must be what the fingers, the buttons, the mouse and the keyboard did.
#   tools/lab/phone-ui.sh [phone] [tablet]        (none: both)      SHOTS=dir: the pictures
# They run on simulators of their own, "yremote-ui" and "yremote-ipad", without a window: in one with a window the Mac's
# keyboard is connected and the phone's stays off the screen.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
P=${PORT:-7264}
DD=${DD:-$ROOT/build-phone/dd-ui}
WANT=${*:-phone tablet}
sim() {   # <name> <what it is made as>
    local u; u=$(xcrun simctl list devices available | grep "$1 (" | grep -oE '[0-9A-F-]{36}' | head -1)
    [ -n "$u" ] || u=$(xcrun simctl create "$1" "$2")
    echo "$u"
}
T=$(mktemp -d "${TMPDIR:-/tmp}/phone-ui.XXXXXX")
trap 'kill $(jobs -p) 2>/dev/null; wait 2>/dev/null; rm -rf "$T"' EXIT
xcodebuild build-for-testing -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote -destination "generic/platform=iOS Simulator" ARCHS=arm64 \
    -skipPackagePluginValidation -skipMacroValidation -derivedDataPath "$DD" > "$T/build.log" 2>&1 || { grep -E "error:" "$T/build.log" | sort -u | head -8; echo "phone-ui: not built"; exit 1; }

one() {   # <phone|tablet> <simulator> <port> <the test>
    local n=$1 u=$2 p=$3 d=$T/$1 key rc h
    mkdir -p "$d"
    xcrun simctl bootstatus "$u" -b > /dev/null
    key=$(openssl rand -hex 16)
    YREMOTE_LAB_LOG_KEYS=1 YREMOTE_LAB_LOG_POINTS=1 YREMOTE_NO_CLIP=1 "$ROOT/build-rel/yremote-lab" host --port "$p" --key "$key" --log-input --seconds 320 --dir "$d/h" > "$d/host.log" 2>&1 &
    h=$!
    TEST_RUNNER_YREMOTE_DIRECT=127.0.0.1:$p TEST_RUNNER_YREMOTE_KEY=$key xcodebuild test-without-building -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote \
        -destination "platform=iOS Simulator,id=$u,arch=arm64" -only-testing:"YRemoteUITests/ScreenTests/$4" -derivedDataPath "$DD" -resultBundlePath "$d/r.xcresult" > "$d/x.log" 2>&1
    rc=$?
    kill $h 2>/dev/null; wait $h 2>/dev/null
    grep -E "error:|Executed .* test" "$d/x.log" | sort -u | cut -c1-300 | head -8
    [ -z "${SHOTS:-}" ] || { "$ROOT/tools/lab/phone-shots.sh" "$d/r.xcresult" "$SHOTS/$n"; cp "$d/host.log" "$d/x.log" "$SHOTS/$n/"; }
    want() { if grep -qE "$2" "$d/host.log"; then echo "phone-ui: $n: $1: ok"; else echo "phone-ui: $n: $1: FAILED"; rc=1; fi; }
    count() { local k; k=$(grep -cE "$3" "$d/host.log"); if [ "$k" = "$2" ]; then echo "phone-ui: $n: $1: ok"; else echo "phone-ui: $n: $1: FAILED ($k, not $2)"; rc=1; fi; }
    want "the pointer moved" "point move"
    want "Ctrl+C" "key 06 down mods 01"
    if [ "$n" = phone ]; then
        count "clicks and drags on the pad and on the picture, nothing while only watching" 5 "point down .* button 1"
        want "Cmd+C of the shortcuts" "key 06 down mods 08"
        if [ "$(grep -cE "key 1a down" "$d/host.log")" -ge 10 ]; then echo "phone-ui: $n: a drawn key held: ok"; else echo "phone-ui: $n: a drawn key held: FAILED"; rc=1; fi
        count "Ctrl for one key" 1 "key 1b down mods 01"
        count "... and no more" 1 "key 1b down mods 00"
        count "Shift that stays" 2 "key 1d down mods 02"
        want "F5 of the other page" "key 3e down"
        want "a key of a phone on its side" "key 3c down"
        count "right clicks" 1 "point down .* button 2"
        count "the middle button" 1 "point down .* button 3"
        want "every window (Ctrl+Up)" "key 52 down mods 01"
        want "text" "text h"
        want "Esc" "key 29 down"
    else
        count "a click and a drag" 2 "point down .* button 1"
        count "a right click, none from the drag" 1 "point down .* button 2"
        want "the wheel" "point wheel"
        want "Tab" "key 2b down"
        want "a drawn key" "key 3b down"
        want "the arrow" "key 51 down"
        want "Cmd+W is the computer's" "key 1a down"
        want "Cmd+V is the computer's" "key 19 down"
        want "a letter as its key" "key 04 down"
        want "a letter by the input method" "text q"
        want "Ctrl+X still keys" "key 1b down mods 01"
        count "that letter not as a key too" 0 "key 14 down"
    fi
    xcrun simctl shutdown "$u"
    echo $rc > "$d/rc"
}
for w in $WANT; do
    if [ "$w" = phone ]; then one phone "$(sim yremote-ui "iPhone 16 Pro")" "$P" testPhone > "$T/phone.txt" 2>&1 & else one tablet "$(sim yremote-ipad "iPad Pro 11-inch (M4)")" $((P + 1)) testTablet > "$T/tablet.txt" 2>&1 & fi
done
wait
rc=0
for w in $WANT; do cat "$T/$w.txt"; [ "$(cat "$T/$w/rc" 2>/dev/null)" = 0 ] || rc=1; done
[ $rc = 0 ] && echo "phone-ui ok"
exit $rc
