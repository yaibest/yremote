#!/bin/bash
# The access password end to end (docs/design/security.md): the right one lets in (both sides show they know it), a wrong
# one is one try each time and nothing else, the fifth locks, over a restart of the host too, the right one after that is
# locked out as well; the record has them. Usage: tools/lab/password-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
L="$B/yremote-lab"
S=${LAB_TMP:-$(mktemp -d)}/password
rm -rf "$S"; mkdir -p "$S/h"
status=0
bad() { echo "password-check: $1"; status=1; }
host() { "$L" host --port 7285 --key yremote-lab-pw1 --password "right password 1" --seconds 60 --dir "$S/h" >> "$S/h.log" 2>&1 & HP=$!; sleep 0.7; }
view() { "$L" view --connect 127.0.0.1:7285 --key yremote-lab-pw1 --password "$1" --seconds 1 --wait 8 --dir "$S/v" > "$S/v.log" 2>&1; }
trap 'kill $HP 2>/dev/null' EXIT
host
view "right password 1"; grep -q "state 2" "$S/v.log" || bad "the right password did not get in"
for i in 1 2 3 4; do
    view "wrong password $i"; grep -q "state 3 password" "$S/v.log" || bad "wrong password $i: not refused as one"
done
view "right password 1"; grep -q "state 2" "$S/v.log" || bad "locked before the fifth"
for i in 1 2 3 4; do view "wrong password $i"; done
kill $HP; wait $HP 2>/dev/null
host
view "wrong password 5"; grep -q "state 3 locked" "$S/v.log" || bad "the fifth wrong one did not lock (counted over the restart)"
view "right password 1"; grep -q "state 3 locked" "$S/v.log" || bad "the right one got in while locked"
[ "$(grep -c 'wrong password' "$S/h/sessions.log")" = 9 ] || bad "the record has $(grep -c 'wrong password' "$S/h/sessions.log") wrong passwords, not 9"
[ $status = 0 ] && echo "password-check ok"
exit $status
