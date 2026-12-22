# SoM progression: one model (roadmap B6, directive P1)

Written 2026-12-17 on `feature/som-b6-progression` (base `main` abc316c).

This document covers:
- every progression track today: where it is stored, saved and shown;
- the anti-farming audit;
- class commitment.

Code: `src/som_disciplines.h`, `src/som_progress.h`, `src/som_xp.h`,
`src/som_perks.h`, `src/som_perk_runtime.h`, `src/som_weapon_styles.h`,
and the glue in `src/som_ai_proxy.c`.

## 1. The tracks today

| track | what it is | stored (runtime) | persisted | shown |
| --- | --- | --- | --- | --- |
| Game level, stats, HP/MP | the game's own (Turbo) | WRAM hero records `7E:E000 + 0x200 * hero` (+0x181 level, +0x188.. stats) | SRAM save slots (the game) | game Status screen |
| Weapon proficiency | the game's weapon orb levels (+0x19C learned level, per weapon) | WRAM / SRAM (the game) | SRAM (the game) | game ring; the proxy reads it for charge levels |
| Magic levels | the game's spell levels | WRAM / SRAM (the game) | SRAM (the game) | game ring |
| Discipline levels and XP | 16 disciplines, level 1-100, XP from verified events (`som_disc_award`) | `SomDisciplines.level/experience[hero][class]`, **per hero** since 2026-12-22 (before: shared by the three heroes) | progression record (`som_progress/<save fingerprint>.prog`, `dh1` lines per hero plus `d` lines for older cores); the save-state section `SOMPROG2`; older saves also the device file `som_ai_disciplines` | class menu (Lv column), level-up note |
| Class worn (active class) | one per hero: `selected` (boy), `party[0..1]` (girl, sprite) | `SomDisciplines` | record `selected` + `classless` line; device file (older saves) | class menu `*`, field title, palette |
| Classes held / unlockable | `held` = classes the hero has had; `can` = what level and stats allow now | `SomDisciplines.held/can` per hero | `held` in the record's `classless` line; `can` recomputed every 30 frames | class menu (grey rows with the unlock reason) |
| **Class commitments (new)** | at most 3 classes per hero; only these can be worn | `SomDisciplines.committed/sealed/respecs` per hero | record line `commit1` (also in the save-state section) | class menu `+`, "Committed n/3" |
| Weapon styles | style XP per class weapon style (`som_style_award`, 10 per confirmed hit) | `SomStyles` | device file `som_ai_styles` (not per save) | GEAR page, level-up note |
| Perk unlocks (old 12 perks) | ranks from discipline levels (`som_perk_rank`) | derived | the record's `perks` word is a cache, rebuilt | PERK unlocked log |
| Inherited perks (221-perk DB) | eligibility from levels + `held` (`SomPerkUnlockView`); equipped loadout per hero | `perk_rt` | record `pl1` lines | PERKS page |
| Super meter, combo ladder, cooldowns | combat resources | proxy globals | not saved (flushed on a state load) | HUD |

### Duplicates and overlaps

1. **Weapon proficiency vs Swordsmanship / Archery XP.** The game's weapon levels
   rise from the game's own weapon experience. The proxy's discipline XP rises
   from the same confirmed weapon hits. They are not merged: the game's levels
   gate the charge levels, the discipline levels gate class abilities and
   perks. That is deliberate. Nothing in the proxy writes the game's weapon
   experience.
2. **Weapon styles vs disciplines.** Style XP is a second per-weapon track,
   kept in a **device-wide** file, not in the per-save record. A new game
   inherits another playthrough's style levels. This is the one remaining
   "second database". Folding it into the record (a `style1` line) is left
   for later (section 5).
3. **`held` vs `committed`.** `held` is history: classes ever worn or
   committed. It unlocks second-tier classes and inherited perks. `committed`
   is the current choice of at most 3. Committing sets `held`. Releasing keeps
   `held`, so a respec never closes a second-tier class that was earned.
4. **The device file `som_ai_disciplines`.** It is only for saves from before
   classless games (`classless 0`). A classless game never writes it
   (`som_disc_save`). The record is the source of truth for every save that
   has one.
5. **Levels are each hero's own (2026-12-22, directive 5).** Until then
   commitments were per hero but levels were shared. Now every award names
   the hero it pays (`som_disc_award(d, who, ...)`, the XP ledger entry's
   `who`): the striker for weapon hits and weapon switches, the caster for
   class skills (touch, ribbon, hex chain), the actor for dodges, throws and
   class moves, the clone's or the fuma's owner, and the hero wearing
   Summoning for the familiar. One event pays each hero at most once.
   Effects read the performing hero's level (`som_lv(who, class)`); where
   the code does not know the hero, the hero wearing that class
   (`som_lv_class`). Weapon styles are still the boy's (his held weapon), so
   another hero's hit trains her class but not his style.

   **Migration (no level is lost).** A progression record has `dh1 <hero>
   <16 x 5 hex: level 2, experience 3>` lines; it still writes the shared
   `d <class> <level> <xp>` lines, each class's best hero, so an older core
   (a rollback) reads the record. A record without `dh1` lines (every record
   before 2026-12-22, and save-state `SOMPROG2` sections from then) gives
   every hero the party's levels. The device file `som_ai_disciplines` (old,
   non-classless saves) gains a trailing ` h` block the same way, and the
   legacy v1 claim raises every hero. The worst-case record is 999 of the
   1024 bytes the save-state section holds (`tests/som_progression_test.c`).

