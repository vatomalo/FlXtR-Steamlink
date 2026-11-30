# SoM Ultimate Phase D baseline and source audit

Source reference: `origin/main` at `e7d6c76502f4af163d1d53e1bace935e571658e5`.
The live proxy and local checkout were independently identified. The live proxy
SHA-256 was `43952bd11fc59d1f78d0087de4750ce9722838341079334a97105a5d0a946005`.
RetroArch mapped `snes9x2005_plus_flxtr_libretro.so` from its experimental core
directory. The reference Turbo ROM on SkyLoft has SHA-256
`455e90a2c37534630d90eff7ad7abce8f9346d63280ef2c70ec9aa829f4041f4`.
The live ROM hash and deployed backend hash are still unverified.

## Native rendering and composition

- `scripts/build-cores.sh` pins Snes9x2005 at
  `a79dfe9047e7fec58808aefe48ad2bf499c7af11` and applies the FlXtR patches in
  filename order. The music/voices patch adds backend audio control. The
  priority patch exports the renderer-owned `GFX.ZBuffer` and pitch. The
  sprite-atlas patch inserts a lookup in `DrawOBJS` and substitution into
  the indexed tile path. Subsequent patches add native skin, base-model,
  matte, hair and skull handling.
- `source/gfx.c` uses scanline state to draw sprites and BGs into native
  main/sub buffers. `source/tile.c` converts planar tiles into indexed
  pixels for the emulator's tile cache. Work through these paths before
  color math for actor composition. The exported depth plane gives final
  priority values without identifying which tilemap entry produced a pixel.
- `flxtr_obj_lookup` currently receives OBJ name, palette and tile.
  `som_sprite_atlas.h` reads indexed SAT1 records keyed by pose and tile
  and builds a 512-entry pointer lookup on pose changes. Per-file record
  limits bound allocations. Global budgeting, sharing and cache metrics
  are unverified. Palette-based actor selection requires tracing against
  all three actor states and native OAM before it can serve as ownership.
- `som_armour.h` and Bunshin art also use proxy drawing paths.
  `som_depth_mask.h` compares changed pixels with core output and restores
  pixels above the estimated actor depth from OAM. This cannot establish
  which parts of an actor are submerged.
- `som_camera.h` reconstructs regions under text before scaling and restores
  saved pixels afterward. Preserve the current path during development until
  tile provenance can identify UI through opening, reveal, closing and ring
  menu transitions. BG membership alone cannot establish UI provenance.
- The source has an animated lock-on reticle. The Analyzer icon's runtime
  palette, tile indices and animation mapping remain unresolved.

## World and story systems

- `som_bunshin.h` on the source reference has terrain and connected-corridor
  checks for clone placement and movement. Kawarimi uses landing checks.
  Review these alongside the Mentalist and Python navigation paths before
  introducing a shared collision contract. Partial collision and story-driven
  tile changes need native fixtures.
- `tools/som_world_grid.py` already reads ROM transition records and
  supplements them with observed exits. Its placement and distance estimates
  are useful for strategy. Route execution still needs source trigger,
  destination, direction and gate evidence per connection.
- `tools/som_dialogue.py` already decodes supported glyphs from the expanded
  line buffer at WRAM `7E:A1A4` for recognized NPC events. Local
  `som-decomp/docs/text.md` associates the buffer with the native glyph
  write at `C0:17CE` in its reference. The address has not been verified by
  tracing Turbo. The Python reader rejects unknown glyphs and requires
  interaction context. Choice metadata, event offsets and substitutions
  still need verified capture.
- The existing Python planner, NPC knowledge and schedules, C world character
  records and general/Nemesis behavior are integration points. The optional
  Qwen support can remain separate from authoritative objective completion.
  Discipline, equipment and perk calculations already have independent
  runtime entry points. Map their state inputs before caching derived stats.
- `retro_unserialize` supports proxy-wrapped and core-only states. Any new
  timeline state needs an explicit restore or revalidation path for both,
  including proxy undo. Geometry and decoded templates should be keyed to
  ROM identity.

