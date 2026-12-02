# Native map-clone prototype

Mountain Monastery is native map **497** and shares the waterfall geometry
of map **128**. Its first authored dressing is a pair of the original game's
full-size stone statue actors (object kind `0xEC`) at layer-1 tiles `(22,64)`
and `(28,64)`, in the clearing checked against native tile attributes. They
use the inert `0x7DF` event, so they do not inherit dialogue, story scripts or
progression. The clone has its own header, object records and tile-event
table. Template markers default to Turbo's verified END event. The map
has no inherited NPCs, entry script, boss, cutscene or route back into the
story. Collision, elevation, camera and graphics come from the native
loader. The native map ID gives terrain snapshots and history a distinct
key. Original transition routes remain unchanged; the guide uses a verified
unused transition-table entry.

With map clones enabled, a native Old Man actor (`0xBB`) stands at tile
`(42,40)` on map 128, on the reachable eastern shoreline below the falls.
Talking to him runs a native event script that changes maps through transition
`0x3FE` to Mount Tai (map 497). The script uses unreferenced END-only event
`0x7FC`, expanded by two bytes; the following event data and pointers are
relocated intact. Transition `0x3FE` was checked against decoded event and
map-object references in the Turbo ROM. Map 128's three original object
records are retained byte-for-byte. Its object-record bank tail is shifted by
eight bytes to make room, and affected map-header pointers are adjusted in
memory. The guide only appears in the clone-enabled ROM image. The clone's
native return mechanism returns to the saved origin.

Enable `som_map_clones=1` in GreenLink's persistent `settings.cfg` for the
audited headerless Turbo ROM. The game launcher passes this preference to the
proxy as `FLXTR_SOM_MAP_CLONES=1`; an explicit `som_map_clones=0` disables it.
The debug commands are available through the usual SoM action channel and
headless harness.

- `clone_map_list` lists the names, native IDs and template IDs.
- `clone_map_497` enters from stable field play on map 128 or 130.
- `clone_map_return` uses the native return-door snapshot. Use the same
  ROM and startup option when loading a save state made inside the clone.

The proxy requests an existing native waterfall arrival, waits for the
native fade to stage the map load and redirects the destination before the
loader runs. The clone's empty object list and inert event list are generated
in memory. The return uses the origin snapshot stored in core WRAM.
Native travel updates its usual transition bookkeeping. Exact restoration
of every native context byte and return from other maps need separate tests.

`SomCloneMap` defines a persistent free map ID, native template and arrival
record, reserved header and event storage, optional native objects and
explicit tile-event words, tileset and palette overrides. Reserved table
entries and blank storage are verified before use. Music overrides and
additional templates are not enabled in this pilot.

Linux headless verified rendering, movement, wall collision, a save-state
reload, the old exit staying within the clone, three initialized party
records, and native return. Both tile layers, attributes and native tile
words matched the source map byte for byte. The Steam Link attempt timed
out at SSH setup and has not verified the pilot.
