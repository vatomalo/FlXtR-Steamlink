# Phase E-II: Wild Kingdom (enemy ecology)

Branch `feature/som-phase-e2-wild-kingdom`, from main `0562f3a`. "Real ROM" means the
headless harness on the Turbo ROM (x86 snes9x2005). Nothing here has been played live.

## Status (2026-12-02, second pass)

| Item | Status |
| --- | --- |
| Native actor budget | Verified: 3 monster slots (7E:E600/E800/EA00). No 4th combat slot: a cohort is 1 general + 3 visible members, the rest stay ordinary records |
| Spawning other species | Verified: patch the map's object records at ROM load (`src/som_ecology.h`). Runtime re-skin rejected (garbles art) |
| Which humanoids fight | Measured, see below. Kid Goblin is passive and never used as a fighter |
| **Goblin woodland camp, map 23** | **Works on the real ROM in ordinary play**: named general, 3 archers, 8 camp supplies, kill, persistence, successor (`wild_camp` scenario) |
| Encounter generals | `som_general.h` v3: persistent id, faction, class, status (alive/dead), generation, title; per-save |
| Imperial patrol, werewolf pack, undead crypt | Not started (see Plan) |
| Goblin village 133 | Left as the story's scene room |
| Raids | Still off (red-screen regression not investigated in this pass) |

What is real-ROM verified (x86 headless, Turbo ROM, booted from a save, no debug command makes the camp):

1. At ROM load four ordinary records of map 23 become a Ma Goblin (0x0E) general and three Chobin
   Hood (0x03) archers in the clearing west of the bridge (tiles 62-68, 88-92). Every record is
   checked byte for byte first; another ROM skips the encounter (`ECOLOGY ... skipped`).
2. Walking in: the game spawns, draws and runs them itself. The archers shoot the boy; the general
   walks to him and hits. The camp's 8 supplies appear (lantern, 2 barrels, crate, chest, Candy,
   Medical Herb, stone) as keyed world objects.
3. The general is named (deterministic per encounter and generation, e.g. "MOGG THE FIREBRAND"),
   elected into its slot, tinted, HP x (2 + rank) / 2, and labelled above its head.
4. Camp members are held to party level + 2 (general + 4): HP and strength scaled down from the
   species' ROM level, once per spawn; the general enemy scaling skips them.
5. The boy's sword kills it: `DEFEATED ... nemesis sword ... DEAD`.
6. Leaving and returning: supplies kept (`made 0, kept 8`), the general stays dead and is not
   elected. One more visit: a successor, another name, generation 1, is elected.

Screenshots of these runs are listed in the commit message of this change; they are real frames
from the harness, not mockups. Not played live on the Steam Link or Android yet.

## Verified native facts

**Monster slots.** Three, each 0x200 bytes at 7E:E600 + 0x200 * k. On a combat map the game gives
them fixed large graphics buffers (som-decomp `docs/maps.md`, the 00ED bit 7 path), so any
ordinary species spawned by the game into a slot draws correctly.

**Runtime re-skin does not work for this.** Writing a new id into +0x180/+0x1E7 with
+0x1FA bit 0 (the Necromancy path) makes the game reload program, palette and stats, but a
Rabite re-skinned to Kid Goblin on map 130 drew with corrupted tiles. That was true whether
the three slots changed on the same frame or 30 frames apart.

