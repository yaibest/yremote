#!/bin/bash
# The film: site/film/render.sh [en] [zh]      -> tmp/site-film/<lang>.mp4 (65 s, 1920 x 1080, 60 fps, sound)
# From the takes (site/tools/takes.sh). JOBS (3) parts at once, each whole groups of pictures, joined without encoding again.
#   render.sh --look <lang>    -> tmp/site-film/look-<lang>.jpg, a frame every second and a half
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
O=$ROOT/tmp/site-film; JOBS=${JOBS:-3}; ALL=$((65 * 60))
mkdir -p "$O"; cd "$ROOT/site/film"
FW="-framework CoreFoundation -framework CoreText -framework ImageIO -framework CoreGraphics"
clang -std=c99 -O3 -Wall -Wextra $FW film.c -o "$O/film"
raw="-s 1920x1080 -f rawvideo -pix_fmt bgra"
if [ "${1:-}" = --look ]; then
    "$O/film" "$2" "$ROOT/tmp/site-takes/$2" "${3:-45}" "${4:-$ALL}" "${5:-90}" | ffmpeg -y -v error $raw -r 1 -i - -vf 'scale=640:-1:flags=lanczos,tile=5x9:padding=6' -frames:v 1 -q:v 3 "$O/look-$2.jpg"
    exit
fi
[ $# -gt 0 ] || set -- en zh
clang -std=c99 -O3 -Wall -Wextra score.c -o "$O/score"
"$O/score" | ffmpeg -v error -y -f f32le -ar 48000 -ac 2 -i - -c:a pcm_s24le "$O/score.wav"
for l in "$@"; do
    list=$O/$l.txt; : > "$list"; pids=()
    step=$(( (ALL / JOBS + 59) / 60 * 60 ))
    for ((i = 0; i * step < ALL; i++)); do
        a=$((i * step)); b=$((a + step < ALL ? a + step : ALL))
        echo "file '$O/$l-$i.mp4'" >> "$list"
        ( "$O/film" "$l" "$ROOT/tmp/site-takes/$l" $a $b | ffmpeg -y -v error $raw -r 60 -i - \
            -vf 'scale=out_color_matrix=bt709:out_range=tv:flags=accurate_rnd+full_chroma_int,format=yuv420p' -an \
            -c:v libx264 -threads 3 -crf 15 -preset fast -bf 0 -colorspace bt709 -color_primaries bt709 -color_trc bt709 -g 60 -sc_threshold 0 -keyint_min 60 \
            "$O/$l-$i.mp4" ) & pids+=($!)
    done
    for p in "${pids[@]}"; do wait "$p"; done
    ffmpeg -nostdin -y -v error -f concat -safe 0 -i "$list" -i "$O/score.wav" -map 0:v -map 1:a -c:v copy -c:a aac -b:a 256k -shortest -movflags +faststart \
        -metadata title="$([ "$l" = zh ] && echo 'YRemote：任何一台电脑，就在眼前' || echo 'YRemote: Any computer. Right here.')" "$O/$l.mp4"
    rm -f "$O/$l"-[0-9]*.mp4 "$list"
    echo "film: $O/$l.mp4 $(ffprobe -v error -show_entries format=duration,size -of csv=p=0 "$O/$l.mp4")"
done
