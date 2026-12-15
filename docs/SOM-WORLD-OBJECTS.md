# World objects, phase 1: a breakable barrel (2026-12-02)

This is the first step toward an interactive world in the style of Ultima VII. A wooden
barrel stands on a map and blocks the way. It takes hits from the game's own weapon
swings and shatters into chips of its own pixel art. After that, the way is open, and it
stays broken.

Start: `object_spawn barrel`. Two Monk punches break it, or four with bare fists for any
other class.

## What the game itself provides (measured, real Turbo ROM)

- **Barrel art.** The Barrel item (status `0x0400`) makes the game draw a hero as a
  barrel. While it is shown, the hero's OAM uses tiles `0x144/0x146/0x148/0x14A`; the
  last tile is mirrored, and the sprite characters live at VRAM `0xC000`. Each of those
  ten characters sits uncompressed in the ROM at **DC:7B00-7C3F**. They are 4bpp, but
  only colours 1-5 are used. The picture is 24 x 32: three columns by four rows of 8 x 8
  cells, and the right-hand column of the bottom half mirrors the left. The core reads
  them with `som_rom_at` and checks an FNV-1a checksum (`0xE9ECBC9F`). If the ROM
  differs, barrels stay hidden and the core logs it. No art is stored or shipped.
- **Barrel colours.** These come from CGRAM sprite palette 0, colours 1-5, while the game
  draws its barrel. The values are `0C63 08C8 0CCC 294E 2DCF`, taken from a save state's
  CGRAM. They do not form a contiguous table in the ROM, so the code keeps them as five
  measured numbers.
- **No native debris animation.** The game's grass, bush and rock cuts
  (`$C1:D3AB`, see the Iron Fist section of `docs/SOM-DISCIPLINES-CONTROLS.md`) only swap
  the map tile and play a sound. OAM was identical frame by frame between a bush cut and
  a swing that cut nothing, and the player confirmed it in play. So there is no
  grass-cutting animation to recolour.
  - In its place the broken object comes apart in its own native pixels: 4 x 4 chips
    thrown out and falling.
  - The chips are drawn through the material's colour ramp. For wood these are the
    barrel's browns, lifted to beige for the exposed wood.
  - The ramp belongs to the effect instance only. No game palette is touched, so grass
    stays green.
- **Sound.** SoM sends its sound effects from 65816 code straight to the SPC through
  `$C3:0004` (`request_sound_with_direct_page_volume`). There is no WRAM queue the proxy
  could write into, so **barrels break silently** for now. Possible later fix: record the
  rock-break sound once, from the game's own audio output, and mix it in through
  `som_audio_batch`.
- **Item icons.** The ring icon table (D8:FDE2) is not indexed by item id, so it gives no
  verified icon for released items. Contents go straight into the native item ring
  (`7E:CC48`). The ring then shows them with their real icons, and an overlay message
  says "Found ...".

## How it fits together

| file | role |
|---|---|
| `src/som_materials.h` | One data row per material: hardness, durability, weight, flammability, conductivity, effects, remains, favoured capability, damage per weapon type, elemental resistances, colour ramp. Element reactions (fire ignites wood, lightning conducts in metal, and so on) are defined but not wired to spells yet. |
| `src/som_env_interact.h` | Capability bits: cut grass, break stone, break wood, ignite, move heavy, break fragile. Also the native cut gate, the classes' capabilities, and the attack record `SomEnvAttack`. |
| `src/som_world_objects.h` | Registry of 32 slots, lifecycle, hits, collision, ROM art and persistence. |
| `src/som_destruction_fx.h` | The pool of shatter effects (4 effects x 48 chips), and the drawing and occlusion of objects and chips. |

**Attacks reach objects** from the game's own weapon box (`+0x0C0..+0x0C3`), read after
each emulated frame for each party member:

- The box belongs to the member who swung it, whether they are on pad 1, pad 2 or AI.
- The attack id changes when the box comes up, or when the game starts another attack
  while it is up (variant `+0x011` or state `+0x01C`). An object therefore takes one hit
  per swing, however many frames the box overlaps it.
- Damage = the material's value for the swinger's `+0x068` weapon type, doubled when the
  swinger's class holds the material's favoured capability.
  - Wood: fists 1, sword 2, axe 4.
  - Monk fists: 2, because the Monk holds break wood.

