#!/usr/bin/env python3
"""Characters of SOM Ultimate as data (docs/SOM-CHARACTERS.md).

assets/characters/**.json is what people edit. This tool checks it, compiles it
into what the core reads, and moves persons between JSON and CSV. Generating a
person and drawing one is the core's own code (tools/som_character_tool.c), so
there is one generator and one renderer.

  validate                    every rule of the schemas and between the files
  compile [--check]           packs, src/som_look_base.h, src/som_character_base.h
  csv-export [--map N] [-o F]     the authored people (and with --map: a map's generated ones)
  csv-import FILE             rows become or change JSON profiles
  generate --map N [--write]  profiles for everybody a map has
  bulk FIELD VALUE [--where FIELD=VALUE]..    one change in many profiles
  regen CATEGORY.. [--where ..]   forget what was authored: hair face skin outfits accessories
  duplicates [--map N]..      people of one settlement who look alike
  sheet --map N.. -o F.png    everybody, four directions and moving
  look FILE.json | profile FILE.txt   a profile as lines for the game, and back
"""
import argparse, csv, json, re, sqlite3, struct, subprocess, sys, zlib
from pathlib import Path
root = Path(__file__).resolve().parents[1]
data = root / "assets/characters"
SLOTS = "fringe rear ornament head face brows beard mark scar ear neck shoulder cloak waist top legwear gloves boots lock eyes mouth".split()
CHANNELS = "skin hair highlight eyes headwear upper lower feet gloves sleeves weapon eyeright tips".split()
SHAPES = 7
BUILDS = "native broad slim slender athletic muscular heavy compact tall stocky giant".split()
CONTEXTS = "work casual sleep formal combat regional disguise".split()
CLASSES = "villager general fighter template".split()
AGES = "child young adult elder".split()
TONES = "own main second accent leather metal dark light".split()
DRESS_SLOTS = "head neck shoulder cloak waist top legwear gloves boots".split()
DRESS_CHANNELS = "headwear upper lower feet gloves sleeves".split()
FACE = {"eyes": "eyes", "eyebrows": "brows", "beard": "beard", "mouth": "mouth", "mark": "mark", "scar": "scar"}
HAIR = {"fringe": "fringe", "rear": "rear", "lock": "lock"}
HAIR_COLOURS = {"color": "hair", "highlights": "highlight", "tips": "tips"}
SEX = {"any": 3, "man": 1, "woman": 2}
BODY = {"boy": 0, "girl": 1, "sprite": 2, "own": 3, "beast": 4}
FOLDER = {**{s: "hairstyles" for s in "fringe rear lock".split()}, **{s: "faces" for s in "eyes brows beard mouth mark scar".split()},
          **{s: "accessories" for s in "ornament ear neck waist face".split()}}
errors, warnings = [], []


def bad(where, what): errors.append(f"{where}: {what}")
def load(path): return json.loads(path.read_text())
def files(folder): return sorted((data / folder).glob("*.json"))
def rel(path): return str(Path(path).relative_to(root)) if Path(path).is_relative_to(root) else str(path)
def rgb(c): return c.lstrip("#").lower()
def dump(value): return re.sub(r"\[\n\s+([^\[\]{}]*?)\n\s+\]", lambda m: "[" + re.sub(r"\n\s+", " ", m[1]) + "]" if '|' not in m[1] and len(m[1]) < 400 else m[0],
                               json.dumps(value, indent=1, ensure_ascii=False)) + "\n"


# ---- schemas: the part of JSON Schema these files need --------------------
def check(v, s, at, defs):
    if "$ref" in s: s = defs[s["$ref"].split("/")[-1]]
    if "anyOf" in s:
        kept = len(errors)
        for one in s["anyOf"]:
            n = len(errors); check(v, one, at, defs)
            if len(errors) == n: del errors[kept:]; return
        del errors[kept:]; bad(at, "fits none of the allowed forms"); return
    kinds = {"object": dict, "array": list, "string": str, "integer": int, "number": (int, float), "boolean": bool, "null": type(None)}
    t = s.get("type")
    if t and not any(isinstance(v, kinds[k]) and not (k in ("integer", "number") and isinstance(v, bool)) for k in ([t] if isinstance(t, str) else t)):
        bad(at, f"should be {t}, is {json.dumps(v)[:40]}"); return
    if "enum" in s and v not in s["enum"]: bad(at, f"{v!r} is not one of {', '.join(map(str, s['enum']))}")
    if isinstance(v, str):
        if "pattern" in s and not re.fullmatch(s["pattern"], v): bad(at, f"{v!r} does not look right (wanted {s['pattern']})")
        if len(v) > s.get("maxLength", 1 << 30): bad(at, f"longer than {s['maxLength']} letters")
    if isinstance(v, (int, float)) and not isinstance(v, bool) and not s.get("minimum", v) <= v <= s.get("maximum", v): bad(at, f"{v} is out of range")
    if isinstance(v, dict):
        for k in s.get("required", []):
            if k not in v: bad(at, f"{k} is missing")
        known = s.get("properties", {}); more = s.get("additionalProperties", True)
        for k, x in v.items():
            if k in known: check(x, known[k], f"{at}.{k}", defs)
            elif more is False: bad(at, f"unknown field {k}")
            elif isinstance(more, dict): check(x, more, f"{at}.{k}", defs)
    if isinstance(v, list):
        if not s.get("minItems", 0) <= len(v) <= s.get("maxItems", 1 << 30): bad(at, f"has {len(v)} entries")
        for i, x in enumerate(v): check(x, s.get("items", {}), f"{at}[{i}]", defs)


