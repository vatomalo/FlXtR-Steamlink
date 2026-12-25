# The people of the world

164 people live in ten towns, each with a name, a face, a trade, a home, a
day and words of their own. 113 of them are villagers the game always had; the
rest are new. All of it is data in `assets/world`; nothing said is in C.

| File | What |
|---|---|
| `assets/world/**` | characters, places, occupations, schedules, dialogue, languages (JSON) |
| `assets/characters/npcs/*.json` | how each of them looks (docs/SOM-CHARACTERS.md) |
| `tools/som_world.py` | checks, compiles, previews, CSV |
| `src/som_folk.h` | the thinking: who is where, talks, work, services. No game, no files |
| `src/som_folk_play.h` | the game: placing people, the text box, gold, time, saves |
| `src/som_world_base.h`, `som_character_base.h` | the compiled data (generated) |

## In the game

- **The game's own villagers keep their words.** Their event runs first,
  untouched. Talk to them again within ten seconds and they have time for a
  longer talk, unless their own talk just moved the story.
- **New residents** are entries behind the map's own in its list of people
  (`7E:C800`, count in `$BC`), so the game places, draws and removes them. They
  exist only near the hero (12 x 10 tiles). None is added where it would take
  one of the nine actor slots from somebody of the game's own; a full street
  stays as it is and the houses hold the rest of the town.
- **The day** has 24 hours of 50 seconds. People work, go to the pub and go
  home; clothes follow. They change place when a map is entered, not before
  one's eyes.
- **Talk** uses the game's blue box, its font and its menus: B goes on, Y
  leaves. The topics depend on the person. After the first answer "Bye"
  comes first, so tapping B ends a talk.
- **Work.** Ask "Work here". A shift is three small decisions, a letter to
  carry, or a round past four posts; it takes hours, pays gold, and builds the
  skill of the hero who did it and the standing with that employer. Enough
  standing brings a better rank and pay. One shift of a job a day, in its hours.
- **Services**: a bed, a meal, healing, lessons, news, through one list.
- **The same person everywhere.** One id for looks, bubbles, news, opinions
  and the Town of Shadows, whose villagers are the real ones by name and
  nature. Nothing that happens in that game touches the person in the town.
- **Saves.** Whom one met, work, ranks, skills and a running errand are kept
  beside the save (`ID.folk`) and in save states (section FOLK). Older cores
  skip it; a damaged file starts empty and harms nothing else.

`FLXTR_SOM_FOLK=0` switches all of it off. `FLXTR_SOM_FOLK_MOST=N` limits the
new residents on a map (0: only the talks).

## Making people

```
python3 tools/som_world.py validate            every rule, letters and lengths
python3 tools/som_world.py who --town potos --hour 20
python3 tools/som_world.py talk potos.courier.01 --hour 10
python3 tools/som_world.py graph potos.courier.01
python3 tools/som_world.py export all.csv      edit in a spreadsheet, then: import all.csv
python3 tools/som_world.py looks --write       a look for everybody who has none
python3 tools/som_characters.py compile && python3 tools/som_world.py compile
```

A wrong import changes nothing and says why. To try people without a new
build, put `world.pack` (`som_world.py compile -o`) and `characters.cast`
(`som_characters.py cast -o`) into the core's `som_looks` folder. A person
drawn in the creator goes to `assets/characters` with `som_characters.py
profile`; give them the same id in `assets/world`.

`floors DUMP.wram ...` measures where one can stand from work RAM dumps of your
own game. With it, `validate` also finds people nobody can walk up to. The
result stays in `build/`.

The talk font has letters and `. / , ' ! ? : -` only: write numbers as words.

## Cost

x86, Potos street, 0.50 ms a frame without new residents: 0.54 ms with two of
them on the screen, nothing measurable for the rest. Drawing dressed villagers
was made about half as expensive on the way, which helps every town.
**Not measured on the Steam Link yet.**

## Not there yet

- Occupations name what they use and make, but no goods move between them.
- Nobody of these can join the party or become a rival.
- The Royal Court, Guild, Mystery and Hunt still use their own cast of twelve,
  and expeditions and generated settlements their own people.
- No graphical editor for people and talks: the tools above are text.
- German has the menus only; everything else falls back to English.
- Nobody walks from place to place while one watches.

Tests: `make test-som-folk`, `tools/test_som_world.py`, scenarios `folk_*`,
`manaplay_shop_shadows`.

## Measured on the Steam Link (2026-12-25, 1fd97f6)

Potos street, five new residents, the core alone (no RetroArch, no video
output, FlXtR's menu running beside it), 500 frames, two runs each:

| | mean | median | 95 % | 99 % |
| --- | --- | --- | --- | --- |
| people on | 11.26 ms | 10.7 ms | 13.8-14.1 ms | 16.1-16.7 ms |
| people off | 10.39 ms | 9.9 ms | 12.7-13.0 ms | 15.2-15.6 ms |

So five residents cost 0.87 ms per frame, about 0.17 ms each. This is not the
frame rate in play: handing the picture over costs more on top. States made on
a PC do not load on ARM (the emulator's part holds pointers); start from an
`.srm` there.
