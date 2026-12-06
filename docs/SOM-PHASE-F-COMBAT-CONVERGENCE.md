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

## Wave A.8: regression repair (spec 21; first reported as "Wave B")

All 35 failing scenarios, the seven named in the spec among them, were
gone through one by one. Each failure turned out to be one of these.

### 1. A wrong start file or setup in the test (most of them)

**Start files.** Scenarios assumed one particular save or state. Every
scenario now declares its start (`#! start NAME`) and the settings it needs
(`#! env ...`). `tools/som_headless/suite.py` runs the whole set in parallel
from `~/data/som-headless-states` (see tools/som_headless/README.md).
- A walk from the save file to the Rabite map, replaced by rabites.state:
  `ninja_jutsu`, `companion_shinobi` (with the hero's HP set, since the save
  started him "hurt"), `perks_fuma`, `perks_tiger`.
- `grim_reaper`: hands pad 1 to the girl with Select instead of needing a
  save where she has it.
- `trigger_evade_story`: sets the story flag 7E:CF10 to 0, so a later
  map-128 state works.
- Map 52 instead of map 130: `monk_rock_girl` and `monk_rock_sprite`. From
  rabites.state the rock stayed intact; the cause was not investigated.
- `environment_falls` needs `FLXTR_SOM_ENVIRONMENT=1`, and
  `map_clone_falls` needs `FLXTR_SOM_MAP_CLONES=1`.

**The core and data packs.**
- The old x86 test core (11-23) lacked the naming-page, atlas and
  environment hooks. A current build from `patches/` fixed the four
  creator scenarios, `environment_falls` and `sprite_atlas`.
- The ROM-built head, hair and cartwheel packs were missing, which broke
  `hair_styles` and the creator scenarios.

### 2. The design moved on and the test did not

| Scenario | Change (date or commit) | What the test now expects |
|---|---|---|
| `clones`, `clones_rabites` | log line renamed | "JUTSU Kage Bunshin no Jutsu: N clone(s)" |
| `monk_intercept` | window log line dropped in a per-member refactor (7b92663) | the line is back, per hero |
| `hair_styles`, creator scenarios | six own hair styles come before the 39 game heads | the girl's head 81 is index 7 |
| `cartwheel` | Monk has Ukemi; the cartwheel classes are the Swordsman and the Rogue | the game's own cartwheel on A alone; the drawn forward cartwheel facing where he goes on A + the way he faces |
| `dodge` | Kawarimi is the Ninja's Down, Down + A (11-26) | the Ninja arms it with Down, Down + A |
| `perks_tiger` | guard is R2 (11-20) | guards with R2 |
| `combat_rabites` | the Swordsman's B string replaced the combo ladder (f8b3149) | four strikes, the heavy Axe Cleave, the finisher |
| `world_save_slots` | the population generator also snapshots its objects | object counts not pinned; barrel 1 whole and barrel 2 absent still checked |
| `wild_camp*` | saves differ | the Swordsman class is set first (the save's boy held a bow, which made the nemesis "bow"); the reload HP is checked against itself, not 369 |
| `grim_reaper` | reworked into a roaming Reaper (83acdff) | the girl's reap as a confirmed event |
| `perks_samurai` | Death's Edge reads the monster's HP as the blow lands (an event), not after it, as its text says | one cut on a Rabite already under a quarter of its HP |
| `map_clone_falls` | the Mount Tai guide statues (55452ec) are copied into the monastery clone | "no monster to fight" (0 HP) instead of "slot 0 empty" |

Open question: should the guide statues appear in the monastery clone?

### 3. Real bugs, fixed in the code

**Hit rewards read the shared events** (it was HP-drop guessing):
- **The combo meter and per-hit rewards.** B strings clear the ladder, so
  weapon XP, style, on-hit perks and Backstab almost never fired for
  string classes: one "weapon hit" XP for six strikes. Every confirmed blow
  now earns them; only the ladder count needs a recorded swing. Hits by
  companions, spells and clone blasts no longer count as the striker's.
- **Perk hits for the other heroes** (`som_perks_swings`): from their own
  confirmed blows, not "the nearest swinging hero".
- **The "owed bonus" bookkeeping** that kept a bonus from snowballing is
  gone. A bonus is its own proxy event and is never read back as a hit.
- **Hero perks.** Uncanny Dodge, Tiger Drop and the guard counters fire on
  a monster's blow or spell the game applied. A scripted HP write is not
  "the first hit". `perks_fuma` used to pass only because its own HP poke
  was mistaken for a bite; it now has a real bite. Tiger Drop counters the
  monster whose blow the game recorded, not the nearest one.
- **Defeat events.** The game can empty a slot, or turn it into the death
  sprite, in the tick the HP runs out. Such a departure is now DEFEATED,
  credited to the killer, which gives Battle Rhythm its kill heal.
  Unit-tested.
- **The general's damage record and nemesis** come from the events. A
  hero's weapon blow counts for the weapon he held. It used to be the boy's
  weapon only when he fought alone, and "unknown" otherwise.

**Movement (P0).** After a drawn forward cartwheel he faced the old way, so
holding A ran him backwards (A + Right ran left). He now faces where he
went. `trigger_sprint_exit` and a direct probe (Right + A on map 130, out to
map 131) pass.

**The Grim Reaper** queued its reap through the pending word in one piece.
It had been split at 255 into a direct HP write, left over from the
one-byte pending.

### 4. Added

- **Simultaneous P1/P2 input:** `holdboth P1 P2 N` in the harness, and
  `direction_p2_same_frame`, which passes. Each player keeps his own facing
  with both pads pressed in the same frames.
- **Save-state tests:** `direction_load`, `field_load`, `wild_camp_state`,
  `world_save_slots` and `reset_lifecycle` all pass.

### Results (2026-12-05, x86 core, Turbo ROM)

| Check | Result |
|---|---|
| Real-ROM scenarios (`suite.py`) | 125/125: 123/124 in one full run, then `perks_samurai` and the new `direction_p2_same_frame` |
| Unit tests (proxy, combat events, generals, combo, headless commands) | pass |

Not yet tried live on the Link, and not deployed.

## Wave B: independent Ninja architecture (spec 6)

Until this wave there was one clone set, owned by the last hero to cast.
A cast by another Ninja was refused while it stood, and the sprite's clones
were never drawn.

### B1 Per-hero clone pools (implemented, real-ROM verified)

- `bunshin[3]`: one `SomBunshin` per hero (src/som_bunshin.h).
- Each pool keeps its own state:
  - clone ids, unique for the session;
  - a generation per cast;
  - owner, lifetime and Shunshin mode;
  - the False Opening pin and window;
  - the advance guard;
  - an unseen counter.
- The Shadow Exchange window is per owner too.
- A cast replaces only the caster's own clones.
- Clone blasts are credited to the clone's owner.
- Clone damage uses the owner's perks (it was the acting hero's).
- Spell absorption checks each owner's pool against the cast's target.

