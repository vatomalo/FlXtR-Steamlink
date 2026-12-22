/* Discipline experience from verified play (classless, learn by doing).
 *
 * The proxy calls som_disc_award (src/som_disciplines.h) only for events it
 * has confirmed in WRAM, never for button presses:
 *   - a weapon hit: a live monster lost HP after the hero's swing; it trains
 *     the discipline that owns the weapon (the chosen class first),
 *   - a hit that switched weapons mid-chain: Weapon Flow as well,
 *   - a dodge with a monster close enough to have hit (a real near miss),
 *   - a hostile spell whose target lost HP,
 *   - a shadow clone explosion that caught a monster, a substitution,
 *   - a familiar strike (Summoning).
 * Empty space and invulnerable targets lose no HP, so they teach nothing.
 * Farming one kind of monster fades: each species keeps a recent count and
 * the award shrinks as 8 / (8 + count) until it stops (count 64); a minute
 * without that species resets it. Pure functions, no I/O. */
#ifndef FLXTR_SOM_XP_H
#define FLXTR_SOM_XP_H
#include <stdint.h>
#include <string.h>
#include "som_disciplines.h"

#define SOM_XP_HIT 10u
#define SOM_XP_FLOW 8u
#define SOM_XP_DODGE 15u
#define SOM_XP_SPELL 15u
#define SOM_XP_CLONE 20u
#define SOM_XP_FAMILIAR 4u
#define SOM_XP_SPECIES 8u
#define SOM_XP_RESET_FRAMES 3600ul      /* a minute without that species */
#define SOM_XP_STOP_COUNT 64u
#define SOM_XP_SPELL_WINDOW 240ul       /* frames for a cast to land */
#define SOM_XP_NEAR_MISS_PX 24          /* monster this close during a dodge */

enum {SOM_DISC_SWORD=0,SOM_DISC_MARTIAL=1,SOM_DISC_NINJUTSU=2,SOM_DISC_MAGIC=3,
      SOM_DISC_SUMMONING=6,SOM_DISC_SUPPORT=7,SOM_DISC_FLOW=8,SOM_DISC_ARCHERY=11};

/* Which discipline a weapon trains: the chosen class when it uses that
 * weapon (class_weapons = its two weapon types), else the weapon's home. */
static inline unsigned som_xp_weapon_discipline(unsigned weapon,unsigned selected,
                                                const uint8_t class_weapons[2]){
    if(selected<SOM_DISCIPLINE_COUNT&&class_weapons&&
       (class_weapons[0]==weapon||class_weapons[1]==weapon))return selected;
    static const uint8_t home[8]={
        SOM_DISC_MARTIAL,  /* glove */
        SOM_DISC_SWORD,    /* sword */
        SOM_DISC_SWORD,    /* axe */
        SOM_DISC_MARTIAL,  /* spear */
        SOM_DISC_SUPPORT,  /* whip */
        SOM_DISC_ARCHERY,  /* bow */
        SOM_DISC_NINJUTSU, /* boomerang / shuriken */
        SOM_DISC_ARCHERY,  /* javelin */
    };
    return weapon<8u?home[weapon]:SOM_DISC_SWORD;
}
/* Spells train the chosen class when it casts, else Magic. */
static inline unsigned som_xp_spell_discipline(unsigned selected){
    return selected<SOM_DISCIPLINE_COUNT?selected:SOM_DISC_MAGIC;
}

typedef struct {
    uint8_t species[SOM_XP_SPECIES];
    uint8_t count[SOM_XP_SPECIES];
    unsigned long last[SOM_XP_SPECIES];
} SomXpDecay;

