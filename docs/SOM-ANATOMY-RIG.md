# ManaRig: hero anatomy and head attachment

ManaRig is how a borrowed ROM head (the creator's "GAME n/39" hair) gets
onto the boy, the girl and the sprite. One code path does it everywhere:
gameplay, the creator turntable, the naming page, the debug preview and the
offline tool. It is in `src/som_anatomy.h` (rig), `src/som_heads.h` (head
rig, compose, cache, tiles) and `src/som_anatomy_rom.h` (ROM pictures).

## What was wrong (root causes, with evidence)

`tools/som_anatomy_tool.c --old` replays the previous rule on every picture
the ROM can show. That is 464 boy, 472 girl and 453 sprite pictures: 54 ordinary
pose codes plus 40 weapon codes × 8 weapons, three directions and the mirror,
covering idle, walk, run, attack, recovery, hit, knockdown, cast, jump,
technique and victory in all four views. Its findings are in
`build/som-anatomy/evidence.txt`.

1. **Three placement rules disagreed.**
   - The creator used a fixed neck row (12) plus the donor's chin.
   - Gameplay took the lowest skin pixel in a band, so a raised hand moved
     the head.
   - The boy's prepared frames anchored on the eyes and resampled the head
     0.75–1.25 independently in x and y.

   Measured against the eye-line socket, the gameplay rule was within one
   row for only 24.0% (boy), 31.2% (girl) and 28.8% (sprite) of pictures.
   Its head top relative to the eye line wandered over 40 rows; under
   ManaRig it is fixed per head.
2. **The facing byte was trusted over the picture.**
   - Actor `+0x10` lags during turns, and many animations draw the head
     another way than the script direction: 163 boy, 123 girl and 190 sprite
     pictures.
   - A side head was put on a front face, or a back head on a face, for those
     frames.
3. **Hair was lost or put on the face.**
   - 18.2% / 16.5% / 25.3% of the donor hair fell outside the hero's
     non-blank tiles and was never drawn. That is the "floating"/cut look.
   - 6.2% / 5.5% / 4.7% of it landed on the eyes or skin.
4. **Lying and upside-down pictures got upright hair.** Knockdowns, rolls and
   some techniques draw the hero turned:
   - boy: 68 pictures;
   - girl: 44 pictures;
   - sprite: 74 pictures.
5. **Mirrored shared tiles.** The girl's and the sprite's heads are often one
   tile drawn twice, flipped (64 girl and 69 sprite pictures, 16 boy). An
   asymmetric hairstyle written into that tile appeared on both halves.
6. **The head pass composed a torn picture.**
   - Before a frame runs, the WRAM OAM shadow (`ram+0x0800`) is the layout
     that run draws. The tiles for it only arrive at the run's NMI, so VRAM
     then still holds the previous frame's tiles. The old head pass composed
     those two and tore every pose change: in a party walk/swing run, 29 of
     58 rigged pictures were no ROM picture at all (a second body, split
     pieces).
   - `FLXTR_SOM_TIMING_PROBE=1` measures this against the screen. It
     composes each hero three ways and counts pixels that match the rendered
     frame. `oam_shown` (the shadow copied before the run) with VRAM after the
     run won 348 hero frames. The live shadow after the run (the next frame)
     and VRAM from before the run won none.
   - The head edits are therefore built lazily, on the core's first sprite
     tile lookup of the frame, after the upload (`som_heads_build`). Of 33
     rigged pictures, 32 are exactly ROM pictures; the one left was missing a
     piece the game hid.
   - The body armour painter already used that pair (`oam_shown` and VRAM
     after the run) and is correct. A first version of this fix
     (cf52613) used the previous shadow with the earlier VRAM. Those are
     consistent, but they are the previous frame, so heads lagged one frame.
7. **The preview and gameplay used different pixels.** The creator drew a
   matte with a template neck; gameplay drew live tiles.

## Checked poses (2026-12-25)

Measuring the picture's pixels put the neck at a hand or shoulder in leaning,
lying and overhead poses, and hair followed it. So every hero picture now has a
rig that was checked by eye, and the measurement is only the fallback:

1. an authored correction for one exact picture (`som_anatomy_overrides.txt`);
2. the checked pose, found by the hash of the trimmed picture (`som_rig_db.h`);
3. a picture cut by the screen edge: the rig of the whole picture it is an
   exact part of (`som_rig_play.h`);
4. measured, helped by the animation family;
5. measured from the pixels alone.

4 and 5 write `ANATOMY unknown picture` to the log, once per picture.

- `assets/som_rig/poses.txt`: 636 poses (212 of each hero), with view, skull,
  neck, turn of head and body, and corrections. Numbers only, no game art.
- `scripts/som-rig.py make`: poses.txt and the player's ROM -> `src/som_rig_db.h`
  (hashes and sockets of 2112 pictures). It fails when the ROM has a hero frame
  nobody checked, including frames only the story shows.
- Head and body turn separately (`turn`, `torso`): hair and headgear follow the
  skull, neck items the neck, clothes and class outfits the body.

One frame now and then the sprite table is half a picture ahead of the screen;
the picture before is then dressed at its old place, because that is what shows.

To correct a socket: `scripts/som-rig.py bench HERO [POSE ..]` (original,
measured rig, checked rig, long hair, braid, borrowed head with scarf,
silhouette), edit the line in poses.txt, then `make` and `check`.
`som-rig.py anims HERO [WEAPON ..]` draws whole animations. For a picture that
is logged as unknown, run with `FLXTR_SOM_RIG_LOG=FILE` and give FILE to
`som-rig.py logged`.

Checks: `som_look_tool check` compares hair with the eyes as drawn, and the neck
with head and clothes, over every animation. The scenarios `rig_watch_boy`,
`_girl` and `_sprite` do it in play (`look_watch_on`/`off`): eight weapons in
four directions, charged blows, sixteen classes, dodge and spells; each frame
must have a checked rig, show the dressed picture and leave none of the game's
own hair.

## The rig

`som_rig_measure` takes a 48×48 picture of palette indexes (the pieces'
bounding box, the first OAM entry on top) and returns a `SomFrameRig`:

- the view: back, front, right or left, decided by the eyes it sees (two
  clusters means front, one means side, by its place against the hair
  centre). The facing byte is only a hint for pictures without eyes.
- crown, eye line, skull socket, chin and neck socket;
- ground (the foot row, independent of the head), pelvis, shoulders, hands;
- skull half-width, head, body and shoulder sizes, and the opaque and hair
  boxes;
- `orient`: 0 upright, 1/3 lying, 2 upside down. A turned picture is turned
  upright, measured and composed there, then the edit and the landmarks are
  turned back.

Pixel classes are per hero (`som_rig_class`), measured from the ROM:

- **boy:** 1 outline, 2–4 hair, 5–7 skin, 8–A headband, F eyes.
- **girl:** 2–4 hair (7 also hair light), 8–9 bow, 6–7 skin.
- **sprite:** 3/4/8/9 hair, 2 hair outline, C–F puffs (F is an eye only next
  to skin).

`som_body_templates` hold the measured native proportions. They are used
only when a picture has no eyes (back views).

| body | crown→eye | eye→chin | height | shoulders |
|---|---|---|---|---|
| native-boy | 11 | 3 | 31 | 16 |
| native-girl | 12 | 3 | 30 | 16 |
| native-sprite | 10 | 4 | 23 | 18 |

The tool exits 1 if the ROM's standing pictures drift from this table.

## Heads

`som_head_rig_measure` rigs each of the 39 pack heads once, at load. Each
view gets a crown, eye line (the pack's own eye bytes), skull socket and
hair box. A head with no hairstyle mask is refused.

Placement is socket to socket, in whole pixels:

```
head_origin = body.skull_socket − head.skull_socket(view)
```

The left view uses the right view's pixels and socket, mirrored.

`som_head_compose` builds one `SomHairEdit` (a 64×64 box, margin 8):

- the hero's own hair, extras and hair-outline pixels are removed down to the
  chin;
- the scalp inside the skull half-ellipse is refilled with his own skin;
- the donor's hair roles are drawn in his hair palette indexes 2–4;
- the face guard keeps donor fringe off his eyes and face skin. It counts what
  it kept (`kept_face`), which gives the fit grade: good ≤10%, rough ≤25%,
  poor above.

## How a frame is drawn (`som_heads_prepare`)

For each hero in the frame:

1. On the core's first sprite tile lookup of the frame (after the NMI
   upload), compose his picture from `oam_shown` and the live VRAM.
2. Call `som_head_dress`, which looks the result up in a 32-way per-hero
   cache. The key covers the picture's fingerprint, hint, head id, rig
   revision, override and palette. On a miss it measures and composes.
3. `som_heads_edit_tiles` writes the edit into his own tiles (the core's OBJ
   lookup).
   - A tile the frame draws twice only takes mirror-safe pixels.
   - Pixels outside his tiles, and asymmetric pixels on shared tiles, are
     painted by the proxy at the same box, under anything in front of him.
4. Gameplay collision, hurtboxes, the camera and the ground row are never
   touched.

The creator (`som_creator_preview_make`) builds the same picture from the
ROM (`som_rig_standing`) and dresses it with the same call:

- a turntable of front, right, back and left (72 frames each);
- the fit grade over all four views is shown under the hero;
- the naming page puts the front edit's hair on the core's naming sprite,
  aligned by the matte's box.

## Authored corrections

`/home/apps/retroarch/cores/experimental/som_anatomy_overrides.txt` is
optional and is read once at load. Each line is `who fingerprint dx dy`
(who 0/1/2, fingerprint hex, as printed by the debug log and in
`rig.json`), with `#` comments. It moves that picture's socket and marks its
rig `authored`. No corrections are needed today: the file does not exist.

## Tools and checks

```sh
make test-som-anatomy test-som-creator          # unit tests (rotation included)
python3 tools/som_anatomy_sheets.py ROM som_heads.bin build/som-anatomy --old --scale 2
```

The sheets script writes to `build/` (ignored by Git). The output is
ROM-derived, so never commit or ship it.

| file | contents |
|---|---|
| `rig-HERO.png` | Every picture with its rig. Top bar: script direction. Second bar: drawn view (back blue, front green, right red, left yellow). White dots: turned. Magenta: skull socket. Cyan: neck. Plus the landmarks. |
| `heads-HERO-KK.png` | Head KK on every picture of the hero. |
| `standing.png` | All heads × heroes × four views. |
| `old-new-HERO.png` | The previous rule beside ManaRig. |
| `rig.json` | Every picture's landmarks, families and fingerprint. |
| `evidence.txt` | The numbers quoted above, plus the cost of `som_head_dress`. |

`som_anatomy_tool --match DIR` checks that pictures rigged in play are ROM
pictures. Fill DIR from a run with `FLXTR_SOM_ANATOMY_DUMP=DIR`. For each
mismatch it writes the play/ROM pair as `match-*.ppm`.

Real-ROM scenario: `tools/som_headless/scenarios/anatomy_party.txt`. The
whole party wears heads (boy 81, girl A7, sprite A1) and walks four ways,
swings and stands, with shots and dumps. The log must show every hero
dressed.

Runtime switches:

- `FLXTR_SOM_ANATOMY_DEBUG=1`:
  - one log line per new picture (view, eyes, turn, sockets, cache);
  - rig markers drawn on the heroes;
  - a perf line every 300 frames.
- `FLXTR_SOM_LOOK_CROP=1`: saves each painted hero, heads included, every 10
  frames.

## Performance

`som_head_dress` on x86 (`-O2`, from `evidence.txt`):

- a miss (rig + compose) averages 45 µs, 114 µs at worst;
- a hit costs 2.7 µs.

In the party scenario 6.6% of lookups missed with 32 ways (7.5% with 8).
The misses are mostly pictures seen for the first time. Nothing is allocated or read from
disk per frame: the caches and edits are static, and the heads and
overrides load once.

**Not yet measured on the Steam Link.** Expect about 10–15× x86 there: about
0.04 ms per hero on a hit and about 0.7 ms on a miss, so a frame where all
three heroes miss at once could cost about 2 ms. Measure with the headless
`bench` on the Link only while the game is not running there.

Checked poses, 2026-12-25, `look_bench` on x86 against main: whole party dressed
55.9 against about 53 µs a frame, plain party 30.9 against 27.5 µs, slowest
single frame about 0.64 against 0.34–0.47 ms. **Not measured on the Steam Link.**

## Limits

- All 39 ROM heads are hair overlays on the three native bodies. There are no
  custom compact, tall, broad or slender bodies or whole heads, so no body
  profile is stored. The head is already saved by its ROM id in the creator
  look, and that id is its stable asset id.
- All 39 heads grade *good* on all three bodies. The *rough* and *poor*
  labels are implemented but nothing triggers them today.
- Own-hair styles of all three heroes hang from the checked head. The boy's
  prepared frames (`som_hair_bald.bin`) are still loaded, but no longer drawn.
- Hair is drawn in his own tiles and painted beside them. It cannot pass
  behind a shoulder or a weapon the game draws in the same tile.
