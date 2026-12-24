#!/usr/bin/env python3
"""Controlled, repeatable real-ROM Arena trials; no model in the core.

basic-healed reproduces the historic B-only, healed tests. basic removes the
forced HP restoration. tactical uses class-aware ordinary pad inputs and
finite resources. tactical-healed isolates techniques from survival. A loss
is a valid observation; an aborted match, wrong biome or invalid trace is not.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import statistics
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from som_combat_review import CLASSES, aggregate, qwen_review  # noqa: E402

PROFILES = {"basic-healed": ("hands", 4), "basic": ("hands_live", 5),
            "tactical": ("tactics", 6), "tactical-healed": ("tactics_healed", 7)}
LANDS = ("forest", "jungle", "snow", "desert", "swamp", "mountain", "volcanic",
         "coastal", "ruins", "imperial", "blossom", "cavern", "springs", "icecave",
         "temple", "castle", "subway", "fortress", "ship")
SCENARIO = """#! start map52.state
cmd camera_off
cmd class_{cls}
cmd test_level_{cls}_{level}
{resources}cmd combat_trace 1
cmd lists_pilot {pilot} 1
frames {wait}
cmd lists duel {foe} {land}
until u16 00DC == 503 12000
until u16 00DC == 52 {limit}
frames 30
"""
SETTLED = re.compile(r"LISTS match (\d+) settled: (\w+), .*dealt (\d+), taken (\d+), (\d+) frames")
LAB_ROUND = re.compile(r"LISTS LAB land (\w+) seed (\d+) pilot (\d+) class (\d+) level (\d+) hp (\d+)/(\d+) mp (\d+)/(\d+)")
SCHEMA = 2


def file_digest(path):
    h = hashlib.sha256()
    with Path(path).open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def scenario(args, cls, run):
    # These setup writes are deliberately finite, matching the mage_mp
    # scenario. No replenishment is added to the tactical/live profiles.
    resources = (f"poke E187 {args.mp}\npoke E186 {args.mp}\n"
                 if args.mp is not None else "")
    return SCENARIO.format(cls=cls, level=args.level, wait=30 + 37 * run,
                           foe=args.foe, land=args.land, limit=args.limit,
                           resources=resources, pilot=PROFILES[args.profile][0])


def config(args):
    return {"profile": args.profile, "foe": args.foe, "land": args.land,
            "level": args.level, "starting_mp_override": args.mp, "runs": args.runs,
            "limit_frames": args.limit, "harness_timeout_seconds": args.timeout,
            "start_state_sha256": file_digest(args.states / "map52.state"),
            "rom_sha256": file_digest(args.rom),
            "standalone": bool(os.environ.get("SOM_HEADLESS_STATIC_BACKEND")),
            "frame_time_basis": "60 native frames per game-second; not real-time FPS"}


def require_comparable(previous, current):
    if not isinstance(previous, dict) or previous.get("schema") != SCHEMA or not isinstance(previous.get("configuration"), dict):
        raise ValueError("legacy or unversioned lab baseline; rerun it with this harness")
    old = previous["configuration"]
    mismatches = [key for key in current if old.get(key) != current[key] or key not in old]
    if mismatches:
        raise ValueError("incomparable baseline: " + ", ".join(mismatches))


def parse_match(text, cls, profile, land, returncode, level=None, mp=None):
    """Strict match identity: do not compare a fallback land or partial run."""
    if returncode:
        return None, "harness_failure"
    hits = SETTLED.findall(text)
    if len(hits) != 1:
        return None, "missing_or_multiple_settlements"
    rounds = LAB_ROUND.findall(text)
    if not rounds:
        return None, "missing_lab_round_identity"
    if any(r[0] != land for r in rounds):
        return None, "wrong_biome"
    if any(int(r[2]) != PROFILES[profile][1] or int(r[3]) != cls for r in rounds):
        return None, "wrong_pilot_or_class"
    if level is not None and int(rounds[0][4]) != level:
        return None, "wrong_starting_class_level"
    if mp is not None and (int(rounds[0][7]) != mp or int(rounds[0][8]) != mp):
        return None, "wrong_starting_mp"
    match, outcome, dealt, taken, frames = hits[0]
    if outcome not in ("won", "lost", "draw") or int(frames) <= 0:
        return None, "invalid_settlement"
    dealt, taken, frames = int(dealt), int(taken), int(frames)
    return {"match": int(match), "outcome": outcome, "won": outcome == "won",
            "frames": frames, "dealt": dealt, "taken": taken,
            "dps": round(60 * dealt / frames, 1), "round_seeds": [int(r[1]) for r in rounds],
            "round_start": [{"level": int(r[4]), "hp": int(r[5]), "max_hp": int(r[6]),
                             "mp": int(r[7]), "max_mp": int(r[8])} for r in rounds]}, None


def one(args, cls, run):
    name = f"class{cls:02d}_run{run}"
    script = args.out / f"{name}.txt"
    script.write_text(scenario(args, cls, run), encoding="utf-8")
    out = args.out / name
    env = dict(os.environ)
    env.setdefault("FLXTR_AI_BASE_CORE", str(args.states / "snes9x2005_plus_x86_libretro.so"))
    env.setdefault("SOM_HEADLESS_DATA", str(args.states / "data"))
    log = out / "run.log"
    try:
        done = subprocess.run([sys.executable, str(HERE / "run.py"), "--rom", str(args.rom),
                              "--start", str(args.states / "map52.state"), "--out", str(out),
                              "--timeout", str(args.timeout), str(script)], env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                              encoding="utf-8", errors="replace", timeout=args.timeout + 90, check=False)
    except (subprocess.TimeoutExpired, OSError) as error:
        return cls, run, {"status": "timeout_or_spawn_failure", "detail": str(error)[:240]}
    transcript = log.read_text(encoding="utf-8", errors="replace") if log.is_file() else ""
    result, failure = parse_match(transcript, cls, args.profile, args.land, done.returncode, args.level, args.mp)
    if failure:
        why = [line for line in (done.stdout + transcript).splitlines() if "FAIL" in line or "rror" in line]
        return cls, run, {"status": failure, "detail": (why[-1] if why else "")[:240]}
    metrics = aggregate([log], "headless")
    if not metrics["quality"].get("records") or any(metrics["quality"].get(k) for k in
            ("invalid_records", "duplicate_events", "missing_event_sequences")):
        return cls, run, {"status": "invalid_telemetry"}
    mine = metrics["classes"].get(CLASSES[cls], {})
    if not mine:
        return cls, run, {"status": "missing_class_telemetry"}
    handlers = [r for r in metrics["skill_handlers"] if r["class"] == CLASSES[cls] and r["slot"] == "p1_slot"]
    result.update({"status": "valid", "attacks": mine.get("attack_starts", 0),
                   "conversion": mine.get("weapon_damage_conversion_percent"),
                   "hold": mine.get("attack_hold_frames_median"),
                   "unable": mine.get("unable_to_act_percent"),
                   "requests": sum(r["requests"] for r in handlers),
                   "accepted": sum(r["accepted"] for r in handlers),
                   "telemetry_quality": metrics["quality"]})
    return cls, run, result


def summarize(records):
    done = [r for r in records if r["status"] == "valid"]
    row = {"finished": len(done), "runs": len(records), "won": sum(r["won"] for r in done),
           "outcomes": {outcome: sum(r["outcome"] == outcome for r in done)
                        for outcome in ("won", "lost", "draw")},
           "failed": {reason: sum(r["status"] == reason for r in records)
                      for reason in sorted({r["status"] for r in records} - {"valid"})}}
    for key in ("frames", "dps", "taken", "attacks", "conversion", "hold", "unable", "requests", "accepted"):
        values = [r[key] for r in done if r[key] is not None]
        row[key] = round(statistics.median(values), 1) if values else None
        row[key + "_range"] = [min(values), max(values)] if values else None
    return row


def write_json(path, data):
    tmp = path.with_suffix(".tmp")
    tmp.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    tmp.replace(path)


def commit_id():
    try:
        r = subprocess.run(["git", "-C", str(HERE), "rev-parse", "HEAD"], capture_output=True,
                           text=True, timeout=5, check=False)
        return r.stdout.strip() if r.returncode == 0 else None
    except (OSError, subprocess.TimeoutExpired):
        return None


def review(args, metadata, table, log_paths):
    if not log_paths:
        print("No valid runs to review", file=sys.stderr)
        return False
    metrics = aggregate(log_paths, "headless")
    metrics["lab_summary"] = {"configuration": {k: v for k, v in metadata.items() if not k.endswith("sha256")},
                              "classes": table,
                              "warning": "Controlled scripted pilot, not skilled human play. Invalid trials excluded. "
                                         "Healed profiles are not survival benchmarks. No causal skill-to-damage join."}
    write_json(args.out / "metrics.json", metrics)
    if args.qwen:
        try:
            report = qwen_review(metrics, args.model, args.qwen_timeout)
        except (OSError, ValueError) as error:
            print(f"Qwen unavailable: {error}; deterministic metrics retained", file=sys.stderr)
            return False
        (args.out / "qwen-review.md").write_text(
            "# Class laboratory — offline Qwen hypotheses\n\n"
            f"Model: {args.model}\n\n"
            "Verify against lab.json and metrics.json. This is a scripted test, not human class balance.\n\n"
            + report + "\n", encoding="utf-8")
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--rom", type=Path, required=True)
    ap.add_argument("--out", type=Path, required=True)
    ap.add_argument("--states", type=Path, default=Path.home() / "data/som-headless-states")
    ap.add_argument("-j", type=int, default=4)
    ap.add_argument("--runs", type=int, default=3)
    ap.add_argument("--foe", type=int, default=7)
    ap.add_argument("--land", choices=LANDS, default="springs")
    ap.add_argument("--level", type=int, default=10)
    ap.add_argument("--mp", type=int, help="optional finite starting and maximum MP, identical across all trials")
    ap.add_argument("--profile", choices=PROFILES, default="tactical")
    ap.add_argument("--limit", type=int, default=40000, help="match plus return frame budget")
    ap.add_argument("--timeout", type=int, default=300, help="per-run harness timeout (seconds)")
    ap.add_argument("--classes", default=",".join(map(str, range(16))))
    ap.add_argument("--baseline", type=Path)
    ap.add_argument("--qwen", action="store_true", help="also run local Ollama; never required by the core")
    ap.add_argument("--model", default="qwen3.5:4b")
    ap.add_argument("--qwen-timeout", type=int, default=240)
    args = ap.parse_args()
    try:
        classes = [int(c) for c in args.classes.split(",")]
        if not classes or len(set(classes)) != len(classes) or not all(0 <= c < len(CLASSES) for c in classes):
            raise ValueError("classes must be unique IDs 0 to 15")
        if not (1 <= args.j <= 32 and 1 <= args.runs <= 100 and 0 <= args.foe < 24
                and 1 <= args.level <= 100 and args.limit > 0 and args.timeout > 0
                and args.qwen_timeout > 0 and (args.mp is None or 0 <= args.mp <= 99)):
            raise ValueError("invalid trial parameters")
        args.rom, args.states, args.out = args.rom.resolve(), args.states.resolve(), args.out.resolve()
        metadata = config(args)
        previous = json.loads(args.baseline.read_text(encoding="utf-8")) if args.baseline else None
        if previous is not None:
            require_comparable(previous, metadata)
        args.out.mkdir(parents=True, exist_ok=True)
        if any(args.out.iterdir()):
            raise ValueError("output directory is not empty; choose a new directory to avoid stale logs")
    except (OSError, ValueError) as error:
        ap.error(str(error))
    write_json(args.out / "configuration.json", {"schema": SCHEMA, "configuration": metadata, "commit": commit_id()})
    jobs = [(c, r) for c in classes for r in range(args.runs)]
    records = {c: [] for c in classes}
    valid_logs = []
    with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
        for cls, run, got in pool.map(lambda j: one(args, *j), jobs):
            got["run"] = run
            records[cls].append(got)
            if got["status"] == "valid":
                valid_logs.append(args.out / f"class{cls:02d}_run{run}" / "run.log")
            else:
                print(f"class{cls:02d}_run{run}: {got['status']}", file=sys.stderr)
    table = {CLASSES[c]: summarize(got) for c, got in sorted(records.items())}
    write_json(args.out / "lab.json", {"schema": SCHEMA, "configuration": metadata, "commit": commit_id(),
               "classes": table, "trials": {CLASSES[c]: got for c, got in records.items()}})
    print(f"{'class':22} {'done':>5} {'wins':>5} {'dps':>7} {'taken':>7} {'accepted':>8}")
    for cls, r in table.items():
        old = previous.get("classes", {}).get(cls, {}) if previous else {}
        comparable = r["finished"] == r["runs"] and old.get("finished") == old.get("runs")
        was = old.get("dps") if old and comparable else None
        def show(key):
            return r[key] if r[key] is not None else "-"
        print(f"{cls:22} {r['finished']}/{r['runs']:<3} {r['won']:>5} {show('dps'):>7} {show('taken'):>7} {show('accepted'):>8}"
              + (f"   was {was}" if was is not None else ""))
    ok = review(args, metadata, table, valid_logs)
    return 0 if ok and all(r["finished"] == r["runs"] for r in table.values()) else 1


if __name__ == "__main__":
    raise SystemExit(main())
