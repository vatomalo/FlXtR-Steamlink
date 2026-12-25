#!/usr/bin/env python3
"""Names the samples of a scenario's `prof N` lines.

    SOM_HEADLESS_KEEP_SO=build/p.so python3 tools/som_headless/run.py ... scenario.txt
    python3 tools/som_headless/profile.py build/p.so OUT/run.log [--top 40] [--addr2line arm-...-addr2line]

One table per `prof`: share of the samples, milliseconds a frame, function
(inlined functions by their own name, and the function they sit in).
"""
import argparse, collections, re, subprocess

a = argparse.ArgumentParser(); a.add_argument("so"); a.add_argument("log"); a.add_argument("--top", type=int, default=40)
a.add_argument("--addr2line", default="addr2line"); a = a.parse_args()
runs = []
for line in open(a.log, errors="replace"):
    m = re.match(r"\[harness\] prof (\d+) samples in (\d+) frames", line)
    if m: runs.append([int(m[2]), []])
    elif line.startswith("P ") and runs and len(line.split()) == 5: runs[-1][1].append(line.split()[1:])
    m = re.match(r"\[harness\] bench \d+ frames [\d.]+ ms: ([\d.]+)", line)
    if m and runs and len(runs[-1]) == 2: runs[-1].append(float(m[1]))
want = sorted({p[1] for r in runs for p in r[1] if "proxy_test" in p[0]} | {p[3] for r in runs for p in r[1] if "proxy_test" in p[2]})
text = subprocess.run([a.addr2line, "-e", a.so, "-f", "-i", "-a"], input="\n".join(want), capture_output=True, text=True).stdout.splitlines()
name, at, k = {}, None, 0
for line in text:
    if re.match(r"0x[0-9a-f]+$", line): at = "%x" % int(line, 16); name[at] = []; k = 0
    else:
        if k % 2 == 0: name[at].append(line)
        k += 1
for i, r in enumerate(runs):
    inner, outer = collections.Counter(), collections.Counter(); n = len(r[1])
    for lib, pc, lib2, lr in r[1]:
        f = name.get(pc, ["?"]) if "proxy_test" in lib else [lib + (" < " + name.get(lr, ["?"])[-1] if "proxy_test" in lib2 else "")]
        inner[f[0]] += 1; outer[f[-1]] += 1
    ms = r[2] if len(r) > 2 else 0
    print("== run %d: %d frames, %d samples, %.2f ms a frame" % (i + 1, r[0], n, ms))
    rows = list(zip(outer.most_common(a.top), inner.most_common(a.top)))
    for (o, c), (f, d) in rows: print("%5.1f%% %6.2f  %-44s | %5.1f%% %6.2f  %s" % (100 * c / n, ms * c / n, o[:44], 100 * d / n, ms * d / n, f[:60]))
