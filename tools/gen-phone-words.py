#!/usr/bin/env python3
"""The phone apps' words from apps/locales/<tag>/phone.ftl (called by tools/gen-i18n.sh, --check too):
    iOS      apps/ios/YRemote/<lang>.lproj/{Localizable,InfoPlist}.strings and Words.swift (W.connect, W.lastAt(when))
    Android  apps/android/app/src/main/res/values[-<lang>]/words.xml (R.string.connect)
A message is one line of text with { $name } in it, no more of Fluent than that: its numbers are given as text. en-US has
every one; what another language leaves out is an error (a phone has no window of ours to fall back in)."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "apps", "locales")
IOS, ANDROID = os.path.join(ROOT, "apps", "ios", "YRemote"), os.path.join(ROOT, "apps", "android", "app", "src", "main", "res")
LANGS = {"en-US": ("en", "values"), "zh-CN": ("zh-Hans", "values-zh")}
INFO = {"perm-camera": "NSCameraUsageDescription", "perm-network": "NSLocalNetworkUsageDescription"}
VAR = re.compile(r"\{ *\$([a-z][a-z0-9_]*) *\}")


def parse(path):
    out = {}
    for n, line in enumerate(open(path, encoding="utf-8").read().split("\n"), 1):
        if not line.strip() or line.startswith("#"):
            continue
        m = re.match(r"^([a-z][a-z0-9-]*) = (\S.*)$", line)
        if not m or m.group(1) in out or re.search(r"[{}]", VAR.sub("", m.group(2))):
            sys.exit(f"{path}:{n}: not 'id = text' (once)")
        out[m.group(1)] = m.group(2)
    return out


def camel(k):
    a = k.split("-")
    s = a[0] + "".join(x.capitalize() for x in a[1:])
    return f"`{s}`" if s in ("again", "in", "is", "as", "default", "repeat") else s


def places(text, order, form):   # { $name } -> its place, as the platform writes it
    return VAR.sub(lambda m: form % (order.index(m.group(1)) + 1), text)


def main():
    words = {t: parse(os.path.join(SRC, t, "phone.ftl")) for t in LANGS}
    en = words["en-US"]
    files = {}
    order = {k: list(dict.fromkeys(VAR.findall(v))) for k, v in en.items()}
    for t, (lproj, values) in LANGS.items():
        w = words[t]
        if list(w) != list(en):
            sys.exit(f"{t}: not the same messages in the same order as en-US: {sorted(set(w) ^ set(en)) or 'order'}")
        s, info, x = [], [], []
        for k, v in w.items():
            if sorted(set(VAR.findall(v))) != sorted(order[k]):
                sys.exit(f"{t}: {k}: not the variables of en-US")
            esc = v.replace("\\", "\\\\").replace('"', '\\"').replace("%", "%%" if order[k] else "%")
            if k in INFO:
                info.append(f'{INFO[k]} = "{esc}";')
                continue
            s.append(f'"{k}" = "{places(esc, order[k], "%%%d$@")}";')
            a = v.replace("&", "&amp;").replace("<", "&lt;").replace("'", "\\'").replace('"', '\\"').replace("%", "%%" if order[k] else "%")
            x.append(f'    <string name="{k.replace("-", "_")}">{places(a, order[k], "%%%d$s")}</string>')
        head = "Made by tools/gen-phone-words.py from apps/locales: change it there"
        files[os.path.join(IOS, f"{lproj}.lproj", "Localizable.strings")] = f"/* {head} */\n" + "\n".join(s) + "\n"
        files[os.path.join(IOS, f"{lproj}.lproj", "InfoPlist.strings")] = f"/* {head} */\n" + "\n".join(info) + "\n"
        if os.path.isdir(ANDROID):
            files[os.path.join(ANDROID, values, "words.xml")] = f'<?xml version="1.0" encoding="utf-8"?>\n<!-- {head} -->\n<resources>\n' + "\n".join(x) + "\n</resources>\n"
    sw = [f"// {head}", "import Foundation", "", "enum W {",
          "    private static func s(_ k: String) -> String { NSLocalizedString(k, comment: \"\") }",
          "    private static func s(_ k: String, _ a: String...) -> String { String(format: s(k), arguments: a) }"]
    for k in en:
        if k in INFO:
            continue
        if order[k]:
            sw.append(f"    static func {camel(k)}({', '.join('_ ' + n + ': String' for n in order[k])}) -> String {{ s(\"{k}\", {', '.join(order[k])}) }}")
        else:
            sw.append(f"    static var {camel(k)}: String {{ s(\"{k}\") }}")
    files[os.path.join(IOS, "Words.swift")] = "\n".join(sw + ["}", ""])
    stale = []
    for p, text in files.items():
        if os.path.exists(p) and open(p, encoding="utf-8").read() == text:
            continue
        stale.append(os.path.relpath(p, ROOT))
        if "--check" not in sys.argv:
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "w", encoding="utf-8").write(text)
    if stale and "--check" in sys.argv:
        sys.exit("not what apps/locales makes (run tools/gen-i18n.sh): " + ", ".join(stale))


main()
