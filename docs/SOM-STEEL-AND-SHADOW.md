# Steel and Shadow II: status

Spec: the player's "Steel and Shadow II: The Art of Combat" (2026-12-04).
This file says what is actually built and verified. Proposed mechanics that
are not built are listed as such at the end.

## Wave A: native weapon reliability (done)

`monk_rock_axe` failed with "row needs native rebuild". That text was printed
for every refusal of a direct weapon switch once the art model was verified,
so it hid the real reason. Each check of `som_equip_weapon_row` now names
itself (`not owned`, `tier out of range`, `held row unknown`, `no art model
for the row`, `held row has stat bonuses`, `new row has stat bonuses`).

The real cause: `rabites.state` (made by `to_rabites.txt` from the 11-13 boot
save) owns no axe (`7E:CC56 = 0xFF`). The native switch pipeline was correct.
The scenario now gives the axe first (`give_axe`, tier 0) and passes.

What already exists and was kept (no second pipeline): the direct switch
reproduces `$C0:EA19 / $C0:EA41` from the ROM, fails closed unless the model
rebuilds the game's own buffer for the held weapon, keeps per-hero buffers
(`7E:2000 + 0x1000*who`, `D030 + 0x40*who`), and after a state load
`som_weapon_tiles_reconcile` rebuilds the hidden-art bookkeeping (752ecb8).
The models are built from the ROM on demand (one decode per switch, not per
frame). A cache of the primary and secondary models is not built: the
measured cost has not been shown to matter yet (no A9 benchmark this round).

## Wave B: the Swordsman's Twin Arsenal (first playable slice)

Graph: `src/som_twin_arsenal.h` (pure data, `make test-som-twin-arsenal`).
Runtime: `som_arsenal_*` in `src/som_ai_proxy.c`.

### How it works

- Every swing of a Swordsman (P1, P2, AI companions: one tracker each) is
  watched on the real monsters. A **hit** is HP lost *or* pending damage
  (`+0x1F1`) gained while the hero swings (a struck monster keeps damage
  pending while hurt, som-decomp hit-reactions.md 2) within 72 px; **stagger**
  is a struck monster in the hurt state (`+0x01C = 0x40`); **knockback** is a
  struck monster 8+ px further away; **crowd** is two or more struck by one
  swing; **block** is the guard's "Block!"; **miss** is a swing that struck
  nothing.
- When the swing ends, a **28-frame window** opens (40 after a block). A press
  inside it, with the held direction read relative to the target, takes the
  first link of the graph whose conditions hold. A press made while the
  swing still plays is buffered and settled when it ends (the hit usually
  registers late in the swing). B during a sword swing stays the string's
  own queued cut.
- The link's move plays through the string's own `som_blade_play`: the same
  direct weapon switch, art checks, idle and recovery rules as any string
  move. The sword comes back on the next B without the ring.
- The technique's first hit adds its bonus to that monster's pending damage,
  once.
- **A missed axe commits**: presses are held back for 22 frames
  ("Committed!"). A missed rapier just recovers normally.
- At most **3 links** in a row, then the window closes.
- HUD: the panel's weapon line shows the open window's press in gold
  (`Y:NEEDLE AND HAMMER`), or `COMMITTED` in red.

### Links (built)

| From | Event | Press | Technique | Move | Bonus |
|---|---|---|---|---|---|
| any | block | B | Duelist's Reversal | sword power 4 (thrust) | 50 % |
| any | block | Y | Reversal Hammer | axe power 3 | 70 % |
| axe | hit | B + away | Falling Steel | sword power 2 with the class's back-hop | - |
| axe | knockback | B | Breaker's Pursuit | walks to the target (3 px/frame, swept collision, at most 48 px), then thrust | 25 % |
| axe | crowd | B | Iron Needle | walks to the struck monster with the least HP, thrust | 30 % |
| axe | stagger | B | Shatter and Pierce | sword power 4 (thrust) | 40 % |
| axe | hit | B | Pierce | quick sword cut | 15 % |
| sword | hit | Y | Needle and Hammer | axe power 1 (cleave) | 25 % |

Two or more links in a row show "Crossing Blades!".

### AI companions

A Swordsman companion with a foe within 48 px opens with the rapier string,
or with an axe sweep when two or more foes are within 56 px. When its own
swing lands, it takes the link its window offers (Y first), after 6 frames,
through the same window, legality and link cap as a press.

### Verified (headless, real ROM, x86 core)

- `arsenal_rapier_axe` (rabites.state): rapier cut (hit + stagger) → Needle
  and Hammer (axe, 34 + 8) → Shatter and Pierce (sword thrust, 43 + 17) →
  sword held again without the ring; then a missed axe commits and the next
  B is held back. Screenshot: clean sword art on the thrust.
- `arsenal_companion` (party_field.state): the AI girl as a Swordsman chains
  rapier → Needle and Hammer (71 + 17) → Shatter and Pierce (131 + 52) →
  Needle and Hammer, on her own tracker. The Rabite's HP is held at 999 in
  this scenario only.
