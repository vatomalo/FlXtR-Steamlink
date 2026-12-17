# Seeded generated region (maps 500-502)

`src/som_mapgen.h` builds field rooms from a seed and writes them into the
ROM image, the way the ecology compiler writes camps. The game then loads
them itself, with its own loader, piece decoder, collision, monster spawner
and exit triggers. Nothing new runs on the SNES CPU.

Opt-in: `FLXTR_SOM_MAPGEN=1` (Turbo ROM only), or, on the Steam Link,
whose launcher passes no such variable, the empty file
`/home/apps/retroarch/cores/experimental/som_mapgen_on` (`FLXTR_SOM_MAPGEN=0`
overrides it). Without either the game is the regular game: nothing is
generated, written or started. Delete the file to turn it off again.

## The region and its trips

Three rooms, maps 500, 501 and 502, one trip through them at a time.

- **Chained by the game's own arrival.** Every room is entered through map
  129's arrival (transition 71, tile 21,37). The exits of rooms 1 and 2 run
  transition 71 again; during its fade the proxy turns the target from 129
  to the next room. The exit of room 3 runs transition 148 (the Water
  Palace's stairs from Luka's hall, 139 -> 137 tile 9,8): a trip ends in the
  hall below Luka.
  If the turn is ever missed, the party lands in the real map 129: never
  stuck.
- **Luka keeps the region.** The Water Palace is its home. Entering
  Luka's hall (map 139) with the player in control for a second, she
  speaks in the top box, once per visit:
  - below party level 4: the waters stir, you are not ready;
  - first time on a save (level 4+): the waters under the palace have woken,
    two torches burn in the hall below, the place and who needs help. This
    opens the gate (file `keeper-<rom>-<seed>` beside the trip file;
    `FLXTR_SOM_MAPGEN_KEEPER=0/1` overrides it in tests);
  - after a trip with all three acts done: the place is at peace, a new way
    opens below;
  - after a trip left unfinished, or with a trip waiting: one line each.
  Her own story scenes run with the player not in control and come first.
- **The way in: a torch gate in the hall below Luka (map 137).** The hall
  floor is a stone walkway (x 6-11) from the forest door (8,25) to Luka's
  stairs, with water beside it that the collision scan counts as open, so
  the gate is placed by hand (walked 2026-12-15): in the gap between the two
  west braziers (tile 6,15; x 6-7 rows 13-16), a torch at each brazier, off
  the straight way up. Stepping west between the torches starts a trip;
  walking up the middle never does. Coming near shows "A torch-lit path
  leads into <place>...". The gate arms only once the party has been 3
  tiles away, so coming back out never sends it straight in again. It
  opens at party level 4 (the lowest camp band) once Luka has spoken, and
  only takes the party while the player is in control (field mode, no
  event or script). The first gate stood on Potos Falls, where the opening
  story walked a level-1 boy into it and ran the story script on inside a
  generated room (Link, 2026-12-15: the camp vanished, the boy was put
  back, the next entry hung). Story goals are judged only in control too.
  Without the flag there is no gate, no Luka line and nothing of the region
  in the game.
