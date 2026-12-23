#!/bin/bash
# Terminals (docs/plans/13-remote-tools.md T3) over a long way (netem: 120 ms round trip, 20 Mbit/s) with the picture
# running: a typed character's way back in one while the other runs `yes`, the picture's frames; an outage, then the same
# shell again by its token and not by a wrong one; a shell as the person logged in, with none of YRemote's own environment.
# Usage: tools/lab/term-check.sh [build dir]     OUT=60 (s): the plan's outage; shorter by default (tests/run.sh)
set -u
export YREMOTE_NO_CLIP=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/term
OUT=${OUT:-15}
rm -rf "$S"; mkdir -p "$S"
status=0
bad() { echo "term-check: $1"; status=1; }
K="yremote-lab-tm1"
"$L" host --port 7320 --key $K --password "$K" --tools 128 --dir "$S/h" > "$S/h.log" 2>&1 &
"$L" netem --listen 7321 --to 7320 --delay 60 --rate 20 > "$S/n1.log" 2>&1 &
"$L" netem --listen 7322 --to 7320 --delay 60 --rate 20 --outage-at 7 --outage-for "$OUT" > "$S/n2.log" 2>&1 &
disown -a
trap 'pkill -f "$L host --port 7320"; pkill -f "$L netem --listen 732"' EXIT
for _ in $(seq 1 80); do grep -q "listening on" "$S/h.log" && break; sleep 0.1; done; sleep 0.3; grep -q "listening on" "$S/h.log" || { echo "term-check: no host"; cat "$S/h.log"; exit 1; }
"$L" view --connect 127.0.0.1:7322 --key $K --password "$K" --dir "$S/v2" --seconds $((OUT + 60)) --no-pic --term outage > "$S/v2.log" 2>&1 &
V2=$!
"$L" view --connect 127.0.0.1:7321 --key $K --password "$K" --dir "$S/v1" --seconds 60 --term bench > "$S/v1.log" 2>&1
"$L" view --connect 127.0.0.1:7320 --key $K --password "$K" --dir "$S/v3" --seconds 30 --no-pic --term 'run:echo "I am $(whoami), $(env | grep -c YREMOTE_) of its own"; exit 0' > "$S/v3.log" 2>&1
wait $V2
ms() { sed -n "s/.*term echo $1: .* p50 \([0-9.]*\) .*/\1/p" "$S/v1.log"; }
alone=$(ms alone); yes=$(ms "beside yes")
{ [ -n "$alone" ] && [ -n "$yes" ] && awk "BEGIN { exit !($yes <= $alone + 40) }"; } || bad "the echo beside yes: ${yes:-none} ms (alone ${alone:-none})"
fps=$(sed -n 's/.*delivered *\([0-9.]*\) fps.*/\1/p' "$S/v1.log")
awk "BEGIN { exit !(${fps:-0} >= 45) }" || bad "the picture: ${fps:-0} fps"
for w in "its shell the same one" "a wrong token brings nothing back" "the right one does"; do grep -q "$w" "$S/v2.log" || bad "outage: not \"$w\""; done
grep -q "I am $(whoami), 0 of its own" "$S/v3.log" || bad "the shell is not the person's, or has our environment"
[ $status = 0 ] || { tail -n 12 "$S"/v?.log "$S/h.log"; exit 1; }
echo "term-check ok (echo $alone ms alone, $yes ms beside yes; the picture $fps fps; back after $OUT s)"
[ -n "${KEEP:-}" ] || rm -rf "$S"
