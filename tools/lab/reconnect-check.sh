#!/bin/bash
# Reconnecting (transport.md "路径和重连"), on this machine: the host restarted (its session drops and comes back), the
# network gone for 3 s (netem), the network gone for 20 s (the host drops the idle viewer; it asks again). Each: the
# viewer must decode pictures after the break by itself. Usage: tools/lab/reconnect-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
S=${LAB_TMP:-$(mktemp -d)}/reconnect
rm -rf "$S"; mkdir -p "$S"
L="$B/yremote-lab"
status=0
# decoded count at the last line vs at the line closest to `at` seconds: grew after the break
grew_after() {   # file, seconds
    awk -v at="$2" '/^view/ { t=$2+0; d=$0; sub(/.*decoded /,"",d); d=d+0; if (t<=at) before=d; last=d } END { exit !(last>before) }' "$1"
}
cleanup() { pkill -f "$L host --port 7220" 2>/dev/null; pkill -f "$L netem --listen 7221" 2>/dev/null; }
trap cleanup EXIT

# 1. the host restarted
("$L" host --port 7220 --key yremote-lab-rc1 --seconds 5 --dir "$S/h" > "$S/h1.log" 2>&1; sleep 1
 "$L" host --port 7220 --key yremote-lab-rc1 --seconds 12 --dir "$S/h" > "$S/h2.log" 2>&1) &
sleep 1
"$L" view --connect 127.0.0.1:7220 --key yremote-lab-rc1 --seconds 14 --dir "$S/v" > "$S/v1.log" 2>&1
wait
if grew_after "$S/v1.log" 7; then echo "reconnect: host restarted: ok"; else echo "reconnect: host restarted: FAILED"; status=1; fi

# 2, 3. the network gone
for out in 3 20; do
    "$L" host --port 7220 --key yremote-lab-rc1 --seconds $((out + 20)) --dir "$S/h" > "$S/h.log" 2>&1 &
    "$L" netem --listen 7221 --to 7220 --delay 15 --outage-at 4 --outage-for $out > "$S/n.log" 2>&1 &
    disown -a   # (killed by cleanup: no "Terminated" lines)
    sleep 0.7
    "$L" view --connect 127.0.0.1:7221 --key yremote-lab-rc1 --seconds $((out + 14)) --dir "$S/v" > "$S/v$out.log" 2>&1
    cleanup; sleep 0.5
    if grew_after "$S/v$out.log" $((out + 6)); then echo "reconnect: $out s outage: ok"; else echo "reconnect: $out s outage: FAILED"; status=1; fi
done
[ $status = 0 ] && echo "reconnect-check ok"
exit $status
