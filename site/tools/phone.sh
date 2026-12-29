#!/bin/bash
# The phone app for the site and the film: site/tools/phone.sh <en|zh> [phone] [tablet] [android]      (none: all three)
#   -> tmp/site-takes/<lang>/phone-<scene>.mkv (60 fps, the simulator's screen while UITests/SiteTests.swift works it, the
#      fingers drawn by the app, Fingers.swift), phone-<still>.png, tablet-desk.png, android-pad.png
# On simulators without a window ("yremote-ui"; "yremote-ipad-site", its own: the lab's may be left with its apps in windows;
# Android: android-dev.sh's), against a platform and computers of the lab's on this Mac, with the made desktops and files of
# the other takes.
# One at a time: two simulators recorded at once lose pictures. SCENES="wide term": only these of the phone's (open pad files keys wide term).
# First: tools/build-phone.sh ios (and android); (cd apps/ios && xcodegen generate), and
#   xcodebuild build-for-testing -project apps/ios/YRemote.xcodeproj -scheme YRemote -destination "generic/platform=iOS Simulator" \
#       ARCHS=arm64 -skipPackagePluginValidation -skipMacroValidation -derivedDataPath build-phone/dd-ui
# TAKE_KEEP=1 keeps the logs and the recording.
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L=$1; shift; WANT=" ${*:-phone tablet android} "; OUT=$ROOT/tmp/site-takes/$L; B=$ROOT/build-rel/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || { echo "phone: no ycode-platform program ($P)"; exit 1; }
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-phone.XXXXXX"); T=${PORT:-$([ "$L" = zh ] && echo 7760 || echo 7740)}; PIDS=(); HOSTS=(); DISK=; U=; ANDROID=
done_with() {
    [ -z "$ANDROID" ] || { adb_ reverse --remove tcp:$T > /dev/null 2>&1 || true; dev_stop || true; }
    for p in ${PIDS[@]+"${PIDS[@]}"}; do kill "$p" 2>/dev/null || true; done
    wait ${PIDS[@]+"${PIDS[@]}"} 2>/dev/null || true     # (these only: not the emulator, should it still be going)
    [ -z "$DISK" ] || hdiutil detach -quiet -force "$DISK" || true
    [ -z "$U" ] || xcrun simctl shutdown "$U" 2>/dev/null || true
    if [ -n "${TAKE_KEEP:-}" ]; then echo "phone: logs in $S"; else rm -rf "$S"; fi
}
trap done_with EXIT
V=/Volumes/Studio-$T
[ ! -e "$V" ] || { echo "phone: $V is there already"; exit 1; }
hdiutil create -quiet -size 8g -type SPARSE -fs APFS -volname "Studio-$T" "$S/studio"
hdiutil attach -quiet -nobrowse "$S/studio.sparseimage"; DISK=$V
touch "$DISK/.metadata_never_index"     # (Spotlight leaves it alone)
"$ROOT/site/tools/demo-files.sh" "$DISK" "$L"
name() { [ "$L" = zh ] && echo "$1" || echo "$2"; }
mkdir -p "$OUT"
"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $((T+1)) --name "Test platform" --no-tls > "$S/init.log" 2>&1
"$P" account add --data "$S/p" --login lab --password pass1234 > "$S/add.log" 2>&1
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $((T+1)) --udp 127.0.0.1:$((T+1)) --probe-udp 127.0.0.1:$((T+2)) --no-tls > "$S/serve.log" 2>&1 & PIDS+=($!)
for _ in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep .1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log"
clang -O2 -dynamiclib -o "$S/hostname.dylib" "$ROOT/site/tools/hostname.c"
i=0
for n in "$(name 办公室工作站 "Office workstation")" "$(name 工作室电脑 "Studio PC")" "$(name 实验室服务器 "Lab server")"; do     # (the account's: only their names)
    i=$((i + 1)); mkdir -p "$S/o$i"
    DYLD_INSERT_LIBRARIES="$S/hostname.dylib" YREMOTE_LAB_NAME="$n" "$B" account --platform "$S/platform.json" --dir "$S/o$i" --host --login lab:pass1234 --seconds 1500 > "$S/o$i.log" 2>&1 & PIDS+=($!)
