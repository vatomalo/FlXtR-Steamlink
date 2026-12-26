#!/usr/bin/env python3
"""The people of the world as data: assets/world (docs/SOM-FOLK.md).

  validate                     every rule between the files, the letters, the lengths
  compile [--lang xx] [-o F]   the pack the game reads (built in, and assets/world.pack)
  who [--town T] [--hour H]    who is where at that hour, and what stands in the actor slots
  talk PERSON [--hour H] [--set k=v ...]   what somebody would say on every topic, box by box
  graph [PERSON]               the conversations as text: nodes, answers, dead ends
  export FILE.csv / import FILE.csv        people in bulk
  move FILE.json               a person or a whole town file from somewhere else: checked, then put in place
  floors DUMP.wram ...         where people can stand: measured from work RAM dumps of the maps
                               (scenario verb "dump wram") into build/, for validate; never in the repository
  looks [--write]              the persons of assets/characters every resident still lacks

A core reads som_looks/world.pack in place of its own when it is there, so new
people, places and words need no new build.
"""
import argparse, collections, csv, io, json, os, re, subprocess, sys, unicodedata
from pathlib import Path

root = Path(__file__).resolve().parents[1]
data = Path(os.environ.get("SOM_WORLD_DATA", root / "assets/world"))
TOPICS = "greet jobs service work self family town news way trade faction past help bye hail hand back node".split()
CONDS = {"time": "time", "relationship": "relationship", "met": "met", "hired": "hired", "rank": "rank", "shift": "shift", "skill": "skill", "tag": "tag",
         "gold": "gold", "news": "news", "day": "day", "away": "away", "errand": "errand", "party": "party", "knows": "knows",
         "short": "short", "plenty": "plenty", "safe": "safe", "raid": "raid", "load": "load", "fame": "fame"}
TRAITS = "warmth formality humour suspicion confidence ambition honesty sociability patience".split()
ACTIONS = "next close topics accept_job start_shift leave_job service".split()
EFFECTS = "relationship tag untag gold skill".split()
SERVICES = "heal meal room train shop news goods".split()
TASKS = "choice deliver patrol".split()
PLACES = {"home": "h", "work": "w", "public": "p", "street": "s", "beat": "b"}
KINDS = {"C4": "man", "C5": "woman", "C6": "young woman", "C7": "boy", "C8": "girl", "C9": "old man", "CA": "old woman", "CF": "shopkeeper"}
CATEGORIES = "service production public entertainment adventure specialized".split()
LIVE, FREE = 9, 0                      # the game's actor slots for people
OPT, ROW, COLS = 23, 31, 30
errors, warnings = [], []


def bad(where, what): errors.append(f"{where}: {what}")
def load(p):
    try: return json.loads(p.read_text())
    except ValueError as e: raise SystemExit(f"{p}: {e}")
def dump(v): return json.dumps(v, indent=1, ensure_ascii=False) + "\n"


def letters(text, where, most=0):
    """The game's own letters: a-z, A-Z and ./,'!?:- (its figures are not in the talk font)."""
    fold = {"\u2019": "'", "\u2018": "'", "\u2013": "-", "\u2014": "-", "\u2026": "...", ";": ",", "\u201c": "'", "\u201d": "'"}
    t = "".join(fold.get(c, c) for c in text)
    t = "".join(c for c in unicodedata.normalize("NFKD", t) if not unicodedata.combining(c))
    if t != text: warnings.append(f"{where}: letters replaced in {text[:40]!r}")
    plain = re.sub(r"\{[a-z:]+\}", "", t)
    wrong = sorted(set(re.sub(r"[A-Za-z ./,'!?:\-]", "", plain)))
    if wrong: bad(where, f"the game has no letter for {' '.join(wrong)} (write numbers as words): {text[:50]!r}")
    for k in re.findall(r"\{([^}]*)\}", t):
        if k not in ("name", "hero", "town", "job", "offer", "pay", "rank", "from", "to", "phase", "news", "target", "where", "short", "plenty", "load", "market") and not k.startswith("kin:"): bad(where, f"no such word {{{k}}}")
    if most and len(t) > most: bad(where, f"{len(t)} letters, room for {most}: {text[:50]!r}")
    return t


class World: pass


