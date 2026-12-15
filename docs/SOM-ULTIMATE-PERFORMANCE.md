# SOM Ultimate: performance

Every number here is a measurement, with its date and source. Where nothing
was measured, the cell says so. The target hardware is the Steam Link:
- one Cortex-A9 core does the work;
- the GPU is a Vivante GC1000;
- the budget is 16.7 ms per frame at 60 FPS.

## 1. Where a Link frame goes

| part | cost | measured | source |
| --- | --- | --- | --- |
| Core emulation, field | 8-10 ms | 2026-11-15 | `SOM-ARM-PERFORMANCE-RESULTS.md` |
| Core emulation, combat | up to 14.7 ms mean | 2026-11-15 | same, run F |
| Core drawing share | 19.2-21.1 ms/frame with drawing against 8.5-10.7 without (field scene) | 2026-12-11 | render-engine bench |
| RetroArch video hand-off | 6-7 ms | 2026-11-15 | same |
| Sound effects (SNES DSP) | 0.9-1.0 ms | 2026-12-11 | fx/mute pairs, nice -10 |
| Proxy's own work | 0.7 ms mean (not broken down) | 2026-11-15 | proxy timing |
| World objects, 16 drawn | 0.14 ms (0.25-0.31 ms HD worst) | 2026-12 | `SOM-WORLD-OBJECTS.md` |
| Lighting fast pass | 0.9 ms | 2026-12-01 | lighting work |

**Live result:** 48.6 FPS with the proxy's own audio (2026-12-11). Flat
render was 45.6 FPS against 39 with 2.5D, so 2.5D is off by default. The
CPU was 96.5 % busy at 45 FPS. **The Link has no headroom.** Every new
per-frame system must name its cost.

## 2. Budgets for new systems

| kind | budget on the A9 | rule |
| --- | --- | --- |
| Per-frame system | ≤ 0.2 ms mean, ≤ 0.5 ms worst | measure on the Link (game closed: `som-link-busy`) or say "unmeasured" |
| Periodic (map entry, every N frames) | ≤ 2 ms per run | spread or cache |
| Background (threads) | nice 19, cancellable | must never block a frame |
| Memory | ≤ 1 MiB per new system unless argued | no allocation in frame paths |
| Files | never in a frame path except atomic writes at events (load, map change, exit) | |

## 3. Measured costs of the generated region

| what | x86 | Link A9 | when |
| --- | --- | --- | --- |
| One room, generated | 60-90 ms (worst 92) | 1.16 s mean, 1.5-1.85 s worst (game closed) | 2026-12-14 |
| One room, while playing (worker, nice 19) | — | 56 s (live log) | 2026-12-15 |
| Model build | 1.7 ms | 45 ms | 2026-12-14 |
| Live trip install | a few KB copied | not measured | — |
| Save-state section | 256 bytes, no generation when the trip is installed | rebuild from cache: not measured on the Link | 2026-12-15 |

The 56 s figure means a new trip is usually not ready by the next entry
while playing. The rule "a trip not ready is played again" covers that.

## 4. Not yet measured (to do, game closed)

- Frame-time percentiles with all default systems on, after Waves A-F, the
  generals and population (the last full table is from 2026-11-15).
- The proxy's 0.7 ms split by system (`som_perf.h` phases).
- Save and load time of a full state with all sections.
- The cost of reinstalling a trip from the cache on a state load.
- Android, Windows, Linux and Steam Deck: no measurements in this repo.

## 5. How to measure

- **Link:** only with the game closed. Use `scripts/deploy-som-arm-performance.sh`
  and the perf marker (`SOM-ARM-DEPLOYMENT.md`), and the benchmark
  scenarios `S:bench*` on the device harness.
- **x86:** `tools/som_headless/suite.py` timing lines. These are only for
  relative comparison, never for Link claims.