**Collision.** Before each frame the proxy records where all 12 actors stand: the heroes
and the objects at E600-F600. After the frame, an actor whose feet entered a live object
goes back on the blocked axis only, so it slides along the barrel as it would along a
wall. Monsters are blocked the same way. Once the barrel is broken there is no wall. No
map tile is changed.

**Drawing** happens in native screen space (world position minus the layer's camera,
`A8/AA` or `AC/AE`). It runs after the effects' depth mask and before lighting and the
camera zoom. As a result, objects and chips are lit (`som_light.h`) and zoomed with the
rest of the picture, and HD (512 x 448) gets the same picture pixel-doubled.

The core's depth buffer is snes9x's `ZBuffer`. In mode 1 the depths are:

| layer | depth |
|---|---|
| sprites | 36 / 40 / 44 / 48 |
| BG1 | 42 low / 46 high |
| BG2 | 41 low / 45 high |
| BG3 | 35 low / 38 or 49 high |

So the barrel yields to scenery at 45, 46 and 49. It also yields to sprite pixels inside
the box of any actor whose feet are lower on screen, meaning the actor stands in front of
it. In real-ROM screenshots the hero covers the barrel when in front, and the barrel
covers the hero when he is behind. In the tall petals of map 52, the petal layer (BG high
priority) covers the barrel's top as it covers the heroes' feet; it hides those pixels
outright instead of blending over them.

> **Superseded in part by Phase E0 (2026-12-02).** Registry, persistence and
> save-slot rules below describe phases 1 to E-wave 1. Now: 192 active slots
> for the loaded map plus a 4096-record archive, a spatial index, compaction
> of destroyed objects, format 4 with a checksum, one world per save, and the
> world inside save states. See `docs/SOM-PHASE-E-MANA-VIVA.md`.

**Lifecycle and persistence.** The states run intact → damaged (shown as cracks) →
destroyed. A destroyed object stays in the registry as a record and gives its contents
once:

- The released flag is saved right away.
- If the ring is full, the item waits.
- Every change is saved to `som_world_objects.txt`, next to the other `som_*` files, as
  versioned text: a `SOMWORLD 1 <next_id>` header, then one line per object. A later
  format is refused rather than half read, ids are never reused, and runtime fields such
  as shake and the last attack ids are not saved.
- The registry is world-wide: save slots and save states share it. Something broken never
  comes back, and its contents are never given twice, whatever state is loaded.
- Effects are cleared on map change. Objects belong to their map and act only while it
  is loaded.

## Commands (`/tmp/flxtr-som-ai-action`)

| command | effect |
|---|---|
| `object_spawn barrel [x y [item]]` | Default (or `-1 -1`): 24 px in front of the pad-1 hero, on their layer. `item` is a consumable id: 0 Candy, 3 Faerie Walnut, and so on. |
| `object_list`, `object_inspect <id>`, `object_remove <id>` | List, show or delete objects. |
| `object_reset_map` | Everything on this map back to intact. |
| `object_debug on/off` | Draws the collision box (green) and hurt box (yellow, red on a hit, grey once broken), and logs every hit with attacker, class, weapon type, material, result and durability. Off by default. |

## Checks

- `make test-som-world-objects` (pure) covers: spawn, one hit per swing, materials,
  P1/P2/P3, collision with sliding and monsters, persistence and bad input, ROM art and
  checksum, the bounded shatter, occlusion, HD and clipping.
- Real ROM: `tools/som_headless/scenarios/barrel_*.txt`, all passing.
  - `monk`: blocked at x 202, shatters in two punches, then walks through to x 268.
  - `glove`: non-Monk fists dent it to 2/4 and it still blocks.
  - `contents`: a Faerie Walnut lands in the ring once.
  - `girl`: as a Monk, played with Select, she breaks it and the hits are logged as hers.
- Native rock and grass cutting are unaffected: the `monk_rock_*` scenarios and suite
  still pass.

## Performance

`tools/bench/som_world_bench.c` measures the per-frame work of 3 barrels on screen with
depth occlusion, one shatter in flight, three swings and collision for 12 actors.

