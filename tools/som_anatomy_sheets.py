#!/usr/bin/env python3
"""Build the ManaRig calibration tool and turn its sheets into PNGs.

    python3 tools/som_anatomy_sheets.py ROM som_heads.bin OUTDIR [--scale N]
        [--overrides FILE] [--old] [--keep-ppm]

Runs tools/som_anatomy_tool.c (compiled into build/), which renders every
hero picture from the ROM and dresses it with every ROM head through the
gameplay compositor (src/som_anatomy.h, src/som_heads.h); see
docs/SOM-ANATOMY-RIG.md. Exit status: the tool's (1 = a check failed).
"""
import argparse
import struct
import subprocess
import sys
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]


def ppm_to_png(src, dst, scale):
    data = src.read_bytes()
    parts = data.split(b"\n", 3)
    w, h = map(int, parts[1].split())
    pix = parts[3]
    rows = []
    for y in range(h):
        line = pix[3 * w * y:3 * w * (y + 1)]
        if scale > 1:
            line = b"".join(line[3 * x:3 * x + 3] * scale for x in range(w))
        rows.extend([line] * scale)
    raw = b"".join(b"\0" + r for r in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    dst.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w * scale, h * scale, 8, 2, 0, 0, 0)) +
                    chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rom")
    ap.add_argument("heads")
    ap.add_argument("out", type=Path)
    ap.add_argument("--scale", type=int, default=2)
    ap.add_argument("--overrides")
    ap.add_argument("--old", action="store_true", help="also the previous rule beside ManaRig")
    ap.add_argument("--keep-ppm", action="store_true")
    a = ap.parse_args()
    tool = REPO / "build" / "som-anatomy-tool"
    tool.parent.mkdir(exist_ok=True)
    subprocess.run(["cc", "-O2", "-std=c99", "-D_DEFAULT_SOURCE", "-Wall", "-Wextra", "-Wno-unused-function",
                    str(REPO / "tools" / "som_anatomy_tool.c"), "-o", str(tool), "-lm"], check=True)
    cmd = [str(tool), a.rom, a.heads, str(a.out)]
    if a.overrides:
        cmd += ["--overrides", a.overrides]
    if a.old:
        cmd.append("--old")
    code = subprocess.run(cmd).returncode
    for ppm in sorted(a.out.glob("*.ppm")):
        ppm_to_png(ppm, ppm.with_suffix(".png"), a.scale)
        if not a.keep_ppm:
            ppm.unlink()
    return code


if __name__ == "__main__":
    sys.exit(main())
