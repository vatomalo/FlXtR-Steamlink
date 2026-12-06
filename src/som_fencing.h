/* The Swordsman's fencing (Phase F-I Wave D, spec sections 14 and 15).
 * Controls (player's choice 2026-12-06, "R2 stance"):
 *   R2 tap            parry: a short startup, an active window, a recovery
 *   R2 hold           the ordinary guard (unchanged)
 *   after a parry     B rapier riposte, direction+B sword counter,
 *                     Y axe reversal (som_twin_arsenal.h, SOM_AEV_PARRY)
 *
 * A parry is its own timed technique, not the held guard: only a NEW R2
 * press opens one, and a blow is caught only inside its active window.
 * While it is open the game's own block pose plays (R reaches the game):
 * under that pose a blow's resolution waits ~4 frames after it connects,
 * which is when the parry takes it back cleanly; without the pose the game
 * resolves the blow (HP, hurt reaction) the frame it connects. The pose is
 * an animation of ~15 frames from the press (hero +0x11 = 0x11, three
 * 5-frame cels, measured 2026-12-06) that the proxy does not cut short, so
 * a whiffed tap still blocks for ~5 frames of its recovery; the rest of
 * the recovery (~11 frames) is unguarded.
 * The window ends with nothing caught:
 *   R2 already let go (a tap)  a whiff: the guard stays down for
 *                              SOM_PARRY_RECOVERY frames, a new press too
 *   R2 still held              it becomes the ordinary guard
 * Either way it counts as a miss: misses in a row lock the parry out for a
 * while (press, hold, let go, press again cannot fish for parries).
 *
 * Pure: state and rules, no I/O. Frame numbers are the caller's. */
#ifndef FLXTR_SOM_FENCING_H
#define FLXTR_SOM_FENCING_H
#include <stdint.h>
#include <stdlib.h>

#define SOM_PARRY_STARTUP 2u          /* frames before it catches anything */
#define SOM_PARRY_ACTIVE 8u           /* the window that catches a blow */
#define SOM_PARRY_RECOVERY 16u        /* a whiff: guard down this long */
#define SOM_PARRY_STREAK_GAP 120u     /* whiffs closer than this count as a row */
#define SOM_PARRY_STREAK 3u           /* this many whiffs in a row ... */
#define SOM_PARRY_LOCKOUT 60u         /* ... lock the parry out this long */
#define SOM_PARRY_AFTER 10u           /* after a catch: no new parry for this long */

enum {
    SOM_PARRY_IDLE,
    SOM_PARRY_STARTUP_PHASE,
    SOM_PARRY_ACTIVE_PHASE,
    SOM_PARRY_RECOVERY_PHASE,          /* a whiff: guard down */
    SOM_PARRY_LOCKED_PHASE             /* too many whiffs: presses are a plain guard */
};

/* Why a press opened no parry. */
enum {
    SOM_PARRY_OK,
    SOM_PARRY_NO_RECOVERING,           /* the last whiff's recovery */
    SOM_PARRY_NO_LOCKED,               /* whiffs in a row */
    SOM_PARRY_NO_BUSY,                 /* swinging, hurt, dodging: not from an attack's recovery */
    SOM_PARRY_NO_AGAIN                 /* a parry is already open */
};

/* What hit him. Only blows that touch him can be parried. */
enum {
    SOM_PARRY_HIT_MELEE,               /* a monster's own blow (its hit mask bit) */
    SOM_PARRY_HIT_PROJECTILE,          /* a thrown or shot object that touched him */
    SOM_PARRY_HIT_SPELL,               /* magic: no blade stops it */
    SOM_PARRY_HIT_HEAVY                /* a guard-breaking blow (a general's palm) */
};

typedef struct {
    uint8_t open;                      /* a parry is in startup or active */
    uint8_t whiffs;                    /* in the current row */
    uint32_t start;                    /* the press */
    uint32_t guard_down_until;         /* a whiff's recovery */
    uint32_t locked_until;
    uint32_t last_whiff;
    uint32_t next_ok;                  /* after a catch */
    uint32_t caught,whiffed;           /* counts, for the debug line */
} SomParry;

