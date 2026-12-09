# Secret of Mana sprite anatomy and attachment

## Asset and rendering audit

`tools/som_hero_gfx.py` decodes ROM frame descriptors, 4-tile SNES pieces,
OAM placement and flips, VRAM pixels, and palettes. The extracted
`som_heads.bin` assets are 16x16 head-row views from 39 ROM people. They are
hair-role overlays, not standalone replacement heads or bodies. Gameplay
edits only pixels inside native OAM tiles, so it cannot change stature, add
pixels outside the native silhouette, or split rear/front hair and equipment
into independent layers. Collision, hurtboxes, ground positioning and camera
tracking remain native-game owned.

The old preview used a fixed eye row; gameplay used remembered eye-white
offsets. Some heads have no side eye landmark and Sprite rear poses often
have no eye whites. The different rules could disagree and reuse stale
offsets. ROM extraction finds 218 boy, 217 girl and 210 Sprite layouts, with
73, 73 and 74 opaque width/height variants. Boy and Girl stand about 28
pixels tall while Sprite is about 20. These are distinct native proportions.

## Current implementation

`src/som_anatomy.h` now defines stable body IDs, facing and animation-family
types, provisional body templates, coordinate transforms, frame-override
storage, and the common socket-attachment equation. Creator and gameplay call
the same attachment helper. Gameplay reads the actor facing byte (`+0x10`)
and seeks palette-classified skin pixels within a bounded face/neck region;
head landmarks are measured from role-labelled pixels. Those points are
**inferred**, not manually authored. If no body pixels match, a provisional
body template is used. `SomRigSource` distinguishes template, inferred, and
authored data. No current frame has authored source status.

Set `FLXTR_SOM_ANATOMY_DEBUG=1` for logs containing body/head IDs, the actor
animation byte, facing, socket coordinates, and whether the body point came
from raster inference or template fallback. The creator labels selected ROM
heads “HAIR ONLY - NATIVE FACE”. This warns that the current content is a hair
overlay, not a full head/body compatibility guarantee.

The creator naming matte and live OAM frame use different source images, so
sharing the attachment equation alone does not prove pixel-identical preview
and gameplay. Native tile priority is preserved by the core; there are no
authored masks for hair behind/in front of shoulders, raised arms, weapons,
or accessories.

## Regression assets

Run the ROM-derived extractor:

```sh
python3 tools/som_anatomy_regression.py build/ref/turbo.smc --out build/som-anatomy/contacts
```

It creates standing-pose contact sheets for all 39 heads, three native bodies
and four facings, plus measured bounds and socket candidates in
`anatomy.json`. This is exhaustive for those **standing head/body/facing
pairs only**; it is not animation-sequence coverage. The real-ROM scenario
`tools/som_headless/scenarios/hair_styles.txt` can capture front, side and rear
gameplay views. The harness copies its save state into a temporary device
directory and does not write to the installed save.

Current automated tests cover attachment arithmetic, mirroring, provisional
body-profile distinction, bounded semantic-pixel scanning, measured head
roles, and creator input. They do not validate every animation or transition.

## Steam Link draw measurement

On the actual Steam Link ARM core, a 1,200-frame headless run used the same
copied state and idle scenario for clean `main` and this change. Clean `main`
reported 5.470 ms/frame summed across its instrumented video draw stages.
ManaRig reported 5.046 ms/frame for that same stage sum; total proxy draw
callback latency was p50 3.755 ms, p95 12.417 ms, p99 16.878 ms, maximum
27.382 ms, with 13/1,200 callbacks above 16.67 ms. This is not full-game FPS
or isolated anatomy cost. The scenario is not a three-custom-character
combat stress test. No cache hit rate, allocations, texture uploads, or peak
memory were measured.

## Coverage and limitations

All 39 ROM heads are presently supported only as hair overlays on the three
native bodies. No custom compact/tall/broad/slender body assets or standalone
heads exist in this source pack. Per-frame authored sockets: **0%**. Authored
head occlusion masks: **0%**. Animation-family correction data is not
populated. No interactive calibration overlay, metadata round-trip editor,
compatibility classifier, or full animation/transition matrix is implemented.
Save data needs no body-profile migration because body-profile choices are
not currently persisted.

Therefore no pair is advertised as a fully calibrated modular
head-and-body combination. Do not add a custom asset or label it fully
supported until its stable IDs, per-frame sockets, occlusion data, sequence
captures and actual gameplay checks are authored and validated. This change
is socket-path groundwork; the requested definitive ManaRig remains
incomplete.
