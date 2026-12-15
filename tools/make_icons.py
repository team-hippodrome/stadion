#!/usr/bin/env python3 -I
"""Draws Stadion's app icon on every platform: the "1" of the STAD1ON logo (the 1 that stands in for the I), in the
logo's red with a pink bevel, a black outline and a black drop shadow to the lower left, alone on transparency (no
tile). Our own drawing: no game art, Nintendo logos or trademarks.

Writes
- tools/macos/AppIcon.png: 1024 px macOS icon (the 1 inside the macOS grid's 824 px);
  tools/make_app.sh and tools/make_macos_bundle.py turn it into AppIcon.icns
- tools/launcher/assets/stadion.png: the 1 filling 256 px (AppImage, Linux .desktop icon)
- tools/launcher/assets/stadion.ico: the same at 16-256 px, PNG-compressed entries (the Windows executable)
- android/app/src/main/res/mipmap-*/ic_launcher_background.png and ic_launcher_foreground.png: the two layers of the
  adaptive launcher icon (Android 8+) at 108 dp, plain white and the 1 alone on transparency, scaled so the 1
  stays inside the 66 dp safe zone; the foreground is also the themed icon's monochrome layer
- android/app/src/main/res/mipmap-*/ic_launcher.png: the 1 at 48 dp (older Android)

Needs Python 3 with Pillow and numpy (pip install pillow numpy); runs on any OS.
Usage: tools/make_icons.py
"""
import io, math, os, struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SS = 4  # supersampling
RED, PINK, DARK = (0xE6, 0x00, 0x12), (0xF7, 0x89, 0x92), (0x9A, 0x00, 0x0C)

# The 1 in glyph units (y down): a slab "1" with a chamfered flag at the top left and a wide foot, like the logo's
ONE = [(70, 0), (200, 0), (200, 300), (236, 300), (250, 314), (250, 360), (0, 360), (0, 314), (14, 300),
       (60, 300), (60, 128), (12, 128), (0, 116), (0, 68)]
ONE_W, ONE_H = 250, 360
OUTLINE, SHADOW = 15, (-14, 20)  # black outline width, drop shadow offset (glyph units)


def offset(poly, d):
    """Mitred outward offset of a simple polygon by d."""
    area = sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]))
    sign = -1 if area > 0 else 1  # outward normal side depends on winding (y down)
    out, n = [], len(poly)
    for i in range(n):
        p0, p1, p2 = poly[i - 1], poly[i], poly[(i + 1) % n]
        normals = []
        for (ax, ay), (bx, by) in ((p0, p1), (p1, p2)):
            ex, ey = bx - ax, by - ay
            ln = math.hypot(ex, ey)
            normals.append((sign * -ey / ln, sign * ex / ln))
        (n1x, n1y), (n2x, n2y) = normals
        k = d / (1 + n1x * n2x + n1y * n2y)
        out.append((p1[0] + (n1x + n2x) * k, p1[1] + (n1y + n2y) * k))
    return out


def mask(size, poly):
    m = Image.new("L", size, 0)
    ImageDraw.Draw(m).polygon(poly, fill=255)
    return m


