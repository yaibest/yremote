#!/bin/bash
# Builds the phone apps' engine (apps/engine; docs/design/mobile.md): libyremote's viewer and what it links, each system's
# merged into one static library.
#   tools/build-phone.sh [ios] [android] [--debug]     (none: both)
#     build-phone/out/YRemoteEngine.xcframework            iOS 17+: the device and the simulator, arm64 (Swift: import YRemoteEngine)
#     build-phone/out/android/<abi>/libyremote_phone.a     arm64-v8a, x86_64, API 26
# The NDK: $ANDROID_NDK_HOME, else the newest under $ANDROID_HOME/ndk, Homebrew's android-commandlinetools or ~/Library/Android/sdk.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
B=$ROOT/build-phone
OUT=$B/out
TYPE=Release
WANT=
for a in "$@"; do
    case $a in
    ios|android) WANT="$WANT $a" ;;
    --debug) TYPE=Debug ;;
    *) sed -n '2,8p' "$0" >&2; exit 2 ;;
    esac
done
WANT=${WANT:- ios android}
mkdir -p "$OUT"
J=$(( $(sysctl -n hw.ncpu 2>/dev/null || nproc) / 2 ))   # (two of them at once)

build_one() {   # <dir> <libtool, or an llvm-ar's path> <cmake args...>
    local dir=$1 merge=$2; shift 2
    cmake -S "$ROOT/apps/engine" -B "$dir" -DCMAKE_BUILD_TYPE=$TYPE "$@" > "$dir.log" 2>&1 && cmake --build "$dir" -j"$J" --target yremote_phone >> "$dir.log" 2>&1 \
        || { echo "build-phone: failed ($dir.log)" >&2; grep -E "error|Error" "$dir.log" | head -20 >&2; return 1; }
    local all="$dir/libyremote_phone_all.a"
    rm -f "$all"
    if [ "$merge" = libtool ]; then
        find "$dir" -name '*.a' -print0 | xargs -0 xcrun libtool -static -no_warning_for_no_symbols -o "$all"
    else   # (addlib keeps objects of one name from two folders apart)
        { echo "create $all"; find "$dir" -name '*.a' | sed 's/^/addlib /'; echo save; echo end; } | "$merge" -M
    fi
    echo "   $(basename "$dir"): $(( $(wc -c < "$all") / 1024 )) KB"
}

if [[ " $WANT " == *" ios "* ]]; then
    pids=
    for sdk in iphoneos iphonesimulator; do
        build_one "$B/ios-$sdk" libtool -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_SYSROOT=$sdk &
        pids="$pids $!"
    done
    for p in $pids; do wait "$p"; done
    H=$B/ios-headers
    rm -rf "$H" "$OUT/YRemoteEngine.xcframework"
    mkdir -p "$H"
    for l in base proto os session viewer; do mkdir -p "$H/yremote/$l"; cp "$ROOT/third_party/libyremote/src/yremote/$l"/*.h "$H/yremote/$l/"; done
    mkdir -p "$H/base" && cp "$ROOT/third_party/ybase/src/base"/*.h "$H/base/"   # (ybase's, which they include)
    cp "$ROOT/apps/engine/phone_main.h" "$H/"
    { echo 'module YRemoteEngine {'
      for h in phone_main.h yremote/viewer/book.h yremote/viewer/termkeys.h yremote/proto/invite.h yremote/os/tree.h; do echo "    header \"$h\""; done
      echo '    export *'; echo '}'; } > "$H/module.modulemap"
    xcodebuild -create-xcframework -library "$B/ios-iphoneos/libyremote_phone_all.a" -headers "$H" \
        -library "$B/ios-iphonesimulator/libyremote_phone_all.a" -headers "$H" -output "$OUT/YRemoteEngine.xcframework" > /dev/null
fi

if [[ " $WANT " == *" android "* ]]; then
    NDK=${ANDROID_NDK_HOME:-}
    for d in "${ANDROID_HOME:-/nonexistent}/ndk" /opt/homebrew/share/android-commandlinetools/ndk "$HOME/Library/Android/sdk/ndk"; do
        [ -n "$NDK" ] || { [ -d "$d" ] && NDK=$(find "$d" -mindepth 1 -maxdepth 1 -type d | sort -V | tail -1); } || true
    done
    [ -f "$NDK/build/cmake/android.toolchain.cmake" ] || { echo "build-phone: no Android NDK (ANDROID_NDK_HOME)" >&2; exit 1; }
    AR=$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-ar | head -1)
    pids=
    for abi in arm64-v8a x86_64; do
        (build_one "$B/android-$abi" "$AR" -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=$abi -DANDROID_PLATFORM=android-26
         mkdir -p "$OUT/android/$abi" && cp "$B/android-$abi/libyremote_phone_all.a" "$OUT/android/$abi/libyremote_phone.a") &
        pids="$pids $!"
    done
    for p in $pids; do wait "$p"; done
fi
echo "build-phone: done ($OUT)"