- Regressions passing: mentalist_rabites, gear_menu, gear_fuma,
  mentalist_tk_object, monk_rock_axe, monk_rock_sword, monk_rock_monk,
  monk_bo, ninja_hagane, ninja_jutsu, companion_gather, barrel_girl,
  field_load, reset_title, reset_lifecycle and every wild_* scenario.
  monk_intercept fails here and on the commit before this work (no
  "monster 0 attacks" window from the fresh rabites.state): not caused by it.

### Not verified yet

- Duelist's Reversal, Falling Steel, Breaker's Pursuit and Iron Needle are in
  the graph and the unit test, but no headless scenario has shown them yet.
- P2's own presses: P2's tracker and the executor run (in P2's string
  context), but P2's B/Y input path does not call the arsenal yet.
- Not played live on the Link; no A9 frame-time measurement. The per-frame
  work is 3 heroes x 3 monster slots of reads.

## Not built (proposed in the spec)

Footwork set (advance/retreat/sidestep/pivot), parry timing beyond the
existing guard, Arsenal Mastery ultimate, environmental heavy hits beyond the
existing barrels, the remaining Ninja items (the rest of 8.2,
the rest of 8.3, Shuriken transitions, smoke and darkness, the
section 9 combinations), enemy readability and general
disciplines (Wave D), companion item retry and navigation, outdoor placement,
rendering-independent collision, transformation lineage and world-time
succession (Wave E), the Steam Link benchmark.

## P0: absolute directional combat (2026-12-04)

"Without lock-on, directional input is absolute." One resolver,
`som_direction_mode(ram, who)`, decides for each hero separately:

- **ABSOLUTE**: a hero a pad plays, with no lock of its own. The attack
  faces the direction held when B/Y was pressed (kept with the request in
  `attack_dirs[who]`, never recomputed from enemy positions), else the current
  facing.
- **TARGET_RELATIVE**: that hero with its own valid lock (L1). The locked
  monster sets the facing; out of reach, the facing stays (never another
  monster in its place).
- **AUTONOMOUS**: AI companions, and pad 1 while the AI plays. Unchanged:
  they face their own target.

What changed:

- The blade, monk, archer and spear strings no longer turn a player toward
  the nearest monster within 160 px (`som_archer_face`, `som_monk_play`,
  `som_monk_enemy`). Forward hops go the way pressed.
- Twin Arsenal: without a lock there is no target. Directions are read
  against the attack's facing, so Falling Steel's "away" is away from where
  he swung. Breaker's Pursuit advances the way pressed, else straight ahead,
  and stops at a foe just ahead or a wall. Iron Needle turns to nobody.
  Buffered presses keep the directions held at the press. A technique's hit
  and bonus count only for a monster on the side the swing faces.
- The Mage's orb flies straight when a player aims it without a lock (it
  used to home on the nearest monster).
- **Automatic lock-on is off for pad heroes**: a hit given or taken used to
  lock on and turn him to face that monster every idle frame. Only L1 locks
  on now. `lock_reach` was updated to expect this.
- Player 2's presses record P2's own direction and feed P2's own Twin
  Arsenal tracker (the P2 hook missing in the first slice).
- A state load clears pending directional requests and Twin Arsenal state.

Verified headless (real ROM):

- `direction_absolute`: right, left, up and down, each with the Rabite on the
  opposite side. A neutral press keeps the facing. A rapier → axe link keeps
  the requested direction. With three Rabites around him, he attacks the
  empty side he chose. No lock is taken.
- `direction_locked`: with L1 held on a Rabite to the left, Right + B faces
  left. Once the lock is let go, Right + B faces right.

