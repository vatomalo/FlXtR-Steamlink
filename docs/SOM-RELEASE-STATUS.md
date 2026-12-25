# SOM Ultimate: release status

Kept up to date during the alpha qualification that began 2026-12-25 (features are
frozen). P0 blocks the release, P1 must be fixed or accepted by name, P2 is polish,
P3 waits. How things are tested: `docs/SOM-RELEASE-QUALIFICATION.md`.

## Last full run

Commit `1650058`, clean tree, ROM `455e90a2...`, 2026-12-25, every stage run, nothing skipped:

| Stage | Passed | Failed |
| --- | ---: | ---: |
| unit | 75 | 0 |
| python | 74 | 0 |
| proxy (real ROM) | 398 | 0 |
| standalone (real ROM) | 398 | 0 |
| address checker | 71 | 0 |
| places: 46 kinds x 1,000 seeds | 46 | 0 |
| long runs | 5 | 0 |
| classes, all sixteen | 1 | 0 |

Of 46,000 places 45,992 were made and 8 refused (the game then takes another land).
GitHub built all five core targets from the same commit.

## On the Steam Link

2026-12-25, no game open, nothing installed: the standalone core in the test harness.
RetroArch's picture and sound output (6-7 ms in an older measurement) are **not** in
these numbers, so play is slower than this. Mean ms per frame; 16.7 is 60 frames.

| Scene | Installed `98ac0ba` | This core | 95 of 100 frames under (this core) |
| --- | ---: | ---: | ---: |
| Field, 1,200 frames, two runs | 21.3, 21.7 | 21.6, 21.9 | 34 |
| Trek, cavern | 16.6 | 17.4 | 28 |
| Trek, fortress | 16.1 | 16.3 | 25 |
| Neko's inn | 14.2 | 15.4 | 25 |
| Town of Shadows | 19.9 | 20.2 | 30 |

The new core is 1 to 9 % slower in these runs; two runs of the same core differ by up
to 2 %. `bench_world` was started from the wrong state and is left out. Making a land took
2-9 s on the device; one royal hall took 34 s, in the background.

## Found and fixed in this qualification

| | Fault | Cause | Fix and test |
| --- | --- | --- | --- |
| P0 | Android: generated places (arena, Trek, Night Work, games) could not open | the app carried the proxy without the emulator's ROM hook | the app carries the standalone core (`336bba5`); not seen on a phone |
| P1 | Companions cast Holy Light and Freeze at villagers, in the campaign and in the arena castle, without end | the spell's target search took anybody in the first three actor slots; everything else asks whether it is a monster | the same question; `peace_no_casts`, `campaign_upper_land_eve` |
| P1 | A lone fighter turned small did 0 damage for minutes, or died to one bite of 253 | Pygmy and Barrel have no timer in the game; alone nobody can cure them | alone in a side game they pass after 4 s and stay away 8 s; `alone_pygmy`, unit test |
| P1 | The hero arrived hidden under trees or behind a wall: 43 % of jungle, 31 % of frost wood, 30 % of royal arrivals | the last way out of the generator allowed any walkable tile at the arrival | the arrival spot is kept open: 0.2 % of 45,992 places, jungle 4.4 %, frost wood 2.2 % (the last tries still allow it); counted by `places` |
| P1 | Phones never got a build: number 2510 was published for two commits | GitHub counted runs, SkyLoft counted the channel | one rule for both, and the publisher refuses a used number; `android_version_test`, `publish_architecture_test` |
| P1 | Shadow Rivalry could hardly be won: the rival had all three things and was gone in at most 620 frames, in 3,000 of 3,000 seeds | it stepped as fast as the player and never paused | 20-45 s; a race simulated in `som_shadow_agents_test` |
| P1 | After Shadow Rivalry the ring menu opened, and the next entry was refused | the closing buttons went through to the game | they are let go first; `rivalry_ways` |
| P2 | L + R + START did not leave the arena castle, nor Shadow Rivalry | each asked only for START | `hub_quick_leave`, `rivalry_ways` |
| P2 | The tags PYG and MOG were swapped | wrong bit names | compared with the game's own message and picture |
| P2 | A wrong ROM simply lacked everything, without a word | - | a message says which ROM is needed; `som_core_smoke` in CI |
| P2 | Going back to a damaged previous core was possible | it was not looked at | refused; tests for a cut download, a full disk, a stop halfway |
| P2 | Android publishing failed when main moved on during a build | the older run may not move the release | it leaves the release to the newer run |
| P2 | Scenario results depended on the load of the machine | places are made by a thread in real time | test runs wait for it |
| P2 | A listener test in the Android build failed on a busy machine | fixed sleep | it polls |
| P3 | A Windows compiler warning (`DEFAULT_QUALITY`) | name of a Windows header | renamed |

## Open

| | What | Why it is open |
| --- | --- | --- |
| P1 | Frame rate in play, sound and memory on the Steam Link | frame time measured without RetroArch only (above); 45+ in play is not shown |
| P1 | Two hours of real play on the Steam Link | needs a person |
| P1 | Android on a phone: start, touch, pause and resume, save, update | needs a phone |
| P1 | The campaign from start to end | scenarios cover stations of it, not the way between |
| P2 | Rollback on the Steam Link, tried once | needs the device |
| P2 | Windows on Windows; Steam Deck | no such machine here; Wine and a minimal frontend only |
| P2 | Casters finish hard duels several times faster than fighters | measured with a test player that seldom dodges; a change needs human play first |
| P2 | "World file refused at load", seen once in a live log | cause unknown; the world is kept, not overwritten |
| P2 | Party panel over the naming screen | cosmetic |
| P3 | Raids stay off; Luka's region stays opt-in | not part of this alpha |
| P3 | Linked houses, local versus on the arena grounds, watching matches | features, frozen |

