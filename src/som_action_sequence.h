#ifndef FLXTR_SOM_ACTION_SEQUENCE_H
#define FLXTR_SOM_ACTION_SEQUENCE_H

/*
 * EXPERIMENTAL DESIGN STUB -- intentionally not integrated or enabled.
 *
 * Explore two independent modes:
 * 1. Ultimate Ninja Heroes 3-inspired live button strings: contextual
 *    follow-up inputs during normal combat, branching into native attacks.
 * 2. Ultimate Ninja Storm 4-inspired cinematic QTEs: optional timed inputs
 *    during selected cinematic attacks or boss sequences.
 *
 * Neither mode is approved for gameplay yet. Prototype separately and
 * compare against existing combat feel before choosing either.
 *
 * TODO: reuse Customize Buttons glyph renderer and logical input mapping.
 * TODO: resolve input ownership and avoid consuming normal class actions.
 * TODO: use existing combo, camera, perk and native AI systems where useful.
 * TODO: evaluate per-player state, timing, cancellation, save/load and
 *       multiplayer synchronization; no LLM dependency.
 * TODO: add deterministic tests and verify Android/Steam Link/desktop.
 * No class strings, perk gates, rewards or timing values are finalized.
 * Keep current Intercept and combat behavior unchanged.
 */

#define SOM_ACTION_SEQUENCE_ENABLED 0

typedef enum {
    SOM_ACTION_SEQUENCE_NONE = 0,
    SOM_ACTION_SEQUENCE_LIVE,
    SOM_ACTION_SEQUENCE_CINEMATIC
} SomActionSequenceMode;

#endif
