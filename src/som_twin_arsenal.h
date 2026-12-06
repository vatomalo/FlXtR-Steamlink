/* Twin Arsenal: the Swordsman's cross-weapon transition graph (Steel and
 * Shadow II, player's spec 2026-12-04: "rapier and axe complement each other
 * through meaningful transitions", "not every event should allow a
 * transition", "a missed heavy axe attack should remain punishable").
 *
 * A swing ends with combat EVENTS the proxy measured on the real monsters
 * (som_arsenal_* in som_ai_proxy.c):
 *   HIT        a monster's HP dropped or its pending damage +0x1F1 rose
 *              while this hero swung (damage sits pending while the target
 *              is hurt, som-decomp hit-reactions.md 2)
 *   STAGGER    a struck monster is in the hurt state (+0x01C = 0x40)
 *   KNOCKBACK  a struck monster was driven 8+ px further away
 *   MULTI      two or more monsters were struck by the one swing
 *   GUARD      the hero blocked a hit (the guard's "Block!")
 *   WHIFF      the swing struck nothing
 *   PARRY      a timed parry caught a blow (som_fencing.h, Wave D): only
 *              the riposte links answer it, not the held guard's Reversal
 * For a short window after the swing, a press (B: the B weapon, the rapier
 * style of the sword; Y: the axe) with a held direction relative to the
 * target picks the first link below whose conditions hold. No link: the
 * press is an ordinary swing. An axe WHIFF commits the hero instead: presses
 * are held back for SOM_ARSENAL_COMMIT frames. A chain of transitions ends
 * after SOM_ARSENAL_MAX_LINKS (no infinite cancels).
 *
 * Pure data and lookup; no I/O. Weapon types as the game's: 1 sword, 2 axe. */
#ifndef FLXTR_SOM_TWIN_ARSENAL_H
#define FLXTR_SOM_TWIN_ARSENAL_H
#include <stddef.h>
#include <stdint.h>

#define SOM_AEV_HIT       0x01u
#define SOM_AEV_STAGGER   0x02u
#define SOM_AEV_KNOCKBACK 0x04u
#define SOM_AEV_MULTI     0x08u
#define SOM_AEV_GUARD     0x10u
#define SOM_AEV_WHIFF     0x20u
#define SOM_AEV_PARRY     0x40u
#define SOM_AEV_KINDS 7u

#define SOM_AIN_B 0u
#define SOM_AIN_Y 1u
/* held direction relative to the target */
#define SOM_ADIR_ANY    0u
#define SOM_ADIR_TOWARD 1u
#define SOM_ADIR_AWAY   2u
#define SOM_ADIR_NONE   3u      /* no direction held */

#define SOM_ARSENAL_ANY_WEAPON 0xFFu
#define SOM_ARSENAL_WINDOW 28u          /* frames after the swing ends */
#define SOM_ARSENAL_GUARD_WINDOW 40u    /* after a block */
#define SOM_ARSENAL_PARRY_WINDOW 32u    /* after a parry: the riposte's opening */
#define SOM_ARSENAL_COMMIT 22u          /* a missed axe: presses held back */
#define SOM_ARSENAL_MAX_LINKS 3u
#define SOM_ARSENAL_PURSUE_PX 48        /* Breaker's Pursuit: at most this far */

enum {
    SOM_ATECH_NONE,
    SOM_ATECH_NEEDLE_HAMMER,    /* A: rapier hit -> axe cleave */
    SOM_ATECH_SHATTER_PIERCE,   /* B: axe stagger -> rapid thrust */
    SOM_ATECH_REVERSAL,         /* C: block -> riposte (B) or axe counter (Y) */
    SOM_ATECH_PURSUIT,          /* D: axe knockback -> advance + thrust */
    SOM_ATECH_FALLING_STEEL,    /* E: axe hit, away -> retreating cut */
    SOM_ATECH_IRON_NEEDLE,      /* F: axe on a crowd -> thrust on the weakest */
    SOM_ATECH_FOLLOW,           /* an axe hit -> quick rapier follow-up */
    SOM_ATECH_RIPOSTE,          /* parry -> B: the rapier's fast riposte */
    SOM_ATECH_SWORD_COUNTER,    /* parry -> direction + B: balanced, where pressed */
    SOM_ATECH_AXE_REVERSAL,     /* parry -> Y: slower, heavier */
    SOM_ATECH_FLECHE,           /* R2 + toward + B: the committed lunge */
    SOM_ATECH_RETREAT_THRUST,   /* R2 + away + B: step back, then thrust */
    SOM_ATECH_ADVANCE_THRUST,   /* Advance, then B */
    SOM_ATECH_STOP_THRUST,      /* Retreat, then B */
    SOM_ATECH_MASTERY,          /* Arsenal Mastery's strikes (the ultimate) */
    SOM_ATECH_COUNT
};

