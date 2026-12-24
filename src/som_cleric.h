#ifndef FLXTR_SOM_CLERIC_H
#define FLXTR_SOM_CLERIC_H
/* The Cleric's B (player, 2026-12-24). Never a punch. In this order:
 *   an ally in reach is hurt      -> Healing Touch on the one worst off
 *   a fight, an ally unshielded   -> a small shield
 *   a monster not yet marked      -> Judgement: heroes who hit it heal
 *   a marked monster, or undead   -> Smite: a small holy light, from afar
 *   nothing of that, self hurt    -> a small self heal
 *   else nothing, and no MP is spent.
 * Healing comes first, so the class stays a healer; the light is what lets
 * a Cleric alone finish a fight. Pure rules; the live half is in the proxy. */
#include <stdint.h>
#define CLERIC_ALLIES 3u
#define CLERIC_FOES 3u
#define CLERIC_ALLY_REACH 72
#define CLERIC_FOE_REACH 100
#define CLERIC_SMITE_REST 60u        /* frames between two lights; healing never waits */
#define CLERIC_SHIELD_FRAMES 600u
enum { CLERIC_NONE, CLERIC_HEAL, CLERIC_SHIELD, CLERIC_JUDGE, CLERIC_SMITE, CLERIC_SELF };
typedef struct {int ok,distance;unsigned hp,max;int shielded;} SomClericAlly;    /* ok: alive, not the Cleric */
typedef struct {int ok,distance,judged,undead;} SomClericFoe;
typedef struct {
    SomClericAlly ally[CLERIC_ALLIES];
    SomClericFoe foe[CLERIC_FOES];
    unsigned hp,max,mp,max_mp;
    int smite_ready;
    int companion;     /* played by the computer: heals under 80 %, keeps half the MP for healing */
} SomClericView;
typedef struct {int what;unsigned target;} SomClericChoice;

static inline SomClericChoice som_cleric_choose(const SomClericView *v){
    SomClericChoice c={CLERIC_NONE,0u};
    int best=-1;
    for(unsigned k=0;k<CLERIC_ALLIES;k++){
        const SomClericAlly *a=&v->ally[k];
        if(!a->ok||!a->hp||!a->max||a->distance>CLERIC_ALLY_REACH)continue;
        if(v->companion?a->hp*10u>=a->max*8u:a->hp>=a->max)continue;
        if(best<0||(uint64_t)a->hp*v->ally[best].max<(uint64_t)v->ally[best].hp*a->max)best=(int)k;
    }
    if(best>=0){c.what=CLERIC_HEAL;c.target=(unsigned)best;return c;}
    int near=-1;
    for(unsigned k=0;k<CLERIC_FOES;k++){
        const SomClericFoe *f=&v->foe[k];
        if(f->ok&&f->distance<=CLERIC_FOE_REACH&&(near<0||f->distance<v->foe[near].distance))near=(int)k;
    }
    const int spare=!v->companion||!v->max_mp||v->mp*2u>v->max_mp;
    if(near>=0&&spare){
        for(unsigned k=0;k<CLERIC_ALLIES;k++){          /* the frailest first */
            const SomClericAlly *a=&v->ally[k];
            if(!a->ok||!a->hp||!a->max||a->shielded||a->distance>CLERIC_ALLY_REACH)continue;
            if(best<0||a->max<v->ally[best].max)best=(int)k;
        }
        if(best>=0){c.what=CLERIC_SHIELD;c.target=(unsigned)best;return c;}
        c.target=(unsigned)near;
        if(!v->foe[near].judged&&!v->foe[near].undead){c.what=CLERIC_JUDGE;return c;}
        if(v->smite_ready){c.what=CLERIC_SMITE;return c;}
        c.target=0u;return c;
    }
    if(near<0&&!v->companion&&v->hp&&v->hp<v->max)c.what=CLERIC_SELF;
    return c;
}
/* Half as much again on someone under a quarter of their HP. */
static inline unsigned som_cleric_heal(unsigned base,unsigned hp,unsigned max){
    return hp*4u<max?base*3u/2u:base;
}
static inline unsigned som_cleric_smite(unsigned bolt,int undead){
    const unsigned d=bolt*3u/4u;
    return (d?d:1u)*(undead?2u:1u);
}

/* The shield: takes the next blows' damage up to its size, or runs out. A
 * second one renews it, it never adds up. */
typedef struct {unsigned left;unsigned long until;} SomClericShield;
static inline unsigned som_cleric_shield_size(unsigned max_hp,unsigned level){return max_hp/12u+level/4u+2u;}
static inline int som_cleric_shield_up(const SomClericShield *s,unsigned long now){return s->left&&now<s->until;}
static inline unsigned som_cleric_shield_take(SomClericShield *s,unsigned long now,unsigned damage){
    if(!som_cleric_shield_up(s,now)){s->left=0;return 0u;}
    const unsigned back=damage<s->left?damage:s->left;
    s->left-=back;return back;
}
#endif
