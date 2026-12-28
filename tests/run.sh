#!/bin/bash
# Every automatic test: libyremote's (its layering check, the unit tests with ASan/UBSan, the fuzz seeds), then the
# lab's end-to-end checks of the program. Usage: tests/run.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
third_party/libyremote/tools/check-deps.sh
tools/check-secrets.sh
tools/version.sh --check
tools/gen-third-party-licenses.py --check
tools/gen-i18n.sh --check   # (the text tables are what the .ftl files make)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON >/dev/null
cmake --build build -j8 >/dev/null
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-rel -j8 --target yremote-lab >/dev/null
# The checks touch nothing of each other's (their own ports and folders): three lanes at once, one after another in each
# (at most three pictures at a time: with more, the encoder is what they would measure). Their output after they end.
T=$(mktemp -d "${TMPDIR:-/tmp}/yremote-tests.XXXXXX")
one() { local n=$1; shift; if "$@" > "$T/$n.log" 2>&1; then echo ok > "$T/$n.rc"; else echo FAILED > "$T/$n.rc"; fi; }
(one reconnect tools/lab/reconnect-check.sh build-rel
 one revoke tools/lab/revoke-check.sh build-rel
 one keep tools/lab/keep-check.sh build-rel
 one tasks tools/lab/tasks-check.sh build-rel
 one platform tools/lab/platform-check.sh build-rel
 one account tools/lab/account-check.sh build-rel) &
(one app-unit build/yremote_app_unit
 one fuzz-seeds third_party/libyremote/tools/fuzz.sh replay   # (libyremote built on its own: the libraries beside it here)
 one service tools/lab/service-check.sh build
 one password tools/lab/password-check.sh build-rel
 one grant tools/lab/grant-check.sh build-rel) &
(one unit build/yremote_unit
 one files tools/lab/files-check.sh build-rel
 one user-host tools/lab/user-host-check.sh build-rel
 one audio tools/lab/audio-check.sh build-rel
 one displays tools/lab/displays-check.sh build-rel
 one dmode tools/lab/dmode-check.sh build-rel
 one term tools/lab/term-check.sh build-rel
 one fwd tools/lab/fwd-check.sh build-rel
 one privacy tools/lab/privacy-check.sh build-rel) &
wait
one page tools/lab/page-check.sh build-rel   # (by itself: two pictures of 3298x1854 are all an encoder carries)
bad=0
for n in unit app-unit fuzz-seeds service reconnect files tasks user-host audio displays dmode term fwd privacy keep password grant revoke platform account page; do
    rc=$(cat "$T/$n.rc" 2>/dev/null || echo "not run")
    echo "== $n $rc"
    if [ "$rc" = ok ]; then tail -2 "$T/$n.log"; else bad=1; cat "$T/$n.log" 2>/dev/null; fi
done
[ $bad = 0 ] || exit 1
rm -rf "$T"
echo "all ok"
