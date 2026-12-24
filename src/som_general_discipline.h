#ifndef FLXTR_SOM_GENERAL_DISCIPLINE_H
#define FLXTR_SOM_GENERAL_DISCIPLINE_H
/* General disciplines (Steel and Shadow II, Wave D / sections 10-11): an
 * elected general's class makes it fight differently, with abilities built
 * from shared enemy-side primitives, never hero-only code.
 *
 * Primitives (the proxy applies them with what is measured on the Turbo
 * ROM, som_enemy_tactics.h): steer the native hop (velocity, only while the
 * game moves the monster), hold ground, hold the swing (gauge raised, never
 * lowered), and three things the proxy owns outright:
 *   - TELEGRAPH: a visible cue over the general before a committed action
 *     (readability, section 10); every strike below is telegraphed.
 *   - GUARD: a bounded stance facing ONE direction chosen when it starts
 *     (directional commitment). A hit while only heroes in front of it are
 *     attacking is mostly absorbed (SOM_GD_BLOCK_PCT); a hero attacking from
 *     its side or back, or a hit nobody in front threw (magic, a companion
 *     elsewhere), breaks it and leaves an opening.
 *   - STRIKE: the general's own blow on a hero, after its telegraph, only if
 *     the hero is still within reach then (the proxy also honours the hero's
 *     evade and guard): stepping out of the cue avoids it.
 *
 * Classes (som_ecology.h SOM_GCLASS_*):
 *   Knight: guard, counter (a block opens a telegraphed riposte), defensive
 *     positioning between the heroes and a ranged subordinate (ward).
 *   Monk: interception (it reads a hero's swing as it starts; a hit inside
 *     that short window is fully absorbed and answered by a quick
 *     telegraphed riposte), a heavy palm strike that a guard does not
 *     soften (long telegraph), close-range pressure (it presses in on the
 *     nearest hero and never holds its swing).
 *   Shadow (Ninja): evasive movement (a swing starting close: a dash aside,
 *     a hit landing in it misses), ambush (a hero turned away or busy
 *     attacking: it dashes behind them, "!! BEHIND", strikes), hit-and-run
 *     (it dashes off after the strike), compatible projectiles (it lurks
 *     at range and lets the native throw go only when lined up: Dark Ninja
 *     0x48 is SOM_SP_PROJ). No deception: none verified for monsters.
 *   Hunter: target isolation (it marks the hero farthest from the others and
 *     steers its hops at that one, not the nearest), hit-and-run (after its
 *     own blow, or a hero swinging at it up close, it withdraws with its
 *     swing held), repositioning. No projectile is invented: a species
 *     without one keeps its native attack.
 *
 * Pure: the caller fills a SomGdView each frame and applies SomGdAct. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SOM_GD_GUARD_REACH 56     /* px: a hero this close makes a Knight guard */
#define SOM_GD_GUARD_FRAMES 90ul
#define SOM_GD_BLOCK_PCT 75u      /* % of a front melee hit absorbed */
#define SOM_GD_COUNTER_CUE 14ul   /* telegraph before the riposte */
#define SOM_GD_STRIKE_REACH 36    /* px: the strike lands only this close */
#define SOM_GD_COOLDOWN 150ul     /* after a guard, a counter or a break */
#define SOM_GD_WARD_RANGE 96      /* px: a hero this near the ward: protect it */
#define SOM_GD_ATTACK_WINDOW 30ul /* frames after a hero's attack pose its hit may land (arrows fly) */
#define SOM_GD_WARD_GAP 20        /* px: stand this far from the ward, toward the hero */

#define SOM_GD_WITHDRAW_FRAMES 36ul /* Hunter: backing off after its blow or a close swing */
#define SOM_GD_WITHDRAW_COOL 30ul
#define SOM_GD_THREAT_REACH 40    /* px: a hero swinging this close makes a Hunter withdraw */
#define SOM_GD_STALK_GAP 24       /* px: a Hunter stops closing on its mark here (the native lunge) */
#define SOM_GD_MARK_STICK 24      /* px: a new mark must be this much more isolated than the old */

#define SOM_GD_READ_REACH 40      /* px: a Monk reads a swing that starts this close */
#define SOM_GD_READ_FRAMES 28ul   /* its interception window (a bow hit lands ~20 frames after the pose) */
#define SOM_GD_READ_COOL 70ul
#define SOM_GD_RIPOSTE_CUE 6ul
#define SOM_GD_PALM_CUE 22ul      /* the heavy blow's long telegraph */
#define SOM_GD_PALM_REACH 28      /* px: it winds up this close, lands this close */
#define SOM_GD_PALM_EVERY 240ul
#define SOM_GD_PRESS_GAP 18       /* px: a Monk presses in to this */

enum {SOM_GD_HIT_NONE,SOM_GD_HIT_WEAPON,SOM_GD_HIT_PROXY,SOM_GD_HIT_MAGIC,SOM_GD_HIT_UNKNOWN,SOM_GD_HIT_MIXED};
#define SOM_GD_DASH_SPEED 3       /* px per frame */
#define SOM_GD_EVADE_REACH 48
#define SOM_GD_EVADE_FRAMES 8ul
#define SOM_GD_EVADE_COOL 60ul
#define SOM_GD_LURK_MIN 56
#define SOM_GD_LURK_MAX 100
#define SOM_GD_LINE 12            /* px off a row/column: a throw can fly */
#define SOM_GD_AMBUSH_RANGE 110
#define SOM_GD_BEHIND 18          /* px behind the hero's back */
#define SOM_GD_AMBUSH_DASH 36ul   /* frames to get there */
#define SOM_GD_AMBUSH_CUE 8ul
#define SOM_GD_AMBUSH_REACH 30
#define SOM_GD_AMBUSH_COOL 200ul
#define SOM_GD_VANISH_FRAMES 16ul /* the dash away after the strike */

/* Shaman (Phase F-I Wave E, spec 12): a support general. It heals a hurt
 * member of its own camp and wards the members around it, each after a
 * visible chant that a blow on it breaks; it keeps out of melee and falls
 * back when its band is gone. Both effects are bounded (cooldowns, a heal
 * budget per election), owned by it, and never touch a dead actor. */
#define SOM_GD_SHAMAN_NEAR 44     /* px: closer than this, it steps away */
#define SOM_GD_SHAMAN_FAR 112     /* px: farther than this, it comes back into support range */
#define SOM_GD_ALONE_RUN 96       /* px: with no band left, it falls back from a hero this close */
#define SOM_GD_HEAL_PCT 60        /* a member under this % of its HP */
#define SOM_GD_HEAL_RANGE 112
#define SOM_GD_HEAL_CHANT 45ul    /* the telegraph: frames of chanting before the heal */
#define SOM_GD_HEAL_SHARE 30      /* % of the member's max HP, at most what it lost */
#define SOM_GD_HEAL_COOL 240ul
#define SOM_GD_HEAL_BUDGET 3u     /* heals per election */
#define SOM_GD_CHANT_BROKEN_COOL 120ul
#define SOM_GD_WARD_CHANT 30ul
#define SOM_GD_WARD_FRAMES 300ul  /* a ward lasts */
#define SOM_GD_WARD_COOL 720ul
#define SOM_GD_SHAMAN_WARD_REACH 80 /* members this close to it are warded */
#define SOM_GD_WARD_PCT 25        /* a warded member takes this % less */
#define SOM_GD_WARD_ENGAGED 48    /* a member with a hero this close is in the fight */
enum {SOM_GD_CHANT_HEAL,SOM_GD_CHANT_WARD};

/* Mentalist (Phase F-I Wave E, spec 13): telekinesis on the world's own
 * objects (som_world_objects.h). It identifies a throwable object near it,
 * telegraphs (the object shakes, TELEKINESIS over it), lifts it, and hurls
 * the same object at a hero, who can step out of its line or strike the
 * Mentalist to break its focus (the object drops where it is). A hero who
 * comes close gets the nearest object pushed at them; an object out of
 * reach is pulled in first. The object's owner is the caster's record in
 * the proxy, never the heroes' holder fields. */
#define SOM_GD_TK_REACH 120       /* px: an object this close to it can be lifted */
#define SOM_GD_TK_FAR 200         /* px: farther ones (up to this) are pulled in first */
#define SOM_GD_TK_PULL_STOP 32    /* px: a pull stops this close to it */
#define SOM_GD_TK_PULL_FRAMES 60ul
#define SOM_GD_TK_FOCUS 30ul      /* the telegraph */
#define SOM_GD_TK_LIFT 16ul
#define SOM_GD_TK_COOL 240ul
#define SOM_GD_TK_DROP_COOL 150ul
#define SOM_GD_TK_HERO_MAX 160    /* px: it throws at heroes this close */
#define SOM_GD_TK_PUSH_NEAR 40    /* px: a hero this close: a push */
#define SOM_GD_TK_PUSH_REACH 40   /* px: an object this close to it can be pushed */
#define SOM_GD_TK_PUSH_COOL 300ul
#define SOM_GD_TK_OBJECTS 4
enum {SOM_GD_TK_NONE,SOM_GD_TK_FOCUS_OP,SOM_GD_TK_LIFT_OP,SOM_GD_TK_THROW,SOM_GD_TK_PUSH,SOM_GD_TK_PULL,
      SOM_GD_TK_DROP};