- x86 (shared build box): 12 µs a frame at 256 x 224 and 19 µs in HD. Earlier runs were
  25-30 µs, before colours were converted once per draw and rows clipped once.
- The frame-level harness bench is too noisy here to see that.
- Cost scales with objects on screen only: off-screen objects are culled, and nothing
  scans the map.
- **Steam Link A9** (2026-12-02, game closed, `build/som-world-bench-arm 2000`, two
  runs): 142-145 µs a frame at 256 x 224, and 255-314 µs in HD. That is the worst case
  above. With no object on the loaded map the frame work returns at once. The next lever
  for HD is to write each chip and barrel row in one pass instead of pixel-doubling per
  pixel.

## Not done (next phases)

- Barrels are placed only by command; no map has any by default.
- No sound (see above).
- No item sprite popping out of the barrel.
- Thrown weapons and projectiles do not hit objects yet; only weapon boxes do.
- Magic reactions are defined but not wired to spells.
- Mentalist lifting is reserved as the move-heavy capability.
- Companions do not plan to break blocking objects. The queries exist
  (`som_world_blocks`, the registry) for that phase.

# Phase E wave 1: a physical object foundation (2026-12-02)

Wave 1 builds the shared foundation of the Ultima VII-style world on top of phase 1. There
is one catalogue of object kinds and one action dispatcher used by every actor. Each object
is always in exactly one place, containers work, the game's own consumables can lie in the
world, objects can be thrown, and everything persists.

## Files

| file | role |
|---|---|
| `src/som_object_catalogue.h` | One data row per kind: material, capabilities (`SOM_OBJ_MOVABLE` ... `SOM_OBJ_EXTINGUISHABLE`, plus `LIDDED` and `NATIVE_ITEM`), weight, capacity, footprint, art source and status (`PLAYABLE` or `PLANNED`). |
| `src/som_object_actions.h` | The dispatcher `som_object_interact(world, actor, object, action, target, bridge)`, the context choice for the one interact button, reach, planner queries, and thrown-object flight. Pure; no WRAM. |
| `src/som_object_art.h` | Decoders for the chest, the item icons and the placeholders, run once from the player's ROM with checksums. |
| `src/som_world_objects.h` | Registry (now 64 slots), places, containment, spill-on-break, repair after load, and the format-2 save. |

Adding an object means adding a catalogue row and a picture. No rule names a kind: the code
only asks about capabilities.

## Objects

| kind | status | art | what works |
|---|---|---|---|
| barrel | playable | **native**: the Barrel item sprite (phase 1) | breaks; holds 4 objects; the Monk lifts and throws it |
| chest | playable | **native**: the chest a defeated monster leaves | opens and closes (the lid lifts), locks, holds 6, breaks, the Monk lifts it |
| item | playable | **native**: the game's own ring icon | Candy, Chocolate, Royal Jam, Faerie Walnut, Medical Herb, Cup of Wishes, Magic Rope, Flammie Drum, Moogle Belt, Midge Mallet, Barrel lying in the world; picking one up moves it into the real item ring |
| stone | playable | **placeholder** | lift, carry, throw (light, flies about 80 px) |
| crate | playable | **placeholder** | holds 4, breaks, lift, throw |
| table, chair, bag, cup, plate, torch, lantern, candle, water bucket, firewood, campfire | planned | none | catalogue rows only. `object_spawn` refuses them as "not supported yet". |
| apple | planned | none | SoM has no apple. The native consumables are its food, so no fake apple is drawn. |

Native art, measured on the Turbo ROM:

- **Chest.**
  - Defeated monsters under 8 RNG seeds dropped three chests (object `0xEA`, as in som-decomp
    `rom-combat.md` §13). The chest uses OAM tiles `0x68/0x6A/0x6C/0x6E` in palette 6.
  - Its six characters are stored plainly at **D8:6540** (192 bytes, FNV-1a `0xD5E9B399`).
    The picture is 24 x 24, and the right column mirrors the left.
  - Its colours are eight CGRAM numbers measured while the chest was on screen.
  - An open chest is the same art with the lid row lifted 4 px over a dark inside. The game
    has no open-chest frame of its own.
