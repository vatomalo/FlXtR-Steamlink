# SOM Ultimate core changelog

Evidence labels: **unit** = ROM-free tests, **real-ROM** = headless runs on
the supported ROM, **device** = played on a Steam Link. Nothing is labelled
device-verified without a play session.

## 0.9.0-alpha.1 (Christmas alpha candidate)

- Fixed: the party HUD, target marks and combat effects could stay away for a
  whole session when the opening was skipped before a save was loaded.
- Night Work: Neko sends one hero sneaking, for a scroll or a captain. Guards
  walk rounds with lanterns that light what they see, and ears; every job is harder than
  the last, and Grand Master asks for guards taken down without a sound; a blow from behind ends one without a
  sound. (real-ROM; not played on a device)
- Town of Shadows: START asks Stay / Leave at any moment. Shopkeepers offer it;
  Neko no longer does.
- The Grand Arena: Watts' first answer. Duels, team and tag battles, free
  for all, faction war, survival, a gauntlet, cups, leagues and practice on generated ground in nineteen lands,
  against 24 named fighters who keep a record and remember you; ratings and
  eight divisions; a boss rush in Watts' room.
- The arena village, where Watts sends you: registrar, tournament master,
  trainer, records, goods for medals, rivals to challenge. Not in it yet:
  local versus on these grounds, watching other matches. (real-ROM; not played on a device)
- Trek (Watts): five generated lands with relics, roads and dangers.
- The game's own HUD is no longer drawn under ours.
- Town of Shadows: your answers count in the generated town (they never did),
  complete rounds with pay, challenges, record, another round, pace and level.
- Residents walk by day and go home at night; wait by a house to see who comes.
- Nineteen lands for the Shadows town. Generals speak, bargain and yield.
- Our own blue text box, always on top.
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
- Windows x86-64 build (smoke-tested under Wine, not on Windows).
- Town of Shadows generates in the background, pre-generates on arrival,
  caches layouts and refuses fewer towns (39 of 46 candidates).
- Villager invitations offer No first.
- Each hero keeps their own class levels; older records and save states
  give every hero the party's levels (nothing lost), and older cores can
  still read the new records.
- Everything already on main at the build commit: see the repository's
  docs/SOM-CHRISTMAS-ALPHA.md and docs/SOM-ULTIMATE-ROADMAP.md.
