#!/usr/bin/env python3
"""Write the interchangeable story parts of the generated region with a local LLM.

The game picks one part per act by the trip's seed (src/som_saga.h). Each act
has a fixed goal and fixed placeholders, so any act I part fits any act II
and any act III part:

  act I   the hook          room 1: drive off {foe}           {place} {giver} {foe}
  act II  the complication  room 2: recover {relic}           + {relic} (the part names it)
  act III the resolution    room 3: defeat {chief}            + {chief}

The model only writes text. Every part is checked here before it is kept:
placeholders, ASCII, and that it fits the overlay (two lines of 32 columns
per page) with the LONGEST values the game can fill in. Rejected parts are
reported and dropped; the header is written from what passed, sorted, so a
rerun with the same answers gives the same file.

  python3 tools/som_saga_writer.py --per-act 12            # Ollama, qwen3.5:4b
  python3 tools/som_saga_writer.py --check                 # validate the header
"""
import argparse
import datetime
import json
import re
import sys
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
HEADER = REPO / "src" / "som_saga_parts.h"
COLS, LINES_PER_PAGE = 32, 2
# the longest value the game fills in for each placeholder (src/som_saga.h,
# src/som_ecology.h templates and given names); "{relic}" is the part's own
LONGEST = {"{place}": "Glimmerhollow", "{giver}": "a travelling monk",
           "{foe}": "the goblin hunting party", "{chief}": "Keeper of the Hollow", "{relic}": "x" * 22}
ALLOWED = [("{place}", "{giver}", "{foe}"),
           ("{place}", "{giver}", "{foe}", "{relic}"),
           ("{place}", "{giver}", "{foe}", "{relic}", "{chief}")]
GOALS = ["Drive off {foe}", "Recover {relic}", "Defeat {chief}"]
LIMITS = {"intro": 2, "done": 2}        # overlay pages
ACT_BRIEF = [
    "ACT I, THE HOOK. {giver} asks the heroes for help: {foe} has set up camp in {place}, "
    "a forest glade beyond Potos. The goal is to drive the camp off. The intro is said as the "
    "heroes arrive; done is said when the camp is beaten.",
    "ACT II, THE COMPLICATION. Deeper in {place} the heroes learn something was taken or lost: "
    "you invent it as relic, a short noun phrase starting with 'the' (at most 22 characters, "
    "for example 'the miller's ledger'). The goal is to recover it from a chest. The intro is "
    "said on arrival; done when the chest is opened. You may mention {giver} and {foe}.",
    "ACT III, THE RESOLUTION. At the far end of {place} waits {chief}, the leader behind the "
    "camps. The goal is to defeat {chief}. The intro is said on arrival; done ends the whole "
    "story: say what {relic} means now and that {giver} can rest easy.",
]
EXAMPLE = [
    '{"intro": "{giver} looks worried. {foe} has camped in {place} and nobody dares pass.", '
    '"done": "The camp is scattered. {place} can breathe again."}',
    '{"intro": "Tracks lead deeper into {place}. {foe} carried off {relic}.", '
    '"done": "There it is: {relic}, muddy but whole.", "relic": "the miller\'s ledger"}',
    '{"intro": "{chief} waits where {place} ends. So this is who sent the camps.", '
    '"done": "{chief} flees into the trees. {giver} can rest easy now."}',
]
STYLE = ("Write for a 16-bit fantasy action RPG. Plain words, warm and a little playful, no "
         "violence beyond 'drive off' and 'defeat'. No names except the placeholders: never "
         "invent a person's name. ASCII only, no quotes inside the text. intro: 1-2 short "
         "sentences, at most 110 characters. done: 1-2 short sentences, at most 100 characters. "
         "Use the placeholders literally with their braces.")


def expand_longest(text):
    for key, value in LONGEST.items():
        text = text.replace(key, value)
    return text


def pages(text):
    """Word wrap like som_saga_pages: lines of COLS, LINES_PER_PAGE per page."""
    lines, line = [], ""
    for word in text.split():
        word = word[:COLS]
        if line and len(line) + 1 + len(word) > COLS:
            lines.append(line)
            line = word
        else:
            line = (line + " " + word) if line else word
    if line:
        lines.append(line)
    return (len(lines) + LINES_PER_PAGE - 1) // LINES_PER_PAGE


def problems(act, part):
    """Why a part cannot be used ([] when it can)."""
    out = []
    fields = ["intro", "done"] + (["relic"] if act == 1 else [])
    for f in fields:
        v = part.get(f)
        if not isinstance(v, str) or not v.strip():
            out.append("no " + f)
            continue
        if any(ord(c) < 32 or ord(c) > 126 for c in v) or '"' in v or "\\" in v:
            out.append(f + " not plain ASCII")
        for key in re.findall(r"\{[^}]*\}", v):
            if f == "relic" or key not in ALLOWED[act]:
                out.append("%s uses %s" % (f, key))
    if out:
        return out
    for f, most in LIMITS.items():
        if pages(expand_longest(part[f])) > most:
            out.append("%s longer than %d overlay page(s)" % (f, most))
    if act == 1:
        relic = part["relic"]
        if len(relic) > 22 or not relic.lower().startswith("the "):
            out.append("relic must start with 'the' and fit 22 characters")
    return out


