# Secret of Mana Ultimate - Phase F-I: Combat Convergence

The player's spec of 2026-12-05 ("The Art of War"): shared combat events,
independent disciplines, tactical arbitration and intelligent enemies.
Reviewed against f2a5487; main had moved on to d6a3d44 by then. The Monk,
Ninja and Hunter general disciplines, cohort coordination, ordinary-enemy
telegraphs and `arena_camp` were already in (docs/SOM-STEEL-AND-SHADOW.md,
Wave D); this phase builds on them.

Status words below:
- **implemented**
- **unit-tested**
- **real-ROM verified**: a headless scenario on the Turbo ROM passes
- **live verified**: played on the Link
- **experimental**
- **planned**
- **blocked**

## Wave A: combat correctness

### A1 Native attribution (real-ROM verified)

Traced frame by frame on the Turbo ROM (rabites.state, the boy's sword on a
Rabite 24 px to his right; harness `peek` now prints these bytes):

| frame | boy +0x05A | Rabite +0x059 | Rabite +0x1F0 | HP |
|---|---|---|---|---|
| 101 | 00 | 00 | FF | 69 |
| 102 (blade overlaps) | 01 | 01 | FF | 69 |
| 103 (its tick resolves) | 01 | 00 | 00 | 47 |

Per combat actor (heroes 0-2 at 7E:E000 + 0x200 i, monsters 3-5 at E600...).
Source: som-decomp rom-combat.md 4.1 and the C04F7B dispatch notes;
glove-attacks.md for +0x05A.

| field | meaning | verified |
|---|---|---|
| +0x059 | the DEFENDER's hit mask: bit i = attacker i of the other side overlapped it; cleared when its combat tick resolves the hit (damage, or a miss) | Turbo trace above; a Dark Ninja's mask set by the boy with his +0x05A still 0 |
| +0x05A | the ATTACKER's touched mask: bit j = defender j of the other side, this attack | Turbo trace; not written on every attack path: evidence only |
| +0x1F0 | the last hero whose WEAPON hit landed (0-2 on a monster; 3-5 on a hero); a spell writes 0xFF | Turbo trace (00 after the sword hit); decomp $C0:4FD2, $C8:E785 |
| +0x1F1 | pending damage, a WORD (+0x1F1/+0x1F2), capped 999 by the game | Turbo: a 264-point hit read 8 in the low byte |

Not found, so not used:
- the caster of a spell (a spell on a monster whose +0x1F0 is already 0xFF
  changes nothing there);
- the owner of a monster's projectile on a hero (+0x1F0 stays as it was).

Such damage is **unknown** and is never credited to anyone.

**The pending word.** The proxy had treated +0x1F1 as one byte capped at
255 ("the game's pending damage is one byte"). Every proxy writer now adds
to the word with the game's cap of 999 (src/som_damage.h), and the readers
(Shadow Exchange HP, general effective HP, the observer) read the word.

### A2 Shared combat events (implemented, unit-tested, real-ROM verified)

`src/som_combat_events.h` is pure and bounded: a ring of 64 events, with
no allocation, no strings and no per-frame searches.
- **Observer.** One observer runs per frame, right after the core.
- **Readers.** Consumers read with their own cursor (`som_cev_next`).
- **Overflow.** A reader that falls behind skips the overwritten events and
  counts them (`overflow`); it never double-counts.

Events:
- CONNECTED: a defender's +0x059 bit newly set.
- DAMAGE: queued or applied, with source weapon / monster / spell / proxy /
  unknown and owner.
- MISSED: a touch that resolved without damage.
- DEFEATED: credited to the last attributed blow on that occupant.
- BLOCKED: a guard's refund.
- PARRY, INTERCEPT, GUARD_BROKEN, OBJECT_HIT: reserved for callers.

Every event is either **confirmed** (a native record or the proxy's own
write) or **inferred**.

Attribution of a damage observation (new HP loss + pending, minus what the
proxy queued itself):
1. +0x1F0 now names an attacker of the other side, and either it just
   changed to it, its mask bit resolved now, or its +0x05A bit for this
   defender is new: that attacker, confirmed. Several mask bits resolved in
   the one tick: SHARED (the sum, owner = the last).
2. +0x1F0 just became 0xFF: a spell, caster unknown.
3. Otherwise exactly one attacker of the other side whose touch resolved or
   began now: that attacker, confirmed.
4. Otherwise unknown.

