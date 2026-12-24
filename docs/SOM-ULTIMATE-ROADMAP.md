# SOM Ultimate: roadmap

This is the persistent plan. Update it when a stage ends.
- Status words are those of `SOM-ULTIMATE-FEATURE-MATRIX.md`.
- Test words are those of `SOM-ULTIMATE-REGRESSIONS.md`.
- Release categories: **blocker**, **1.0**, **desirable**, **post-1.0**,
  **experimental**.

Last update: 2026-12-17 (Operation Convergence: A2 fixed headless, A3 checkpoints, A4.3 sections, A6 mode policy, B6 progression; integration/som-convergence).

## Principles that decide order

1. The campaign stays completable, and saves stay safe, before anything new.
2. Extend the system that exists (see the owners table in
   `SOM-ULTIMATE-ARCHITECTURE.md` §3); no second source of truth.
3. A stage ends with:
   - real-ROM scenarios;
   - a live check where gameplay changed;
   - updated docs;
   - one reviewable commit.
4. Characters speak in writing: speech bubbles for what passes by, the blue
   text box for what matters (`SOM-SOCIETY.md`). No voice acting, voice
   profiles, speech synthesis or dialogue audio, and no acceptance test for
   any of them. Written dialogue is tested instead: true to the world's
   events, in character, never in the way of play.
5. The Link has no frame headroom (`SOM-ULTIMATE-PERFORMANCE.md`). New
   per-frame work names its cost.

---

## Milestone A: stabilisation

### A1. Green baseline: blocker

- **Status:** done 2026-12-16: every scenario starts (the last one,
  `adventurer_opening_sword`, uses `opening_falls.state`); full runs since
  then pass on one commit (stage log).
- **Files:** `tools/som_headless/`, `~/data/som-headless-states/`.
- **Acceptance:**
  - every scenario starts;
  - the full suite and all 54 unit targets pass on one commit;
  - the result is recorded in REGRESSIONS.

### A2. Raids: blocker (they stay off until fixed)

- **Status:** fixed headless 2026-12-17, still off by default (marker
  `som_ai_raids_enable`) until the live hour.
- **Cause (real ROM, write watch on a debug x86 core):**
  - a town's monster slots have no sprite list buffer (`+0x6C` = 0); a
    combat map gives slot k `7E:0D60 + 0x50 * k`;
  - `$C0:F210` rebuilds an object's list only on a combat map
    (`BIT $ED / BPL`), and a raid turns that flag on;
  - so the first hit on a raider wrote its list at `7E:0020` on
    (`$C0:F2C3`, `$C0:F2EE`, `$C0:F6B5`), over the PPU shadows.
  - Also a villager in a monster slot has 0 HP and dies when combat turns
    on (live: villager C4 dying).
