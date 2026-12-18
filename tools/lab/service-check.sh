#!/bin/bash
# The service end to end on this machine (host.md): `yremote-lab service --spawn` (its session process the lab's agent,
# the synthetic source), a viewer through it, the session process killed and started again, a viewer again. Exits 1
# when a viewer did not get pictures. Usage: tools/lab/service-check.sh [build dir]   (env LAB_TMP: a scratch dir)
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
S=${LAB_TMP:-$(mktemp -d)}/service
rm -rf "$S"; mkdir -p "$S/d"
printf 'yremote-lab-svc' > "$S/d/direct-key"
PORT=7210
YREMOTE_AUTO_ALLOW=1 "$B/yremote-lab" service --dir "$S/d" --port $PORT --spawn > "$S/service.log" 2>&1 &
SP=$!
trap 'kill $SP 2>/dev/null; wait 2>/dev/null' EXIT
sleep 1.5
view() {
    "$B/yremote-lab" view --connect 127.0.0.1:$PORT --key yremote-lab-svc --seconds "$1" --dir "$S/v" --same-clock 2>&1 |
        grep -E "summary|captured->decoded" | tee -a "$S/view.log"
}
status=0
out=$(view 5); echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures through the service"; status=1; }
pkill -9 -f "yremote-lab --agent --dir $S/d"
sleep 1.5
out=$(view 4); echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures after the session process restarted"; status=1; }
grep -c "session process ended" "$S/service.log" | grep -q 1 || { echo "service-check: the restart was not seen"; status=1; }
[ $status = 0 ] && echo "service-check ok"
exit $status
