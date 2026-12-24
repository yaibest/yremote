#!/bin/bash
# Several displays (docs/design/video.md "多显示器"): the lab's host with two (synth: 1920x1080 and 1280x720), a viewer
# that asks for the second at 3 s; the second unplugged at 9 s (the viewer back on the first, 1920x1080), the first's
# resolution 1600x900 at 15 s. Each picture size must come, no frame fail; the pointer's moves and clicks all along fall
# on the display shown: the first, the second, the first again. At the same time another pair: the second
# display chosen, the host gone and started again: the viewer is back on the second, not on the main one. Usage: tools/lab/displays-check.sh [build]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
B=${1:-build-rel}
L="$(cd "$(dirname "$0")/../.." && pwd)/$B/yremote-lab"
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-displays.XXXXXX")
YREMOTE_LAB_DISPLAYS=2 YREMOTE_LAB_UNPLUG_S=9 YREMOTE_LAB_RESIZE_S=15 YREMOTE_LAB_LOG_POINTS=1 "$L" host --port 7263 --key yremote-displays --seconds 40 --log-input \
    --dir "$S/h" > "$S/h.log" 2>&1 &
HP=$!
(   YREMOTE_LAB_DISPLAYS=2 "$L" host --port 7264 --key yremote-displays --seconds 7 --dir "$S/h2" > "$S/h2.log" 2>&1
    YREMOTE_LAB_DISPLAYS=2 "$L" host --port 7264 --key yremote-displays --seconds 11 --dir "$S/h2" > "$S/h3.log" 2>&1 ) &
RP=$!
(   sleep 1.5; "$L" view --connect 127.0.0.1:7264 --key yremote-displays --seconds 16 --dir "$S/v2" --display-at 2:1 > "$S/v2.log" 2>&1 ) &
KP=$!
sleep 1.5
"$L" view --connect 127.0.0.1:7263 --key yremote-displays --seconds 21 --moves --dir "$S/v" --display-at 3:1 > "$S/v.log" 2>&1
kill $HP 2>/dev/null; wait $HP 2>/dev/null
wait $KP; wait $RP 2>/dev/null
ok=1
grep -q "the picture is 1280x720 now" "$S/h3.log" || { echo "displays-check: after a reconnect not on the display chosen"; tail -5 "$S/h3.log" "$S/v2.log"; ok=0; }
for want in "displays 2, showing 0" "picture 1920x1080" "picture 1280x720" "displays 1, showing 0" "picture 1600x900"; do
    grep -q "lab view: $want" "$S/v.log" || { echo "displays-check: missing \"$want\""; ok=0; }
done
grep -q "0 failed" "$S/v.log" || { echo "displays-check: frames failed"; ok=0; }
# (in order: the second, then back on the first, then the new resolution)
order=$(grep -oE "picture [0-9]+x[0-9]+" "$S/v.log" | tr '\n' ' ')
case "$order" in *"1280x720"*"1920x1080"*"1600x900"*) ;; *) echo "displays-check: pictures in the wrong order: $order"; ok=0 ;; esac
for w in move "(down|up)"; do   # (the displays they fell on, in turn)
    seq=$(grep -aoE "point $w on [0-9]+" "$S/h.log" | awk '{ print $NF }' | uniq | tr '\n' ' ')
    [ "$seq" = "0 1 0 " ] || { echo "displays-check: $w on the displays: $seq(wanted 0 1 0)"; ok=0; }
done
if [ $ok = 1 ]; then echo "displays-check ok ($order)"; rm -rf "$S"; exit 0; fi
tail -20 "$S/v.log"; grep -E "displays|picture" "$S/h.log"
exit 1
