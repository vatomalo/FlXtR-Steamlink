# ManaBlit background rasteriser

ManaBlit is available as an experimental opt-in Hybrid path in the patched Snes9x 2005 core. Set `FLXTR_MANABLIT_MODE=hybrid` before the Libretro core initialises. The default uses native rasterisation. Set `FLXTR_MANABLIT_DIAGNOSTICS=1` to log the first replacement pass and every 4,096 replacement passes thereafter.

## Ownership and capabilities

Snes9x owns the simulation, graphics memory, scanline timing, and destination buffers. The version-one layer view borrows live VRAM, the core's brightness-adjusted palette, clip windows, and per-line scroll values during a synchronous raster pass. The view expires when the pass returns. The rasteriser only writes colour, depth, and its private cache. The normal Libretro video callback still submits the completed frame. Frontend texture upload and GPU presentation happen downstream.

| Configuration | Path |
| --- | --- |
| Mode 0 or 1, aligned 8×8 tiles, ordinary width, eligible screen and layer | ManaBlit decodes and draws the background layer in Hybrid |
| Scroll changes between lines, background clip windows, tilemap wrapping, palettes, tile flips and depth | Supported within the eligible layer pass |
| Main-screen layer with colour math enabled, active mosaic, 16×16 tiles, interlace, doubled or half-width pixels, pseudo-hires, other BG modes | Snes9x draws the layer |
| OBJ evaluation and drawing, screen effects and final core composition | Snes9x |
| Ultimate camera, sprites, ManaRig, logical entities, environmental rendering and overlays | Existing proxy pipeline |

Eligibility is checked before each background pass. Unsupported passes use the same native code they used before the patch. The cache holds 512 indexed tiles and their source bytes, roughly 54 KiB including the plane table. A tile's source bytes are checked at most once per uninterrupted residency in each pass. This detects writes through DMA, HDMA, save loads and direct memory changes without relying on a new emulator write hook. Palettes and tilemap entries are read live, so they do not require invalidating the indexed pixels.

## Baseline audit

The proxy's HD camera reads VRAM, WRAM and OAM to locate native text and uses the core's priority buffer where available. It copies the native image, lifts text, scales or reframes the scene and restores text. This repeats selected inspection of graphics state and adds image-copy and scale work. It does not rebuild the whole world from tilemaps. The existing sprite and depth facilities still supply the proxy's character and world overlays.

On Linux with the pinned Plus core, the original 1,200-frame field benchmark averaged 1.437 ms per tick in one profiled run. The proxy's separate 1,200-draw aggregate was 0.482 ms per draw, including 0.110 ms for copy and text, 0.092 ms for scaling, and 0.185 ms for UI. Those aggregates cover different frame windows. The benchmark exercises the proxy's normal selected gameplay settings and harness framebuffer copies. It excludes SDL or GPU presentation. CPU, APU, native PPU, native sprite and tile conversion costs are still unresolved as individual measurements. The audit does not establish that the native PPU dominates frame time.

## Reproduce the field comparison

Build the pinned patched core for the host. Use an absolute path to the resulting library, a compatible user-supplied Turbo ROM and the field SRAM fixture. The scenario boots through the title, enters the field, exercises movement and combat, checks WRAM, captures frames, reloads a save, and benchmarks 1,200 ticks.

```sh
for mode in native hybrid; do
  SOM_HEADLESS_BASE_CORE="$core" \
  SOM_HEADLESS_ENV="FLXTR_MANABLIT_MODE=$mode FLXTR_MANABLIT_DIAGNOSTICS=1" \
    python3 tools/som_headless/run.py --rom "$rom" --start "$field_sram" \
      --out "build/manablit-$mode" tools/som_headless/scenarios/manablit_field.txt
done
python3 tools/som_headless/compare_render.py build/manablit-native build/manablit-hybrid
```

Use `manablit_resume.txt` with each mode loading the other mode's `field.state` to verify cross-mode restores. The compare tool checks visible-frame hashes and captured PNGs and memory dumps and requires evidence that Hybrid drew. Saved states are compared by replay because the underlying core serializes host-address-dependent bytes. A repeated native run differed at the same 20 offsets as the native-to-Hybrid comparison.

## Observed Linux results

The paired runs each completed 3,224 ticks, including a 1,200-tick benchmark at the core-reported 16.688 ms deadline. The trace matched all 120 selected frames. Four screenshots and nine WRAM, SRAM and VRAM dumps matched byte for byte. Both cross-mode restores completed, with 120 matching frame hashes, a matching screenshot and matching memory dumps. Camera, proxy, depth-mask and ManaRig anatomy test targets also passed.

| Mode | Mean (ms) | Median (ms) | p95 (ms) | p99 (ms) | Max (ms) | Variance (ms²) | Deadline misses |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Native | 1.273 | 1.241 | 1.513 | 1.637 | 1.766 | 0.013542 | 0/1,200 |
| Hybrid | 1.267 | 1.241 | 1.509 | 1.573 | 1.760 | 0.009824 | 0/1,200 |

An earlier run measured 1.237 ms native and 1.267 ms Hybrid. These runs establish no performance improvement. The frame rate reported by the unthrottled harness reflects how fast it can execute ticks on this Linux host. Display timing requires a frontend and hardware measurement.

The ARMv7 Plus core cross-compiles with the Steam Link SDK. Live verification is outstanding because the device SSH connection timed out. Android, Windows and Steam Deck runtime verification is also outstanding.

## Remaining work

Full headless operation and the ManaBlit and Automatic execution policies remain unimplemented. The current bridge exposes only one synchronous background pass and provides no independent OBJ, scene, widescreen, UI or presentation backend. Native sprites and colour effects still run through Snes9x. Production needs expanded real-ROM coverage, split CPU/APU/PPU profiling, hardware measurements, memory stress testing and an independent sprite and scene compositor. The existing viewport and character systems remain on their current proxy paths.