Second pass (the spec's section 9 list), all headless on the real ROM:

| Check | Scenario | Result |
|---|---|---|
| Right / Left / Up / Down with the enemy opposite; neutral keeps facing; three enemies around | `direction_absolute` | pass |
| The same with the cinematic camera ON | `direction_camera` | pass: the camera does not change direction |
| Rapier → axe keeps the requested direction | `direction_absolute`, `direction_axe_rapier` | pass |
| Axe → rapier takes a new explicit direction (Up) | `direction_axe_rapier` | pass. Pressed during the axe swing, it is buffered and played facing up when the swing ends. Pressing *away* there (Left after a right swing) is Falling Steel: a back-hop that keeps facing the swing. |
| Shuriken flies the way pressed (enemy behind) | `direction_ninja` | pass. The throw now applies the request. |
| Kusarigama respects the pressed direction | `direction_ninja` | pass |
| Monk strikes the way pressed (right, enemy left; up, enemy below) | `direction_monk` | pass |
| Locked attacks face the locked target | `direction_locked` | pass |
| AI companions face their own targets | `arsenal_companion` (`DIRECTION GIRL autonomous`) | pass |
| P1 / P2 own their directions | `direction_p2` | pass. P2 joins with the game's own Start (poking 7E:00DA freezes the game). The girl attacks left, away from the Rabite, while the boy attacks right. The harness holds one pad at a time, so his press follows hers by 2 frames. |
| A state load drops a buffered request | `direction_load` | pass: no link plays after the load |
| Rogue Shadowstep (L2+X) picks a monster on the pressed side, never the nearer one behind | `direction_rogue` | pass after the fix: it took the nearest monster anywhere. Now ABSOLUTE uses a 90-degree cone on the pressed (else faced) side, TARGET_RELATIVE only the locked monster. Archer Volley also turns the way pressed. |

Not covered: Monk interception still places the Monk facing the attacker it
intercepts (it is a counter to that monster's attack, triggered by the
player). Audited without a scenario: the Samurai's Iai counter and the
Monk's counter palm damage the attacker without turning the hero; Kawarimi
moves away from the attacker and keeps the facing; spells keep the game's
own target choice. Not live on the Link.

## Held lock-on and strafing (2026-12-04)

Player: "maybe make lock-on something you have to hold? and maybe make
player strafe like ocarina of time?"

- **L1 is held, not tapped.** Pressing L1 locks the nearest monster in the
  weapon's circle. Letting go releases it ("L1 let go"). The same applies to
  P2 (also classless).
- While L1 stays held, a lock lost because the monster stayed out of sight comes
  back when **that same monster** is in reach again (checked every 8
  frames). It never switches to another monster.
- **Strafing.** Locked on and walking, the game is given the direction toward
  the target, so its walk animation faces it. After the game's frame the hero
  is put where the held direction really takes him:
  - across: round the target, radius kept, as before;
  - toward / away: straight, so backing off still faces the target.
  
  He moves at the game's own step length (diagonals about the same speed).
  Swept collision with a slide along walls. When the game's step lands on a
  door or exit tile, the game keeps it. A dodge during the lock still uses
  the strafe direction.
- Standing still while locked, he turns to face the target (as before).

Verified headless:

- `lock_strafe`: held on a Rabite to his right, Up circles him 28 px and Left
  backs him 10 px, with the facing byte staying right in both. Letting go,
  Left turns him left.
- `lock_reach` and `direction_locked` were rewritten for the hold.

Not shown yet: a screenshot of the strafing walk pose (only the facing byte
is checked), the re-lock when the same monster comes back, and P2's hold.

## Wave C, first slice: environmental Kawarimi (spec 8.1)

When the Ninja's armed Kawarimi fires (a monster touches him or a hit is
queued), a world object near him may take his place instead of the log: he
appears where it stood and **the same object** (same id, contents, owner,
flags, durability; things inside it keep pointing at it) is moved to where
he stood. Nothing is copied or created. Rules: `src/som_substitution.h`
(`make test-som-substitution`); checks on the map: `som_kawarimi_anchor` in
`src/som_ai_proxy.c`.

- **Compatible**: on the ground on his map and layer, intact or damaged,
  drawn, MOVABLE, weight 150 or less, not lidded or lockable (a chest), not
  one of the game's consumables lying around. Barrels, crates, bags, stones,
  firewood, torches, lanterns and candles qualify; a campfire (immovable) and
  a chest do not.
- **Where**: 20 to 80 px from his feet, never toward or past the attacker,
  at least 28 px from it; best is the one most on the escape side, then the
  nearest. With no attacker (a hit), the escape direction decides.
- **Checked on the real map**, in order, each refusal logged by name
  (`KAWARIMI anchor barrel 1 refused: a wall between`): open ground for his
  box where it stands, no exit or event tile there, no wall between (the
  same swept tile check as every dodge), no monster there, his own spot free
  of other objects, its spot free of other objects. When every candidate is
  refused, the plain Kawarimi plays as before.
- The exchange marks the world changed, so it is saved with the world file
  and the save-state record like any other move of an object.

Verified (real ROM, x86 core, `kawarimi_barrel` from rabites.state):

- A: a barrel against the forest edge is refused ("a wall between") and the
  plain Kawarimi plays (28 px).
- B: barrel 2 (contents 3) on open grass: he moves 50 px onto its spot, the
  barrel stands exactly at his old spot (524,506), still id 2, contents 3,
  4/4. Screenshot: hero on the grass, both barrels at the forest edge.
- C: a chest on the escape side and barrel 2 behind the Rabite are both
  refused; plain Kawarimi. `world_validate` ok afterwards.
- Regressions passing: direction_ninja, direction_absolute, lock_strafe,
  object_chest, object_throw. `barrel_monk` fails here and on main ff5b9a2
  alike (no hit on the barrel): not caused by this.
- `tests/som_ai_proxy_test.c` was still asserting the automatic lock and the
  tapped L1 removed on 12-04; it now checks the held lock (no lock from a hit,
  let go releases, a locked walk hands the game the direction of the target).

Not done: a scenario across a save-state load with a pending Kawarimi next
to an object (spec 15); an AI companion Ninja choosing an anchor on purpose;
not played live, no A9 measurement (the search runs only when Kawarimi
fires: one spatial-index query and at most 8 candidates).

## Wave C, second slice: Bunshin deception (spec 8.2, first part)

The game cannot see a clone. A monster's target is a hero slot (`+0x1AC`)
its script picks among *valid* heroes (som-decomp monster-ai-opcodes.md);
the only status bits that hide a hero from it (`0x8460`) also KO him, stop
him acting (`0x0020`, `0x0040`) or make him unhittable (`0x0400`, which
also draws him as the Barrel item). None of those is a decoy, so nothing
about the game's targeting is written.

Instead the deception uses the two levers the enemy tactics measured on the
Turbo ROM (`som_enemy_tactics.h`): while the game itself moves a monster,
its velocity is turned toward the clone it believes in, and its weapon gauge
is held (20 frames, raised only) so it does not swing on the way. Rules:
`src/som_bunshin_deceive.h` (`make test-som-bunshin-deceive`); glue:
`som_bunshin_deceive_frame`, run after the enemy tactics each frame.