typedef struct {
    uint8_t from;          /* weapon of the swing that opened the window */
    uint8_t need;          /* every one of these events */
    uint8_t input;         /* SOM_AIN_* */
    uint8_t dir;           /* SOM_ADIR_* (ANY: whatever is held) */
    uint8_t weapon,level,variant;   /* the move played (a SomBladeMove) */
    uint8_t hop;           /* 1: the class's dodge away first */
    uint8_t pursue;        /* 1: walk to the target first (swept collision) */
    uint8_t weakest;       /* 1: face the struck monster with the least HP */
    uint8_t bonus_pct;     /* extra damage on the technique's first hit */
    uint8_t technique;     /* SOM_ATECH_* */
    const char *name;
} SomArsenalLink;

/* Most specific first: the first match wins. */
static const SomArsenalLink som_arsenal_links[]={
    /* Wave D, spec 15: a timed parry's answers. The rapier's riposte is a
     * quick precise cut, the sword counter a thrust the way pressed, the
     * axe reversal a heavy blow. */
    {SOM_ARSENAL_ANY_WEAPON,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_NONE,  1,0,1,0,0,0,80,SOM_ATECH_RIPOSTE,"Riposte"},
    {SOM_ARSENAL_ANY_WEAPON,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_ANY,   1,2,0,0,0,0,60,SOM_ATECH_SWORD_COUNTER,"Sword Counter"},
    {SOM_ARSENAL_ANY_WEAPON,SOM_AEV_PARRY,SOM_AIN_Y,SOM_ADIR_ANY,   2,3,0,0,0,0,90,SOM_ATECH_AXE_REVERSAL,"Axe Reversal"},
    /* C: Duelist's Reversal - the rapier's riposte, or the slower axe. */
    {SOM_ARSENAL_ANY_WEAPON,SOM_AEV_GUARD,SOM_AIN_B,SOM_ADIR_ANY, 1,4,0,0,0,0,50,SOM_ATECH_REVERSAL,"Duelist's Reversal"},
    {SOM_ARSENAL_ANY_WEAPON,SOM_AEV_GUARD,SOM_AIN_Y,SOM_ADIR_ANY, 2,3,0,0,0,0,70,SOM_ATECH_REVERSAL,"Reversal Hammer"},
    /* E: Falling Steel - break off from a landed axe blow. */
    {2,SOM_AEV_HIT,SOM_AIN_B,SOM_ADIR_AWAY,                       1,2,0,1,0,0, 0,SOM_ATECH_FALLING_STEEL,"Falling Steel"},
    /* D: Breaker's Pursuit - run the thrown foe down (no teleport). */
    {2,SOM_AEV_KNOCKBACK,SOM_AIN_B,SOM_ADIR_ANY,                  1,4,0,0,1,0,25,SOM_ATECH_PURSUIT,"Breaker's Pursuit"},
    /* F: Iron Needle - the axe scattered a crowd: pick off the weakest. */
    {2,SOM_AEV_MULTI,SOM_AIN_B,SOM_ADIR_ANY,                      1,4,0,0,0,1,30,SOM_ATECH_IRON_NEEDLE,"Iron Needle"},
    /* B: Shatter and Pierce - the axe broke its stance. */
    {2,SOM_AEV_STAGGER,SOM_AIN_B,SOM_ADIR_ANY,                    1,4,0,0,0,0,40,SOM_ATECH_SHATTER_PIERCE,"Shatter and Pierce"},
    {2,SOM_AEV_HIT,SOM_AIN_B,SOM_ADIR_ANY,                        1,0,1,0,0,0,15,SOM_ATECH_FOLLOW,"Pierce"},
    /* A: Needle and Hammer - the rapier opened it, the axe drives it home. */
    {1,SOM_AEV_HIT,SOM_AIN_Y,SOM_ADIR_ANY,                        2,1,0,0,0,0,25,SOM_ATECH_NEEDLE_HAMMER,"Needle and Hammer"},
};
#define SOM_ARSENAL_LINKS (sizeof(som_arsenal_links)/sizeof(som_arsenal_links[0]))

