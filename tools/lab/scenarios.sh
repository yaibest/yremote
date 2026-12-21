#!/bin/bash
# The three fixed scenarios of plans/09 M1, each through tools/lab/run.sh, the viewer's measures (M2) printed:
#   step    the bottleneck 20 -> 4 -> 15 Mbit/s (at 10 s and 20 s), 10 ms each way (RTT 20 ms), 30 s
#   lossy   3 % loss each way, 40 ms each way (RTT 80 ms), 20 Mbit/s, 20 s: frames really lost, the LTR recovery used
#   far     1 % loss, 120 ms each way (RTT 240 ms: across continents), 20 Mbit/s, 20 s
# Usage: tools/lab/scenarios.sh [step|lossy|far ...] [-n N (runs each)]   (env: LAB_TMP, LAB; HOST_ARGS for the host)
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
N=1
WHICH=()
while [ $# -gt 0 ]; do
    case "$1" in
        -n) N=$2; shift 2 ;;
        *) WHICH+=("$1"); shift ;;
    esac
done
[ ${#WHICH[@]} -eq 0 ] && WHICH=(step lossy far)
for s in "${WHICH[@]}"; do
    for i in $(seq 1 "$N"); do
        case "$s" in
            step)  LAB_VIEW_ARGS="--rate-steps 0:20,10:4,20:15" "$ROOT/tools/lab/run.sh" "step-$i" 30 \
                       "--delay 10 --rate-steps 0:20,10:4,20:15" "${HOST_ARGS:-}" ;;
            lossy) "$ROOT/tools/lab/run.sh" "lossy-$i" 20 "--loss 3 --delay 40 --rate 20" "${HOST_ARGS:-}" ;;
            far)   "$ROOT/tools/lab/run.sh" "far-$i" 20 "--loss 1 --delay 120 --rate 20" "${HOST_ARGS:-}" ;;
            *) echo "scenarios: no scenario $s" >&2; exit 2 ;;
        esac
    done
done
