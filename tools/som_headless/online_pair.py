#!/usr/bin/env python3
"""Two whole games playing together: host and guest, each in its own harness,
directly and through the real relay (tools/som_relay.py). About 25 seconds.

    python3 tools/som_headless/online_pair.py --rom ROM --states DIR --out DIR
"""
import argparse
import os
from pathlib import Path
import re
import socket
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
HOST = """cmd camera_off
cmd class_0
cmd ally_class_1_2
monster 0 -200 -200
frames 20
cmd online_{how}
until u8 00DA == 2 3000
expect u8 00DA == 2
frames 240
shot host
frames 260
"""
GUEST = """cmd camera_off
frames 5
cmd online_{how}
frames 150
hold START 2
frames 200
hold DOWN 2
frames 3
hold DOWN,X 2
frames 40
shot seen
frames 60
hold L3,R3 40
frames 60
expect u8 007D == 0
shot own
hold RIGHT 20
frames 60
shot after
"""


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def play(a, name, state, script, port):
    out = a.out / name
    out.mkdir(parents=True, exist_ok=True)
    for old in ("run.log", "out.txt"):                    # not the last run's room code
        (out / old).unlink(missing_ok=True)
    (out / "scenario.txt").write_text(script)
    env = dict(os.environ, SOM_HARNESS_REALTIME="1", SOM_HEADLESS_ENV=f"FLXTR_SOM_ONLINE_PORT={port}",
               SOM_HEADLESS_DATA=str(a.states / "data"))
    log = (out / "out.txt").open("w")
    return subprocess.Popen([sys.executable, str(HERE / "run.py"), "--rom", a.rom, "--start", str(a.states / state),
                             "--out", str(out), str(out / "scenario.txt")], stdout=log, stderr=log, env=env)


def text(a, name):
    return "".join(p.read_text(errors="replace") for p in (a.out / name).glob("*.*") if p.suffix in (".log", ".txt") and p.name != "scenario.txt")


def wait_for(a, name, pattern, game, seconds=60):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        found = re.search(pattern, text(a, name))
        if found:
            return found
        if game.poll() is not None:
            break
        time.sleep(.1)
    raise SystemExit(f"{name}: never saw {pattern}\n" + text(a, name)[-1500:])


def pair(a, way):
    port, games = free_port(), []
    relay = None
    try:
        at = a.server if way == "server" else f"127.0.0.1:{port}"
        if way == "relay":
            relay = subprocess.Popen([sys.executable, str(HERE.parent / "som_relay.py"), "--listen", "127.0.0.1", "--port", str(port)])
            time.sleep(.5)
        how = "host" if way == "direct" else f"room_{at}"
        host = play(a, way + "-host", "party_field.state", HOST.format(how=how), port)
        games.append(host)
        if way != "direct":
            room = wait_for(a, way + "-host", r"ONLINE room ([A-Z]{6})", host).group(1)
            how = f"enter_{at}_{room}"
        else:
            wait_for(a, way + "-host", r"ONLINE waiting on port", host)
            how = "join_127.0.0.1"
        guest = play(a, way + "-guest", "rabites.state", GUEST.format(how=how), port)
        games.append(guest)
        codes = [g.wait(100) for g in games]
        h, g = text(a, way + "-host"), text(a, way + "-guest")
        wrong = [f"exit {codes}"] if any(codes) else []
        for who, said, pattern in (("host", h, r"ONLINE playing together \(host"), ("guest", g, r"ONLINE playing together \(guest"),
                                   ("host", h, r"DARKNESS cast by hero 1"), ("host", h, r"ONLINE over: The other one left"),
                                   ("guest", g, r"ONLINE over: stopped; [1-9]\d+ pictures")):
            if not re.search(pattern, said):
                wrong.append(f"{who}: no {pattern}")
        for line in re.findall(r"ONLINE over.*", h + g):
            print(f"  {way}: {line}")
        print(f"{'FAIL' if wrong else 'ok'} {way} {'; '.join(wrong)}")
        return not wrong
    finally:
        for p in games + [relay]:
            if p and p.poll() is None:
                p.terminate()
                p.wait()


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--rom", required=True)
    p.add_argument("--states", type=Path, required=True)
    p.add_argument("--out", type=Path, required=True)
    p.add_argument("--server", help="IP:PORT of a relay that runs elsewhere, tried instead of the two ways here")
    p.add_argument("--way", choices=("direct", "relay"), action="append")
    a = p.parse_args()
    return 0 if all([pair(a, way) for way in a.way or (("server",) if a.server else ("direct", "relay"))]) else 1


if __name__ == "__main__":
    sys.exit(main())
