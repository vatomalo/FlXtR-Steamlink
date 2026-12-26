# SOM Ultimate: feature matrix

Audit of `main` at f9fc915 (2026-12-15), plus the save-state work on
`feature/som-ultimate`. Rows on the modes, combat telemetry and scenarios that
could not start were checked again on 2026-12-24 against the suites and the
Steam Link's own logs; the other rows still date from the audit. It replaces the status tables of
`docs/SOM-ULTIMATE-AUDIT.md` (2026-11-15, kept as history).

**Status words** (from the directive, section 2):

| word | meaning here |
| --- | --- |
| verified | runs on the real Turbo ROM in the headless suite **and** was seen working live on the Steam Link (by the player or by a live log) |
| needs verification | implemented and tested (unit and/or real-ROM headless), never confirmed live, or only confirmed before later changes |
| partial | some of what the directive asks exists; the rest is missing (listed) |
| prototype | exists, opt-in or experimental, known not fit for default use |
| broken | known failure or switched off because of one |
| missing | nothing in code (searched by behaviour, not only by name) |
| superseded | replaced by another implementation (named) |

**Evidence keys.**
- `S:name` = headless scenario `tools/som_headless/scenarios/name.txt`.
- `U:target` = `make target`.
- `L:date` = seen live on the Link.
- `D:file` = statement in that doc.

Baseline results are in `SOM-ULTIMATE-REGRESSIONS.md`.

## Runtime foundations

| subsystem | status | evidence | main files |
| --- | --- | --- | --- |
| Native core integration (snes9x2005 + FlXtR patches, `retro_flxtr_rom` hook) | verified | daily live use; hook core deployed L:12-15 | `patches/snes9x2005-*.patch`, `scripts/build-cores.sh` |
| Libretro proxy (wraps the core, all extended runtime) | verified | live; U:test-som-ai-proxy | `src/som_ai_proxy.c` (23,000 lines: see architecture) |
| WRAM / VRAM / OAM / ROM access, runtime ROM patching | verified | live; mapgen live install S:mapgen_trip | `som_ai_proxy.c`, `som_mapgen.h` |
| Save-state extension sections (progression, environment, world, generals, region, mode record) | needs verification | S:world_save_slots, S:mapgen_state, S:mapgen_state_home, S:mode_arena_state, S:mode_region_state | `som_progress.h`, `som_world_store.h`, `som_mode_policy.h`, `som_ai_proxy.c` |
| Persistent world file (format 4, checksummed, transactional, atomic writes) | needs verification | U:test-som-world-e0, D:SOM-WORLD-OBJECTS | `som_world_store.h` |
| Performance instrumentation | verified | D:SOM-ARM-PERFORMANCE-RESULTS, live FPS 48.6 L:12-11 | `som_perf.h` |
| Headless real-ROM harness | verified | 178 scenarios, 54 unit targets | `tools/som_headless/` |
| Own audio path (proxy plays sound) | verified | L:12-11 | `som_audio_out.h` |

## Characters and appearance

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Character creator, looks, heads | headless-tested | S:creator*, S:look_*, U:test-som-look, U:test-som-creator. Device: not verified. |
| Rig of every hero picture | headless-tested | 636 checked poses (`docs/SOM-ANATOMY-RIG.md`), S:rig_watch_*, `som_look_tool check`. Device: not verified, speed not measured. |
| Body builds and garments | headless-tested | S:look_bodies; 8960 shaped pictures checked by `som_look_tool check`. Weapon does not follow the body; no head size. |
| Found gear, worn from the equip menu | headless-tested | S:gear_found (a real kill, the menu by pad, save state), S:gear_boss, S:gear_chest (world chests), S:gear_creator (new game, preset). The game's own chests, generals and arena finds: code only. 148 pieces, looks only. |
| Outfits by occasion | headless-tested | S:look_wardrobe (combat, save state). Town, arena, night, court and wilds: unit-tested only. |
| Characters as data: villagers, merchants, guards, fighters, generals (D:SOM-CHARACTERS) | headless-tested | S:npc_looks, S:people_door, S:people_creator, S:people_file, S:people_general, U:test-som-npc-look. Generals: marks at the crown only. Story characters keep their own pictures. |
| Look packs, PNG import, calibration | partial | `tools/som_look_import.py`, `som_look_tool`, creator ADJUST. No side-by-side calibration editor. |
| Contextual states (wet, injured, worn), expressions by event | missing | |
| Animation extensions (cartwheel, ukemi, flykick, clones, trails) | needs verification | S:cartwheel, S:ukemi_armour, S:bunshin*; frame packs from the ROM |
| Cost on the Steam Link and Android | partial | People on a village street: 0.5 to 1.6 ms a frame on the Steam Link (headless, 2026-12-25). Hero bodies and garments there, and Android: not measured. |

