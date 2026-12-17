# ManaBanter

ManaBanter adds offline party exchanges to the Turbo proxy. Bridge messages prefixed with `AI:` remain in the technical log and use the gameplay overlay only with the existing AI debug-messages setting enabled. Other bridge diagnostics also stay in the log. Class-level notifications use the normal status box.

## Controls

Send commands through the proxy's existing `flxtr_som_ai_command` interface.

| Command | Behaviour |
| --- | --- |
| `banter_enable` / `banter_disable` | Balanced or silent |
| `banter_frequency 0..3` | Silent, Minimal, Balanced, Talkative |
| `banter_human 0..1` | Exclude or include human-controlled characters |
| `banter_personality <1..3> <0..100>` | Set one party member's humour |
| `banter_history` / `banter_stats` | Print the last eight lines or scheduling counters |
| `banter_debug 0..1` | Toggle speaker, topic and branch diagnostics |
| `banter_trigger <0..4>` | Inject a fixture event while banter debugging is enabled |

The proxy reads accepted intercept events, observed HP thresholds, map transitions and travel. It picks two or three living speakers, uses the respondent's humour and directional trust for wording, and optionally uses the third speaker's actual class for a travel reply. The scheduler has one priority-replaceable pending event, a global cooldown, topic cooldowns, event expiry and a short field grace period. Menus, detected story windows and existing status messages take precedence. Speaker-labelled subtitles use the existing overlay font. Shadow Agents bypasses this path while its isolated session is running. Profile controls and trust use an optional `banter1` record in the existing progression format. Loading clears transient dialogue and delays new exchanges.

## Verification and scope

`make test-som-banter test-som-ai-proxy test-som-combo test-som-intercept` exercises scheduling, suppression, profile compatibility, bridge diagnostics and the existing combat regressions. The real-ROM `manabanter.txt` scenario logs a three-speaker exchange after an explicit developer trigger. Organic combat triggers use proxy event and HP observations. Their end-to-end real-ROM coverage is outstanding.

One 1,200-frame Linux host harness run measured 1.121 ms/frame enabled and 1.110 ms/frame disabled. Both missed zero harness deadlines. A repeat enabled run measured 1.200 ms/frame. These samples do not establish a stable overhead and exclude device presentation. Steam Link performance and original-story coverage remain outstanding.

The first dialogue corpus is separate source data compiled into the proxy. Runtime dialogue authoring and reload, comprehensive AI-category and verbosity controls, a full trait editor, creator integration, head-anchored bubbles, menu history, persistent memory, and dedicated NPC and post-ManaPlay topics remain outstanding. The current memory ring is session-local and stores gameplay event references only.