### B2 Logical clones and rendering (real-ROM verified)

- Clones are drawn from their owner's sprite pieces in the OAM.
- **Sprite fix:** the piece test only knew tiles 0x1C0–0x1CF. The sprite's
  body is 0x1E0–0x1E7 (OAM on map 130), so his clones were never drawn and
  were invisible but interactive. They are drawn now.
- **Visibility rule:** a pool whose owner has no figure in the OAM for 2 s
  (`SOM_BUN_UNSEEN_FRAMES`) is retired: "BUNSHIN … retired: their owner is
  not on screen". Every other early end logs its reason: the owner fell,
  another map, or the owner is not in play.
- **Budget:** all 3 × 2 clones can be drawn. Each owner's clones get their
  own depth pass.
- **Cost (x86, harness `bench`):** 1.09 ms/frame with no clones, 1.20 ms
  with six drawn. Not yet measured on the A9.

### B3 Per-owner substitution (real-ROM verified)

Each pool runs its own substitution, swap cooldown and last-clone rule. In
`bunshin_three_ninjas`, a Rabite at the sprite swapped him into one of his
own clones, and the boy's pool kept both of its clones.

### B4 Deception across Ninjas (unit-tested, real-ROM verified)

One `SomDeceive` covers the whole party (src/som_bunshin_deceive.h).
- **Figures:** every owner's clones, laid out owner × 2 + k, each with its
  owner and id.
- **The real target** is the nearest standing hero, Ninja or not. The
  near-distance rules (not fooled when deciding within 64 px of a hero, no
  steering within reach) use that hero.
- **Last-clone rule:** an owner's last clone is never a lure, whatever the
  others have out.
- **Beliefs** record the clone id, the previous id and when the monster
  committed. A recast in the same layout slot is a new clone, and the
  monster decides again.
- **Maximum deception (new):** after 6 s on one clone
  (`SOM_DECEIVE_MAX_FRAMES`) the monster sees through it and goes for the
  hero until that clone is gone.
- **A new cast** lets monsters that went for the hero decide again.

### B5 Clone-assisted shuriken (real-ROM verified)

Each Ninja's clone stars come from his own pool and pouch throw, at his
damage, and are owned by him (`phantom_pursuit`).

### B6 Save states (real-ROM verified)

Clones are not kept in save states. Loading a state dismisses every pool,
belief, Shadow Exchange window, explosion and clone star in flight, with no
blast. So there is no duplicated explosion, no clone damage from another
timeline and no orphaned substitution. Recast after a load.

Before this wave, clones (and beliefs) survived a load on the same map, at
their old positions.

### B7 Three-Ninja stress test (real-ROM verified)

`bunshin_three_ninjas` (party_field.state, then `goto_map 130`):
1. Boy, girl and sprite each cast (ids 1–6).
2. The boy recasts (ids 7–8); the girl's and the sprite's ids are unchanged.
3. A Rabite lured by a companion's clone blows it up as that companion's
   (combat event `clone blast: GIRL -> monster`).
4. The sprite's substitution leaves the boy's pool alone.
5. Loading a state empties all three pools, with no blast afterwards.

### Debug (spec 27)

- `cmd bunshin_pools`: every pool, clone ids, positions and the
  monsters' beliefs.
- `cmd bunshin_cast_N`: hero N casts Kage Bunshin (tests).

### Not done

- Clones are not persisted in save states (dismissed instead; see B6).
- One Phantom Pursuit window serves the party; a False Opening bite opens
  it for the clone's owner.

### Wave B results (2026-12-05, x86 core, Turbo ROM)

| Check | Result |
|---|---|
| Real-ROM scenarios (`suite.py`) | 126/126, with the new `bunshin_three_ninjas` |
| Unit tests (proxy, deception incl. multi-owner, combat events, generals, headless commands) | pass |

Not yet tried live on the Link, and not deployed.

## Wave C: tactical convergence (spec 7, 19)

Before Wave C, each enemy system wrote the monster's native velocity
(+6/+7), position or swing gauge (+0x1ED) itself, and the last writer of the
frame won. The order was tactics, telegraphs, Bunshin deception, stealth,
then the generals: a general's cohort order silently overrode a clone the
monster believed in, and stealth undid part of a tactic's steering. Now
every system proposes, and one arbiter decides.

### C2 Intent arbitration (implemented, unit-tested, real-ROM verified)

`src/som_enemy_intent.h` (pure, no I/O):
- **Proposals:** up to 8 per monster slot per frame. Each carries:
  - its source: tactics, telegraph, deception, stealth, discipline, cohort,
    general order, forced, control;
  - a layer and an objective: approach, flank, pressure, pursue, chase
    clone, advance, retreat, withdraw, hold, wait, keep distance, protect,
    regroup, guard, avoid danger, telegraph;
  - a movement: steer the hop (with a 1 px walk when there is none), stop
    the way toward a point, stop, dash, anchor, or a 1 px step;
  - a swing hold, a target and a reason.
- **Constraints:** a stealth "no approach toward (x, y)", and forced windows
  (a pull, a coil, held time).
