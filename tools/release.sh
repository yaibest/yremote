#!/bin/bash
# Makes a release (docs/releasing.md): the checks, the version, a commit "Release X.Y.Z", the tag; it asks before it
# pushes. The tag starts .github/workflows/release.yml, which builds, signs, publishes and tells the website.
#   tools/release.sh 0.2.0            a release: with changelog/0.2.0.md written, and all of tests/run.sh
#   tools/release.sh 0.2.0-beta.1     a preview of it (the same changelog; the program says 0.2.0)
#   tools/release.sh ... --quick      the unit tests only, not the end-to-end checks
set -euo pipefail
cd "$(dirname "$0")/.."
die() { echo "release: $*" >&2; exit 1; }
V=${1:-}
[[ "$V" =~ ^([0-9]+\.[0-9]+\.[0-9]+)(-[0-9A-Za-z.]+)?$ ]] || { sed -n '2,7p' "$0"; exit 2; }
N=${BASH_REMATCH[1]}
tools/check-lib-tags.sh || die "the libraries above are not at a release of theirs"   # (a preview too)
[ "$(git branch --show-current)" = master ] || die "releases are made from master"
[ -z "$(git status --porcelain)" ] || die "the working tree has changes"
git fetch -q --tags origin
[ -z "$(git log --oneline HEAD..origin/master)" ] || die "origin/master has commits this does not"
git rev-parse -q --verify "refs/tags/v$V" >/dev/null && die "the tag v$V exists"
[ -s "changelog/$N.md" ] || die "no changelog/$N.md"
last=$(tools/version.sh)
[ "$(printf '%s\n%s\n' "$last" "$N" | sort -V | tail -1)" = "$N" ] || die "$N is before $last"
# (a submodule's commit that is only here: GitHub could not check this out)
git submodule foreach -q 'git fetch -q origin; [ -n "$(git branch -r --contains "$sha1")" ] || { echo "release: $name: $sha1 is not pushed" >&2; exit 1; }'
if [ "${2:-}" = --quick ]; then
    make unit check
    build/yremote_app_unit
    tools/check-secrets.sh
else
    tests/run.sh
fi
tools/version.sh --set "$N"
if [ -n "$(git status --porcelain)" ]; then git commit -qam "Release $N"; fi
git tag -a "v$V" -m "YRemote $V"
git --no-pager log --oneline origin/master..HEAD
read -r -p "Push master and v$V (this starts the release)? [y/N] " a
if [ "$a" = y ] || [ "$a" = Y ]; then
    git push origin master "v$V"
    echo "release: gh run watch"
else
    echo "release: not pushed. Later: git push origin master v$V    To undo the tag: git tag -d v$V"
fi
