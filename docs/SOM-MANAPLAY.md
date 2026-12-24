# ManaPlay: social deduction games

The other games of the table (Royal Court, Impostor's Guild, Mysteries of Mana,
Treasure Hunters) are in [SOM-INTRIGUE.md](SOM-INTRIGUE.md).

The player's spec of 2026-12-12 asks for three games in every town: Town of Shadows (hidden
roles, nights and trials), Impostor's Guild (real-time tasks and sabotage) and The Royal Court
(negotiation). It also wants participants with private knowledge, beliefs, personalities and
deception. This file tracks what exists.

## Status

| Phase | State |
|---|---|
| MP-A shared foundations | **built, tested** (`src/som_manaplay.h`) |
| MP-B Town of Shadows rules + AI | **built, tested headless** (`src/som_manaplay_shadows.h`) |
| MP-B controller interface in the game | built; native generated town + in-place diagnostic; live verification pending |
| MP-C social intelligence | partly in MP-A/B (claims, alibis, framing, contradictions, challenges); more planned |
| MP-D Impostor's Guild | not started |
| MP-E world integration (venues, Neko, rewards, history) | partial: real residents, invitations, native WFC venue, journal; no venue rewards |
| MP-F Royal Court, extra rulesets | not started |
| MP-G local multiplayer, presentation, replay viewer | single-human venue/journal built; local private multiplayer not connected |
| MP-H balance and production acceptance | AI tournaments run; no Steam Link measurement yet |

## Architecture (MP-A)

