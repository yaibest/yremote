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
#   tools/package.sh win-installer
#       dist/YRemote-<ver>-windows-x64-setup.exe (NSIS, packaging/windows/yremote.nsi) from what `win` staged.
#   tools/package.sh win <folder with YRemote.exe> [--sign SHA1]
#       dist/YRemote-<ver>-windows.zip. --sign: signtool with that certificate of the Windows machine's store (run
#       there, or by `make package-win`, which builds on WIN_HOST over ssh).
# The version is Info.plist's CFBundleShortVersionString (tools/version.sh). YREMOTE_PKG_LABEL names the files instead
# (0.2.0-beta.1, a CI build's 0.2.0-dev.abc1234); the programs in them say the version.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
VER=$(sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\)<.*/\1/p' packaging/macos/Info.plist.in)
BUILD=${YREMOTE_PKG_BUILD:-build-rel}
LABEL=${YREMOTE_PKG_LABEL:-$VER}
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

# hdiutil, again when it fails: a busy machine (a hosted one above all) refuses now and then. What it said is told.
hdi() {
    local i out
    for i in 1 2 3 4 5; do
        out=$(hdiutil "$@" 2>&1) && return 0
        echo "package: hdiutil $1, try $i: $out" >&2
        [ $i = 5 ] || sleep $((i * 3))
    done
    return 1
}