enum {SOM_GD_IDLE,SOM_GD_GUARD,SOM_GD_CUE,SOM_GD_PROTECT,SOM_GD_STALK,SOM_GD_WITHDRAW,SOM_GD_READ,SOM_GD_PRESS,
      SOM_GD_LURK,SOM_GD_EVADE,SOM_GD_AMBUSH,SOM_GD_CHANT,SOM_GD_FOCUS,SOM_GD_LIFT,SOM_GD_PULL,SOM_GD_STAGES};
static const char *const som_gd_stage_names[SOM_GD_STAGES]={"idle","guard","cue","protect","stalk","withdraw",
    "read","press","lurk","evade","ambush","chant","focus","lift","pull"};
enum {SOM_GD_TELL_NONE,SOM_GD_TELL_GUARD,SOM_GD_TELL_CUE,SOM_GD_TELL_HUNT,SOM_GD_TELL_READ,SOM_GD_TELL_PALM,
      SOM_GD_TELL_ADVANCE,SOM_GD_TELL_BEHIND,SOM_GD_TELL_HEAL,SOM_GD_TELL_WARD,SOM_GD_TELL_TK};
enum {SOM_GD_STRIKE_COUNTER,SOM_GD_STRIKE_RIPOSTE,SOM_GD_STRIKE_PALM,SOM_GD_STRIKE_AMBUSH};

typedef struct {
    uint8_t stage;
    int8_t gx,gy;                  /* guard direction (4-way) */
    uint8_t target;                /* hero of the cue */
    unsigned long until,cool_until;
    unsigned hp;                   /* effective HP last frame (HP - queued damage) */
    unsigned blocked,broken,struck,missed;
    uint8_t was_busy,mark;         /* Hunter: its own attack last frame; marked hero (0xFF none) */
    unsigned withdrawn,marks;
    uint8_t kind;                  /* SOM_GD_STRIKE_* of the cue */
    unsigned long next_palm;
    unsigned intercepted,palms;
    int8_t dx,dy;                  /* Shadow: dash direction */
    int bx,by;                     /* ambush: the spot behind the hero */
    unsigned evaded,ambushes;
    unsigned heals,wards,chants_broken;   /* Shaman */
    uint8_t heal_capped;                  /* heals limited by its camp's provisions (Wave F): */
    unsigned heal_cap;                    /* ...this many (each heal uses one supply up) */
    unsigned long ward_cool_until,run_logged_until;
    uint32_t tk_obj;                      /* Mentalist: the object it works on (world object id) */
    uint32_t tk_skip;                     /* ...one it could not pull (blocked): not chosen again */
    int tk_sx,tk_sy;                      /* where a pull began */
    unsigned throws,pushes,pulls,drops;
    unsigned long push_cool_until;
} SomGdLive;

typedef struct {
    int mx,my;                     /* the general */
    int hero;                      /* nearest valid hero on its layer, -1 none */
    int hx,hy,d;                   /* its position, Manhattan distance */
    int hero_attacking;            /* in an attack pose now or within the last SOM_GD_ATTACK_WINDOW */
    int present[3],ax[3],ay[3];    /* every hero on its layer (alive) and where */
    int chanting;                  /* the general is in the middle of a chant (a hit breaks it) */
    int caster[3];                 /* ...who fights with spells (a target for the throwers) */
    int attacker[3];               /* ...in an attack pose within SOM_GD_ATTACK_WINDOW */
    int starting[3];               /* ...whose attack pose began this frame */
    int fx[3],fy[3];               /* ...facing (4-way unit vector) */
    unsigned hp;                   /* effective HP now */
    int busy;                      /* the general is in its own attack (+0x1C 0x20/0x80) */
    int ward,wx,wy;                /* a ranged subordinate to protect */
    /* The blow it took this frame, from the shared combat events
     * (som_combat_events.h): who (-1 nobody known) and what. */
    int hit_by;
    int hit_kind;                  /* SOM_GD_HIT_* */
    int reach_ok[3];               /* hero h stands on its layer with open ground between them:
                                    * a strike can reach (no strike through walls, 8.2) */
    /* Its own camp's members by monster slot (Shaman support): alive, on
     * its layer, near; HP now (effective) and max. */
    int ally_ok[3],ally_x[3],ally_y[3];
    unsigned ally_hp[3],ally_max[3];
    /* Mentalist: throwable objects on the ground on its map and floor within
     * SOM_GD_TK_FAR, nearest first; and its current object (tk_obj) is
     * still its to move (on the map, whole, not in a hero's hands), where. */
    int tk_n;
    uint32_t tk_id[SOM_GD_TK_OBJECTS];
    int tk_x[SOM_GD_TK_OBJECTS],tk_y[SOM_GD_TK_OBJECTS];
    int tk_ok,tk_cx,tk_cy;
} SomGdView;

typedef struct {
    int sx,sy;                     /* steer the native hop */
    int walk;                      /* no native hop to steer: walk (sx,sy) 1 px, open ground only
                                    * (1 = when free, 2 = also out of a hurt pose: a withdrawal) */
    int dash;                      /* a dash: SOM_GD_DASH_SPEED px a frame along (sx,sy), the
                                    * native hop stopped, open ground only */
    int brace;                     /* planted: a blow it blocked does not knock it back (the
                                    * caller pins it where the brace began) */
    int hold_ground;
    unsigned hold;                 /* hold the swing this many frames */
    unsigned refund;               /* HP of this frame's hit given back (a block) */
    int strike;                    /* 1: the strike lands on hero `strike_hero` now */
    unsigned strike_hero;
    int heavy;                     /* the strike ignores the hero's guard (a Monk's palm) */
    int kind;                      /* SOM_GD_STRIKE_* */
    int tell;                      /* SOM_GD_TELL_*: the cue drawn this frame */
    int heal;                      /* Shaman: heal member `heal_slot` by `heal_amount` now */
    unsigned heal_slot,heal_amount;
    unsigned ward_mask;            /* Shaman: ward these member slots now (bit = slot) */
    int tk_op;                     /* Mentalist: SOM_GD_TK_* on object tk_obj this frame */
    uint32_t tk_obj;
    int tk_tx,tk_ty;               /* a throw or push: aimed at this point (the hero's feet) */
    unsigned tk_hero;
    const char *event;             /* something happened (for the log), else NULL */
} SomGdAct;

static inline void som_gd_clear(SomGdLive *g){memset(g,0,sizeof(*g));g->mark=0xFFu;}
/* Heals allowed to a Shaman this election: SOM_GD_HEAL_BUDGET, or fewer
 * when its camp's provisions run short (an arena stand-in has no camp: full). */
static inline unsigned som_gd_heal_budget(const SomGdLive *g){
    return g->heal_capped&&g->heal_cap<SOM_GD_HEAL_BUDGET?g->heal_cap:SOM_GD_HEAL_BUDGET;
}
static inline int som_gd_sign(int v){return v>0?1:v<0?-1:0;}
/* (hx,hy) is in front of a guard at (mx,my) facing (gx,gy): within the
 * quarter that direction faces. */
static inline int som_gd_front(int gx,int gy,int mx,int my,int hx,int hy){
    const int dx=hx-mx,dy=hy-my;
    const int along=dx*gx+dy*gy,across=abs(dx*gy-dy*gx);
    return along>0&&along>=across;
}
static inline unsigned som_gd_absorb(unsigned lost){
    unsigned r=lost*SOM_GD_BLOCK_PCT/100u;
    if(!r&&lost)r=1u;
    return r;
}

