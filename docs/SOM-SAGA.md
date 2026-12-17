# Seeded stories for the generated region

Every trip through the generated region (docs/SOM-MAPGEN.md) tells a short
story in three acts, one per room. The game never calls a model. A local LLM
writes interchangeable parts offline, and the game picks one part per act
by the trip's seed and fills in the blanks.

## Acts

| Act | Room | Goal (fixed) | Met when |
| --- | --- | --- | --- |
| I, the hook | 1 (map 500) | Drive off {foe} | every monster of the room is down, after one was seen up |
| II, the complication | 2 (map 501) | Recover {relic} | the room's chest is open |
| III, the resolution | 3 (map 502) | Defeat {chief} | the camp's general (record 0, actor `+0x034` = 0) is down, after it was seen up |

Each act's intro shows when its room has loaded (after the fade), followed
by its goal. The act's closing line shows when the goal is met. The end of
act III also leaves a reward chest beside the hero, chosen by the party's
level: Chocolate or Medical Herb below 10, Royal Jam or Faerie Walnut below
25, Cup of Wishes or Faerie Walnut from 25.

Since every act has a fixed goal and fixed placeholders, any act I part fits
any act II part and any act III part. With 12 parts per act that is 1,728
stories, before places, quest givers, camps and generals vary.

## Placeholders

| Placeholder | Filled with |
| --- | --- |
| `{place}` | the region's name for this trip, e.g. Mossglen, Briarhollow |
| `{giver}` | who asked for help: the old ranger, a woodcutter, the herbalist... |
| `{foe}` | the act's camp: "the goblin camp", "the werewolf pack"... |
| `{chief}` | the act's general, as the roster names it (Brugg, Keeper of the Hollow) |
| `{relic}` | what act II recovers; the act II part names it ("the miller's ledger") |

A sentence that starts with a placeholder starts with a capital.

## Writing parts

```
python3 tools/som_saga_writer.py --per-act 12     # Ollama, qwen3.5:4b, 8 threads
python3 tools/som_saga_writer.py --check          # validate src/som_saga_parts.h
```

The tool asks the model for parts in JSON. It keeps only parts that:
- use only that act's placeholders;
- are plain ASCII;
- fit the overlay (two lines of 32 columns per page) with the longest values
  the game can fill in, at most two pages for an intro or a closing line;
- for act II, name a relic that starts with "the" and fits 22 characters.

It then writes `src/som_saga_parts.h`, sorted, so the same answers give the
same file. Read what it wrote: the checks catch form, not sense. The
2026-12-15 run (qwen3.5:4b, 36 parts) was curated by hand to 9/11/6; the
10 removed were garbled ("pitched pitch ... near Potos edges"), contradicted
the act ("waits where {place} begins"), or gave the chief a gender. Ollama is shared with the live AI bridge, so the tool uses 8
threads by default (`--threads`).

## Runtime

`src/som_saga.h` holds the picks, placeholders and word wrap; the proxy
(`som_saga_*` in `src/som_ai_proxy.c`) queues the pages on the overlay one
after another, in the status box at the top of the screen (overlay prefix
`~`, clear of the party panels), and checks the goals each frame. The log carries every line
(`SAGA act N intro|goal|done: ...`).

Save states keep the story's progress (acts shown, foes seen, acts done,
reward earned) in the region's section (`SOM-MAPGEN.md` "Save states"), so a
state loaded inside the region resumes the same act and never grants the
reward twice; `som_saga_progress_encode/decode` in `src/som_saga.h`. The
test aid `mapgen_act_done` meets the act of the room the party is in through
the same completion as in play (refused outside a generated room, before
the act began, or when it is already met).

## Tests

- `make test-som-saga`: deterministic picks, every part reachable,
  placeholders, capitals, word wrap, and every written part within the
  overlay with the longest values.
- `make test-som-overlay`: the top box.
- Headless: `mapgen_room` checks the story lines of the first trip,
  `mapgen_trip` an act finished and its reward chest, `mapgen_gate` the
  story starting after the gate; `saga_state_resume`, `saga_state_reward`
  and `saga_state_older` the progress in save states.
