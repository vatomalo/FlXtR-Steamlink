# Town of Shadows / Shadow Rivalry - Christmas alpha

## Player flow

Neko and merchants offer **Shop / Shadows / Rivalry / Leave** in their own
native dialogue. Shop continues the original event; Leave/cancel continue the
RPG. A villager may invite the player to Shadows after their normal dialogue.

- **Shadows:** an original hidden-role game with the current heroes and real,
  active villagers. Five seats are required. The venue reads the current town
  roster, generates the WFC grid and assigns those actual people to the existing
  ManaPlay rules engine (`MpWorld` / `MpShSession`). Neko alone in a shop can
  invite the residents of the immediately previous peaceful map if captured;
  his own seat gets a venue-only ID. If no eligible roster exists, the game
  remains in the campaign and displays a refusal. No fabricated residents.
- **Rivalry:** the independent two-agent contest for the three objects, with
  traps, inspection, decoys, shoving/theft and extraction. The WFC board is its
  private venue. Select+R in stable field control is also its shortcut.

## Shadows controls

D-pad walks; A talks to an adjacent living resident or advances a note/bubble;
Y opens the private journal, with Up/Down scrolling and B/A returning to the
venue. The journal's truth page is available only after the result. Start
pauses/resumes; B while paused returns to the original campaign. B after the
result also returns. X permits the appropriate self-protection action at night.
Hostile/neutral players can choose a false cover role on Claim, drawn from the
public role pool. Opening a modal panel freezes the prompt's timer.

The venue has deterministic unique positions, movement, basic day wandering
and movement toward home at night. All seats participate in the existing
hidden-role simulation, including companions. Dead residents disappear from
this venue when their death is publicly announced. Conversation, investigation,
nomination, verdict, the player's private facts and the post-game role reveal
are owned by the same ManaPlay engine, not a second social simulation. Movement
is public visual activity; it does not expose hidden AI night-action targets.

## Alpha limitation: venue presentation

This is the isolated 20x13 generated WFC board rendered at 256x224, **not** a
native SNES map ID or an exact reproduction of the source map's terrain. Its
resident snapshot is real; the WFC tiles and local movement are original
lightweight venue presentation. For a later native venue, use the existing
`som_map_clone.h` / `som_mapgen.h` infrastructure to build and install native
terrain and object records. Keep `MpWorld` as the one rules/knowledge engine.
The old native in-town play is still available for villager invitations with
`FLXTR_SOM_MANAPLAY_NATIVE=1`, and `manaplay_town` remains a diagnostic command.

## Safety and testing

Both isolated venues enter the shared ManaPlay mode policy, refuse concurrent
modes or unsafe field entry, and do not call the backend or write campaign
memory while playing. A save-state load abandons the venue. No reward is granted
and the original campaign stays frozen at the entry location; exiting resumes
that location. Finished Shadows history remains available as the last journal.

ROM-free: `make test-som-shadow-town test-som-shadow-agents test-som-manaplay`.
New coverage: 64 seeds, resident filtering (including slot 15), unique reachable
spawns, shop fallback/no stale roster, modal controls, private journal, full
match, exit, and byte-identical supplied WRAM. The alpha branch also adds real
ROM scenarios `shadow_town_entry` and `manaplay_invite_rivalry` and revises the
invitation scripts' refusal expectations. **Run these on the actual ROM/core
before distributing an alpha build.** No live Steam Link validation is implied
by a successful ROM-free test.
