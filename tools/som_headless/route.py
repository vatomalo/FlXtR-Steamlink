#!/usr/bin/env python3
"""Plan a hero walk for a headless scenario: `walkto` lines from a WRAM dump.

    python3 tools/som_headless/route.py DUMP.wram GOAL_TX GOAL_TY [--into] [--any-floor]

DUMP.wram is a harness `dump` (128 KiB) taken where the walk starts. The
route is a shortest 4-way tile path over the hero's layer and floor
(som_npc_native.walkable_grid: the game's own solid/height rules, trigger
tiles closed, the cells of villagers and other actors >= 0x80 too); each straight run becomes one `walkto X Y MAX` line at the
next corner's tile centre. --into lets the goal itself be a trigger tile (an
exit): the last line then walks onto it. Authoring aid only: the scenario
keeps the printed lines, so a run never depends on this planner.
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from som_memory import WRAM  # noqa: E402
import som_npc_native as native  # noqa: E402


def any_floor_grid(wram, layer):
    """Open unless solid or a trigger: for maps whose ramps join floor heights
    (the falls); the closed-loop walk shows whether the route really holds."""
    grid = {}
    for y in range(max(1, wram.u16(native.MAP_HEIGHT) // 16)):
        for x in range(max(1, wram.u16(native.MAP_WIDTH) // 16)):
            tile_id, attributes = wram.tile(x, y, layer)
            grid[(x, y)] = WRAM.terrain_code(attributes) not in "#?" and tile_id < 0xBD
    return grid


def plan(wram, goal, into=False, any_floor=False):
    hero = wram.actor_position(0)
    start = (hero["x_px"] >> 4, hero["y_px"] >> 4)
    grid = (any_floor_grid(wram, hero["layer"]) if any_floor else
            native.walkable_grid(wram, hero["layer"], hero["floor_height"], (0, 0, 127, 127)))
    grid[start] = True
    if into:
        grid[goal] = True
    for slot in range(3, 16):              # villagers and other actors block too
        base = 0x7EE000 + 0x200 * slot
        if wram.u8(base) and wram.u8(base + 0x3D) >= 0x80:
            x, y = wram.u16(base + 2), wram.u16(base + 4)
            if x < 0x1000 and y < 0x1000:
                for cell in ((x >> 4, y >> 4), ((x - 6) >> 4, y >> 4), ((x + 6) >> 4, y >> 4)):
                    if cell != goal:
                        grid[cell] = False
    route = native.plan_route(grid, start, goal)
    if route is None:
        return start, None
    corners, cell = [], start
    for i, step in enumerate(route):
        dx, dy = native.DIRECTIONS[step][1]
        cell = (cell[0] + dx, cell[1] + dy)
        if i + 1 == len(route) or route[i + 1] != step:
            corners.append(cell)
    return start, corners


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("dump", type=Path)
    parser.add_argument("tx", type=int)
    parser.add_argument("ty", type=int)
    parser.add_argument("--into", action="store_true", help="the goal may be a trigger tile")
    parser.add_argument("--any-floor", action="store_true", help="ignore floor heights (ramps)")
    args = parser.parse_args(argv)
    wram = WRAM.load(args.dump)
    start, corners = plan(wram, (args.tx, args.ty), args.into, args.any_floor)
    if corners is None:
        print("# no route from tile %d,%d to %d,%d" % (start + (args.tx, args.ty)))
        return 1
    print("# route from tile %d,%d (map %d)" % (start + (wram.u16(0x7E00DC),)))
    previous = start
    for cx, cy in corners:
        tiles = abs(cx - previous[0]) + abs(cy - previous[1])
        print("walkto %d %d %d" % (16 * cx + 8, 16 * cy + 8, 30 + 16 * tiles))
        previous = (cx, cy)
    return 0


if __name__ == "__main__":
    sys.exit(main())
