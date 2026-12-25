#!/usr/bin/env python3
"""The SOM Ultimate work loop in one command. Nothing is pushed, published or
installed; everything it writes goes to build/som-workflow/ (git-ignored: the
sheets hold ROM art, keep them there).

  scripts/som-workflow.py quick             after an edit: compile, unit and Python tests, look checks, look scenarios
  scripts/som-workflow.py full              before a commit: quick, every scenario, and the Linux, Steam Link and Android cores
  scripts/som-workflow.py sheets            contact sheets as PNG: every item, every body build
  scripts/som-workflow.py scenarios NAME..  only these scenarios
  scripts/som-workflow.py template BODY     pictures to draw over (boy, girl, sprite); then tools/som_look_import.py

--dry-run shows the steps. Steps that do not need each other run together; a
step whose need failed is skipped. Exit 1 when anything failed or was skipped.
The ROM: --rom, or SOM_ROM, or ~/data/som-roms/turbo.smc."""
import argparse, os, re, shlex, struct, subprocess, sys, time, zlib
from concurrent.futures import FIRST_COMPLETED, ThreadPoolExecutor, wait
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build/som-workflow"
BACKEND = ROOT / "build/som-core/.work-linux-x86_64/libs9x-backend.a"
IMAGE = "flxtr-android-builder:skyloft"
CORES = os.cpu_count() or 4
SCENES = ROOT / "tools/som_headless/scenarios"


def unit_targets():
    text = (ROOT / ".github/workflows/som-combo-checks.yml").read_text()
    # test-som-core builds the core anew under the scenarios' feet: a step of its own (core-linux)
    return sorted(set(re.findall(r"test-som-[a-z0-9-]+", text)) - {"test-som-core"})


def look_scenes():
    return sorted(p.stem for p in SCENES.glob("*.txt")
                  if p.stem.startswith(("look_", "creator_")) or p.stem in ("character_creator_hair", "npc_looks"))


