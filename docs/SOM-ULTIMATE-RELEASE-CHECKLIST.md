# SOM Ultimate: release checklist

These are the gates for a public 1.0. Build and deploy commands are in
`SOM-RELEASE-CHECKLIST.md` and `SOM-ARM-DEPLOYMENT.md`.

Status words:
- **open**
- **met** (with the date and evidence)
- **waived** (with a reason)

Nothing is met on the strength of compiling or of a menu entry existing.

## 1. Release blockers

| # | gate | status | evidence needed |
| --- | --- | --- | --- |
| B1 | The original campaign can be completed, opening to Mana Fortress, with the default extensions on | open | Campaign checkpoint states plus scenarios for each boss transition (roadmap A3: headless done 2026-12-17, real/synthetic per segment); at least one full live run |
| B2 | No known way to corrupt a native save (SRAM) | met in code 2026-12-25: the save memory is read through `const` pointers only; every mode exit has a scenario | Audit: the proxy never writes SRAM. Tests for game-over reload and every mode exit |
| B3 | Save states load into the right state for every proxy section (progression, environment, world, generals, region) | met headless 2026-12-25 (every section, older states, 600 damaged ones); region met 2026-12-15 (`S:mapgen_state*`) | Round trip and old-state scenarios for each section |
| B4 | Every mode exit restores the campaign (arena, region, ManaPlay) | met headless 2026-12-25: mode table in `SOM-RELEASE-STATUS.md` | Mode policy (C1) plus entry and exit scenarios, all pass. Live logs 2026-12-24: Night Work (won and lost), arena matches and the castle hub went home. Region and Expedition exits not seen live |
| B5 | Plays offline with no bridge and no LLM | open | Launch with the bridges stopped and play an hour; scenarios already run bridge-less |
| B6 | Steam Link at 45+ FPS in field and combat, defaults on | open | Link frame-time table, game closed (`SOM-ULTIMATE-PERFORMANCE.md` §4) |
| B7 | No ROM or ROM-derived pack in any package | met 2026-12-25 for the Steam Link and Linux packages: `tools/som_package_check.py` | Package listing check in CI; packs are built on the device from the user's ROM |
| B8 | Raids either fixed or off by default | met (off) 2026-11-18 | |

## 2. Required for 1.0

| # | gate | status |
| --- | --- | --- |
| R1 | Full real-ROM suite: no failures, no "unable to start" left unexplained | open: 2026-12-24 357/357 as proxy and as standalone core. Met once the same holds on the release commit |
| R2 | Every class has a documented basic loop, defence, mobility and AI use; P1/P2/P3 parity checked by scenario | open |
| R3 | Feature matrix has no "broken" item that is on by default | open |
| R4 | Install, upgrade and rollback documented and tested on the Link (auto-update interplay included) | open: install and upgrade run on the Link 2026-12-23 and 12-24 with `som-core-steamlink.sh` (saves and old core backed up); rollback not run |
| R5 | Supported ROM identified by hash at load, with a clear message otherwise | met 2026-12-25: a message at load names the ROM (Turbo profile check exists: `SOM_TURBO_PROFILE_ROM`) |
| R6 | Known limitations and changelog written | met 2026-12-25: `SOM-KNOWN-ISSUES.md`, core changelog |

## 3. Platforms

| platform | build | runs | performance measured |
| --- | --- | --- | --- |
| Steam Link | yes; standalone core (SkyLoft buildbot) | **the standalone core runs live** since 2026-12-23; `64d8d9c` played 2026-12-24 | not since 2026-12-11; frame rate of the standalone core not measured |
| Android | standalone core armv7 + arm64 (NDK r28, buildbot) | unverified | no |
| Linux | standalone core (Ubuntu 22.04 builder) | smoke frontend + real-ROM suite (headless) | no |
| Windows | standalone core (llvm-mingw, MinGW gcc) | smoke frontend under Wine 6.0.3 only | no |
| Steam Deck | the Linux build | unverified | no |

## 4. Before every deploy to the Link

- The game is closed (`ps | grep retroarch`).
- The proxy is built from a committed tree; note the hash.
- `scripts/som-core-steamlink.sh install <archive> --as-proxy` for the standalone
  core (it refuses while the game runs, backs up saves and the old core, and
  checks SHA-256).
- Auto-update: with `.no-auto-update` absent, the package may replace the
  proxy. Prefer a package built from main.
