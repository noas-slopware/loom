#!/usr/bin/env python3
"""Spacing meter for loom-gtk screenshots.

Run the app with LOOM_MEASURE_SKIN=1 (see style.cpp): every label, icon, picture, button and input is painted in a flat colour
and the children of a page body get a red frame (their children a purple one), so a screenshot carries the real allocated boxes.
This script reads those boxes and the ink between them, prints each block's edges and the gaps between blocks, and flags

  edge   a block or ink band whose left / right edge is within 8 px of the page gutter but not on it
  gap    a gap between blocks that is not on the spacing scale (6 / 12 / 18 / 24 px)
  huge   a gap above 24 px
  rag    a shelf whose last cell stops short of the shelf's right edge
  rhythm cells whose title -> subtitle -> meta gaps differ
  side   sidebar section headers that do not start where the row icons do

usage: measure.py shot.png [shot2.png ...] [--top 48] [--summary]
Exit status 0; the flags are in the output (one "FLAG" line each).
"""
import sys
import numpy as np
from PIL import Image

SCALE = (6, 12, 18, 24)           # GNOME HIG
TEXT_SCALE = (0, 1, 2, 3, 4, 5, 6, 7)  # stacked text lines: the half step, +-1 for anti-aliased edges


def on_scale(g):
    return g in TEXT_SCALE or any(abs(g - k) <= 1 for k in SCALE)
RED = (255, 0, 0)
PURPLE = (160, 0, 255)
MAGENTA = (255, 0, 255)
YELLOW = (255, 255, 0)
CYAN = (0, 255, 255)
GREEN = (0, 255, 0)
HEADER = (200, 200, 255)


def is_col(a, c, tol=0):
    return (np.abs(a - np.array(c)).max(axis=2) <= tol)


def components(mask):
    """8-connected components of a boolean mask -> list of (x0, y0, x1, y1) inclusive boxes.
    Runs of each row are joined with the runs of the row above that touch them (diagonals included), through a union-find."""
    H, W = mask.shape
    m = np.zeros((H, W + 2), dtype=np.int8)
    m[:, 1:-1] = mask
    d = np.diff(m, axis=1)
    parent, box = [], []

    def find(i):
        while parent[i] != i:
            parent[i] = parent[parent[i]]
            i = parent[i]
        return i

    prev = []
    for y in range(H):
        starts = np.nonzero(d[y] == 1)[0]
        ends = np.nonzero(d[y] == -1)[0] - 1   # inclusive
        cur = []
        j = 0
        for s, e in zip(starts.tolist(), ends.tolist()):
            i = len(parent)
            parent.append(i)
            box.append([s, y, e, y])
            while j < len(prev) and prev[j][2] < s - 1:
                j += 1
            k = j
            while k < len(prev) and prev[k][1] <= e + 1:
                a, b = find(prev[k][0]), find(i)
                if a != b:
                    parent[b] = a
                k += 1
            cur.append((i, s, e))
        prev = cur
    out = {}
    for i in range(len(parent)):
        r = find(i)
        b = box[i]
        if r in out:
            o = out[r]
            o[0], o[1], o[2], o[3] = min(o[0], b[0]), min(o[1], b[1]), max(o[2], b[2]), max(o[3], b[3])
        else:
            out[r] = list(b)
    return [tuple(v) for v in out.values()]


