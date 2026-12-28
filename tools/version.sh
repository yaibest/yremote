#!/bin/bash
# The version, and the other places it is written in (packaging/macos/Info.plist.in is the one that counts; the Windows
# resources and the packages read it).
#   tools/version.sh               0.1.0
#   tools/version.sh --check       fails when the phone apps say another
#   tools/version.sh --set 0.2.0   all of them (the Android versionCode too: major*10000 + minor*100 + patch)
set -eu
cd "$(dirname "$0")/.."
PLIST=packaging/macos/Info.plist.in IOS=apps/ios/project.yml AND=apps/android/app/build.gradle.kts
now() { sed -n 's/.*CFBundleShortVersionString<\/key><string>\([^<]*\)<.*/\1/p' $PLIST; }
code() { local a b c; IFS=. read -r a b c <<<"$1"; echo $((a * 10000 + b * 100 + c)); }
check() {
    local v i a c bad=0; v=$(now)
    i=$(sed -n 's/.*CFBundleShortVersionString: "\(.*\)".*/\1/p' $IOS)
    a=$(sed -n 's/.*versionName = "\(.*\)".*/\1/p' $AND)
    c=$(sed -n 's/.*versionCode = \([0-9]*\).*/\1/p' $AND)
    [ "$i" = "$v" ] || { echo "version: $IOS says $i, not $v"; bad=1; }
    [ "$a" = "$v" ] || { echo "version: $AND says $a, not $v"; bad=1; }
    [ "$c" = "$(code "$v")" ] || { echo "version: $AND has versionCode $c, not $(code "$v")"; bad=1; }
    [ $bad = 0 ] && echo "version: $v ok"
    return $bad
}
case "${1:-}" in
"") now ;;
--check) check ;;
--set)
    V=${2:?--set X.Y.Z}
    [[ "$V" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "version: $V is not X.Y.Z" >&2; exit 2; }
    perl -pi -e "s|(CFBundleShortVersionString</key><string>)[^<]*|\${1}$V|" $PLIST
    perl -pi -e "s|(CFBundleShortVersionString: \")[^\"]*|\${1}$V|" $IOS
    perl -pi -e "s|(versionName = \")[^\"]*|\${1}$V|; s|(versionCode = )[0-9]+|\${1}$(code "$V")|" $AND
    check ;;
*) sed -n '2,6p' "$0"; exit 2 ;;
esac