static inline unsigned som_parry_phase(const SomParry *p,uint32_t now){
    if(p->open){
        const uint32_t age=now-p->start;
        if(age<SOM_PARRY_STARTUP)return SOM_PARRY_STARTUP_PHASE;
        if(age<SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE)return SOM_PARRY_ACTIVE_PHASE;
    }
    if(now<p->guard_down_until)return SOM_PARRY_RECOVERY_PHASE;
    if(now<p->locked_until)return SOM_PARRY_LOCKED_PHASE;
    return SOM_PARRY_IDLE;
}
/* The guard a held R2 would give is down (a whiff's recovery). */
static inline int som_parry_guard_down(const SomParry *p,uint32_t now){
    return now<p->guard_down_until;
}
/* A new R2 press. busy: the hero is in an attack, hurt or dodging. */
static inline unsigned som_parry_press(SomParry *p,uint32_t now,int busy){
    if(p->open&&now-p->start<SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE)return SOM_PARRY_NO_AGAIN;
    if(now<p->guard_down_until)return SOM_PARRY_NO_RECOVERING;
    if(now<p->locked_until)return SOM_PARRY_NO_LOCKED;
    if(now<p->next_ok)return SOM_PARRY_NO_AGAIN;
    if(busy)return SOM_PARRY_NO_BUSY;
    p->open=1;p->start=now;
    return SOM_PARRY_OK;
}
/* Once per frame. held: R2 is still down. Returns SOM_PARRY_TICK_WHIFF
 * when the active window just ended with nothing caught and R2 let go (the
 * guard drops), SOM_PARRY_TICK_GUARD when it ended with R2 held (the
 * ordinary guard from now on), else 0. Both count toward a lockout. */
#define SOM_PARRY_TICK_WHIFF 1
#define SOM_PARRY_TICK_GUARD 2
static inline int som_parry_tick(SomParry *p,uint32_t now,int held){
    if(!p->open||now-p->start<SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE)return 0;
    p->open=0;
    p->whiffed++;
    if(p->whiffs&&now-p->last_whiff>SOM_PARRY_STREAK_GAP)p->whiffs=0;
    p->whiffs++;p->last_whiff=now;
    if(!held)p->guard_down_until=now+SOM_PARRY_RECOVERY;
    if(p->whiffs>=SOM_PARRY_STREAK){
        p->locked_until=(held?now:p->guard_down_until)+SOM_PARRY_LOCKOUT;
        p->whiffs=0;
    }
    return held?SOM_PARRY_TICK_GUARD:SOM_PARRY_TICK_WHIFF;
}
/* The game's own block is withheld: a whiff's recovery runs (R2 held
 * or pressed again does not raise it). */
static inline int som_parry_native_off(const SomParry *p,uint32_t now){
    return som_parry_phase(p,now)==SOM_PARRY_RECOVERY_PHASE;
}
/* Can this blow be caught now? kind: SOM_PARRY_HIT_*; (fx,fy) the hero's
 * facing, (dx,dy) from him to the attacker: it must come from in front
 * (directional validation; a blow from behind or the side is not seen). */
static inline int som_parry_front(int fx,int fy,int dx,int dy){
    const int along=dx*fx+dy*fy,across=abs(dx*fy-dy*fx);
    return along>0&&across<=2*along+4;
}
static inline int som_parry_can_catch(const SomParry *p,uint32_t now,unsigned kind,
                                      int fx,int fy,int dx,int dy){
    if(som_parry_phase(p,now)!=SOM_PARRY_ACTIVE_PHASE)return 0;
    if(kind!=SOM_PARRY_HIT_MELEE&&kind!=SOM_PARRY_HIT_PROJECTILE)return 0;
    return som_parry_front(fx,fy,dx,dy);
}
/* The blow was caught: the window closes, the row of whiffs is forgiven. */
static inline void som_parry_caught(SomParry *p,uint32_t now){
    p->open=0;p->whiffs=0;p->caught++;
    p->next_ok=now+SOM_PARRY_AFTER;
}
static inline void som_parry_reset(SomParry *p){
    const uint32_t c=p->caught,w=p->whiffed;
    p->open=0;p->whiffs=0;p->guard_down_until=p->locked_until=p->next_ok=0;
    p->caught=c;p->whiffed=w;
}
static inline const char *som_parry_refusal(unsigned why){
    switch(why){
    case SOM_PARRY_NO_RECOVERING: return "recovering from a missed parry";
    case SOM_PARRY_NO_LOCKED: return "too many missed parries";
    case SOM_PARRY_NO_BUSY: return "busy (attack, hurt or dodge)";
    case SOM_PARRY_NO_AGAIN: return "a parry is already open";
    default: return "ok";
    }
}

