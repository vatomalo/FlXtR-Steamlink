# Secret of Mana sprite anatomy and attachment

## What the current pipeline actually does

`tools/som_hero_gfx.py` decodes ROM frame descriptors and the 4-tile SNES
pieces. OAM supplies per-piece positions and flips, VRAM supplies the live
planar pixels, and the core draws the resulting OBJ tiles at native resolution.
The game heads in `som_heads.bin` are 16x16 views extracted from the top row of
standing human sprites by `tools/som_head_pack.py`. They are not complete
replaceable body sprites.

The live feature currently replaces pixels in the native character's body
tiles. It only paints the incoming head's hair mask, keeps the original face,
and clips changes to tiles that the native character already draws. This means
it cannot add a wider head outside the native OAM footprint, and it cannot
change the native character's height or body proportions. The native bodies
and their animation, ground position, collision, and camera remain game-owned.
This is an important boundary: the current creator is a hair/skin editor, not
a full modular head-and-body character builder.

The old creator preview aligned heads to a fixed eye row and horizontal centre.
The old gameplay path found a candidate head tile by counting hair colours,
then carried per-direction eye offsets forward when the eye pixels vanished.
`som_hair_view` inferred facing from eye-white pixels, while seven source heads
have no side-view eye landmark. The Sprite's rear frames also do not reliably
contain those eye whites. The offline compiler additionally resampled head
width and height independently to fit the current hair silhouette. These are
separate coordinate and inference rules, so a preview could disagree with a
live pose and a missing eye could reuse a stale offset.

## ROM measurements

The ROM-derived animation walk contains 218 distinct boy layouts, 217 girl
layouts, and 210 Sprite layouts. Across all three, opaque frame bounds have
73, 73, and 74 different width/height combinations respectively. Standing
front/rear frames are about 28 pixels tall for the boy and girl and 20 pixels
for the Sprite; their frame widths and visible head silhouettes also differ.
Those measurements rule out a shared top-of-box attachment or global scaling.

Run the regression extractor on the locally supplied ROM:

```sh
python3 tools/som_anatomy_regression.py build/ref/turbo.smc --out build/som-anatomy/contacts
```

It writes one native-pixel contact sheet for each body, covering all 39 ROM
heads in four facings, plus `anatomy.json` with the measured standing bounds
and semantic socket candidates. `tools/som_headless/scenarios/hair_styles.txt`
is the real gameplay renderer check; it captures front, side, and rear frames.
The headless run uses a compatible user-provided save state and never writes
back to the installed game save.

## Shared rig primitives now in use

`src/som_anatomy.h` defines stable body IDs, directions, animation families,
native body landmarks, frame overrides, mirror/scale coordinate transforms,
and the neck-socket attachment equation. Both `som_creator_draw_head` and the
live tile compositor use `som_anatomy_attach`. The live path now uses the
actor's authored facing byte (`+0x10`) instead of guessing Sprite direction
from eye whites. For visible facings, gameplay locates the lowest semantic
skin pixels in the bounded face/neck band and attaches the head's semantic
skin landmark to that point. The old pre-baked eye-aligned borrowed-head path
is bypassed so it cannot override the shared live socket transform. The
creator preview uses the actual naming-sprite matte to locate its center and
head band before applying the same transform.

The head/skin scan is bounded to the existing head tiles and does not read
files or allocate textures in the frame loop. It reuses the existing tile
replacement buffers. Ground position, collision, combat reach, and camera
tracking are untouched.

## Calibration data and remaining work

The anatomy structs are the stable interface for asset-authored measurements.
`SomRigOverrides` supports per-family and per-direction frame corrections;
currently the source ROM has not been manually calibrated into a complete
override table. The `SomBodyRig` standing templates are starting profiles,
not a claim that every animation socket has been hand-verified. `SomHeadRig`
defines directional neck/chin/face/hair landmarks and occlusion metadata, but
the ROM head pack does not yet serialize that full metadata. The test sheet is
a contact sheet for static standing body/head pairs; it is not exhaustive
animation certification.

The native characters are currently the only body assets. Compact, tall,
broad, slender, small, and custom proportions need authored body assets and
their own stable IDs before they can be offered safely. Splitting rear hair,
front hair, equipment, and body pixels also requires authored masks; the
existing ROM heads are hair-role overlays and must not be treated as complete
head sprites. Creator incompatibility warnings, save migration for custom body
IDs, preview/game parity checks for every animation family, and performance
measurements on the Steam Link still need to be completed before this feature
can be called a finished modular anatomy system.
