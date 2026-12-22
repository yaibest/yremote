#!/bin/bash
# Every automatic test: libyremote's (its layering check, the unit tests with ASan/UBSan, the fuzz seeds), then the
# lab's end-to-end checks of the program. Usage: tests/run.sh
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
third_party/libyremote/tools/check-deps.sh
tools/gen-i18n.sh --check   # (the text tables are what the .ftl files make)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON >/dev/null
cmake --build build -j8 >/dev/null
cmake -S . -B build-rel -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build-rel -j8 --target yremote-lab >/dev/null
build/yremote_unit
build/yremote_app_unit
third_party/libyremote/tools/fuzz.sh replay   # (libyremote built on its own: the libraries beside it here)
tools/lab/service-check.sh build
tools/lab/reconnect-check.sh build-rel
tools/lab/files-check.sh build-rel
tools/lab/audio-check.sh build-rel
tools/lab/displays-check.sh build-rel
tools/lab/grant-check.sh build-rel
echo "all ok"