static inline void som_gd_knight(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    const unsigned lost=g->hp>v->hp?g->hp-v->hp:0u;
    g->hp=v->hp;
    switch(g->stage){
    case SOM_GD_GUARD:
        a->hold_ground=1;a->brace=1;a->hold=20u;a->tell=SOM_GD_TELL_GUARD;
        if(lost){
            /* who struck it, as the game recorded it (or the proxy's own
             * damage with its owner): a blow from the quarter it faces is
             * absorbed and answered; anything else breaks the guard. Magic
             * and blows of unknown origin are never absorbed (8.1). */
            const int h=v->hit_by;
            const int known=(v->hit_kind==SOM_GD_HIT_WEAPON||v->hit_kind==SOM_GD_HIT_PROXY)&&h>=0&&h<3&&v->present[h];
            if(known&&som_gd_front(g->gx,g->gy,v->mx,v->my,v->ax[h],v->ay[h])){
                a->refund=som_gd_absorb(lost);g->hp+=a->refund;g->blocked++;
                g->stage=SOM_GD_CUE;g->target=(uint8_t)h;g->until=frame+SOM_GD_COUNTER_CUE;
                a->tell=SOM_GD_TELL_CUE;a->event="blocks; counter coming";
            }else{
                g->broken++;g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN;
                a->hold_ground=0;a->brace=0;a->hold=0;a->tell=SOM_GD_TELL_NONE;   /* knocked about: open */
                a->event=known?"guard broken (side or rear)":
                         v->hit_kind==SOM_GD_HIT_MAGIC?"guard broken (magic)":
                         v->hit_kind==SOM_GD_HIT_MIXED?"guard broken (several blows)":"guard broken (unseen hit)";
            }
        }else if(frame>=g->until){
            g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN/2u;a->event="lowers its guard";
        }
        return;
    case SOM_GD_CUE:
        a->hold_ground=1;a->brace=1;a->hold=20u;a->tell=SOM_GD_TELL_CUE;
        if(frame<g->until)return;
        a->brace=0;
        g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN;
        if(g->target<3u&&abs(v->ax[g->target]-v->mx)+abs(v->ay[g->target]-v->my)<=SOM_GD_STRIKE_REACH&&v->present[g->target]&&
           v->reach_ok[g->target]){
            a->strike=1;a->strike_hero=g->target;g->struck++;a->event="counter strikes";
        }else{g->missed++;a->event=g->target<3u&&v->present[g->target]&&!v->reach_ok[g->target]?
                                    "counter misses (blocked)":"counter misses (out of reach)";}
        return;
    case SOM_GD_PROTECT:
    case SOM_GD_IDLE:default:
        break;
    }
    if(v->busy||v->hero<0)return;
    if(frame>=g->cool_until&&v->d<=SOM_GD_GUARD_REACH){
        const int dx=v->hx-v->mx,dy=v->hy-v->my;
        if(abs(dx)>=abs(dy)){g->gx=(int8_t)som_gd_sign(dx);g->gy=0;}else{g->gx=0;g->gy=(int8_t)som_gd_sign(dy);}
        if(!g->gx&&!g->gy)g->gx=1;
        g->stage=SOM_GD_GUARD;g->until=frame+SOM_GD_GUARD_FRAMES;
        a->hold_ground=1;a->brace=1;a->hold=20u;a->tell=SOM_GD_TELL_GUARD;a->event="raises its guard";
        return;
    }
    if(v->ward){
        const int wd=abs(v->hx-v->wx)+abs(v->hy-v->wy);
        if(wd<=SOM_GD_WARD_RANGE){
            /* between them: the ward's spot, a step toward the hero */
            const int px=v->wx+som_gd_sign(v->hx-v->wx)*SOM_GD_WARD_GAP;
            const int py=v->wy+som_gd_sign(v->hy-v->wy)*SOM_GD_WARD_GAP;
            const int ex=px-v->mx,ey=py-v->my;
            if(abs(ex)+abs(ey)>6){a->sx=abs(ex)>3?som_gd_sign(ex):0;a->sy=abs(ey)>3?som_gd_sign(ey):0;a->walk=1;}
            if(g->stage!=SOM_GD_PROTECT)a->event="moves to protect its ward";
            g->stage=SOM_GD_PROTECT;
            return;
        }
    }
    if(g->stage==SOM_GD_PROTECT)g->stage=SOM_GD_IDLE;
}

/* The hero farthest from its nearest companion (alone on the field: the
 * only one); ties keep the lower index. -1: none. */
static inline int som_gd_isolation(const SomGdView *v,int h){
    int near=0x7FFF;
    for(int k=0;k<3;k++)if(k!=h&&v->present[k]){
        const int d=abs(v->ax[h]-v->ax[k])+abs(v->ay[h]-v->ay[k]);
        if(d<near)near=d;
    }
    return near;
}
static inline int som_gd_isolated(const SomGdView *v){
    int best=-1,score=-1;
    for(int h=0;h<3;h++){
        if(!v->present[h])continue;
        int near=0x7FFF;
        for(int k=0;k<3;k++)if(k!=h&&v->present[k]){
            const int d=abs(v->ax[h]-v->ax[k])+abs(v->ay[h]-v->ay[k]);
            if(d<near)near=d;
        }
        if(near>score){score=near;best=h;}
    }
    return best;
}
static inline void som_gd_hunter(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    g->hp=v->hp;
    const int ended=g->was_busy&&!v->busy;
    g->was_busy=(uint8_t)(v->busy!=0);
    if(v->hero<0){g->stage=SOM_GD_IDLE;return;}
    if(g->stage==SOM_GD_WITHDRAW){
        if(frame<g->until){
            a->sx=-som_gd_sign(v->hx-v->mx);a->sy=-som_gd_sign(v->hy-v->my);a->hold=30u;a->walk=2;
            return;
        }
        g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_WITHDRAW_COOL;
    }
    if(v->busy)return;
    const int threat=v->hero_attacking&&v->d<=SOM_GD_THREAT_REACH;
    if(ended||(threat&&frame>=g->cool_until)){
        g->stage=SOM_GD_WITHDRAW;g->until=frame+SOM_GD_WITHDRAW_FRAMES;g->withdrawn++;
        a->sx=-som_gd_sign(v->hx-v->mx);a->sy=-som_gd_sign(v->hy-v->my);a->hold=30u;a->walk=2;
        a->event=ended?"strikes and withdraws":"withdraws from a swing";
        return;
    }
    int m=som_gd_isolated(v);
    if(m<0)return;
    if(g->mark<3u&&v->present[g->mark]&&(unsigned)m!=g->mark&&
       som_gd_isolation(v,m)<som_gd_isolation(v,g->mark)+SOM_GD_MARK_STICK)m=g->mark;
    if((unsigned)m!=g->mark){g->mark=(uint8_t)m;g->marks++;a->event="marks the isolated hero";}
    g->stage=SOM_GD_STALK;a->tell=SOM_GD_TELL_HUNT;
    const int dx=v->ax[m]-v->mx,dy=v->ay[m]-v->my;
    if(abs(dx)+abs(dy)>SOM_GD_STALK_GAP){
        /* 4-way: line up on the shorter axis, close on the longer */
        if(abs(dx)>=abs(dy)){a->sx=som_gd_sign(dx);a->sy=abs(dy)>4?som_gd_sign(dy):0;}
        else{a->sy=som_gd_sign(dy);a->sx=abs(dx)>4?som_gd_sign(dx):0;}
        a->walk=1;
    }
    /* not the mark close by: no swing wasted on it */
    if(m!=v->hero&&v->d<=SOM_GD_THREAT_REACH)a->hold=12u;
}

/* The Monk's strikes after their cue: lands if the hero is still within
 * reach. Shared by the riposte and the palm. */
static inline void som_gd_cue_end(SomGdLive *g,const SomGdView *v,unsigned long frame,int reach,SomGdAct *a){
    g->stage=SOM_GD_IDLE;
    a->kind=g->kind;
    if(g->target<3u&&v->present[g->target]&&v->reach_ok[g->target]&&
       abs(v->ax[g->target]-v->mx)+abs(v->ay[g->target]-v->my)<=reach){
        a->strike=1;a->strike_hero=g->target;a->heavy=g->kind==SOM_GD_STRIKE_PALM;g->struck++;
        a->event=g->kind==SOM_GD_STRIKE_PALM?"palm strike lands":"riposte lands";
    }else{g->missed++;a->event=g->kind==SOM_GD_STRIKE_PALM?"palm strike misses":"riposte misses";}
    (void)frame;
}
static inline void som_gd_monk(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    const unsigned lost=g->hp>v->hp?g->hp-v->hp:0u;
    g->hp=v->hp;
    if(g->stage==SOM_GD_READ){
        a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_READ;
        if(lost){
            /* read: the blow is caught whole, the riposte follows at once */
            a->refund=lost;g->hp+=lost;g->intercepted++;
            g->stage=SOM_GD_CUE;g->kind=SOM_GD_STRIKE_RIPOSTE;g->until=frame+SOM_GD_RIPOSTE_CUE;
            a->tell=SOM_GD_TELL_CUE;a->event="intercepts the blow; riposte";
        }else if(frame>=g->until){g->stage=SOM_GD_IDLE;a->event="read nothing";}
        return;
    }
    if(g->stage==SOM_GD_CUE){
        a->hold_ground=1;a->hold=20u;
        a->tell=g->kind==SOM_GD_STRIKE_PALM?SOM_GD_TELL_PALM:SOM_GD_TELL_CUE;
        if(frame<g->until)return;
        a->tell=SOM_GD_TELL_NONE;
        som_gd_cue_end(g,v,frame,g->kind==SOM_GD_STRIKE_PALM?SOM_GD_PALM_REACH:SOM_GD_STRIKE_REACH,a);
        return;
    }
    if(v->busy||v->hero<0){if(g->stage==SOM_GD_PRESS)g->stage=SOM_GD_IDLE;return;}
    if(frame>=g->cool_until)
        for(int h=0;h<3;h++){
            if(!v->starting[h]||abs(v->ax[h]-v->mx)+abs(v->ay[h]-v->my)>SOM_GD_READ_REACH)continue;
            g->stage=SOM_GD_READ;g->target=(uint8_t)h;g->until=frame+SOM_GD_READ_FRAMES;
            g->cool_until=frame+SOM_GD_READ_COOL;
            a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_READ;a->event="reads the swing";
            return;
        }
    if(v->d<=SOM_GD_PALM_REACH&&frame>=g->next_palm){
        g->stage=SOM_GD_CUE;g->kind=SOM_GD_STRIKE_PALM;g->target=(uint8_t)v->hero;
        g->until=frame+SOM_GD_PALM_CUE;g->next_palm=frame+SOM_GD_PALM_EVERY;g->palms++;
        a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_PALM;a->event="winds up a palm strike";
        return;
    }
    /* pressure: in on the nearest, its own swing free */
    if(g->stage!=SOM_GD_PRESS)a->event="presses in";
    g->stage=SOM_GD_PRESS;
    const int dx=v->hx-v->mx,dy=v->hy-v->my;
    if(abs(dx)+abs(dy)>SOM_GD_PRESS_GAP){
        if(abs(dx)>=abs(dy)){a->sx=som_gd_sign(dx);a->sy=abs(dy)>4?som_gd_sign(dy):0;}
        else{a->sy=som_gd_sign(dy);a->sx=abs(dx)>4?som_gd_sign(dx):0;}
        a->walk=1;
    }
}

