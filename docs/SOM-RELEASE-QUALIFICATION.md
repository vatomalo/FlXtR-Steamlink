# SOM Ultimate: how a release is qualified

One command runs everything that can be tested without a person or a device:

```sh
bash scripts/build-som-core.sh linux-x86_64          # the standalone core's emulator part
python3 tools/som_headless/qualify.py --rom "$ROM"   # all stages, one report
```

It needs the supported ROM and the start states (`--states`, default
`~/data/som-headless-states`; both stay outside Git).

| Stage | What | Real pad input |
| --- | --- | --- |
| `unit` | every `make test-som-*` target of the CI list | - |
| `python` | bridge, planner, harness, core updater, Android version and publishing | - |
| `proxy` | every scenario, core beside a separate emulator core | yes; some scenarios also use test commands to set a scene |
| `standalone` | the same scenarios on the core that is shipped | same |
| `asan` | save states, modes, social games under the address checker | same |
| `places` | 1,000 seeds of every land, for exploring and for people: arrival, reach, residents, edges, the same place again | - |
| `long` | 108 visits to nine modes, 60 save/load turns inside a game, 40 cancelled places, two soaks of two game hours each; memory at every turn | yes |
| `classes` | `class_lab.py`: all sixteen classes, tactical test player on the pad | yes |

- Parts can run side by side and be joined: `--stages proxy --out a`,
  `--stages standalone --out b`, then `--merge a/report.json b/report.json --out all`.
  Parts of different commits, ROMs or states are refused.
- `--only REGEX`, `--failed old/report.json`, `--compare old/report.json`.
- `report.json` / `report.md` name the commit, whether the tree was clean, compiler,
  ROM and state hashes, and for each failure the reason, the log and the command
  that repeats it. A failed scenario keeps its pictures and dumps.
- A stage that did not run is **not run**, and the verdict **incomplete**: never a pass.
- `passed` needs every stage, a clean tree and no filter.

Scenario runs are repeatable: seeds are fixed, and since 2026-12-25 a test run waits
for its generated place (`FLXTR_SOM_PLACE_WAIT=1`) instead of racing the machine.

What it cannot say: frame rate on a device, how it looks on a television, how it
feels, whether a person understands it. Host timings are never device timings.
Those stay open in `docs/SOM-RELEASE-STATUS.md` until somebody has done them.

`python3 tools/som_package_check.py ROM PACKAGE...` says whether a package holds any game data.

## By hand, before a release

| Check | How |
| --- | --- |
| Steam Link frame time | game closed, `bench_field`, `bench_world`, `bench_expedition` with `run.py --host`; then an hour of play with the performance log |
| Campaign | play from the opening to the Water Palace on a new save, one later save to its next boss. The scenarios `campaign_*` name their start states and what they prove; the way between them is not proven |
| Each side game | enter, finish, once more, leave with START, on the device |
| Update and back | ROM SETTINGS: update, start, previous core, start |
| Two and three pads | join, leave, one hero falls and is revived |