def frames(a, colour, off=0):
    """Boxes (x0, y0, x1, y1 exclusive right/bottom) of the 1 px frames drawn `off` px outside a widget's box."""
    boxes = []
    m = is_col(a, colour, 40)   # a rounded frame's arcs are anti-aliased and leave gaps: grown by two pixels each way, the loop closes
    g = np.zeros_like(m)
    for dy in (-2, -1, 0, 1, 2):
        for dx in (-2, -1, 0, 1, 2):
            g |= np.roll(np.roll(m, dy, axis=0), dx, axis=1)
    for (x0, y0, x1, y1) in components(g):
        x0, y0, x1, y1 = x0 + 2, y0 + 2, x1 - 2, y1 - 2
        if x1 - x0 < 10 or y1 - y0 < 10:
            continue
        if m[y0:y1 + 1, x0:x1 + 1].sum() > 3 * ((x1 - x0) + (y1 - y0)):   # a frame is a thin line round a box: a filled patch of that colour (a photo) is not one
            continue
        # and it closes round the box: most of each side is drawn (a link's purple underline and glyphs are no frame)
        sides = (g[y0, x0:x1 + 1].mean(), g[y1, x0:x1 + 1].mean(), g[y0:y1 + 1, x0].mean(), g[y0:y1 + 1, x1].mean())
        if min(sides) < 0.8:
            continue
        boxes.append((x0 + 1 + off, y0 + 1 + off, x1 - off, y1 - off))
    return sorted(boxes, key=lambda b: (b[1], b[0]))


