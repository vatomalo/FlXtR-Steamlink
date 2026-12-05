#!/usr/bin/env python3
"""Run every headless scenario (or the named ones) on the real ROM, in parallel.

Each scenario names its start file with a '#! start NAME' line; NAME is looked
up in the states folder (default ~/data/som-headless-states, outside Git: the
files derive from the ROM and a player's save). The folder may also hold the
x86 core (snes9x2005_plus_x86_libretro.so) and data/ (ROM-built packs), used
when FLXTR_AI_BASE_CORE / SOM_HEADLESS_DATA are not set.

    python3 tools/som_headless/suite.py --rom turbo.smc [-j 12] [name ...]

Writes build/som-headless/suite/<name>.log and prints a summary; exit 1 when
any scenario fails.
"""
import argparse
import concurrent.futures
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
SCENARIOS = HERE / "scenarios"


def start_of(path):
    match = re.search(r"^#!\s*start\s+(\S+)\s*$", path.read_text(), re.M)
    return match.group(1) if match else None


def atlas_env(work):
    """The diagnostic atlas fixture of sprite_atlas (make_sprite_atlas_fixture.py)."""
    out = subprocess.run([sys.executable, str(HERE / "make_sprite_atlas_fixture.py"), str(work)],
                         capture_output=True, text=True, check=True).stdout
    return out.split()


def run_one(name, args, env):
    path = SCENARIOS / (name + ".txt")
    start = start_of(path)
    log = args.out / (name + ".log")
    if not start:
        log.write_text("no '#! start' line\n")
        return name, 2, "no start"
    start_path = args.states / start
    if not start_path.is_file():
        log.write_text("start file missing: %s\n" % start_path)
        return name, 2, "missing " + start
    env = dict(env)
    if "make_sprite_atlas_fixture.py" in path.read_text():
        work = Path(tempfile.mkdtemp(prefix="som-atlas-", dir=args.out))
        env["SOM_HEADLESS_ENV"] = " ".join(filter(None, [env.get("SOM_HEADLESS_ENV", "")] + atlas_env(work)))
    with open(log, "w") as handle:
        code = subprocess.run([sys.executable, str(HERE / "run.py"), "--rom", str(args.rom),
                               "--start", str(start_path), str(path)],
                              cwd=REPO, env=env, stdout=handle, stderr=subprocess.STDOUT,
                              timeout=args.timeout).returncode
    fails = [l.strip() for l in log.read_text().splitlines() if "FAIL" in l]
    return name, code, fails[0][:140] if fails else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--rom", required=True, type=Path)
    parser.add_argument("--states", type=Path, default=Path.home() / "data" / "som-headless-states")
    parser.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 4))
    parser.add_argument("--timeout", type=int, default=1200)
    parser.add_argument("--out", type=Path, default=REPO / "build" / "som-headless" / "suite")
    parser.add_argument("names", nargs="*")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    core = args.states / "snes9x2005_plus_x86_libretro.so"
    if "FLXTR_AI_BASE_CORE" not in env and core.is_file():
        env["FLXTR_AI_BASE_CORE"] = str(core)
    if "SOM_HEADLESS_DATA" not in env and (args.states / "data").is_dir():
        env["SOM_HEADLESS_DATA"] = str(args.states / "data")
    names = args.names or sorted(p.stem for p in SCENARIOS.glob("*.txt"))
    results = []
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for result in pool.map(lambda n: run_one(n, args, env), names):
            results.append(result)
            print("%-34s %s %s" % (result[0], "ok  " if result[1] == 0 else "FAIL", result[2]), flush=True)
    failed = [r for r in results if r[1] != 0]
    print("\n%d/%d passed" % (len(results) - len(failed), len(results)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