/* ---- Footwork (spec 14): R2 held + a D-pad tap ----------------------------
 * The direction pressed is classified against the stance's forward: his
 * facing without a lock (absolute input: the step goes exactly the way
 * pressed and never turns him), the locked target with L1.
 *   toward         Advance: a short deliberate step; B after it is the
 *                  Advance Thrust (the precision follow-up)
 *   away           Retreat: a short step back; B after it is the Stop
 *                  Thrust (the defensive thrust)
 *   sideways       Passing step: changes the angle of engagement
 *   away again     Disengage: a second back tap while retreating turns it
 *                  into a longer withdrawal, the facing kept
 *   any, mid-step  Pivot (no lock): the facing turns to the tap, no move;
 *                  only inside a step or its recovery
 * R2 held + B: toward = Fleche (a committed lunge, swept collision, then a
 * thrust; a miss commits him), away = Retreating Thrust (a step back, then
 * a thrust). */
enum {SOM_FREL_NONE,SOM_FREL_TOWARD,SOM_FREL_AWAY,SOM_FREL_SIDE};
enum {SOM_STEP_NONE,SOM_STEP_ADVANCE,SOM_STEP_RETREAT,SOM_STEP_PASS,SOM_STEP_DISENGAGE,SOM_STEP_PIVOT,
      SOM_STEP_KINDS};
typedef struct {
    uint8_t speed;        /* px per frame on each pressed axis */
    uint8_t frames;       /* moving frames */
    uint8_t recovery;     /* after it: no new step (a pivot is allowed) */
    const char *name;
} SomStepSpec;
static const SomStepSpec som_steps[SOM_STEP_KINDS]={
    {0,0,0,""},
    {3,7,6,"Advance"},
    {3,6,6,"Retreat"},
    {3,6,6,"Passing step"},
    {4,8,8,"Disengage"},
    {0,0,4,"Pivot"},
};
#define SOM_STEP_FOLLOW 18u        /* B within this after a step: its follow-up */
#define SOM_DISENGAGE_GAP 14u      /* a second back tap this soon after a retreat */

/* The pressed direction (px,py in -1..1) against forward (fx,fy). */
static inline unsigned som_fence_rel(int px,int py,int fx,int fy){
    if(!px&&!py)return SOM_FREL_NONE;
    const int along=px*fx+py*fy;
    return along>0?SOM_FREL_TOWARD:along<0?SOM_FREL_AWAY:SOM_FREL_SIDE;
}
/* What an R2 + direction tap does. in_step: a step moves or recovers;
 * stepping: its kind; since: frames since it began; locked: L1 held. */
static inline unsigned som_step_pick(unsigned rel,int in_step,unsigned stepping,uint32_t since,int locked){
    if(rel==SOM_FREL_NONE)return SOM_STEP_NONE;
    if(in_step){
        if(rel==SOM_FREL_AWAY&&stepping==SOM_STEP_RETREAT&&since<=SOM_DISENGAGE_GAP)return SOM_STEP_DISENGAGE;
        return locked?SOM_STEP_NONE:SOM_STEP_PIVOT;     /* a lock keeps him on the target */
    }
    return rel==SOM_FREL_TOWARD?SOM_STEP_ADVANCE:rel==SOM_FREL_AWAY?SOM_STEP_RETREAT:SOM_STEP_PASS;
}
#endif