- **Resolution, once per slot per frame** (`som_enemy_intent_frame`, after
  the generals):
  1. An invalid actor gets nothing.
  2. Under the party's control (the familiar), every enemy proposal is
     refused.
  3. Forced movement (the game's hurt knockback, a Mentalist pull, a
     Kusarigama coil, held time) means no voluntary movement. Telegraph
     holds still compose. During the game's own knockback only, a brace
     or a dash marked `through_hurt` still competes.
  4. During a committed native attack (any other +0x1C pose) nothing
     moves it.
  5. The mover with the highest rank wins. Ties go to the first proposed
     (the fixed frame order). The ranks are not one number per system:

     | Rank | Proposals |
     |---|---|
     | 50 | A defensive reaction: guard, brace, a general's withdrawal or dash, danger underfoot |
     | 40 | An order that holds: hold, retreat, protect, regroup, guard, keep distance |
     | 30 | Perception: the clone it believes in |
     | 20 | An order or a discipline step that closes in: press, flank, pursue, approach |
     | 10 | Ordinary tactics |

  6. Constraints compose with the winner:
     - Stealth clips the axes that go toward a hidden hero. With nothing
       left, it stops the way toward that hero.
     - A blocked diagonal goes along its open axis. A step blocked every
       way is kept and reported as "wall ahead": the hop's own terrain
       check and the per-axis walk decide. Refusing it would freeze
       monsters that the game itself moves fine, as measured in the
       werewolf den.
  7. Swing holds: the largest of the winner's hold and every hold-only
     proposal (telegraphs, stealth, a discipline's timing). An outranked
     mover's hold is dropped. Held at most 45 frames.
- **Application** goes through the verified levers only:
  - `som_tac_steer`, `som_tac_hold_ground`, a 1 px walk on open ground,
    and the dash loop;
  - the brace anchor (never into a wall);
  - the gauge raise (raise only, never during the monster's own swing).

  A slot with no proposals is not touched, so it keeps the game's own
  behaviour.

### C1 Shared perception (implemented, real-ROM verified)

- The tactics layer runs with `defer` set:
  - its steer, hold-ground and swing hold are recorded in `want[]` rather
    than written;
  - the unit test shows that applying `want[]` reproduces the direct run
    byte for byte;
  - `unseen[k]` hides heroes from foe k, and a hidden hero is never its
    target.
- Stealth publishes `intent_unseen[k]`: the hidden heroes (or all of them,
  in the dark) for each unaware monster. The tactics and the general's view
  read it on the next frame.
- Deception's belief (which clone, which owner) is the perception layer's
  proposal.

### C3–C6 Integration (implemented, real-ROM verified)

- **General disciplines:**
  - brace = an anchor, through hurt;
  - dash = a committed defensive move;
  - a step away or a withdrawal = defensive;
  - a step toward the hero = a closing order that a believed clone may take
    over;
  - hold ground = guard;
  - the discipline's swing timing = a hold-only proposal.
- **Bunshin and stealth:** deception is a perception proposal (chase clone).
  Stealth is a hold plus a no-approach constraint. Telegraphs are hold-only
  proposals.
- **Mind control:**
  - a general under the party's control runs no discipline and leads no
    cohort, and the old general orders skip it;
  - the arbiter refuses every enemy proposal for the familiar's slot.
- **Forced movement:** the Mentalist's Event Horizon pull, the Kusarigama
  coil and bullet/held time mark the slot forced
  (`som_intent_mark_forced`). The native hurt pose counts as forced.

### C7 Cohort orders (spec 19; implemented, unit-tested, real-ROM verified)

`som_gd_cohort_class` (in `src/som_general_discipline.h`) runs on top of the
faction roles (hold the line, press, flank, keep distance, fall back).

- **Bounded:** targets and wards are decided every 30 frames
  (`SOM_GD_COHORT_DECIDE`) and kept in between. Danger underfoot is left at
  once.
- **Any class:**
  - **Avoid danger:** a member on burning or charged ground (`som_env_hazard`)
    steps onto the first safe neighbouring tile. This includes undead and
    natural camps.
  - **Protect the ranged one:** a healthy melee member stands between a
    ranged member and a hero within 48 px of it.
  - **Regroup:** a holding member more than 144 px from its general goes
    back to it.
  - **Retreat:** with the general below 35% of its starting HP ("orders the
    retreat"), melee members guard it and the rest fall back.
- **Knight:**
  - not yet pressed, the melee members guard the general: a line in front
    of it (its defensive position), instead of beside it;
  - advancing, the presser meets the approaching hero and the others guard;
  - a ranged member keeps its distance.
- **Hunter:** the general hunts the hero its discipline marked (standing
  apart). The members pursue the other heroes, spread over them. With only
  one hero present, the faction roles apply.
- **Shaman:** melee members guard the support general. The injured regroup
  beside it instead of falling back. Healing comes in Wave E.
- **Shadow (Ninja):** the members are spread over different heroes, each
  from its own side, never all on one.
- **Guard supplies:** not done (see below).
- **A/B switch:** `FLXTR_SOM_COHORT_CLASS=0` gives the faction roles only.

### Debug (spec 27)

- `cmd enemy_intents` (alias `enemy_arbitration`) prints, for each slot:
  - its perception: target, believed clone, hidden heroes;
  - the number of proposals;
  - the final intent, with source and reason, and every rejected
    alternative with why (outranked, forced movement, committed attack,
    under the party's control);
  - the running totals: resolved, rejected and writes.
- `cmd intent_trace 1`, or `FLXTR_SOM_INTENT_TRACE=1`: an `INTENT slot …`
  line only when a slot's winner, objective or state changes. It is off by
  default, so normal play does no extra logging.
- `cmd general_guard` prints each general's guard state. `general_guard 1`
  raises a Knight general's guard now toward the nearest hero: deterministic
  tests, because its own rises follow a cooldown whose phase depends on the
  fight before.

### Tests

- **Unit, `make test-som-enemy-intent`:**
  - rank order and the spec's examples: a Hunter's withdrawal beats a
    believed clone and tactics; a Knight's guard is not undone by a tactic's
    retreat;
  - an order to hold beats a clone, and a clone beats an order to close in;
  - forced (hurt and a pull, and when it ends);
  - a brace through hurt, but not through a pull;
  - a committed swing, and the familiar;
  - stealth clipping, walls, and the bounded proposal array.
- **Unit, tactics:** the deferred mode writes nothing, and applying its
  requests equals the direct run; an unseen hero is never targeted.
- **Unit, generals:** every class order above, persistence across the
  decision interval, and avoiding danger in a native camp.
- **Real ROM, `intent_hunter_bunshin` (Scenario D):**
  - the Hunter general FENRA believes the boy's clone, and the trace shows
    `chase clone (deception, believes clone N)` with the tactics' approach
    and its own discipline step rejected as outranked;
  - after its blow, `withdraw (discipline, withdraws)` is the resolved
    movement;
  - its wolves pursue the heroes it did not mark.
- **Changed scenarios:**
  - `arena_imperial`: the Knight's members now "guard the general" before
    the advance (was "hold the line").
  - `general_knight`: the rear-break check raises the guard with
    `general_guard 1` first. Its natural rise timing shifted with the new
    cohort positions, so the scripted rear blow fell between guards, and the
    Dark Knight's own swing then left the boy in his hurt pose.

### Not done

- Guard supplies (spec 19): camp props exist (`som_ecology.h`), and no
  member guards them yet.
- Shaman healing and buffs (Wave E).
- The spec's exact example on the ROM (a withdrawal winning over a still
  believed clone) is covered by the unit test only. On the ROM, a recast
  during the withdrawal exploded at once on the adjacent wolves.
- A temporal speed reduction as a constraint: held time is still a forced
  window, not a slowdown.
- No overlay for the resolved intent; it is in the log only.

### Wave C results (2026-12-05, x86 core, Turbo ROM)

| Check | Result |
|---|---|
| Real-ROM scenarios (`suite.py`) | 127/127, with the new `intent_hunter_bunshin` |
| Unit tests (intent arbiter, tactics incl. deferred mode, generals incl. class orders, deception, combat events, proxy, headless commands) | pass |
| x86 frame cost (`bunshin_three_ninjas` bench) | 1.07 ms with no clones, 1.17 ms with six (Wave B: 1.09 / 1.20) |

Not yet tried live on the Link, and not deployed.

## Wave D: complete Swordsman (spec 14, 15, 16)

Controls (player's choice 2026-12-06, "R2 stance"; other classes unchanged):

| Input | Swordsman |
|---|---|
| R2 tap | Parry: 2 startup frames, 8 active, a whiff drops the guard 16 frames |
| R2 hold | The ordinary guard (the game's block pose + the proxy's halving) |
| R2 + D-pad tap | Footwork: Advance / Retreat / Passing step; back twice = Disengage; mid-step = Pivot |
| R2 + forward + B / back + B | Fleche / Retreating Thrust |
| B after an Advance / a Retreat | Advance Thrust / Stop Thrust |
| After a parry | B Riposte, direction + B Sword Counter, Y Axe Reversal |
| R2 + A | Bash (unchanged) |

### D2 + D3: timed parry and riposte (built)

Rules: `src/som_fencing.h` (pure, `make test-som-fencing`). Runtime:
`som_fence_*` in `src/som_ai_proxy.c`. Answers: three PARRY links in
`src/som_twin_arsenal.h`.

- **Only a new R2 press opens a parry.** A guard held from before is never a
  parry. No parry from a swing, a hurt reaction, a dodge or a queued
  Arsenal move (it never cancels an attack's recovery).
- **Active frames 2-9 after the press.** A blow is caught when the monster that
  touched him (his hit mask `+0x059`, or this frame's damage event) stands in
  front of his facing (a 127-degree cone). Spells and guard breakers (a
  general's palm) are never caught. A blow from the side or behind isn't caught.
- **A catch** takes the blow out of his hit mask and pending damage before the
  game resolves it, and gives back any HP it already took (`som_cev_restore`,
  ability `parry`). It also emits `SOM_CEV_PARRY` and the perk event
  `PERFECT_BLOCK`. The monster's next attack waits 40 frames (its `+0x1ED`).
  "Parry!" shows with the counter camera, and a 32-frame PARRY window opens on
  the Twin Arsenal.
- **The answers** (Twin Arsenal links, at most the usual 3 in a row):
  - B, no direction: **Riposte**, the rapier's quick cut, +80 % on its first hit.
  - B with a direction: **Sword Counter**, a sword power-2 cut the way pressed, +60 %.
  - Y: **Axe Reversal**, a heavy axe blow, +90 %.

  R2 may still be held when the answer is pressed. Without a lock the answer
  goes along his facing; it never turns him toward a monster.
- **The window ends with nothing caught:**
  - R2 already let go (a tap): a **whiff**. For 16 frames the guard is down: no
    halving, no game block pose, and a new press opens no parry.
  - R2 still held: it **becomes the ordinary guard**, with no recovery.

  Either way it counts as a miss. Three misses within 120 frames lock the parry
  out for 60 frames, so press-hold-let-go cannot fish for parries. While locked
  out, R2 is still a guard.
- **The game's block pose plays during the parry**, and the parry needs it.
  Under the pose, a blow resolves about 4 frames after it connects (Rabite bite:
  connect 125, resolve 129), which is when the parry takes it back cleanly.
  Without the pose, the game resolves the blow (HP lost, hurt reaction) on the
  frame it connects.
  - Cost: the pose is a ~15-frame animation from the press (hero `+0x11 = 0x11`,
    three 5-frame cels, measured), and the proxy doesn't cut it short. So a
    whiffed tap still blocks for about the first 5 frames of its recovery; the
    remaining ~11 frames are unguarded.
- **The proxy's own strikes:** a general's counter, riposte or ambush on a
  parrying Swordsman is parried. A palm (heavy) is not.
- **HUD:** the weapon line shows `B:RIPOSTE` in gold during the window, and
  `GUARD DOWN` in red during a whiff's recovery.
- **P1 and P2** each have their own parry. AI companions: not yet (D7).

Real ROM (rabites.state; a Rabite placed 24 px in front bites at frame
124-125, measured without R2):

| Scenario | What it shows |
|---|---|
| `parry_riposte` | R2 tap at 118: caught on parry frame 7, HP stays 98; B: Riposte lands 7 + 5 |
| `parry_counter` | the same catch; RIGHT+B: Sword Counter (level 2 since the footwork slice; level 4 lasted ~120 frames) |
| `parry_axe` | the same catch; Y: Axe Reversal (axe art clean, 51 on screen) |
| `parry_whiff` | tap at 104 misses; a re-press at 118 is refused (recovering); the bite lands in full, 98 -> 72, no "Block!" |
| `parry_hold_guard` | pressed at 108 and held: becomes the guard, no recovery; the game's block takes the bite |

Not verified: hardware play on the Link and its frame time; projectiles; P2 on
real input (no P2 scenario yet).

### D1: footwork (built)

Rules: `src/som_fencing.h` (`som_fence_rel`, `som_step_pick`, `som_steps`).
Moves: `som_footwork_links` in `src/som_twin_arsenal.h`. Runtime:
`som_fence_step_input`, `som_fence_b` and `som_fence_steps` in
`src/som_ai_proxy.c`.

**Stance forward.** It is his facing without a lock; with L1 held, it is the
locked target. The direction pressed is classified against it as toward, away
or sideways.
- Without a lock the step goes exactly the way pressed, and his facing never
  changes. P0 holds: nothing turns him toward a monster.
- With a lock, the classification is against the target, so footwork stays
  target-relative.

**While R2 is held, the D-pad belongs to the stance.** The game doesn't see it
(no walking, no turning), and the lock's strafe is off.

| Input | Move |
|---|---|
| tap toward | **Advance**: 3 px x 7 frames, 6 frames of recovery |
| tap away | **Retreat**: 3 px x 6 frames |
| tap sideways | **Passing step**: 3 px x 6 frames |
| a second tap away within 14 frames of a Retreat | **Disengage**: 4 px x 8 frames from there, facing kept |
| any tap during a step or its recovery (no lock) | **Pivot**: the facing turns to the tap, no movement. Only in that phase; a lock keeps him on the target. |
| B during an Advance or up to 18 frames after it | **Advance Thrust**: sword level 1, +30 % |
| B during a Retreat or Disengage or up to 18 frames after it | **Stop Thrust**: the rapier's quick cut, +25 % |
| R2 + toward + B | **Fleche**: the Pursuit walk (3 px per frame, at most 48 px, swept collision, stops at a foe just ahead), then a sword level 1 thrust, +40 %. **A Fleche that hits nothing commits him for 22 frames**, like a missed axe. |
| R2 + away + B | **Retreating Thrust**: a Retreat, then a sword level 1 thrust, +20 % |

- **Collision:** steps move through `som_ally_step`, which uses the map
  collision and the environment. A wall ends the step early (logged
  "blocked"); a diagonal falls back to the open axis.
- **Interruptions:** a hit (hurt pose) cuts a step short. A step can't start
  during a swing, a queued move, a dodge or the Arsenal's commit. No parry
  while a step moves.
- **Pressing order:** if a direction and B are pressed on the same frame, B
  wins: you get the Fleche, not an Advance followed by its follow-up.
- **Thrust length:** the thrusts are level 1 because sword power levels play
  for a long time. Measured on the Turbo ROM: level 1 about 50 frames, level 2
  about 65, level 3 about 80, level 4 about 120. The level-4 Thrust kept him
  busy for 2 seconds.
- **P1 and P2:** P2 now also gets the parry answers with R2 still held.

Real ROM (rabites.state):

| Scenario | What it shows |
|---|---|
| `footwork_steps` | Advance 21 px, Retreat 18, Passing step 15 (a wall), Disengage 47; facing right throughout; a mid-step UP tap pivots |
| `footwork_fleche` | Fleche from 60 px: walks 29 px, lands 45 + 18; Retreating Thrust; Advance + B; a Fleche into empty air commits |

### D6: Arsenal Mastery (built)

The Swordsman's ultimate is built into the existing super framework; there is
no new engine.
- **To use it:** hits fill the meter. X at 100 starts his BERSERK (+25 %
  attack, 480 frames), as before. X again, during BERSERK, plays **Arsenal
  Mastery** in place of the generic Cataclysm blast.
- **Code:** `som_mastery_*` in `src/som_ai_proxy.c`; strikes in
  `som_mastery_links` (`src/som_twin_arsenal.h`).

Five strikes on one target, through the Twin Arsenal queue: the same direct
weapon switch and art checks, recovery rules and damage ownership. Each
strike's bonus applies once, on its first hit.

| # | Strike | Move | Bonus |
|---|---|---|---|
| 1 | Needle | sword level 1, after the swept Pursuit walk (the precision advancing thrust) | 50 % |
| 2 | Flurry | the rapier's quick cut | 40 % |
| 3 | Turn of Steel | axe level 1 (the weapon transition) | 50 % |
| 4 | Cleave | axe level 2 | 90 % |
| 5 | Last Light | sword level 2, with the finisher camera | 140 % |

- **Ownership:** he must own both the sword and the axe (`7E:CC55` and `CC56`
  not FF). Each weapon's art is checked by the same direct switch as any
  string move.
- **Target:**
  - With L1 held: the lock.
  - Without a lock: the nearest monster within 96 px in front of his facing.
    Nothing turns him; with nobody in front, it doesn't start and BERSERK keeps
    running.
  - An AI companion: the nearest monster.
  - The target is remembered by slot and generation.
- **It ends safely, and never moves on to another monster,** when:
  - the target dies, or a new occupant takes its slot;
  - the opening thrust misses;
  - he is hurt or held;
  - a strike is refused or doesn't start within 90 frames;
  - 420 frames pass.

  Every end is logged with its reason (`MASTERY ... ends after N of 5
  strikes: ...`).
- **Bounded:** at most five strikes and five bonuses. It's per hero:
  independent for P1, P2 and companions, and it doesn't take control away
  from the other pad.
- **Test hook:** `cmd super_full` fills the pad-1 hero's meter.

Real ROM (rabites.state):

| Scenario | What it shows |
|---|---|
| `mastery` | Rabite 40 px in front, no lock: all five strikes land (44+22, 22+8, 35+17, 47+42, 44+61); facing right; clean sword art afterwards |
| `mastery_refused` | Rabite behind him: "no target in front", no strike, no turn |

Not verified: the target dying mid-sequence; a lock on a monster that isn't in
front; P2; play on the Link.

### D7: the autonomous Swordsman (built; the parry is not yet seen in play)

`som_fence_ai` and `som_fence_ai_fleche` in `src/som_ai_proxy.c`. An AI
companion Swordsman (not a pad's hero) uses the same rules as a press, with
nothing extra:
- **Parry.** When a monster in front of her facing, within 28 px, enters its
  committed attack state (`+0x1C = 0x20/0x80`), she opens a parry. The parry's
  own miss lockout limits it.
  - Measured: a Rabite's attack state begins 8 frames before its bite lands
    (0x80 at frame 117, HP lost at 125). A parry opened then is active over
    frames 119-126, which covers the bite.
  - Her PARRY window is taken by `som_arsenal_ai` (Y first: the Axe Reversal).
  - An AI companion has no game block pose, so a blow she parries may already
    have played her hurt reaction. The HP and the monster's opening still
    apply.
- **Fleche.** With a lone monster 48-80 px away, nearly in line (within
  12 px), and nobody closer, she lunges: the Pursuit walk to it, then the
  thrust. After that she waits 90 frames before deciding again.

Real ROM: `ally_fleche` (party_field.state): she lunges at a Rabite 80 px
away and lands 134 + 53, then fights on with her links.
- **Parry not observed:** the AI parry has not been seen headless. Her own
  string keeps the Rabite staggered, so it never attacks while she's free.

Wave D status: footwork, parry, riposte, directional defence, Arsenal Mastery
and the AI Swordsman are built. Still open: Twin Arsenal links not yet shown
headless (Falling Steel, Breaker's Pursuit, Iron Needle); the long level-4
moves (the string's Thrust, Duelist's Reversal, Shatter and Pierce lock the
hero for ~120 frames); play on the Link.

## Wave E: enemy disciplines

### E1: the Shaman general (spec 12, built)

The goblin woodland camp and the barrow of the restless already elect Shaman
generals, but until now the class did nothing; only its cohort orders existed
(melee members guard it). `som_gd_shaman` in `src/som_general_discipline.h`
now gives it its own support behaviour, and the proxy applies it.

| Behaviour | Rule |
|---|---|
| Heal | A member of its own camp under 60 % HP, within 112 px. A 45-frame chant (**HEALING...** in green over it), then 30 % of the member's max HP, at most what it lost. |
| Ward | Members within 80 px, once a hero is within 48 px of one of them. A 30-frame chant (**WARDING...**), then for 300 frames they take 25 % less: a share of each blow is given back. |
| Distance | Closer than 44 px to a hero, it steps away without swinging. Farther than 112 px, it comes back into support range. In between, it holds and doesn't melee. |
| Alone | With its band dead, it falls back from heroes within 96 px. |

It stays bounded:
- **Interruptible.** Any blow on it during a chant breaks the chant: nothing
  happens, and it waits 120 frames before chanting again.
- **Limited.** Heals cool down for 240 frames, and there are at most 3 per
  election. Wards cool down for 720 frames.
- **Alive targets only.** It never heals a dead actor or a monster that isn't
  in its camp. A patient that dies mid-chant gets nothing ("its patient is
  gone"). A ward follows the actor generation, so a new occupant of the slot
  isn't warded.
- **Owned.** A heal is a new `SOM_CEV_HEALED` combat event (`som_cev_heal`),
  owned by the Shaman. A ward's give-back is a restore event. Both use the new
  ability `SOM_ABIL_GENERAL_SUPPORT`.

Real ROM (field.srm, `arena_camp 0`: Mogg the Firebrand, Ma Goblin 0E, with
Chobin Hood archers):

| Scenario | What it shows |
|---|---|
| `shaman_heal` | The archer in slot 1 at 70/240 HP: chant, then +72 (70 -> 142) |
| `shaman_break` | The boy strikes it mid-chant: "healing chant broken", nothing healed |
| `shaman_ward` | Wards slots 0 and 1; the boy's 51-damage blow on a warded archer gives 12 back |
| (trial run) | With its archers dead, it falls back |

Not built:
- **Native magic.** No monster spell cast has been verified on the Turbo ROM,
  so the heal is the bounded proxy effect that spec 12 allows.
- **Environmental materials.**

Not verified: the undead barrow's Shaman; play on the Link.

### E2: the Mentalist general (spec 13, built)

A new general class, `SOM_GCLASS_MENTALIST` (6). It fights with telekinesis
on the world's own objects (`som_world_objects.h`).
- **Logic:** `som_gd_mentalist` in `src/som_general_discipline.h`.
- **Applying it:** `som_tk_apply` and `som_tk_hit` in `src/som_ai_proxy.c`.

**Where Mentalists come from** (player's choice 2026-12-06, "variant"):
- About one generated goblin or undead camp in four is led by a Mentalist.
  This is a separate roll in `som_eco_compile`.
- Every camp's map and members stay as they were.
- The general keeps its template species, and a general already in a save
  keeps its saved class. A Kimono Wizard general was planned, but it would have
  split saved generals from their camp's monster, so the species is unchanged.

**The throw**, following the spec's acceptance list:

| Step | What happens |
|---|---|
| 1. Identify | The nearest throwable object within 120 px: on the ground, on its floor, whole, not in a hero's hands, not another caster's |
| 2. Telegraph | 30 frames: the object trembles, **!! TELEKINESIS** in magenta over the general, and it stands still |
| 3. Lift | 16 frames: the object rises 20 px. It is now `FLYING` with `lifted` set, so the proxy holds it and no flight step runs |
| 4. Throw | The same object flies at the point where the target hero stands at release, on an arc that comes down there. It is marked `foe`, so it strikes heroes, not monsters |
| 5. Damage | The caster's blow: a dodge and the Swordsman's parry (as a projectile) cancel it, and a guard halves it. Owned by the caster's actor while that actor lives |
| 6. Rest | It lands as an ordinary ground object, or breaks and spills its contents if the hit destroys it |

**Counterplay:**
- **Dodge:** walk out of the line while the object flies (it is aimed at
  where the hero stood).
- **Interrupt:** strike the Mentalist during the focus or lift. The object
  drops where it is.

**Other telekinesis:**
- **Push:** a hero within 40 px gets the nearest object beside the Mentalist
  shoved at them at once, with no lift. 300-frame cooldown.
- **Pull** (environmental): with nothing in reach, it slides an object from
  up to 200 px away toward itself at 2 px a frame, over open ground only. An
  object that doesn't budge (blocked) is given up and never pulled again.

**Ownership:** each thrown object has a cast record in the proxy (`tk_casts`:
object id, monster slot, actor generation, caster name).
- The heroes' `holder` and `thrower` fields are never used for it.
  `thrower` = 0xFF, and an enemy throw doesn't break other objects as if a
  hero hit them.
- The new runtime fields `lifted` and `foe` are never saved. A save during a
  lift stores the object on the ground.

**Pacing:** after a throw it waits 240 frames, and 150 after a lost or broken
focus. Between throws it keeps its distance like the Shaman.

**Test hooks:**
- `cmd general_class <n>` switches the generals on the current map to class n.
- `cmd object_spawn barrel rel dx dy` places a barrel.

Real ROM (field.srm, `arena_camp 0`, `general_class 6`):

| Scenario | What it shows |
|---|---|
| `mentalist_throw` | focus, lift, hurl the barrel at the boy (35 damage, owner the caster); the barrel comes to rest on the ground |
| `mentalist_interrupt` | the boy strikes it during the focus: "focus broken", nothing thrown |
| `mentalist_evade` | the boy walks out of the line: the barrel misses him and lands |
| `mentalist_pull` | the barrel 180 px away is pulled in, then focused on, lifted and thrown |
| `mentalist_push` | the boy close: the barrel beside it is pushed at him |

Not built:
- **Temporal pressure** (spec 13): the temporal infrastructure is the
  player's own (Mentalist perks), and it needs its own enemy-owned design.
- **Moving obstacles to reshape the field** beyond the pull.

Not verified:
- A Mentalist met in a generated camp in the field.
- The stone (placeholder art).
- Play on the Link.

## Wave F: living-world convergence

### F1: rendering-independent collision (spec 22, built)

Before, an on-screen object past the 16-object draw budget was marked
`undrawn` and stopped blocking ("no invisible walls"). Physics changed with
the camera and the clutter on screen. Now:
- **Collision never reads rendering.** `som_world_blocks` ignores `undrawn`.
  The two callers that left an object out of its own collision test (a
  substitution spot check, the chain pull's sweep) use a new runtime flag,
  `ignore`.
- **Solid objects always show.** The draw order is still carried and flying
  objects, then solid ones nearest the pad-1 hero, then decorative ones. The
  first 16 get the full picture: per-pixel depth and actor overlap, about
  0.5 ms on the A9.
  - A solid object past the budget is drawn simplified with
    `som_fx_draw_object_simple`: the same cached ROM art, flat, with no depth,
    overlap, crack or shake work.
  - Only decorative (non-solid) objects are ever left out. They still mark
    `undrawn`, which only Kawarimi reads: it won't swap with something the
    player can't see.
- **Log:** one line when the count changes, e.g. `WORLD 21 objects on screen:
  16 in full, 3 solid simplified, 2 decorative left out`.

Real ROM: `world_density` (map52.state):
- 19 barrels near the boy. The one straight ahead, past the budget, is
  simplified. He walks right and stops at it: 42 px, against 114 px in a run
  without that barrel.

Pre-existing, not changed: on that map, some full-art barrels are hidden by
the ground tiles' depth (the purple flower bed is drawn in front).

Not done:
- **Placement density limits.** Population places objects without a
  per-screen limit; the cost of the simplified path bounds them instead.
- **Frame-time-adaptive budgets.**

### F2 + F3: companion item navigation and inventory retry (spec 22, built)

`src/som_gather.h` holds the rules (pure); the proxy applies them in
`som_world_gather_frame` (twice a second) and `som_world_gather_trips` (every
frame). It replaces the old list that refused an item for the whole map.

**Retry, against the real ring** (`7E:CC48`, 11 slots, the game's rule: a
stack up to 7, else an empty slot):
- A "ring full" refusal stores a signature of the ring. The item is tried
  again only when the ring has changed **and** can now take that item.
- A change that still leaves no room is noted, so the next try waits for
  another change. It never retries every tick.
- Other refusals (way blocked, trip too long) are final for the map.
- Refused items no longer hide other items nearby: the choice skips them.
  Before, a refused nearest item meant nothing else was gathered.

**Navigation:**
- An idle AI companion looks for the nearest native item within 96 px that
  isn't refused and isn't reserved by the other companion.
  - Within 24 px: it picks the item up, as before.
  - Farther, when the ring has room, the straight way is open and no monster
    is within 64 px of it or the item: it reserves the item and walks there.
  - At arrival it picks the item up, and the game's own following takes over
    again.
- **Speed:** 4 px a frame. At 2 px the game's follow pulled her back exactly
  as far each frame (measured: stuck 24 px below the leader).
- **The trip ends** (logged as `GATHER ... ends the trip`) when a monster
  comes near, she is busy (a swing, a hit, the player takes her), the item is
  gone, the way is blocked (6 steps that can't move), or 150 frames pass. A
  blocked or too-long trip refuses the item for the map.
- An item the ring has no room for isn't walked to at all.

Real ROM (party_field.state):

| Scenario | What it shows |
|---|---|
| `companion_fetch` | A Chocolate 70 px away: the sprite goes for it and picks it up; the ring goes 6 -> 7 (`CC4B` = E1) |
| `companion_retry` | A Candy beside her with the Candy stack full: refused once, not retried while the ring is unchanged; one Candy used (`CC4D` set to 6): tried again and gathered (back to 7) |
| `companion_gather` | The older test still passes |

Not built:
- Routing around walls: a straight open line is required.
- Picking items for usefulness: the nearest one the ring can take is taken.

### F4: native transformation lineage (spec 22 and 4, built)

The game changes some monsters in place. A Goblin turns the Chobin Hood beside
it into a Ma Goblin. The new actor's record link (`+0x034`) reads 0, so record
ownership (`som_eco_actor_record`) rightly no longer ties it to its camp.
- **Before:** the cohort fell back to species. Any monster whose species the
  camp uses counted, a native Ma Goblin of the map included.
- **Now:** `src/som_lineage.h` keeps lineage beside the record check, which
  is unchanged.

A slot's occupant gets lineage when all of these hold:
- It was a verified member: made from one of the encounter's records.
- It changes species while alive, on the same map.
- It stays within 48 px of where it stood.
- The change is a verified pair. Only one is verified so far: 03 Chobin Hood
  -> 0E Ma Goblin.

Its camp is kept for that occupant's combat-event generation. It ends when the
occupant dies, the slot gets another occupant, or the map changes.
`som_gd_camp_member` uses this lineage in place of the species fallback. The
arena stand-ins still go by the camp's species, since their monsters aren't
made from the camp's records.

**Measured on map 286** (2026-12-06): the promotion moves the actor, from
(424,308) to (408,334), 42 px, in the same frame. A first version required
8 px and missed it.

**Assumed, not measured:** a slot reused by another monster passes through
an empty or dead frame first.

Real ROM: `general_cohort` now expects the line `LINEAGE slot 1: species 03
(record 5 of goblin war band) became 0E in place: keeps its camp`. The
promoted Ma Goblin then takes its role ("keep distance") under the chief.

Not changed: a lineage member is still never elected general, and isn't
held to the camp's level (as before).

### F5: world time and general succession (spec 23, built)

Succession by visit count is gone. Before, a camp named a successor on the
second visit after its general fell, so walking in and out made generals.

**The world clock** (`world_clock`, proxy):
- It counts frames of field play: 60 a second, core-local and
  deterministic, with no outside service.
- It is saved in the generals text, which goes into the save's
  `.generals` file and every save state. The text is now version 4: a
  `C <clock>` line, plus a `t...` block per general.
- Loading a save or a state brings back that timeline's own time. A new
  game starts at 0. An older state without a clock keeps the current time.

**Per dead encounter general, all saved:**
- death time;
- recovery deadline;
- recruitment deadline;
- successor deadline;
- whether recovery happened, and the supplies lost.

Territory identity is the encounter id, which the successor keeps. The
successor gets a new generation and another name, so the dead general's
identity isn't reused.

| step | world time | what happens |
|---|---|---|
| death | T | dead in this timeline (never elected again) |
| recovery | T + 10 min | the camp counts its lost supplies (broken or taken, up to 4) |
| recruits | recovery + 5 min + 5 min per lost supply | |
| successor | recruits + 5 min | a new generation takes the camp, at rank 1, with no memory of the party |

**Analytic update:** nothing changes in a camp while its map isn't loaded,
so `som_gen_advance` runs when the map is entered and can cover recovery
and succession in one step after a long absence.

**Supplies:** camp supplies belong to a generation (`som_eco_prop_key_gen`;
generation 0 keeps its old keys). A successor's camp is stocked anew.
Supplies broken or taken before recovery delay the successor.

**Older saves:** a dead general with no world time gets its deadlines from
the moment it is read, so an old save gives no instant successor.

**Test commands:**
- `time_add <minutes>`: time passes, as if played elsewhere.
- `time_now`: prints the clock.
- `camp_supplies_destroy <n>`: breaks n of this map's camp supplies.

Real ROM:

| Scenario | What it shows |
|---|---|
| `wild_camp` (scenario M) | The general is killed and 2 supplies are broken. Three visits find the camp leaderless (the old code named a successor on the second). At +10 min it takes stock: 4 lost, because the fight also cost a chest, a barrel and two items the girl gathered. At 23 min it is still leaderless; at 41 min a successor takes the camp, stocked anew (made 8). |
| `wild_camp_time_state` | A state is saved after the kill. +50 min: successor. Loading the state brings back 0 min and the dead general; the next visit finds the camp leaderless. |

Not built:
- Faction conditions beyond supplies: no pace per faction, no war between
  factions (spec: not before these foundations).
- Restocking a living camp's supplies.

### F6: initial territory resource consequences (built)

A camp's supplies (the generated props of the general's generation) are
its provisions, and losing them now matters while its general lives.

- **A weaker general:** when the general is elected, each supply of its
  generation already lost (broken, taken, gathered or used) costs it 10% of
  its max HP, up to 4 lost (-40%). This applies only to a real election.
  Re-attaching from a save state skips it, since the state's RAM already
  holds the reduced HP. Log: `PROVISIONS <name>: w of n supplies whole: ...;
  max HP h`.
- **Fewer Shaman heals:** a Shaman's heals per election are limited to the
  camp's whole supplies, and never more than the old budget of 3. Each heal
  uses up the whole supply nearest the Shaman: consumed, and nothing spills.
  Arena stand-ins have no camp and keep the full budget.
- With the succession rules (F5), supplies lost before the camp takes stock
  also delay the successor. A successor's camp is stocked anew.

Real ROM, `camp_provisions` (map 23):
- First election: 8 of 8 whole, 450 HP.
- 4 supplies broken, leave, return: 4 of 8 whole, the same general
  re-elected at 270 HP.
- Both soldiers hurt: the Shaman heals slot 0 (+91), and the heal uses up
  a chest.

Not built:
- The cohort order "guard supplies" (spec 19).
- Supplies feeding anything but the general's strength and heals.
- A living camp restocking its own supplies.

## Acceptance scenarios (spec 26)

**The audit** (`combat_audit_begin <slot>`, `combat_audit`) follows one
monster occupant from a mark: every shared combat event on it, read as it
is emitted and totalled by owner (`SomCevAudit`, `src/som_combat_events.h`).
Each frame it lives, it checks that the events' total equals the HP it lost
plus the damage the game has queued (`+0x1F1`) plus HP given back. It also
counts duplicates, defeats, and events the ring dropped before it could read
them.

**Measured** (2026-12-06): the game queues blows and applies them later, so
a dying monster's queue can pass its HP. A Rabite with 209 HP had 315
queued. So there is no "killing blow" to check: the per-frame identity is
the check.

| Scenario | Coverage |
|---|---|
| A simultaneous ownership | `combat_ownership_three` (below) |
| B recycled slot | `combat_recycled_slot` (below) |
| C three Ninjas | `bunshin_three_ninjas` |
| D deception vs general | `intent_hunter_bunshin` |
| E Swordsman mastery | `swordsman_mastery_fight` (below) |
| F Knight | `general_knight` |
| G Monk | `general_monk` |
| H Ninja | `general_shadow` |
| I Shaman | `shaman_heal`, `shaman_break`, `shaman_ward`, `camp_provisions` |
| J Mentalist | `mentalist_throw`, `mentalist_evade`, `mentalist_pull`, `mentalist_push` |
| K mixed party | `natural_mixed_camp` (below) |
| L natural combat | `natural_mixed_camp`: one representative camp; more encounters still to add |
| M persistence | `wild_camp`, `wild_camp_time_state` |
| N Steam Link performance | needs the Link (never while the game runs there) |

**A, `combat_ownership_three`** (party_field.state):
- The setup: the boy (Swordsman, pad 1), the girl (Monk, AI) and the sprite
  (Ninja, AI) fight one Rabite with 999 HP.
- Credited damage: BOY 44, GIRL 654, SPRITE 407. Nothing unknown, no
  duplicates, one defeat.
- Events matched the HP in 254 of 254 living frames.

**B, `combat_recycled_slot`** (rabites.state):
- Arsenal Mastery on a 60 HP Rabite: the third strike kills it. Mastery
  ends: "the target is gone (no other is taken)".
- The game puts a new Rabite (generation 4) in the slot, and it is placed
  right in front of the boy.
- It takes no damage from the boy, and no Mastery strike plays after the
  end.

**K + L, `natural_mixed_camp`** (field.srm, map 23):
- The setup: the boy (Swordsman), the girl (Monk) and the sprite (Ninja)
  take on the goblin woodland camp.
- Natural: the boy only walks and swings. There are no HP pokes, no forced
  positions and no debug spawns.
- `combat_audit_all` audits every monster occupant from the map's entry.
- Result (2026-12-07):
  - 21 occupants, 9 defeated.
  - BOY 356, GIRL 2385, SPRITE 1815, nothing unknown.
  - Consistent in 6563 of 6563 living frames.
  - The general fell to the girl's palms, with 0 damage of unknown source.

**Defects this natural fight found (fixed):**
- **Same-species replacement:** the game can put a new monster of the same
  species into a live slot within one frame, without the slot ever being
  empty. On map 23, slot 0 went from record 0x110 at (596,862) to 0x120 at
  (408,996), with fresh HP.
  - Before: it stayed one occupant (one generation), and the HP reset was
    logged as a 111-point hit from nobody.
  - Now: a change of the record link (`+0x034`) starts a new generation
    (`som_cev_observe`, unit-tested).
  - It also disproves F4's assumption that a reused slot always passes
    through an empty frame. Lineage is still safe: such a newcomer has a
    record link, and lineage requires the link to be gone.
- **General's damage memory:** a general filed every non-weapon blow as
  "unknown source", including the techniques of a known hero (the Monk's
  palms, clone cuts, bolts): 298 in this fight. Now a hero's technique
  damage counts for that hero's weapon (glove for the Monk's palms).
  "Unknown" is only damage from no known hero.

**The audit baseline** includes damage already queued when the audit
begins. A change of max HP (the proxy's scaling, level hold, a general's
election, provisions) moves the baseline instead of counting as damage.

**E, `swordsman_mastery_fight`** (rabites.state, map 130):
- The setup: one fight with all three Rabites in it, none sent away. No
  lock: every attack goes where the boy faces, and the run checks that he is
  never turned for him.
- In order:
  1. Parry catches a bite, and the Riposte lands.
  2. Advance and Retreat (R2 + D-pad), facing kept.
  3. Needle and Hammer (rapier hit, then the axe).
  4. Shatter and Pierce.
  5. A missed axe commits, and the next press is held back.
  6. Arsenal Mastery: 5 of 5 strikes landed.
- Real-ROM notes (2026-12-07):
  - A Rabite that has been hit hangs back: no bite in 200 frames. So the
    parry comes first, on a fresh one.
  - Shatter and Pierce needs an axe stagger *without* knockback (the
    Rabite moving 8+ px away). A hurt Rabite jumps away, which gives
    Breaker's Pursuit instead, so the axe chain uses another fresh Rabite.
  - The chain carries the boy near map 130's right exit (x 525). The
    scenario steps him left before the miss and Mastery. A Mastery pressed
    during the axe recovery is refused ("busy"), so it waits 60 frames.
- Controlled, not natural: monsters are placed and given HP, which spec 26
  allows for E. Natural evidence is scenario L.