static inline void som_gd_dash_to(int fx,int fy,int tx,int ty,SomGdAct *a){
    const int dx=tx-fx,dy=ty-fy;
    a->sx=abs(dx)>2?som_gd_sign(dx):0;a->sy=abs(dy)>2?som_gd_sign(dy):0;
    a->dash=a->sx||a->sy;
}
static inline void som_gd_shadow(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    const unsigned lost=g->hp>v->hp?g->hp-v->hp:0u;
    g->hp=v->hp;
    switch(g->stage){
    case SOM_GD_EVADE:
        if(lost){a->refund=lost;g->hp+=lost;g->evaded++;a->event="evades the blow";}
        a->hold=20u;
        if(frame<g->until){a->sx=g->dx;a->sy=g->dy;a->dash=1;return;}
        g->stage=SOM_GD_LURK;
        break;
    case SOM_GD_AMBUSH:
        a->hold=20u;
        if(g->target<3u&&v->present[g->target]){
            /* follow the back as the hero moves */
            g->bx=v->ax[g->target]-v->fx[g->target]*SOM_GD_BEHIND;
            g->by=v->ay[g->target]-v->fy[g->target]*SOM_GD_BEHIND;
        }
        if(frame<g->until&&abs(g->bx-v->mx)+abs(g->by-v->my)>6){som_gd_dash_to(v->mx,v->my,g->bx,g->by,a);return;}
        g->stage=SOM_GD_CUE;g->kind=SOM_GD_STRIKE_AMBUSH;g->until=frame+SOM_GD_AMBUSH_CUE;
        a->tell=SOM_GD_TELL_BEHIND;a->event="behind its prey";
        return;
    case SOM_GD_CUE:
        a->hold=20u;a->hold_ground=1;a->tell=SOM_GD_TELL_BEHIND;
        if(frame<g->until)return;
        a->tell=SOM_GD_TELL_NONE;a->hold_ground=0;
        som_gd_cue_end(g,v,frame,SOM_GD_AMBUSH_REACH,a);
        if(a->strike)a->event="strikes from behind";else a->event="ambush misses";
        /* and gone */
        g->stage=SOM_GD_WITHDRAW;g->until=frame+SOM_GD_VANISH_FRAMES;
        if(g->target<3u&&v->present[g->target]){
            g->dx=(int8_t)-som_gd_sign(v->ax[g->target]-v->mx);g->dy=(int8_t)-som_gd_sign(v->ay[g->target]-v->my);
        }else{g->dx=1;g->dy=0;}
        if(!g->dx&&!g->dy)g->dx=1;
        return;
    case SOM_GD_WITHDRAW:
        a->hold=20u;
        if(frame<g->until){a->sx=g->dx;a->sy=g->dy;a->dash=1;return;}
        g->stage=SOM_GD_LURK;
        break;
    default:break;
    }
    if(v->hero<0){g->stage=SOM_GD_IDLE;return;}
    if(v->busy)return;
    /* evade: a swing starting close */
    if(frame>=g->cool_until)
        for(int h=0;h<3;h++){
            if(!v->starting[h]||abs(v->ax[h]-v->mx)+abs(v->ay[h]-v->my)>SOM_GD_EVADE_REACH)continue;
            const int ax=som_gd_sign(v->mx-v->ax[h]),ay=som_gd_sign(v->my-v->ay[h]);
            /* aside: perpendicular to the attack, the side it already leans to */
            int px=-ay,py=ax;if(!px&&!py)px=1;
            if((v->mx-v->ax[h])*px+(v->my-v->ay[h])*py<0){px=-px;py=-py;}
            g->dx=(int8_t)px;g->dy=(int8_t)py;
            g->stage=SOM_GD_EVADE;g->until=frame+SOM_GD_EVADE_FRAMES;g->cool_until=frame+SOM_GD_EVADE_COOL;
            a->sx=px;a->sy=py;a->dash=1;a->hold=20u;a->event="vanishes aside";
            return;
        }
    /* ambush: the nearest hero turned away, or attacking something else */
    if(frame>=g->next_palm&&v->d<=SOM_GD_AMBUSH_RANGE){
        const int h=v->hero;
        const int tx=v->mx-v->ax[h],ty=v->my-v->ay[h];
        const int away=tx*v->fx[h]+ty*v->fy[h]<0;            /* it stands behind their facing */
        if(away||v->attacker[h]){
            g->stage=SOM_GD_AMBUSH;g->target=(uint8_t)h;g->until=frame+SOM_GD_AMBUSH_DASH;
            g->next_palm=frame+SOM_GD_AMBUSH_COOL;g->ambushes++;
            g->bx=v->ax[h]-v->fx[h]*SOM_GD_BEHIND;g->by=v->ay[h]-v->fy[h]*SOM_GD_BEHIND;
            som_gd_dash_to(v->mx,v->my,g->bx,g->by,a);a->hold=20u;
            a->event=away?"strikes at a turned back":"strikes while they are busy";
            return;
        }
    }
    /* lurk at range; the native throw only when lined up */
    if(g->stage!=SOM_GD_LURK)a->event="lurks";
    g->stage=SOM_GD_LURK;
    const int dx=v->hx-v->mx,dy=v->hy-v->my;
    if(v->d<SOM_GD_LURK_MIN){a->sx=-som_gd_sign(dx);a->sy=-som_gd_sign(dy);a->walk=1;}
    else if(v->d>SOM_GD_LURK_MAX){
        /* close in on the longer axis, line up on the shorter: a throw lane */
        if(abs(dx)>=abs(dy)){a->sx=som_gd_sign(dx);a->sy=abs(dy)>4?som_gd_sign(dy):0;}
        else{a->sy=som_gd_sign(dy);a->sx=abs(dx)>4?som_gd_sign(dx):0;}
        a->walk=1;
    }else if(abs(dx)>SOM_GD_LINE&&abs(dy)>SOM_GD_LINE){
        /* in the band but off every lane: slide onto the nearer one */
        if(abs(dx)<abs(dy))a->sx=som_gd_sign(dx);else a->sy=som_gd_sign(dy);
        a->walk=1;
    }
    if(!(abs(dx)<=SOM_GD_LINE||abs(dy)<=SOM_GD_LINE)||v->d<SOM_GD_LURK_MIN)a->hold=12u;
}

/* ---- cohort coordination (section 10: coordinated pressure) ------------
 * The general decides when its camp advances; until then the members hold
 * a line beside it (swing held, but never against a hero within
 * SOM_GD_SELF_DEFENSE: no free shield). Advancing, each member gets a role:
 * the healthiest melee member nearest the target presses (native attack),
 * the other flanks to the far side of the target, a ranged member keeps its
 * distance, an injured one falls back behind the general. Simultaneous
 * attacks are not prevented. Faction (som_ecology.h SOM_FAC_*) sets the
 * temper: wolves rush as a pack, goblins wait for their chief to engage,
 * imperials hold the line until the general is struck or pressed, ninjas
 * all flank; undead and natural creatures keep the game's own behaviour. */
#define SOM_GD_MEMBERS 2
#define SOM_GD_SELF_DEFENSE 32    /* px: a hero this close to a member: it may fight */
#define SOM_GD_LINE_GAP 24        /* px: the line beside the general */
#define SOM_GD_ZONE_MIN 48
#define SOM_GD_ZONE_MAX 80
#define SOM_GD_FLANK_GAP 24
#define SOM_GD_PRESS_STICK 16     /* px: another member must be this much nearer to take over pressing */
#define SOM_GD_INJURED_PCT 35u
#define SOM_GD_ENGAGE 64          /* px: a goblin chief this close to a hero has engaged */
#define SOM_GD_PRESSED 40         /* px: an imperial general this close to a hero is pressed */

enum {SOM_GD_ROLE_NONE,SOM_GD_ROLE_HOLD,SOM_GD_ROLE_PRESS,SOM_GD_ROLE_FLANK,SOM_GD_ROLE_ZONE,SOM_GD_ROLE_FALLBACK,
      SOM_GD_ROLE_GUARD,SOM_GD_ROLE_PROTECT,SOM_GD_ROLE_REGROUP,SOM_GD_ROLE_PURSUE,SOM_GD_ROLE_AVOID,
      SOM_GD_ROLES};
static const char *const som_gd_role_names[SOM_GD_ROLES]={"-","hold the line","press","flank","keep distance","fall back",
    "guard the general","protect the ranged one","regroup","pursue","avoid danger"};
