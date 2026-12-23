#!/bin/bash
# The privacy screen (docs/plans/13-remote-tools.md T5), none on this computer's own: a made-up one in the host
# (--privacy fake). On when asked; off within 3 s when the network goes or the viewer is killed; on again by itself when
# the network comes back; the person's end holds for the connection; no without the permission; in the record.
# Usage: tools/lab/privacy-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/privacy
rm -rf "$S"; mkdir -p "$S/h" "$S/g"
status=0
bad() { echo "privacy-check: $1"; status=1; }
K="yremote-lab-pv1"
"$L" host --port 7340 --key $K --password "$K" --tools 512 --privacy fake --dir "$S/h" > "$S/h.log" 2>&1 &
"$L" host --port 7341 --key $K --password "$K" --privacy fake --dir "$S/g" > "$S/g.log" 2>&1 &
python3 -c "import time; print(time.monotonic())" >/dev/null
"$L" netem --listen 7342 --to 7340 --delay 20 --outage-at 6 --outage-for 8 > "$S/n.log" 2>&1 & N0=$(python3 -c "import time; print(time.clock_gettime(time.CLOCK_UPTIME_RAW if hasattr(time, 'CLOCK_UPTIME_RAW') else time.CLOCK_MONOTONIC))")
disown -a
trap 'pkill -f "$L host --port 734"; pkill -f "$L netem --listen 7342"; pkill -f "$L view --connect 127.0.0.1:734"' EXIT
for _ in $(seq 1 80); do grep -q "listening on" "$S/h.log" && break; sleep 0.1; done; sleep 0.3; grep -q "listening on" "$S/h.log" || { echo "privacy-check: no host"; cat "$S/h.log"; exit 1; }
until_line() { for _ in $(seq 1 $((${3:-10} * 10))); do grep -q "$1" "$2" && return 0; sleep 0.1; done; return 1; }
at() { sed -n "s/^lab [a-z]*: privacy $1.* at \([0-9.]*\)/\1/p" "$2" | sed -n "${3:-1}p"; }

# the network gone, and back
"$L" view --connect 127.0.0.1:7342 --key $K --password "$K" --dir "$S/v1" --seconds 30 --privacy > "$S/v1.log" 2>&1 &
until_line "privacy on" "$S/v1.log" || bad "it did not come on"
sleep 13
off=$(at off "$S/h.log" 1)
took=$(awk "BEGIN { printf \"%.2f\", ${off:-999999} - $N0 - 6 }")
awk "BEGIN { exit !($took > 0 && $took < 3.3) }" || bad "off $took s after the network went"
n=$(grep -c "privacy on" "$S/h.log"); [ "$n" = 2 ] || until_line "neverthere" "$S/h.log" 6; n=$(grep -c "privacy on" "$S/h.log")
[ "$n" = 2 ] || bad "it did not come back with the network ($n)"

# the system's own screen over it, and the person's end; asked again: no
touch "$S/h/pv-hole"; until_line "privacy hole" "$S/v1.log" 3 || bad "the viewer is not told that it does not cover"
rm "$S/h/pv-hole"; touch "$S/h/pv-esc"; until_line "privacy off: ended there" "$S/v1.log" 3 || bad "the viewer is not told that it was ended"
rm "$S/h/pv-esc"; sleep 2.5
[ "$(grep -c "privacy on" "$S/h.log")" = 2 ] || bad "on again after the person ended it"
pkill -TERM -f "$L view --connect 127.0.0.1:7342"; sleep 0.5

# the viewer killed
"$L" view --connect 127.0.0.1:7340 --key $K --password "$K" --dir "$S/v2" --seconds 30 --privacy > "$S/v2.log" 2>&1 & V=$!
until_line "privacy on" "$S/v2.log" || bad "a new connection may not have it"
k=$(python3 -c "import time; print(time.clock_gettime(time.CLOCK_UPTIME_RAW if hasattr(time, 'CLOCK_UPTIME_RAW') else time.CLOCK_MONOTONIC))"); kill -9 $V
sleep 3.5
off=$(sed -n "s/^lab host: privacy off at \([0-9.]*\)/\1/p" "$S/h.log" | tail -1)
kt=$(awk "BEGIN { printf \"%.2f\", ${off:-0} - $k }")
awk "BEGIN { exit !($kt > 0 && $kt < 3) }" || bad "off $kt s after the viewer was killed"

# not opened there
"$L" view --connect 127.0.0.1:7341 --key $K --password "$K" --dir "$S/v3" --seconds 4 --privacy > "$S/v3.log" 2>&1
grep -q "privacy off: denied" "$S/v3.log" || bad "not denied without the permission"
grep -q "privacy" "$S/g.log" && bad "asked of the system without the permission"
sleep 0.5
grep -c '"privacy"' "$S/h/records.jsonl" | grep -q "^[34]$" || bad "the record: $(grep '"privacy"' "$S/h/records.jsonl")"
[ $status = 0 ] || { grep -h privacy "$S"/*.log; exit 1; }
echo "privacy-check ok (off ${took} s after the network went, ${kt} s after the viewer was killed)"
[ -n "${KEEP:-}" ] || rm -rf "$S"
