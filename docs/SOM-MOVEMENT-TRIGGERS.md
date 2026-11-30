# Movement-sensitive native events

Turbo's native dispatcher at `C0:B63A` compares the actor contact tile
at offset `+4B` with WRAM `7E:004D`. It reads the map event-list index
from their difference, plus the optional map-entry word indicated by
`7E:00B8` bit 2. The event-list pointer table begins at `C8:4000`.
The plain transition records start at `C8:3000`. A separate path at
`C0:D688` recognizes return doors through attribute byte 1 bit 4 and
publishes the return-door request. The loaded tile attributes carry layer
switches through byte 0 bit 3. These mechanisms are documented in the local
`som-decomp` map and cutscene notes. The dispatcher and return-door
instructions were checked against the local Turbo image.

The spatial registry reads both loaded tile layers and the bounded ROM
event list. It reports direct transitions with arrival data, script
events, the known local warp code, return doors, layer switches, and
unresolved tile events. The live region cache keeps one current
snapshot. Its key includes ROM identity, map, trigger threshold, loaded
geometry, attributes and story bytes. The existing planner and world
grid receive direct cross-map transition cells through the regular exit
survey. Scripts and destination-unknown regions remain visible without
being promoted to executable routes.

```sh
python3 tools/som_rom.py /path/to/turbo.smc /path/to/field.wram
```

The regular WRAM tile inspector also reports nearby marker locations in
`tile_context.event_regions` on the actor's layer.

Custom ground motion uses a pixel sweep with the existing collision
footprint. The sweep stops before the first native marker. A carried
evade for the lead actor ends its remaining impulse and supplies a bounded
native direction on the controller already assigned to that actor.
Native movement owns contact, event start, and all story checks.
Kawarimi and other substitution travel stop or refuse at trigger
boundaries without synthesizing interaction. Blink keeps its existing
terrain-bypass mode and checks for native event boundaries. Non-lead
corrections and hostile forced movement use the sweep without injecting
lead input. Native sprint and actor AI continue through their original
movement routines.

The `trigger_*.txt` headless scenarios cover Potos Falls exits, its
story gate, native sprint and Kawarimi, plus the Crossroads exit to Potos.
On Steam Link ARMv7, the Crossroads regression handed off at (527, 504)
and reached map 131 by frame 65 without follow-up controller input.
The ARM run used a private state and temporary core. Linux A/B on map 128
showed the previous implementation finishing at (774, 808) on map 128.
The new implementation handed off at (751, 808) and reached map 129.

Additional event sources need independent decoding. Native actor/NPC
contacts, ground-effect event producers, boss-death handlers, and entry
scripts can dispatch without a marker in this registry. Script-specific
prerequisites, arbitrary event-region geometry, second-pad handoff and
live physical-controller traversal remain unverified.
