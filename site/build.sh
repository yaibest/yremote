#!/bin/bash
# The site, built into site/public and checked. --serve: then at http://127.0.0.1:1777. (Media: site/tools/media.py, see README.md.)
set -eu
cd "$(dirname "$0")"
[ -f data/releases.json ] || echo '{}' > data/releases.json
rm -rf public
hugo --minify --quiet
python3 -I scripts/check.py
[ "${1:-}" != --serve ] || exec python3 -I -m http.server 1777 --bind 127.0.0.1 --directory public
