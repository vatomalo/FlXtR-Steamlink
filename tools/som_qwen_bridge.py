#!/usr/bin/env python3
"""Qwen-directed persistent WRAM planner -> FlXtR action bridge.

Runs on SkyLoft with a LOCAL Ollama instance. Qwen receives the last action,
the user-supplied objective, and optionally a read-only WRAM observation. The
default hybrid policy lets Qwen choose a durable intention while deterministic
code executes it using verified tiles, enemies, weapon state and map memory.
"""
import argparse
import http.server
import json
import os
import re
import select
import queue
import subprocess
import sys
import threading
import time
import urllib.request
import zlib
from pathlib import Path

from som_memory import (GP_REWARD, HP_PENALTY, WRAM, MapLoadGuard,
                        ObservationHistory)
from som_menu import (MAX_ITEM_COUNT, CandyMacro, Calibration, InnMacro, MacroFailed,
                      ShopMacro, candy_count, read_gold, ring_open)
from som_planner import MemoryPlanner, PlannerDecision
from som_personality import Personality, LINES
from som_learning import CombatLearner
from som_doors import DoorLearner
from som_dialogue import Commentary, NpcDialogue, qwen_comment
from som_walk import CurrentWalk, WalkFailed
from som_respawn import RespawnDialogue
from som_game_over import GameOverLoad, GameOverWatch
from som_event_escape import EventEscape
from som_play_loop import PlayLoop, SaveMacro
from som_block import BlockLearner
from som_story import MANTIS_MAP, POTOS_MAP, ROAD_MAP, story_stage
from som_tactics import TacticLearner
from som_build import classify as classify_build, profile as build_profile
from som_wram_server import apply_block_delta
from som_class_director import (COMPANION_HOLD_S, ClassDirector, HEALERS, NAMES as CLASS_NAMES, WEAPONS as CLASS_WEAPONS,
                                ATTACK_MAGIC, DODGE_CLASSES, LINES as CLASS_LINES,
                                CONTACT_PX as CLASS_CONTACT_PX, MIN_SPELL_MP, ClassRecord,
                                parse_classes, plan_classes)
from som_weapon_tactics import WeaponTactics, reach as weapon_reach
from som_jutsu import JutsuTactics, NINJA, DODGE_CLASSES as JUTSU_DODGE
from som_trials import TrialLearner
import som_quest
from som_npc_knowledge import follow_comment, loop_hint_directive
from som_ai_brain import BrainController, parse_brain
from som_critic import Critic
from som_critic_link import (FINISHER_COOLDOWN_SCALE, critic_coach, critic_tags,
                             nudge_style, read_critic)
from som_class_arts import KICK_COOLDOWN_S, FlyingKickTactics, IaiTactics
from som_rope import RopeTactics
from som_class_director import BUFF_CLASSES, BUSHIDO, MARTIAL_ARTS, THIRD_WEAPONS
from som_party_assist import PartyAssist
from som_class_director import B_CHAIN_WEAPONS
from som_anticipate import AttackPredictor
from som_boss import BossRecorder
from som_movement import MovementAck
from som_rom import EventRegionCache, RomLayoutError, load_tables, region_exits
from som_combat import ChargeFailed, ChargeMacro
from som_context import EnemyKnowledge, situation
from som_goals import (TRAVEL_TIMEOUT, build_goal_prompt, goal_plan, is_travel,
                       memory_summary, offered_goals, parse_goal)

ACTIONS = {
    "step_right", "step_left", "step_up", "step_down", "wait",
    "attack", "open_ring", "confirm", "cancel", "next_ring",
    "prev_ring", "snapshot", "menu_x", "charge", "block",
    "dash_right", "dash_left", "dash_up", "dash_down", "select",
}
# Held for many seconds and ended by the bridge: never offered to the model.
CANDY_TRANSIENT = ("did not produce an open ring", "not in field mode")
CANDY_RETRY_S = 4.0
CANDY_MAX_RETRIES = 6
# Gambits: activity priorities 0..5 (0 = never) the player sets from the
# gamepad menu drawn by the proxy (src/som_gambit.h, same order and defaults).
GAMBIT_FIGHT, GAMBIT_INN, GAMBIT_SHOP, GAMBIT_SAVE, GAMBIT_CANDY, GAMBIT_TALK = range(6)
# Planner intentions that need a particular weapon in hand for a moment:
# grass is cut with the sword, whip posts are swung across with the whip.
TOOL_WEAPONS = {"cut_grass": "sword", "whip_cross": "whip"}
GAMBIT_DEFAULTS = "433341"
GAMBIT_NAMES = ("fight", "inn", "shop", "save", "candy", "talk")
GAMBIT_FILE = "/home/apps/retroarch/cores/experimental/som_ai_gambits"
# Second gambit page (src/som_gambit.h som_combat_names): how the AI fights.
COMBAT_FILE = "/home/apps/retroarch/cores/experimental/som_ai_combat"
COMBAT_DEFAULTS = "32223333"
# Quest gambits (proxy page QUEST, tools/som_quest.py): story, level up.
QUEST_FILE = "/home/apps/retroarch/cores/experimental/som_ai_quest"
QUEST_NAMES = ("story", "level")
QUEST_DEFAULTS = "33"
BRAIN_FILE = "/home/apps/retroarch/cores/experimental/som_ai_brain"
COMBAT_NAMES = ("press", "distance", "guard", "evade", "charge", "magic", "classes", "weapons")
PLAN_REFRESH_S = 600.0  # seconds between re-plans of the AI's wanted build
GAMBIT_REFRESH = 5      # decisions between reads of the gambit mask
# Intentions the personality comments on (som_personality.LINES events).
SPOKEN_INTENTIONS = {"explore_frontier", "engage_enemy", "defend_enemy", "kite_enemy",
                     "evade_enemy", "cut_grass", "whip_cross", "survive", "return_to_inn", "go_to_inn",
                     "go_to_shop", "go_to_map", "leave_room", "stuck"}
GUARD_REFRESHES = 2     # extra block presses per guard decision
GUARD_REFRESH_S = 0.2   # 12 frames, inside the proxy's 15-frame R hold
MODEL_ACTIONS = ACTIONS - {"charge", "block", "dash_right", "dash_left",
                           "dash_up", "dash_down", "select"}
# Proxy commands for explicit tools only; never offered to the model.
CONTROL_COMMANDS = {"clone_enemy", "undo_spawn", "ai_on", "ai_off",
                    "summon_familiar", "dismiss_familiar", "summon_boss", "vram_dump", "pal_trace", "use_candy", "use_candy_1", "use_candy_2", "use_herb", "use_rope",
                    "give_glove", "give_axe", "give_spear", "give_whip", "give_bow",
                    "give_boomerang", "give_javelin", "next_weapon",
                    "equip_glove", "equip_sword", "equip_axe", "equip_spear", "equip_whip",
                    "equip_bow", "equip_boomerang", "equip_javelin",
                    "cast_attack", "cast_heal", "cast_revive", "cast_buff", "class_none", "evade", "party_release",
                    "kawarimi", "shunshin", "iai_3", "iai_4", "flykick", "fuma_swap", "telekinesis",
                    "evade_up", "evade_down", "evade_left", "evade_right"} | \
    {f"class_{n}" for n in range(16)} | {f"special_{n}" for n in range(1, 9)}
# Blink to a tile (proxy som_blink_start checks range and open ground).
PARTY_ORDER_COMMAND = re.compile(r"party_order_[0-9]{1,3}_[0-3]_[0-9]{1,3}")
ALLY_CLASS_COMMAND = re.compile(r"ally_class_[12]_(?:[0-9]|1[0-5])")
PARTY_ORDER_REFRESH_S = 4.0
PARTY_ORDER_MIN_INTERVAL_S = 0.75
BLINK_COMMAND = re.compile(r"blink_\d{1,3}_\d{1,3}")
# A Fuma throw's hit plus the clone's smoke take ~40 frames: swap then.
FUMA_SWAP_DELAY_S = 0.7
FAMILIAR_FILE = "/tmp/flxtr-som-familiar"
# The proxy's saved discipline: "v1 <selected> <level> <xp> ..." (som_disc_save).
DISCIPLINE_CHECK_S = 2.0     # how often the game's own class is read
DISCIPLINE_FILE = "/home/apps/retroarch/cores/experimental/som_ai_disciplines"
# Longest names first so "step_right" is not read as "right"-style prefixes.
_ACTION_PATTERN = re.compile(
    r"(?<![a-z_])(" + "|".join(sorted(ACTIONS, key=len, reverse=True)) + r")(?![a-z_])")
MAX_INVALID_REPLIES = 3
MAX_REPEATS = 4
DIRECTIVES = {
    "explore_unknown", "explore_north", "explore_south",
    "explore_east", "explore_west", "engage_enemy", "avoid_enemy",
}
_DIRECTIVE_PATTERN = re.compile(
    r"(?<![a-z_])(" + "|".join(sorted(DIRECTIVES, key=len, reverse=True)) +
    r")(?![a-z_])")
MAP_NAMES = {128: "Waterfall", 131: "Potos Village", 179: "Prologue",
             256: "Opening room", 257: "House"}
DIRECTOR_TURNS = 12
# A directive is a few tokens. A small context window and output budget keep
# CPU prompt processing short; a stuck request is abandoned well before 90 s.
DIRECTOR_OPTIONS = {"temperature": 0.2, "num_predict": 12, "num_ctx": 1024}
DIRECTOR_TIMEOUT = 30
PROMPT_MEMORY_ITEMS = 4
# Reuse the SkyLoft-to-Steam-Link SSH transport. A fresh handshake for each
# marker check, WRAM read and action made one nominal one-second decision take
# four to five seconds on the live machines.
SSH_BASE = ["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=7",
            "-o", "ControlMaster=auto", "-o", "ControlPath=/tmp/flxtr-som-ssh-%C",
            "-o", "ControlPersist=120"]

STEP_OFFSETS = {
    "step_right": (1, 0), "step_left": (-1, 0),
    "step_up": (0, -1), "step_down": (0, 1),
}
HOLD_MIN_STRAIGHT = 4
SMOOTH_INTENTIONS = {"explore_frontier", "engage_enemy", "return_to_inn",
                     "survive", "replan", "go_to_shop"}
# follow_taught_path deliberately keeps short pulses on unverified tiles.
LONG_MOVES = {"step_right": "right", "step_left": "left",
              "step_up": "up", "step_down": "down"}
DASH_MIN_STRAIGHT = 6   # learned straight route tiles for a dash (live runs: mostly 5-7)
DASH_MIN_REMAINING = 8  # and the target at least this far away
CHARGE_SETTLE_S = 1.5   # one instant charge (swing + release) before the next
BUFF_EVERY_S = 30.0     # sabers and body buffs wear off; renew this often
DASH_ENEMY_PX = 160     # no dashing with a monster this close
DASH_MOVES = {"right": "dash_right", "left": "dash_left",
              "up": "dash_up", "down": "dash_down"}
OPPOSITE_STEP = {
    "step_right": "step_left", "step_left": "step_right",
    "step_up": "step_down", "step_down": "step_up",
}

def parse_action(raw: str):
    """Extract one allowlisted action from a small model's free-form reply.

    Small Qwen models often add punctuation, a prefix such as "Action:", or an
    empty <think></think> block even with think=False. Only names from the
    fixed allowlist are ever returned; anything else yields None.
    """
    text = re.sub(r"<think>.*?(</think>|$)", " ", raw or "", flags=re.S | re.I)
    text = text.lower().replace("-", "_")
    match = _ACTION_PATTERN.search(text)
    return match.group(1) if match else None

def parse_directive(raw: str):
    """Extract one allowlisted strategic directive from Qwen output."""
    text = re.sub(r"<think>.*?(</think>|$)", " ", raw or "", flags=re.S | re.I)
    text = text.lower().replace("-", "_")
    text = re.sub(r"\b(explore)\s+(unknown|north|south|east|west)\b", r"\1_\2", text)
    text = re.sub(r"\b(engage|avoid)\s+(enemy)\b", r"\1_\2", text)
    match = _DIRECTIVE_PATTERN.search(text)
    return match.group(1) if match else None

def allowed_directives(observation):
    choices = ["explore_unknown", "explore_north", "explore_south",
               "explore_east", "explore_west"]
    if not isinstance(observation, dict):
        return choices
    enemies = [enemy for enemy in observation.get("enemy_slots", [])
               if isinstance(enemy, dict) and enemy.get("active")]
    if enemies:
        party = observation.get("party") or []
        hero = party[0] if party else {}
        hp, max_hp = hero.get("hp", 0), hero.get("max_hp", 0)
        party_critical = any(
            member.get("availability_byte") == 1 and member.get("max_hp", 0) and
            0 < member.get("hp", 0) * 4 <= member["max_hp"]
            for member in party)
        if party_critical or (max_hp and hp * 4 <= max_hp):
            return ["avoid_enemy", "engage_enemy", *choices]
        return ["engage_enemy", "avoid_enemy", *choices]
    return choices

def objective_directive(objective):
    """Seed an explicit travel mission immediately while Qwen thinks."""
    words = re.sub(r"[^a-z]+", " ", (objective or "").lower()).split()
    for direction in ("west", "east", "north", "south"):
        if direction in words:
            return f"explore_{direction}"
    return "explore_unknown"

def companion_order(mode, observation, decision, intention, directive):
    """Translate the hero planner's intent into a temporary companion class order."""
    if mode == "independent" or not any(
            member.get("slot") in (2, 3) and member.get("availability_byte") == 1
            and member.get("controller_binding") == 0 and (member.get("hp") or 0) > 0
            for member in observation.get("party", [])):
        return None
    map_id = (observation.get("tile_context") or {}).get("map_id")
    if not isinstance(map_id, int) or not 0 <= map_id <= 511:
        return None
    if (mode == "support" or directive == "avoid_enemy" or decision.intention in
            ("survive", "evade_enemy", "return_to_inn", "recover_at_inn")):
        return f"party_order_{map_id}_3_0"
    if (decision.intention in ("engage_enemy", "defend_enemy", "kite_enemy") and
            (intention or {}).get("kind") == "engage"):
        enemies = [enemy for enemy in observation.get("enemy_slots", [])
                   if enemy.get("active") and not enemy.get("familiar") and
                   enemy.get("slot") in (1, 2, 3) and
                   isinstance(enemy.get("identity"), int) and
                   0 <= enemy["identity"] < 128]
        intended = next((enemy for enemy in enemies
                         if enemy["slot"] == intention.get("enemy")), None)
        # A weak nearby enemy is a good focus-fire target: the leader and both
        # companions can remove one threat together before splitting attacks.
        # Keep the planner's choice if HP data is missing or every other foe is
        # too far away to join the opening attack.
        actor = ((observation.get("tile_context") or {}).get("actor") or {})
        x, y = actor.get("x_px"), actor.get("y_px")
        if len(enemies) > 1 and isinstance(x, int) and isinstance(y, int):
            reachable = [enemy for enemy in enemies
                         if enemy.get("hp_plausible") and enemy.get("max_hp", 0) > 0 and
                         max(abs(enemy.get("x_px", x) - x),
                             abs(enemy.get("y_px", y) - y)) <= 160]
            if reachable:
                intended = min(reachable, key=lambda enemy: (
                    enemy["hp"] / enemy["max_hp"],
                    max(abs(enemy.get("x_px", x) - x),
                        abs(enemy.get("y_px", y) - y)), enemy["slot"]))
        if intended is not None:
            return f"party_order_{map_id}_{intended['slot'] - 1}_{intended['identity']}"
    return None


def build_director_prompt(objective, observation, current, recent, known_cells,
                          combat_memory=None, place_memory=None):
    context = observation.get("tile_context", {}) if isinstance(observation, dict) else {}
    actor = context.get("actor", {})
    hero = (observation.get("party") or [{}])[0] if isinstance(observation, dict) else {}
    party = observation.get("party") or [] if isinstance(observation, dict) else []
    native_allies = [member for member in party
                     if member.get("availability_byte") == 1 and
                     member.get("controller_binding") == 0]
    party_health = ", ".join(
        f"{member.get('hp')}/{member.get('max_hp')}" for member in party
        if member.get("availability_byte") == 1) or "unknown"
    enemies = [enemy for enemy in observation.get("enemy_slots", [])
               if isinstance(enemy, dict) and enemy.get("active")] if isinstance(observation, dict) else []
    choices = allowed_directives(observation)
    map_id = context.get("map_id")
    location = MAP_NAMES.get(map_id, f"unknown map {map_id}")
    return (
        "You are the strategic director for Secret of Mana. Do not choose buttons. "
        "Choose one durable intention for the safe navigation executor. "
        f"Player objective: {objective}. Location: {location}, map {map_id}, "
        f"tile {context.get('actor_tile')}, layer {actor.get('layer')}. "
        f"HP {hero.get('hp')}/{hero.get('max_hp')}; active enemies {len(enemies)}; "
        f"party HP {party_health}; native AI allies {len(native_allies)}; "
        f"known map cells {known_cells}. Current directive: {current}. "
        f"Recent actions: {recent}. Allowed directives: {', '.join(choices)}. "
        f"Remembered places on this map: {compact(place_memory)}. "
        f"Learned combat outcomes: {compact(combat_memory)}. "
        "Prefer a consistent heading that reveals unknown territory. In fights, coordinate "
        "focus fire to finish a weak nearby enemy, use area attacks when enemies cluster, "
        "and favor healing, revival, or retreat when an ally is in danger. Engage a real "
        "enemy when healthy; avoid it when badly hurt. Reply with exactly one allowed directive."
    )

def compact(items):
    """Short JSON for prompt memory; prompt length dominates CPU latency."""
    return json.dumps(list(items or [])[:PROMPT_MEMORY_ITEMS], separators=(",", ":"))

def warm_model(url, model):
    """Load the model into memory before the first real directive."""
    payload = json.dumps({"model": model, "prompt": "", "keep_alive": "30m"}).encode()
    req = urllib.request.Request(url.rstrip("/") + "/api/generate", data=payload,
                                 headers={"Content-Type": "application/json"})
    try:
        started = time.monotonic()
        with urllib.request.urlopen(req, timeout=120) as response:
            response.read()
        print(f"[qwen-director] {model} loaded in {time.monotonic() - started:.1f}s",
              flush=True)
    except (OSError, ValueError) as exc:
        print(f"[qwen-director] could not preload {model}: {exc}", flush=True)

def choose_directive(url, model, objective, observation, current,
                     recent=None, known_cells=0, combat_memory=None, place_memory=None):
    choices = allowed_directives(observation)
    prompt = build_director_prompt(objective, observation, current,
                                   recent or [], known_cells, combat_memory, place_memory)
    payload = json.dumps({"model": model, "prompt": prompt, "stream": False,
                          "think": False, "keep_alive": "30m",
                          "options": DIRECTOR_OPTIONS}).encode()
    req = urllib.request.Request(url.rstrip("/") + "/api/generate", data=payload,
                                 headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=DIRECTOR_TIMEOUT) as response:
        result = json.load(response)
    if not isinstance(result, dict):
        raise ValueError("Ollama reply is not a JSON object")
    raw = result.get("response") or ""
    directive = parse_directive(raw)
    if directive not in choices:
        raise ValueError(f"Qwen director returned {raw.strip()[:80]!r}; allowed={choices}")
    return directive