Fixed 2026-12-25, Night Work contract 1: a fallen guard's chest could lie in the
only way out and never went. It goes after ten seconds in every made place
(S:spy_chest_in_the_way; 40 of 40 contracts from different starts end).

The rows below keep their old evidence label. What was checked again on
2026-12-25 stands in the section "Operation Convergence" at the end.

## Combat and classes

Classes in code (`src/som_disciplines.h`): Swordsman, Monk, Ninja, Mage,
Cleric, Warlock, Summoner, Dancer, Weaponmaster, Rogue, Samurai, Archer,
Hunter, Necromancer, Artificer and Mentalist, plus the classless start.

| class (directive name) | status | evidence / gap |
| --- | --- | --- |
| Swordsman | needs verification | Parry on main (S:parry*); footwork and Mastery (S:footwork*, S:mastery*); guard break and charge |
| Weaponmaster | partial | Twin arsenal (S:arsenal*). Disarm and improvised weapons are missing. |
| Samurai | needs verification | Issen, Iai counter, Zanshin (ae3dc28). Stances and posture are missing. |
| Ninja | needs verification | Bunshin, Kawarimi, shuriken, Shunshin, stealth (S:ninja*, S:kawarimi_barrel, S:shuriken*). Kusarigama on main (feat/som-shuriken-kusarigama content is on main). |
| Monk | verified | B string (Storm + Tekken), "loved" L:11-26; rock breaking S:monk_rock* |
| Rogue | partial | Shadowstep and backstab. Pickpocket, traps and poison are missing. |
| Swordmaster | missing | no class |
| Valkyrie | missing | no class |
| Starlancer | missing | no class |
| Dancer | partial | Class exists; rhythm loop missing |
| Gunslinger | missing | no class. Artificer is the nearest existing class (ammo: S:ammo). |
| Mentalist / Psionics | needs verification | `som_mentalist.h`, telekinesis (S:mentalist*, S:mentalist_tk_object) |
| Archmage | partial | Mage exists (bolt jab and painted ball). Spell weaving and elemental reactions are missing. Casters have identical DPS (D:som-balance, 11-25). |
| Summoner | partial | Summons re-skin any monster; familiar (S:companion*). Commands and formations are missing. |
| Necromancer | needs verification | Undead raise (8b25f25), S:necro* |
| Cleric, Warlock, Archer, Hunter, Artificer | needs verification | Class kits exist; per-class audit pending (`SOM-CLASS-ASSESSMENT.md`, 11-16, is stale) |
| Combat events and attribution (shared) | needs verification | Waves A and B (S:combat*), U:test-som-combat-events |
| Hitstop, hit feedback, cancels | partial | Per class, no shared audit |
| Getting up (second wind) | needs verification | U:test-som-second-wind, S:second_wind, S:spy_play. An archer could pin a hero against a wall until death; two knockdowns close together now give one way out |
| Combat telemetry and class comparison | needs verification | S:combat_ownership_three, `tools/som_headless/class_lab.py`, D:SOM-COMBAT-USAGE. Unique action IDs, combo transitions and missed defence chances are **missing** |

## Progression

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Discipline XP from use, diminishing returns | needs verification | S:no_free*, S:combat_rabites; weapon hits train the striker's class and weapon (12-17) |
| Perks (221-perk DB, inherited perks) | needs verification | S:perks*, U:test-som-perks, D:SOM_PERK_DATABASE |
| Classless start, level 5 unlocks | needs verification | memory 11-25 |
| Skill levels separate from class mastery | partial | D:SOM-PROGRESSION (audit of every track, 12-17): game level and weapon proficiency (native), discipline levels (party), commitments (per hero), styles, perks. Weapon styles still device-wide; reputation missing |
| Class commitment (max 3 per hero, confirmed in the menu, respec off combat maps, AI follows, migration) | needs verification | U:test-som-progression, U:test-som-ai-proxy, S:commit_menu_flow, S:commit_switch_refused, S:commit_state_roundtrip, S:commit_respec_town, S:commit_respec_combat_refused; not seen live |
| Anti-farming (invulnerable targets, own summons, objects, heals, dodge repeats, guards, state replays) | needs verification | Confirmed-hit ledger, repeat guard, heal gain (D:SOM-PROGRESSION section 3); U:test-som-progression; S:xp_barrel_no_xp, S:xp_familiar_no_xp, S:xp_heal_full_no_xp, S:xp_guard_no_xp, S:xp_dodge_repeat, S:xp_state_replay |

