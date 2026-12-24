# SOM Ultimate: architecture

This describes how the code is actually built today (main f9fc915,
2026-12-15) and the rules for growing it. The directive's layer picture
(native runtime, extended runtime, content, modes) is how to read it, not a
plan to rewrite files.

## 1. Process and layers

```
RetroArch (frontend)
  └─ som_ai_proxy_libretro.so          one libretro core: the proxy
       ├─ forwards every retro_* call to the real core (dlopen)
       ├─ wraps retro_run: input in, frame out (the "frame pipeline", §2)
       ├─ wraps retro_serialize*: appends its own sections (§4)
       └─ snes9x2005_plus_flxtr_libretro.so   the SNES core, patched:
            retro_flxtr_rom (live cartridge image), tile cache,
            naming/atlas/environment hooks, ManaBlit (opt-in)
Bridges (separate processes, optional): flxtr-som-ai (Steam Link),
  flxtr-som-ai-android. They talk to the proxy over som_wram_server /
  commands, and use Ollama for goals and the critic. Nothing in the game
  needs them.
```

**Native runtime.** The ROM, the CPU, WRAM, collision, events, maps,
rendering and audio stay the game's own. The proxy reads WRAM and steers by:
- input;
- actor fields;
- staged native transitions (`som_arena_go`);
- the live cartridge image (generated rooms).

It does not emulate the game's logic.

**Extended runtime.** About 110 headers in `src/som_*.h`, almost all of
them pure. They take state and return decisions, with no files and no
globals of the proxy, and each has a unit test (`tests/som_*_test.c`). The
glue that touches WRAM, files and the frontend is in `som_ai_proxy.c`.

## 2. Frame pipeline (retro_run)

`som_run_frame`, checked against the code (2026-12-15):

1. **Before the core's frame:**
   - commands, triggers and messages from the bridges;
   - NPC work, clones and the familiar;
   - enemy scaling, fights, tells and stealth;
   - goblin patrols, generals and the enemy-intent arbiter;
   - weapon art checks, town rules, class supplies, ally equipment, quick
     cast and the mage bolt;
   - weapon styles and throws, song events, hero palettes, Bunshin;
   - bash, Fuma, Blink, arena, portals, companion and ally techniques;
   - flykick, hop and Ukemi;
   - the music pump.
2. **The core's frame**, with `som_world_frame_before/after` around it.
   Heads, flight and the environment render are prepared just before it.
3. **After the core's frame:**
   - the clone-map redirect, then the map generator (chain, level, saga,
     gate, Luka, pilot);
   - the environment;
   - the native-move hand-off and auto target;
   - guard, revival, hit puffs and combo, arsenal and the second mage-bolt
     pass;
   - perks.
4. Then the camera and world effects, and the overlay (HUD, text) onto the
   frame.

Many systems are gated by `on_turbo` / `test_enabled` / `turbo_test`.
Before moving or adding a system, read `som_run_frame`; this list is a
map, not the contract.

Systems that can be expensive run on a frame modulus (population every 30
frames, map level every 60) or on a thread (room generation, nice 19).
The A9 budget is in `SOM-ULTIMATE-PERFORMANCE.md`.

## 3. Shared systems and their owners

| concern | owner (single source of truth) | users |
| --- | --- | --- |
| Actor identity, party slots | WRAM records E000 + 0x200·n; `som_combat_events.h` attribution | every system |
| Combat events (hits, kills, owner) | `som_combat_events.h` (Waves A and B) | perks, generals, rewards, XP |
| Class, disciplines, levels | `som_disciplines.h`; save copy in `som_progress.h` | input, AI, UI |
| Perks | `som_perks.h` + `som_perk_runtime.h` | combat, UI |
| Enemy decisions | `som_enemy_tactics.h`, `som_enemy_intent.h` (arbiter) | generals, camps |
| Generals, lineage, time | `som_general.h`, `som_lineage.h`, `som_temporal.h` | ecology, saga names |
| World objects | `som_world_objects.h` (+ store) | population, mapgen, gather |
| Encounters and camps | `som_ecology.h` | generals, mapgen |
| Generated rooms | `som_mapgen.h` (pure) + proxy install/worker | saga, gate |
| Text on screen | `som_overlay.h` (one overlay; `^` bubble, `~` top box) | all |
| Mode entry/exit | `som_mode_policy.h` (pure: policy table + lifecycle + entry snapshot); proxy glue `som_mode_open/begun/frame/defeat/after_load`, one `mode_state` | Arena, region, ManaPlay |