done
v() { export "TEST_RUNNER_YREMOTE_$1=$2"; }
host() {   # <which> <port> <name> <desk>: a computer with a picture, reached by its number and code
    local d="$S/$1" n c
    rm -rf "$d"; mkdir -p "$d"; N=$((${N:-0} + 1))     # (another serial each time: the platform takes one that was just online for the same computer, and refuses it)
    DYLD_INSERT_LIBRARIES="$S/hostname.dylib" HOME=$DISK/home SHELL=/bin/zsh ZDOTDIR=$DISK/home YREMOTE_LAB_NAME="$3" YREMOTE_NPF_SERIAL="yremote-site-$N" YREMOTE_LAB_AGAIN=1 YREMOTE_LAB_UNLOCKED=1 YREMOTE_NO_CLIP=1 "$B" host --platform "$S/platform.json" --port "$2" --dir "$d" \
        --files-dir "$DISK/Projects/Harbor" --password "lab password 1" --tools 1984 --privacy fake --power fake --src "$ROOT/tmp/site-takes/desks/$4.mp4" --size 1920x1200 --fps 60 --seconds 1500 > "$d.log" 2>&1 & PIDS+=($!); HOSTS+=($!)
    for _ in $(seq 100); do grep -q "on the platform as" "$d.log" && grep -q "pairing password" "$d.log" && break; sleep .2; done
    n=$(sed -n 's/.*on the platform as \([0-9]*\).*/\1/p' "$d.log" | head -1); c=$(sed -n 's/.*pairing password \([^ ]*\).*/\1/p' "$d.log" | head -1)
    [ -n "$n" ] && [ -n "$c" ] || { echo "phone: $1 is not on the platform"; exit 1; }
    v "$1" "$n"; v "$1_CODE" "$c"
}
v PLATFORM "http://127.0.0.1:$T"; v LOGIN pass1234; v PASSWORD "lab password 1"; v WORDS "$L"; v MARKS "$S/marks"; v FLASH "$S/flash"; v SCENES "${SCENES:-}"; v FOLDER "$DISK/Projects/Harbor"
RC=0