def read(folder, schema):
    """{id: (value, where)} of one folder, checked."""
    defs = load(data / "schemas/common.schema.json")["$defs"]; form = load(data / f"schemas/{schema}.schema.json")
    out = {}
    for f in files(folder):
        try: v = load(f)
        except ValueError as e: bad(rel(f), f"is not JSON: {e}"); continue
        for one in v if isinstance(v, list) else [v]:
            where = f"{rel(f)} {one.get('id', '?') if isinstance(one, dict) else '?'}"
            n = len(errors); check(one, form, where, defs)
            if len(errors) > n: continue
            if one["id"] in out: bad(where, f"id is used twice (also {out[one['id']][1]})"); continue
            out[one["id"]] = (one, where)
    return out


# ---- the wardrobe's drawings ---------------------------------------------
def look_to_json(text):
    """A .look pack as (title, assets in order, rest)."""
    title, assets, rest, a, view = "", [], {"heads": [], "headviews": [], "fixes": []}, None, None
    for line in text.splitlines():
        if line.startswith("|"): view["rows"].append(line[1:]); continue
        w = line.split()
        if not w or line.startswith("#"): continue
        k, value = w[0], line[len(w[0]) + 1:]
        if k == "som-look-pack": title = " ".join(w[2:])
        elif k == "asset": a = {"id": w[1]}
        elif k == "end": assets.append(a); a = None
        elif k == "view":
            if w[2] == "none": a.setdefault("views", []).append({"view": w[1], "socket": "none"}); continue      # nothing shows from here
            view = {"view": w[1], "socket": w[2], "at": [int(w[3]), int(w[4])]}
            if w[5:]: view["flags"] = w[5:]
            view["rows"] = []; a.setdefault("views", []).append(view)
        elif k == "head" and a is None: rest["heads"].append(value)
        elif k == "headview": view = {"head": value, "rows": []}; rest["headviews"].append(view)
        elif k == "fix": rest["fixes"].append(value)
        elif k in ("sided", "hat", "pair"): a[k] = True
        elif k in ("rank", "rise", "drop"): a[k] = int(value)
        elif k in ("cloth", "trim"): a[k] = w[1:]
        elif k in ("colour", "accent"): a["color" if k == "colour" else k] = "#" + value.upper()
        else: a[k] = value
    return title, assets, rest


def asset_lines(a):
    out = [f"asset {a['id']}"]
    for k, v in a.items():
        if k == "id": continue
        if k == "views":
            for x in v: out += [" ".join(["view", x["view"], x["socket"], *map(str, x.get("at", [])), *x.get("flags", [])])] + ["|" + r for r in x.get("rows", [])]
        elif v is True: out.append(k)
        elif v is False: pass
        elif k in ("color", "accent"): out.append(("colour " if k == "color" else "accent ") + rgb(v))
        else: out.append(f"{k} {' '.join(v) if isinstance(v, list) else v}")
    return out + ["end"]


def wardrobe():
    """{asset id: value}; what is wrong with one is noted."""
    found = {}
    for folder in ("clothing", "hairstyles", "faces", "accessories"):
        for k, (v, where) in read(folder, "asset").items():
            if k in found: bad(where, "asset id is used twice")
            found[k] = v
            if FOLDER.get(v["slot"], "clothing") != folder: bad(where, f"slot {v['slot']} belongs in {FOLDER.get(v['slot'], 'clothing')}")
            seen, art = {}, {}
            for x in v.get("views", []):
                if x["socket"] == "none": seen.setdefault(x["view"], 0); continue
                if "rows" not in x or "at" not in x: bad(where, f"view {x['view']}: no drawing"); continue
                if len({len(r) for r in x["rows"]}) != 1: bad(where, f"view {x['view']}: rows of different lengths")
                seen.setdefault(x["view"], 0); art.setdefault(x["view"], x["rows"])
            base = {s.split(".")[-1] for s in seen}
            if seen and not v.get("cloth") and not v.get("trim"):
                if v.get("sided") and "mirror" in v: bad(where, "sided art must not be mirrored")
                sides = {"left", "right"} & base
                if len(sides) == 1 and v.get("mirror") != "safe" and not v.get("sided"): warnings.append(f"{where}: only drawn from the {sides.pop()} and not marked mirror safe")
                if not sides and v["slot"] not in ("eyes", "mouth", "brows"): warnings.append(f"{where}: nothing drawn from the side")
            if not seen and not v.get("cloth") and not v.get("trim"): bad(where, "neither drawn nor cloth: it would never show")
    return found


