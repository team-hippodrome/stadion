"""Draws the Dark type's label and tile for each language a Stadium 1 ROM has (make_type_symbols.py writes them out).

No Stadium 1 ROM has a Dark type, so these are the port's own drawings, made to sit beside the ROM's pictures of the
other types: a 32x9 label with the type's name for the battle's move list, and a 20x20 tile with its first letters for
the Pokemon cards. The plates, the letters of the label (GLYPHS) and the strokes of the tile's letters (STROKES) are all
drawn here; nothing is taken from any game or font.
"""
from PIL import Image, ImageDraw, ImageFilter

LABEL = (32, 9)
TILE = 20
SS = 16  # the tile is drawn this much larger, then scaled down
COLOUR = (92, 74, 88)

# language -> label, tile letters
WORDS = {"en": ("Dark", "Dk"), "es": ("Siniestro", "Si"), "it": ("Buio", "Bu"), "fr": ("Ténèbres", "Té"),
         "de": ("Unlicht", "UN"), "jp": ("あ く", "あ")}

# The label's letters, 7 rows from the capitals' top to the base line
GLYPHS = {
    "D": "###. #..# #..# #..# #..# #..# ###.", "S": ".## #.. #.. .#. ..# ..# ##.",
    "B": "###. #..# #..# ###. #..# #..# ###.", "T": "### .#. .#. .#. .#. .#. .#.",
    "U": "#..# #..# #..# #..# #..# #..# .##.", "a": ".... .... .##. ...# .### #..# .###",
    "b": "#.. #.. ##. #.# #.# #.# ##.", "c": "... ... .## #.. #.. #.. .##", "e": "... ... ### #.# ### #.. ###",
    "é": ".## ... ### #.# ### #.. ###", "è": "##. ... ### #.# ### #.. ###", "h": "#.. #.. ##. #.# #.# #.# #.#",
    "i": "# . # # # # #", "k": "#... #... #..# #.#. ##.. #.#. #..#", "l": "# # # # # # #",
    "n": "... ... ##. #.# #.# #.# #.#", "o": "... ... ### #.# #.# #.# ###", "r": ".. .. ## #. #. #. #.",
    "s": "... ... .## #.. .#. ..# ##.", "t": "#. #. ## #. #. #. ##", "u": "... ... #.# #.# #.# #.# ###",
    "あ": "..#..... .######. ..#..#.. .#####.. #.#.#.#. #.##..#. .##..#..", " ": ".. .. .. .. .. .. ..",
    "く": "...# ..#. .#.. #... .#.. ..#. ...#",
}

# The tile's letters as pen strokes in a box one unit high (the capitals' height), y down: (width, strokes)
def _arc(cx, cy, rx, ry, start, end):
    import math
    n = 24
    return [(cx + rx * math.cos(math.radians(start + (end - start) * i / n)),
             cy + ry * math.sin(math.radians(start + (end - start) * i / n))) for i in range(n + 1)]


STROKES = {
    "D": (0.62, [[(0, 0), (0, 1), (0.2, 1)] + _arc(0.2, 0.5, 0.42, 0.5, 90, -90) + [(0, 0)]]),
    "k": (0.46, [[(0, 0), (0, 1)], [(0.42, 0.38), (0, 0.72)], [(0.14, 0.62), (0.46, 1)]]),
    "S": (0.58, [_arc(0.29, 0.26, 0.27, 0.26, -25, -180) + _arc(0.29, 0.74, 0.29, 0.26, -80, 155)]),
    "i": (0.0, [[(0, 0.38), (0, 1)], [(0, 0.05), (0, 0.06)]]),
    "B": (0.56, [[(0, 0), (0, 1), (0.28, 1)] + _arc(0.28, 0.74, 0.28, 0.26, 90, -90) + [(0, 0.48)],
                 [(0, 0), (0.26, 0)] + _arc(0.26, 0.24, 0.24, 0.24, -90, 90)]),
    "u": (0.42, [[(0, 0.38), (0, 0.8)] + _arc(0.2, 0.8, 0.2, 0.2, 180, 0) + [(0.42, 0.38), (0.42, 1)]]),
    "T": (0.6, [[(0, 0), (0.6, 0)], [(0.3, 0), (0.3, 1)]]),
    "é": (0.48, [[(0.02, 0.68), (0.48, 0.68)] + _arc(0.24, 0.69, 0.24, 0.31, 0, -320), [(0.2, 0.2), (0.36, 0.04)]]),
    "U": (0.56, [[(0, 0), (0, 0.72)] + _arc(0.28, 0.72, 0.28, 0.28, 180, 0) + [(0.56, 0)]]),
    "N": (0.56, [[(0, 1), (0, 0), (0.56, 1), (0.56, 0)]]),
    "あ": (0.92, [[(0.1, 0.2), (0.8, 0.16)], [(0.4, 0), (0.37, 0.5), (0.46, 0.92)],
                 [(0.68, 0.36), (0.55, 0.68), (0.32, 0.92), (0.12, 0.92), (0.05, 0.76), (0.18, 0.56), (0.45, 0.44),
                  (0.72, 0.46), (0.9, 0.62), (0.86, 0.84), (0.62, 1)]]),
}


