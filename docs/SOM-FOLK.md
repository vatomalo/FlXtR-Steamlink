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

## On the road

Little scenes away from the towns (2026-12-26): two farmers over a broken
wheel, a caravan waiting for a star, monks, children in the snow, an old
soldier in a hall. 92 of them in `assets/world/scenes/*.json`; `som_world.py
compile` checks them and writes `src/som_scene_base.h`. One entry:

    {"id": "honey", "lands": ["fields","woods"], "hours": [9,18],
     "people": [["woman",-1,0,"right"], ["boy",1,0,"left"]],
     "things": [["barrel",24,18]],
     "say": [[0,"Slowly. They can smell a hurry."], [1,"..."]],
     "talk": ["what the woman says when asked", "... the boy"],
     "gift": "chocolate"}

- **Lands**: fields, woods, water, mountains, snow, caves, desert, ruins, by the
  map's tile set (`sn_land`). Towers of machines, the Pure Land and the
  fortress stay empty.
- **When**: three maps in four have a scene, for six hours of the world's
  clock; within them the same people are still there. After that others come;
  32 scenes pass before one is met again (rarely sooner, where a land has few). `after` ties one to something the
  party did (a chief slain, a truce, the arena, a theft...).
- **Gifts**: candy, chocolate, herb, walnut, gold, or a rest (a third of the
  health). Once a scene; with full pockets the offer stands.
- **Giving**: `"wants": {"item": "candy", "who": 0, "thanks": "...", "gift": "gold"}`
  (candy, chocolate or herb). With one in the bag the talk asks *Give / Not
  now*. Whoever was helped is remembered with the save, and a scene with
  `"follows": "that scene"` can be met from then on.
- **Where** (`sn_spot`): open floor off every passage that the hero can walk
  to, out of sight on arrival, away from camps, chests and the game's own
  people, and where no monster starts if there is such a place. No room: no
  scene. Small rooms never have one.
- **Three actors**: a field map has three actor slots in all, and swaps a
  monster left behind only by and by. As the hero comes near, with the scene
  still out of the picture, monsters out of the picture too go back to their
  records, exactly as the game's own release does (C0E00C, C0E2E1), and the
  people get the slots. When the hero has left, the monsters come back.
  The people are in the game's list only that
  long, so fights elsewhere on the map run as without them.
  Members of a camp, monsters
  that are hurt and those within reach of a hero are never sent away.
- **Untouchable**: the people have no health, like the game's own bystanders
  on a field, so nobody aims at them. With monsters close by they stop
  talking; one of them shouts a warning, once.
- **Never in the way**: no questions, no calling after the hero, lines once in
  bubbles, also when the hero leaves the map and comes back or loads a save within ten minutes; one box for whoever is talked to.

Off: `FLXTR_SOM_SCENES=0`. Saves: which were met goes with the residents'
text, older cores skip it. Tests: `make test-som-tandem` (holds
`tests/som_scene_test.c`), scenarios `scene_*`.

## Cost

x86, Potos street, 0.50 ms a frame without new residents: 0.54 ms with two of
them on the screen, nothing measurable for the rest. Drawing dressed villagers
was made about half as expensive on the way, which helps every town.
Steam Link: see the end of this page.

## Goods

Seven goods (food, ale, cloth, timber, iron, tools, medicine) in ten towns
(`assets/world/economy/goods.json`, rules in `src/som_goods.h`):

- **Stocks** run from 0 to 40, and 20 is enough. The people who live in a town
  decide what it can keep up: their occupations' `produces` and `consumes`,
  and everybody eats. Four times a day of the world clock each stock moves
  towards that, and traders carry some along the `roads` to where there is less.
- **Country**: every map outside belongs to the nearest town (`country`, by
  the game's own exits). A camp there without its general, a truce or taken
  stores make its roads safer: more of everything. A lost fight, a broken
  word, a new chief or things smashed bring raids for three days: less of
  everything, and no trader sets out.
- **Prices**: a meal follows the food, healing the medicine, 70 to 160 % of
  the usual. The game's own shops keep their prices.
- **Wages**: work that makes what is short pays a quarter or a half more, and a
  shift adds to the town's stock.
- **A load of your own**: shopkeepers and brokers (Services) sell one load of
  what their town has most of and say where it is dearest. One load at a
  time, sold to any other merchant. Each trade moves the stocks, so the same
  trip soon stops paying.
- **What you do elsewhere** counts here too, once each, when that mode settles:
  an expedition brings something of the last land it made safe to the town it
  left from (`lands`: timber from the forest, iron from the mine; more after two
  or three places, nothing after a defeat). A Night Work job done makes the
  roads of that town's country safer for three days. Each arena match won in
  the last three days takes a tenth off meals, rooms and healing everywhere,
  three tenths at most; a lost one changes no price. A town game won (Shadows
  or an intrigue game) makes everybody who lives in that town like the hero a
  little more, up to relationship 3. The roles played in the game stay in it.
  Safety, raids and fame are worked out from the chronicle, so a loaded save
  has those of its own time.
- People talk about it under "Goods": what is short, what there is too much
  of, safe roads and raiders.

Off-screen this is one addition per town and good, a week away 28 steps at
once. Kept with the save (lines `l` and `g`); an older core skips them.
Tests: `make test-som-goods`, scenarios `folk_goods`, `folk_trade`, `folk_raided`;
`folk_goods` and `folk_stock` as test commands.

## When the AI is at the pad

Our menus are not the game's own questions, and the AI has no rule for them.
`src/som_menu_minder.h`: the AI has asked for something in the last fifteen
seconds, one of our menus is open, and no button was touched for ten seconds:
then the harmless answer is chosen (Bye, No, Not now, on our way) and the talk
is seen through. With a person at the pad it does nothing. Scenarios
`minder_talk`, `minder_person`.

## Not there yet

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
