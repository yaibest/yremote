#!/bin/bash
# One scenario on this machine: the lab's host, an impaired path (netem) and a viewer; the host's last lines and the
# viewer's summary. Usage: tools/lab/run.sh <name> <seconds> "<netem args>" "<host args>"   (env: LAB_TMP, LAB)
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${LAB:-$ROOT/build-rel/yremote-lab}
S="${LAB_TMP:?set LAB_TMP to a scratch directory}/$1"
rm -rf "$S"; mkdir -p "$S"
T=$2
pkill -f "yremote-lab host --port 7200" 2>/dev/null; sleep 0.3
"$B" host --port 7200 --seconds $((T + 6)) --dir "$S/h" $4 > "$S/host.log" 2>&1 &
HP=$!
NP=
PORT=7200
if [ -n "$3" ]; then
    "$B" netem --listen 7201 --to 7200 $3 > "$S/netem.log" 2>&1 &
    NP=$!
    PORT=7201
fi
sleep 0.5
"$B" view --connect 127.0.0.1:$PORT --seconds "$T" --dir "$S/v" --same-clock ${LAB_VIEW_ARGS:-} > "$S/view.log" 2>&1
kill $HP ${NP:+$NP} 2>/dev/null; wait 2>/dev/null   # (both print their last lines on SIGTERM: the same window)
echo "=== $1: netem [$3] host [$4] ${YREMOTE_NO_LTR:+(no LTR)}"
grep -E "summary|->decoded" "$S/view.log" | grep -v "^  phase"
sed -n '/^=== measures/,$p' "$S/view.log" | tail -n +2
grep -E "^host +[0-9]" "$S/host.log" | tail -1 | cut -c1-300
grep "^host bytes" "$S/host.log" | tail -1
grep "^host tx:" "$S/host.log" | tail -1
[ -n "$NP" ] && grep "bytes out" "$S/netem.log" | tail -1
