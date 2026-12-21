# SOM Ultimate - Christmas alpha candidate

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
3. Live: talk to a crowded-town villager, walk into a shop from that town,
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
the town torches or Select+L. Confirm the native town, villagers, and exit to
the source map on-device before declaring the alpha feature tested.
