#!/bin/bash
# A single session with and without video parity. Use a clean wire so retransmission and loss cannot mask the switch.
set -eu
cd "$(dirname "$0")/../.."
export LAB_TMP=$(mktemp -d)
trap 'rm -rf "$LAB_TMP"' EXIT
for fec in 0 1; do
    tools/lab/run.sh "fec-$fec" 7 "--delay 10 --rate 50" "--fec $fec" > "$LAB_TMP/result"
    awk -v enabled="$fec" '
        /^host tx:/ {
            for (i=3; i<NF; i+=2) b[$i]=$(i+1)
            sum=b["payload"]+b["retrans"]+b["fec"]+b["probe"]+b["headers"]+b["padding"]
            ok=b["payload"]>0 && b["headers"]>0 && b["total"]>=sum && (b["fec"]>0)==enabled
            print
        }
        END { exit !ok }
    ' "$LAB_TMP/result"
done
echo "tx-check ok"