- Each monster decides once, when it first comes within 128 px of the clone
  owner or a clone: it goes for the **nearest figure** (ties: the hero). It
  keeps that belief while the clone stands; when the clone pops it decides
  again. Logged: `BUNSHIN deceives slot 0 (00): goes for clone 0 at ...`.
- **Only from afar** (player's choice, 12-04): a monster already within
  64 px of the hero when it decides (the scripts' widest acquire range) goes
  for him, so the substitution still has its clone when it reaches him.
- **The last clone is never a lure** (same day): with one clone standing no
  monster is steered to it and a monster lured to the other one lets go, so
  the substitution always keeps a clone.
- **Not a shield**: with the real hero within 40 px of it, nothing is held
  or steered, so it may attack him. No movement the game did not start is
  invented: a monster standing still is not moved.
- Touching the clone is the existing clone explosion (damage through the
  pending-damage byte). Spells were already absorbed by the clone.
- Off with `FLXTR_SOM_BUNSHIN_DECEIVE=0`. Shunshin clones (the explosive
  kind) are not used as decoys.

Verified (real ROM, `bunshin_deceive` from rabites.state; there the clones
stand 24 px behind him, 16 px up and down):

- First version (every monster fooled by the nearest figure), Rabite placed
  62 px away: it spent both clones as traps and then hit him (98 -> 72 HP);
  with deception off he was not hit. Hence the "only from afar" rule.
- Now: the Rabite decides from 122 px and goes for clone 0; moved in to
  62 px it keeps that belief, touches clone 0 and it explodes (10). Deciding
  again from 62 px it goes for the real Ninja ("goes for the real BOY"), and
  the substitution swaps him into clone 1 (his spot explodes, 10).
- Same state, deception off: the Rabite goes for him first, substitution,
  then it wanders into clone 0 (10 + 10). Same damage dealt.
- With both rules, the same run: unchanged (the lure happens while both
  clones stand, the substitution then has the last one). In the 300-frame
  run he is still hit once afterwards (98 -> 72): by then no clone is left
  and the player stands still; with deception off the clone the Rabite was
  not lured to happened to catch it a second time. That is the price of a
  lure: it spends one clone, in exchange for the held swing while the
  monster chases it.
- A Rabite placed among the trees (blocked terrain) or outside its script's
  64 px range never moved: correct, nothing is invented.

Not done in 8.2: delayed attack, Kawarimi anchored on a clone, mimicked
movement, and **independent clones per player**. The clones are still one
set owned by whoever cast last (`bunshin_owner`), so P1/P2/P3 cannot each
have their own yet. Not played live, no A9 measurement (3 slots, a few
compares a frame while clones stand).

## Wave C, third slice: Kusarigama (spec 8.3, first part)

**Existing Serpent Pull, verified.** The heavy Kusarigama's string command
toward, toward + B (`Serpent Pull`, level-7 power pose) drags the nearest
live monster in the facing lane (20-96 px, the L1 target only when locked)
6 px a frame toward him, frames 8-24 of the swing, while both legs of the
path are open ground, and stops it 20 px from him. Real ROM: a Rabite 67 px
to his left ended 20 px from him (`serpent_shadow`, `E602 >= 466`). The pull
itself deals no damage; afterwards the Rabite walks into him on its own.

**Serpent Shadow (section 9: pull, close strike, disengage).** A pull that
caught a monster opens a 40-frame window when the pull's swing ends:

| Window | Press | Move |
|---|---|---|
| after the pull | B (neutral, toward or sideways) | Serpent Fang: the chain's level-2 power cut |
| after the pull or the Fang | away + B (or away, toward + B) | Serpent Slip: the class back-hop, then a chain strike |

Anything else closes it. A press during the pull's long pose is the
string's own queue, which keeps one press: the last. Real ROM
(`serpent_shadow`): pull, window 1, Fang, window 2, Slip; the Rabite 69 ->
59 HP with 43 more pending.

**Pulling objects.** With no monster in the lane the same pull drags the
nearest world object lying 20-96 px ahead (at most 12 px off the line) to
20 px from him, along open ground and never through another solid object.
The same object moves (`som_chain_pull_compatible`: movable, weight 150 or
less; unlike a substitution anchor a lidded box or a consumable lying around
may be pulled; a chest is too heavy, a campfire immovable). Real ROM
(`chain_pull_object`): barrel 1 (contents 3) from 432 to 468 (him at 488);
the chain's swing then strikes it as any weapon does. A second pull with a
chest in the lane leaves it where it is; that swing finishes the barrel,
which gives its Faerie Walnut once. `world_validate` ok.

**Serpent Coil (directional reversal).** In the first window, sideways + B
swings the pulled monster round him to his other side: it moves 6 px a
frame (frames 6-30 of the swing) away from the side it was pulled from, to
24 px past him; every step must be open ground with no solid object, the
first that is not ends it there. Then the second window (Slip) opens. The
side is recorded at the pull, because the monster usually walks onto him
afterwards (its own movement). Real ROM (`serpent_coil`): the Rabite pulled
to 468 (his left) ends at 512 (his right); the Coil's chain strike takes it
69 -> 26.

**Chain interruption: not built, measured why.** On the Rabite (headless,
real ROM): its bite is 10 frames of state `0x80` with its body box
`+0xC8..+0xCB` empty (w = h = 0) and its attack box `+0xCC..+0xCF` live
(12 x 16); then 11 more frames of `0x80` with the body box back (20 x 20)
and no attack box. Nothing can hit it before or during the bite, so a hit
cannot interrupt it. A "bind" that delays its next swing when the chain hits
it in those recovery frames was written, but could not be shown: the
Rabite bites from 12 px, and the chain's first strike never connected at
that range in a sweep of press times (the level-7 Serpent Pull pose did hit
it up close). It was removed rather than shipped unverified.

Not done in 8.3: interruption (above), an anchor-based movement technique,
and the AI using the Serpent Shadow follow-ups.

## Wave C, fourth slice: Shuriken (spec 8.4)

Existing and kept: shuriken are proxy projectiles (`SOM_BOLT_STAR`) from a
pouch (16, gathered back after the fight), each star with its own owner
(`who`) and its own hit mask (one hit per monster per star); the Ninja
string already has Shuriken and Retreat Shuriken (hop back, throw).

**Phantom Pursuit (shuriken into an advancing strike; section 9's first
part).** A star that hits a monster opens a 40-frame window for its owner:
toward + B plays Phantom Pursuit, the class hop toward the struck monster
then a level-4 cut. When that ends, a second window: away + B plays Phantom
Fade, the hop back and a shuriken (the directional reposition). Any other
press closes it. Directions are read against his facing like every move
(P0: no turning toward monsters). Real ROM (`phantom_pursuit`): a star hits
the Rabite 60 px away (69 -> 55), Pursuit hops 28 px and cuts (55 -> 11),
then the Fade.

**Clone-assisted shuriken.** With Kage Bunshin clones standing, each throw
of their owner also launches one star from each clone, the same way, at
half damage. It costs no extra shuriken: the clones throw with his throw,
so it adds no button spam. Real ROM: 1 thrown, 2 clone stars (7 each),
pouch down by one.

Not built in 8.4: a quick interruption (a star hitting a monster in its
recovery; see the chain finding: the Rabite cannot be hit while it bites)
and the retreating shuriken as a separate move (Retreat Shuriken and
Phantom Fade cover it).

## Wave C, fifth slice: smoke and darkness (spec 8.5)

Existing and kept (som_stealth.h, 12-01): the darkness classes' pool (Down,
Down + X; 72 px, 10 s, two at most, energy 20) hides heroes inside and
blinds monsters inside; Up, Up + X puts out lights. The pool is the smoke
field: bounded in space and time, and it only bends monsters with the
measured levers (hold the swing, stop the step toward a hidden hero).

**Not a shield (fixed).** A blind monster never noticed a hero standing
against it, so the pool made him untouchable. Now a hero who stays within
20 px of a monster for 45 frames is found even in the pool. Real ROM
(`smoke_field`): on main the Rabite next to him in the pool never bit in
400 frames (HP 98 -> 98); with the fix it finds him and bites (98 -> 72).
Repositioning, escape and the Kawarimi / Bunshin openings stay: a monster
that is not touched stays blind.

**Lights.** Up, Up + X puts out the world's own burning lights within
112 px (`som_world_snuff`): only objects whose kind can be put out
(`EXTINGUISHABLE`; a campfire can not), and the object stays where it is,
only its `LIT` flag goes. Real ROM: a torch lit by `light`, put out, still
there (state 1, flags 4 -> 0).

## Section 9: Ninja technique combinations (started)

| Combination | State | Real-ROM scenario |
|---|---|---|
| Serpent Shadow: pull -> close strike -> disengage | built (8.3) | `serpent_shadow`, `serpent_coil` |
| Phantom Pursuit: shuriken hit -> advancing strike -> reposition | built (8.4) | `phantom_pursuit` |
| Nightfall: put out a light -> concealment -> precision strike | existing systems, verified | `nightfall` |
| Shadow Exchange: Bunshin -> verified commitment -> substitution -> attack | built | `shadow_exchange` |
| False Opening: retreat -> Bunshin distraction -> counter | built | `false_opening` |
| Smoke and Steel: smoke -> reposition -> attack -> disengage | existing systems, verified | `smoke_and_steel` |

Nightfall on the real ROM: map dark (85 %), a lit torch beside him shows
him (light 187); Up, Up + X puts it out (light 39, hidden); his cut on an
unaware Rabite is a sneak attack (+21, double) and reveals him. Each stage
is the game's own: target validity (stealth only holds monsters that have
not seen him), energy (none for the snuff), recovery (the cut's own).

**Shadow Exchange.** A monster is *committed* to a clone once it has gone
for it 12 frames and closed 8 px on it (a belief alone is not enough). A
(the swap with clones out) while one is committed lands him in a clone it is
not chasing and opens a 90-frame window: his first hit on that monster
doubles while it still goes for its clone, or once it has sprung that clone
(found only smoke). A clone's own blast is never the strike (the first try
counted the automatic substitution's blast as one: fixed, every blast resets
the measure). Real ROM: Rabite 59 -> 17 (21 + 21); the same cut without the
exchange is 21. An A swap with nobody committed opens nothing.

