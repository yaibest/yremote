#!/bin/bash
# Every automatic test: the layering check, the unit tests (ASan/UBSan), the fuzz seeds. Usage: tests/run.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
tools/check-deps.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON >/dev/null
cmake --build build -j8 >/dev/null
build/yremote_unit
tools/fuzz.sh replay
tools/lab/service-check.sh build
echo "all ok"
