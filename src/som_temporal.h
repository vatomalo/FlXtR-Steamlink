/* Time effects on monsters: the Monk's bullet time, made per monster slot.
 *
 * How time is bent (measured with bullet time, 2026-11-27): after each
 * emulated frame a "held" monster is put back where it stood and its attack
 * gauge (+0x1ED, counting down) loses that frame's step. Its animation still
 * plays, but it neither moves nor gets to attack sooner. The game, the
 * heroes, the music and the UI run as ever; the emulator is never slowed.
 * SNES Secret of Mana has no per-entity clock, so that is the only reliable
 * lever: a monster already inside an attack still finishes it.
 *
 * World time (bullet time) holds every monster on odd frames of its
 * countdown, exactly as som_bullet_world always did. A slot effect has a
 * speed in percent (0 frozen, 50 half, 100 none), an owner hero, a duration
 * and a priority; the slowest effect on a slot wins, a weaker one never cuts
 * a stronger one short. Freezes are capped: at most SOM_TIME_FREEZE_MAX
 * frozen frames in a row, then the slot is immune to freezing for
 * SOM_TIME_IMMUNE frames, so no combination of perks can lock a monster
 * forever. A recycled slot (another species id) drops its effects.
 * Pure: no I/O, no WRAM; the proxy does the holding. */
#ifndef FLXTR_SOM_TEMPORAL_H
#define FLXTR_SOM_TEMPORAL_H
#include <stdint.h>
#include <string.h>

#define SOM_TIME_SLOTS 3u
#define SOM_TIME_FREEZE_MAX 90u      /* 1.5 s frozen at most in one go */
#define SOM_TIME_IMMUNE 180u         /* then 3 s that cannot be frozen */
#define SOM_TIME_BOSS_FREEZE 20u     /* a boss is frozen a third of a second at most */
#define SOM_TIME_NO_OWNER 0xFFu

typedef struct {
    uint8_t speed;           /* percent: 0 frozen .. 99; 100 = no effect */
    uint8_t owner;           /* hero who cast it */
    uint8_t id;              /* monster species id when cast (slot recycle check) */
    uint16_t frames;         /* left */
    uint16_t frozen_run;     /* frames frozen in a row */
    uint16_t immune;         /* frames left that cannot be frozen */
    uint16_t acc;            /* speed accumulator for partial speeds */
} SomTimeSlot;

/* Independent owner layers, shared target clock and freeze immunity.
 * The strongest active layer wins; weaker layers keep their own duration. */
typedef struct {uint8_t speed;uint16_t frames;} SomTimeLayer;
typedef struct {
    unsigned world;
    SomTimeSlot slot[SOM_TIME_SLOTS];
    SomTimeLayer layer[SOM_TIME_SLOTS][4]; /* 3 heroes + unowned effects */
    uint8_t identified[SOM_TIME_SLOTS];
} SomTemporal;

