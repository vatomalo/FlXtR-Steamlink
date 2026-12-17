# SOM Ultimate: feature matrix

Audit of `main` at f9fc915 (2026-12-15), plus the save-state work on
`feature/som-ultimate`. It replaces the status tables of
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
| Save-state extension sections (progression, environment, world, generals, region) | needs verification | S:world_save_slots, S:mapgen_state, S:mapgen_state_home | `som_progress.h`, `som_world_store.h`, `som_ai_proxy.c` |
| Persistent world file (format 4, checksummed, transactional, atomic writes) | needs verification | U:test-som-world-e0, D:SOM-WORLD-OBJECTS | `som_world_store.h` |
| Performance instrumentation | verified | D:SOM-ARM-PERFORMANCE-RESULTS, live FPS 48.6 L:12-11 | `som_perf.h` |
| Headless real-ROM harness | verified | 178 scenarios, 54 unit targets | `tools/som_headless/` |
| Own audio path (proxy plays sound) | verified | L:12-11 | `som_audio_out.h` |

## Characters and appearance

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Character creator (hair, palettes, naming) | needs verification | S:character_creator*, U:test-som-creator. Creator plus ManaRig heads deployed L:12-10. |
| Anatomy | partial | ManaRig head socket is per picture and per hero (D:SOM-ANATOMY-RIG). Neck, hands, grips, back and feet sockets are **missing**, and so are body types and proportions. |
| Modular equipment art | partial | Armour (Monk art), weapon masks, weapon styles, throw skins. Gloves, boots, capes and facial hair are **missing**. |
| Animation extensions (cartwheel, ukemi, flykick, clones, trails) | needs verification | S:cartwheel, S:ukemi_armour, S:bunshin*; frame packs from the ROM |
| Creator tooling (calibration overlay, contact sheets, socket view) | partial | Anatomy tool: `tools/som_anatomy_tool.c`. No socket overlay or contact-sheet regression test. |
| P1/P2/P3 parity of appearance | needs verification | Heads found by palette for all 3 (fd7d6d8). Not checked on every pose. |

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
| Cooperative party techniques | missing | |

## World

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Ecology, camps, wildlife (Wild Kingdom) | needs verification | Deployed 12-04; S:wild* |
| Raids | needs verification | **Off** by default. Red screen of 11-18 fixed headless 12-17 (raider sprite list buffer, no town raid while a villager holds a monster slot); live hour pending |
| World objects (barrels, chests, torches, population) | needs verification | S:barrel*, S:object*, S:world* |
| NPC schedules | prototype | Tools-side schedules, native NPC walk (D:SOM-LIVING-WORLD, 11-13) |
| NPC memory (villager learning) | needs verification | Bridge sqlite; stitched speech |
| Factions, reputation, economy, rumours, events | missing | Generals and camps carry faction ids only |
| Lighting, darkness | verified | "loved" L:12-01 |

## Modes

| mode | status | evidence / gap |
| --- | --- | --- |
| Original campaign with extensions | needs verification | No automated campaign checkpoints past the early maps |
| Watts' Arena (waves, rematches, camps) | needs verification | U:test-som-arena, S:arena_imperial |
| Generated region (roguelite base): 3 rooms, gate, Luka keeper, sagas | needs verification | 10 S:mapgen_* scenarios; deployed L:12-15, not yet played |
| Roguelite run rules (defeat, modifiers, run progression) | missing | Trips have no run rules |
| ManaPlay (Town of Shadows, Impostor's Guild, Royal Court) | needs verification | S:manaplay*; MP-A built (D:SOM-MANAPLAY); not seen live |
| Shadow agents | broken | S:shadow_agents cannot start (see regressions) |
| Deceptive Dice | superseded | Separate native game in the FlXtR Games menu (D:DECEPTIVE-DICE), not inside SoM |
| Card game, fishing, racing, other town activities | missing | |

## Presentation

| subsystem | status | evidence / gap |
| --- | --- | --- |
| Camera director (zoom, duel, foe memory) | verified | "loved" L:12-11 |
| 2.5D terrain | prototype | Off by default: 39 FPS against 45.6 flat (D:SOM-ARM-PERFORMANCE-RESULTS) |
| ManaBlit background rasteriser | prototype | Opt-in `FLXTR_MANABLIT_MODE=hybrid`. S:manablit_field and S:manablit_resume cannot start. |
| HUD lift, status tags | needs verification | |
| Party banter (ManaBanter) | needs verification | U:test-som-banter. S:manabanter cannot start. |
| Overlay text (bubble, top box, modal) | verified | U:test-som-overlay; top box used by the sagas |

## Platforms

| platform | status | evidence |
| --- | --- | --- |
| Steam Link | verified | Daily live use |
| Android | needs verification | Touch controls 9eb3bd8; Android bridge |
| Linux desktop | needs verification | `scripts/build-linux.sh` |
| Windows | needs verification | `scripts/build-windows.sh`, `package-windows.py` |
| Steam Deck | missing | No Deck-specific build or test; Linux build untested there |
