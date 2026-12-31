#!/bin/bash
# Every page, menu and dialog of the window as pictures, to compare before and after a change of the look: the shared
# libraries moved, a part of YKit changed. Usage: tools/shots.sh <out dir> [build dir] [names, a regular expression]
#   the build is a Release one (build-rel): with ASan an access password takes seconds, and the picture is taken before
#   THEME=light (dark), LANG_UI=en-US (zh-CN; the clicks are placed for it), SCALE=2 (1), JOBS=5, PORT=7710 (two runs at once: another)
# The window never comes on the screen and takes no focus (YREMOTE_TAKE_STILLS); devices and sessions are made up
# (YREMOTE_DEMO), the pages that need a computer reach one of the lab's on this one (yremote-lab host, a made-up
# picture). Data folders, homes and files are temporary; of this computer only the names of its disks (the files page) and its permissions show. About half a minute a theme.
set -u
cd "$(dirname "$0")/.."
OUT=${1:?out dir}; B=${2:-build-rel}; ONLY=${3:-.}
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
[ -d "$B" ] && B=$(cd "$B" && pwd) || { echo "shots: no $B"; exit 1; }
APP="$B/YRemote.app/Contents/MacOS/YRemote"; LAB="$B/yremote-lab"
[ -x "$APP" ] || APP="$B/yremote"
THEME=$(printf '%s' "${THEME:-dark}" | tr a-z A-Z)
T=$(mktemp -d "${TMPDIR:-/tmp}/yremote-shots.XXXXXX")
trap 'kill $(cat "$T"/*.pid 2>/dev/null) 2>/dev/null; rm -rf "$T"' EXIT
PORT=${PORT:-7710}
[ "${LANG_UI:-zh-CN}" = zh-CN ] && ME=我的笔记本 || ME="My laptop"

# the steps of a shot (src/app/main.c test_input): "m X Y" the pointer, "c X Y" a click, "r X Y" the right button,
# "w N" the wheel, "k KEY MODS", "t TEXT"; a third of a second apart, the picture last. FROM: when the first one is
steps() {   # name, steps separated by ;
    python3 -I - "$1" "${2:-}" "${FROM:-1}" <<'P'
import sys
name, steps, t, out = sys.argv[1], sys.argv[2], float(sys.argv[3]), []
def at(s, dt):
    global t
    out.append("%.2f %s" % (t, s)); t += dt
for s in filter(None, (x.strip() for x in steps.split(";"))):
    k, _, rest = s.partition(" ")
    if k in "cr":
        at("m " + rest, .1); at("dD"[k == "r"], .1); at("uU"[k == "r"], .35)
    elif k == "w":
        for _ in range(abs(int(rest))): at("w %d" % (1 if int(rest) > 0 else -1), .03)
        t += .4
    else: at(s, .3)
t += .35
at("s " + name, .3); at("q", 0)
print(";".join(out))
P
}
run() {   # name, steps, env...
    local n=$1 s=$2; shift 2
    local D=$T/$n; mkdir -p "$D/data" "$D/home"
    [ -z "${RECORDS:-}" ] || cp "$T/records.jsonl" "$T/trusted.json" "$T/keymap.txt" "$D/data/"
    [ -z "${PLATFORM:-}" ] || echo '{}' > "$D/data/platform.json"
    env HOME="${HOME_OF:-$D/home}" YREMOTE_DEMO=1 YREMOTE_NAME="$ME" YREMOTE_LANG="${LANG_UI:-zh-CN}" YREMOTE_DATA_DIR="$D/data" \
        YREMOTE_MEDIA_DIR="$D/home" YREMOTE_TEST_NO_ASK=1 YREMOTE_NO_TRAY=1 YREMOTE_NO_CLIP=1 YREMOTE_NO_OPEN=1 CUI_SCALE="${SCALE:-1}" "YREMOTE_$THEME=1" \
        YREMOTE_TAKE_STILLS="$OUT" YREMOTE_WINDOW="${WIN:-1200x780}" YREMOTE_TEST_INPUT="$(steps "$n" "$s")" "$@" "$APP" > "$T/$n.log" 2>&1
    [ -s "$OUT/$n.png" ] || { echo "shots: no $n"; tail -3 "$T/$n.log"; }
}
wait_free() { while [ "$(jobs -rp | wc -l)" -ge "${JOBS:-5}" ]; do sleep .1; done; }
shot() { [[ $1 =~ $ONLY ]] || return 0; rm -f "$OUT/$1.png"; wait_free; run "$@" & }
# with a computer of the lab's behind the first card, opened at the start
live() {
    [[ $1 =~ $ONLY ]] || return 0
    rm -f "$OUT/$1.png"; wait_free; PORT=$((PORT + 2))
    live_one "$PORT" "$@" &
}
live_one() {
    local port=$1 n=$2; shift
    HOME=$T/there SHELL=/bin/zsh ZDOTDIR=$T/there YREMOTE_NO_CLIP=1 "$LAB" host --port "$port" --key "shots-key-$port" --password "shots_password_$port" --tools 1984 --privacy fake --power fake \
        --size 1920x1200 --fps 30 --files-dir "$T/there" --dir "$T/h$port" > "$T/h$port.log" 2>&1 &
    local h=$!; echo $h > "$T/$port.pid"
    for _ in $(seq 100); do grep -q "listening on" "$T/h$port.log" && break; sleep .1; done
    FROM=${FROM:-5} HOME_OF=$T/here run "$@" YREMOTE_DEMO_REAL="381642905=127.0.0.1:$port shots-key-$port shots_password_$port" YREMOTE_TEST_OPEN=381642905 \
        YREMOTE_TEST_THERE="$T/there/Harbor"
    kill $h; wait $h 2>/dev/null
}