Four lands (frost wood, moonlit, palace, royal) and an emulator speed-up came to
main on the day the freeze began, from work already under way. They are part of
what is qualified here.

## Classes, before and after

Level 10, tactical test player on the pad (it seldom dodges), alone against one
opponent. Damage per second; wins in brackets. Three runs each, Umbra after: nine
for the fighters. Differences of one win in three mean nothing.

| | Marrow (Beast Zombie) before | after | Umbra (Dark Stalker) before | after |
| --- | --- | --- | --- | --- |
| Weapon Flow | 0.2 (2/3) | 33.2 (3/3) | 8.8 (1/3) | 9.4 (4/9) |
| Swordsmanship | 10.0 (2/3) | 12.3 (3/3) | 14.7 (3/3) | 15.1 (7/9) |
| Martial Arts | 36.5 (3/3) | 28.4 (3/3) | 11.0 (3/3) | 20.9 (8/9) |
| Ninjutsu | 12.2 (2/3) | 8.6 (3/3) | 10.3 (3/3) | 14.0 (5/9) |
| Roguecraft | 6.4 (3/3) | 11.8 (3/3) | 5.6 (0/3) | 5.6 (2/9) |
| Bushido | 11.2 (2/3) | 9.9 (2/3) | 14.7 (2/3) | 14.7 (7/9) |
| Archery | 10.7 (3/3) | 13.4 (3/3) | 13.0 (0/3) | 9.5 (2/9) |
| Vampire Hunting | 13.4 (3/3) | 26.6 (3/3) | 10.6 (2/3) | 14.6 (5/9) |
| Artifice | 18.8 (3/3) | 30.5 (3/3) | 14.6 (3/3) | 25.8 (2/3) |
| The seven caster classes | 33-100 (all won) | 38-108 (all won) | 31-99 (all won) | 32-106 (all won) |

- Fact: against Marrow the lock-out by Pygmy is gone; Weapon Flow stood in it longest.
- Fact: nothing was changed for Umbra; those two columns differ by chance and sample.
- Fact: Umbra is lost to one blow of 35, about every 200 frames, after it vanishes.
- Pattern: both opponents evade most weapon blows; spells do not miss.
- Not known: how a person who side-steps does. So nothing was tuned on these numbers.
- Against the easier opponent of place 7, all 48 matches were won, 28-90 damage per second.

Qwen (`qwen3:1.7b`, local) was given the Umbra measurements. It repeated the figures,
three of them wrong (Divine Arts: they belong to another class or to nobody), and was cut off
before any proposal. No change rests on it: insufficient evidence. Its text and the
measurements are in `docs/qualification-20261225/`.

## Companions in peaceful places

80 logs of the castle, Night Work, the Town of Shadows and the four intrigue games
were read: no companion cast an attack inside any of them. Before the fix they did
so without end in the castle.

## Every mode

E = scenario on the real ROM, pad input. "Test player" means the core's own player
carried the game to its end. Nothing in this table was played on a device today.

| Mode | In | Play to an end | Lost | Save and load | Left by choice | Forced out | Again |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Campaign | E | stations E | E `reset_*`, game over | E `state_*` | - | - | - |
| Arena castle | E `hub_visit` | E | E `hub_lose` | E `hub_state_load` | E START, L+R+START | E | 12 x `cycles_modes` |
| Arena matches: duel, team, tag, free for all, war, survival, gauntlet, cup, league, practice, boss rush | E `lists_*` | E | E | E `lists_state` | E `lists_leave` | E | 12 x |
| Trek | E `expedition_*`, every land | E | E `expedition_defeat` | E | E | E `expedition_feather` | 24 x |
| Night Work | E `spy_*` | E | E `spy_lose` | E | E | E | 12 x |
| Town of Shadows | E `shadow_*`, `manaplay_*` | E | E | ends the round, no pay | E: Stay, Leave, No, Cancel | E `mode_manaplay_load` | E `shadow_round_again` |
| Shadow Rivalry | E `manaplay_invite_rivalry` | unit test only (won); E lost | E `rivalry_ways` | ends it, E | E pause, L+R+START | E | E |
| Royal Court, Impostor's Guild, Mysteries, Treasure Hunters | E `intrigue_*` | E, test player | E | E `intrigue_state`, 60 x `cycles_saves` | E | E | 12 x each |
| Watts' room (camp arena, boss rush) | E `mode_arena_*` | E | E | E | E | E | E |
| Luka's region (opt-in) | E `mapgen_*` | E | E | E | E | E | E |

There is no mode called "Spy vs Spy" in the code: Night Work and Shadow Rivalry are
the two games that idea became.

## Release gates

| Gate | State |
| --- | --- |
| No known P0 | met in code; the Android one is unseen on a phone |
| Every automated stage passed on the release commit | see the table at the top |
| Every mode can be finished and left | met headless |
| Saves: every section, older versions, damage | met headless: 600 damaged states, none crashed, the good one loaded every time |
| Update cannot destroy a working core | met in tests; not tried on a device |
| Every target builds | met; see `SOM-BUILD-MATRIX.md` |
| No game data in a package | met for Steam Link and Linux (`tools/som_package_check.py`); the same sources make the others |
| The game's own save is never written by us | met by reading the code: the save memory is only ever read |
| Performance on the Steam Link | **not met**: no loss against the installed core beyond a few percent, but the frame rate in play is not measured |
| Soak on the Steam Link | **not met: not done** (two game hours twice, on the build machine) |
| Played on every platform that is named | **not met** |
| Approved by the project's owner | **not asked yet** |
