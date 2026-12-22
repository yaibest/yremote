#!/bin/bash
# One-time grants (YRemote docs/design/embed.md "交接的凭据", libyremote proto/grant.h), on this machine: a host that
# only takes grants lets in the viewer with its token, refuses the same token again, a viewer with none, and one with a
# token it was never given. Usage: tools/lab/grant-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1   # (the person's clipboard left alone)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
S=${LAB_TMP:-$(mktemp -d)}/grant
rm -rf "$S"; mkdir -p "$S"
L="$B/yremote-lab"
T1=$(printf '1a%.0s' {1..32}); T2=$(printf '2b%.0s' {1..32}); T3=$(printf '3c%.0s' {1..32})
cleanup() { pkill -f "$L host --port 7270" 2>/dev/null; }
trap cleanup EXIT
status=0
"$L" host --port 7270 --key yremote-lab-g --seconds 30 --dir "$S/h" --grant-only --grant "$T1,$T2" > "$S/h.log" 2>&1 &
disown -a
sleep 0.7
view() { "$L" view --connect 127.0.0.1:7270 --key yremote-lab-g --seconds 4 --dir "$S/v" "$@" > "$S/v.log" 2>&1; }
decoded() { awk '/^view/ { d=$0; sub(/.*decoded /,"",d); last=d+0 } END { exit !(last>0) }' "$S/v.log"; }
check() {   # name, want (in/out)
    if decoded; then got=in; else got=out; fi
    if [ "$got" = "$2" ]; then echo "grant: $1: ok"; else echo "grant: $1: FAILED (got $got)"; cp "$S/v.log" "$S/v-$got.log"; status=1; fi
}
view --grant "$T1"; check "its token" in
view --grant "$T1"; check "the token again" out
view;               check "no token" out
view --grant "$T3"; check "a token never given" out
view --grant "$T2"; check "the other token" in
grep -q "the grant\|no grant" "$S/h.log" || { echo "grant: the host's refusals not logged: FAILED"; status=1; }
[ $status = 0 ] && echo "grant-check ok"
exit $status