**False Opening.** A backward string move (Retreat Shuriken, Phantom Fade,
Serpent Slip) with two clones standing leaves both where he stood (16 px
either side, pinned 75 frames); when the hop is over, monsters within sight
decide again, once without the "near: not fooled" rule, so the clones now
between them and him draw them. A monster that springs one opens a counter
window: toward + B hops in and cuts. A press while he is still in a move's
recovery (the Fade's throw pose) does nothing and the window waits for him
(recovery is kept). Real ROM: Rabite 60 px from him goes for a clone, springs
it, the counter plays.

**Smoke and Steel.** Existing systems: the pool hides him by day, a Rabite
inside is blind; a step to its side, a sneak attack (+21) that reveals him,
and A hops him 28 px out.

Fixes found on the way (12-05):
- A string move's hop is a hop. With clones out it went through the A evade
  and swapped him into a clone (Phantom Pursuit did not advance), and with
  a long-range weapon in hand (the kusarigama) it cast Kage Bunshin
  instead. `serpent_shadow` only passed through that: its HP check came
  from the clone's blast; it now checks the Slip's hop.
- The clones' automatic substitution waits 40 frames after his own advance
  (a toward string hop and its cut): it swapped him out of the counter.
- The Fade's end no longer closes a False Opening window it opened.

Not built yet: the AI using these combinations; anchor movement.
Pre-existing failures, same on main: `clones_rabites`, `companion_shinobi`,
`hair_styles`, `perks_fuma`.

## Wave C, item 7: autonomous Ninja companions

The companion string driver knew the Swordsman, Martial Arts and Weapon
Flow; a Ninja companion only had the abstract ALLY moves. Now (`som_ninja_ally`):

- At range (a monster within 120 px, in line within 12 px) she takes the
  shuriken and the proxy starts the game's own throw, facing it (the native
  ally AI keeps her by the leader and never throws at range); one throw per
  45 frames, from her own pouch; the star is hers.
