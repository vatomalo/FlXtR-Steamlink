# SOM Ultimate - Christmas alpha candidate

## Status 2026-12-24

The standalone core `64d8d9c` is installed on the Steam Link and was played
there. This is what its own logs show; nothing else is claimed.

| On the device | Evidence |
| --- | --- |
| The arena castle: entered, its people there, a rival fought and paid, home with the HP of the entry | device |
| Night Work: contracts up to the ninth, won and lost, paid | device |
| Arena matches up to the tenth settled and paid | device |
| A match on the ship: "ground not made: too slow", called off | device, **failed**; fixed since (`docs/SOM-BIOMES.md`, "How long a place takes"), the fix not yet played |
| First building of a place 10 s for a castle or a blossom land, then at once from its cache | device |
| Frame rate, sound underruns, memory over an hour | **not measured** |

Found headless on the same day: an archer could hold a hero down against a
wall for as long as it had arrows (65 frames down, the next arrow 7 frames
after). A second knockdown before there was time to act now ends in a second
wind: hits pass by for a second or until the hero's first blow is over.

## Status 2026-12-23

Installed on the Steam Link: `0.9.0-alpha.1+0d9add31175e`. Everything below
that came after it (nineteen lands, Expedition, the game's HUD stopped at its
source) is **not installed and not played on the device**, and not published.

| Item | State | Evidence |
| --- | --- | --- |
| Invitation / shop Leave, topmost text box | done | real-ROM |
| Shadows town in nineteen lands (`docs/SOM-BIOMES.md`), each with its own song and darkness | done | real-ROM |
| Expedition: Watts' "Trek", five places, relics, plain and risky roads, dangers, pay, records. A cleared place opens a gate of light: step in for the relic, the road and the next land, or home after the fifth | reworked 2026-12-23 after live play stalled | real-ROM (`expedition_*`; `expedition_play` plays all five with buttons, healed) |
| The game's own HUD is stopped at its source, like its text box | done | real-ROM, unit |
| Complete Shadows round, pay, another round, way home, safe exit | done | real-ROM (`shadow_round_*`) |
| Player's choices count in the generated town | fixed 2026-12-23, never worked there before | real-ROM |
| Residents' routines, night witnesses, record, levels, pace, lessons | done | real-ROM, unit |
| Generals speak, truces, yielding | done | real-ROM |
| Full suite | 303/303 as proxy, 304/304 as standalone core | real-ROM |
| FlXtR launches the standalone core, names the old proxy if it must use it | done | launcher test |
| Luka's regions and the arena in the biome lands, Shadow Rivalry in a native place, encounters and landmarks per land | **not done** | |
| Linked house interiors, relationships kept between rounds | **not done** | |
| Live play, sound underruns, memory over an hour | **not measured** | needs the install |

### Measured on the Steam Link, 2026-12-23

Headless runs of the ARM build on the device, game closed, FlXtR's own menu
running and using about half the CPU, no pacing to 60 Hz: these numbers compare
builds, they are not the frame rate in play. `tools/som_headless/scenarios/
bench_field.txt`, `bench_alpha.txt`; old = `70e1754`, new = `88d0110` or later.

| Scene | Old, ms/frame | New, ms/frame | P95 / P99 old | P95 / P99 new |
| --- | --- | --- | --- | --- |
| Field, 1200 frames | 25.0, 24.7 | 24.0, 24.3, 24.2 | 38.8 / 52.0 | 36.1 / 47.1 |
| House, 400 frames | 15.3, 15.1 | 15.1, 16.1, 15.2, 15.6 | 23.9 / 32.2 | 23.1 / 29.9 |

No measurable difference between old and new. In the generated town a frame takes
19.5 to 20.9 ms; routines on or off makes no difference (19.6 against 20.1).
Generating a town takes 538 ms of CPU. At the worker's lowest priority that was
too slow for the ten seconds the gate waits, so entry could fail; the worker now
runs at normal priority while the party waits.

## Status 2026-12-22 (Operation Christmas Alpha)

