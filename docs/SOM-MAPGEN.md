# Seeded generated room (map 500)

`src/som_mapgen.h` builds one field room from a seed and writes it into the
ROM image at load, the way the ecology compiler writes camps. The game then
loads that room itself, with its own loader, piece decoder, collision,
monster spawner and exit triggers. Nothing new runs on the SNES CPU.

Opt-in: `FLXTR_SOM_MAPGEN=1` (Turbo ROM only). The seed is
`FLXTR_SOM_MAPGEN_SEED`, or the installation's ecology seed when that is not
set. The same ROM and the same seed always give the same bytes, the same
placements and the same camp.

## Native pieces it relies on

All from som-decomp `docs/maps.md` and `tools/map_native.py`. The table
offsets are the same in Turbo.

| What | Where |
| --- | --- |
| Map header + object records | `C8:7000+2m` -> 8-byte header, 8-byte records |
| Piece list | `C8:5000+2m`, 5-byte records, `FE`/`FF` select the layer |
| Piece bodies | pointer table `CD:0004+2·id`; Turbo reads ids >= 0x388 from bank `ED` (`C0:CC75`) |
| Events / exits | `C8:4000+2m`; a trigger tile (attribute b1 bit 7) runs event `0x800+T`, which is transition T at `C8:3000` |
| Collision | layer-1 attributes `CB:0000/0400`: solid, floor height 1 against 2, diagonals, cut tiles, currents |

## Pipeline

1. **Model.** Maps 128–130 (the Potos forest, tile set 2) are decoded with
   a C port of the native decoder. Every cell becomes a (layer 1, layer 2)
   pair, giving 409 tokens and 2,795 neighbour pairs. Each token is classed
   as walkable, blocking or trigger by its native attributes.
2. **Plan.**
   - Entrance: the real arrival of transition 71 at (21,37), plus its walk-in.
   - Exit: map 129's own exit markers and the cells around them, with their
     event pointing at `0x846` (transition 70 back to map 128).
   - Route: a seeded two-tile path between entrance and exit.
   - Camp: a clearing next to the route.
   - Item: a side pocket off the route.
   - Wildlife: two spots on the route, at least 3 tiles from the chest and
     the camp.
   - Reserved cells may only hold walkable tokens; the border may only hold
     blocking ones.
3. **WFC** (simple tiled model), solved in 8×8 regions, fewest options first,
   weighted by sample frequency with a bias toward the pair one or two cells
   back. The native maps repeat that way, and the piece opcodes copy such
   repeats cheaply.
   - Propagation is arc consistency over sparse neighbour lists. The first
     pass checks everything. After that a cell only re-checks the neighbour
     options that lost a supporter through what it dropped since it last
     propagated (AC-3 with deltas).
   - When a region fails, it retries up to 6 times on a new random stream.
     Next it re-opens the previous region together with it (4 tries). Last,
     the whole room restarts on the next sub-seed (6 tries).
   - If all of that fails, no room is installed. It never falls back to
     random tiles.
4. **Validate.** A breadth-first walk under the native collision rules must
   reach the exit, the camp and the item from the entrance.
5. **Encode.** Native piece opcodes (literal, run, row copy, LZ), chosen by a
   minimal-bytes parse. Each piece is decoded again to check it.
6. **Install.** Writes pieces 1020/1021 at `ED:F000` (4 KB, inside the zero
   tail of Turbo's own piece bank), then the piece list, header, records and
   events into bank `C8` space. Every target must be blank before writing.
   After every later ROM patch, `som_mapgen_verify` decodes the room again
   from the image the core gets. If it differs, the room is switched off.
7. **Camp, item, encounters.**
   - The camp is a goblin template picked by seed, added as a generated
     `SomEcoEncounter` (`som_eco_add`). Its supplies and general come from the
     existing ecology code.
   - The item is a keyed world-object chest.
   - The native records along the route are the room's wildlife.

## Commands (proxy)

| Command | What it does |
| --- | --- |
| `mapgen_info` | Logs the seed, the hash and an ASCII picture of the room |
| `mapgen_enter` | Goes from a clone source map through arrival 71 and its fade, then redirects to map 500 |
| `mapgen_walk` | Test autopilot: walks the planned route to the exit under the game's own collision |
| `mapgen_stop` | Stops the autopilot |

## Cost (seed 1–60, Turbo ROM)

| | x86 | Steam Link A9 |
| --- | --- | --- |
| Generation, mean | 60–90 ms | 1.16 s |
| Generation, worst | 92 ms | 1.5–1.85 s |
| Model build | 1.7 ms | 45 ms |
| Working memory | 565 KiB (malloc'd, freed after) | same |
| ROM pieces | ≤ 1,193 of 4,096 bytes | — |

Generation runs once, in `retro_load_game`. The first A9 version took
5.8 s. Two changes brought it down:
- sparse neighbour lists instead of 512-bit compat sets;
- delta propagation, and precomputed unions for the untouched reservation
  domains.

Neither changes any room: the arc-consistency fixed point is unique, and
every seed's hash stayed the same.

## Tests

- `make test-som-mapgen`: ROM-free encoder round trip. Add
  `SOM_ROM=<turbo.smc>` to also check that 60 seeds generate, that they are
  deterministic and distinct, and their connectivity, install and timing.
- Headless, on the real ROM:
  - `mapgen_room`: enter, walk to the exit, back on map 128.
  - `mapgen_regen`: same seed, same hash and the same loaded room bytes.
  - `mapgen_seed2`: a different room.

## Limits

- One room (map 500), one tile set (Potos forest), one way in (arrival 71
  through the clone redirect, started by `mapgen_enter`) and one way out
  (transition 70 to map 128). No door in the world leads there yet.
- 3 monster slots and 8 object records, the native limits for one room.
- 1.2–1.8 s at ROM load on the Link. A cache keyed by seed and ROM hash
  would make later loads free.
