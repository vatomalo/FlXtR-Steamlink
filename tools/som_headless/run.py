#!/usr/bin/env python3
"""Run a Secret of Mana Ultimate scenario headless on the real ROM.

Builds a private copy of the AI proxy whose writable paths point into a
throw-away run folder (so the player's settings, saves and the live game's
/tmp command files are never touched), runs tools/som_headless/som_harness.c
with a scenario script, collects the log and screenshots, checks
`#! expect-log REGEX` / `#! expect-no-log REGEX` lines, and removes the run
folder. Nothing is ever installed.

Remote (Steam Link, where the core and ROM live):
    python3 tools/som_headless/run.py --host root@100.124.74.13 \\
        --rom '/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.smc' \\
        --start '/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.srm' \\
        tools/som_headless/scenarios/title_start.txt
Local (needs a libretro SNES core built for this machine):
    FLXTR_AI_BASE_CORE=/path/snes9x2005_plus_libretro.so python3 tools/som_headless/run.py \\
        --rom ~/roms/'Secret of Mana, Turbo.smc' --start - scenario.txt

The ROM and start file are copied into the run folder (a disposable copy);
the originals are only read. Exit status: the harness's (0 pass, 1 an
expectation failed, 2 setup error), 3 timeout, 4 an expect-log failed.
"""
import argparse
import fcntl
import hashlib
import os
from pathlib import Path
import re
import shlex
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import uuid
import zlib

REPO = Path(__file__).resolve().parents[2]
TURBO_NAME = "Secret of Mana, Turbo.smc"          # the proxy enables itself on this name
LIVE_PREFIXES = ("/home/apps/retroarch/cores/experimental/som_", "/tmp/flxtr-")
SDK_CANDIDATES = ("/opt/steamlink-sdk", "/opt/dockers/storage/toolchains/steamlink-sdk")
DEVICE_DATA = ("som_song_names.tsv", "som_ai_rom_patch.txt", "som_cartwheel_frames.bin", "som_heads.bin", "som_hair_bald.bin",
               "som_ai_disciplines")


def rewrite_paths(text, run_dir):
    """Point every writable proxy path at run_dir (no trailing slash)."""
    text = text.replace(LIVE_PREFIXES[0], run_dir + "/som_")
    return text.replace(LIVE_PREFIXES[1], run_dir + "/flxtr-")


def scenario_log_checks(script_text):
    """[(want_present, regex)] from '#! expect-log' and '#! expect-no-log' lines."""
    checks = []
    for line in script_text.splitlines():
        match = re.match(r"#!\s*(expect-log|expect-no-log)\s+(.+)$", line.strip())
        if match:
            checks.append((match.group(1) == "expect-log", re.compile(match.group(2))))
    return checks


def scenario_env(script_text):
    """FLXTR_* settings a scenario needs: '#! env KEY=VALUE' lines (the
    scenario then runs the same alone or in a suite)."""
    out = []
    for line in script_text.splitlines():
        match = re.match(r"#!\s*env\s+(\S+)$", line.strip())
        if match:
            out.append(match.group(1))
    return out


def scenario_markers(script_text):
    """Marker files a scenario needs in its run folder: '#! touch NAME' lines
    (e.g. som_ai_generals_enable). Only plain som_* names."""
    out = []
    for line in script_text.splitlines():
        match = re.match(r"#!\s*touch\s+(som_[A-Za-z0-9_.-]+)$", line.strip())
        if match:
            out.append(match.group(1))
    return out


def scenario_without(script_text):
    """Device data files left out of the run: '#! without NAME' lines (what a
    phone or a PC has that never got them)."""
    return [m.group(1) for m in (re.match(r"#!\s*without\s+(som_[A-Za-z0-9_.-]+)$", line.strip())
                                 for line in script_text.splitlines()) if m]


def check_log(log, checks):
    failures = []
    for want, pattern in checks:
        if bool(pattern.search(log)) != want:
            failures.append(("missing " if want else "unexpected ") + pattern.pattern)
    return failures


