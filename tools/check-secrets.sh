#!/bin/bash
# Nothing like a credential in what git keeps (the public repository once had a computer's access password in docs/):
# private keys, services' tokens, a password or key written out in the docs, a direct key's shape, and the values of
# the test computers' credential files on this Mac (~/yremote-*.txt), never printed. A line that only looks like one
# says "not-a-secret". Usage: tools/check-secrets.sh
set -u
cd "$(dirname "$0")/.."
bad=0
list() { git ls-files -- . ':!third_party'; git -C third_party/libyremote ls-files -- . ':!third_party' ':!tests/fuzz/seeds' | sed 's|^|third_party/libyremote/|'
         git -C third_party/yremote-kit ls-files | sed 's|^|third_party/yremote-kit/|'; }
hit() {   # name, regex: the file and line only, not what it found
    local out
    out=$(list | tr '\n' '\0' | xargs -0 perl -ne 'BEGIN { $re = shift @ARGV } next if /not-a-secret/; print "$ARGV:$.\n" if /$re/; } continue { close ARGV if eof' "$2" 2>/dev/null)
    if [ -n "$out" ]; then echo "check-secrets: $1:"; echo "$out" | sed 's/^/  /'; bad=1; fi
}
hit "a private key" '-----BEGIN [A-Z ]*PRIVATE KEY'
hit "a service's token" '\b(AKIA[0-9A-Z]{16}|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|sk-[A-Za-z0-9_-]{24,}|xox[abprs]-[A-Za-z0-9-]{16,})\b'
hit "a password or key written out" '(?i)(password|passwd|密码|密钥|口令)\s*(is|是|为)?\s*[:：=]?\s*[`“"](?=[^`”"]*[0-9])(?=[^`”"]*[A-Za-z])[A-Za-z0-9!#%&*+.\/?@^_~-]{8,}[`”"]'
hit "a direct key" '(?<![A-Za-z0-9_])(?=[A-Z2-9]*[2-9][A-Z2-9]*[2-9])(?=(?:[2-9]*[A-HJKMNP-TV-Z]){4})[2-9A-HJKMNP-Z]{12}(?:[2-9A-HJKMNP-Z]{4})?(?![A-Za-z0-9_])'
for f in "$HOME"/yremote-*.txt; do
    [ -f "$f" ] || continue
    while IFS= read -r v; do
        [ ${#v} -ge 6 ] || continue
        out=$(list | tr '\n' '\0' | V="$v" xargs -0 perl -ne 'print "$ARGV:$.\n" if index($_, $ENV{V}) >= 0; close ARGV if eof' 2>/dev/null)
        if [ -n "$out" ]; then echo "check-secrets: a value of $(basename "$f"):"; echo "$out" | sed 's/^/  /'; bad=1; fi
    done < <(sed -n 's/^[^:]*:[[:space:]]*//p' "$f")
done
[ $bad = 0 ] && echo "check-secrets: ok"
exit $bad
