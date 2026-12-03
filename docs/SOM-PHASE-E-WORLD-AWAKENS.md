# Wild Kingdom II: The World Awakens

Continuation of `docs/SOM-PHASE-E-WILD-KINGDOM.md` on `feature/som-phase-e2-wild-kingdom`.
It is not merged into main. Raids stay off.

Evidence labels used below:
- **authored**: written by hand in `src/som_ecology.h`.
- **headless**: the real Turbo ROM in the x86 harness (`tools/som_headless`).
- **measured**: a number read from a run.
- **inferred**: reasoning from data, not checked in play.
- **live**: played on the Steam Link. Nothing in this pass is live yet.

## Wave A status (2026-12-03)

| Encounter | Map | Faction / class | Members (record -> species) | Status |
| --- | --- | --- | --- | --- |
| goblin woodland camp | 23 | goblin / Shaman | 8 Ma Goblin (general), 9/16/4 Chobin Hood | authored earlier, headless `wild_camp`, `wild_camp_state` |
| werewolf den | 31 | wolf / Hunter | 2 Werewolf (general), 4/5/6 Werewolf | authored, headless `wild_wolf_den` |
| barrow of the restless | 28 | undead / Shaman | 3 Beast Zombie (general), 4/7/8 Ghoul | authored, headless `wild_barrow` |
| goblin war band | 286 | goblin / Warlord | 0 Goblin (general), 8/6 Ma Goblin, 5 Chobin Hood | authored, headless `wild_war_band` |
| imperial patrol | 42 | imperial / Knight | 20 Dark Knight (general), 22/41/42 Armored Man | authored, headless `wild_imperial` |

Each of the four new scenarios enters the map by the game's own transition and makes no HP
pokes and no debug spawns. The game spawns the camp, its supplies are placed, and the general
is named and elected from its own record. Logged names in the headless runs: Fenra the Grey
Hunter, Sorrow the Pale, Rakka Totem Warden, Falk the Steadfast.

Supplies per camp (keyed world objects, placed once per world, refused on blocked ground):
- Werewolf den: stones and what a traveller left (Medical Herb, Candy).
- Barrow: two lit candles, grave stones, a chest with Chocolate, a Medical Herb.
- War band: a lit lantern, barrels (one with Candy), a crate, a chest with Chocolate.
- Imperial patrol: crates, a lit lantern, a barrel, a chest with a Medical Herb.

Headless results:

| Camp | Supplies made | Supplies refused |
| --- | --- | --- |
| werewolf den | 4 | 1 |
| barrow | 5 | 1 |
| war band | 5 | 1 |
| imperial patrol | 5 | 0 |
| map 23 camp | 8 | 0 |

## Wave B status (2026-12-03): the encounter compiler

`som_eco_compile` in `src/som_ecology.h` builds camps from the ROM's own map records. It runs once
at ROM load, before any record is patched, in C (no Python, no network), and adds them to the
table after the authored encounters.

On the Turbo ROM with seed 0 it makes 45 camps on 31 maps, 50 encounters in all:
- headless, measured: `ecology_scan`;
- unit test, real ROM: `SOM_ROM=... build/som-ecology-test`.

**Determinism and seeds** (honest scope):
- The layout is a pure function of the ROM's record bank (FNV-1a of bank C8) and a seed.
- It is fixed per installation, not per save. The compiler runs at ROM load, before a save file
  is chosen, because the game reads the records when it loads a map.
- Seed sources, in order: `FLXTR_SOM_ECO_SEED`, then `som_ai_ecology_seed` in the cores folder
  (decimal or 0x hex), then 0.
- The same ROM and seed give the same camps and ids; the test compiles twice and compares bytes.
- Seed 7 gives a layout that shares no id with seed 0.
- A general whose camp is not in the current layout is never elected.
- Marker `som_ai_ecology_generated_off` turns the compiler off; the authored camps stay.