- Close (48 px): her string, like the other melee companions.
- Her star hits: HER Phantom window opens; after a 6-frame beat she takes
  it through the same `som_blade_start` as a press (cmd 7: Pursuit, then
  cmd 6: Fade).
- A companion's string hop is her own dodge (`ally_tech`), toward or away
  from the nearest monster; the move plays when it is over (before, string
  hops only moved the pad-controlled hero).
- After a Fade, no new Phantom window for 120 frames, for any hero: the
  Fade's own star otherwise reopened it and throw, Pursuit, Fade looped
  (seen on the companion).

Real ROM (`ninja_companion`, party_field.state): nobody presses for her;
she throws from 520, the star hits, she hops in to 473 and cuts, hops back
to 527 with a throw; one chain, then the cooldown. Rabite 999 -> 913.

## Wave D: enemy combat (sections 10 and 11)

### D1 shared primitives and D2 the Knight general

`src/som_general_discipline.h` holds the general disciplines. They are pure
functions, built only from enemy-side primitives; no hero ability code runs
on a monster.

- The measured native levers (`som_enemy_tactics.h`):
  - steer the native hop;
  - hold ground;
  - hold the swing (gauge raised, never lowered).
- Telegraph: a label under the general's name before a committed action.
  - `GUARD` (blue) while the guard is up.
  - `!! COUNTER` (red) during the cue before the riposte.
- Guard: one direction, chosen when it goes up (directional commitment),
  held at most 90 frames, then 75 frames before the next.
  - A hit while only heroes in front of it are attacking (within 30 frames
    of their attack pose; arrows fly) is 75% absorbed. The absorbed part
    comes out of the game's queued damage, or back into HP.
  - A hero attacking from its side or back, or a hit nobody in front threw
    (magic, a companion elsewhere), breaks the guard: an opening of 150
    frames.
- Strike: the general's own blow, queued on the hero like any hit.
  - It lands only if that hero is still within 36 px when the 14-frame cue
    ends, so stepping out avoids it.
  - The hero's evade avoids it; the hero's guard halves it.
  - Damage is 1/8 of the hero's max HP (at least 4).

The Knight (`SOM_GCLASS_KNIGHT`):
- raises its guard toward the nearest hero within 56 px;
- answers a blocked hit with a telegraphed counter;
- when a hero comes within 96 px of a ranged subordinate (species with
  `SOM_SPC_RANGED` or `SOM_SP_PROJ`), places itself between them, 20 px
  from the ward, toward the hero. This is unit-tested only: the authored
  imperial patrol has no ranged member.

The other classes do nothing yet; the tactics layer still runs for them.
`FLXTR_SOM_GENERAL_DISCIPLINE=0` turns the disciplines off, for A/B runs.