def ppm_to_png(source, target, scale=2):
    data = Path(source).read_bytes()
    magic, size, depth, pixels = data.split(b"\n", 3)
    if magic != b"P6" or depth != b"255":
        raise ValueError("not a binary 8-bit PPM")
    width, height = map(int, size.split())
    rows = []
    for y in range(height):
        row = pixels[y * width * 3:(y + 1) * width * 3]
        wide = b"".join(row[x * 3:x * 3 + 3] * scale for x in range(width))
        rows.extend([b"\0" + wide] * scale)

    def chunk(kind, body):
        return (struct.pack(">I", len(body)) + kind + body +
                struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))
    header = struct.pack(">IIBBBBB", width * scale, height * scale, 8, 2, 0, 0, 0)
    Path(target).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                             chunk(b"IDAT", zlib.compress(b"".join(rows), 6)) +
                             chunk(b"IEND", b""))


def compiler(remote):
    if not remote:
        return "cc", "cc"
    sdk = os.environ.get("STEAMLINK_SDK_PATH") or next(
        (c for c in SDK_CANDIDATES if Path(c, "setenv.sh").is_file()), None)
    if not sdk:
        raise SystemExit("Steam Link SDK not found: set STEAMLINK_SDK_PATH")
    prefix = "set +u; . %s/setenv.sh >/dev/null; " % shlex.quote(sdk)
    return prefix + '$CC', prefix + '$CC'


def build(work, run_dir, remote):
    src = work / "src"
    shutil.copytree(REPO / "src", src)
    for path in src.rglob("*"):
        if path.suffix in (".c", ".h"):
            text = path.read_text(errors="surrogateescape")
            fixed = rewrite_paths(text, run_dir)
            if fixed != text:
                path.write_text(fixed, errors="surrogateescape")
    (work / "tools" / "som_headless").mkdir(parents=True)
    shutil.copy(Path(__file__).with_name("som_harness.c"), work / "tools/som_headless/som_harness.c")
    cc_proxy, cc_harness = compiler(remote)
    # SOM_HEADLESS_STATIC_BACKEND: the emulator object scripts/build-som-core.sh
    # made (build/som-core/.work-linux-x86_64/libs9x-backend.a): the scenario then
    # runs the standalone SOM Ultimate core, not the proxy + an external core.
    static = os.environ.get("SOM_HEADLESS_STATIC_BACKEND")
    extra = ""
    if static:
        backend = Path(static).name                      # libs9x-backend.a
        shutil.copy(static, work / backend)
        extra = " -DSOM_STATIC_BACKEND %s -Wl,--version-script=exports.map" % backend
        (work / "exports.map").write_text("{ global: retro_*; flxtr_som_ai_*; local: *; };\n")
    commands = [
        cc_proxy + " " + OPT + ASAN_FLAGS + " -std=c99 -Wall -Wextra -fPIC -shared src/som_ai_proxy.c"
                   " -o som_ai_proxy_test.so" + extra + " -ldl -lm -lpthread",
        cc_harness + " -O1 -std=gnu99 -Wall -o som-harness tools/som_headless/som_harness.c -ldl",
    ]
    for command in commands:
        done = subprocess.run(["bash", "-c", command], cwd=work, capture_output=True, text=True)
        if done.returncode:
            sys.stderr.write(done.stderr)
            raise SystemExit("build failed: " + command.split(";")[-1].strip())


# SOM_HEADLESS_OPT=-O0: a quick compile while writing a scenario. Checks that
# count use the default, which is what the core is shipped with.
OPT = os.environ.get("SOM_HEADLESS_OPT", "-Os")
# SOM_HEADLESS_ASAN=1: build the proxy with the address checker; a write or read
# outside its memory stops the run with the source line (local runs only).
ASAN = os.environ.get("SOM_HEADLESS_ASAN") == "1"
PROFILE = " -g" if os.environ.get("SOM_HEADLESS_KEEP_SO") else ""
ASAN_FLAGS = PROFILE + " -g -fno-omit-frame-pointer -fsanitize=address" if ASAN else PROFILE


