# SOM Ultimate: regressions and test baseline

Report words (directive 21.6):
- **passed**
- **failed**
- **skipped**
- **unable to start**
- **inconclusive**
- **requires manual verification**

An "unable to start" never counts as a pass.

## 1. Baseline (2026-12-15, main f9fc915)

x86 host, the real Turbo ROM, hook core
`build/cores-host/snes9x2005_plus_flxtr_libretro.so`, `suite.py -j 12`.

| set | passed | failed | unable to start |
| --- | ---: | ---: | ---: |
| Unit targets (`make test-som-*`, 54) | 54 | 0 | 0 |
| Real-ROM scenarios (176) | 171 | 0 | 5 |

The suite recompiles the proxy from the working tree for every scenario.
During this baseline the tree also held the new save-state section of
`feature/som-ultimate`. Those changes are additive, and the two scenarios
that cover them were run on their own (below).

**Unable to start (no `#! start` line).** All five were written to be run
by hand with a start file. Four now have one:

| scenario | start file | result | note |
| --- | --- | --- | --- |
| manabanter | party_field.state | passed | |
| shadow_agents | party_field.state | passed | |
| manablit_field | field.srm | passed | **Default renderer only:** no ManaBlit check (requires manual verification of ManaBlit with `FLXTR_MANABLIT_MODE=hybrid` and the ManaBlit core patch) |
| manablit_resume | field.srm | passed | same |
| adventurer_opening_sword | — | unable to start | needs a state at the very start of Potos Falls (`CF10 == 0`) with a classless trailer; no such file in `~/data/som-headless-states` |

**2026-12-16 run (feature/som-ultimate after 8d648c9, with A4.2 environment).**
54/54 unit targets, 185/185 real-ROM scenarios, 0 unable to start. Before it,
4 failed on the states folder's own x86 core (built 2026-12-05): it lacks the
`retro_flxtr_rom` hook, so the three mapgen trip scenarios could not install
rooms mid-game. The folder now holds the 2026-12-15 hook core (old one kept
as `snes9x2005_plus_x86_libretro.so.pre-romhook-20261216`). The fourth,
`natural_mixed_camp`, was a real regression (below).

**Added on `feature/som-ultimate`.**
- `mapgen_state`: passed.
- `mapgen_state_home`: passed.

## 2. Known regressions and disabled features