mkdir -p "$T/there/Harbor"/{Footage,Renders,Sound} "$T/here/Deliverables" "$T/here/Reference"
for f in harbor-final.mp4 harbor-poster.png color-notes.pdf shot-list.xlsx; do head -c 90000 /dev/zero > "$T/there/Harbor/$f"; done
for f in brief.pdf storyboard.key logo.svg; do head -c 40000 /dev/zero > "$T/here/$f"; done
echo "PROMPT='studio %1~ > '; HISTFILE=; cd ~/Harbor" > "$T/there/.zshrc"
N=$(date +%s); K=0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef
for i in 9 8 7 6 5 4 3 2; do
    echo "{\"t\":$((N - i * 4000)),\"k\":\"start\",\"peer\":\"618 204 736\",\"name\":\"Mac mini\",\"way\":1,\"perms\":31}"
    echo "{\"t\":$((N - i * 4000 + 900)),\"k\":\"end\",\"peer\":\"618 204 736\",\"name\":\"Mac mini\",\"secs\":900}"
done > "$T/records.jsonl"
echo "[{\"peer\":\"$K\",\"name\":\"Mac mini\",\"perms\":31,\"at\":$((N - 90000))}]" > "$T/trusted.json"

printf 'preset 1\nmap 39 29\n' > "$T/keymap.txt"   # (CapsLock is Esc)

# the pages
shot home ""
shot home-search "c 480 92;t mac"
shot home-none "c 480 92;t zzz"
shot home-tip "m 533 176"
shot home-hover "m 400 235"
WIN=760x520 shot home-small ""
shot no-sidebar "" YREMOTE_NO_SIDEBAR=1
shot new "" YREMOTE_PAGE=new
shot new-full "c 653 170;t 192.168.1.9:7300;c 581 241;c 653 205;t K7MP-4RQX" YREMOTE_PAGE=new
for i in 0 8 16 24 40; do RECORDS=1 shot "me-$i" "m 735 500;w -$i" YREMOTE_PAGE=me; done
for h in link code pw; do PLATFORM=1 shot "me-login-$h" "" YREMOTE_PAGE=me YREMOTE_TEST_LOGIN=$h; done
shot me-refused "" YREMOTE_TEST_REFUSED=key
shot me-password "c 1031 441" YREMOTE_PAGE=me
# the menus
shot menu-card "c 559 175"
shot menu-card-offline "c 1142 175"
shot menu-session "r 120 375"
shot menu-select "c 966 703" YREMOTE_PAGE=me
# the dialogs
shot ask "" YREMOTE_TEST_ASK=1
WIN=760x520 shot ask-small "" YREMOTE_TEST_ASK=1
shot rename "" YREMOTE_TEST_RENAME=381642905
shot reenroll "" YREMOTE_TEST_REFUSED=key YREMOTE_TEST_REENROLL_ASK=1
RECORDS=1 shot clear-records "m 735 500;w -16;c 1032 470" YREMOTE_PAGE=me
RECORDS=1 shot clear-local "m 735 500;w -24;c 1039 535" YREMOTE_PAGE=me
shot qr "" YREMOTE_TEST_QR=1
WIN=760x520 shot qr-small "" YREMOTE_TEST_QR=1
# a computer in front
live conn ""
for k in 0 1 2 3 4 5; do FROM=6 live "cc$k" "" YREMOTE_TEST_CC=$k; done
live security "" YREMOTE_TEST_SECURITY=1
live menu-resolution "c 1046 292" YREMOTE_TEST_CC=1
live details "" YREMOTE_TEST_DETAILS=1
live immersive "" YREMOTE_TEST_IMMERSIVE=1
live menu-tab "c 629 32"
live power "" YREMOTE_TEST_KEEP=power
live files "" YREMOTE_TEST_TAB=2
live menu-files "r 900 300" YREMOTE_TEST_TAB=2
live menu-places "c 700 72" YREMOTE_TEST_TAB=2
WIN=900x620 live files-small "" YREMOTE_TEST_TAB=2
live trash "c 900 300;k 5 0" YREMOTE_TEST_TAB=2
live term "" YREMOTE_TEST_TAB=4
FROM=7 live paste "" YREMOTE_TEST_TAB=4 YREMOTE_TEST_PASTE=$'cd ~/Harbor\nls -la\nrm -rf Renders\n'
live ports "" YREMOTE_TEST_TAB=64
live ports-list "c 524 167;c 1057 273" YREMOTE_TEST_TAB=64            # (SSH filled in, added)
live ports-edit "c 524 167;c 1057 273;c 1038 175" YREMOTE_TEST_TAB=64  # (and its pencil)
wait
echo "$(ls "$OUT"/*.png | wc -l | tr -d ' ') pictures in $OUT"
