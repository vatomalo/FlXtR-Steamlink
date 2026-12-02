"""What Qwen is told about the ground and the foes it already knows.

The bridge learns a lot that the goal prompt never showed: every tile it has
read (world_cells, map_exits) and every exchange of blows by enemy type
(combat_samples, reward_ledger). The goal prompt used to carry only
"enemies near N" and a list of known map ids. This module turns those
caches into a few short, verified lines:

  ground: per heading, how much of this map is still unknown at the edge of
          what is known (frontier cells), how far the nearest frontier is,
          and which maps the known exits that way lead to;
  foes:   each active enemy slot with its type, HP share, distance and
          direction, and what this type has cost and paid before.

Everything comes from memory already written; nothing here reads WRAM or
guesses. Prompt length dominates small-model latency, so every list is
capped and numbers are rounded.
"""
import time

HEADINGS = ("north", "south", "east", "west")
PASSABLE = ("open", "conditional", "cuttable", "h1", "h2")
FOES_SHOWN = 3
EXITS_SHOWN = 2
TILE = 16


def heading_of(dx, dy):
    """Screen heading of an offset (y grows south); None at the origin."""
    if dx == 0 and dy == 0:
        return None
    if abs(dx) >= abs(dy):
        return "east" if dx > 0 else "west"
    return "south" if dy > 0 else "north"


class EnemyKnowledge:
    """Per enemy type: fights, damage both ways, GP paid; cached.

    combat_samples has well over a million rows, so the totals are summed
    once and then only rows with a newer id are added (cheap). The reward
    ledger is small and read whole on refresh.
    """

    def __init__(self, connection, refresh_s=60.0):
        self.connection = connection
        self.refresh_s = refresh_s
        self.last_id = 0
        self.samples = {}      # enemy_id -> [samples, dealt, taken]
        self.rewards = {}      # enemy_id -> (gold, hp_lost, score, events)
        self.loaded_at = None

    def refresh(self, now=None):
        now = time.monotonic() if now is None else now
        if self.loaded_at is not None and now - self.loaded_at < self.refresh_s:
            return
        rows = self.connection.execute(
            "SELECT enemy_id,COUNT(*),SUM(damage_dealt),SUM(damage_taken),MAX(id) "
            "FROM combat_samples WHERE id>? AND enemy_id IS NOT NULL GROUP BY enemy_id",
            (self.last_id,)).fetchall()
        for enemy_id, count, dealt, taken, top in rows:
            entry = self.samples.setdefault(enemy_id, [0, 0, 0])
            entry[0] += count
            entry[1] += dealt or 0
            entry[2] += taken or 0
            self.last_id = max(self.last_id, top or 0)
        self.rewards = {enemy_id: (gold or 0, hp or 0, score or 0.0, events or 0)
                        for enemy_id, gold, hp, score, events in self.connection.execute(
                            "SELECT enemy_id,SUM(gold_gained),SUM(hp_lost),SUM(score),"
                            "SUM(events) FROM reward_ledger WHERE enemy_id>=0 "
                            "GROUP BY enemy_id")}
        self.loaded_at = now

    def record(self, enemy_id):
        """Short verdict on one type, or None when never met."""
        samples = self.samples.get(enemy_id)
        reward = self.rewards.get(enemy_id)
        if not samples and not reward:
            return None
        out = {}
        if samples and samples[0]:
            out["dealt"], out["taken"] = samples[1], samples[2]
            # Damage the hero lands for each point he takes: >1 = we win trades.
            out["trade"] = round(samples[1] / samples[2], 1) if samples[2] else None
        if reward and reward[3]:
            out["gp_each"] = round(reward[0] / reward[3])
            out["score"] = round(reward[2])
            out["verdict"] = ("profitable" if reward[2] > 0 else "costly")
        return out


def foe_brief(observation, knowledge=None, avoided=()):
    """Active enemy slots, nearest first, with what memory knows of each."""
    context = (observation or {}).get("tile_context") or {}
    actor = context.get("actor") or {}
    hx, hy = actor.get("x_px"), actor.get("y_px")
    foes = []
    for enemy in (observation or {}).get("enemy_slots") or []:
        if not isinstance(enemy, dict) or not enemy.get("active"):
            continue
        item = {"type": enemy.get("identity")}
        if enemy.get("hp_plausible") and enemy.get("max_hp"):
            item["hp_pct"] = round(100 * enemy["hp"] / enemy["max_hp"])
        if isinstance(hx, int) and isinstance(enemy.get("x_px"), int):
            dx, dy = enemy["x_px"] - hx, enemy["y_px"] - hy
            item["tiles"] = round((dx * dx + dy * dy) ** 0.5 / TILE, 1)
            item["dir"] = heading_of(dx, dy)
        if item["type"] in avoided:
            item["avoid"] = True
        if knowledge is not None:
            record = knowledge.record(item["type"])
            if record:
                item["seen"] = record
        foes.append(item)
    foes.sort(key=lambda f: f.get("tiles", 999))
    return foes[:FOES_SHOWN]


def ground_brief(cells, exits, observation):
    """Per heading: frontier cells, nearest frontier distance, exits known.

    cells: {(x, y): kind} for this map and layer (history.known_cells).
    exits: [(x, y, to_map)] for this map and layer (map_exits).
    """
    context = (observation or {}).get("tile_context") or {}
    tile = context.get("actor_tile")
    size = context.get("map_size_tiles")
    if not tile or not cells:
        return None
    hx, hy = tile
    per = {h: {"frontier": 0, "nearest": None, "exits": []} for h in HEADINGS}
    for (x, y), kind in cells.items():
        if kind not in PASSABLE:
            continue
        if all((x + dx, y + dy) in cells for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            continue
        heading = heading_of(x - hx, y - hy)
        if heading is None:
            continue
        slot = per[heading]
        slot["frontier"] += 1
        distance = abs(x - hx) + abs(y - hy)
        if slot["nearest"] is None or distance < slot["nearest"]:
            slot["nearest"] = distance
    seen_targets = set()
    for x, y, to_map in sorted(exits or [], key=lambda e: abs(e[0] - hx) + abs(e[1] - hy)):
        heading = heading_of(x - hx, y - hy)
        if heading is None or (heading, to_map) in seen_targets:
            continue
        seen_targets.add((heading, to_map))
        if len(per[heading]["exits"]) < EXITS_SHOWN:
            per[heading]["exits"].append(to_map)
    brief = {"known_pct": round(100 * len(cells) / (size[0] * size[1]))
             if size and size[0] and size[1] else None}
    for heading in HEADINGS:
        slot = per[heading]
        if slot["frontier"] or slot["exits"]:
            brief[heading] = {k: v for k, v in slot.items() if v not in (None, [], 0)}
    return brief


def situation(history, observation, knowledge=None, avoided=()):
    """The context block for one goal request; never raises on thin memory."""
    context = (observation or {}).get("tile_context") or {}
    map_id = context.get("map_id")
    layer = (context.get("actor") or {}).get("layer")
    ground = None
    if history is not None and map_id is not None and layer is not None:
        cells = history.known_cells(map_id, layer)
        exits = history.connection.execute(
            "SELECT x,y,to_map FROM map_exits WHERE map_id=? AND layer=?",
            (map_id, layer)).fetchall()
        ground = ground_brief(cells, exits, observation)
    if knowledge is not None:
        knowledge.refresh()
    return {"ground": ground, "foes": foe_brief(observation, knowledge, avoided)}
