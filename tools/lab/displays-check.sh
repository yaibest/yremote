#!/bin/bash
# Several displays (docs/design/video.md "多显示器"): the lab's host with two (synth: 1920x1080 and 1280x720), a viewer
# that asks for the second at 3 s; the second unplugged at 9 s (the viewer back on the first, 1920x1080), the first's
# resolution 1600x900 at 15 s. Each picture size must come, no frame fail. Usage: tools/lab/displays-check.sh [build]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
B=${1:-build-rel}
L="$(cd "$(dirname "$0")/../.." && pwd)/$B/yremote-lab"
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-displays.XXXXXX")
YREMOTE_LAB_DISPLAYS=2 YREMOTE_LAB_UNPLUG_S=9 YREMOTE_LAB_RESIZE_S=15 "$L" host --port 7263 --key yremote-displays --seconds 40 \
    --dir "$S/h" > "$S/h.log" 2>&1 &
HP=$!
sleep 1.5
"$L" view --connect 127.0.0.1:7263 --key yremote-displays --seconds 21 --dir "$S/v" --display-at 3:1 > "$S/v.log" 2>&1
kill $HP 2>/dev/null; wait $HP 2>/dev/null
ok=1
for want in "displays 2, showing 0" "picture 1920x1080" "picture 1280x720" "displays 1, showing 0" "picture 1600x900"; do
    grep -q "lab view: $want" "$S/v.log" || { echo "displays-check: missing \"$want\""; ok=0; }
done
grep -q "0 failed" "$S/v.log" || { echo "displays-check: frames failed"; ok=0; }
# (in order: the second, then back on the first, then the new resolution)
order=$(grep -oE "picture [0-9]+x[0-9]+" "$S/v.log" | tr '\n' ' ')
case "$order" in *"1280x720"*"1920x1080"*"1600x900"*) ;; *) echo "displays-check: pictures in the wrong order: $order"; ok=0 ;; esac
if [ $ok = 1 ]; then echo "displays-check ok ($order)"; rm -rf "$S"; exit 0; fi
tail -20 "$S/v.log"; grep -E "displays|picture" "$S/h.log"
exit 1
