# Combat usage and local Qwen review

This is a diagnostic feedback loop, not an AI combat controller. The standalone
libretro core does not depend on Ollama or an LLM. Trace is off by default;
enable `FLXTR_SOM_COMBAT_TRACE=1` in the core host environment or use the
existing debug command `combat_trace 1`. Trace uses stderr and includes the
existing CEV text plus versioned COMBAT_USAGE JSON lines. Capture the host log;
turn tracing off after a test (`combat_trace 0`). Do not enable continuously
on the Steam Link: logging I/O can distort performance measurements.

## Repeatable review

Run the existing real-ROM ownership scenario on SkyLoft with user-supplied ROM
and state (see tools/som_headless/README.md):

```sh
python3 tools/som_headless/run.py --rom "$ROM" --start "$STATE" \
  --out build/combat-usage tools/som_headless/scenarios/combat_ownership_three.txt
python3 tools/som_combat_review.py build/combat-usage/run.log \
  --source headless --out-dir build/combat-review
```

For actual Steam Link play, capture stderr from the host running the new core
with the trace enabled, then analyze the resulting log on the machine with
local Ollama:

```sh
python3 tools/som_combat_review.py playtest.log --source playtest --out-dir build/combat-review
```

The default is the locally installed `qwen3.5:4b`. It receives aggregate
metrics only, through the loopback Ollama API. Use `--model` for another installed
Qwen model, or `--no-qwen` for deterministic metrics without a model. The tool
never pulls a model. It writes metrics.json first, then qwen-review.md on
success. An empty log or model failure returns nonzero and keeps the metrics.
If inference is slow, reduce `--max-tokens` or test a smaller installed model.
Qwen's prose is an unverified interpretation: metrics.json is authoritative;
never join skill handler requests to damage events without explicit evidence.
Do not confuse scripted or synthetic results with human play.

## What is measured

- Native attack-pose starts and matching confirmed weapon damage; no guess for
  unobserved button attempts or whether a cancelled attack was a whiff.
- Requests and accepted calls for jutsu (variants 3 Katon, 4 Suiton, 5 Raiton,
  6 clone), spell IDs, class B/X/move, substitution, shunshin, hundred fists,
  issen, telekinesis, evade and flying kick. Requests include AI calls; the
  P1 slot is identified but is not necessarily human.
- Confirmed damage by owner/discipline, ability, source; shared and unknown
  attribution remain separate. Damage is queued/observed, not exact HP loss.
- Why a request was refused, as observed in the frame of the refusal: menu,
  resources, down, casting, stunned, animation, no_target, range, other. It is
  not the handler's own word; "other" covers cooldowns, terrain, equipment and
  level.
- How long each blow holds the hero, whether a hit cut it short, how many
  frames after player one's last B press it began, and per sample how many of
  the last 60 frames a hero was knocked down or held, and how many casting.
- Defensive/heal events and sampled HP, MP and attack pose at intervals of 60
  game frames when monster slots are alive, excluding the friendly familiar.
  This is exposure to a loaded monster, not exact fighting time.
- Invalid records, duplicate event IDs, trace sessions and event sequence gaps.

This is not complete coverage of all techniques or duel-specific effects. A
handler returning success may not land. Long-range projectiles may be credited
to the class equipped when the event was observed. Skill ID mappings reflect
the version of the core captured.

## Comparing classes in the same fight

`tools/som_headless/class_lab.py` sends test inputs through the same pad path as
the player. Test-only pilot profiles are enabled by the harness, not during
normal play. Choices:

| Profile | Input policy | Forced HP restoration |
| --- | --- | --- |
| `basic-healed` | Original basic B attack chain | Yes |
| `basic` | Matched basic attack input, natural wins/losses | No |
| `tactical` | Class-aware attack/technique/defence attempts | No |
| `tactical-healed` | Same tactical policy; isolate technique execution | Yes |

The tactical pilot selects documented controls based on the opponent's attack
pose, distance, alignment, hero availability, class, MP, and familiar presence.
For example, the monk tries Intercept on observed attack poses; Ninja tries
Down, Down+A for substitution and L2+X for Shunshin with a short weapon; Samurai
alternates Iai and Issen; the Artificer tests bombs and mines. It does not write
HP, damage, positions or resources. Healed profiles intentionally retain the
old harness's HP restoration and must never be used to assess survivability.
Technique availability, resistance, hit confirmation and refusal reasons remain
the engine's decisions. This pilot is deterministic, imperfect and not a proxy
for skilled human play. Cleric/support roles require separate team trials.

```sh
# Reproduce the old basic B-loop profile with the versioned laboratory.
python3 tools/som_headless/class_lab.py --rom "$ROM" --profile basic-healed --out build/lab-basic
# Test tactics against Varn with equal finite MP, and generate a local Qwen review.
python3 tools/som_headless/class_lab.py --rom "$ROM" --profile tactical --mp 30 --out build/lab-tactical --qwen
# Compare a later build with the same conditions.
python3 tools/som_headless/class_lab.py --rom "$ROM" --profile tactical --mp 30 --out build/lab-tactical2 --baseline build/lab-tactical/lab.json --qwen
# Different opponents: separate baselines; never compare across unlike trials.
python3 tools/som_headless/class_lab.py --rom "$ROM" --profile tactical --mp 30 --foe 3 --out build/lab-foe3
```

