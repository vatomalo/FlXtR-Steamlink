#ifndef FLXTR_SOM_TANDEM_H
#define FLXTR_SOM_TANDEM_H
/* Tandem techniques: two heroes on one monster.
 *
 * Blows of different heroes in turn on the same monster build a chain. Three
 * changes of hand make an opening of a second and a half; the next blow of a
 * hero who is PLAYED strikes with the partner. So companions can set one up,
 * and only a player can take it. What it does comes from the two classes: each
 * brings its own half. One tandem in ten seconds for the whole party.
 * Pure rules, no game memory. */
#include <stdint.h>
#include <string.h>

#define STD_SLOTS 3u
#define STD_CHAIN 75u        /* frames between two blows of one chain */
#define STD_LINKS 3u
#define STD_OPEN 90u
#define STD_REST 600u
#define STD_NONE 255u
enum {STD_BLADE,STD_FIST,STD_SHADOW,STD_ARCANE,STD_LIGHT,STD_SHOT,STD_ROLES};
enum {STD_NOTHING,STD_OPENED,STD_STRUCK};

static inline unsigned std_role(unsigned cls){
    static const uint8_t r[16]={STD_BLADE,STD_FIST,STD_SHADOW,STD_ARCANE,STD_LIGHT,STD_ARCANE,STD_ARCANE,STD_LIGHT,
        STD_BLADE,STD_SHADOW,STD_BLADE,STD_SHOT,STD_SHOT,STD_ARCANE,STD_SHOT,STD_ARCANE};
    return cls<16u?r[cls]:STD_BLADE;                 /* a hero without a class fights with a blade */
}
static inline const char *std_name(unsigned a,unsigned b){
    static const char *const n[STD_ROLES][STD_ROLES]={
        {"Crossed Steel","Hammer and Blade","Cloak and Sword","Spellblade","Oath Strike","Pinned and Cut"},
        {NULL,"Twin Dragons","Unseen Fist","Thunder Palm","Blessed Fist","Bolt and Break"},
        {NULL,NULL,"Two Shadows","Night Flare","Dusk and Dawn","Silent Volley"},
        {NULL,NULL,NULL,"Resonance","Starlight","Arcane Barrage"},
        {NULL,NULL,NULL,NULL,"Shared Prayer","Guiding Star"},
        {NULL,NULL,NULL,NULL,NULL,"Crossfire"}};
    if(a>=STD_ROLES||b>=STD_ROLES)return "Tandem";
    return a<b?n[a][b]:n[b][a];
}
typedef struct {
    unsigned damage;                                 /* on the monster */
    unsigned around;                                 /* on others within 56 px */
    unsigned slow;                                   /* frames at half speed */
    unsigned heal;                                   /* per cent of full health, both heroes */
    unsigned rest;                                   /* until the next tandem */
    unsigned meter;                                  /* ultimate, both heroes */
} StdBlow;
static inline StdBlow std_blow(unsigned a,unsigned b,unsigned level){
    StdBlow s={24u+3u*(level>99u?99u:level),0,0,0,STD_REST,0};
    const unsigned full=s.damage,role[2]={a,b};
    for(unsigned i=0;i<2u;i++)switch(role[i]){
        case STD_BLADE:s.damage+=full/4u;break;
        case STD_FIST:s.slow+=60u;break;
        case STD_SHADOW:s.meter+=10u;break;
        case STD_ARCANE:s.around+=full/3u;break;
        case STD_LIGHT:s.heal+=6u;break;
        default:s.rest-=150u;break;
    }
    return s;
}
typedef struct {
    struct {uint32_t gen;unsigned long at,open;uint8_t last,mate,links;} m[STD_SLOTS];
    unsigned long ready,now;
    uint32_t opened,struck;
} SomTandem;
static inline void std_reset(SomTandem *t){
    memset(t,0,sizeof(*t));
    for(unsigned k=0;k<STD_SLOTS;k++)t->m[k].last=t->m[k].mate=STD_NONE;
}
static inline int std_open(const SomTandem *t,unsigned k,unsigned long now){
    return k<STD_SLOTS&&t->m[k].open>now&&t->m[k].mate!=STD_NONE;
}
/* A blow of hero `who` landed on monster place `k`. STD_STRUCK: this one is the
 * tandem, *mate is the partner. */
static inline int std_hit(SomTandem *t,unsigned k,uint32_t gen,unsigned who,int played,unsigned long now,unsigned *mate){
    if(k>=STD_SLOTS||who>=3u)return STD_NOTHING;
    if(now<t->now)std_reset(t);                      /* another state was loaded */
    t->now=now;
    if(t->m[k].gen!=gen||t->m[k].last==STD_NONE||(now-t->m[k].at>STD_CHAIN&&t->m[k].open<=now)){
        t->m[k].gen=gen;t->m[k].links=0;t->m[k].open=0;t->m[k].mate=STD_NONE;
        t->m[k].last=(uint8_t)who;t->m[k].at=now;return STD_NOTHING;
    }
    t->m[k].at=now;
    if(t->m[k].last!=who){t->m[k].mate=t->m[k].last;t->m[k].last=(uint8_t)who;if(t->m[k].links<200u)t->m[k].links++;}
    if(t->m[k].open>now){
        if(!played||t->m[k].mate==who)return STD_NOTHING;
        *mate=t->m[k].mate;t->m[k].open=0;t->m[k].links=0;t->struck++;return STD_STRUCK;
    }
    if(t->m[k].links<STD_LINKS||now<t->ready)return STD_NOTHING;
    t->m[k].open=now+STD_OPEN;t->m[k].links=0;t->opened++;return STD_OPENED;
}
static inline void std_rest(SomTandem *t,unsigned rest,unsigned long now){t->ready=now+rest;}
#endif