def asan_env():
    if not ASAN:
        return ""
    lib = subprocess.run(["cc", "-print-file-name=libasan.so"], capture_output=True, text=True).stdout.strip()
    return "ASAN_OPTIONS=detect_leaks=0 LD_PRELOAD=%s " % shlex.quote(lib)


if not re.fullmatch(r"-O[0-3s]", OPT):
    raise SystemExit("SOM_HEADLESS_OPT: use -O0 .. -O3 or -Os")
RUN_ROOT = "/tmp/som-headless-"
PLACEHOLDER = "QZXJ" * 8                          # same length as a uuid4 hex


def build_cached(work, run_dir):
    """Local builds: compile once per source state with a placeholder run
    folder, then write this run's folder (same length) into a copy. The
    suite's scenarios then share one compile. False when the compiler split
    the placeholder (the caller builds normally)."""
    static = os.environ.get("SOM_HEADLESS_STATIC_BACKEND")
    digest = hashlib.sha256(Path(__file__).read_bytes() + OPT.encode() + ASAN_FLAGS.encode())
    files = sorted(p for p in (REPO / "src").rglob("*") if p.is_file())
    files.append(Path(__file__).with_name("som_harness.c"))
    if static:
        files.append(Path(static))
    for path in files:
        body = path.read_bytes()
        digest.update(b"%s %d\n" % (str(path).encode(), len(body)))
        digest.update(body)
    root = REPO / "build" / "som-headless" / ".build"
    root.mkdir(parents=True, exist_ok=True)
    store = root / digest.hexdigest()[:24]
    names = ("som_ai_proxy_test.so", "som-harness")
    with open(root / "lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        if not store.is_dir():
            with tempfile.TemporaryDirectory(dir=root) as tmp:
                build(Path(tmp), RUN_ROOT + PLACEHOLDER, False)
                ready = Path(tmp) / "ready"
                ready.mkdir()
                for name in names:
                    shutil.copy(Path(tmp) / name, ready / name)
                ready.rename(store)
            old = sorted((d for d in root.iterdir() if re.fullmatch(r"[0-9a-f]{24}", d.name)),
                         key=lambda d: d.stat().st_mtime)
            for stale in old[:-6]:                # sources move on: keep the last few
                shutil.rmtree(stale, ignore_errors=True)
    want = run_dir[len(RUN_ROOT):].encode()
    for name in names:
        body = (store / name).read_bytes()
        if len(want) != len(PLACEHOLDER):
            return False
        body = body.replace(PLACEHOLDER.encode(), want)
        if b"QZXJ" in body or b"JXZQ" in body:
            return False
        (work / name).write_bytes(body)
        (work / name).chmod(0o755)
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scenario", type=Path, nargs="?")
    parser.add_argument("--train-boss", action="store_true", help="reload a boss save and train all three party members")
    parser.add_argument("--rom", required=True, help="ROM path (on --host when remote)")
    parser.add_argument("--start", default="-", help=".srm or save state to copy, or -")
    parser.add_argument("--host", help="ssh target; omit to run locally")
    parser.add_argument("--graphics", choices=("flat", "2.5d"),
                        help="use the FlXtR compositor with optional 2.5D terrain projection")
    parser.add_argument("--out", type=Path, help="where logs and screenshots go")
    parser.add_argument("--timeout", type=int, default=300)
    parser.add_argument("--keep", action="store_true", help="keep the run folder")
    args = parser.parse_args(argv)
    if args.train_boss:
        if args.graphics:
            parser.error("--train-boss runs with video disabled")
        if args.scenario or args.start == "-" or args.start.endswith(".srm"):
            parser.error("--train-boss requires a savestate and no scenario file")
    elif args.scenario is None:
        parser.error("specify a scenario or --train-boss")
    script = "" if args.train_boss else args.scenario.read_text()
    name = "boss-training" if args.train_boss else args.scenario.stem
    if args.out:
        out = args.out
        out.mkdir(parents=True, exist_ok=True)
    else:                        # two runs in the same second must not share a log
        base = REPO / "build" / "som-headless" / (name + time.strftime("-%Y%m%d-%H%M%S"))
        for n in range(1000):
            out = base if not n else base.with_name("%s-%d" % (base.name, n))
            try:
                out.mkdir(parents=True)
                break
            except FileExistsError:
                continue
        else:
            raise SystemExit("no free run folder for " + base.name)
    run_dir = RUN_ROOT + uuid.uuid4().hex
    with tempfile.TemporaryDirectory() as tmp:
        work = Path(tmp)
        if args.host or not build_cached(work, run_dir):
            build(work, run_dir, bool(args.host))
        if os.environ.get("SOM_HEADLESS_KEEP_SO"):      # with its symbols, for profile.py
            shutil.copy(work / "som_ai_proxy_test.so", os.environ["SOM_HEADLESS_KEEP_SO"])
        (work / "scenario.txt").write_text(script)
        start = "-" if args.start == "-" else run_dir + "/start" + (".srm" if args.start.endswith(".srm") else ".state")
        rom = run_dir + "/" + TURBO_NAME
        setup = ["mkdir -p %s" % shlex.quote(run_dir),
                 "cp %s %s" % (shlex.quote(args.rom), shlex.quote(rom))]
        upload_start = bool(args.host) and start != "-" and Path(args.start).is_file()
        if start != "-" and not upload_start:     # a path on the run host
            setup.append("cp %s %s" % (shlex.quote(args.start), shlex.quote(start)))
        if os.environ.get("SOM_HEADLESS_CAMERA_OFF") == "1":   # plain frames for look checks
            setup.append("touch %s/som_ai_camera_off" % shlex.quote(run_dir))
        for marker in scenario_markers(script):
            setup.append("touch %s/%s" % (shlex.quote(run_dir), marker))
        # SOM_HEADLESS_DATA: a folder on the run host with newer copies
        # (e.g. a freshly built frame pack) that win over the installed ones.
        local = os.environ.get("SOM_HEADLESS_DATA")
        for name in [n for n in DEVICE_DATA if n not in scenario_without(script)]:
            live = "/home/apps/retroarch/cores/experimental/" + name
            setup.append("[ ! -f %s ] || cp %s %s/" % (live, live, run_dir))
            if local:
                newer = shlex.quote(os.path.join(local, name))
                setup.append("[ ! -f %s ] || cp %s %s/" % (newer, newer, run_dir))
        base = os.environ.get("SOM_HEADLESS_BASE_CORE")   # a core already on the host
        if args.graphics and not args.host and not base and not os.environ.get("FLXTR_AI_BASE_CORE"):
            local_core = REPO / "build/cores-host/snes9x2005_plus_flxtr_libretro.so"
            if local_core.is_file():
                base = str(local_core)
        graphics_flag = "1" if args.graphics == "2.5d" else "flat"
        run = ("cd %s && " % shlex.quote(run_dir)) + \
              ("FLXTR_AI_BASE_CORE=%s " % shlex.quote(base) if base else "") + \
              ("SOM_HARNESS_REALTIME=%d " % int(os.environ["SOM_HARNESS_REALTIME"]) if os.environ.get("SOM_HARNESS_REALTIME") else "") + \
              "FLXTR_SOM_PLACE_PATIENCE=600000 FLXTR_SOM_PLACE_WAIT=1 " + \
              ("FLXTR_SOM_NO_DEPTH=1 " if os.environ.get("SOM_HEADLESS_NO_DEPTH") == "1" else "") + \
              "".join("%s " % shlex.quote(kv) for kv in
                      os.environ.get("SOM_HEADLESS_ENV", "").split() + scenario_env(script)
                      if re.match(r"^FLXTR_[A-Z0-9_]+=[A-Za-z0-9_./-]*$", kv)) + \
              ("FLXTR_SOM_GRAPHICS=%s " % graphics_flag if args.graphics else "") + \
              ("FLXTR_SOM_AI_DIRECT=${SOM_HEADLESS_DIRECT:-1} FLXTR_SOM_AUTO_STATE=0 FLXTR_SOM_TEST_COMMANDS=1 " + asan_env() + "./som-harness "
               "./som_ai_proxy_test.so %s %s %s %s") % (
                   shlex.quote(rom), shlex.quote(start),
                   "--train-boss" if args.train_boss else "scenario.txt", shlex.quote(run_dir))
        cleanup = "rm -rf %s" % shlex.quote(run_dir)

        def shell(command, **kw):
            if args.host:
                return subprocess.run(["ssh", "-o", "BatchMode=yes", args.host, command], **kw)
            return subprocess.run(["sh", "-c", command], **kw)
        try:
            if shell(" && ".join(setup)).returncode:
                raise SystemExit("could not prepare the run folder (ROM/start path?)")
            if upload_start:                          # a local fixture, sent over
                with open(args.start, "rb") as data:
                    subprocess.run(["ssh", "-o", "BatchMode=yes", args.host,
                                    "cat > %s" % shlex.quote(start)], stdin=data, check=True)
            for name in ("som-harness", "som_ai_proxy_test.so", "scenario.txt"):
                if args.host:
                    with open(work / name, "rb") as data:
                        subprocess.run(["ssh", "-o", "BatchMode=yes", args.host,
                                        "cat > %s/%s && chmod 755 %s/%s" % (run_dir, name, run_dir, name)],
                                       stdin=data, check=True)
                else:
                    shutil.copy(work / name, Path(run_dir) / name)
            log_path = out / "run.log"
            with log_path.open("wb") as stream:
                try:
                    done = shell(run, stdout=stream, stderr=subprocess.STDOUT, timeout=args.timeout)
                    code = done.returncode
                except subprocess.TimeoutExpired:
                    code = 3
                    stream.write(f"\n[runner] TIMEOUT after {args.timeout} s\n".encode())
            log = log_path.read_text(errors="replace")
            if args.graphics and code == 0 and f"[som-ai] graphics enabled ({args.graphics})" not in log:
                print("requested graphics mode could not start, see", log_path, file=sys.stderr)
                code = 2
            saves = re.findall(r"\[harness\] save (\S+) \d+ bytes serialize 1", log)
            saves += re.findall(r"\[harness\] dump (\S+) \d+ bytes", log)
            saves += re.findall(r"\[harness\] snapshot (\S+) \d+ bytes serialize 1", log)
            for saved in saves:
                remote_path = saved if saved.startswith("/") else run_dir + "/" + saved
                with open(out / Path(saved).name, "wb") as sink:      # states stay outside Git
                    if args.host:
                        subprocess.run(["ssh", "-o", "BatchMode=yes", args.host,
                                        "cat %s" % shlex.quote(remote_path)], stdout=sink, check=True)
                    else:
                        sink.write(Path(remote_path).read_bytes())
            shots = [m.group(1) for m in re.finditer(r"\[harness\] shot (\S+\.ppm)", log)]
            for remote_path in shots:
                local = out / Path(remote_path).name
                if args.host:
                    with open(local, "wb") as sink:
                        subprocess.run(["ssh", "-o", "BatchMode=yes", args.host,
                                        "cat %s" % shlex.quote(remote_path)], stdout=sink, check=True)
                else:
                    shutil.copy(remote_path, local)
                ppm_to_png(local, local.with_suffix(".png"))
                local.unlink()
        finally:
            if not args.keep:
                shell(cleanup)
    failures = check_log(log, scenario_log_checks(script))
    for line in log.splitlines():
        if "FAIL" in line or "TIMEOUT" in line or line.startswith("[training]"):
            print(line)
    for failure in failures:
        print("[runner] FAIL log check:", failure)
    if code == 0 and failures:
        code = 4
    print("[runner] %s: exit %d, output in %s" % (name, code, out))
    return code


if __name__ == "__main__":
    sys.exit(main())
