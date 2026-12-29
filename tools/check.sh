#!/bin/bash
# The quick check, what CI looks at (.github/workflows/ci.yml) without the packages: the debug build, then side by side
# the unit tests, the layers, the secrets, the versions, what is generated, the scripts parsed, the fuzz seeds: about a
# minute, a minute and a half the first time in a new worktree. Not here: the lab's end-to-end checks (tests/run.sh), the
# phone apps, Windows. Every step that fails is shown; exit 1 when one did.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 1

LOGS=$(mktemp -d) || exit 1
trap 'rm -rf "$LOGS"' EXIT
STEPS=() FAILED=0
start() { local i=${#STEPS[@]} s; STEPS+=("$1"); shift; ( s=$SECONDS; "$@" >"$LOGS/$i.out" 2>&1; echo "$? $((SECONDS - s))" >"$LOGS/$i.end" ) & }
finish() {   # what was started, in that order
    local i code secs
    wait
    for i in "${!STEPS[@]}"; do
        code=1 secs=0; [ -f "$LOGS/$i.end" ] && read -r code secs <"$LOGS/$i.end"
        if [ "$code" = 0 ]; then echo "ok    ${STEPS[$i]} ($secs s)"; else echo "FAIL  ${STEPS[$i]}"; tail -30 "$LOGS/$i.out"; FAILED=1; fi
    done
    STEPS=()
}
build() { cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON >/dev/null && cmake --build build -j8; }
scripts() { local f bad=0; for f in tools/*.sh tools/lab/*.sh tests/*.sh site/*.sh site/tools/*.sh; do bash -n "$f" || bad=1; done; return $bad; }
start "build" build
finish
[ $FAILED = 0 ] || exit 1
start "unit tests" build/yremote_unit
start "app tests" build/yremote_app_unit
start "layers" third_party/libyremote/tools/check-deps.sh
start "secrets" tools/check-secrets.sh
start "versions" tools/version.sh --check
start "licenses" tools/gen-third-party-licenses.py --check
start "text tables" tools/gen-i18n.sh --check
start "scripts parse" scripts
start "fuzz seeds" nice -n 5 third_party/libyremote/tools/fuzz.sh replay
finish
exit $FAILED
