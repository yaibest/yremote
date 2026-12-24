#!/bin/bash
# The keyboard from the program's window to what the host injects (docs/design/input.md "键盘状态"): a key held as another
# window comes to the front is let go there, a release without its press is not sent, a Mac's Caps Lock is a press each
# time, and with "type with this computer's input method" letters go as text and shortcuts as keys. The window is not
# brought to the front and takes nothing from the keyboard: the keys are the test's (YREMOTE_TEST_INPUT). macOS, a
# desktop; about 20 s. Not in tests/run.sh, which opens no window. Usage: tools/lab/keys-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1 YREMOTE_NO_TRAY=1 YREMOTE_TEST_NO_ASK=1 YREMOTE_LAB_LOG_KEYS=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build}
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-keys.XXXXXX")
status=0
run() {   # NAME PORT INPUT KEYMAP WANTED
    local d=$S/$1; mkdir -p "$d/app" "$d/h"
    [ -n "$4" ] && printf '%s\n' "$4" > "$d/app/keymap.txt"
    "$ROOT/build-rel/yremote-lab" host --port "$2" --key yremote-lab-keys1 --log-input --seconds 40 --dir "$d/h" > "$d/h.log" 2>&1 &
    local hp=$!
    sleep 0.7
    YREMOTE_DATA_DIR=$d/app YREMOTE_DIRECT_PORT=$(($2 + 1)) YREMOTE_CONNECT="127.0.0.1:$2 yremote-lab-keys1" YREMOTE_TEST_INPUT="$3" \
        YREMOTE_SHOT=$d/shot.png YREMOTE_SHOT_S=13 "$B/YRemote.app/Contents/MacOS/YRemote" > "$d/app.log" 2>&1
    kill "$hp" 2>/dev/null
    grep -E "lab host: (key|text)" "$d/h.log" | sed 's/lab host: //' > "$d/got"
    printf '%s\n' "$5" > "$d/want"
    if diff "$d/want" "$d/got" > "$d/diff"; then echo "keys-check: $1 ok"; else echo "keys-check: $1 FAILED ($d; < wanted, > came)"; cat "$d/diff"; status=1; fi
}
C="6 m 800 450;6.2 d;6.4 u"
run keys 7292 "$C;7 K 56 1 1;7.2 K 0 1 1;7.4 f 0;8 K 0 0 0;8.2 f 1;8.6 K 57 1 0;8.8 K 0 1 0;9 K 0 0 0;9.2 K 57 0 0;9.4 K 0 1 0;9.6 K 0 0 0;9.8 t no" "" \
"key e1 down mods 02 caps off
key 04 down mods 02 caps off
key 04 up mods 00 caps ?
key e1 up mods 00 caps ?
key 39 down mods 00 caps on
key 39 up mods 00 caps on
key 04 down mods 00 caps on
key 04 up mods 00 caps on
key 39 down mods 00 caps off
key 39 up mods 00 caps off
key 04 down mods 00 caps off
key 04 up mods 00 caps off" &
P1=$!
run text 7296 "$C;7 K 0 1 0;7.1 K 0 0 0;7.2 t 你好;7.4 K 36 1 0;7.6 K 36 0 0;7.8 K 55 1 8;8 K 8 1 8;8.2 K 8 0 8;8.4 K 55 0 0" "text 1" \
"text 你好
key 28 down mods 00 caps off
key 28 up mods 00 caps off
key e3 down mods 08 caps off
key 06 down mods 08 caps off
key 06 up mods 08 caps off
key e3 up mods 00 caps off" &
P2=$!
wait $P1 && wait $P2
grep -q . "$S"/*/diff && status=1
[ $status = 0 ] && { echo "keys-check ok"; rm -rf "$S"; }
exit $status
