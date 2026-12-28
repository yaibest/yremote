#!/bin/bash
# The Android app's fingers, buttons, mouse and keys (apps/android/uitest AppTest) against the lab's host: what the host was
# told must be what they did. A phone (fingersAndKeys, back), then the same emulator with a tablet's screen (tablet) and a
# keyboard and a trackpad (android-input.sh), worked from here when the test says it is ready.
#   tools/lab/android-ui.sh [phone] [tablet]      (none: both)
# SHOTS, SERIAL, HOST, TYPE as in android-app.sh, android-away.sh.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
. "$ROOT/tools/lab/android-dev.sh"
. "$ROOT/tools/lab/android-input.sh"
P=${PORT:-7270}
S=$(mktemp -d "${TMPDIR:-/tmp}/android-ui.XXXXXX")
trap 'kill $(jobs -p) 2>/dev/null; dev_stop; wait 2>/dev/null; rm -rf "$S"' EXIT
dev_start && dev_install || { echo "android-ui: no device, or the app does not build"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
KEY=$(openssl rand -hex 16)
WANT=${*:-phone tablet}
ALL=${SHOTS:-}
RC=0
host() {
    YREMOTE_LAB_LOG_KEYS=1 YREMOTE_LAB_LOG_POINTS=1 YREMOTE_NO_CLIP=1 "$ROOT/build-rel/yremote-lab" host --port "$P" --key "$KEY" --log-input --seconds 320 --dir "$S/h" > "$S/$1.log" 2>&1 &
    H=$!
}
want() { if grep -qE "$3" "$S/$1.log"; then echo "android-ui: $1: $2: ok"; else echo "android-ui: $1: $2: FAILED"; RC=1; fi; }
count() { local k; k=$(grep -cE "$4" "$S/$1.log"); if [ "$k" = "$3" ]; then echo "android-ui: $1: $2: ok"; else echo "android-ui: $1: $2: FAILED ($k, not $3)"; RC=1; fi; }
run() { SHOTS=${ALL:+$ALL/$1} dev_test "$2" direct "${HOST:-10.0.2.2}:$P" key "$KEY" password "" || RC=1; }

if [[ $WANT == *phone* ]]; then
    host phone
    run phone fingersAndKeys
    run phone back
    kill $H; wait $H 2>/dev/null
    want phone "the pointer moved" "point move"
    count phone "clicks and drags on the pad and on the picture, nothing while only watching" 5 "point down .* button 1"
    count phone "right clicks" 1 "point down .* button 2"
    count phone "the middle button" 1 "point down .* button 3"
    want phone "every window (Ctrl+Up)" "key 52 down mods 01"
    want phone "a key of a phone on its side" "key 3c down"
    if [ "$(grep -cE "key 1a down" "$S/phone.log")" -ge 10 ]; then echo "android-ui: phone: a drawn key held: ok"; else echo "android-ui: phone: a drawn key held: FAILED"; RC=1; fi
    count phone "Ctrl for one key" 1 "key 1b down mods 01"
    count phone "... and no more" 1 "key 1b down mods 00"
    count phone "Shift that stays" 2 "key 1d down mods 02"
    if grep -E "key (04|0f) " "$S/phone.log" | head -2 | grep -c down | grep -qx 2; then echo "android-ui: phone: two keys at once: ok"; else echo "android-ui: phone: two keys at once: FAILED"; RC=1; fi
    want phone "F5 of the other page" "key 3e down"
    want phone "Cmd+C of the shortcuts" "key 06 down mods 08"
    want phone "a letter" "text h"
    want phone "a word composed" "text 你好"
    want phone "a letter taken back" "key 2a down"
    want phone "Ctrl+C from the bar" "key 06 down mods 01"
    want phone "Esc" "key 29 down"
    want phone "a key of a keyboard" "key 3f down"
fi
if [[ $WANT == *tablet* ]]; then
    seen() { for i in $(seq 120); do adb_ shell ls "/sdcard/Android/media/best.yai.yremote.uitest/$1.png" > /dev/null 2>&1 && return; sleep 0.5; done; }
    [ "$SERIAL" != emulator-5580 ] || dev_size 1280x800          # (a device: one that is a tablet)
    adb_ shell rm -f "/sdcard/Android/media/best.yai.yremote.uitest/*.png"
    inputs_start
    host tablet
    (
        seen keys-1
        press 29 46; press 15; press 108; HOLD=1.2 press 30        # Ctrl+C, Tab, down, a held
        swipe_pad 1000 1200 1800 1000                                            # one finger: the pointer
        CLICK=1 swipe_pad 1800 1200 1820 1200
        CLICK=1 swipe_pad 1500 1200 1520 1200 2300 1200 2320 1200                # two, pressed down: a right click
        swipe_pad 1500 1800 1500 900 2300 1800 2300 900                          # two: scrolled
        sleep 2
        swipe_pad 1800 1200 800 1200 2200 1200 3200 1200                         # two that part: larger here
        seen keys-2
        press 16; press 29 45                                                    # q, Ctrl+X
    ) &
    run tablet tablet
    kill $H; wait $H 2>/dev/null
    inputs_stop
    [ "$SERIAL" != emulator-5580 ] || dev_size
    want tablet "the pointer moved" "point move"
    count tablet "a click and a drag, one of the trackpad's, none through the panel" 3 "point down .* button 1"
    count tablet "right clicks: the mouse's, the trackpad's" 2 "point down .* button 2"
    want tablet "the wheel" "point wheel .* notches"
    want tablet "the trackpad's two fingers" "point wheel .* fine"
    want tablet "Ctrl+C is the Mac's Cmd+C" "key 06 down mods 08"
    want tablet "a drawn key" "key 3b down"
    want tablet "Tab" "key 2b down"
    want tablet "the arrow" "key 51 down"
    want tablet "a letter as its key" "key 04 down"
    if [ "$(grep -cE "key 04 down" "$S/tablet.log")" -ge 5 ]; then echo "android-ui: tablet: held, it comes again and again: ok"; else echo "android-ui: tablet: held, it comes again and again: FAILED"; RC=1; fi
    want tablet "a letter by the input method" "text q"
    want tablet "Ctrl+X still keys" "key 1b down mods 08"
    count tablet "that letter not as a key too" 0 "key 14 down"
fi
[ -z "$ALL" ] || cp "$S"/*.log "$ALL/"
[ $RC = 0 ] && echo "android-ui ok"
exit $RC