The proxy's own damage goes through `som_damage_queue(actor, damage,
owner, ability)`, about 45 writers including the pure headers (clone
blasts, familiar, bolts, Mentalist, raids). They used to write the byte
directly. A blast carries the clone owner's id (`som_bun_blast_by`), and
mines and bombs remember who set them.
- **Non-damage HP writes** call `som_combat_rebase`: level scaling,
  ecology levels, arena resets, the familiar's end, revival.
- **Refunds** call `som_cev_restore`.

Without this, the observer would report a scaled-down monster as damaged.

**Debugging.**
- `cmd combat_trace 1` (or `FLXTR_SOM_COMBAT_TRACE=1`) logs every event.
- `cmd combat_events` prints the counts, the actors and the last 17
  events.
- Neither costs anything when off.

### A3 Actor generations (implemented, unit-tested)

The game reuses monster slots. A slot's occupant gets a new generation when
it becomes active again, changes species, comes back to life, or the map
changes. `SomActorRef` (actor, kind, species, map, generation) and
`som_cev_ref_live()` refuse a reference once the slot holds another
occupant.
- **Twin Arsenal** keeps its target's generation: pursuit, Iron Needle and
  the queued link never go to a newcomer.
- **Shadow Exchange** closes its window when the slot changes hands.

**Planned:** migrating the remaining queued techniques (Kusarigama, Phantom
Pursuit, lock reacquisition, Mentalist targets, hunting marks).

### A4 Twin Arsenal hit resolution (real-ROM verified)

A swing's hits are now this hero's own DAMAGE events. Weapon hits count, and
so does the proxy's own damage he owns. The technique's bonus and clone
blasts are excluded.

The old observer counted "any HP drop within 72 px in front of him".

**Lifecycle.**
1. The swing ends and the swing is *resolving*: while a monster's +0x059
   still holds his bit, the swing is not called a miss (up to 8 frames).
2. Then the window opens, or a missed axe commits him.
3. A next cut that starts first settles the last swing first.

**Bonus.** The technique's first-hit bonus goes only on a confirmed hit on
the side the attack faces (P0). A level-4 sword technique (Shatter and
Pierce) is a native spin: the Turbo trace shows it touching all three
Rabites (+0x05A = 0x17). The ones behind him are his hits, but they earn no
bonus.

`direction_absolute`, `direction_camera`, `direction_axe_rapier`,
`direction_load` and `arsenal_rapier_axe` pass.

### A5 Knight guard by attribution (unit-tested, real-ROM verified)

The guard now asks who struck the Knight, from the events.
- **A blow from the quarter it faces** is absorbed and answered by the
  counter.
- **A blow from another quarter** breaks the guard ("side or rear").
- **Magic** breaks the guard ("guard broken (magic)").
- **Unknown or mixed blows** break the guard.

It used to absorb a blow whenever any hero in front was swinging, even when
the blow was somebody else's spell.

Two cases the old rule got wrong are now unit tests:
- the front hero swings but the hit is the one behind;
- the front hero swings but the hit is a spell.

**Counters need a path (8.2).** A counter, palm or ambush strike needs
the hero on its layer and the tiles BETWEEN them open (sampled every 4 px;
the two tiles they stand on are excluded). Otherwise it reports "counter
misses (blocked)".

**Brace.** While guarding or telegraphing the counter, the Knight is planted.
A blocked blow's knockback is undone each frame. A jump (script, swap,
harness) re-plants it, and a broken guard gets no brace: it is knocked back
and open. Without the brace, in open ground the boy's blow pushed it 50 px
away and the counter could never land.

**The scenario moved to the arena.** `general_knight` had put FALK inside
the wall of the imperial hall (map 42; the screenshot shows it inside the
pillars). Its old counter hit through that wall. It now runs in Watts'
arena (`arena_camp 4`): open floor, the companions moved off and their MP
emptied. Real ROM:
- the boy's confirmed front hit is blocked and the counter lands for 35;
- a Sprite spell breaks the guard as magic;
- the boy's confirmed hit from behind breaks it.

### A6 Shadow Exchange and sneak attacks (real-ROM verified)

- **Shadow Exchange** strikes only on the exchanging Ninja's own confirmed
  blow on that occupant. A clone blast, a companion's arrow or a spell never
  counts, and the window closes if the slot changes hands.
- **The sneak attack** pays only for a hidden hero's own blow. It used to
  pay for any HP loss with a hidden hero nearby.
- **Battle Rhythm and Zanshin** heal and ready the KILLER, the last
  attributed blow on that occupant. They used to credit `monster_hit_who`,
  which named P1 for anything untagged.

`shadow_exchange`, `smoke_and_steel` and `nightfall` pass.

### Wave A test results (2026-12-05)

Unit tests:
- `make test-som-combat-events`
- `test-som-general-discipline`
- `test-som-ai-proxy`
- `som_combo_test`: its blast assertion now expects the native pending
  word (250 + 12 = 262, not the old byte cap of 255).
- familiar, Mentalist and raid tests

All of them pass.

**Full headless suite on the real Turbo ROM.** All 124 scenarios ran
against the Wave D head (d6a3d44) and against this wave. Each got 89/124,
and the same scenarios passed in both runs: Wave A adds no regression. The
35 failures predate it and are the subject of spec section 21 (Wave B):
- monk_intercept, barrel_*, clones*, companion_shinobi, hair_styles,
  perks_fuma, perks_tiger, wild_camp*;
- the character creator ones, trigger_*_exit, dodge, cartwheel;
- semantic_inn, sprite_atlas, world_*, bench_world, grim_reaper,
  ninja_jutsu, map_clone_falls, environment_falls, monk_rock_*.

`general_knight` was rewritten for the arena and passes. Nothing is live
verified; nothing is deployed.
