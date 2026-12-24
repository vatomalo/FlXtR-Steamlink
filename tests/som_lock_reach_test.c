/* The targeting circle (src/som_lock_reach.h). */
#include <assert.h>
#include <stdio.h>
#include "../src/som_lock_reach.h"

int main(void){
    /* close-range weapons: fixed, whatever the level */
    for(unsigned w=0;w<5u;w++){
        assert(!som_lock_weapon_ranged(w));
        assert(som_lock_radius(w,1)==som_lock_radius(w,99));
    }
    assert(som_lock_radius(0,1)<som_lock_radius(1,1)&&som_lock_radius(1,1)<som_lock_radius(3,1));
    assert(som_lock_radius(3,1)<som_lock_radius(4,1));                  /* the whip reaches further */
    /* ranged: longer, and growing with level up to the cap */
    for(unsigned w=5;w<8u;w++){
        assert(som_lock_weapon_ranged(w));
        assert(som_lock_radius(w,1)>som_lock_radius(4,1));
        assert(som_lock_radius(w,40)==som_lock_radius(w,1)+20);
        assert(som_lock_radius(w,99)==som_lock_radius(w,1)+(int)SOM_LOCK_RANGED_GROWTH_MAX);
    }
    assert(som_lock_radius(200,5)==som_lock_radius(0,5));              /* unknown: the glove's */
    /* a circle, not a diamond: (40, 40) is 56.6 px away */
    assert(som_lock_inside(56,0,56)&&som_lock_inside(0,-56,56));
    assert(som_lock_inside(39,39,56)&&!som_lock_inside(40,40,56));
    assert(!som_lock_inside(57,0,56)&&som_lock_inside(0,0,0));
    /* the R1 lock: whatever is on screen */
    assert(som_lock_in_sight(0,1)&&som_lock_in_sight(255,230)&&!som_lock_in_sight(-20,100)&&!som_lock_in_sight(100,260));
    puts("som lock reach: ok");
    return 0;
}
