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

enum {SOM_GD_IDLE,SOM_GD_GUARD,SOM_GD_CUE,SOM_GD_PROTECT,SOM_GD_STALK,SOM_GD_WITHDRAW,SOM_GD_READ,SOM_GD_PRESS,
      SOM_GD_STAGES};
static const char *const som_gd_stage_names[SOM_GD_STAGES]={"idle","guard","cue","protect","stalk","withdraw",
    "read","press"};
enum {SOM_GD_TELL_NONE,SOM_GD_TELL_GUARD,SOM_GD_TELL_CUE,SOM_GD_TELL_HUNT,SOM_GD_TELL_READ,SOM_GD_TELL_PALM};
enum {SOM_GD_STRIKE_COUNTER,SOM_GD_STRIKE_RIPOSTE,SOM_GD_STRIKE_PALM};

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
} SomGdLive;

typedef struct {
    int mx,my;                     /* the general */
    int hero;                      /* nearest valid hero on its layer, -1 none */
    int hx,hy,d;                   /* its position, Manhattan distance */
    int hero_attacking;            /* in an attack pose now or within the last SOM_GD_ATTACK_WINDOW */
    int present[3],ax[3],ay[3];    /* every hero on its layer (alive) and where */
    int attacker[3];               /* ...in an attack pose within SOM_GD_ATTACK_WINDOW */
    int starting[3];               /* ...whose attack pose began this frame */
    unsigned hp;                   /* effective HP now */
    int busy;                      /* the general is in its own attack (+0x1C 0x20/0x80) */
    int ward,wx,wy;                /* a ranged subordinate to protect */
} SomGdView;

typedef struct {
    int sx,sy;                     /* steer the native hop */
    int walk;                      /* no native hop to steer: walk (sx,sy) 1 px, open ground only
                                    * (1 = when free, 2 = also out of a hurt pose: a withdrawal) */
    int hold_ground;
    unsigned hold;                 /* hold the swing this many frames */
    unsigned refund;               /* HP of this frame's hit given back (a block) */
    int strike;                    /* 1: the strike lands on hero `strike_hero` now */
    unsigned strike_hero;
    int heavy;                     /* the strike ignores the hero's guard (a Monk's palm) */
    int kind;                      /* SOM_GD_STRIKE_* */
    int tell;                      /* SOM_GD_TELL_*: the cue drawn this frame */
    const char *event;             /* something happened (for the log), else NULL */
} SomGdAct;

static inline void som_gd_clear(SomGdLive *g){memset(g,0,sizeof(*g));g->mark=0xFFu;}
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
        a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_GUARD;
        if(lost){
            int front=-1,other=0;
            for(int h=0;h<3;h++){
                if(!v->attacker[h])continue;
                if(som_gd_front(g->gx,g->gy,v->mx,v->my,v->ax[h],v->ay[h])){if(front<0)front=h;}
                else other=1;
            }
            if(front>=0&&!other){
                a->refund=som_gd_absorb(lost);g->hp+=a->refund;g->blocked++;
                g->stage=SOM_GD_CUE;g->target=(uint8_t)front;g->until=frame+SOM_GD_COUNTER_CUE;
                a->tell=SOM_GD_TELL_CUE;a->event="blocks; counter coming";
            }else{
                /* struck where it does not face: a hero attacking from its side
                 * or back, or an unseen hit (magic, a projectile, a companion) */
                g->broken++;g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN;
                a->hold_ground=0;a->hold=0;a->tell=SOM_GD_TELL_NONE;
                a->event=other?"guard broken (side or rear)":"guard broken (unseen hit)";
            }
        }else if(frame>=g->until){
            g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN/2u;a->event="lowers its guard";
        }
        return;
    case SOM_GD_CUE:
        a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_CUE;
        if(frame<g->until)return;
        g->stage=SOM_GD_IDLE;g->cool_until=frame+SOM_GD_COOLDOWN;
        if(g->target<3u&&abs(v->ax[g->target]-v->mx)+abs(v->ay[g->target]-v->my)<=SOM_GD_STRIKE_REACH&&v->present[g->target]){
            a->strike=1;a->strike_hero=g->target;g->struck++;a->event="counter strikes";
        }else{g->missed++;a->event="counter misses (out of reach)";}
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
        a->hold_ground=1;a->hold=20u;a->tell=SOM_GD_TELL_GUARD;a->event="raises its guard";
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
    if(g->target<3u&&v->present[g->target]&&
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

/* One general, its class (SOM_GCLASS_* of som_ecology.h). Classes not
 * built yet do nothing (the tactics layer still runs for them). */
static inline void som_gd_frame(SomGdLive *g,unsigned gclass,const SomGdView *v,unsigned long frame,SomGdAct *a){
    memset(a,0,sizeof(*a));
    switch(gclass){
    case 2u:som_gd_hunter(g,v,frame,a);break;          /* SOM_GCLASS_HUNTER */
    case 3u:som_gd_knight(g,v,frame,a);break;          /* SOM_GCLASS_KNIGHT */
    case 5u:som_gd_monk(g,v,frame,a);break;            /* SOM_GCLASS_MONK */
    default:g->hp=v->hp;break;
    }
}
#endif
