# (sourced after android-dev.sh) A keyboard and a trackpad as if joined by Bluetooth, made on the device with its own
# `uinput` for as long as this run: what the app is told is what a real one's says, which injected events do not
# (their keys come from no keyboard, their touches are no gestures).
inputs_start() {
    mkfifo "$S/uinput"
    adb_ shell uinput - < "$S/uinput" > "$S/uinput.log" 2>&1 &
    exec 3> "$S/uinput"
    python3 - >&3 <<'P'
import json
def axis(code, most, res): return {"code": code, "info": {"value": 0, "minimum": 0, "maximum": most, "fuzz": 0, "flat": 0, "resolution": res}}
def make(i, name, conf, **more): print(json.dumps({"id": i, "command": "register", "name": name, "vid": 6353, "pid": 4660 + i, "bus": "bluetooth", "configuration": [{"type": t, "data": d} for t, d in conf], **more}))
make(1, "yremote keyboard", [(100, [1]), (101, list(range(1, 128)))])          # UI_SET_EVBIT EV_KEY, UI_SET_KEYBIT
# 100 x 60 mm, five fingers, all of it a button (INPUT_PROP_POINTER, _BUTTONPAD)
make(2, "yremote trackpad", [(100, [1, 3]), (101, [272, 325, 328, 330, 333, 334, 335]), (103, [0, 1, 47, 53, 54, 57]), (110, [0, 2])],
     abs_info=[axis(0, 4000, 40), axis(1, 2400, 40), axis(47, 4, 0), axis(53, 4000, 40), axis(54, 2400, 40), axis(57, 65535, 0)])
P
}
inputs_stop() { exec 3>&-; }

# Linux's codes of keys, all down and up again; HOLD: how long
press() {
    local k down= up=
    for k in "$@"; do down+="1,$k,1,0,0,0,"; up="1,$k,0,0,0,0,$up"; done
    echo "{\"id\":1,\"command\":\"inject\",\"events\":[${down%,}]}" >&3
    sleep "${HOLD:-0.08}"
    echo "{\"id\":1,\"command\":\"inject\",\"events\":[${up%,}]}" >&3
}

# <x0 y0 x1 y1>...: the fingers' ways on the trackpad (its units: 4000 x 2400), together. CLICK=1: pressed down at the end of it
swipe_pad() {
    python3 - "${CLICK:-}" "$@" >&3 <<'P'
import json, sys, time
click, v = sys.argv[1], [int(a) for a in sys.argv[2:]]
f = [v[i:i + 4] for i in range(0, len(v), 4)]
many = {1: 325, 2: 333, 3: 334}[len(f)]
def send(e): print(json.dumps({"id": 2, "command": "inject", "events": e + [0, 0, 0]}), flush=True)
def rest(ms): time.sleep(ms / 1000)          # (the program's own delays are not kept: all at once)
def at(k):
    e = []
    for i, (x0, y0, x1, y1) in enumerate(f):
        x, y = round(x0 + (x1 - x0) * k), round(y0 + (y1 - y0) * k)
        e += [3, 47, i] + ([3, 57, 100 + i] if k == 0 else []) + [3, 53, x, 3, 54, y] + ([3, 0, x, 3, 1, y] if i == 0 else [])
    return e
send(at(0) + [1, 330, 1, 1, many, 1])
n = 40
for i in range(1, n + 1):
    rest(10)
    send(at(i / n))
if click:
    rest(150); send([1, 272, 1]); rest(80); send([1, 272, 0]); rest(80)
send([w for i in range(len(f)) for w in (3, 47, i, 3, 57, -1)] + [1, 330, 0, 1, many, 0])
rest(300)
P
}
