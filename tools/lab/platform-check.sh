#!/bin/bash
# A cold connect through a platform of its own on 127.0.0.1 (its relay behind nat.py: a home router's NAT, 40 ms round
# trip): the viewer calls at login, before its NAT is measured (libnpf's login_nat_wait 0); the picture comes over the
# relay; the punch follows, the colour with it, and the picture's stream is opened again with less FEC once nothing was
# lost for ten seconds (host.c stream_follow). Then a connection whose direct path is cut: the relay carries it on, what
# was measured on the direct path forgotten (host.c path_left, libnpf's pm_moved). Then one over the relay only, of
# 1.5 Mbit/s: its key frames take longer than a frame is kept (NPF_FRAME_KEEP). Skipped without ycode-platform's program
# (YCODE_PLATFORM, or ../ycode-platform/bin/ycode-platform). Nothing of the real platform is touched. Usage: tools/lab/platform-check.sh [build dir]
set -u
export YREMOTE_NO_CLIP=1 YREMOTE_NPF_DEBUG=1 YREMOTE_LAB_CODE=482913
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
B=${1:-$ROOT/build-rel}/yremote-lab
P=${YCODE_PLATFORM:-$ROOT/../ycode-platform/bin/ycode-platform}
[ -x "$P" ] || P=$ROOT/../../../ycode-platform/bin/ycode-platform   # (a worktree under .worktrees)
[ -x "$P" ] || { echo "platform-check: skipped (no ycode-platform program)"; exit 0; }
S=$(mktemp -d "${TMPDIR:-/tmp}/yremote-platform.XXXXXX")
T=7500 U=7501   # (7501 the relay as the nodes know it, 7502 and 7503 the NAT probe's others, 7504 the relay itself)
pids=()
trap 'kill "${pids[@]}" 2>/dev/null; wait 2>/dev/null; rm -rf "$S"' EXIT
fail() { echo "platform-check: $1"; tail -15 "$S/host.log" "$S/view.log" 2>/dev/null | cut -c1-200; exit 1; }

"$P" init --data "$S/p" --public 127.0.0.1 --port $T --udp-port $U --name "Test platform" > "$S/init.log" 2>&1 || { cat "$S/init.log"; exit 1; }
"$P" serve --data "$S/p" --listen 127.0.0.1:$T --public 127.0.0.1 --port $T --udp-port $U --udp 127.0.0.1:7504 \
    --probe-udp 127.0.0.1:7502 --test-probe-e3 127.0.0.1:7503 --test-one-host --dev-tls > "$S/serve.log" 2>&1 &
pids+=($!)
python3 -I "$ROOT/tools/lab/nat.py" $U 7504 20 1500 > "$S/nat.log" 2>&1 &
pids+=($!)
nat=$!
for i in $(seq 50); do nc -z 127.0.0.1 $T 2>/dev/null && break; sleep 0.1; done
"$P" config --data "$S/p" --model yremote > "$S/platform.json" 2> "$S/config.log" || { cat "$S/config.log"; exit 1; }
"$B" host --platform "$S/platform.json" --port 7505 --dir "$S/h" --seconds 100 --size 1920x1080 --motion 1 > "$S/host.log" 2>&1 &
pids+=($!)
for i in $(seq 75); do grep -q "on the platform as" "$S/host.log" && break; sleep 0.2; done
number=$(sed -n 's/.*on the platform as \([0-9]*\).*/\1/p' "$S/host.log" | head -1)
password=$(sed -n 's/.*pairing password \([^ ]*\).*/\1/p' "$S/host.log" | head -1)
[ -n "$number" ] || fail "the host did not get on the platform"

# the first time enrols and pairs; the second is a paired computer's cold connect
"$B" view --platform "$S/platform.json" --number "$number" --code "$password" --dir "$S/v" --seconds 2 --same-clock > "$S/pair.log" 2>&1
grep -qE "summary: [a-z0-9-]+, [1-9]" "$S/pair.log" || { cp "$S/pair.log" "$S/view.log"; fail "no pictures the first time"; }
before=$(wc -l < "$S/host.log")   # (the host's lines of the second time come after these)
"$B" view --platform "$S/platform.json" --number "$number" --dir "$S/v" --seconds 15 --same-clock 2>&1 |
    python3 -Iuc 'import sys, time
for l in sys.stdin: print("%d %s" % (time.monotonic() * 1000, l), end="", flush=True)' > "$S/view.log"
tail -n +$((before + 1)) "$S/host.log" > "$S/again.log"

at() { grep -m1 -E "$1" "$S/view.log" | cut -d' ' -f1; }
login=$(at "login: online") measured=$(at "nat: udp=") call=$(at ": calling ") picture=$(at "lab view: picture") direct=$(at "direct path proven")
[ -n "$login" ] && [ -n "$measured" ] && [ -n "$call" ] || fail "no login, or no call"
[ -n "$picture" ] || fail "no picture"
[ -n "$direct" ] || fail "no direct path"
echo "after the login: called $((call - login)) ms, picture $((picture - login)) ms, NAT measured $((measured - login)) ms, direct $((direct - login)) ms"
[ "$call" -lt "$measured" ] && [ $((call - login)) -lt 200 ] || fail "the call waited for the NAT"
grep "the picture's stream" "$S/again.log"
grep -q "the picture's stream: relayed.* FEC 20 %" "$S/again.log" || fail "the picture did not begin on the relay"
grep -q "the picture's stream: direct.* FEC 10 %" "$S/again.log" || fail "the picture's stream did not follow to the direct path"
grep -q "the picture's stream: direct.* 4:4:4" "$S/again.log" || echo "platform-check: (no 4:4:4 on the direct path: this machine has no encoder or decoder for it?)"
grep -E "summary|delivered" "$S/view.log" | cut -d' ' -f2-
grep -qE "summary: p2p, [1-9][0-9]* frames in, [1-9][0-9]* decoded, 0 failed" "$S/view.log" || fail "not direct at the end, or frames failed"

# the direct path cut 3 s after it came (libnpf's test switch, both ways, at the viewer): silent for 3 s more, then the relay
before=$(wc -l < "$S/host.log")
NPF_TEST_DROP_P2P=3000 "$B" view --platform "$S/platform.json" --number "$number" --dir "$S/v" --seconds 15 --same-clock > "$S/view.log" 2>&1
tail -n +$((before + 1)) "$S/host.log" > "$S/again.log"
grep -q "the data goes by the relay now" "$S/again.log" || fail "the cut direct path was not left for the relay"
fps_from() { sed -n 's/^ *view  *\([0-9.]*\)s .* \([0-9.]*\) fps.*/\1 \2/p' "$S/view.log" | awk -v t="$1" '$1 >= t { n++; s += $2 } END { print n ? int(s / n) : 0 }'; }
fps=$(fps_from 11)
echo "the direct path cut: $fps fps over the relay from 11 s on; $(grep -oE "freezes.*" "$S/view.log" | tail -1)"
[ "$fps" -ge 10 ] || fail "the picture did not come back after the direct path was cut"

# the relay only, and narrow
kill -USR1 $nat
"$B" view --platform "$S/platform.json" --number "$number" --dir "$S/v" --seconds 15 --same-clock --relays-only > "$S/view.log" 2>&1
fps=$(fps_from 5)
echo "over a relay of 1.5 Mbit/s: $fps fps from 5 s on; $(grep -oE "freezes.*" "$S/view.log" | tail -1)"
[ "$fps" -ge 5 ] || fail "no picture to speak of over a narrow relay"
echo "platform-check ok"