Evidence labels: **unit** (ROM-free tests), **synthetic** (a homebrew ROM),
**real-ROM** (headless runs on the user's local Turbo ROM, never uploaded),
**device** (played on the hardware). Nothing below is device-verified.

| Gate (directive section 13) | State | Evidence |
| --- | --- | --- |
| 1. Standalone core | done | One binary per target with the patched Snes9x 2005 Plus linked in (`scripts/build-som-core.sh`, `docs/SOM-STANDALONE-CORE.md`). Real-ROM suite on the built-in backend: 233/233 at `db18df6`. Smoke frontend (no FlXtR, no backend core, no network): Linux and, under Wine 6.0.3, Windows, with the synthetic ROM and the Turbo ROM. |
| 2. Buildbot | done, one fix pending a rerun | `flxtr-build --som-core --branch main --som-target all --no-publish` ran end to end on SkyLoft at `db18df6`: steamlink-armv7, android-armv7, android-arm64, windows-x86_64 built; linux-x86_64 failed on a GCC 11 warning, fixed in `790222c` (built in `flxtr-desktop-builder` afterwards). The installed `/usr/local/bin/flxtr-build` is older and needs `scripts/install-skyloft-build-portal.sh` (root). Nothing published yet. |
| 3. Install / update / rollback | written, not run on the Link | `scripts/som-core-steamlink.sh install|update|status|rollback` (backs up saves first, refuses while RetroArch runs a SOM core, SHA-256 check, `.pre-somcore-*` copies). |
| 4. Town of Shadows | improved | Generation on a worker thread with its own cancel flag, pre-generated where a shopkeeper stands, deterministic seeds, disk cache; alternative samples and a relaxed plan: 39 of 46 candidate maps on every seed (was 31). Real-ROM: entry, invitations, rivalry, agents, exchange 11/11. |
| 5. Campaign / save stability | met headless | Villager invitations default to No (B-mashing no longer leaves the campaign). Per-hero progression migrates older records and save states without losing a level. |
| 6. Offline | met headless | The core needs no FlXtR, bridge, LLM or network (smoke frontend). An hour of bridge-less play on the Link is still open. |
| 7. Performance | not measured | Needs the Link with the game closed for install and a play session for FPS. |
| 8. Existing features | met headless | Full suite, all 60 `test-som-*` targets. |
| 9-10. Arena, roguelite, mini-games | unchanged | Not in this alpha. Impostor's Guild and Royal Court are not built. |

Per-hero progression (directive 5): levels and experience are each hero's
own since `7a03d27` (`docs/SOM-PROGRESSION.md` section 1, item 5). Weapon
styles are still the boy's.

Windows (directive 12): the core builds and passes the smoke frontend under
Wine; no network player 2, sound and pads by the frontend. Not run on
Windows itself. Steam Deck: the Linux build; no hands-on test.

Baseline: main `0829143` (2026-12-19). Scope: limited, experimental alpha,
not a claim of production 1.0. Keep the current known-good build available.

## Changes in this candidate

- Separate Shadows (hidden-role deduction) and Shadow Rivalry (two agents).
- Native generated Shadows town (map 503) using Luka's map-generation
  machinery: native tiles, collision, object records and transition fade.
  Real resident/companion seats, hidden roles, discussion, voting and journal.
  Native return-door handling is wired; real-ROM acceptance is still required.
- Shop fallback uses the immediately preceding captured peaceful roster, not
  generated people, when there are insufficient residents inside the shop.
- Remove the isolated Shadows board from every production entry path;
  it remains a standalone regression fixture. Rivalry stays separate.
- Entry/exit use the existing mode policy and native loader; the generated
  map writes are restricted to verified free ROM space. No campaign rewards
  or original resident/event writes. Do not create save states during the visit.
- Pass native naming/transition/game-over pictures without stale scene layers;
  relocated party HUD requires gameplay context. Verify actual name/ending
  screenshots on the target core before calling this regression fixed.

## Release gate - do not label as verified until run

1. Run CI, including the native Linux proxy build with warnings as errors, and
   all ROM-free tests (`test-som-native-town`, `test-som-mapgen`,
   `test-som-shadow-town`, `test-som-shadow-agents`,
   `test-som-manaplay`, `test-som-render-policy`, `test-som-mode-policy`).
2. On the user's own supported Turbo ROM, run `shadow_town_entry`,
   `manaplay_invite`, `manaplay_invite_after`, `manaplay_invite_rivalry`,
   `shadow_agents`, `mode_manaplay_load`, `character_creator_naming`, and
   campaign transitions. Run full suite before distributing. Previous 230/230 +
   57/57 from Dec 17 belong to the previous baseline, not this patch.
3. Live: walk into a shop,
   choose Shadows, finish one match (including journal and a vote), exit to
   the same location. Test separate Rivalry shortcut, Shop, Leave, and loading/abandoning each
   venue. Test naming screen and game over without overlay sprites. Confirm
   no controller-chord conflict, no extra reward, no vanished native villagers.
4. Back up `.srm` and save states before installation. Run a bridge-less play
   session and measure Link FPS field/combat; confirm Android control parity.
5. Package the required core and original project code only; no ROM, sprite
   pack extracted from a ROM, save file or playthrough checkpoint. Label test
   ROM hash, supported platforms, features/known limits, and rollback steps.

## Known work after the alpha candidate

- Native generated town: source tile adjacency, collision, initial residents and
  native transition are implemented; validate real town samples on target
  hardware. Nine captured native villagers is the current per-visit limit.
  Add linked house interiors, richer authored town layouts and public spatial
  evidence of visits after alpha. Unsupported ROM layouts or unsolved layouts
  must refuse entry rather than switch to a different interface.
- New social game rulesets (Impostor's Guild and Royal Court): not connected or
  presented as playable yet. Maintain separate lifecycle and original game
  mechanics; reuse participant/roster and private knowledge infrastructure.
- Class loops/caster reactions, per-hero AI commitment and cooperative skills,
  creator anatomy sockets and exhaustive motion checks, remaining live campaign
  checkpoints, Link performance and raids (disabled by default pending live
  validation). See SOM-ULTIMATE-ROADMAP and release checklist.

### Steam Link native Shadows verification

The `Secret of Mana combo build checks` workflow now also builds the ROM-free
ARM EABI5 Steam Link proxy from the same pinned Valve SDK as SkyLoft, with a
`som-ai-proxy-steamlink-arm` artifact containing the core, checksum and commit.
This is the proxy alone, not a full FlXtR release or ROM. The Linux diagnostic
artifact is not a Steam Link binary. Updating `main` does not replace the
already-installed core. Close the game, build using `scripts/build-som-ai-proxy.sh`
with the local ROM path if regenerating asset packs, and use the existing
`scripts/deploy-som-arm-performance.sh proxy` backed-up installation procedure
(see `SOM-ARM-DEPLOYMENT.md`). Verify the running core reports `NATIVE ONLY v2`,
and presents `Shadows Town` rather than the old board invitation. Enter through
a shopkeeper or Select+L. Confirm the native town, villagers, and exit to
the source map on-device before declaring the alpha feature tested.