# A goal Qwen chose more than this many seconds ago is not used: the game
# state it was chosen for is gone.
DIRECTOR_MAX_AGE = 90.0

def choose_goal(url, model, objective, summary, offered, current, coach=None):
    """Ask Qwen for one goal from `offered`; ValueError on anything else."""
    prompt = build_goal_prompt(objective, summary, offered, current, coach)
    payload = json.dumps({"model": model, "prompt": prompt, "stream": False,
                          "think": False, "keep_alive": "30m",
                          "options": DIRECTOR_OPTIONS}).encode()
    req = urllib.request.Request(url.rstrip("/") + "/api/generate", data=payload,
                                 headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=DIRECTOR_TIMEOUT) as response:
        result = json.load(response)
    if not isinstance(result, dict):
        raise ValueError("Ollama reply is not a JSON object")
    raw = result.get("response") or ""
    goal = parse_goal(raw, offered)
    if goal is None:
        raise ValueError(f"Qwen returned {raw.strip()[:80]!r}; allowed={offered}")
    return goal

def choose_action(url: str, model: str, objective: str, previous: str, observation=None) -> str:
    prompt = (
        "You are a primitive test controller for Secret of Mana Turbo. "
        "You cannot see the screen, character location, inventory or enemy state. "
        "Choose ONE safe, short controller action from: "
        + ", ".join(sorted(MODEL_ACTIONS))
        + ". Reply with ONLY the lowercase action name. "
        "Use only short step movement. The tile grid uses @ for the actor, "
        ". for open, # for blocked, and ? for conditional terrain. "
        "Prefer a verified open step or attack; wait when movement is unsafe. "
        "Avoid menus unless asked. "
        f"Objective: {objective}. Previous action: {previous}. "
        + ("Verified/partially decoded WRAM observation (unknown values are null; "
           "never assume an enemy slot is active): "
           + json.dumps(observation, separators=(",", ":")) if observation else
           "No WRAM observation available. Do not pretend to see the game.")
    )
    # Qwen3 reasoning models may spend a tiny num_predict budget entirely
    # on hidden thinking, returning response="" despite successful inference.
    # Disable reasoning for this one-token action task, with a little headroom.
    payload = json.dumps({"model": model, "prompt": prompt, "stream": False,
                          "think": False,
                          "options": {"temperature": 0.0, "num_predict": 64}}).encode()
    req = urllib.request.Request(
        url.rstrip("/") + "/api/generate", data=payload,
        headers={"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=90) as response:
        result = json.load(response)
    raw = result.get("response") or ""
    candidate = parse_action(raw)
    if candidate is None:
        reason = result.get("done_reason", "unknown")
        raise ValueError(
            f"Qwen returned unsupported action {raw.strip()[:80]!r} "
            f"(done_reason={reason!r}, thinking_present={bool(result.get('thinking'))}). "
            "Try --model qwen3.5:4b if qwen3:0.6b gives no response."
        )
    return candidate

def guard_tile_action(action: str, observation, trusted=()) -> str:
    """Deterministically veto movement that lacks a verified open next tile.

    trusted: steps the memory planner has proven walkable (tiles the hero
    stood on, or conditional tiles matching a walked collision signature).
    """
    context = observation.get("tile_context") if isinstance(observation, dict) else None
    if isinstance(context, dict) and context.get("game_mode") != "field":
        return "wait" if action in STEP_OFFSETS or action == "attack" else action
    if action not in STEP_OFFSETS:
        return action
    if action in trusted:
        return action
    if not isinstance(context, dict) or not context.get("runtime_verified"):
        return "wait"
    rows = context.get("passability_rows")
    radius = context.get("radius")
    dx, dy = STEP_OFFSETS[action]
    if not isinstance(rows, list) or not isinstance(radius, int):
        return "wait"
    row = radius + dy
    column = radius + dx
    if not 0 <= row < len(rows) or not isinstance(rows[row], str) or not 0 <= column < len(rows[row]):
        return "wait"
    return action if rows[row][column] == "." else "wait"

def prefer_open_step(action: str, observation, previous: str) -> str:
    """Keep exploration visible when the model waits despite verified exits."""
    if action != "wait":
        return action
    context = observation.get("tile_context") if isinstance(observation, dict) else None
    if not isinstance(context, dict) or not context.get("runtime_verified") or context.get("game_mode") != "field":
        return action
    rows, radius = context.get("passability_rows"), context.get("radius")
    if not isinstance(rows, list) or not isinstance(radius, int):
        return action
    preferred = [previous] if previous in STEP_OFFSETS else []
    preferred += ["step_right", "step_down", "step_left", "step_up"]
    reverse = OPPOSITE_STEP.get(previous)
    candidates = []
    for step in preferred:
        if step not in candidates:
            candidates.append(step)
    candidates.sort(key=lambda step: step == reverse)
    for step in candidates:
        dx, dy = STEP_OFFSETS[step]
        row, column = radius + dy, radius + dx
        if (0 <= row < len(rows) and isinstance(rows[row], str) and
                0 <= column < len(rows[row]) and rows[row][column] == "."):
            return step
    return action

def extend_clear_exploration(action: str, observation, intention: str,
                             remaining_tiles=None, straight_tiles=None) -> str:
    """Use a held direction when the full observed line is clear.

    The proxy lets each new command replace an unfinished hold, so re-sending
    the same hold every decision walks continuously and a changed decision
    steers immediately; the hold length only bounds a stalled planner.
    """
    if ((intention not in SMOOTH_INTENTIONS and not str(intention).startswith("go_to_"))
            or action not in LONG_MOVES):
        return action
    # A hold walks about four tiles. Without a straight run that long it
    # carries the hero past the route's next corner, the route then points
    # back, and the hero swings left-right around the turn.
    if not isinstance(straight_tiles, int) or straight_tiles < HOLD_MIN_STRAIGHT:
        return action
    # Brake for the last few tiles so a target is not overshot.
    if isinstance(remaining_tiles, int) and remaining_tiles < 3:
        return action
    context = observation.get("tile_context") if isinstance(observation, dict) else None
    if (not isinstance(context, dict) or not context.get("runtime_verified") or
            context.get("game_mode") != "field"):
        return action
    rows, radius = context.get("passability_rows"), context.get("radius")
    if not isinstance(rows, list) or not isinstance(radius, int) or radius < 2:
        return action
    dx, dy = STEP_OFFSETS[action]
    attributes = context.get("attribute_rows") or []
    opposing = {"step_up":0x31, "step_right":0x32}.get(action)
    if opposing is not None and radius >= 5 and straight_tiles >= 3:
        lane = []
        for distance in range(1, 6):
            row, column = radius+dy*distance, radius+dx*distance
            if not (0 <= row < len(rows) and 0 <= column < len(rows[row]) and rows[row][column]=="."):
                break
            if row >= len(attributes) or column >= len(attributes[row].split()):
                break
            lane.append(int(attributes[row].split()[column][4:6],16))
        # Two consecutive opposing-current cells cannot be crossed by a
        # pulse followed by a long SSH idle. A verified plain hold made 30px
        # upstream on live Turbo; keep the five-cell lookahead as a bound.
        current = (context.get("actor") or {}).get("reported_ground_effect")
        if len(lane)==5 and (lane[:2]==[opposing,opposing] or
                              (current==opposing and lane[0]==opposing)):
            return LONG_MOVES[action]
    if (context.get("actor") or {}).get("reported_ground_effect") in (0x31, 0x32):
        return action
    for distance in range(1, radius + 1):
        row, column = radius + dy * distance, radius + dx * distance
        if not (0 <= row < len(rows) and isinstance(rows[row], str) and
                0 <= column < len(rows[row]) and rows[row][column] == "."):
            return action
        if row < len(attributes):
            encoded = attributes[row].split()
            if column < len(encoded):
                ground = int(encoded[column][4:6], 16)
                if ground in (0x31, 0x32) or (ground & 0xF0 == 0x10 and ground & 7 >= 4):
                    return action
    # A plain 30-frame walk covers 60px. Five verified tiles leave room for
    # the hero box as well as that displacement.
    if radius >= 5 and straight_tiles >= 5 and (remaining_tiles is None or remaining_tiles >= 5):
        # A dash goes further than the five tiles seen around the hero, so it
        # needs a long straight run on the learned route and a far target,
        # and never near a monster (travel, not a fight).
        # Escaping (inn, fight-free errand) dashes past monsters too.
        escaping = intention in ("return_to_inn", "go_to_inn", "go_to_destination")
        if (intention != "engage_enemy" and straight_tiles >= DASH_MIN_STRAIGHT and
                (remaining_tiles is None or remaining_tiles >= DASH_MIN_REMAINING) and
                (escaping or not enemy_within(observation, DASH_ENEMY_PX))):
            return DASH_MOVES[LONG_MOVES[action]]
        return LONG_MOVES[action]
    return action


def enemy_within(observation, limit):
    actor = ((observation or {}).get("tile_context") or {}).get("actor") or {}
    ax, ay = actor.get("x_px"), actor.get("y_px")
    if not isinstance(ax, int) or not isinstance(ay, int):
        return True                       # unknown: do not dash
    return any(isinstance(enemy, dict) and enemy.get("active") and
               isinstance(enemy.get("x_px"), int) and isinstance(enemy.get("y_px"), int) and
               abs(enemy["x_px"] - ax) + abs(enemy["y_px"] - ay) <= limit
               for enemy in (observation or {}).get("enemy_slots", []))

# One persistent POSIX-sh loop on the Steam Link. Each request is one line on
# stdin; no process or SSH channel is created per decision. The remote side
# accepts only lowercase action names and fixed paths, never model text.
# A failed redirect on the special builtin `exec` makes a POSIX shell exit,
# which would drop the session when the game is closed; `command exec` keeps
# the loop alive so it can answer NONE.
# WRAM that changes between decisions (measured live: system/state, dialogue
# and menus, inventory/gold/actors, 7F:8000). A hot read moves ~24 KiB instead
# of 128 KiB and is patched into the last full snapshot; a full snapshot is
# fetched every FULL_EVERY reads and whenever map, mode or ring state differ.
HOT_RANGES_KB = ((0, 8), (39, 2), (50, 10), (96, 4))
HOT_BYTES = sum(count for _, count in HOT_RANGES_KB) * 1024
FULL_EVERY = 6
# map id, game mode bytes and ring flag: a change means cold areas moved too
BASE_GUARD = (0xDC, 0xDD, 0xD0, 0xE4, 0xE6, 0x7D)
REMOTE_LOOP = (
    "while IFS= read -r cmd; do "
    "case \"$cmd\" in "
    "obs|obsm) "
    "if [ \"$cmd\" = obsm ] && [ ! -f /tmp/flxtr-som-ai-enabled ]; then echo STOP; "
    "elif [ -f /tmp/flxtr-som-wram.bin ]; then echo WRAM; cat /tmp/flxtr-som-wram.bin; "
    "else echo NONE; fi;; "
    "hotz|hotmz) "
    "if [ \"$cmd\" = hotmz ] && [ ! -f /tmp/flxtr-som-ai-enabled ]; then echo STOP; "
    # Older proxies publish a packed copy. The observation server normally
    # sends deltas from the full snapshot. The shell can slice it on demand.
    "elif command exec 4< /tmp/flxtr-som-hot.bin 2>/dev/null; then echo WRAMH; gzip -1 -c <&4; exec 4<&-; "
    "elif command exec 3< /tmp/flxtr-som-wram.bin 2>/dev/null; then echo WRAMH; "
    "{ " + "; ".join(f"dd if=/proc/self/fd/3 bs=1024 skip={start} count={count} 2>/dev/null"
                     for start, count in HOT_RANGES_KB) + "; } | gzip -1 -c; exec 3<&-; "
    "else echo NONE; fi;; "
    "gmc) m=; [ -f " + COMBAT_FILE + " ] && read -r m < " + COMBAT_FILE + "; "
    "case \"$m\" in " + "[0-5]" * len(COMBAT_DEFAULTS) + ") ;; *) m=" + COMBAT_DEFAULTS + ";; esac; "
    "echo \"GMC $m\";; "
    "gmq) m=; [ -f " + QUEST_FILE + " ] && read -r m < " + QUEST_FILE + "; "
    "case \"$m\" in " + "[0-5]" * len(QUEST_DEFAULTS) + ") ;; *) m=" + QUEST_DEFAULTS + ";; esac; "
    "echo \"GMQ $m\";; "
    "gmb) m=; [ -f " + GAMBIT_FILE + " ] && read -r m < " + GAMBIT_FILE + "; "
    "case \"$m\" in [0-5][0-5][0-5][0-5][0-5][0-5]) ;; *) m=" + GAMBIT_DEFAULTS + ";; esac; "
    "echo \"GMB $m\";; "
    "gmm) i= c= extra=; [ -f " + BRAIN_FILE + " ] && read -r i c extra < " + BRAIN_FILE + "; "
    'case "$i:$c:$extra" in [0-9]:[01]:|1[0-4]:[01]:) ;; *) i=0; c=1;; esac; '
    'echo "GMM $i $c";; '
    "dsc) d=; [ -f " + DISCIPLINE_FILE + " ] && read -r v d rest < " + DISCIPLINE_FILE + "; "
    "case \"$d\" in ''|*[!0-9]*) d=255;; esac; echo \"DSC $d\";; "
    "dpc) s=; [ -f " + DISCIPLINE_FILE + " ] && s=$(awk 'NR==1{for(i=1;i<=NF;i++)if($i==\"p\"){if($(i+1)~/^[0-9]+$/&&$(i+2)~/^[0-9]+$/)print $(i+1),$(i+2);exit}}' " + DISCIPLINE_FILE + "); "
    "echo \"DPC ${s:-255 255}\";; "
    "fam) f=; [ -f " + FAMILIAR_FILE + " ] && read -r f < " + FAMILIAR_FILE + "; "
    "case \"$f\" in [1-3]) ;; *) f=0;; esac; echo \"FAM $f\";; "
    "obsz|obsmz) "
    "if [ \"$cmd\" = obsmz ] && [ ! -f /tmp/flxtr-som-ai-enabled ]; then echo STOP; "
    "elif command exec 3< /tmp/flxtr-som-wram.bin 2>/dev/null; then echo WRAMZ; gzip -1 -c <&3; exec 3<&-; "
    "else echo NONE; fi;; "
    "nav) if [ ! -f /tmp/flxtr-som-ai-enabled ]; then echo STOP; "
    "elif command exec 3< /tmp/flxtr-som-wram.bin 2>/dev/null; then echo NAV; "
    "dd if=/proc/self/fd/3 bs=256 count=1 2>/dev/null; "
    "dd if=/proc/self/fd/3 bs=256 skip=224 count=2 2>/dev/null; exec 3<&-; "
    "else echo NONE; fi;; "
    "act\\ *) a=${cmd#act }; "
    "case \"$a\" in ''|*[!a-z0-9_]*) echo BAD;; "
    "*) printf '%s\\n' \"$a\" > /tmp/flxtr-som-ai-action && echo OK || echo BAD;; esac;; "
    r'msg\ *) t=${cmd#msg }; '
    r'case "$t" in ""|*[!A-Za-z0-9\ .,!?:/%+=\(\)\|\^-]*) echo BAD;; '
    r'*) printf "%s\n" "$t" > /tmp/flxtr-som-ai-message && echo OK || echo BAD;; esac;; '
    "*) echo BAD;; esac; done"
)
# Preferred device side: tools/som_wram_server.py (same requests, no fork per
# request, `dlt` deltas). An older device without it answers NOSERVER and the
# link uses REMOTE_LOOP; SOM_AI_SHELL_LOOP=1 forces the shell loop.
SERVER_BANNER = "SOMWS 1"
def server_remote(profile="ai"):
    return ("f=/home/apps/greenlink/tools/som_wram_server.py; "
            "if [ -f $f ]; then exec sh /home/apps/greenlink/scripts/music-runtime.sh $f"
            + ("" if profile == "ai" else " --profile " + profile) + "; fi; echo NOSERVER")


SERVER_REMOTE = server_remote()
# Characters the Steam Link loop and the overlay font both accept.
MESSAGE_ALLOWED = re.compile(r"[^A-Za-z0-9 .,!?:/%+=()|^-]")
WRAM_BYTES = 0x20000
ANDROID_PROTOCOL = 2


class RemoteLink:
    """Keep one SSH session open for WRAM reads and actions."""

    def __init__(self, host: str, timeout: float = 5.0, remote_loop: str = REMOTE_LOOP,
                 ssh_command=None, compress=True, partial=True, server=None):
        self.host, self.timeout = host, timeout
        self.remote_loop = remote_loop
        self.ssh_command = list(ssh_command or SSH_BASE)
        self.process = None
        self.compress = compress
        self.partial = partial and compress
        self.base, self.hot_reads = None, 0
        # tools/som_wram_server.py on the device (same protocol + `dlt`); only
        # for the default loop, so tools with their own restricted loop keep it.
        if server is None:
            server = SERVER_REMOTE if remote_loop is REMOTE_LOOP else ""
        self.server = server if os.environ.get("SOM_AI_SHELL_LOOP") != "1" else ""
        self.serving = False                 # current session runs the server
        self.server_failures = 0
        self.delta_base = bytes(WRAM_BYTES)  # last `dlt` image, per session
        self.stats = {"requests": 0, "bytes": 0, "seconds": 0.0, "sessions": 0}

    def _start(self):
        self.close()
        self.stats["sessions"] += 1
        if self.server:
            self.process = subprocess.Popen(
                [*self.ssh_command, "-o", "ServerAliveInterval=5", self.host, self.server],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                bufsize=0)
            try:
                # The bundled Python takes about a second to start on the device.
                banner = self._read_line(time.monotonic() + max(self.timeout, 15.0))
            except (OSError, subprocess.SubprocessError):
                banner = ""
            if banner == SERVER_BANNER:
                self.serving, self.server_failures = True, 0
                self.delta_base = bytes(WRAM_BYTES)
                return
            self.close()
            self.server_failures += 1
            if banner != "NOSERVER" and self.server_failures < 2:
                raise OSError("observation server did not start")   # retried once
            print(f"[ai] observation server unavailable ({banner or 'no reply'}); "
                  "using the shell loop", flush=True)
            self.server = ""
        self.process = subprocess.Popen(
            [*self.ssh_command, "-o", "ServerAliveInterval=5", self.host, self.remote_loop],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
            bufsize=0)

    def close(self):
        process, self.process = self.process, None
        self.serving, self.delta_base = False, bytes(WRAM_BYTES)
        if process is not None:
            try:
                process.stdin.close()
            except OSError:
                pass
            try:
                process.wait(timeout=1)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
            process.stdout.close()

    def _read_exact(self, size: int, deadline: float) -> bytes:
        chunks, remaining = [], size
        fd = self.process.stdout.fileno()
        while remaining:
            wait = deadline - time.monotonic()
            if wait <= 0 or not select.select([fd], [], [], wait)[0]:
                raise subprocess.TimeoutExpired("ssh link", self.timeout)
            chunk = os.read(fd, min(remaining, 65536))
            if not chunk:
                raise OSError("SSH link closed")
            chunks.append(chunk)
            remaining -= len(chunk)
        return b"".join(chunks)

    def _read_gzip(self, deadline: float, size: int = WRAM_BYTES) -> bytes:
        """One gzip member from the stream; nothing follows it until the next request."""
        inflater = zlib.decompressobj(wbits=31)
        fd = self.process.stdout.fileno()
        out = []
        while not inflater.eof:
            wait = deadline - time.monotonic()
            if wait <= 0 or not select.select([fd], [], [], wait)[0]:
                raise subprocess.TimeoutExpired("ssh link", self.timeout)
            chunk = os.read(fd, 65536)
            if not chunk:
                raise OSError("SSH link closed")
            out.append(inflater.decompress(chunk))
        if inflater.unused_data:
            raise OSError("unexpected bytes after compressed WRAM")
        data = b"".join(out)
        if len(data) != size:
            raise OSError(f"compressed WRAM inflated to {len(data)} bytes")
        return data

    def _read_line(self, deadline: float) -> str:
        data = bytearray()
        while not data.endswith(b"\n"):
            data += self._read_exact(1, deadline)
            if len(data) > 16:
                raise OSError(f"unexpected SSH link reply {bytes(data)!r}")
        return data.decode("ascii", "replace").strip()

    def _read_delta(self, status: str, deadline: float) -> bytes:
        """`WRAMB <n>` + n bytes of zlib(block bitmap + changed 512-byte blocks)."""
        size = status[6:]
        if not size.isdigit() or not 0 < int(size) <= 2 * WRAM_BYTES:
            raise OSError(f"bad delta header {status!r}")
        try:
            delta = zlib.decompress(self._read_exact(int(size), deadline))
            self.delta_base = apply_block_delta(self.delta_base, delta)
        except (zlib.error, ValueError) as exc:
            raise OSError(f"bad WRAM delta: {exc}") from exc
        return self.delta_base

    def _request(self, line: str):
        for attempt in (0, 1):
            try:
                if self.process is None or self.process.poll() is not None:
                    self._start()
                if line in ("dlt", "dltm") and not self.serving:
                    return "NOSERVER", None
                started = time.monotonic()
                deadline = started + self.timeout
                self.process.stdin.write(line.encode() + b"\n")
                status = self._read_line(deadline)
                payload = (self._read_exact(WRAM_BYTES, deadline)
                           if status == "WRAM" else None)
                if status == "WRAMZ":
                    payload = self._read_gzip(deadline)
                if status == "WRAMH":
                    payload = self._read_gzip(deadline, HOT_BYTES)
                if status == "NAV":
                    payload = self._read_exact(768, deadline)
                if status.startswith("WRAMB "):
                    wire = int(status[6:]) if status[6:].isdigit() else 0
                    payload, status = self._read_delta(status, deadline), "WRAMB"
                    self.stats["bytes"] += wire
                self.stats["requests"] += 1
                self.stats["seconds"] += time.monotonic() - started
                return status, payload
            except (OSError, subprocess.SubprocessError):
                # The stream may be mid-frame; restart once, then fail safe.
                self.close()
                if attempt:
                    raise

    def fetch_wram(self, require_marker=False):
        # The Steam Link link carries ~210 KB/s; gzip -1 shrinks the 128 KiB
        # snapshot ~3x, and hot reads (HOT_RANGES_KB) cut a decision's read
        # from ~290 ms to ~160 ms. With the observation server every read is
        # a complete current image sent as a delta (a few hundred bytes).
        if self.server:
            status, image = self._request("dltm" if require_marker else "dlt")
            if status == "STOP":
                return None
            if status == "WRAMB":
                return image
            if status != "NOSERVER":
                raise OSError(f"WRAM snapshot unavailable ({status})")
        if self.partial and self.base is not None and self.hot_reads < FULL_EVERY:
            status, hot = self._request("hotmz" if require_marker else "hotz")
            if status == "STOP":
                return None
            if status == "WRAMH":
                image = bytearray(self.base)
                offset = 0
                for start, count in HOT_RANGES_KB:
                    image[start * 1024:(start + count) * 1024] = hot[offset:offset + count * 1024]
                    offset += count * 1024
                if all(image[i] == self.base[i] for i in BASE_GUARD):
                    self.hot_reads += 1
                    return bytes(image)
        command = "obsm" if require_marker else "obs"
        status, payload = self._request(command + "z" if self.compress else command)
        if status == "STOP":
            return None
        if status not in ("WRAM", "WRAMZ"):
            self.base = None
            raise OSError(f"WRAM snapshot unavailable ({status})")
        self.base, self.hot_reads = payload, 0
        return payload

    def fetch_gambits(self):
        """The gambit priorities (tuple of 0..5) the player set in the game."""
        status, _ = self._request("gmb")
        digits = status[4:] if status.startswith("GMB ") else ""
        if len(digits) != len(GAMBIT_NAMES) or any(c not in "012345" for c in digits):
            raise OSError(f"gambits unavailable ({status})")
        return tuple(int(c) for c in digits)

    def fetch_combat(self):
        """The combat gambits (tuple of 0..5, COMBAT_NAMES order)."""
        status, _ = self._request("gmc")
        digits = status[4:] if status.startswith("GMC ") else ""
        if len(digits) != len(COMBAT_NAMES) or any(c not in "012345" for c in digits):
            raise OSError(f"combat gambits unavailable ({status})")
        return tuple(int(c) for c in digits)

    def fetch_quest(self):
        """The quest gambits (tuple of 0..5, QUEST_NAMES order)."""
        status, _ = self._request("gmq")
        digits = status[4:] if status.startswith("GMQ ") else ""
        if len(digits) != len(QUEST_NAMES) or any(c not in "012345" for c in digits):
            raise OSError(f"quest gambits unavailable ({status})")
        return tuple(int(c) for c in digits)

    def fetch_brain(self):
        """Numeric model (0..14) and saved critic state from the device."""
        status, _ = self._request("gmm")
        if not status.startswith("GMM "):
            raise OSError(f"AI brain settings unavailable ({status})")
        return parse_brain(status[4:])

    def fetch_familiar(self):
        """Monster slot (1..3) of the hero's familiar, or 0 for none."""
        status, _ = self._request("fam")
        if status not in ("FAM 0", "FAM 1", "FAM 2", "FAM 3"):
            raise OSError(f"familiar unavailable ({status})")
        return int(status[4:])

    def fetch_discipline(self):
        """The discipline selected in the game (0-15), or None for none."""
        status, _ = self._request("dsc")
        value = status[4:] if status.startswith("DSC ") else ""
        if not value.isdigit():
            raise OSError(f"discipline unavailable ({status})")
        n = int(value)
        return n if n < len(CLASS_NAMES) else None

    def fetch_party_disciplines(self):
        """Saved Girl and Sprite disciplines, or None for an unset slot."""
        status, _ = self._request("dpc")
        fields = status.split()
        if len(fields) != 3 or fields[0] != "DPC":
            raise OSError(f"party disciplines unavailable ({status})")
        try:
            values = [int(value) for value in fields[1:]]
        except ValueError as exc:
            raise OSError(f"party disciplines unavailable ({status})") from exc
        return [value if value < len(CLASS_NAMES) else None for value in values]

    def show_message(self, text: str) -> None:
        """Ask the proxy to draw a short two-line message box ('|' = new line)."""
        clean = MESSAGE_ALLOWED.sub("", text.replace("_", " "))[:65].strip()
        if not clean:
            return
        status, _ = self._request("msg " + clean)
        if status != "OK":
            raise OSError(f"Steam Link rejected message ({status})")

    def fetch_navigation(self):
        status, raw = self._request("nav")
        if status == "STOP":
            return None
        if status != "NAV" or len(raw) != 768:
            raise OSError("navigation snapshot unavailable")
        low, hero = raw[:256], raw[256:]
        def word(data, offset):
            return data[offset] | data[offset+1] << 8
        hp, maximum = word(hero,0x182), word(hero,0x184)
        return {"tick":low[0xF4], "map":word(low,0xDC)&0x1FF,
                "x":word(hero,2),"y":word(hero,4),"hp":hp,"max_hp":maximum,
                "layer":hero[0xB]&0x80,"ground":hero[0x48],
                "valid":low[0xE4]==1 and low[0xE6]==0xF and low[0xD0]==0 and
                low[0x7D]!=1 and low[0xD9]==1 and hero[0]==1 and hero[0x2C]==1 and
                not word(hero,0x190)&0xC160 and 0 < hp <= maximum <= 999}

    def send_control(self, command: str) -> None:
        """Experimental proxy commands that only tools (never Qwen) may send."""
        if (command not in CONTROL_COMMANDS and not BLINK_COMMAND.fullmatch(command)
                and not PARTY_ORDER_COMMAND.fullmatch(command)
                and not ALLY_CLASS_COMMAND.fullmatch(command)):
            raise ValueError(f"refusing unknown control command {command!r}")
        status, _ = self._request("act " + command)
        if status != "OK":
            raise OSError(f"Steam Link rejected {command!r} ({status})")

    def send_action(self, action: str) -> None:
        if action not in ACTIONS and action not in LONG_MOVES.values():
            raise ValueError(f"refusing non-allowlisted action {action!r}")
        status, _ = self._request("act " + action)
        if status != "OK":
            raise OSError(f"Steam Link rejected action {action!r} ({status})")


class AndroidRelayLink:
    """In-memory request/reply transport for the Android core relay."""

    def __init__(self, address: str):
        host, separator, port = address.rpartition(":")
        if not separator or not host or not port.isdigit():
            raise ValueError("Android listen address must be HOST:PORT")
        self.condition = threading.Condition()
        self.pending = None
        self.reply = None
        self.message = ""
        self.closed = False
        relay = self

        class Handler(http.server.BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.0"
            def do_POST(self):
                if self.path != "/som-ai/v1/step":
                    self.send_error(404); return
                try:
                    length = int(self.headers.get("Content-Length", "0"))
                except ValueError:
                    length = 0
                if length < WRAM_BYTES or length > WRAM_BYTES + 4096:
                    self.send_error(400); return
                data = self.rfile.read(length)
                header, separator, raw = data.partition(b"\n")
                if not separator or len(raw) != WRAM_BYTES:
                    self.send_error(400); return
                try:
                    status = json.loads(header.decode("utf-8"))
                except (UnicodeDecodeError, json.JSONDecodeError):
                    self.send_error(400); return
                if status.get("protocol") != ANDROID_PROTOCOL:
                    self.send_error(426); return
                with relay.condition:
                    if relay.closed or relay.pending is not None:
                        self.send_error(409); return
                    relay.pending = (raw, status)
                    relay.reply = None
                    relay.condition.notify_all()
                    deadline = time.monotonic() + 12
                    while relay.reply is None and not relay.closed:
                        remaining = deadline - time.monotonic()
                        if remaining <= 0: break
                        relay.condition.wait(remaining)
                    reply = relay.reply
                    relay.reply = None
                    relay.pending = None
                    relay.condition.notify_all()
                if reply is None:
                    self.send_error(504); return
                body = json.dumps(reply, separators=(",", ":")).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers(); self.wfile.write(body)
            def log_message(self, *_):
                pass

        self.server = http.server.ThreadingHTTPServer((host, int(port)), Handler)
        self.thread = threading.Thread(target=self.server.serve_forever,
                                       daemon=True, name="som-android-relay")
        self.thread.start()

    def _wait_pending(self):
        with self.condition:
            while self.pending is None and not self.closed:
                self.condition.wait(1.0)
            if self.closed:
                return None
            return self.pending

    def fetch_wram(self, require_marker=False):
        pending = self._wait_pending()
        return pending[0] if pending is not None else None

    def fetch_gambits(self):
        pending = self._wait_pending()
        text = pending[1].get("gambits", "") if pending else ""
        if len(text) != len(GAMBIT_NAMES) or any(c not in "012345" for c in text):
            raise OSError("Android gambits unavailable")
        return tuple(int(c) for c in text)

    def fetch_combat(self):
        pending = self._wait_pending()
        text = pending[1].get("combat", COMBAT_DEFAULTS) if pending else COMBAT_DEFAULTS
        if len(text) != len(COMBAT_NAMES) or any(c not in "012345" for c in text):
            text = COMBAT_DEFAULTS
        return tuple(int(c) for c in text)

    def fetch_quest(self):
        pending = self._wait_pending()
        text = pending[1].get("quest", QUEST_DEFAULTS) if pending else QUEST_DEFAULTS
        if len(text) != len(QUEST_NAMES) or any(c not in "012345" for c in text):
            text = QUEST_DEFAULTS
        return tuple(int(c) for c in text)

    def fetch_brain(self):
        pending = self._wait_pending()
        text = pending[1].get("brain", "0 1") if pending else "0 1"
        return parse_brain(text)

    def fetch_familiar(self):
        pending = self._wait_pending()
        value = pending[1].get("familiar", 0) if pending else 0
        return value if isinstance(value, int) and 0 <= value <= 3 else 0

    def fetch_navigation(self):
        raw = self.fetch_wram(True)
        if raw is None: return None
        low, hero = raw[:256], raw[0xE000:0xE200]
        word = lambda data, offset: data[offset] | data[offset + 1] << 8
        hp, maximum = word(hero, 0x182), word(hero, 0x184)
        return {"tick": low[0xF4], "map": word(low, 0xDC) & 0x1FF,
                "x": word(hero, 2), "y": word(hero, 4), "hp": hp,
                "max_hp": maximum, "layer": hero[0xB] & 0x80,
                "ground": hero[0x48], "valid": True}

    def show_message(self, text: str) -> None:
        clean = MESSAGE_ALLOWED.sub("", text.replace("_", " "))[:65].strip()
        if clean:
            with self.condition: self.message = clean

    def send_control(self, command: str) -> None:
        if (command not in CONTROL_COMMANDS and not PARTY_ORDER_COMMAND.fullmatch(command)
                and not ALLY_CLASS_COMMAND.fullmatch(command)):
            raise ValueError(f"refusing unknown control command {command!r}")
        self._respond(command)

    def send_action(self, action: str) -> None:
        if action not in ACTIONS and action not in LONG_MOVES.values():
            raise ValueError(f"refusing non-allowlisted action {action!r}")
        self._respond(action)

    def _respond(self, action):
        self._wait_pending()
        with self.condition:
            if self.closed or self.pending is None:
                raise OSError("Android relay closed")
            self.reply = {"protocol": ANDROID_PROTOCOL, "action": action,
                          "message": self.message,
                          "features": ["play_loop", "disciplines", "familiar", "learning"]}
            self.message = ""
            self.condition.notify_all()
            while self.pending is not None and not self.closed:
                self.condition.wait(1.0)

    def close(self):
        with self.condition:
            self.closed = True
            if self.pending is not None and self.reply is None:
                self.reply = {"protocol": ANDROID_PROTOCOL, "action": "ai_off",
                              "message": "AI stopped"}
            self.condition.notify_all()
        self.server.shutdown(); self.server.server_close()
        self.thread.join(timeout=2)


INTENT_MESSAGES = {
    "explore_frontier": "AI: exploring",
    "engage_enemy": "AI: fighting",
    "return_to_inn": "AI: HP low|heading back to the inn",
    "recover_at_inn": "AI: at the inn",
    "survive": "AI: HP low|retreating",
    "stuck": "AI: stuck|no open tile",
    "evade_enemy": "AI: body flicker|afterimage",
    "go_to_shop": "AI: plenty of GP|going to buy Candy",
    "cut_grass": "AI: cutting grass",
    "whip_cross": "AI: whip post|swinging across",
}


LOOP_MESSAGES = {"hunt_here": "AI: hunting here|fighting monsters",
                 "go_to_shop": "AI: going shopping|buying Candy",
                 "go_to_inn": "AI: going to the inn|to rest",
                 "go_to_save": "AI: going to save",
                 "await_inn_setup": "AI: inn unavailable|return commitment held",
                 "await_save_setup": "AI: save unavailable|commitment held"}


def loop_message(goal):
    """Overlay text for a play-loop goal change."""
    if goal and goal.startswith("hunt_map_"):
        return f"AI: off to hunt|map {goal.rsplit('_', 1)[1]}"
    return LOOP_MESSAGES.get(goal, f"AI: {str(goal).replace('_', ' ')}")


def shop_errand(wram, observation, shop, gold, threshold, stock=MAX_ITEM_COUNT):
    """Shop for Candy when healthy, rich, and carrying fewer than `stock`."""
    if not isinstance(shop, dict) or not isinstance(gold, dict):
        return None
    hero = (observation.get("party") or [{}])[0]
    hp, max_hp = hero.get("hp", 0), hero.get("max_hp", 0)
    if not max_hp or hp * 2 <= max_hp or candy_count(wram) >= min(stock, MAX_ITEM_COUNT):
        return None
    money = read_gold(wram, gold)
    if money is None or money < max(threshold, int(shop.get("price", 0))):
        return None
    return {"place": "shop", "anchor": shop}


# "Eagle eye": the whole work map is already inside each WRAM snapshot, so
# wider scans cost no extra SSH traffic. Each decision still acts on the 7x7
# close-up; wider views only fill the learned map that routes are planned on.
SURVEY_EVERY = 10          # decisions between 33x33 scans
SURVEY_RADIUS = 16
# The whole map when a new map is entered: a 65 x 65 window left the way
# round on map 23 (96 x 104) unknown, so he pushed at a wall (2026-11-20).
MAP_SURVEY_RADIUS = 64


ROM_PATH = "/home/apps/retroarch/roms/Snes/Secret of Mana, Turbo.smc"
ROM_TABLE_CACHE = Path.home() / ".local/state/flxtr/som-rom-exits.json"


def load_rom_exits(host, cache=ROM_TABLE_CACHE):
    """Parsed ROM exit tables (read-only SSH reads), or None to fail closed."""
    def run(command, binary):
        result = subprocess.run([*SSH_BASE, host, command], capture_output=True,
                                check=True, timeout=60)
        return result.stdout if binary else result.stdout.decode()

    def digest():
        text = run(f'sha1sum "{ROM_PATH}"', False).split()
        return text[0] if text else None

    try:
        return load_tables(lambda: run(f'cat "{ROM_PATH}"', True), cache, digest)
    except (OSError, RomLayoutError, subprocess.SubprocessError) as exc:
        print(f"[rom] exit table unavailable, using learned crossings only: {exc}",
              flush=True)
        return None


INN_RETRY_S = 300.0
GUARD_CHECK_S = 1.0         # a guard is judged by the HP this long after it
GUARD_MEMORY = 3            # guards remembered per enemy type
HERB_RETRY_S = 5.0          # between Medical Herb attempts
QUEST_TABLE_CACHE = Path.home() / ".local/state/flxtr/som-quest.json"


def load_quest(host, history, cache=QUEST_TABLE_CACHE):
    """som_quest.Quest from the ROM's boss and monster tables, or None."""
    def run(command, binary):
        result = subprocess.run([*SSH_BASE, host, command], capture_output=True,
                                check=True, timeout=60)
        return result.stdout if binary else result.stdout.decode()

    def digest():
        text = run(f'sha1sum "{ROM_PATH}"', False).split()
        return text[0] if text else None

    try:
        data = som_quest.load(lambda: run(f'cat "{ROM_PATH}"', True), cache, digest)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        print(f"[quest] tables unavailable, exploring instead: {exc}", flush=True)
        return None
    print(f"[quest] {len(data['bosses'])} boss spawns, {len(data['monsters'])} monster maps",
          flush=True)
    return som_quest.Quest(data, history, log=lambda line: print(line, flush=True))


MAX_CHARGE_FAILURES = 2


def weapon_note(weapon):
    """One log line for the equipped weapon, or why it is not trusted."""
    if not isinstance(weapon, dict):
        return None
    if not weapon.get("verified"):
        return "weapon fields not verified: " + ", ".join(weapon.get("failed_checks") or [])
    others = ", ".join(f"{name} {level}" for name, level in weapon["levels"].items()
                       if level and name != weapon["type"])
    return (f"{weapon['type']} tier {weapon['tier']} level {weapon['level']}" +
            (f" (also {others})" if others else ""))


def status_note(status):
    if not isinstance(status, dict):
        return None
    if not status.get("verified"):
        return f"status word {status.get('raw', 0):#06x} disagrees with HP; ignored"
    effects = ", ".join(status.get("effects") or []) or "normal"
    unknown = status.get("unknown_bits")
    return effects + (f" (+unknown bits {unknown:#06x})" if unknown else "") + \
        (", controls locked" if status.get("controls_locked") else "")


def survey(history, raw, radius):
    """Store a wide verified view in map memory; returns cells learned."""
    context = WRAM(raw).tile_context(radius=radius)
    if not context.get("runtime_verified"):
        return 0
    return history.remember_world({"tile_context": context})


def hide_familiar(observation, slot):
    """The hero's familiar is not an enemy: never target or fear it."""
    if not slot or not isinstance(observation, dict):
        return
    for enemy in observation.get("enemy_slots", []):
        if isinstance(enemy, dict) and enemy.get("slot") == slot:
            enemy["active"] = False
            enemy["familiar"] = True


def direct_candy(link, raw, timeout=1.5, who=0):
    """Candy without the ring: the proxy's use_candy queues the game's own
    heal (hero +0x1F3) and removes one Candy, the last one too (the ring
    calibration only knows a one-item ring); True once a Candy is gone and
    HP rose, else the ring macro takes over."""
    if raw is None or candy_count(WRAM(raw)) < 1:
        return False
    before = WRAM(raw)
    count, hp = candy_count(before), before.character(who)["hp"]
    try:
        link.send_control("use_candy" if who == 0 else f"use_candy_{who}")
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            time.sleep(0.25)
            now = WRAM(link.fetch_wram(False))
            if candy_count(now) < count:
                gained = max(0, now.character(who)["hp"] - hp)
                print(f"[candy] used on party slot {who + 1}: +{gained} HP observed, "
                      f"{candy_count(now)} left", flush=True)
                return True
    except (OSError, subprocess.SubprocessError):
        pass
    print("[candy] direct use not confirmed; using the ring", flush=True)
    return False


def guard_failing(evade_weight, can_dodge, low_hp, recent):
    """Evade instead of guarding, whatever the weights: below half HP, or
    when most recent guards against this monster type still lost HP
    (recent: [lost HP?], newest last)."""
    if not evade_weight or not can_dodge:
        return False
    return bool(low_hp or (len(recent) >= 2 and sum(recent) * 3 >= len(recent) * 2))


def poisoned(observation):
    hero = (observation.get("party") or [{}])[0] if isinstance(observation, dict) else {}
    status = hero.get("status")
    return isinstance(status, dict) and "poison" in (status.get("effects") or ())


HERB_REFUSED_S = 300.0       # after an unconfirmed use (sent, nothing changed)
herb_last_refused = False     # direct_herb sent use_herb and nothing changed


def npc_in_front(wram):
    """True with an NPC (identity >= 0x80 with an event) or the travelling
    merchant right in front of the hero, where an attack press talks instead
    (Turbo). Same box as the proxy's som_interact_ahead."""
    if wram is None:
        return False
    hx, hy = wram.u16(0x7EE002), wram.u16(0x7EE004)
    facing = wram.u8(0x7EE010)
    fx, fy = {0x02: (1, 0), 0x82: (-1, 0), 0x01: (0, 1)}.get(facing, (0, -1))
    layer = wram.u8(0x7EE00B) & 0x80
    for slot in range(3, 12):
        base = 0x7EE000 + 0x200 * slot
        if wram.u8(base) != 1 or (wram.u8(base + 0x0B) & 0x80) != layer:
            continue
        event = wram.u16(base + 0x3E) & 0xFFF
        if not (wram.u8(base + 0x180) >= 0x80 and 0 < event < 0x800):
            continue
        dx, dy = wram.u16(base + 2) - hx, wram.u16(base + 4) - hy
        along, across = dx * fx + dy * fy, (dy if fx else dx)
        if 0 <= along <= 28 and -14 <= across <= 14:
            return True
    return False


def npc_open_steps(planner, observation):
    try:
        return planner._passable_steps(observation.get("tile_context") or {})
    except Exception:  # noqa: BLE001 - no verified tiles: wait instead
        return ()


def direct_herb(link, raw, timeout=1.5):
    """Medical Herb without the ring (proxy use_herb): poison cleared and one
    Herb gone. Lullabud poison cost 2-3 HP a second on map 16 and killed him
    on the way back to the inn (2026-11-20). True once verified."""
    if raw is None:
        return False
    def herbs(wram):
        return next((item["count"] for item in wram.inventory()
                     if item["name"] == "medical_herb" and item["verified"]), 0)
    count = herbs(WRAM(raw))
    if not count:
        return False
    link.send_control("use_herb")
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        time.sleep(0.25)
        raw_now = link.fetch_wram(False)
        if raw_now is None:
            return False
        now = WRAM(raw_now)
        if herbs(now) < count and not (now.u16(0x7EE190) & 0x2000):
            print(f"[herb] cured poison: {herbs(now)} Medical Herb left", flush=True)
            return True
    # Sent, but no Herb gone and still poisoned: the proxy found none (97
    # refusals in one session, 2026-11-20). Waits HERB_REFUSED_S before the
    # next try instead of half a minute.
    global herb_last_refused
    herb_last_refused = True
    print("[herb] use_herb not confirmed; next try in "
          f"{HERB_REFUSED_S:.0f} s", flush=True)
    return False


def candy_fraction(weights):
    """HP fraction below which Candy is used: half when Candy weighs at
    least as much as resting at the inn, else only at critical HP."""
    return 0.5 if weights[GAMBIT_CANDY] >= weights[GAMBIT_INN] else 0.25


def apply_gambits(planner, play_loop, weights):
    """Weigh the activities against each other (see GAMBIT_DEFAULTS)."""
    fight, inn = weights[GAMBIT_FIGHT], weights[GAMBIT_INN]
    planner.peaceful = fight == 0
    planner.no_retreat = inn == 0
    # Fight over inn: rest later; inn over fight: rest earlier (8 % per step).
    planner.retreat_fraction = min(0.75, max(0.25, 0.5 + 0.08 * (inn - fight)))
    if play_loop is not None:
        play_loop.leave_fraction = min(0.85, max(0.3, 0.6 + 0.08 * (inn - fight)))


def candy_recipient(observation, fraction=0.5):
    """Prefer the active party member closest to being knocked out."""
    if not isinstance(observation, dict) or not observation.get("candy_count"):
        return None
    endangered = [(hero["hp"] / hero["max_hp"], index)
                  for index, hero in enumerate((observation.get("party") or [])[:3])
                  if hero.get("availability_byte") == 1 and
                  0 < (hero.get("hp") or 0) <= (hero.get("max_hp") or 0) * min(fraction, 0.35)]
    if endangered:
        return min(endangered)[1]
    return 0 if candy_wanted(observation, fraction) else None


def candy_wanted(observation, fraction=0.5, emergency=False):
    """Ring use needs space. Direct use can rescue a hero at critical HP."""
    if not isinstance(observation, dict) or not observation.get("candy_count"):
        return False
    hero = (observation.get("party") or [{}])[0]
    hp, max_hp = hero.get("hp", 0), hero.get("max_hp", 0)
    if not max_hp or not 0 < hp <= max_hp * fraction:
        return False
    if emergency and hp * 4 <= max_hp:
        return True
    actor = ((observation.get("tile_context") or {}).get("actor") or {})
    for enemy in observation.get("enemy_slots", []):
        if (enemy.get("active") and isinstance(actor.get("x_px"), int) and
                abs(enemy["x_px"] - actor["x_px"]) + abs(enemy["y_px"] - actor["y_px"]) < 64):
            return False
    return True


def send_action(host: str, action: str) -> None:
    # stdin carries an allowlisted command. No LLM text is interpolated into shell.
    cmd = [*SSH_BASE, host, "cat > /tmp/flxtr-som-ai-action"]
    subprocess.run(cmd, input=action + "\n", text=True, check=True, timeout=15)

def fetch_remote_wram(host: str, require_marker=False):
    """Read marker and WRAM in one SSH round trip; None means clean takeover."""
    remote = ("test -f /tmp/flxtr-som-ai-enabled || exit 44; "
              if require_marker else "") + "cat /tmp/flxtr-som-wram.bin"
    result = subprocess.run([*SSH_BASE, host, remote], capture_output=True, timeout=15)
    if require_marker and result.returncode == 44:
        return None
    if result.returncode:
        raise subprocess.CalledProcessError(result.returncode, result.args,
                                            output=result.stdout, stderr=result.stderr)
    return result.stdout

def remote_ring_ai_enabled(host: str) -> bool:
    try:
        result = subprocess.run(
            [*SSH_BASE, host,
             "test -f /tmp/flxtr-som-ai-enabled"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15)
        return result.returncode == 0
    except (OSError, subprocess.SubprocessError):
        return False

def clear_remote_ring_ai(host: str) -> None:
    """End one ring-controlled session using only the fixed marker path."""
    try:
        subprocess.run(
            [*SSH_BASE, host,
             "rm -f /tmp/flxtr-som-ai-enabled"],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=15,
            check=False)
    except (OSError, subprocess.SubprocessError):
        pass

def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="root@100.124.74.13")
    parser.add_argument("--ollama-url", default="http://127.0.0.1:11434")
    parser.add_argument("--model", default="qwen3:0.6b")
    parser.add_argument("--personality", choices=tuple(LINES), default="curious",
                        help="Non-modal AI dialogue style (default curious)")
    parser.add_argument("--no-personality", action="store_true",
                        help="Disable contextual AI speech bubbles")
    parser.add_argument("--play-loop", action="store_true",
                        help="deterministic hunt -> shop -> inn -> save cycle (som_play_loop.py)")
    parser.add_argument("--hunt-map", type=int,
                        help="play loop hunting map (default: best gold per HP from memory)")
    parser.add_argument("--wanted-classes", default="",
                        help="the player's wanted build: comma-separated classes the hero "
                             "trains and favours (names or 0-11) or an archetype (shinobi, "
                             "knight, ranger, mage, bard); empty = the AI decides")
    parser.add_argument("--trip-gold", type=int, default=100,
                        help="play loop: GP to earn per hunting trip")
    parser.add_argument("--no-anticipation", action="store_true",
                        help="never guard pre-emptively from learned enemy attack timing")
    parser.add_argument("--no-tactic-learning", action="store_true",
                        help="fight every enemy type the same way (no per-enemy press/kite/"
                             "close learning)")
    parser.add_argument("--block-learning", action="store_true",
                        help="guard with R after swings and when hit, learning per enemy "
                             "whether it pays, and counter after guarding (costs swings; "
                             "off by default)")
    parser.add_argument("--save-slot", type=int, choices=range(0, 5), default=1,
                        help="answer the innkeeper's after-stay save prompt with Yes "
                             "and save into this slot (1-4, the player's usual one); "
                             "0 never saves")
    parser.add_argument("--no-npc-talk", action="store_true",
                        help="Do not initiate conversations with nearby NPCs")
    parser.add_argument("--potos-story", action="store_true",
                        help="practice the Mantis Ant fight and head for the road out of Potos")
    parser.add_argument("--visit-map", type=int,
                        help="Travel to this map, then stay and talk to nearby NPCs")
    parser.add_argument("--policy", choices=("hybrid", "memory", "qwen"), default="hybrid",
                        help="hybrid uses Qwen for intentions and WRAM planning for execution")
    parser.add_argument("--objective", default="Explore slowly and attack occasionally")
    parser.add_argument("--party-ai", choices=("auto", "support", "independent"), default="auto",
                        help="Coordinate companion class moves in hybrid/memory play, "
                             "favor healing, or leave class moves fully autonomous")
    parser.add_argument("--steps", type=int, default=5)
    parser.add_argument("--interval", type=float, default=0.25)
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--wram-file", type=Path,
                        help="Path to raw 128-KiB WRAM dump; reread each step")
    parser.add_argument("--wram-remote", action="store_true",
                        help="Read /tmp/flxtr-som-wram.bin on target via SSH per step")
    parser.add_argument("--android-listen",
                        help="Receive Android snapshots on HOST:PORT instead of using SSH")
    parser.add_argument("--history-db", type=Path,
                        help="Optional persistent SQLite observation log")
    parser.add_argument("--ring-control", action="store_true",
                        help="Wait for the in-game Action Grid start gesture and stop on takeover")
    parser.add_argument("--hunt-direction", default="west",
                        choices=("west", "east", "north", "south", "none"),
                        help="Heading while healthy; Qwen may still choose engage/avoid")
    parser.add_argument("--shop-gold", type=int, default=500,
                        help="Buy Candy at the taught shop once gold reaches this")
    parser.add_argument("--gp-reward", type=float, default=GP_REWARD,
                        help="Reward points per GP gained")
    parser.add_argument("--hp-penalty", type=float, default=HP_PENALTY,
                        help="Penalty points per percent of max HP lost")
    parser.add_argument("--no-messages", action="store_true",
                        help="Do not draw AI status message boxes on the game screen")
    parser.add_argument("--ring-calibration", type=Path,
                        help="Ring calibration JSON from som_ring_probe.py "
                             "(default ~/.config/flxtr/som-ring.json)")
    parser.add_argument("--start-timeout", type=float, default=300.0,
                        help="Seconds to wait for Action Grid start when --ring-control is used")
    args = parser.parse_args()
    if args.potos_story and (args.policy != "memory" or not args.history_db or
                            args.play_loop or args.visit_map is not None or
                            not (args.wram_remote or args.wram_file) or
                            (not args.dry_run and not args.ring_control)):
        parser.error("--potos-story needs --policy memory, --history-db and WRAM "
                     "(live use requires --ring-control); omit --play-loop and --visit-map")
    if args.visit_map is not None and not 0 <= args.visit_map <= 511:
        parser.error("visit-map must be 0..511")
    if not (0 <= args.steps <= 30) or args.interval < 0.1:
        parser.error("steps must be 1..30, or 0 for continuous ring control; interval minimum is 0.1")
    if args.steps == 0 and not args.ring_control:
        parser.error("steps=0 is allowed only with --ring-control")
    if (args.policy in ("hybrid", "qwen") and
            args.ollama_url not in ("http://127.0.0.1:11434", "http://localhost:11434")):
        parser.error("only local Ollama is supported for this initial experiment")
    if args.wram_file and args.wram_remote:
        parser.error("choose one of --wram-file or --wram-remote")
    if args.ring_control and args.dry_run:
        parser.error("--ring-control requires a live SSH target")
    if args.ring_control and not args.wram_remote:
        parser.error("--ring-control requires --wram-remote for fail-closed perception")
    if not 1 <= args.start_timeout <= 3600:
        parser.error("start-timeout must be 1..3600 seconds")
    history = ObservationHistory(args.history_db) if args.history_db else None
    # Learned tiles and enemy records, summarised for each goal request.
    enemy_knowledge = EnemyKnowledge(history.connection) if history is not None else None
    if enemy_knowledge is not None:
        enemy_knowledge.refresh()        # the one slow full sum (~1.5 s), before play
    planner = MemoryPlanner(history)
    # Train only from live, takeover-guarded input. Offline dumps and sessions
    # without the physical-input marker cannot establish action attribution.
    learner = (CombatLearner(history.connection)
               if history is not None and args.wram_remote and args.ring_control and
               not args.dry_run else None)
    planner.combat_learner = learner
    map_guard = MapLoadGuard()
    doors = DoorLearner(history) if history is not None else None
    if history is not None and args.wram_remote and not args.dry_run and not args.android_listen:
        tables = load_rom_exits(args.host)
        if tables is not None:
            history.attach_rom(tables)
            confirmed, contradicted = history.rom_check_summary()
            state = ("trusted" if history.rom_exits_trusted() else
                     "NOT trusted (contradicted)" if contradicted else
                     "waiting for a confirming crossing")
            print(f"[rom] exit table of {len(tables.maps)} maps: {state} "
                  f"({confirmed} confirmed, {contradicted} contradicted crossings)",
                  flush=True)
    link = (AndroidRelayLink(args.android_listen) if args.android_listen else
            RemoteLink(args.host) if not args.dry_run else None)
    brain_controller = BrainController(args.ollama_url, args.model)
    critic = Critic(args.ollama_url)
    if args.ring_control and not args.android_listen:
        print(f"[ai] {args.policy} policy waiting for Action Grid confirmation", flush=True)
        deadline = time.monotonic() + args.start_timeout
        while not remote_ring_ai_enabled(args.host):
            if time.monotonic() >= deadline:
                print("[ai] stopped safely: Action Grid start timed out", file=sys.stderr)
                return 1
            time.sleep(1.0)
        print("[ai] Action Grid start received", flush=True)
    elif args.ring_control:
        print(f"[ai] {args.policy} policy waiting for Android AI gesture", flush=True)
    calibration = (Calibration.load(args.ring_calibration) if args.ring_calibration
                   else Calibration.load())
    candy_disabled = calibration is None
    candy_retry_at, candy_failures = 0.0, 0
    gambits = tuple(int(c) for c in GAMBIT_DEFAULTS)
    familiar_slot = 0
    apply_gambits(planner, None, gambits)       # the play loop follows on the first read

    def gambit(index):
        return gambits[index] > 0
    # A failed inn macro rests the inn for INN_RETRY_S, not for the whole run:
    # one missed save prompt left the hero waiting at full HP (2026-11-20).
    inn_disabled_until = 0.0
    herb_retry_at = 0.0
    guard_watch = None          # (when, hp, enemy) of the last guard, for GUARD_CHECK_S
    guard_results = {}          # enemy identity -> [lost HP?] of recent guards
    inn_lookalikes = set()
    surveyed_map, surveys_due = None, 0
    event_regions = EventRegionCache()
    shop_disabled = False
    shop = history.get_agent_state("shop") if history is not None else None
    gold = history.get_agent_state("gold") if history is not None else None
    print("[shop] " + (f"Candy shop known, buying from {args.shop_gold} GP"
                       if isinstance(shop, dict) else
                       "no shop taught: run tools/som_teach_shop.py once"), flush=True)
    print("[candy] direct use enabled" + (" with ring fallback" if calibration else ""),
          flush=True)
    messages = link is not None and not args.no_messages
    personality = (Personality(args.personality) if messages and
                   not args.no_personality else None)
    last_intention_spoken = None
    last_message = None

    def announce(text):
        nonlocal messages, last_message
        if not messages or text == last_message:
            return
        last_message = text
        try:
            link.show_message(text)
        except (OSError, subprocess.SubprocessError) as exc:
            messages = False
            print(f"[ai] message boxes disabled: {exc}", flush=True)
    def speak(event):
        if personality is None:
            return
        phrase = personality.speak(event)
        if phrase:
            # Prefix understood by som_overlay_set: screen-space speech bubble.
            # The proxy draws on a private video frame, never WRAM.
            announce("^" + phrase)
            print(f"[personality] {event}: {phrase}", flush=True)

    commentator = (Commentary(lambda text: qwen_comment(args.ollama_url, args.model, text))
                   if messages and args.policy == "hybrid" else None)
    npc_dialogue = (NpcDialogue(history, commentator)
                    if history is not None and args.wram_remote and not args.dry_run else None)

    if args.policy == "hybrid":
        threading.Thread(target=warm_model, args=(args.ollama_url, args.model),
                         daemon=True, name="som-qwen-warmup").start()
    previous = "none"
    repeated = 0
    invalid_replies = 0
    directive = objective_directive(args.objective)
    goal, goal_deadline = "hunt_here", 0
    directive_turns = 0
    directive_map = None
    director_results = queue.Queue()
    director_running = False
    movement_ack = MovementAck()
    reward_total = 0.0
    hero_facts = (None, None)
    charge_failures = 0
    orphan_ring_samples = 0
    orphan_ring_attempted = False
    respawn_dialogue = RespawnDialogue()
    game_over = GameOverWatch(history.connection if history is not None else None)
    game_over_load = GameOverLoad()   # Turbo's in-game reload after a death
    event_escape = EventEscape(log=lambda line: print(line, flush=True))
    play_loop = None
    save_disabled = False
    last_loop_goal = None
    last_story_status = ""
    story_finished = False
    npc_hint_key, npc_hint_until = None, -1
    block_learner = None
    boss_recorder = BossRecorder(log=lambda line: print(line, flush=True)) if args.wram_remote else None
    # Off by default: on maps 129/130 at level 5-6 the hero dealt ~5x the
    # damage it took with no blocking (13-14 Nov afternoon), but only 0.4-1.6x
    # once it guarded after swings and when hit; guarding costs swings.
    planner.build = None              # log the hero's build once it is read
    class_director = ClassDirector()  # picks the discipline that fits (class_<n>)
    party_class_directors = {who: ClassDirector(min_hold=COMPANION_HOLD_S) for who in (1, 2)}
    party_assist = PartyAssist()
    for party_director in party_class_directors.values():
        party_director.cooldown = COMPANION_HOLD_S
    # The player's own picks outlive a bridge restart (PICK_KEEP_S).
    stored_picks = history.get_agent_state("class_picks") if history is not None else None
    stored_picks = stored_picks if isinstance(stored_picks, dict) else {}
    discipline_initialized = False
    party_discipline_initialized = False
    party_discipline_checked_at = None
    player_plan = parse_classes(args.wanted_classes)
    if player_plan:
        class_director.set_plan(player_plan, fixed=True)
        print("[plan] player's wanted build: " +
              ", ".join(CLASS_NAMES[i] for i in player_plan), flush=True)
    class_record = (ClassRecord(history.connection)
                    if history is not None and args.policy in ("hybrid", "memory") else None)
    plan_checked_at = None
    spell_ready_at = 0.0
    buff_ready_at = 0.0                           # sabers / body buffs (BUFF_CLASSES)
    charge_settle_until = 0.0                     # an instant charge still running
    grass_restore, grass_clear_steps = None, 0   # weapon to put back after cutting
    tool_out = "sword"                           # tool weapon taken out (sword/whip)
    rope = RopeTactics()                          # Magic Rope out of dungeons
    weapon_tactics = WeaponTactics()              # B/Y weapon by distance, HP, levels
    # Which weapon suits which monster type: learned from kills, kept.
    stored_records = history.get_agent_state("weapon_vs_enemy") if history is not None else None
    if isinstance(stored_records, dict):
        weapon_tactics.records = stored_records
    jutsu = JutsuTactics()                        # Kawarimi / Shunshin (som_jutsu)
    trials = None                                 # learned thresholds (som_trials)
    iai = IaiTactics()                            # samurai Iaijutsu (som_class_arts)
    flykick = FlyingKickTactics()                 # monk flying kick (som_class_arts)
    discipline_checked_at = None                  # last read of the game's own class
    combat = tuple(int(c) for c in COMBAT_DEFAULTS)  # second gambit page
    style = dict(zip(COMBAT_NAMES, combat))
    critic_now, critic_nudged = set(), []          # critic test (som_critic_link)
    charge_failed = False
    fuma_swap_at = None                            # monotonic time to swap into the clone
    tactic_learner = attack_predictor = None
    if not args.no_anticipation and history is not None and args.policy in ("hybrid", "memory"):
        attack_predictor = AttackPredictor(history.connection)
        planner.attack_predictor = attack_predictor
    if not args.no_tactic_learning and history is not None and args.policy in ("hybrid", "memory"):
        tactic_learner = TacticLearner(history.connection,
                                       log=lambda line: print(line, flush=True))
        planner.tactic_learner = tactic_learner
        trials = TrialLearner(history.connection, log=lambda line: print(line, flush=True))
    if args.block_learning and history is not None and args.policy in ("hybrid", "memory"):
        block_learner = BlockLearner(history.connection, log=lambda line: print(line, flush=True))
        planner.block_learner = block_learner
    if args.play_loop and history is not None and args.policy in ("hybrid", "memory"):
        quest = load_quest(args.host, history) if isinstance(link, RemoteLink) else None
        play_loop = PlayLoop(history, args.hunt_map, args.trip_gold,
                             log=lambda line: print(line, flush=True),
                             inn_saves=bool(args.save_slot), quest=quest)
        planner.fight_all = True
        print(f"[loop] play loop on; phase {play_loop.phase}", flush=True)
    if history is not None:
        respawn_dialogue.restore_recent(history.connection)
        if respawn_dialogue.stage != "idle":
            print(f"[respawn] restored recent KO sequence: "
                  f"{respawn_dialogue.stage}", flush=True)
    if history is not None:
        print("[reward] " + ("+%g per GP gained, -%g per %% of max HP lost" %
                             (args.gp_reward, args.hp_penalty) if isinstance(gold, dict)
                             else "GP not calibrated (run tools/som_teach_shop.py); "
                             "only HP loss is penalized"), flush=True)
    last_party_order = None
    party_order_sent_at = float("-inf")
    step = 0
    while args.steps == 0 or step < args.steps:
        try:
            observation = None
            raw = None
            if args.wram_file:
                raw = args.wram_file.read_bytes()
                observation = WRAM(raw).observe(radius=5)
            elif args.wram_remote:
                # Fixed remote path; no model-generated command or file path.
                raw = (link.fetch_wram(args.ring_control) if link else
                       fetch_remote_wram(args.host, args.ring_control))
                if raw is None:
                    if learner is not None:
                        learner.cancel("physical takeover or game exit")
                    print("[ai] stopped by physical takeover or game exit", flush=True)
                    break
                observation = WRAM(raw).observe(radius=5)
            if observation is not None:
                # Model downloads are asynchronous; only completed pulls become
                # the active model. Settings are also read during Qwen-only play.
                if link and step % GAMBIT_REFRESH == 0:
                    try:
                        selected_model, critic_on = link.fetch_brain()
                        brain_controller.select(selected_model, critic_on)
                        critic.enabled = critic_on
                    except (OSError, subprocess.SubprocessError, AttributeError):
                        pass   # older device servers do not support gmm
                for notice in brain_controller.drain():
                    announce(notice)
                if args.model != brain_controller.model:
                    args.model = brain_controller.model
                    print(f"[ai-brain] switched director to {args.model}", flush=True)
                    if args.policy == "hybrid":
                        threading.Thread(target=warm_model,
                                         args=(args.ollama_url, args.model),
                                         daemon=True, name="som-ollama-new-model").start()
                for advice in critic.drain():
                    announce("Critic: " + advice)
                if link and step % GAMBIT_REFRESH == 0:
                    try:
                        familiar_slot = link.fetch_familiar()
                    except (OSError, subprocess.SubprocessError):
                        pass
                hide_familiar(observation, familiar_slot)
                map_guard.apply(observation)
                if args.potos_story and tactic_learner is not None:
                    tactic_learner.settle(observation)
                if boss_recorder is not None and raw is not None:
                    try:
                        boss_recorder.observe(raw, WRAM(raw))
                    except OSError as exc:
                        print(f"[boss] recording failed: {exc}", flush=True)
                        boss_recorder = None
                if doors is not None:
                    doors.observe(WRAM(raw), observation)
                if npc_dialogue is not None:
                    npc_dialogue.observe(WRAM(raw), observation)
                    bubble = commentator.poll(observation["map_id"]) if commentator else None
                    if bubble:
                        announce(bubble)
                        print(f"[npc-comment] {bubble}", flush=True)
                    for lesson in npc_dialogue.drain_lessons():
                        print(f"[npc-learn] map {lesson['map_id']} npc {lesson['npc_id']:#04x}: "
                              f"{lesson['new_lines']} new line(s); heading "
                              f"{','.join(lesson['directions']) or '-'}; names "
                              f"{', '.join(lesson['names']) or '-'}"
                              f"{'; warning' if lesson['warning'] else ''}"
                              f"{'; save point' if lesson['save'] else ''}", flush=True)
                if learner is not None:
                    learned = learner.observe(observation)
                    if learned is not None:
                        print(f"[learning] enemy={learned['enemy_id']:#04x} "
                              f"weapon={learned['weapon']} distance={learned['distance']}px "
                              f"damage={learned['damage']} hp_lost={learned['hp_lost']}",
                              flush=True)
                if personality is not None:
                    # Persistent memory, not just the previous map in this run.
                    # Check before the current observation is recorded/surveyed.
                    context_for_speech = observation.get("tile_context") or {}
                    map_for_speech = context_for_speech.get("map_id")
                    visited_before = False
                    if (history is not None and
                            context_for_speech.get("runtime_verified") and
                            isinstance(map_for_speech, int)):
                        visited_before = bool(history.connection.execute(
                            "SELECT 1 FROM tile_visits WHERE map_id=? LIMIT 1",
                            (map_for_speech,)).fetchone())
                    speech_event = personality.observation_event(
                        observation, visited_before=visited_before)
                    if speech_event:
                        speak(speech_event)
                # Game over -> title screen: record it and leave Continue to
                # the player. Nothing presses buttons outside a loaded game.
                death_event = game_over.observe(
                    observation, play_loop.phase if play_loop is not None else None)
                if death_event == "game_over":
                    if learner is not None:
                        learner.cancel("game over")
                    print(f"[death] game over: {game_over.describe()}; waiting on the "
                          "title screen for the player to Continue", flush=True)
                    announce(f"AI: died on map {game_over.last['map_id']}|press Continue")
                elif death_event == "resumed":
                    print("[death] game loaded again after the game over; resuming",
                          flush=True)
                    announce("AI: back in the game")
                hero_now = (observation.get("party") or [{}])[0]
                facts = (weapon_note(hero_now.get("weapon")), status_note(hero_now.get("status")))
                for label, before, after in zip(("weapon", "status"), hero_facts, facts):
                    if after != before and after is not None:
                        print(f"[{label}] {after}", flush=True)
                hero_facts = facts
            if npc_dialogue is not None and npc_dialogue.target is not None:
                npc_action = npc_dialogue.step(WRAM(raw), observation, planner)
                # NpcDialogue only advances in D0 0x83; Turbo often holds a
                # page in 0x84, which used to stall here for its 25 s timeout.
                if (npc_action is not None and npc_action[0] == "wait" and
                        npc_dialogue.phase == "dialogue" and npc_dialogue.target is not None):
                    escape = event_escape.observe(WRAM(raw))
                    if escape is not None:
                        npc_action = (escape[0], "NPC dialogue escape: " + escape[1])
                if npc_action is not None:
                    action, reason = npc_action
                    if learner is not None:
                        learner.cancel("NPC conversation")
                    link.send_action(action)
                    history.record(observation, action)
                    print(f"[npc] {reason}: {action}", flush=True)
                    previous = action
                    step += 1
                    time.sleep(args.interval)
                    continue
            if history is not None and observation is not None:
                history.record_combat(observation, previous if previous != "none" else None)
                money = read_gold(WRAM(raw), gold) if raw is not None else None
                reward = history.record_reward(observation, money, args.gp_reward,
                                               args.hp_penalty)
                if reward is not None:
                    reward_total += reward["score"]
                    held_now = (((observation.get("party") or [{}])[0].get("weapon") or {})
                                .get("type") if isinstance(observation, dict) else None)
                    if reward.get("enemy_id", -1) >= 0 and held_now and reward.get("gold_gained"):
                        weapon_tactics.record(reward["enemy_id"], held_now, reward["score"])
                        if history is not None:
                            history.set_agent_state("weapon_vs_enemy", weapon_tactics.records)
                    enemy = (f"enemy type {reward['enemy_id']:#04x}"
                             if reward["enemy_id"] >= 0 else "no enemy near")
                    print(f"[reward] {reward['score']:+.1f} "
                          f"(+{reward['gold_gained']} GP, -{reward['hp_lost']} HP, map "
                          f"{reward['map_id']}, {enemy}); run total {reward_total:+.1f}",
                          flush=True)
                here_context = observation.get("tile_context") or {}
                here = here_context.get("map_id")
                surveys_due -= 1
                if (raw is not None and here_context.get("runtime_verified") and
                        (here != surveyed_map or surveys_due <= 0) and
                        history.rom_tables is not None and
                        event_regions.refresh(WRAM(raw), here, history.rom_tables)):
                    exits = region_exits(event_regions.regions, here)
                    history.remember_exits(here, exits)
                    print(f"[rom] map {here}: {len(event_regions.regions)} event tiles, "
                          f"{len(exits)} direct exits to maps "
                          f"{sorted({item['to_map'] for item in exits})}", flush=True)
                if (raw is not None and here_context.get("runtime_verified") and
                        (here != surveyed_map or surveys_due <= 0)):
                    radius = MAP_SURVEY_RADIUS if here != surveyed_map else SURVEY_RADIUS
                    learned = survey(history, raw, radius)
                    if learned:
                        if here != surveyed_map:
                            print(f"[ai] eagle eye: mapped {learned} tiles of map {here}",
                                  flush=True)
                        surveyed_map, surveys_due = here, SURVEY_EVERY
            # Game over: the hero stays at HP 0 through the death text, a
            # menu and the load screens; confirm through them, bounded, so
            # training goes on from the last save (som_game_over).
            if observation is not None and args.policy in ("hybrid", "memory"):
                reload = game_over_load.observe(observation,
                                                WRAM(raw) if raw is not None else None)
                if reload is not None and reload[0] == "hold":
                    # The loader owns the controls until the save is back.
                    previous = "wait"
                    time.sleep(args.interval)
                    continue
                if reload is not None:
                    kind, reason = reload
                    print(f"[death] {reason}", flush=True)
                    if kind == "confirm":
                        if learner is not None:
                            learner.cancel("game over reload")
                        if link:
                            link.send_action("confirm")
                        elif not args.dry_run:
                            send_action(args.host, "confirm")
                        if game_over_load.presses == 1:
                            announce("AI: died|loading the last save")
                        previous = "wait"
                        continue
                    announce("AI: back from the last save" if kind == "loaded"
                             else "AI: could not load|please Continue by hand")
                    if kind == "loaded" and play_loop is not None:
                        hero = (observation.get("party") or [{}])[0] \
                            if isinstance(observation, dict) else {}
                        play_loop.died(None, hero.get("level"))
            # Ordinary KO in Turbo auto-respawns the hero but can leave an
            # event/dialogue awaiting one or more B presses. Only a witnessed
            # dead -> transition -> alive/event sequence authorizes confirms.
            # Generic story events and shops remain untouched.
            if observation is not None and args.policy in ("hybrid", "memory"):
                event_byte = WRAM(raw).u8(0x7E00D0) if raw is not None else None
                recovery_action = respawn_dialogue.observe(observation, event_byte)
                if recovery_action is not None:
                    if learner is not None:
                        learner.cancel("KO recovery")
                    if link:
                        link.send_action(recovery_action)
                    elif not args.dry_run:
                        send_action(args.host, recovery_action)
                    print(f"[respawn] advancing verified KO dialogue "
                          f"({respawn_dialogue.confirms}/"
                          f"{respawn_dialogue.max_confirms})", flush=True)
                    previous = "wait"
                    continue
                if respawn_dialogue.finished and respawn_dialogue.confirms == respawn_dialogue.max_confirms:
                    if not getattr(respawn_dialogue, "_limit_logged", False):
                        respawn_dialogue._limit_logged = True
                        print("[respawn] dialogue did not clear after bounded confirms; "
                              "stopping automatic event input", flush=True)
                # Any other dialogue/event screen: the planner only acts in
                # field mode, so press through it with verified, bounded
                # inputs (som_event_escape.py) instead of waiting forever.
                # The respawn handler `continue`s when it presses, so it keeps
                # priority; waiting on it alone deadlocked on KO text pages.
                if raw is not None and (not args.potos_story or
                                        observation.get("map_id") in (MANTIS_MAP, POTOS_MAP)):
                    escape = event_escape.observe(WRAM(raw))
                    if escape is not None:
                        escape_action, reason = escape
                        if learner is not None:
                            learner.cancel("dialogue escape")
                        if link:
                            link.send_action(escape_action)
                        elif not args.dry_run:
                            send_action(args.host, escape_action)
                        print(f"[escape] {reason}: {escape_action}", flush=True)
                        previous = "wait"
                        continue
            # The service can restart with the Candy item ring still on screen.
            # In that state CandyMacro.ready() raises BEFORE its cleanup try:
            # the regular planner then waits forever for field mode.
            # Require three consecutive raw WRAM snapshots of a genuine item
            # ring before one bounded recovery attempt. Never touch events,
            # shops, ordinary dialogs or a non-ring mode.
            mode = ((observation or {}).get("tile_context") or {}).get("game_mode")
            if (link and not args.dry_run and args.policy in ("hybrid", "memory") and
                    mode == "field" and observation is not None):
                assist = party_assist.step(observation,
                    {who: party_class_directors[who].current for who in (1, 2)},
                    time.monotonic())
                if assist is not None:
                    kind, command = assist
                    try:
                        if kind == "action":
                            link.send_action(command)
                        elif kind == "control":
                            link.send_control(command)
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[party] assist {kind} failed: {exc}", flush=True)
                    else:
                        if command:
                            print(f"[party] assist {kind}: {command}", flush=True)
                    previous = "wait"
                    time.sleep(max(args.interval, 0.12))
                    continue
            observed_ring = (raw is not None and mode == "ring" and
                             ring_open(WRAM(raw)))
            if mode == "field":
                orphan_ring_samples = 0
                orphan_ring_attempted = False
            elif observed_ring and link and args.policy in ("hybrid", "memory"):
                orphan_ring_samples += 1
                if orphan_ring_samples >= 3 and not orphan_ring_attempted:
                    if learner is not None:
                        learner.cancel("ring recovery")
                    orphan_ring_attempted = True
                    print("[candy] orphan ring after restart/failure; "
                          "attempting verified Cancel cleanup", flush=True)
                    try:
                        if calibration is None:
                            raise MacroFailed("no ring calibration for Cancel cleanup")
                        CandyMacro(link, calibration)._close_ring()
                        print("[candy] orphan ring closed; resuming field play", flush=True)
                        previous = "wait"
                        continue
                    except (MacroFailed, OSError) as exc:
                        candy_disabled = True
                        print(f"[candy] orphan ring cleanup failed: {exc}; "
                              "manual menu exit required", flush=True)
                        announce("AI: ring stuck|close manually")
            else:
                orphan_ring_samples = 0
            if (link and args.policy in ("hybrid", "memory") and mode == "field" and
                    time.monotonic() >= herb_retry_at and poisoned(observation)):
                # A proxy without use_herb (game not restarted yet) or a refused
                # use waits longer before the next try.
                herb_retry_at = time.monotonic() + HERB_RETRY_S * 6
                global herb_last_refused
                herb_last_refused = False
                herb_done = direct_herb(link, raw)
                if herb_last_refused:
                    herb_retry_at = time.monotonic() + HERB_REFUSED_S
                if herb_done:
                    herb_retry_at = time.monotonic() + HERB_RETRY_S
                    announce("AI: poisoned|Medical Herb")
                    previous = "wait"
                    continue
            if (link and not args.dry_run and args.policy in ("hybrid", "memory") and
                    time.monotonic() >= candy_retry_at and gambit(GAMBIT_CANDY) and mode == "field"
                    and (recipient := candy_recipient(observation, candy_fraction(gambits))) is not None):
                if learner is not None:
                    learner.cancel("Candy macro")
                announce("AI: HP low|using Candy")
                if direct_candy(link, raw, who=recipient):
                    previous = "wait"
                    continue
                if recipient or candy_disabled or not candy_wanted(observation, candy_fraction(gambits)):
                    candy_retry_at = time.monotonic() + CANDY_RETRY_S
                    previous = "wait"
                    continue
                try:
                    gained = CandyMacro(link, calibration,
                                        log=lambda text: print(text, flush=True)).run()
                    print(f"[candy] used Candy: +{gained} HP", flush=True)
                    candy_failures = 0
                    announce(f"AI: Candy +{gained} HP")
                except MacroFailed as exc:
                    # The ring refusing to open (balloon, a swing or a hit in
                    # progress) is transient: retry soon instead of losing
                    # Candy for the run, which let the hero die at low HP.
                    # Anything that went wrong inside the menu still
                    # disables Candy rather than fumbling repeatedly.
                    transient = any(text in str(exc) for text in CANDY_TRANSIENT)
                    candy_failures = candy_failures + 1 if transient else CANDY_MAX_RETRIES
                    if candy_failures < CANDY_MAX_RETRIES:
                        candy_retry_at = time.monotonic() + CANDY_RETRY_S
                        print(f"[candy] retry in {CANDY_RETRY_S:.0f}s "
                              f"({candy_failures}/{CANDY_MAX_RETRIES}): {exc}", flush=True)
                    else:
                        candy_disabled = True
                        print(f"[candy] disabled for this run: {exc}", flush=True)
                        announce("AI: Candy failed|see log")
                    # Handle a failure before CandyMacro entered its own
                    # cleanup block (for example a stale ring-mode read).
                    if raw is not None and ring_open(WRAM(raw)):
                        orphan_ring_samples = 3
                previous = "wait"
                continue
            if args.policy in ("hybrid", "memory"):
                context = observation.get("tile_context", {}) if isinstance(observation, dict) else {}
                current_map = context.get("map_id")
                wram_now = WRAM(raw) if raw is not None else None
                money = read_gold(wram_now, gold) if wram_now is not None else None
                hero_stats = ((observation.get("party") or [{}])[0] or {}).get("stats") \
                    if isinstance(observation, dict) else None
                build = classify_build(hero_stats)
                if build != planner.build:
                    planner.build, planner.build_profile = build, build_profile(build)
                    stats_text = " ".join(f"{k[:3].upper()} {v}" for k, v in (hero_stats or {}).items())
                    print(f"[build] hero is a {build} ({stats_text}): fights "
                          f"{build_profile(build).get('preferred') or 'by learned tactics'}",
                          flush=True)
                if link and step % GAMBIT_REFRESH == 0:
                    try:
                        weights = link.fetch_gambits()
                    except (OSError, subprocess.SubprocessError):
                        weights = gambits
                    if weights != gambits:
                        print("[gambits] " + ", ".join(
                            f"{name} {weight}" for name, weight in zip(GAMBIT_NAMES, weights)),
                              flush=True)
                    gambits = weights
                    apply_gambits(planner, play_loop, gambits)
                    try:
                        fighting = link.fetch_combat()
                    except (OSError, subprocess.SubprocessError, AttributeError):
                        fighting = combat
                    if fighting != combat:
                        print("[combat] " + ", ".join(
                            f"{name} {weight}" for name, weight in zip(COMBAT_NAMES, fighting)),
                              flush=True)
                    combat = fighting
                    style = dict(zip(COMBAT_NAMES, combat))
                    if play_loop is not None and play_loop.quest is not None:
                        try:
                            quest_weights = link.fetch_quest()
                        except (OSError, subprocess.SubprocessError, AttributeError):
                            quest_weights = play_loop.quest.weights
                        if quest_weights != play_loop.quest.weights:
                            print("[quest] " + ", ".join(
                                f"{n} {w}" for n, w in zip(QUEST_NAMES, quest_weights)),
                                  flush=True)
                        play_loop.quest.update(weights=quest_weights)
                    critic_now = critic_tags(read_critic() if critic.enabled else None)
                    style, nudged = nudge_style(style, critic_now)
                    if nudged and nudged != critic_nudged:
                        print(f"[critic] {', '.join(sorted(critic_now))}: "
                              f"+1 {', '.join(nudged)}", flush=True)
                    critic_nudged = nudged
                    # Press vs keep distance overrides the build's preference.
                    profile = dict(build_profile(build))
                    if style["distance"] > style["press"]:
                        profile["preferred"] = "kite"
                    elif style["press"] > style["distance"]:
                        profile["preferred"] = "press"
                    planner.build_profile = profile
                    planner.charge_disabled = charge_failed or style["charge"] == 0
                    class_director.cooldown = (None if style["classes"] == 0 else
                                               150.0 / style["classes"])
                    for party_director in party_class_directors.values():
                        party_director.cooldown = (None if style["classes"] == 0 else
                                                   COMPANION_HOLD_S)
                    weapon_tactics.cooldown = (None if style["weapons"] == 0 else
                                               12.0 / style["weapons"])
                    if style["weapons"]:
                        weapon_tactics.combat_cooldown = 2.4 / style["weapons"]
                shop_offer = (shop_errand(wram_now, observation, shop, gold, 0,
                                          gambits[GAMBIT_SHOP])
                              if wram_now is not None and not shop_disabled and
                              gambit(GAMBIT_SHOP) else None)
                summary = memory_summary(history, observation, money, shop_offer)
                if play_loop is not None and play_loop.quest is not None:
                    play_loop.quest.update(wram=wram_now, observation=observation)

                def reachable(map_id, here=current_map):
                    return (history is not None and
                            history.map_path(here, map_id) is not None)
                offered = offered_goals(summary, args.hunt_direction, reachable)
                if args.policy == "hybrid":
                    try:
                        requested_map, selected, director_error, asked, source_model = \
                            director_results.get_nowait()
                        director_running = False
                        if director_error is not None:
                            directive_turns = 3
                            directive_map = current_map
                            print(f"[qwen-director] unavailable; keeping goal {goal}: "
                                  f"{director_error}", flush=True)
                        elif (requested_map != current_map or selected not in offered or
                              source_model != args.model or
                              time.monotonic() - asked > DIRECTOR_MAX_AGE):
                            print(f"[qwen-director] ignored stale goal {selected}", flush=True)
                        else:
                            if selected != goal:
                                announce("Qwen goal: " + selected.replace("_", " "))
                            goal = selected
                            goal_deadline = step + TRAVEL_TIMEOUT
                            directive_turns = DIRECTOR_TURNS
                            directive_map = current_map
                            print(f"[qwen-director] goal={goal} (offered {', '.join(offered)})",
                                  flush=True)
                    except queue.Empty:
                        pass
                # A journey is kept until arrival or timeout; other goals are
                # reconsidered every DIRECTOR_TURNS decisions or on a new map.
                travelling = is_travel(goal) and step < goal_deadline
                if (args.policy == "hybrid" and play_loop is None and
                        not director_running and not travelling and
                        (directive_turns <= 0 or current_map != directive_map)):
                    # Qwen can take tens of seconds on CPU. Never freeze the
                    # controller; the goal arrives through a thread-safe queue.
                    facts = dict(summary)
                    try:
                        facts["situation"] = situation(
                            history, observation, enemy_knowledge,
                            set(summary.get("avoided_enemies") or ()))
                    except Exception as exc:  # thin or odd memory never blocks a goal
                        print(f"[qwen-director] no situation: {type(exc).__name__}: {exc}",
                              flush=True)
                    request = (current_map, facts, list(offered), goal, args.model)
                    def direct_in_background(request_data=request):
                        requested_map, facts, choices, current, selected_model = request_data
                        started = time.monotonic()
                        try:
                            coach = critic_coach(read_critic() if critic.enabled else None)
                            if coach:
                                print(f"[critic] coach: {coach}", flush=True)
                            selected = choose_goal(args.ollama_url, selected_model,
                                                   args.objective, facts, choices, current,
                                                   coach)
                            print(f"[qwen-director] answered in "
                                  f"{time.monotonic() - started:.1f}s", flush=True)
                            director_results.put((requested_map, selected, None, started,
                                                  selected_model))
                        except Exception as exc:  # any failure must free the director
                            director_results.put((requested_map, None,
                                                  f"{type(exc).__name__}: {exc}", started,
                                                  selected_model))
                    threading.Thread(target=direct_in_background, daemon=True,
                                     name="som-qwen-director").start()
                    director_running = True
                    directive_map = current_map
                    directive_turns = max(directive_turns, 3)
                    print(f"[qwen-director] thinking asynchronously; meanwhile goal {goal}",
                          flush=True)
                if goal not in offered and not is_travel(goal):
                    goal = "hunt_here"
                current_inn = (history.select_inn(
                    current_map, require_taught=True,
                    current_layer=context.get("actor", {}).get("layer"))
                    if history is not None else None)
                if current_inn is None and history is not None:
                    current_inn = history.safe_anchor()
                directive, goal_errand, done = goal_plan(
                    goal, summary, args.hunt_direction, current_inn, shop_offer)
                if play_loop is None and (done or (is_travel(goal) and (step >= goal_deadline or
                                                 (goal_errand is None and not done)))):
                    print(f"[goal] {goal} {'reached' if done else 'ended'}; hunting here",
                          flush=True)
                    goal, directive_turns = "hunt_here", 0
                    directive, goal_errand, _ = goal_plan(goal, summary, args.hunt_direction)
                auto_errand = (shop_errand(wram_now, observation, shop, gold, args.shop_gold,
                                           gambits[GAMBIT_SHOP])
                               if wram_now is not None and not shop_disabled and
                               gambit(GAMBIT_SHOP) else None)
                if play_loop is not None:
                    # The loop owns goals: no Qwen goal and no automatic shop detour.
                    inn_anchor = current_inn
                    save_point = history.get_agent_state("save")
                    loop_goal = play_loop.goal(
                        summary, shop_offer is not None,
                        isinstance(inn_anchor, dict) and bool(inn_anchor.get("face")) and
                        time.monotonic() >= inn_disabled_until and gambit(GAMBIT_INN),
                        isinstance(save_point, dict) and save_point.get("taught") and
                        not save_disabled and gambit(GAMBIT_SAVE), reachable)
                    planner.no_retreat = (play_loop.cornered(summary, reachable) or
                                          not gambit(GAMBIT_INN))
                    planner.stay_on_map = loop_goal == "hunt_here"
                    if loop_goal != last_loop_goal:
                        print(f"[loop] {play_loop.phase}: goal {loop_goal}", flush=True)
                        last_loop_goal = loop_goal
                        announce(loop_message(loop_goal))
                    goal = loop_goal
                    if goal in ("await_inn_setup", "await_save_setup"):
                        directive = "explore_unknown"
                        goal_errand = None
                    elif goal == "go_to_save":
                        directive = (f"explore_{args.hunt_direction}"
                                     if args.hunt_direction != "none" else "explore_unknown")
                        goal_errand = {"place": "save", "anchor": save_point,
                                       "arrive": "at_save"}
                    else:
                        directive, goal_errand, _ = goal_plan(
                            goal, summary, args.hunt_direction, inn_anchor, shop_offer)
                    # The normal SkyLoft service runs this loop by default.
                    # Without this path, NPC facts were remembered but unused.
                    # A short local clue can guide safe frontier exploration,
                    # never a shopping/inn/save/visit errand or combat decision.
                    if args.visit_map is None and goal_errand is None:
                        hint_before = npc_hint_key
                        heard, npc_hint_key, npc_hint_until = loop_hint_directive(
                            summary, goal, step, npc_hint_key, npc_hint_until)
                        if heard:
                            directive = heard
                            if npc_hint_key != hint_before:
                                clue = next((c for c in summary.get("npc_clues") or ()
                                             if c.get("quote") == npc_hint_key[3]), {})
                                remark = follow_comment(clue)
                                announce("^" + remark)
                                print(f"[npc-follow] {heard}: {remark} "
                                      f"(map {clue.get('map_id')} npc {clue.get('npc_id')})",
                                      flush=True)
                    auto_errand = None
                errand = goal_errand or auto_errand
                # A story trip walks past monsters (fighting back when hit,
                # above half HP): detours to fight on map 16 got him poisoned
                # by a Lullabud and sent home every trip (2026-11-20).
                if (play_loop is not None and play_loop.state.get("target_story") and
                        isinstance(errand, dict) and isinstance(errand.get("anchor"), dict) and
                        errand["anchor"].get("map_id") == play_loop.state.get("target")):
                    errand = dict(errand, avoid_fights=True)
                if args.visit_map is not None and current_map != args.visit_map:
                    errand = {"place": f"map {args.visit_map}", "anchor": {"map_id": args.visit_map},
                              "avoid_fights": True}
                elif args.visit_map == current_map:
                    errand = None
                # Hop past someone standing in the way (planner evade_past);
                # an evade gambit of 0 means the player wants no evading.
                planner.evade_past = bool(link and class_director.current in DODGE_CLASSES and
                                          style["evade"] > 0)
                planner.escape_dodge = planner.evade_past      # escapes evade along the route
                planner.blink = isinstance(link, RemoteLink)    # the Steam Link proxy
                planner.fuma_swap = planner.blink and class_director.current == NINJA
                if args.potos_story:
                    stage = story_stage(wram_now, observation)
                    if stage == "road_reached":
                        print("[story] Potos road reached after the Mantis Ant", flush=True)
                        story_finished = True
                        break
                    planner.mantis_lesson = stage == "fight"
                    planner.no_retreat = planner.fight_all = planner.mantis_lesson
                    errand = None
                    if stage == "leave" and any(
                            wp["next_map"] == ROAD_MAP
                            for wp in history.exit_waypoints(POTOS_MAP, ROAD_MAP)):
                        directive = "explore_unknown"
                        errand = {"place": "potos_road", "anchor": {"map_id": ROAD_MAP}}
                    elif stage == "leave":
                        print("[story] banishment complete; no verified direct road exit", flush=True)
                        story_finished = True
                        break
                    if stage != last_story_status:
                        print(f"[story] {stage or 'waiting for a verified Potos checkpoint'}",
                              flush=True)
                        last_story_status = stage
                if args.potos_story and not (planner.mantis_lesson or errand):
                    decision = PlannerDecision("wait", "waiting for a Potos checkpoint", "observe")
                else:
                    if args.potos_story and planner.mantis_lesson:
                        directive = "engage_enemy"
                    decision = planner.decide(observation, previous, directive, errand)
                    if (args.potos_story and errand and decision.intention in
                            ("explore_frontier", "leave_room", "replan", "stuck")):
                        print(f"[story] banishment complete; road route interrupted: "
                              f"{decision.reason}", flush=True)
                        story_finished = True
                        break
                    if (args.potos_story and decision.intention in
                            ("explore_frontier", "leave_room", "stuck")):
                        decision = PlannerDecision("wait", "waiting for a reachable story objective",
                                                   "observe")
                # Missing a taught inn/save macro must NOT freeze the hero.
                # The play-loop phase stays committed, but the deterministic
                # planner may explore, fight or evade while the interaction is
                # unavailable. The next observation retries the commitment.
                if (args.visit_map == current_map and decision.intention in
                        ("explore_frontier", "leave_room", "replan", "stuck")):
                    decision = PlannerDecision("wait", "at requested visit map", "visit_map")
                # An attack press facing an NPC talks to it: a swing at grass
                # beside the travelling merchant opened his Save/Buy/Sell menu,
                # which no cancel leaves (map 28, 2026-11-20). Step aside.
                if (decision.action in ("attack", "charge") and raw is not None and
                        npc_in_front(WRAM(raw))):
                    side = [step for step in (("step_up", "step_down") if
                                              WRAM(raw).u8(0x7EE010) in (0x02, 0x82)
                                              else ("step_left", "step_right"))
                            if step in npc_open_steps(planner, observation)]
                    decision = PlannerDecision(side[0] if side else "wait",
                                               "an NPC stands in front: no swing (it would "
                                               "talk); stepping aside", "replan")
                if (npc_dialogue is not None and not args.potos_story and
                        not args.no_npc_talk and gambit(GAMBIT_TALK) and
                        (gambits[GAMBIT_TALK] > gambits[GAMBIT_FIGHT] or
                         not enemy_within(observation, DASH_ENEMY_PX)) and
                        decision.intention in ("explore_frontier", "leave_room", "replan", "stuck", "visit_map")):
                    npc_action = npc_dialogue.consider(WRAM(raw), observation, planner)
                    if npc_action is not None:
                        action, reason = npc_action
                        decision = PlannerDecision(action, reason, "talk_to_npc")
                if history is not None and context.get("map_id") not in inn_lookalikes:
                    score = history.looks_like("inn", observation)
                    if score is not None:
                        inn_lookalikes.add(context.get("map_id"))
                        history.remember_place(context["map_id"], context["actor"]["layer"],
                                               *context["actor_tile"], "inn_candidate",
                                               f"looks like the taught inn ({score:.0%})",
                                               "tile_pattern")
                        print(f"[inn] map {context['map_id']} looks like the taught inn "
                              f"({score:.0%} of tiles); teach it to use it", flush=True)
                        announce("AI: this looks like an inn|teach it to use it")
                if link and not args.dry_run and mode == "field":
                    order = companion_order(args.party_ai, observation, decision,
                                            planner._get_intention(), directive)
                    now = time.monotonic()
                    elapsed = now - party_order_sent_at
                    if (elapsed >= PARTY_ORDER_MIN_INTERVAL_S and
                            (order != last_party_order or
                             (order and elapsed >= PARTY_ORDER_REFRESH_S))):
                        party_order_sent_at = now
                        try:
                            link.send_control(order or "party_release")
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            print(f"[party] order unavailable: {exc}", flush=True)
                        else:
                            if order != last_party_order:
                                print(f"[party] {order or 'released'}", flush=True)
                            last_party_order = order
                            # The order shares the device's one-command mailbox.
                            time.sleep(max(args.interval, 0.12))
                            continue
                if (link and wram_now is not None and not args.dry_run and
                        mode == "field"):
                    hero0 = (observation.get("party") or [{}])[0] or {}
                    # Infinite MP (test) refills above the maximum.
                    max_mp = max(hero0.get("max_mp") or 0, hero0.get("mp") or 0)
                    current_mp = hero0.get("mp") or 0
                    try:
                        levels = wram_now.weapons(0).get("levels") or {}
                    except (ValueError, KeyError, IndexError):
                        levels = {}
                    # The AI's wanted build: re-planned now and then from the
                    # class record, unless the player fixed it.
                    if (not class_director.wanted_fixed and (plan_checked_at is None or
                            time.monotonic() - plan_checked_at >= PLAN_REFRESH_S)):
                        plan_checked_at = time.monotonic()
                        wanted, plan_why = plan_classes(
                            build, class_record.stats() if class_record else None, max_mp,
                            team_record=class_record.team_stats() if class_record else None)
                        if class_director.set_plan(wanted):
                            names = ", ".join(CLASS_NAMES[i] for i in wanted)
                            print(f"[plan] wanted build: {names} ({plan_why})", flush=True)
                            announce(f"My path: {names[:40]}|AI build plan")
                    # Grass: keep the class, just slash with the sword and
                    # put the class weapon back afterwards.
                    try:
                        held = wram_now.weapons(0).get("type")
                    except (ValueError, KeyError, IndexError):
                        held = None
                    # Whip posts: the same with the whip (planner whip_cross).
                    tool = TOOL_WEAPONS.get(decision.intention)
                    if tool is not None:
                        grass_clear_steps = 0
                        label = "grass" if tool == "sword" else "whip"
                        if held is not None and held != tool:
                            try:
                                link.send_control(f"equip_{tool}")
                                if grass_restore is None:
                                    grass_restore = held
                                tool_out = tool
                                print(f"[{label}] {tool} out (was {held}): "
                                      f"{decision.reason}", flush=True)
                                previous = "wait"
                                continue
                            except (OSError, subprocess.SubprocessError, ValueError) as exc:
                                print(f"[{label}] {tool} switch failed: {exc}", flush=True)
                    elif grass_restore is not None:
                        grass_clear_steps += 1
                        if grass_clear_steps >= 10 and held == tool_out:
                            try:
                                link.send_control(f"equip_{grass_restore}")
                                print(f"[grass] back to the {grass_restore}", flush=True)
                            except (OSError, subprocess.SubprocessError, ValueError) as exc:
                                print(f"[grass] weapon restore failed: {exc}", flush=True)
                            grass_restore = None
                        elif held != tool_out:
                            grass_restore = None
                    # A class the player picked in the game wins over the
                    # director's last pick: its weapons are the ones used
                    # (a hand-picked monk kept getting the AI's sword and bow).
                    if (hasattr(link, "fetch_discipline") and (discipline_checked_at is None or
                            time.monotonic() - discipline_checked_at >= DISCIPLINE_CHECK_S)):
                        discipline_checked_at = time.monotonic()
                        try:
                            selected = link.fetch_discipline()
                        except (OSError, subprocess.SubprocessError) as exc:
                            selected = class_director.current
                            read_ok = False
                            print(f"[class] discipline read failed: {exc}", flush=True)
                        else:
                            read_ok = True
                        if not discipline_initialized:
                            if read_ok:
                                class_director.initialize(selected, stored_picks.get("0"))
                                discipline_initialized = True
                                print("[class] starting as " +
                                      (CLASS_NAMES[selected] if selected is not None else "unassigned") +
                                      (" (the player's pick)" if class_director.pinned else ""),
                                      flush=True)
                        elif class_director.adopt(selected):
                            print(f"[class] player picked {CLASS_NAMES[selected]}: "
                                  f"the AI keeps it", flush=True)
                    actor_now = context.get("actor") or {}
                    foes = [e for e in observation.get("enemy_slots", [])
                            if e.get("active") and not e.get("familiar")]
                    gaps = [max(abs(e["x_px"] - actor_now.get("x_px", 0)),
                                abs(e["y_px"] - actor_now.get("y_px", 0))) for e in foes]
                    # Until the game's class is known, a pick would overwrite it.
                    pick = None if (hasattr(link, "fetch_discipline") and
                                    not discipline_initialized) else class_director.choose(
                        build, levels, max_mp, False,
                        enemy_within(observation, CLASS_CONTACT_PX) or grass_restore is not None,
                        current_mp=current_mp,
                        hp_fraction=(hero0.get("hp") or 0) / max(1, hero0.get("max_hp") or 1),
                        enemies=len(foes), nearest=min(gaps) if gaps else None,
                        toughest=max((e.get("max_hp") or 0 for e in foes
                                      if e.get("hp_plausible")), default=0))
                    if pick is not None:
                        index, why = pick
                        try:
                            link.send_control(f"class_{index}")
                            class_director.switched(index)
                            print(f"[class] {CLASS_NAMES[index]}: {why}", flush=True)
                            announce(f"{CLASS_LINES[index]}|{CLASS_NAMES[index]}: {why[:28]}")
                            if decision.intention in TOOL_WEAPONS:
                                previous = "wait"   # let the tool weapon come out first
                                continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            print(f"[class] switch failed: {exc}", flush=True)
                    # The game's saved Girl/Sprite class is independent of the
                    # active hero. Give each AI-controlled companion its own
                    # director and class decision, using that member's build,
                    # weapon levels, HP, and MP.
                    if (hasattr(link, "fetch_party_disciplines") and
                            (party_discipline_checked_at is None or
                             time.monotonic() - party_discipline_checked_at >= DISCIPLINE_CHECK_S)):
                        party_discipline_checked_at = time.monotonic()
                        try:
                            party_classes = link.fetch_party_disciplines()
                        except (OSError, subprocess.SubprocessError) as exc:
                            party_classes = None
                            print(f"[class] companion discipline read failed: {exc}", flush=True)
                        if party_classes is not None:
                            if not party_discipline_initialized:
                                for who, selected in enumerate(party_classes, 1):
                                    party_class_directors[who].initialize(
                                        selected, stored_picks.get(str(who)))
                                party_discipline_initialized = True
                            else:
                                for who, selected in enumerate(party_classes, 1):
                                    if party_class_directors[who].adopt(selected):
                                        print(f"[class] player picked {CLASS_NAMES[selected]} for the "
                                              f"{'Girl' if who == 1 else 'Sprite'}: the AI keeps it",
                                              flush=True)
                    if party_discipline_initialized and party_discipline_checked_at is not None:
                        companion_switched = False
                        for who in (1, 2):
                            member = next((p for p in observation.get("party", [])
                                           if p.get("slot") == who + 1), None)
                            if (not member or member.get("availability_byte") != 1 or
                                    member.get("controller_binding") != 0 or
                                    (member.get("hp") or 0) <= 0):
                                continue
                            member_hp = member.get("hp") or 0
                            member_max_hp = member.get("max_hp") or 0
                            member_max_mp = member.get("max_mp") or 0
                            member_current_mp = member.get("mp") or 0
                            member_build = classify_build(member.get("stats"))
                            member_levels = (member.get("weapon") or {}).get("levels") or {}
                            member_director = party_class_directors[who]
                            member_pick = member_director.choose(
                                member_build, member_levels, member_max_mp, False,
                                False,  # companions can change roles during a fight
                                current_mp=member_current_mp,
                                hp_fraction=member_hp / max(1, member_max_hp),
                                enemies=len(foes), nearest=min(gaps) if gaps else None,
                                toughest=max((e.get("max_hp") or 0 for e in foes
                                              if e.get("hp_plausible")), default=0))
                            if member_pick is not None:
                                index, why = member_pick
                                try:
                                    link.send_control(f"ally_class_{who}_{index}")
                                    member_director.switched(index)
                                    print(f"[class] {('Girl' if who == 1 else 'Sprite')} -> "
                                          f"{CLASS_NAMES[index]}: {why}", flush=True)
                                    companion_switched = True
                                    break
                                except (OSError, subprocess.SubprocessError, ValueError) as exc:
                                    print(f"[class] companion switch failed: {exc}", flush=True)
                        if companion_switched:
                            # The order shares the device's one-command mailbox.
                            time.sleep(max(args.interval, 0.12))
                            previous = "wait"
                            continue
                    if history is not None:
                        picks = dict(stored_picks)
                        known = ({0: class_director} if discipline_initialized else {})
                        if party_discipline_initialized:
                            known.update(party_class_directors)
                        for who, director in known.items():
                            state = director.pick_state()
                            if state is None:
                                picks.pop(str(who), None)
                            else:
                                picks[str(who)] = state
                        if picks != stored_picks:
                            stored_picks = picks
                            history.set_agent_state("class_picks", picks)
                    # The Magic Rope: out of a dungeon we only circle in, or
                    # on the way to the inn or the shop.
                    rope_line = rope.see_map(context.get("map_id"))
                    if rope_line:
                        print(f"[rope] {rope_line}", flush=True)
                    rope_why = rope.decide(wram_now, context.get("map_id"), decision.intention,
                                           enemy_within(observation, CLASS_CONTACT_PX), foes)
                    if rope_why is not None:
                        try:
                            link.send_control("use_rope")
                            rope.used(context.get("map_id"))
                            print(f"[rope] Magic Rope: {rope_why}", flush=True)
                            announce("AI: Magic Rope!|" + rope_why[:28])
                            time.sleep(max(args.interval, 0.12))
                            previous = "wait"
                            continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            print(f"[rope] use failed: {exc}", flush=True)
                    hp, max_hp = hero0.get("hp") or 0, hero0.get("max_hp") or 0
                    # Alternate the class's two weapons (som_weapon_tactics):
                    # reach against the nearest enemy, low HP, training.
                    # Not mid-charge. A planned swing still lets the hero
                    # take the shorter weapon when the enemy is inside its
                    # reach: up close the planner attacks every decision, so
                    # the bow stayed out point-blank (205 decisions in an
                    # hour within 28 px, 16 Nov).
                    if (class_director.current is not None and grass_restore is None and
                            held is not None and decision.action != "charge"):
                        actor = context.get("actor") or {}
                        near = sorted(((max(abs(e["x_px"] - actor.get("x_px", 0)),
                                             abs(e["y_px"] - actor.get("y_px", 0))),
                                         e.get("identity"), e.get("max_hp") or 0)
                                        for e in observation.get("enemy_slots", [])
                                        if e.get("active") and not e.get("familiar")),
                                      key=lambda item: item[0])
                        gaps = [gap for gap, _, _ in near]
                        foe_type = near[0][1] if near else None
                        # Carry the boss-training lesson into ordinary fights:
                        # favor reach when the party is under pressure, not
                        # only when the target crosses the old boss HP cutoff.
                        party = observation.get("party") or []
                        wounded_allies = any(
                            member.get("max_hp", 0) and 0 < member.get("hp", 0) <=
                            member["max_hp"] * 0.60 for member in party)
                        dangerous_target = bool(near and hero0.get("max_hp") and
                                                near[0][2] >= hero0["max_hp"])
                        ranged_pressure = bool(near and (
                            len(foes) > 1 or wounded_allies or dangerous_target or
                            (max_hp and hp / max_hp < 0.60)))
                        primary, secondary = CLASS_WEAPONS[class_director.current]
                        # B chains (Taijutsu, Weapon Flow): the proxy swaps
                        # the weapon on B itself; any of the chain's is B.
                        b_held = (primary if held in B_CHAIN_WEAPONS.get(
                            class_director.current, ()) else held)
                        swap = weapon_tactics.decide(primary, secondary, b_held,
                                                     min(gaps) if gaps else None,
                                                     hp / max_hp if max_hp else 1.0, levels,
                                                     third=THIRD_WEAPONS.get(
                                                         class_director.current),
                                                     enemy=foe_type, prefer_range=ranged_pressure)
                        if swap is not None and swap[0] == b_held:
                            swap = None
                        if (swap is not None and decision.action == "attack" and
                                not (ranged_pressure and weapon_reach(swap[0]) > weapon_reach(held)) and
                                not (weapon_reach(swap[0]) < weapon_reach(held) and
                                     gaps and min(gaps) <= weapon_reach(swap[0]))):
                            weapon_tactics.refused()     # swing now; reconsider next look
                            swap = None
                        if swap is not None:
                            weapon, why = swap
                            try:
                                link.send_control(f"equip_{weapon}")
                                print(f"[weapon] {held} -> {weapon}: {why}", flush=True)
                                announce(f"AI: {weapon}|{why[:30]}")
                                previous = "wait"
                                continue
                            except (OSError, subprocess.SubprocessError, ValueError) as exc:
                                weapon_tactics.refused()
                                print(f"[weapon] switch failed: {exc}", flush=True)
                    # One trials sample per decision: settle the last one
                    # before this decision's knobs are read (jutsu, evade).
                    if trials is not None:
                        trials.record(observation)
                    # Kawarimi before an expected hit, Shunshin clones in a
                    # fight (som_jutsu); the evade below stays the plain hop.
                    if class_director.current is not None and grass_restore is None:
                        actor = context.get("actor") or {}
                        near = [max(abs(e["x_px"] - actor.get("x_px", 0)),
                                    abs(e["y_px"] - actor.get("y_px", 0)))
                                for e in observation.get("enemy_slots", [])
                                if e.get("active") and not e.get("familiar") and
                                isinstance(e.get("x_px"), int) and isinstance(e.get("y_px"), int)]
                        learned = {}
                        foe = (min((e for e in observation.get("enemy_slots", [])
                                    if e.get("active") and not e.get("familiar") and
                                    isinstance(e.get("x_px"), int) and
                                    isinstance(e.get("y_px"), int)),
                                   key=lambda e: max(abs(e["x_px"] - actor.get("x_px", 0)),
                                                     abs(e["y_px"] - actor.get("y_px", 0))),
                                   default=None) if near else None)
                        if trials is not None and foe is not None:
                            identity = foe.get("identity")
                            if class_director.current in JUTSU_DODGE:
                                learned["kawarimi_px"] = trials.value("kawarimi_px", identity)
                                learned["kawarimi_hp"] = trials.value("kawarimi_hp", identity)
                            if class_director.current == NINJA:
                                learned["shunshin_px"] = trials.value("shunshin_px", identity)
                        cast = jutsu.decide(class_director.current, held,
                                            min(near) if near else None,
                                            hp / max_hp if max_hp else 1.0,
                                            decision.action == "block", style["evade"],
                                            **learned)
                        if cast is not None:
                            name, why = cast
                            try:
                                link.send_control(name)
                                print(f"[jutsu] {name}: {why}", flush=True)
                                announce(f"AI: {name.capitalize()}|{why[:30]}")
                                if name == "kawarimi" and decision.action == "block":
                                    previous = "wait"
                                    continue    # armed instead of guarding
                            except (OSError, subprocess.SubprocessError, ValueError) as exc:
                                jutsu.refused(name)
                                print(f"[jutsu] {name} failed: {exc}", flush=True)
                    now = time.monotonic()
                    command = None
                    if (class_director.current is not None and now >= spell_ready_at and
                            style["magic"] > 0 and current_mp >= MIN_SPELL_MP):
                        party = observation.get("party") or []
                        if (class_director.current == 4 and any(
                                member.get("max_hp", 0) and member.get("hp") == 0
                                for member in party[1:])):
                            command = "cast_revive"
                        elif class_director.current in HEALERS and any(
                                member.get("max_hp", 0) and
                                0 < member.get("hp", 0) < member["max_hp"] * 0.40
                                for member in party):
                            command = "cast_heal"
                        elif (class_director.current in BUFF_CLASSES and
                              now >= buff_ready_at and
                              decision.intention in ("engage_enemy", "defend_enemy") and
                              enemy_within(observation, DASH_ENEMY_PX)):
                            # Saber / body buff as a fight starts, then
                            # BUFF_EVERY_S before the next one.
                            command = "cast_buff"
                            buff_ready_at = now + BUFF_EVERY_S
                        elif (class_director.current in ATTACK_MAGIC and
                              decision.intention == "engage_enemy" and
                              enemy_within(observation, DASH_ENEMY_PX)):
                            command = "cast_attack"
                    if command:
                        try:
                            link.send_control(command)
                            spell_ready_at = now + 14.0 / style["magic"]
                            print(f"[magic] {command} as {CLASS_NAMES[class_director.current]}",
                                  flush=True)
                            previous = "wait"
                            continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            print(f"[magic] {command} failed: {exc}", flush=True)
                            spell_ready_at = now + 30.0
                # Guard vs evade (combat gambits): a planned block becomes the
                # class's evade/jutsu when evading is weighted higher, and is
                # dropped when guarding is 0. Equal weights (the default 2/2
                # never evaded once, 16 Nov): som_trials learns per enemy type
                # which of the two costs less HP.
                hero_hp_now = ((observation.get("party") or [{}])[0].get("hp")
                               if isinstance(observation, dict) else None)
                if guard_watch is not None and time.monotonic() - guard_watch[0] >= GUARD_CHECK_S:
                    _, hp_then, foe_id = guard_watch
                    guard_watch = None
                    if isinstance(hp_then, int) and isinstance(hero_hp_now, int):
                        record = guard_results.setdefault(foe_id, [])
                        record.append(hero_hp_now < hp_then)
                        del record[:-GUARD_MEMORY]
                if link and decision.action == "block":
                    foe = min((e for e in observation.get("enemy_slots", [])
                               if e.get("active") and not e.get("familiar") and
                               isinstance(e.get("x_px"), int)),
                              key=lambda e: abs(e["x_px"] - (context.get("actor") or {})
                                                .get("x_px", 0)), default=None)
                    foe_id = (foe or {}).get("identity")
                    evade_now = style["evade"] > style["guard"]
                    if (abs(style["evade"] - style["guard"]) <= 1 and style["evade"] and
                            trials is not None and class_director.current in DODGE_CLASSES):
                        evade_now = bool(trials.value("evade", foe_id))
                    # Guarding that does not work: the guard weight (5) beat the
                    # evade weight (4) so he never evaded once while taking 131
                    # hits in 6 h (2026-11-20). Evade when guarding lost HP in
                    # most recent tries against this monster, or below half HP.
                    hero = (observation.get("party") or [{}])[0]
                    low = bool(hero.get("max_hp")) and (hero.get("hp") or 0) * 2 < hero["max_hp"]
                    failed = guard_results.get(foe_id, [])
                    if guard_failing(style["evade"], class_director.current in DODGE_CLASSES,
                                     low, failed):
                        if not evade_now:
                            print(f"[combat] guarding fails vs enemy "
                                  f"{foe_id if foe_id is not None else '?'} "
                                  f"({sum(failed)}/{len(failed)} lost HP{', low HP' if low else ''})"
                                  f": evading", flush=True)
                        evade_now = True
                    if not evade_now:
                        guard_watch = (time.monotonic(), hero_hp_now, foe_id)
                    if evade_now and class_director.current in DODGE_CLASSES:
                        try:
                            link.send_control("evade")
                            print(f"[combat] evade instead of guarding ({decision.reason})",
                                  flush=True)
                            previous = "wait"
                            continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            print(f"[combat] evade failed: {exc}", flush=True)
                    if style["guard"] == 0:
                        decision = PlannerDecision("wait", "guarding is off (combat gambit 0)",
                                                   decision.intention)
                # Samurai: Iaijutsu (charge level 3/4 at once) instead of a
                # plain swing, one per 3 s (som_class_arts).
                if (link and decision.action == "attack" and
                        class_director.current == BUSHIDO and not args.dry_run):
                    foes = [e for e in observation.get("enemy_slots", [])
                            if e.get("active") and not e.get("familiar")]
                    draw = iai.decide("attack",
                                      max((e.get("max_hp") or 0 for e in foes
                                           if e.get("hp_plausible")), default=0),
                                      sum(1 for e in foes if enemy_within(
                                          {"tile_context": observation.get("tile_context"),
                                           "enemy_slots": [e]}, 64)))
                    if draw is not None:
                        try:
                            link.send_control(draw)
                            print(f"[iai] {draw} ({decision.reason})", flush=True)
                            announce(f"AI: Iaijutsu|level {draw[-1]}")
                            previous = "attack"
                            continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            iai.refused()
                            print(f"[iai] {draw} failed: {exc}; plain swing", flush=True)
                # Monk: the flying kick (run + kick) at an enemy in line
                # ahead, past the glove's reach but within the run.
                if (link and class_director.current == MARTIAL_ARTS and not args.dry_run and
                        grass_restore is None and decision.action != "charge"):
                    actor = context.get("actor") or {}
                    kick = flykick.decide(
                        actor.get("facing"), actor.get("x_px"), actor.get("y_px"),
                        [(e["x_px"], e["y_px"]) for e in observation.get("enemy_slots", [])
                         if e.get("active") and not e.get("familiar") and
                         isinstance(e.get("x_px"), int) and isinstance(e.get("y_px"), int)])
                    if kick is not None:
                        if "no_finisher" in critic_now:     # critic: finish more often
                            flykick.ready_at -= KICK_COOLDOWN_S * (1 - FINISHER_COOLDOWN_SCALE)
                        try:
                            link.send_control(kick)
                            print(f"[kick] flying kick ({decision.reason})", flush=True)
                            announce("AI: Flying kick|run and kick")
                            previous = "attack"
                            continue
                        except (OSError, subprocess.SubprocessError, ValueError) as exc:
                            flykick.refused()
                            print(f"[kick] flying kick failed: {exc}", flush=True)
                # Charged attacks without holding: the proxy's special_<n>
                # sets the gauge once the swing ends (needs a class).
                # One at a time: the proxy takes commands through a file and
                # needs the swing plus the release (~1 s) to finish one;
                # resending every decision (8 a second, 2026-11-16) only
                # overwrote it. Until then the hero waits.
                if (decision.action == "charge" and class_director.current is not None and
                        time.monotonic() < charge_settle_until):
                    decision = PlannerDecision("wait", "charged attack under way",
                                               decision.intention)
                if (link and decision.action == "charge" and class_director.current is not None and
                        1 <= (decision.charge_stage or 0) <= 8):
                    try:
                        link.send_control(f"special_{decision.charge_stage}")
                        charge_settle_until = time.monotonic() + CHARGE_SETTLE_S
                        print(f"[charge] stage {decision.charge_stage} without holding",
                              flush=True)
                        previous = "attack"
                        continue
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[charge] instant stage failed: {exc}; holding instead",
                              flush=True)
                if link and decision.action == "charge":
                    if learner is not None:
                        learner.cancel("charged attack macro")
                    try:
                        result = ChargeMacro(link, decision.charge_stage,
                                             decision.enemy_slot,
                                             log=lambda text: print(text, flush=True)).run()
                        if result["interrupted"]:
                            print(f"[charge] hit while charging (stage {result['stage']}); "
                                  "released", flush=True)
                        else:
                            print(f"[charge] stage {result['stage']} attack released; "
                                  f"enemy damage {result['damage']}", flush=True)
                            announce(f"AI: charged attack|stage {result['stage']}")
                    except ChargeFailed as exc:
                        charge_failures += 1
                        print(f"[charge] failed ({charge_failures}/{MAX_CHARGE_FAILURES}): "
                              f"{exc}", flush=True)
                        if charge_failures >= MAX_CHARGE_FAILURES:
                            planner.charge_disabled = charge_failed = True
                            print("[charge] disabled for this run; plain swings only",
                                  flush=True)
                    previous = "attack"
                    continue
                if link and errand and decision.intention == "at_shop":
                    if learner is not None:
                        learner.cancel("shop macro")
                    announce("AI: buying Candy")
                    cancel = calibration.cancel_action if calibration else "cancel"
                    try:
                        spent = ShopMacro(link, shop, gold, cancel=cancel,
                                          log=lambda text: print(text, flush=True)).run()
                        print(f"[shop] bought Candy for {spent} GP", flush=True)
                        announce(f"AI: bought Candy|-{spent} GP")
                    except MacroFailed as exc:
                        shop_disabled = True
                        print(f"[shop] disabled for this run: {exc}", flush=True)
                        announce("AI: shopping failed|see log")
                    previous = "wait"
                    continue
                if (link and time.monotonic() >= inn_disabled_until and history is not None and
                        decision.intention == "recover_at_inn"):
                    anchor = current_inn
                    if (isinstance(anchor, dict) and anchor.get("taught") and
                            anchor.get("face")):
                        if learner is not None:
                            learner.cancel("inn macro")
                        announce("AI: staying at the inn")
                        cancel = calibration.cancel_action if calibration else "cancel"
                        try:
                            inn = InnMacro(link, anchor, cancel=cancel,
                                           log=lambda text: print(text, flush=True),
                                           save_slot=(args.save_slot or None)
                                           if gambit(GAMBIT_SAVE) else None)
                            gained = inn.run()
                            print(f"[inn] stayed at the inn: +{gained} HP", flush=True)
                            announce("AI: rested at the inn|HP restored")
                            if inn.saved:
                                announce(f"AI: game saved|slot {args.save_slot}")
                            if play_loop is not None:
                                play_loop.inn_done()
                                if inn.saved:
                                    play_loop.save_done()
                        except MacroFailed as exc:
                            if play_loop is not None:
                                play_loop.inn_failed(str(exc))
                            inn_disabled_until = time.monotonic() + INN_RETRY_S
                            print(f"[inn] resting the inn for {INN_RETRY_S:.0f} s: {exc}", flush=True)
                            announce("AI: inn failed|see log")
                        previous = "wait"
                        continue
                if (link and play_loop is not None and decision.intention == "at_save" and
                        isinstance(errand, dict) and errand.get("place") == "save"):
                    if learner is not None:
                        learner.cancel("save macro")
                    announce("AI: saving the game")
                    cancel = calibration.cancel_action if calibration else "cancel"
                    try:
                        pages = SaveMacro(link, errand["anchor"], cancel=cancel,
                                          log=lambda text: print(text, flush=True)).run()
                        print(f"[save] saved; pages {pages[-2:]}", flush=True)
                        announce("AI: game saved")
                        play_loop.save_done()
                    except MacroFailed as exc:
                        save_disabled = True
                        print(f"[save] disabled for this run: {exc}", flush=True)
                        announce("AI: save failed|see log")
                        play_loop.save_failed(str(exc))
                    previous = "wait"
                    continue
                if link and fuma_swap_at is not None and time.monotonic() >= fuma_swap_at:
                    fuma_swap_at = None
                    try:
                        link.send_control("fuma_swap")
                        print("[ai] fuma swap: into the clone beside the monster", flush=True)
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[ai] fuma swap failed: {exc}", flush=True)
                    previous = "wait"
                    continue
                if link and decision.intention == "blink":
                    print(f"[ai] intent=blink: {decision.reason}", flush=True)
                    try:
                        link.send_control(decision.action)
                        announce("AI: Blink|escaping" if decision.reason.startswith("escaping")
                                 else "AI: Blink|out of the trap")
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[ai] blink failed: {exc}", flush=True)
                    previous = "wait"
                    continue
                if link and decision.intention == "escape_evade":
                    print(f"[ai] intent=escape_evade: {decision.reason}", flush=True)
                    try:
                        link.send_control(decision.action)
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[ai] escape evade failed: {exc}", flush=True)
                    previous = "wait"
                    continue
                if link and decision.intention == "evade_past" and decision.action == "evade":
                    print(f"[ai] intent=evade_past: {decision.reason}", flush=True)
                    try:
                        link.send_control("evade")
                        announce("AI: Evade|past the one in the way")
                    except (OSError, subprocess.SubprocessError, ValueError) as exc:
                        print(f"[combat] evade past failed: {exc}", flush=True)
                    previous = "evade"
                    continue
                directive_turns -= 1
                action = decision.action
                turn_tap = bool(decision.turn_only)
                print(f"[ai] intent={decision.intention}: {decision.reason}", flush=True)
                if decision.reason.startswith("survival abandoned"):
                    announce("AI: inn did not heal|back to careful play")
                elif decision.intention in INTENT_MESSAGES and personality is None:
                    # Avoid re-issuing the generic status box every frame:
                    # it would immediately cover a timed speech bubble.
                    announce(INTENT_MESSAGES[decision.intention])
                spoken = ("go_to_map" if str(decision.intention).startswith("go_to_map")
                          else decision.intention)
                if spoken != last_intention_spoken and spoken in SPOKEN_INTENTIONS:
                    speak(spoken)
                    last_intention_spoken = spoken
            else:
                turn_tap = False
                try:
                    action = choose_action(args.ollama_url, args.model,
                                           args.objective, previous, observation)
                    invalid_replies = 0
                except ValueError as exc:
                    # One odd reply from a tiny model should not end the
                    # session. Persistent garbage still stops safely.
                    invalid_replies += 1
                    if invalid_replies >= MAX_INVALID_REPLIES:
                        raise
                    print(f"[ai] ignoring model reply "
                          f"({invalid_replies}/{MAX_INVALID_REPLIES}): {exc}", flush=True)
                    action = "wait"
            trusted = (planner.trusted_steps(observation)
                       if args.policy in ("hybrid", "memory") else ())
            if turn_tap:
                # A planner tap that only turns the hero (to face a whip
                # post across a ledge, or an enemy) moves nowhere: vetoing
                # it for the closed tile ahead left him facing the wrong
                # way forever (283 vetoes in one session, 2026-11-16).
                trusted = set(trusted) | {action}
            guarded_action = guard_tile_action(action, observation, trusted)
            if guarded_action != action:
                context = (observation or {}).get("tile_context") or {}
                why = context.get("verification_error") or (
                    "no WRAM observation" if observation is None else "next tile not open")
                print(f"[ai] tile guard: {action} -> {guarded_action} ({why})", flush=True)
            action = guarded_action
            if args.policy == "qwen":
                fallback_action = prefer_open_step(action, observation, previous)
                if fallback_action != action:
                    print(f"[ai] open-tile fallback: {action} -> {fallback_action}", flush=True)
                action = fallback_action
            # Long runs may intentionally repeat safe travel. Break repeated
            # attack/menu actions with one wait instead of ending the agent.
            repeated = repeated + 1 if action == previous else 1
            if (action not in STEP_OFFSETS and action != "wait" and
                    repeated >= MAX_REPEATS):
                print(f"[ai] repeated {action!r} {MAX_REPEATS} times; waiting once",
                      flush=True)
                action = "wait"
                repeated = 1
            step += 1
            total = "continuous" if args.steps == 0 else str(args.steps)
            print(f"[ai] {step}/{total}: {action}", flush=True)
            sent_action = extend_clear_exploration(
                action, observation,
                decision.intention if args.policy in ("hybrid", "memory") else "qwen",
                decision.remaining_tiles if args.policy in ("hybrid", "memory") else None,
                decision.straight_tiles if args.policy in ("hybrid", "memory") else None)
            if sent_action != action:
                print(f"[ai] smooth clear route: {action} -> {sent_action} "
                      f"(straight {decision.straight_tiles}, remaining "
                      f"{decision.remaining_tiles}, monster near "
                      f"{enemy_within(observation, DASH_ENEMY_PX)})", flush=True)
            # A brief step on water or half-tiles can register only facing.
            # Do not change direction before WRAM confirms displacement.
            # Retry the SAME already-guarded step once, as a separate pulse.
            actual, movement_reason = movement_ack.decide(
                action, observation,
                decision.intention if args.policy in ("hybrid", "memory") else "qwen",
                allowed_steps={step for step in STEP_OFFSETS
                               if guard_tile_action(step, observation, trusted) == step})
            if actual is None:
                print(f"[movement] {movement_reason}", flush=True)
            elif not args.dry_run:
                if actual in STEP_OFFSETS and actual != action:
                    sent_action = actual
                if movement_reason.startswith("retry same"):
                    sent_action = actual  # no long hold on an uncertain tile
                    print(f"[movement] {movement_reason}: {actual}", flush=True)
                elif actual == "block":
                    sent_action = "block"
                context = (observation or {}).get("tile_context") or {}
                ground = (context.get("actor") or {}).get("reported_ground_effect")
                corridor = decision.navigation_path if args.policy in ("hybrid","memory") else None
                current_walk = link and ground in (0x31,0x32) and actual in STEP_OFFSETS and corridor
                if current_walk:
                    try:
                        actor = context["actor"]
                        progress = CurrentWalk(link,actual.removeprefix("step_"),
                            origin=(context["map_id"],actor["x_px"],actor["y_px"]),waypoints=corridor).run()
                        print(f"[movement] verified upstream walk: {progress}px",flush=True)
                    except WalkFailed as exc:
                        print(f"[movement] current walk stopped: {exc}",flush=True)
                else:
                    link.send_action(sent_action) if link else send_action(args.host, sent_action)
                    if decision.swap_after and link:
                        fuma_swap_at = time.monotonic() + FUMA_SWAP_DELAY_S
                    if sent_action == "block" and link:
                        # The proxy holds R for 15 frames but decisions are
                        # ~40 frames apart, so a single tap left the guard
                        # down most of the time. A new command replaces the
                        # unfinished hold: refresh it until the next decision.
                        for _ in range(GUARD_REFRESHES):
                            time.sleep(GUARD_REFRESH_S)
                            link.send_action("block")
                if learner is not None:
                    learner.action_sent(sent_action, observation)
                if block_learner is not None and observation is not None:
                    block_learner.record(observation, sent_action)
                if tactic_learner is not None and observation is not None:
                    if not args.potos_story:
                        tactic_learner.record(observation)
                    elif (planner.mantis_trial and sent_action == decision.action and
                          decision.intention in ("engage_enemy", "kite_enemy", "defend_enemy")):
                        tactic_learner.record_trial(observation, planner.mantis_trial)
                if class_record is not None and observation is not None:
                    class_record.record(observation, class_director.current,
                                        class_director.wanted)
                if attack_predictor is not None and observation is not None:
                    attack_predictor.record(observation)
            if history is not None and observation is not None:
                history.record(observation, action if args.dry_run else
                               sent_action if actual is not None else None)
            previous = actual if actual is not None else "wait"
            if not args.dry_run and observation is not None:
                critic.offer(observation, previous, context=lambda: situation(
                    history, observation, enemy_knowledge,
                    history.unprofitable_enemies() if history is not None else ()))
            if args.steps == 0 or step < args.steps:
                time.sleep(args.interval)
        except (OSError, ValueError, subprocess.SubprocessError) as exc:
            if learner is not None:
                learner.cancel("connection or observation failure")
            print(f"[ai] stopped safely: {exc}", file=sys.stderr)
            if link:
                link.close()
            if args.ring_control and not args.android_listen:
                clear_remote_ring_ai(args.host)
            return 1
    if learner is not None:
        learner.cancel("session ended")
    if link:
        link.close()
    if (args.ring_control and not args.android_listen and
            (story_finished or (args.steps != 0 and step >= args.steps))):
        clear_remote_ring_ai(args.host)
    if history is not None:
        history.close()
    return 0

if __name__ == "__main__":
    sys.exit(main())
