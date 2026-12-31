#!/bin/bash
# A release pins its shared libraries at their own releases (docs/releasing.md): each of ybase, ykit, yagent, libyremote,
# yremote-kit that is here, at the commit HEAD pins, has an annotated tag vX.Y.Z on its origin, X.Y.Z being its header's version. Says
# every one that has not, with the commands for it, and exits 1. CUI and libnpf are forks: only pushed (tools/release.sh).
# The same rule in ycode. Asks the origins; changes nothing.   Usage: tools/check-lib-tags.sh
set -u
cd "$(dirname "$0")/.."
bad=0
no() { echo "lib-tags: $*" >&2; bad=1; }
cmd() { echo "    $*" >&2; }
for lib in ybase:src/base/ybase.h:YBASE ykit:include/ykit/version.h:YKIT yagent:src/llm/yagent.h:YAGENT \
           libyremote:src/yremote/version.h:YREMOTE_LIB yremote-kit:engine/kit.h:YREMOTE_KIT; do
    IFS=: read -r n header name <<<"$lib"
    d=third_party/$n
    pin=$(git ls-tree HEAD "$d" | awk '$1 == "160000" { print $3 }')
    [ -n "$pin" ] || continue   # (not one of this program's)
    s=${pin:0:12}
    [ -e "$d/.git" ] && git -C "$d" cat-file -e "$pin^{commit}" 2>/dev/null || { no "$n: $s is not here (git submodule update --init $d)"; continue; }
    v=$(git -C "$d" show "$pin:$header" 2>/dev/null | sed -nE "s/^#define ${name}_VERSION_(MAJOR|MINOR|PATCH) +([0-9]+).*/\2/p" | paste -sd. -)
    [[ "$v" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { no "$n: no version in $header at $s"; continue; }
    t=v$v
    tag="git -C $d tag -a $t $pin -m '$n $v'" push="git -C $d push origin $t"
    ask() { git -C "$d" ls-remote origin "refs/tags/$t" "refs/tags/$t^{}" 2>&1; }
    remote=$(ask) || remote=$(ask) || { no "$n: its origin did not answer: $(tail -1 <<<"$remote")"; continue; }
    # (an annotated tag has a second line, "^{}": the commit it is on)
    at=$(awk -v r="refs/tags/$t^{}" '$2 == r { print $1 }' <<<"$remote")
    if [ "$at" = "$pin" ]; then echo "lib-tags: $n $t"; continue; fi
    if [ -n "$at" ]; then
        no "$n: pinned at $s, but $t is ${at:0:12}: pin that one, or raise the version in $header, commit, and tag that"
    elif [ -n "$(awk -v r="refs/tags/$t" '$2 == r' <<<"$remote")" ]; then
        no "$n: $t on its origin is not an annotated tag"
        cmd "git -C $d push origin :refs/tags/$t; git -C $d tag -d $t; $tag && $push"
    elif [ "$(git -C "$d" cat-file -t "refs/tags/$t" 2>/dev/null)" = tag ] && [ "$(git -C "$d" rev-parse "refs/tags/$t^{}")" = "$pin" ]; then
        no "$n: $t is only here, not on its origin"
        cmd "$push"
    else
        no "$n: $s ($v) has no tag $t"
        cmd "$tag && $push"
    fi
done
exit $bad
