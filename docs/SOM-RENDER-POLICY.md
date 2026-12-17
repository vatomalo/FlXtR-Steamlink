# SOM Ultimate render policy

`src/som_render_policy.h` builds one immutable-per-video-frame context from
the proxy's supported Turbo WRAM snapshot. Renderers consult its category
mask; they do not re-read WRAM to decide whether their pixels may be drawn.
Simulation and entity lifetime stay in their existing frame hooks.

## State evidence

- Field mode uses `7E:00E4 == 1` and `7E:00E6 == 0F`, the existing checks in
  `som_camera.h` and other field-only systems.
- `7E:00D0` is the native event state. Its high bit is the dialogue marker
  already used by the camera compositor. Other nonzero event states are
  treated as cutscenes.
- `7E:007D == 1` and the ring cursor fields are the existing ring/menu
  predicate in `som_ai_proxy.c:som_ring_open_idle`.
- `7E:0029 & 7 == 7` is the existing palette-fade test in `som_cam_frame`;
  `7E:00DC` is the existing map id. Either a fade/mode change or a map change
  enters the transition context and suppresses gameplay art.
- `7E:A170` and `7E:1D00` are the choice-prompt checks already used by
  `som_cam_frame`.
- Party HP comes from the existing object records at `7E:E182 + 0x200*n`.
  If no party member has HP, the policy treats the screen as game over.

Native inventory, equipment, magic, save, and load screens share the native
menu or transition policy when their exact subtype is not exposed by the
verified runtime flags. This deliberately keeps their pixels native. Title
and unloaded runtime use the title context; non-field screens in an already
loaded game use the safe transition context unless a verified event/menu or
creator marker identifies them. No unverified WRAM offsets are used to invent
more specific labels.

## Rendering behavior

Gameplay exposes all independent categories. Ring and native menu contexts
allow customized character and class layers only; native BG/OAM composition
keeps them behind the menu. Effects, projectiles, world objects, targeting,
combat labels, prompts, banter, and debug layers stay hidden. Custom menu and
creator contexts allow only their own previews/debug layer. A suppression
clears transient render snapshots and camera masks, not summons, world state,
animation timers, or persistent progression.

`tools/som_headless/scenarios/render_policy_combat_ring.txt` captures combat,
ring suppression, and gameplay restoration with a live clone. The unit test
covers the state classifier and P1/P2/P3 shared visibility. The real-ROM
scenario requires the project's supplied Turbo ROM and `rabites.state`.
