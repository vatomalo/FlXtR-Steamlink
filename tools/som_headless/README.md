# Headless regression harness (real ROM, no person needed)

- `som_harness.c`: a minimal libretro host. Loads a core (normally the AI proxy), a ROM and
  a start file (save state, or `.srm` battery SRAM), runs a scenario script and exits 0 / 1
  (an `expect` failed) / 2 (setup error). Commands are listed at the top of the file.
- `run.py`: builds a private proxy copy whose writable paths point into a throw-away run
  folder (the player's settings, saves and the live game's `/tmp` command files are never
  touched), runs a scenario on the Steam Link (`--host`) or locally, checks
  `#! expect-log` / `#! expect-no-log` lines, fetches screenshots as PNG into
  `build/som-headless/` (ignored by Git) and deletes the run folder. Timeout: exit 3.
- `scenarios/`: title Start, field load + save-state round trip, dodge, clones, no free XP,
  the game's own cartwheel (`miss_cartwheel`: E1E5 poke only; `cartwheel`: monk A via the proxy),
  Iron Fist (`monk_rock_*`: the Monk's fists break axe rocks through the game's own probe; `rock` and
  `expect-rock` paint and check the cells, see docs/SOM-DISCIPLINES-CONTROLS.md).

Requirements: Python 3, a C compiler; for `--host`, the Steam Link SDK
(`STEAMLINK_SDK_PATH`, or `/opt/steamlink-sdk`) and BatchMode ssh. The ROM and save are
user-supplied and only read (copied into the run folder).

    python3 tools/som_headless/run.py --host root@100.124.74.13 \
      --rom '/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.smc' \
      --start '/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.srm' \
      tools/som_headless/scenarios/dodge.txt

ROM-free checks: `PYTHONPATH=tools python3 -m unittest tools/test_som_headless.py`
(the real-ROM test runs only with SOM_HEADLESS_HOST, SOM_HEADLESS_ROM, SOM_HEADLESS_START).
Headless results are not hardware play: they use scripted input and no monsters are near
the save's inn.

**Campaign checkpoints (A3).** `states/campaign_*.txt` rebuild the files of
`~/data/som-headless-states/campaign/` (README there): real ones from the
player's backed-up saves with pad input only, synthetic ones (`synthetic_*`)
with story flags and `goto_map`. Scenarios `scenarios/campaign_*.txt` cross
each segment's story transition. `walkto X Y MAX` walks the hero with the
d-pad (closed loop); `route.py DUMP.wram TX TY [--into] [--any-floor]` plans
the `walkto` lines from a `dump`.

**Start files.** `~/data/som-headless-states/` holds them, outside Git, because they derive from
the ROM. `states/*.txt` are recipes that rebuild one from another: for example
`states/opening_falls.txt` plays New Game from `blank.srm` to the first step at Potos Falls.
`run.py` copies the files a scenario writes with `save`, `snapshot` or `dump` into `--out`.

## The whole suite (local x86)

Every scenario names its start file with a `#! start NAME` line, and the settings it needs
with `#! env FLXTR_...=...` lines (run.py passes them on). `suite.py` runs all of them, or
the named ones, in parallel:

    python3 tools/som_headless/suite.py --rom turbo.smc -j 12 [name ...]

NAME is looked up in `~/data/som-headless-states` (`--states`; outside Git, since the files
come from the ROM and a player's save; its README lists them). That folder can also hold
`snes9x2005_plus_x86_libretro.so` and `data/`. They are used when `FLXTR_AI_BASE_CORE` and
`SOM_HEADLESS_DATA` are not set:
- **The core:** an x86 build of the patched core (`scripts/build-cores.sh`'s revision plus
  every `patches/snes9x2005-*.patch`). An older core lacks the naming, atlas and environment
  hooks, so the creator and environment scenarios fail there.
- **`data/`:** `som_heads.bin`, `som_hair_bald.bin` and `som_cartwheel_frames.bin`, built
  from the ROM by `tools/som_head_pack.py`, `som_hair_frames.py` and `som_cartwheel.py`.

`sprite_atlas` gets its diagnostic fixture made on the fly.

`holdboth P1 P2 N` presses both pads in the same frames (`direction_p2_same_frame`).

Never run the suite on the Link while the game runs there: it has one core.

## Graphical rewrite

Build the host core from the pinned Snes9x source archive produced by
`scripts/build-cores.sh`. Pass its path if the archive lives in another checkout.

    bash scripts/build-cores.sh snes-plus-host /path/to/snes9x2005-a79dfe9047e7fec58808aefe48ad2bf499c7af11.tar.gz
    python3 tools/som_headless/run.py --graphics 2.5d --rom /path/to/turbo.smc \
      --start /path/to/field.srm tools/som_headless/scenarios/field_load.txt

The headless host runs the game and captures frames without opening a window.
On supported 256-pixel Mode 1 scanlines, Snes9x rasterizes BG1 and the other
layers in separate buffers at native resolution. The FlXtR compositor uses
native pixel coverage and priority to merge them. On complete frames with a
valid elevation grid, the terrain renderer projects raised BG1 tile tops
upward and fills the resulting drops with alpha-blended side faces. Sprites
and HUD retain their native coordinates and compete with the geometry by
priority. Live tile attributes supply elevation for eligible bridge decks
and ramps on the verified Turbo ROM revision.

`--graphics flat` is the reference for pixel comparisons. Omit the option
for native rendering. Incomplete captures use flat composition on supported
scanlines and native composition elsewhere. Use `cmd graphics_inspect` in a
scenario to log composited, visible terrain, and blended face pixels and the
number of projected frames. `make test-som-graphics` checks pixel coverage,
depth, and relocation of raised tiles without a ROM.

The live parity test starts from the `rabites.state` made by the
`to_rabites.txt` scenario and walks onto the bridge on map 130. It compares
native and flat output, checks for visible projected terrain, and compares
game memory after the same inputs in all three modes.

    SOM_RENDER_TEST_ROM=/path/to/turbo.smc \
    SOM_RENDER_TEST_CORE="$PWD/build/cores-host/snes9x2005_plus_flxtr_libretro.so" \
    SOM_RENDER_TEST_START=/path/to/rabites.state \
    python3 -m unittest tools.test_som_render_debug

## Boss training

Use `--train-boss` in place of a scenario and pass an existing state from
inside the boss encounter. The trainer starts attempts with the Boy, Girl,
and Sprite in turn. Its first strategies keep the saved classes and try
their Y and X attacks at range, including Ninja's shuriken and
Weaponmaster's bow. Further trials can pair a ranged fighter with a Cleric
companion. It ranks attack patterns by observed boss HP, keeps
working on party members without a win, and stops when all three have led
a win with the whole party alive or after 18 attempts per party member.
Training can spend the party's existing Candy on the most injured ally.
Knockouts lower the score.

Training reloads the original state bytes for each attempt. It runs in a
disposable directory with exit autosave disabled and records the results in
`run.log`. It neither writes a savestate nor changes the running game.

    python3 tools/som_headless/run.py --train-boss --host root@100.124.74.13 \
      --rom '/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.smc' \
      --start /path/to/boss.state --timeout 600
