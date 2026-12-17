# Town of Shadows

Neko or a merchant offers **Shop / Shadows / Leave** in the shopkeeper's own
dialogue. Choosing **Shadows** records consent in the proxy; choosing **Shop**
continues the original shop event unchanged.

When the invitation dialogue closes after choosing **Shadows**, the proxy
immediately snapshots the current map and its available townspeople and calls
the existing `sa_city_clone()` WFC generator. The generated town opens at once,
with a short three-page introduction from the shopkeeper before play begins.
Returning to the RPG resumes at the same shop location.

The destination is the existing standalone WFC town presentation, not a new
native SNES map ID. The generated tiles and resident snapshot already belong
to `som_shadow_agents.h`; the shopkeeper dialogue provides consent and starts
that implementation. Villager invitations continue to start the existing
in-town social game.

The existing `tools/som_headless/scenarios/shadow_agents.txt` remains a direct
harness scenario for the WFC simulation; a real invitation capture requires a
start state beside a patched Neko or merchant shop.
