#!/bin/bash
# Files and folders as tasks over a long path (netem: 120 ms round trip, 100 Mbit/s; docs/plans/13-remote-tools.md T1): a
# folder of small files each way with the picture running, a 20000-entry folder listed, and one big file, without a
# picture, cut by an outage and gone on with. All compared byte for byte; a link to its own parent is in each folder.
# Usage: tools/lab/tasks-check.sh [build dir]     FILES=5000 BIG=1000 (MB): the plan's; smaller by default (tests/run.sh)
set -u
export YREMOTE_NO_CLIP=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/tasks
FILES=${FILES:-1000}; BIG=${BIG:-60}; RATE=${RATE:-100}
rm -rf "$S"; mkdir -p "$S/in" "$S/up" "$S/down"
python3 - "$S" "$FILES" "$BIG" <<'PY'
import os, sys
s, n, big = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
for d in ('many', 'back'):
    for i in range(n):
        p = f'{s}/in/{d}/{i // 200}'
        if i % 200 == 0: os.makedirs(p)
        with open(f'{p}/{i}.dat', 'wb') as f: f.write(os.urandom(4096))
    os.symlink('..', f'{s}/in/{d}/loop')
os.makedirs(f'{s}/in/wide')
for i in range(20000): open(f'{s}/in/wide/{i}', 'w').close()
with open(f'{s}/in/big.bin', 'wb') as f:
    for i in range(big): f.write(os.urandom(1000000))
PY
status=0
bad() { echo "tasks-check: $1"; status=1; }
K="yremote-lab-tk1"
"$L" host --port 7310 --key $K --password "$K" --tools 64 --dir "$S/h" --files-dir "$S/recv" > "$S/h.log" 2>&1 &
"$L" netem --listen 7311 --to 7310 --delay 60 --rate "$RATE" > "$S/n1.log" 2>&1 &
"$L" netem --listen 7312 --to 7310 --delay 60 --rate "$RATE" --outage-at 4 --outage-for 14 > "$S/n2.log" 2>&1 &
disown -a
trap 'pkill -f "$L host --port 7310"; pkill -f "$L netem --listen 731"' EXIT
for _ in $(seq 1 80); do grep -q "listening on" "$S/h.log" && break; sleep 0.1; done; sleep 0.3; grep -q "listening on" "$S/h.log" || { echo "tasks-check: no host"; cat "$S/h.log"; exit 1; }
"$L" view --connect 127.0.0.1:7312 --key $K --password "$K" --dir "$S/v3" --seconds 600 --no-pic --put "$S/in/big.bin" --into "$S/up" > "$S/v3.log" 2>&1 &
BIGV=$!
"$L" view --connect 127.0.0.1:7311 --key $K --password "$K" --dir "$S/v1" --seconds 120 --put "$S/in/many" --into "$S/up" > "$S/v1.log" 2>&1
"$L" view --connect 127.0.0.1:7311 --key $K --password "$K" --dir "$S/v2" --seconds 120 --get "$S/in/back" --into "$S/down" --fs-list "$S/in/wide" > "$S/v2.log" 2>&1
wait $BIGV
for p in many:up back:down; do   # (a link is not followed and not copied)
    diff -r "$S/in/${p%:*}" "$S/${p#*:}/${p%:*}" 2>&1 | grep -v ": loop$" > "$S/d"
    [ -s "$S/d" ] && { bad "${p%:*}: not the same"; head -3 "$S/d"; }
done
cmp -s "$S/in/big.bin" "$S/up/big.bin" || bad "the big file: not the same"
[ "$(grep -c "task put lost" "$S/v3.log")" -ge 2 ] || bad "the big file was not cut"
for v in v1 v2; do
    t=$(sed -n 's/.*task .* done after \([0-9.]*\) s.*/\1/p' "$S/$v.log")
    fps=$(sed -n 's/^view *\([0-9.]*\)s .* \([0-9.]*\) fps.*/\1 \2/p' "$S/$v.log" | awk '$1 > 4 { n++; s += $2 } END { print n ? int(s / n) : 0 }')
    eval "${v}_t=${t:-none} ${v}_fps=$fps"
    { [ -n "$t" ] && awk "BEGIN { exit !($t <= 60) }"; } || bad "$v: not done in 60 s (${t:-never})"
done
list=$(sed -n 's/.*listed 20000 entries (0 more) in \([0-9]*\) ms, status 0/\1/p' "$S/v2.log")
{ [ -n "$list" ] && [ "$list" -le 2000 ]; } || bad "the list: ${list:-none} ms"
[ $status = 0 ] || { tail -n 4 "$S"/v?.log "$S/h.log"; exit 1; }
echo "tasks-check ok ($FILES files put in $v1_t s at $v1_fps fps, got in $v2_t s at $v2_fps fps; 20000 entries in $list ms;" \
     "$BIG MB cut and gone on with: $(sed -n 's/.*task put done after \([0-9.]*\) s.*/\1/p' "$S/v3.log") s)"
[ -n "${KEEP:-}" ] || rm -rf "$S"
