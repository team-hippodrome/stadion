#!/usr/bin/env python3 -I
"""Writes the port's own type pictures as C data: src/port/generated/type_symbols.h.

Usage: tools/type_icons/make_type_symbols.py [<out.h>] [--preview <png>]

The game shows a move's type as a picture with writing on it, in two forms: a 32x9 label in the battle's move list
(hold R) and a 20x20 tile with one or two letters beside a move's name on the Pokemon cards and in the Lab. The ROM has
them in its own language only, and none for the Dark type. This file makes
  - language-neutral symbols for the text languages no ROM has (Korean and Portuguese; game/src/type_symbols.c): a pill
    (label) or a square (tile) in the type's colour with a white pictogram, made from simple shapes here (circle, flame,
    drop, leaf, bolt ...) rather than taken from any game. They are drawn at 8x and scaled down to twice the original's
    size, so they stay sharp at the port's higher resolutions;
  - the Dark type's label and tile in each ROM language, original drawings too (dark_icons.py).
The pictograms and the pills are Plethron's (its tools/font/make_type_symbols.py); Dark and the squares are new here.

The output is RGBA16 (5-5-5-1) in N64 byte order, like the textures the game loads from the ROM. Needs Pillow.
"""
import math, os, sys

from PIL import Image, ImageDraw, ImageFilter

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import dark_icons

W, H = 64, 18  # texels of a label
TILE = 40  # texels of a tile, each way
SS = 8  # supersampling
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DARK_LANGUAGES = ("en", "es", "it", "fr", "de", "jp")  # TypeSymbols_RomLanguage in game/src/type_symbols.c

# Gen 1 type ids (the index of gMoveData[].type) -> name, pill colour.
TYPES = {
    0x00: ("normal", (168, 160, 144)),
    0x01: ("fighting", (190, 52, 40)),
    0x02: ("flying", (128, 144, 232)),
    0x03: ("poison", (156, 64, 160)),
    0x04: ("ground", (200, 164, 88)),
    0x05: ("rock", (164, 140, 60)),
    0x07: ("bug", (140, 168, 32)),
    0x08: ("ghost", (100, 84, 150)),
    0x14: ("fire", (236, 120, 40)),
    0x15: ("water", (72, 132, 232)),
    0x16: ("grass", (84, 180, 72)),
    0x17: ("electric", (232, 188, 24)),
    0x18: ("psychic", (232, 84, 132)),
    0x19: ("ice", (96, 196, 208)),
    0x1A: ("dragon", (100, 72, 216)),
    0x1B: ("dark", dark_icons.COLOUR),
}
COUNT = 0x1C