def gather():
    w = World(); w.towns, w.places, w.jobs, w.folk, w.nodes, w.tasks, w.days = {}, {}, {}, {}, {}, [], {}
    for p in sorted((data / "settlements").glob("*.json")):
        for t in load(p):
            if t["id"] in w.towns: bad(p.name, f"settlement {t['id']} is there twice")
            w.towns[t["id"]] = t
            for q in t["places"]:
                i = f"{t['id']}.{q['id']}"
                if i in w.places: bad(p.name, f"place {i} is there twice")
                w.places[i] = dict(q, town=t["id"])
    for p in sorted((data / "occupations").glob("*.json")):
        for j in load(p):
            if j["id"] in w.jobs: bad(p.name, f"occupation {j['id']} is there twice")
            w.jobs[j["id"]] = j
    for p in sorted((data / "schedules").glob("*.json")): w.days.update(load(p))
    for p in sorted((data / "characters").glob("*.json")):
        for f in load(p):
            if f["id"] in w.folk: bad(p.name, f"two people are {f['id']}")
            w.folk[f["id"]] = dict(f, file=p.name)
    for p in sorted((data / "dialogue").glob("*.json")):
        for n in load(p):
            if "task" in n: w.tasks.append(dict(n, file=p.name)); continue
            if n["id"] in w.nodes: bad(p.name, f"node {n['id']} is there twice")
            w.nodes[n["id"]] = dict(n, file=p.name)
    for i, f in w.folk.items():                     # the short form, in the person's own file
        for topic, says in f.get("says", {}).items():
            says = [says] if isinstance(says, str) else says
            for k, s in enumerate(says):
                n = f"{i}.{topic}" + (f".{k + 1}" if len(says) > 1 else "")
                if n in w.nodes: bad(f["file"], f"node {n} is there twice")
                w.nodes[n] = {"id": n, "speaker": i, "topic": topic, "text": s, "file": f["file"]} if isinstance(s, str) else dict(s, id=n, speaker=i, topic=topic, file=f["file"])
    # relations are told once and hold both ways
    w.kin = {i: dict(f.get("relationships", {})) for i, f in w.folk.items()}
    return w


def skills(w):
    s = []
    for j in w.jobs.values():
        if j["skill"] not in s: s.append(j["skill"])
    return s


def owner(w, n, where):
    who = n.get("speaker", "any")
    if who == "any": return "any", "-"
    if ":" in who:
        k, v = who.split(":", 1)
        if k not in ("job", "town", "hire") or v not in (w.towns if k == "town" else w.jobs): bad(where, f"nobody is {who}"); return "any", "-"
        return k, v
    if who not in w.folk: bad(where, f"nobody is {who}")
    return "folk", who


def conditions(w, n, where):
    out = []
    for k, v in n.get("conditions", {}).items():
        base, op = k, 0
        for tail, o in (("_min", 1), ("_max", 2), ("_not", 3)):
            if k.endswith(tail): base, op = k[:-4], o
        if k == "time_after": base, op, v = "time", 1, int(str(v).split(":")[0])
        elif k == "time_before": base, op, v = "time", 2, int(str(v).split(":")[0])
        elif k == "time": out.append(f"C\ttime\t0\t{int(v[0])}\t{int(v[1])}"); continue
        elif k == "job_status":
            if v not in ("available", "hired", "steady"): bad(where, f"no job status {v}"); continue
            base, op, v = "hired", (0 if v == "available" else 1), ("available", "hired", "steady").index(v)
        elif k == "flag": out.append(f"C\tflag\t1\t{v[1]}\t{v[0]}"); out.append(f"C\tflag\t2\t{v[2]}\t{v[0]}"); continue
        elif base == "tag" and op == 3: out.append(f"C\ttag\t3\t{v}"); continue
        if base not in CONDS and base not in TRAITS: bad(where, f"no condition {k}"); continue
        out.append(f"C\t{base}\t{op}\t{int(v)}")
    return out