- **A new trip on every entry.** Trip t uses seeds `base + 3(t-1) + k`
  (base: `FLXTR_SOM_MAPGEN_SEED`, else the installation's ecology seed).
  Entering from outside installs the next trip when it is ready and the
  party has stood in a room of the current one; otherwise the same trip
  again. A new trip clears every world object the last one left on maps
  500-502 (camp supplies, chests, drops), except what the party carries.
  The generated rooms get no random population: their routes stay as
  planned.
- **Defeat (roadmap C2, mode policy `som_mode_policy.h`).** All party
  members at 0 HP in a room of the region is not a game over: in the first
  frame the party is stood up (the game's own recovery script) and taken
  back to Luka's hall (transition 148 to map 137). Every ring item is cut
  back to its count when the party entered (items found on the trip are
  lost, items used stay used), and once home HP and MP are put back to their
  entry values. Walking out of the last room keeps everything. Before
  2026-12-17 a defeat here was the game's own game over.
- **Balance.** Each room's camp is a template whose level band holds the
  party's level (goblins 4-24, werewolves 5-34, the barrow 10-99, the
  imperial and ninja camps 30-99), as the ecology compiler picks by map
  level. The game's own scaling then holds members to the party's level.
  The next trip is re-planned when the party's level band changes.

## Speed: planned around one A9 core

A room costs about 1.2 s on the Steam Link (60-90 ms on x86). It never
happens on the way in:

| What | How | Cost in play |
| --- | --- | --- |
| Model | the sample maps' tile model, built once per ROM load and shared read-only | 45 ms at load |
| Next trip | a background worker at nice 19 builds the next trip's rooms while the game runs; cancelled on unload | ~1-2 % of the CPU for ~1-3 min |
| Cache | every room on disk by ROM, seed and camp (`som_mapgen/room-*.bin`, checked by hash on reading) | built once per installation |
| Entry | the ready rooms are copied into the live cartridge image (`retro_flxtr_rom`, core patch `zzzzzzzzz-rom-write`) and the proxy's copy, while the party is outside every slot | a few KB of copying |
| ROM load | the saved trip (`som_mapgen/trip-*`: trip and camp templates) is read back from the cache | ~0 ms; 3 rooms (~3.6 s on the A9) only the first time ever |

The installed trip only changes on entering from outside, and is saved, so
an auto-save taken inside the region loads the same rooms. A RetroArch save
state from an older trip does not: its rooms are gone (load it outside the
region). Without the core hook a ready trip is saved and installed at the
next ROM load instead.

Settings: `FLXTR_SOM_MAPGEN_DIR` (cache and trip files),
`FLXTR_SOM_MAPGEN_TRIP` (force a trip), `FLXTR_SOM_MAPGEN_NICE` (worker
priority, default 19), `FLXTR_SOM_MAPGEN_TRACE` (pilot and fade trace).

## The story

Each trip is a three-act story (docs/SOM-SAGA.md): the hook in room 1, the
complication in room 2 and the resolution in room 3, with a reward chest by
party level at the end.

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
6. **Install.** Writes slot k's pieces (4 KB each, inside the zero tail of
   Turbo's own piece bank, which ends near `ED:3000`), then its piece list,
   header, records and events into bank `C8` space. Every target must be
   blank in the image as it comes. After every later ROM patch,
   `som_mapgen_verify` decodes each room again from the image the core gets;
   if one differs, the region is off. A live install checks the same in the
   core's image, and puts the old trip back if it fails.
7. **Camp, item, encounters.**
   - The camp is a goblin template picked by seed, added as a generated
     `SomEcoEncounter` (`som_eco_add`). Its supplies and general come from the
     existing ecology code.
   - The item is a keyed world-object chest.
   - The native records along the route are the room's wildlife.

## Save states

A save state holds the WRAM of the room it was taken in, but the rooms
themselves live in the cartridge image, which changes with every new trip.
So while the region is on, every state holds a 256-byte section
`SOMMAPG1`: trip, base seed, the three camp templates, whether the trip was
walked, the three room hashes, and (layout version 2, since A4.3) the
story's progress at byte 36 (`som_saga_progress_encode`: acts shown, foes
seen, acts done, reward earned, current act, objective, the story's key),
FNV-1a checksum. Since A4.3 it is the `MAPG` frame of the state's section
container (`src/som_state_sections.h`); in states of the previous layout it
is the last 256 bytes (version 1, no story progress).
The mode record (`SOMMODE1`, 128 bytes, `som_mode_policy.h`: the trip's
entry ring and vitals for the defeat rule) is the container's last frame,
`MODE`.

On load:

| the state | what happens |
| --- | --- |
| its trip is the installed one | nothing |
| another trip, same base seed | that trip's rooms are rebuilt (disk cache, else generated: deterministic), their hashes checked against the state's, and installed in the live image (`retro_flxtr_rom`) and the proxy's copy; the trip file follows; the worker restarts for the trip after it |
| rebuilding fails, another base seed, or a core without `retro_flxtr_rom` | inside a generated room: the party is sent home (transition 148 to map 137) as soon as the player is in control; outside: the installed trip is kept |
| no section (an older build, or region off when saved) | inside a generated room: sent home, since the trip cannot be known; outside: nothing |
| a section, region off now | the section is skipped |

The world objects and generals come from their own sections of the same
state, so the trip's chests and camps match it. The story resumes where the
state was taken (`SAGA restored from the save state: trip N at act II, ...`):
acts met and the reward stay met, so nothing is granted twice. A version-1
section, or progress of another trip's story, restarts the story at act I
with a line.
`FLXTR_SOM_MAPGEN_STATE=0` writes states without the section (tests only).

## Commands (proxy)

| Command | What it does |
| --- | --- |
| `mapgen_info` | Logs each room's seed, hash and an ASCII picture |
| `mapgen_enter` | Installs the next trip when ready, then goes from a clone source map through arrival 71 and its fade to map 500 |
| `mapgen_gate` | Test: puts the hero 2 tiles before the gate (east of it on map 137) |
| `mapgen_ascii` | Debug: the live map as `.` open, `#` blocked, `T` trigger |
| `mapgen_walk` | Test autopilot: walks each room's planned route to its exit, room after room, under the game's own collision |
| `mapgen_stop` | Stops the autopilot |
| `mapgen_act_done` | Test: the act of the room the party is in counts as met (its ending, after act III the reward) |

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
- Headless, on the real ROM (`mapgen_trip` needs a core with the
  `retro_flxtr_rom` hook, `FLXTR_AI_BASE_CORE`):
  - `mapgen_room`: enter, walk rooms 1-3 through the chained arrivals, out
    in the Water Palace (map 137); chests in every room.
  - `mapgen_regen`: same seed, same hash and the same loaded room bytes.
  - `mapgen_seed2`: a different region.
  - `mapgen_trip`: trip 2 built in the background, installed live on the
    second entry, and walked; trip 1's objects cleared.
  - `mapgen_keeper`: no gate on a fresh save; Luka speaks in map 139 and
    opens it; back in 137 the torches are lit.
  - `mapgen_gate`: walking up the hall passes the gate; stepping west
    between the torches enters trip 1 and its story starts.
  - `mapgen_gate_closed`: no gate below party level 4.
  - `mapgen_state`: a state saved in trip 1, loaded after trip 2 was
    installed live: trip 1 reinstalled from the cache (hashes checked) and
    walked on into its room 2 and out.
  - `mapgen_state_home`: a state without the section, loaded inside the
    region after another trip: the party is sent home to map 137.
  - `mapgen_wolves`: a trip of werewolf packs (`FLXTR_SOM_MAPGEN_TRIP=2.2.2.2`:
    trip 2, camp templates 2 2 2) entered and walked.
  - Mode policy (`mode_region_*`): `exit` (walked out, a found item kept),
    `defeat` (back to Luka, the found item lost, entry HP), `state` (a
    state taken inside, loaded after a defeat, then beaten again: same
    item lost, same entry HP), `repeat` (second entry: one chest in room
    500, no placement twice).

## Limits

- One tile set (Potos forest), one way in (the torch gate on map 137,
  arrival 71 through the clone redirect) and one way out (transition 148 to
  map 137). The rooms still learn their exit tiles from map 129's own exit
  (transition 70).
- 3 monster slots and 6 object records per room.
- While a transition is staged (`$FF` != 0) `$DC` already names the next
  map for ~90 frames of walk-out and fade; the world objects and the
  semantic scan keep the old map until the load (found on these rooms; it
  applies to native transitions too).
