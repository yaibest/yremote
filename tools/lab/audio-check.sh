#!/bin/bash
# Sound end to end (the lab's tone, Opus, media tag 12) over netem (30 ms, 1% loss): the level the viewer decodes must
# be the tone's (0.212 for two sines at 0.3), the packets must keep coming (50 a second), the latency stay low.
# Usage: tools/lab/audio-check.sh [build dir]
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/audio
rm -rf "$S"; mkdir -p "$S"
"$L" host --port 7240 --key yremote-lab-au1 --seconds 30 --dir "$S/h" --audio > "$S/h.log" 2>&1 &
"$L" netem --listen 7241 --to 7240 --delay 30 --jitter 5 --loss 1 > "$S/n.log" 2>&1 &
disown -a
trap 'pkill -f "$L host --port 7240"; pkill -f "$L netem --listen 7241"' EXIT
sleep 0.7
"$L" view --connect 127.0.0.1:7241 --key yremote-lab-au1 --seconds 8 --dir "$S/v" --same-clock --audio > "$S/v.log" 2>&1
line=$(grep "sound:" "$S/v.log" | tail -1)
echo "$line"
echo "$line" | awk '{ for (i = 1; i <= NF; i++) { if ($i == "level") lv = $(i + 1); if ($i == "latency") lat = $(i + 1); if ($i == "packets,") pk = $(i - 1) } }
    END { ok = lv > 0.18 && lv < 0.24 && lat > 0 && lat < 150 && pk > 300; print (ok ? "audio-check ok" : "audio-check FAILED"); exit !ok }'
