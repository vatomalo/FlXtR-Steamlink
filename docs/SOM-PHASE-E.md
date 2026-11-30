# Phase E environmental prototype

Enable the prototype with `FLXTR_SOM_ENVIRONMENT=1` on the audited,
headerless Turbo ROM. The current terrain profile covers verified
water and cuttable bush signatures in Potos Falls and the Crossroads.
It checks the native map ID, layer, tile number and all four attributes
and excludes native trigger markers, return doors and layer switches.
The original map data, native collision, story state and triggers retain
their usual behavior.

The runtime tracks at most 96 changed cells, revalidates up to eight per
frame, and conducts lightning across up to 24 cardinally connected wet
tiles. Burning expires through a scorched stage. Water wets vegetation
and extinguishes burning; ice freezes supported water; fire melts ice.
These surfaces expire and carry tactical costs for proxy-controlled
ally and enemy movement. The prototype does not apply damage or change
walkability, so ice expiry cannot trap an actor. Normal gameplay can
continue with the original route and collision rules.

The reaction table and spell mapping are internal to the core. Existing
proxy-issued spells from all three party slots publish a reaction
when the native cast charges MP and leaves its pose. Native ring-menu
casts and summons have no environmental hook yet. The lazy AoE cache
provides small tile masks for disks, cones, lines and rings. A shockwave
can reuse successive rings. Environmental impacts use the disk;
existing native hitboxes and other combat definitions keep their
original behavior.

Native Mode 1 BG1 tinting uses a small tile lookup and palette cache
before the core applies priority, windows and main/sub-screen color math.
The lookup uses an independently checked viewport origin and validates
the native 8px tile word before applying a palette. It emits no
framebuffer overlay. Camera seam cases, nonstandard BG layouts and
other ROM revisions remain outside the prototype. `env_inspect` prints
the active cells, hazard costs and geometry-cache counters. Synthetic
impact commands require the headless test flag.

The optional versioned save trailer stores only remaining effect times
and validated tile references. Legacy core-only and progression-wrapped
states clear the overlay on load. Map changes and undo clear it as well.
Pending casts are discarded on timeline changes. `test-som-environment`
covers the reactions, immutable game data, bounds, expiration and restore.
The Linux headless Potos Falls scenario covered reactions, save round-trip
and native map exit. The pixel regression checked that a freeze changed
only the three affected 16px tiles.

## Steam Link baseline

On ARMv7, the previous proxy and renderer ran a private Crossroads state
for three 900-frame headless windows at **10.639**, **10.344** and
**10.419 ms/frame**. These are harness elapsed times without frontend
display or audio pacing. The Phase E comparison was blocked on its
first attempt by an SSH timeout. No performance improvement is claimed.
