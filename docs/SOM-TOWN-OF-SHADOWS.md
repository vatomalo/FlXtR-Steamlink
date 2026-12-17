# Town of Shadows

Neko or a merchant offers **Shop / Shadows / Leave** in the shopkeeper's own
dialogue. Choosing **Shadows** records consent in the proxy; choosing **Shop**
continues the original shop event unchanged.

After agreeing, the player exits the shop normally. The route waits for a
change in the map value, then snapshots the town outside the shop and calls the
existing `sa_city_clone()` WFC generator with that map and its available
townspeople. This opens the existing WFC town screen. Returning to the RPG
resumes on the town side of the shop exit.

The destination is the existing standalone WFC town presentation, not a new
native SNES map ID. The generated tiles and resident snapshot already belong
to `som_shadow_agents.h`; the shopkeeper dialogue provides consent and the
shop-exit route into that implementation. Villager invitations continue to
start the existing in-town social game. Reset, ROM load, state load and unload
cancel any pending route.

The one-shot exit route has ROM-free unit coverage in `tests/som_arena_test.c`.
The existing `tools/som_headless/scenarios/shadow_agents.txt` remains a direct
harness scenario for the WFC simulation; a real shop-exit capture requires a
start state beside a patched Neko or merchant shop.
