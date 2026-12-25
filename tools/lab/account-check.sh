#!/bin/bash
# The person's account (libyremote's viewer/account.h) against a platform of its own on 127.0.0.1: a computer logs in on
# its host's node and is the account's; a phone logs in on a node of its own and sees it online, and goes when it logs
# out; a wrong password is said; the browser's login gives a page and ends when given up. Skipped without ycode-platform's
# program (YCODE_PLATFORM, or ../ycode-platform/bin/ycode-platform). Usage: tools/lab/account-check.sh [build dir]
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform   # (a worktree under .worktrees)
[ -x "$P" ] || { echo "account-check: skipped (no ycode-platform program)"; exit 0; }
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-account.XXXXXX")
T=7520 U=7521
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null; rm -rf "$S"' EXIT
fail() { echo "account-check: $1"; tail -n 12 "$S"/*.log 2>/dev/null | cut -c1-220; exit 1; }
"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $U --name "Test platform" --no-tls > "$S/init.log" 2>&1 || fail "no platform"
"$P" account add --data "$S/p" --login lab --password 'pass "word" 1' > "$S/add.log" 2>&1 || fail "no account"
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $U --udp 127.0.0.1:$U \
    --probe-udp 127.0.0.1:7522 --no-tls > "$S/serve.log" 2>&1 &
pids+=($!)
for i in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep 0.1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log" || fail "no config"
A() { "$B" account --platform "$S/platform.json" "$@"; }

A --dir "$S/pc" --host --login 'lab:pass "word" 1' --seconds 40 > "$S/pc.log" 2>&1 &
pids+=($!)
for i in $(seq 100); do grep -q "computer .* online 1" "$S/pc.log" && break; sleep 0.1; done
grep -q "computer .* online 1" "$S/pc.log" || fail "the computer is not the account's"
number=$(sed -n 's/.*computer \([0-9]*\) online.*/\1/p' "$S/pc.log" | head -1)
A --dir "$S/ph" --login 'lab:pass "word" 1' --log-out --seconds 20 > "$S/ph.log" 2>&1 &
ph=$!
A --dir "$S/no" --login lab:wrong --seconds 20 > "$S/no.log" 2>&1 &
no=$!
A --dir "$S/li" --seconds 20 > "$S/li.log" 2>&1 &
li=$!
wait $ph || fail "the phone's: a node not given back"
wait $no $li
grep -q 'account [1-9][0-9]* "lab" busy 0' "$S/ph.log" || fail "the phone did not log in"
grep -q "computer $number online 1" "$S/ph.log" || fail "the phone does not see the computer"
tail -3 "$S/ph.log" | grep -q 'account 0 "" busy 0' || fail "the phone did not log out"
[ -d "$S"/ph/account-* ] || fail "the phone's own node has no folder"
[ ! -d "$S"/pc/account-* ] || fail "a second node beside the host's"
grep -q 'account 0 "" busy 0 .* why 2 ' "$S/no.log" || fail "a wrong password: not said"
grep -q 'linking 1 url http' "$S/li.log" || fail "the browser's login: no page"
grep -q 'linking 0 url  why 0' "$S/li.log" || fail "the browser's login: not given up"
[ "$(grep -c "1 computers" "$S/pc.log")" -le 3 ] || fail "the list asked for again and again"   # (each half minute)
echo "account-check ok ($(grep -o 'why 2 .*' "$S/no.log" | head -1 | cut -c7-))"
