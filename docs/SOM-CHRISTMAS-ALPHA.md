# SOM Ultimate - Christmas alpha candidate

Baseline: main `0829143` (2026-12-19). Scope: limited, experimental alpha,
not a claim of production 1.0. Keep the current known-good build available.

## Changes in this candidate

- Separate Shadows (hidden-role deduction) and Shadow Rivalry (two agents).
- Generated Shadows venue with actual resident/companion seats, real role AI,
  local movement, town discussion, voting, journal, and safe return.
- Shop fallback uses the immediately preceding captured peaceful roster, not
  generated people, when there are insufficient residents inside the shop.
- Retain the legacy in-town game behind its explicit opt-in and diagnostic.
- Entry/exit use existing mode policy. No campaign rewards or native map writes.
- Pass native naming/transition/game-over pictures without stale scene layers;
  relocated party HUD requires gameplay context. Verify actual name/ending
  screenshots on the target core before calling this regression fixed.

## Release gate - do not label as verified until run

1. Run CI, including the native Linux proxy build with warnings as errors, and
   all ROM-free tests (`test-som-shadow-town`, `test-som-shadow-agents`,
   `test-som-manaplay`, `test-som-render-policy`, `test-som-mode-policy`).
2. On the user's own supported Turbo ROM, run `shadow_town_entry`,
   `manaplay_invite`, `manaplay_invite_after`, `manaplay_invite_rivalry`,
   `shadow_agents`, `mode_manaplay_load`, `character_creator_naming`, and
   campaign transitions. Run full suite before merging. Previous 230/230 +
   57/57 from Dec 17 belong to the previous baseline, not this patch.
3. Live: talk to a crowded-town villager, walk into a shop from that town,
   choose Shadows, finish one match (including journal and a vote), exit to
   the same location. Test Rivalry, Shop, Leave, and loading/abandoning each
   venue. Test naming screen and game over without overlay sprites. Confirm
   no controller-chord conflict, no extra reward, no vanished native villagers.
4. Back up `.srm` and save states before installation. Run a bridge-less play
   session and measure Link FPS field/combat; confirm Android control parity.
5. Package the required core and original project code only; no ROM, sprite
   pack extracted from a ROM, save file or playthrough checkpoint. Label test
   ROM hash, supported platforms, features/known limits, and rollback steps.

## Known work after the alpha candidate

- Native generated-town implementation: layout learned from source terrain,
  native objects/house interiors, scenery, public spatial evidence of visits.
  The current original grid venue is not that native town clone.
- New social game rulesets (Impostor's Guild and Royal Court): not connected or
  presented as playable yet. Maintain separate lifecycle and original game
  mechanics; reuse participant/roster and private knowledge infrastructure.
- Class loops/caster reactions, per-hero AI commitment and cooperative skills,
  creator anatomy sockets and exhaustive motion checks, remaining live campaign
  checkpoints, Link performance and raids (disabled by default pending live
  validation). See SOM-ULTIMATE-ROADMAP and release checklist.