def pack_text(pack, items):
    out = [f"som-look-pack 1 {pack['title']}".rstrip()]
    for i in pack["assets"]:
        if i in items: out += asset_lines(items[i])
        else: bad(f"pack {pack['id']}", f"asset {i} is not there")
    out += ["head " + h for h in pack["heads"]]
    for h in pack["headviews"]: out += ["headview " + h["head"]] + ["|" + r for r in h["rows"]]
    return out + ["fix " + f for f in pack["fixes"]]


# ---- persons --------------------------------------------------------------
def person_key(b): return (b["map"] << 14 | b["record"] << 8 | int(b["kind"], 16)) + 1
def fnv(text):
    h = 2166136261
    for c in text.encode(): h = (h ^ c) * 16777619 & 0xFFFFFFFF
    return h or 1


def item_line(slot, v, items, where, side=None):
    if v is None: return f"item {slot} none"
    v = {"asset": v} if isinstance(v, str) else v
    a = items.get(v["asset"])
    if a is None: bad(where, f"asset {v['asset']} does not exist"); return None
    if a["slot"] != slot: bad(where, f"{v['asset']} is for {a['slot']}, not {slot}"); return None
    line = f"item {slot} {v['asset']} {v.get('side', side or 'left')}"
    return line + (" " + rgb(v["color"]) if "color" in v else "")


# The complete heads som_head_pack.py finds in the player's game, by picture, and the core's own styles.
HAIRSTYLES = {"native", *("own." + k for k in "short long ponytail spiky bald".split()),
              *("head." + k for k in "80 81 8d 90 9a 9d a0 a1 a4 a6 a7 a8 aa ab ac ae b1 b2 b4 b5 b6 b7 b9 ba bb bc bd bf c0 c3 c5 c6 c9 ca cb cf e4 e5 e9".split())}


def person_lines(p, items, bodies, where):
    """A profile as the lines the core puts on somebody."""
    out = []; put = lambda x: out.append(x) if x else None
    body = bodies.get(p.get("body"), ({},))[0]; may, ch = body.get("slots"), body.get("channels")
    def slot_ok(slot):
        if may is not None and slot not in may: bad(where, f"body {p['body']} has no place for {slot}"); return False
        return True
    def colour(name, v):
        if ch is not None and name not in ch: bad(where, f"body {p['body']} has no {name} colour"); return
        put(f"colour {name} {rgb(v) if v else 'none'}")
    for k, f in (("seed", "seed"), ("body", "body"), ("occupation", "job"), ("faction", "faction"), ("age", "age"), ("active_outfit", "wear")):
        if p.get(k): put(f"{f} {rgb(p[k])[-8:] if k == 'seed' else p[k]}")
    if "skin" in p: colour("skin", p["skin"])
    if "build" in p or "proportions" in p:
        if body.get("builds") is False: bad(where, f"body {p['body']} has one build only")
    if "build" in p: put(f"build {BUILDS.index(p['build'])}")
    if "proportions" in p: put("shape " + " ".join(map(str, p["proportions"])))
    h = p.get("hair", {})
    if "base" in h:
        if body.get("hairstyles") is False and h["base"] != "native": bad(where, f"body {p['body']} keeps its own hair")
        if h["base"] not in HAIRSTYLES: bad(where, f"no hairstyle {h['base']}")
        put(f"hair {h['base']}")
    for k, c in HAIR_COLOURS.items():
        if k in h: colour(c, h[k])
    for k, s in HAIR.items():
        if k in h and slot_ok(s): put(item_line(s, h[k], items, where))
    f = p.get("face", {})
    if "eye_color" in f: colour("eyes", f["eye_color"])
    if "right_eye_color" in f: colour("eyeright", f["right_eye_color"])
    for k, s in FACE.items():
        if k in f and slot_ok(s): put(item_line(s, f[k], items, where))
    worn = {}
    for a in p.get("accessories", []):
        got = items.get(a["asset"]); slot = got and got["slot"]
        if not got: bad(where, f"asset {a['asset']} does not exist"); continue
        if slot in worn: bad(where, f"{a['asset']} and {worn[slot]} both go on {slot}"); continue
        worn[slot] = a["asset"]
        if slot in DRESS_SLOTS: bad(where, f"{a['asset']} is clothing: put it in an outfit"); continue
        if slot_ok(slot): put(item_line(slot, a, items, where))
    for ctx, o in p.get("outfits", {}).items():
        put(f"dress {ctx} " + ("new" if o.get("replace") else "on"))
        for k, v in o.items():
            if k == "replace": continue
            if k == "colors":
                for c, x in v.items(): colour(c, x)
            elif slot_ok(k): put(item_line(k, v, items, where))
    if p.get("active_outfit") and p.get("active_outfit") not in CONTEXTS: bad(where, "active_outfit is not an outfit")
    return out


