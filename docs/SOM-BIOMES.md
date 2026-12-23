# Biomes

`src/som_biome.h` is the one table every generated place is made from. A biome
names maps of the game to learn from. The generator (wave function collapse,
`som_native_town.h` on top of `som_mapgen.h`) takes its tiles, neighbour rules
and proportions from them at run time, out of the player's own ROM. No art is
shipped and none is written into the repository.

## The lands

| Land | Name | Learned from maps | Layout | Kind | Danger | Dark |
|---|---|---|---|---|---|---|
| `forest` | Green village | 102, 54, 23 | open | nature | none | - |
| `jungle` | Deep woods | 40 | open | nature | spores | - |
| `snow` | Snow village | 228, 77, 76 | open | nature | frost | - |
| `desert` | Oasis | 89, 98 | open | nature | heat | - |
| `swamp` | Lily marsh | 103, 195, 136 | open | nature | spores | - |
| `mountain` | Canyon | 64 | open | nature | falling rock | - |
| `volcanic` | Ember court | 64 (looks of 160) | open | nature | heat | - |
| `coastal` | Shallows | 25, 109 | open | nature | none | - |
| `ruins` | Buried hall | 111, 20 | open | sacred | falling rock | - |
| `imperial` | Imperial city | 114, 115 | open | settled | none | - |
| `blossom` | Blossom wood | 52, 106 | open | nature | none | - |
| `cavern` | Old mine | 292, 285 | rooms | underground | falling rock | 45 % |
| `springs` | Underground springs | 278, 277 | rooms | underground | none | 35 % |
| `icecave` | Frozen cave | 370, 285 | rooms | underground | frost | 40 % |
| `temple` | Flooded temple | 412, 416, 413 | rooms | sacred | none | 30 % |
| `castle` | Castle halls | 304, 303, 302 | rooms | settled | none | 35 % |
| `subway` | Sunken station | 42, 43 | rooms | tech | sparks | 45 % |
| `fortress` | Sky fortress | 244, 249, 248 | rooms | tech | sparks | 40 % |
| `ship` | Sand ship | 98, 99 | open | tech | none | - |

Each land also has its own song and a list of the monsters the game itself puts
on that tile set.

## Which mode uses which land

| Mode | Lands | What the land changes |
|---|---|---|
| Town of Shadows | all 19 | map, darkness, song |
| Expedition (Watts, "Trek") | all 19 | map, monsters, champion, dangers, darkness, song, loot |
| Luka's region (maps 500-502) | its own forest only | - |
| Arena (map 361) | its own room only | - |
| Shadow Rivalry | still on its board, not in a native place | - |
| Wild Kingdom | camps on the game's own maps | - |

Luka's region leaves by an exit piece copied out of map 129, and its rooms are
rebuilt when a save state is loaded. Other lands have no such exit piece, so
moving it to this table needs a new way out and a new state record first.

## Dangers

Only the Expedition uses them so far. A ring marks the ground first; after a
moment it strikes whoever still stands there, monsters too. It never takes a
hero's last HP. An Artificer in the party turns sparks against monsters.

## Rules a generated place must keep

- every monster and person stands on ground the arrival can reach;
- a person or the way out is never behind something drawn over it: places where
  less than 60 % of the floor is in sight are made again;
- indoor lands are planned as a hall with rooms and corridors, then filled;
- the same seed, land and generator version give the same place; the cache file
  name carries all three.

## How the lands were chosen

`tools/som_biome_audit.c` reads the maps of a ROM (394 in Turbo): tile set, walkable share,
largest connected floor, monsters, people, and whether the generator can learn
from it. Its pictures were looked at before a map was taken; they hold the
game's art and stay out of the repository.

- Dropped: the Mana sanctuary (tile set 0x1E). Its leaves are drawn over
  people.
- Map 160 (the volcano) is too narrow to learn from, so `volcanic` learns from
  map 64, which has the same tiles, and takes its looks from 160.

## Checks

- `tests/som_biome_test.c ROM`: every land, open and planned, on many seeds.
- `tests/som_expedition_test.c ROM`: a full, reachable set of monsters per land.
- Real-ROM scenarios `shadow_biome_*` and `expedition_land_*`.
