# SOM Ultimate core changelog

Evidence labels: **unit** = ROM-free tests, **real-ROM** = headless runs on
the supported ROM, **device** = played on a Steam Link. Nothing is labelled
device-verified without a play session.

## 0.9.0-alpha.1 (Christmas alpha candidate)

Convergence, 2026-12-25 (real-ROM and unit; not played on a device):
- New: play together. START, Net: one hosts, the other joins by address (home
  network or Tailscale) or through a server with a room code. The guest sees
  and hears the host's game and plays the second hero; L3 + R3 leaves.
- New: START is a pause menu with Items, Equip, Classes, Perks, Music, the log
  and the AI. Every item can be used from it; the ring is needed only for spells.
- New: EQUIP in the ring opens the equip page, with the game's own helmets,
  armour and rings from the bag, their numbers and who wears what. Every piece,
  the found clothes too, is on one hero at a time.
- Fixed: the ring's blue bar covered the tabs of our menu opened from the ring.
- New: worn gear counts. All 148 pieces are made of something (17 materials) and
  take a share off blows and spells, slow or free the arm by what the class
  carries, and are heard in Night Work. The gear page says so in words.
- Creator: five borrowed heads (GAME 19, 22, 24, 27, 29) sat in the wrong row
  with their own eyes over the hero's.
- Creator: spiky hair has spikes (it was loose dots); bald and short hair are
  heads again (they were a cone in front and a
  tower behind), no headband beside the face or bare neck under borrowed hair, no
  spike at the forehead, a green robe on the sprite from behind. Six heads that
  fell apart are no longer offered; RANDOM draws only real hairstyles.
- New: Tandem techniques. Two heroes hitting one monster in turn make an opening
  (it glows); the player's next blow strikes together with the partner. 21 kinds,
  by the two classes.
- New: the towns hear how arena matches, treks, Night Work and games came out.
  After a theft nobody knows it was you, unless you say so.
- New: barrels, crates and chests can be pushed: just keep walking.
- New: 164 residents with homes, work and talks of their own.
- New: 92 little scenes out in the world, by land, hour and what you did: people
  on the road who talk among themselves, answer when asked, and sometimes share. Some need something: give it, and
  you may meet them again.
- New: the towns trade. Food, ale, cloth, timber, iron, tools and medicine are made
  and used by the people who live there, and carried between towns. Beaten camps make
  the roads safer, lost fights bring raids; prices, wages and talk follow. Shopkeepers
  sell you a load to carry where it is short.
- New: what you do elsewhere reaches the towns. Expeditions bring goods home, Night Work
  makes roads safer, arena wins make meals, rooms and healing cheaper, town games win trust.
- Fixed: the AI companion at the pad stood before a townsperson's menu for hours (seen on the
  Steam Link). After ten seconds without a button it now says goodbye; a person is never hurried.
- Fixed: people on the road said the same words again every time the hero came back to the map
  (seen on the Steam Link). They are still there and answer, but what was heard stays heard.
- Fixed: after loading, people did not know of raids or safe roads for up to a quarter day.
- Faster: half-transparent and plain tiles, the backdrop and the camera zoom draw
  the same picture with less work (4 to 5 % less processor time on the Steam Link in a plain field scene).
- Fixed: the girl and the sprite never got their ultimate. Every class has one
  that counts; companions use theirs.
- Fixed: a Monk can counter with X also when the ultimate is ready.
- Fixed: a Night Work contract could not be finished when a chest lay in the way out.
- Fixed: leaving a side game no longer ends on PAUSE when START is held.
- Fixed: the music box no longer shows in the opening and after a game over.

Qualification, 2026-12-25 (real-ROM and unit; not played on a device):
- Fixed: companions cast attack spells at villagers and shopkeepers.
- Fixed: a hero fighting alone who was made small could do nothing for minutes;
  alone in a side game Pygmy and Barrel now pass after four seconds.
- Fixed: the hero could arrive in a generated land hidden under trees or behind a wall.
- Fixed: the rival in Shadow Rivalry won within ten seconds, always.
- Fixed: the tags PYG and MOG were swapped.
- L + R + START leaves every side game, the arena castle and Shadow Rivalry too.
- A message at the start when the ROM is not the supported one.
- The updater refuses to go back to a damaged core.

New since 2026-12-24:
- Four intrigue games with the merchant (Games): Royal Court, Impostor's Guild,
  Mysteries, Treasure Hunters.
- People talk to each other about what really happened; generals say the orders
  they give. In writing, no voices.
- UPDATE SOM CORE, automatic check and previous core in FlXtR's ROM SETTINGS.
- R1 locks onto any monster on the screen.
- 23 lands: frost wood, moonlit, palace and royal are new.
- The arena's hub is a castle.
- The emulator skips the game's waiting loop.

- Fixed: the party HUD, target marks and combat effects could stay away for a
  whole session when the opening was skipped before a save was loaded.
- Night Work: Neko sends one hero sneaking, for a scroll or a captain. Guards
  walk rounds with lanterns that light what they see, and ears; every job is harder than
  the last, and Grand Master asks for guards taken down without a sound; a blow from behind ends one without a
  sound. (real-ROM; not played on a device)
- Town of Shadows: START asks Stay / Leave at any moment. Shopkeepers offer it;
  Neko no longer does.
- The Grand Arena: Watts' first answer. Duels, team and tag battles, free
  for all, faction war, survival, a gauntlet, cups, leagues and practice on generated ground in many lands,
  against 24 named fighters who keep a record and remember you; ratings and
  eight divisions; a boss rush in Watts' room.
- The arena castle, where Watts sends you: registrar, tournament master,
  trainer, records, goods for medals, rivals to challenge. Not in it yet:
  local versus on these grounds, watching other matches. (real-ROM; not played on a device)
- Trek (Watts): five generated lands with relics, roads and dangers.
- The game's own HUD is no longer drawn under ours.
- Town of Shadows: your answers count in the generated town (they never did),
  complete rounds with pay, challenges, record, another round, pace and level.
- Residents walk by day and go home at night; wait by a house to see who comes.
- Many lands for the Shadows town. Generals speak, bargain and yield.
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
