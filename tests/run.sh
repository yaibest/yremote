#!/bin/bash
# Every automatic test: the layering check, the unit tests (ASan/UBSan), the fuzz seeds. Usage: tests/run.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
tools/check-deps.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON >/dev/null
cmake --build build -j8 >/dev/null
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-rel -j8 --target yremote-lab >/dev/null
build/yremote_unit
tools/fuzz.sh replay
tools/lab/service-check.sh build
tools/lab/reconnect-check.sh build-rel
tools/lab/files-check.sh build-rel
tools/lab/audio-check.sh build-rel
tools/lab/displays-check.sh build-rel
echo "all ok"
