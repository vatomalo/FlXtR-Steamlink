#ifndef FLXTR_SOM_STEALTH_H
#define FLXTR_SOM_STEALTH_H
/* Darkness classes (player, 2026-12-01: "ninja and rogue should be able to
 * use darkness, necromancer and hunter too"; chosen: stealth in the dark,
 * cast darkness, snuff lights).
 *
 * - Stealth: a Ninja, Rogue, Vampire Hunter or Necromancer standing where
 *   the light (som_light.h) is low is hidden. A monster that has not been
 *   alerted does not come for a hidden hero and holds its swing. The first
 *   hit from hiding is a sneak attack (double damage) and reveals the hero.
 * - Cast darkness (Down, Down + X): a pool of shadow around the hero for
 *   SOM_SHADE_FRAMES, on any map. Heroes inside are hidden; monsters inside
 *   are blind (see no one) until struck, or until a hero stays against one
 *   for SOM_STEALTH_TOUCH_FRAMES (it is not a shield; the Ninja's smoke
 *   field of Steel and Shadow II 8.5).
 * - Snuff (Up, Up + X): the party's lanterns go out (again: back on), so a
 *   dark map gets darker for everyone; relit on the next map.
 *
 * Monsters are bent only with the measured levers of som_enemy_tactics.h:
 * the swing gauge is raised (never lowered) and the part of a native move
 * toward a hidden hero is stopped. Pure functions; the caller owns state. */
#include <stdint.h>

#define SOM_STEALTH_HIDE 150u        /* exposure below this (256 = daylight) hides */
#define SOM_STEALTH_SIGHT 128        /* px: a monster notices a visible hero this close */
#define SOM_STEALTH_TOUCH 20         /* px: brushing past a monster... */
#define SOM_STEALTH_TOUCH_FRAMES 45u /* ...this long gives a hidden hero away */
#define SOM_STEALTH_ALERT 300ul      /* frames a struck monster stays alert */
#define SOM_STEALTH_SEEN 60ul        /* frames a monster keeps a seen hero in mind */
#define SOM_STEALTH_REVEAL 120ul     /* frames a sneak attacker stays visible */
#define SOM_STEALTH_HOLD 30u         /* swing gauge held on an unaware monster */
#define SOM_SHADE_FRAMES 600ul       /* cast darkness: 10 s */
#define SOM_SHADE_RADIUS 72
#define SOM_SHADE_DEPTH 200u         /* 0-256: how much light the pool swallows */
#define SOM_SHADE_ENERGY 20u
#define SOM_SHADE_MAX 2u

static inline int som_stealth_class(unsigned cls){
    return cls==2u||cls==9u||cls==12u||cls==13u;   /* Ninja, Rogue, Hunter, Necro */
}

typedef struct {
    int x,y;                         /* world px */
    unsigned map;
    unsigned long start,until;
} SomShade;

typedef struct {
    SomShade shade[SOM_SHADE_MAX];
    int snuffed;
    unsigned snuff_map;
    unsigned exposure[3];            /* last frame's light at each hero, 256 = 1.0 */
    unsigned long reveal_until[3];
    unsigned long alert_until[3],seen_until[3];
    unsigned touch[3];               /* frames a hidden hero has brushed foe k */
    uint8_t touch_hero[3];            /* one-based identity of the contact */
    uint32_t foe_gen[3];              /* combat actor generation; never inherit awareness */
    uint16_t foe_hp[3];
    uint8_t unaware[3];              /* foe k is being held this frame */
} SomStealth;

/* Recycled monster slots and new maps must start unaware, not inherit the
 * previous occupant's alert, contact, or sneak-attack eligibility. */
static inline void som_stealth_foe_identity(SomStealth *st,unsigned k,uint32_t gen){
    if(k>=3u||st->foe_gen[k]==gen)return;
    st->foe_gen[k]=gen;st->alert_until[k]=st->seen_until[k]=0;
    st->touch[k]=st->touch_hero[k]=0;st->foe_hp[k]=0;st->unaware[k]=0;
}

/* 0-256 weight of a shade pool at a point: 256 at the centre, soft rim. */
static inline unsigned som_shade_weight(const SomShade *s,int x,int y,unsigned long frame){
    if(!s->until||frame>=s->until)return 0u;
    const int dx=x-s->x,dy=y-s->y,r2=SOM_SHADE_RADIUS*SOM_SHADE_RADIUS,d2=dx*dx+dy*dy;
    if(d2>=r2)return 0u;
    unsigned w=d2*4<r2?256u:(unsigned)((r2-d2)*256/(r2-r2/4));  /* flat core, falloff outside half radius */
    /* grows over 12 frames, thins over the last 30 */
    const unsigned long age=frame-s->start,left=s->until-frame;
    if(age<12ul)w=w*(unsigned)age/12u;
    if(left<30ul)w=w*(unsigned)left/30u;
    return w>256u?256u:w;
}

