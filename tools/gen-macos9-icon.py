#!/usr/bin/env python3
"""gen-macos9-icon.py ICON.svg OUT.r [PREVIEW.png]: the application's icon family for Mac OS 9 as Rez source.

32 x 32 and 16 x 16 in 1, 4, 8 bits (ICN#, icl4, icl8, ics#, ics4, ics8) and in 24 bits with an 8-bit mask (icns).
Needs rsvg-convert and Pillow."""
import io, subprocess, sys
from PIL import Image

CUBE = [(r, g, b) for r in (255, 204, 153, 102, 51, 0) for g in (255, 204, 153, 102, 51, 0) for b in (255, 204, 153, 102, 51, 0)][:215]
RAMP = [0xEE, 0xDD, 0xBB, 0xAA, 0x88, 0x77, 0x55, 0x44, 0x22, 0x11]
PAL8 = CUBE + [(v, 0, 0) for v in RAMP] + [(0, v, 0) for v in RAMP] + [(0, 0, v) for v in RAMP] + [(v, v, v) for v in RAMP] + [(0, 0, 0)]
PAL4 = [(255, 255, 255), (252, 243, 5), (255, 100, 2), (221, 8, 6), (242, 8, 132), (70, 0, 165), (0, 0, 212), (2, 171, 234),
        (31, 183, 20), (0, 100, 17), (86, 44, 5), (144, 113, 58), (192, 192, 192), (128, 128, 128), (64, 64, 64), (0, 0, 0)]


def render(svg, side):
    # The drawing fills the icon, and its lines are never thinner than a pixel and a half.
    svg = svg.replace('viewBox="0 0 128 128"', 'viewBox="6 6 116 116"')
    if side == 16:
        svg = svg.replace('stroke-width="2"', 'stroke-width="3"')
    png = subprocess.run(['rsvg-convert', '-w', str(side), '-h', str(side)], input=svg.encode(), stdout=subprocess.PIPE, check=True).stdout
    return list(Image.open(io.BytesIO(png)).convert('RGBA').get_flattened_data())


def nearest(pal, c):   # the hue counts more than the brightness: a purple never turns grey
    def far(p):
        return sum((a - b) ** 2 for a, b in zip(p, c)) + 4 * (((p[0] - p[1]) - (c[0] - c[1])) ** 2 + ((p[2] - p[1]) - (c[2] - c[1])) ** 2)
    return min(range(len(pal)), key=lambda i: far(pal[i]))


def bits(on):
    return bytes(sum(on[i + k] << (7 - k) for k in range(8)) for i in range(0, len(on), 8))


def packed(channel):   # icns run lengths
    out, i, n = bytearray(), 0, len(channel)
    while i < n:
        run = 1
        while i + run < n and run < 130 and channel[i + run] == channel[i]:
            run += 1
        if run >= 3:
            out += bytes([run + 125, channel[i]])
            i += run
            continue
        start = i
        while i < n and i - start < 128 and not (i + 2 < n and channel[i] == channel[i + 1] == channel[i + 2]):
            i += 1
        out += bytes([i - start - 1]) + bytes(channel[start:i])
    return bytes(out)


def family(svg, side):
    px = render(svg, side)
    solid = [int(a >= 128) for *_, a in px]
    flat = [tuple(p[:3]) if s else (255, 255, 255) for p, s in zip(px, solid)]
    # In black and white: the outline of the plate and the drawing, not a black square.
    edge = [int(s and any(not (0 <= x + dx < side and 0 <= y + dy < side) or not solid[(y + dy) * side + x + dx] for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))))
            for i, s in enumerate(solid) for x, y in [(i % side, i // side)]]
    ink = [int(e or (s and min(c) > 200)) for e, s, c in zip(edge, solid, flat)]
    four = [nearest(PAL4, c) for c in flat]
    eight = [nearest(PAL8, c) if s else 0 for c, s in zip(flat, solid)]
    return {
        'mono': bits(ink) + bits(solid), '4': bytes(four[i] << 4 | four[i + 1] for i in range(0, len(four), 2)), '8': bytes(eight),
        'rgb': b''.join(packed([p[k] for p in px]) for k in range(3)), 'mask': bytes(p[3] for p in px), 'px': px,
    }


def rez(kind, data, id=128):
    h = data.hex().upper()
    lines = [f'\t$"{h[i:i + 64]}"' for i in range(0, len(h), 64)]
    return f"data '{kind}' ({id}) {{\n" + '\n'.join(lines) + '\n};\n'


svg = open(sys.argv[1], encoding='utf-8').read()
big, small = family(svg, 32), family(svg, 16)
parts = [('ICN#', big['mono']), ('icl4', big['4']), ('icl8', big['8']), ('ics#', small['mono']), ('ics4', small['4']), ('ics8', small['8']),
         ('is32', small['rgb']), ('s8mk', small['mask']), ('il32', big['rgb']), ('l8mk', big['mask'])]
body = b''.join(k.encode() + (len(d) + 8).to_bytes(4, 'big') + d for k, d in parts)
with open(sys.argv[2], 'w') as f:
    f.write('// Made by tools/gen-macos9-icon.py from assets/icons/codes.noa.Loom.svg.\n')
    for k, d in parts[:6]:
        f.write(rez(k, d))
    f.write(rez('icns', b'icns' + (len(body) + 8).to_bytes(4, 'big') + body))
if len(sys.argv) > 3:
    sheet = Image.new('RGB', (4 * 40, 40), (255, 255, 255))
    for n, (side, fam) in enumerate(((32, big), (16, small))):
        true = Image.new('RGBA', (side, side)); true.putdata(fam['px'])
        sheet.paste(true, (n * 80 + 4, 4), true)
        eight = Image.new('RGB', (side, side)); eight.putdata([PAL8[i] for i in fam['8']])
        sheet.paste(eight, (n * 80 + 44, 4))
    sheet.resize((sheet.width * 4, sheet.height * 4), Image.NEAREST).save(sys.argv[3])