- **Item icons.**
  - Turbo's menu-icon expansion (`D0:CA8B`) reads **D2:8400**: 24 bytes per character
    (planes 0/1 in 16 bytes, plane 2 in 8), four characters per 16 x 16 icon, value 7
    clear. USA's interleave differs.
  - Consumable *n* is icon 157 + *n*. Its colours are row 133 + *n* of **D2:C900** (5
    BGR555 values).
  - All seven icons the live ring showed matched VRAM pixel for pixel, at palette offsets
    0/5/10. All 11 render correctly from the ROM.
- **No stone, crate or apple art exists**. Every menu icon and the plain object characters
  around the chest were checked. Stone and crate are drawn as plain shapes in their
  material's colours. `object_catalogue` and `object_list` call them "placeholder", and so
  does the on-screen name.

## Places and identity

Every object is in exactly one place:

| place | meaning |
|---|---|
| `GROUND` | on its map at a position |
| `HELD` | in one party member's hands |
| `INSIDE` | inside a container, by its id |
| `FLYING` | thrown and moving |

- Ids are stable and never reused. Ownership (`owner`) is a separate field from possession.
- Containers nest. Placing a container in itself or in something it holds is refused
  ("would hold itself"), and so is placing a heavier object in a lighter container.
- A broken container drops everything inside on the ground around it. Each child changes
  place once, so nothing is released twice. A crate inside a broken chest keeps its own
  contents.
- Carried objects go wherever the carrier goes, map changes included. A flight that
  outlives its map lands on the ground.
- **Native items.** Picking up a lying Candy calls the item-ring bridge. On success the
  world object ends, so the Candy exists only in the ring. If the ring is full (7 in the
  stack), nothing changes and the Candy stays where it is. `object_drop_item candy` goes
  the other way: it takes one from the ring and lays it down. If the registry is full, the
  item goes back to the ring.
- **Persistence.** The save is format 2: each line ends with
  `where holder item flags parent owner`. Format-1 files still load, and later formats are
  refused. Loading repairs a missing parent, a containment cycle or an interrupted flight by
  putting the object on the ground. Nothing is ever lost.

## Actions

One dispatcher serves pad 1, pad 2, the AI companions and, later, villagers. Each action
returns OK or a reason, and nothing changes unless it returns OK.

| action | rule |
|---|---|
| pick up | Needs `MOVABLE`, weight ≤ strength and empty hands. Everyone has strength 120 (stones, crates, items); the **Monk 220** (barrels, chests). Native items go to the ring instead. |
| put down | In front of the actor. |
| put in / take out | The container must be in reach, open if lidded, and have room. |
| open / close / lock / unlock | `LIDDED` / `LOCKABLE` only. A locked chest does not open, and an open one cannot be locked. |
| throw | Needs `THROWABLE`. The object is released at chest height (12 px). Speed depends on weight (4, 3 or 2.25 px a frame). |

**Thrown objects** are tested at every pixel of their path, so a wall 2 px thick still
stops them. A thrown object:

- **stops at walls**, read from the map's own tile kinds (`som_bun_tile_open`);
- **strikes a monster** (never the familiar): pending damage at the game's own `+0x1F1`, as
  the Samurai throw does, credited to the thrower. The damage is 2 + weight/20 +
  power/4: 18 for a barrel, 14 for a stone in the real-ROM run. The monster's HP fell by the
  pending amount once the game applied it.
- **strikes a solid object** as a hit by the thrower. A heavy object (weight ≥ 100) hits
  like an axe, a light one like a fist. A thrown barrel breaks a crate and spills it.
- **is struck itself.** A destructible thrown object loses a point and can break.

## Controls (pad 1)

- **L2 + A** does whatever fits:
  - **Carrying something**: puts it into an open container in reach if there is one,
    otherwise puts it down.
  - **Hands empty**: acts on the nearest object in reach:
    - a lying item goes into the item ring;
    - a shut chest opens;
    - an open one gives its first content, or closes when it is empty;
    - anything liftable is picked up.
  - If the object is too heavy, the screen says so.
  - With nothing in reach, A keeps its usual meaning.