## 2. Persistence and save states

- **In-game save (inn):**
  - the record is written under the new save block's fingerprint;
  - released commitment slots open again (`som_commit_saved`).
- **Loading a slot:** restores that block's record.
- **Save state:** carries the same text in its progression section (the
  `SOMPROG2` trailer). Loading the state restores levels, XP, commitments and
  loadouts exactly as they were at the snapshot.
- **Replaying after a state load cannot pay twice:**
  - the XP earned after the snapshot is gone with the load;
  - the replayed fight pays once against the snapshot's XP;
  - the per-species fading table (`SomXpDecay`) is not in the state, so the
    replay pays less, never more;
  - the confirmed-hit ledger is emptied on load (`som_xp_on_state_load`), so a
    blow from before the load is never paid against the loaded monsters.

  Tests: `U:test-som-progression` (state replay) and `S:xp_state_replay`
  (+10 before the load, then a single smaller award after it, never 18+).
- **Older states** (core bytes only, no section): the progression is kept,
  with a log line (A4.2). Replays then meet the fading table only.
- **Older records** (no `commit1` line, every record and state written before
  2026-12-17): they load and migrate (section 4).
  - `commit1` carries its own version. Older builds skip the line, so
    `SOM_PROG_VERSION` stays 2 and an older build can still read a new
    record.
  - A damaged `commit1` line (more than 3 classes, bad counts) rejects the
    whole record, like any other damaged line.
- **Known behaviour (unchanged):**
  - discipline XP is written to the save's record when a level is gained and
    once a minute;
  - so XP earned after the last in-game save survives a reset and a reload
    of that save;
  - save states, by contrast, restore it exactly.

## 3. Anti-farming audit

Rule: XP only comes from a verified, meaningful event. Every award source in
`som_ai_proxy.c` (the callers of `som_xp_give` / `som_xp_on_monster`) is
checked against the directive's list.

| exploit | before (main abc316c) | now | evidence |
| --- | --- | --- | --- |
| Attacking invulnerable targets | Weapon hits needed a damage event. Ribbon, Hex Chain, mage bolt, Fuma, throw, clone blast and familiar strike paid when the proxy **queued** damage, even if no HP was lost. | Every monster-targeted award waits in the confirmed-hit ledger (`som_xpl_*`, `src/som_xp.h`). It pays when that occupant's HP falls below its HP before the blow, or when that occupant is defeated. It is withheld after 90 frames, or when the occupant leaves without a defeat. | U:test-som-progression (ledger), U:test-som-ai-proxy (a blow with no HP lost pays nothing, a real one pays), S:combat_rabites |
| Hitting harmless objects repeatedly | World objects (barrels, rocks) are proxy objects, not monster slots. Hits are OBJECT_HIT events and never reached XP. | Unchanged; now covered by a scenario. | S:xp_barrel_no_xp (barrel destroyed, no XP) |
| Unnecessary healing | Healing Touch chose only hurt allies. No other heal paid. Native heal spells never paid. | Healing Touch pays only for HP really restored (`som_xp_heal_gain`; 0 at full HP or down). The Cleric's B currently never reaches Healing Touch (the Cleric has no basic attack since the caster rework), so no live heal pays at all. | U:test-som-progression, U:test-som-ai-proxy (touch on a full ally: no XP; on a hurt ally: XP), S:xp_heal_full_no_xp (the game's Healing Prayer on a full party: no XP) |
| Deliberately taking avoidable damage | No award for taking damage. Kawarimi paid on every substitution against a monster's touch. | Kawarimi and the near-miss dodge pay once per monster occupant per 300 frames (`som_xp_repeat_ok`), never on the heroes' own monster, and the near miss needs a live monster. | U:test-som-progression (repeat guard), S:xp_dodge_repeat (four dodges beside one Rabite: one near miss) |
| Repeated harmless blocking | No block or guard award existed. A parry refund or a guarded hit was not XP. | Since 2026-12-22 (directive 5) a real blow on the raised guard pays the guard's class ("block"): only a live hostile monster occupant (the combat event names it), never a spell, the familiar or an ally, and once per monster occupant per 300 frames, like the near miss. | S:xp_guard_no_xp (two guarded Rabite attack windows, 240 frames: one block award, nothing else) |
| Empty spellcasting | Native spells paid only when the targeted monster's HP fell (`xp_spell_slot`). Mage bolts paid on contact. | Mage bolts go through the ledger. Native spells are unchanged (already confirmed). Heals pay nothing. | S:xp_heal_full_no_xp, ledger tests |
| Own summons, clones, familiars as targets | Weapon hits on the familiar slot were skipped. Clones are proxy drawings, not monsters. Mind control and raised undead use the familiar slot. | Also refused in the ledger (`SOM_XPL_OWN_SIDE`, logged `XP-GUARD refused`). Clone blasts and familiar strikes pay only on a hostile monster's lost HP. | S:xp_familiar_no_xp (the boy's sword takes HP off his own Beast Zombie: no weapon XP); U:test-som-ai-proxy |
| Repeated mode entry and exit | No award on entering or leaving a mode (Super, Shunshin, stealth, lock, Arsenal Mastery). The Super meter fills from confirmed hits only. | Unchanged. | grep of all `som_xp_give` callers |
| Duplicate rewards | One award per discipline per (frame, kind). Two blows resolved in one frame kept one award. | Ledger entries are unique per (discipline, kind, slot, occupant, frame) and pay with their own event id. A blow is paid once; blows on two monsters are not merged. Weapon-style XP is paid only with a weapon-hit award (it used to be paid on every confirmed hit, without fading). | U:test-som-progression (duplicate), U:test-som-combo |
| Save-state load replays | XP rolled back with the state, so no double pay. The fading table was already outside the state. | The ledger is emptied on load. Documented in section 2. | S:xp_state_replay, U:test-som-progression |

