#!/bin/bash
# Permissions taken back while a viewer is connected (docs/design/security.md): a file on its way stops and no other goes
# out, the next input is dropped, the picture goes on, and the same device does not get them back by coming again.
# Usage: tools/lab/revoke-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/revoke
rm -rf "$S"; mkdir -p "$S"
head -c 30000000 /dev/urandom > "$S/big.bin"
"$L" host --port 7290 --key yremote-lab-rv --seconds 40 --dir "$S/h" --files-dir "$S/recv" --log-input --revoke 3:8,4.5:2 > "$S/h.log" 2>&1 &
HP=$!
"$L" netem --listen 7291 --to 7290 --delay 15 --rate 30 > "$S/n.log" 2>&1 &
NP=$!
trap 'kill $HP $NP 2>/dev/null' EXIT
sleep 0.5
"$L" view --connect 127.0.0.1:7291 --key yremote-lab-rv --seconds 8 --dir "$S/v" --input --send "$S/big.bin" --send-again 5 > "$S/v1.log" 2>&1
"$L" view --connect 127.0.0.1:7291 --key yremote-lab-rv --seconds 2 --dir "$S/v" --input --send "$S/big.bin" > "$S/v2.log" 2>&1
kill $HP; wait $HP 2>/dev/null
status=0
bad() { echo "revoke-check: $1"; status=1; }
[ -e "$S/recv/big.bin" ] && bad "the file came whole"
grep -q "file out FAILED big.bin" "$S/v1.log" || bad "the viewer's file did not stop"
grep -q "cannot send $S/big.bin again" "$S/v1.log" || bad "another file was taken after"
at=$(sed -n 's/.*took back 0x2 at \([0-9]*\) inputs/\1/p' "$S/h.log")
end=$(sed -n 's/^lab host: \([0-9]*\) inputs/\1/p' "$S/h.log")
[ -n "$at" ] && [ "${at:-0}" -gt 5 ] || bad "no inputs before (${at:-none})"
# (the lab counts what is injected; letting go of what was held is one of them, before the count)
[ "${at:-x}" = "${end:-y}" ] || bad "inputs after control was taken back: $at then, $end at the end"
low=$(awk '/^view .* fps/ { a = b; b = $6 } END { print (a < b ? a : b) + 0 }' "$S/v1.log")
awk "BEGIN { exit !($low >= 5) }" || bad "the picture stopped (${low} fps)"
[ "$(grep -c "connected (lab viewer, grant 0x1," "$S/h.log")" = 1 ] || bad "given back by coming again"
grep -Eq "summary.* [1-9][0-9]* decoded" "$S/v2.log" || bad "no picture the second time"
[ $status = 0 ] && echo "revoke-check ok (${at} inputs before, none after; the picture at ${low} fps)" || cat "$S/v1.log" "$S/v2.log" "$S/h.log"
exit $status