## AI

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Party AI (proxy) + Qwen bridge goals/critic | needs verification | Bridges run on the Link; S:ally*, S:companion* |
| Gambits | partial | `som_gambit.h`, ring strategy menu; conditions limited |
| Enemy tactics (Phase C), intents arbiter (Wave C) | needs verification | Deployed 12-05; U:test-som-enemy-*; not judged live |
| Generals, lineage, succession (Waves D-F) | needs verification | S:general*, U:test-som-general, U:test-som-lineage |
| Cooperative party techniques (Tandem) | headless-tested | `src/som_tandem.h`; U:test-som-tandem, S:tandem_players (two pads), S:tandem_companions. 21 pairs of roles. A caster companion's own spells do not count: the game does not say who cast them. No three-hero technique. |

## World

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Ecology, camps, wildlife (Wild Kingdom) | needs verification | Deployed 12-04; S:wild* |
| Raids | needs verification | **Off** by default. Red screen of 11-18 fixed headless 12-17 (raider sprite list buffer, no town raid while a villager holds a monster slot); live hour pending |
| World objects (barrels, chests, torches, population) | needs verification | S:barrel*, S:object*, S:world* |
| NPC schedules | prototype | Tools-side schedules, native NPC walk (D:SOM-LIVING-WORLD, 11-13) |
| NPC memory (villager learning) | needs verification | Bridge sqlite; stitched speech |
| Characters who speak: talks between townsfolk, news and rumours of real events, questions to the party, spoken orders | needs verification | D:SOM-SOCIETY; U:test-som-society; S:society_*, S:orders_*, S:camp_talk. Written only: no voice, no speech audio |
| People of the world: 164 named residents in ten towns, homes, days, talks in the blue box, work, services | needs verification | D:SOM-FOLK; U:test-som-folk; S:folk_*; not seen on a device |
| News from the other modes in the towns | headless-tested | Arena, Trek, Night Work, Shadows and the four intrigue games leave an event in the chronicle; U:test-som-society, S:society_theft and the end of each mode's scenario |
| Factions and world events | partial | Generals and camps carry faction ids; townsfolk hold an opinion of the party (D:SOM-SOCIETY); camps and events move the towns' goods (D:SOM-FOLK) |
| Lighting, darkness | verified | "loved" L:12-01 |

## Modes

