#!/usr/bin/env python3
"""Compare paired ManaBlit harness runs and emit a JSON result."""

import argparse
import json
import re
from pathlib import Path


def compare(native, hybrid):
    logs = [(directory / "run.log").read_text() for directory in (native, hybrid)]
    traces = [re.findall(r"^\[harness\] trace (\d+) (\d+x\d+) ([0-9a-f]+)$", log, re.M)
              for log in logs]
    checkpoints = {path.name for directory in (native, hybrid) for path in directory.iterdir()
                   if path.suffix in {".png", ".wram", ".vram", ".sram", ".raw"}}
    different = sorted(name for name in checkpoints if not
                       ((native / name).is_file() and (hybrid / name).is_file() and
                        (native / name).read_bytes() == (hybrid / name).read_bytes()))
    replacement = re.findall(r"\[manablit\] replacement background passes: (\d+)", logs[1])
    trace_equal = bool(traces[0]) and traces[0] == traces[1]
    return {
        "passed": trace_equal and bool(checkpoints) and not different and bool(replacement),
        "trace_equal": trace_equal,
        "frames": [len(trace) for trace in traces],
        "checkpoints": sorted(checkpoints),
        "different_checkpoints": different,
        "observed_replacement_passes": int(replacement[-1]) if replacement else 0,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("native", type=Path)
    parser.add_argument("hybrid", type=Path)
    args = parser.parse_args()
    result = compare(args.native, args.hybrid)
    print(json.dumps(result, indent=2))
    return 0 if result["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
