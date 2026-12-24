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

- **Sight.** Each guard carries a lantern; its beam falls on the ground it
  sees and stops at walls. It is pale while the guard is calm, amber and
  unsteady when it wonders, red and beating when it knows. By a torch you are
  seen from a little beyond the beam, up to 88 px.
- **Sound.** The pale glow round the hero is how far the steps carry: 34 px
  walking, 88 px running, a mere touch standing still. A swing at empty air is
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

## Harder with every job

Four guards on the first contract, one more on every second one after it, up
to eight; three are in the picture at a time. One stands by the prize (two
from the third contract on) and two walk on the straight way to it. Once the
prize is taken, one calm guard leaves its round for the way out (two from the
fourth contract on); it walks there, nobody appears. At most one guard in
three is an archer. The best mark, Grand
Master, asks for no alarm and for guards taken down without a sound: 1 on the
first two contracts, then 2, then 3 from the seventh.

A guard keeps its health when it leaves the picture and comes back, also when
the game makes it anew with the stats of its kind. Goblins call for a Ma
Goblin, and the game writes her over a monster that is off the screen, here
another guard. So there are no goblins among the guards, and a helper who comes
all the same is sent away before it is drawn.

A guard is never promoted to a general: the general's health and the job's own
fitting would overwrite each other on every frame (`spy_general`).

## Told by light

No marks are drawn (player, 2026-12-24: "these look bad, maybe use lights
instead"). The beam is `SomBeam` of `som_light.h`, on the same light map as
every lamp; a gold glow lies on the scroll, a shaft of moonlight stands at the
way out. These lights show also when the lighting is switched off, and they do
not count for how well a hero is seen. The desert is left out: its palms cover
the ground.

## How it holds together

Guards are real monsters. While they do not know of the hero, their position
and facing follow the round in our book and the movement arbiter holds their
own steps; once they know, the game's own fight runs. The game has room for
three monsters: the ones that fight and the nearest are on the field, the
others walk their rounds in the book. Damage goes through the game's own
pending damage. The visit is mode `spy` of `som_mode_policy.h`.

## Tested

`make test-som-spy` (with a ROM: jobs in all 19 lands, every round walkable).
Headless: `spy_silent`, `spy_health`, `spy_general`, `spy_alarm`, `spy_noise`, `spy_captain`, `spy_lose`,
`spy_leave`, `spy_state_load`, `spy_play` (a test player with real buttons),
`manaplay_invite` (Neko's menu to the job).

## Open

Not played on a Steam Link yet, its cost there not measured. One player only.
No tools yet (smoke, caltrops, grapple), no bodies to hide, one kind of guard
eyes for all species.