| mode | status | evidence / gap |
| --- | --- | --- |
| Original campaign with extensions | needs verification | Campaign checkpoints + 15 scenarios, every segment opening to the ending, pass headless (ROADMAP A3; real up to the player's 2026-12-04 save, synthetic beyond); no full live run yet |
| Mode policy and lifecycle (entry/exit, inventory scope, defeat, rewards, save rule) for Arena, region, ManaPlay | needs verification | U:test-som-mode-policy; S:mode_arena_exit, S:mode_arena_defeat, S:mode_arena_state, S:mode_arena_repeat, S:mode_region_exit, S:mode_region_defeat, S:mode_region_state, S:mode_region_repeat, S:mode_manaplay_load (`som_mode_policy.h`, 2026-12-17); not seen live |
| Watts' Arena (waves, rematches, camps) | needs verification | U:test-som-arena, S:arena_imperial, S:mode_arena_* (entry/exit, defeat, save state inside, repeat entry through the mode policy) |
| Arena castle (hub: registrar, tournaments, practice, records, medal goods, rivals) | verified | U:test-som-arena-hub, S:hub_*, S:lists_watts; D:SOM-GRAND-ARENA; L:12-24 (entered, people there, a rival spoken to and beaten, paid, way home) |
| Grand Arena (duel, team, tag, free for all, faction war, survival, gauntlet, cup, league, practice on generated ground; boss rush in Watts' room; ratings, named fighters) | partial | L:12-24 single matches settled and paid (no log of cups, leagues or team formats seen); a match on the ship was called off, its ground too slow to make, fixed since and not yet played. U:test-som-grand-arena, S:lists_*; open parts listed in D:SOM-GRAND-ARENA; not seen live |
| Night Work (spy game from Neko: guards with cones and ears, clean blows, scroll and captain jobs, pay once) | verified | U:test-som-spy, S:spy_*, S:manaplay_invite; D:SOM-SPY; L:12-24 (contracts up to 9, won and lost, paid) |
| Generated region (roguelite base): 3 rooms, gate, Luka keeper, sagas | needs verification | 10 S:mapgen_* + 4 S:mode_region_* scenarios; deployed L:12-15, not yet played |
| Roguelite run rules (defeat, modifiers, run progression) | partial | Defeat rule built (C2): back to Luka, trip items lost, HP/MP as at entry (S:mode_region_defeat, S:mode_region_state); no run modifiers or run progression |
| Expansion of Intrigue (Royal Court, Impostor's Guild, Mysteries of Mana, Treasure Hunters from a merchant's Games) | needs verification | U:test-som-intrigue, S:intrigue_*; D:SOM-INTRIGUE; not seen live, not measured on the Link |
| ManaPlay (Town of Shadows) | needs verification | S:manaplay*, S:mode_manaplay_load (start/end through the mode lifecycle; a state load ends a town game); MP-A built (D:SOM-MANAPLAY); not seen live |
| Shadow agents | needs verification | S:shadow_agents starts and passes again (12-24); still a separate board, not the native mode the directive asks for |
| Deceptive Dice | superseded | Separate native game in the FlXtR Games menu (D:DECEPTIVE-DICE), not inside SoM |
| Card game, fishing, racing, other town activities | missing | |

## Presentation

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Camera director (zoom, duel, foe memory) | verified | "loved" L:12-11 |
| 2.5D terrain | prototype | Off by default: 39 FPS against 45.6 flat (D:SOM-ARM-PERFORMANCE-RESULTS) |
| ManaBlit background rasteriser | prototype | Opt-in `FLXTR_MANABLIT_MODE=hybrid`. S:manablit_field and S:manablit_resume pass (12-24). |
| HUD lift, status tags | needs verification | |
| Party banter (ManaBanter) | needs verification | U:test-som-banter. S:manabanter passes (12-24). |
| Overlay text (bubble, top box, modal) | verified | U:test-som-overlay; top box used by the sagas |

## Platforms

| platform | status | evidence |
| --- | --- | --- |
| Steam Link | verified | Daily live use |
| Android | needs verification | Touch controls 9eb3bd8; Android bridge |
| Linux desktop | needs verification | `scripts/build-linux.sh` |
| Windows | needs verification | `scripts/build-windows.sh`, `package-windows.py` |
| Steam Deck | missing | No Deck-specific build or test; Linux build untested there |

## Operation Convergence (branch `feature/som-xmas-alpha`, from 2026-12-25)

Headless on the real ROM; nothing here was played on a device.

| what | status | evidence |
| --- | --- | --- |
| Ultimates, 16 classes, boy | restored, headless-tested | S:ultimates_press, S:ultimates_lapse |
| Ultimates of the girl and the sprite | regressed (meter emptied every frame), restored | S:ultimates_p2, S:ultimates_companion, S:ultimates_switched |
| Monk: Intercept with a full or running ultimate | regressed (X began the ultimate instead), restored | S:monk_intercept, S:monk_intercept_full |
| Night Work contracts always end | restored | S:spy_chest_in_the_way |
| Music box in the opening and after a game over | fixed: waits for the field | S:native_hud_screens |
| Party panels on the sprite's naming screen | already gone | S:campaign_gaias_navel, shot `naming` |
| Modes and towns share one chronicle | new | see World |
| Tandem techniques | new | see AI |
| Frame time on the Steam Link after the merge with the residents | unchanged within the spread | heavy field, core alone without RetroArch's output, 6 x 400 frames each, 2026-12-26: 8b953f2 19.1 ms, 4837820 18.7 ms (rounds differ by 1-2 ms); 95 % 26-37 ms in both: those peaks are open. Whether a video was playing beside it was not checked |
| Scenes on the road: 92, eight kinds of land; *Give* as a verb, six people to help, four scenes that follow | new, headless-tested | `SOM-FOLK.md`; tests/som_scene_test.c, S:scene_gift, S:scene_leave, S:scene_ruins, S:scene_give, S:scene_off_towns |
| Push: walking on against a barrel, crate or chest slides it | new, headless-tested | U:test-som-object-actions, S:object_push |
| Combine; pull without a class technique | missing | Hunter's chain and Mentalist's grip do pull |
| Economy: stocks in ten towns, traders, raids, prices, wages, own loads | implemented, installed on the Steam Link 2026-12-26 (its log shows the stocks run), trading not seen there | unit test-som-goods, S:folk_goods, S:folk_trade, S:folk_raided (D:SOM-FOLK "Goods"). The game's own shops keep their prices |
| Modes leave something in the world: expedition goods, safer roads after Night Work, cheaper services after arena wins, trust after a town game | implemented, not seen on a device | unit test-som-goods, S:folk_fame, S:expedition_run, S:expedition_play, S:expedition_leave, S:expedition_defeat. Safer roads after Night Work: rule only, no real-ROM run of its own. Missing: Court decisions moving factions, defeated arena fighters recruited by generals, rescued people taking up a trade |
| One schema for heroes, residents, generals, rivals | partial | residents and looks as data (D:SOM-CHARACTERS); generals and arena rivals are still C tables |