def person_from_lines(text):
    """The other way: what the creator exported (som_look exports, "person" blocks) as a profile."""
    p = {}; ctx = None; hair, face, outfits, more = {}, {}, {}, []
    inv = {v: k for k, v in FACE.items()}; hinv = {v: k for k, v in HAIR.items()}; cinv = {v: k for k, v in HAIR_COLOURS.items()}
    for line in text.splitlines():
        w = line.split()
        if len(w) < 2: continue
        if w[0] == "person": p["class"] = w[2]; p["name"] = w[3] if len(w) > 3 and w[3] != "-" else "Nobody"; p["key"] = w[1]
        elif w[0] in ("body", "faction", "age"): p[w[0]] = w[1]
        elif w[0] == "id": p["id"] = w[1]
        elif w[0] == "job": p["occupation"] = w[1]
        elif w[0] == "seed": p["seed"] = "0x" + w[1]
        elif w[0] == "wear": p["active_outfit"] = w[1]
        elif w[0] == "build": p["build"] = BUILDS[int(w[1])]
        elif w[0] == "shape": p["proportions"] = [int(x) for x in w[1:8]]
        elif w[0] == "hair": hair["base"] = w[1]
        elif w[0] == "dress": ctx = w[1]; outfits.setdefault(ctx, {})
        elif w[0] == "colour":
            v = None if w[2] == "none" else "#" + w[2].upper()
            if w[1] in DRESS_CHANNELS: outfits.setdefault(ctx or "work", {}).setdefault("colors", {})[w[1]] = v
            elif w[1] in cinv: hair[cinv[w[1]]] = v
            elif w[1] == "skin": p["skin"] = v
            elif w[1] == "eyes": face["eye_color"] = v
            elif w[1] == "eyeright": face["right_eye_color"] = v
        elif w[0] == "item":
            v = None
            if w[2] != "none":
                v = {"asset": w[2], "side": w[3] if len(w) > 3 else "left"}
                if len(w) > 4: v["color"] = "#" + w[4].upper()
            if w[1] in DRESS_SLOTS: outfits.setdefault(ctx or "work", {})[w[1]] = v
            elif w[1] in inv: face[inv[w[1]]] = v
            elif w[1] in hinv: hair[hinv[w[1]]] = v
            elif v: more.append(v)
    for k, v in (("face", face), ("hair", hair), ("outfits", outfits), ("accessories", more)):
        if v: p[k] = v
    return p


# ---- everything together --------------------------------------------------
class Cast: pass


def gather():
    c = Cast()
    c.items = wardrobe()
    c.packs = {k: v[0] for k, v in read("presets/packs", "pack").items()}
    c.bodies, c.jobs = read("bodies", "body"), read("occupations", "occupation")
    c.factions, c.regions = read("factions", "faction"), read("generators/regions", "region")
    c.palettes, c.hair, c.kinds = load(data / "palettes/shades.json"), load(data / "generators/hairstyles.json"), load(data / "generators/kinds.json")
    c.people, c.presets = read("npcs", "person"), read("presets", "person")
    listed = [i for p in c.packs.values() for i in p["assets"]]
    for i in {i for i in listed if listed.count(i) > 1}: bad("packs", f"{i} is in two packs")
    for i in c.items:
        if i not in listed: bad("packs", f"{i} is in no pack: the game would never see it")
    return c