/* The link a press takes, or NULL (an ordinary swing). from: the weapon of
 * the swing that opened the window; events: what it did. */
static inline const SomArsenalLink *som_arsenal_next(unsigned from,unsigned events,unsigned input,unsigned dir){
    if(events&SOM_AEV_WHIFF)return NULL;
    for(size_t i=0;i<SOM_ARSENAL_LINKS;i++){
        const SomArsenalLink *l=&som_arsenal_links[i];
        if(l->from!=SOM_ARSENAL_ANY_WEAPON&&l->from!=from)continue;
        if((events&l->need)!=l->need||l->input!=input)continue;
        if(l->dir!=SOM_ADIR_ANY&&l->dir!=dir)continue;
        return l;
    }
    return NULL;
}
/* Footwork's moves (som_fencing.h): played through the same queue as a
 * link, never chosen by events. Sword power levels play for long (measured
 * 2026-12-06 on the Turbo ROM: level 1 ~50 frames, 2 ~65, 3 ~80, 4 ~120),
 * so the thrusts are level 1 and the Stop Thrust the quick level-0 cut. The Fleche's lunge is the Pursuit walk
 * (swept collision, stops at a foe just ahead). */
static const SomArsenalLink som_footwork_links[]={
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,1,0,0,1,0,40,SOM_ATECH_FLECHE,"Fleche"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,1,0,0,0,0,20,SOM_ATECH_RETREAT_THRUST,"Retreating Thrust"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,1,0,0,0,0,30,SOM_ATECH_ADVANCE_THRUST,"Advance Thrust"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,0,1,0,0,0,25,SOM_ATECH_STOP_THRUST,"Stop Thrust"},
};
/* Arsenal Mastery (spec 16, the Swordsman's ultimate: BERSERK's finisher):
 * five strikes on one target, through the same queue. */
static const SomArsenalLink som_mastery_links[]={
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,1,0,0,1,0, 50,SOM_ATECH_MASTERY,"Mastery: Needle"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,0,1,0,0,0, 40,SOM_ATECH_MASTERY,"Mastery: Flurry"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_Y,SOM_ADIR_ANY, 2,1,0,0,0,0, 50,SOM_ATECH_MASTERY,"Mastery: Turn of Steel"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_Y,SOM_ADIR_ANY, 2,2,0,0,0,0, 90,SOM_ATECH_MASTERY,"Mastery: Cleave"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY, 1,2,0,0,0,0,140,SOM_ATECH_MASTERY,"Mastery: Last Light"},
};
#define SOM_MASTERY_STEPS (sizeof(som_mastery_links)/sizeof(som_mastery_links[0]))
enum {SOM_FW_FLECHE,SOM_FW_RETREAT_THRUST,SOM_FW_ADVANCE_THRUST,SOM_FW_STOP_THRUST};
/* A missed heavy blow keeps its recovery. */
static inline int som_arsenal_commits(unsigned from,unsigned events){
    return from==2u&&(events&SOM_AEV_WHIFF)&&!(events&SOM_AEV_GUARD);
}
/* A missed Fleche commits too (the lunge's risk). */
static inline int som_arsenal_commits_after(unsigned from,unsigned events,unsigned technique){
    return som_arsenal_commits(from,events)||
           (technique==SOM_ATECH_FLECHE&&(events&SOM_AEV_WHIFF)&&!(events&SOM_AEV_GUARD));
}
/* The press the window waits for, for the HUD ("" none). */
static inline const char *som_arsenal_hint(unsigned from,unsigned events,unsigned *input){
    const SomArsenalLink *l;
    if(events&SOM_AEV_PARRY){            /* the riposte is the parry's first answer */
        l=som_arsenal_next(from,events,SOM_AIN_B,SOM_ADIR_NONE);
        if(l){*input=SOM_AIN_B;return l->name;}
    }
    l=som_arsenal_next(from,events,SOM_AIN_Y,SOM_ADIR_ANY);
    if(l){*input=SOM_AIN_Y;return l->name;}
    l=som_arsenal_next(from,events,SOM_AIN_B,SOM_ADIR_ANY);
    if(l){*input=SOM_AIN_B;return l->name;}
    return "";
}
#endif
