#!/bin/bash
# The site's pictures of the iPhone app: site/tools/phone.sh <en|zh>   -> tmp/site-takes/<lang>/phone-{home,desk,term}.png
# On the simulator tools/lab/phone-app.sh makes ("yremote-ui"), against a platform and computers of the lab's on this Mac,
# with the made desktops and files of the other takes. First: tools/build-phone.sh ios; (cd apps/ios && xcodegen generate).
set -eu
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L=$1; OUT=$ROOT/tmp/site-takes/$L; B=$ROOT/build-rel/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || { echo "phone: no ycode-platform program ($P)"; exit 1; }
own() { xcrun simctl list devices available | grep "yremote-ui (" | grep -oE '[0-9A-F-]{36}' | head -1; }
U=$(own); [ -n "$U" ] || { xcrun simctl create yremote-ui "iPhone 16 Pro" > /dev/null; U=$(own); }
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-phone.XXXXXX"); T=7740; PIDS=(); DISK=
done_with() {
    for p in ${PIDS[@]+"${PIDS[@]}"}; do kill "$p" 2>/dev/null || true; done
    wait 2>/dev/null || true
    [ -z "$DISK" ] || hdiutil detach -quiet -force "$DISK" || true
    xcrun simctl shutdown "$U" 2>/dev/null || true
    if [ -n "${TAKE_KEEP:-}" ]; then echo "phone: logs in $S"; else rm -rf "$S"; fi
}
trap done_with EXIT
xcrun simctl bootstatus "$U" -b > /dev/null
xcrun simctl ui "$U" appearance dark
xcrun simctl status_bar "$U" override --time 10:24 --batteryState charged --batteryLevel 100 --wifiBars 3 --cellularMode active --cellularBars 4 --operatorName ""
[ ! -e /Volumes/Studio ] || { echo "phone: /Volumes/Studio is there already"; exit 1; }
hdiutil create -quiet -size 8g -type SPARSE -fs APFS -volname Studio "$S/studio"
hdiutil attach -quiet -nobrowse "$S/studio.sparseimage"; DISK=/Volumes/Studio
"$ROOT/site/tools/demo-files.sh" "$DISK" "$L"
name() { [ "$L" = zh ] && echo "$1" || echo "$2"; }
"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $((T+1)) --name "Test platform" --no-tls > "$S/init.log" 2>&1
"$P" account add --data "$S/p" --login lab --password pass1234 > "$S/add.log" 2>&1
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $((T+1)) --udp 127.0.0.1:$((T+1)) --probe-udp 127.0.0.1:$((T+2)) --no-tls > "$S/serve.log" 2>&1 & PIDS+=($!)
for _ in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep .1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log"
clang -O2 -dynamiclib -o "$S/hostname.dylib" "$ROOT/site/tools/hostname.c"
i=0
for n in "$(name 办公室工作站 "Office workstation")" "$(name "家里的 Mac mini" "Home Mac mini")"; do
    i=$((i + 1)); mkdir -p "$S/o$i"
    DYLD_INSERT_LIBRARIES="$S/hostname.dylib" YREMOTE_LAB_NAME="$n" "$B" account --platform "$S/platform.json" --dir "$S/o$i" --host --login lab:pass1234 --seconds 400 > "$S/o$i.log" 2>&1 & PIDS+=($!)
done
mkdir -p "$S/h"
DYLD_INSERT_LIBRARIES="$S/hostname.dylib" HOME=$DISK/home SHELL=/bin/zsh ZDOTDIR=$DISK/home YREMOTE_LAB_NAME="$(name "渲染节点 02" "Render node 02")" YREMOTE_LAB_UNLOCKED=1 YREMOTE_NO_CLIP=1 "$B" host --platform "$S/platform.json" --port $((T+4)) --dir "$S/h" \
    --files-dir "$DISK/home/Downloads" --password "lab password 1" --tools 1984 --privacy fake --power fake --src "$ROOT/tmp/site-takes/desks/render.mp4" --size 1920x1200 --fps 60 --seconds 400 > "$S/host.log" 2>&1 & PIDS+=($!)
for _ in $(seq 100); do grep -q "on the platform as" "$S/host.log" && grep -q "pairing password" "$S/host.log" && break; sleep .2; done
v() { export "TEST_RUNNER_YREMOTE_$1=$2"; }
v PLATFORM "http://127.0.0.1:$T"; v LOGIN pass1234; v PASSWORD "lab password 1"; v WORDS "$L"
v NUMBER "$(sed -n 's/.*on the platform as \([0-9]*\).*/\1/p' "$S/host.log" | head -1)"
v CODE "$(sed -n 's/.*pairing password \([^ ]*\).*/\1/p' "$S/host.log" | head -1)"
RC=0
xcodebuild test -project "$ROOT/apps/ios/YRemote.xcodeproj" -scheme YRemote -destination "platform=iOS Simulator,id=$U,arch=arm64" -skipPackagePluginValidation \
    -skipMacroValidation -derivedDataPath "$ROOT/build-phone/dd-ui" -resultBundlePath "$S/r.xcresult" -only-testing:YRemoteUITests/SiteTests > "$S/x.log" 2>&1 || RC=$?
grep -E "error:|Executed .* test" "$S/x.log" | sort -u | cut -c1-300 | head -8
"$ROOT/tools/lab/phone-shots.sh" "$S/r.xcresult" "$S/shots" || true
mkdir -p "$OUT"
for p in home desk term; do f=$(ls "$S/shots" | grep "phone-$p" | head -1); [ -z "$f" ] || cp "$S/shots/$f" "$OUT/phone-$p.png"; done
[ ! -f "$OUT/phone-desk.png" ] || magick mogrify -rotate -90 "$OUT/phone-desk.png"   # (taken sideways)
exit $RC
