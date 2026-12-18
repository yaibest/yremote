#!/bin/bash
# Unsigned packages for testing (the signed, notarized release waits on the person's signing identity: docs/blockers.md).
#   tools/package.sh mac        -> dist/YRemote-<version>-macos.zip   (YRemote.app, ad-hoc signed)
#   tools/package.sh win <dir>  -> dist/YRemote-<version>-windows.zip (from a Windows build's Release folder, copied here)
# The version is Info.plist's CFBundleShortVersionString.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
VER=$(sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\)<.*/\1/p' packaging/macos/Info.plist.in)
mkdir -p dist
case "${1:-}" in
mac)
    cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release >/dev/null
    cmake --build build-rel -j8 --target yremote >/dev/null
    rm -rf dist/mac && mkdir -p dist/mac
    cp -R build-rel/YRemote.app dist/mac/
    codesign --force --deep --sign - dist/mac/YRemote.app   # (ad hoc: runs here; elsewhere Gatekeeper asks)
    cp LICENSE third_party/opus/COPYING dist/mac/ && mv dist/mac/COPYING dist/mac/OPUS-COPYING
    (cd dist/mac && ditto -c -k --keepParent YRemote.app "../YRemote-$VER-macos.zip" && zip -q "../YRemote-$VER-macos.zip" LICENSE OPUS-COPYING)
    echo "dist/YRemote-$VER-macos.zip"
    ;;
win)
    SRC=${2:?the folder with YRemote.exe}
    rm -rf dist/win && mkdir -p dist/win/YRemote
    cp "$SRC/YRemote.exe" dist/win/YRemote/
    cp LICENSE dist/win/YRemote/LICENSE.txt
    cp third_party/opus/COPYING dist/win/YRemote/OPUS-COPYING.txt
    printf 'YRemote %s (unsigned test build)\r\n\r\nRun YRemote.exe. To take connections with nobody logged in, from an administrator prompt:\r\n  YRemote.exe --install-service\r\nand to remove it:\r\n  YRemote.exe --uninstall-service\r\n' "$VER" > dist/win/YRemote/README.txt
    (cd dist/win && zip -qr "../YRemote-$VER-windows.zip" YRemote)
    echo "dist/YRemote-$VER-windows.zip"
    ;;
*) echo "usage: tools/package.sh mac | win <Release folder>"; exit 2 ;;
esac
