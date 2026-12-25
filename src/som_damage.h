#ifndef FLXTR_SOM_DAMAGE_H
#define FLXTR_SOM_DAMAGE_H
/* The one way the proxy queues damage on a combat actor (Phase F-I 3.3):
 * the game's own pending-damage byte +0x1F1 (the target flinches and dies the
 * game's way), plus who did it. Every writer (techniques, clones, familiar,
 * bolts, Mentalist, raids, bonuses) goes through som_damage_queue so the
 * shared combat events (som_combat_events.h) know the owner and never count
 * the amount again as a native hit. The proxy installs som_damage_hook;
 * without it (unit tests) only the byte is written. */
#include <stdint.h>

#define SOM_DMG_NOBODY 0xFFu      /* owner unknown (never guessed) */
enum {
    SOM_ABIL_NONE,
    SOM_ABIL_CLONE_BLAST,     /* Kage Bunshin / Shunshin clone explosion */
    SOM_ABIL_FAMILIAR,
    SOM_ABIL_MAGE_BOLT,
    SOM_ABIL_MENTALIST,
    SOM_ABIL_RAID,            /* a raid champion: an enemy's damage */
    SOM_ABIL_ARSENAL_BONUS,   /* a Twin Arsenal technique's first-hit bonus */
    SOM_ABIL_BACKSTAB,
    SOM_ABIL_GUARD_COUNTER,   /* Iai / counter palm on a guarded hit */
    SOM_ABIL_TIGER_DROP,
    SOM_ABIL_CLASS_ATTACK,    /* a caster class's B (petal, orbs, chain...) */
    SOM_ABIL_FUMA,
    SOM_ABIL_ISSEN,
    SOM_ABIL_ALLY_TECH,       /* an AI companion's technique */
    SOM_ABIL_HUNDRED_FISTS,
    SOM_ABIL_INTERCEPT,
    SOM_ABIL_SHADOW_EXCHANGE,
    SOM_ABIL_PSI_REFLECT,
    SOM_ABIL_SHURIKEN,
    SOM_ABIL_OBJECT,          /* a thrown or falling world object */
    SOM_ABIL_STRING,          /* a string / blade move's own extra damage */
    SOM_ABIL_GENERAL_STRIKE,  /* a general's discipline strike (on a hero) */
    SOM_ABIL_GENERAL_GUARD,   /* a general's guard taking a blow back (refund) */
    SOM_ABIL_SNEAK,           /* the stealth sneak-attack bonus */
    SOM_ABIL_PARRY,           /* a Swordsman's timed parry taking a blow back (refund) */
    SOM_ABIL_GENERAL_SUPPORT, /* a general's support: a heal, a ward's refund */
    SOM_ABIL_TANDEM,          /* two heroes together (som_tandem.h) */
    SOM_ABIL_OTHER,
    SOM_ABIL_COUNT
};
static const char *const som_abil_names[SOM_ABIL_COUNT]={"native","clone blast","familiar","mage bolt",
    "mentalist","raid","arsenal bonus","backstab","guard counter","tiger drop","class attack","fuma","issen",
    "ally tech","hundred fists","intercept","shadow exchange","psi reflect","shuriken","object","string",
    "general strike","general guard","sneak attack","parry","general support","tandem","other"};

typedef void (*SomDamageHook)(uint8_t *actor,unsigned added,unsigned owner,unsigned ability);
static SomDamageHook som_damage_hook;

/* Add `damage` to the actor's pending damage: the WORD +0x1F1/+0x1F2,
 * capped at 999 as the game caps it (som-decomp rom-combat.md 4.6; measured
 * on Turbo: a 264-point pending hit). Returns what was actually added.
 * owner: hero 0-2, monster 3-5, or SOM_DMG_NOBODY. */
#define SOM_DMG_PENDING_CAP 999u
static inline unsigned som_damage_pending(const uint8_t *actor){return (unsigned)actor[0x1F1]|((unsigned)actor[0x1F2]<<8);}
static inline unsigned som_damage_queue(uint8_t *actor,unsigned damage,unsigned owner,unsigned ability){
    if(!actor||!damage)return 0;
    const unsigned before=som_damage_pending(actor);
    unsigned sum=before+damage;
    if(sum>SOM_DMG_PENDING_CAP)sum=before>SOM_DMG_PENDING_CAP?before:SOM_DMG_PENDING_CAP;
    actor[0x1F1]=(uint8_t)sum;actor[0x1F2]=(uint8_t)(sum>>8);
    const unsigned added=sum-before;
    if(added&&som_damage_hook)som_damage_hook(actor,added,owner,ability);
    return added;
}
#endif
