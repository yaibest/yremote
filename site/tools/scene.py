
#!/usr/bin/env python3
"""A scene of scenes.txt as the window's steps (YREMOTE_TEST_INPUT, src/app/main.c): scene.py <name> <en|zh> -> "WxH steps" """
import os, re, sys
name, lang = sys.argv[1:]
HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = {"enter": 2, "escape": 3}      # CUI_KEY_ENTER, CUI_KEY_ESCAPE (cui.h)
on, win, steps, t = False, "", [], 0.0
for l in open(os.path.join(HERE, "scenes.txt"), encoding="utf-8"):
    l = l.split(" #")[0].strip()
    if not l or l[0] == "#": continue
    m = re.match(r"\[(\S+) (\d+x\d+)\]", l)
    if m: on = m[1] == name; win = m[2] if on else win; continue
    if not on: continue
    l = re.sub(r"\{([^|}]*)\|([^}]*)\}", lambda m: m[1] if lang == "zh" else m[2], l)
    at, rest = l.split(" ", 1)
    t = t + float(at[1:]) if at[0] == "+" else float(at)
    if rest.startswith("click"):          # a press, held a moment
        steps += ["%.3f d" % t, "%.3f u" % (t + .09)]
    elif rest.startswith("type "):        # a person's typing
        for i, c in enumerate(rest[5:]):
            steps.append("%.3f t %s" % (t, c)); t += .045 + .03 * ((i * 7 % 5) / 5)
    elif rest in KEYS: steps.append("%.3f k %d 0" % (t, KEYS[rest]))
    else: steps.append("%.3f %s" % (t, rest))
if not win: sys.exit("no scene " + name)
print(win, ";".join(steps))
