#!/bin/bash
# The interface's text tables from src/app/locales/<tag>/yremote.ftl (YKit's tools/gen-i18n.py; src/app/strings.h):
#   tools/gen-i18n.sh            src/app/tr_ids.h and src/app/tr_table.c made again (after changing a .ftl)
#   tools/gen-i18n.sh --check    fails when they are not what the .ftl files make (tests/run.sh)
set -eu
cd "$(dirname "$0")/.."
python3 -I tools/gen-phone-words.py "$@"   # (the phone apps': apps/locales)
exec python3 -I third_party/ykit/tools/gen-i18n.py --src src/app/locales --ids src/app/tr_ids.h --table src/app/tr_table.c \
    --name yremote --prefix STR_ --include app/tr_ids.h "$@"
