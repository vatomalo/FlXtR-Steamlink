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

## Bodies, clothes, outfits, townsfolk

Builds and proportions (`src/som_body_shape.h`) add or take whole rows and
columns, never scale; feet, face and collisions stay. Garments (`cloth`,
`trim`, `rise`, `drop`, `skirt` in a pack) are made from the body's own
pictures, so they follow every move.

Outfits (`src/som_wardrobe.h`): the Clothes page's first row says when the
clothes are worn: always, town, combat, arena, night (Night Work, the town
game), court, wilds. An occasion without its own outfit wears the usual one.

Townsfolk (`src/som_npc_look.h`) get hair, clothes and a few pieces from who
they are; nothing is saved. `FLXTR_SOM_NPC_LOOKS=0` turns it off.

## Sides

Sides are the character's own: *left* is his left hand's side. A sided item is
drawn once, worn on the left, with its own art for all four views. Worn on the
right it is that drawing in a mirror with the two profiles exchanged, so it
stays on the same eye, ear or shoulder whichever way he turns. Items without
sides are mirrored only if their pack says `mirror safe`; otherwise a missing
view is not drawn, and the creator says so.

An item for one side hangs on that side or is not drawn: a hidden far ear or
eye never lends its ring or patch to the near one. `covers eye` (eyepatch,
veil) also paints out any eye white that a crouch or tumble moves from under it.

## Heads

A head has four views of its own (back, front, right, left), each with where
it came from: the ROM, a mirrored profile (only when both sides are the same),
completed by hand in the pack, or a stand-in. The ROM draws one profile, so
the twelve heads whose sides were in doubt were looked at one by one:

| Heads | Finding | Now |
|---|---|---|
| 80 8d 9a a7 e4 | the same on both sides | mirrored profile is right |
| 90 | same, only the back's cap tip leans | back view turned |
| a8 cf | left profile wrong | left view completed by hand |
| a4 b1 b2 | hair covers his right eye | right view: stand-in under `fringe.veil` right |
| b4 | hair covers his left eye | left view: stand-in under `fringe.veil` left |

Of 156 views 113 are the game's, 36 mirrored, 3 completed, 4 stand-ins, none
missing. A stand-in is named in the log and in the creator, with the view.

    head KIND both|onesided [covers left|right] [FRINGE left|right]
    headview KIND VIEW [from VIEW [flip]] [at X Y]
    |rows                 # o hHg kKS w, 0-7 the head's extra colours, . keep, _ clear

The core makes the heads from the ROM in play (`src/som_head_gen.h`, 5.5 ms on
a PC), byte for byte what `tools/som_head_pack.py` writes, so phones and PCs
have them. A `som_heads.bin`, if there is one, is used instead.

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

The most exact line wins: picture, then animation, direction, body. Families:
idle walk run attack technique hit knockdown cast jump dodge victory scene.
In play the family comes from the address of the game's animation script
(`src/som_anim_id.h`); an address in no script is *unknown* and takes no family
fix. The command `look_family` prints what was found.
`FLXTR_SOM_LOOK_DEBUG=1` (or the command `look_debug`) shows the sockets
(magenta: his left, cyan: his right), the box, the view and trouble.

## Saving

`<save folder>/OWNER.look` beside the progress record, and a `LOOK` section in
save states. The old three-byte `look1` lines are still written, and read when
there is no look file, so older saves and older cores keep working. Files are
written whole beside the old one and exchanged in one step (`som_data_put`).

## Work loop

    scripts/som-workflow.py quick       after an edit (about a minute)
    scripts/som-workflow.py full        before a commit: every scenario, and the Linux, Steam Link and Android cores
    scripts/som-workflow.py sheets      contact sheets of every item and body build, as PNG
    scripts/som-workflow.py template boy    pictures to draw over, with their sockets

Logs and pictures go to `build/som-workflow/`; the pictures hold ROM art, so
they stay there. Nothing is pushed or installed.

## Drawing an item

Make a template, draw on a transparent layer of the same size over each view,
export only that layer as PNG, then:

    tools/som_look_import.py --header --id my.crown --name Crown --slot head --socket crown \
        --template build/som-workflow/template-boy.txt --front f.png --right r.png --left l.png --none back > my.look

Put `my.look` into `som_looks/`. The creator says which views nobody drew.

## Tests

    make test-som-look test-som-creator test-som-anatomy
    scripts/som-rig.py check            every checked pose against the ROM
    build/look tool: gcc -O2 -std=c99 tools/som_look_tool.c -lm; ./a.out ROM check | sheet OUT | bench
    suite.py look_parity look_heads_rom look_family look_palettes look_moves look_state look_file creator_touch look_bench
             rig_watch_boy rig_watch_girl rig_watch_sprite

`look_parity` compares the creator's drawing of a picture with the game's
screen, pixel for pixel; one different pixel fails. `check` dresses all 1139 ROM
pictures of the three heroes with every item on every side.

Cost, whole party dressed (three game heads, seven items and six colours each;
Steam Link, headless, 2026-12-25): about 1.1 ms a frame more than a plain party.

## Not done

- Generals, enemies and story characters do not wear looks: only the 17 kinds
  of ordinary townsfolk do. Villagers working for the living world (drawn by
  the proxy from a frame pack) show the game's own colours meanwhile.
- The weapon does not move with a wider or taller body (1-2 px). Head size
  cannot be changed, and noses are not drawn.
- Heads a4, b1, b2 and b4 have no drawn picture of the side the hair covers.
- Android speed is not measured.
