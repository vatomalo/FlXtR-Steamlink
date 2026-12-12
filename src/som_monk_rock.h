#ifndef FLXTR_SOM_MONK_ROCK_H
#define FLXTR_SOM_MONK_ROCK_H
/* Monk Iron Fist: a Monk's bare fists break what the axe breaks, by the
 * game's own rock routine (som_env_interact.h has the native mechanism).
 *
 * The game decides cuts from the hero's +0x068 weapon type, read by the map
 * probe $C1:D293 while the weapon box is live. For one emulated frame at a
 * time, and only for a Monk party member whose fists (+0x068 = glove) are in
 * a live weapon box over a cell the axe would break and the glove would not,
 * +0x068 reads "axe"; the game then cuts, shakes, sounds and changes the
 * collision itself. It is put back right after the frame.
 *
 * Why only +0x068 and only then: besides the probe, the one other reader of
 * +0x068 in the recovered code is the attack-animation chooser $C1:E40E at
 * swing start (D1:0480 + 40 * type + kind), and glove and axe rows of that
 * table are the same for kinds 0-35. The weapon box only exists inside a
 * swing, so the stand-in is never up when a swing is chosen from rest.
 * Damage (+0x198 etc.), the row (+0x1E3/+0x1E4), the learned level
 * (+0x19C), weapon experience and inventory are not touched.
 *
 * Before (7b92663, 2026-12-01): +0x1E4 was set to 2 during the swing. The probe
 * never reads +0x1E4, so rocks did not break (real ROM: monk_rock_monk.txt
 * INTACT with it), while the hero AI scripts and the proxy's own weapon
 * checks did read the false axe. */
#include <stdint.h>
#include <string.h>
#include "som_env_interact.h"

#define SOM_IRON_FIST_CAPS SOM_CAP_BIT(SOM_ENV_BREAK_STONE)

typedef struct {
    uint8_t *hero[3];
    uint8_t previous[3];      /* +0x068 before the frame */
    uint8_t stand_in[3];      /* what it read during the frame */
    uint8_t row[3];           /* +0x1E3: an equip change inside the frame wins */
    SomEnvProbe probe[3];     /* cells before the frame, for the result */
} SomMonkRockAlias;

/* Arm the stand-in for each party slot whose capabilities (caps[who],
 * SOM_CAP_BIT set) reach a cell under its live weapon box that its own
 * weapon would not cut, and lose none it would. Returns the number armed.
 * The caller checks plain field play (no event, menu or map load). */
static inline unsigned som_env_alias_begin(uint8_t *ram,const uint32_t caps[3],SomMonkRockAlias *alias){
    if(!alias)return 0;
    memset(alias,0,sizeof(*alias));
    if(!ram||!caps)return 0;
    unsigned count=0;
    for(unsigned who=0;who<3u;who++){
        uint8_t *hero=ram+0xE000u+0x200u*who;
        if(!caps[who]||hero[0]!=1u)continue;
        SomEnvProbe *p=&alias->probe[who];
        if(!som_env_probe(ram,hero,p))continue;
        const unsigned w=som_env_stand_in(p,hero[0x068u],caps[who],NULL);
        if(w==SOM_ENV_NO_WEAPON){p->count=0;continue;}
        alias->hero[who]=hero;
        alias->previous[who]=hero[0x068u];
        alias->stand_in[who]=(uint8_t)w;
        alias->row[who]=hero[0x1E3u];
        hero[0x068u]=(uint8_t)w;
        count++;
    }
    return count;
}
/* Iron Fist alone: every Monk slot (bit `who` of monk_slots) with its fists out. */
static inline unsigned som_monk_rock_alias_begin(uint8_t *ram,uint8_t monk_slots,
                                                 SomMonkRockAlias *alias){
    uint32_t caps[3]={0,0,0};
    for(unsigned who=0;who<3u;who++)
        if(ram&&(monk_slots&(1u<<who))&&ram[0xE000u+0x200u*who+0x068u]==SOM_ENV_GLOVE)caps[who]=SOM_IRON_FIST_CAPS;
    return som_env_alias_begin(ram,caps,alias);
}

/* The Adventurer's knack (player, 2026-12-12: "the uncuttable grass as an
 * adventurer ... maybe just use a dagger around grass"): a classless hero
 * cuts grass with whatever is in hand, as a blade would. Only the grass cut
 * (C1, the sword's), never the axe's rock or anything the own weapon does. */
#define SOM_ADVENTURER_CAPS SOM_CAP_BIT(SOM_ENV_CUT_GRASS)

/* Put +0x068 back. If the game re-equipped during the frame (row changed),
 * its own new value stays. Returns a bit per slot whose probed cell changed
 * (the game broke the rock). */
static inline unsigned som_monk_rock_alias_end(const uint8_t *ram,SomMonkRockAlias *alias){
    if(!alias)return 0;
    unsigned broke=0;
    for(unsigned who=0;who<3u;who++){
        uint8_t *hero=alias->hero[who];
        if(!hero)continue;
        if(hero[0x068u]==alias->stand_in[who]&&hero[0x1E3u]==alias->row[who])
            hero[0x068u]=alias->previous[who];
        const SomEnvProbe *p=&alias->probe[who];
        if(ram)for(unsigned i=0;i<p->count;i++)
            if(ram[p->cell[i]]!=p->tile[i])broke|=1u<<who;
        alias->hero[who]=NULL;
    }
    return broke;
}
#endif
