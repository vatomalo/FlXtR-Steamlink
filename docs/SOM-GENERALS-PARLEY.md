# The generals speak

`src/som_parley.h` (pure), `som_parley_*` in `src/som_ai_proxy.c`.

A camp general greets the party in the text box when the player walks up to it,
then asks what they want. It speaks from its own record only: temperament
(proud, cunning, cruel, honourable, weary, wild; fixed by its identity), the
hero and weapon that hurt it most, the party's habits it has learned, truces
kept and broken, lost camp stores, its predecessor's end, and whether the party
felled a general of the rival faction (goblins and wolves, ninja and the
Empire, the dead and the land).

| Answer | What can come of it |
|---|---|
| Fight | battle |
| Talk | a truce (the camp withdraws alive) or battle: temperament, relation, rival, lost stores, broken word |
| Threaten | the camp flees, or battle and a worse relation: temperament, heroes standing, past defeats, rank |
| Go | the camp stands still for 8 seconds; a blow from the player then is betrayal, and is remembered |
| Join me | in place of Talk from relation 2: it fights beside the party for a minute |
| Spare / No mercy | when it yields at 30% health (the proud never do): it leaves its loot and lives |

Five minutes of world time pass before a camp talks again; until then the last
word stands. In battle it cries short lines over its head and speaks its orders aloud
(`SOM-SOCIETY.md`); nothing stops.

Safety: a box opens only from the idle native field loop (no event, menu, fade,
mode, raid or automatic play) and ends in the game's own closing event. While
the talk is open the camp holds still and its general gives no orders.
`FLXTR_SOM_PARLEY=0` turns the boxes off; the cries stay.

Memory is version 5 of the generals' record (`p` field). Versions 1 to 4 open;
older cores cannot read version 5.

Tests: `make test-som-parley`; scenarios `parley_fight`, `parley_truce`,
`parley_threat`, `parley_betray`, `parley_yield`. Camp scenarios from before
this feature run with the boxes off. Not yet seen on the Steam Link.
