# The Grand Arena ("the lists")

Watts' first answer, **Arena**, leads to the arena castle (below); its
registrar opens the lists (More for the rest: Survival, Gauntlet, League, Tag,
Melee, War, Bosses). The old room keeps Bosses, Duel and Trek. Rules: `src/som_grand_arena.h` (pure, no game memory); live
part: `src/som_grand_arena_play.h` and `src/som_grand_arena_formats.h`; the
castle: `src/som_arena_hub.h` and `src/som_arena_hub_play.h`; mode row `lists` in `som_mode_policy.h`.

**Evidence:** everything marked *done* ran on the real Turbo ROM headless
(`tools/som_headless/scenarios/lists_*.txt`, `hub_*.txt`). Nothing here has been played on
the Steam Link, and no speed was measured there.

| Directive item | State |
| --- | --- |
| Duel (one hero, the others leave the field), first to 2 | done; the girl and the sprite duel too (`lists_girl`); no ring-out, no choice of 3 or 5 |
| Team battle, whole party against 2 or 3 named fighters | done |
| Survival, up to 99 waves, HP back 8 % a wave, 35 % after each fifth | done; no chosen modifiers |
| Gauntlet, five stages | done |
| Cup of eight, league of six; other matches are simulated from the fighters' ratings, classes and tempers | done; no double elimination, seasons, class or faction cups |
| Practice: no rating, pay or class experience; choose the discipline and how good | done; no choice of species, equipment or land |
| Tag battle: one hero against one fighter of three. Select changes yours (every 8 s), theirs change when hurt; who waits gets up to 30 % back; who steps in opens with a blow | done; written for one player, not tried with pad 2 |
| Free for all ("Melee"): one hero and three fighters, who also go for each other; the sly take the weakest | done; the blows between fighters are dealt by the arena through the game's damage, without a swing of their own |
| Faction war ("War"): hold the banner or fell the commander, a host of twelve, four minutes | done; one map objective, no allies on your side, only one of the campaign's factions at a time |
| Boss rush: the bosses this save has beaten, weakest first, against the clock, up to three times their HP | done in Watts' room only: the bosses are not proven on the lands' ground. No rating, a record |
| Battlefields: 19 lands, 3 layouts, fair starting places checked | done |
| Ratings (Elo) per hero, team and class; eight divisions | done |
| 24 named fighters who keep record, habits learned from you, grudges | done |
| Campaign generals as guests | **not built** |
| AI: the generals' disciplines and enemy tactics, rank by rating | reused, nothing new yet |
| Pay once per match, also after a crash | done in the rules; gold owed is kept in the book and paid at the next visit |
| Surrender (L+R+Start), defeat, state load, way home | done |
| Hub: a castle with people, records, medal goods, rivals to challenge | done |
| Hub: watching other matches, trophies to look at, a crowd at the matches, own music | **not built** |
| Local versus on these grounds, balance of player classes, Link speed | **not done** |

## The arena castle

The same generated castle halls on every visit (map 503, land `castle`, a seed
chosen by eye; brighter than other castles, `SOM_HUB_DARK`). It was a forest
village until 2026-12-24. Eight residents,
in the looks of the game's own townspeople, with a name over their heads:

- **Matches**: the registrar and the menu of all formats.
- **Tournaments**: enter or go on with the cup or the league, hear the standing.
- **Practice**: choose the discipline and how good.
- **Records**: a new page at each talk: the best three, your place, the last
  cup, your longest stand, your medals.
- **Medal goods**: Royal Jam two, Faerie Walnut three, Cup of Wishes three,
  Medical Herb one. The bag is put back as it was when the visit ends, so the
  goods wait in the book and are handed over at home, once, when there is room.
- **Two rivals**: who bears you a grudge, else fighters near your rating. *Fight*
  is a duel at once.
- **Crowd**: talk.

After a match *Castle* leads back here. **START** asks Stay / Leave. The whole visit is one mode, so HP, MP and the bag
of the entry come back when the party goes home.

## Rules worth knowing

- One mode, one way home: entry and exit go through the mode policy. HP, MP
  and the item ring are those of the entry again. No save state can be made
  inside; loading one ends the visit.
- Defeat ends a round, never the campaign.
- Monsters that call their own kind to help lose the helpers at once.
- The arena's monsters carry no experience or gold of their own; the book pays.
- A fighter's stats are fitted to the party's level (85 to 118 %). Its rating
  buys skill (tactics rank 1 to 5), not a pile of HP: at most 999.
  The campaign's enemy scaling stays out of the lists.
- A round lasts three minutes; then the side with more HP left has it.
- If nobody is hurt for a minute the opponents come in again beside the hero,
  with the HP they had (an archer once stayed out of reach for a whole test).
- The book is `som_arena_book.txt` beside the core, written with temp + rename
  and a checksum. An unreadable one is kept as `.bad`.

## Tests

`make test-som-grand-arena` (rules), `make bench-som-grand-arena` (simulated
balance of the general classes; it says nothing about the player's classes),
`make test-som-arena-hub`, and `suite.py lists`, `suite.py hub`. Commands: `lists FORMAT [FIGHTER [LAND]]`, `lists_win`,
`lists_lose`, `lists_tag`, `lists_rush [wins]`, `lists_time`, `lists_info`, `lists_pilot on|healed|wins N`.
