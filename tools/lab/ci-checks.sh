#!/bin/bash
# The lab's checks a hosted machine can carry (.github/workflows/ci.yml): what works, not how fast. Three at a time, each
# with a limit: one that hangs says so. The logs stay in LAB_TMP. Usage: tools/lab/ci-checks.sh [build dir]
set -u
cd "$(dirname "$0")/../.."
B=${1:-build-rel}
export LAB_TMP=${LAB_TMP:-$(mktemp -d)}
mkdir -p "$LAB_TMP"
export FIRST=15   # (s, service-check's first picture: the machine's encoder is loaded for the first time, with three lanes starting)
T0=$SECONDS
lane() {   # (one after another; three lanes, about as long)
    local c t rc
    for c in "$@"; do
        t=$SECONDS
        perl -e 'setpgrp; alarm 240; exec @ARGV' tools/lab/"$c"-check.sh "$B" > "$LAB_TMP/$c.out" 2>&1 && rc=ok || rc="FAILED ($?)"   # (142: the limit)
        echo "$rc" > "$LAB_TMP/$c.rc"
        echo "$c $rc, $((SECONDS - t)) s"
    done
}
C="reconnect password grant service revoke files tasks user-host privacy"
lane reconnect password grant & lane service revoke files & lane tasks user-host privacy &
wait
bad=0
for c in $C; do [ "$(cat "$LAB_TMP/$c.rc")" = ok ] || { bad=1; echo "== $c"; tail -40 "$LAB_TMP/$c.out"; }; done
echo "ci-checks: $((SECONDS - T0)) s, $([ $bad = 0 ] && echo "all ok" || echo FAILED)"
exit $bad
