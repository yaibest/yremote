#!/bin/bash
# Every take and still, one after another (they share a disk's name and the encoder):
#   site/tools/takes.sh [en|zh] [scene ...]      no language: both; no scene: all, and the stills
set -eu
cd "$(dirname "$0")/../.."
LANGS="en zh"; case "${1:-}" in en|zh) LANGS=$1; shift ;; esac
O=tmp/site-takes
for l in $LANGS; do
    if [ $# -eq 0 ]; then
        TAKE_LIGHT=1 site/tools/take.sh "$l" home --stills
        mv "$O/$l/home.png" "$O/$l/home-light.png"
        for s in home ports; do site/tools/take.sh "$l" $s --stills; done
    fi
    for s in ${@:-connect switch files terminal control}; do echo "$l $s"; site/tools/take.sh "$l" "$s"; done
done
