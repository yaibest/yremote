#!/usr/bin/env python3
# A recording's boxes (docs/record.md): whole ones end to end, a finished file ftyp mdat moov, one cut short ftyp free
# moov (moof mdat)... Prints "finished|cut FRAMES SECONDS"; exits 1 when it is neither. Usage: mp4_look.py FILE
import struct, sys
d = open(sys.argv[1], 'rb').read()
def boxes(a, z):
    out = []
    while a + 8 <= z:
        n, t, h = struct.unpack('>I', d[a:a + 4])[0], d[a + 4:a + 8].decode('latin1'), 8
        if n == 1: n, h = struct.unpack('>Q', d[a + 8:a + 16])[0], 16
        if n < h or a + n > z: break   # (cut short: the last one is not whole)
        out.append((t, a + h, a + n))
        a += n
    return out, a
def find(path, a, z):
    for t, b, e in boxes(a, z)[0]:
        if t == path[0]: return (b, e) if len(path) == 1 else find(path[1:], b, e)
u32 = lambda a: struct.unpack('>I', d[a:a + 4])[0]
top, at = boxes(0, len(d))
names = [t for t, _, _ in top]
if names == ['ftyp', 'mdat', 'moov'] and at == len(d):
    m = next(b for b in top if b[0] == 'moov')
    s = find(['trak', 'mdia', 'minf', 'stbl', 'stsz'], m[1], m[2])
    h = find(['mvhd'], m[1], m[2])
    secs = struct.unpack('>Q', d[h[0] + 24:h[0] + 32])[0] / u32(h[0] + 20)
    print('finished %d %.2f' % (u32(s[0] + 8), secs))
elif names[:3] == ['ftyp', 'free', 'moov'] and names[3:5] == ['moof', 'mdat']:
    n = 0
    for t, b, e in top:
        if t == 'moof': r = find(['traf', 'trun'], b, e); n += u32(r[0] + 4)
    print('cut %d 0' % n)
else:
    print(names, at, len(d)); sys.exit(1)
