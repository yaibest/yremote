#!/bin/bash
# A new git worktree made ready to build and check: its submodules, then a first build. ycode runs it once in each new
# worktree (.ycode/run.json); by hand, any number of times, from the worktree's own folder.
#
# A submodule comes from the main checkout's own copy of it, which also has the commits that are pinned but not pushed
# yet; only when that copy lacks the commit is its address asked.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
MAIN=${YCODE_PROJECT_ROOT:-$(dirname "$(cd "$(git rev-parse --git-common-dir)" && pwd)")}
[ "$MAIN" != "$ROOT" ] || { echo "this is the main checkout: nothing to set up"; exit 0; }
t0=$SECONDS

git config -f .gitmodules --get-regexp '^submodule\..*\.path$' | while read -r key dir; do
    name=${key#submodule.}; name=${name%.path}
    url=$(git config -f .gitmodules "submodule.$name.url")
    pin=$(git ls-files --stage -- "$dir" | awk '$1 == "160000" { print $2 }')
    [ -n "$pin" ] || continue
    [ -e "$dir/.git" ] && [ "$(git -C "$dir" rev-parse HEAD 2>/dev/null)" = "$pin" ] && continue
    own=
    [ -e "$MAIN/$dir/.git" ] && own=$(git -C "$MAIN/$dir" rev-parse --absolute-git-dir)
    if [ -n "$own" ] && git --git-dir="$own" cat-file -e "$pin^{commit}" 2>/dev/null; then
        # (this one address is a folder of this computer, so the file protocol is let through for it alone)
        git -c protocol.file.allow=always -c "submodule.$name.url=$own" submodule --quiet update --init -- "$dir"
        git -C "$dir" remote set-url origin "$url"
    else
        echo "$dir: ${pin:0:8} is not in the main checkout, asking $url"
        git submodule --quiet update --init -- "$dir"
    fi
done
echo "code ready ($((SECONDS - t0)) s)"

log=build/worktree-setup.log
mkdir -p build
if ! { cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DYREMOTE_ASAN=ON && cmake --build build -j8; } >"$log" 2>&1; then
    grep -E ' error[: ]|\*\*\*' "$log" | head -20
    echo "it did not build: the whole output is in $log"
    exit 1
fi
echo "built ($((SECONDS - t0)) s)"
