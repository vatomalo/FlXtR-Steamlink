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
| Built-in pack (compiled from `assets/characters`) | `assets/som_looks/base.look` |

## Creator

Pages: Body, Face, Hair, Eyes, Details, Colours, Identity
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

Hats press the hair down (`src/som_hat_fit.h`). `tuck N` in a pack takes the
hair away from N rows over the eyes upward, sloping beside the head; `tuck all`
is a hood, with all hair inside. It works on the hero's own hair, borrowed
heads, worn hair pieces, body shapes, clones and townsfolk alike.
`som_look_tool ROM hats LOOK.txt OUT.ppm HEADS` draws every head piece on a look.

Outfits (`src/som_wardrobe.h`): the equip menu's FOR row says when the clothes
are worn: always, town, combat, arena, night (Night Work, the town game),
court, wilds. An occasion without its own outfit wears the usual one.

## Found gear

The creator makes the person: body, face, hair, eyes, marks. It dresses nobody.
Head, face, neck, shoulder, back, body, waist, hands, legs and feet are found in
the game (`src/som_found_gear.h` the rules, `src/som_gear_play.h` the play) and
put on in the equip menu: START, Equip, down past the weapons. Left and Right
go through what is found for the slot, Y puts a one-sided piece on the other
side, X is the next hero. A piece is on one hero at a time, for
all occasions; what the others wear is not offered (a save from before keeps it
on the first who wears it, the rest is back in the bag).

EQUIP in the ring opens this page too (2026-12-26). HELMET, ARMOR and RING on it are
the game's own bag (7E:CC24, CC30, CC3C; wearer in the top two bits) and its own
stats, worked out by the game's rules (`src/som_worn.h`); names come from the
player's ROM. Y twice throws a worn piece away. The game's own screen is still
there for tests (`gear_ring_0`); `gear_check` compares our numbers with it.

Gear counts (`src/som_gear_load.h`, 2026-12-26). Every piece is `made` of one of
17 materials (`assets/characters/materials.json`); the material, how much of the
body its slot covers and its rank give its numbers, none are written by hand:

| Menu | What it does |
|---|---|
| Guard | off blows, 25 in 100 at most |
| Ward | off spells, 25 in 100 at most |
| Load | over what the class carries the arm slows, to -20; dressed lightly: +6 |
| Din | how far guards hear steps in Night Work, 60 to 150 in 100 |

A Swordsman carries full plate, a Ninja in it is 20 in 100 slower and loud.
Nothing found worn: everything as before. It takes HP back after the blow, so a
blow that kills still kills. Not yet: value, repair, crafting, weapons as items,
what townsfolk and generals wear counting for them.

| From | Chance | Mostly |
|---|---|---|
| a monster a hero killed | 6 in 100, and always after 30 without | common |
| a chest | 1 in 2, each chest once | common, fine |
| an encounter general | always | fine, rare |
| a boss | always | rare, legendary |
| the arena: every third wave, the last, every boss | always | fine |

Nothing is found twice. The other worlds (expeditions, the town games) give none.
What is worn over the class's own headgear or outfit takes its place.

Found gear is written after the looks in `OWNER.look` and in save states
(`found N`, `own ID ..`, `end`). A file without it is from before: everything
worn in it counts as found. A preset brings face, hair and body, never clothes.
A new game starts with nothing.

A pack gives a piece `rank 1` to `rank 4` (common, fine, rare, legendary; 1 when
left out) and `about TEXT` (32 letters, shown in the menu). The built-in pieces
are in `assets/som_looks/base.look` and `shinobi.look`: original drawings and
names, nothing taken from anybody's story.

Commands for tests: `gear_find_SOURCE` (kill, chest, general, boss, arena),
`gear_due`, `gear_give_ID`, `gear_all`, `gear_none`, `gear_list`.

Everybody who is not a hero: [SOM-CHARACTERS.md](SOM-CHARACTERS.md).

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

### Which heads are offered

Judged by eye on all three heroes from four sides (`som_creator_head_worth`):
19 are hairstyles, 14 are hats, helmets or an elder's fringe (offered, never
drawn by lot), 6 are horns, wings or bald crowns that fall apart without their
own face (9A AA AB BF CA E9: not offered; a save that wears one keeps it).
RANDOM takes at most one extra piece of hair, and no beard for the girl and the
sprite. Under a borrowed hairstyle the boy's headband stays on the forehead only,
the back of the neck is hair, and the skull ends where the face ends.
Known: the sprite's own hair hides the arms in some pictures; with short hair a
hand can float there.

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