def compiled(c):
    """The cast text (src/som_character.h reads it), and every rule between files."""
    out = ["som-cast 1"]
    def name(v, among, where, what):
        if v is not None and v not in among: bad(where, f"no {what} {v}")
        return v or "-"
    for k in ("grey", "leather", "metal", "eyes"): out.append(" ".join(["shades", k, *map(rgb, c.palettes[k])]))
    for i, (b, where) in c.bodies.items():
        role = b.get("palette_roles", "-")
        for s in b["slots"]:
            if s not in SLOTS: bad(where, f"no slot {s}")
        for s in b["channels"]:
            if s not in CHANNELS: bad(where, f"no colour {s}")
        out.append(f"body {i} {BODY[b['skeleton']]} {b.get('picture', '00')} {role} {sum(1 << SLOTS.index(s) for s in b['slots'] if s in SLOTS):x} "
                   f"{sum(1 << CHANNELS.index(s) for s in b['channels'] if s in CHANNELS):x} {int(b['builds']) | int(b['hairstyles']) << 1}")
    for i, (f, where) in c.factions.items(): out.append(" ".join(["faction", i, *(rgb(f["colors"][k]) for k in ("main", "second", "accent"))]))
    order = sorted(c.jobs, key=lambda j: c.jobs[j][0].get("like") is not None)
    for i in order:
        j, where = c.jobs[i]
        name(j.get("like"), [k for k in c.jobs if "like" not in c.jobs[k][0]], where, "basic occupation")
        out.append(" ".join(["job", i, j.get("like") or "-", str(int(j["uniform"])), *map(str, j["wealth"]), name(j.get("faction"), c.factions, where, "faction"),
                             *(str(BUILDS.index(b)) for b in j["builds"])]))
    def fits(who, outfits, where):
        for ctx, o in outfits.items():
            taken = {}
            for t in o:
                for a in t["assets"]:
                    if a != "-" and a not in c.items: bad(where, f"{ctx}: asset {a} does not exist")
                    elif a != "-" and c.items[a]["slot"] != t["slot"]: bad(where, f"{ctx}: {a} is for {c.items[a]['slot']}, not {t['slot']}")
                sex = SEX[t.get("for", "any")]; lo, hi = t.get("wealth", [0, 9])
                for s2, l2, h2 in taken.get(t["slot"], []):
                    if s2 & sex and l2 <= hi and lo <= h2: bad(where, f"{ctx}: two rules for {t['slot']}")
                taken.setdefault(t["slot"], []).append((sex, lo, hi))
                out.append(" ".join(["fit", who, ctx, t["slot"], t.get("tone", "own"), str(sex), str(lo), str(hi), *t["assets"]]))
    for i, (r, where) in c.regions.items():
        out.append(f"region {i}")
        for at in range(0, len(r["maps"]), 24): out.append(" ".join(["in", i, "maps", *map(str, r["maps"][at:at + 24])]))
        for s in r["schemes"]: out.append(" ".join(["in", i, "scheme", *map(rgb, s)]))
        out.append(" ".join(["in", i, "skin", *map(rgb, r["skins"])])); out.append(" ".join(["in", i, "hair", *map(rgb, r["hair"])]))
        for j in r["occupations"]: name(j, c.jobs, where, "occupation")
        out.append(" ".join(["in", i, "jobs", *(f"{k} {v}" for k, v in r["occupations"].items())]))
        if r.get("faction"): out.append(f"in {i} faction {name(r['faction'], c.factions, where, 'faction')}")
    maps = [m for r, _ in c.regions.values() for m in r["maps"]]
    for m in {m for m in maps if maps.count(m) > 1}: bad("regions", f"map {m} is in two of them")
    for i in order: fits(i, c.jobs[i][0].get("outfits", {}), c.jobs[i][1])
    for i, (r, where) in c.regions.items(): fits("@" + i, {"regional": r["dress"]} if r.get("dress") else {}, where)
    for i, (f, where) in c.factions.items():
        for m in f["insignia"]:
            if m["asset"] not in c.items: bad(where, f"asset {m['asset']} does not exist"); continue
            out.append(f"mark {i} {m['rank']} {c.items[m['asset']]['slot']} {m['asset']} {('left', 'right', 'both').index(m.get('side', 'left'))}")
    for h in c.hair: out.append(f"hair {h['id']} {SEX[h['for']]} {sum(1 << AGES.index(a) for a in h['ages'])} {('no', 'own', 'uniform').index(h.get('hat', 'no'))}")
    for k in c.kinds:
        where = f"kind {k['kind']}"; name(k.get("occupation"), c.jobs, where, "occupation")
        for b in k["bodies"]: name(b, c.bodies, where, "body")
        out.append(" ".join(["kind", k["kind"], str(SEX[k["sex"]] % 3), str(AGES.index(k["age"])), k.get("occupation") or "-", *(f"{b} {w}" for b, w in k["bodies"].items())]))
    keys = {}
    for i, (p, where) in c.people.items():
        name(p.get("body"), c.bodies, where, "body"); name(p.get("occupation"), c.jobs, where, "occupation"); name(p.get("faction"), c.factions, where, "faction")
        mine = [person_key(b) for b in p.get("bind", [])] or [int(p["key"], 16) if "key" in p else fnv(i)]
        for k in mine:
            if (k, p["class"]) in keys: bad(where, f"stands where {keys[k, p['class']]} stands")
            keys[k, p["class"]] = i
        out += [" ".join(["person", i, p["name"], p["class"], *(f"{k:x}" for k in mine)])] + person_lines(p, c.items, c.bodies, where) + ["endperson"]
    for i, (p, where) in c.presets.items():
        out += [f"preset {i}"] + person_lines(p, c.items, c.bodies, where) + ["endperson"]
    for l in out:
        if len(l) > 400: bad("cast", f"line too long: {l[:60]}")
    return "\n".join(out) + "\n"


