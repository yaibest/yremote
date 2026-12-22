#!/bin/bash
# The window with made-up devices and sessions (YREMOTE_DEMO, src/app/demo.c), in a temporary data folder: nothing of
# the person's is read or written, no other computer is reached. Usage: tools/demo.sh [build dir] (build)
set -eu
cd "$(dirname "$0")/.."
B=${1:-build}
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
YREMOTE_DEMO=1 YREMOTE_DATA_DIR="$D" YREMOTE_TEST_NO_ASK=1 "$B/YRemote.app/Contents/MacOS/YRemote"
