#!/usr/bin/env python3
"""YRemote's icons and the disk image's background, drawn here (no source artwork): a rounded square in YRemote's
blue, a screen on it and a pointer reaching into it (one computer reaching another).

    python3 -I tools/gen-icons.py      -> packaging/icons/yremote-1024.png, packaging/macos/YRemote.icns,
                                          packaging/windows/yremote.ico, packaging/macos/dmg-background.png (@1x, @2x)

The outputs are committed; run again after changing the drawing. Needs Pillow; iconutil (macOS) for the .icns."""
import os
import shutil
import subprocess
import sys
import tempfile

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
S = 1024


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def icon(size=S):
    k = size / S
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    # the tile: macOS's grid (an 824 square in 1024, radius 185), a top-to-bottom gradient
    m, r = int(100 * k), int(185 * k)
    tile = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    grad = Image.new("RGBA", (size, size))
    gd = ImageDraw.Draw(grad)
    top, bottom = (74, 144, 255), (32, 82, 206)
    for y in range(size):
        gd.line([(0, y), (size, y)], fill=lerp(top, bottom, y / size) + (255,))
    mask = Image.new("L", (size, size), 0)
    ImageDraw.Draw(mask).rounded_rectangle([m, m, size - m, size - m], radius=r, fill=255)
    tile.paste(grad, (0, 0), mask)
    # a soft shadow under the tile
    sh = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([m, m + int(14 * k), size - m, size - m + int(14 * k)], radius=r, fill=(0, 0, 0, 90))
    sh = sh.filter(ImageFilter.GaussianBlur(18 * k))
    img.alpha_composite(sh)
    img.alpha_composite(tile)
    d = ImageDraw.Draw(img)
    # the screen: a white outline with a dark glass, its stand
    sx0, sy0, sx1, sy1 = int(250 * k), int(285 * k), int(774 * k), int(640 * k)
    lw = max(1, int(34 * k))
    d.rounded_rectangle([sx0, sy0, sx1, sy1], radius=int(46 * k), fill=(18, 36, 86, 255), outline=(255, 255, 255, 255), width=lw)
    d.rounded_rectangle([int(452 * k), int(640 * k), int(572 * k), int(720 * k)], radius=int(6 * k), fill=(255, 255, 255, 255))
    d.rounded_rectangle([int(372 * k), int(706 * k), int(652 * k), int(744 * k)], radius=int(19 * k), fill=(255, 255, 255, 255))
    # the pointer reaching into the screen, white with a blue edge
    p = [(560, 390), (560, 630), (614, 578), (650, 664), (688, 648), (652, 562), (726, 560)]
    pts = [(int(x * k), int(y * k)) for x, y in p]
    d.polygon(pts, fill=(255, 255, 255, 255))
    d.line(pts + [pts[0]], fill=(32, 82, 206, 255), width=max(1, int(14 * k)), joint="curve")
    # a short trail: from somewhere else into the screen
    for i, a in enumerate((60, 110, 170)):
        x = int((380 + i * 44) * k)
        y = int((452 + i * 26) * k)
        rr = int((12 + i * 3) * k)
        d.ellipse([x - rr, y - rr, x + rr, y + rr], fill=(255, 255, 255, a))
    return img


def background(scale):
    w, h = 640 * scale, 400 * scale
    bg = Image.new("RGBA", (w, h), (246, 247, 250, 255))
    d = ImageDraw.Draw(bg)
    for y in range(h):   # (a faint gradient)
        d.line([(0, y), (w, y)], fill=lerp((250, 251, 253), (236, 239, 245), y / h) + (255,))
    # the arrow from the app's place (160, 200) to Applications' (480, 200), in points
    y = 190 * scale
    d.line([(250 * scale, y), (378 * scale, y)], fill=(120, 134, 160, 255), width=6 * scale)
    d.polygon([(372 * scale, y - 16 * scale), (398 * scale, y), (372 * scale, y + 16 * scale)], fill=(120, 134, 160, 255))
    font = None
    for f in ("/System/Library/Fonts/Hiragino Sans GB.ttc", "/System/Library/Fonts/STHeiti Light.ttc", "/System/Library/Fonts/Supplemental/Arial.ttf", "/System/Library/Fonts/Helvetica.ttc"):
        try:
            font = ImageFont.truetype(f, 15 * scale)
            break
        except OSError:
            pass
    text = "Drag YRemote to Applications  ·  把 YRemote 拖进“应用程序”"
    if font:
        tw = d.textlength(text, font=font)
        d.text(((w - tw) / 2, 318 * scale), text, fill=(96, 106, 124, 255), font=font)
    return bg


def main():
    out_png = os.path.join(ROOT, "packaging/icons/yremote-1024.png")
    os.makedirs(os.path.dirname(out_png), exist_ok=True)
    big = icon(S)
    big.save(out_png)
    # Windows: one .ico with the sizes Explorer and the taskbar ask for
    ico = os.path.join(ROOT, "packaging/windows/yremote.ico")
    os.makedirs(os.path.dirname(ico), exist_ok=True)
    big.save(ico, sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    # macOS: an iconset made into an .icns by iconutil
    icns = os.path.join(ROOT, "packaging/macos/YRemote.icns")
    if shutil.which("iconutil"):
        tmp = tempfile.mkdtemp()
        iset = os.path.join(tmp, "YRemote.iconset")
        os.makedirs(iset)
        for s in (16, 32, 128, 256, 512):
            big.resize((s, s), Image.LANCZOS).save(os.path.join(iset, f"icon_{s}x{s}.png"))
            big.resize((s * 2, s * 2), Image.LANCZOS).save(os.path.join(iset, f"icon_{s}x{s}@2x.png"))
        subprocess.run(["iconutil", "-c", "icns", iset, "-o", icns], check=True)
        shutil.rmtree(tmp)
    else:
        print("gen-icons: no iconutil (not macOS): the .icns kept as it is", file=sys.stderr)
    background(1).save(os.path.join(ROOT, "packaging/macos/dmg-background.png"))
    background(2).save(os.path.join(ROOT, "packaging/macos/dmg-background@2x.png"))
    print("gen-icons: icons and the disk image's background written")


if __name__ == "__main__":
    main()
