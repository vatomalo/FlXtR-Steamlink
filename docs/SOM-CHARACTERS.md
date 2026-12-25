# SOM Ultimate: characters as data

Everybody can have a look of their own: the heroes, villagers, merchants,
guards, arena fighters, generals. Who they are is data in `assets/characters/`;
one compiler turns it into what the core reads, one generator makes the people
nobody wrote, one renderer draws them in the creator and in play.

| Part | File |
|---|---|
| What people edit | `assets/characters/**/*.json` |
| Rules of the files | `assets/characters/schemas/*.schema.json` |
| Checks, compiler, CSV, bulk edits, sheets | `tools/som_characters.py` |
| Compiled (do not edit) | `assets/som_looks/*.look`, `src/som_look_base.h`, `src/som_character_base.h` |
| Generator, outfits, what a save keeps | `src/som_character.h` |
| Drawing one person's picture | `src/som_char_render.h`, `src/som_npc_look.h` |
| Finding people in play, cache, creator, commands | `src/som_character_play.h` |
| JSON in the creator | `src/som_char_json.h` |
| Per-sprite hook in the emulator | `patches/snes9x2005-flxtr-zzzzzzzzzzzz-obj-own.patch` |

Nothing here holds pictures of the game. Heads and bodies come from the
player's own ROM while playing; the clothes and pieces are drawn for SOM Ultimate.

## Files

| Folder | Holds |
|---|---|
| `clothing`, `hairstyles`, `faces`, `accessories` | the pieces, by slot; `presets/packs` says which pack has which |
| `bodies` | body families: whose skeleton, which slots and colours work on it |
| `palettes`, `generators`, `generators/regions` | tones, hairstyles by age and sex, the looks of nine kinds of place and their maps |
| `occupations` | clothes by job and occasion |
| `factions` | colours, marks by rank |
| `npcs` | people somebody wrote |
| `presets/templates.json` | looks to put on anybody in the creator |

A person (`npcs/potos.json`):

    { "id": "potos.blacksmith.01",
      "name": "Tobin",
      "class": "villager",
      "bind": [{"map": 131, "record": 9, "kind": "C4"}],
      "body": "human.man",
      "occupation": "blacksmith",
      "skin": "#B88968",
      "build": "broad",
      "face": {"eyes": "eyes.narrow", "eye_color": "#6A4428", "eyebrows": "brow.strong", "beard": "beard.full"},
      "hair": {"base": "head.b2", "color": "#8C4A2C", "highlights": "#C06A34"},
      "outfits": {"work": {"top": {"asset": "top.apron", "color": "#7A5030"}, "legwear": {"asset": "legs.trousers", "color": "#4A4A5C"}, "boots": {"asset": "boots.high", "color": "#50382C"}, "head": null, "gloves": {"asset": "gloves.long", "color": "#3E3634"}}, "casual": {"top": {"asset": "top.vest", "color": "#5E7A34"}}},
      "accessories": [{"asset": "ear.hoop", "side": "left"}]}

Only what is written is fixed. The rest (outfits, proportions, colours) follows
from the seed. `bind` is where the game has them: map, record, kind. Regions are
named by how they look, because the maps' town names are not recorded anywhere.

## Working on them

    python3 tools/som_characters.py validate
    python3 tools/som_characters.py compile            # then build the core
    python3 tools/som_characters.py sheet --map 131 -o sheet.png
    python3 tools/som_characters.py generate --map 113 --write
    python3 tools/som_characters.py csv-export --map 131 -o potos.csv
    python3 tools/som_characters.py csv-import potos.csv
    python3 tools/som_characters.py bulk skin '#A07050' --where faction=town
    python3 tools/som_characters.py regen hair face --where occupation=guard
    python3 tools/som_characters.py duplicates --map 131 --map 113

CSV columns: `id,name,body,hair,skin,hair_color,outfit,faction,seed` and, when
wanted, `occupation,map,record,kind`. An empty cell changes nothing. `outfit` is
an occasion or a job; `seed` is hexadecimal (`0x..`) or a plain number. An import
with a mistake in it writes nothing. JSON is the authority.

`validate` refuses: ids used twice, assets, hairstyles, bodies, jobs or factions
that do not exist, bad colours and sides, pieces in the wrong slot or on a body
that cannot wear them, unknown fields; it reports missing directions and
animations. Sheets need the player's ROM and stay in `build/`.

## In play

A person is `class + key`; a villager's key is made of map, record and kind, never
of the actor slot. The same key gives the same seed, and the same seed the same
person. So nothing is stored for people nobody changed, and they are the same
after a door, a save state or a restart. Changed people are kept as differences
in `som_progress/` beside the save and in the save state's `PEOP` section
(24 KB, several hundred people). Older states load; older cores skip the section.

Occasions: work, casual, sleep, formal, combat, regional, disguise. The hour, the
game being played and the class of person choose, when a map is entered. Generals wear marks of their side that
grow with rank, and scars from meeting the party.

| Body family | What can be changed |
|---|---|
| `human.*` (boy's, girl's, sprite's skeleton) | everything the heroes have |
| `folk.*` (the game's own picture: children, elders, some others) | dyes and a few pieces |
| `beast.*` (monsters, generals) | marks at the crown |

If a sprite's tiles cannot be matched, if the emulator core has no per-sprite
hook, or if an asset is missing, the game's own picture is shown, dyed where
possible. `FLXTR_SOM_NPC_LOOKS=0` turns all of it off.

## Creator

In play, the creator has a page CHARACTER: WHO goes through the party and the
people on this map; then body, work, side, age, outfit, template, a new seed,
and AS BORN. A second page, CLOTHES, is for people of the world only: heroes find
their clothes. Rows that do nothing on a body are not shown.

EXPORT writes `som_looks/character-ID.json`, a whole person that can be put into
`assets/characters/npcs`. IMPORT reads `som_looks/import.json` onto whoever is
open (the old `import.txt` still works).

## Tests

`make test-som-npc-look` (generator, kept changes, JSON), scenarios `npc_looks`,
`people_door`, `people_creator`, `people_file`, `people_general`. Steam Link,
Potos street, 2026-12-25: 0.5 to 1.6 ms a frame.

## Not there

- Hero bodies cannot be swapped (the sprite with the boy's body).
- Work, casual (evenings), formal (the Court) and combat clothes change by
  themselves. Sleeping, regional and disguise exist and can be chosen in the
  creator (WEARS); no event puts them on yet.
- Story characters with their own pictures keep them.
