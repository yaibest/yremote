#!/bin/bash
# Files over a relay-like path (netem: 30 ms, 30 Mbit/s): a 20 MB file sent while the picture runs, cut after 3 s (the
# viewer quits), sent again (resumed: the host keeps the part), the copy compared. Usage: tools/lab/files-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/files
rm -rf "$S"; mkdir -p "$S"
head -c 20000000 /dev/urandom > "$S/big file.bin"
"$L" host --port 7230 --key yremote-lab-ft1 --seconds 60 --dir "$S/h" --files-dir "$S/recv" > "$S/h.log" 2>&1 &
"$L" netem --listen 7231 --to 7230 --delay 30 --rate 30 > "$S/n.log" 2>&1 &
disown -a
trap 'pkill -f "$L host --port 7230"; pkill -f "$L netem --listen 7231"' EXIT
sleep 0.7
"$L" view --connect 127.0.0.1:7231 --key yremote-lab-ft1 --seconds 3 --dir "$S/v" --send "$S/big file.bin" > "$S/v1.log" 2>&1
part=$(ls -la "$S/recv" | awk '/\.part/ { print $5 }')
"$L" view --connect 127.0.0.1:7231 --key yremote-lab-ft1 --seconds 12 --dir "$S/v" --send "$S/big file.bin" > "$S/v2.log" 2>&1
fps=$(awk '/^view/ { f=$6 } END { print f+0 }' "$S/v2.log")
if cmp -s "$S/big file.bin" "$S/recv/big file.bin" && [ -n "$part" ]; then
    echo "files-check ok (cut at ${part} bytes, resumed; the picture at ${fps} fps at the end)"
    # the record: the file, where it is and how long (security.md "记录")
    grep -q '"k":"file".*"bytes":20000000,.*"what":"[^"]*/recv/big file.bin"' "$S/h/records.jsonl" || { echo "files-check FAILED: not in the record"; cat "$S/h/records.jsonl"; exit 1; }
else
    echo "files-check FAILED (part: ${part:-none})"; grep file "$S/v1.log" "$S/v2.log" "$S/h.log"; exit 1
fi