ios() {   # <simulator> <made as> <test>
    local rec= RC1=0 log="$S/$3.log"
    # (a code is good once: each run has hosts of its own)
    case "$3 ${SCENES:-open}" in testPhone*open*|testPhone*pad*|testPhone*files*|testPhone*keys*) host HOME $((T + 4)) "$(name "家里的 Mac mini" "Home Mac mini")" home ;; esac
    host RENDER $((T + 6)) "$(name "渲染节点 02" "Render node 02")" render
    U=$(xcrun simctl list devices available | grep "$1 (" | grep -oE '[0-9A-F-]{36}' | head -1)
    [ -n "$U" ] || U=$(xcrun simctl create "$1" "$2")
    xcrun simctl bootstatus "$U" -b > /dev/null
    xcrun simctl ui "$U" appearance dark
    xcrun simctl status_bar "$U" override --time 10:24 --batteryState charged --batteryLevel 100 --wifiBars 3 --cellularMode active --cellularBars 4 --operatorName ""
    if [ "$3" = testPhone ]; then
        xcrun simctl io "$U" recordVideo --codec hevc --force "$S/phone.mov" > "$S/rec.log" 2>&1 & rec=$!
        for _ in $(seq 100); do grep -q "Recording started" "$S/rec.log" && break; sleep .02; done
    fi
    xcodebuild test-without-building -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote -destination "platform=iOS Simulator,id=$U,arch=arm64" \
        -derivedDataPath "$ROOT/build-phone/dd-ui" -resultBundlePath "$S/$3.xcresult" -only-testing:YRemoteUITests/SiteTests/$3 > "$log" 2>&1 || RC1=$?
    [ -z "$rec" ] || { kill -INT $rec; wait $rec 2>/dev/null || true; }
    grep -E "error:|Executed .* test" "$log" | sort -u | cut -c1-300 | head -8
    "$ROOT/tools/lab/phone-shots.sh" "$S/$3.xcresult" "$S/shots" || true
    xcrun simctl shutdown "$U"; U=
    kill "${HOSTS[@]}" 2>/dev/null || true; wait "${HOSTS[@]}" 2>/dev/null || true; HOSTS=()
    [ $RC1 = 0 ] || RC=1
}
# The recording's clock begins with the first thing that changes on the screen, whenever that was: the app says when it was
# magenta (Fingers.swift), and here is when the recording shows it.
clock() {
    local at
    clang -O2 -Wall -Wno-deprecated-declarations -fobjc-arc -framework AVFoundation -framework CoreMedia -framework CoreVideo -framework Foundation "$ROOT/site/tools/reel.m" -o "$S/reel"
    at=$("$S/reel" "$S/phone.mov" flash) || true
    [ -n "$at" ] && [ -s "$S/flash" ] || { echo "phone: the recording has no flash"; return 1; }
    awk -v p="$at" '{ printf "start %.3f\n", $2 - p }' "$S/flash" >> "$S/marks"
}
clip() {   # <scene> <from: a mark> <seconds> [filter]: a part of the recording, at a steady 60 fps
    local at; at=$(awk -v m="$2" '$1 == "start" { s = $2 } $1 == m { t = $2 } END { if (t) printf "%.3f", t - s }' "$S/marks")
    [ -n "$at" ] || { echo "phone: no $2 in the recording"; RC=1; return; }
    "$S/reel" "$S/phone.mov" "$at" "$3" | ffmpeg -y -v error -f rawvideo -pix_fmt bgra -s "$("$S/reel" "$S/phone.mov" 0 1 size)" -r 60 -i - -an ${4:+-vf "$4"} -c:v libx264 -preset veryfast -crf 9 -g 30 -pix_fmt yuv444p "$OUT/phone-$1.mkv"
}
case $WANT in *" phone "*)
    ios "$(name yremote-ui2 yremote-ui)" "iPhone 16 Pro" testPhone
    clock || exit 1
    for c in "open 9" "pad 7" "files 8" "load 4" "keys 4.2" "wide 8 transpose=2" "term 8"; do
        set -- $c; n=$1; [ "$n" != load ] || n=files     # (the second half of it: from the tap on Download)
        case "${SCENES:-$n}" in *$n*) clip "$1" "$1" "$2" "${3:-}" ;; esac
    done
    for p in home pad keys files desk term; do [ ! -f "$S/shots/phone-$p.png" ] || cp "$S/shots/phone-$p.png" "$OUT/"; done
    [ ! -f "$OUT/phone-desk.png" ] || magick mogrify -auto-orient -strip "$OUT/phone-desk.png" ;; esac   # (taken sideways)
case $WANT in *" tablet "*)
    ios yremote-ipad-site "iPad Pro 11-inch (M4)" testTablet
    for p in tablet-home tablet-desk; do [ ! -f "$S/shots/$p.png" ] || magick "$S/shots/$p.png" -auto-orient -strip "$OUT/$p.png"; done ;; esac
case $WANT in *" android "*)
    export WORDS=$(name zh-CN en-US) DARK=1 SHOTS=$S/shots-android ANDROID=1
    . "$ROOT/tools/lab/android-dev.sh"
    dev_start || { echo "phone: no Android emulator"; exit 1; }
    dev_install || { echo "phone: the Android app does not build or install"; tail -5 "$S"/{engine,gradle,install}.log; exit 1; }
    adb_ reverse tcp:$T tcp:$T > /dev/null
    adb_ shell settings put global sysui_demo_allowed 1     # (the status bar as on the iPhone's)
    demo() { adb_ shell am broadcast -a com.android.systemui.demo -e command "$@" > /dev/null; }
    demo enter; demo clock -e hhmm 1024; demo battery -e level 100 -e plugged false; demo network -e wifi show -e level 4 -e mobile show -e datatype none -e fully true; demo notifications -e visible false
    host RENDER $((T + 6)) "$(name "渲染节点 02" "Render node 02")" render
    dev_test site platform "http://127.0.0.1:$T" login pass1234 number "$TEST_RUNNER_YREMOTE_RENDER" code "$TEST_RUNNER_YREMOTE_RENDER_CODE" password "lab password 1" folder /nonexistent || RC=1
    demo exit
    [ ! -f "$SHOTS/android-pad.png" ] || cp "$SHOTS/android-pad.png" "$OUT/" ;; esac
exit $RC
