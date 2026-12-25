#!/usr/bin/env python3
"""Drawn PNGs to a look pack entry (docs/SOM-APPEARANCE.md, "Drawing an item").

  som_look_tool ROM template boy build/tpl       tpl-front.ppm .. and tpl.txt (your ROM's art: never share those)
  draw on a transparent layer of the same size over each picture, export only that layer, then
  som_look_import.py --id my.crown --name Crown --slot head --socket crown --template build/tpl.txt \
      --front front.png --right right.png --left left.png --back back.png [--sided] >> my.look

Views left out are reported by the game as undrawn; `--none back` says there
is nothing to see from there. Colours: the most used hue becomes the main
colour, the second the accent, three shades each; near black is outline, near
white is white. Standard library only."""
import argparse, colorsys, struct, sys, zlib
from collections import Counter

SLOTS = ("fringe rear ornament head face brows beard mark scar ear neck shoulder cloak waist "
         "top legwear gloves boots lock eyes mouth").split()
SOCKETS = "face eye ear crown hair neck shoulder chest back waist hip hand foot weapon".split()
VIEWS = ("front", "right", "back", "left")


def read_png(data):
    """8-bit PNG (grey, RGB, palette, with or without alpha) -> width, height, rows of RGBA."""
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    at, idat, plte, trns, head = 8, b"", b"", b"", None
    while at + 8 <= len(data):
        size, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + size]
        if len(body) != size:
            raise ValueError("cut short")
        at += 12 + size
        if kind == b"IHDR": head = struct.unpack(">IIBBBBB", body)
        elif kind == b"PLTE": plte = body
        elif kind == b"tRNS": trns = body
        elif kind == b"IDAT": idat += body
        elif kind == b"IEND": break
    if not head: raise ValueError("no header")
    w, h, depth, colour, _, _, interlace = head
    if depth != 8 or interlace or colour not in (0, 2, 3, 4, 6):
        raise ValueError("save it as an 8-bit PNG without interlacing")
    if not 0 < w <= 256 or not 0 < h <= 256:
        raise ValueError("larger than 256 x 256: draw on the template's own size")
    n = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[colour]
    raw = zlib.decompressobj().decompress(idat, (w * n + 1) * h)
    if len(raw) != (w * n + 1) * h: raise ValueError("cut short")
    rows, prev = [], bytearray(w * n)
    for y in range(h):
        f, line = raw[y * (w * n + 1)], bytearray(raw[y * (w * n + 1) + 1:(y + 1) * (w * n + 1)])
        for x in range(w * n):
            a, b, c = (line[x - n] if x >= n else 0), prev[x], (prev[x - n] if x >= n else 0)
            if f == 1: line[x] = line[x] + a & 255
            elif f == 2: line[x] = line[x] + b & 255
            elif f == 3: line[x] = line[x] + (a + b) // 2 & 255
            elif f == 4:
                p = a + b - c
                q = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
                line[x] = line[x] + q & 255
            elif f: raise ValueError("unknown filter")
        prev, out = line, []
        for x in range(w):
            p = line[x * n:x * n + n]
            if colour == 0: out.append((p[0],) * 3 + (255,))
            elif colour == 2: out.append(tuple(p) + (255,))
            elif colour == 4: out.append((p[0],) * 3 + (p[1],))
            elif colour == 6: out.append(tuple(p))
            else:
                i = p[0]
                if i * 3 + 3 > len(plte): raise ValueError("a colour outside the palette")
                out.append(tuple(plte[i * 3:i * 3 + 3]) + (trns[i] if i < len(trns) else 255,))
        rows.append(out)
    return w, h, rows


def luma(c): return (c[0] * 77 + c[1] * 150 + c[2] * 29) >> 8


