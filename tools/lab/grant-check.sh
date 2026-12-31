#!/bin/bash
# One-time grants (YRemote docs/design/embed.md "交接的凭据", libyremote docs/grants.md), on this machine: a host that only
# takes grants lets in the viewer with its token, refuses the same token again, a viewer with none, and one with a token it
# was never given; then a host as a program that makes grants runs it, gone into the way a phone does (tools/lab/grants.c:
# what a grant lets and what it must not, the files and the ports without a picture, every no told apart, another grant
# without losing the rest): straight; and by its number on a platform of its own on 127.0.0.1, its node nobody's and an
# account's. Those two are skipped without ycode-platform's program (YCODE_PLATFORM, or ../ycode-platform/bin/ycode-platform).
# Usage: tools/lab/grant-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1 YREMOTE_LAB_UNLOCKED=1   # (the person's clipboard left alone, their screen's lock not looked at)
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}
S=${LAB_TMP:-$(mktemp -d)}/grant
rm -rf "$S"; mkdir -p "$S"
export YREMOTE_DATA_DIR="$S/data"   # (nodes of the test's, never this computer's)
L="$B/yremote-lab"
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform   # (a worktree under .worktrees)
T1=$(printf '1a%.0s' {1..32}); T2=$(printf '2b%.0s' {1..32}); T3=$(printf '3c%.0s' {1..32})
pids=()
cleanup() { kill "${pids[@]}" 2>/dev/null; pkill -f "$L host --port 7270" 2>/dev/null; pkill -f "$L desk --port 727" 2>/dev/null; wait 2>/dev/null; }
trap cleanup EXIT
python3 -I "$ROOT/tools/lab/fwd_peer.py" serve 17271 & pids+=($!); disown $!

tokens() {
    local status=0 got
    "$L" host --port 7270 --key yremote-lab-g --seconds 30 --dir "$S/h" --grant-only --grant "$T1,$T2" > "$S/h.log" 2>&1 &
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
    grep -q "the grant was used before" "$S/h.log" && grep -q "no grant" "$S/h.log" || { echo "grant: the host's refusals not logged: FAILED"; status=1; }
    return $status
}
straight() { "$L" grants --port 7272 --dir "$S/straight"; }
by_number() {   # name, port, platform's port, more
    local n=$1 port=$2 t=$3 u=$(($3 + 1)); shift 3
    "$P" init --data "$S/$n-p" --public 127.0.0.1 --port $t --udp-port $u --name "Test platform" --no-tls && "$P" account add --data "$S/$n-p" --login lab --password password1 || return 1
    "$P" serve --data "$S/$n-p" --listen 127.0.0.1:$t --public 127.0.0.1 --port $t --udp-port $u --udp 127.0.0.1:$u --probe-udp 127.0.0.1:$((t + 2)) --no-tls > "$S/$n-serve.log" 2>&1 &
    local serve=$! rc
    for _ in $(seq 50); do nc -z 127.0.0.1 $t 2>/dev/null && break; sleep 0.1; done
    "$P" config --data "$S/$n-p" --model yremote > "$S/$n.json" && "$L" grants --port $port --platform "$S/$n.json" --dir "$S/$n" "$@"
    rc=$?
    kill $serve 2>/dev/null
    return $rc
}
names=(tokens straight)
tokens > "$S/tokens.out" 2>&1 & jobs_=($!)
straight > "$S/straight.out" 2> "$S/straight.err" & jobs_+=($!)
if [ -x "$P" ]; then
    names+=(number account)
    by_number number 7274 7530 > "$S/number.out" 2> "$S/number.err" & jobs_+=($!)
    by_number account 7276 7540 --login lab:password1 > "$S/account.out" 2> "$S/account.err" & jobs_+=($!)
else echo "grant: by number: skipped (no ycode-platform program)"; fi
status=0
for i in "${!names[@]}"; do
    n=${names[$i]}
    if wait "${jobs_[$i]}"; then echo "grant: $n: ok ($(grep -c ': ok' "$S/$n.out") cases)"
    else echo "grant: $n: FAILED"; status=1; grep -v ": ok" "$S/$n.out"; tail -25 "$S/$n.err" 2>/dev/null; fi
done
[ $status = 0 ] && { echo "grant-check ok"; [ -n "${KEEP:-}" ] || rm -rf "$S"; }
exit $status