## Steam Link preliminary sample

The installed session was already running. Its scene and controller mode
were unverified. The sample on 2026-11-30 UTC covered 34.6 seconds including
sampler overhead.

| Metric | Observed |
| --- | ---: |
| WRAM tick / proxy FPS | 45.76 / 45.78 |
| Slowest proxy window / nominal core FPS | 45.34 / 59.923 |
| Frame interval P50 / P95 / P99 | 20.75 / 32.62 / 39.25 ms |
| Proxy retro_run mean / P99 elapsed | 21.22 / 39.00 ms |
| Core / video callback / audio callback mean elapsed | 13.29 / 4.49 / 0.41 ms |
| RetroArch CPU share / system idle | 61.5% / 2.8% |
| RetroArch RSS / process-lifetime peak RSS (separate snapshot) | 36,476 / 38,652 KiB |
| Late frames / longest streak in sampled proxy windows | 292 / 17 |
| Music ring short frames in sampled windows | 0 |

The percentile columns are the median of window P50s and P95s and the highest
window P99. Callback times are elapsed times. Music ring shortfall does not
measure frontend audio underruns. Frame copies, full-frame passes,
per-feature composition, scaling and navigation costs and cache hit rates
were unavailable in this capture.

Raw captures and summaries are in `artifacts/som-perf/phase-d-installed-adhoc-*`.
A third capture verified the new RSS sampler at 36,476 KiB on both endpoints
and 38,652 KiB process-lifetime peak. The three scene-unverified WRAM-tick
observations were 45.76, 43.16 and 45.72 FPS.

The nine controlled workloads remain open. Each needs a reproducible scene
or state, an input sequence and provenance for the deployed ROM, proxy
and backend. Capture dialogue opening and closing during a sustained shot
separately from ordinary exploration. Instrument copy counts and bytes,
world/camera passes, OBJ replacement hits and misses, composition time and
planner work before comparing optimizations.

## Native renderer diagnostics

The renderer accepts independent layer masks through
`FLXTR_SOM_DEBUG_MAIN_LAYERS` and `FLXTR_SOM_DEBUG_SUB_LAYERS` at proxy
startup. Bits 0–4 enable BG1, BG2, BG3, BG4 and OBJ respectively. Masks
default to `0x1f`; `0` blocks all five layers on that pass. The backend
applies the masks after its pseudo-hires routing, while retaining the
game's layer enables and the native rendering and color-math paths.

For example, to capture BG3 from the main pass using an existing headless
scenario, run:

```bash
SOM_HEADLESS_BASE_CORE=/path/to/patched/snes9x2005_plus_libretro.so \
SOM_HEADLESS_CAMERA_OFF=1 \
SOM_HEADLESS_ENV='FLXTR_SOM_DEBUG_MAIN_LAYERS=4 FLXTR_SOM_DEBUG_SUB_LAYERS=0' \
python3 tools/som_headless/run.py --rom /path/to/turbo.smc --start - \
  /path/to/scenario-with-a-shot.txt
```

Screenshots show the native composition of the allowed inputs with the
usual backdrop and color math. A sub-only mask can yield a blank image
when the selected sub-screen layers do not contribute to the output. The
debug masks allocate no extra surfaces and capture no data by themselves.
The raw sub-screen, per-pixel provenance, UI classification, and a safe
priority-buffer dump across mixed video modes remain open.

Run the title-screen integration test with the local Turbo ROM and a
patched Linux core. ROM files and screenshots are generated or read
locally.

```bash
SOM_RENDER_TEST_ROM=/path/to/turbo.smc \
SOM_RENDER_TEST_CORE=/path/to/patched/snes9x2005_plus_libretro.so \
python3 -m unittest discover -s tools -p test_som_render_debug.py
```

Linux verification used a local copy of the Turbo ROM and the patched
Snes9x2005 Plus backend. At frame 900 the default screenshot matched the
backend built before the diagnostics patch byte for byte. The integration
test also checked the explicit all-layer mask, BG2 on the main pass,
BG2 on the sub pass, and the backdrop with all layers masked.