static inline void som_time_reset(SomTemporal *t){if(t)memset(t,0,sizeof(*t));}
static inline void som_time_world(SomTemporal *t,unsigned frames){if(t&&frames>t->world)t->world=frames;}
static inline unsigned som_time_world_extend(SomTemporal *t,unsigned frames,unsigned max_total){
    if(!t||!t->world||t->world>=max_total)return 0;
    unsigned add=frames<max_total-t->world?frames:max_total-t->world;
    t->world+=add;return add;
}
static inline void som_time_sync(SomTemporal *t,unsigned k,uint8_t id){
    if(!t->identified[k]||t->slot[k].id!=id){
        memset(&t->slot[k],0,sizeof(t->slot[k]));
        memset(t->layer[k],0,sizeof(t->layer[k]));
        t->slot[k].id=id;t->slot[k].speed=100;t->slot[k].owner=SOM_TIME_NO_OWNER;
        t->identified[k]=1;
    }
}
static inline void som_time_resolve(SomTemporal *t,unsigned k){
    SomTimeSlot *s=&t->slot[k];
    s->speed=100;s->frames=0;s->owner=SOM_TIME_NO_OWNER;
    for(unsigned i=0;i<4;i++){
        const SomTimeLayer *e=&t->layer[k][i];
        if(e->frames&&(e->speed<s->speed||(e->speed==s->speed&&e->frames>s->frames))){
            s->speed=e->speed;s->frames=e->frames;s->owner=i<3?i:SOM_TIME_NO_OWNER;
        }
    }
}
static inline int som_time_apply(SomTemporal *t,unsigned k,unsigned speed,unsigned frames,
                                 unsigned owner,uint8_t id,int boss){
    if(!t||k>=SOM_TIME_SLOTS||!frames||speed>=100u)return 0;
    som_time_sync(t,k,id);
    SomTimeSlot *s=&t->slot[k];
    if(!speed){
        if(s->immune)return 0;
        unsigned cap=boss?SOM_TIME_BOSS_FREEZE:SOM_TIME_FREEZE_MAX;
        if(s->frozen_run>=cap)return 0;
        if(frames>cap-s->frozen_run)frames=cap-s->frozen_run;
    }
    SomTimeLayer *e=&t->layer[k][owner<3?owner:3];
    if(e->frames&&e->speed<speed)return 0;
    if(e->frames&&e->speed==speed&&e->frames>=frames)return 1;
    e->speed=(uint8_t)speed;e->frames=(uint16_t)(frames>65535u?65535u:frames);
    som_time_resolve(t,k);return 1;
}
static inline void som_time_clear_owner(SomTemporal *t,unsigned k,unsigned owner,unsigned speed){
    if(!t||k>=SOM_TIME_SLOTS)return;
    SomTimeLayer *e=&t->layer[k][owner<3?owner:3];
    if(e->frames&&e->speed==speed){e->frames=0;som_time_resolve(t,k);}
}
static inline void som_time_clear(SomTemporal *t,unsigned k){
    if(!t||k>=SOM_TIME_SLOTS)return;
    if(t->slot[k].speed==0)t->slot[k].immune=SOM_TIME_IMMUNE;
    memset(t->layer[k],0,sizeof(t->layer[k]));som_time_resolve(t,k);
}
static inline void som_time_forget(SomTemporal *t,unsigned k){
    if(!t||k>=SOM_TIME_SLOTS)return;
    memset(&t->slot[k],0,sizeof(t->slot[k]));memset(t->layer[k],0,sizeof(t->layer[k]));
    t->identified[k]=0;
}
static inline unsigned som_time_speed(const SomTemporal *t,unsigned k,uint8_t id){
    if(!t||k>=SOM_TIME_SLOTS)return 100u;
    const SomTimeSlot *s=&t->slot[k];
    unsigned v=s->frames&&s->id==id?s->speed:100u;
    if(t->world&&v>50u)v=50u;
    return v;
}
static inline int som_time_frozen(const SomTemporal *t,unsigned k,uint8_t id){return som_time_speed(t,k,id)==0u;}
static inline int som_time_hold(SomTemporal *t,unsigned k,uint8_t id){
    if(!t||k>=SOM_TIME_SLOTS)return 0;
    som_time_sync(t,k,id);
    SomTimeSlot *s=&t->slot[k];
    if(!s->frames)return t->world&&((t->world-1u)&1u);
    unsigned v=som_time_speed(t,k,id);
    if(!v)return 1;
    s->acc=(uint16_t)(s->acc+v);
    if(s->acc>=100u){s->acc-=100u;return 0;}
    return 1;
}
static inline unsigned som_time_tick(SomTemporal *t){
    if(!t)return 0;
    unsigned ended=0;
    if(t->world)t->world--;
    for(unsigned k=0;k<SOM_TIME_SLOTS;k++){
        SomTimeSlot *s=&t->slot[k];
        if(s->immune)s->immune--;
        const int active=s->frames!=0,frozen=active&&s->speed==0;
        if(frozen)s->frozen_run++;
        for(unsigned i=0;i<4;i++){
            SomTimeLayer *e=&t->layer[k][i];
            if(e->frames)e->frames--;
            if(e->speed==0&&s->frozen_run>=SOM_TIME_FREEZE_MAX)e->frames=0;
        }
        som_time_resolve(t,k);
        if(frozen&&s->speed!=0){s->immune=SOM_TIME_IMMUNE;s->frozen_run=0;}
        if(active&&!s->frames){s->acc=0;ended|=1u<<k;}
    }
    return ended;
}
static inline int som_time_active(const SomTemporal *t){
    if(!t)return 0;
    if(t->world)return 1;
    for(unsigned k=0;k<SOM_TIME_SLOTS;k++)if(t->slot[k].frames||t->slot[k].immune)return 1;
    return 0;
}
static inline int som_time_owned(const SomTemporal *t,unsigned owner){
    if(!t)return 0;
    for(unsigned k=0;k<SOM_TIME_SLOTS;k++)if(t->layer[k][owner<3?owner:3].frames)return 1;
    return 0;
}
#endif