/* Strongest pool over a point on this map. */
static inline unsigned som_shade_at(const SomStealth *st,unsigned map,int x,int y,unsigned long frame){
    unsigned best=0;
    for(unsigned i=0;i<SOM_SHADE_MAX;i++){
        if(st->shade[i].map!=map)continue;
        const unsigned w=som_shade_weight(&st->shade[i],x,y,frame);
        if(w>best)best=w;
    }
    return best;
}

/* Light left after the pools: exposure * (1 - depth * weight). */
static inline unsigned som_shade_dim(unsigned light,unsigned weight){
    return light*(256u-(SOM_SHADE_DEPTH*weight>>8))>>8;
}

static inline void som_shade_cast(SomStealth *st,unsigned map,int x,int y,unsigned long frame){
    unsigned pick=0;
    for(unsigned i=0;i<SOM_SHADE_MAX;i++){
        if(!st->shade[i].until||frame>=st->shade[i].until){pick=i;break;}
        if(st->shade[i].until<st->shade[pick].until)pick=i;   /* replace the oldest */
    }
    SomShade *s=&st->shade[pick];
    s->x=x;s->y=y;s->map=map;s->start=frame;s->until=frame+SOM_SHADE_FRAMES;
}

static inline int som_stealth_hidden(const SomStealth *st,unsigned who,unsigned cls,unsigned long frame){
    return who<3u&&som_stealth_class(cls)&&frame>=st->reveal_until[who]&&
           st->exposure[who]<SOM_STEALTH_HIDE;
}

/* One monster's awareness this frame. hidden[h]: hero h hidden; d[h]: px
 * to hero h (negative: not on its layer / not there); blind: inside a pool;
 * lost_hp: the monster was struck this frame. Returns 1 when the monster is
 * unaware and the nearest hero in sight is a hidden one: hold it. */
static inline int som_stealth_foe(SomStealth *st,unsigned k,const int hidden[3],const int d[3],
                                  int blind,int lost_hp,unsigned long frame){
    if(lost_hp)st->alert_until[k]=frame+SOM_STEALTH_ALERT;
    int near=-1,best=0x7FFF;
    for(unsigned h=0;h<3u;h++){
        if(d[h]<0||d[h]>SOM_STEALTH_SIGHT)continue;
        if(!hidden[h]&&!blind)st->seen_until[k]=frame+SOM_STEALTH_SEEN;   /* in plain view */
        if(d[h]<best){best=d[h];near=(int)h;}
    }
    if(near>=0&&(hidden[near]||blind)&&best<=SOM_STEALTH_TOUCH){
        /* Even blind in a pool (smoke, 8.5): a hero who stays against it is
         * found. The pool hides, it is not a shield (12-04). */
        if(st->touch_hero[k]!=(unsigned)near+1u){st->touch_hero[k]=(uint8_t)(near+1);st->touch[k]=0;}
        if(st->touch[k]<SOM_STEALTH_TOUCH_FRAMES)st->touch[k]++;
        if(st->touch[k]>=SOM_STEALTH_TOUCH_FRAMES)st->seen_until[k]=frame+SOM_STEALTH_SEEN;
    }else {st->touch[k]=0;st->touch_hero[k]=0;}
    const int aware=frame<st->alert_until[k]||frame<st->seen_until[k];
    st->unaware[k]=(uint8_t)(near>=0&&!aware&&(hidden[near]||blind));
    return st->unaware[k];
}

/* A struck, unaware monster and a hidden attacker: double damage. */
static inline unsigned som_stealth_sneak_bonus(unsigned hp_lost){
    return hp_lost>255u?255u:hp_lost;
}

/* One ambush breaks concealment immediately, including other blows in this
 * same game frame. The caller passes only an independently attributed hit.
 * Visibility, distance and the previous awareness state are all required. */
static inline unsigned som_stealth_ambush(SomStealth *st,unsigned k,unsigned hero,
                                         int hidden,int distance,unsigned damage,unsigned long frame){
    if(k>=3u||hero>=3u||!st->unaware[k]||!hidden||distance<0||distance>64||!damage||
       frame<st->reveal_until[hero])return 0;
    st->reveal_until[hero]=frame+SOM_STEALTH_REVEAL;
    st->alert_until[k]=frame+SOM_STEALTH_ALERT;
    return som_stealth_sneak_bonus(damage);
}
#endif
