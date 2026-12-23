#!/bin/bash
# Recording and power (docs/plans/13-remote-tools.md T6), this computer not restarted: --power fake. A restart counts
# down, can be taken back, is refused without the permission, says when the system does not allow it, and is in the
# record. A recording goes on over an outage in one file, plays when the viewer is killed in the middle of it, and takes
# nothing from the picture. Usage: tools/lab/keep-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/keep
rm -rf "$S"; mkdir -p "$S/h" "$S/g" "$S/m1" "$S/m2" "$S/m3"
status=0
bad() { echo "keep-check: $1"; status=1; }
K="yremote-lab-kp1"
host() { "$L" host --port 7350 --key $K --password "$K" --tools 1024 --power fake --dir "$S/h" >> "$S/h.log" 2>&1 & }
host
"$L" host --port 7351 --key $K --password "$K" --power fake --dir "$S/g" > "$S/g.log" 2>&1 &
"$L" netem --listen 7352 --to 7350 --delay 20 --outage-at 5 --outage-for 5 > "$S/n.log" 2>&1 &
disown -a
trap 'pkill -f "$L host --port 735"; pkill -f "$L netem --listen 7352"; pkill -f "$L view --connect 127.0.0.1:735"' EXIT
for _ in $(seq 1 80); do grep -q "listening on" "$S/h.log" && break; sleep 0.1; done; sleep 0.3; grep -q "listening on" "$S/h.log" || { echo "keep-check: no host"; cat "$S/h.log"; exit 1; }
view() { local d=$1 p=$2; shift 2; "$L" view --connect 127.0.0.1:"$p" --key $K --password "$K" --dir "$S/$d" "$@" > "$S/$d.log" 2>&1; }
file_of() { ls "$S/$1"/*.mp4 2>/dev/null | head -1; }
plays() {   # FILE FRAMES: every frame of it decoded, when ffmpeg is here
    command -v ffprobe >/dev/null || return 0
    local n; n=$(ffprobe -v error -count_frames -show_entries stream=nb_read_frames -of csv=p=0 "$1" 2>&1 | tr -d ,)
    [ "$n" = "$2" ] || bad "$2 frames in it, decoded: $n"
}

# a recording over an outage: one file, its length the time that passed
view v1 7352 --seconds 14 --record "$S/m1"
[ "$(ls "$S/m1" | wc -l | tr -d ' ')" = 1 ] || bad "files after an outage: $(ls "$S/m1")"
read -r how n secs <<< "$(python3 "$ROOT/tools/lab/mp4_look.py" "$(file_of m1)")"
[ "$how" = finished ] || bad "not a finished file: $how $n"
awk "BEGIN { exit !($n > 150 && $secs > 12.5 && $secs < 15.5) }" || bad "$n frames, $secs s of 14"
plays "$(file_of m1)" "$n"

# the older codec; the viewer killed in the middle: at most the last second or so is lost
YREMOTE_TEST_H264=1 view v2 7350 --seconds 30 --record "$S/m2" 2>/dev/null & disown; sleep 6
pkill -9 -f "$L view --connect 127.0.0.1:7350"; sleep 0.3
read -r how2 n2 _ <<< "$(python3 "$ROOT/tools/lab/mp4_look.py" "$(file_of m2)")"
[ "$how2" = cut ] && [ "$n2" -gt 150 ] || bad "killed: $how2 $n2"
plays "$(file_of m2)" "$n2"

# a restart: counted down, done, in the record; the picture's rate with a recording beside it
view v3 7350 --seconds 13 --record "$S/m3" --power restart
grep -q "power restart: counting 10" "$S/v3.log" && grep -q "power restart: counting 1$" "$S/v3.log" || bad "not counted down"
grep -q "power restart: doing" "$S/v3.log" && [ "$(grep -c "lab host: power restart" "$S/h.log")" = 1 ] || bad "not restarted"
fps=$(sed -n 's/^  delivered *\([0-9.]*\) fps.*/\1/p' "$S/v3.log")
awk "BEGIN { exit !(${fps:-0} > 50) }" || bad "$fps fps while recording"
# the computer gone after a restart, back 5 s later: the picture again by itself, in the same file
mkdir "$S/m7"; view v7 7350 --seconds 26 --record "$S/m7" --power restart & V=$!
for _ in $(seq 1 200); do grep -q "power restart: doing" "$S/v7.log" 2>/dev/null && break; sleep 0.1; done
pkill -TERM -f "$L host --port 7350"; sleep 5; host; disown; wait $V || bad "the viewer ended with the host's restart"
read -r how7 n7 secs7 <<< "$(python3 "$ROOT/tools/lab/mp4_look.py" "$(file_of m7)")"
[ "$how7" = finished ] && [ "$(ls "$S/m7" | wc -l | tr -d ' ')" = 1 ] && awk "BEGIN { exit !($secs7 > 24 && $n7 > 700) }" || bad "after a restart: $how7 $n7 frames, $secs7 s"
# taken back; not allowed by the system; failed; not opened there
view v4 7350 --seconds 5 --no-pic --power shutdown,back=2
grep -q "power shutdown: stopped" "$S/v4.log" || bad "not taken back"
touch "$S/h/pw-no"; view v5 7350 --seconds 3 --no-pic --power logout; rm "$S/h/pw-no"
grep -q "power logout: not allowed" "$S/v5.log" || bad "the system's no not told"
view v6 7351 --seconds 3 --no-pic --power restart
grep -q "power restart: denied" "$S/v6.log" || bad "not denied without the permission"
[ "$(grep -c "lab host: power" "$S/h.log")" = 2 ] && ! grep -q "lab host: power" "$S/g.log" || bad "done though it was not to be"
# another computer started from it; where it is said only to one who may
view v8 7350 --seconds 3 --no-pic --wake 02:00:00:00:00:01
grep -q "wake sent" "$S/v8.log" && grep -q "lab host: wake 02:00:00:00:00:01" "$S/h.log" || bad "not started from there"
view v9 7351 --seconds 3 --no-pic --wake 02:00:00:00:00:01
grep -q "wake denied" "$S/v9.log" && grep -q "networks 0" "$S/v9.log" || bad "wake without the permission"
sleep 0.5
[ "$(grep '"k":"power"' "$S/h/records.jsonl" | grep -vc '"what":"wake"')" = 3 ] && grep '"what":"shutdown"' "$S/h/records.jsonl" | grep -q 'taken back' || bad "the record: $(grep '"power"' "$S/h/records.jsonl")"
[ $status = 0 ] || { grep -h "power\|recording" "$S"/*.log; [ -n "${KEEP:-}" ] && echo "$S"; exit 1; }
echo "keep-check ok (a recording over an outage: $n frames, $secs s; one cut short: $n2 frames; $fps fps beside it)"
[ -n "${KEEP:-}" ] || rm -rf "$S"
