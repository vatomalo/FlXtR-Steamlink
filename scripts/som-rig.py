#!/usr/bin/env python3
"""The heroes' rig: the sockets of every picture the game draws of them.

  som-rig.py make                    after editing assets/som_rig/poses.txt: src/som_rig_db.h
  som-rig.py check                   the header is what poses.txt makes, and covers the game
  som-rig.py bench [HERO [POSE ..]]  contact sheets: as drawn | measured alone | checked rig |
                                     long hair | ponytail | head and scarf | silhouettes
  som-rig.py anims [HERO [WEAPON ..]] every animation, frame after frame (-1: the ordinary poses)
  som-rig.py logged FILE ..          pictures play did not know (FLXTR_SOM_RIG_LOG): what they are

How a socket is corrected: look at the pose's number on its bench sheet, change
its line in assets/som_rig/poses.txt, `make`, `bench HERO POSE`. Sheets show the
player's own ROM art and stay under build/ (never commit them). --look FILE dresses
the sheets in a saved look instead of the default one-sided head and scarf.
"""
import argparse, os, re, shlex, struct, subprocess, sys, zlib
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "build/som-rig"
POSES, HEADER = ROOT / "assets/som_rig/poses.txt", ROOT / "src/som_rig_db.h"
CC = shlex.split(os.environ.get("CC", "gcc")) + "-O2 -std=c99 -Wall -Wextra -Werror".split()
HEROES = ("boy", "girl", "sprite")


def sh(*command, **kw):
    return subprocess.run([str(c) for c in command], cwd=ROOT, **kw)


def png(ppm):
    """A P6 picture as a PNG beside it, the PPM removed."""
    data = ppm.read_bytes()
    m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\n", data)
    w, h, rest = int(m[1]), int(m[2]), memoryview(data)[m.end():]
    rows = b"".join(b"\0" + bytes(rest[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    out = ppm.with_suffix(".png")
    out.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(rows, 6)) + chunk(b"IEND", b""))
    ppm.unlink()
    return out


def build(name, *flags):
    exe = OUT / (name + ("-made" if flags else ""))
    if sh(*CC, *flags, "tools/%s.c" % name, "-o", exe, "-lm").returncode: sys.exit(1)
    return exe


def generate(rom, to):
    # without the poses: the tool that makes the header cannot need it
    r = sh(build("som_anatomy_tool", "-DSOM_RIG_NO_POSES"), rom, "rigdb", POSES, to, stdout=subprocess.PIPE, text=True)
    print(r.stdout.split(", torso")[0])
    return not r.returncode


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("make", "check", "bench", "anims", "logged"))
    p.add_argument("names", nargs="*")
    p.add_argument("--look", default="-")
    p.add_argument("--rom", type=Path, default=Path(os.environ.get("SOM_ROM", Path.home() / "data/som-roms/turbo.smc")))
    # a weapon may be -1, which is no option
    a, more = p.parse_known_args()
    a.names += more
    if not a.rom.is_file(): p.error("no ROM at %s (--rom or SOM_ROM)" % a.rom)
    OUT.mkdir(parents=True, exist_ok=True)
    if a.what in ("make", "check"):
        new = OUT / "som_rig_db.h"
        if not generate(a.rom, new): return 1
        same = HEADER.exists() and new.read_bytes() == HEADER.read_bytes()
        if a.what == "make" and not same: HEADER.write_bytes(new.read_bytes()); print("changed: " + str(HEADER.relative_to(ROOT)))
        elif not same: print("src/som_rig_db.h is not what poses.txt makes: scripts/som-rig.py make"); return 1
        else: print("src/som_rig_db.h is up to date")
        return 0
    tool = build("som_look_tool")
    if a.what == "logged": return sh(tool, a.rom, "logged", *[Path(n).resolve() for n in a.names]).returncode
    who = a.names[:1] or list(HEROES)
    if who[0] not in HEROES: p.error("boy, girl or sprite")
    heads = OUT / "heads.bin"
    if sh(tool, a.rom, "headpack", heads, stdout=subprocess.DEVNULL).returncode: return 1
    for old in OUT.glob("%s-*.p*" % a.what):
        if any(old.name.startswith("%s-%s-" % (a.what, w)) for w in who): old.unlink()
    look = a.look if a.look == "-" else Path(a.look).resolve()
    mode = "workbench" if a.what == "bench" else "sequence"
    with ThreadPoolExecutor(3) as pool:
        done = list(pool.map(lambda w: sh(tool, a.rom, mode, OUT / ("%s-%s" % (a.what, w)), heads, w, look, *a.names[1:],
                                          stdout=subprocess.DEVNULL).returncode, who))
        for f in pool.map(png, sorted(OUT.glob(a.what + "-*.ppm"))): print(f)
    return int(any(done))


if __name__ == "__main__": sys.exit(main())
