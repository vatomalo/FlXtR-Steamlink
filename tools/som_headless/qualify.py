#!/usr/bin/env python3
"""SOM Ultimate release qualification: every check there is, one report.

    qualify.py --rom turbo.smc                         the whole qualification
    qualify.py --rom turbo.smc --stages unit,proxy     some of it
    qualify.py --rom turbo.smc --only 'hub_|spy_'      single scenarios and targets
    qualify.py --rom turbo.smc --compare old/report.json
    qualify.py --rom turbo.smc --failed old/report.json   only what failed then
    qualify.py --merge a/report.json b/report.json --out DIR   parts run side by side

Stages: unit (make test-som-*, the CI list), python (tools/test_som_*.py and the
release tools), proxy and standalone (every real-ROM scenario on both cores),
asan (scenarios with the address checker), places (seeds of every land), long
(cycles_* and soak_*: many mode changes, hours of play), classes (class_lab).

Writes report.json and report.md to --out. A report names the commit, whether
the tree was clean, ROM and start states by hash, and the command that repeats
each failure. A stage that could not run is "not run", never a pass.
Exit 0 only when everything asked for ran and passed.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import subprocess
import sys
import time

from suite import atlas_env

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
WORKFLOW = REPO / ".github/workflows/som-combo-checks.yml"
SCHEMA = 1
STAGES = ("unit", "python", "proxy", "standalone", "asan", "places", "long", "classes")
LONG = re.compile(r"^(cycles|soak)_")
ASAN_SET = re.compile(r"^(intrigue_|spy_|hub_|lists_(duel|state|cup)|manaplay_|mode_|state_|expedition_(state|visit|leave)|society_|orders_|mapgen_state|cycles_)")
RELEASE_TESTS = ("som_core_test", "core_manager_test", "publish_architecture_test", "android_version_test")


def sh(command, **kw):
    return subprocess.run(command, capture_output=True, text=True, errors="replace", **kw)


def git(*args):
    return sh(["git", "-C", str(REPO), *args]).stdout.strip()


def digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while block := f.read(1 << 20):
            h.update(block)
    return h.hexdigest()


def scenario_names():
    return sorted(p.stem for p in (HERE / "scenarios").glob("*.txt"))


def unit_targets():
    return sorted(set(re.findall(r"\btest-som-[a-z0-9-]+", WORKFLOW.read_text())))


def result(name, ok, seconds, detail="", repeat="", log=""):
    return {"name": name, "status": "passed" if ok else "failed", "seconds": round(seconds, 1),
            "detail": detail[:300], "repeat": repeat, "log": str(log)}


def run_logged(name, command, log, timeout, env=None):
    began = time.monotonic()
    try:
        with open(log, "w") as out:
            code = subprocess.run(command, cwd=REPO, env=env, stdout=out, stderr=subprocess.STDOUT, timeout=timeout).returncode
        detail = ""
        if code:
            lines = [l.strip() for l in log.read_text(errors="replace").splitlines()]
            bad = [l for l in lines if re.search(r"FAIL|\berror\b|\w+Error:|ssertion", l)] or lines[-1:]
            detail = bad[0] if bad else "exit %d" % code
    except subprocess.TimeoutExpired:
        code, detail = 124, "timeout after %d s" % timeout
    return result(name, code == 0, time.monotonic() - began, detail, shlex.join(command), log)


def pool(jobs, work, items):
    with concurrent.futures.ThreadPoolExecutor(max(1, jobs)) as p:
        return list(p.map(work, items))


class Lab:
    def __init__(self, args):
        self.args = args
        self.states = args.states
        self.want = re.compile(args.only) if args.only else None
        self.failed = {}
        if args.failed:
            for stage, body in json.loads(args.failed.read_text())["stages"].items():
                self.failed[stage] = {r["name"] for r in body["results"] if r["status"] == "failed"}

    def pick(self, stage, names):
        if self.args.failed:
            names = [n for n in names if n in self.failed.get(stage, ())]
        return [n for n in names if not self.want or self.want.search(n)]

    def folder(self, stage):
        out = self.args.out / stage
        out.mkdir(parents=True, exist_ok=True)
        return out

    def env(self, stage):
        env = {k: v for k, v in os.environ.items() if not k.startswith(("FLXTR_", "SOM_HEADLESS"))}
        if stage == "standalone":
            env["SOM_HEADLESS_STATIC_BACKEND"] = str(self.args.backend)
        else:
            core = Path(os.environ.get("FLXTR_AI_BASE_CORE") or self.states / "snes9x2005_plus_x86_libretro.so")
            env["FLXTR_AI_BASE_CORE"] = str(core)
            # by commit: a fresh checkout gives every file the time of today
            when = subprocess.run(["git", "log", "-1", "--format=%ct", "--", "patches/snes9x2005-*.patch"], cwd=REPO, capture_output=True, text=True).stdout.strip()
            newest = int(when) if when else 0
            if core.is_file() and core.stat().st_mtime < newest:
                print("NOTE: %s is older than the newest emulator patch; scenarios may fail for that alone "
                      "(scripts/build-cores.sh snes-plus-host)" % core, file=sys.stderr)
        env["SOM_HEADLESS_DATA"] = str(self.states / "data")        # the picture packs, made from the ROM
        if stage == "asan":
            env["SOM_HEADLESS_ASAN"] = "1"
        return env

    def scenarios(self, stage, names, jobs=None):
        out, env = self.folder(stage), self.env(stage)
        if stage == "standalone" and not self.args.backend.is_file():
            return "no %s: run scripts/build-som-core.sh linux-x86_64" % self.args.backend
        if stage == "standalone":        # our own copy: a unit target rebuilds the core and removes that one
            kept = out / "libs9x-backend.a"
            shutil.copy(self.args.backend, kept)
            env["SOM_HEADLESS_STATIC_BACKEND"] = str(kept)

        def one(name):
            text = (HERE / "scenarios" / (name + ".txt")).read_text()
            start = re.search(r"^#!\s*start\s+(\S+)", text, re.M)
            if not start or not (self.states / start[1]).is_file():
                return result(name, False, 0, "unable to start: no start state")
            shots = out / name
            command = [sys.executable, str(HERE / "run.py"), "--rom", str(self.args.rom), "--start", str(self.states / start[1]),
                       "--out", str(shots), "--timeout", str(self.args.timeout), str(HERE / "scenarios" / (name + ".txt"))]
            mine = dict(env)
            if name == "sprite_atlas":
                mine["SOM_HEADLESS_ENV"] = " ".join(atlas_env(out))
            got = run_logged(name, command, out / (name + ".log"), self.args.timeout + 90, mine)
            extra = {k: v for k, v in mine.items() if k.startswith(("FLXTR_", "SOM_HEADLESS"))}
            got["repeat"] = " ".join("%s=%s" % (k, shlex.quote(v)) for k, v in sorted(extra.items())) + " " + got["repeat"]
            run = shots / "run.log"
            if run.is_file():
                log = run.read_text(errors="replace")
                frames = re.search(r"\[harness\] done at frame (\d+)", log)
                got["frames"] = int(frames[1]) if frames else None
                rss = re.search(r"\[harness\] memory (\d+) KiB at start, (\d+) KiB at end", log)
                if rss:
                    got["memory_kib"] = [int(rss[1]), int(rss[2])]
            if got["status"] == "passed":          # a passed run keeps its log, not its pictures and dumps
                for big in shots.iterdir():
                    if big.is_file() and big.suffix not in (".log", ".txt", ".json", ".jsonl"):
                        big.unlink()
            return got
        return pool(jobs or self.args.jobs, one, names)

    # --- the stages: a list of results, or a string saying why it was not run ---
    def unit(self):
        out = self.folder("unit")
        return pool(min(self.args.jobs, 16), lambda t: run_logged(t, ["make", t], out / (t + ".log"), 600),
                    self.pick("unit", unit_targets()))

    def python(self):
        out = self.folder("python")
        env = dict(os.environ, PYTHONPATH=str(REPO / "tools"))
        jobs = [(p.stem, [sys.executable, "-m", "unittest", "-q", p.stem]) for p in sorted((REPO / "tools").glob("test_som_*.py"))]
        jobs += [(n, [sys.executable, "tests/%s.py" % n]) for n in RELEASE_TESTS]
        keep = set(self.pick("python", [n for n, _ in jobs]))
        return pool(min(self.args.jobs, 16), lambda j: run_logged(j[0], j[1], out / (j[0] + ".log"), 600, env),
                    [j for j in jobs if j[0] in keep])

    def proxy(self):
        return self.scenarios("proxy", self.pick("proxy", [n for n in scenario_names() if not LONG.match(n)]))

    def standalone(self):
        return self.scenarios("standalone", self.pick("standalone", [n for n in scenario_names() if not LONG.match(n)]))

    def asan(self):
        return self.scenarios("asan", self.pick("asan", [n for n in scenario_names() if ASAN_SET.match(n)]))

    def long(self):
        return self.scenarios("long", self.pick("long", [n for n in scenario_names() if LONG.match(n)]))

    def places(self):
        if self.want and not self.want.search("places"):
            return []
        out = self.folder("places")
        binary = out / "som-place-stress"
        built = sh(["cc", "-O2", "-std=c99", "-Wall", "-Wextra", "-Werror", "-Isrc", "tools/som_place_stress.c", "-o", str(binary), "-lm"], cwd=REPO)
        if built.returncode:
            return [result("build", False, 0, built.stderr)]
        command = [str(binary), str(self.args.rom), str(self.args.seeds), str(min(60, self.args.jobs))]
        began = time.monotonic()
        done = sh(command, cwd=REPO)
        (out / "places.jsonl").write_text(done.stdout)
        rows = []
        for line in done.stdout.splitlines():
            r = json.loads(line)
            name = "%s %s" % (r["land"], r["place"])
            detail = "; ".join("%s: %d (seed %s)" % (k, v["count"], v["seed"]) for k, v in r["errors"].items())
            got = result(name, not r["errors"], 0, detail, shlex.join(command + [r["land"]]), out / "places.jsonl")
            got["measured"] = {k: r[k] for k in ("asked", "made", "refused", "arrival_covered", "intrigue_ground", "cpu_ms")}
            rows.append(got)
        if done.returncode and not any(r["status"] == "failed" for r in rows):
            rows.append(result("generator", False, time.monotonic() - began, done.stderr))
        return rows

    def classes(self):
        if self.want and not self.want.search("classes"):
            return []
        out = self.folder("classes") / time.strftime("%H%M%S")
        command = [sys.executable, str(HERE / "class_lab.py"), "--rom", str(self.args.rom), "--out", str(out),
                   "-j", str(min(32, self.args.jobs)), "--runs", str(self.args.class_runs), "--profile", "tactical"]
        if self.args.qwen:
            command += ["--qwen"]
        got = run_logged("class_lab tactical", command, self.folder("classes") / "class_lab.log", 3600)
        lab = out / "lab.json"
        if lab.is_file():
            got["measured"] = json.loads(lab.read_text())["classes"]
        return [got]


def compare(old, new):
    lines = []
    if old["commit"] == new["commit"]:
        lines.append("Same commit as before.")
    for stage, body in new["stages"].items():
        was = {r["name"]: r for r in old["stages"].get(stage, {}).get("results", [])}
        now = {r["name"]: r for r in body["results"]}
        for name, r in now.items():
            before = was.get(name, {}).get("status")
            if before and before != r["status"]:
                lines.append("%s %s: %s, was %s" % (stage, name, r["status"], before))
        if was and body["status"] != "not run":
            gone, fresh = sorted(set(was) - set(now)), sorted(set(now) - set(was))
            if gone:
                lines.append("%s: %d no longer run: %s" % (stage, len(gone), ", ".join(gone[:12])))
            if fresh:
                lines.append("%s: %d new" % (stage, len(fresh)))
    return lines or ["No result changed."]


def markdown(report):
    out = ["# SOM Ultimate qualification", "",
           "- Commit: `%s`%s" % (report["commit"], "" if report["clean"] else " **with uncommitted changes**"),
           "- Host: %s, %s" % (report["host"], report["started"]), "- ROM SHA-256: `%s`" % report["rom_sha256"],
           "- Verdict: **%s**" % report["verdict"], "", "| stage | passed | failed | status | seconds |", "| --- | ---: | ---: | --- | ---: |"]
    for stage, body in report["stages"].items():
        bad = sum(r["status"] == "failed" for r in body["results"])
        out.append("| %s | %d | %d | %s | %d |" % (stage, len(body["results"]) - bad, bad, body["status"] + (": " + body["why"] if body.get("why") else ""), body["seconds"]))
    out.append("")
    for stage, body in report["stages"].items():
        for r in body["results"]:
            if r["status"] == "failed":
                out += ["## %s: %s" % (stage, r["name"]), "", r["detail"], "", "```sh", r["repeat"], "```", "", "Log: `%s`" % r["log"], ""]
    if report.get("compared"):
        out += ["## Against `%s`" % report["compared"]["commit"][:12], ""] + ["- " + l for l in report["compared"]["changes"]] + [""]
    return "\n".join(out)


def verdict_of(report, narrowed):
    ran = [b["status"] for b in report["stages"].values()]
    if "failed" in ran:
        return "failed"
    whole = set(report["stages"]) == set(STAGES) and set(ran) == {"passed"} and not narrowed and report["clean"]
    return "passed" if whole else "incomplete"


def merge(paths, out):
    """Parts of one qualification. They must be of one commit and one ROM."""
    parts = [json.loads(Path(p).read_text()) for p in paths]
    for key in ("schema", "commit", "rom_sha256", "states_sha256"):
        if any(p[key] != parts[0][key] for p in parts):
            raise SystemExit("not one qualification: %s differs" % key)
    report = dict(parts[0], clean=all(p["clean"] for p in parts), stages={}, merged=[str(p) for p in paths])
    for part in parts:
        for stage, body in part["stages"].items():
            if stage in report["stages"]:
                raise SystemExit("%s is in two parts" % stage)
            report["stages"][stage] = body
    report["verdict"] = verdict_of(report, any(p["options"]["only"] or p["options"].get("failed") for p in parts))
    out.mkdir(parents=True, exist_ok=True)
    (out / "report.json").write_text(json.dumps(report, indent=1) + "\n")
    (out / "report.md").write_text(markdown(report))
    print("%s: %s" % (report["verdict"], out / "report.md"))
    return 0 if report["verdict"] == "passed" else 1


def main(argv=None):
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv[:1] == ["--merge"]:
        end = argv.index("--out")
        return merge(argv[1:end], Path(argv[end + 1]))
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", type=Path, required=True)
    ap.add_argument("--states", type=Path, default=Path.home() / "data/som-headless-states")
    ap.add_argument("--backend", type=Path, default=REPO / "build/som-core/.work-linux-x86_64/libs9x-backend.a")
    ap.add_argument("--out", type=Path, default=None)
    ap.add_argument("--stages", default=",".join(STAGES))
    ap.add_argument("--only", help="regular expression over test names")
    ap.add_argument("--failed", type=Path, help="run only what failed in this report.json")
    ap.add_argument("--compare", type=Path, help="an earlier report.json")
    ap.add_argument("--seeds", type=int, default=1000, help="seeds of every land and kind of place")
    ap.add_argument("--class-runs", type=int, default=3)
    ap.add_argument("--qwen", action="store_true", help="also ask the local Qwen about the class measurements")
    ap.add_argument("--timeout", type=int, default=900)
    ap.add_argument("-j", "--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    args = ap.parse_args(argv)
    stages = [s for s in args.stages.split(",") if s]
    if unknown := set(stages) - set(STAGES):
        ap.error("unknown stages: " + ", ".join(sorted(unknown)))
    args.rom, args.states, args.backend = args.rom.resolve(), args.states.resolve(), args.backend.resolve()
    commit = git("rev-parse", "HEAD")
    args.out = (args.out or REPO / "build/som-qualify" / ("%s-%s" % (time.strftime("%Y%m%d-%H%M%S"), commit[:8]))).resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    lab = Lab(args)
    report = {"schema": SCHEMA, "commit": commit, "branch": git("branch", "--show-current"), "clean": not git("status", "--porcelain"),
              "started": time.strftime("%Y-%m-%d %H:%M:%S %z"), "host": "%s %s, %d threads" % (platform.system(), platform.machine(), os.cpu_count() or 0),
              "compiler": sh(["cc", "--version"]).stdout.splitlines()[0], "rom_sha256": digest(args.rom),
              "states_sha256": {p.name: digest(p) for p in sorted(args.states.glob("*.state"))},
              "options": {"stages": stages, "only": args.only, "failed": bool(args.failed), "seeds": args.seeds, "class_runs": args.class_runs}, "stages": {}}
    for stage in stages:
        began = time.monotonic()
        got = getattr(lab, stage)()
        body = {"status": "not run", "why": got, "results": []} if isinstance(got, str) else {
            "status": "empty" if not got else "failed" if any(r["status"] == "failed" for r in got) else "passed", "results": got}
        body["seconds"] = round(time.monotonic() - began)
        report["stages"][stage] = body
        bad = [r for r in body["results"] if r["status"] == "failed"]
        print("%-11s %-8s %d/%d passed, %d s %s" % (stage, body["status"], len(body["results"]) - len(bad), len(body["results"]), body["seconds"], body.get("why", "")), flush=True)
        for r in bad:
            print("    %s: %s" % (r["name"], r["detail"][:160]), flush=True)
        if git("rev-parse", "HEAD") != commit:
            report["clean"] = False
            print("The commit changed during the run", flush=True)
        report["verdict"] = verdict_of(report, args.only or args.failed)
        if args.compare:
            old = json.loads(args.compare.read_text())
            report["compared"] = {"commit": old["commit"], "changes": compare(old, report)}
        (args.out / "report.json").write_text(json.dumps(report, indent=1) + "\n")
        (args.out / "report.md").write_text(markdown(report))
    print("%s: %s" % (report["verdict"], args.out / "report.md"))
    ran = [b["status"] for b in report["stages"].values()]
    return 0 if ran and all(s == "passed" for s in ran) else 1


if __name__ == "__main__":
    sys.exit(main())
