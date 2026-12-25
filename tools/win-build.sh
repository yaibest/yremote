#!/bin/bash
# Builds YRemote on a Windows machine over ssh (Visual Studio 2022 and CMake there) and fetches YRemote.exe into
# dist/win-build/ (`make package-win` then zips it). The sources go as a tarball of what git tracks (submodules too)
# plus the untracked files not ignored; the Windows folder keeps its build directory between runs.
#   tools/win-build.sh --sign-file FILE SHA1   FILE (the installer made here) signed there, fetched back
#   tools/win-build.sh [--sign SHA1]        WIN_HOST (default 102windev), WIN_DIR (default yr/yremote2 under the
#                                           remote user's home), the certificate's SHA-1 in that machine's store
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
HOST=${WIN_HOST:-102windev}
DIR=${WIN_DIR:-yr/yremote2}
WDIR=$(printf '%s' "$DIR" | tr / '\\')
SIGN=""
if [ "${1:-}" = --sign-file ]; then   # (a file made here, the installer, signed on that machine and fetched back)
    F=${2:?--sign-file FILE SHA1}
    C=${3:?--sign-file FILE SHA1}
    scp -q "$F" "$HOST:yremote-sign.exe"
    ssh "$HOST" "signtool sign /sha1 $C /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 %USERPROFILE%\\yremote-sign.exe && signtool verify /pa %USERPROFILE%\\yremote-sign.exe"
    scp -q "$HOST:yremote-sign.exe" "$F"
    ssh "$HOST" "del %USERPROFILE%\\yremote-sign.exe" >/dev/null
    echo "win-build: $F signed"
    exit 0
fi
[ "${1:-}" = --sign ] && SIGN=${2:?--sign SHA1}
T=$(mktemp "${TMPDIR:-/tmp}/yremote-win.XXXXXX")   # (the X last: macOS's mktemp leaves them as they are before a suffix)
trap 'rm -f "$T" "$T.list"' EXIT
{ git ls-files --recurse-submodules; git ls-files --others --exclude-standard; } |
    grep -v '^third_party/libuv/test\|^third_party/yyjson/test\|^third_party/cui/docs/\|^third_party/cui/tests/' | sort -u > "$T.list"
COPYFILE_DISABLE=1 tar -czf "$T" -T "$T.list"
echo "win-build: $(wc -l < "$T.list" | tr -d ' ') files to $HOST:$DIR"
ssh "$HOST" "if not exist %USERPROFILE%\\$WDIR mkdir %USERPROFILE%\\$WDIR" >/dev/null
scp -q "$T" "$HOST:yremote-src.tgz"
rm -f "$T" "$T.list"
# (the sources' folders emptied first: a file removed here, or moved into a submodule, must not stay there and shadow
# the new one: ybase's base/util.h behind an old src/base/util.h, 2026-12-22; the build folder is kept)
ssh "$HOST" "cd /d %USERPROFILE%\\$WDIR && (for %d in (src tests tools third_party) do @if exist %d rmdir /s /q %d) && \
  (del unit.log 2>nul & cd .) && tar -xzf %USERPROFILE%\\yremote-src.tgz && del %USERPROFILE%\\yremote-src.tgz && \
  (if not exist build\\CMakeCache.txt cmake -S . -B build -G \"Visual Studio 17 2022\" -A x64 > cfg.log 2>&1) && \
  (cmake --build build --config Release --target YRemote yremote_unit -- /m /v:minimal > build.log 2>&1 || \
   (findstr /r /c:\"error C\" /c:\"error LNK\" /c:\"fatal error\" /c:\"error MSB\" build.log & exit 1)) && \
  build\\Release\\yremote_unit.exe > unit.log 2>&1 & findstr /c:\"tests,\" /c:\"FAIL\" unit.log" > "$T.out" && rc=0 || rc=$?   # (not set -e's: said below)
cat "$T.out"
# (what it built and tested, or nothing is fetched: an old program must not pass for this one)
if [ $rc != 0 ] || ! grep -q ' 0 failures' "$T.out" || grep -q 'error C\|error LNK\|fatal error\|error MSB' "$T.out"; then rm -f "$T.out"; echo "win-build: FAILED"; exit 1; fi
rm -f "$T.out"
if [ -n "$SIGN" ]; then   # (the certificate is that machine's: signed there, then fetched)
    ssh "$HOST" "cd /d %USERPROFILE%\\$WDIR && signtool sign /sha1 $SIGN /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 build\\Release\\YRemote.exe && signtool verify /pa build\\Release\\YRemote.exe"
fi
mkdir -p dist/win-build
scp -q "$HOST:$DIR/build/Release/YRemote.exe" dist/win-build/YRemote.exe
echo "win-build: dist/win-build/YRemote.exe"
