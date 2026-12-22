# SOM Ultimate core changelog

Evidence labels: **unit** = ROM-free tests, **real-ROM** = headless runs on
the supported ROM, **device** = played on a Steam Link. Nothing is labelled
device-verified without a play session.

## 0.9.0-alpha.1 (Christmas alpha candidate)

- First standalone core: the patched Snes9x 2005 Plus is linked inside the
  SOM Ultimate core (its libretro symbols renamed), so no backend core,
  FlXtR install or network is needed. Exports only the libretro API and the
  `flxtr_som_ai_*` debug entry points. (build checks; real-ROM suite run
  against the built-in backend: see the release notes for the count)
- Turbo ROM recognised by content as well as by the FlXtR file name.
- Data folder falls back to `<frontend saves>/som-ultimate/` when the Steam
  Link folder is absent.
- Own core name and version (`SOM Ultimate`), `.info` file, BUILD.txt,
  SHA-256 sums; packages for Steam Link ARMv7, Android ARMv7/ARM64 and
  Linux x86-64 (Steam Deck).
- Everything already on main at the build commit: see the repository's
  docs/SOM-CHRISTMAS-ALPHA.md and docs/SOM-ULTIMATE-ROADMAP.md.
