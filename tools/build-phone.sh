#!/bin/bash
# Builds the phone apps' engine (docs/design/mobile.md): yremote-kit's build with YRemote's identity.
#   tools/build-phone.sh [ios] [android] [--debug]     (none: both)
#     build-phone/out/YRemoteEngine.xcframework            iOS 17+: the device and the simulator, arm64 (Swift: import YRemoteEngine)
#     build-phone/out/android/<abi>/libyremote_engine.a    arm64-v8a, x86_64, API 26
# The NDK: $ANDROID_NDK_HOME, else the newest under $ANDROID_HOME/ndk, Homebrew's android-commandlinetools or ~/Library/Android/sdk.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
exec "$ROOT/third_party/yremote-kit/tools/build-engine.sh" --ident "$ROOT/src/app/ident.c" --out "$ROOT/build-phone" "$@"