Walk primitive: when there is no native hop to steer (velocity 0), the
discipline walks the general 1 px per frame, onto open ground only
(`som_mind_open`, as the general's orders move subordinates). It walks only
while the general is free; a withdrawal may also walk out of a hurt pose.

### D4 the Hunter general

The Hunter (`SOM_GCLASS_HUNTER`):
- Target isolation: it marks the hero farthest from its nearest companion
  and hunts that one, not the nearest. A new mark must be 24 px more
  isolated than the old one, so the mark does not flicker. `HUNTING`
  (orange) shows under its name.
- Hit-and-run: after its own blow ends, or when a hero swings at it within
  40 px, it withdraws for 36 frames, away from the nearest hero, with its
  swing held. It does not withdraw from a swing again within 30 frames.
- Close to a hero that is not its mark, it holds its swing.
- No projectile is invented: a werewolf keeps its native attack.

Real ROM (`general_hunter`, map 31, FENRA THE GREY HUNTER, Werewolf, placed
30 px from the boy, the boy swinging once a second), measured from the
same scenario with and without the disciplines:

| run | general's distance to the boy, per second |
|---|---|
| native (`FLXTR_SOM_GENERAL_DISCIPLINE=0`) | 0 px every time: it stands on the boy |
| Hunter | 41, 41, 60, 34, 69, 22, 36, 36, 36, 36, 29, 42 px |

In the Hunter run it withdraws seven times (five from swings, twice after
its own blow) and switches its mark to the isolated hero 2.

Real ROM (`general_knight`, field .srm from the Link backup, map 42, FALK
THE STEADFAST, Dark Knight in slot 1):
- It raises its guard at f2222.
- The boy shoots it from the front: HP goes 545 -> 537 (blocked).
  `!! COUNTER` shows on screen; at the end of the cue the counter lands on
  the boy for 35 (282 -> 247, hurt pose).
- The guard goes up again later, toward the boy standing behind it, then
  the general is put in front of him: his hit breaks it ("side or rear"),
  and the hit is not absorbed (206 -> 175).

`wild_camp` fails the same way on the unchanged HEAD with this save (its
general dies without the "nemesis sword" line), so that failure is not
from this change.

### D3 the Monk general

A new class, `SOM_GCLASS_MONK`, is appended to the list (number 5; the
generals file stores the number). The goblin war band's chief (map 286,
Goblin 0B) is now a Monk instead of a Warlord. A war band chief already in
a generals file keeps the class stored there.

The Monk:
- Close-range pressure: it presses in to 18 px of the nearest hero and
  never holds its own swing.
- Interception: when a hero's attack pose begins within 40 px, it reads it
  (`READS YOU`, cyan) for 28 frames. A bow hit lands about 20 frames after
  the pose. A hit inside the window is caught whole, then a 6-frame
  `!! COUNTER` riposte follows. After a read, 70 frames pass before the
  next.
- Heavy impact: within 28 px, at most once every 240 frames, it winds up a
  palm (`!!! PALM`, red, 22 frames).
  - The palm lands if the hero is still within 28 px.
  - Damage is 1/6 of the hero's max HP, against 1/8 for the Knight's
    counter and the riposte.
  - A guard does not halve it ("breaks the guard"); an evade still avoids
    it.

Unlike the Knight, the Monk has no stance to get around. It punishes the
timing of a swing, not where it comes from, and it does not wait for the
hero.

Real ROM (`general_monk`, map 286, RAKKA TOTEM WARDEN; the companions knock
it away and keep it hurt, so the scenario puts it back beside the boy every
third swing):
- It presses in on arrival and reads swings.
- It intercepts two blows. One riposte lands for 35; the other misses
  because the boy is out of reach.
- Two palms land for 47 each, knocking the boy back (x 268 -> 230 in the
  first run); two miss because he moved out.

With `FLXTR_SOM_GENERAL_DISCIPLINE=0` the same scenario showed no damage to
the boy at any check, and nothing is caught or telegraphed. The boy's HP
reads 282 at every check in both runs, probably because the cleric heals
him, so the Monk's blows are counted from the log.

### D5 cohort coordination