def compiled(w, lang="en"):
    words = load(data / f"lang/{lang}.json"); other = words.get("nodes", {})
    sk = skills(w); out = ["som-folk 1", "# Generated by tools/som_world.py from assets/world. Do not edit."]
    base = load(data / "lang/en.json")["ui"]
    for k, v in base.items():
        t = words["ui"].get(k, v); out.append(f"U\t{k}\t{letters(t, 'lang ' + k, OPT if k.split('.')[0] in ('topic', 'option') else 200)}")
    out += [f"L\t{s}" for s in sk]
    for i, t in w.towns.items(): out.append(f"W\t{i}\t{letters(t['name'], i)}")
    for i, q in w.places.items():
        if q["kind"] not in PLACES: bad(i, f"no kind of place {q['kind']}")
        out.append("\t".join(map(str, ["P", i, q["town"], q["map"], q["x"], q["y"], ("up", "down", "left", "right").index(q.get("face", "down")), PLACES.get(q["kind"], "p"), letters(q["name"], i)])))
    theirs = {}                                        # one place alone on a map is a slip of the pen
    for q in w.places.values(): theirs.setdefault((q["town"], q["map"]), []).append(q)
    for i, q in w.places.items():
        if len(theirs[q["town"], q["map"]]) == 1 and not q.get("native"): bad(i, f"the only place of {q['town']} on map {q['map']}: is the map right?")
    spots = root / "build/world-survey.json"           # floors measured on the player's own ROM; not in the repository
    if spots.exists():
        spots = load(spots)
        for i, q in w.places.items():
            s = spots.get(str(q["map"]))
            if s and q["kind"] != "beat" and not q.get("native") and [q["x"], q["y"]] not in s["floor"]: bad(i, f"nobody can stand at {q['x']},{q['y']} of map {q['map']}")
        for m, s in spots.items():
            if "open" in s: ways(w, int(m), s)
    for i, j in w.jobs.items():
        if j["category"] not in CATEGORIES: bad(i, f"no category {j['category']}")
        out.append("\t".join(map(str, ["J", i, letters(j["name"], i), sk.index(j["skill"]), *j["shift"], j["pay"], *(letters(r, i) for r in j["ranks"])])))
        if len(j["ranks"]) > 4: bad(i, "more than four ranks")
    e = load(data / "economy/goods.json"); word = {}; ids = [g["id"] for g in e["goods"]]
    if len(ids) > 8: bad("goods.json", "eight goods at most")
    for k, g in enumerate(e["goods"]):
        out.append("\t".join(["G", g["id"], letters(words.get("goods", {}).get(g["id"], [g["name"]])[0], g["id"], 12), letters(words.get("goods", {}).get(g["id"], [0, g["load"]])[1], g["id"], 24), str(g["price"])]))
        for x in g["words"]: word[x] = k
    mask = lambda names: sum(1 << k for k in {word[x] for x in names if x in word})
    for i, j in w.jobs.items():
        if mask(j["consumes"]) or mask(j["produces"]): out.append(f"H\t{i}\t{mask(j['consumes'])}\t{mask(j['produces'])}")
    if not word.keys() <= {x for j in w.jobs.values() for x in j["consumes"] + j["produces"]}: bad("goods.json", f"nobody uses or makes {sorted(word.keys() - {x for j in w.jobs.values() for x in j['consumes'] + j['produces']})}")
    for a, b in e["roads"]:
        if a not in w.towns or b not in w.towns: bad("goods.json", f"road {a} - {b}")
        out.append(f"O\t{a}\t{b}")
    for t in w.towns:
        if not any(t in r for r in e["roads"]): bad("goods.json", f"no road to {t}")
    for t, maps in e["country"].items():
        for k in range(0, len(maps), 20): out.append("\t".join(map(str, ["Y", t, *maps[k:k + 20]])))
    lands = re.findall(r'^    \{"([a-z]+)","THE ', (root / "src/som_biome.h").read_text(), re.M)
    if sorted(e["lands"]) != sorted(lands): bad("goods.json", f"lands: {sorted(set(e['lands']) ^ set(lands))}")
    for t, g in e["lands"].items(): out.append(f"B\t{t}\t{ids.index(g)}")
    for s, g in e["services"].items(): out.append(f"V\t{s}\t{ids.index(g)}")
    seen, names = {}, {}
    for h, start in (("som_society.h", "n[SC_NAMES]={"), ("som_manaplay_world.h", "names[]={")):     # what people nobody wrote about are called
        c = (root / "src" / h).read_text(); c = c[c.index(start):]
        for f in w.folk.values():
            if f'"{f["name"]}"' in c[:c.index("};")]: bad(f["id"], f"{f['name']} is in the list of names for strangers, src/{h}")
    for i, f in w.folk.items():
        where = f"{f['file']} {i}"; town = f["settlement"]
        if town not in w.towns: bad(where, f"no settlement {town}"); continue
        if " " in f["name"]: bad(where, "a name is one word")
        if (town, f["name"]) in names: bad(where, f"has the name of {names[town, f['name']]}")
        names[town, f["name"]] = i
        if f["occupation"] not in w.jobs: bad(where, f"no occupation {f['occupation']}"); continue
        if f.get("offers") and f["offers"] not in w.jobs: bad(where, f"offers {f['offers']}, no such occupation")
        if f["kind"] not in KINDS: bad(where, f"no kind {f['kind']}")
        spot = {}
        for k in ("home", "workplace"):
            v = f.get(k); v = v if not v or "." in v else f"{town}.{v}"
            if v and v not in w.places: bad(where, f"no place {v}"); v = None
            spot[k] = v
        if not spot["home"] and not spot["workplace"]: bad(where, "has neither home nor workplace")
        traits = "".join(str(f.get("personality", {}).get(t, 5)) for t in TRAITS)
        for t in f.get("personality", {}):
            if t not in TRAITS: bad(where, f"no trait {t}")
        out.append("\t".join(map(str, ["F", i, letters(f["name"], where, 12), town, f["occupation"], f.get("offers") or "-", f["kind"], spot["home"] or "-", spot["workplace"] or "-", traits, f.get("priority", 5)])))
        for b in f.get("villager", []):
            k = (b["map"], b["record"], f["kind"])
            if k in seen: bad(where, f"stands where {seen[k]} stands")
            seen[k] = i; out.append(f"M\t{b['map']}\t{b['record']}\t{b.get('kind', f['kind'])}")
        plan = f.get("schedule", "day")
        if isinstance(plan, str) and plan not in w.days: bad(where, f"no schedule {plan}"); plan = []
        hours = set()
        for a, b, at in (w.days[plan] if isinstance(plan, str) else plan):
            at = spot["home"] if at == "home" else spot["workplace"] if at == "work" else at if "." in at else f"{town}.{at}"
            if at not in w.places: bad(where, f"schedule: no place {at}"); continue
            span = {h % 24 for h in range(a, b if b > a else b + 24)}
            if hours & span: bad(where, f"is in two places at {sorted(hours & span)[0]} o'clock")
            hours |= span; out.append(f"D\t{a}\t{b}\t{at}")
        if f.get("story"): out.append("R\t" + "\t".join(map(str, f["story"])))
        for o, word in w.kin[i].items():
            if o not in w.folk: bad(where, f"knows {o}, nobody by that id"); continue
            out.append(f"K\t{o}\t{word}")
        for s in f.get("services", []) + ([{"service": "goods"}] if f["occupation"] in e["merchants"] else []):
            if s["service"] not in SERVICES: bad(where, f"no service {s['service']}"); continue
            arg = sk.index(s["skill"]) if s.get("skill") in sk else s.get("event", 0)
            if s["service"] == "shop" and not arg: bad(where, "a shop needs the game's own shop event")
            out.append(f"S\t{s['service']}\t{arg}\t{s.get('price', 0)}")
    def answers(choices, where, task):
        full = [letters(c["text"], where) for c in choices]; short = [letters(c.get("short") or c["text"], where) for c in choices]
        fits = lambda r: len(r) < 5 and all(len(x) <= OPT for x in r) and sum(len(x) + 2 for x in r) <= ROW
        shown = full if fits(full) else short
        if not fits(shown): bad(where, f"the answers do not fit one line ({sum(len(x) + 2 for x in shown)} of {ROW}): give them a \"short\"")
        for c, a, b in zip(choices, full, shown):
            act = c.get("action") or ("next" if c.get("next") else "close")
            if not task and act not in ACTIONS: bad(where, f"no action {act}")
            if not task and act == "next" and c.get("next") not in w.nodes: bad(where, f"goes to {c.get('next')}, no such node")
            out.append("\t".join(["A", a, b, "next" if task else act, c.get("next", ""), str(c.get("skill", 0)), letters(c.get("good", ""), where), letters(c.get("bad", ""), where)]))
            if task and not c.get("good"): bad(where, f"{a!r} has no outcome")
    for i, n in w.nodes.items():
        where = f"{n['file']} {i}"; n = {**n, **other.get(i, {})}
        topic = n.get("topic", "node")
        if topic not in TOPICS: bad(where, f"no topic {topic}"); continue
        out.append("\t".join(["N", i, *owner(w, n, where), topic])); out += conditions(w, n, where)
        for t in [n["text"]] if isinstance(n["text"], str) else n["text"]: out.append("X\t" + letters(t, where, 280))
        for k, v in n.get("effects", {}).items():
            if k not in EFFECTS: bad(where, f"no effect {k}"); continue
            out.append(f"E\t{k}\t{sk.index(v) if k == 'skill' else v}")
        answers(n.get("choices", []), where, False)
    for n in w.tasks:
        where = f"{n['file']} {n['id']}"; n = {**n, **other.get(n["id"], {})}
        if n["task"] not in TASKS: bad(where, f"no task {n['task']}")
        out.append("\t".join(["Q", n["id"], *owner(w, {"speaker": "job:" + n["job"]}, where), n["task"]])); out.append("X\t" + letters(n["text"], where, 280))
        if n["task"] == "choice" and len(n.get("choices", [])) < 2: bad(where, "a task needs two ways to do it")
        answers(n.get("choices", []), where, True)
    return "\n".join(out) + "\n"


