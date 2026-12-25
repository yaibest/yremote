#!/bin/bash
# The pictures a UI test kept (an .xcresult), under their names: phone-shots.sh <result> <folder>
T=$(mktemp -d "${TMPDIR:-/tmp}/phone-shots.XXXXXX")
trap 'rm -rf "$T"' EXIT
mkdir -p "$2"
xcrun xcresulttool export attachments --path "$1" --output-path "$T" > /dev/null 2>&1
python3 -I - "$T" "$2" <<'PY'
import json, os, shutil, sys
d, to = sys.argv[1:]
for t in json.load(open(os.path.join(d, "manifest.json"))):
    for a in t["attachments"]:
        n = a["suggestedHumanReadableName"].split("_")[0]
        f = a["exportedFileName"]
        shutil.move(os.path.join(d, f), os.path.join(to, n + ".png" if f.endswith(".png") else "failed" + os.path.splitext(f)[1]))
PY