enum {SOM_GD_TEMPER_NATIVE,SOM_GD_TEMPER_PACK,SOM_GD_TEMPER_CHIEF,SOM_GD_TEMPER_LINE,SOM_GD_TEMPER_SHADOWS};
/* faction -> temper: natural, goblin, wolf, undead, ninja, imperial */
static inline unsigned som_gd_temper(unsigned faction){
    static const uint8_t t[6]={SOM_GD_TEMPER_NATIVE,SOM_GD_TEMPER_CHIEF,SOM_GD_TEMPER_PACK,SOM_GD_TEMPER_NATIVE,
                               SOM_GD_TEMPER_SHADOWS,SOM_GD_TEMPER_LINE};
    return faction<6u?t[faction]:SOM_GD_TEMPER_NATIVE;
}

typedef struct {
    int live,x,y,ranged,busy;
    unsigned hp_pct;
    int hazard;                   /* stands on burning / charged ground (som_env_hazard) */
    int safe_sx,safe_sy;          /* ...the way off it (caller; 0,0: none found) */
} SomGdMember;
typedef struct {
    int sx,sy,walk;
    unsigned hold;
    uint8_t role;
    int8_t hero;                  /* the hero it goes for / guards against, -1 none */
} SomGdOrder;
typedef struct {
    uint8_t advancing,role[SOM_GD_MEMBERS];
    unsigned long since;
    unsigned start_hp;            /* the general's HP when it first saw a hero */
    /* section 19 orders: decided every SOM_GD_COHORT_DECIDE frames, kept between */
    unsigned long next_decide;
    int8_t isolated;              /* the hero standing apart (Hunter's mark), -1 none */
    int8_t hero_of[SOM_GD_MEMBERS];  /* the hero each member is sent to, -1: the general's */
    int8_t protector,ward;        /* member guarding a ranged member, -1 none */
    uint8_t retreating;
    unsigned long retreat_at;     /* when it was ordered */
    uint8_t focus;                /* the caster the throwers are sent at + 1, 0 none */
} SomGdCohort;
#define SOM_GD_COHORT_DECIDE 30   /* frames between cohort decisions (targets, wards) */
#define SOM_GD_THREAT 48          /* px: a hero this close threatens a ranged member */
#define SOM_GD_REGROUP 144        /* px: a holding member this far from its general regroups */
#define SOM_GD_BREAK_OFF 120ul     /* a retreat: this long everybody falls back, then the healthy cover the general */
#define SOM_GD_FOCUS_REACH 176    /* px: a caster this near a thrower is worth an order */
#define SOM_GD_RETREAT_PCT 35u    /* the general below this % of its starting HP: retreat */

static inline void som_gd_toward(int fx,int fy,int tx,int ty,int slack,SomGdOrder *o){
    const int dx=tx-fx,dy=ty-fy;
    if(abs(dx)+abs(dy)<=slack)return;
    if(abs(dx)>=abs(dy)){o->sx=som_gd_sign(dx);o->sy=abs(dy)>4?som_gd_sign(dy):0;}
    else{o->sy=som_gd_sign(dy);o->sx=abs(dx)>4?som_gd_sign(dx):0;}
    o->walk=1;
}
/* Returns an event for the log (the order changed), else NULL. `v` is the
 * general's view (v->hero: its target), `m` its members. */
static inline const char *som_gd_cohort(SomGdCohort *c,unsigned faction,const SomGdView *v,
                                        const SomGdMember m[SOM_GD_MEMBERS],unsigned long frame,
                                        SomGdOrder out[SOM_GD_MEMBERS]){
    memset(out,0,sizeof(SomGdOrder)*SOM_GD_MEMBERS);
    for(int i=0;i<SOM_GD_MEMBERS;i++)out[i].hero=(int8_t)v->hero;
    const unsigned temper=som_gd_temper(faction);
    if(temper==SOM_GD_TEMPER_NATIVE||v->hero<0){
        for(int i=0;i<SOM_GD_MEMBERS;i++)c->role[i]=SOM_GD_ROLE_NONE;
        return NULL;
    }
    if(!c->start_hp)c->start_hp=v->hp;
    const char *event=NULL;
    if(!c->advancing){
        int go=temper==SOM_GD_TEMPER_PACK||temper==SOM_GD_TEMPER_SHADOWS;
        if(temper==SOM_GD_TEMPER_CHIEF)go=v->d<=SOM_GD_ENGAGE||v->hp<c->start_hp;
        if(temper==SOM_GD_TEMPER_LINE)go=v->d<=SOM_GD_PRESSED||v->hp*10u<c->start_hp*9u;
        if(go){c->advancing=1;c->since=frame;event="orders the advance";}
    }
    /* the presser: the healthy melee member nearest the target */
    int press=-1,best=0x7FFF;
    for(int i=0;i<SOM_GD_MEMBERS;i++){
        if(!m[i].live||m[i].ranged||m[i].hp_pct<SOM_GD_INJURED_PCT)continue;
        const int d=abs(m[i].x-v->hx)+abs(m[i].y-v->hy);
        if(d<best){best=d;press=i;}
    }
    /* the presser keeps the role unless another is clearly nearer */
    for(int i=0;i<SOM_GD_MEMBERS;i++){
        if(i==press||press<0||c->role[i]!=SOM_GD_ROLE_PRESS||!m[i].live||m[i].ranged||m[i].hp_pct<SOM_GD_INJURED_PCT)continue;
        if(abs(m[i].x-v->hx)+abs(m[i].y-v->hy)<=best+SOM_GD_PRESS_STICK)press=i;
    }
    if(temper==SOM_GD_TEMPER_SHADOWS)press=-1;           /* ninjas never come straight */
    int flank_side=1;
    for(int i=0;i<SOM_GD_MEMBERS;i++){
        SomGdOrder *o=&out[i];
        if(!m[i].live){c->role[i]=SOM_GD_ROLE_NONE;continue;}
        const int dh=abs(m[i].x-v->hx)+abs(m[i].y-v->hy);
        uint8_t role;
        if(!c->advancing)role=SOM_GD_ROLE_HOLD;
        else if(m[i].hp_pct<SOM_GD_INJURED_PCT)role=SOM_GD_ROLE_FALLBACK;
        else if(m[i].ranged&&temper!=SOM_GD_TEMPER_SHADOWS)role=SOM_GD_ROLE_ZONE;   /* ninjas circle, stars and all */
        else if(i==press)role=SOM_GD_ROLE_PRESS;
        else role=SOM_GD_ROLE_FLANK;
        o->role=role;
        if(m[i].busy){c->role[i]=role;continue;}
        switch(role){
        case SOM_GD_ROLE_HOLD:{
            /* beside the general, across the line to the hero */
            const int ax=som_gd_sign(v->hx-v->mx),ay=som_gd_sign(v->hy-v->my);
            int px=-ay,py=ax;if(!px&&!py)px=1;
            const int side=i?-1:1;
            som_gd_toward(m[i].x,m[i].y,v->mx+px*side*SOM_GD_LINE_GAP,v->my+py*side*SOM_GD_LINE_GAP,6,o);
            if(dh>SOM_GD_SELF_DEFENSE)o->hold=20u;
            break;}
        case SOM_GD_ROLE_PRESS:
            som_gd_toward(m[i].x,m[i].y,v->hx,v->hy,20,o);
            break;
        case SOM_GD_ROLE_FLANK:{
            /* the far side of the target from the presser (or the general) */
            const int rx=press>=0?m[press].x:v->mx,ry=press>=0?m[press].y:v->my;
            int fx=som_gd_sign(v->hx-rx),fy=som_gd_sign(v->hy-ry);
            if(temper==SOM_GD_TEMPER_SHADOWS){const int t=fx;fx=-fy*flank_side;fy=t*flank_side;flank_side=-flank_side;}
            if(!fx&&!fy)fx=1;
            som_gd_toward(m[i].x,m[i].y,v->hx+fx*SOM_GD_FLANK_GAP,v->hy+fy*SOM_GD_FLANK_GAP,8,o);
            if(o->walk&&dh>SOM_GD_SELF_DEFENSE)o->hold=12u;   /* swing once it is in place */
            break;}
        case SOM_GD_ROLE_ZONE:
            if(dh<SOM_GD_ZONE_MIN){o->sx=-som_gd_sign(v->hx-m[i].x);o->sy=-som_gd_sign(v->hy-m[i].y);o->walk=1;}
            else if(dh>SOM_GD_ZONE_MAX)som_gd_toward(m[i].x,m[i].y,v->hx,v->hy,0,o);
            break;
        case SOM_GD_ROLE_FALLBACK:{
            const int bx=v->mx-som_gd_sign(v->hx-v->mx)*SOM_GD_LINE_GAP,by=v->my-som_gd_sign(v->hy-v->my)*SOM_GD_LINE_GAP;
            som_gd_toward(m[i].x,m[i].y,bx,by,8,o);
            if(dh>24)o->hold=20u;
            break;}
        default:break;
        }
        c->role[i]=role;
    }
    return event;
}

