#!/bin/bash
# The service end to end on this machine (host.md): `yremote-lab service --spawn` (its session process the lab's agent,
# the synthetic source), a viewer through it, the session process killed and started again, a viewer again. Exits 1
# when a viewer did not get pictures. Last, a viewer that connects out through the service's instance (its pipe for
# windows) to another host. Usage: tools/lab/service-check.sh [build dir]   (env LAB_TMP: a scratch dir)
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
S=${LAB_TMP:-$(mktemp -d)}/service
rm -rf "$S"; mkdir -p "$S/d"
printf 'yremote-lab-svc' > "$S/d/direct-key"
PORT=7210
head -c 3000000 /dev/urandom > "$S/a file.bin"
YREMOTE_FILES_DIR="$S/recv" YREMOTE_SERVICE_DIR="$S/d" YREMOTE_AUTO_ALLOW=1 "$B/yremote-lab" service --dir "$S/d" --port $PORT --spawn > "$S/service.log" 2>&1 &
SP=$!
trap 'kill $SP 2>/dev/null; wait 2>/dev/null' EXIT
sleep 1.5
view() {
    "$B/yremote-lab" view --connect 127.0.0.1:$PORT --key yremote-lab-svc --seconds "$1" --dir "$S/v" --same-clock --send "$S/a file.bin" "${@:2}" 2>&1 |
        grep -E "summary|captured->decoded" | tee -a "$S/view.log"
}
status=0
out=$(view 5); echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures through the service"; status=1; }
cmp -s "$S/a file.bin" "$S/recv/a file.bin" || { echo "service-check: the file did not come (service -> session -> user's process)"; status=1; }
pkill -9 -f "yremote-lab --agent --dir $S/d"
sleep 1.5
out=$(view 4); echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures after the session process restarted"; status=1; }
grep -c "session process ended" "$S/service.log" | grep -q 1 || { echo "service-check: the restart was not seen"; status=1; }
# a new direct key (conf.h yr_conf_rekey_ask, as the granted host's "rekey" does): the service up again with it, in place
: > "$S/d/rekey"
for i in $(seq 100); do [ "$(grep -c 'service: up' "$S/service.log")" -ge 2 ] && break; sleep 0.1; done
key=$(cat "$S/d/direct-key")
[ "$key" != yremote-lab-svc ] && [ ${#key} -ge 12 ] && [ ! -e "$S/d/rekey" ] || { echo "service-check: no new direct key"; status=1; }
sleep 1
out=$(view 3 --wait 8)
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in" && { echo "service-check: the old key still gets in"; status=1; }
out=$("$B/yremote-lab" view --connect 127.0.0.1:$PORT --key "$key" --seconds 4 --dir "$S/v" --same-clock 2>&1 | grep -E "summary|captured->decoded"); echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures with the new key"; status=1; }
# a viewer through the service's instance (the windows' pipe) to another host
"$B/yremote-lab" host --port 7212 --key yremote-lab-svc2 --seconds 15 --dir "$S/h2" > "$S/h2.log" 2>&1 &
HP=$!
sleep 0.5
out=$(YREMOTE_SERVICE_DIR="$S/d" "$B/yremote-lab" view --via service --connect 127.0.0.1:7212 --key yremote-lab-svc2 --seconds 4 \
      --dir "$S/v2" --same-clock 2>&1 | tee "$S/v2.log" | grep -E "summary|captured->decoded")
echo "$out"
echo "$out" | grep -qE "summary: [a-z0-9-]+, [1-9][0-9]* frames in, [1-9]" || { echo "service-check: no pictures through the service's instance"; status=1; }
kill $HP 2>/dev/null
[ $status = 0 ] && echo "service-check ok"
exit $status