def shade(colour, white):
    """colour towards white (0..1) or black (-1..0)"""
    to = 255 if white > 0 else 0
    return tuple(round(c + (to - c) * abs(white)) for c in colour)


def label(lang):
    w, h = LABEL
    im = Image.new("RGBA", LABEL, COLOUR + (255,))
    if lang == "jp":  # the Japanese ROM's plates darken to the right
        for x in range(w):
            for y in range(h):
                im.putpixel((x, y), shade(COLOUR, -0.6 * x / (w - 1)) + (255,))
    d = ImageDraw.Draw(im)
    light, dark = shade(COLOUR, 0.35) + (255,), shade(COLOUR, -0.4) + (255,)
    d.line([(0, h - 1), (0, 0), (w - 1, 0)], fill=light)
    d.line([(1, h - 1), (w - 1, h - 1), (w - 1, 1)], fill=dark)
    glyphs = [GLYPHS[c].split() for c in WORDS[lang][0]]
    x = (w - sum(len(g[0]) + 1 for g in glyphs) + 2) // 2
    assert x >= 1, lang
    for g in glyphs:
        for y, row in enumerate(g):
            for dx, c in enumerate(row):
                if c == "#":
                    im.putpixel((x + dx, 1 + y), (255, 255, 255, 255))
        x += len(g[0]) + 1
    return im


def tile(lang):
    size = TILE * SS
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for inset, end, colour in ((0, 0, shade(COLOUR, -0.6)), (1, 1, shade(COLOUR, 0.45)), (2, 1, shade(COLOUR, -0.3)),
                               (2, 2, COLOUR)):
        d.rounded_rectangle([inset * SS, inset * SS, size - end * SS - 1, size - end * SS - 1], radius=1.5 * SS,
                            fill=colour + (255,))
    text = WORDS[lang][1]
    height, gap, pen = 11.5, 2.6, 1.9
    ink = sum(STROKES[c][0] for c in text)
    unit = min(height, (14.6 - gap * (len(text) - 1)) / ink)  # letters narrow to fit, as the ROM's do
    x = (TILE - ink * unit - gap * (len(text) - 1)) / 2
    top = (TILE - height) / 2
    mask = Image.new("L", im.size, 0)
    m = ImageDraw.Draw(mask)
    r = pen * SS / 2
    for c in text:
        width, strokes = STROKES[c]
        for stroke in strokes:
            pts = [((x + px * unit) * SS, (top + py * height) * SS) for px, py in stroke]
            m.line(pts, fill=255, width=round(2 * r))
            for px, py in pts:
                m.ellipse([px - r, py - r, px + r, py + r], fill=255)
        x += width * unit + gap
    shadow = Image.new("L", im.size, 0)
    shadow.paste(mask, (SS, SS))
    im.paste(shade(COLOUR, -0.75) + (255,), (0, 0), shadow.filter(ImageFilter.GaussianBlur(SS / 3)))
    im.paste((255, 255, 255, 255), (0, 0), mask)
    return im.resize((TILE, TILE), Image.LANCZOS)
