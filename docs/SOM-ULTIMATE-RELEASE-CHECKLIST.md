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
| B2 | No known way to corrupt a native save (SRAM) | open | Audit: the proxy never writes SRAM. Tests for game-over reload and every mode exit |
| B3 | Save states load into the right state for every proxy section (progression, environment, world, generals, region) | open: region met 2026-12-15 (`S:mapgen_state*`) | Round trip and old-state scenarios for each section |
| B4 | Every mode exit restores the campaign (arena, region, ManaPlay) | open | Mode policy (C1) plus entry and exit scenarios |
| B5 | Plays offline with no bridge and no LLM | open | Launch with the bridges stopped and play an hour; scenarios already run bridge-less |
| B6 | Steam Link at 45+ FPS in field and combat, defaults on | open | Link frame-time table, game closed (`SOM-ULTIMATE-PERFORMANCE.md` §4) |
| B7 | No ROM or ROM-derived pack in any package | open | Package listing check in CI; packs are built on the device from the user's ROM |
| B8 | Raids either fixed or off by default | met (off) 2026-11-18 | |

## 2. Required for 1.0

| # | gate | status |
| --- | --- | --- |
| R1 | Full real-ROM suite: no failures, no "unable to start" left unexplained | open: 171/176 + 4 fixed; 1 unable to start |
| R2 | Every class has a documented basic loop, defence, mobility and AI use; P1/P2/P3 parity checked by scenario | open |
| R3 | Feature matrix has no "broken" item that is on by default | open |
| R4 | Install, upgrade and rollback documented and tested on the Link (auto-update interplay included) | open |
| R5 | Supported ROM identified by hash at load, with a clear message otherwise | open (Turbo profile check exists: `SOM_TURBO_PROFILE_ROM`) |
| R6 | Known limitations and changelog written | open |

## 3. Platforms

| platform | build | runs | performance measured |
| --- | --- | --- | --- |
| Steam Link | yes; standalone core 2026-12-22 (SkyLoft buildbot) | proxy daily; standalone core not yet installed | 2026-11-15, partial 12-11 |
| Android | standalone core armv7 + arm64 (NDK r28, buildbot) | unverified | no |
| Linux | standalone core (Ubuntu 22.04 builder) | smoke frontend + real-ROM suite (headless) | no |
| Windows | standalone core (llvm-mingw, MinGW gcc) | smoke frontend under Wine 6.0.3 only | no |
| Steam Deck | the Linux build | unverified | no |

## 4. Before every deploy to the Link

- The game is closed (`ps | grep retroarch`).
- The proxy is built from a committed tree; note the hash.
- `scripts/deploy-som-arm-performance.sh proxy` (it snapshots, backs up,
  checks SHA-256 and records the install).
- Auto-update: with `.no-auto-update` absent, the package may replace the
  proxy. Prefer a package built from main.
