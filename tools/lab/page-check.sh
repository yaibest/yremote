#!/bin/bash
# New pages (docs/lab.md "翻到新的一页"): the synthetic source shows another page of small text or a photograph every two
# seconds (pages.c), 3298x1854, 原画, 40 ms round trip, twice at the same time:
#   narrow  8 Mbit/s, 1 % lost: a page is there within a moment, a little blurred, and sharp soon after
#   large   50 Mbit/s with an encoder that takes no floor (YREMOTE_NO_FLOOR): photographs of more than the viewer's window
#           takes; such a frame is not sent (it would never arrive), a smaller one is there at once
# Before 2026-12-25 pages came after seconds here, the photographs never. Usage: tools/lab/page-check.sh [build]; about 16 s
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
B=${1:-build-rel}
L="$(cd "$(dirname "$0")/../.." && pwd)/$B/yremote-lab"
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-page.XXXXXX")
run() {   # name, port, netem's options
    "$L" host --port "$2" --key yremote-page --size 3298x1854 --motion 5 --seconds 24 --dir "$S/$1-h" > "$S/$1-h.log" 2>&1 &
    local hp=$!
    "$L" netem --listen $(($2 + 1)) --to "$2" $3 > "$S/$1-n.log" 2>&1 &
    local np=$!
    sleep 0.6
    "$L" view --connect 127.0.0.1:$(($2 + 1)) --key yremote-page --size 3298x1854 --motion 5 --same-clock --quality 2 --area 3298x1854 --seconds 14 --wait 8 \
        --dir "$S/$1-v" > "$S/$1.log" 2>&1
    kill $hp $np 2>/dev/null; wait $hp $np 2>/dev/null
}
run narrow 7276 "--rate 8 --loss 1 --delay 20" &
YREMOTE_NO_FLOOR=1 run large 7278 "--rate 50 --loss 0.5 --delay 20" &
wait
ok=1
fail() { echo "page-check: $1"; ok=0; }
# "  new pages   6, shown after p50 205 max 212 ms, sharp 6 after p50 708 max 1857 ms, missed 0, wrong 0"
for n in narrow large; do
    line=$(grep "^  new pages" "$S/$n.log")
    set -- $(echo "$line" | tr -cd '0-9 \n')   # (n, 50, p50, max, sharp ones, 50, p50, max, missed, wrong)
    if [ $# != 10 ]; then fail "$n: no pages"; continue; fi
    [ "$1" -ge 4 ] && [ "$9" = 0 ] && [ "${10}" = 0 ] || fail "$n: pages that never came"
    [ "$3" -le 450 ] && [ "$4" -le 1200 ] || fail "$n: a page is there too late"
    [ "$5" -ge $(($1 / 2)) ] && [ "$7" -le 1500 ] || fail "$n: pages stay blurred"
done
grep -q "too large to send" "$S/large-h.log" || fail "large: no frame was too large, nothing is tested"
if [ $ok = 1 ]; then for n in narrow large; do echo "page-check $n: $(grep "^  new pages" "$S/$n.log" | sed 's/^ *//')"; done; echo "page-check ok"; rm -rf "$S"; exit 0; fi
for n in narrow large; do echo "-- $n"; sed -n '/=== pages/,$p' "$S/$n.log"; grep -aE "too large|gave no frame" "$S/$n-h.log" | cut -c1-160 | tail -5; done
echo "page-check FAILED ($S)"
exit 1
