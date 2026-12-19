#!/bin/bash
# Packages (docs/packaging.md; `make help` shows the usual ways in). Everything lands in dist/.
#
#   tools/package.sh mac [--sign ID|auto] [--notarize PROFILE]
#       dist/YRemote-<ver>-macos.zip and .dmg. No --sign: ad hoc (runs on this Mac; elsewhere Gatekeeper asks).
#       --sign auto: this Mac's keychain, "Developer ID Application" first (other Macs), else "Apple Development"
#       (your own Macs only); or a name / SHA-1 as `security find-identity -v -p codesigning` lists them.
#       Signed: the hardened runtime and Apple's timestamp (Developer ID), checked with codesign --verify and spctl.
#       --notarize PROFILE: sent to Apple's notary service with a profile made once by
#       `xcrun notarytool store-credentials PROFILE` (uploads the package to Apple), then stapled.
#   tools/package.sh win <folder with YRemote.exe> [--sign SHA1]
#       dist/YRemote-<ver>-windows.zip. --sign: signtool with that certificate of the Windows machine's store (run
#       there, or by `make package-win`, which builds on WIN_HOST over ssh).
# The version is Info.plist's CFBundleShortVersionString (packaging/macos/Info.plist.in).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
VER=$(sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\)<.*/\1/p' packaging/macos/Info.plist.in)
BUILD=${YREMOTE_PKG_BUILD:-build-rel}
mkdir -p dist

# the identity to sign with: auto -> Developer ID Application, else Apple Development; the SHA-1 printed
pick_identity() {
    local want=$1 list
    list=$(security find-identity -v -p codesigning 2>/dev/null)
    if [ "$want" != auto ]; then
        grep -F -- "$want" <<<"$list" | head -1 | awk '{print $2}'
        return
    fi
    { grep '"Developer ID Application:' <<<"$list" || grep '"Apple Development:' <<<"$list" || true; } | head -1 | awk '{print $2}'
}

mac() {
    local sign="" notarize=""
    while [ $# -gt 0 ]; do
        case "$1" in
        --sign) sign=${2:?--sign ID or auto}; shift 2 ;;
        --notarize) notarize=${2:?--notarize PROFILE}; shift 2 ;;
        *) echo "package: unknown $1"; exit 2 ;;
        esac
    done
    [ -n "$notarize" ] && [ -z "$sign" ] && { echo "package: --notarize needs --sign (a Developer ID)"; exit 2; }
    cmake -S . -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
    cmake --build "$BUILD" -j8 --target yremote >/dev/null
    rm -rf dist/mac && mkdir -p dist/mac
    cp -R "$BUILD/YRemote.app" dist/mac/
    local app=dist/mac/YRemote.app id="" what="ad hoc"
    if [ -n "$sign" ]; then
        id=$(pick_identity "$sign")
        [ -n "$id" ] || { echo "package: no code signing identity \"$sign\" in this Mac's keychain (security find-identity -v -p codesigning)"; exit 1; }
        what=$(security find-identity -v -p codesigning | grep "$id" | sed 's/.*"\(.*\)".*/\1/')
        local ts=--timestamp
        case "$what" in "Developer ID"*) ;; *) ts=--timestamp=none ;; esac   # (Apple Development: no timestamp needed)
        # the hardened runtime (notarization wants it); no entitlements: no JIT, no microphone, nothing sandboxed
        codesign --force --options runtime $ts --sign "$id" "$app"
        codesign --verify --strict --verbose=1 "$app"
        spctl --assess --type execute --verbose=2 "$app" 2>&1 | sed 's/^/package: spctl: /' || true   # (rejected until notarized: expected)
    else
        codesign --force --deep --sign - "$app"
    fi
    cp LICENSE dist/mac/LICENSE
    cp third_party/opus/COPYING dist/mac/OPUS-COPYING
    local zip="dist/YRemote-$VER-macos.zip" dmg="dist/YRemote-$VER-macos.dmg"
    rm -f "$zip" "$dmg"
    (cd dist/mac && ditto -c -k --keepParent YRemote.app "../$(basename "$zip")" && zip -q "../$(basename "$zip")" LICENSE OPUS-COPYING)
    # the disk image: the app, a link to Applications, the licenses
    rm -rf dist/dmg && mkdir -p dist/dmg
    cp -R "$app" dist/dmg/ && cp dist/mac/LICENSE dist/mac/OPUS-COPYING dist/dmg/ && ln -s /Applications dist/dmg/Applications
    hdiutil create -quiet -volname "YRemote $VER" -srcfolder dist/dmg -ov -format UDZO "$dmg"
    rm -rf dist/dmg
    [ -n "$id" ] && codesign --force $([ "$what" != "${what#Developer ID}" ] && echo --timestamp) --sign "$id" "$dmg"
    if [ -n "$notarize" ]; then
        case "$what" in "Developer ID"*) ;; *) echo "package: notarizing needs a Developer ID Application identity (this is $what)"; exit 1 ;; esac
        xcrun notarytool submit "$dmg" --keychain-profile "$notarize" --wait
        xcrun stapler staple "$dmg"
        xcrun stapler staple "$app" && (cd dist/mac && rm -f "../$(basename "$zip")" && ditto -c -k --keepParent YRemote.app "../$(basename "$zip")" && zip -q "../$(basename "$zip")" LICENSE OPUS-COPYING)
        spctl --assess --type open --context context:primary-signature --verbose=2 "$dmg" 2>&1 | sed 's/^/package: spctl: /' || true
    fi
    echo "package: $what"
    echo "$zip"
    echo "$dmg"
}

win() {
    local src=${1:?the folder with YRemote.exe} sign=""
    shift
    [ "${1:-}" = --sign ] && sign=${2:?--sign SHA1}
    rm -rf dist/win && mkdir -p dist/win/YRemote
    cp "$src/YRemote.exe" dist/win/YRemote/
    if [ -n "$sign" ]; then   # (signtool from the Windows SDK, the certificate in the user's or the machine's store)
        signtool sign /sha1 "$sign" /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 dist/win/YRemote/YRemote.exe
        signtool verify /pa dist/win/YRemote/YRemote.exe
    fi
    cp LICENSE dist/win/YRemote/LICENSE.txt
    cp third_party/opus/COPYING dist/win/YRemote/OPUS-COPYING.txt
    printf 'YRemote %s%s\r\n\r\nRun YRemote.exe. To take connections with nobody logged in, from an administrator prompt:\r\n  YRemote.exe --install-service\r\n  YRemote.exe --set-platform ycc.yai.best\r\nand to remove it:\r\n  YRemote.exe --uninstall-service\r\n' \
        "$VER" "$([ -n "$sign" ] || echo ' (unsigned)')" > dist/win/YRemote/README.txt
    rm -f "dist/YRemote-$VER-windows.zip"
    (cd dist/win && zip -qr "../YRemote-$VER-windows.zip" YRemote)
    echo "dist/YRemote-$VER-windows.zip"
}

case "${1:-}" in
mac) shift; mac "$@" ;;
win) shift; win "$@" ;;
version) echo "$VER" ;;
*) sed -n '2,16p' "$0"; exit 2 ;;
esac