def rules(w):
    """Between people: work that can be done, talks that can be reached, faces that exist."""
    said = {}
    for n in w.nodes.values(): said.setdefault(n.get("speaker", "any"), set()).add(n.get("topic", "node"))
    for i, f in w.folk.items():
        mine = said.get(i, set()) | said.get("any", set()) | said.get("job:" + f["occupation"], set()) | said.get("town:" + f["settlement"], set())
        if "greet" not in mine: bad(i, "has no greeting")
        if not said.get(i): bad(i, "has no words of their own")
        if f.get("offers"):
            if "jobs" not in said.get("hire:" + f["offers"], set()): bad(i, f"offers {f['offers']}, but nobody can ask for it")
            if not any(q["job"] == f["offers"] for q in w.tasks): bad(i, f"offers {f['offers']}, which has no tasks")
    to = {c.get("next") for n in w.nodes.values() for c in n.get("choices", [])}
    for i, n in w.nodes.items():
        if n.get("topic", "node") == "node" and i not in to: bad(i, "no answer leads here")
    people = {}
    for p in sorted((root / "assets/characters/npcs").glob("*.json")):
        for q in load(p): people[q["id"]] = q
    for i, f in w.folk.items():
        if i not in people: bad(i, "has no look yet: run looks --write"); continue
        if [(b["map"], b["record"]) for b in people[i].get("bind", [])] != [(b["map"], b["record"]) for b in f.get("villager", [])]: bad(i, "is bound elsewhere in assets/characters")
        if people[i]["name"] != f["name"]: bad(i, f"is called {people[i]['name']} in assets/characters")


