#!/bin/bash
# A take: the real window (YREMOTE_TAKE, src/app/take.h) connected to the lab's real hosts on this computer, through
# netem, with made desktops as their screens (site/film/desk.c). The window is never on the screen and takes no focus
# (take_unseen): this computer can be used meanwhile. Nothing of the person's is shown, read or changed: a data
# folder, a home and a disk of its own.
#   site/tools/take.sh <en|zh> <scene> [--stills]     -> tmp/site-takes/<lang>/<scene>.mkv, <still>.png
# The scenes are site/tools/scenes.txt: "name window" lines, then their steps (YREMOTE_TEST_INPUT, src/app/main.c).
# First: cmake --build build-rel; site/tools/desks.sh. TAKE_FPS (60), TAKE_KEEP=1 keeps the logs.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L=$1; SC=$2; STILLS=${3:-}
OUT=$ROOT/tmp/site-takes/$L; DESKS=$ROOT/tmp/site-takes/desks
LAB=$ROOT/build-rel/yremote-lab; APP=$ROOT/build-rel/YRemote.app/Contents/MacOS/YRemote
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-take.XXXXXX")
mkdir -p "$OUT" "$S/data"
PIDS=(); DISK=
done_with() {
    for p in ${PIDS[@]+"${PIDS[@]}"}; do kill "$p" 2>/dev/null || true; done
    wait 2>/dev/null || true
    [ -z "$DISK" ] || hdiutil detach -quiet -force "$DISK" || true
    if [ -n "${TAKE_KEEP:-}" ]; then echo "take: logs in $S"; else rm -rf "$S"; fi
}
trap done_with EXIT
# the scene: its window, its steps in this language ({zh|en} picks one)
SCENE=$(python3 -I "$ROOT/site/tools/scene.py" "$SC" "$L")
WIN=${SCENE%% *}; STEPS=${SCENE#* }
# the other computers' disk: a small image, so that paths read as a studio's, not as this computer's
hdiutil create -quiet -size 8g -type SPARSE -fs APFS -volname Studio "$S/studio"
DISK=/Volumes/Studio
[ ! -e "$DISK" ] || { echo "take: $DISK is there already"; DISK=; exit 1; }
hdiutil attach -quiet -nobrowse "$S/studio.sparseimage"
touch "$DISK/.metadata_never_index"     # (Spotlight leaves it alone)
"$ROOT/site/tools/demo-files.sh" "$DISK" "$L"
name() { [ "$L" = zh ] && echo "$1" || echo "$2"; }
# (a window recorded is slower than one looked at: the hosts' films go by its clock, not by this computer's)
[ -n "$STILLS" ] || export YREMOTE_LAB_CLOCK=$S/clock
host() {   # port, name, desk, more...
    local port=$1 n=$2 desk=$3; shift 3
    HOME=$DISK/home SHELL=/bin/zsh ZDOTDIR=$DISK/home YREMOTE_LAB_NAME="$n" YREMOTE_NO_CLIP=1 "$LAB" host --port "$port" --key take-key-$port --password "take_password_$port" --tools 1984 --privacy fake --power fake \
        --src "$DESKS/$desk.mp4" --size 1920x1200 --fps 60 --files-dir "$DISK/home/Downloads" --dir "$S/h$port" "$@" > "$S/h$port.log" 2>&1 & PIDS+=($!)
    "$LAB" netem --listen $((port + 1)) --to "$port" --delay 6 > "$S/n$port.log" 2>&1 & PIDS+=($!)
}
YREMOTE_LAB_FROM=5 host 7660 "$(name 办公室工作站 "Office workstation")" office
host 7670 "$(name "渲染节点 02" "Render node 02")" render
host 7680 "$(name "家里的 Mac mini" "Home Mac mini")" home
for p in 7660 7670 7680; do for _ in $(seq 100); do grep -q "listening on" "$S/h$p.log" && break; sleep .1; done; done
THEME=DARK; [ -z "${TAKE_LIGHT:-}" ] || THEME=LIGHT
REAL="381642905=127.0.0.1:7661 take-key-7660 take_password_7660;736412862=127.0.0.1:7671 take-key-7670 take_password_7670;618204736=127.0.0.1:7681 take-key-7680 take_password_7680"
run() {     # (in a subshell of its own, which becomes the program: stopped with the rest)
    exec env HOME=$DISK/Laptop YREMOTE_LANG=$([ "$L" = zh ] && echo zh-CN || echo en-US) YREMOTE_DEMO=1 YREMOTE_DEMO_REAL="$REAL" YREMOTE_NAME="$(name 我的笔记本 "My laptop")" \
    YREMOTE_DATA_DIR="$S/data" YREMOTE_TEST_NO_ASK=1 YREMOTE_NO_TRAY=1 YREMOTE_NO_CLIP=1 YREMOTE_WINDOW=$WIN CUI_SCALE=2 YREMOTE_$THEME=1 \
    YREMOTE_TEST_THERE="$DISK/Projects/Harbor" YREMOTE_TAKE_STILLS="$OUT" YREMOTE_TAKE_FPS=${TAKE_FPS:-60} YREMOTE_TEST_INPUT="$STEPS" "$@" "$APP" > "$S/app.log" 2>&1
}
fits() { [ "$1" = "$((2 * ${WIN%x*}))x$((2 * ${WIN#*x}))" ] || { echo "take: $SC: the window came out $1, not twice $WIN"; exit 1; }; }
if [ -n "$STILLS" ]; then
    ( run env )
    fits "$(ffprobe -v error -show_entries stream=width,height -of csv=p=0:s=x "$OUT/$SC.png")"
else
    mkfifo "$S/frames"
    ( run env YREMOTE_TAKE="$S/frames" YREMOTE_TAKE_CLOCK="$S/clock" ) & A=$!; PIDS+=($A)
    for _ in $(seq 600); do [ -s "$S/frames.size" ] && break; kill -0 $A 2>/dev/null || break; sleep .1; done
    [ -s "$S/frames.size" ] || { echo "take: no frames"; tail -5 "$S/app.log"; exit 1; }
    read -r w h fps < "$S/frames.size"
    fits "${w}x$h"
    ffmpeg -y -v error -f rawvideo -pix_fmt rgba -s "${w}x$h" -r "$fps" -i "$S/frames" -c:v libx264 -preset ultrafast -crf 10 -g 30 -pix_fmt yuv444p "$OUT/$SC.part.mkv"
    wait $A || true
    mv "$OUT/$SC.part.mkv" "$OUT/$SC.mkv"
fi
grep -hE "^take:" "$S/app.log" || true
