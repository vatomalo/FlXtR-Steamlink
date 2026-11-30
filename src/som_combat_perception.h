#ifndef SOM_COMBAT_PERCEPTION_H
#define SOM_COMBAT_PERCEPTION_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
/* Shared per-hero pair geometry. Read the live coordinates and eligibility
 * on every query: native and proxy writes can move/kill actors mid-frame.
 * Only pure coordinate math is memoized. No frame or savestate invalidation
 * is needed because all inputs to the cached computation are compared. */
typedef struct {
    int dx,dy,manhattan;
    unsigned range_class;
} SomCombatPair;
typedef struct {
    int valid,hx,hy,mx,my;
    SomCombatPair pair;
} SomCombatPairCache;
typedef struct {
    SomCombatPairCache pair[3][3];
    unsigned long hits,misses;
} SomCombatPerception;
static inline unsigned som_combat_word(const uint8_t *p){
    return (unsigned)p[0]|((unsigned)p[1]<<8);
}
static inline SomCombatPair som_combat_pair(SomCombatPerception *c,
    const uint8_t *ram,unsigned who,unsigned slot){
    const uint8_t *h=ram+0xE000u+0x200u*who;
    const uint8_t *m=ram+0xE600u+0x200u*slot;
    const int hx=(int)som_combat_word(h+2),hy=(int)som_combat_word(h+4);
    const int mx=(int)som_combat_word(m+2),my=(int)som_combat_word(m+4);
    SomCombatPairCache *e=&c->pair[who][slot];
    if(e->valid&&e->hx==hx&&e->hy==hy&&e->mx==mx&&e->my==my){
        c->hits++;return e->pair;
    }
    c->misses++;e->valid=1;e->hx=hx;e->hy=hy;e->mx=mx;e->my=my;
    e->pair.dx=mx-hx;e->pair.dy=my-hy;
    const int ax=abs(e->pair.dx),ay=abs(e->pair.dy);
    e->pair.manhattan=ax+ay;
    const unsigned cx=ax<26?1u:ax<42?2u:3u,cy=ay<24?1u:ay<40?2u:3u;
    e->pair.range_class=cx>cy?cx:cy;
    return e->pair;
}
#endif
