#ifndef FLXTR_SOM_MONK_ROCK_H
#define FLXTR_SOM_MONK_ROCK_H

#include <stdint.h>
#include <string.h>

/* Native cuttable ground signatures use attribute byte b2 = C1, C2, or C8
 * (tools/som_memory.py, CUT_GROUND_CODES). During a Monk glove swing adjacent
 * to one, alias E1E4 to the native axe type for the native attack frame. */
typedef struct {
    uint8_t *hero[3];
    uint8_t previous[3];
} SomMonkRockAlias;

static inline uint16_t som_monk_rock_u16(const uint8_t *p){
    return (uint16_t)(p[0]|((uint16_t)p[1]<<8));
}

static inline int som_monk_rock_in_front(const uint8_t *ram,const uint8_t *hero){
    if(!ram||!hero||hero[0]!=1u)return 0;
    int dx=0,dy=0;
    switch(hero[0x10u]){
    case 0x00u:dy=-1;break;
    case 0x01u:dy=1;break;
    case 0x02u:dx=1;break;
    case 0x82u:dx=-1;break;
    default:return 0;
    }
    const unsigned x=som_monk_rock_u16(hero+2u)>>4;
    const unsigned y=som_monk_rock_u16(hero+4u)>>4;
    const unsigned layer=(hero[0x0Bu]&0x80u)?1u:0u;
    const unsigned tile_base=0x10000u+layer*0x4000u;
    const unsigned attr_base=0x1B800u+layer*0x400u;
    for(int ahead=1;ahead<=2;ahead++){
        const int tx=(int)x+dx*ahead,ty=(int)y+dy*ahead;
        if(tx<0||tx>=128||ty<0||ty>=128)continue;
        const unsigned index=(unsigned)ty*128u+(unsigned)tx;
        const unsigned tile=ram[tile_base+index];
        const unsigned ground=ram[attr_base+tile*4u+2u];
        if(ground==0xC1u||ground==0xC2u||ground==0xC8u)return 1;
    }
    return 0;
}

static inline int som_monk_rock_swinging(const uint8_t *hero){
    return hero&&(hero[0x1Cu]==0x20u||hero[0x1Cu]==0x80u);
}

static inline unsigned som_monk_rock_alias_add(uint8_t *ram,uint8_t monk_slots,
                                               int attack_start,SomMonkRockAlias *alias){
    if(!alias||!ram)return 0;
    unsigned count=0;
    for(unsigned who=0;who<3u;who++){
        uint8_t *hero=ram+0xE000u+0x200u*who;
        if(!(monk_slots&(1u<<who))||alias->hero[who]||hero[0x1E4u]!=0u||
           (!attack_start&&!som_monk_rock_swinging(hero))||!som_monk_rock_in_front(ram,hero))continue;
        alias->hero[who]=hero;
        alias->previous[who]=hero[0x1E4u];
        hero[0x1E4u]=2u;
        count++;
    }
    return count;
}

static inline void som_monk_rock_alias_begin(uint8_t *ram,uint8_t monk_slots,
                                              SomMonkRockAlias *alias){
    if(!alias)return;
    memset(alias,0,sizeof(*alias));
    som_monk_rock_alias_add(ram,monk_slots,0,alias);
}

static inline void som_monk_rock_alias_end(SomMonkRockAlias *alias){
    if(!alias)return;
    for(unsigned who=0;who<3u;who++)if(alias->hero[who]){
        if(alias->hero[who][0x1E4u]==2u)alias->hero[who][0x1E4u]=alias->previous[who];
        alias->hero[who]=NULL;
    }
}

#endif
