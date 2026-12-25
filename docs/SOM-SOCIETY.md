# Characters who speak: townsfolk, soldiers, generals

Written words only: speech bubbles and the game's blue text box. There is no
voice acting, speech synthesis or audio of any kind for dialogue, and none is
planned.

Rules: `src/som_society.h` (townsfolk), `src/som_parley.h` (generals and
soldiers), `src/som_general_discipline.h` (the orders themselves). The proxy
only reports events, places and draws. No model and no network is involved.

## Which form

| Bubble, the game goes on | Blue box, the game waits |
|---|---|
| townsfolk to each other, a word to the party in passing | a villager's question to the party, and the answer |
| news, doubts, quarrels, making up | a general's greeting, question, yielding, truce |
| a general's orders, soldiers' answers, cries | |
| talk in a camp before the party is noticed | |
| party banter, now over the speaker's head | |

The blue box is drawn last, over everything. At most three bubbles show at
once; generals come first, then soldiers, party, townsfolk. Two bubbles never
overlap: the later one moves up or is left out. Nothing is drawn over menus,
boxes, fades or game over. Somebody just beside the picture is still heard: the
words stand at the edge with their name.

## What townsfolk talk about

Only what really happened. The chronicle keeps the last 16 events: a general
slain, lost to, at peace, frightened off, spared, allied or betrayed; a
successor; a camp's stores wrecked; something smashed in a street.

- **From the other modes.** An arena match won or lost, a trek come back from or
  cut short, a Night Work job done or bungled, a round of Shadows or an intrigue
  game won. One event each, with the settlement, so a match counts once. The
  roles played inside a game stay there. Night Work names nobody: hearing of it
  changes no opinion of the party, but somebody may ask whether it was you.
- **Who knows it.** Those who saw it (within about half a screen), those who
  were told in a talk, and later the talkative ones, by road: half a minute to
  about six minutes of play. What happened in a street does not travel by road.
- **Who they are.** A lasting id from map, record and kind; a name; the 16
  traits of the Town of Shadows drawn from the id; an opinion of the party
  (-4 to 4); a bond with each neighbour. Story characters keep their own words
  and take no part.
- **How a talk goes.** Two or three people: tell, doubt, name the source, judge,
  agree or object, interrupt, take a side, give in, settle or quarrel, part. A
  changed mind stays changed. A quarrel cools the bond, and can be made up.
- **Character shows.** The sociable start talks, the shy are brief and may not
  answer the party; the suspicious ask who says so, and fall silent when the
  party stands next to them and they think badly of it. Guards, merchants,
  nobles and dwarves judge by their trade.
- **No repeats.** A pair discusses an event once. Lines used lately are
  avoided, and everyone rests between talks.

At most two talks at a time. They end when the map changes, when somebody
leaves, or after four seconds of something else (a menu, a box).

After the player talks to a villager, that villager may ask about something
they heard: Yes / No / Why ask. "No" is a lie; whoever saw it, or trusts nobody,
is not fooled. Once per person and event, at most every three minutes.

## Orders in battle

A line is spoken when the soldiers are really given that order, never otherwise.

| Said | What happens |
|---|---|
| Forward! | the camp stops waiting and takes its roles |
| Fall back! | below 35% health: everyone breaks off for two seconds, then the healthy return to guard the general |
| Cover me! | the healthy hand-to-hand soldiers (in a camp of throwers, the nearest one) stand between it and the hero while it chants, or after a retreat. A hit breaks the chant |
| At the mage! | throwers go for the party's nearest caster |
| The archer is mine! | a Hunter has marked the hero standing apart |
| Protect the archer! | a soldier steps before a threatened thrower |
| You again, mage! | the hero who hurt it most in an earlier fight, also one the party walked away from |

A soldier answers. The dead and wild beasts take no orders, so they shout none.
Before a camp notices the party, its general talks with a soldier about its own
record: lost stores, a broken word, its predecessor, mercy, wins, a fallen
enemy. Coming close or striking ends that.

## Memory

Events, people and bonds are lines `NE`, `NP`, `NB` in the generals' text, so
they belong to the save and to each save state. Older cores skip them.

## Switches and tests

`FLXTR_SOM_SOCIETY=0` turns the townsfolk off, `=bubbles` only their questions.
`FLXTR_SOM_PARLEY=0` turns the generals' boxes and camp talk off.

`make test-som-society test-som-parley test-som-general-discipline`; scenarios
`society_village`, `society_smash`, `society_ask`, `society_state`, `camp_talk`,
`orders_cover`, `orders_known`. "Protect the ..." is covered by unit tests only:
none of the real-ROM fights brings the situation about.

Cost on x86: 0.1 us a frame on average, 14 us for the decision who talks (at
most every 40 frames). Unmeasured on the Steam Link.

Not done: Qwen does not rewrite these lines.