def c_text(name, comment, text):
    q = ['    "%s\\n"' % l.replace("\\", "\\\\").replace('"', '\\"') for l in text.splitlines()]
    return "\n".join([comment, f"static const char {name}[]=", *q]) + ";\n"


def targets(c):
    packs = {k: pack_text(p, c.items) for k, p in sorted(c.packs.items(), key=lambda x: x[1]["order"])}
    note = "# Generated by tools/som_characters.py from assets/characters. Do not edit."
    out = {root / f"assets/som_looks/{k}.look": "\n".join([t[0], note, *t[1:]]) + "\n" for k, t in packs.items()}
    first, *others = packs.values()
    out[root / "src/som_look_base.h"] = c_text("som_look_base", "/* Generated by tools/som_characters.py from assets/characters. Do not edit. */", "\n".join(first + [l for t in others for l in t[1:]]))
    out[root / "src/som_character_base.h"] = c_text("som_character_base", "/* Generated by tools/som_characters.py from assets/characters. Do not edit. */", compiled(c))
    out[root / "src/som_gear_base.h"] = materials_text(c)
    return out


def materials_text(c):
    """What gear is made of: the table of src/som_gear_load.h."""
    mats, keys = load(data / "materials.json"), ("armour", "ward", "weight", "noise")
    ids = [m["id"] for m in mats]
    if len(ids) != len(set(ids)) or len(ids) > 31: bad("materials", "two of one name, or more than 31")
    for m in mats:
        if any(not isinstance(m.get(k), int) or not 0 <= m[k] <= 9 for k in keys): bad(f"material {m['id']}", "numbers 0 to 9 for " + ", ".join(keys))
        if len(m["name"]) > 12: bad(f"material {m['id']}", "name over 12 letters")
    worn = ("head", "face", "neck", "shoulder", "cloak", "waist", "top", "legwear", "gloves", "boots")
    for i, x in c.items.items():
        if x["slot"] in worn and x.get("made") not in ids: bad(i, f"made of {x.get('made')}: no such material")
    rows = [f'    {{"{m["id"]}","{m["name"]}",' + ",".join(str(m[k]) for k in keys) + "}," for m in mats]
    return "\n".join(["/* Generated by tools/som_characters.py from assets/characters/materials.json. Do not edit. */",
                      "static const SomMaterialKind som_material_kinds[]={", *rows, "};"]) + "\n"


def finish():
    for w in warnings: print("warning:", w)
    for e in errors: print("error:", e)
    if errors: raise SystemExit(f"{len(errors)} errors")


def cmd_compile(a):
    c = gather(); out = targets(c)
    if errors: finish()
    old = [rel(p) for p, t in out.items() if not p.exists() or p.read_text() != t]
    if a.check:
        if old: raise SystemExit("out of date, run tools/som_characters.py compile: " + ", ".join(old))
    else:
        for p, t in out.items(): p.write_text(t)
    print(f"{len(c.items)} assets, {len(c.bodies)} bodies, {len(c.jobs)} occupations, {len(c.factions)} factions, {len(c.regions)} regions, {len(c.people)} people, {len(c.presets)} presets;",
          "up to date" if a.check else "changed: " + (", ".join(old) or "nothing"))


def cmd_cast(a):
    """The people as a file a core reads from its som_looks folder, no new build."""
    c = gather(); text = compiled(c)
    if errors: finish()
    Path(a.output).write_text(text); print(a.output, len(text), "bytes")


def cmd_validate(a):
    c = gather(); targets(c)
    print(f"checked {len(c.items)} assets, {len(c.people)} people, {len(c.jobs)} occupations: {len(errors)} errors, {len(warnings)} warnings")
    finish()


# ---- the core's own code, for people it makes and draws -------------------
def tool():
    exe = root / "build/som-workflow/som_character_tool"; exe.parent.mkdir(parents=True, exist_ok=True)
    src = [root / "tools/som_character_tool.c", *(root / "src").glob("som_*.h")]
    if not exe.exists() or exe.stat().st_mtime < max(f.stat().st_mtime for f in src):
        subprocess.run(["gcc", "-std=c99", "-O2", "-w", "-I", root, root / "tools/som_character_tool.c", "-o", exe, "-lm"], check=True)
    return exe


def records(maps):
    """(map, record, kind) of the townsfolk the ROM's own map data has."""
    db = Path.home() / "data/som-db/som.sqlite"
    if not db.exists(): raise SystemExit(f"{db} is not there: it holds the maps' own records")
    kinds = [int(k["kind"], 16) for k in load(data / "generators/kinds.json")]
    d = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
    q = d.execute(f"select map,idx,object_id from map_record where rom='turbo' and object_id in ({','.join(map(str, kinds))})" + (f" and map in ({','.join(map(str, maps))})" if maps else "") + " and map<>183 order by map,idx")
    return q.fetchall()


