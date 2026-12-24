#!/bin/bash
# A display's resolution asked for by a viewer (docs/design/video.md, 改被控端显示器的分辨率), on the lab's host with two made-up displays
# (1920x1080, 1280x720): the second to 1024x768, the picture and the list follow, its own again as the viewer leaves; a
# viewer killed: kept a while, then its own; the host started again: the viewer says it again; one that display has not:
# refused; control taken back: its own again at once. The four at the same time, about 25 s. Usage: tools/lab/dmode-check.sh [build]
set -u
export YREMOTE_NO_CLIP=1 YREMOTE_LAB_DISPLAYS=2 YREMOTE_LAB_DMODE_KEEP_S=3
B=${1:-build-rel}
L="$(cd "$(dirname "$0")/../.." && pwd)/$B/yremote-lab"
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-dmode.XXXXXX")
ok=1
host() { local n=$1 p=$2 s=$3; shift 3; "$L" host --port "$p" --key yremote-dmode --seconds "$s" --dir "$S/h$n" "$@" >> "$S/h$n.log" 2>&1; }
view() { local n=$1 p=$2 s=$3; shift 3; "$L" view --connect "127.0.0.1:$p" --key yremote-dmode --seconds "$s" --dir "$S/v$n" "$@" > "$S/v$n.log" 2>&1; }
has() { grep -q "$2" "$S/$1.log" || { echo "dmode-check: $1: missing \"$2\""; ok=0; }; }
( host 1 7271 14 & sleep 1; view 1 7271 6 --display-at 1:1 --mode-at 2.5:1024x768; wait ) &
( host 2 7272 24 & sleep 1; view 2 7272 60 --display-at 1:1 --mode-at 2.5:1024x768 & sleep 6
  pkill -9 -f "$L view --connect 127.0.0.1:7272"; sleep 1; cp "$S/h2.log" "$S/h2early.log"; wait ) 2>/dev/null &
( { host 3 7273 7; cp "$S/h3.log" "$S/h3first.log"; : > "$S/h3.log"; host 3 7273 11; } & sleep 1; view 3 7273 16 --display-at 1:1 --mode-at 2.5:1024x768; wait ) &
( host 4 7274 26 --revoke 20:2 & sleep 1; view 4 7274 6 --mode-at 2:999x999; sleep 3; view 5 7274 12 --mode-at 1:1280x800; wait ) &   # (the second one apart: five pictures starting at once are slow)
wait
has h1 "display 11 to 1024x768, as its viewer asked"
has h1 "the picture is 1024x768 now"
has h1 "display 11 to its own resolution again (its viewer is gone)"
has v1 "display 1 at 1280x720, its own 1280x720, 5 to choose from"
has v1 "display 1 at 1024x768, its own 1280x720, set"
has h2 "display 11 to its own resolution again (its viewer is gone)"
grep -q "to its own" "$S/h2early.log" && { echo "dmode-check: a killed viewer's put back at once"; ok=0; }
has h3first "display 11 to 1024x768, as its viewer asked"
has h3 "display 11 to 1024x768, as its viewer asked"
has h4 "display 10 to 999x999: refused"
has h4 "display 10 to 1280x800, as its viewer asked"
has h4 "display 10 to its own resolution again"
if [ $ok = 1 ]; then echo "dmode-check ok"; rm -rf "$S"; exit 0; fi
echo "dmode-check FAILED ($S)"; for f in "$S"/*.log; do echo "-- $f"; grep -a "display\|picture" "$f" | head -12; done
exit 1