def letters(colours):
    """Counter of RGB -> {rgb: letter}, main, accent."""
    out, inks = {}, []
    for c in colours:
        if luma(c) < 44: out[c] = "o"
        elif min(c) >= 232: out[c] = "w"
        else: inks.append(c)
    def far(a, b):
        ha, sa, _ = colorsys.rgb_to_hsv(*(v / 255 for v in a)); hb, sb, _ = colorsys.rgb_to_hsv(*(v / 255 for v in b))
        if min(sa, sb) < .15: return abs(sa - sb) > .2
        d = abs(ha - hb); return min(d, 1 - d) > .09
    groups = []
    for c in sorted(inks, key=lambda c: -colours[c]):
        g = next((g for g in groups if not far(g[0], c)), None)
        if g: g.append(c)
        elif len(groups) < 2: groups.append([c])
        else: min(groups, key=lambda g: sum((x - y) ** 2 for x, y in zip(g[0], c))).append(c)
    named = []
    for g, names in zip(groups, ("dml", "DML")):
        g.sort(key=luma)
        for i, c in enumerate(g): out[c] = names[1] if len(g) == 1 else names[round(2 * i / (len(g) - 1))]
        named.append(g[len(g) // 2])
    return out, named[0] if named else None, named[1] if len(named) > 1 else None


def convert(images, sockets, a):
    """images: {view: rows}; sockets: {(view, socket): (x, y)}. The pack entry as text."""
    colours = Counter(p[:3] for rows in images.values() for row in rows for p in row if p[3] >= 128)
    if not colours: raise ValueError("the pictures are empty")
    names, main, accent = letters(colours)
    out = ["asset " + a.id, "name " + a.name[:23], "slot " + a.slot]
    if a.sided: out.append("sided")
    if main: out.append("colour %02x%02x%02x" % main)
    if accent: out.append("accent %02x%02x%02x" % accent)
    if a.bodies: out.append("bodies " + " ".join(a.bodies))
    for view in VIEWS:
        if view in (a.none or []): out.append("view %s none" % view); continue
        if view not in images: continue
        rows = images[view]
        on = [(x, y) for y, row in enumerate(rows) for x, p in enumerate(row) if p[3] >= 128]
        if not on: raise ValueError("%s is empty: use --none %s" % (view, view))
        l, r, t, b = min(x for x, _ in on), max(x for x, _ in on), min(y for _, y in on), max(y for _, y in on)
        if r - l >= 40 or b - t >= 40: raise ValueError("%s is larger than 40 x 40" % view)
        if (view, a.socket) not in sockets: raise ValueError("the template has no %s socket from the %s" % (a.socket, view))
        sx, sy = sockets[view, a.socket]
        if abs(l - sx) > 40 or abs(t - sy) > 40: raise ValueError("%s lies too far from its socket" % view)
        out.append("view %s %s %d %d%s" % (view, a.socket, l - sx, t - sy, " behind" if view in (a.behind or []) else ""))
        for y in range(t, b + 1):
            out.append("|" + "".join(names[rows[y][x][:3]] if rows[y][x][3] >= 128 else "." for x in range(l, r + 1)))
    return "\n".join(out + ["end", ""])


def read_template(text):
    got = {}
    for line in text.splitlines():
        w = line.split()
        if len(w) == 5 and w[0] == "socket": got[w[1], w[2]] = (int(w[3]), int(w[4]))
    return got


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--id", required=True); p.add_argument("--name", required=True)
    p.add_argument("--slot", required=True, choices=SLOTS); p.add_argument("--socket", required=True, choices=SOCKETS)
    p.add_argument("--template", required=True); p.add_argument("--sided", action="store_true")
    p.add_argument("--bodies", nargs="*", choices=("boy", "girl", "sprite"))
    p.add_argument("--none", nargs="*", choices=VIEWS); p.add_argument("--behind", nargs="*", choices=VIEWS)
    p.add_argument("--header", action="store_true", help="write the pack's first line too (a new file)")
    for v in VIEWS: p.add_argument("--" + v)
    a = p.parse_args()
    if len(a.id) > 23 or not a.id or set(a.id) - set("abcdefghijklmnopqrstuvwxyz0123456789._-"):
        sys.exit("--id: at most 23 of a-z 0-9 . _ -")
    images = {}
    try:
        for v in VIEWS:
            if getattr(a, v):
                with open(getattr(a, v), "rb") as f: images[v] = read_png(f.read())[2]
        with open(a.template) as f: text = convert(images, read_template(f.read()), a)
    except (OSError, ValueError, zlib.error) as e: sys.exit("som_look_import: %s" % e)
    lack = [v for v in VIEWS if v not in images and v not in (a.none or [])]
    if lack: print("not drawn: %s (the creator will say so)" % ", ".join(lack), file=sys.stderr)
    sys.stdout.write(("som-look-pack 1 %s\n" % a.name if a.header else "") + text)


if __name__ == "__main__": main()
