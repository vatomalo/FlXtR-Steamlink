#!/usr/bin/env python3
"""No game data in a package: no 32-byte run of the ROM in any file of it.

    python3 tools/som_package_check.py ROM DIR|ARCHIVE...

Counting tables (0, 1, 2...) and the short script heads named in KNOWN are left
out. Any other hit is printed with both offsets; exit 1. Archives are read in memory, never unpacked."""
import pathlib
import sys
import tarfile
import zipfile

RUN = 32
KNOWN = {bytes.fromhex("c29a82008041")}   # the start of one event head our code compares with; 32 bytes in all


def counting(run):
    """0, 1, 2... in bytes or in 16-bit words."""
    return any(len(set((run[i + s] - run[i]) & 255 for i in range(0, len(run) - s, s))) == 1 for s in (1, 2))


def files(path):
    if path.is_dir():
        for p in sorted(path.rglob("*")):
            if p.is_file():
                yield str(p), p.read_bytes()
    elif zipfile.is_zipfile(path):
        with zipfile.ZipFile(path) as z:
            for n in z.namelist():
                yield f"{path}:{n}", z.read(n)
    elif tarfile.is_tarfile(path):
        with tarfile.open(path) as t:
            for m in t:
                if m.isfile():
                    yield f"{path}:{m.name}", t.extractfile(m).read()
    else:
        yield str(path), path.read_bytes()


def runs(rom):
    """Every aligned half run; a full run anywhere holds one of them."""
    half = RUN // 2
    return {rom[i:i + half]: i for i in range(0, len(rom) - half + 1, half)
            if len(set(rom[i:i + half])) >= 9}


def hits(rom, table, data):
    half, found, i = RUN // 2, [], 0
    while i <= len(data) - half:
        at = table.get(data[i:i + half])
        if at is not None:
            a, b = 0, half
            while i - a > 0 and at - a > 0 and data[i - a - 1] == rom[at - a - 1]:
                a += 1
            while i + b < len(data) and at + b < len(rom) and data[i + b] == rom[at + b]:
                b += 1
            run = data[i - a:i + b]
            if a + b >= RUN and not counting(run) and not (len(run) == RUN and run[:6] in KNOWN):
                found.append((i - a, at - a, a + b))
                i += b
                continue
        i += 1
    return found


def main(argv):
    if len(argv) < 3:
        sys.exit(__doc__)
    rom = pathlib.Path(argv[1]).read_bytes()
    table, bad, count = runs(rom), 0, 0
    for arg in argv[2:]:
        for name, data in files(pathlib.Path(arg)):
            count += 1
            if name.lower().endswith((".smc", ".sfc", ".fig", ".swc")):
                print(f"{name}: a ROM by its name")
                bad += 1
            for at, src, n in hits(rom, table, data):
                print(f"{name}: {n} bytes at {at:#x} are the ROM's at {src:#x}")
                bad += 1
    print(f"{count} files, {bad} with game data" if bad else f"{count} files, no game data")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
