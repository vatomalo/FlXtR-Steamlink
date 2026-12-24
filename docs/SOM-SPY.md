# Night Work - the spy game

Neko's side business (player, 2026-12-24: "it plays like tenchu and you have
to sneak up on enemies"; "use small radius and sound"). Neko's talk offers
**Shop / Night Work / Leave**. Rules: `src/som_spy.h` (no ROM, no frames of
its own). Live half: `src/som_spy_play.h`.

## A job

One hero goes alone, the one under pad 1; the companions wait outside. The
ground is a generated map (503) in one of the lands, always at night. Jobs
take turns: a **scroll** at the far end, then a **captain** to put down. Then
back to the arch at the arrival. Neko pays and offers the next one.

- **Sight.** Each guard looks over the cone drawn on the ground. It reaches
  about 40 px in the dark and up to 88 px when you stand by a torch. Walls
  hide you. Seen for a moment it wonders ("?"), seen for longer it knows ("!").
- **Sound.** The dashed ring round the hero is how far the steps carry: 34 px
  walking, 88 px running, nothing standing still. A swing at empty air is
  heard 80 px away: that calls a guard over, so it is also a lure. Ears alone
  never give the alarm; the guard comes to look.
- **The blow.** From close by and outside its view, any weapon ends a guard
  that does not know of you, without a sound. A blow it sees coming, or an
  alarm, is a fight with the game's own monster.
- **An alarm** brings the guards near by to look. They give up after a while.
- **The mark.** Thug, Ninja, Master, Grand Master: alarms and open kills cost
  marks, clean blows earn them. Leaving guards alone costs nothing.
- **START** asks Stay / Leave. Down: no game over, the job is lost and you
  are carried home with the HP and MP you came with.

The pay is settled once and written down before it is handed over
(`som_spy.txt` beside the core: temp file + rename, unreadable kept `.bad`).

## How it holds together

Guards are real monsters. While they do not know of the hero, their position
and facing follow the round in our book and the movement arbiter holds their
own steps; once they know, the game's own fight runs. The game has room for
three monsters: the ones that fight and the nearest are on the field, the
others walk their rounds in the book. Damage goes through the game's own
pending damage. The visit is mode `spy` of `som_mode_policy.h`.

## Tested

`make test-som-spy` (with a ROM: jobs in all 19 lands, every round walkable).
Headless: `spy_silent`, `spy_alarm`, `spy_noise`, `spy_captain`, `spy_lose`,
`spy_leave`, `spy_state_load`, `spy_play` (a test player with real buttons),
`manaplay_invite` (Neko's menu to the job).

## Open

Not played on a Steam Link yet, its cost there not measured. One player only.
No tools yet (smoke, caltrops, grapple), no bodies to hide, one kind of guard
eyes for all species.
