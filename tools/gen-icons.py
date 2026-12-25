#!/usr/bin/env python3
"""YRemote's icons and the disk image's background, drawn here (no source artwork), in ycode's look: its dark tile and
silver strokes, and ycode's Y (the family's mark) on a screen with a mouse pointer over the screen's corner (ycode adds a
terminal to the Y, YRemote remote control). Chosen 2026-12-19 (version E of research/icons/).

    python3 -I tools/gen-icons.py      -> packaging/icons/yremote-1024.png, packaging/macos/YRemote.icns,
                                          packaging/windows/yremote.ico, packaging/macos/dmg-background.png (@1x, @2x),
                                          src/app/tray_icon.c (the tray's, 36 x 36 RGBA), the phone apps' (apps/ios, apps/android)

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


TILE_TOP, TILE_BOT = (39, 40, 43), (12, 13, 15)        # ycode's tile
SIL_TOP, SIL_BOT = (255, 255, 255), (198, 201, 206)     # ycode's silver
Y_PTS = [(91, 82), (148, 139), (215, 72), (245, 72), (106, 211), (76, 211), (133, 154), (76, 97)]   # ycode's Y


def gradient(size, top, bot):
    """ycode's diagonal gradient, from the top left"""
    g = Image.new("RGB", (size, size))
    d = ImageDraw.Draw(g)
    for y in range(size):
        for x0 in range(0, size, 8):
            t = min(1, max(0, (y + x0 * 0.7) / (size * 1.7)))
            d.line([(x0, y), (x0 + 7, y)], fill=lerp(top, bot, t))
    return g


def glyph_mask(size):
    """the glyph as a mask on ycode's 512 grid (its tile spans 50..462): the screen, its stand, the Y, the pointer with a
    gap cut around it where it lies over the screen"""
    k = size / 512
    m = Image.new("L", (size, size), 0)
    d = ImageDraw.Draw(m)

    def poly(pts, fill=255):
        d.polygon([(x * k, y * k) for x, y in pts], fill=fill)

    poly([(110, 130), (402, 130), (402, 346), (110, 346)])
    poly([(132, 152), (380, 152), (380, 324), (132, 324)], 0)
    poly([(232, 346), (280, 346), (280, 372), (232, 372)])
    poly([(186, 372), (326, 372), (326, 390), (186, 390)])
    poly([(x * 0.95 + 103, y * 0.95 + 104) for x, y in Y_PTS])
    u = [(0, 0), (0, 1), (0.27, 0.76), (0.45, 1.13), (0.61, 1.05), (0.44, 0.69), (0.77, 0.68)]
    ptr = [(304 + x * 112, 262 + y * 112) for x, y in u]
    q = [(x * k, y * k) for x, y in ptr]
    gap = 9 * k
    d.polygon(q, fill=0)
    d.line(q + [q[0]], fill=0, width=int(2 * gap), joint="curve")
    for x, y in q:
        d.ellipse([x - gap, y - gap, x + gap, y + gap], fill=0)
    d.polygon(q, fill=255)
    return m


def icon(size=S):
    big = size * 4   # (drawn at 4x, scaled down)
    k = big / 512
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    sh = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rounded_rectangle([50 * k, 58 * k, 462 * k, 470 * k], radius=88 * k, fill=(0, 0, 0, 110))
    img.alpha_composite(sh.filter(ImageFilter.GaussianBlur(10 * k)))
    tm = Image.new("L", (big, big), 0)
    ImageDraw.Draw(tm).rounded_rectangle([50 * k, 50 * k, 462 * k, 462 * k], radius=88 * k, fill=255)
    img.paste(gradient(big, TILE_TOP, TILE_BOT), (0, 0), tm)
    ImageDraw.Draw(img).rounded_rectangle([51 * k, 51 * k, 461 * k, 461 * k], radius=87 * k, outline=(255, 255, 255, 18),
                                          width=max(1, int(k)))
    layer = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    layer.paste(gradient(big, SIL_TOP, SIL_BOT).convert("RGBA"), (0, 0), glyph_mask(big))
    img.alpha_composite(layer)
    return img.resize((size, size), Image.LANCZOS)


