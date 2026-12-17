# Town of Shadows

Watts now offers **Town of Shadows** as an explicit choice alongside the arena
modes. Choosing it records consent in the proxy's free event flag. The game
does not switch modes when any arbitrary shop dialogue closes.

After the choice, the player exits Watts' shop normally. The route waits for a
change in the full map/layer value, then snapshots the town outside the shop
and calls the existing `sa_city_clone()` WFC generator with that map and its
available townspeople. This opens the existing WFC town screen. Returning to
the RPG resumes on the town side of the shop exit.

The destination is the existing standalone WFC town presentation, not a new
native SNES map ID. The generated tiles and resident snapshot already belong
to `som_shadow_agents.h`; the Watts script now provides the in-game consent
and shop-exit route to that implementation. Reset, ROM load, state load and
unload cancel any pending route.

The route and menu selection have ROM-free unit coverage in
`tests/som_arena_test.c`. The existing `tools/som_headless/scenarios/shadow_agents.txt`
remains a direct harness scenario for the WFC simulation; real Watts/shop-exit
capture requires a start state beside a patched Watts shop.
