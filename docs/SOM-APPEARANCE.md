# SOM Ultimate: character appearance

One `SomAppearance` per hero (`src/som_appearance.h`) says how he looks. Play,
the creator, the naming page, clones, the dodge trail and the moves the core
draws itself all read that one copy and draw it with the same functions.

| Part | File |
|---|---|
| Component, text form, colour ramps, undo | `src/som_appearance.h` |
| Asset packs, mirror policy, calibration | `src/som_look_asset.h` |
| Sockets, layers, recolouring, cache | `src/som_look_comp.h` |
| Loading, palettes, saving | `src/som_look_state.h` |
| Drawing in play, clones, developer overlay | `src/som_look_play.h` |
| Creator preview, presets, calibration, commands | `src/som_look_preview.h` |
| Creator panel and input | `src/som_creator.h` |
| Built-in pack (source of `src/som_look_base.h`) | `assets/som_looks/base.look` |

## Creator

Pages: Body, Face, Hair, Eyes, Details, Clothes, Gear, Colours, Identity
(first class), Presets, Preview.

| Control | Does |
|---|---|
| L / R | page |
| Up / Down, Left / Right | row, value (hold to repeat) |
| Y | colour sliders (H, S, V), or runs the row |
| X | turns the preview |
| Select | random choices for this page |
| L2 / R2 | undo / redo |
| B or Start / A | accept / cancel |

Mouse and touch: tap the page bar's halves, a row's value (left half back,
right end forward), a slider, the preview (turns), CANCEL and ACCEPT.

The Preview page plays the ROM's own moves with any weapon, and steps frames.
Presets, exports and imports are text files in the data folder's `som_looks/`
(`preset-N.txt`, `export-NAME.txt`, `import.txt`).

## Sides

Sides are the character's own: *left* is his left hand's side. A sided item is
drawn once, worn on the left, with its own art for all four views. Worn on the
right it is that drawing in a mirror with the two profiles exchanged, so it
stays on the same eye, ear or shoulder whichever way he turns. Items without
sides are mirrored only if their pack says `mirror safe`; otherwise a missing
view is not drawn, and the creator says so.

Twelve of the game's 39 heads differ from side to side but have one drawn
profile. They are listed as `head KIND onesided` in the pack, flagged in the
creator, and may name a fringe that keeps the covered eye covered.

## Packs

Any `NAME.look` in the data folder's `som_looks/` is loaded after the built-in
pack; no compiling. Bad lines are refused one by one and logged.

    som-look-pack 1 my pack
    asset my.eyepatch            # unique id: a-z 0-9 . -
    name Eyepatch
    slot face                    # fringe rear ornament head face brows beard mark scar ear neck shoulder cloak waist
    sided                        # drawn as worn on the left
    colour 303038                # default main colour; accent RRGGBB for the second
    bodies boy girl sprite       # who can wear it (default all)
    view front eye -2 -1         # VIEW SOCKET DX DY [z N] [behind] [spare-skin] [spare-hair] [sway] [body NAME]
    |ooo
    |omo
    view right none              # nothing to see from here
    end

Art letters: `o x` outline, `d m l` main colour dark to light, `D M L` accent,
`H h g` hair, `k K S` skin, `w` white, `r` red, `.` nothing.

An item from a pack that is gone stays in the save and is not drawn.

## Calibration

Creator, Preview page, ADJUST: the d-pad moves the item in the shown direction,
or (X) in this one picture. It is saved as `som_looks/calibration.fix`:

    fix ID WHO VIEW FAMILY|PICTURE|* DX DY [Z] [hide]

The most exact line wins: picture, then animation, direction, body.
`FLXTR_SOM_LOOK_DEBUG=1` (or the command `look_debug`) shows the sockets
(magenta: his left, cyan: his right), the box, the view and trouble.

## Saving

`<save folder>/OWNER.look` beside the progress record, and a `LOOK` section in
save states. The old three-byte `look1` lines are still written, and read when
there is no look file, so older saves and older cores keep working.

## Tests

    make test-som-look test-som-creator test-som-anatomy
    build/look tool: gcc -O2 -std=c99 tools/som_look_tool.c -lm; ./a.out ROM check | sheet OUT | bench
    suite.py look_parity look_palettes look_moves look_state look_file creator_touch look_bench

`look_parity` compares the creator's drawing of a picture with the game's
screen, pixel for pixel; one different pixel fails. `check` dresses all 896 ROM
pictures of the three heroes with every item on every side.

Cost, whole party dressed (three game heads, seven items and six colours each;
Steam Link, headless, 2026-12-25): about 1.1 ms a frame more than a plain party.

## Not done

- Townsfolk, generals and other enemies do not wear looks: they are other
  sprites, which have no measured body yet. So no faction, job, disguise or
  scar outfits in the Living World.
- Animation families are not known during play, so a `family:` fix has no
  effect there; direction and picture fixes do.
- The game heads need `som_heads.bin`, made from the ROM and not shipped:
  without it (Android, Windows) the own hairstyles and all items remain.
- Android speed is not measured.
