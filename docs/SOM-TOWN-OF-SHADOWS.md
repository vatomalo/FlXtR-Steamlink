# Town of Shadows / Shadow Rivalry - Christmas alpha

## Player flow

Shopkeepers offer **Shop / Shadows Town / Leave** through native
dialogue. Nobody else does (Neko has the spy game since 2026-12-24, see
`SOM-SPY.md`): villagers no longer invite, and the
torch gates of earlier builds are taken away when the party enters the town.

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

Talk to a shopkeeper, press Select+L in a populated town, or choose X on the Games journal to request
native entry directly.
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

## A round, and what stays after it

Arrival, evening and night, morning, talk, trial and verdict repeat until one
side wins or day `4 + people/2` ends in a draw. Every change of the hour is
announced in the text box. Then the round pays, new challenges are named, and
the game asks **Another round?** Again leads home and straight into a new town;
Home leads to the exact campaign map the party came from. **START** asks Stay / Leave at
any moment, also under a text (the question comes after it); leaving counts as
a round walked out of, without pay. L+R+Start leaves without the question.

**Residents keep a day** (`src/som_shadow_walk.h`). They walk with the game's
own actor walk: by day near someone they spoke up for, or in sight of someone
they accused; round the accused at a trial; home at night. Goals use only what
was said aloud. `FLXTR_SOM_SHADOW_ROUTINES=0` keeps everyone in place.

**The player's own time** (after the first live round, 2026-12-23). Each day
opens with two minutes to walk around and ask people *Where*, *Doubts* or
*Work*; answers are said aloud, stand in the journal and can be held against
them. *Done* starts the town's talk at once; in the meeting, *Vote* in the talk menu
ends the speeches. The top line always says what is happening and what a talk
can do, and a speaker out of the picture is heard in a box at the top. The idle
AI stays out of a round. A turn to speak lasts 20 s, a vote
40 s, a night errand 75 s; without an errand there are 45 s to watch the houses,
or *Sleep*. A clock under the status line shows the time left and stops while a
text box is open; the pace setting scales it all.

**The player is never found dead.** An attack at night is a scare and a journal
entry, and the killers do not try twice. Only a vote ends the player's part.

**Place matters at night.** Whoever stands within four cells of a house may see
who comes to it (75 %, or 35 % after using a role that night). The ninja is never
seen. The journal keeps it, and *Claim* to that person's face says it aloud.

**The record** (`src/som_shadow_record.h`, file `som_shadows.txt`): rounds, wins
by side and role, the last eight rounds, eight challenges. It never touches the
campaign save; a file that cannot be read is kept as `.bad`. Journal: Y turns to
the record page; there Left/Right sets the pace (calm, normal, brisk) and Select
the level. *By rounds* gives beginner for two rounds, standard until six, then
advanced. Pay: 50 GP for finishing, 100 for winning, 25 for each real culprit
accused (up to four, not as a shadow), 200 once per challenge.

**Learning it.** The first round explains the day, the first night the night,
the first morning the journal; each new role comes with one line of advice.

Fixed 2026-12-23: in the generated town the player's answers (accuse, vote,
night action) were never read, because the venue code paused while the game's
event ran. Scenarios `shadow_round_home`, `shadow_round_again` and
`shadow_routines` play whole rounds.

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
completion; **START** asks whether to leave early.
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
