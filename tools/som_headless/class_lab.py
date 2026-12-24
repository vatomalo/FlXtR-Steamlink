#!/usr/bin/env python3
"""Every discipline in the same arena duel, for comparing classes and builds.

  class_lab.py --rom ROM --out DIR [-j N] [--runs 3] [--foe 7] [--land springs]
               [--level 10] [--classes 0,2,3] [--baseline OLD/lab.json]

The foe is Varn, who presses: a supporter like Grubb never strikes and shows
nothing of defence. The boy fights as each class at the same class level. The
test player has "hands": its buttons enter where a real pad's do, so the class
strings run as in play; it walks up, faces the foe and presses B three times a
second, and is healed, so a duel ends when the foe is down. The runs differ
only in the frame they begin at. Reported are medians: frames to win, damage
dealt per second of the match, damage taken, attacks thrown, how many of the
weapon blows hurt, how long one holds the hero.

This is the plain B loop, not what a skilled player gets out of a class: no
technique, evade or spell. The Cleric has no B attack by design (2026-11-29)
and never finishes. Differences inside the range of the runs are noise. Each
run's log is kept for tools/som_combat_review.py; with a baseline the change
is shown per class.
"""
import argparse
import concurrent.futures
import json
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from som_combat_review import CLASSES, aggregate  # noqa: E402

SCENARIO = """#! start map52.state
cmd camera_off
cmd class_{cls}
cmd test_level_{cls}_{level}
cmd combat_trace 1
cmd lists_pilot hands 1
frames {wait}
cmd lists duel {foe} {land}
until u16 00DC == 503 12000
until u16 00DC == 52 {limit}
frames 30
"""
SETTLED = re.compile(r"LISTS match \d+ settled: (\w+), .*dealt (\d+), taken (\d+), (\d+) frames")


def one(args, cls, run):
    name = f"class{cls:02d}_run{run}"
    script = args.out / f"{name}.txt"
    script.write_text(SCENARIO.format(cls=cls, level=args.level, wait=30 + 37 * run,
                                      foe=args.foe, land=args.land, limit=args.limit))
    out = args.out / name
    env = dict(os.environ)              # as suite.py: the local core and data
    env.setdefault("FLXTR_AI_BASE_CORE", str(args.states / "snes9x2005_plus_x86_libretro.so"))
    env.setdefault("SOM_HEADLESS_DATA", str(args.states / "data"))
    done = subprocess.run([sys.executable, str(HERE / "run.py"), "--rom", str(args.rom), "--start",
                    str(args.states / "map52.state"), "--out", str(out), str(script)],
                   env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                   timeout=args.timeout, check=False)
    log = out / "run.log"
    text = log.read_text(errors="replace") if log.is_file() else ""
    hit = SETTLED.search(text)
    if not hit:
        why = [line for line in (done.stdout + text).splitlines() if "FAIL" in line or "rror" in line]
        print(f"{name}: no result: {why[-1] if why else 'the match was not settled'}", file=sys.stderr)
        return cls, run, None
    metrics = aggregate([log], "headless")
    mine = metrics["classes"].get(CLASSES[cls], {})
    dealt, taken, frames = int(hit[2]), int(hit[3]), int(hit[4])
    return cls, run, {"won": hit[1] == "won", "frames": frames, "dealt": dealt, "taken": taken,
                      "dps": round(60 * dealt / max(1, frames), 1),
                      "attacks": mine.get("attack_starts", 0),
                      "conversion": mine.get("weapon_damage_conversion_percent"),
                      "hold": mine.get("attack_hold_frames_median")}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--states", type=Path, default=Path.home() / "data/som-headless-states")
    ap.add_argument("-j", type=int, default=12)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--foe", type=int, default=7)
    ap.add_argument("--land", default="springs")
    ap.add_argument("--level", type=int, default=10)
    ap.add_argument("--limit", type=int, default=12000, help="frames before a duel counts as unfinished")
    ap.add_argument("--timeout", type=int, default=110)
    ap.add_argument("--classes", default=",".join(map(str, range(16))))
    ap.add_argument("--baseline", type=Path)
    args = ap.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    args.out = args.out.resolve()
    jobs = [(int(c), r) for r in range(args.runs) for c in args.classes.split(",")]
    runs = {}
    with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
        for cls, run, got in pool.map(lambda j: one(args, *j), jobs):
            runs.setdefault(cls, []).append(got)
    old = json.loads(args.baseline.read_text())["classes"] if args.baseline else {}
    table = {}
    for cls, got in sorted(runs.items()):
        done = [g for g in got if g]
        row = {"finished": len(done), "runs": len(got), "won": sum(g["won"] for g in done)}
        for key in ("frames", "dps", "taken", "attacks", "conversion", "hold"):
            values = [g[key] for g in done if g[key] is not None]
            row[key] = round(statistics.median(values), 1) if values else None
            row[key + "_range"] = [min(values), max(values)] if values else None
        table[CLASSES[cls]] = row
    (args.out / "lab.json").write_text(json.dumps(
        {"foe": args.foe, "land": args.land, "level": args.level, "classes": table}, indent=2) + "\n")
    print(f"{'class':16} {'done':>5} {'frames':>7} {'dps':>6} {'range':>13} {'taken':>6} {'swings':>6} {'hurt %':>6} {'hold':>5}")
    for cls, r in table.items():
        was = old.get(cls, {}).get("dps")
        span = "-".join(f"{v:.0f}" for v in r["dps_range"]) if r["dps_range"] else "-"
        print(f"{cls:16} {r['finished']}/{r['runs']:<3} {r['frames'] or '-':>7} {r['dps'] or '-':>6} {span:>13} "
              f"{r['taken'] if r['taken'] is not None else '-':>6} {r['attacks'] or '-':>6} {r['conversion'] or '-':>6} {r['hold'] or '-':>5}"
              + (f"   was {was}" if was else ""))
    return 0 if all(r["finished"] == r["runs"] for r in table.values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