/* Section 19: the class-aware cohort orders over the faction roles above.
 * gclass: SOM_GCLASS_* (0 Warlord, 1 Shaman, 2 Hunter, 3 Knight, 4 Shadow,
 * 5 Monk); targets and wards are decided every SOM_GD_COHORT_DECIDE frames
 * and kept; danger underfoot is left at once.
 *  - any class: a member on burning / charged ground steps off it; a healthy
 *    melee member stands between a threatened ranged member and the hero;
 *    a holding member far from its general regroups; the general below
 *    SOM_GD_RETREAT_PCT of its HP orders the retreat (all fall back for
 *    SOM_GD_BREAK_OFF frames, then melee guard it, the rest stay back);
 *    throwers are sent at a caster of the party (focus), not by a Hunter or
 *    a Shadow, who choose targets of their own;
 *    a chanting general is covered while the chant lasts;
 *  - Knight: the presser meets the approaching hero, the others guard the
 *    general (its defensive position), a ranged one keeps its distance;
 *  - Hunter: `mark` is the hero its discipline marked (som_gd_hunter: the
 *    one standing apart); the members pursue the OTHER heroes;
 *  - Shaman: melee members guard the support general; the injured regroup
 *    beside it instead of falling back (healing: Wave E);
 *  - Shadow: the members are spread over different heroes, each from its
 *    own side, never all on one. */
static inline void som_gd_guard_spot(const SomGdView *v,int hero,int *x,int *y){
    const int hx=hero>=0?v->ax[hero]:v->hx,hy=hero>=0?v->ay[hero]:v->hy;
    *x=v->mx+som_gd_sign(hx-v->mx)*SOM_GD_LINE_GAP;*y=v->my+som_gd_sign(hy-v->my)*SOM_GD_LINE_GAP;
}
static inline const char *som_gd_cohort_class(SomGdCohort *c,unsigned faction,unsigned gclass,int mark,const SomGdView *v,
                                              const SomGdMember m[SOM_GD_MEMBERS],unsigned long frame,
                                              SomGdOrder out[SOM_GD_MEMBERS]){
    const char *event=som_gd_cohort(c,faction,v,m,frame,out);
    const unsigned temper=som_gd_temper(faction);
    if(temper==SOM_GD_TEMPER_NATIVE||v->hero<0){
        c->isolated=-1;c->protector=c->ward=-1;c->retreating=0;c->focus=0;
        for(int i=0;i<SOM_GD_MEMBERS;i++)c->hero_of[i]=-1;
        c->next_decide=0;
        for(int i=0;i<SOM_GD_MEMBERS;i++)if(m[i].live&&m[i].hazard&&(m[i].safe_sx||m[i].safe_sy)){
            out[i].role=SOM_GD_ROLE_AVOID;out[i].sx=m[i].safe_sx;out[i].sy=m[i].safe_sy;out[i].walk=1;out[i].hold=0;
        }
        return event;
    }
    if(!c->next_decide||frame>=c->next_decide){
        c->next_decide=frame+SOM_GD_COHORT_DECIDE;
        int heroes=0;for(int h=0;h<3;h++)heroes+=v->present[h]!=0;
        c->isolated=(int8_t)(gclass==2u&&heroes>=2&&mark>=0&&mark<3&&v->present[mark]?mark:-1);
        /* heroes per member: Hunter: anyone but the mark; Shadow: spread */
        uint8_t taken=0;
        for(int i=0;i<SOM_GD_MEMBERS;i++){
            c->hero_of[i]=-1;
            if(!m[i].live||(gclass!=2u&&gclass!=4u))continue;
            int best=-1,bd=0x7FFF;
            for(int h=0;h<3;h++){
                if(!v->present[h]||(gclass==2u&&h==c->isolated))continue;
                const int d=abs(v->ax[h]-m[i].x)+abs(v->ay[h]-m[i].y)+((taken>>h)&1u?1000:0);   /* a free hero first */
                if(d<bd){bd=d;best=h;}
            }
            if(gclass==2u&&c->isolated<0)best=-1;         /* nobody apart: the faction roles */
            c->hero_of[i]=(int8_t)best;
            if(best>=0)taken|=(uint8_t)(1u<<best);
        }
        /* a threatened ranged member and its guard */
        c->protector=c->ward=-1;
        if(temper!=SOM_GD_TEMPER_SHADOWS)for(int w=0;w<SOM_GD_MEMBERS&&c->ward<0;w++){
            if(!m[w].live||!m[w].ranged)continue;
            for(int h=0;h<3;h++){
                if(!v->present[h]||abs(v->ax[h]-m[w].x)+abs(v->ay[h]-m[w].y)>SOM_GD_THREAT)continue;
                for(int i=0;i<SOM_GD_MEMBERS;i++){
                    if(i==w||!m[i].live||m[i].ranged||m[i].hp_pct<SOM_GD_INJURED_PCT)continue;
                    c->protector=(int8_t)i;c->ward=(int8_t)w;break;
                }
                break;
            }
        }
        const int retreat=c->advancing&&c->start_hp&&v->hp*100u<c->start_hp*SOM_GD_RETREAT_PCT;
        if(retreat&&!c->retreating){c->retreat_at=frame;if(!event)event="orders the retreat";}
        c->retreating=(uint8_t)retreat;
        /* the throwers' target: the party's caster nearest to one of them */
        uint8_t focus=0;int fd=SOM_GD_FOCUS_REACH+1;
        if(c->advancing&&!retreat&&gclass!=2u&&gclass!=4u&&temper!=SOM_GD_TEMPER_SHADOWS&&heroes>=2)
            for(int i=0;i<SOM_GD_MEMBERS;i++)if(m[i].live&&m[i].ranged)for(int h=0;h<3;h++){
                if(!v->present[h]||!v->caster[h])continue;
                const int d=abs(v->ax[h]-m[i].x)+abs(v->ay[h]-m[i].y)-(c->focus==h+1?SOM_GD_PRESS_STICK:0);
                if(d<fd){fd=d;focus=(uint8_t)(h+1);}
            }
        if(focus&&focus!=c->focus&&!event)event="sends the throwers at the caster";
        c->focus=focus;
    }
    /* A chanting general is covered: by every healthy soldier who fights
     * hand to hand, or, in a camp of throwers, by the healthy one nearest. */
    int cover=-1;
    if(v->chanting&&c->advancing&&!c->retreating&&v->hero>=0){
        int cd=0x7FFF;
        for(int i=0;i<SOM_GD_MEMBERS;i++){
            if(!m[i].live||m[i].hp_pct<SOM_GD_INJURED_PCT)continue;
            if(!m[i].ranged){cover=SOM_GD_MEMBERS;break;}
            const int d=abs(m[i].x-v->mx)+abs(m[i].y-v->my);
            if(d<cd){cd=d;cover=i;}
        }
    }
    int side=1;
    for(int i=0;i<SOM_GD_MEMBERS;i++){
        SomGdOrder *o=&out[i];
        if(!m[i].live)continue;
        if(m[i].hazard&&(m[i].safe_sx||m[i].safe_sy)){
            o->role=SOM_GD_ROLE_AVOID;o->sx=m[i].safe_sx;o->sy=m[i].safe_sy;o->walk=1;o->hold=0;continue;
        }
        if(m[i].busy)continue;                           /* its own swing plays out */
        const int injured=m[i].hp_pct<SOM_GD_INJURED_PCT;
        int gx,gy;
        if(c->retreating){
            SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;
            if(!injured&&!m[i].ranged&&frame>=c->retreat_at+SOM_GD_BREAK_OFF){
                som_gd_guard_spot(v,v->hero,&gx,&gy);som_gd_toward(m[i].x,m[i].y,gx,gy,6,&n);n.role=SOM_GD_ROLE_GUARD;
            }else{
                const int bx=v->mx-som_gd_sign(v->hx-v->mx)*SOM_GD_LINE_GAP*2,by=v->my-som_gd_sign(v->hy-v->my)*SOM_GD_LINE_GAP*2;
                som_gd_toward(m[i].x,m[i].y,bx,by,8,&n);n.role=SOM_GD_ROLE_FALLBACK;n.hold=20u;
            }
            *o=n;c->role[i]=o->role;continue;
        }
        if(!injured&&(cover==i||(cover==SOM_GD_MEMBERS&&!m[i].ranged))){
            SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;n.role=SOM_GD_ROLE_GUARD;
            som_gd_guard_spot(v,v->hero,&gx,&gy);som_gd_toward(m[i].x,m[i].y,gx,gy,6,&n);
            *o=n;c->role[i]=o->role;continue;
        }
        if(i==c->protector&&c->ward>=0&&m[c->ward].live){
            /* between the ranged member and the nearest hero to it */
            int hb=-1,hd=0x7FFF;
            for(int h=0;h<3;h++)if(v->present[h]){
                const int d=abs(v->ax[h]-m[c->ward].x)+abs(v->ay[h]-m[c->ward].y);if(d<hd){hd=d;hb=h;}}
            if(hb>=0){
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)hb;n.role=SOM_GD_ROLE_PROTECT;
                som_gd_toward(m[i].x,m[i].y,m[c->ward].x+som_gd_sign(v->ax[hb]-m[c->ward].x)*16,
                              m[c->ward].y+som_gd_sign(v->ay[hb]-m[c->ward].y)*16,6,&n);
                *o=n;c->role[i]=o->role;continue;
            }
        }
        if(!c->advancing){
            if(abs(m[i].x-v->mx)+abs(m[i].y-v->my)>SOM_GD_REGROUP){
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;n.role=SOM_GD_ROLE_REGROUP;
                som_gd_toward(m[i].x,m[i].y,v->mx,v->my,24,&n);*o=n;c->role[i]=o->role;continue;
            }
            if(gclass==3u&&!m[i].ranged){                /* Knight: its line in front of it */
                SomGdOrder n=*o;som_gd_guard_spot(v,v->hero,&gx,&gy);
                n.sx=n.sy=n.walk=0;som_gd_toward(m[i].x,m[i].y,gx+(i?-1:1)*SOM_GD_LINE_GAP/2*(v->hy!=v->my),
                                                  gy+(i?-1:1)*SOM_GD_LINE_GAP/2*(v->hy==v->my),6,&n);
                n.role=SOM_GD_ROLE_GUARD;*o=n;c->role[i]=o->role;
            }
            continue;
        }
        if(c->focus&&m[i].ranged&&o->role==SOM_GD_ROLE_ZONE){       /* the caster at throwing distance */
            const int h=c->focus-1,d=abs(m[i].x-v->ax[h])+abs(m[i].y-v->ay[h]);
            SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)h;n.role=SOM_GD_ROLE_ZONE;
            if(d<SOM_GD_ZONE_MIN){n.sx=-som_gd_sign(v->ax[h]-m[i].x);n.sy=-som_gd_sign(v->ay[h]-m[i].y);n.walk=1;}
            else if(d>SOM_GD_ZONE_MAX)som_gd_toward(m[i].x,m[i].y,v->ax[h],v->ay[h],0,&n);
            *o=n;c->role[i]=o->role;continue;
        }
        switch(gclass){
        case 3u:                                         /* Knight */
            if(o->role==SOM_GD_ROLE_FLANK){
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;n.role=SOM_GD_ROLE_GUARD;
                som_gd_guard_spot(v,v->hero,&gx,&gy);som_gd_toward(m[i].x,m[i].y,gx,gy,6,&n);
                if(abs(m[i].x-v->hx)+abs(m[i].y-v->hy)>SOM_GD_SELF_DEFENSE)n.hold=12u;
                *o=n;
            }
            break;
        case 2u:                                         /* Hunter: the others */
            if(c->hero_of[i]>=0&&(o->role==SOM_GD_ROLE_PRESS||o->role==SOM_GD_ROLE_FLANK)){
                const int h=c->hero_of[i];
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)h;n.role=SOM_GD_ROLE_PURSUE;
                som_gd_toward(m[i].x,m[i].y,v->ax[h],v->ay[h],20,&n);*o=n;
            }
            break;
        case 1u:                                         /* Shaman: guard the support general */
            if(injured&&o->role==SOM_GD_ROLE_FALLBACK){
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;n.role=SOM_GD_ROLE_REGROUP;
                const int bx=v->mx-som_gd_sign(v->hy-v->my)*SOM_GD_LINE_GAP,by=v->my+som_gd_sign(v->hx-v->mx)*SOM_GD_LINE_GAP;
                som_gd_toward(m[i].x,m[i].y,bx,by,8,&n);n.hold=20u;*o=n;
            }else if(!m[i].ranged&&(o->role==SOM_GD_ROLE_PRESS||o->role==SOM_GD_ROLE_FLANK)){
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)v->hero;n.role=SOM_GD_ROLE_GUARD;
                som_gd_guard_spot(v,v->hero,&gx,&gy);som_gd_toward(m[i].x,m[i].y,gx,gy,6,&n);*o=n;
            }
            break;
        case 4u:                                         /* Shadow: spread over the heroes */
            if(c->hero_of[i]>=0&&c->hero_of[i]!=v->hero&&o->role==SOM_GD_ROLE_FLANK){
                const int h=c->hero_of[i];
                SomGdOrder n;memset(&n,0,sizeof(n));n.hero=(int8_t)h;n.role=SOM_GD_ROLE_PURSUE;
                /* from its own side of that hero (perpendicular to the general's line) */
                int fx=-som_gd_sign(v->ay[h]-v->my)*side,fy=som_gd_sign(v->ax[h]-v->mx)*side;side=-side;
                if(!fx&&!fy)fx=side;
                som_gd_toward(m[i].x,m[i].y,v->ax[h]+fx*SOM_GD_FLANK_GAP,v->ay[h]+fy*SOM_GD_FLANK_GAP,8,&n);*o=n;
            }
            break;
        default:break;
        }
        c->role[i]=o->role;
    }
    return event;
}

