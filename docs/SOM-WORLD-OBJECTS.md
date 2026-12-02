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