Fading per species (8 / (8 + count), stops at 64, one minute to reset) still
applies to every award.

## 4. Class commitment

Rules (`src/som_disciplines.h`):

- **Classless start.** Every hero begins classless (new games, since
  2026-11-25). Disciplines grow through play whether or not a class is worn.
  Weapon hits train the weapon's home discipline when no class uses that
  weapon.
- **Commit up to 3 classes per hero** (`SOM_COMMIT_MAX`).
  - Commitments belong to the boy, the girl and the sprite separately.
  - A class must be unlocked to be committed (level 5 / 15 and stats; older
    saves: every class).
  - Committing also counts as held.
- **One worn class.** The worn class is always one of the hero's committed
  classes, or none (the Adventurer). An uncommitted class can never be worn,
  so it grants no specialized class abilities.
- **Committing is deliberate.** In the class menu (R3 ring, ACT, Classes), B
  on an uncommitted class asks "Commit to X?". B again commits and wears it;
  any other button cancels. The overlay shows the count. A fourth class is
  refused with the reason ("all classes committed").
- **Switching among committed classes:**
  - in the class menu (the game is paused): always;
  - in the field (L2+R1 / L2+L1, the AI's picks): only when the hero is not
    attacking (+0x1C attack pose), not mid-move (dodge, blink, throw,
    special) and not hit in the last 60 frames.

  L2+R1 steps through committed classes only, in the player's class order.
- **Respec.** R2 on a committed class in the menu asks "Release X?", B
  confirms.
  - Refused on combat maps: only in towns, houses and inns.
  - The levels stay; a hero wearing that class becomes classless.
  - The freed slot is **sealed until the next in-game save**, so classes
    cannot be cycled for free. The count of respecs is kept per hero.
- **The AI.**
  - The class commands (`class_N`, `ally_class_W_N`, `party_class_W_N`, from
    the Qwen bridge or a test) follow the same rules.
  - A committed class is worn when the switch rule allows.
  - An uncommitted one is committed first while the hero has a slot open,
    logged `COMMIT <hero> commits to <class> (n/3, the AI)`; otherwise it is
    refused (`CLASS <class> refused for <hero>: <reason>`).
  - L2+R1 cycling and the order stepping skip uncommitted classes.
- **The creator's first class** is committed at the new game.

### Migration

A record or save-state section without `commit1` (all before 2026-12-17)
migrates when it loads (`som_commit_migrate`, run in `som_prog_to_disc`):

- each hero commits the class worn now, then the classes held, most used
  first (level, then XP), up to 3;
- classes that do not fit stay held and keep their levels;
- one line per hero is logged:
  `COMMIT migrated BOY: Magic, Rogue; not committed (levels kept): ...`.

Older saves from before classless games (every class open) commit the class
each hero wears. They keep the two free slots.

### Commands (tests and the bridge)

- `commit_W_C`: commit hero W (0 boy, 1 girl, 2 sprite) to class C without
  wearing it.
- `respec_W_C`: release it (refused on combat maps).
- `commit_report`: log every hero's commitments.

### Persistence

The record line is
`commit1 <boy mask> <girl mask> <sprite mask> <sealed b g s> <respecs b g s>`.
It is written whenever the rule is in force. Before a save is in play
(title screen), `commit_set` is 0 and the old free choice applies. Every
progression load either reads `commit1` or migrates.

## 5. Remaining gaps

- Weapon styles keep their device-wide file (section 1, item 2) and are the
  boy's; per-hero weapon proficiency is the next step of directive 5.
- Skill mastery from meaningful use: verified hits, near misses, real
  blocks (2026-12-22) and the healing touch pay; spell combinations do
  not pay yet.
- The Qwen bridge (`tools/som_qwen_bridge.py`) still proposes any class:
  - the proxy enforces the rules;
  - a refused pick shows in the bridge as "switch failed";
  - teaching the bridge the commitments (through the WRAM export) is
    separate work.
- Respec costs time (a save), not a resource. The game has no proxy-side
  gold handling yet.
- Live verification on the Link is pending (menu flow, overlay text).
