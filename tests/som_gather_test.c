#include <assert.h>
#include <stdio.h>
#include "../src/som_gather.h"

int main(void){
    SomGather g;som_gather_init(&g);som_gather_map(&g,52);
    uint8_t ring[SOM_GATHER_RING_SLOTS];
    /* a full ring: 11 slots, each a stack of 7 (code 14) */
    for(unsigned i=0;i<SOM_GATHER_RING_SLOTS;i++)ring[i]=(uint8_t)(0xE0u|(i%11u));
    assert(!som_gather_ring_can_take(ring,3));
    /* a candy (item 0) refused: the ring is full */
    som_gather_refuse(&g,101,0,SOM_GATHER_WHY_RING,som_gather_ring_sig(ring));
    assert(!som_gather_may_try(&g,101,ring));                  /* nothing changed */
    assert(!som_gather_may_try(&g,101,ring));
    /* the ring changes but item 0's stack is still full: still waits */
    ring[5]=(uint8_t)(0xC0u|5u);                               /* one item 5 used */
    assert(!som_gather_may_try(&g,101,ring)&&g.retries==0);
    assert(!som_gather_may_try(&g,101,ring));                  /* no retry every tick */
    /* a candy used: room for one more: retried once */
    ring[0]=(uint8_t)(0xC0u|0u);
    assert(som_gather_may_try(&g,101,ring)&&g.retries==1);
    assert(!som_gather_find(&g,101));
    /* an empty slot takes any item */
    ring[7]=0xFF;assert(som_gather_ring_can_take(ring,7));
    assert(!som_gather_ring_can_take(ring,9));                 /* its stack of 7: the game refuses too */
    /* other reasons are final for the map */
    som_gather_refuse(&g,102,1,SOM_GATHER_WHY_OTHER,0);
    ring[8]=0xFF;assert(!som_gather_may_try(&g,102,ring));
    /* a new map forgets */
    som_gather_map(&g,53);assert(som_gather_may_try(&g,102,ring));
    /* the list keeps the newest 16 */
    for(uint32_t id=200;id<220;id++)som_gather_refuse(&g,id,0,SOM_GATHER_WHY_OTHER,0);
    assert(!som_gather_find(&g,200)&&som_gather_find(&g,219));
    /* reservations: the other companion leaves a reserved item alone */
    som_gather_start(&g,1,300,10ul);
    assert(som_gather_reserved(&g,300,2)&&!som_gather_reserved(&g,300,1)&&g.trips==1);
    som_gather_end(&g,1,1);assert(!som_gather_reserved(&g,300,2)&&g.collected==1);
    som_gather_start(&g,2,301,20ul);som_gather_end(&g,2,0);assert(g.aborted==1);
    /* heading: SOM_GATHER_SPEED px a frame at most, none within reach */
    int sx,sy;
    assert(som_gather_heading(0,0,50,-3,&sx,&sy)&&sx==SOM_GATHER_SPEED&&sy==-3);
    assert(som_gather_heading(0,0,0,40,&sx,&sy)&&sx==0&&sy==SOM_GATHER_SPEED);
    assert(!som_gather_heading(0,0,10,8,&sx,&sy));
    puts("som_gather_test: ok");
    return 0;
}