def ask(command, lines, *more):
    return subprocess.run([tool(), command, *map(str, more)], input="".join(" ".join(map(str, l)) + "\n" for l in lines), text=True, capture_output=True, check=True).stdout


def generated(maps):
    people = []
    for block in ask("make", records(maps)).split("endperson\n"):
        if block.strip():
            head, body = block.split("\n", 1); w = head.split()
            p = person_from_lines(body); p.update(id=w[1], name=w[2], bind=[{"map": int(w[3]), "record": int(w[4]), "kind": w[5]}])
            p["class"] = "villager"; people.append(p)
    return people


def tidy(p):
    first = "id name class bind key seed body occupation faction age skin build proportions face hair outfits accessories active_outfit".split()
    return {k: p[k] for k in first if k in p}


def save_person(p):
    folder = data / "npcs"; folder.mkdir(exist_ok=True)
    for f in files("npcs"):
        v = load(f)
        if isinstance(v, list) and any(x["id"] == p["id"] for x in v): f.write_text(dump([tidy(p) if x["id"] == p["id"] else x for x in v])); return f
        if isinstance(v, dict) and v["id"] == p["id"]: f.write_text(dump(tidy(p))); return f
    f = folder / f"{p['id']}.json"; f.write_text(dump(tidy(p))); return f


COLUMNS = "id,name,body,hair,skin,hair_color,outfit,faction,seed,occupation,map,record,kind".split(",")
def cmd_csv_export(a):
    people = [p for p, _ in read("npcs", "person").values()]
    if a.map:
        have = {(b["map"], b["record"]) for p in people for b in p.get("bind", [])}
        people += [p for p in generated(a.map) if (p["bind"][0]["map"], p["bind"][0]["record"]) not in have]
    out = open(a.o, "w", newline="") if a.o else sys.stdout
    w = csv.DictWriter(out, COLUMNS); w.writeheader()
    for p in people:
        b = (p.get("bind") or [{}])[0]; h = p.get("hair", {})
        w.writerow({"id": p["id"], "name": p["name"], "body": p.get("body", ""), "hair": h.get("base", ""), "skin": p.get("skin") or "", "hair_color": h.get("color") or "",
                    "outfit": p.get("active_outfit", ""), "faction": p.get("faction", ""), "seed": p.get("seed", ""), "occupation": p.get("occupation", ""),
                    "map": b.get("map", ""), "record": b.get("record", ""), "kind": b.get("kind", "")})
    if a.o: out.close(); print(len(people), "people in", a.o)


def cmd_csv_import(a):
    have = {k: v[0] for k, v in read("npcs", "person").items()}; new = []; jobs = gather().jobs
    with open(a.file, newline="") as f:
        for n, r in enumerate(csv.DictReader(f), 2):
            if not r.get("id"): bad(f"{a.file}:{n}", "no id"); continue
            p = json.loads(json.dumps(have.get(r["id"], {"id": r["id"], "name": r["id"], "class": "villager"})))
            for col, key in (("name", "name"), ("body", "body"), ("skin", "skin"), ("outfit", "active_outfit"), ("faction", "faction"), ("seed", "seed"), ("occupation", "occupation")):
                if r.get(col): p[key] = r[col]
            if (p.get("seed") or "").isdigit(): p["seed"] = "0x%08x" % (int(p["seed"]) & 0xFFFFFFFF)       # a spreadsheet's plain number
            if r.get("outfit") in jobs: p["occupation"] = r["outfit"]; del p["active_outfit"]            # "outfit: blacksmith" says what he works as
            for col, key in (("hair", "base"), ("hair_color", "color")):
                if r.get(col): p.setdefault("hair", {})[key] = r[col]
            if r.get("map") and r.get("kind"):
                b = {"map": int(r["map"]), "record": int(r["record"] or 0), "kind": r["kind"].upper()}
                if b not in p.get("bind", []): p["bind"] = [b]
            new.append(p)
    c = gather(); defs = load(data / "schemas/common.schema.json")["$defs"]; form = load(data / "schemas/person.schema.json")
    for p in new:
        check(p, form, p["id"], defs); person_lines(p, c.items, c.bodies, p["id"])
        for k, among in (("body", c.bodies), ("occupation", c.jobs), ("faction", c.factions)):
            if p.get(k) and p[k] not in among: bad(p["id"], f"no {k} {p[k]}")
    if errors: finish()                                       # all or nothing
    for p in new: save_person(p)
    print(len(new), "people written; run compile next")