`som_gd_cohort` (same header) commands an encounter general's own camp.
- Members are monsters whose record belongs to the general's encounter, or
  whose species is one of the camp's: the game promotes a Chobin Hood into
  a Ma Goblin in place, and that clears its record link. A native monster
  of the map (the imperial hall's own 2F/41/3A) is no soldier of it.
- Each member has a fixed index per slot.
- For these generals the cohort replaces the older subordinate movement of
  `som_general_orders`; that function still shares habits.

The general decides when to advance. Until then the members hold a line
24 px beside it, across the line to the hero, with their swings held.
Holding never applies against a hero within 32 px: no free shield. The
faction sets the temper:

| faction | advances when |
|---|---|
| wolf | at once (a pack) |
| goblin | the chief is within 64 px of a hero, or is hurt |
| imperial | the general is pressed (40 px) or has lost 10% HP |
| ninja | at once, and every member flanks, on opposite sides |
| undead, natural | the game's own behaviour |

When it advances, `ADVANCE!` (yellow) shows under the general's name for
60 frames, and each member gets a role:
- press: the healthy melee member nearest the target. It keeps the role
  unless another is 16 px nearer.
- flank: the other melee member goes 24 px past the target, on the far
  side from the presser.
- keep distance: a ranged member stays 48-80 px from the target.
- fall back: a member under 35% HP goes behind the general, its swing held
  unless a hero is within 24 px.

Simultaneous attacks are not prevented. A blocked diagonal step goes along
the open axis instead; a general's own moves use the same mover.

Real ROM:
- `general_cohort` (war band, map 286): both Ma Goblins hold the line
  (f1941) until the chief engages and orders the advance (f2102). Ma
  Goblins throw, so both keep their distance, including the Chobin Hood
  the game promoted in slot 1.
- `general_pack` (werewolf den, map 31): the advance is ordered at first
  sight, slot 1 presses and slot 2 flanks. The den has no open path to the
  entrance, so the scenario places the pack beside the boy, both wolves to
  his right/below.
  - The flanker goes from (+14,+40) relative to the boy to (-22,-20) within
    60 frames, then (-3,-36): above him, opposite the presser at (0,+7).
  - Without the disciplines, the same wolf wanders to (-26,+25) and stays
    beside the other.

### D6 enemy telegraphs (ordinary monsters)

`src/som_enemy_tells.h` covers every ordinary monster that swings. Bosses,
the familiar and species that never issue a swing (`SOM_SP_NOSWING`) are
left alone.
- Wind-up: a monster within 40 px of a hero, free (pose 0) and with its
  swing ready (gauge 0, so the native script may swing at once) first
  shows an orange `!` for 10 frames.
  - Its swing is held that long by raising the gauge, never lowering it.
    The game still decides and throws the attack; it only comes late
    enough to read.
  - Once per approach. It re-arms after the monster's next attack, after
    90 frames, or when every hero is farther than 56 px.
- Recovery: after a monster's attack ends, a cyan `OPEN` shows over it for
  24 frames: the window to punish.
- Off at the classic fight level and with `FLXTR_SOM_ENEMY_TELLS=0`.
- An interception `!` over the same monster wins.
- An elected general is skipped: it telegraphs by its discipline, and a
  held wind-up broke the Monk's timing (`general_monk` failed).

Fix: in the HD camera (512x448), the warning marks were doubled before
`som_overlay_label`, which scales base coordinates itself. The
interception `!` therefore drew at the frame's right edge; now both sit
over their monster.

Real ROM (`enemy_tells`, rabites.state, two Rabites placed beside the idle
boy, 900 frames):
- 20 wind-ups shown and 6 recovery windows.
- The `!` is drawn over the Rabite winding up (screenshot `tells_windup`).
- The bites are not made passive. The boy's HP read every 30 frames:

| run | boy HP |
|---|---|
| tells on | 98, 98, 98, 72 ... 72, 46 ... 46, 20 ... 20, 12 |
| `FLXTR_SOM_ENEMY_TELLS=0` | 98, 98, 98, 72 ... 72, 46 ... 46, 20 ... 20, 0 ... 0 |

The first three bites land at the same reads in both runs; only the
fourth comes later.

### D4b the Ninja (Shadow) general

`SOM_GCLASS_SHADOW` (generated ninja hideouts, Dark Ninja 0x48):
- Lurk: it keeps 56-100 px from the nearest hero. Its native swing is a
  projectile (`SOM_SP_PROJ`), so its swing is held unless it stands in a
  row or column with the hero (within 12 px), where a star can fly; it
  slides onto the nearer lane.
- Evasion: a swing starting within 48 px makes it dash aside (3 px a
  frame, 8 frames, perpendicular to the attack). A blow landing during the
  dash is given back ("evades the blow"). The next evasion comes 60 frames
  later at the earliest.
- Ambush: when the nearest hero within 110 px has its back turned (the
  general stands behind its facing, +0x10) or is attacking something, it
  dashes to 18 px behind that hero's back, following the hero.
  - `!! BEHIND` shows for 8 frames, then the strike lands if the hero is
    still within 30 px.
  - At most once every 200 frames.
- Hit-and-run: it dashes away for 16 frames after the strike.
- No deception: none is verified for monsters.

Under the ninja temper, every member flanks, including members with
projectiles.

### Camps in the arena (`arena_camp <n>`, test command)

`cmd arena_camp N` sends the party to Watts' arena (map 361). The game
spawns encounter N's general species and two member species there, through
the arena's own object list and refresh script.
- The general is an arena stand-in: the camp's name, faction and class;
  home map 361; id = encounter id XOR `SOM_GEN_ARENA_KEY`.
- It is never written to the generals file, a save or a save state, and a
  real camp's general is untouched.
- The camp compiler never places a camp on map 361.
- Its cohort is any monster of the camp's species.

This avoids each camp map's own problems: the den's missing path, the
imperial hall's native slots, and companions knocking the general out of
reach.

Real ROM:
- `general_shadow` (arena, ninja hideout #9, FUMI NIGHT BLADE):
  - It lurks, ambushes a turned back and a busy hero, and strikes from
    behind for 35 and 26.
  - It dashes aside, and the blow landing in the dash is refunded.
  - The members flank.
  - Against `FLXTR_SOM_GENERAL_DISCIPLINE=0`:

    | run | distance to the boy | its HP over the fight |
    |---|---|---|
    | Shadow | 33-91 px, closing only to ambush | 900 -> 899 |
    | native | stands 18 px from the boy, then wanders | 900 -> 746 |

    The native camp hurts the boy more (282 -> 98): the Shadow trades
    brawling for elusiveness.
- `arena_imperial` (arena, imperial patrol #4): the Armored Men, absent on
  map 42, appear, hold the line beside FALK, and advance when he orders
  it.

`wild_camp_state` fails with the Link backup .srm the same way before Wave
D (e6e1855): it is not from this change.