## 4. Persistence: categories and owners

| category | where | owner | format / safety |
| --- | --- | --- | --- |
| Native SRAM (the game's saves) | `.srm` | the game | never written by the proxy |
| Emulator save state | `.state*` | RetroArch + proxy sections | core state, then the proxy sections below: one `SOMSTAT2` container of CRC-32 frames (`som_state_sections.h`, A4.3); the previous layout still read |
| ↳ progression trailer | state | `som_progress.h` | versioned |
| ↳ environment | state | `som_environment.h` | fixed size |
| ↳ world objects | state | `som_world_store.h` | text format 4, FNV, END line |
| ↳ generals and world time | state | `som_general.h` | `SOMGENS3`, 256-aligned |
| ↳ generated region | state | proxy (`SOMMAPG1`, 256 bytes) | version 2 with the story's progress (version 1 read), FNV; `SOM-MAPGEN.md` "Save states" |
| ↳ mode record | state | `som_mode_policy.h` (`SOMMODE1`, 128 bytes, `MODE` frame, the last) | version 1, FNV inside, CRC-32 frame; `FLXTR_SOM_MODE_STATE=0` omits it (tests) |
| Save-owned progression | `SOM_PROG_DIR`, one record per save fingerprint | `som_progress.h` | atomic (temp, fsync, rename) |
| Persistent world | world file + per-save snapshots | `som_world_store.h` | transactional load, `.prev` generation |
| Grand Arena book | `som_arena_book.txt` beside the core | `som_grand_arena.h` | versioned text, checksum, temp + rename, unreadable kept as `.bad` |
| Night Work record | `som_spy.txt` beside the core | `som_spy.h` | versioned text, temp + rename, unreadable kept as `.bad` |
| Generated rooms (cache) | `som_mapgen/room-*` | proxy | magic + size + seed; disposable |
| Installed trip, keeper | `som_mapgen/trip-*`, `keeper-*` | proxy | small text, temp + rename |
| User configuration | marker files, env, `som_ai_*` files | proxy and launcher | — |
| Bridge memory | `som-ai.sqlite` | bridges | outside the game |

Rules:
- The state is the truth when it is loaded. Every section loads
  transactionally or is skipped with a log line.
- An older state without a section keeps the live value, except where that
  would be wrong (a generated room: the party is sent home).

## 5. Rules for new work

- **New systems are pure headers** with a unit test. The proxy holds only
  the glue (WRAM, files, frontend). Size alone is never a reason to move
  code out of `som_ai_proxy.c`.
- **Extraction order** (when a stage touches the area anyway):
  1. the map generator's runtime (install, worker, gate, saga glue, about
     900 lines), into `som_mapgen_runtime.h`;
  2. save-state sections, into one table-driven `som_state_sections.h` (done, A4.3);
  3. the mode entry/exit policy (below): done 2026-12-17.
- **Mode policy (`som_mode_policy.h`, roadmap A6/C1).** One struct per mode covering:
  - entry and exit conditions;
  - permitted abilities;
  - inventory scope (kept, temporary, lost);
  - rewards;
  - defeat rule;
  - save rule.

  Arena, region and ManaPlay each have a row in `som_mode_policies[]`.
  One `SomModeState` runs idle -> entering -> active -> exiting -> idle;
  `som_mode_begin` snapshots the party (HP, MP, positions), the item ring,
  AI settings and the way back. The proxy enforces it at:
  - entry (`som_mode_open`: one mode at a time, a town game ends first);
  - the frame (`som_mode_frame`: arrival, walking out, the way home ending);
  - defeat (`som_mode_defeat`, before the game over: carry out or send home,
    ring and vitals by the policy);
  - state load (`som_mode_after_load`: resume from the record, adopt, or end).

  Not yet routed through it: rewards (arena gold stays in the arena glue,
  region chests in world objects), class availability (every mode allows all
  classes; the field is there), AI restoration (all modes keep the settings).
- **No LLM at run time is required.** The bridges and offline writers
  (`tools/som_saga_writer.py`) only add content, and that content is
  validated and committed.
- **Determinism.** Seeded streams (`som_eco_mix`, `som_saga_mix`); no
  wall-clock randomness in gameplay.
