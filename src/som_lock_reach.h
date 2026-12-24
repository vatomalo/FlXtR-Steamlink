#ifndef FLXTR_SOM_LOCK_REACH_H
#define FLXTR_SOM_LOCK_REACH_H
/* The targeting circle (player, 2026-11-28: "lets make targeting radius
 * based so you have like a circle but its different for close-range weapons
 * and long range, its actually weapons based, it does not change with
 * level, or ranged weapons can, but if you exit that circle the targeting
 * stops also").
 *
 * Auto-targeting reaches a monster only inside a circle around the hero
 * (true distance, not a diamond) whose radius is his weapon's: close-range
 * weapons a fixed reach, ranged ones (bow, boomerang, javelin) a longer one
 * that grows with the hero's level. The R1 lock no longer depends on it
 * (player, 2026-12-25: "it should just lock on to enemy faster", "the target
 * system itself should not miss"): R1 takes the nearest monster on screen,
 * and the lock holds while it is on screen and SOM_LOCK_GRACE frames beyond.
 * Weapon types as the game's +0x1E4: 0 glove,
 * 1 sword, 2 axe, 3 spear, 4 whip, 5 bow, 6 boomerang, 7 javelin. Pure. */
#include <stdint.h>

static const uint8_t som_lock_radius_base[8]={40,56,52,72,96,160,144,128};
#define SOM_LOCK_RANGED_GROWTH_MAX 48u      /* ranged: +1 px per 2 hero levels, up to this */

static inline int som_lock_weapon_ranged(unsigned weapon){return weapon>=5u&&weapon<8u;}
/* The circle's radius for weapon type `weapon` at hero level `level`. */
static inline int som_lock_radius(unsigned weapon,unsigned level){
    if(weapon>=8u)weapon=0u;
    unsigned r=som_lock_radius_base[weapon];
    if(som_lock_weapon_ranged(weapon)){
        const unsigned grow=level/2u;
        r+=grow>SOM_LOCK_RANGED_GROWTH_MAX?SOM_LOCK_RANGED_GROWTH_MAX:grow;
    }
    return (int)r;
}
#define SOM_LOCK_GRACE 45u                  /* frames out of sight before a lock is let go */
#define SOM_LOCK_NEXT 20u                   /* frames after a kill until a held R1 takes the next monster */
/* A monster at screen point (x, y), its feet: some of it is in sight. */
static inline int som_lock_in_sight(int x,int y){return x>=-8&&x<264&&y>=0&&y<248;}
/* Inside the circle of radius r: (dx, dy) from the hero. */
static inline int som_lock_inside(int dx,int dy,int r){
    return (long)dx*dx+(long)dy*dy<=(long)r*r;
}
#endif