def draw_one(size, height):
    """The styled 1, centred in a transparent size x size image, the glyph `height` px tall (outline excluded)."""
    S = size * SS
    s = height * SS / ONE_H
    ox = S / 2 - (ONE_W * s) / 2 - SHADOW[0] * s / 2
    oy = S / 2 - (ONE_H * s) / 2 - SHADOW[1] * s / 2
    place = lambda poly, dx=0, dy=0: [(ox + (x + dx) * s, oy + (y + dy) * s) for x, y in poly]
    body = place(ONE)
    outer = offset(ONE, OUTLINE)
    # black: the outlined glyph swept along the shadow offset (a solid extrusion, like the logo's)
    black = Image.new("L", (S, S), 0)
    steps = int(math.hypot(*SHADOW) * s) + 1
    d = ImageDraw.Draw(black)
    for i in range(steps + 1):
        t = i / steps
        d.polygon(place(outer, SHADOW[0] * t, SHADOW[1] * t), fill=255)
    # red body with a soft pink bevel round the inside of every edge, lit from the upper left
    m = mask((S, S), body)
    mf = np.asarray(m, np.float32) / 255
    soft = np.asarray(m.filter(ImageFilter.GaussianBlur(10 * s)), np.float32) / 255
    edge = np.asarray(m.filter(ImageFilter.GaussianBlur(2.5 * s)), np.float32) / 255
    rim = np.clip((1 - soft) * 3.2, 0, 1) * np.clip(edge * 1.6 - 0.25, 0, 1) * mf  # a pink ridge just inside the edge
    gy, gx = np.gradient(soft)
    light = gx * 0.6 + gy * 0.8  # inward slope facing the upper left (left and top edges) lights up more
    light = light / (np.abs(light).max() + 1e-6)
    hi = np.clip(rim * (0.8 + 0.35 * light), 0, 1)
    sh = np.clip(rim * -light * 0.35, 0, 1)
    rgb = np.empty((S, S, 3), np.float32)
    for c in range(3):
        v = RED[c] + (PINK[c] - RED[c]) * hi
        rgb[..., c] = v + (DARK[c] - v) * sh
    bk = np.asarray(black, np.float32) / 255
    out = np.zeros((S, S, 4), np.float32)
    out[..., :3] = rgb * mf[..., None]  # black elsewhere
    out[..., 3] = np.maximum(bk, mf) * 255
    img = Image.fromarray(out.clip(0, 255).astype(np.uint8), "RGBA")
    return img.resize((size, size), Image.LANCZOS)


def ico(path, tile):
    sizes = (16, 24, 32, 48, 64, 128, 256)
    pngs = []
    for s in sizes:
        b = io.BytesIO()
        tile.resize((s, s), Image.LANCZOS).save(b, "PNG")
        pngs.append(b.getvalue())
    offs = 6 + 16 * len(sizes)
    head, data = struct.pack("<HHH", 0, 1, len(sizes)), b""
    for s, d in zip(sizes, pngs):
        head += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(d), offs + len(data))
        data += d
    with open(path, "wb") as f:
        f.write(head + data)


def main():
    # the 1 alone on transparency, no tile. Glyph units with outline and shadow: 294 wide, 410 tall
    # macOS: inside the 824 px icon grid of the 1024 px canvas
    mac = draw_one(1024, 720)
    mac.save(os.path.join(ROOT, "tools", "macos", "AppIcon.png"))
    # desktop (AppImage, Windows): filling the canvas
    full = draw_one(1024, 880)
    assets = os.path.join(ROOT, "tools", "launcher", "assets")
    full.resize((256, 256), Image.LANCZOS).save(os.path.join(assets, "stadion.png"))
    ico(os.path.join(assets, "stadion.ico"), full)
    # Android: 108 dp layers; the launcher shows the middle 72 dp and the safe zone is 66 dp, so the 1 (with its
    # outline and shadow) gets about 50 of the 108 dp in height, on a plain white background layer
    res = os.path.join(ROOT, "android", "app", "src", "main", "res")
    bg, fg = Image.new("RGBA", (1024, 1024), (255, 255, 255, 255)), draw_one(1024, 380)
    for name, px in (("mdpi", 108), ("hdpi", 162), ("xhdpi", 216), ("xxhdpi", 324), ("xxxhdpi", 432)):
        d = os.path.join(res, "mipmap-" + name)
        bg.resize((px, px)).save(os.path.join(d, "ic_launcher_background.png"))
        fg.resize((px, px), Image.LANCZOS).save(os.path.join(d, "ic_launcher_foreground.png"))
        full.resize((px * 4 // 9, px * 4 // 9), Image.LANCZOS).save(os.path.join(d, "ic_launcher.png"))
    print("wrote AppIcon.png, stadion.png, stadion.ico and the Android launcher icons")


if __name__ == "__main__":
    main()
