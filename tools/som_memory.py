"""Read-only Secret of Mana WRAM observation and persistent movement history.

Input is a raw, contiguous 128-KiB SNES WRAM snapshot beginning at 7E0000.
Do not pass a Libretro serialized savestate: its layout is core-specific.
Field offsets below follow the public Super Famicom Development Wiki RAM map.
Enemy target validation follows the game's native target-list predicates.
"""
import json
import sqlite3
from collections import deque
import time
from pathlib import Path

from som_rom import event_region_kind

BASE = 0x7E0000
SIZE = 0x20000
ENEMY_BASES = (0x7EE600, 0x7EE800, 0x7EEA00)
CHARACTER_BASES = (0x7EE000, 0x7EE200, 0x7EE400)
GRAPHICS = {0x80: "boy", 0x81: "girl", 0x82: "sprite"}
SOURCE = "https://wiki.superfamicom.org/seiken-densetsu-2"
TILE_BASES = (0x7F0000, 0x7F4000)
ATTRIBUTE_BASES = (0x7FB800, 0x7FBC00)
TILE_SIZE = 16
WEAPON_TYPES = ("glove", "sword", "axe", "spear", "whip", "bow", "boomerang", "javelin")
# Status word +0x190 (som-decomp docs/hit-reactions.md, wram-companion-map.md).
STATUS_NAMES = {0x0004: "slow", 0x0020: "frozen", 0x0040: "petrified",
                0x0100: "balloon", 0x0200: "pygmy", 0x2000: "poison",
                0x4000: "engulfed", 0x8000: "dead"}
# The game zeroes the pad of a hero with any of these bits ($02:B6CD).
CONTROLS_LOCKED = 0xC160
# Transient bits of a hit/KO in progress (hit-reactions.md); not effects.
STATUS_TRANSIENT = 0x0003
FACINGS = {0x00: "step_up", 0x01: "step_down", 0x02: "step_right", 0x82: "step_left"}
# Learned map kinds the route search may enter (see MemoryPlanner._enter).
WALKABLE_KINDS = ("open", "pass", "cuttable", "h1", "h2")
OPPOSITE_STEP = {"step_right": "step_left", "step_left": "step_right",
                 "step_up": "step_down", "step_down": "step_up",
                 "right": "left", "left": "right", "up": "down", "down": "up"}


def walk_step(action):
    """step_<dir> for a walking/dashing action ("dash_right", "right"), else as is.

    The planner routes with step_* only; an edge stored as dash_right was
    unusable and its reverse lost its direction (stored NULL), which left
    the hero waiting on the crossing tile for a transition that never came.
    """
    if isinstance(action, str):
        for prefix in ("dash_", "step_", ""):
            if action.startswith(prefix) and action[len(prefix):] in ("up", "down", "left", "right"):
                return "step_" + action[len(prefix):]
    return action


# Turbo's order: its own name table (2026-11-23) and som-decomp
# items-shops.md. The order used before was wrong (the rope read as a barrel,
# and use_herb took Chocolate).
ITEM_NAMES = ("candy", "chocolate", "royal_jam", "faerie_walnut",
              "medical_herb", "cup_of_wishes", "magic_rope", "flammie_drum",
              "moogle_belt", "midge_mallet", "barrel", "unknown_curative")


