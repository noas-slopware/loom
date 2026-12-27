#!/usr/bin/env python3
"""Pixel emoji for Loom on Mac OS 9.

  gen-macos9-emoji.py pack SERENITY/Base/res/emoji emoji-data.txt OUTDIR   one picture and an index, kept in third_party/
  gen-macos9-emoji.py code OUTDIR FILE.cpp                                 the table the app is built with

Needs Pillow. emoji-data.txt is Unicode's (Emoji_Presentation says what is a picture without asking for it).
"""
import re, sys
from pathlib import Path
from PIL import Image

ROW = 1024


def pack(src, data, out):
    shown = set()
    for m in re.finditer(r"^([0-9A-F]+)(?:\.\.([0-9A-F]+))?\s*; Emoji_Presentation\b", Path(data).read_text(), re.M):
        shown |= set(range(int(m[1], 16), int(m[2] or m[1], 16) + 1))
    pics = []
    for f in Path(src).glob("U+*.png"):
        cps = [int(c, 16) for c in f.stem.replace("U+", "").split("_")]
        im = Image.open(f).convert("RGBA")
        if cps[0] >= 0x100000 or max(im.size) > 12:   # SerenityOS's own private pictures
            continue
        pics.append(([c for c in cps if c != 0xFE0F], im))
    pics.sort(key=lambda p: p[0])
    x = y = 0
    place = []
    for cps, im in pics:
        if x + im.width > ROW:
            x, y = 0, y + 12
        place.append((x, y))
        x += im.width
    sheet = Image.new("RGBA", (ROW, y + 12))
    lines = []
    for (cps, im), at in zip(pics, place):
        sheet.paste(im, at)
        # A sequence is a picture by itself; keycaps and single signs only if Unicode says so.
        lines.append(f"{'_'.join(f'{c:X}' for c in cps)} {at[0]} {at[1]} {im.width} {im.height} {int(len(cps) > 1 or cps[0] in shown)}")
    Path(out).mkdir(parents=True, exist_ok=True)
    sheet.save(Path(out) / "emoji.png", optimize=True)
    (Path(out) / "emoji.txt").write_text("\n".join(lines) + "\n")
    print(len(pics), "emoji")


def code(src, out):
    sheet = Image.open(Path(src) / "emoji.png").convert("RGBA")
    cps, px, table = [], [], []
    for line in (Path(src) / "emoji.txt").read_text().splitlines():
        seq, x, y, w, h, shown = line.split()
        x, y, w, h = int(x), int(y), int(w), int(h)
        seq = [int(c, 16) for c in seq.split("_")]
        table.append(f"{{{len(cps)},{len(px)},{len(seq)},{w},{h},{shown}}}")
        cps += seq
        for r, g, b, a in sheet.crop((x, y, x + w, y + h)).get_flattened_data():
            px.append(0x8000 | r >> 3 << 10 | g >> 3 << 5 | b >> 3 if a >= 128 else 0)   # top bit: there is ink
    wrap = lambda v, n: ",\n".join(",".join(v[i:i + n]) for i in range(0, len(v), n))
    Path(out).write_text(
        '// Made by tools/gen-macos9-emoji.py from third_party/serenity-emoji.\n#include "frontends/macos9/Emoji.h"\n\nnamespace loom::macos9 {\n'
        f"const char32_t emojiCodes[] = {{\n{wrap([hex(c) for c in cps], 16)}}};\n"
        f"const uint16_t emojiPixels[] = {{\n{wrap([str(p) for p in px], 32)}}};\n"
        f"const Emoji emojiTable[] = {{\n{wrap(table, 8)}}};\nconst int emojiCount = {len(table)};\n}}\n")


if len(sys.argv) == 5 and sys.argv[1] == "pack":
    pack(*sys.argv[2:])
elif len(sys.argv) == 4 and sys.argv[1] == "code":
    code(*sys.argv[2:])
else:
    sys.exit(__doc__)
