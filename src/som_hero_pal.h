#ifndef FLXTR_SOM_HERO_PAL_H
#define FLXTR_SOM_HERO_PAL_H
/* Which OBJ palette each hero is drawn in. Usually the boy 1, the girl 2,
 * the sprite 3, but not on every map: on map 128 (the Waterfall) the game
 * draws them, and their HUD portraits, in palettes 5, 6 and 7 (real ROM
 * dump 2026-12-02). The game keeps a hero's OAM attribute byte at object
 * +0x8B (palette = bits 1-3; map 52: 0x23/0x25/0x27, map 128:
 * 0x2B/0x2D/0x2F). Code that recognised hero sprites by "palette who + 1"
 * lost the armour, drawn heads, clones and HUD portraits there (player,
 * 2026-12-02: "clothes in wrong layer or completely missing ... on map 128
 * specifically too"). Read once a frame with som_hero_pal_update(). */
#include <stdint.h>

static uint8_t som_hero_pal_now[3]={1u,2u,3u};

static inline unsigned som_hero_pal(unsigned who){
    return who<3u?som_hero_pal_now[who]:who+1u;
}
/* ram: the 128 KiB WRAM. Keeps the last known palette of a hero not on the map. */
static inline void som_hero_pal_update(const uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<3u;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        const unsigned pal=(o[0x8B]>>1)&7u;
        if(o[0]==1u&&pal)som_hero_pal_now[who]=(uint8_t)pal;
    }
}
#endif
