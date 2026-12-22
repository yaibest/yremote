#!/bin/bash
# The control page's screenshots in demo mode (YREMOTE_DEMO: made-up sessions, nothing reached, a temporary data
# folder), for comparing before and after a change that should not change the picture (the page moved into
# libyremote, plan 12 E4): tools/shots.sh <out dir> [build dir]. Each shot is the window YREMOTE_SHOT_S in.
set -u
cd "$(dirname "$0")/.."
OUT=${1:?out dir}; B=${2:-build}
mkdir -p "$OUT"
APP="$B/YRemote.app/Contents/MacOS/YRemote"
[ -x "$APP" ] || APP="$B/yremote"
shot() {   # name, env...
    local name=$1; shift
    local D; D=$(mktemp -d)
    env YREMOTE_DEMO=1 YREMOTE_DATA_DIR="$D" YREMOTE_TEST_NO_ASK=1 YREMOTE_NO_TRAY=1 YREMOTE_SHOT="$OUT/$name.png" \
        YREMOTE_SHOT_S=${SHOT_S:-6} YREMOTE_WINDOW=${WIN:-1280x800} "$@" "$APP" > "$OUT/$name.log" 2>&1
    rm -rf "$D"
}
shot conn YREMOTE_PAGE=conn
for k in 0 1 2 3 4 5; do shot "cc$k" YREMOTE_PAGE=conn YREMOTE_TEST_CC=$k; done
shot security YREMOTE_PAGE=conn YREMOTE_TEST_SECURITY=1
shot details YREMOTE_PAGE=conn YREMOTE_TEST_DETAILS=1
shot immersive YREMOTE_PAGE=conn YREMOTE_TEST_IMMERSIVE=1
shot small YREMOTE_PAGE=conn YREMOTE_WINDOW=900x600
shot home
ls "$OUT"/*.png | wc -l