/* The award for `base` against monster `species` now; updates the count. */
static inline unsigned som_xp_scaled(SomXpDecay *d,unsigned species,unsigned base,
                                     unsigned long frame){
    unsigned slot=SOM_XP_SPECIES,oldest=0;
    for(unsigned i=0;i<SOM_XP_SPECIES;i++){
        if(d->last[i]&&d->species[i]==(uint8_t)species){slot=i;break;}
        if(!d->last[i]||d->last[i]<d->last[oldest])oldest=i;
    }
    if(slot==SOM_XP_SPECIES){
        slot=oldest;d->species[slot]=(uint8_t)species;d->count[slot]=0;
    }else if(frame-d->last[slot]>SOM_XP_RESET_FRAMES)d->count[slot]=0;
    const unsigned count=d->count[slot];
    d->last[slot]=frame?frame:1u;
    if(count<255u)d->count[slot]=(uint8_t)(count+1u);
    if(count>=SOM_XP_STOP_COUNT)return 0;
    const unsigned amount=base*8u/(8u+count);
    return amount?amount:1u;
}
/* Distinct, non-zero event ids per frame and kind for som_disc_award. */
static inline uint64_t som_xp_event(unsigned long frame,unsigned kind){
    return (((uint64_t)frame+1u)<<4)|(uint64_t)(kind&15u);
}

/* ---- Anti-farming (roadmap B6, docs/SOM-PROGRESSION.md section 3) --------
 *
 * Confirmed-hit ledger. An award against a monster waits here until that
 * monster (the same occupant: slot and combat generation) really lost HP
 * below what it had before the blow, or was defeated. Damage the proxy only
 * queued (+0x1F1) is not enough: an invulnerable target takes the queue and
 * loses nothing, so it teaches nothing. The occupant leaving without a
 * defeat, or SOM_XPL_WINDOW frames without HP lost, withholds the award.
 * Targets the hero's own side made (familiar, raised undead, a mind-
 * controlled monster: the familiar slot) are refused at once. One entry per
 * (discipline, kind, slot, occupant, frame): the same blow is never paid
 * twice. The ledger is emptied when a save state loads. */
#define SOM_XPL_CAP 12u
#define SOM_XPL_WINDOW 90ul             /* frames for a queued blow to land */
typedef struct {
    uint8_t used,discipline,kind,slot,species,style;
    uint8_t who;                 /* the hero it pays (2026-12-22: levels are per hero) */
    uint16_t base,hp_before;
    uint32_t gen;
    unsigned long frame;
    const char *why;
} SomXpPending;
typedef struct {
    SomXpPending p[SOM_XPL_CAP];
    uint32_t confirmed,withheld,refused,full;
} SomXpLedger;
enum {SOM_XPL_WAIT,SOM_XPL_CONFIRMED,SOM_XPL_WITHHELD};
enum {SOM_XPL_ADDED=1,SOM_XPL_DUPLICATE=0,SOM_XPL_OWN_SIDE=-1,SOM_XPL_NO_ROOM=-2,SOM_XPL_BAD=-3};
static inline void som_xpl_clear(SomXpLedger *l){memset(l,0,sizeof(*l));}
static inline int som_xpl_add_by(SomXpLedger *l,unsigned who,unsigned discipline,unsigned base,unsigned kind,
                                 unsigned slot,unsigned species,uint32_t gen,unsigned hp_before,int own_side,
                                 int style,unsigned long frame,const char *why){
    if(!l||who>2u||discipline>=SOM_DISCIPLINE_COUNT||slot>2u||!base)return SOM_XPL_BAD;
    if(own_side){l->refused++;return SOM_XPL_OWN_SIDE;}
    int free_at=-1;
    for(unsigned i=0;i<SOM_XPL_CAP;i++){
        const SomXpPending *e=&l->p[i];
        if(!e->used){if(free_at<0)free_at=(int)i;continue;}
        if(e->who==who&&e->discipline==discipline&&e->kind==kind&&e->slot==slot&&e->gen==gen&&e->frame==frame)
            return SOM_XPL_DUPLICATE;
    }
    if(free_at<0){l->full++;return SOM_XPL_NO_ROOM;}
    SomXpPending *e=&l->p[free_at];
    e->used=1;e->who=(uint8_t)who;e->discipline=(uint8_t)discipline;e->kind=(uint8_t)kind;e->slot=(uint8_t)slot;
    e->species=(uint8_t)species;e->style=(uint8_t)(style!=0);e->base=(uint16_t)(base>0xFFFFu?0xFFFFu:base);
    e->hp_before=(uint16_t)(hp_before>0xFFFFu?0xFFFFu:hp_before);e->gen=gen;e->frame=frame;e->why=why;
    return SOM_XPL_ADDED;
}
static inline int som_xpl_add(SomXpLedger *l,unsigned discipline,unsigned base,unsigned kind,unsigned slot,
                              unsigned species,uint32_t gen,unsigned hp_before,int own_side,int style,
                              unsigned long frame,const char *why){
    return som_xpl_add_by(l,0u,discipline,base,kind,slot,species,gen,hp_before,own_side,style,frame,why);
}
/* gen_now: the slot's occupant now; hp_now its HP; defeated: that very
 * occupant (e->gen) was defeated since the blow. */
