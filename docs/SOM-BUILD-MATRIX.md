# SOM Ultimate: build matrix

State 2026-12-25. "Built" is not "works": the last columns say what was run.

| Target | Compiler | Built by | Artifact | Loaded in a frontend | Played |
| --- | --- | --- | --- | --- | --- |
| Steam Link ARMv7 | Steam Link SDK, GCC 9.2 | SkyLoft, GitHub | `som-ultimate-*-steamlink-armv7.tar.gz` | on the device | `98ac0ba` installed 2026-12-24; nothing newer |
| Android ARM64 | NDK r28 | SkyLoft, GitHub; also inside the FlXtR APK | `*-android-arm64.tar.gz`, APK | no | no |
| Android ARMv7 | NDK r28 | same | `*-android-armv7.tar.gz`, APK | no | no |
| Linux x86-64 | GCC 11 (Ubuntu 22.04) | SkyLoft, GitHub | `*-linux-x86_64.tar.gz` | minimal frontend + every real-ROM scenario | no |
| Steam Deck | the Linux build | - | same | no | no |
| Windows x86-64 | llvm-mingw / MinGW GCC | SkyLoft, GitHub | `*-windows-x86_64.tar.gz` | minimal frontend under Wine | no |

Build one: `bash scripts/build-som-core.sh TARGET`; all, in the right images:
`scripts/build-skyloft-som-core.sh`. Each package holds `BUILD.txt` (version,
commit, compiler, SHA-256) and `SHA256SUMS`; beside it lies a `.sha256`.

The core contains its emulator and needs no SkyLoft, no language model and no
network. The Android app has carried this standalone core since `336bba5`; before
that its core could not open generated places.

Android version numbers: always above the published channel, whoever builds
(`scripts/android-version-code.py`, `scripts/build-skyloft-android.sh`). The
publisher refuses a number that another build already used.