def finish():
    for x in warnings: print("warning:", x)
    for x in errors[:60]: print("error:", x)
    if errors: raise SystemExit(f"{len(errors)} errors")


def c_text(text):
    rows = ['    "%s\\n"' % l.replace("\\", "\\\\").replace('"', '\\"').replace("\t", "\\t") for l in text.splitlines()]
    return "/* Generated by tools/som_world.py from assets/world. Do not edit. */\nstatic const char som_world_base[]=\n" + "\n".join(rows) + ";\n"


def walk(free, start):
    """Every tile one can walk to."""
    seen, todo = {start}, collections.deque([start])
    while todo:
        x, y = todo.popleft()
        for n in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if n not in seen and n in free: seen.add(n); todo.append(n)
    return seen


def ways(w, m, s):
    """Can the hero walk up to everybody, with all the others standing where they stand?"""
    here = {i: q for i, q in w.places.items() if q["map"] == m and q["kind"] != "beat"}
    free, start = set(map(tuple, s["open"])), tuple(s["from"]); near = lambda q, r: any((q["x"] + a, q["y"] + b) in r for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    whole = walk(free, start); clear = walk(free - {(q["x"], q["y"]) for q in here.values()}, start)
    for i, q in here.items():
        if near(q, whole) and not near(q, clear): bad(i, f"others stand in the way to {q['x']},{q['y']} of map {m}")


def cmd_floors(a):
    """Work RAM of a map: its size (C0..C6), the layer the hero is on, tile numbers and what each kind of tile does."""
    out = root / "build/world-survey.json"; all_ = load(out) if out.exists() else {}; places = gather().places.values()
    for name in a.dump:
        b = Path(name).read_bytes(); u = lambda p: b[p] | b[p + 1] << 8; m = u(0xDC) & 0x1FF
        wide, high = min(128, max(u(0xC0), u(0xC4)) // 16), min(128, max(u(0xC2), u(0xC6)) // 16); lay = b[0xE00B] >> 7
        what = lambda l, x, y, n: b[0x1B800 + 0x400 * l + 4 * b[0x10000 + 0x4000 * l + y * 128 + x] + n]
        free = {(x, y) for y in range(high) for x in range(wide) if what(lay, x, y, 0) & 7 != 3}
        door = {(x, y) for x, y in free for l in (0, 1) if b[0x10000 + 0x4000 * l + y * 128 + x] >= 0xBD or what(l, x, y, 1) & 0x90 or what(l, x, y, 0) & 8}
        hero = (u(0xE002) // 16, u(0xE004) // 16); theirs = {(q["x"], q["y"]) for q in places if q["map"] == m and q.get("native")}
        rooms = set().union(*(walk(free, s) for s in theirs | {hero}))
        floor = [t for t in rooms & free if t not in theirs and (t[0], t[1] + 1) in free and not any((t[0] + i, t[1] + j) in door for i in (-1, 0, 1) for j in (-1, 0, 1))]
        all_[str(m)] = {"layer": lay + 1, "size": [wide, high], "from": hero, "floor": sorted(floor), "open": sorted(rooms & free)}
        print(f"map {m}: {wide} x {high}, {len(floor)} spots to stand on")
    out.parent.mkdir(exist_ok=True); out.write_text(json.dumps(all_))


# Little scenes away from the towns (docs/SOM-FOLK.md): assets/world/scenes -> src/som_scene_base.h
LANDS = "fields woods water mountains snow caves desert ruins".split()
BODIES = {"man": 0xC4, "woman": 0xC5, "young_woman": 0xC6, "boy": 0xC7, "girl": 0xC8, "old_man": 0xC9, "scholar": 0xC9, "old_woman": 0xCA, "merchant": 0xCF,
          "guard": 0xB6, "noble_man": 0xBB, "noble_woman": 0xBC, "dwarf": 0x9A}
THINGS = {"stone": "STONE", "crate": "CRATE", "barrel": "BARREL", "candle": "CANDLE", "lantern": "LANTERN", "torch": "TORCH", "campfire": "CAMPFIRE", "firewood": "FIREWOOD", "bag": "BAG"}
AFTER = "slain truce mercy stores feat fell travel theft".split()
GIFTS = {"candy": 1, "chocolate": 2, "herb": 3, "walnut": 4, "gold": 5, "rest": 6}


def scenes():
    out, ids, n, after_ = [], set(), 0, []
    q = lambda t: '"%s"' % t
    for p in sorted((data / "scenes").glob("*.json")):
        for s in load(p)["scenes"]:
            i = s.get("id", "?"); w = f"{p.name} {i}"; n += 1
            if i in ids: bad(w, "is there twice")
            ids.add(i)
            who, say, talk, things = s["people"], s["say"], s["talk"], s.get("things", [])
            if not set(s["lands"]) <= set(LANDS) or not s["lands"]: bad(w, f"lands {s['lands']}"); continue
            if not 1 <= len(who) <= 3 or len(talk) != len(who): bad(w, "one to three people, each with something to say when asked"); continue
            if any(k not in BODIES or abs(x) > 2 or y not in (-1, 0, 1) or f not in ("up", "down", "left", "right") for k, x, y, f in who): bad(w, "who stands where?"); continue
            if len({(x, y) for _, x, y, _ in who}) != len(who): bad(w, "two people on one spot"); continue
            if len(things) > 3 or any(k not in THINGS or abs(x) > 40 or not 4 <= y <= 28 for k, x, y in things): bad(w, "three things at most, in front of the people"); continue
            if not 1 <= len(say) <= 4 or any(not 0 <= a < len(who) for a, _ in say): bad(w, "one to four lines, said by somebody who is there"); continue
            if s.get("after") and s["after"] not in AFTER: bad(w, f"after {s['after']}?")
            g = s.get("gift"); g = [g, 0] if isinstance(g, str) else g or ["", 0]
            if g[0] and g[0] not in GIFTS or not 0 <= g[1] < len(who): bad(w, f"gift {g}"); continue
            n_ = s.get("wants") or {}
            if n_ and (n_["item"] not in ("candy", "chocolate", "herb") or not 0 <= n_["who"] < len(who) or g[0] or n_.get("gift", "gold") not in GIFTS): bad(w, f"wants {n_}"); continue
            if n_: letters(talk[n_["who"]], w, 62)
            if s.get("follows"): after_.append((w, s["follows"]))
            a, b = s.get("hours", [0, 0])
            if not (0 <= a < 24 and 0 <= b < 24): bad(w, "hours")
            face = lambda f: ("up", "down", "left", "right").index(f)
            out.append("    {%s,0x%02X,%d,%d,%s,%d,%d,%d,%d,%d,%s,%s,%d,%d,%d,\n     {%s},\n     {%s},\n     {%s}}," % (
                q(i), sum(1 << LANDS.index(l) for l in s["lands"]), a, b, "SC_" + s["after"].upper() if s.get("after") else "0", GIFTS.get(g[0], 0), g[1], GIFTS.get(n_.get("item"), 0), n_.get("who", 0), GIFTS.get(n_.get("gift"), 0), q(letters(n_["thanks"], w, 88)) if n_ else "0", q(s["follows"]) if s.get("follows") else "0", len(who), len(things), len(say),
                ",".join("{0x%02X,%d,%d,%d,%s}" % (BODIES[k], x, y, face(f), q(letters(t, w, 88))) for (k, x, y, f), t in zip(who, talk)),
                ",".join("{SOM_OBJ_KIND_%s,%d,%d}" % (THINGS[k], x, y) for k, x, y in things) or "{0,0,0}",
                ",".join("{%d,%s}" % (a, q(letters(t, w, 80))) for a, t in say)))
    wanting = {s["id"] for p in sorted((data / "scenes").glob("*.json")) for s in load(p)["scenes"] if s.get("wants")}
    for w, i in after_:
        if i not in wanting: bad(w, f"follows {i}, where nobody can be helped")
    return "/* Generated by tools/som_world.py from assets/world/scenes. Do not edit. */\nstatic const SnScene sn_scenes[]={\n" + "\n".join(out) + "\n};\n", n


def cmd_validate(a):
    w = gather(); compiled(w); rules(w); few = scenes()[1]; finish()
    print(f"{few} scenes on the road")
    print(f"{len(w.folk)} people in {len(w.towns)} settlements, {len(w.places)} places, {len(w.jobs)} occupations, {len(w.nodes)} things to say, {len(w.tasks)} tasks: no errors")


def cmd_compile(a):
    w = gather(); text = compiled(w, a.lang); rules(w); finish()
    if a.output: Path(a.output).write_text(text); print(a.output, len(text), "bytes"); return
    out = {root / "src/som_world_base.h": c_text(text), root / "src/som_scene_base.h": scenes()[0]}; finish()
    if a.check:
        old = [p.name for p, t in out.items() if not p.exists() or p.read_text() != t]
        if old: raise SystemExit("out of date, run tools/som_world.py compile: " + ", ".join(old))
    for p, t in out.items(): p.write_text(t)
    print(f"{len(w.folk)} people, {len(w.nodes)} things to say, {len(text)} bytes")


def tool():
    exe = root / "build/som-workflow/som_folk_tool"; exe.parent.mkdir(parents=True, exist_ok=True)
    src = [root / "tools/som_folk_tool.c", root / "src/som_folk.h"]
    if not exe.exists() or exe.stat().st_mtime < max(f.stat().st_mtime for f in src):
        subprocess.run(["gcc", "-std=c99", "-O1", "-w", "-I", root, src[0], "-o", exe], check=True)
    return exe


def ask(*args):
    w = gather(); text = compiled(w); finish()
    return subprocess.run([tool(), *map(str, args)], input=text, text=True, capture_output=True, check=True).stdout


def cmd_who(a): print(ask("who", a.town or "-", a.hour if a.hour is not None else -1), end="")
def cmd_talk(a): print(ask("talk", a.person, a.hour, *a.set), end="")


def cmd_graph(a):
    w = gather()
    for i, n in w.nodes.items():
        if a.person and not (n.get("speaker") == a.person or i.startswith(a.person)): continue
        print(f"{i} [{n.get('speaker', 'any')} / {n.get('topic', 'node')}] {json.dumps(n.get('conditions', {}))}")
        for c in n.get("choices", []): print(f"    {c['text']!r} -> {c.get('next') or c.get('action', 'close')}")


FIELDS = "id name settlement kind occupation offers home workplace schedule personality priority villager story relationships services self work family town past".split()


def row(f):
    r = {k: f.get(k) or "" for k in FIELDS}
    r["personality"] = "".join(str(f.get("personality", {}).get(t, 5)) for t in TRAITS)
    r["schedule"] = f.get("schedule", "day") if isinstance(f.get("schedule", "day"), str) else ";".join(f"{a}-{b}@{p}" for a, b, p in f["schedule"])
    r["villager"] = ";".join(f"{b['map']}/{b['record']}" for b in f.get("villager", [])); r["story"] = "/".join(map(str, f.get("story", [])))
    r["relationships"] = ";".join(f"{k}={v}" for k, v in f.get("relationships", {}).items())
    r["services"] = ";".join(f"{s['service']}:{s.get('price', 0)}" + (f":{s.get('event') or s.get('skill')}" if s.get("event") or s.get("skill") else "") for s in f.get("services", []))
    for t in ("self", "work", "family", "town", "past"):
        v = f.get("says", {}).get(t, ""); r[t] = v if isinstance(v, str) else " // ".join(v) if all(isinstance(x, str) for x in v) else "(in the file)"
    return r


def unrow(r, was):
    f = dict(was); f.pop("file", None)
    for k in ("id", "name", "settlement", "kind", "occupation"): f[k] = r[k]
    for k in ("offers", "home", "workplace"): f.pop(k, None); f.update({k: r[k]} if r.get(k) else {})
    if r.get("schedule"): f["schedule"] = r["schedule"] if "@" not in r["schedule"] else [[int(x.split("-")[0]), int(x.split("-")[1].split("@")[0]), x.split("@")[1]] for x in r["schedule"].split(";")]
    if r.get("personality"): f["personality"] = {t: int(c) for t, c in zip(TRAITS, r["personality"]) if c != "5"}
    if r.get("priority"): f["priority"] = int(r["priority"])
    for k in ("villager", "story", "relationships", "services"): f.pop(k, None)
    if r.get("villager"): f["villager"] = [dict(zip(("map", "record"), map(int, x.split("/")))) for x in r["villager"].split(";")]
    if r.get("story"): f["story"] = [int(x) for x in r["story"].split("/")]
    if r.get("relationships"): f["relationships"] = dict(x.split("=", 1) for x in r["relationships"].split(";"))
    if r.get("services"):
        f["services"] = []
        for x in r["services"].split(";"):
            s = x.split(":"); e = {"service": s[0], "price": int(s[1])}
            if len(s) > 2: e["event" if s[2].isdigit() else "skill"] = int(s[2]) if s[2].isdigit() else s[2]
            f["services"].append(e)
    says = dict(was.get("says", {}))
    for t in ("self", "work", "family", "town", "past"):
        v = r.get(t, "")
        if v == "(in the file)": continue
        says.pop(t, None)
        if v: says[t] = v.split(" // ") if " // " in v else v
    f["says"] = says
    return f


def save(people):
    """Everybody into the file of their settlement, the others of that file kept."""
    by = {}
    for f in people: by.setdefault(f["settlement"], []).append(f)
    for town, new in by.items():
        p = data / f"characters/{town}.json"; have = {f["id"]: f for f in (load(p) if p.exists() else [])}
        have.update({f["id"]: f for f in new}); p.write_text(dump(list(have.values())))


def cmd_export(a):
    w = gather(); s = io.StringIO(); c = csv.DictWriter(s, FIELDS, lineterminator="\n"); c.writeheader()
    for f in w.folk.values(): c.writerow(row(f))
    Path(a.file).write_text(s.getvalue()); print(len(w.folk), "people in", a.file)


def commit(change):
    """Do it, check everything, and undo it when something is wrong."""
    old = {p: p.read_text() for p in (data / "characters").glob("*.json")}
    change(); w = gather(); compiled(w)
    errors[:] = [e for e in errors if " in assets/characters" not in e]      # a new name or person: "looks --write" follows
    if errors:
        for p in (data / "characters").glob("*.json"):
            if p in old: p.write_text(old[p])
            else: p.unlink()
        print("nothing was changed"); finish()
    return w


def cmd_import(a):
    rows = list(csv.DictReader(open(a.file, newline="")))
    ids = [r["id"] for r in rows]
    if len(ids) != len(set(ids)): raise SystemExit("two rows with one id")
    have = gather().folk; errors.clear()
    commit(lambda: save([unrow(r, have.get(r["id"], {})) for r in rows])); print(len(rows), "people read; next: looks --write, compile")


def cmd_move(a):
    v = load(Path(a.file)); v = v if isinstance(v, list) else [v]
    commit(lambda: save(v)); print(len(v), "people put in place; next: looks --write, compile")


def cmd_looks(a):
    """A person of assets/characters for everybody here: made from the id, by trade; what is there stays."""
    w = gather(); folder = root / "assets/characters/npcs"; made = 0
    for town in w.towns:
        p = folder / f"{town}.json"; have = load(p) if p.exists() else []; known = {q["id"]: q for q in have}
        for i, f in w.folk.items():
            if f["settlement"] != town: continue
            bind = [{"map": b["map"], "record": b["record"], "kind": f["kind"]} for b in f.get("villager", [])]
            q = known.get(i)
            if not q:
                q = {"id": i, "name": f["name"], "class": "villager"}
                q["body"] = {"C5": "human.woman", "C6": "human.woman", "C7": "folk.c7", "C8": "folk.c8", "CA": "folk.ca", "CF": "folk.cf"}.get(f["kind"], "human.man")
                q["occupation"] = w.jobs[f["occupation"]]["dress"]; have.append(q); made += 1
            q["name"] = f["name"]; q.pop("bind", None)
            if bind: q["bind"] = bind
        text = dump(have)
        if have and a.write: p.write_text(text)
    print(made, "new looks", "written; next: tools/som_characters.py compile" if a.write else "to make (--write)")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); s = p.add_subparsers(required=True)
    def add(name, how, *args):
        q = s.add_parser(name); q.set_defaults(how=how)
        for x, k in args: q.add_argument(*x, **k)
    add("validate", cmd_validate); add("compile", cmd_compile, (["--lang"], {"default": "en"}), (["-o", "--output"], {}), (["--check"], {"action": "store_true"}))
    add("who", cmd_who, (["--town"], {}), (["--hour"], {"type": int}))
    add("talk", cmd_talk, (["person"], {}), (["--hour"], {"type": int, "default": 10}), (["--set"], {"nargs": "*", "default": []}))
    add("graph", cmd_graph, (["person"], {"nargs": "?"})); add("export", cmd_export, (["file"], {})); add("import", cmd_import, (["file"], {}))
    add("floors", cmd_floors, (["dump"], {"nargs": "+"})); add("move", cmd_move, (["file"], {})); add("looks", cmd_looks, (["--write"], {"action": "store_true"}))
    a = p.parse_args(); a.how(a)


if __name__ == "__main__": main()