**Map object records** (ROM 0x80000 + word(0x87000 + 2 * map) is the 8-byte header; the 8-byte
records follow until the next map's header):

| Byte | Meaning |
| --- | --- |
| +0 | story flag index (value at 7E:CF00 + index) |
| +1 | min << 4, max |
| +2, +3 | tile x, tile y (bits 0-6) |
| +4 | facing (bits 7-6), layer (bits 5-4) |
| +5 | kind (monsters below 0x57) |
| +6, +7 | event word |

A record spawns while min <= flag <= max. Ordinary monster records read
`00 0F x y 40 id 01 C0`. Changing the kind byte through `som_ai_rom_patch.txt` makes the game
spawn, draw, stat, kill and refill that species itself. Verified with all ten records of map
130 changed to Kid Goblin (0x06): the goblins were clean, had weapon row 81, and their slots
refilled after a kill.

**Combat map flag.** Header byte 7 is 0xFF on every combat map checked (16, 23, 28, 52, 129,
130, 284). Towns, rooms and scene rooms have small values (Potos 0x10, inn 292 0x1B, goblin
village 133 0x16). Patching 133's byte to 0xFF sets 7E:00ED bit 7 on entry. Its goblins then
spawn with stats (level 7, HP 128), and the boy's swings damage and kill them.

**Map 133, the goblin village** (totem pole in a ring of campfires): a scene room. Its eight
Kid Goblin records are the capture scene's actors (flag 0x0A, range 1-2). It has no event list
and no exits, and is entered only by script 0x4E8 from map 16 (flag 0x11 >= 11, flag 0x2E = 0).

**Which humanoids fight** (each spawned from patched records on map 130, the level-5 boy next to
one for 300 frames, enemy tactics on "classic", 2026-12-02):

| Species | Moved | Hurt the boy |
| --- | --- | --- |
| Kid Goblin 0x06 | no | no (+0x1C stays 0x40) |
| Goblin 0x0B | yes | yes (98 -> 47) |
| Ma Goblin 0x0E | yes | yes (98 -> 0) |
| Chess Knight 0x19 | yes | yes (98 -> 39) |
| Chobin Hood 0x03 | yes | yes, arrows (98 -> 56) |
| Werewolf 0x1F | yes | yes (98 -> 0) |

`som_eco_species_caps` holds exactly these facts. `+0x1ED` is the bite cooldown of the Rabite only,
so the generals code now touches it for the Rabite only (`SOM_SPC_BITE_GAUGE`).

**Open problem (133 only).** On 133, even as a combat map with records rewritten to the ordinary form
(`40 .. 01 C0`) and header byte 4 = 0x80, the goblins' AI command area (+0x140..+0x153) stays
zero: they never act. Kid Goblins patched onto map 130 do run AI (+0x140 = 40 04, later C1 05)
but stay passive (+0x1C = 0x40) and did not hurt the boy in 10 s of contact. Native Kid Goblins
on map 289 also stood still for 6 s. Cause not yet found.

**Species levels** (ROM D0:1C00 + 29 * id, byte 0): Rabite 1, Kid Goblin 5, Chobin Hood 7,
Werewolf 9, Goblin 12, Chess Knight 12, Zombie 13, Specter 27, Armored Man 34, Dark Ninja 36,
Dark Knight 40. Imperial-looking soldiers are mid-game only, so an early Imperial patrol would
break balance.

## Design of this pass

- **Encounters** (`som_ecology.h`, pure, `make test-som-ecology`): authored per verified map: map,
  faction, general class, camp centre, level band, member record changes (index, expected x/y/kind,
  new x/y/kind, role) and camp props. Applied to the ROM copy before the core loads it; nothing per
  frame writes an actor slot. Marker `som_ai_ecology_off` turns it off.
- **Generals v3** (`som_general.h`, file tag `SOMGENERALS 3`; v1/v2 still load): id, faction, class,
  status, generation, title. Legacy generals (id 0: the Rabbite Elite, the cohort captains) behave as
  before and stay behind `som_ai_generals_enable`; encounter generals need no marker.
- **Lifecycle**: a killed encounter general is DEAD and is never elected again; after
  `SOM_GEN_SUCCESSOR_VISITS` (2) visits to its map the camp names a successor (new generation, new
  name, rank 1, no memory). A win or escape keeps it alive (rank up on a win, as before).
- **Victory**: the general wins only when the whole party is down, not when the boy alone falls.
- **Attribution**: damage is credited to the boy's weapon only while he is the only hero up;
  otherwise it is counted as "unknown source" (logged), never guessed.
- **Save states** (`wild_camp_state`): a "SOMGENS3" section after the world section carries
  the encounter generals (the same text as the `.generals` file) and, after a `--live` line,
  each encounter in progress (slot, map, boosted max HP, damage so far). Loading a state
  replaces the encounter generals with the state's, so a general killed after the state was
  taken is alive again; an encounter in progress is re-attached to the general already
  boosted and tinted in the state's RAM, never elected (boosted) a second time.
- **Persistence**: camp supplies are world objects with keys derived from the encounter id, so a
  broken barrel or a taken item stays gone (E0 rules). Encounter generals are written next to the
  save's world snapshot (`som_world/<save>.generals`) when the game saves and restored when that
  save loads; a new game starts with none.

## Known limitations

- States written before the generals section existed load as before (world restored,
  "GENERALS this save state has none: generals kept").
- A dead general's camp counts a successor visit each time a state taken on its map is loaded
  (the population pass runs again after any state load, as for the world).
- Right after a state reload the headless scripted fight plays out differently (also without
  the generals section) and its HP pokes no longer win it; `wild_camp_state` therefore takes
  its state with `snapshot` (no reload) and fights before loading anything.
- Wave A added four encounters (werewolf den 31, barrow 28, goblin war band 286, imperial
  patrol 42): see `docs/SOM-PHASE-E-WORLD-AWAKENS.md`.
- The fight in `wild_camp` keeps the boy alive with HP pokes and holds the general next to him with
  `monster`: a lone level-5 boy loses to the camp otherwise.
- Breaking a camp barrel and collecting a camp item were not run as a camp scenario; they use the
  same world-object code that `world_generated_break` and `barrel_contents` verify.
- General orders (`som_general_orders`) steer subordinates of any species, unchanged in this pass.
- Steam Link A9 frame cost not measured for the camp (the Link was asleep); the per-frame work
  added is three slot checks while on an encounter map.

## Plan

1. ~~Werewolf pack; undead crypt~~ done (Wave A, `docs/SOM-PHASE-E-WORLD-AWAKENS.md`).
2. ~~Encounter generals in save states~~ done (`wild_camp_state`).
3. ~~Imperial patrol on a mid-game map~~ done (map 42).
4. A camp scenario that breaks a barrel and collects an item; A9 bench of the camp.
