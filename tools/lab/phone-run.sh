#!/bin/bash
# The phone app's measuring run (docs/lab.md "手机"): a host of the lab's (a synthetic editor scrolling), the app connecting
# by itself, moving the pointer and printing its figures each second.
#   tools/lab/phone-run.sh sim [seconds]            the booted simulator (SIM=its name), over 127.0.0.1
#   tools/lab/phone-run.sh <device id> [seconds]    a real one (xcrun devicectl list devices): unlocked, on this network
# AWAY="5 6": the simulator's app put away after 5 s for 6 s. The app must be installed (apps/ios). SHOT=file: the simulator's screen after 8 s. NETEM="--delay 40 --loss 1": on such a path.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
L=$ROOT/build-rel/yremote-lab
SIM=${SIM:-booted}; WHERE=${1:-sim}; SEC=${2:-15}; APP=best.yai.yremote.ios
OUT=${AWAY:-0 0}; OUT=${OUT#* }     # (the app's clock stops while it is away)
T=$(mktemp -d "${TMPDIR:-/tmp}/phone-run.XXXXXX")
KEY=$(openssl rand -hex 16)
IP=127.0.0.1
[ "$WHERE" = sim ] || IP=$(ipconfig getifaddr "$(route -n get default | awk '/interface:/ {print $2}')" || ipconfig getifaddr en0 || ipconfig getifaddr en1)
P=${PORT:-7260}; PORT=$P
! lsof -nP -iUDP:$P -t > /dev/null || { echo "phone-run: port $P is taken (PORT=)"; exit 1; }
YREMOTE_NO_CLIP=1 "$L" host --port $P --key "$KEY" --log-input --seconds $((SEC + OUT + 12)) --dir "$T/h" ${HOST_ARGS:-} > "$T/host.log" 2>&1 &
PIDS=$!
if [ -n "${NETEM:-}" ]; then "$L" netem --listen $((P + 1)) --to $P $NETEM > "$T/netem.log" 2>&1 & PIDS="$PIDS $!"; PORT=$((P + 1)); fi
trap 'kill $PIDS 2>/dev/null; wait $PIDS 2>/dev/null; rm -rf "$T"' EXIT
sleep 0.8
ARGS="-direct $IP:$PORT -key $KEY -seconds $SEC ${APP_ARGS:-}"
if [ "$WHERE" = sim ]; then
    [ -z "${SHOT:-}" ] || (sleep 8; xcrun simctl io "$SIM" screenshot "$SHOT" > /dev/null 2>&1) &
    [ -z "${AWAY:-}" ] || (set -- $AWAY; sleep $(($1 + 2)); echo "away"; xcrun simctl launch "$SIM" com.apple.Preferences > /dev/null; sleep "$2"; echo "back"; xcrun simctl launch "$SIM" $APP > /dev/null) &
    perl -e 'alarm shift; exec @ARGV' $((SEC + OUT + 10)) xcrun simctl launch --terminate-running-process --console-pty "$SIM" $APP $ARGS 2>&1 | grep --line-buffered '^auto'
else
    perl -e 'alarm shift; exec @ARGV' $((SEC + 20)) xcrun devicectl device process launch --terminate-existing --console --device "$WHERE" -- $APP $ARGS 2>&1 | grep --line-buffered -E '^auto|rror|locked'
fi
[ -z "${LOG:-}" ] || cp "$T/host.log" "$LOG"
grep -E 'injected|inputs$' "$T/host.log" | head -5