The laboratory writes per-trial outcomes, medians, ranges, input handler
requests/acceptances, measured attack starts and hold durations, and telemetry
quality. The actual land, pilot, class, level and starting HP/MP are recorded at
each round. Losses count as valid measured outcomes. Timeouts, harness failures,
missing identity, a changed biome, incompatible class or profile, wrong initial
level/overridden MP, or corrupt/gapped telemetry are excluded and counted with
a reason. A substituted land is never mixed into a requested-land benchmark.
Use a new output directory each time. Baselines must match configuration,
including ROM/state hashes, selected profile, enemy, land, level, resources,
run count, frame budget and backend mode. The previous unversioned lab.json
cannot be trusted as a comparable baseline; rerun it.

`metrics.json` is assembled from valid traces, with a lab summary, even without
Qwen. `--qwen` additionally writes a local model review if available. No log or
ROM is uploaded. Qwen must not treat an acceptance as a landed move or judge
survival using healed trials.

### Stealth opportunity telemetry

The opt-in combat trace now records `darkness` handler acceptance and separate
`stealth` records for concealment transitions, ambush reveals and samples.
The sample denominator is a concealment-capable hero with a living, same-layer
enemy within 128 px, once per 60 nominal game frames. An ambush opportunity means
hidden with an unaware foe within 64 px; this is not a promise the hero is free
to attack, nor an attack attempt. Bonus queued is the actual pending-damage
increment, not HP removed. Old traces lack these metrics, not zero usage.

Ninja, Rogue, Hunter and Necromancer retain their original darkness controls on
P1; P2 now has independent double-tap history for Down, Down + X (darkness)
and Up, Up + X (lanterns). Smoke contact is detectable even for a non-stealth
hero, and contact timers belong to one nearby hero. Recycled monster slots
do not inherit alert or sneak-attack eligibility. A confirmed, unshared ambush
reveals its attacker immediately, including for other enemies within that
same frame; pending damage alerts the monster without waiting for HP loss.

Regression: `darkness_p2` joins a second pad in `party_field.state` and sends
the normal directional/X chord, checking the casting actor and successful
handler without a debug cast. The pure stealth and parser tests cover contact,
replacement, single ambush reveal and opportunity accounting.

Historical basic-healed reading, 2026-12-24, level 10 against Varn, three runs each, median
damage per second (range):

| class | DPS | class | DPS |
| --- | --- | --- | --- |
| Warlock | 91 (90-115) | Weaponmaster | 55 (33-58) |
| Monk | 87 (86-147) | Ninja | 53 (44-57) |
| Summoner | 87 (82-112) | Hunter | 47 (46-56) |
| Necromancer | 71 (70-105) | Samurai | 44 (38-63) |
| Mage | 68 (57-76) | Rogue | 42 (27-46) |
| Mentalist | 59 (58-61) | Swordsman | 37 (27-65) |
| Artificer | 35 (33-36) | Dancer | 31 (27-36), a support class |
| Archer | 24 (22-36) | Cleric | none then; 27 since its B heals, shields, marks and calls light (basic profile, ten duels, ten won; Archer 31 beside it) |

The casters out-damage most weapon classes with B alone and are hit less; the
Archer, the Artificer and the Swordsman are the weakest weapon loops. The
Archer's figure is partly the test player's: it does not lead a moving foe.

## Still not measured

Unique IDs from a request through its attack to its effect, transitions within
B strings, cancel windows offered and taken, chances to defend that were
missed, exact cooldown refusals, causes of death.

## Class improvement protocol

Capture identical encounters with several disciplines and separate human and
AI-controlled tests; run with comparable gear, levels and unlocked talents.
Compare the same test before and after each tuning change. Start with:

1. Ninjutsu: substitution and shunshin acceptance, close-range vs. ranged jutsu,
   mobility and backstab payoff. Add stealth opportunity/detection telemetry
   before judging stealth usage.
2. Weapon disciplines: attack-pose conversion, recovery/cancel opportunities,
   defense events, follow-up windows and defensive punish choices. Add explicit
   combo transition events before judging the strings.
3. Casters: spell requests/acceptance by ID, MP exhaustion and support outcomes.
   Add cast targets, status application, resistances and resource/refusal
   reasons before balancing elemental or magical interactions.
4. Opponents: reactions to repeated tactics and attack tells; compare scripted
   melee, ranged, armored and caster encounters. Add decision/reason events
   before judging adaptive AI.
5. Run release-performance benchmarks with trace disabled. Keep core build and
   playtest logs separate. Ship a standalone core without model dependencies.

Qwen proposes hypotheses and tests; it never edits the game or adjusts difficulty.
Human review and measured regressions decide class changes.
