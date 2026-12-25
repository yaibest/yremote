#!/bin/bash
# The phone app's fingers and keys (apps/ios/UITests) against the lab's host: what the host was
# told must be a click, a right click, the text, Ctrl+C and Esc. Usage: tools/lab/phone-ui.sh   (SHOTS=dir: the pictures)
# It runs on a simulator of its own, "yremote-ui", without a window: in one with a window the Mac's keyboard is connected
# and the phone's stays off the screen. SIM=id: another one.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
P=${PORT:-7264}
own() { xcrun simctl list devices available | grep "yremote-ui (" | grep -oE '[0-9A-F-]{36}' | head -1; }
U=${SIM:-$(own)}
[ -n "$U" ] || { xcrun simctl create yremote-ui "iPhone 16 Pro" > /dev/null; U=$(own); }
[ -n "$U" ] || { echo "phone-ui: no simulator"; exit 1; }
xcrun simctl bootstatus "$U" -b > /dev/null
T=$(mktemp -d "${TMPDIR:-/tmp}/phone-ui.XXXXXX")
KEY=$(openssl rand -hex 16)
YREMOTE_LAB_LOG_KEYS=1 YREMOTE_LAB_LOG_POINTS=1 YREMOTE_NO_CLIP=1 "$ROOT/build-rel/yremote-lab" host --port "$P" --key "$KEY" --log-input --seconds 110 --dir "$T/h" > "$T/host.log" 2>&1 &
H=$!
trap 'kill $H 2>/dev/null; wait $H 2>/dev/null; rm -rf "$T"; [ -n "${SIM:-}" ] || xcrun simctl shutdown "$U"' EXIT
TEST_RUNNER_YREMOTE_DIRECT=127.0.0.1:$P TEST_RUNNER_YREMOTE_KEY=$KEY xcodebuild test -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote \
    -destination "platform=iOS Simulator,id=$U,arch=arm64" -skipPackagePluginValidation -skipMacroValidation \
    -only-testing:YRemoteUITests/ScreenTests -derivedDataPath "${DD:-$ROOT/build-phone/dd-ui}" -resultBundlePath "$T/r.xcresult" > "$T/x.log" 2>&1
RC=$?
grep -E "error:|Executed .* test" "$T/x.log" | sort -u | head -8
[ -z "${SHOTS:-}" ] || { mkdir -p "$SHOTS"; xcrun xcresulttool export attachments --path "$T/r.xcresult" --output-path "$SHOTS" > /dev/null 2>&1; cp "$T/host.log" "$SHOTS/host.log"; }
want() { if grep -qE "$2" "$T/host.log"; then echo "phone-ui: $1: ok"; else echo "phone-ui: $1: FAILED"; RC=1; fi; }
want "the pointer moved" "point move"
want "a click" "point down"
want "text" "text h"
want "Ctrl+C from the bar" "key 06 down mods 01"
want "Esc" "key 29 down"
exit $RC
