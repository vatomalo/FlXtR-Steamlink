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
- Defensive/heal events and sampled HP, MP and attack pose at intervals of 60
  game frames when monster slots are alive, excluding the friendly familiar.
  This is exposure to a loaded monster, not exact fighting time.
- Invalid records, duplicate event IDs, trace sessions and event sequence gaps.

This is not complete coverage of all techniques or duel-specific effects. A
handler returning success may not land. Long-range projectiles may be credited
to the class equipped when the event was observed. Skill ID mappings reflect
the version of the core captured.

## Class improvement protocol

Capture identical encounters with several disciplines and separate human and
AI-controlled tests; run with comparable gear, levels and unlocked talents.
Compare the same test before and after each tuning change. Start with:

1. Ninjutsu: substitution and shunshin acceptance, close-range vs. ranged jutsu,
   mobility and backstab payoff. Add stealth opportunity/detection telemetry
   before judging stealth usage.
2. Weapon disciplines: attack-pose conversion, recovery/cancel opportunities,
   defense events, follow-up windows and defensive punish choices. Add explicit
   combo transition and refusal-reason events before judging input latency.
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