class WRAM:
    def __init__(self, data):
        if len(data) != SIZE:
            raise ValueError(f"Expected exactly {SIZE} raw WRAM bytes, got {len(data)}")
        self.data = bytes(data)

    @classmethod
    def load(cls, path):
        return cls(Path(path).read_bytes())

    def u8(self, addr):
        offset = addr - BASE
        if not 0 <= offset < SIZE:
            raise ValueError(f"Not a WRAM address: {addr:#08x}")
        return self.data[offset]

    def u16(self, addr):
        return self.u8(addr) | self.u8(addr + 1) << 8

    def character(self, index):
        if index not in (0, 1, 2):
            raise ValueError("Character slot must be 0..2")
        base = CHARACTER_BASES[index]
        # Character layout is 0x200 per slot. Availability flag semantics
        # are documented, but whether a slot is actively loaded also depends
        # on the game's event/party state.
        available = self.u8(base)
        graphic = self.u8(base + 0x180)
        hp = self.u16(base + 0x182)
        max_hp = self.u16(base + 0x184)
        return {
            "slot": index + 1,
            "availability_byte": available,
            "controller_binding": self.u8(base + 0x02C),
            "graphic": GRAPHICS.get(graphic, f"unknown_{graphic:02x}"),
            "level": self.u8(base + 0x181),
            "hp": hp, "max_hp": max_hp,
            "mp": self.u8(base + 0x186), "max_mp": self.u8(base + 0x187),
            # strength, agility, constitution, intelligence, wisdom (som_build)
            "stats": {name: self.u8(base + 0x188 + offset) for offset, name in enumerate(
                ("strength", "agility", "constitution", "intelligence", "wisdom"))},
            "hp_plausible": 0 <= hp <= max_hp <= 999,
            "weapon_recharge": self.u8(base + 0x1ED),
            "native_ai_behavior": self.u8(0x7ECC73 + index),
            "native_ai_grid_cell": self.u8(0x7ECC7A + index),
            "native_ai_charge_level": self.u8(0x7ECC7D + index),
            "weapon": self.weapons(index),
            "status": self.status(index),
        }

    def weapons(self, index):
        """Equipped weapon and the eight weapon levels, cross-checked.

        som-decomp docs/wram-companion-map.md: type +0x1E4, row +0x1E8
        (row = type * 9 + tier), levels +0x1C0 as eight nibbles (even type in
        the high nibble; unverified there), weapon animation type +0x068,
        charge stage +0x19B, owned weapons $CC54 + type (low bits tier,
        bit 6 equipped by the boy). Turbo is a ROM hack: `verified` is set
        only when every independent field agrees.
        """
        if index not in (0, 1, 2):
            raise ValueError("Character slot must be 0..2")
        base = CHARACTER_BASES[index]
        weapon_type, row = self.u8(base + 0x1E4), self.u8(base + 0x1E8)
        packed = [self.u8(base + 0x1C0 + i) for i in range(4)]
        levels = [packed[t // 2] >> 4 if t % 2 == 0 else packed[t // 2] & 0x0F
                  for t in range(8)]
        stage = self.u8(base + 0x19B)
        checks = {
            "type_range": weapon_type < 8,
            "row_matches_type": row // 9 == weapon_type,
            "animation_type": self.u8(base + 0x068) == weapon_type,
            "levels_range": all(level <= 8 for level in levels),
            "charge_within_level": weapon_type < 8 and stage <= levels[weapon_type],
        }
        if index == 0 and weapon_type < 8:
            owned = self.u8(0x7ECC54 + weapon_type)
            checks["owned_and_equipped"] = (owned != 0xFF and bool(owned & 0x40) and
                                            (owned & 0x0F) == row % 9)
        verified = all(checks.values())
        return {"type": WEAPON_TYPES[weapon_type] if weapon_type < 8 else None,
                "tier": row % 9, "level": levels[weapon_type] if weapon_type < 8 else None,
                "levels": dict(zip(WEAPON_TYPES, levels)), "charge_stage": stage,
                "verified": verified,
                "failed_checks": [name for name, ok in checks.items() if not ok]}

    def status(self, index):
        """Status effects of a hero; `verified` needs the dead bit to match HP."""
        if index not in (0, 1, 2):
            raise ValueError("Character slot must be 0..2")
        base = CHARACTER_BASES[index]
        raw = self.u16(base + 0x190)
        effects = [name for bit, name in STATUS_NAMES.items() if raw & bit]
        unknown = raw & ~(sum(STATUS_NAMES) | STATUS_TRANSIENT) & 0xFFFF
        hp = self.u16(base + 0x182)
        verified = not (self.u8(base) == 1 and raw & 0x8000 and hp > 0)
        return {"raw": raw, "effects": effects, "unknown_bits": unknown,
                "controls_locked": bool(raw & CONTROLS_LOCKED), "verified": verified}

    def game_mode(self):
        if self.u8(0x7EE000) != 1:
            return "no_game"
        if self.u8(0x7E00E4) != 1 or self.u8(0x7E00E6) != 0x0F:
            return "transition"
        if self.u8(0x7E00D0) != 0:
            return "event"
        if self.u8(0x7E007D) == 1:
            return "ring"
        return "field"

    def actor_position(self, index):
        if index not in (0, 1, 2):
            raise ValueError("Character slot must be 0..2")
        base = CHARACTER_BASES[index]
        layer_state = self.u8(base + 0x00B)
        return {
            "x_px": self.u16(base + 0x002),
            "y_px": self.u16(base + 0x004),
            "layer": 2 if layer_state & 0x80 else 1,
            "floor_height": layer_state & 3,
            "reported_tile_id": self.u8(base + 0x04C),
            "reported_ground_effect": self.u8(base + 0x048),
            "reported_priority": self.u8(base + 0x08E) & 7,
            # E010 (som-decomp docs/hero-movement.md 2): set from the velocity
            # word each frame; a diagonal faces left/right. Cross-checked by
            # the planner against real steps before it is trusted.
            "facing": FACINGS.get(self.u8(base + 0x010)),
        }

    def tile(self, tile_x, tile_y, layer):
        if layer not in (1, 2):
            raise ValueError("Tile layer must be 1 or 2")
        # The live work map is 128 tile IDs per row. Coordinates are wrapped
        # by the caller to the current map's measured pixel dimensions.
        index = (tile_y & 0x7F) * 128 + (tile_x & 0x7F)
        tile_id = self.u8(TILE_BASES[layer - 1] + index)
        attribute_base = ATTRIBUTE_BASES[layer - 1] + tile_id * 4
        attributes = [self.u8(attribute_base + i) for i in range(4)]
        return tile_id, attributes

    @staticmethod
    def classify_tile(attributes, current_floor):
        """Can the hero, now at floor height current_floor, step onto this tile?

        Rules of the real movement code (cidwel/som-decomp docs/maps.md 7 and
        14.2, docs/hero-movement.md 7): a move is refused only into a type-3
        tile, a type-1 tile at height 2, or a type-2 tile at height 1. Types 0
        and 4-7 (bridge decks) never block; ramps/stairs (b2 0x20-0x2F) are
        type 0 and connect heights; layer-switch tiles skip the wall test;
        diagonal half tiles deflect (the hero slides along them). Only the
        moving floors and special ground stay conditional (not verified).
        """
        terrain = attributes[0] & 7
        ground = attributes[2]
        reasons = []
        if attributes[0] & 8:
            return "open", ["layer_switch"]
        if terrain == 3:
            return "blocked", ["solid"]
        if terrain in (1, 2) and current_floor in (1, 2) and terrain != current_floor:
            return "blocked", ["floor_height_wall"]
        if (ground & 0xF0) == 0x10 and (ground & 7) >= 4:
            reasons.append("diagonal_half_tile")
        if 0x20 <= ground <= 0x2F:
            reasons.append("ramp_or_stairs")
        elif 0x30 <= ground <= 0x3F:
            if ground in (0x31, 0x32):
                return "open", reasons + ["moving_floor_short_steps"]
            return "conditional", reasons + ["moving_floor"]
        elif ground in (0xD0, 0xD1, 0xD2):
            return "conditional", reasons + ["special_ground"]
        return "open", reasons

    @staticmethod
    def terrain_code(attributes):
        """Height-independent kind of a tile for multi-step route planning.

        '#' solid, '1'/'2' raised tile of that floor height, '=' pass-through
        (types 4-7: keeps the arrival height), '.' plain/ramp (height 0),
        '!' layer switch, '?' moving floor or special ground (unverified).
        """
        terrain, ground = attributes[0] & 7, attributes[2]
        if attributes[0] & 8:
            return "!"
        if terrain == 3:
            return "#"
        if (0x30 <= ground <= 0x3F and ground not in (0x31, 0x32)) or ground in (0xD0, 0xD1, 0xD2):
            return "?"
        if terrain in (1, 2):
            return str(terrain)
        return "=" if terrain >= 4 else "."

    def tile_context(self, actor_index=0, radius=3):
        # 64 covers any map the 128 x 128 work map holds (cells wrap).
        if not 1 <= radius <= 64:
            raise ValueError("Tile radius must be 1..64")
        actor = self.actor_position(actor_index)
        width_px = self.u16(0x7E00C0)
        height_px = self.u16(0x7E00C2)
        dimensions_valid = (width_px % TILE_SIZE == 0 and height_px % TILE_SIZE == 0 and
                            TILE_SIZE <= width_px <= 2048 and
                            TILE_SIZE <= height_px <= 2048)
        result = {
            "profile": "som_us_engine_layout_candidate",
            "runtime_verified": False,
            "map_id": self.u16(0x7E00DC) & 0x1FF,
            "game_mode": self.game_mode(),
            "actor": actor,
            "tile_size_px": TILE_SIZE,
            "legend": {".": "open", "#": "blocked", "?": "conditional", "@": "actor"},
        }
        if not dimensions_valid:
            result["verification_error"] = "invalid_map_dimensions"
            return result
        if result["game_mode"] != "field":
            result["verification_error"] = "not_field_mode"
            return result
        width_tiles, height_tiles = width_px // TILE_SIZE, height_px // TILE_SIZE
        center_x = (actor["x_px"] // TILE_SIZE) % width_tiles
        center_y = (actor["y_px"] // TILE_SIZE) % height_tiles
        current_id, current_attributes = self.tile(center_x, center_y, actor["layer"])
        checks = {
            "tile_id": current_id == actor["reported_tile_id"],
            "floor_height": (current_attributes[0] & 3) == actor["floor_height"],
            "ground_effect": current_attributes[2] == actor["reported_ground_effect"],
            "priority": (current_attributes[1] & 7) == actor["reported_priority"],
        }
        result.update({
            "map_size_tiles": [width_tiles, height_tiles],
            "actor_tile": [center_x, center_y],
            "verification_checks": checks,
        })
        # Turbo can leave individual actor terrain caches stale. Require the
        # two movement-critical terrain properties plus either
        # independent identity or render priority. Turbo has now exhibited
        # both a stale tile-id cache on ordinary ground and a stale priority
        # cache on a verified special-ground/door tile.
        # On pass-through tiles (bridge decks, b0 type 4-7) the game keeps the
        # height and priority the hero arrived with (som-decomp maps.md 14.2),
        # so those two fields legitimately differ from the tile there.
        # Requiring them made the AI distrust every bridge deck and wait on
        # it forever.
        pass_through = (current_attributes[0] & 7) >= 4
        checks["pass_through"] = pass_through
        verified = (checks["ground_effect"] and
                    (pass_through or
                     (checks["floor_height"] and (checks["tile_id"] or checks["priority"]))))
        if not verified:
            result["verification_error"] = "actor_tile_attributes_disagree"
            return result

        rows, tile_rows, attribute_rows, terrain_rows, special = [], [], [], [], []
        regions = []
        trigger_base = self.u8(0x7E004D)
        for dy in range(-radius, radius + 1):
            passability, ids, attribute_row, terrain_row = [], [], [], []
            for dx in range(-radius, radius + 1):
                x = (center_x + dx) % width_tiles
                y = (center_y + dy) % height_tiles
                tile_id, attributes = self.tile(x, y, actor["layer"])
                kind = event_region_kind(tile_id, attributes, trigger_base)
                if kind is not None:
                    regions.append({"x": x, "y": y, "layer": actor["layer"],
                                    "tile_id": tile_id, "kind": kind})
                classification, reasons = self.classify_tile(attributes, actor["floor_height"])
                marker = {"open": ".", "blocked": "#", "conditional": "?"}[classification]
                if dx == 0 and dy == 0:
                    marker = "@"
                passability.append(marker)
                ids.append(f"{tile_id:02x}")
                attribute_row.append("".join(f"{value:02x}" for value in attributes))
                terrain_row.append(self.terrain_code(attributes))
                if reasons:
                    special.append({"offset": [dx, dy], "tile": tile_id,
                                    "attributes": "".join(f"{value:02x}" for value in attributes),
                                    "classification": classification, "reasons": reasons})
            rows.append("".join(passability))
            tile_rows.append(" ".join(ids))
            attribute_rows.append(" ".join(attribute_row))
            terrain_rows.append("".join(terrain_row))
        result.update({
            "runtime_verified": True,
            "verification_warning": (
                "stale_actor_tile_id_cache" if not checks["tile_id"] else
                "stale_actor_priority_cache" if not checks["priority"] else None),
            "radius": radius,
            "passability_rows": rows,
            "tile_id_rows": tile_rows,
            "attribute_rows": attribute_rows,
            "terrain_rows": terrain_rows,
            "special_cells": special,
            "event_regions": regions,
        })
        return result

    def enemy(self, index):
        if index not in (0, 1, 2):
            raise ValueError("Enemy slot must be 0..2")
        base = ENEMY_BASES[index]
        hp = self.u16(base + 0x182)
        max_hp = self.u16(base + 0x184)
        active_byte = self.u8(base)
        identity = self.u8(base + 0x180)
        status = self.u16(base + 0x190)
        alive = not bool(status & 0x8000)
        # Native spell targeting accepts slots E600/E800/EA00 when +00 is
        # exactly 1, identity +180 is a monster (< 0x80), and +191 bit 7 is
        # clear. HP plausibility is reported separately, not used to invent
        # occupancy.
        # Status 0x0400: no hit resolves. The proxy keeps it on the hero's
        # familiar (src/som_familiar.h) in whatever slot that has; bosses
        # (0x57 and up) keep their own use of it.
        familiar = active_byte == 1 and identity < 0x57 and bool(status & 0x0400)
        targetable = active_byte == 1 and identity < 0x80 and alive and not familiar
        return {
            "slot": index + 1,
            "active_byte": active_byte,
            "identity": identity,
            "x_px": self.u16(base + 2),
            "y_px": self.u16(base + 4),
            "hp": hp, "max_hp": max_hp,
            "hp_plausible": 0 < max_hp <= 9999 and hp <= max_hp,
            # Object +0x10 as for heroes and NPCs; not yet verified for
            # monsters (the planner uses their movement for facing).
            "facing_byte": self.u8(base + 0x010),
            "status": status,
            "alive": alive,
            "active": targetable,
            "familiar": familiar,
        }

    def inventory(self):
        """Decode the documented 11 item-ring slots without modifying WRAM."""
        items = []
        for slot in range(11):
            raw = self.u8(0x7ECC48 + slot)
            if raw == 0xFF:
                continue
            item_id, count_code = raw & 0x0F, raw >> 4
            # Even high nibbles hold the quantity times two: 2..8 for 1..4 in
            # the original game; Turbo carries up to 7 (0xE0 = 7 Candy, live
            # 2026-11-14). Odd codes stay unverified rather than invented.
            valid = item_id < len(ITEM_NAMES) and count_code in (2, 4, 6, 8, 10, 12, 14)
            items.append({"slot": slot, "id": item_id,
                          "name": ITEM_NAMES[item_id] if item_id < len(ITEM_NAMES)
                          else f"unknown_{item_id:x}",
                          "count": count_code // 2 if valid else None,
                          "raw": raw, "verified": valid})
        return items

    def observe(self, radius=3):
        tile_context = self.tile_context(radius=radius)
        inventory = self.inventory()
        return {
            "source": "raw_wram",
            "map_id": tile_context["map_id"],
            "player_position": tile_context["actor"] if tile_context["runtime_verified"] else None,
            "tile_context": tile_context,
            "weapons_enabled": bool(self.u8(0x7E00ED) & 0x80),
            # $CC54 + type: 0xFF = not owned (som_ai_proxy som_equip_weapon_direct).
            "owned_weapons": [name for index, name in enumerate(WEAPON_TYPES)
                              if self.u8(0x7ECC54 + index) != 0xFF],
            "party": [self.character(i) for i in range(3)],
            "pad_bindings": [self.u8(0x7E00D9 + i) for i in range(3)],
            "enemy_slots": [self.enemy(i) for i in range(3)],
            "inventory": inventory,
            "candy_count": next((item["count"] for item in inventory
                                 if item["name"] == "candy" and item["verified"]), 0),
            "limitations": [
                "Enemy target validation covers the three native monster slots only",
                "Tile control is trusted only when three independent live actor fields agree",
                "Turbo-specific map changes still require hardware validation",
                "Companion availability alone is insufficient to force recruitment",
                "Candy quantity is decoded read-only; Turbo item-ring cursor is not verified"
            ],
        }


# Reward weights: points per GP gained and per percent of max HP lost.
GP_REWARD = 1.0
HP_PENALTY = 2.0
# A larger one-sample gold rise is treated as a misread, not a reward.
MAX_GOLD_STEP = 5000
# Stop engaging an enemy type after this net loss over this many events
# (-200 = two full HP bars more than the GP it paid, at default weights).
AVOID_SCORE = 200
AVOID_MIN_EVENTS = 5
# Samples after an enemy was last near that its kill GP is still credited to.
REWARD_ENEMY_MEMORY = 30
# Enemies count for reward bookkeeping only while on screen.
REWARD_RANGE_X, REWARD_RANGE_Y = 128, 112


def nearest_enemy_identity(state):
    """Type (+180 identity) of the nearest targetable on-screen enemy, or -1."""
    context = state.get("tile_context") or {}
    actor = context.get("actor") or {}
    best = None
    for enemy in state.get("enemy_slots") or []:
        if not (isinstance(enemy, dict) and enemy.get("active") and
                isinstance(enemy.get("identity"), int) and
                isinstance(actor.get("x_px"), int) and isinstance(enemy.get("x_px"), int)):
            continue
        dx, dy = abs(enemy["x_px"] - actor["x_px"]), abs(enemy["y_px"] - actor["y_px"])
        if dx <= REWARD_RANGE_X and dy <= REWARD_RANGE_Y:
            if best is None or dx + dy < best[0]:
                best = (dx + dy, enemy["identity"])
    return best[1] if best else -1


# Snapshots a new map id may still show the previous map's tiles (see below).
MAP_SETTLE_SAMPLES = 8


class MapLoadGuard:
    """Distrust the tile buffers for a moment after the map id changes.

    Live log (Turbo, maps 130 -> 129 and 130 -> 131): the map id at 7E00DC
    switches one or two snapshots before the work map, the map size and the
    hero position follow. Those snapshots passed the tile cross-check with the
    old map's data, so the eagle-eye scan stored map 130 under map 129 and
    learned crossings recorded tiles of the wrong map. A sample is trusted
    again once a non-field mode was seen (the loader ran), the map size
    changed, or after MAP_SETTLE_SAMPLES field samples.
    """

    def __init__(self, settle=MAP_SETTLE_SAMPLES):
        self.settle = settle
        self.map_id = None
        self.size = None
        self.loading_from = None
        self.pending = 0

    def apply(self, observation):
        """Mark observation's tile context unverified while the map loads."""
        context = observation.get("tile_context") if isinstance(observation, dict) else None
        if not isinstance(context, dict):
            return observation
        map_id, size = context.get("map_id"), context.get("map_size_tiles")
        field = context.get("game_mode") == "field"
        if self.map_id is None:
            self.map_id = map_id
        elif map_id != self.map_id:
            self.map_id, self.pending, self.loading_from = map_id, self.settle, self.size
        if self.pending:
            if not field:
                self.pending = 0
                return observation
            if size != self.loading_from:
                self.pending = 0
            else:
                self.pending -= 1
                context.update(runtime_verified=False, map_loading=True,
                               verification_error="map_loading")
                observation["player_position"] = None
                return observation
        if field and size:
            self.size = size
        return observation


def grid_cells(state):
    """{(x, y): (marker, tile_id, attributes)} of a verified 7x7 grid, absolute."""
    context = state.get("tile_context") if isinstance(state, dict) else None
    if not isinstance(context, dict) or not context.get("runtime_verified"):
        return None
    rows, ids, attrs = (context.get("passability_rows"), context.get("tile_id_rows"),
                        context.get("attribute_rows"))
    radius, size, center = (context.get("radius"), context.get("map_size_tiles"),
                            context.get("actor_tile"))
    if not (isinstance(rows, list) and isinstance(ids, list) and isinstance(attrs, list)
            and isinstance(radius, int) and isinstance(size, list) and
            isinstance(center, list)):
        return None
    cells = {}
    for row_index, (markers, id_row, attr_row) in enumerate(zip(rows, ids, attrs)):
        for column, (marker, tile_id, attributes) in enumerate(
                zip(markers, id_row.split(), attr_row.split())):
            x = (center[0] + column - radius) % size[0]
            y = (center[1] + row_index - radius) % size[1]
            cells[(x, y)] = (marker, tile_id, attributes)
    return cells


def sword_cut_signature(context, tile_id, attributes):
    """A native sword-cut descriptor scoped to its map, layer, and tile ID."""
    if not context.get("runtime_verified"):
        return None
    map_id = context.get("map_id")
    layer = (context.get("actor") or {}).get("layer")
    if not isinstance(map_id, int) or layer not in (1, 2):
        return None
    try:
        tile = int(tile_id, 16)
        values = bytes.fromhex(attributes)
    except (TypeError, ValueError):
        return None
    if not 0 <= tile < 256 or len(values) != 4 or values[2] not in (0xC1, 0xC8):
        return None
    return f"{map_id}:{layer}:{tile:02x}:{values.hex()}"


def confirmed_sword_cut(context, tile_id, attributes, learned):
    key = sword_cut_signature(context, tile_id, attributes)
    if key is None:
        return False
    # Potos Falls tile 05, documented in the decomp and exercised by a sword.
    return key in learned or (key.startswith("128:1:05:13") and key.endswith("c85f"))


def world_cell_kind(kind):
    if kind == "cuttable":
        return "blocked"  # stale atlas rows classified by shared attributes
    return "cuttable" if kind == "verified_cuttable" else kind


def detect_cuts(previous, current):
    """Native sword-cut tiles that changed to their declared replacement."""
    if not isinstance(previous, dict) or not isinstance(current, dict):
        return []
    before_context = previous.get("tile_context") or {}
    after_context = current.get("tile_context") or {}
    if (before_context.get("map_id") != after_context.get("map_id") or
            (before_context.get("actor") or {}).get("layer") !=
            (after_context.get("actor") or {}).get("layer")):
        return []
    before, after = grid_cells(previous), grid_cells(current)
    if not before or not after:
        return []
    hero = tuple(after_context["actor_tile"])
    size = after_context["map_size_tiles"]
    found = []
    for (x, y), (marker, tile_id, _) in after.items():
        old = before.get((x, y))
        if marker != "." or old is None or old[0] not in "#?" or old[1] == tile_id:
            continue
        dx = min((x - hero[0]) % size[0], (hero[0] - x) % size[0])
        dy = min((y - hero[1]) % size[1], (hero[1] - y) % size[1])
        key = sword_cut_signature(before_context, old[1], old[2])
        if dx + dy == 1 and key and tile_id.lower() == key[-2:]:
            found.append(key)
    return found


# Whip crossings (whip posts over ledges, gaps, water). The whip's box
# reaches 26-86 px ahead (som-decomp weapons-ranged.md 2), so a pull covers
# at most about five tiles; six allows for where the hero lands.
WHIP_MAX_TILES = 6
# An anchor older than this is not compared (map lag, menus, cut scenes).
WHIP_ANCHOR_S = 5.0
# Documented cuttable codes (maps.md 7): a tile with these is grass, not a post.
CUT_GROUND_CODES = (0xC1, 0xC2, 0xC8)
_WHIP_STEPS = {"step_right": (1, 0), "step_left": (-1, 0),
               "step_up": (0, -1), "step_down": (0, 1)}


def hero_airborne(state):
    """True when the hero's own tile is a wall: mid-flight over a ledge."""
    context = state.get("tile_context") if isinstance(state, dict) else None
    for cell in (context or {}).get("special_cells") or []:
        if cell.get("offset") == [0, 0] and cell.get("classification") == "blocked":
            return True
    return False


def held_weapon(state):
    party = state.get("party") if isinstance(state, dict) else None
    hero = (party or [{}])[0] or {}
    return (hero.get("weapon") or {}).get("type")


# Whip posts, recorded live on map 30 (2026-11-16, the player crossing a
# 3-tile gap both ways): the post is a solid tile with ground code b2 0xF8
# (tile A1, attributes 13 07 F8 6F) on the far side, in line with a trigger
# tile (b1 bit 7) the hero stands on to swing. The hero lands on the floor
# just past the post.
WHIP_POST_CODE = 0xF8


def is_whip_post(attributes):
    """A tile with these attribute bytes (hex string) is a known whip post."""
    try:
        values = bytes.fromhex(attributes)
    except (TypeError, ValueError):
        return False
    return len(values) == 4 and values[2] == WHIP_POST_CODE


def whip_post_signature(attributes):
    """Could a tile with these attribute bytes be a whip post?

    Ordinary walls, ledges and floors carry no ground-effect code (b2 0);
    diagonal halves, ramps and currents use 0x10-0x3F. Special tiles the
    game reacts to (cuttables 0xC1/0xC2/0xC8, maps.md 7) sit at 0x40 and up,
    so only those are kept as post candidates, grass excluded.
    """
    try:
        values = bytes.fromhex(attributes)
    except (TypeError, ValueError):
        return False
    return len(values) == 4 and values[2] >= 0x40 and values[2] not in CUT_GROUND_CODES


def _walk_length(cells, start, goal, size, limit):
    """Steps of the shortest walk over open markers, or None within limit."""
    frontier, seen = deque([(start, 0)]), {start}
    while frontier:
        position, distance = frontier.popleft()
        if position == goal:
            return distance
        if distance >= limit:
            continue
        for ox, oy in _WHIP_STEPS.values():
            nxt = ((position[0] + ox) % size[0], (position[1] + oy) % size[1])
            if nxt in seen or (cells.get(nxt) or ("?",))[0] not in ".@":
                continue
            seen.add(nxt)
            frontier.append((nxt, distance + 1))
    return None


def detect_whip_crossing(previous, current):
    """A whip pull between two grounded samples, or None.

    What a whip crossing looks like in WRAM: the hero held the whip, then
    stands two to six tiles further along one axis, and the tiles between
    hold a wall or ledge with no short walk around it in either sample's
    grid. Returns {map_id, layer, from, action, to, to_layer, to_height,
    posts}; posts are attribute strings of special tiles at either end or
    on the line (whip_post_signature), used to recognise other posts.
    """
    if not isinstance(previous, dict) or not isinstance(current, dict):
        return None
    before_context = previous.get("tile_context") or {}
    after_context = current.get("tile_context") or {}
    if (not before_context.get("runtime_verified") or not after_context.get("runtime_verified")
            or before_context.get("map_id") != after_context.get("map_id")):
        return None
    if held_weapon(previous) != "whip" or hero_airborne(previous) or hero_airborne(current):
        return None
    size = after_context.get("map_size_tiles")
    start, landing = before_context.get("actor_tile"), after_context.get("actor_tile")
    if not (isinstance(size, list) and isinstance(start, list) and isinstance(landing, list)):
        return None
    width, height = size

    def wrapped(delta, extent):
        delta %= extent
        return delta - extent if delta > extent // 2 else delta

    dx, dy = wrapped(landing[0] - start[0], width), wrapped(landing[1] - start[1], height)
    span = abs(dx) + abs(dy)
    if (dx and dy) or not 2 <= span <= WHIP_MAX_TILES:
        return None
    ox, oy = (dx // span, dy // span)
    action = next(name for name, offset in _WHIP_STEPS.items() if offset == (ox, oy))
    before, after = grid_cells(previous), grid_cells(current)
    if not before or not after:
        return None
    cells = dict(after)
    cells.update(before)   # markers seen from the start height decide
    start, landing = tuple(start), tuple(landing)

    def at(k, side=0):
        return ((start[0] + ox * k + oy * side) % width,
                (start[1] + oy * k + ox * side) % height)

    line = [at(k) for k in range(1, span)]
    if not any((cells.get(p) or ("?",))[0] in "#?" for p in line):
        return None
    if _walk_length(cells, start, landing, (width, height), span + 2) is not None:
        return None
    nearby = line + [landing, at(span + 1), at(-1)]
    nearby += [at(k, side) for k in (0, span) for side in (-1, 1)]
    posts = sorted({cells[p][2] for p in nearby
                    if p in cells and whip_post_signature(cells[p][2])})
    actor = after_context.get("actor") or {}
    return {"map_id": after_context["map_id"],
            "layer": (before_context.get("actor") or {}).get("layer"),
            "from": list(start), "action": action, "to": list(landing),
            "to_layer": actor.get("layer"), "to_height": actor.get("floor_height"),
            "posts": posts}


class ObservationHistory:
    """SQLite observations plus persistent, map-scoped tile visitation memory."""

    def __init__(self, path):
        self.path = Path(path)
        self.connection = sqlite3.connect(str(self.path))
        # Several small commits happen per decision. WAL with NORMAL sync
        # avoids a full disk flush for each one; at worst a power cut loses
        # the last few observations, never the database itself.
        self.connection.execute("PRAGMA journal_mode=WAL")
        self.connection.execute("PRAGMA synchronous=NORMAL")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS observations "
            "(id INTEGER PRIMARY KEY, ts REAL NOT NULL, action TEXT, state TEXT NOT NULL)")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS tile_visits "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, x INTEGER NOT NULL, "
            "y INTEGER NOT NULL, visits INTEGER NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,layer,x,y))")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS agent_meta "
            "(key TEXT PRIMARY KEY, value TEXT NOT NULL)")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS world_cells "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, x INTEGER NOT NULL, "
            "y INTEGER NOT NULL, kind TEXT NOT NULL, seen INTEGER NOT NULL, "
            "last_ts REAL NOT NULL, PRIMARY KEY(map_id,layer,x,y))")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS combat_samples "
            "(id INTEGER PRIMARY KEY, ts REAL NOT NULL, map_id INTEGER, "
            "enemy_slot INTEGER, action TEXT, distance_px INTEGER, hero_hp INTEGER, "
            "enemy_hp INTEGER, damage_dealt INTEGER NOT NULL, "
            "damage_taken INTEGER NOT NULL, hero_level INTEGER, enemy_id INTEGER)")
        # Older databases lack enemy_id (the enemy type); old rows stay NULL.
        columns = {row[1] for row in self.connection.execute("PRAGMA table_info(combat_samples)")}
        if "enemy_id" not in columns:
            self.connection.execute("ALTER TABLE combat_samples ADD COLUMN enemy_id INTEGER")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS places "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, x INTEGER NOT NULL, "
            "y INTEGER NOT NULL, kind TEXT NOT NULL, name TEXT NOT NULL, "
            "source TEXT NOT NULL, seen INTEGER NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,layer,x,y,kind))")
        # Multiple inns have independent verified locations and interaction
        # facing. A global safe_anchor stays for old databases but no longer
        # dictates where every future inn trip goes.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS inn_anchors "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, x INTEGER NOT NULL, "
            "y INTEGER NOT NULL, face TEXT, taught INTEGER NOT NULL, "
            "source TEXT NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,layer,x,y))")
        # Tiles the hero actually stood on. Kept apart from world_cells so a
        # later "conditional"/"blocked" grid reading (bridges switch layers)
        # can never undo proof that the tile is walkable. Layer-agnostic.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS walked_cells "
            "(map_id INTEGER NOT NULL, x INTEGER NOT NULL, y INTEGER NOT NULL, "
            "seen INTEGER NOT NULL, last_ts REAL NOT NULL, PRIMARY KEY(map_id,x,y))")
        # Collision attributes (4 bytes, hex) of conditional tiles the hero has
        # walked on. Tiles with identical attributes behave identically, so a
        # bridge crossed once makes every bridge with that signature usable.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS passable_signatures "
            "(attributes TEXT PRIMARY KEY, seen INTEGER NOT NULL, last_ts REAL NOT NULL)")
        # Attributes of tiles seen turning from blocking to open next to the
        # hero (grass cut with a weapon). Same attributes = also cuttable.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS cuttable_signatures "
            "(attributes TEXT PRIMARY KEY, seen INTEGER NOT NULL, last_ts REAL NOT NULL)")
        # Tiles that did not cut after the planner's attacks (2026-11-22:
        # trees and stones share grass's attributes, 1300c85f): never cut or
        # routed through again, whatever their signature says.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS cut_failures "
            "(map_id INTEGER NOT NULL, x INTEGER NOT NULL, y INTEGER NOT NULL, "
            "fails INTEGER NOT NULL, last_ts REAL NOT NULL, PRIMARY KEY(map_id,x,y))")
        # Whip crossings seen (som_memory.detect_whip_crossing): from this
        # tile, facing `action`, a whip swing lands the hero at (to_x, to_y).
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS whip_crossings "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, from_x INTEGER NOT NULL, "
            "from_y INTEGER NOT NULL, action TEXT NOT NULL, to_x INTEGER NOT NULL, "
            "to_y INTEGER NOT NULL, to_layer INTEGER, to_height INTEGER, "
            "seen INTEGER NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,layer,from_x,from_y,action))")
        # Attributes of special tiles at the ends of a whip crossing (posts).
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS whip_post_signatures "
            "(attributes TEXT PRIMARY KEY, seen INTEGER NOT NULL, last_ts REAL NOT NULL)")
        # 7x7 tile-ID patterns around taught inns, to recognise lookalikes.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS place_patterns "
            "(kind TEXT NOT NULL, map_id INTEGER NOT NULL, pattern TEXT NOT NULL, "
            "PRIMARY KEY(kind,map_id))")
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS map_edges "
            "(from_map INTEGER NOT NULL, to_map INTEGER NOT NULL, layer INTEGER, "
            "x INTEGER NOT NULL, y INTEGER NOT NULL, action TEXT, "
            "seen INTEGER NOT NULL, last_ts REAL NOT NULL, PRIMARY KEY(from_map,to_map))")
        # Exit tiles of each visited map, from the ROM exit table applied to
        # the live work map (replaced on every visit: story flags change them).
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS map_exits "
            "(map_id INTEGER NOT NULL, layer INTEGER NOT NULL, x INTEGER NOT NULL, "
            "y INTEGER NOT NULL, tile_id INTEGER NOT NULL, to_map INTEGER NOT NULL, "
            "to_x INTEGER, to_y INTEGER, to_layer INTEGER, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,layer,x,y))")
        # Runtime cross-check of the ROM exit table (Turbo is a ROM hack):
        # crossings whose trigger tile predicted the map really entered.
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS rom_exit_checks "
            "(from_map INTEGER NOT NULL, tile_id INTEGER NOT NULL, "
            "predicted INTEGER NOT NULL, confirmed INTEGER NOT NULL, "
            "contradicted INTEGER NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(from_map,tile_id))")
        # Reward ledger: GP gained (reward) and HP lost (penalty) per map and
        # per nearest enemy type (-1 = no enemy on screen).
        self.connection.execute(
            "CREATE TABLE IF NOT EXISTS reward_ledger "
            "(map_id INTEGER NOT NULL, enemy_id INTEGER NOT NULL, "
            "hp_lost INTEGER NOT NULL, gold_gained INTEGER NOT NULL, "
            "score REAL NOT NULL, events INTEGER NOT NULL, last_ts REAL NOT NULL, "
            "PRIMARY KEY(map_id,enemy_id))")
        self.connection.commit()
        self._reward_previous = None
        self._reward_enemy = None
        self.rom_tables = None
        self._world_grid = None          # (tables, WorldGrid) built on first use
        self._last_verified_state = None
        self._last_verified = None
        self._anchor_misses = 0
        if not self.connection.execute("SELECT 1 FROM map_edges LIMIT 1").fetchone():
            self._backfill_edges()
        self._normalize_edge_steps()

    def _normalize_edge_steps(self):
        """Repair edges learned before walk_step: dash/plain directions become
        step_*, and a NULL reverse of a stepped crossing gets the opposite step."""
        original = {(f, t): a for f, t, a in self.connection.execute(
            "SELECT from_map,to_map,action FROM map_edges")}
        steps = {edge: walk_step(action) for edge, action in original.items()}
        changed = False
        for (from_map, to_map), action in steps.items():
            if action is None:
                action = OPPOSITE_STEP.get(steps.get((to_map, from_map)))
            if action != original[(from_map, to_map)]:
                self.connection.execute(
                    "UPDATE map_edges SET action=? WHERE from_map=? AND to_map=?",
                    (action, from_map, to_map))
                changed = True
        if changed:
            self.connection.commit()

    @staticmethod
    def _verified_position(state, action):
        context = state.get("tile_context") if isinstance(state, dict) else None
        if not isinstance(context, dict) or not context.get("runtime_verified"):
            return None
        tile, actor = context.get("actor_tile"), context.get("actor") or {}
        if not isinstance(tile, list) or len(tile) != 2:
            return None
        return {"map_id": context.get("map_id"), "layer": actor.get("layer"),
                "target": list(tile), "action": action}

    def _learn_edge(self, previous, current):
        """Store both directions of one observed map crossing.

        Kept outside the trimmed observation log so a route home learned an
        hour ago is still known after thousands of later decisions.
        """
        if not previous or not current or previous["map_id"] == current["map_id"]:
            return
        now = time.time()
        # A real crossing proves the edge, whatever an earlier run rejected.
        rejected = self.rejected_edges()
        crossed = {f"{previous['map_id']}>{current['map_id']}",
                   f"{current['map_id']}>{previous['map_id']}"}
        if rejected & crossed:
            self.set_agent_state("rejected_edges", sorted(rejected - crossed))
        step = walk_step(previous["action"])
        reverse = OPPOSITE_STEP.get(step)
        for origin, destination, action in (
                (previous, current["map_id"], step),
                (current, previous["map_id"], reverse)):
            self.connection.execute(
                "INSERT INTO map_edges(from_map,to_map,layer,x,y,action,seen,last_ts) "
                "VALUES(?,?,?,?,?,?,1,?) ON CONFLICT(from_map,to_map) DO UPDATE SET "
                "layer=excluded.layer,x=excluded.x,y=excluded.y,action=excluded.action,"
                "seen=seen+1,last_ts=excluded.last_ts",
                (origin["map_id"], destination, origin["layer"], *origin["target"],
                 action, now))

    def _backfill_edges(self):
        rows = self.connection.execute(
            "SELECT action,state FROM observations ORDER BY id ASC").fetchall()
        previous = None
        for action, encoded in rows:
            current = self._verified_position(json.loads(encoded), action)
            self._learn_edge(previous, current)
            previous = current or previous
        self.connection.commit()

    def record(self, state, action=None):
        current = self._verified_position(state, action)
        party = state.get("party") or [] if isinstance(state, dict) else []
        hero = party[0] if party else {}
        # A KO/respawn or service restart is not a walked exit. Never join a
        # fresh process to a persisted last position from another game session.
        if hero.get("hp") == 0:
            self._last_verified = self._last_verified_state = None
        if current is not None and self._last_verified_state is not None:
            old_party = self._last_verified_state.get("party") or []
            old_hero = old_party[0] if old_party else {}
            if (self._last_verified["map_id"] != current["map_id"] and
                    isinstance(hero.get("hp"), int) and isinstance(old_hero.get("hp"), int) and
                    hero["hp"] > old_hero["hp"]):
                self._last_verified = self._last_verified_state = None
        if (current is not None and self._last_verified is not None and
                current["map_id"] != self._last_verified["map_id"]):
            self.check_rom_crossing(self._last_verified_state, current["map_id"])
        self._learn_edge(self._last_verified, current)
        if current is not None:
            self._last_verified = current
            self._last_verified_state = state
        self.connection.execute(
            "INSERT INTO observations(ts,action,state) VALUES(?,?,?)",
            (time.time(), action, json.dumps(state, separators=(",", ":"))))
        self.connection.execute(
            "DELETE FROM observations WHERE id NOT IN "
            "(SELECT id FROM observations ORDER BY id DESC LIMIT 5000)")
        self.connection.commit()

    def recent(self, limit=3):
        rows = self.connection.execute(
            "SELECT action,state FROM observations ORDER BY id DESC LIMIT ?",
            (min(max(int(limit), 1), 20),)).fetchall()
        return [{"action": action, "state": json.loads(state)} for action, state in reversed(rows)]

    def remember_position(self, state):
        """Count a verified tile once per arrival, not once per AI tick."""
        context = state.get("tile_context") if isinstance(state, dict) else None
        if not isinstance(context, dict) or not context.get("runtime_verified"):
            return False
        tile = context.get("actor_tile")
        actor = context.get("actor")
        if not (isinstance(tile, list) and len(tile) == 2 and isinstance(actor, dict)):
            return False
        position = [context.get("map_id"), actor.get("layer"), tile[0], tile[1]]
        encoded = json.dumps(position, separators=(",", ":"))
        row = self.connection.execute(
            "SELECT value FROM agent_meta WHERE key='last_position'").fetchone()
        if row and row[0] == encoded:
            return False
        now = time.time()
        if row:
            previous = json.loads(row[0])
            if previous[0] != position[0]:
                self.remember_place(previous[0], previous[1], previous[2], previous[3],
                                    "exit", f"exit to map {position[0]}", "map_transition")
                self.remember_place(position[0], position[1], position[2], position[3],
                                    "entrance", f"entrance from map {previous[0]}",
                                    "map_transition")
        self.connection.execute(
            "INSERT INTO tile_visits(map_id,layer,x,y,visits,last_ts) VALUES(?,?,?,?,1,?) "
            "ON CONFLICT(map_id,layer,x,y) DO UPDATE SET "
            "visits=visits+1,last_ts=excluded.last_ts",
            (*position, now))
        self.connection.execute(
            "INSERT INTO agent_meta(key,value) VALUES('last_position',?) "
            "ON CONFLICT(key) DO UPDATE SET value=excluded.value", (encoded,))
        self.connection.commit()
        return True

    def remember_place(self, map_id, layer, x, y, kind, name, source="observed"):
        """Store a higher-level landmark independently from raw collision tiles."""
        if not all(isinstance(value, int) for value in (map_id, layer, x, y)):
            return False
        now = time.time()
        self.connection.execute(
            "INSERT INTO places(map_id,layer,x,y,kind,name,source,seen,last_ts) "
            "VALUES(?,?,?,?,?,?,?,1,?) ON CONFLICT(map_id,layer,x,y,kind) DO UPDATE SET "
            "name=excluded.name,source=excluded.source,seen=seen+1,last_ts=excluded.last_ts",
            (map_id, layer, x, y, str(kind), str(name), str(source), now))
        self.connection.commit()
        self.export_map_json()
        return True

    def place_summary(self, map_id=None):
        query = "SELECT map_id,layer,x,y,kind,name,source,seen FROM places"
        values = ()
        if map_id is not None:
            query += " WHERE map_id=?"
            values = (map_id,)
        query += " ORDER BY map_id,kind,y,x"
        return [{"map_id": row[0], "layer": row[1], "x": row[2], "y": row[3],
                 "kind": row[4], "name": row[5], "source": row[6], "seen": row[7]}
                for row in self.connection.execute(query, values).fetchall()]

    def export_map_json(self, path=None):
        """Export a human-readable, model-readable atlas beside the SQLite DB."""
        destination = Path(path) if path else self.path.with_suffix(".map.json")
        maps = {}
        for map_id, layer, x, y, kind, seen in self.connection.execute(
                "SELECT map_id,layer,x,y,kind,seen FROM world_cells "
                "ORDER BY map_id,layer,y,x"):
            entry = maps.setdefault(str(map_id), {"known_cells": [], "places": []})
            entry["known_cells"].append(
                {"layer": layer, "x": x, "y": y, "kind": world_cell_kind(kind), "seen": seen})
        for place in self.place_summary():
            maps.setdefault(str(place["map_id"]),
                            {"known_cells": [], "places": []})["places"].append(place)
        payload = {"format": "flxtr-som-atlas-v1", "maps": maps}
        temporary = destination.with_suffix(destination.suffix + ".tmp")
        temporary.write_text(json.dumps(payload, indent=2, sort_keys=True) + "\n",
                             encoding="utf-8")
        temporary.replace(destination)
        return destination

    def visit_count(self, map_id, layer, x, y):
        row = self.connection.execute(
            "SELECT visits FROM tile_visits WHERE map_id=? AND layer=? AND x=? AND y=?",
            (map_id, layer, x, y)).fetchone()
        return row[0] if row else 0

    def remember_world(self, state):
        """Merge the verified nearby collision grid into persistent map memory."""
        context = state.get("tile_context") if isinstance(state, dict) else None
        if not isinstance(context, dict) or not context.get("runtime_verified"):
            return 0
        rows, radius = context.get("passability_rows"), context.get("radius")
        size, center, actor = (context.get("map_size_tiles"),
                               context.get("actor_tile"), context.get("actor"))
        if not (isinstance(rows, list) and isinstance(radius, int) and
                isinstance(size, list) and len(size) == 2 and
                isinstance(center, list) and len(center) == 2 and
                isinstance(actor, dict)):
            return 0
        width, height = size
        if not (isinstance(width, int) and width > 0 and
                isinstance(height, int) and height > 0):
            return 0
        kinds = {".": "open", "@": "open", "#": "blocked", "?": "conditional"}
        # Height-independent kinds (som-decomp rules); the passability markers
        # above are relative to the hero's current height and are only the
        # fallback for observations without terrain rows.
        terrain_kinds = {"#": "blocked", "1": "h1", "2": "h2", "=": "pass",
                         ".": "open", "!": "open", "?": "conditional"}
        terrain_rows = context.get("terrain_rows")
        proven = self.passable_signatures()
        cuttable = self.cuttable_signatures()
        failed = self.failed_cut_tiles(context["map_id"])
        attribute_rows = context.get("attribute_rows") or []
        tile_id_rows = context.get("tile_id_rows") or []
        special = {tuple(cell["offset"]): cell.get("attributes")
                   for cell in context.get("special_cells") or []
                   if isinstance(cell.get("offset"), list)}
        now, learned = time.time(), 0
        for row_index, row in enumerate(rows):
            if not isinstance(row, str):
                continue
            attrs = attribute_rows[row_index].split() if row_index < len(attribute_rows) else []
            ids = tile_id_rows[row_index].split() if row_index < len(tile_id_rows) else []
            for column, marker in enumerate(row):
                kind = kinds.get(marker)
                if kind is None:
                    continue
                if (isinstance(terrain_rows, list) and row_index < len(terrain_rows) and
                        column < len(terrain_rows[row_index])):
                    kind = terrain_kinds.get(terrain_rows[row_index][column], kind)
                if (kind == "conditional" and
                        special.get((column - radius, row_index - radius)) in proven):
                    kind = "open"
                x = (center[0] + column - radius) % width
                y = (center[1] + row_index - radius) % height
                if (kind in ("blocked", "conditional", "h1", "h2") and (x, y) not in failed and
                        column < min(len(attrs), len(ids)) and
                        confirmed_sword_cut(context, ids[column], attrs[column], cuttable)):
                    kind = "verified_cuttable"
                self.connection.execute(
                    "INSERT INTO world_cells(map_id,layer,x,y,kind,seen,last_ts) "
                    "VALUES(?,?,?,?,?,1,?) ON CONFLICT(map_id,layer,x,y) DO UPDATE SET "
                    "kind=excluded.kind,seen=seen+1,last_ts=excluded.last_ts",
                    (context["map_id"], actor["layer"], x, y, kind, now))
                learned += 1
        self.connection.commit()
        return learned

    def known_cells(self, map_id, layer):
        rows = self.connection.execute(
            "SELECT x,y,kind FROM world_cells WHERE map_id=? AND layer=?",
            (map_id, layer)).fetchall()
        cells = {(x, y): world_cell_kind(kind) for x, y, kind in rows}
        # Standing on a tile proves it walkable, but not its height: a walked
        # bridge deck relabelled "open" (height 0) let routes step from the
        # deck onto height-2 banks the game refuses, so the hero swung
        # left/right between two tiles whose routes disagreed. Keep observed
        # height kinds; upgrade only tiles that looked impassable, and keep
        # the arrival height on them like a bridge deck does.
        for position in self.walked_cells(map_id):
            if cells.get(position) not in WALKABLE_KINDS:
                cells[position] = "pass"
        for position in self.failed_cut_tiles(map_id):      # stored before it failed
            if cells.get(position) == "cuttable":
                cells[position] = "blocked"
        return cells

    @staticmethod
    def walk_position(state):
        """(map, x, y) under the hero in field mode, even if the tile-ID
        cross-check failed (it does on some bridges); None otherwise."""
        context = state.get("tile_context") if isinstance(state, dict) else None
        if (not isinstance(context, dict) or context.get("game_mode") != "field" or
                context.get("map_loading")):
            return None
        tile = context.get("actor_tile")
        if not isinstance(tile, list) or len(tile) != 2:
            return None
        return context.get("map_id"), tile[0], tile[1]

    def remember_walk(self, state):
        position = self.walk_position(state)
        if position is None:
            return False
        context = state["tile_context"]
        for cell in context.get("special_cells") or []:
            if (cell.get("offset") == [0, 0] and cell.get("classification") == "conditional"
                    and isinstance(cell.get("attributes"), str)):
                self.connection.execute(
                    "INSERT INTO passable_signatures(attributes,seen,last_ts) VALUES(?,1,?) "
                    "ON CONFLICT(attributes) DO UPDATE SET seen=seen+1,last_ts=excluded.last_ts",
                    (cell["attributes"], time.time()))
        self.connection.execute(
            "INSERT INTO walked_cells(map_id,x,y,seen,last_ts) VALUES(?,?,?,1,?) "
            "ON CONFLICT(map_id,x,y) DO UPDATE SET seen=seen+1,last_ts=excluded.last_ts",
            (*position, time.time()))
        self.connection.commit()
        return True

    def learn_cuts(self, state):
        """Compare with the previous observation; store newly seen cut tiles."""
        previous, self._previous_state = getattr(self, "_previous_state", None), state
        learned = detect_cuts(previous, state)
        for attributes in learned:
            self.connection.execute(
                "INSERT INTO cuttable_signatures(attributes,seen,last_ts) VALUES(?,1,?) "
                "ON CONFLICT(attributes) DO UPDATE SET seen=seen+1,last_ts=excluded.last_ts",
                (attributes, time.time()))
        if learned:
            self.connection.commit()
        return learned

    def learn_whip_crossings(self, state, clock=time.monotonic):
        """Compare with the last grounded sample; store a whip crossing seen.

        Mid-flight samples (hero over a wall) are skipped so the comparison
        spans the whole pull, from the tile swung from to the landing tile.
        """
        context = state.get("tile_context") if isinstance(state, dict) else None
        if (not isinstance(context, dict) or not context.get("runtime_verified") or
                hero_airborne(state)):
            return None
        now = clock()
        anchor = getattr(self, "_whip_anchor", None)
        self._whip_anchor = (state, now)
        if anchor is None or now - anchor[1] > WHIP_ANCHOR_S:
            return None
        crossing = detect_whip_crossing(anchor[0], state)
        if crossing is not None:
            self.remember_whip_crossing(crossing)
        return crossing

    def remember_whip_crossing(self, crossing):
        stamp = time.time()
        self.connection.execute(
            "INSERT INTO whip_crossings(map_id,layer,from_x,from_y,action,to_x,to_y,"
            "to_layer,to_height,seen,last_ts) VALUES(?,?,?,?,?,?,?,?,?,1,?) "
            "ON CONFLICT(map_id,layer,from_x,from_y,action) DO UPDATE SET "
            "to_x=excluded.to_x,to_y=excluded.to_y,to_layer=excluded.to_layer,"
            "to_height=excluded.to_height,seen=seen+1,last_ts=excluded.last_ts",
            (crossing["map_id"], crossing["layer"], *crossing["from"], crossing["action"],
             *crossing["to"], crossing.get("to_layer"), crossing.get("to_height"), stamp))
        for attributes in crossing.get("posts") or ():
            self.connection.execute(
                "INSERT INTO whip_post_signatures(attributes,seen,last_ts) VALUES(?,1,?) "
                "ON CONFLICT(attributes) DO UPDATE SET seen=seen+1,last_ts=excluded.last_ts",
                (attributes, stamp))
        self.connection.commit()

    def whip_crossings(self, map_id, layer):
        """[{from, action, to, to_layer, to_height}] learned on this map and layer."""
        return [{"from": (fx, fy), "action": action, "to": (tx, ty),
                 "to_layer": to_layer, "to_height": to_height}
                for fx, fy, action, tx, ty, to_layer, to_height in self.connection.execute(
                    "SELECT from_x,from_y,action,to_x,to_y,to_layer,to_height "
                    "FROM whip_crossings WHERE map_id=? AND layer=?", (map_id, layer))]

    def whip_post_signatures(self):
        return {row[0] for row in self.connection.execute(
            "SELECT attributes FROM whip_post_signatures")}

    def remember_cut_failure(self, map_id, x, y):
        self.connection.execute(
            "INSERT INTO cut_failures(map_id,x,y,fails,last_ts) VALUES(?,?,?,1,?) "
            "ON CONFLICT(map_id,x,y) DO UPDATE SET fails=fails+1,last_ts=excluded.last_ts",
            (map_id, x, y, time.time()))
        self.connection.commit()

    def failed_cut_tiles(self, map_id):
        return {(x, y) for x, y in self.connection.execute(
            "SELECT x,y FROM cut_failures WHERE map_id=?", (map_id,))}

    def cuttable_signatures(self):
        return {row[0] for row in self.connection.execute(
            "SELECT attributes FROM cuttable_signatures")}

    def passable_signatures(self):
        return {row[0] for row in self.connection.execute(
            "SELECT attributes FROM passable_signatures")}

    def remember_pattern(self, kind, state):
        context = state.get("tile_context") or {}
        rows = context.get("tile_id_rows")
        if not isinstance(rows, list) or not context.get("runtime_verified"):
            return False
        self.connection.execute(
            "INSERT INTO place_patterns(kind,map_id,pattern) VALUES(?,?,?) "
            "ON CONFLICT(kind,map_id) DO UPDATE SET pattern=excluded.pattern",
            (kind, context["map_id"], json.dumps(rows)))
        self.connection.commit()
        return True

    def looks_like(self, kind, state, threshold=0.8):
        """Fraction-matched taught pattern of this kind on another map, or None."""
        context = state.get("tile_context") or {}
        rows = context.get("tile_id_rows")
        if not isinstance(rows, list) or not context.get("runtime_verified"):
            return None
        here = [cell for row in rows for cell in row.split()]
        best = None
        for map_id, encoded in self.connection.execute(
                "SELECT map_id,pattern FROM place_patterns WHERE kind=?", (kind,)):
            if map_id == context.get("map_id"):
                continue
            known = [cell for row in json.loads(encoded) for cell in row.split()]
            if len(known) != len(here):
                continue
            score = sum(a == b for a, b in zip(here, known)) / len(here)
            if score >= threshold and (best is None or score > best):
                best = score
        return best

    def walked_cells(self, map_id):
        return {(x, y) for x, y in self.connection.execute(
            "SELECT x,y FROM walked_cells WHERE map_id=?", (map_id,))}

    def get_agent_state(self, key):
        row = self.connection.execute(
            "SELECT value FROM agent_meta WHERE key=?", (key,)).fetchone()
        return json.loads(row[0]) if row else None

    def set_agent_state(self, key, value):
        if value is None:
            self.connection.execute("DELETE FROM agent_meta WHERE key=?", (key,))
        else:
            self.connection.execute(
                "INSERT INTO agent_meta(key,value) VALUES(?,?) "
                "ON CONFLICT(key) DO UPDATE SET value=excluded.value",
                (key, json.dumps(value, separators=(",", ":"))))
        self.connection.commit()

    @staticmethod
    def _safe_position(state):
        """Return a verified position suitable for a recovery anchor."""
        context = state.get("tile_context") if isinstance(state, dict) else None
        party = state.get("party") or [] if isinstance(state, dict) else []
        hero = party[0] if party else {}
        tile = context.get("actor_tile") if isinstance(context, dict) else None
        actor = context.get("actor") if isinstance(context, dict) else None
        enemies = [enemy for enemy in state.get("enemy_slots", [])
                   if isinstance(enemy, dict) and enemy.get("active")]
        if (not isinstance(context, dict) or not context.get("runtime_verified") or
                not isinstance(tile, list) or len(tile) != 2 or
                not isinstance(actor, dict) or enemies or
                not hero.get("max_hp") or hero.get("hp") != hero.get("max_hp")):
            return None
        return {"map_id": context.get("map_id"), "layer": actor.get("layer"),
                "target": list(tile)}

    def _remember_inn_anchor(self, anchor, source):
        """Persist one proven inn/recovery location without erasing others."""
        if not (isinstance(anchor, dict) and
                all(isinstance(anchor.get(field), int) for field in ("map_id", "layer")) and
                isinstance(anchor.get("target"), list) and
                len(anchor["target"]) == 2 and
                all(isinstance(value, int) for value in anchor["target"])):
            return
        taught = bool(anchor.get("taught") and anchor.get("face") in
                      ("step_up", "step_down", "step_left", "step_right"))
        self.connection.execute(
            "INSERT INTO inn_anchors "
            "(map_id,layer,x,y,face,taught,source,last_ts) VALUES(?,?,?,?,?,?,?,?) "
            "ON CONFLICT(map_id,layer,x,y) DO UPDATE SET "
            "face=CASE WHEN excluded.taught THEN excluded.face ELSE inn_anchors.face END,"
            "taught=MAX(inn_anchors.taught,excluded.taught),"
            "source=CASE WHEN excluded.taught THEN excluded.source ELSE inn_anchors.source END,"
            "last_ts=excluded.last_ts",
            (anchor["map_id"], anchor["layer"], *anchor["target"],
             anchor.get("face") if taught else None, int(taught), source, time.time()))
        self.connection.commit()

    def known_inns(self):
        """Known inn locations, including a taught inn from pre-migration data.

        A generic full-health safe point is NOT proof of an inn. It is
        deliberately excluded from the executable inn list.
        """
        inns = {}
        for map_id, layer, x, y, face, taught in self.connection.execute(
                "SELECT map_id,layer,x,y,face,taught FROM inn_anchors"):
            inns[(map_id, layer, x, y)] = {
                "map_id": map_id, "layer": layer, "target": [x, y],
                **({"face": face, "taught": True} if taught and face else {})}
        # Old history used the places atlas to record health-confirmed
        # recovery locations, but held only one active anchor in agent_meta.
        # Recover those earlier town discoveries without inventing a facing.
        for map_id, layer, x, y in self.connection.execute(
                "SELECT map_id,layer,x,y FROM places "
                "WHERE kind='inn' AND source='health_increase'"):
            inns.setdefault((map_id, layer, x, y), {
                "map_id": map_id, "layer": layer, "target": [x, y]})
        legacy = self.get_agent_state("safe_anchor")
        if (isinstance(legacy, dict) and legacy.get("taught") and
                legacy.get("face") in ("step_up", "step_down", "step_left", "step_right")):
            target = legacy.get("target")
            if (isinstance(target, list) and len(target) == 2 and
                    all(isinstance(v, int) for v in target) and
                    isinstance(legacy.get("map_id"), int) and
                    isinstance(legacy.get("layer"), int)):
                self._remember_inn_anchor(legacy, "legacy_taught")
                inns[(legacy["map_id"], legacy["layer"], *target)] = dict(legacy)
        return list(inns.values())

    def select_inn(self, current_map, require_taught=True, current_layer=None):
        """Prefer the current town's known inn; otherwise shortest learned trip.

        Only a taught inn may be used by the automated innkeeper macro. An
        unreachable inn is never returned merely because it was visited.
        """
        choices = []
        for anchor in self.known_inns():
            if require_taught and not anchor.get("taught"):
                continue
            if anchor["map_id"] == current_map and (current_layer is None or
                    anchor["layer"] == current_layer):
                hops = 0
            elif anchor["map_id"] == current_map:
                continue  # no proof of a route between floors within one map
            else:
                path = self.map_path(current_map, anchor["map_id"])
                if path is None:
                    continue
                hops = len(path) - 1
            choices.append((hops, 0 if anchor.get("taught") else 1,
                            anchor["map_id"], anchor["layer"],
                            *anchor["target"], anchor))
        return min(choices)[-1] if choices else None

    def safe_anchor(self):
        """Return the learned inn/safe position, bootstrapping old runs once."""
        anchor = self.get_agent_state("safe_anchor")
        if isinstance(anchor, dict):
            return anchor
        # Scanning the log is expensive; retry only occasionally.
        self._anchor_misses += 1
        if self._anchor_misses % 200 != 1:
            return None
        # Prefer an early full-health, enemy-free Potos observation. This makes
        # existing training databases useful immediately without hardcoding a
        # doorway coordinate. A later observed heal replaces it with the real
        # recovery location.
        fallback = None
        potos_fallback = None
        rows = self.connection.execute(
            "SELECT state FROM observations ORDER BY id ASC LIMIT 5000").fetchall()
        for (encoded,) in rows:
            state = json.loads(encoded)
            context = state.get("tile_context") or {}
            actor = context.get("actor") or {}
            tile = context.get("actor_tile")
            if (potos_fallback is None and context.get("runtime_verified") and
                    context.get("map_id") == 131 and isinstance(tile, list) and
                    len(tile) == 2 and isinstance(actor.get("layer"), int)):
                potos_fallback = {"map_id": 131, "layer": actor["layer"],
                                  "target": list(tile)}
            candidate = self._safe_position(state)
            if candidate is None:
                continue
            fallback = fallback or candidate
            if candidate.get("map_id") == 131:
                fallback = candidate
                break
        fallback = fallback or potos_fallback
        if fallback is not None:
            self.set_agent_state("safe_anchor", fallback)
            self.remember_place(fallback["map_id"], fallback["layer"],
                                *fallback["target"], "safe", "learned safe return point",
                                "full_health_observation")
        return fallback

    def remember_recovery(self, state):
        """Learn the exact inn tile when health rises in an enemy-free area."""
        party = state.get("party") or [] if isinstance(state, dict) else []
        hero = party[0] if party else {}
        previous = self.get_agent_state("health_previous") or {}
        candidate = self._safe_position(state)
        candy = state.get("candy_count") if isinstance(state, dict) else None
        used_candy = (isinstance(candy, int) and isinstance(previous.get("candy"), int) and
                      candy < previous["candy"])
        anchor = self.get_agent_state("safe_anchor")
        taught = isinstance(anchor, dict) and anchor.get("taught")
        # A Candy heal is not an inn, and a taught inn is never replaced.
        healed = (candidate is not None and not used_candy and
                  isinstance(previous.get("hp"), int) and
                  isinstance(hero.get("hp"), int) and hero["hp"] > previous["hp"])
        if healed:
            # A recovery in another town is a new independent landmark, not a
            # reason to forget the innkeeper previously taught in Potos.
            self._remember_inn_anchor(candidate, "health_increase")
            if not taught:
                self.set_agent_state("safe_anchor", candidate)
            self.remember_place(candidate["map_id"], candidate["layer"],
                                *candidate["target"], "inn", "observed recovery point",
                                "health_increase")
        self.set_agent_state("health_previous", {"hp": hero.get("hp"),
                                                   "max_hp": hero.get("max_hp"),
                                                   "candy": candy})
        return candidate if healed else None

    def teach_inn(self, state, face):
        """Store the tile in front of the innkeeper shown by the player."""
        position = self._verified_position(state, None)
        if position is None:
            raise ValueError("the tile under the hero is not runtime-verified")
        if face not in ("step_up", "step_down", "step_left", "step_right"):
            raise ValueError(f"unknown facing {face!r}")
        anchor = {"map_id": position["map_id"], "layer": position["layer"],
                  "target": position["target"], "face": face, "taught": True}
        self.set_agent_state("safe_anchor", anchor)
        self._remember_inn_anchor(anchor, "player_demonstration")
        self.remember_pattern("inn", state)
        self.remember_place(anchor["map_id"], anchor["layer"], *anchor["target"],
                            "inn", "taught innkeeper tile", "player_demonstration")
        return anchor

    def teach_cannon(self, state, face):
        """Store the tile in front of a cannon NPC (one per map)."""
        position = self._verified_position(state, None)
        if position is None:
            raise ValueError("the tile under the hero is not runtime-verified")
        if face not in ("step_up", "step_down", "step_left", "step_right"):
            raise ValueError(f"unknown facing {face!r}")
        anchor = {"map_id": position["map_id"], "layer": position["layer"],
                  "target": position["target"], "face": face, "taught": True}
        cannons = [c for c in self.cannons() if c.get("map_id") != anchor["map_id"]]
        self.set_agent_state("cannons", cannons + [anchor])
        self.remember_place(anchor["map_id"], anchor["layer"], *anchor["target"],
                            "cannon", "taught cannon NPC tile", "player_demonstration")
        return anchor

    def cannons(self):
        cannons = self.get_agent_state("cannons")
        return [dict(c) for c in cannons] if isinstance(cannons, list) else []

    def record_cannon_flight(self, flight):
        """Remember one ride's landing (default destination) on its cannon."""
        cannons = self.cannons()
        for cannon in cannons:
            if cannon.get("map_id") == flight["from_map"]:
                lands = set(cannon.get("lands_on") or []) | {flight["to_map"]}
                cannon["lands_on"] = sorted(lands)
                if flight.get("heard"):
                    cannon["heard"] = flight["heard"][-40:]
        self.set_agent_state("cannons", cannons)
        return cannons

    def teach_shop(self, state, face, buttons, price, gold):
        """Store the shopkeeper tile, facing, recorded purchase and gold byte."""
        position = self._verified_position(state, None)
        if position is None:
            raise ValueError("the tile under the hero is not runtime-verified")
        shop = {"map_id": position["map_id"], "layer": position["layer"],
                "target": position["target"], "face": face, "buttons": list(buttons),
                "price": int(price), "item": "candy", "taught": True}
        self.set_agent_state("shop", shop)
        self.set_agent_state("gold", gold)
        self.remember_place(shop["map_id"], shop["layer"], *shop["target"],
                            "shop", "taught Candy shop", "player_demonstration")
        return shop

    def return_waypoint(self, current_map, target_map):
        """First exit on the shortest learned chain of maps to target_map."""
        edges = {}
        rejected = self.rejected_edges()
        for from_map, to_map, layer, x, y, action in self.connection.execute(
                "SELECT from_map,to_map,layer,x,y,action FROM map_edges"):
            if f"{from_map}>{to_map}" in rejected:
                continue
            edges.setdefault(from_map, []).append((to_map, layer, x, y, action))
        first_hop = {current_map: None}
        queue = deque([current_map])
        while queue:
            here = queue.popleft()
            for to_map, layer, x, y, action in edges.get(here, []):
                if to_map in first_hop:
                    continue
                first_hop[to_map] = first_hop[here] or {
                    "map_id": current_map, "layer": layer, "target": [x, y],
                    "action": action, "next_map": to_map}
                if to_map == target_map:
                    return dict(first_hop[to_map])
                queue.append(to_map)
        return self._scan_return_waypoint(current_map, target_map)

    # --- Reward: GP gained is good, HP lost is bad --------------------------

    def record_reward(self, state, gold, gp_weight=GP_REWARD, hp_weight=HP_PENALTY):
        """Score the change since the previous sample and book it.

        gold: current GP from the calibrated address, or None (uncalibrated:
        GP is then not rewarded, HP loss is still penalized). Returns
        {"score", "hp_lost", "gold_gained", "map_id", "enemy_id"} when
        something was scored, else None. Only settled field samples with
        plausible HP count; HP gains and GP spending are neither.
        """
        context = state.get("tile_context") if isinstance(state, dict) else None
        party = state.get("party") if isinstance(state, dict) else None
        hero = party[0] if isinstance(party, list) and party else {}
        if (not isinstance(context, dict) or context.get("game_mode") != "field" or
                context.get("map_loading") or not hero.get("hp_plausible", True) or
                not isinstance(hero.get("hp"), int) or not hero.get("max_hp")):
            self._reward_previous = None
            return None
        current = {"map_id": context.get("map_id"), "hp": hero["hp"],
                   "max_hp": hero["max_hp"], "gold": gold}
        near = nearest_enemy_identity(state)
        if near >= 0:
            self._reward_enemy = (near, REWARD_ENEMY_MEMORY)
        elif self._reward_enemy is not None:
            identity, left = self._reward_enemy
            self._reward_enemy = (identity, left - 1) if left > 1 else None
        previous, self._reward_previous = self._reward_previous, current
        if previous is None or previous["max_hp"] != current["max_hp"]:
            return None          # level-up or first sample: no comparison
        hp_lost = max(0, previous["hp"] - current["hp"])
        gold_gained = 0
        if isinstance(gold, int) and isinstance(previous["gold"], int):
            step = gold - previous["gold"]
            if 0 < step <= MAX_GOLD_STEP:
                gold_gained = step
        if not hp_lost and not gold_gained:
            return None
        score = gold_gained * gp_weight - hp_lost * 100.0 / current["max_hp"] * hp_weight
        enemy_id = near
        if enemy_id < 0 and gold_gained and self._reward_enemy is not None:
            # Kill GP arrives after the monster has left its slot.
            enemy_id = self._reward_enemy[0]
        self.connection.execute(
            "INSERT INTO reward_ledger VALUES(?,?,?,?,?,1,?) "
            "ON CONFLICT(map_id,enemy_id) DO UPDATE SET hp_lost=hp_lost+excluded.hp_lost,"
            "gold_gained=gold_gained+excluded.gold_gained,score=score+excluded.score,"
            "events=events+1,last_ts=excluded.last_ts",
            (current["map_id"], enemy_id, hp_lost, gold_gained, score, time.time()))
        self.connection.commit()
        return {"score": score, "hp_lost": hp_lost, "gold_gained": gold_gained,
                "map_id": current["map_id"], "enemy_id": enemy_id}

    def unprofitable_enemies(self, threshold=AVOID_SCORE, min_events=AVOID_MIN_EVENTS):
        """Enemy types whose fights cost clearly more HP than the GP they paid."""
        return {enemy for enemy, score, events in self.connection.execute(
            "SELECT enemy_id,SUM(score),SUM(events) FROM reward_ledger "
            "WHERE enemy_id>=0 GROUP BY enemy_id")
            if events >= min_events and score <= -threshold}

    def reward_summary(self, limit=4):
        """Compact per-map lines for the Qwen director, best maps first."""
        rows = self.connection.execute(
            "SELECT map_id,SUM(gold_gained),SUM(hp_lost),SUM(score) FROM reward_ledger "
            "GROUP BY map_id ORDER BY SUM(score) DESC LIMIT ?", (limit,)).fetchall()
        return [f"map {m}: +{gold}GP -{hp}HP score {score:.0f}"
                for m, gold, hp, score in rows]

    # --- ROM exit table, cross-checked against real crossings -------------

    def attach_rom(self, tables):
        """Use parsed ROM exit tables; replay the log once with the map guard.

        The replay re-learns the crossings in the observation log without
        the stale first snapshots of a new map (which polluted older
        map_edges rows) and cross-checks the ROM table against them.
        """
        self.rom_tables = tables
        if self.get_agent_state("log_replayed_with_map_guard"):
            return
        guard = MapLoadGuard()
        previous, previous_state = None, None
        rows = self.connection.execute(
            "SELECT action,state FROM observations ORDER BY id ASC").fetchall()
        for action, encoded in rows:
            state = guard.apply(json.loads(encoded))
            current = self._verified_position(state, action)
            if current is None:
                continue
            if previous is not None and previous["map_id"] != current["map_id"]:
                self.check_rom_crossing(previous_state, current["map_id"], commit=False)
                self._learn_edge(previous, current)
            previous, previous_state = current, state
        self.connection.commit()
        self.set_agent_state("log_replayed_with_map_guard", True)

    def check_rom_crossing(self, previous_state, to_map, commit=True):
        """Did a trigger tile next to the last position predict to_map?

        Returns "confirmed", "contradicted" or None (no plain ROM exit near:
        return doors and scripted exits are not judged).
        """
        if self.rom_tables is None or not isinstance(previous_state, dict):
            return None
        context = previous_state.get("tile_context") or {}
        rows, radius = context.get("tile_id_rows"), context.get("radius")
        from_map = context.get("map_id")
        if not isinstance(rows, list) or not isinstance(radius, int):
            return None
        predictions = {}
        for row_index, row in enumerate(rows):
            for column, text in enumerate(row.split()):
                if abs(row_index - radius) + abs(column - radius) > 2:
                    continue
                tile_id = int(text, 16)
                exit_ = self.rom_tables.trigger_exit(from_map, tile_id)
                if exit_ is not None and exit_["map_id"] != from_map:
                    predictions[tile_id] = exit_["map_id"]
        if not predictions:
            return None
        verdict = ("confirmed" if to_map in predictions.values() else "contradicted")
        now = time.time()
        for tile_id, predicted in predictions.items():
            if verdict == "confirmed" and predicted != to_map:
                continue
            self.connection.execute(
                "INSERT INTO rom_exit_checks VALUES(?,?,?,?,?,?) "
                "ON CONFLICT(from_map,tile_id) DO UPDATE SET predicted=excluded.predicted,"
                "confirmed=confirmed+excluded.confirmed,"
                "contradicted=contradicted+excluded.contradicted,last_ts=excluded.last_ts",
                (from_map, tile_id, predicted, int(verdict == "confirmed"),
                 int(verdict == "contradicted"), now))
        if commit:
            self.connection.commit()
        return verdict

    def rom_exits_trusted(self):
        """ROM exits are used only after a confirmed and no contradicted crossing."""
        if self.rom_tables is None:
            return False
        confirmed, contradicted = self.connection.execute(
            "SELECT COALESCE(SUM(confirmed),0), COALESCE(SUM(contradicted),0) "
            "FROM rom_exit_checks").fetchone()
        return confirmed >= 1 and contradicted == 0

    def exit_tiles(self, map_id, layer):
        """Tiles of map_id that start a map change: cross-checked ROM exit
        triggers plus the last tile of each learned crossing."""
        tiles = set()
        if self.rom_exits_trusted():
            tiles.update(self.connection.execute(
                "SELECT x,y FROM map_exits WHERE map_id=? AND layer=?", (map_id, layer)))
        tiles.update(self.connection.execute(
            "SELECT x,y FROM map_edges WHERE from_map=? AND layer=?", (map_id, layer)))
        return {(int(x), int(y)) for x, y in tiles}

    def exits_by_destination(self, map_id, rom_only=False):
        """{to_map: {(layer, x, y)}} of map_id's known exits: ROM exit triggers
        (even before their runtime cross-check, so only use this to avoid
        doors, never to route through them) plus learned crossings that were
        not rejected (left out with rom_only: their recorded tile is the
        floor before the door, often a corridor)."""
        result = {}
        rows = self.connection.execute(
            "SELECT to_map,layer,x,y FROM map_exits WHERE map_id=?", (map_id,)).fetchall()
        rejected = self.rejected_edges()
        rows += [] if rom_only else [row for row in self.connection.execute(
            "SELECT to_map,layer,x,y FROM map_edges WHERE from_map=?", (map_id,)).fetchall()
            if f"{map_id}>{row[0]}" not in rejected]
        for to_map, layer, x, y in rows:
            result.setdefault(int(to_map), set()).add((layer, int(x), int(y)))
        return result

    def crossings_into(self, map_id):
        """How many times the hero has crossed into map_id."""
        return int(self.connection.execute(
            "SELECT COALESCE(SUM(seen),0) FROM map_edges WHERE to_map=?",
            (map_id,)).fetchone()[0])

    def rom_check_summary(self):
        return self.connection.execute(
            "SELECT COALESCE(SUM(confirmed),0), COALESCE(SUM(contradicted),0) "
            "FROM rom_exit_checks").fetchone()

    def remember_exits(self, map_id, exits):
        """Replace the stored exit tiles of map_id (see som_rom.scan_exit_tiles)."""
        now = time.time()
        self.connection.execute("DELETE FROM map_exits WHERE map_id=?", (map_id,))
        for item in exits:
            self.connection.execute(
                "INSERT OR REPLACE INTO map_exits VALUES(?,?,?,?,?,?,?,?,?,?)",
                (map_id, item["layer"], item["x"], item["y"], item["tile_id"],
                 item["to_map"], *item.get("to_tile", (None, None)),
                 item.get("to_layer"), now))
        self.connection.commit()
        self._world_grid = None
        return len(exits)

    @property
    def world_grid(self):
        """som_world_grid.WorldGrid of the attached ROM tables, or None."""
        tables = self.rom_tables
        if tables is None or not hasattr(tables, "maps"):
            return None
        if self._world_grid is None or self._world_grid[0] is not tables:
            from som_world_grid import WorldGrid
            rows = self.connection.execute(
                "SELECT map_id,x,y,to_map FROM map_exits").fetchall()
            self._world_grid = (tables, WorldGrid.from_rom(tables, rows))
        return self._world_grid[1]

    def map_path(self, current_map, target_map):
        """Shortest chain of maps [current, ..., target] or None.

        Uses crossings the hero made (map_edges) and, once the ROM table has
        passed its runtime cross-check, the ROM exits of every map.
        """
        if current_map == target_map:
            return [current_map]
        # Old history can contain resets/KO returns as one-hop "crossings".
        # A complete route through cross-checked ROM exits takes precedence
        # over those shortcuts, regardless of how many hops it requires.
        if self.rom_exits_trusted():
            # Measured in walked tiles on the world grid, not in map hops:
            # a hop through a 129-tile field is not a hop through a hut.
            grid = self.world_grid
            measured = (grid.route(current_map, target_map, self.rom_tables.neighbours)
                        if grid is not None else None)
            if measured is not None:
                return measured[0]
            parents = {current_map: None}
            queue = deque([current_map])
            while queue:
                here = queue.popleft()
                for to_map in sorted(self.rom_tables.neighbours(here)):
                    if to_map in parents:
                        continue
                    parents[to_map] = here
                    if to_map == target_map:
                        path = [to_map]
                        while parents[path[-1]] is not None:
                            path.append(parents[path[-1]])
                        return path[::-1]
                    queue.append(to_map)
        edges = {}
        rejected = self.rejected_edges()
        for from_map, to_map in self.connection.execute(
                "SELECT from_map,to_map FROM map_edges"):
            if f"{from_map}>{to_map}" not in rejected:
                edges.setdefault(from_map, set()).add(to_map)
        rom = self.rom_tables if self.rom_exits_trusted() else None
        parents = {current_map: None}
        queue = deque([current_map])
        while queue:
            here = queue.popleft()
            following = set(edges.get(here, ()))
            if rom is not None:
                following |= rom.neighbours(here)
            for to_map in sorted(following):
                if to_map in parents:
                    continue
                parents[to_map] = here
                if to_map == target_map:
                    path = [to_map]
                    while parents[path[-1]] is not None:
                        path.append(parents[path[-1]])
                    return path[::-1]
                queue.append(to_map)
        return None

    def rejected_edges(self):
        """Learned crossings ("from>to") found unusable where they were recorded."""
        value = self.get_agent_state("rejected_edges")
        return set(value) if isinstance(value, list) else set()

    def reject_edge(self, from_map, to_map):
        """Stop routing through a learned crossing whose step is a verified wall.

        Old logs can record a shop counter or a scripted move as a map
        crossing. The row stays; crossing it for real clears the rejection.
        """
        rejected = self.rejected_edges()
        rejected.add(f"{from_map}>{to_map}")
        self.set_agent_state("rejected_edges", sorted(rejected))

    def exit_waypoints(self, current_map, target_map):
        """Exits of current_map toward target_map, ROM exit tiles first.

        ROM exits: {"target": trigger tile, "action": None, "source": "rom"}
        (stepping onto the tile starts the transition). Learned crossings:
        {"target": last tile, "action": step, "source": "learned"}.
        """
        path = self.map_path(current_map, target_map)
        if not path or len(path) < 2:
            return []
        next_map = path[1]
        waypoints = []
        if self.rom_exits_trusted():
            for layer, x, y, to_x, to_y, to_layer in self.connection.execute(
                    "SELECT layer,x,y,to_x,to_y,to_layer FROM map_exits WHERE map_id=? AND to_map=? "
                    "ORDER BY layer,y,x", (current_map, next_map)):
                waypoints.append({"map_id": current_map, "layer": layer, "target": [x, y],
                                  "action": None, "next_map": next_map, "source": "rom",
                                  "arrival": [to_x, to_y], "arrival_layer": to_layer,
                                  "path": path})
        row = self.connection.execute(
            "SELECT layer,x,y,action FROM map_edges WHERE from_map=? AND to_map=?",
            (current_map, next_map)).fetchone()
        if row and f"{current_map}>{next_map}" not in self.rejected_edges():
            waypoints.append({"map_id": current_map, "layer": row[0],
                              "target": [row[1], row[2]], "action": row[3],
                              "next_map": next_map, "source": "learned", "path": path})
        return waypoints

    def _scan_return_waypoint(self, current_map, target_map):
        """Legacy direct-edge scan of the recent observation log."""
        previous = None
        rows = self.connection.execute(
            "SELECT action,state FROM observations ORDER BY id ASC LIMIT 5000").fetchall()
        opposites = {"step_right": "step_left", "step_left": "step_right",
                     "step_up": "step_down", "step_down": "step_up"}
        result = None
        for action, encoded in rows:
            state = json.loads(encoded)
            context = state.get("tile_context") or {}
            actor = context.get("actor") or {}
            tile = context.get("actor_tile")
            current = ({"map_id": context.get("map_id"), "layer": actor.get("layer"),
                        "target": tile, "action": action}
                       if context.get("runtime_verified") and
                       isinstance(tile, list) and len(tile) == 2 else None)
            if (previous and current and previous["map_id"] != current["map_id"]):
                if previous["map_id"] == current_map and current["map_id"] == target_map:
                    result = {"map_id": current_map, "layer": previous["layer"],
                              "target": previous["target"],
                              "action": previous["action"]}
                elif current["map_id"] == current_map and previous["map_id"] == target_map:
                    result = {"map_id": current_map, "layer": current["layer"],
                              "target": current["target"],
                              "action": opposites.get(previous["action"])}
            previous = current or previous
        return result

    def record_combat(self, state, previous_action=None):
        """Persist observed fight outcomes attributable to the previous action."""
        if not isinstance(state, dict):
            return 0
        party = state.get("party") or []
        hero = party[0] if party else {}
        enemies = {enemy.get("slot"): enemy for enemy in state.get("enemy_slots", [])
                   if isinstance(enemy, dict) and enemy.get("active")}
        previous = self.get_agent_state("combat_previous") or {}
        prior_enemies = previous.get("enemies", {})
        player = state.get("player_position") or {}
        inserted = 0
        for slot, enemy in enemies.items():
            prior = prior_enemies.get(str(slot), {})
            same_map = previous.get("map_id") == state.get("map_id")
            damage_dealt = max(0, prior.get("hp", enemy.get("hp", 0)) - enemy.get("hp", 0)) if same_map else 0
            damage_taken = max(0, previous.get("hero_hp", hero.get("hp", 0)) - hero.get("hp", 0)) if same_map else 0
            distance = None
            if player and enemy.get("x_px") is not None and enemy.get("y_px") is not None:
                distance = abs(enemy["x_px"] - player.get("x_px", enemy["x_px"])) + \
                           abs(enemy["y_px"] - player.get("y_px", enemy["y_px"]))
            self.connection.execute(
                "INSERT INTO combat_samples(ts,map_id,enemy_slot,action,distance_px,"
                "hero_hp,enemy_hp,damage_dealt,damage_taken,hero_level,enemy_id) "
                "VALUES(?,?,?,?,?,?,?,?,?,?,?)",
                (time.time(), state.get("map_id"), slot, previous_action, distance,
                 hero.get("hp"), enemy.get("hp"), damage_dealt, damage_taken,
                 hero.get("level"),
                 enemy.get("identity") if isinstance(enemy.get("identity"), int) else None))
            inserted += 1
        snapshot = {"map_id": state.get("map_id"), "hero_hp": hero.get("hp"),
                    "hero_level": hero.get("level"),
                    "enemies": {str(slot): {"hp": enemy.get("hp")} for slot, enemy in enemies.items()}}
        self.set_agent_state("combat_previous", snapshot)
        self.connection.commit()
        return inserted

    def combat_summary(self):
        rows = self.connection.execute(
            "SELECT COALESCE(action,'none'),COUNT(*),SUM(damage_dealt),SUM(damage_taken),"
            "MIN(distance_px),MAX(hero_level) FROM combat_samples GROUP BY action "
            "ORDER BY COUNT(*) DESC LIMIT 8").fetchall()
        return [{"action": action, "samples": samples, "damage_dealt": dealt or 0,
                 "damage_taken": taken or 0, "closest_px": closest,
                 "max_level": level}
                for action, samples, dealt, taken, closest, level in rows]

    def close(self):
        self.connection.close()
