#!/bin/bash
# The made desktops (site/film/desk.c) -> tmp/site-takes/desks/<name>.mp4. YCode's own take (its tools/site/promo.py, the
# scene "work") is on the office's screen: WORK=<work.mkv>, by default the one beside this checkout. SECONDS_ (22) each.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd); OUT=$ROOT/tmp/site-takes/desks; N=${SECONDS_:-22}
WORK=${WORK:-$ROOT/../ycode/tmp/promo-2/source/media/work.mkv}
mkdir -p "$OUT"
ffmpeg -nostdin -y -v error -i "$WORK" -vf scale=1690:-2:flags=lanczos -c:v libx264 -preset veryfast -crf 8 -pix_fmt yuv444p "$OUT/work-small.mkv"
clang -std=c99 -O3 -Wall -Wextra -framework CoreFoundation -framework CoreText -framework ImageIO -framework CoreGraphics "$ROOT/site/film/desk.c" -o "$OUT/desk"
for d in ${*:-office render home}; do
    "$OUT/desk" $d "$N" "$OUT/work-small.mkv" | ffmpeg -y -v error -s 1920x1200 -f rawvideo -pix_fmt bgra -r 60 -i - \
        -c:v libx264 -preset veryfast -crf 10 -pix_fmt yuv444p -g 60 "$OUT/$d.mp4" &
done
wait
