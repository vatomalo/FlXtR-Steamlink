# Phase E: Mana Viva (systemic world)

Status of the Phase E specification ("MANA VIVA: systemic world, environmental
interaction and persistent ecology"), branch `feature/som-phase-e-wave1`.
"Real ROM" means the headless harness on the Turbo ROM (`tools/som_headless`,
x86 snes9x2005 core unless stated). "Live" means played by a person on the
Steam Link. Nothing in Phase E has been played live yet.

## 1. Audit (2026-12-02)

| System | Source | Status |
| --- | --- | --- |
| World objects, catalogue, actions, containers, throwing | `som_world_objects.h`, `som_object_catalogue.h`, `som_object_actions.h` | Implemented; unit tests and real-ROM scenarios pass (`barrel_*`, `object_*`); not played live |
| Materials and attack contract | `som_materials.h`, `som_env_interact.h` | Implemented for weapon boxes (melee, P1-P3); magic, summons, enemy attacks and element reactions are data only |
| Destruction effect | `som_destruction_fx.h` | Implemented (shatter from the object's own picture) |
| Semantic tiles and population | `som_tile_semantics.h`, `som_population.h` | Implemented: furniture signatures for tile set 10 only, wall feet everywhere, flood-fill path check; real-ROM `semantic_inn` |
| WFC | `som_director.h` | Exists for the camera only. Placement uses the deterministic constraint system in `som_population.h` instead (the spec's fallback); no general WFC solver was added |
| Lighting | `som_light.h` | Implemented and deployed; objects register lights through `som_world_lights` |
| Map clone | `som_map_clone.h` | Implemented; unit test passes; not audited further in this pass |
| NPC work, world character | `som_npc_work.h`, `som_world_character.h` | Implemented (NPC work has a unit test); not yet connected to objects |
| Raids | `som_raid.h` | Implemented but switched off since the 11-18 red screen |
| Generals / Nemesis | `som_general.h` | Implemented with a unit test; ecology (E5) not started |
| Enemy tactics | `som_enemy_tactics.h` | On main; tuned with the real-ROM bench |
| Companion perception and gambits | `som_combat_perception.h`, `som_gambit.h` | Implemented for combat; no environmental perception yet (E6) |
| Telekinesis, temporal | `som_telekinesis.h`, `som_temporal.h` | Implemented; not yet connected to world objects |
| Render budget | `som_render_budget.h` | A small shared budget helper; object drawing has its own cap of 16 |
| Python world tools | `tools/som_living_world.py`, `som_world_grid.py`, `som_world_clock.py` | Exist; outside the frame loop; untouched by E0 |

## 2. E0: scalable world infrastructure (done)

### Layers

1. **Definitions**: `som_object_catalogue.h`, immutable rows (unchanged).
2. **Population templates**: `som_population.h` rules plus the map's semantic index.
   A placement's key is derived from the map, the anchor's type and tile, the
   rule and the slot.
3. **Persistent state**: every object (active or archived) plus the set of
   placement keys already decided.
4. **Active objects**: 192 slots holding the loaded map's objects and whatever
   the party carries, including anything inside it.
5. **Archive**: up to 4096 compact 32-byte records of every other map. They
   cost nothing per frame. `som_world_enter_map` swaps them on a map change,
   and decides every destination before moving anything, so a container never
   strands its contents.
6. **Spatial index** (`som_world_space.h`): 64 x 64 buckets of 32 px over the
   loaded map's ground objects. It is rebuilt lazily when the world's
   generation counter changes, never per frame by default. Collision, weapon
   boxes, the thrown-object path and planner queries look only at nearby
   buckets.
7. **Temporary effects**: debris (`SomFxPool`) and runtime-only fields (shake,
   flight), which are never saved.

### Identity

- Hand-placed objects get ids from a counter (1 .. 2^31-1), never reused.
- Generated objects get `0x80000000 | key >> 1`, so the same key gives the
  same id in every run. A clash takes the next free id, so ids are never
  duplicated. Scenarios check exact generated ids.
- The ROM (`prog_rom`, a hash of the loaded ROM) and the population seed are
  stored in the world header. A file of another ROM is refused.

### Destroyed objects

Once its debris has settled (40 frames) and its contents have been given, a
destroyed object leaves the active slots. A generated one keeps only its
placement key, so it is never made again. A hand-placed one keeps nothing,
since its id is never reused. If the ring is full, the object stays (and
retries) until its contents are given.

### Persistence (format 4, `som_world_store.h`)

- A header with format, next id, ROM, owning save and seed. One row per
  object, then the placement keys, then `END <objects> <keys> <FNV-1a>` over
  every byte before it.
- Loading is transactional. The text is parsed into a scratch world, and the
  caller's world is replaced only when everything checks out. One bad row in a
  checksummed file refuses the whole file.
- Checked: duplicate ids, coordinate range (0..0x3FFF), unknown kind,
  material, state or place, durability above max, ids that overflow 32 bits,
  cut-off files, changed bytes, and another ROM.
- Writes are atomic: temp file, fsync, the old file kept as `.prev`, rename.
  A damaged file falls back to `.prev`.
- Migration: formats 1-3 still load, with bad rows dropped as before.
  Generated objects from format 3 keep their counter ids.

### Which world is in play (save-slot and save-state semantics)

| Event | Detected by | World |
| --- | --- | --- |
| The game writes a save slot | the slot's SRAM fingerprint changes (`som_prog`) | snapshot to `som_world/<fingerprint>.world` |
| The game loads a save (title Continue, file screen, reload after a game over) | field play reached after a load screen, 7E:00E4 = 0 | that save's snapshot; a fresh world if it has none |
| New game | the same, with no slot in play | fresh world |
| A save state is loaded | the state's world section (`SOMWRLD4`, after the progression and environment trailers) | the state's world; an older state without one leaves the world as it is (logged) |
| `undo_spawn` | the undo snapshot | the world at the snapshot |
| First start after this change | `som_world_objects.txt` (formats 1-3) | migrated once to `som_world/live.txt`, marked unclaimed; the first save loaded claims it; the old file is renamed `.migrated` |

So the inventory and the world always come from the same moment, and a broken
barrel or taken item can't come back, or vanish, by reloading. The save-state
section grows with the world and is 256-byte aligned. A state with this world
is 565,836 bytes, against 565,580 without it.

Measured fact: a map change never sets 7E:00E4 to 0 (it runs modes 3/xx →
4/8F → 1/0F), and a save load always passes 0/00 (2026-12-02, real ROM).
On a death in the early-game area (map 259), the game revives the party on map
128 without loading the save. The world correctly stays as it is.

### Frame-loop work

- No file writes per change. `live.txt` is written at most every 5 s while it
  changes, on map changes and on exit.
- Collision is swept: every pixel of an actor's move is tested against solid
  objects, so a dash, a knockback, a sprint or a combo lunge can't pass
  through. Moves longer than 96 px are treated as teleports (Kawarimi, warps)
  and only their end point is checked. A move with no object near it is
  skipped after one bucket query.

### Commands

`world_stats` (alias `world_perf`), `world_validate`, `world_inspect [map]`,
`world_seed [hex]`, `world_save`, `world_snapshot` (what an in-game save does),
`world_debug on|off`. `object_inspect` also finds archived objects, and
`object_move <id> rel <dx> <dy>` places one relative to the pad-1 hero.
Harness: `reset`, `load FILE`.

## 3. E1: semantic population (vertical slice)

Population was already in place (`docs/SOM-WORLD-OBJECTS.md`). It now runs on
E0. Generated objects get key-derived ids, the population seed comes from the
world, and a map's objects come back from the archive before population
decides anything. The vertical slice on the real ROM (`world_generated_break`):

1. Map 52 is populated by the generator: barrels at wall feet. Placements
   that would cut a path are refused.
2. A generated barrel is broken by the Monk's native punches (two hits through
   the game's weapon box) and compacted to its key.
3. Leaving the map archives the rest, and coming back restores it. The broken
   barrel does not return, and a second population pass makes nothing.
4. The world passes `world_validate`, and generated objects render with the
   camera, the HD scaler and depth occlusion.

## 4. Test results (2026-12-02, x86)

- Unit: all 35 `make test-som-*` targets pass, including the new
  `test-som-world-e0`, and the world tests pass under ASan and UBSan.
  - `test-som-world-e0` covers: 150 objects on one map plus 3000 archived on
    60 others; per-frame object work 0.149 µs with no other records against
    0.142 µs with 3000 archived (flat); the index agrees with brute force at
    every point; swept collision; paging with containers; compaction;
    checksum, ROM and transactional refusals; migration from format 3.
- Real ROM, all pass: `barrel_monk/girl/glove/contents`, `object_chest/throw/
  draw_cap`, every `monk_rock_*`, `semantic_inn` (exact generated ids, paging),
  `world_save_slots` (a native save load restores the save's world),
  `world_generated_break`, `field_load`, `title_start`.
- `PYTHONPATH=tools python3 -m unittest tools/test_som_headless.py` passes.

### Steam Link (A9, 2026-12-02, game closed)

Harness on the Link (`run.py --host`), proxy built from this branch, booted
from a save into map 259, 600-frame benches (`bench_world.txt`; same body
booted from an .srm on the Link, since the x86 state is from another core):

| Scene | ms/frame |
| --- | --- |
| no objects (two runs: the noise between runs) | 13.63, 13.94 |
| + 16 barrels, crates, chests, stones (all drawn) | 14.34 |
| + 4 lanterns and candles (lights; 16 of 20 drawn) | 14.43 |
| first run: 21 objects, hero walked into them | 15.46 against 13.91 |

So about 0.5-0.8 ms for the 16 drawn objects and about 0.1 ms for their
lights, as measured before E0. The frame stays under 16.7 ms. The first run is
higher because the hero moved the camera into a busier part of the map, so
read it as an upper bound. Other A9 figures:

- `live.txt` write with fsync: 0.49-0.97 ms. It happens at most every 5 s,
  on map changes and on exit, never on every change.
- World section in a save state: 2,816 bytes for 21 objects
  (535,776 bytes against 532,960 without it).
- Population on map entry: 141 µs (profile none, map 259).

### Acceptance items covered so far

| # | Item | Evidence |
| --- | --- | --- |
| 1 | > 100 objects on a map | `test-som-world-e0` (150 active + 3000 archived) |
| 2 | thousands of records, flat per-frame work | `test-som-world-e0` timing |
| 3 | same seed, same placements | `test-som-population`, exact ids in `semantic_inn` |
| 4 | story routes stay open | population flood fill (`test-som-population`) |
| 7 | save-slot isolation | `world_save_slots` (real ROM) |
| 8 | old saves migrate | `test-som-world-e0` (format 3), proxy migration path |
| 9 | destroyed stays destroyed | `world_generated_break`, `barrel_contents` |
| 10 | no loot duplication across state restores | world section in save states (`test-som-ai-proxy`), undo |
| 14 | no tunnelling | `test-som-world-e0` swept collision |
| 16 | grass and Monk rocks still work | `monk_rock_*` |
| 22 | unloaded maps cost nothing per frame | archive design and timing |

Not yet covered: 5-6 (wall and layer placement checks beyond the current open-floor
rule on more tile sets), 11 (physical pickups when the ring is full: E2), 12-13
beyond melee, 15 (cutscenes with objects present), 17-21 (E5/E6), 24-25
(Android; playing it live). 23 (Steam Link frame cost) is measured above.

## 5. Remaining work

- **Android**: the proxy compiles with gcc `-Werror`. The NDK build was not run.
  The world directory uses the same fixed path as every other proxy file.
- **Known older problem, found while testing**: a console reset (RetroArch
  Reset) with the proxy loaded freezes on the publisher logo. Unmodified
  `origin/main` does the same; the bare core reaches Game Select. WRAM keeps
  the old field values during the intro, and the proxy acts on them (it draws
  the HUD and objects over the logo). `world_save_slots` therefore loads a
  state taken on the file screen instead of resetting.
- **E1**: furniture signatures for tile sets other than 10; outdoor rules
  (buildings, roads, water edges); protection of NPC talk spots and scripted
  paths from the event scripts (only triggers, doors and actor positions are
  protected today).
- **E2-E11**: as in the specification: physical loot and full-ring pickups,
  material reactions, class capabilities, ecology, perception, living-world
  convergence, then lighting integration.