/* The general orders' target (som_general_orders): the highest score among
 * the eligible heroes (alive, on its layer) that the general can perceive
 * (bit h of `unseen`: hidden from it); ties keep the lower index. A hidden
 * hero is never chosen, whatever its score. -1: none. */
static inline int som_gd_order_target(const unsigned score[3],const int eligible[3],unsigned unseen){
    int who=-1;unsigned best=0;
    for(int h=0;h<3;h++){
        if(!eligible[h]||(unseen&(1u<<h)))continue;
        if(score[h]>best||who<0){best=score[h];who=h;}
    }
    return who;
}


static inline void som_gd_away(const SomGdView *v,SomGdAct *a){
    a->sx=-som_gd_sign(v->hx-v->mx);a->sy=-som_gd_sign(v->hy-v->my);
    if(!a->sx&&!a->sy)a->sx=1;
}
static inline int som_gd_ward_targets(const SomGdView *v){
    unsigned mask=0;
    for(int k=0;k<3;k++)
        if(v->ally_ok[k]&&v->ally_hp[k]&&abs(v->ally_x[k]-v->mx)+abs(v->ally_y[k]-v->my)<=SOM_GD_SHAMAN_WARD_REACH)
            mask|=1u<<k;
    return (int)mask;
}
static inline void som_gd_shaman(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    const int struck=v->hp<g->hp;
    g->hp=v->hp;
    if(g->stage==SOM_GD_CHANT){
        if(struck){                                    /* interrupted: nothing happens */
            g->stage=SOM_GD_IDLE;g->chants_broken++;g->cool_until=frame+SOM_GD_CHANT_BROKEN_COOL;
            if(g->kind==SOM_GD_CHANT_WARD)g->ward_cool_until=frame+SOM_GD_CHANT_BROKEN_COOL;
            a->event=g->kind==SOM_GD_CHANT_HEAL?"healing chant broken":"warding chant broken";
            return;
        }
        if(frame<g->until){
            a->tell=g->kind==SOM_GD_CHANT_HEAL?SOM_GD_TELL_HEAL:SOM_GD_TELL_WARD;
            a->hold=(unsigned)(g->until-frame);    /* it stands and chants: no swing */
            return;
        }
        g->stage=SOM_GD_IDLE;
        if(g->kind==SOM_GD_CHANT_HEAL){
            const unsigned k=g->target;
            g->cool_until=frame+SOM_GD_HEAL_COOL;
            if(k<3u&&v->ally_ok[k]&&v->ally_hp[k]&&v->ally_hp[k]<v->ally_max[k]){
                unsigned amount=v->ally_max[k]*SOM_GD_HEAL_SHARE/100u;
                if(!amount)amount=1;
                if(amount>v->ally_max[k]-v->ally_hp[k])amount=v->ally_max[k]-v->ally_hp[k];
                a->heal=1;a->heal_slot=k;a->heal_amount=amount;g->heals++;a->event="heals";
            }else a->event="healing chant fades: its patient is gone";
        }else{
            g->ward_cool_until=frame+SOM_GD_WARD_COOL;
            a->ward_mask=(unsigned)som_gd_ward_targets(v);
            if(a->ward_mask){g->wards++;a->event="wards its band";}
            else a->event="warding chant fades: nobody near";
        }
        return;
    }
    if(v->hero<0){g->stage=SOM_GD_IDLE;return;}
    if(v->busy)return;
    int allies=0;
    for(int k=0;k<3;k++)allies+=v->ally_ok[k]&&v->ally_hp[k];
    /* heal the most hurt member in reach */
    if(frame>=g->cool_until&&g->heals<som_gd_heal_budget(g)){
        int pick=-1;unsigned worst=101;
        for(int k=0;k<3;k++){
            if(!v->ally_ok[k]||!v->ally_hp[k]||!v->ally_max[k])continue;
            const unsigned pct=v->ally_hp[k]*100u/v->ally_max[k];
            if(pct>=SOM_GD_HEAL_PCT||abs(v->ally_x[k]-v->mx)+abs(v->ally_y[k]-v->my)>SOM_GD_HEAL_RANGE)continue;
            if(pct<worst){worst=pct;pick=k;}
        }
        if(pick>=0){
            g->stage=SOM_GD_CHANT;g->kind=SOM_GD_CHANT_HEAL;g->target=(uint8_t)pick;g->until=frame+SOM_GD_HEAL_CHANT;
            a->tell=SOM_GD_TELL_HEAL;a->hold=(unsigned)SOM_GD_HEAL_CHANT;a->event="begins a healing chant";
            return;
        }
    }
    /* ward the members around it once the fight reaches them */
    if(allies&&frame>=g->ward_cool_until&&frame>=g->cool_until){
        int engaged=0;
        const unsigned mask=(unsigned)som_gd_ward_targets(v);
        for(int k=0;k<3&&!engaged;k++){
            if(!(mask&(1u<<k)))continue;
            for(int h=0;h<3;h++)
                if(v->present[h]&&abs(v->ax[h]-v->ally_x[k])+abs(v->ay[h]-v->ally_y[k])<=SOM_GD_WARD_ENGAGED)engaged=1;
        }
        if(engaged){
            g->stage=SOM_GD_CHANT;g->kind=SOM_GD_CHANT_WARD;g->until=frame+SOM_GD_WARD_CHANT;
            a->tell=SOM_GD_TELL_WARD;a->hold=(unsigned)SOM_GD_WARD_CHANT;a->event="begins a warding chant";
            return;
        }
    }
    if(!allies){                                       /* alone: it runs */
        /* hysteresis: once running, it stops only well clear */
        if(v->d<SOM_GD_ALONE_RUN||(g->stage==SOM_GD_WITHDRAW&&v->d<SOM_GD_ALONE_RUN+32)){
            if(g->stage!=SOM_GD_WITHDRAW&&frame>=g->run_logged_until)a->event="its band is gone: falls back";
            g->stage=SOM_GD_WITHDRAW;g->run_logged_until=frame+120ul;
            som_gd_away(v,a);a->walk=2;a->hold=30u;
        }else g->stage=SOM_GD_IDLE;
        return;
    }
    if(v->d<SOM_GD_SHAMAN_NEAR||(g->stage==SOM_GD_WITHDRAW&&v->d<SOM_GD_SHAMAN_NEAR+12)){   /* out of melee */
        if(g->stage!=SOM_GD_WITHDRAW){a->event="keeps its distance";g->withdrawn++;}
        g->stage=SOM_GD_WITHDRAW;som_gd_away(v,a);a->walk=1;a->hold=20u;
    }else if(v->d>SOM_GD_SHAMAN_FAR){
        g->stage=SOM_GD_STALK;
        a->sx=som_gd_sign(v->hx-v->mx);a->sy=som_gd_sign(v->hy-v->my);a->walk=1;a->hold=20u;
    }else{g->stage=SOM_GD_IDLE;a->hold=12u;}            /* in support range: no melee */
}

