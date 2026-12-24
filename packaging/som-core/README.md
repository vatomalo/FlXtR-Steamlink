# SOM Ultimate — standalone Libretro core (Christmas alpha)

SOM Ultimate is a Libretro core for **Secret of Mana Turbo**: new combat,
classes, a living world and ManaPlay town games. The SNES emulator
(Snes9x 2005 Plus, pinned upstream commit plus FlXtR patches) is **built into
this file**. You do not need FlXtR, another SNES core, Qwen, SkyLoft or an
internet connection to play.

This is an **experimental alpha**. Keep your saves backed up (see below).

## What is in this package

| File | What it is |
| --- | --- |
| `som_ultimate_libretro.so` (`.dll` on Windows) | the core |
| `som_ultimate_libretro.info` | core information for RetroArch's core list |
| `BUILD.txt` | version, source commit, target, compiler, SHA-256 |
| `SHA256SUMS` | checksums of every file here |
| `CONTROLS.md`, `CHANGELOG.md` | controls and what changed |
| `LICENSE-SOM-ULTIMATE.txt` | MIT licence of the SOM Ultimate code |
| `LICENSE-SNES9X.txt` | Snes9x licence (non-commercial) of the built-in emulator |

There is **no ROM, save file, save state or art extracted from the game** in
this package, and there never will be. Bring your own ROM.

## Supported ROM

Secret of Mana with the **Turbo** patch applied, unheadered, 4 MiB:

- SHA-256 `455e90a2c37534630d90eff7ad7abce8f9346d63280ef2c70ec9aa829f4041f4`
- CRC32 `fd57c2ff`, size 4194304 bytes

The core recognises this ROM by its content (any file name), or by the
FlXtR file name `Secret of Mana, Turbo.smc`. Any other SNES game runs on the
built-in emulator unmodified, with every SOM Ultimate feature off.
A ROM with a 512-byte copier header is not recognised by content: remove the
header or use the FlXtR file name.

Check your file: `sha256sum "your rom.smc"` (Linux, Steam Deck, macOS).

## Install

### Steam Link (FlXtR)

From SkyLoft or a PC that can SSH to the Link:

    bash scripts/som-core-steamlink.sh install som-ultimate-…-steamlink-armv7.tar.gz
    # or straight from the release channel:
    bash scripts/som-core-steamlink.sh update testing

This refuses while the game is running, snapshots the cores, configuration
and saves first, and installs `som_ultimate_libretro.so` beside the other
experimental cores. Add `--as-proxy` to make FlXtR launch it for the Turbo ROM
in place of the current proxy (same file name FlXtR already uses, so its core
selection, the AI bridges and your saves keep working).

### RetroArch (Linux, Steam Deck desktop mode, Android, Windows)

1. Copy `som_ultimate_libretro.so` (Windows: `som_ultimate_libretro.dll`)
   into RetroArch's `cores` folder and `som_ultimate_libretro.info` into its
   `info` folder. On Android, use *Load Core → Install or Restore a Core*
   and pick the `.so`.
2. *Load Core → SOM Ultimate*, then *Load Content →* your Turbo ROM.

The core keeps its own files (progress, world, settings) in
`<RetroArch saves folder>/som-ultimate/`. Your `.srm` battery save stays
where RetroArch always puts it.

## Update

In FlXtR: ROM SETTINGS, CORE tab, UPDATE SOM CORE (Steam Link, Linux, Windows),
or ROM options, SOM CORE (Android).

Install the newer package the same way. On the Steam Link,
`som-core-steamlink.sh update testing` (or `stable`) fetches the channel's
current package and checks its SHA-256 before installing.

## Roll back

- Steam Link: `bash scripts/som-core-steamlink.sh rollback` restores every
  file the last install replaced (from on-device `.pre-somcore-<time>`
  copies). `rollback --dry-run` shows what it would do. Restart the game.
- RetroArch elsewhere: put the previous `som_ultimate_libretro.so` back, or
  delete it and use your previous core.

Saves: the core never rewrites `.srm` files on its own. Before you try a new
version, copy your `saves/` folder (and `saves/som-ultimate/`) somewhere
safe.

## Verify a download

    sha256sum -c som-ultimate-…tar.gz.sha256
    tar -xzf som-ultimate-…tar.gz && cd <folder> && sha256sum -c SHA256SUMS

## Known limitations (alpha)

- Steam Link is the primary target. The Android and Linux builds compile and
  pass the export checks; the Steam Deck uses the Linux build and still needs
  a hands-on controller test. The Windows build passes the frontend smoke
  test under Wine but has not been played on Windows; it has no network
  player 2 and leaves sound and pads to the frontend.
- Raids, experimental rendering (2.5D, GPU, ManaBlit) and unfinished town
  games stay off by default.
- Town of Shadows is the only ManaPlay town game in this alpha; Shadow
  Rivalry is separate. Impostor's Guild and Royal Court are not included.
- Optional AI companions driven by an external language model need FlXtR's
  bridges; the game is fully playable without them.
- `CHANGELOG.md` says how each change was verified (unit tests, real-ROM
  headless runs, on-device play).
