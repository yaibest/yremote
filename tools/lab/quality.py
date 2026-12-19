#!/usr/bin/env python3
"""The viewer's pictures against their source (YREMOTE_LAB_IMAGE's page): each dumped frame (YREMOTE_LAB_DUMP's
f*.ppm) read back to its scroll offset from the barcode the source drew at its top left, the same window cut from
the page, PSNR of the luma below the barcode. Pillow only.

    python3 -I tools/lab/quality.py <dump dir> <page.png> [crop.png]   -> PSNR per frame, mean / worst; the worst's crop"""
import glob
import math
import sys

from PIL import Image, ImageChops, ImageStat

BAR_N, BAR_PX = 16, 12


def offset(im):
    g = im.convert("L")
    v = 0
    for b in range(BAR_N):
        box = (b * BAR_PX + 3, 3, b * BAR_PX + BAR_PX - 3, BAR_PX - 3)
        if ImageStat.Stat(g.crop(box)).mean[0] > 127:
            v |= 1 << b
    return v


def psnr(a, b):
    d = ImageChops.difference(a, b)
    mse = sum(c * c * n for c, n in zip(range(256), d.histogram())) / (a.size[0] * a.size[1])
    return 99.0 if mse == 0 else 10 * math.log10(255 * 255 / mse)


def main():
    dump, page_path = sys.argv[1], sys.argv[2]
    page = Image.open(page_path).convert("RGB")
    rows = []
    for f in sorted(glob.glob(dump + "/f*.ppm")):
        im = Image.open(f).convert("RGB")
        w, h = im.size
        off = offset(im)
        if off + h > page.size[1] or w != page.size[0]:
            continue
        src = page.crop((0, off + BAR_PX * 2, w, off + h)).convert("L")
        got = im.crop((0, BAR_PX * 2, w, h)).convert("L")
        rows.append((psnr(src, got), f, off))
    if not rows:
        print("quality: no frames matched")
        return
    for p, f, off in rows:
        print("%s  offset %5d  PSNR %5.1f dB" % (f.split("/")[-1], off, p))
    ps = [r[0] for r in rows]
    print("quality: %d frames, mean %.1f dB, worst %.1f dB" % (len(ps), sum(ps) / len(ps), min(ps)))
    if len(sys.argv) > 3:
        p, f, off = min(rows)
        im = Image.open(f).convert("RGB")
        w, h = im.size
        x, y = w // 3, h // 3
        a = page.crop((x, off + y, x + 640, off + y + 300))
        b = im.crop((x, y, x + 640, y + 300))
        out = Image.new("RGB", (640, 610), (255, 255, 255))
        out.paste(a, (0, 0))
        out.paste(b, (0, 310))
        out.save(sys.argv[3])


if __name__ == "__main__":
    main()