static inline int som_xpl_judge(const SomXpPending *e,uint32_t gen_now,unsigned hp_now,int defeated,
                                unsigned long frame){
    if(defeated)return SOM_XPL_CONFIRMED;
    if(gen_now!=e->gen)return SOM_XPL_WITHHELD;          /* gone without a defeat */
    if(hp_now<e->hp_before)return SOM_XPL_CONFIRMED;
    return frame-e->frame>=SOM_XPL_WINDOW?SOM_XPL_WITHHELD:SOM_XPL_WAIT;
}
/* The event id an entry pays with: distinct per blow (frame, slot, kind),
 * apart from som_xp_event's ids by the top bit. */
static inline uint64_t som_xpl_event(const SomXpPending *e){
    return (1ull<<63)|(((uint64_t)e->frame+1u)<<8)|((uint64_t)(e->slot+1u)<<4)|(uint64_t)(e->kind&15u);
}

/* Evasion awards (near miss, substitution) need a monster that can hurt
 * the hero right there, and pay once per monster occupant per
 * SOM_XP_REPEAT_FRAMES: dodging again and again beside one idle monster
 * teaches nothing more. */
#define SOM_XP_REPEAT_FRAMES 300ul
#define SOM_XP_REPEAT_SLOTS 8u
typedef struct {uint8_t used,kind,slot;uint32_t gen;unsigned long frame;} SomXpSeen;
typedef struct {SomXpSeen s[SOM_XP_REPEAT_SLOTS];} SomXpRepeat;
static inline int som_xp_repeat_ok(SomXpRepeat *r,unsigned kind,unsigned slot,uint32_t gen,unsigned long frame){
    int at=-1,oldest=0;
    for(unsigned i=0;i<SOM_XP_REPEAT_SLOTS;i++){
        const SomXpSeen *x=&r->s[i];
        if(x->used&&x->kind==kind&&x->slot==slot&&x->gen==gen){at=(int)i;break;}
        if(!x->used||(r->s[oldest].used&&x->frame<r->s[oldest].frame))oldest=(int)i;
    }
    if(at>=0&&frame-r->s[at].frame<SOM_XP_REPEAT_FRAMES)return 0;
    SomXpSeen *x=&r->s[at>=0?at:oldest];
    x->used=1;x->kind=(uint8_t)kind;x->slot=(uint8_t)slot;x->gen=gen;x->frame=frame;
    return 1;
}

/* Healing teaches only what it really gave back: nothing for a target at
 * full HP (or down: that is a revival), else the HP restored. */
static inline unsigned som_xp_heal_gain(unsigned hp,unsigned max,unsigned amount){
    if(!hp||hp>=max)return 0;
    return amount<max-hp?amount:max-hp;
}
#endif