def find_left(a, top, bottom, bg):
    """x where the page starts: the sidebar's divider column, or 0 when there is no sidebar."""
    H, W, _ = a.shape
    if W < 700:
        return 0
    for x in range(150, W // 2):
        col = a[top:bottom, x]
        same = (np.abs(col - col[0]).max(axis=1) <= 2).mean()
        if same > 0.97 and np.abs(col[0] - bg).max() > 8 and np.abs(a[top:bottom, x + 1] - bg).max(axis=1).mean() < 6:
            return x + 1
    return 280


def regions(a, top, dialog=False):
    """bg colour, content left x, content top y, content bottom y, content right x."""
    H, W, _ = a.shape
    if dialog:   # a dialog sheet floats on a dimmed page: its own background is the colour most of the middle has
        mid = a[H // 4:3 * H // 4, W // 4:3 * W // 4].reshape(-1, 3)
        vals, counts = np.unique(mid, axis=0, return_counts=True)
        skin = {RED, PURPLE, MAGENTA, YELLOW, CYAN, GREEN, (255, 128, 0), (0, 0, 255), (0, 200, 160)}
        keep = [i for i in range(len(vals)) if tuple(int(v) for v in vals[i]) not in skin]
        bg = vals[keep][counts[keep].argmax()]
        m = (np.abs(a - bg).max(axis=2) <= 2)
        cols = np.nonzero(m.sum(axis=0) > 0.35 * m.sum(axis=0).max())[0]
        rws = np.nonzero(m.sum(axis=1) > 0.35 * m.sum(axis=1).max())[0]
        return bg, int(cols.min()), int(rws.min()) + 47, int(rws.max()) + 1, int(cols.max()) + 1, H
    probe = a[top + 4:H - 100, W - 14]
    vals, counts = np.unique(probe.reshape(-1, 3), axis=0, return_counts=True)
    bg = vals[counts.argmax()]
    L = find_left(a, top, H - 100, bg)
    def pure(y):
        row = a[y, L:]
        return (is_col(row[None, :, :], GREEN, 24) | is_col(row[None, :, :], (255, 128, 0), 24))[0].mean() > 0.97   # the bar's own edge rows are all painted: a page's row of tiles is not
    y = H - 1
    while y > H // 2 and pure(y):    # the bar's bottom edge
        y -= 1
    while y > H // 2 and not pure(y):   # the bar itself
        y -= 1
    while y > H // 2 and pure(y):    # its top edge: the page ends where that starts
        y -= 1
    bar = y + 1 if y > H // 2 else H
    bottom = bar - 30   # the sheet draws a soft edge and a shadow above the bar, and a page is cut off there anyway
    return bg, L, top, bottom, W, bar


def runs_down(a, x, y0, y1, bg):
    """Colour runs along a column: [(kind, start, end_exclusive)], kind 'bg' or the painted colour."""
    out = []
    cur = None
    for y in range(y0, y1):
        p = tuple(int(v) for v in a[y, x])
        k = 'bg' if max(abs(p[i] - int(bg[i])) for i in range(3)) <= 6 else 't'
        if cur and cur[0] == k:
            cur[2] = y + 1
        else:
            cur = [k, y, y + 1]
            out.append(cur)
    return out


def measure(path, top=48):
    im = Image.open(path).convert('RGB')
    a = np.array(im).astype(int)
    H, W, _ = a.shape
    name = path.split('/')[-1]
    dialog = any(k in name for k in ('-dlg-', '-set-', '-nowplaying', '-queue', '-lyrics', '-credits', '-popover'))   # sheets and dialogs: no sidebar, libadwaita's own rows
    if W < 700 and any(name.endswith(k) for k in ('-signalpath.png', '-volume.png', '-zones.png')):
        dialog = True   # on a phone these open as a bottom sheet over the page and the player bar
    if not dialog:   # the header bar is painted HEADER in the skin: the page starts under it (its lowest painted row across the page's
        # width: one column at the window's edge can end a few rows higher, under a theme that rounds or insets the bar there)
        rows_h = is_col(a[:200, W // 2:W - 2], HEADER).any(axis=1)
        if rows_h.any():
            top = int(np.nonzero(rows_h)[0].max()) + 1
    bg, L, top, B, Rr, barTop = regions(a, top, dialog)
    avail = Rr - L
    G = None if dialog else (12 if avail <= 600 else 24)
    R = None if dialog else W - G
    flags = []
    lines = [f"{name}: {W}x{H} {'dialog' if dialog else 'page'} content=[{L},{Rr}) y=[{top},{B}) gutter={G} bg={tuple(int(v) for v in bg)}"]

    def flag(kind, text):
        flags.append((kind, text))
        lines.append(f"  FLAG {kind}: {text}")

    if not dialog and barTop >= H:   # every page has the player bar under it: not finding it means the page's end is a guess
        flag('meter', "no player bar found: the page's bottom edge is unknown")

    # The page's own column: the red frames' extent (a page may be clamped narrower than the window), else the gutters.
    LG, RG = (L + G, R) if G else (None, None)
    reds = [f for f in frames(a, RED, 3) if f[1] >= top and f[3] <= B + 1] if G else []
    if G and not reds:   # a page whose body holds one box of sections (search): the column is that box's children's extent
        reds = [f for f in frames(a, PURPLE, 0) if f[1] >= top and f[3] <= B + 1 and (f[2] - f[0]) * 2 >= (Rr - L)]
    if reds:
        LG, RG = min(f[0] for f in reds), max(f[2] for f in reds)
        if abs((LG - L) - (W - RG)) > 1:
            flag('edge', f"page column x={LG}..{RG} is not centred in the content (left margin {LG - L}, right {W - RG})")
        if LG - L < G or W - RG < G:
            flag('edge', f"page column x={LG}..{RG} is closer than the gutter {G} to the window edge")

    # ---- ink bands: the rows of blocks, their edges and the gaps between them ----------------------------------------
    rowbg = a[:, W - 3:W - 2, :] if not dialog else bg.reshape(1, 1, 3)   # the page's own right margin: the player bar's shadow darkens the rows above it
    ink = (np.abs(a - rowbg).max(axis=2) >= 14)
    near = np.zeros(ink.shape, bool)   # the skin's frames, with the anti-aliased pixels of their rounded corners (a frame colour mixed into the background)
    fr = is_col(a, RED, 3)   # red sits 3 px outside its box: a one pixel margin takes the arcs of its corners too
    for dy in (-2, -1, 0, 1, 2):
        for dx in (-2, -1, 0, 1, 2):
            near |= np.roll(np.roll(fr, dy, axis=0), dx, axis=1)
    for colour in (PURPLE, RED):   # a frame colour mixed into the background: the anti-aliased arcs of a rounded frame
        v = np.array(colour, float)[None, None, :] - rowbg
        w = a - rowbg
        t = (w * v).sum(axis=2) / np.maximum((v * v).sum(axis=2), 1)
        resid = np.abs(w - t[:, :, None] * v).max(axis=2)
        near |= (t > 0.04) & (t < 1.2) & (resid < 14)   # down to a faint arc pixel (a dark page mixes the frame in at 5 %)
    near |= is_col(a, PURPLE, 40)   # an inner frame itself (on a dark page its anti-aliased mix is no projection the test above finds)
    ink &= ~near
    ink[:, :L] = False
    ink[:, min(Rr, W - 12):] = False   # the overlay scrollbar
    ink[:, Rr:] = False
    ink[:top, :] = False
    ink[B:, :] = False
    rows = ink.any(axis=1)
    bands, y = [], top
    while y < B:
        if rows[y]:
            s0 = y
            while y < B and rows[y]:
                y += 1
            cols = np.nonzero(ink[s0:y].any(axis=0))[0]
            bands.append((s0, y, int(cols.min()), int(cols.max()) + 1))
        else:
            y += 1
    lefts, rights = {}, {}
    for (s0, e0, x0, x1) in bands:
        if e0 - s0 < 4 or s0 <= top + 1 or e0 >= B - 1:
            continue
        if abs((x0 + x1) / 2 - (L + Rr) / 2) <= 2 and x0 > (LG if LG else L) + 4:   # a centred line (a phone's album title, lyrics) has no edge to share
            continue
        lefts.setdefault(x0, []).append(s0)
        # a right edge is compared only for a band as wide as half the column (a block, a row of cells): left-aligned text ends where its
        # words do, and two lines of different text ending a few pixels apart is no misalignment
        if (x1 - x0) * 2 >= (Rr - L) and "-lyrics" not in name:   # lyrics are lines of text, ragged on the right by design
            rights.setdefault(x1, []).append(s0)
    for tag, d, want in (('left', lefts, None if dialog else LG), ('right', rights, None if dialog else RG)):
        xs = sorted(d)
        for k in range(len(xs) - 1):
            if tag == 'right' and want is not None and (abs(xs[k] - want) > 8 or abs(xs[k + 1] - want) > 8):
                continue   # on a page, right ends that matter are the ones at the column's edge (cards, shelves, banners); text ends where it ends
            if 3 <= xs[k + 1] - xs[k] <= 6:   # a 1 px difference is the anti-aliasing of a rounded corner
                flag('edge', f"{tag} edges x={xs[k]} ({len(d[xs[k]])} bands, first y={d[xs[k]][0]}) and x={xs[k + 1]} ({len(d[xs[k + 1]])}, first y={d[xs[k + 1]][0]}) are {xs[k + 1] - xs[k]} px apart")
        if want is not None:
            for x in xs:
                if abs(x - want) >= 3 and abs(x - want) <= 8 and not any(abs(x - o) <= 6 and o != x for o in xs):
                    flag('edge', f"{tag} edge x={x} in {len(d[x])} band(s), first y={d[x][0]}; gutter is x={want}")
    # A grid of cells (a flow box or a grid view) gives every row the height of its tallest cell, so a row of one-line titles leaves the spare
    # line under its meta line, and the ink gap above the next row of covers is the 18 px between cells plus that line. The rows' own pitch
    # (cover top to cover top) is what must stay equal, and is checked below; such a gap is not a spacing flag.
    ycov = is_col(a, CYAN) | is_col(a, YELLOW)
    ycov[:, :L] = False
    # a row of covers the window cuts off at the bottom is still a row: its tops count (its full height is below the page's end)
    cover_tops = sorted(set(c[1] for c in components(ycov) if (c[2] - c[0]) >= 90 and c[1] < B - 4 and ((c[3] - c[1]) >= 90 and c[3] < B or c[3] >= B - 2)))
    pitches = {cover_tops[i + 1] - cover_tops[i] for i in range(len(cover_tops) - 1)}
    grid_rows = {t for t in cover_tops[1:]} if len(cover_tops) >= 2 and max(pitches) - min(pitches) <= 1 else set()
    gaps = {}
    ctx = {}
    for k in range(len(bands) - 1):
        g = bands[k + 1][0] - bands[k][1]
        if any(abs(bands[k + 1][0] - t) <= 1 for t in grid_rows):
            lines.append(f"  (row gap {g} px above the covers at y={bands[k + 1][0]}: a grid row, equal cover pitch {sorted(pitches)})")
            continue
        thin = any(b[1] - b[0] <= 3 and b[3] - b[2] >= 200 for b in (bands[k], bands[k + 1]))   # a card's own 1 px edge: its anti-aliasing puts it a pixel or two off the box
        if thin and any(abs(g - sc) <= 2 for sc in SCALE):
            continue
        gaps.setdefault(g, []).append(bands[k][1])
        ctx[(g, bands[k][1])] = f"above y={bands[k][0]}..{bands[k][1]} x={bands[k][2]}..{bands[k][3]}, below y={bands[k + 1][0]}..{bands[k + 1][1]} x={bands[k + 1][2]}..{bands[k + 1][3]}"
    lines.append("  gaps between ink bands: " + ", ".join(f"{g}x{len(v)}" for g, v in sorted(gaps.items())))
    for g, ys in sorted(gaps.items()):
        if on_scale(g) or (dialog and g <= 24):   # a dialog's rows are libadwaita's (their padding and title/subtitle gaps): only a gap above 24 counts there
            continue
        if 25 <= g <= 64 and not (dialog and g <= 36):   # libadwaita's preference groups are 32 apart
            flag('huge', f"gap {g} px, {len(ys)}x, first below y={ys[0]} [{ctx[(g, ys[0])]}]")
        elif g < 25:
            flag('gap', f"gap {g} px is off the 6/12/18/24 scale, {len(ys)}x, first below y={ys[0]} [{ctx[(g, ys[0])]}]")
    if bands and not dialog and bands[0][0] - top < 100 and abs(bands[0][0] - top - G) > 1 and abs(bands[0][0] - top - 6) > 1 and bands[0][0] > top + 1:   # the page's gutter, or a toolbar row's 6
        flag('gap', f"first band starts {bands[0][0] - top} px under the header, gutter {G} (a toolbar row: 6)")

    # ---- frames: the page's blocks ------------------------------------------------------------------------------------
    for name, colour, off in (('block', RED, 3), ('inner', PURPLE, 0)):
        fs = [f for f in frames(a, colour, off) if f[1] >= top and f[3] <= B + 1]
        if not fs:
            continue
        lines.append(f"  {name}s (x0 y0 x1 y1 | w h):")
        # rows of blocks: overlapping y ranges are side by side
        grp = []
        for f in fs:
            for g in grp:
                if f[1] < g[-1][3] and f[3] > g[-1][1] and not (f[1] >= g[0][3] or f[3] <= g[0][1]):
                    g.append(f)
                    break
            else:
                grp.append([f])
        prev = None
        for g in grp:
            gy0, gy1 = min(f[1] for f in g), max(f[3] for f in g)
            gap = gy0 - prev if prev is not None else gy0 - top
            tag = f"gap above {gap}" if prev is not None else f"top margin {gap}"
            for f in g:
                x0, y0, x1, y1 = f
                lines.append(f"    {x0:5d} {y0:4d} {x1:5d} {y1:4d} | {x1 - x0:5d} {y1 - y0:4d}   {tag if f is g[0] else ''}")
                if G and name == 'block' and x1 - x0 > 100 and x0 != LG:
                    flag('edge', f"{name} at y={y0} starts x={x0}, page column {LG}")
                if G and name == 'block' and x1 - x0 > 100 and x1 != RG and not is_col(a[(y0 + y1) // 2:(y0 + y1) // 2 + 1, x0:x1], (255, 128, 0), 24).any():   # a text field of its own width (a filter) is no block of the column
                    flag('edge', f"{name} at y={y0} ends x={x1}, page column {RG}")
            if G and prev is None and name == 'block' and abs(gap - G) > 1 and gap < 100:
                flag('gap', f"top margin {gap}, gutter {G}")
            prev = gy1
            if len(g) > 1 and name == 'block':
                gaps = [g[i + 1][0] - g[i][2] for i in range(len(g) - 1)]
                lines.append(f"      side-by-side gaps {gaps}")
                for gp in gaps:
                    if not on_scale(gp):
                        flag('gap', f"horizontal gap {gp} between blocks at y={gy0}")
        # inner blocks: gaps between vertically stacked children of one block
        if name == 'inner':
            parents = frames(a, RED, 3)
            for p in parents:
                kids = [f for f in fs if f[0] >= p[0] and f[2] <= p[2] and f[1] >= p[1] and f[3] <= p[3]]
                kids.sort(key=lambda f: (f[1], f[0]))
                for i in range(len(kids) - 1):
                    gp = kids[i + 1][1] - kids[i][3]
                    ov = min(kids[i][2], kids[i + 1][2]) - max(kids[i][0], kids[i + 1][0])
                    if ov > 0.5 * min(kids[i][2] - kids[i][0], kids[i + 1][2] - kids[i + 1][0]) and kids[i + 1][1] >= kids[i][3] and not on_scale(gp):
                        flag('gap', f"inner gap {gp} at y={kids[i][3]} inside block y={p[1]}")

    # ---- shelves and cells: cover columns, the text under each, the ragged right end ----------------------------------
    yel = is_col(a, CYAN) | is_col(a, YELLOW)
    yel[:, :L] = False
    comps = [c for c in components(yel) if (c[2] - c[0]) >= 90 and (c[3] - c[1]) >= 90 and c[3] < B]
    covers = sorted(comps, key=lambda c: (c[1] // 20, c[0]))
    rhythm = {}
    shelf_rows = {}
    per_row = {}
    for c in covers:
        per_row[c[1]] = per_row.get(c[1], 0) + 1
    for (x0, y0, x1, y1) in covers:
        shelf_rows.setdefault(y0, []).append((x0, x1))
        if per_row[y0] < 2:   # a lone cover (a page's hero) is no cell: the text under it is the hero's, not a cell's rhythm
            continue
        rs = runs_down(a, x0 + 2, y1 + 1, min(B, y1 + 140), bg)
        seq = []
        for k, s, e in rs:
            seq.append(('.' if k == 'bg' else 't', e - s))
        key = tuple(seq[:6])
        rhythm.setdefault(key, []).append(x0)
    if rhythm:
        lines.append("  cell text rhythm under covers (t = label box, . = gap), per cell: " + "; ".join(f"{''.join(c + str(n) + ' ' for c, n in k).strip()} x{len(v)}" for k, v in rhythm.items()))
        gapsets = set()
        for k in rhythm:
            gs = tuple(n for c, n in k if c == '.')
            gapsets.add(gs[1:3] if len(gs) > 1 else gs)
        # the gaps between the label boxes (not the one under the cover) must match from cell to cell
        inner = set()
        for k in rhythm:
            gs = [n for c, n in k if c == '.']
            inner.add(tuple(gs[1:]))
        gs_all = [n for k in rhythm for c, n in k if c == '.']
        for k in rhythm:
            gs = [n for c, n in k if c == '.']
            if sum(1 for c, n in k if c == 't' and n >= 8) >= 3 and len(gs) >= 3 and gs[2] <= 8 and abs(gs[1] - gs[2]) > 1:   # a larger third gap is the row below, not a third line
                flag('rhythm', f"title/subtitle/meta gaps {gs[1:3]} differ")
                break
    for y0, xs in (shelf_rows.items() if G else []):
        xs.sort()
        if len(xs) >= 2:
            gaps = [xs[i + 1][0] - xs[i][1] for i in range(len(xs) - 1)]
            lines.append(f"  cover row y={y0}: {len(xs)} covers, gaps {sorted(set(gaps))}, last ends x={xs[-1][1]} (column edge {RG})")
            if max(gaps) <= 60 and (max(gaps) - min(gaps) > 1 or not any(abs(gaps[0] - g) <= 1 for g in SCALE)):   # covers of cards that sit far apart are not one row of cells
                flag('gap', f"cover row y={y0} gaps {sorted(set(gaps))}")
            if RG and G == 24 and RG - xs[-1][1] > 5 and RG - xs[-1][1] < (xs[-1][1] - xs[-1][0]) + 18 and (xs[-1][1] - xs[-1][0]) > 140 and len(xs) >= 3:   # a row that stops a whole cell short is just a row with fewer cells:
                flag('rag', f"cover row y={y0} stops at x={xs[-1][1]}, {RG - xs[-1][1]} px short of the column edge x={RG}")

    # ---- sidebar -----------------------------------------------------------------------------------------------------
    if L > 0 and not dialog:
        sb = a[top:B, 0:L - 1]
        cy = is_col(sb, CYAN)
        mg = is_col(sb, MAGENTA)
        ic = [c for c in components(cy) if 10 <= c[2] - c[0] <= 40 and 10 <= c[3] - c[1] <= 40]
        if ic:
            icon_x = min(c[0] for c in ic)
            # headers: wide magenta boxes starting left of the icons with no icon beside them
            hd = []
            for (x0, y0, x1, y1) in components(mg):
                if x1 - x0 > 60 and x0 < icon_x and not any(c[1] < y1 and c[3] > y0 and c[0] < x1 for c in ic):
                    hd.append((x0, y0))
            for x0, y0 in hd:
                lines.append(f"  sidebar header box x={x0} y={y0 + top}; row icons start x={icon_x}")
            if hd and any(h[0] != icon_x for h in hd):
                flag('side', f"sidebar header starts x={sorted(set(h[0] for h in hd))}, row icons x={icon_x}")

    # ---- player bar: the painted boxes along its middle line and the gaps between them -------------------------------
    if barTop < H - 30 and not dialog and G == 24:   # the phone bar is a different layout: one row would measure its text
        yy = barTop + (H - barTop) // 2 + 2
        ink_row = (np.abs(a[yy] - bg).max(axis=1) >= 26)
        xs, cur = [], None
        for x in range(W):
            if ink_row[x]:
                if cur is None:
                    cur = [x, x + 1]
                else:
                    cur[1] = x + 1
            elif cur is not None:
                xs.append(cur)
                cur = None
        if cur:
            xs.append(cur)
        # boxes closer than 2 px are one box (a label inside its button)
        merged = []
        for r in xs:
            if merged and r[0] - merged[-1][1] <= 1:
                merged[-1][1] = r[1]
            else:
                merged.append(list(r))
        gaps = [merged[i + 1][0] - merged[i][1] for i in range(len(merged) - 1)]
        lines.append(f"  player bar y={yy}: boxes " + " ".join(f"{m[0]}-{m[1]}" for m in merged) + f"; gaps {gaps}")
        for gp, (m0, m1) in zip(gaps, zip(merged, merged[1:])):
            if not on_scale(gp) and m1[0] - m0[1] > 1 and m0[1] > 30 and m1[0] < W - 30:
                flag('gap', f"player bar gap {gp} between x={m0[1]} and x={m1[0]}")
        if merged and merged[0][0] != G and merged[0][0] > 4:
            flag('edge', f"player bar starts x={merged[0][0]}, gutter {G}")
        if merged and abs(merged[-1][1] - (W - G)) > 3 and merged[-1][1] < W - 4:   # a round button's box is a few pixels inside its row
            flag('edge', f"player bar ends x={merged[-1][1]}, gutter {W - G}")
    lines.append(f"  flags: {len(flags)}")
    return lines, flags


def main(argv):
    top = 48
    paths = []
    summary = False
    i = 0
    while i < len(argv):
        if argv[i] == '--top':
            top = int(argv[i + 1])
            i += 2
        elif argv[i] == '--summary':
            summary = True
            i += 1
        else:
            paths.append(argv[i])
            i += 1
    for p in paths:
        try:
            lines, flags = measure(p, top)
        except Exception as e:  # keep going over a whole directory
            print(f"{p}: ERROR {e!r}")
            continue
        if summary:
            print(f"{p.split('/')[-1]}: {len(flags)} flag(s) " + ", ".join(sorted(set(k for k, _ in flags))))
        else:
            print("\n".join(lines))


if __name__ == '__main__':
    main(sys.argv[1:])
