#!/bin/bash
# The pointer from the program's window to what the host injects, on the display shown (docs/design/input.md): the hand
# over the first of two displays, the next one by its shortcut with the hand at rest (the host's pointer goes there at
# once: a wheel would work there), a click without moving, one after moving, then the first again by its tab and a click at
# the very place of the last one. The window is not brought to the front and the person's mouse goes through it: the hand is
# the test's (YREMOTE_TEST_INPUT). macOS, a desktop; about 14 s. Not in tests/run.sh, which opens no window.
# Usage: tools/lab/point-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1 YREMOTE_NO_TRAY=1 YREMOTE_TEST_NO_ASK=1 YREMOTE_LAB_LOG_POINTS=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build}
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-point.XXXXXX")
mkdir -p "$S/app" "$S/h"
YREMOTE_LAB_DISPLAYS=2 "$ROOT/build-rel/yremote-lab" host --port 7298 --key yremote-lab-point --log-input --seconds 40 --dir "$S/h" > "$S/h.log" 2>&1 &
HP=$!
sleep 0.7
# (k 28 12: CUI_KEY_N with CUI_MOD_SUPER | CUI_MOD_ALT; 412 26: the first display's tab in the 1280x800 window)
YREMOTE_DATA_DIR=$S/app YREMOTE_DIRECT_PORT=7299 YREMOTE_CONNECT="127.0.0.1:7298 yremote-lab-point" \
    YREMOTE_TEST_INPUT="6 m 800 450;6.6 k 28 12;7.4 d;7.6 u;8 m 700 420;8.2 d;8.4 u;9 m 412 26;9.2 d;9.4 u;10 m 700 420;10.2 d;10.4 u" \
    YREMOTE_SHOT=$S/shot.png YREMOTE_SHOT_S=11.5 "$B/YRemote.app/Contents/MacOS/YRemote" > "$S/app.log" 2>&1
kill "$HP" 2>/dev/null; wait "$HP" 2>/dev/null
# (a move only where it goes to another display; the host moves by itself before each button, to the place it carries)
got=$(grep -aoE "point (move|down|up) on [0-9]+" "$S/h.log" | awk 'BEGIN { on = "none" } $2 != "move" || $4 != on { print $2 $4 } { on = $4 }' | tr '\n' ' ')
want="move0 move1 down1 up1 down1 up1 move0 down0 up0 "
# (the move at the switch, then the host's own before the click: one alone means the switch said nothing)
rest=$(grep -aoE "point (move|down) on 1" "$S/h.log" | awk '$2 == "down" { exit } { n++ } END { print n + 0 }')
if [ "$got" = "$want" ] && [ "$rest" -ge 2 ]; then echo "point-check ok"; rm -rf "$S"; exit 0; fi
echo "point-check FAILED ($S)"; echo "  wanted $want"; echo "  came   $got"; echo "  moves on the second display before the first click: $rest (2 wanted)"; exit 1
