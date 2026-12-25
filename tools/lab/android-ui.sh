#!/bin/bash
# The Android app's fingers and keys (apps/android/uitest AppTest fingersAndKeys, back) against the lab's host: what the
# host was told must be a click, a right click, the letters, a word composed, Ctrl+C and Esc from the bar, a real key.
# SHOTS, SERIAL, HOST, TYPE as in android-app.sh, android-away.sh.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/lab/android-dev.sh"
P=${PORT:-7270}
S=$(mktemp -d "${TMPDIR:-/tmp}/android-ui.XXXXXX")
trap 'kill $H 2>/dev/null; dev_stop; wait 2>/dev/null; rm -rf "$S"' EXIT
H=
dev_start && dev_install || { echo "android-ui: no device, or the app does not build"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
KEY=$(openssl rand -hex 16)
YREMOTE_LAB_LOG_KEYS=1 YREMOTE_LAB_LOG_POINTS=1 YREMOTE_NO_CLIP=1 "$ROOT/build-rel/yremote-lab" host --port "$P" --key "$KEY" --log-input --seconds 110 --dir "$S/h" > "$S/host.log" 2>&1 &
H=$!
RC=0
for t in fingersAndKeys back; do dev_test $t direct "${HOST:-10.0.2.2}:$P" key "$KEY" password "" || RC=1; done
[ -z "${SHOTS:-}" ] || cp "$S"/*.log "$SHOTS/"
want() { if grep -qE "$2" "$S/host.log"; then echo "android-ui: $1: ok"; else echo "android-ui: $1: FAILED"; RC=1; fi; }
want "the pointer moved" "point move"
want "a click" "point down"
want "a letter" "text h"
want "a word composed" "text 你好"
want "a letter taken back" "key 2a down"
want "Ctrl+C from the bar" "key 06 down mods 01"
want "Esc" "key 29 down"
want "a key of a real keyboard" "key 3e down"
exit $RC