- **Three kinds of knowledge.** `MpShTruth` (roles, chosen actions, which statements were
  false, the night's real events) lives only in the session. `MpPublic` holds deaths and
  shown roles, structured statements, nominations and votes. Each `MpMind` holds one
  participant's facts, beliefs, claims and the contradictions it noticed.
- **Decisions see a view.** Every AI decision takes an `MpView`: the public record, the
  decider's own mind, its own traits, the ruleset and the difficulty. Nothing else is passed
  to it. `tests/som_manaplay_test.c` (`leak_check`) replaces every other seat's true role in a
  copy and asserts that no decision changes.
- **Beliefs.** For each other seat a mind keeps three numbers: log-odds that the seat
  threatens the town, credibility and danger to itself. They are updated per event (no
  per-frame work). Sources:
  - investigation results, weighted by P(threat | group) from the public role list;
  - watch and track reports tied to the night's deaths;
  - role-claim collisions and changed stories;
  - accusations, defences and challenges;
  - the reveal of the dead, which settles accounts with their accusers, defenders and voters;
  - the mind's own facts, which it trusts over anyone's word.
- **Contradictions** (`mp_conflict`): an alibi against a watch or track report, a claim
  against an investigation result, two claims on a unique role. A mind notices with a
  probability set by intelligence, observation, memory (older statements fade) and
  difficulty. It blames the side it already trusts less, unless it is one of the two sides
  and was honest. A mind challenges in the discussion once a day, if nobody already has; the
  challenged one answers by personality (explains, counter-accuses or denies).
- **Personality** (16 traits) sets real thresholds: accusing, nominating, voting guilty,
  when to claim and report, defending, piling onto the leader, how hostiles lie. In the AI
  tournaments a table of cautious players loses 66% of 12-player games to the shadows; a
  table of bold players wins 62% of them.
- **Lies are claims.** A false statement is an ordinary public statement. Only the truth
  records that it was false (`stmt_lie`). Hostiles keep a cover role (clever ones pick a role
  from their own investigation group), fake reports consistent with it, invent alibis and
  frame the town's current suspect.
- **Deterministic.** splitmix64 session and per-mind RNG; the same seed gives byte-identical
  sessions. Save and resume is a versioned, checksummed copy of the plain struct (48,920
  bytes); a resumed game never rerolls roles.

## Town of Shadows (MP-B)

- **Roles (20).** Town: Villager, Investigator, Watchman, Shaman, Knight, Tracker, Medium,
  Mayor, Jailor, Mentalist. Hostile: Assassin, Shadow Ninja, Mastermind, Forger, Saboteur,
  Silencer. Neutral: Trickster, Lone Hunter, Survivor, Witch. Avenger, Doppelganger and
  Merchant are not built yet.
- **Investigation groups (5)** each mix factions, so a result narrows the possibilities and
  never names a role. The Shadow Ninja shows as "keeps to the hearth"; a framed seat shows as
  "carries a blade".
- **Night order.** Jail, witch control, sabotage, frame, protection (heal, guard, cloak),
  attacks (faction kill, Lone Hunter, execution), forgery, silence, information, medium.
  Watchers see visitors (the Ninja's visits are hidden; a less observant watcher may miss
  one), trackers see destinations, the Mentalist reads harmful intent (framed seats read as
  harmful too).
- **Day.** Morning reveals (the Forger can disguise the victim's role) and silencing; three
  rounds of discussion; nominations by majority (the revealed Mayor counts three); the
  accused speaks twice, the others answer once each; guilty, innocent or abstain votes; up
  to two trials a day. At dusk the Jailor jails someone and may execute once wrongly.
- **Victory.** The town wins when no threat lives. The shadows win at vote parity with no
  Lone Hunter left. The Lone Hunter wins when it is the last threat with at most one other
  alive. A draw after `max_days` (players + 4). Trickster: voted out. Survivor: alive at the
  end. Witch: alive when the town loses.
- **Human seats.** `mp_sh_step` stops with `MP_STEP_WAIT` (`wait_seat`, `wait_kind`). The
  host answers with `mp_sh_input` / `mp_sh_input2` / `mp_sh_input_stmt`. A human may say
  anything, lies included; a Mayor reveal is a Mayor claim, and the game verifies it.
- **Dialogue.** `src/som_manaplay_text.h` turns each structured statement into one of
  several wordings; the words never add facts.

## Measured (x86, `make test-som-manaplay`)

AI-only tournaments, seeds fixed:

| Players | Pool | Difficulty | Town | Shadows | Lone Hunter | Draw | Days | Guilty votes that hit a threat | ms/game |
|---|---|---|---|---|---|---|---|---|---|
| 8 | beginner | beginner | 62.7% | 33.0% | 0% | 4.3% | 4.7 | 80.2% | 0.11 |
| 10 | standard | standard | 47.7% | 50.3% | 0% | 2.0% | 4.1 | 42.0% | 0.13 |
| 12 | standard | standard | 44.7% | 54.7% | 0% | 0.7% | 4.5 | 43.7% | 0.21 |
| 15 | advanced | advanced | 48.0% | 42.0% | 10.0% | 0% | 4.6 | 51.8% | 0.30 |
| 20 | random | master | 48.0% | 43.0% | 8.0% | 1.0% | 7.0 | 51.2% | 1.06 |

8 players on the standard pool lean to the town (71% in `bal` runs); not tuned yet.

## Mode policy (2026-12-17)

Town of Shadows uses the native generated town map 503 by default, with the same
native map-loader and arrival redirection as Luka's region. Its live object slots
are the participants of the ManaPlay mode (`src/som_mode_policy.h`, A6/C1). The
in-place native diagnostic is still available. Items kept, no rewards, all classes.
The session is not in save states, so loading a state ends a running game with
"TOWN game ended: a save state was loaded" (S:mode_manaplay_load). Saving the session in the
state, rewards and a defeat rule for hero seats are left to MP-E.

## Not done (honest list)

- **Christmas alpha venue:** controller, journal and post-game reveal are built and unit tested.
  Native map generation is wired; real-ROM town generation, talk/return and device acceptance
  are pending; see SOM-TOWN-OF-SHADOWS.md.
- Personalities are rolled per session; recurring NPCs, companions' authored personalities
  and persistent history (spec 18) are not connected.
- Spec items not started: Impostor's Guild, Royal Court, rewards, local multiplayer
  privacy screens, Android touch, LLM rewording, the debug command set and the diagnostic
  overlay.
- No Steam Link timing yet (x86 only; the engine allocates nothing and does no per-frame work).
