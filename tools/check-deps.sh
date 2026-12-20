#!/bin/bash
# The layers of src/ include only what is below them (CLAUDE.md "目录与分层"):
#   base < proto, os;  session: base proto os (+ libnpf);  host, viewer: base proto os session;  service: + host;
#   ui: base proto os viewer (+ CUI);
#   app (the program's main: it puts the host and the viewer together): all of them
# Also: no bare snprintf in src/ (yb_snprintf: never a character cut in half). Prints what breaks a rule and exits 1.
cd "$(dirname "$0")/.."
status=0
allowed() {
    case $1 in
    base) echo "base" ;;
    proto) echo "base proto" ;;
    os) echo "base os" ;;
    session) echo "base proto os session" ;;
    host) echo "base proto os session host" ;;
    viewer) echo "base proto os session viewer" ;;
    service) echo "base proto os session host service" ;;
    ui) echo "base proto os viewer ui" ;;
    app) echo "base proto os session host viewer service ui app" ;;
    esac
}
for layer in base proto os session host viewer service ui app; do
    [ -d "src/$layer" ] || continue
    ok=" $(allowed $layer) "
    while IFS= read -r line; do
        f=${line%%:*}
        inc=$(echo "$line" | sed -E 's/.*#include "([^/"]+)\/.*/\1/')
        [ "$inc" = "$line" ] && continue
        case "$ok" in *" $inc "*) ;; *) echo "check-deps: $f includes $inc/ (a $layer file may include only:$ok)"; status=1 ;; esac
    done < <(grep -rn '#include "[a-z]*/' "src/$layer" 2>/dev/null)
    if [ "$layer" != ui ] && [ "$layer" != app ] && grep -rln '#include <cui/' "src/$layer" >/dev/null 2>&1; then
        echo "check-deps: CUI outside src/ui: $(grep -rln '#include <cui/' "src/$layer" | tr '\n' ' ')"; status=1
    fi
done
if grep -rnE '(^|[^_a-z])snprintf\(' src --include=*.c --include=*.m --include=*.h | grep -v 'yb_snprintf\|vsnprintf' | grep -v 'src/base/util.c'; then
    echo "check-deps: bare snprintf (use yb_snprintf)"; status=1
fi
[ $status = 0 ] && echo "check-deps ok"
exit $status
