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
| `jungle` | Deep woods | 39, 41, 40 | open | nature | spores | - |
| `snow` | Snow village | 228, 77, 76 | open | nature | frost | - |
| `desert` | Oasis | 89, 98 | open | nature | heat | - |
| `swamp` | Lily marsh | 195, 103 | open | nature | spores | - |
| `mountain` | Statue court | 160, 21 | rooms | sacred | falling rock | - |
| `volcanic` | Ember caves | 348, 321, 323 | rooms | underground | heat | - |
| `coastal` | Shallows | 25, 109 | open | nature | none | - |
| `ruins` | Buried hall | 120, 117 | rooms | sacred | falling rock | - |
| `imperial` | Imperial city | 115, 114 | open | settled | none | - |
| `blossom` | Blossom wood | 52, 106 | open | nature | none | - |
| `cavern` | Old mine | 292, 321, 323 | rooms | underground | falling rock | 45 % |
| `springs` | Underground springs | 278, 286, 277 | rooms | underground | none | 35 % |
| `icecave` | Frozen cave | 370, 321, 323 | rooms | underground | frost | 40 % |
| `temple` | Flooded temple | 416, 412, 414 | rooms | sacred | none | 30 % |
| `castle` | Castle halls | 391, 384, 378 | rooms | settled | none | 35 % |
| `subway` | Sunken station | 42, 43 | rooms | tech | sparks | 45 % |
| `fortress` | Sky fortress | 244, 249, 248 | rooms | tech | sparks | 40 % |
| `ship` | Sand ship | 98, 99 | open | tech | none | - |
| `frostwood` | Frost wood | 49 | open | nature | frost | - |
| `palace` | Ice palace | 352, 359 | rooms | settled | frost | 20 % |
| `royal` | Royal halls | 36, 37 | rooms | settled | none | - |
| `moonlit` | Moonlit village | 102 (own light) | open | nature | none | 15 % |

Each land also has its own song and a list of the monsters the game itself puts
on that tile set.

## How a place gets its looks

Neighbour rules alone know no shapes: houses never came out, and most of a
place was one wall of trees round a bare square. Since version 3
(`SBIO_VERSION`) a venue is made like this:

- **Pieces, not tiles.** Every cell remembers which cell of the sample map it
  was taken from. The next one continues that piece where the rules allow it,
  the one that agrees best with all tiles within two cells
  (`somg_continue`). A region that failed tries again with more freedom.
- **Landmarks.** `snt_marks` finds the windows of a sample map with the rarest
  tiles that are whole: houses, ponds, fountains, great trees. Nothing is
  listed by hand. Up to five are set into a place before the rest is solved;
  outdoors a winding way ties each to the arrival (`snt_wind`).
- **Doors.** An event tile gives way to the plain tile that looks the same.
  Doors with a look of their own stay, at most eight.
- **Ways** (`som_ways.h`, `som_ways_play.h`). The doors, stairs and cave mouths
  a walker can reach are joined in pairs: into one, out of the other. The map
  stays the same one: the light goes out, the party and the camera travel, the
  light comes back, and people, guards and clock go on. One left over leads
  home. So does a lit ring beside the arrival, marked WAY HOME, which every
  place has: standing on it asks the mode's own Stay / Leave question. Ways are
  read from the finished place, so seeds and stored places stay valid. An
  entrance nobody can reach stays a picture. `FLXTR_SOM_WAYS=0` turns them off.
  Not in arena matches, which have their own end.
- **No seam.** The game repeats a map past its edge, so the solver treats top
  and bottom, and left and right, as neighbours. If that cannot be solved it
  gives up the sides first, then the bottom. Over half of all places have no
  seam at all; canyon, ship and imperial city mostly keep one.
- **Set pieces indoors** (version 4, `snt_build_rooms`). Each room is a large
  window of a sample map, up to 16x13 tiles, set down whole: an altar, a pool
  with its waterfall, a throne. A way is dug from each to the ground already
  joined, and the rest becomes solid. Only a room no piece fits is a plain box;
  the last tries plan bare boxes as before.
- **No seas of one detail.** A place to explore that is filled with a tile rare
  in its sample (flowers, spikes) is made again. Clearings outdoors keep room
  for whole trees round them.

Luka's region does not use any of this; its rooms are byte for byte as before.

A journey to a generated place waits up to four seconds for a running spell.
Cut off by the change of map, a spell's light stayed on the ground as pale
squares for the whole visit.

To look at every land: `som-biome-audit ROM lands OUT.png SEED [LAND...]`
(`+forest` is the forest with rooms to explore; pink and yellow checks are
moving tiles the tool cannot draw). The pictures hold the game's art and are
never committed.

## How long a place takes on the Steam Link

Live logs of 2026-12-24 (standalone core): the worker needs about ten times
the processor time of the build PC, and got only a fifth of the processor
while the party waited: 1.9 s of work took 10 s. A duel on the ship was not
ready after 45 s and was called off. Since then:

- the worker runs at nice -3 while somebody waits (RetroArch runs at -5);
- sample maps that need seconds even on a PC are gone from the table (20, 109,
  115, 98 as an oasis), and a map gets fresh dice on its own tiles before its
  peers are learned from as well;
- after 15 s (`SNT_PATIENCE_MS`) a journey, match or job moves to a quick land
  (`sbio_quick`), once per wait, instead of being called off;
- the arena makes the likely next grounds while the party walks about the
  castle or reads a result, as the Expedition does behind its gate.

Not measured on the device yet.

## Which mode uses which land

| Mode | Lands | What the land changes |
|---|---|---|
| Town of Shadows | all 23 | map, darkness, song |
| Expedition (Watts, "Trek") | all 23 | map, monsters, champion, dangers, darkness, song, loot |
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
- Map 64 (canyon stairs) is no longer used: its places were giant staircases.

## Checks

- `tests/som_biome_test.c ROM`: every land, open and planned, on many seeds.
- `tests/som_expedition_test.c ROM`: a full, reachable set of monsters per land.
- Real-ROM scenarios `shadow_biome_*`, `expedition_land_*` and `shadow_village_door`.
