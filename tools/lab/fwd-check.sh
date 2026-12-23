#!/bin/bash
# Forwarded ports (docs/plans/13-remote-tools.md T4): over a long way (netem: 120 ms round trip) with the picture running,
# a download beside a connection nobody reads and an echo, the bytes the same; an outage, then the same port again; the
# addresses that may not be reached refused and written down.
# Usage: tools/lab/fwd-check.sh [build dir]     MB=1024: the plan's download; 40 by default (tests/run.sh)
set -u
export YREMOTE_NO_CLIP=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/fwd
MB=${MB:-40}
rm -rf "$S"; mkdir -p "$S"
status=0
bad() { echo "fwd-check: $1"; status=1; }
K="yremote-lab-fw1"
"$L" host --port 7330 --key $K --password "$K" --tools 256 --dir "$S/h" > "$S/h.log" 2>&1 &
"$L" netem --listen 7331 --to 7330 --delay 60 > "$S/n1.log" 2>&1 &
"$L" netem --listen 7332 --to 7330 --delay 10 --outage-at 6 --outage-for 12 > "$S/n2.log" 2>&1 &
python3 "$ROOT/tools/lab/fwd_peer.py" serve 17340 & SERVER=$!
disown -a
trap 'pkill -f "$L host --port 7330"; pkill -f "$L netem --listen 733"; pkill -f "$L view --connect 127.0.0.1:733"; kill $SERVER 2>/dev/null' EXIT
for _ in $(seq 1 80); do grep -q "listening on" "$S/h.log" && break; sleep 0.1; done; sleep 0.3; grep -q "listening on" "$S/h.log" || { echo "fwd-check: no host"; cat "$S/h.log"; exit 1; }
up() { for _ in $(seq 1 150); do grep -q "forwarding up" "$1" && return; sleep 0.1; done; bad "the channel did not come ($1)"; }
back() { python3 - "$1" <<'P'   # an echo through the port, tried until it works
import socket, sys, time
for _ in range(60):
    try:
        s = socket.create_connection(("127.0.0.1", int(sys.argv[1])), 5); s.settimeout(12); s.sendall(b"echo\nhello")
        if s.recv(5) == b"hello": print("yes"); break
    except OSError: pass
    time.sleep(0.5)
P
}
# (one rule leads to another rule's own port: the way on to a third computer)
LAN=$(ipconfig getifaddr en0 2>/dev/null || echo 192.168.1.1)
"$L" view --connect 127.0.0.1:7332 --key $K --password "$K" --dir "$S/v2" --seconds 60 --no-pic \
    --fwd "17342:localhost:17340,17343:1.1.1.1:80,17344:169.254.169.254:80,17345:$LAN:22,17346:127.0.0.1:17342,17347:127.0.0.1:17348,17340:127.0.0.1:1" > "$S/v2.log" 2>&1 &
up "$S/v2.log"
for p in 17343 17344 17345 17346 17347; do python3 -c "
import socket; s = socket.create_connection(('127.0.0.1', $p), 5); s.settimeout(15)
try: print(len(s.recv(1)))
except OSError: print(0)" >> "$S/no.log"; done
[ "$(tr -d '\n' < "$S/no.log")" = 00000 ] || bad "a connection that should be refused was not"
[ "$(back 17342)" = yes ] || bad "nothing through the port"
sleep 12   # (the outage)
"$L" view --connect 127.0.0.1:7331 --key $K --password "$K" --dir "$S/v1" --seconds 900 --fwd "17341:localhost:17340" > "$S/v1.log" 2>&1 &
up "$S/v1.log"
[ "$(back 17342)" = yes ] || bad "the port does not work again after the outage"
sleep 2
python3 "$ROOT/tools/lab/fwd_peer.py" measure 17341 "$MB" 2 > "$S/m.log" || bad "the download: $(cat "$S/m.log")"
pkill -TERM -f "$L view --connect 127.0.0.1:7331"
sleep 1
fps=$(sed -n 's/^view .* \([0-9.]*\) fps.*/\1/p' "$S/v1.log" | tail -3 | sort -n | head -1)
awk "BEGIN { exit !(${fps:-0} >= 45) }" || bad "the picture: ${fps:-0} fps"
for w in "rule 1: not allowed" "rule 2: not allowed" "rule 3: the local network is closed" "rule 4: a port of its own" "rule 5: nothing there" "rule 6 its port is taken"; do
    grep -q "$w" "$S/v2.log" || bad "the viewer was not told: $w"; done
pkill -TERM -f "$L view --connect 127.0.0.1:7332"
sleep 1; pkill -TERM -f "$L host --port 7330"; sleep 1.5
R="$S/h/records.jsonl"
for w in '"1.1.1.1:80".*"public"' '"169.254.169.254:80".*"public"' "\"$LAN:22\".*\"lan\"" '"127.0.0.1:17342".*"ours"' '"localhost:17340"'; do
    grep '"fwd"' "$R" | grep -q "$w" || bad "not in the record: $w"; done
[ $status = 0 ] || { tail -n 14 "$S"/v?.log "$S/h.log"; grep fwd "$R"; exit 1; }
echo "fwd-check ok ($(cat "$S/m.log"); the picture $fps fps)"
[ -n "${KEEP:-}" ] || rm -rf "$S"
