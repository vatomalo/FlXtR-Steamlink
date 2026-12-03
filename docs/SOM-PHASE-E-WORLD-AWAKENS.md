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
- No compiler yet (Wave B): every encounter is authored.
- Steam Link A9 cost not measured for this pass. Per frame it adds three ownership checks
  (two byte compares each) while on an encounter map.
- Ninja (Dark Ninja fights, 0x48) has no encounter yet.

## Next

- Wave B: the deterministic encounter compiler over `map_record` (cluster ordinary records,
  one general per four, exclude boss, scene and story maps), with ids stable per ROM and seed.
- Then Waves C-E as in the spec.
