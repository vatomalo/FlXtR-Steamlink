# Phase E-II: Wild Kingdom (enemy ecology)

Branch `feature/som-phase-e2-wild-kingdom`, from main `0562f3a`. "Real ROM" means the
headless harness on the Turbo ROM (x86 snes9x2005). Nothing here has been played live.

## Status (2026-12-02)

| Item | Status |
| --- | --- |
| Native actor budget | Verified: 3 monster slots (7E:E600/E800/EA00) |
| Spawning other species | Verified method: patch the map's object records at ROM load. Runtime re-skin is rejected (garbles art) |
| Combat flag of a map | Verified: header byte 7 = 0xFF |
| Goblin village (map 133) as a camp | Blocked: camp goblins get no AI commands; map has no exits |
| Generals, factions, camps, items, persistence | Planned (existing generals and E0 world objects to be reused) |

## Verified native facts

**Monster slots.** Three, each 0x200 bytes at 7E:E600 + 0x200 * k. On a combat map the game gives
them fixed large graphics buffers (som-decomp `docs/maps.md`, the 00ED bit 7 path), so any
ordinary species spawned by the game into a slot draws correctly.

**Runtime re-skin does not work for this.** Writing a new id into +0x180/+0x1E7 with
+0x1FA bit 0 (the Necromancy path) makes the game reload program, palette and stats, but a
Rabite re-skinned to Kid Goblin on map 130 drew with corrupted tiles. That was true whether
the three slots changed on the same frame or 30 frames apart.

**Map object records** (ROM 0x80000 + word(0x87000 + 2 * map) is the 8-byte header; the 8-byte
records follow until the next map's header):

| Byte | Meaning |
| --- | --- |
| +0 | story flag index (value at 7E:CF00 + index) |
| +1 | min << 4, max |
| +2, +3 | tile x, tile y (bits 0-6) |
| +4 | facing (bits 7-6), layer (bits 5-4) |
| +5 | kind (monsters below 0x57) |
| +6, +7 | event word |

A record spawns while min <= flag <= max. Ordinary monster records read
`00 0F x y 40 id 01 C0`. Changing the kind byte through `som_ai_rom_patch.txt` makes the game
spawn, draw, stat, kill and refill that species itself. Verified with all ten records of map
130 changed to Kid Goblin (0x06): the goblins were clean, had weapon row 81, and their slots
refilled after a kill.

**Combat map flag.** Header byte 7 is 0xFF on every combat map checked (16, 23, 28, 52, 129,
130, 284). Towns, rooms and scene rooms have small values (Potos 0x10, inn 292 0x1B, goblin
village 133 0x16). Patching 133's byte to 0xFF sets 7E:00ED bit 7 on entry. Its goblins then
spawn with stats (level 7, HP 128), and the boy's swings damage and kill them.

**Map 133, the goblin village** (totem pole in a ring of campfires): a scene room. Its eight
Kid Goblin records are the capture scene's actors (flag 0x0A, range 1-2). It has no event list
and no exits, and is entered only by script 0x4E8 from map 16 (flag 0x11 >= 11, flag 0x2E = 0).

**Open problem.** On 133, even as a combat map with records rewritten to the ordinary form
(`40 .. 01 C0`) and header byte 4 = 0x80, the goblins' AI command area (+0x140..+0x153) stays
zero: they never act. Kid Goblins patched onto map 130 do run AI (+0x140 = 40 04, later C1 05)
but stay passive (+0x1C = 0x40) and did not hurt the boy in 10 s of contact. Native Kid Goblins
on map 289 also stood still for 6 s. Cause not yet found.

**Species levels** (ROM D0:1C00 + 29 * id, byte 0): Rabite 1, Kid Goblin 5, Chobin Hood 7,
Werewolf 9, Goblin 12, Chess Knight 12, Zombie 13, Specter 27, Armored Man 34, Dark Ninja 36,
Dark Knight 40. Imperial-looking soldiers are mid-game only, so an early Imperial patrol would
break balance.

## Plan

1. Find why camp goblins issue no AI commands; then confirm Kid Goblins fight back.
2. Make the camp reachable with the map-clone method of the Mount Tai guide: a copy of 133
   with an exit, header byte 7 = 0xFF and its own ordinary goblin records. The story room 133
   stays untouched. The entrance is to be decided with the user.
3. A named general (existing generals system), camp objects around the totem (E0 world objects),
   then persistence across leaving and returning.
4. Factions on other maps by patching records within each map's level band.
