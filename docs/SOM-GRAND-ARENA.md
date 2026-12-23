# The Grand Arena ("the lists")

Watts' first answer, **Arena**, opens the lists. The old room keeps Bosses,
Duel and Trek. Rules: `src/som_grand_arena.h` (pure, no game memory); live
part: `src/som_grand_arena_play.h`; mode row `lists` in `som_mode_policy.h`.

**Evidence:** everything marked *done* ran on the real Turbo ROM headless
(`tools/som_headless/scenarios/lists_*.txt`). Nothing here has been played on
the Steam Link, and no speed was measured there.

| Directive item | State |
| --- | --- |
| Duel (one hero, the others leave the field), first to 2 | done; the girl and the sprite duel too (`lists_girl`); no ring-out, no choice of 3 or 5 |
| Team battle, whole party against 2 or 3 named fighters | done |
| Survival, up to 99 waves, HP back 8 % a wave, 35 % after each fifth | done; no chosen modifiers |
| Gauntlet, five stages | done |
| Cup of eight, league of six; other matches are simulated from the fighters' ratings, classes and tempers | done; no double elimination, seasons, class or faction cups |
| Practice: no rating, pay or class experience; choose the discipline and how good | done; no choice of species, equipment or land |
| Tag battle, boss rush, free-for-all, faction warfare | **not built**, not offered |
| Battlefields: 19 lands, 3 layouts, fair starting places checked | done |
| Ratings (Elo) per hero, team and class; eight divisions | done |
| 24 named fighters who keep record, habits learned from you, grudges | done |
| Campaign generals as guests | **not built** |
| AI: the generals' disciplines and enemy tactics, rank by rating | reused, nothing new yet |
| Pay once per match, also after a crash | done in the rules; gold owed is kept in the book and paid at the next visit |
| Surrender (L+R+Start), defeat, state load, way home | done |
| Hub with people, leaderboard, medals to spend, crowd, music | **not built** |
| Local versus on these grounds, balance of player classes, Link speed | **not done** |

## Rules worth knowing

- One mode, one way home: entry and exit go through the mode policy. HP, MP
  and the item ring are those of the entry again. No save state can be made
  inside; loading one ends the visit.
- Defeat ends a round, never the campaign.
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
and `suite.py lists`. Commands: `lists FORMAT [FIGHTER [LAND]]`, `lists_win`,
`lists_lose`, `lists_time`, `lists_info`, `lists_pilot on|healed|wins N`.