def tray_glyph(px, color):
    """the tray's icon, px square: the glyph alone, cropped to its box, in one color (black: macOS's template, drawn in
    the menu bar's color; white with a dark rim for Windows' taskbar)"""
    m = glyph_mask(512 * 4)
    g = m.crop(m.getbbox())
    side = max(g.size)
    sq = Image.new("L", (side, side), 0)
    sq.paste(g, ((side - g.size[0]) // 2, (side - g.size[1]) // 2))
    pad = px // 18   # (a pixel or two of room, as the system's own icons have)
    m = sq.resize((px - 2 * pad, px - 2 * pad), Image.LANCZOS)
    full = Image.new("L", (px, px), 0)
    full.paste(m, (pad, pad))
    out = Image.new("RGBA", (px, px), color + (0,))
    out.putalpha(full)
    if color != (0, 0, 0):   # (a dark rim: it shows on a light taskbar too)
        rim = Image.new("RGBA", (px, px), (20, 22, 26, 0))
        rim.putalpha(full.filter(ImageFilter.MaxFilter(3)).point(lambda a: int(a * 0.85)))
        rim.alpha_composite(out)
        out = rim
    return out


def phone_icons():
    """the phones' icons: iOS masks a full square itself (no transparency allowed); Android's launchers mask an adaptive
    icon of 108 dp whose middle 66 are always seen, its glyph alone here and again in one color for themed icons"""
    big = S * 2
    sq = gradient(big, TILE_TOP, TILE_BOT).convert("RGBA")
    g = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    m = glyph_mask(big)
    g.paste(gradient(big, SIL_TOP, SIL_BOT).convert("RGBA"), (0, 0), m)

    def middle(img, part):          # the tile's part of the drawing (50..462 of 512) made `part` of the square
        side = int(big * 412 / 512 / part)
        out = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        out.paste(img, ((side - big) // 2, (side - big) // 2))
        return out
    sq.alpha_composite(middle(g, 1).resize((big, big), Image.LANCZOS))
    ios = os.path.join(ROOT, "apps/ios/YRemote/Assets.xcassets")
    os.makedirs(os.path.join(ios, "AppIcon.appiconset"), exist_ok=True)
    sq.convert("RGB").resize((S, S), Image.LANCZOS).save(os.path.join(ios, "AppIcon.appiconset/icon.png"))
    res = os.path.join(ROOT, "apps/android/app/src/main/res/drawable-nodpi")
    os.makedirs(res, exist_ok=True)
    middle(g, 0.72).resize((432, 432), Image.LANCZOS).save(os.path.join(res, "ic_launcher_fg.png"))
    mono = Image.new("RGBA", (big, big), (255, 255, 255, 0))
    mono.putalpha(m)
    middle(mono, 0.72).resize((432, 432), Image.LANCZOS).save(os.path.join(res, "ic_launcher_mono.png"))


def tray_c(path):
    """src/app/tray_icon.c: the tray's two icons as RGBA arrays (generated: run this again, do not edit it)"""
    lines = ["/* Generated by tools/gen-icons.py: the tray's icons, 36 x 36 RGBA. Do not edit; run it again. */", ""]
    for name, color in (("yr_tray_template", (0, 0, 0)), ("yr_tray_color", (255, 255, 255))):
        raw = tray_glyph(36, color).tobytes()
        lines.append(f"const unsigned char {name}[36 * 36 * 4] = {{")
        for i in range(0, len(raw), 24):
            lines.append("    " + ",".join(str(b) for b in raw[i:i + 24]) + ",")
        lines.append("};")
    open(path, "w").write("\n".join(lines) + "\n")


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
    tray_c(os.path.join(ROOT, "src/app/tray_icon.c"))
    tray_glyph(72, (0, 0, 0)).save(os.path.join(ROOT, "packaging/icons/tray-template@2x.png"))
    phone_icons()
    print("gen-icons: icons, the tray's and the disk image's background written")


if __name__ == "__main__":
    main()