- **B with empty hands** (player, 2026-12-16):
  - **standing on** a lying item (within 16 px of the hero's feet, whatever way he faces) picks
    it up: a native item goes to the ring, a small object (a pick box at most 12 px tall:
    stone, firewood) is carried;
  - otherwise, ahead in reach: a lying item, a shut chest (opens), or an open chest's first
    content.

  Something to hit comes first: with a monster close by, or anything breakable ahead (rock,
  grass), B swings as before (`monk_rock_sprite`: a Monk on a forest stone punches the rock).
  That press never reaches the game (no swing). Barrels and other big objects are left to the
  swing, so B still breaks them. Lifting those and putting away stay on L2 + A. The first time
  the hero stands on an item, the screen shows "B: pick up". Test: `object_b_pickup`.
- **B while carrying** throws. Hands that are full never swing.
- The buttons used are hidden from the game and from the other moves until released.
- Pad 2 and the AI use the same dispatcher through `object_interact <who>` and
  `object_throw <who>`. A pad-2 chord is not wired yet.

## Commands

`object_spawn <kind> [x y [item]]`, `object_spawn <kind> rel dx dy`,
`object_spawn item <name|id> [x y | rel dx dy]`, `object_catalogue`, `object_list`,
`object_inspect <id>`, `object_remove <id>` (contents fall out first),
`object_interact [who]`, `object_throw [who]`,
`object_do <who> <action> <id> [target]` (`pick_up`, `put_down`, `put_in`, `take_out`,
`open`, `close`, `throw`, `lock`, `unlock`), `object_insert <id> <container>`,
`object_drop_item <item> [who]`, `object_damage <id> <n>`, `object_destroy <id>`,
`object_move <id> <x> <y>`, `object_reset_map`, `object_debug on|off`.

## Checks

- **Unit tests.** `make test-som-object-actions` covers:
  - catalogue rows, and planned kinds refusing to spawn;
  - stable ids;
  - pick up, carry across a map change, and put down;
  - weight: the Monk lifts and the boy cannot; hands full; out of reach;
  - P1/P2/P3 each holding their own object;
  - native item to the ring, with rollback when the ring is full;
  - stack capacity;
  - lids, locks, capacity, loops and nesting;
  - take out, and native items taken out going straight to the ring;
  - a broken chest spilling its contents once while a nested crate keeps its own;
  - format-2 round trip, format-1 load, and repair;
  - flight: landing, a 2-px wall, a single monster strike, a barrel breaking a crate, a map
    change;
  - queries; chest, icon and placeholder decoding.
- **Phase-1 tests.** `make test-som-world-objects` still passes.
- **Real ROM** (map 52 field state):
  - `object_chest`: through the real pad, L2 + A opens the native chest, lifts the stone,
    puts it in and takes it out. B throws the stone, which strikes the chest. L2 + A puts a
    lying Candy into the ring.
  - `object_throw`: the Swordsman is refused the barrel ("too heavy"). The Monk lifts it
    and throws it, and the monster takes 18. Then a stone throw does 14.
- **Regressions.** `barrel_monk`, `barrel_glove`, `barrel_contents`, `barrel_girl` and the
  Iron Fist `monk_rock_monk/glove/axe/grass` scenarios all pass.

## Cost (Steam Link A9, 2026-12-02, game closed, `build/som-object-bench-arm 400`, two runs)

The bench is `tools/bench/som_object_bench.c`. It covers the drawing with depth occlusion,
the context choice, collision for 12 actors, three swings, flights and shatters.

| case | 256 x 224 | 512 x 448 HD |
|---|---|---|
| no object on the map | 3 µs | 10-14 µs |
| 20 objects on screen | 0.59-0.61 ms | 1.21-1.26 ms |
| 20 objects, 4 flying | 0.65-0.84 ms | 1.33-1.42 ms |
| 20 objects, 4 shatters | 0.77-0.79 ms | 1.45-1.47 ms |
| 50 objects on screen | 1.55-1.63 ms | 3.52-3.60 ms |
| 64 objects on screen (registry max) | 2.0 ms | 4.45-4.57 ms |
| 64 objects, 8 flying, 4 shatters | 2.37-2.41 ms | 4.73-4.83 ms |

- Clipping to each picture's opaque box cut the 20-object case from 0.73 to 0.60 ms. A
  realistic room holds a handful of objects, about 30 µs each, so the cost is affordable.
  A full screen of 50+ is not.
- The next levers are:
  - colours converted once per picture and pixel format instead of once per object per
    frame;
  - opaque runs per row instead of per-pixel transparency tests;
  - the actor-in-front test done once per row.
- There are no 100-object measurements because the registry holds 64.
- **Draw cap.** At most 16 objects are drawn a frame (`SOM_OBJ_DRAW_MAX`). Carried and
  flying objects are always drawn, then those nearest the pad-1 hero. Undrawn objects still
  collide and can be hit, but they are the farthest away. The log says
  `WORLD N objects on screen: drawing the nearest 16`. Worst case on the A9: about 0.5 ms,
  or 1 ms in HD (scenario `object_draw_cap`).

## Not done yet (later waves)

- Planned kinds have no art or rules yet: furniture, surfaces, light sources, food
  preparation.
- No eating straight from the world. A lying Candy goes to the ring and is used from there.
- No pad-2 chord. AI companions do not choose object actions on their own yet; the query
  API is ready for that.
- No fire reactions yet. No ownership events or theft; the `owner` field is stored.
- Only the maps listed in `som_pop_maps` have population profiles (see below).
- No sound (see phase 1).

## Semantic recognition and population

`som_tile_semantics.h` reads what the tiles of the loaded map are, and `som_population.h`
furnishes the map from that. The proxy runs both once per map load, 45 frames after the
map settles. It runs them again only when the map's pieces change, which shows as a new
layer checksum, checked every 30 frames.

- **Source.** The map the game keeps in WRAM: tile ids at 7F:0000 (layer 1) and 7F:4000
  (layer 2), 4 attribute bytes per id at 7F:B800 and 7F:BC00. The tile set is the map
  header byte 2 & 0x3F. Nothing is read from the picture and no second map copy is kept.
- **Furniture.** Signatures are (tile set, picture layer, ids). Collision is read from the
  walking layer: in the houses the furniture is drawn on layer 2 while the party walks on
  layer 1. Verified on tile set 10 (Gaia's Navel, Dwarf Village houses 292-297): table,
  bed, counter (any width), left and right chairs.
- **Wall feet.** Every third open cell under a wall is a storage or lantern anchor.
- **Protected cells.** Triggers, doors and return tiles, and their 8 neighbours, never get
  an object.
- **Profiles.** Each map in `som_pop_maps` has a profile (inn, shop, blacksmith,
  residential, cave). Clusters per profile and anchor type place a lit candle and native
  consumables on tables and counters, and barrels, crates, stones and lanterns at wall
  feet. Unlisted maps get only the everywhere clusters on recognised tables and counters.
  The village square 287 and the Tropicallo room 290 are left alone.
- **Stable keys.** Each placement has a key built from (anchor id, rule, slot). The anchor
  id comes from map, type and tile, never from scan order. A key is stored in the world
  file (format 3, `P` lines) once its placement is decided, made or rolled out, and is
  never generated again. An eaten Candy, a broken barrel or a moved candle stay that way
  after leaving the map, reloading or changing the rules. New rules add new keys.
- **Navigation.** Solid objects go only on open cells, never on protected cells, never
  within 32 px of an actor. They are also refused when a flood fill from the entries
  would lose more than the object's own cell.
- **Light.** Lit candles and lanterns, carried ones included, add lights to the frame's
  light scene (`som_light.h`). The stealth exposure reads that scene too. A light inside
  a container gives none. The darkness classes' snuff (Up, Up + X) puts out world lights
  within 112 px, and they stay out.
- **HUD.** Objects are clipped above the party HUD, which is found from the portraits in
  OAM.
- **Cost.** Recognition plus population is 44-102 µs on x86, once per map load. It has
  not been measured on the A9.
- **Commands.** `tile_inspect [x y]`, `tile_semantics_list`, `populate_stats`,
  `populate_map [profile]`, `populate_clear_generated`. `goto_map <map> [transition]`
  changes maps through the game's own event (debug and tests).
- **Tests.** `make test-som-population` uses a synthetic map. The real-ROM check is
  `tools/som_headless/scenarios/semantic_inn.txt`, which starts from a state inside
  map 292.
- **Placeholders.** Candle and lantern art is a labelled placeholder: SoM has no native
  picture for either.
