#ifndef FLXTR_SOM_AOE_CACHE_H
#define FLXTR_SOM_AOE_CACHE_H

#include <stdint.h>

enum SomAoeShape { SOM_AOE_CIRCLE, SOM_AOE_CONE, SOM_AOE_LINE, SOM_AOE_RING, SOM_AOE_SHAPES };
enum { SOM_AOE_MAX_RADIUS = 4, SOM_AOE_MAX_POINTS = 81 };

typedef struct { int8_t x,y; } SomAoePoint;
typedef struct {
    uint8_t ready,count;
    SomAoePoint points[SOM_AOE_MAX_POINTS];
} SomAoeMask;
typedef struct {
    SomAoeMask masks[SOM_AOE_SHAPES][SOM_AOE_MAX_RADIUS+1];
    uint32_t hits,misses;
} SomAoeCache;

/* Tile offsets around the origin. Cones and lines point east. An expanding
 * shockwave requests successive ring radii without caching its dynamic age. */
static inline const SomAoeMask *som_aoe_get(SomAoeCache *cache,enum SomAoeShape shape,
                                             unsigned radius){
    if((unsigned)shape>=SOM_AOE_SHAPES||radius>SOM_AOE_MAX_RADIUS)return 0;
    SomAoeMask *mask=&cache->masks[shape][radius];
    if(mask->ready){cache->hits++;return mask;}
    cache->misses++;
    const int r=(int)radius;
    for(int y=-r;y<=r;y++){
        for(int x=-r;x<=r;x++){
            const int distance=x*x+y*y;
            if(distance>r*r)continue;
            if(shape==SOM_AOE_RING&&r&&distance<=(r-1)*(r-1))continue;
            if(shape==SOM_AOE_CONE&&(x<0||y>x||y<-x))continue;
            if(shape==SOM_AOE_LINE&&(y||x<0))continue;
            mask->points[mask->count++]=(SomAoePoint){(int8_t)x,(int8_t)y};
        }
    }
    mask->ready=1;
    return mask;
}

#endif