static inline int som_gd_tk_pick(const SomGdLive *g,const SomGdView *v,int reach){
    for(int i=0;i<v->tk_n;i++)                         /* nearest first */
        if(v->tk_id[i]!=g->tk_skip&&abs(v->tk_x[i]-v->mx)+abs(v->tk_y[i]-v->my)<=reach)return i;
    return -1;
}
static inline void som_gd_mentalist(SomGdLive *g,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    const int struck=v->hp<g->hp;
    g->hp=v->hp;
    if(g->stage==SOM_GD_FOCUS||g->stage==SOM_GD_LIFT||g->stage==SOM_GD_PULL){
        a->tk_obj=g->tk_obj;
        if(!v->tk_ok){                                 /* taken, broken, gone */
            g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_TK_DROP_COOL;
            a->tk_op=SOM_GD_TK_DROP;a->event="loses its object";return;
        }
        if(struck&&g->stage!=SOM_GD_PULL){              /* interrupted: the object drops */
            g->stage=SOM_GD_IDLE;g->drops++;g->cool_until=frame+SOM_GD_TK_DROP_COOL;
            a->tk_op=SOM_GD_TK_DROP;a->event="focus broken: drops the object";return;
        }
        if(g->stage==SOM_GD_FOCUS){
            a->tell=SOM_GD_TELL_TK;
            if(frame<g->until){a->tk_op=SOM_GD_TK_FOCUS_OP;a->hold=(unsigned)(g->until-frame)+SOM_GD_TK_LIFT;return;}
            g->stage=SOM_GD_LIFT;g->until=frame+SOM_GD_TK_LIFT;
            a->tk_op=SOM_GD_TK_LIFT_OP;a->hold=(unsigned)SOM_GD_TK_LIFT;a->event="lifts the object";return;
        }
        if(g->stage==SOM_GD_LIFT){
            a->tell=SOM_GD_TELL_TK;
            if(frame<g->until){a->tk_op=SOM_GD_TK_LIFT_OP;a->hold=(unsigned)(g->until-frame);return;}
            g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_TK_COOL;
            if(v->hero<0){a->tk_op=SOM_GD_TK_DROP;a->event="no target: lets the object down";return;}
            a->tk_op=SOM_GD_TK_THROW;a->tk_tx=v->hx;a->tk_ty=v->hy;a->tk_hero=(unsigned)v->hero;
            g->throws++;a->event="hurls the object";return;
        }
        /* pull */
        if(frame<g->until&&abs(v->tk_cx-v->mx)+abs(v->tk_cy-v->my)>SOM_GD_TK_PULL_STOP){
            a->tk_op=SOM_GD_TK_PULL;a->hold=12u;return;
        }
        g->stage=SOM_GD_IDLE;
        if(abs(v->tk_cx-g->tk_sx)+abs(v->tk_cy-g->tk_sy)<8){   /* it did not budge: blocked */
            g->tk_skip=g->tk_obj;g->cool_until=frame+SOM_GD_TK_DROP_COOL;a->event="cannot move the object";
        }
        return;                                         /* in reach now: the next decision lifts it */
    }
    if(v->hero<0){g->stage=SOM_GD_IDLE;return;}
    if(v->busy)return;
    if(v->d<SOM_GD_TK_PUSH_NEAR&&frame>=g->push_cool_until){   /* too close: shove something at it */
        const int i=som_gd_tk_pick(g,v,SOM_GD_TK_PUSH_REACH);
        if(i>=0){
            a->tk_op=SOM_GD_TK_PUSH;a->tk_obj=v->tk_id[i];a->tk_tx=v->hx;a->tk_ty=v->hy;a->tk_hero=(unsigned)v->hero;
            g->pushes++;g->push_cool_until=frame+SOM_GD_TK_PUSH_COOL;a->event="pushes an object at the hero";
            return;
        }
    }
    if(frame>=g->cool_until&&v->d<=SOM_GD_TK_HERO_MAX){
        int i=som_gd_tk_pick(g,v,SOM_GD_TK_REACH);
        if(i>=0){
            g->stage=SOM_GD_FOCUS;g->tk_obj=v->tk_id[i];g->until=frame+SOM_GD_TK_FOCUS;
            a->tk_op=SOM_GD_TK_FOCUS_OP;a->tk_obj=g->tk_obj;a->tell=SOM_GD_TELL_TK;
            a->hold=(unsigned)(SOM_GD_TK_FOCUS+SOM_GD_TK_LIFT);a->event="focuses on an object";return;
        }
        i=som_gd_tk_pick(g,v,SOM_GD_TK_FAR);
        if(i>=0){
            g->stage=SOM_GD_PULL;g->tk_obj=v->tk_id[i];g->until=frame+SOM_GD_TK_PULL_FRAMES;g->pulls++;
            g->tk_sx=v->tk_x[i];g->tk_sy=v->tk_y[i];
            a->tk_op=SOM_GD_TK_PULL;a->tk_obj=g->tk_obj;a->hold=12u;a->event="pulls an object closer";return;
        }
    }
    /* a caster: out of melee, back into range */
    if(v->d<SOM_GD_SHAMAN_NEAR||(g->stage==SOM_GD_WITHDRAW&&v->d<SOM_GD_SHAMAN_NEAR+12)){
        if(g->stage!=SOM_GD_WITHDRAW){a->event="keeps its distance";g->withdrawn++;}
        g->stage=SOM_GD_WITHDRAW;som_gd_away(v,a);a->walk=1;a->hold=20u;
    }else if(v->d>SOM_GD_TK_HERO_MAX){
        g->stage=SOM_GD_STALK;
        a->sx=som_gd_sign(v->hx-v->mx);a->sy=som_gd_sign(v->hy-v->my);a->walk=1;a->hold=20u;
    }else{g->stage=SOM_GD_IDLE;a->hold=12u;}
}

/* One general, its class (SOM_GCLASS_* of som_ecology.h). Classes not
 * built yet do nothing (the tactics layer still runs for them). */
static inline void som_gd_frame(SomGdLive *g,unsigned gclass,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    switch(gclass){
    case 1u:som_gd_shaman(g,v,frame,a);break;          /* SOM_GCLASS_SHAMAN */
    case 2u:som_gd_hunter(g,v,frame,a);break;          /* SOM_GCLASS_HUNTER */
    case 3u:som_gd_knight(g,v,frame,a);break;          /* SOM_GCLASS_KNIGHT */
    case 4u:som_gd_shadow(g,v,frame,a);break;          /* SOM_GCLASS_SHADOW */
    case 5u:som_gd_monk(g,v,frame,a);break;            /* SOM_GCLASS_MONK */
    case 6u:som_gd_mentalist(g,v,frame,a);break;       /* SOM_GCLASS_MENTALIST */
    default:g->hp=v->hp;break;
    }
}
#endif
