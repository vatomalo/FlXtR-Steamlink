#ifndef FLXTR_SOM_WORLD_SPACE_H
#define FLXTR_SOM_WORLD_SPACE_H
/* Spatial buckets for the world objects standing on the loaded map
 * (Phase E0). Collision, weapon boxes, thrown objects, lights, drawing and
 * planner queries ask for the objects near a box instead of walking the
 * registry.
 *
 * The grid is 64 x 64 cells of 32 px. That covers 2048 x 2048 px, the
 * largest map the game has (128 x 128 tiles). Each object is filed under the
 * cell of its foot point. A query widens its box by SOM_SPACE_REACH, the
 * largest extent any catalogue kind has around its foot point, so an
 * object whose body pokes into a neighbouring cell is still found.
 *
 * Only objects on the ground are filed (held, flying and contained objects
 * are few and asked for directly). The index is rebuilt lazily: every
 * change to the world bumps a generation counter (som_world_touch), and
 * the first query after a change rebuilds it in one pass over the active
 * slots. Unloaded maps are never in it.
 *
 * No allocation: fixed arrays, int16 links. */
#include <stdint.h>
#include <string.h>

#define SOM_SPACE_CELL_SHIFT 5u                 /* 32 px */
#define SOM_SPACE_DIM 64u                       /* cells a side: 2048 px */
#define SOM_SPACE_CELLS (SOM_SPACE_DIM*SOM_SPACE_DIM)
#define SOM_SPACE_REACH 32                      /* px: >= every kind's body/foot extent */
#define SOM_SPACE_NIL (-1)

typedef struct {
    int16_t head[SOM_SPACE_CELLS];
    int16_t next[512];                          /* per active slot (>= SOM_OBJ_MAX) */
    uint16_t used[512];                         /* cells with a head, to clear them cheaply */
    unsigned used_count;
    unsigned map;                               /* map the buckets describe */
    uint32_t gen;                               /* world generation they were built from */
    int valid;
    unsigned filed;                             /* objects in the buckets */
    unsigned long builds,queries;               /* counters for world_stats */
} SomWorldSpace;

static inline unsigned som_space_axis(int32_t v){
    if(v<0)return 0;
    const uint32_t c=(uint32_t)v>>SOM_SPACE_CELL_SHIFT;
    return c>=SOM_SPACE_DIM?SOM_SPACE_DIM-1u:c;
}
static inline unsigned som_space_cell(int32_t x,int32_t y){
    return som_space_axis(y)*SOM_SPACE_DIM+som_space_axis(x);
}
static inline void som_space_reset(SomWorldSpace *s){
    for(unsigned i=0;i<SOM_SPACE_CELLS;i++)s->head[i]=SOM_SPACE_NIL;
    s->used_count=0;s->valid=0;s->filed=0;
}
static inline void som_space_clear(SomWorldSpace *s){
    if(s->used_count>=512u){som_space_reset(s);return;}
    for(unsigned i=0;i<s->used_count;i++)s->head[s->used[i]]=SOM_SPACE_NIL;
    s->used_count=0;s->filed=0;
}
static inline void som_space_file(SomWorldSpace *s,unsigned slot,int32_t x,int32_t y){
    const unsigned c=som_space_cell(x,y);
    if(s->head[c]==SOM_SPACE_NIL&&s->used_count<512u)s->used[s->used_count++]=(uint16_t)c;
    s->next[slot]=s->head[c];
    s->head[c]=(int16_t)slot;
    s->filed++;
}
/* Cell range of a box widened by the reach. */
typedef struct {unsigned x0,x1,y0,y1;} SomSpaceRange;
static inline SomSpaceRange som_space_range(int32_t x0,int32_t y0,int32_t x1,int32_t y1){
    SomSpaceRange r;
    r.x0=som_space_axis(x0-SOM_SPACE_REACH);r.x1=som_space_axis(x1+SOM_SPACE_REACH);
    r.y0=som_space_axis(y0-SOM_SPACE_REACH);r.y1=som_space_axis(y1+SOM_SPACE_REACH);
    return r;
}
#endif