def field(p, name):
    if name == "faction" and not p.get("faction") and p.get("class", "villager") == "villager":      # what the generator gives him
        c = gather(); m = (p.get("bind") or [{}])[0].get("map")
        return next((r["faction"] for r, _ in c.regions.values() if r.get("faction") and m in r["maps"]), c.jobs.get(p.get("occupation"), ({},))[0].get("faction", "town"))
    for k in name.split("."): p = p.get(k) if isinstance(p, dict) else None
    return p
def chosen(p, where): return all(str(field(p, w.split("=", 1)[0])) == w.split("=", 1)[1] for w in where or [])


def change(a, how):
    before = {f: f.read_text() for f in files("npcs")}; n = 0
    for p, _ in read("npcs", "person").values():
        if chosen(p, a.where): how(p); save_person(p); n += 1
    errors.clear(); compiled(gather())
    if errors:
        for f, t in before.items(): f.write_text(t)
        print("nothing changed:"); finish()
    print(n, "people changed; run compile next")


def cmd_bulk(a):
    try: value = json.loads(a.value)
    except ValueError: value = a.value
    def how(p):
        *path, last = a.field.split(".")
        for k in path: p = p.setdefault(k, {})
        if value is None: p.pop(last, None)
        else: p[last] = value
    change(a, how)


def cmd_regen(a):
    gone = {"hair": ["hair"], "face": ["face"], "skin": ["skin"], "outfits": ["outfits", "active_outfit"], "accessories": ["accessories"], "body": ["body", "build", "proportions"], "seed": ["seed"]}
    change(a, lambda p: [p.pop(k, None) for g in a.category for k in gone[g]])


def cmd_generate(a):
    people = generated(a.map); have = {k: v[0] for k, v in read("npcs", "person").items()}
    taken = {(b["map"], b["record"]) for p in have.values() for b in p.get("bind", [])}
    people = [p for p in people if (p["bind"][0]["map"], p["bind"][0]["record"]) not in taken]
    if not a.write: print(dump([tidy(p) for p in people]), end=""); return
    for p in people: save_person(p)
    print(len(people), "profiles written; run compile next")


def cmd_duplicates(a):
    text = ask("alike", records(a.map)); print(text, end="")
    if " 0 look alike" not in text.splitlines()[-1]: raise SystemExit(1)


def png(path, w, h, px):
    def chunk(k, d): return struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d))
    raw = b"".join(b"\0" + px[y * w * 3:(y + 1) * w * 3] for y in range(h))
    Path(path).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def cmd_sheet(a):
    ppm = Path(a.o).with_suffix(".ppm"); rom = a.rom or Path.home() / "data/som-roms/turbo.smc"
    print(ask("sheet", records(a.map), rom, root / "build/som-workflow/heads.bin", ppm, a.outfit), end="")
    b = ppm.read_bytes(); _, size, _, px = b.split(b"\n", 3); w, h = map(int, size.split()); png(a.o, w, h, px); ppm.unlink()
    print(a.o)


def cmd_look(a):
    c = gather(); p = load(Path(a.file)); defs = load(data / "schemas/common.schema.json")["$defs"]
    errors.clear(); check(p, load(data / "schemas/person.schema.json"), a.file, defs)
    lines = person_lines(p, c.items, c.bodies, a.file); finish(); print("\n".join(lines))
def cmd_profile(a):
    p = person_from_lines(Path(a.file).read_text()); p.setdefault("id", Path(a.file).stem.lower()); p.setdefault("name", "Nobody"); p.setdefault("class", "villager"); print(dump(tidy(p)), end="")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); s = ap.add_subparsers(dest="cmd", required=True)
    def add(name, how, *args):
        q = s.add_parser(name); q.set_defaults(how=how)
        for f, k in args: q.add_argument(f, **k)
    m = ("--map", dict(type=int, nargs="*", default=[])); w = ("--where", dict(action="append"))
    add("validate", cmd_validate); add("compile", cmd_compile, ("--check", dict(action="store_true")))
    add("csv-export", cmd_csv_export, m, ("-o", {})); add("csv-import", cmd_csv_import, ("file", {}))
    add("generate", cmd_generate, m, ("--write", dict(action="store_true"))); add("bulk", cmd_bulk, ("field", {}), ("value", {}), w)
    add("regen", cmd_regen, ("category", dict(nargs="+", choices="hair face skin outfits accessories body seed".split())), w)
    add("cast", cmd_cast, ("-o", dict(dest="output", required=True))); add("duplicates", cmd_duplicates, m); add("sheet", cmd_sheet, m, ("-o", dict(required=True)), ("--outfit", dict(default="work", choices=CONTEXTS)), ("--rom", {}))
    add("look", cmd_look, ("file", {})); add("profile", cmd_profile, ("file", {}))
    a = ap.parse_args(); a.how(a)


if __name__ == "__main__": main()
