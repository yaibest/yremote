#!/bin/bash
# Sound end to end (the lab's tone, Opus, media tag 12) over netem (30 ms, 1% loss): the level the viewer decodes must
# be the tone's (0.212 for two sines at 0.3), the packets must keep coming (50 a second), the latency stay low.
# Usage: tools/lab/audio-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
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
    END { ok = lv > 0.18 && lv < 0.24 && lat > 0 && lat < 150 && pk > 300; print (ok ? "audio-check ok" : "audio-check FAILED"); exit !ok }' || exit 1
# silence is not sent (plans/09 B3): a tone 1 s in 3, digital silence between; the packets about a third of 50 a second
# (and 100 ms after each tone), the gaps not concealed as losses (only netem's 1 %)
pkill -f "$L host --port 7240"
for i in $(seq 100); do pgrep -f "$L host --port 7240" > /dev/null || break; sleep 0.1; done   # (its port free again)
YREMOTE_LAB_TONE_GAPS=1 "$L" host --port 7240 --key yremote-lab-au1 --seconds 30 --dir "$S/h2" --audio > "$S/h2.log" 2>&1 &
disown -a
sleep 0.7
"$L" view --connect 127.0.0.1:7241 --key yremote-lab-au1 --seconds 9 --dir "$S/v2" --same-clock --audio > "$S/v2.log" 2>&1
line=$(grep "sound:" "$S/v2.log" | tail -1)
echo "$line"
echo "$line" | awk '{ for (i = 1; i <= NF; i++) { if ($i == "packets,") pk = $(i - 1); if ($i == "concealed,") lost = $(i - 1) } }
    END { ok = pk > 100 && pk < 260 && lost < pk / 20 + 3; print (ok ? "audio-check silence ok" : "audio-check silence FAILED"); exit !ok }'