def pictogram(name, d, cx, cy, u, fill):
    """Draws `name`'s symbol centred on (cx, cy); `u` is one unit of a 16x16 design grid."""
    def P(x, y):
        return (cx + (x - 8) * u, cy + (y - 8) * u)

    def poly(pts):
        d.polygon([P(x, y) for x, y in pts], fill=fill)

    def line(pts, w, f=None):  # f=0 cuts the line out of what is drawn
        f = fill if f is None else f
        d.line([P(x, y) for x, y in pts], fill=f, width=int(w * u), joint="curve")
        for x, y in (pts[0], pts[-1]):
            r = w * u / 2
            px, py = P(x, y)
            d.ellipse([px - r, py - r, px + r, py + r], fill=f)

    def disc(x, y, r, f=None):
        f = fill if f is None else f
        px, py = P(x, y)
        d.ellipse([px - r * u, py - r * u, px + r * u, py + r * u], fill=f)

    def ring(x, y, r, w):
        px, py = P(x, y)
        d.ellipse([px - r * u, py - r * u, px + r * u, py + r * u], outline=fill, width=int(w * u))

    if name == "normal":  # a plain ring
        ring(8, 8, 6, 2.6)
    elif name == "fighting":  # an impact burst
        pts = []
        for i in range(16):
            a = math.pi * 2 * i / 16 - math.pi / 2
            r = 7.6 if i % 2 == 0 else 3.6
            pts.append((8 + r * math.cos(a), 8 + r * math.sin(a)))
        poly(pts)
    elif name == "flying":  # a wing: three feathers sweeping back
        for i, (ln, y) in enumerate(((13, 4.5), (10.5, 8), (8, 11.5))):
            line([(2, 3.5 + i * 1.2), (2 + ln * 0.55, y - 0.5), (2 + ln, y)], 2.4)
    elif name == "poison":  # bubbles rising
        disc(6, 10.5, 4.2)
        disc(11.5, 5.5, 2.6)
        disc(13, 11.5, 1.6)
    elif name == "ground":  # dunes over a ground line
        poly([(0.5, 12), (4.5, 5.5), (7.5, 9), (11, 3), (15.5, 12)])
        line([(0.5, 14.3), (15.5, 14.3)], 1.8)
    elif name == "rock":  # a faceted boulder
        poly([(2.5, 14), (1, 8), (4.5, 2.5), (11, 2), (15, 7.5), (13.5, 14)])
        line([(4.5, 2.5), (7, 7.5), (15, 7.5)], 1.1, 0)
        line([(7, 7.5), (6, 14)], 1.1, 0)
    elif name == "bug":  # a beetle: body, head, antennae
        disc(8, 10, 4.6)
        disc(8, 4.6, 2.4)
        line([(7, 3.4), (4.2, 0.8)], 1.3)
        line([(9, 3.4), (11.8, 0.8)], 1.3)
    elif name == "ghost":  # a sheet with a wavy hem
        pts = [(3, 15), (3, 7)]
        for i in range(0, 181, 15):
            a = math.radians(180 + i)
            pts.append((8 + 5 * math.cos(a), 7 + 5.5 * math.sin(a)))
        pts += [(13, 7), (13, 15), (11.3, 12.8), (9.7, 15), (8, 12.8), (6.3, 15), (4.7, 12.8)]
        poly(pts)
    elif name == "fire":  # a flame
        disc(8, 10.6, 4.8)
        poly([(3.4, 9.5), (6, 4), (7.4, 6), (8.6, 0.6), (11.2, 5.6), (12.6, 9.5)])
    elif name == "water":  # a drop
        disc(8, 10.4, 4.8)
        poly([(3.6, 8.8), (8, 0.8), (12.4, 8.8)])
    elif name == "grass":  # a leaf with its midrib cut out
        leaf = []
        for i in range(0, 181, 10):
            t = math.radians(i)
            leaf.append((8 + 7 * math.cos(t) * 0.92, 8 - 4.2 * math.sin(t)))
        for i in range(180, 361, 10):
            t = math.radians(i)
            leaf.append((8 + 7 * math.cos(t) * 0.92, 8 - 4.2 * math.sin(t)))
        rot = []
        for x, y in leaf:
            a = math.radians(-35)
            dx, dy = x - 8, y - 8
            rot.append((8 + dx * math.cos(a) - dy * math.sin(a), 8 + dx * math.sin(a) + dy * math.cos(a)))
        poly(rot)
    elif name == "electric":  # a bolt
        poly([(10.5, 0.5), (3.5, 9), (7.6, 9), (5.5, 15.5), (12.5, 6.8), (8.4, 6.8)])
    elif name == "psychic":  # an eye
        top = [(x, 8 - 5 * math.sin(math.pi * (x - 0.5) / 15)) for x in [0.5 + i * 0.5 for i in range(31)]]
        poly(top + [(x, 16 - y) for x, y in reversed(top)])
        disc(8, 8, 3.6, 0)
        disc(8, 8, 2.3)
    elif name == "ice":  # a six-armed snowflake
        for i in range(3):
            a = math.pi * i / 3 + math.pi / 2
            dx, dy = 6.8 * math.cos(a), 6.8 * math.sin(a)
            line([(8 - dx, 8 - dy), (8 + dx, 8 + dy)], 1.9)
        disc(8, 8, 2)
    elif name == "dragon":  # a horned crest: a crescent with a spine
        poly([(2, 14), (5.5, 1.5), (7.2, 8.5), (8.8, 8.5), (10.5, 1.5), (14, 14), (8, 10.5)])
    elif name == "dark":  # an eclipse: a ring with one half dark (a crescent would read as the sleep stamp's moon)
        ring(8, 8, 6.8, 1.8)
        px, py = P(8, 8)
        d.pieslice([px - 5.6 * u, py - 5.6 * u, px + 5.6 * u, py + 5.6 * u], 90, 270, fill=fill)
    else:
        raise ValueError(name)