| item | since | state | evidence | next action |
| --- | --- | --- | --- | --- |
| Raids switched off | 2026-11-18 | fixed headless 2026-12-17, still off by default | Red screen live: DP $20-$3F corrupted by a raid in combat mode. Cause: a town monster slot has no sprite list buffer (+0x6C = 0), so a hit raider's list went to 7E:0020 (ROADMAP A2) | Live hour with the marker on; `S:raid_combat_town`, `S:raid_combat_town_fight` |
| Generated room taken during the opening story | 2026-12-15 | fixed, c3db443 | Link log: the gate at level 1 let the story script run inside room 500, and the next entry hung | Gate at level ≥4, player in control. Gate moved to the Water Palace (d0cd3a0) |
| Old save state inside a generated room after the trip changed | until 2026-12-15 | fixed on `feature/som-ultimate` | design gap, not seen live | `SOMMAPG1` section (`SOM-MAPGEN.md` "Save states") |
| A reinstalled generated-region trip restarted its story at act I after a state load | 2026-12-15 (A4.1 known limit) | fixed on `feature/som-a43-state-sections` | design gap, not seen live | Region section v2 keeps act progress; `S:saga_state_resume`, `S:saga_state_reward`, `S:saga_state_older` |
| Save-state sections without per-section checksums; a damaged section could be half-read | until 2026-12-17 | fixed on `feature/som-a43-state-sections` | design gap | `SOMSTAT2` container (CRC-32 per section, validated before apply); `make test-som-state-sections` |
| The semantic scan counts deep water as open (map 137) | 2026-12-15 | known limit | headless walk and screenshots | Gate placed by hand. Do not trust `som_sem_open` near water until the scan reads water collision |
| World file refused at load ("live.txt: damaged", ".prev" too; the save state's world too) | 2026-12-16 live log | open, cause unknown | Link game.log line 200. The same files copied later the same session load cleanly (checksum and every row good), and the per-save world loaded (79 objects) | Keep the damaged bytes next time (copy before rewrite); check for a write racing the load |
| Items on the ground could not be picked up with B (the only binding was L2 + A, never shown) | 2026-12-16 player | fixed on `feature/som-ultimate` | `S:object_b_pickup` | Verify live |
| B with a full item ring stood on a herb did nothing (no pick-up, no swing): the boy dealt 0 damage in the camp fight | 170722c (2026-12-16) | fixed | `S:natural_mixed_camp` failed on clean HEAD 8d648c9 (BOY 0 damage, "item ring full" ×3); now B on a ring item without room stays the swing; `S:object_b_pickup_ring_full` fails on 8d648c9, passes now | Verify live |
| B picked up a stone underfoot instead of punching the rock ahead | 170722c (2026-12-16) | fixed | `S:monk_rock_sprite` failed in the full run (178/179); B now gives way to a monster close by or anything breakable ahead | |
| Shoulders swapped: R1 held = lock, L1 = weapon/style (was L1 lock, R1 style) | 2026-12-16 player | done | `S:l1_weapon`, `S:l1_style`, lock scenarios on R1 | Verify live; pad 2 the same |
| Party panels and class text drawn over non-field screens: the sprite's naming screen after the Tropicallo, and the ending's last text ("...then ends...") | found 2026-12-17 (A3) | ending: fixed on `integration/som-convergence` (panels off while the game's HUD portraits are gone 8 frames, `S:campaign_final` checks the log line); naming screen: gone since the looks work, seen 2026-12-25 | `S:campaign_gaias_navel` shot `naming`, `S:campaign_final` shot `the_end`. On the naming screen the help text is partly covered and a stray purple sprite sits on "L M". The plain core, run from the same state cut to the core's 564,544 bytes, shows neither. Cause, partly: `party_hud_layer` (`som_ai_proxy.c` ~18908) only checks field mode (E4 = 1, E6 = 0x0F), and both screens keep it. The stray sprite was not traced | Naming screen: the HUD portraits stay in OAM, and $CC bit 3, $0A bit 5 and $D0 all also change in ordinary dialogue or cutscenes (tried 2026-12-17, each hid the panels in dialogue). Next: find the naming routine's own state (write watch on the debug core) or hook its event 0x1D3 |
| A hero pinned to a wall by an archer until death; `spy_play` failed when the test player ran into it | found 2026-12-24 (`64d8d9c` and before) | fixed: second wind (`src/som_second_wind.h`) | U:test-som-second-wind, S:second_wind, S:spy_play from six different starts | Play Night Work on the Link |
| Arena match called off, "ground not made: too slow" | live 2026-12-24 (`64d8d9c`) | fixed: likely grounds made ahead, fresh seeds before other samples, a slow land gives way to a quick one | S:lists_slow_ground | A match on the ship on the Link |
| `lists_duel` read an HP the companion's healing had changed | 2026-12-24 | test fixed (the hero starts nearly full, so healing cannot matter) | S:lists_duel | |
| A hero left standing outside a generated place, past its gate (Night Work, coast; the way out was never taken) | found headless 2026-12-24, once in about 40 contracts; how the hero got there was not seen | guarded: no floor within two tiles for two seconds puts a hero back (`som_place_keep`, all three modes) | S:place_outside | |
| The ultimate meter of the girl and the sprite emptied every frame: neither ever had an ultimate | since the meter was kept per class; found 2026-12-25 | fixed | S:ultimates_p2, S:ultimates_companion | Press X with a full meter as the girl |
| Monk: X with a full meter began the ultimate although a blow was coming, so no Intercept | found 2026-12-25 | fixed: the blow comes first | S:monk_intercept_full (fails without the rule) | Play a Monk |
| A Night Work contract that never ended: the last guard's chest lay in the only way out | found 2026-12-24, cause 2026-12-25 | fixed for every made place | S:spy_chest_in_the_way | |
| L + R + START held a little too long left the campaign on PAUSE after a side game | found 2026-12-26 | fixed: nothing reaches the game until the buttons are let go | S:leave_held_* (five modes; failed before) | |
| Hair in the wrong colour on map 128 in the harness only | 2026-12-25 | no fault of the game: the harness used an emulator core from 12-16. Build it with `scripts/build-cores.sh snes-plus-host` after a change in `patches/` | S:look_palettes | |
| ManaPlay not seen live | 2026-12-12 | requires manual verification | | Play one town game on the Link |
| Wave C intents, Phase C tactics not judged live | 2026-12-05 | requires manual verification | | A live session with the camp encounters |

**A3 campaign scenarios (2026-12-17, `feature/som-a3-checkpoints`).** 15
`campaign_*` scenarios, one or two per story segment (ROADMAP A3 table): 15
passed; full run 206/206 real-ROM, 54/54 unit targets. Kinds: real (the player's saves + pad input), synthetic (story flags
written and/or `goto_map`), and boss fights skipped by an HP poke with the
death and story script native. The sword at the falls (event 0x103) could
not be started headless, on the plain core either: requires manual
verification. So do the Tropicallo scene's walk back to 287, the trip from
the 2026-12-04 save to Upper Land, and the credits after the ending's last
text. `tools/test_som_headless.py` was red on main (its command list lacked
`until`, `until_field` and `trace`, used by `raid_combat_town*` and
`manablit_field`); it now lists them and `walkto`, and passes.

## 3. Branches not on main

By content (`git cherry`), 2026-12-15.

| branch | commits not on main | last | assessment |
| --- | ---: | --- | --- |
| feat/som-shuriken-kusarigama, feat/som-weaponmaster-armour, fix/som-hagane-size, fix/som-ninja-shuriken-vertical, fix/som-taijutsu-unarmed-label | 0 | 11-27 | On main by content: can be deleted |
| fix/som-summon-ukemi-telekinesis-balance-20261120 | 16 of 18 | 11-20 | Includes an Android fix that forwards Psionics and class controls. **Review**: may hold Android control fixes main lacks |
| feature/som-ultimate-combat-overhaul | 7 | 11-24 | Companion progression persistence, sword profiles, HUD rows. **Review** against later Waves |
| fix/som-charge-ai-party, fix/som-effect-render-priority | 2 each | 11-26/27 | Review |
| feature/som-phase-fi-acceptance-e | 1 | 12-07 | Swordsman mastery acceptance scenario. Review, likely mergeable |
| experiment/som-turbo-ai-input-bridge-20261111, feature/som-ai-android-core-20261113, feature/som-ai-memory-agent-20261112 | 6, 11, 4 | 11-12..14 | Early experiments. Likely superseded by the bridges on main; confirm before deleting |

Nothing here was merged or deleted in this audit.
