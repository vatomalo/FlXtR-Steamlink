#!/usr/bin/env python3
"""Build ROM-derived body/head attachment contact sheets for review.

The sheets use the actual standing sprites and all ROM-derived head assets.
Each cell is native-resolution pixel art composed on an unscaled canvas; the
three columns are back, front, and profile.  The JSON includes opaque frame
bounds and the semantic skin sockets used to place each head.

    python3 tools/som_anatomy_regression.py ROM --out build/som-anatomy
"""
import argparse
import json
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import som_hero_gfx as H  # noqa: E402
import som_head_pack as HP  # noqa: E402
import som_villager_work as V  # noqa: E402
from som_hair_frames import bald, native_frames  # noqa: E402

SIZE = 48
SCALE = 3
CELL = 48
VIEWS = (("back", "up", 0, False), ("front", "down", 1, False),
         ("right", "side", 2, False), ("left", "side", 2, True))
BODY_FALLBACK = {"boy": 14, "girl": 14, "sprite": 10}


def png(path, width, height, pixels):
    raw = b"".join(b"\0" + bytes(c for rgb in row for c in rgb) for row in pixels)
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                           chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def bounds(image):
    pts = [(x, y) for y, row in enumerate(image) for x, c in enumerate(row) if c]
    if not pts:
        return None
    return [min(x for x, _ in pts), min(y for _, y in pts),
            max(x for x, _ in pts), max(y for _, y in pts)]


def skin_socket(image, hero):
    hair = [(x, y) for y, row in enumerate(image) for x, c in enumerate(row)
            if c in (2, 3, 4)]
    if not hair:
        return (24, 20), 0
    top = min(y for _, y in hair)
    cx = (min(x for x, _ in hair) + max(x for x, _ in hair) + 1) // 2
    # Palette roles are the anatomical discriminator.  The scan is limited
    # to the face/neck band so arms and costume pixels cannot move the socket.
    roles = (5, 6, 7) if hero in ("boy", "girl") else (6, 7)
    found = [(x, y) for y, row in enumerate(image) for x, c in enumerate(row)
             if c in roles and top + 4 <= y <= top + 22 and abs(x - cx) <= 6]
    if not found:
        return (cx, min(SIZE - 1, top + BODY_FALLBACK[hero])), 0
    y = max(y for _, y in found)
    row = [x for x, py in found if py == y]
    return (sum(row) // len(row), y), len(row)


def head_socket(head, view):
    coded, eyes = head[3], head[4]
    image = coded[view]
    ex, ey = eyes[view] or eyes[1] or (8, 12)
    if view == 0:
        ex = 15 - ex
    skin = [(x, y) for y, row in enumerate(image) for x, raw in enumerate(row)
            if (raw & 0x7F) in (5, 6, 7) and y >= ey + 2 and abs(x - ex) <= 5]
    if not skin:
        return (ex, min(15, ey + 4)), 0
    y = max(y for _, y in skin)
    row = [x for x, py in skin if py == y]
    return (sum(row) // len(row), y), len(row)


def compose(image, body_at, head, view, mirror, palette):
    out = [row[:] for row in bald(image)]
    source = head[3][view]
    src_at, _ = head_socket(head, view)
    ox, oy = body_at[0] - src_at[0], body_at[1] - src_at[1]
    extras = head[2]
    def nearest(rgb):
        return min(range(1, 16), key=lambda i: sum((palette[i][k] - rgb[k]) ** 2 for k in range(3)))
    extra_indices = [nearest(rgb) for rgb in extras]
    for y, row in enumerate(source):
        for x, encoded in enumerate(row):
            if not encoded & 0x80:
                continue
            tx = ox + (15 - x if mirror else x)
            ty = oy + y
            if not (0 <= tx < SIZE and 0 <= ty < SIZE):
                continue
            role = encoded & 0x7F
            if 1 <= role <= 7 or role == 15:
                ink = role
            elif 16 <= role < 16 + len(extra_indices):
                ink = extra_indices[role - 16]
            else:
                ink = 1
            out[ty][tx] = ink
    return out


def colour(image, palette):
    return [[palette[c] if c else (28, 36, 40) for c in row] for row in image]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    gfx = H.HeroGfx.load(args.rom)
    heads = HP.build(gfx)
    args.out.mkdir(parents=True, exist_ok=True)
    report = {"rom_asset_ids": ["%02X" % (head[0] & 255) for head in heads], "bodies": {}}
    for hero in ("boy", "girl", "sprite"):
        palette = [tuple(c) for c in gfx.palette(hero)]
        report["bodies"][hero] = {}
        poses = native_frames(gfx, hero)
        dimensions = set()
        for _, frame, _ in poses:
            frame_bounds = bounds(frame)
            if frame_bounds:
                dimensions.add((frame_bounds[2] - frame_bounds[0] + 1,
                                frame_bounds[3] - frame_bounds[1] + 1))
        report["bodies"][hero]["animation_frame_count"] = len(poses)
        report["bodies"][hero]["opaque_dimension_variant_count"] = len(dimensions)
        report["bodies"][hero]["opaque_dimension_samples"] = [list(pair) for pair in sorted(dimensions)]
        sheet = [[(24, 30, 34)] * (4 * CELL * SCALE)
                 for _ in range((len(heads) + 1) * CELL * SCALE)]
        for col, (label, direction, view, mirror) in enumerate(VIEWS):
            pieces = V.standing(gfx, hero, direction)
            native = gfx.render(hero, pieces, size=SIZE, origin=(24, 47))
            socket, width = skin_socket(native, hero)
            box = bounds(native)
            report["bodies"][hero][label] = {"opaque_bounds": box, "ground": [24, 47],
                                                "neck_socket": list(socket), "neck_row_width": width,
                                                "native_height": 0 if box is None else box[3] - box[1] + 1,
                                                "native_width": 0 if box is None else box[2] - box[0] + 1}
            for i, head in enumerate(heads):
                composed = colour(compose(native, socket, head, view, mirror, palette), palette)
                gx, gy = col * CELL * SCALE, (i + 1) * CELL * SCALE
                # Foot-aligned native crops: head size never controls ground.
                for y in range(CELL):
                    row = composed[y]
                    for x in range(CELL):
                        c = row[x]
                        px, py = gx + x * SCALE, gy + y * SCALE
                        for dy in range(SCALE):
                            sheet[py + dy][px:px + SCALE] = [c] * SCALE
        png(args.out / ("heads-%s.png" % hero), 4 * CELL * SCALE,
            (len(heads) + 1) * CELL * SCALE, sheet)
    (args.out / "anatomy.json").write_text(json.dumps(report, indent=2) + "\n")
    print("wrote 3 body contact sheets x %d ROM heads x 4 facings to %s" % (len(heads), args.out))


if __name__ == "__main__":
    main()
