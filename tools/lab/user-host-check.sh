#!/bin/bash
# The user's process (docs/design/tools.md): a file each way through it; killed while the picture runs, the picture goes
# on, it is started again and the next file goes through; it ends by itself with the host. Usage: user-host-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/user-host
rm -rf "$S"; mkdir -p "$S"
head -c 4000000 /dev/urandom > "$S/up.bin"
head -c 4000000 /dev/urandom > "$S/down.bin"
"$L" host --port 7280 --key yremote-lab-uh1 --seconds 13 --dir "$S/h" --files-dir "$S/recv" --send "$S/down.bin" > "$S/h.log" 2>&1 &
HP=$!
trap 'kill $HP 2>/dev/null' EXIT
sleep 0.7
"$L" view --connect 127.0.0.1:7280 --key yremote-lab-uh1 --seconds 8 --dir "$S/v" --files-dir "$S/got" --send "$S/up.bin" --send-again 5 > "$S/v.log" 2>&1 &
VP=$!
for i in $(seq 60); do grep -q "file in received up.bin" "$S/h.log" && grep -q "file in received down.bin" "$S/v.log" && break; sleep 0.1; done
sleep 0.3
pkill -9 -f "yremote-lab --user-host --files-dir $S/recv"
wait $VP
status=0
bad() { echo "user-host-check: $1"; status=1; }
cmp -s "$S/up.bin" "$S/recv/up.bin" || bad "the viewer's file did not come"
got=$(find "$S/got" -name down.bin | head -1)
{ [ -n "$got" ] && cmp -s "$S/down.bin" "$got"; } || bad "the host's file did not come"
grep -q "the user's process ended" "$S/h.log" || bad "it was not killed"
cmp -s "$S/up.bin" "$S/recv/up (2).bin" || bad "no file after it came back"
# (the last two reports of 2 s are after it was killed: on a busy machine few frames, never none)
low=$(awk '/^view .* fps/ { a = b; b = $6 } END { print (a < b ? a : b) + 0 }' "$S/v.log")
awk "BEGIN { exit !($low >= 5) }" || bad "the picture stopped (${low} fps at the lowest)"
kill $HP; wait $HP 2>/dev/null
sleep 0.5
pgrep -f "yremote-lab --user-host --files-dir $S/recv" > /dev/null && bad "it stayed after the host ended"
[ $status = 0 ] && echo "user-host-check ok (the picture at ${low} fps at the lowest)"
exit $status