- **Fix:**
  - a raider placed in a slot with `+0x6C` = 0 gets that slot's buffer;
  - a town raid is refused while any monster slot is active ("RAID
    refused: a town object holds a monster slot").
- **Limit:** where a villager stands in a monster slot (the live Potos had
  C4 in object 3) there is no raid. Letting villagers step aside is a
  later change.
- **Files:** `src/som_raid.h`, raid glue in `som_ai_proxy.c`.
- **Acceptance:** a raid started from a combat state never touches direct
  page; a scenario covers it; a live hour with raids on and no red screen.
- **Tests:** `U:test-som-raid` (refusal, buffer); `S:raid_combat_town`
  (refused in Potos, no villager dies, flag off); `S:raid_combat_town_fight`
  (slots emptied, 11 hits, repelled, `$20` stays `1700`).
- **Next:** with the user: install, marker on, an hour with raids on the
  Link (the save must reach a town with free monster slots).

### A3. Campaign checkpoints: blocker (B1)

- **Status:** headless done 2026-12-17 (`feature/som-a3-checkpoints`): a
  checkpoint and a passing scenario for every segment, **real** where the
  player's saves reach, **synthetic** beyond. Live run still needed for B1.
- **Saves found** (`~/backups/som-saves`, copied to
  `~/data/som-headless-states/campaign/`, which has a README):
  - `20261113-214008` = `20261113-230840` (byte-identical): boy alone,
    level 6, Potos house 259, CF10 = 3 (sword pulled, Mantis Ant ahead);
  - `20261204-link`: party 26/25/25, house 262 off map 144, past the
    Jabberwocky (CF1E = 8); the Spring Beak (Upper Land, CF21 = 0) is next;
  - `20261113-214008/...state.auto` (4096 bytes) is not a snes9x state:
    unusable.
- **Kinds:**
  - **real:** the player's save, then pad input only;
  - **synthetic:** a real checkpoint with story flags written and/or the map
    entered with `goto_map`; files are `synthetic_*`;
  - **shortcut:** a boss fight skipped by poking its HP to 1 with 5 pending
    damage. The death, the boss's event script, its flags and its map
    change stay native.
- **How segments were mapped:** boss records from the ROM (`map_record`
  in `~/data/som-db`) give each boss's map and story flag. The boss
  event scripts (flag writes, MAP_CHANGE) were scanned from the ROM.
  Place names come from the boss (community guides): the ROM has none.

| segment | checkpoint | kind | scenario | crosses | result |
| --- | --- | --- | --- | --- | --- |
| Potos Falls | `opening_falls.state` (New Game recipe) | real | `campaign_potos_falls` | gate cutscene 0x104; exit 128→129; CF10 0→3 | passed |
| Potos / Mantis Ant | `campaign/real_potos_village_20261113`, `real_mantis_ant_20261113` | real | `campaign_potos_village`, `campaign_mantis_ant` | villager talk; house door; elders' cutscene → map 260, CF10 3→6; Mantis death (shortcut) → map 131, CF10 ≥7, CF0B = 2 | passed |
| Water Palace | `campaign/synthetic_water_palace` (flags unchanged), `synthetic_jabberwocky` (CF50 = 1) | synthetic | `campaign_water_palace`, `campaign_water_palace_jabberwocky` | Luka talk; exit 139→135; Jabberwocky death (shortcut) → map 139, CF1E = 5 | passed |
| Gaia's Navel | `campaign/synthetic_tropicallo` (CF14 = 0) | synthetic | `campaign_gaias_navel` | four Tropicallo rounds (shortcut), CF14 0→4; the sprite's naming screen; CF15 7→8, CF0E 1→2 (recruitment) | passed; the walk back to 287 requires manual verification |
| Pandora (ruins) | `campaign/synthetic_pandora_ruins` (CF1A = 5) | synthetic | `campaign_pandora_ruins` | native scene into the Wall Face room 166; death (shortcut) → 164 → 167, CF1A = 7 | passed |
| Witch's Castle | `campaign/synthetic_spikey_tiger` (CF17 = 5) | synthetic | `campaign_witch_castle` | Spikey Tiger death (shortcut) → map 309, CF17 = 6 | passed |
| Player's latest save | `campaign/real_house262_20261204` | real | `campaign_upper_land_eve` | house doors 262→144→263; villager talk | passed; the trip on to Upper Land requires manual verification |
| Upper Land | `campaign/synthetic_spring_beak` (flags unchanged) | synthetic | `campaign_upper_land` | Spring Beak death (shortcut): CF21 = 3, CF22 = 1, after-scene | passed |
| Ice Country | `campaign/synthetic_frost_gigas` | synthetic | `campaign_ice_country` | Frost Gigas death (shortcut) → 363 → 75, CF26 = CF56 = 6 | passed |
| Later transitions | `campaign/synthetic_minotaur` | synthetic | `campaign_later_minotaur` | Minotaur death (shortcut): CF2C = 3 | passed |
| Mana Fortress | `campaign/synthetic_buffy`, `synthetic_dread_slime` | synthetic | `campaign_mana_fortress`, `campaign_mana_fortress_dread_slime` | deaths (shortcut) → 248 / 250, CF4E 0→1 | passed |
| Final completion | `campaign/synthetic_mana_beast` (CF4E = 8) | synthetic | `campaign_final` | Mana Beast death (shortcut): CF4E = 9, flag 0 cleared, the ending (maps 8, 180, 149, 146, 152, 103, 101) to the last text on 107 | passed (same frame on the plain core); credits/reset require manual verification |

Real campaign progress from the player's saves is unavailable past the
2026-12-04 save (Upper Land and later). Every synthetic row stays synthetic
until a real save reaches it.

- **Not reproduced:**
  - the sword in the stream at the falls (record 0, event 0x103). A placed
    hero with B, or walking into it, did not start it, with the extensions
    on or on the plain core. Requires manual verification.
- **Found:** with the extensions on, the party panels, the class text and a
  stray sprite are drawn over two screens: the mid-game naming screen, and
  the ending's last text. Parts of the help text are covered. The plain core
  shows neither (REGRESSIONS §2).
- **Tools:**
  - harness `walkto X Y MAX`: closed-loop d-pad walk;
  - `tools/som_headless/route.py`: plans `walkto` lines from a WRAM dump;
  - recipes `states/campaign_real_potos.txt`, `campaign_real_20261204.txt`,
    `campaign_synthetic.txt`.
- **Next:**
  - a live run on the Link (B1);
  - replace synthetic rows with real ones as the player's saves advance
    (back up the `.srm` and add a recipe);
  - fix the overlay on non-field screens (owner of `som_party_panels`).

### A4. Save-state integrity: blocker (B3)

- **A4.1 region section. Done 2026-12-15** (`feature/som-ultimate`):
  - `SOMMAPG1`, the last 256 bytes;
  - rebuild and reinstall the state's trip from the cache with hashes
    checked;
  - if it can't be rebuilt, the party goes home;
  - tests `S:mapgen_state` and `S:mapgen_state_home` passed;
  - Link cost of a cache rebuild not measured.
- **A4.2. Done 2026-12-16.** Round-trip scenarios for progression, environment, world and
  generals in one state, plus an "older state" case for each.
  - Acceptance: every section loads, or is kept with a log line;
  - no duplicated objects or rewards after load.
  - Progress 2026-12-16: progression done (`S:state_progress_roundtrip`: a Monk state
    loaded over a Necromancer brings the Monk back; the restore log names the class).
    World (`S:world_save_slots`), generals (`S:wild_camp_state`) and the region
    (`S:mapgen_state`) already had theirs. Environment done 2026-12-16: the section now
    logs its restore (cells per surface) or why it cleared the surfaces (older state, not a
    field, other ROM or map); `S:environment_state` (fire comes back over water) and
    `S:environment_state_older` (`FLXTR_SOM_ENV_STATE=0`). Older states and all sections
    done 2026-12-16: `FLXTR_SOM_PROG_STATE=0` (core bytes only), `FLXTR_SOM_WORLD_STATE=0`
    (world and generals absent) and `FLXTR_SOM_GEN_STATE=0` write states as older builds did;
    each load keeps the missing sections with a line (before, a core-only state loaded silently,
    and a state without a world kept the generals silently; a core-only state inside the
    region now sends the party home like one without the region's section). A region restore
    of the installed trip logs `MAPGEN restored from the save state`. Scenarios
    `S:state_progress_older`, `S:world_state_older` (the barrel spawned after the snapshot
    stays, once), `S:generals_state_older`, `S:state_all_sections` (Monk, fire, world with
    barrel 1 and no barrel 2, generals and region trip 1 back in one load).
- **A4.3 table-driven sections. Done 2026-12-17** (`feature/som-a43-state-sections`):
  - `src/som_state_sections.h` (pure): a container after the core's bytes,
    `SOMSTAT2` header then one frame per section (tag, version, length,
    CRC-32); the proxy's table names progression `PROG`, environment `ENVI`,
    world `WRLD`, generals `GENS`, region `MAPG`, each with its versions and
    a size bound;
  - load is transactional: every frame is walked and checked (tag, version,
    bound, inside the buffer, CRC) before the core's bytes or any section are
    applied; a bad section is skipped with one `STATE section ...` line and
    the runtime keeps it (surfaces cleared, region treated as absent); an
    unknown tag is skipped; a frame cut short (interrupted write) ends the
    walk, the frames before it stand; absent sections keep their old lines;
  - the previous layout (main before A4.3) is still read by
    `som_ss_parse_legacy`, finding the sections exactly as before; tests
    write it with `FLXTR_SOM_STATE_LAYOUT=1`;
  - unit `test-som-state-sections` (bad size, checksum, CRC field, version,
    unknown tag, a length past the end, every cut of the buffer, zeroed tail,
    repeated parse, repeated tag, writer bounds, legacy shapes); the proxy
    unit test checks both layouts (repeated load, damaged world and
    progression, an interrupted write);
  - real ROM: every A4.1/A4.2 state scenario unchanged and passing;
    `S:state_all_sections_legacy` (the previous layout of every section).
- **Saga progress in the state. Done 2026-12-17** (was the known limit
  "a reinstalled trip's story restarts at act I"): the region section is now
  version 2 with the story's progress (acts shown, foes seen, acts done,
  reward earned; current act and objective; the trip's story key; FNV).
  Loading a state inside the region resumes the same act, and an act already
  met or a reward already earned stays so. A version-1 section (previous
  layout) loads and restarts the story at act I with a line.
  `S:saga_state_resume` (trip 1 reinstalled after trip 2, act II resumes and
  can be met), `S:saga_state_reward` (three loads after the reward: one
  reward chest, act III cannot be met again), `S:saga_state_older`.
  - Not covered: the queued story pages of the moment of the save are not
    kept (they belong to the other timeline); an older build cannot read a
    layout-2 state (it would hand the whole buffer to the core).

### A5. Link performance table: blocker (B6)

- **Status:** the last full table is from 2026-11-15.
- **Acceptance:**
  - P50/P95/P99 frame interval and FPS in field and combat, defaults on,
    game closed for measurement;
  - the proxy split by phase.
- **Next:** at the next time the player hands over the Link.

### A6. Mode policy foundation: 1.0 (enables C)

- **Status:** done headless 2026-12-17 (branch `feature/som-a6-mode-policy`,
  not merged, not live). `src/som_mode_policy.h` (pure) holds one policy
  row per mode and one lifecycle: idle -> entering -> active -> exiting ->
  idle, with an entry snapshot (party HP/MP/positions, item ring, AI bytes,
  way back, Magic Rope spot) and a 128-byte `SOMMODE1` save-state record.
- **Acceptance:** `som_mode_policy.h` (pure) covering:
  - entry and exit conditions;
  - inventory scope;
  - rewards;
  - defeat;
  - save rule.

  The region and Arena use it; each has entry and exit scenarios.
- **Tests:** `U:test-som-mode-policy`; `S:mode_arena_exit`,
  `S:mode_arena_defeat`, `S:mode_arena_state`, `S:mode_arena_repeat`,
  `S:mode_region_exit`, `S:mode_region_defeat`, `S:mode_region_state`,
  `S:mode_region_repeat`, `S:mode_manaplay_load`.
- **Save hook:** three small insertions in `retro_serialize_size`,
  `retro_serialize`, `retro_unserialize` (the record is the very last
  section, stripped first on load); to fold into `som_state_sections.h`.
- **Not in the policy yet:** rewards are described but paid by each mode's
  own glue (arena gold, region chests); class availability and AI
  restoration are fields only (every mode: all classes, AI kept).

---

## Milestone B: combat and characters (after A1-A4)

| item | category | status | next action |
| --- | --- | --- | --- |
| B1 per-class audit (basic loop, defence, mobility, resources, AI, P2/P3) for all 16 classes; replace `SOM-CLASS-ASSESSMENT.md` | 1.0 | partial | one scenario per class: B string, dodge, X role, AI picks |
| B2 Caster depth (Mage → Archmage loop: weaving, elemental reactions); casters had identical DPS 11-25 | 1.0 | partial | measure the current caster loop in the Arena, then reactions water+lightning and ice+impact |
| B3 New classes: Swordmaster, Valkyrie, Starlancer, Gunslinger | desirable | missing | specs first; reuse weapon styles and Artificer ammo |
| B4 Anatomy sockets beyond the head (hands/grips, back, feet), body types | 1.0 | partial | extend ManaRig per picture: grip socket from weapon frames |
| B5 Creator tooling: contact-sheet regression over every pose for P1-P3 | 1.0 | partial | `tools/som_anatomy_tool.c` output as an S: test |
| B6 Skill progression separation (skills / class mastery / proficiency) and anti-farming; class commitment (P1) | 1.0 | needs verification (12-17, `feature/som-b6-progression`) | live check of the commit/respec menu; fold weapon styles into the record; teach the Qwen bridge the commitments (D:SOM-PROGRESSION section 5) |
| B7 Gambit conditions and presets per class | desirable | partial | |
| B8 Cooperative techniques (human and AI) | desirable | missing | |

## Milestone C: modes

| item | category | status | next action |
| --- | --- | --- | --- |
| C1 Mode policy applied to Arena, region and ManaPlay (A6) | 1.0 | needs verification (headless 2026-12-17; arena and region entry/exit/defeat/state/repeat, ManaPlay start/end/load) | live: one arena visit and one region defeat on the Link; route rewards through the policy |
| C2 Region → roguelite: run rules (what survives defeat), run modifiers, a second tile set | desirable | partial (trips, sagas, Luka, defeat rule) | defeat rule built 2026-12-17 (back to Luka, trip items lost, HP/MP as at entry); next: run modifiers |
| C3 Region topology: branches and optional rooms within 3 slots (slot reuse) | post-1.0 | missing | |
| C4 Arena modes (tag, survival, boss rush) and balance laboratory | desirable | partial | AI-vs-AI runs reporting win rate, damage and idle time |
| C5 ManaPlay live verification and AI belief checks | 1.0 | needs verification | one live town game |

## Milestone D: living world

Each item gets the A-style detail when it starts:
- factions;
- territory, reusing camps and generals;
- the nemesis rules, extending lineage;
- NPC schedules, extending the native walk;
- reputation and crime;
- rumours from world state: done for the generals' and the party's deeds
  (`SOM-SOCIETY.md`), to be extended with raids and quests;
- companion personality and relationships, extending banter;
- dynamic quests, a shared objective graph seeded from the saga's acts.

## Milestones E-G

- **E (content):** biomes, relics, more social games, professions,
  equipment, familiars, housing, recruitment.
- **F (tools):** content schemas, creator tools, UI, tutorials.
- **G (release):** `SOM-ULTIMATE-RELEASE-CHECKLIST.md`.

## Stage log

| date | stage | result |
| --- | --- | --- |
| 2026-12-15 | Audit, six docs | Baseline 54/54 unit; 171/176 real-ROM, 0 failed, 5 unable to start (4 fixed) |
| 2026-12-15 | A4.1 region save-state section | `S:mapgen_state`, `S:mapgen_state_home` passed; 10/10 mapgen scenarios |
| 2026-12-16 | B picks up items; R1 lock / L1 weapon (player) | 170722c, 29cb2de; full real-ROM run 178/179 on e71bfa3, the one failure (B took a stone instead of the rock) fixed, 50/50 affected scenarios |
| 2026-12-16 | A1 opening start state | `opening_falls.state` from a recipe; `S:adventurer_opening_sword` now runs and passes (no scenario left without a start file) |
| 2026-12-16 | A4.2 progression round trip | `S:state_progress_roundtrip` passed |
| 2026-12-16 | A4.2 environment round trip + older state; B with a full ring swings again | `S:environment_state`, `S:environment_state_older`, `S:object_b_pickup_ring_full` passed; full run 185/185 real-ROM, 54/54 unit (states folder core updated to the ROM-hook build) |
| 2026-12-16 | A4.2 done: older states for progression, world, generals; one state with all sections | `S:state_progress_older`, `S:world_state_older`, `S:generals_state_older`, `S:state_all_sections` passed; full run 189/189 real-ROM, 54/54 unit |
| 2026-12-17 | A2 raids: red screen reproduced, cause found, fixed headless | `S:raid_combat_town`, `S:raid_combat_town_fight` passed; full run 191/191 real-ROM, 54/54 unit |
| 2026-12-17 | A4.3 table-driven state sections (`SOMSTAT2` container, CRC-32, transactional, previous layout still read); saga progress in the region section (v2) | `S:saga_state_resume`, `S:saga_state_reward`, `S:saga_state_older`, `S:state_all_sections_legacy` passed; full run 195/195 real-ROM, 55/55 unit (new `test-som-state-sections`) |
| 2026-12-17 | A6 mode policy; C1 Arena/region/ManaPlay on it; C2 region defeat rule (branch `feature/som-a6-mode-policy`) | 9 new `S:mode_*` passed; full run 200/200 real-ROM, 55/55 unit (with `U:test-som-mode-policy`) |
| 2026-12-17 | B6 progression audit, anti-farming ledger, class commitment (P1), `feature/som-b6-progression` | D:SOM-PROGRESSION; new `U:test-som-progression`; 11 new scenarios (`S:commit_*`, `S:xp_*`); full run 202/202 real-ROM, 55/55 unit; not seen live |
| 2026-12-17 | A3 campaign checkpoints (headless) | 3 real + 11 synthetic checkpoints with recipes; 15 `S:campaign_*` passed (every segment, opening to the ending); full run 206/206 real-ROM, 54/54 unit; found: party panels over the naming screen and the ending text (REGRESSIONS §2) |
| 2026-12-17 | Integration `integration/som-convergence`: A2 + A3 + A4.3 + A6 + B6 + HUD off on the ending (MODE as the last state section) | full run 230/230 real-ROM, 57/57 unit; naming-screen panel overlap still open |

## Christmas alpha candidate (2026-12-21)

See `SOM-CHRISTMAS-ALPHA.md` and `SOM-TOWN-OF-SHADOWS.md`. The candidate adds the
correct isolated WFC deduction venue, separate Rivalry entry and shared mode
lifecycles. New ROM-free venue and existing Shadow Agents, ManaPlay and render
policy tests passed on the Windows C compiler. New real-ROM scenarios and native
Linux proxy verification remain pending; previous baseline results do not establish
this candidate as verified.
