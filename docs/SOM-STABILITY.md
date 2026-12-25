# Stable frames: one snapshot, and a ledger of what became of it

Written 2026-12-25 after three reports: customised heroes going back to their
original look for a moment, the screen flickering, a low frame rate.

## The frame

`src/som_frame.h` takes one snapshot per frame; everything that dresses a hero
or a villager reads it and nothing else:

| when | what |
| --- | --- |
| `som_frame_begin`, before the core runs | who is there, facing, colours, pose number, weapon, animation |
| `som_frame_capture`, at the first sprite tile the core draws | the sprite table and the light the picture is **really** drawn with (`retro_flxtr_ppu`) |
| `som_frame_hero`, first asked | the composed picture of a hero and its pose, once per frame for all stages |

What was wrong before:

- The sprite table was read from the game's shadow copy. The game does not send
  it on every frame ("torn frames" in the ledger). On those frames the pose
  was unknown, was searched for among all pictures, and in the end the
  *previous* picture was dressed at its *previous* place.
- "May I dress him" came from the fade register, which is a frame ahead, and
  only full light counted. Every fade (doors, START, sleep) showed bare heroes.
- During a fade the whole picture was handed on raw: camera, panels, lamps and
  clothes went for its length, the first frame of it still at full light.
- Text-engine scratch values looked like a yes/no prompt for one frame when an
  item or spell name opened: the HUD blinked.
- The 512x448 zoom was switched off in the middle of a shot when the budget
  changed, and the budget was measured on the title screen as well.

What is painted on a dimmed picture is dimmed with it (`som_dim_after`).

## The ledger

`src/som_frame_ledger.h` counts, always, for every frame a customised hero is
on the screen, which stage dressed him or why not. The first cases are logged
as `[som-ai] LEDGER ...`. Command `ledger` prints the totals, `ledger_reset`
clears them, `FLXTR_SOM_LEDGER_TRACE=1` prints the state behind each frame.
"look generation" goes up only when a look really changes: a reversion with the
same generation is a drawing fault, not lost data.

## Watching consecutive pictures

The headless harness has `watch NAME` ... `watch-end [PX]`: every picture is
compared with the two before it. It fails on pixels that change for one picture
and change back, on black pictures and on size changes. A picture that only
moved and came back (hit shake, pans) is counted apart. Scenarios:
`stable_door`, `stable_pause`, `stable_fight`.

Not faults: the camera's shake and the Turbo ROM's own 2-pixel shake on a hit.

## Profiles

`FLXTR_SOM_PROFILE=automatic|performance|balanced|quality`, or the command
`profile NAME`. They turn down decoration only (512x448 zoom, after-images, the
finest effect steps): never looks, light, moves or rules.

## Timing

`FLXTR_SOM_PERF=1` (docs/SOM-ARM-PERFORMANCE-BASELINE.md) also splits the
drawing: tiles, rig, text, people, clothes, effects, light, camera, hud, each
with mean, P95 and P99. `prof N` in the harness samples a run every
millisecond; `tools/som_headless/profile.py` names the functions.
