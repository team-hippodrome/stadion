#!/usr/bin/env python3 -I
"""Copies the game's sources for the Japanese build, with their Japanese string literals in the encoding the game reads.

The Japanese release prints EUC-JP text (graphics_textures.c Font_Printf takes two-byte characters). The decomp's
sources are UTF-8 and its Makefile runs them through iconv; clang has no EUC-JP execution character set, so the port
compiles copies in which every non-ASCII character inside a string or character literal is written as the octal
escapes of its EUC-JP bytes. Comments and everything else stay as they are, and a #line directive points the compiler
at the original file.

Usage: tools/gen_jp_sources.py <game/src> <out dir>   (writes <out dir>/<same relative path>, only when it changes)
"""
import os, re, sys

# a comment, a string literal or a character literal, whichever starts first
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.S)


def escape(literal, path):
    out = []
    for ch in literal:
        if ord(ch) < 0x80:
            out.append(ch)
            continue
        try:
            out.append("".join("\\%03o" % b for b in ch.encode("euc_jp")))
        except UnicodeEncodeError:
            sys.exit("%s: %r has no EUC-JP code" % (path, ch))
    return "".join(out)


# Japanese text the decomp still holds as big-endian words: the game reads these arrays as strings, so on a
# little-endian host each word's bytes are turned around.
TEXT_WORDS = {
    "minigame_shared_graphics.c": ["D_87A01110", "D_87A01178", "D_87A01180", "D_87A01190", "D_87A011A4"],
    "sushi_game_14A030.c": ["D_868074B0", "D_868074B8", "D_868074C0", "D_868074C8", "D_868074D0", "D_868074D8",
                            "D_868074E0", "D_868074E8"],
    "rattata_game.c": ["D_862038C0"],
}


def swap_text_words(text, path):
    for name in TEXT_WORDS.get(os.path.basename(path), []):
        m = re.search(r"\b%s\[\] = \{(.*?)\};" % name, text, re.S)
        if m is None:
            sys.exit("%s: no array %s" % (path, name))
        words = re.sub(r"0x([0-9A-F]{2})([0-9A-F]{2})([0-9A-F]{2})([0-9A-F]{2})", r"0x\4\3\2\1", m.group(1))
        text = text[:m.start(1)] + words + text[m.end(1):]
    return text


def convert(text, path):
    def one(m):
        token = m.group(0)
        return escape(token, path) if token[0] in "\"'" and not token.isascii() else token

    return TOKEN.sub(one, text)


def main():
    src, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    kept = set()
    changed = 0
    for root, _, files in os.walk(src):
        for name in files:
            if not name.endswith((".c", ".h")):
                continue
            path = os.path.join(root, name)
            rel = os.path.relpath(path, src)
            text = '#line 1 "%s"\n' % path.replace("\\", "/")
            text += convert(swap_text_words(open(path, encoding="utf-8").read(), path), path)
            dst = os.path.join(out, rel)
            kept.add(dst)
            if not os.path.exists(dst) or open(dst, encoding="utf-8").read() != text:
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                open(dst, "w", encoding="utf-8").write(text)
                changed += 1
    for root, _, files in os.walk(out):  # copies of files that are gone
        for name in files:
            path = os.path.join(root, name)
            if path not in kept:
                os.remove(path)
    print("Japanese game sources: %d files, %d updated" % (len(kept), changed))


if __name__ == "__main__":
    main()
