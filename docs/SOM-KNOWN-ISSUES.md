# SOM Ultimate: known issues (0.9.0-alpha.1)

What a player may meet. What was never tried is in `docs/SOM-RELEASE-STATUS.md`.

| Where | What | What to do |
| --- | --- | --- |
| Steam Link | Below 60 frames: 45-49 was the last measurement (2026-12-11, an older core). The core alone was measured again on 2026-12-25 and is 1-9 % slower than the installed one | Leave 2.5D off (it is) |
| Steam Link | A land seen for the first time takes 2-9 seconds to make, a royal hall up to half a minute. If one takes too long the game goes to a quicker land | Wait; the second visit is immediate |
| Android, Windows, Steam Deck | Built and load-tested only; nobody has reported playing there yet | Tell us |
| Android | Apps from before the version that carries the standalone core cannot open generated places (arena, Trek, Night Work, games) | Update the app |
| Another ROM | Anything but the supported Turbo ROM runs as the plain game; a line at the start says so | See the README for the checksum |
| Arena | A strong rival such as Umbra (rating 1530) vanishes and strikes from beside you. Classes without magic lose to it early on | Side-step when it vanishes; come back stronger |
| Classes | Casters end fights faster than fighters against hard single opponents | Known; numbers in the release status |
| Campaign | A hero made small (Pygmy) stays so until a Midge Mallet or Remedy, as in the original. Fighting alone in a side game it passes after four seconds | - |
| Raids on towns | Off: they were fixed without a device and wait for an hour of play on one | - |
| Luka's region | Opt-in, off by default | `docs/SOM-MAPGEN.md` |
| Naming screen | Our party panel can show over a hero's naming screen | Harmless |
| Town of Shadows | Loading a save state from before a round ends that round without pay | - |
| Network player 2 | Not on Windows | Pads work |

Fixed on 2026-12-25, for anybody on an older core: companions cast attack spells at
villagers; the hero could arrive out of sight behind trees; a duel could not be
won by a fighter turned small; the PYG and MOG tags were swapped.