# the disk image: the app and a link to Applications on a background with an arrow (packaging/macos/dmg-background*.png),
# the window's size and the icons' places set by Finder in a writable image, then compressed (UDZO). Finder not
# scriptable here (no permission, a headless session): the same image without the layout
make_dmg() {
    local app=$1 dmg=$2 vol="YRemote $LABEL" rw=dist/dmg-rw.dmg mnt
    rm -rf dist/dmg "$rw" && mkdir -p dist/dmg/.background
    cp -R "$app" dist/dmg/ && ln -s /Applications dist/dmg/Applications
    cp packaging/macos/dmg-background.png dist/dmg/.background/background.png
    cp packaging/macos/dmg-background@2x.png dist/dmg/.background/background@2x.png
    tiffutil -cathidpicheck dist/dmg/.background/background.png dist/dmg/.background/background@2x.png -out dist/dmg/.background/background.tiff 2>/dev/null &&
        rm dist/dmg/.background/background.png dist/dmg/.background/background@2x.png
    local bg=background.tiff
    [ -f dist/dmg/.background/background.tiff ] || bg=background.png
    local mb=$(( $(du -sm dist/dmg | cut -f1) + 16 ))   # (room for the volume icon and Finder's .DS_Store: -srcfolder alone is tight)
    hdi create -volname "$vol" -srcfolder dist/dmg -ov -format UDRW -fs HFS+ -size "${mb}m" "$rw"
    mnt=$(hdiutil attach -readwrite -noverify -noautoopen "$rw" | sed -n 's|.*\(/Volumes/.*\)$|\1|p' | tail -1)
    if [ -n "$mnt" ]; then
        if ! perl -e 'alarm 60; exec @ARGV' osascript - "$(basename "$mnt")" "$bg" >/dev/null 2>&1 <<'OSA'
on run argv
  set vol to item 1 of argv
  set bg to item 2 of argv
  tell application "Finder"
    tell disk vol
      open
      set current view of container window to icon view
      set toolbar visible of container window to false
      set statusbar visible of container window to false
      set the bounds of container window to {200, 120, 840, 520}
      set opts to the icon view options of container window
      set arrangement of opts to not arranged
      set icon size of opts to 112
      set text size of opts to 13
      set background picture of opts to file (".background:" & bg)
      set position of item "YRemote.app" of container window to {160, 190}
      set position of item "Applications" of container window to {480, 190}
      update without registering applications
      delay 1
      close
    end tell
  end tell
end run
OSA
        then echo "package: the disk image without its layout (Finder could not be scripted here)"; fi
        # (the volume's icon after Finder: its layout pass removes a .VolumeIcon.icns put there before)
        cp packaging/macos/YRemote.icns "$mnt/.VolumeIcon.icns" && SetFile -a C "$mnt" || echo "package: no volume icon"
        chmod -Rf go-w "$mnt" 2>/dev/null || true
        sync
        hdi detach "$mnt" || hdiutil detach -force "$mnt"
    fi
    rm -f "$dmg"
    hdi convert "$rw" -ov -format UDZO -imagekey zlib-level=9 -o "$dmg"
    rm -rf dist/dmg "$rw"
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
    # (an app that says it runs on an older macOS than it was built for does not start there)
    local want got
    want=$(plutil -extract LSMinimumSystemVersion raw "$app/Contents/Info.plist")
    got=$(otool -l "$app/Contents/MacOS/YRemote" | awk '$1 == "minos" { print $2; exit }')
    [ "$want" = "$got" ] || { echo "package: built for macOS $got, Info.plist says $want (an old $BUILD? cmake -U CMAKE_OSX_DEPLOYMENT_TARGET)"; exit 1; }
    mkdir -p "$app/Contents/Resources" && cp THIRD-PARTY-LICENSES.txt "$app/Contents/Resources/"   # (before signing; the dmg has only the app)
    if [ -n "$sign" ]; then
        id=$(pick_identity "$sign")
        [ -n "$id" ] || { echo "package: no code signing identity \"$sign\" in this Mac's keychain (security find-identity -v -p codesigning)"; exit 1; }
        what=$(security find-identity -v -p codesigning | grep "$id" | sed 's/.*"\(.*\)".*/\1/')
        local ts=--timestamp
        case "$what" in "Developer ID"*) ;; *) ts=--timestamp=none ;; esac   # (Apple Development: no timestamp needed)
        # the hardened runtime (notarization wants it); one entitlement (Apple events: restart and shut
        # down); no JIT, no microphone, nothing sandboxed
        codesign --force --options runtime --entitlements packaging/macos/YRemote.entitlements $ts --sign "$id" "$app"
        codesign --verify --strict --verbose=1 "$app"
        spctl --assess --type execute --verbose=2 "$app" 2>&1 | sed 's/^/package: spctl: /' || true   # (rejected until notarized: expected)
    else
        codesign --force --deep --sign - "$app"
    fi
    cp LICENSE dist/mac/LICENSE
    cp THIRD-PARTY-LICENSES.txt dist/mac/
    local zip="dist/YRemote-$LABEL-macos.zip" dmg="dist/YRemote-$LABEL-macos.dmg"
    rm -f "$zip" "$dmg"
    (cd dist/mac && ditto -c -k --keepParent YRemote.app "../$(basename "$zip")" && zip -q "../$(basename "$zip")" LICENSE THIRD-PARTY-LICENSES.txt)
    make_dmg "$app" "$dmg"
    [ -n "$id" ] && codesign --force $([ "$what" != "${what#Developer ID}" ] && echo --timestamp) --sign "$id" "$dmg"
    if [ -n "$notarize" ]; then
        case "$what" in "Developer ID"*) ;; *) echo "package: notarizing needs a Developer ID Application identity (this is $what)"; exit 1 ;; esac
        xcrun notarytool submit "$dmg" --keychain-profile "$notarize" --wait
        xcrun stapler staple "$dmg"
        xcrun stapler staple "$app" && (cd dist/mac && rm -f "../$(basename "$zip")" && ditto -c -k --keepParent YRemote.app "../$(basename "$zip")" && zip -q "../$(basename "$zip")" LICENSE THIRD-PARTY-LICENSES.txt)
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
    cp THIRD-PARTY-LICENSES.txt dist/win/YRemote/
    printf 'YRemote %s%s\r\n\r\nRun YRemote.exe. To take connections with nobody logged in, from an administrator prompt:\r\n  YRemote.exe --install-service\r\n  YRemote.exe --set-platform ycc.yai.best\r\n  YRemote.exe --set-password <access password>\r\nand to remove it:\r\n  YRemote.exe --uninstall-service\r\n' \
        "$VER" "$([ -n "$sign" ] || echo ' (unsigned)')" > dist/win/YRemote/README.txt
    rm -f "dist/YRemote-$LABEL-windows.zip"
    (cd dist/win && zip -qr "../YRemote-$LABEL-windows.zip" YRemote)
    echo "dist/YRemote-$LABEL-windows.zip"
}

# the installer (packaging/windows/yremote.nsi) from dist/win/YRemote (what `win` staged): makensis here (Homebrew's
# on macOS, NSIS 3 on Windows) -> dist/YRemote-<ver>-windows-x64-setup.exe
win_installer() {
    [ -f dist/win/YRemote/YRemote.exe ] || { echo "package: no dist/win/YRemote (tools/package.sh win <folder> first)"; exit 1; }
    command -v makensis >/dev/null || { echo "package: no makensis (brew install makensis)"; exit 1; }
    local out="$ROOT/dist/YRemote-$LABEL-windows-x64-setup.exe"
    (cd packaging/windows && makensis -V2 -DVERSION="$VER" -DSRC="$ROOT/dist/win/YRemote" -DOUT="$out" yremote.nsi)
    echo "dist/$(basename "$out")"
}

case "${1:-}" in
mac) shift; mac "$@" ;;
win) shift; win "$@" ;;
win-installer) shift; win_installer "$@" ;;
version) echo "$VER" ;;
*) sed -n '2,16p' "$0"; exit 2 ;;
esac