def clean(text):
    text = (text or "").strip()
    for a, b in (("’", "'"), ("‘", "'"), ("“", ""), ("”", ""), ("—", " - "),
                 ("–", "-"), ("…", "..."), ('"', "")):
        text = text.replace(a, b)
    return re.sub(r"\s+", " ", text)


def ask(url, model, act, count, timeout, threads):
    keys = "intro, done" + (", relic" if act == 1 else "")
    prompt = (STYLE + "\n\n" + ACT_BRIEF[act] + "\n\nAllowed placeholders: " + " ".join(ALLOWED[act]) +
              "\n\nOne example of the form (write new ones, do not copy it): " + EXAMPLE[act] +
              "\n\nReturn JSON: {\"parts\": [ ... ]} with %d different parts, each an object with "
              "the keys %s. Vary the mood: worried, funny, eerie, hopeful." % (count, keys))
    body = json.dumps({"model": model, "prompt": prompt, "format": "json", "stream": False, "think": False,
                       "keep_alive": "2m",
                       "options": {"temperature": 0.9, "num_predict": 1200, "num_thread": threads}}).encode()
    req = urllib.request.Request(url.rstrip("/") + "/api/generate", body, {"Content-Type": "application/json"})
    with urllib.request.urlopen(req, timeout=timeout) as r:
        answer = json.loads(r.read())["response"]
    try:
        parts = json.loads(answer).get("parts", [])
    except (ValueError, AttributeError):
        return []
    out = []
    for p in parts if isinstance(parts, list) else []:
        if isinstance(p, dict):
            out.append({k: clean(p.get(k)) for k in ("intro", "done", "relic") if p.get(k) is not None})
    return out


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def write_header(acts, model):
    stamp = datetime.date.today().isoformat()
    lines = ["/* Generated by tools/som_saga_writer.py (%s, %s): interchangeable story" % (model, stamp),
             " * parts of the generated region, validated against the overlay. Rerun the",
             " * tool to change them; src/som_saga.h explains the acts and placeholders. */",
             "#ifndef FLXTR_SOM_SAGA_PARTS_H", "#define FLXTR_SOM_SAGA_PARTS_H"]
    for act, parts in enumerate(acts):
        lines.append("static const SomSagaPart som_saga_act%d[]={" % (act + 1))
        for p in parts:
            goal = GOALS[act]
            relic = c_string(p["relic"]) if act == 1 else "NULL"
            lines.append("    {%s,\n     %s,\n     %s,%s}," % (c_string(p["intro"]), c_string(goal),
                                                           c_string(p["done"]), relic))
        lines.append("};")
        lines.append("#define SOM_SAGA_ACT%d_COUNT %d" % (act + 1, len(parts)))
    lines.append("#endif")
    HEADER.write_text("\n".join(lines) + "\n")


def read_header():
    """The parts in the header, for --check (a small parser for its own format)."""
    text = HEADER.read_text()
    acts = []
    for act in range(3):
        block = re.search(r"som_saga_act%d\[\]=\{(.*?)\n\};" % (act + 1), text, re.S).group(1)
        parts = []
        for entry in re.findall(r"\{(\".*?(?:NULL|\"))\}", block, re.S):
            strings = re.findall(r'"((?:[^"\\]|\\.)*)"', entry)
            part = {"intro": strings[0], "done": strings[2]}
            if act == 1:
                part["relic"] = strings[3]
            parts.append(part)
        acts.append(parts)
    return acts


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--url", default="http://localhost:11434")
    ap.add_argument("--model", default="qwen3.5:4b")
    ap.add_argument("--per-act", type=int, default=12, help="parts to keep per act")
    ap.add_argument("--batch", type=int, default=3)
    ap.add_argument("--threads", type=int, default=8, help="CPU threads for the model (Ollama is shared with the live AI bridge)")
    ap.add_argument("--rounds", type=int, default=12, help="most requests per act")
    ap.add_argument("--timeout", type=int, default=600)
    ap.add_argument("--check", action="store_true", help="only validate the existing header")
    args = ap.parse_args()
    if args.check:
        bad = 0
        for act, parts in enumerate(read_header()):
            for i, p in enumerate(parts):
                for why in problems(act, p):
                    print("act %d part %d: %s" % (act + 1, i, why))
                    bad += 1
            print("act %d: %d parts" % (act + 1, len(parts)))
        return 1 if bad else 0
    acts = []
    for act in range(3):
        kept, seen = [], set()
        for _ in range(args.rounds):
            if len(kept) >= args.per_act:
                break
            got = ask(args.url, args.model, act, args.batch, args.timeout, args.threads)
            print("act %d: %d answers, %d kept so far" % (act + 1, len(got), len(kept)), flush=True)
            for p in got:
                why = problems(act, p)
                key = p.get("intro", "").lower()
                if why:
                    print("act %d refused: %s | %s" % (act + 1, "; ".join(why), p.get("intro", "")[:70]))
                elif key not in seen:
                    seen.add(key)
                    kept.append(p)
        kept = sorted(kept, key=lambda p: p["intro"])[:args.per_act]
        print("act %d: %d parts" % (act + 1, len(kept)))
        if not kept:
            print("no usable parts for act %d: header unchanged" % (act + 1))
            return 1
        acts.append(kept)
    write_header(acts, args.model)
    print("wrote", HEADER.relative_to(REPO))
    return 0


if __name__ == "__main__":
    sys.exit(main())