def symbol(name, colour):
    big = Image.new("RGBA", (W * SS, H * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    r = H * SS / 2 - 0.5 * SS
    dark = tuple(int(c * 0.55) for c in colour)
    light = tuple(min(255, int(c + (255 - c) * 0.35)) for c in colour)
    # the pill: dark rim, the colour, a lighter upper half
    d.rounded_rectangle([0.5 * SS, 0.5 * SS, W * SS - 0.5 * SS, H * SS - 0.5 * SS], radius=r, fill=dark + (255,))
    d.rounded_rectangle([1.5 * SS, 1.5 * SS, W * SS - 1.5 * SS, H * SS - 1.5 * SS], radius=r - SS, fill=colour + (255,))
    d.rounded_rectangle([2.5 * SS, 2 * SS, W * SS - 2.5 * SS, H * SS / 2], radius=(H * SS / 2 - 2 * SS) / 2,
                        fill=light + (255,))
    # the pictogram, with a dark outline so it reads on every colour
    mask = Image.new("L", big.size, 0)
    pictogram(name, ImageDraw.Draw(mask), W * SS / 2, H * SS / 2, 0.86 * SS, 255)
    outline = mask.filter(ImageFilter.MaxFilter(2 * SS + 1))
    big.paste(dark + (255,), (0, 0), outline)
    big.paste((255, 255, 255, 255), (0, 0), mask)
    return big.resize((W, H), Image.LANCZOS)


def tile(name, colour):
    """The symbol as a square, in the style of the ROM's letter tiles."""
    size = TILE * SS
    big = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    dark = tuple(int(c * 0.55) for c in colour)
    light = tuple(min(255, int(c + (255 - c) * 0.35)) for c in colour)
    d.rounded_rectangle([0, 0, size - 1, size - 1], radius=3 * SS, fill=dark + (255,))
    d.rounded_rectangle([2 * SS, 2 * SS, size - 2 * SS, size - 2 * SS], radius=3 * SS, fill=light + (255,))
    d.rounded_rectangle([4 * SS, 4 * SS, size - 2 * SS, size - 2 * SS], radius=3 * SS, fill=colour + (255,))
    mask = Image.new("L", big.size, 0)
    pictogram(name, ImageDraw.Draw(mask), size / 2, size / 2, 1.75 * SS, 255)
    outline = mask.filter(ImageFilter.MaxFilter(2 * SS + 1))
    big.paste(dark + (255,), (0, 0), outline)
    big.paste((255, 255, 255, 255), (0, 0), mask)
    return big.resize((TILE, TILE), Image.LANCZOS)


def rgba16(img):
    out = bytearray()
    data = img.convert("RGBA").tobytes()
    for r, g, b, a in (data[i:i + 4] for i in range(0, len(data), 4)):
        v = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | (1 if a >= 128 else 0)
        out += bytes(((v >> 8) & 0xFF, v & 0xFF))
    return out


def main():
    args = sys.argv[1:]
    preview = None
    if "--preview" in args:
        i = args.index("--preview")
        preview = args[i + 1]
        del args[i:i + 2]
    out = args[0] if args else os.path.join(ROOT, "src", "port", "generated", "type_symbols.h")
    labels = {t: symbol(n, c) for t, (n, c) in TYPES.items()}
    tiles = {t: tile(n, c) for t, (n, c) in TYPES.items()}
    lines = ["// Generated by tools/type_icons/make_type_symbols.py. Do not edit.",
             "// RGBA16 in N64 byte order. sTypeSymbols (%dx%d) and sTypeTileSymbols (%dx%d): the port's own language-neutral"
             % (W, H, TILE, TILE),
             "// symbols by Gen 1 type id (NULL: no such type). sDarkLabels (32x9) and sDarkTiles (20x20): the Dark type's",
             "// pictures by ROM language (%s), drawn by dark_icons.py." % ", ".join(DARK_LANGUAGES),
             "#define TYPE_SYMBOL_WIDTH %d" % W, "#define TYPE_SYMBOL_HEIGHT %d" % H, "#define TYPE_TILE_SIZE %d" % TILE,
             "#define TYPE_SYMBOL_COUNT %d" % COUNT, "#define DARK_LANGUAGE_COUNT %d" % len(DARK_LANGUAGES), ""]

    def picture(name, img):
        data = rgba16(img)
        lines.append("static const u8 %s[] __attribute__((aligned(8))) = {" % name)
        for i in range(0, len(data), 24):
            lines.append("    " + ", ".join("0x%02X" % b for b in data[i:i + 24]) + ",")
        lines.append("};")

    for table, prefix, imgs in (("sTypeSymbols", "sTypeSymbol_", labels), ("sTypeTileSymbols", "sTypeTile_", tiles)):
        for t, (n, _) in sorted(TYPES.items()):
            picture(prefix + n, imgs[t])
        lines.append("static const u8* const %s[TYPE_SYMBOL_COUNT] = {" % table)
        for t in range(COUNT):
            lines.append("    %s, // 0x%02X" % ((prefix + TYPES[t][0]) if t in TYPES else "NULL", t))
        lines.append("};")
    for table, prefix, draw, size in (("sDarkLabels", "sDarkLabel_", dark_icons.label, (32, 9)),
                                      ("sDarkTiles", "sDarkTile_", dark_icons.tile, (20, 20))):
        for lang in DARK_LANGUAGES:
            img = draw(lang)
            assert img.size == size, (lang, img.size)
            picture(prefix + lang, img)
        lines.append("static const u8* const %s[DARK_LANGUAGE_COUNT] = {" % table)
        lines += ["    %s%s," % (prefix, lang) for lang in DARK_LANGUAGES]
        lines.append("};")
    open(out, "w").write("\n".join(lines) + "\n")
    if preview:
        sheet = Image.new("RGBA", (4 * 4 * (W + TILE + 8), 4 * 4 * (TILE + 4)), (40, 40, 90, 255))
        for k, t in enumerate(sorted(TYPES)):
            x, y = (k % 4) * 4 * (W + TILE + 8) + 8, (k // 4) * 4 * (TILE + 4) + 8
            sheet.alpha_composite(labels[t].resize((W * 4, H * 4), Image.NEAREST), (x, y + 40))
            sheet.alpha_composite(tiles[t].resize((TILE * 4, TILE * 4), Image.NEAREST), (x + W * 4 + 8, y))
        sheet.save(preview)
        dark = Image.new("RGBA", (len(DARK_LANGUAGES) * 34, 32), (20, 20, 120, 255))
        for k, lang in enumerate(DARK_LANGUAGES):
            dark.alpha_composite(dark_icons.label(lang), (k * 34, 0))
            dark.alpha_composite(dark_icons.tile(lang), (k * 34 + 6, 11))
        dark.resize((dark.width * 8, dark.height * 8), Image.NEAREST).save(preview.replace(".png", "_dark.png"))


if __name__ == "__main__":
    main()