**Stage A (ROM prep) constraints:**
- Maps:
  - combat map, at most 48 records (the game's object cache);
  - no boss record (0x57-0x7F);
  - no monster record gated by a story flag (scripted fights, scenes);
  - no NPC record gated by a story flag (story rooms);
  - at least 6 ordinary monsters;
  - some transition leads in;
  - native level 4 or more (the first rooms stay vanilla);
  - no authored camp.

  Out of 276 combat maps, 45 qualify and 31 get a camp.
- Records keep their tiles: every member stands on a spawn point the game itself uses. Only
  species change, so no terrain guess is needed.
- Cohorts: a general and 2-3 later records within 10 tiles; one general per cohort of up to four.
  The general is the cohort's lowest record, because slots fill in record order.
- Spawn window, preferred: the general within 12 x 10 tiles of an entry's start tile, at least 5
  tiles away (the first cut put the party inside a barrow on map 20), with at most one lower record
  in that window. `entry` keeps that transition; 0xFFFF means none, and such a camp appears after
  the party kills nearby monsters (the game refills from records near the camera).
- One camp per map, a second on maps with 12+ ordinary records, 12+ tiles from the first.
- Factions by the map's native level, chosen among the fitting ones by the seed. Verified fighters
  only:

  | Template | Levels | General | Members |
  | --- | --- | --- | --- |
  | goblin camp | 4-24 | Goblin 0x0B | Ma Goblin, 2 Chobin Hood |
  | goblin hunting party | 4-24 | Ma Goblin 0x0E | 2 Chobin Hood, Ma Goblin |
  | werewolf pack | 5-34 | Werewolf | Werewolves |
  | restless barrow | 10+ | Beast Zombie | Ghouls |
  | imperial outpost | 30+ | Dark Knight | Armored Men |
  | ninja hideout | 30+ | Dark Ninja | Dark Ninjas |

- Ids: `0xD0000000 | mix(layout, map, general record)`. Authored ids are 0xEC...

**Stage B (map init) constraints:** `som_eco_place_prop`.
- A supply goes on its spot when that tile is open.
- Otherwise it goes on the nearest open tile within two tiles, in a fixed ring order.
- Never on a member's spawn tile (a solid prop must not wall a monster in) or a tile another
  supply took.
- Before this, three camps lost one supply each. Now every camp in the seven scenarios places all
  of them; 1-2 per camp are moved.

**Developer commands** (`cmd`, debug/headless):
- `ecology_scan` lists every encounter: id, authored or generated, map, faction, class, centre,
  entry, members `record:from>to` with `*` on the general, and NOT APPLIED when skipped.
- `ecology_visit N` takes the game's own transition to encounter N's map, by its entry when
  known.

**Headless:** `wild_generated` visits four generated maps from one field snapshot (a whole-state
`load`, not an HP poke):

| Map | Camp | Elected (species) |
| --- | --- | --- |
| 20 | barrow + werewolf pack | barrow general (Beast Zombie) |
| 85 | goblin camp | Goblin warlord |
| 61 | barrow + ninja hideout | both, in one visit |
| 68 | goblin hunting party | Ma Goblin |

All six Wave A scenarios still pass.

**Measured cost:** 0.61 ms per compile on x86. On the Steam Link A9: 13.2 ms, once per ROM load
(the Link's ROM gives the same 45 camps; the game was not running). Per frame: unchanged, record
ownership checks on encounter maps only. Up to 64 generals (`SOM_GEN_MAX`), generals text 24 KiB.

## How the maps and records were chosen (databases)

`~/data/som-db/som.sqlite` now has `map_header` and `map_record` for both ROMs (header table
C8:7000, som-decomp `docs/maps.md` sections 2 and 10) and the view `v_map_monsters`.

- Turbo has 276 combat maps. 95 of them hold ordinary monster records; map 183 is not a real map
  and is left out.
- Wolf, inferred: map 31 is next to maps 196 and 303, where the game keeps its own scripted
  Werewolf records (flag 0x17).
- Undead, inferred: map 28 is the forest next to map 31. Zombie has native scripted records only
  in the Witch Castle maps 161-165 (story maps, not used).
- Goblin war band: map 286 already holds the game's only ordinary Goblin record.
- Imperial: inferred from Armored Man, Dark Knight and Dark Ninja sharing the scripted records of
  maps 382-390. Map 42 is a mid-game fortress hall (levels 39-50) where Dark Knight spawns from
  ordinary records. It is a fortress in the screenshot.
- Open ground for the members came from the tiles the party has walked
  (`~/.local/state/flxtr/som-ai.sqlite`, `walked_cells`). Members are only moved onto walked
  tiles. On map 42 the members keep their own row.

## Verified native facts added in this pass

**Species that fight** (headless, measured): all ten records of map 130 were patched to one
species, and the level-5 boy stood still for 300 frames.

| Species | Moved | Hurt the boy |
| --- | --- | --- |
| Beast Zombie 0x35 | yes | yes (98 -> 0) |
| Armored Man 0x3E | yes | yes (98 -> 0) |
| Dark Ninja 0x48 | yes | yes (98 -> 0) |
| Ghoul 0x36 | yes | not within 300 frames; spawns from ordinary records natively (maps 44/45) |
| Dark Knight 0x4E | yes | not within 300 frames; spawns from ordinary records natively (map 42) |
| Zombie 0x12 | no | no; never used as a fighter |

**Record identity, both ways** (headless, measured). On map load the game copies a map's records
in order into 16-byte cache slots at 7E:C800. When it creates an actor from cache slot `c`:
- the actor gets `16 * c` at +0x034;
- the cache slot gets the actor's offset (0x0600 + 0x200 * monster slot) at +0x02;
- bit 7 of cache +0x00 marks the slot active.

`som_eco_actor_record` accepts an actor only when both directions agree. This is the ownership
contract: an actor belongs to an encounter if and only if it was made from one of the
encounter's member records on the encounter's map.

**A Goblin promotes its allies** (headless, measured, no proxy feature involved). On map 130, with
one Goblin and nine Chobin Hoods, the Goblin turned the Chobin Hood beside it into a Ma Goblin
(level 11, HP 300). The game changes that actor in place:
- the new actor reads +0x034 = 0;
- cache 0 still points at the Goblin.

A one-way check would have taken the promoted Ma Goblin for record 0 (the war band's general).
The two-way check does not. A promoted actor is not a camp member: it is not held to the camp's
level and is never elected.

**Spawn window** (headless, measured, consistent with som-decomp C0E0EB). On a combat map with 4
or more records, the game fills its three slots only from records near the camera:
- when the map loads;
- again after a kill.

The first werewolf den, 6 tiles further east, got one werewolf on entry and never the others. The
den now lies inside the entry window. Slots fill in record order, so each new camp's general is
its lowest record.

## Changes

- `src/som_ecology.h`:
  - Four encounters.
  - Species capabilities for the six species above, with an `SOM_SPC_UNDEAD` tag.
  - Faction 5 is shown as "imperial".
  - `som_eco_next_for_map` and `som_eco_by_id`, so several encounters can share a map (Wave B).
  - `som_eco_apply` fills per-encounter applied flags. The 32-bit mask is gone.
  - `som_eco_actor_record`, `som_eco_member_of`, `som_eco_general_record`.
- `src/som_general.h`: an encounter general is elected only from the actor made from its own
  record, so a pack of one species still has exactly one leader.
- `src/som_ai_proxy.c`:
  - Camp supplies are placed for every applied encounter of the map.
  - Level holding and the enemy-scaling skip go by record ownership, not by species.
- Tests:
  - `tests/som_ecology_test.c` covers the table (distinct ids, one general each, fighters only,
    no shared record) and ownership, including the promoted case. With `SOM_ROM=<turbo.smc>` it
    checks that all five encounters apply to the real ROM.
  - `tests/som_general_test.c` covers election by record.
- Scenarios: `wild_wolf_den`, `wild_barrow`, `wild_war_band`, `wild_imperial`, all headless and
  passing. `wild_camp` and `wild_camp_state` still pass.

## Known limitations and next steps

- Balance, measured but only once: in `wild_war_band` the idle level-5 boy fell to the war band
  within 10 s, while the general was held to level 9. Ghouls can turn the boy into a moogle on
  map 28: their level is held, their abilities are not.
- Not run as natural-play balance tests: nobody fights back in these scenarios.
- One prop is refused in three camps (blocked tile). The camps keep their other supplies.
- Successors still come from visit counts, not world time (Wave E).
- Generated camps are not balance-tested: on mid-game maps the level-5 test boy falls quickly.
  Members are held to party level + 2, but their abilities and numbers are not.
- Story exclusion is by record flags only. A map whose story lives in its event scripts
  (`docs/cutscene-engine.md`) could still get a camp; none is known yet.
- Ninja (Dark Ninja fights, 0x48) has no encounter yet.

## Next

- Wave C (physical world: item catalogue, population, loot, per-faction camp props), then
  Wave D (enemy disciplines) and Wave E (persistent ecology: world time, recruitment, territory).
