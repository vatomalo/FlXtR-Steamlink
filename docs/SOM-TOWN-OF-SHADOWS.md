# Town of Shadows / Shadow Rivalry - Christmas alpha

## Player flow

Neko and merchants offer **Shop / Shadows Town / Leave** through native
dialogue. Villagers can invite the party after their normal dialogue.

- **Shadows:** a regular native RPG town, generated with the same native
  tile-pair WFC and piece encoder used by the Luka Water Palace torch gate.
  The original town is the sample; current active villagers and heroes are
  the participants. The generated 32x40 map is ID 503, separate from Luka's
  500-502 region. The native renderer, scrolling, collision, party movement
  and NPC loader remain in charge. No standalone grid during normal play.
- **Rivalry:** the independent two-agent contest for the three objects,
  with traps, decoys, shoving/theft and extraction. Its isolated board and
  Select+R shortcut are unchanged. Rivalry is no longer a fall-through
  answer in the merchant Shadows script.

Walk through the two lit Shadows torches in a populated peaceful town,
press Select+L in the town, or choose X on the Games journal to request
native entry directly without waiting for a random invitation.
An invitation generates the native town from the current peaceful map or,
for a small shop, the last captured peaceful town, including the shopkeeper.
The roster includes eligible original native map records for residents
outside the camera's active actor window, up to the reserved capacity.
The generation reserves the arrival walk and reachable streets; the town
uses the source tileset and palette. Every captured resident placed in
the venue uses their native object kind and a harmless event. Once the
native loader has actually spawned them, roles bind to their live object
slots. NPC interaction uses the existing native Shadows menu and one
MpWorld simulation (day/night, suspicion, private facts, voting and results).
The campaign NPCs and event scripts are not removed or overwritten.

## The lands (biomes)

`src/som_biome.h` chooses where an evening is held. The first at an outdoor
place is that place itself; indoors (a shop, an inn) it is a village of the
land outside, never the shop's floor. Each further evening moves to another
land; ten evenings visit all ten: forest, jungle, snow, desert, swamp,
mountain, volcanic, coastal, ruins, imperial.

- A land is a set of the game's own maps to learn from, so tiles, neighbour
  rules, proportions, palette and water animation come from there. The
  volcanic town has map 64's layout rules with map 160's palette, warmed by
  the biome's `light`; it borrows palette set 5A while the party is there and
  puts it back after.
- People keep their own town's character palettes (header byte 7). With the
  sample's `FF` (fighting map) the engine loads only three actors: that broke
  jungle, coastal and ruins until 2026-12-23.
- Nobody stands under a tree crown or an arch: the generator decodes the tile
  words and counts the opaque pixels drawn over a sprite. Both decoders were
  compared with the running game: 768 of 768 words per layer and 864 of 864
  characters, on two maps.
- A place not in the table gets one quick try, then the land's proven village.
- The biome, its version and the sample are part of the seed and cache name.
- Tests: `make test-som-biome` (with the ROM as argument it generates six
  towns from every sample); scenarios `shadow_biome_*`; test command
  `shadow_biome NAME`.

Not done: encounters and landmarks per land, and biomes for Luka's regions.
Generation time on the Steam Link has not been measured.

## Entry and exit

Speak to a host and choose Shadows. The same staged native fade redirection
as Luka's gate (arrival 71 into map 129 redirected to the generated map)
takes the party to the town. Walk normally; face a resident and press the
native interact button B. Read the notes and answer prompts to participate.
The Games journal is available through the existing settings interface.
The round returns the party through the engine's return-door snapshot at
completion; **L+R+Start** requests an early return in field control.
Finished role history stays in the journal.

The native session is temporary. Save-state creation is refused during
entry, the round and return; loading a previous campaign state ends the
round. There are no venue rewards yet. The old isolated Shadows board is retained only for unit tests; no
production Shadows choice or environment variable can start it.
The old in-place native game diagnostic manaplay_town remains distinct.

## Validation and release gates

- Turbo ROM layout, native live-ROM hook, free map/PID storage, no-op event,
  native arrival signature, and five eligible seats are checked before
  entry. The verified native slot supports up to nine villagers plus the
  existing party. It refuses an oversized or unplaceable roster rather
  than inventing residents or silently swapping to the board.
- Native WFC uses actual sample tile pairs, forbids other native map
  triggers, checks the arrival-connected component, spaces resident
  records, and round-trips the generated pieces before installation.
- ROM-free fixture: make test-som-native-town test-som-mapgen
  test-som-shadow-town test-som-manaplay. The fixture verifies native
  decode, deterministic generation, captured actor kinds, capacity,
  conflict refusal and preservation of Luka's region; it does **not**
  prove that a particular real town's native sample solves or that the
  native loader/rendering/return behaves identically on every core.
- Local real-ROM generator regression: set SOM_ROM to the user's own
  supported ROM and run make test-som-native-town. This checks Potos
  resident records and eight native WFC seeds, without testing the live core.
- Run shadow_town_entry on the real Turbo ROM with the patched core
  and a populated outdoor town checkpoint, and check actual NPC
  movement/talk, menus, result and return on each release platform.
  No live ROM or Steam Link acceptance is implied by ROM-free checks.
