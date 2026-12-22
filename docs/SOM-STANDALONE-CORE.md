# SOM Ultimate standalone core

The SOM Ultimate core is one Libretro library with the SNES emulator inside
it. It is built, released and installed on its own, without a FlXtR app
build.

## Architecture

Before: `som_ai_proxy_libretro.so` (FlXtR's SOM proxy) `dlopen`ed
`snes9x2005_plus(_flxtr)_libretro.so` from the Steam Link's RetroArch tree
(or `FLXTR_AI_BASE_CORE`) and forwarded the libretro API to it, with
`retro_flxtr_*` hooks for ROM access, compositing, depth, naming skins and
environment tiles.

Now (`scripts/build-som-core.sh`):

1. The pinned snes9x2005 source (`a79dfe9…`, the same commit
   `scripts/build-cores.sh` uses) gets every `patches/snes9x2005-*.patch`.
2. Each emulator object is compiled with the blargg APU (`_plus`), then
   `objcopy --redefine-syms` renames all its `retro_*` symbols (including the
   FlXtR hooks) to `s9x_retro_*`; the objects go into `libs9x-backend.a`.
3. `src/som_ai_proxy.c` is compiled with `-DSOM_STATIC_BACKEND`: instead of
   `dlopen`/`dlsym`, `load_backend()` resolves the same names from a table
   in `src/som_static_backend.h`. Every other line of the proxy is the same
   code the FlXtR proxy runs.
4. The link uses a version script exporting only `retro_*` (the libretro
   API) and `flxtr_som_ai_*` (the proxy's existing debug/AI entry points used
   by the Android app and the headless harness).

The build fails if the result exports anything else, leaks an `s9x_`
symbol, lacks a core libretro entry point, or still names an external
`snes9x2005_plus*_libretro.so`.

Preserved: WRAM/VRAM/OAM access (`retro_get_memory_*` and the hooks), the
mutable runtime ROM (`retro_flxtr_rom`), native map loading and runtime ROM
patching (they use that ROM), save states (the proxy's sections after the
emulator's), audio/video/input callbacks, and the debug interfaces.

Differences from the FlXtR proxy build:

| | proxy (`build-som-ai-proxy.sh`) | standalone (`build-som-core.sh`) |
| --- | --- | --- |
| SNES backend | external `.so`, `dlopen` | built in |
| `library_name` | the backend's (`Snes9x 2005 Plus`) | `SOM Ultimate` + version |
| Turbo detection | file name **or** ROM fingerprint | same |
| data folder | Steam Link folder / `FLXTR_SOM_DATA_DIR` | same, else `<frontend saves>/som-ultimate` |

The ROM fingerprint (`SOM_TURBO_PROFILE_ROM`) and the data-folder fallback
apply to both builds; on the Steam Link nothing changes because the file
name matches and the folder exists.

## Targets

| Target | Toolchain | Status (2026-12-22) |
| --- | --- | --- |
| `steamlink-armv7` | pinned Valve Steam Link SDK | builds; not yet run on the device |
| `linux-x86_64` | host / Ubuntu 22.04 builder (glibc 2.35) | builds; frontend smoke test passes; real-ROM suite (see below) |
| `android-armv7`, `android-arm64` | NDK r28 clang (API 21) | build; not yet run on a device |
| `windows-x86_64` | llvm-mingw (SkyLoft), MinGW-w64 gcc (CI) | builds (UCRT + KERNEL32 only, winpthreads static); the smoke frontend passes under Wine 6.0.3 with the synthetic ROM and the Turbo ROM; not yet run on Windows itself. No network player 2, no own audio output (the frontend plays the sound), no evdev pads (the frontend's pads are used) — `src/som_win32_compat.h` |
| Steam Deck | the Linux build | no controller test yet |

## Commands

    bash scripts/build-som-core.sh steamlink-armv7          # one target, locally
    make test-som-core [SOM_CORE_ROM=/path/turbo.smc]        # Linux build + frontend smoke test
    SOM_HEADLESS_STATIC_BACKEND=$PWD/build/som-core/.work-linux-x86_64/libs9x-backend.a \
        python3 tools/som_headless/suite.py --rom turbo.smc  # real-ROM suite on the standalone core

On SkyLoft:

    flxtr-build --som-core --branch main --arch armv7              # Steam Link
    flxtr-build --som-core --som-target all --no-publish           # every target
    flxtr-build --som-core --arch armv7 --channel stable           # stable channel

or the build console (*SOM Ultimate core* tile: target + channel). This runs
`scripts/build-skyloft-som-core.sh` from the requested branch under the
normal SkyLoft build lock, with one log per target in
`/opt/dockers/storage/build-logs/som-core-<target>-<time>.log`. It never
builds or publishes the FlXtR app.

`flxtr-build` and the console page are installed by
`scripts/install-skyloft-build-portal.sh` (root); until that is re-run,
SkyLoft keeps its previous `flxtr-build` without `--som-core`.

## Packages and channels

`dist/som-core/som-ultimate-<version>-<commit>-<target>.tar.gz` (+ `.sha256`)
holds the core, its `.info`, `BUILD.txt` (version, commit, compiler,
SHA-256, supported ROM fingerprint), `README.md`, `CONTROLS.md`,
`CHANGELOG.md`, the MIT and Snes9x licences and `SHA256SUMS`. Never a ROM,
save, state or ROM-derived art.

`scripts/publish-som-core.py` publishes a commit's packages as the immutable
GitHub release `som-core-<version>-<commit>` (a pre-release on `testing`) and
points the channel release `som-core-channel-testing` or
`som-core-channel-stable` at it (asset `som-core-channel.json`). FlXtR app
releases and their update channels are not touched.

## Steam Link install, update, rollback

`scripts/som-core-steamlink.sh` (`install PACKAGE`, `update [channel]`,
`status`, `rollback [--dry-run]`): device identity check, refused while
RetroArch runs a SOM core, full read-only snapshot
(`scripts/som-backup-steamlink.sh`), upload to a temporary name, on-device
SHA-256 check, atomic rename, `.pre-somcore-<stamp>` copies and a record in
`cores/experimental/backups/som-core-deploy.txt`. `--as-proxy` also installs
the core at `som_ai_proxy_libretro.so`, the path FlXtR launches for the Turbo
ROM. Saves, states, ROMs and SOM progress files are never written.