def png(ppm):
    """A P6 picture from som_look_tool as a PNG beside it."""
    data = ppm.read_bytes()
    m = re.match(rb"P6\s+(\d+)\s+(\d+)\s+255\n", data)
    if not m: raise ValueError("%s is not a P6 picture" % ppm)
    w, h, px = int(m[1]), int(m[2]), data[m.end():]
    if len(px) != w * h * 3: raise ValueError("%s is cut short" % ppm)
    raw = b"".join(b"\0" + px[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(k, d): return struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    ppm.with_suffix(".png").write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                                        + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def android():
    """Both Android cores, in the local builder image, from a copy of the tree."""
    d = OUT / "android"
    return f"""rm -rf {d}/src && mkdir -p {d}/src {d}/home
git ls-files -coz --exclude-standard | xargs -0 tar c --ignore-failed-read | tar x -C {d}/src
if [ -d build/som-core/.cache ]; then mkdir -p {d}/src/build/som-core; cp -r build/som-core/.cache {d}/src/build/som-core/; fi
docker run --rm --cpus=6 --memory=4g --user $(id -u):$(id -g) -e HOME=/h -v {d}/home:/h -v {d}/src:/s -w /s --entrypoint bash {IMAGE} -c '
export ANDROID_NDK_HOME=$(ls -d /opt/android-sdk/ndk/* | tail -1) SOM_CORE_COMMIT=local
JOBS=3 bash scripts/build-som-core.sh android-armv7 >/h/armv7.log 2>&1 & a=$!
JOBS=3 bash scripts/build-som-core.sh android-arm64 >/h/arm64.log 2>&1 & b=$!
wait $a; x=$?; wait $b; y=$?; tail -n 3 /h/armv7.log; tail -n 3 /h/arm64.log; exit $((x|y))'"""


def steps(a):
    """name -> (needs, shell command)"""
    rom, q = shlex.quote(str(a.rom)), {}
    def scenes(names, jobs): return ("python3 tools/som_headless/suite.py --rom %s -j %d --out %s %s"
                                     % (rom, jobs, OUT / "scenarios", " ".join(names)))
    tool = OUT / "som_look_tool"
    make_tool = (), "gcc -O2 -std=c99 -Wall -Wextra tools/som_look_tool.c -o %s -lm" % tool
    if a.what == "template":
        return {"tool": make_tool, "template": (("tool",), "%s %s template %s %s" % (tool, rom, a.names[0], OUT / ("template-" + a.names[0])))}
    if a.what == "sheets":
        return {"tool": make_tool, "items": (("tool",), "%s %s sheet %s" % (tool, rom, OUT / "items.ppm")),
                "bodies": (("tool",), "%s %s bodies %s" % (tool, rom, OUT / "bodies.ppm"))}
    if not BACKEND.exists() or a.what == "full":
        q["core-linux"] = (), "JOBS=12 make test-som-core SOM_CORE_ROM=" + rom
    built = tuple(q)
    if a.what == "scenarios":
        q["scenarios"] = built, scenes(a.names, 9)
        return q
    q["compile"] = (), "gcc -Os -std=c99 -Wall -Wextra -Werror -fPIC -shared src/som_ai_proxy.c -o %s -ldl -lm" % (OUT / "proxy.so")
    q["base-pack"] = (), "python3 tools/som_characters.py compile --check && python3 tools/som_world.py compile --check"
    q["units"] = (), "make -k -j12 " + " ".join(unit_targets())
    q["python"] = (), "PYTHONPATH=tools python3 -m unittest discover -s tools -p 'test_som_*.py'"
    q["tool"] = make_tool
    q["heads"] = ("tool",), "%s %s headpack %s" % (tool, rom, OUT / "heads.bin")
    for who in ("boy", "girl", "sprite"):
        q["look-" + who] = ("heads",), "%s %s check %s %s" % (tool, rom, OUT / "heads.bin", who)
    q["rig-db"] = (), "python3 scripts/som-rig.py check --rom " + rom
    if a.what == "quick":
        q["scenarios"] = built, scenes(look_scenes(), 9)
    else:
        q["core-steamlink"] = built, "JOBS=6 bash scripts/build-som-core.sh steamlink-armv7"
        q["cores-android"] = built, android()
        # alone: a busy computer changes what the timed scenarios see
        q["scenarios"] = tuple(q), scenes(sorted(p.stem for p in SCENES.glob("*.txt")), 18)
    return q


def run(name, command):
    log, t = OUT / (name + ".log"), time.monotonic()
    env = dict(os.environ, SOM_HEADLESS_STATIC_BACKEND=str(BACKEND))
    with open(log, "w") as f:
        rc = subprocess.run(["bash", "-o", "pipefail", "-c", command], cwd=ROOT, stdout=f, stderr=subprocess.STDOUT, env=env).returncode
    return rc, time.monotonic() - t, log


def report(name, rc, seconds, log):
    print("%-16s %-5s %5.0f s" % (name, "ok" if not rc else "FAIL", seconds), flush=True)
    lines = log.read_text(errors="replace").splitlines()
    if rc:
        bad = [l for l in lines if re.search(r"FAIL|(?<![-W])error:|Error|Assert|\*\*\*|not found", l) and not l.startswith("cc ")] or lines
        for l in bad[-12:]: print("    " + l[:200])
        print("    all of it: %s" % log)
    elif name == "scenarios" and lines: print("    " + lines[-1])


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("quick", "full", "sheets", "scenarios", "template")); p.add_argument("names", nargs="*")
    p.add_argument("--rom", type=Path, default=Path(os.environ.get("SOM_ROM", Path.home() / "data/som-roms/turbo.smc")))
    p.add_argument("--dry-run", action="store_true")
    a = p.parse_args()
    if a.what == "scenarios":
        gone = [n for n in a.names if not (SCENES / (n + ".txt")).exists()]
        if gone or not a.names: p.error("no such scenario: " + " ".join(gone) if gone else "name at least one scenario")
    elif a.what == "template":
        if a.names not in (["boy"], ["girl"], ["sprite"]): p.error("template boy, girl or sprite")
    elif a.names: p.error("%s takes no names" % a.what)
    todo = steps(a)
    if a.dry_run:
        for n, (needs, c) in todo.items(): print("%-16s after %s\n    %s" % (n, ", ".join(needs) or "nothing", c.replace("\n", "\n    ")))
        return 0
    if not a.rom.is_file(): p.error("no ROM at %s (--rom or SOM_ROM)" % a.rom)
    OUT.mkdir(parents=True, exist_ok=True)
    start, done, bad, running = time.monotonic(), set(), [], {}
    with ThreadPoolExecutor(max_workers=max(2, min(8, CORES // 2))) as pool:
        while todo or running:
            for n in [n for n, (needs, _) in todo.items() if set(needs) & set(bad)]:
                todo.pop(n); bad.append(n); print("%-16s skipped" % n, flush=True)
            for n in [n for n, (needs, _) in todo.items() if set(needs) <= done]:
                running[pool.submit(run, n, todo.pop(n)[1])] = n
            if not running: continue
            for f in wait(running, return_when=FIRST_COMPLETED).done:
                n = running.pop(f); rc, seconds, log = f.result()
                if not rc and a.what in ("sheets", "template"):
                    for ppm in OUT.glob({"template": "template-*.ppm"}.get(n, n + ".ppm")): png(ppm); print("    " + str(ppm.with_suffix(".png")))
                report(n, rc, seconds, log); bad.append(n) if rc else done.add(n)
    print("%s: %d ok, %d not, %.0f s" % ("FAILED" if bad else "ok", len(done), len(bad), time.monotonic() - start))
    return 1 if bad else 0


if __name__ == "__main__": sys.exit(main())
