/* Companions and the items lying on the map (Phase F-I Wave F, spec 22:
 * companion inventory retry and companion item navigation).
 *
 * Refusals: an item a companion could not take is remembered with why.
 *   ring full   retried only after the ring (7E:CC48, 11 slots) really
 *               changed AND can now take that item; a retry that fails
 *               waits for the next change (never every tick)
 *   other       (a wall in the way, gone, ...) not tried again on the map
 * Trips: an idle AI companion walks to a useful item within
 * SOM_GATHER_SEEK px when the way is open and no monster is near it or the
 * item, reserving it (the other companion leaves it alone), collects it,
 * and is handed back to the game's own following. A threat, a blocked
 * step, the item gone or SOM_GATHER_TRIP_FRAMES end the trip.
 *
 * Pure: state and rules; the caller reads WRAM and moves the actor. */
#ifndef FLXTR_SOM_GATHER_H
#define FLXTR_SOM_GATHER_H
#include <stdint.h>
#include <string.h>

#define SOM_GATHER_RING_SLOTS 11u
#define SOM_GATHER_REFUSALS 16u
#define SOM_GATHER_SEEK 96             /* px: items this close are worth a walk */
#define SOM_GATHER_REACH 24            /* px: picked up from here */
#define SOM_GATHER_SAFE 64             /* px: no monster this close to the companion or the item */
#define SOM_GATHER_TRIP_FRAMES 150ul
#define SOM_GATHER_SPEED 4             /* px a frame: faster than the game's own follow pulls her back (~2, measured) */
#define SOM_GATHER_MEMBERS 3u

enum {SOM_GATHER_WHY_NONE,SOM_GATHER_WHY_RING,SOM_GATHER_WHY_OTHER};

typedef struct {uint32_t id,ring_sig;uint8_t why,item;} SomGatherRefusal;
typedef struct {
    uint32_t id;                       /* the reserved item; 0 = no trip */
    unsigned long started;
    uint8_t blocked;                   /* steps that could not move, in a row */
} SomGatherTrip;
typedef struct {
    unsigned map;
    SomGatherRefusal refused[SOM_GATHER_REFUSALS];
    SomGatherTrip trip[SOM_GATHER_MEMBERS];
    unsigned retries,trips,collected,aborted;   /* counts, for the log */
} SomGather;

static inline void som_gather_init(SomGather *g){memset(g,0,sizeof(*g));g->map=0xFFFFu;}
/* A new map: refusals and trips are of the old one. */
static inline void som_gather_map(SomGather *g,unsigned map){
    if(g->map==map)return;
    memset(g->refused,0,sizeof(g->refused));memset(g->trip,0,sizeof(g->trip));
    g->map=map;
}
/* The ring's identity (FNV-1a of its 11 bytes): any change shows. */
static inline uint32_t som_gather_ring_sig(const uint8_t ring[SOM_GATHER_RING_SLOTS]){
    uint32_t h=2166136261u;
    for(unsigned i=0;i<SOM_GATHER_RING_SLOTS;i++){h^=ring[i];h*=16777619u;}
    return h;
}
/* Could the ring take one more of `item` (the game's rule: its stack below
 * 7, else an empty slot)? Slot byte: high nibble = 2 x count, low = id;
 * 0xFF empty. */
static inline int som_gather_ring_can_take(const uint8_t ring[SOM_GATHER_RING_SLOTS],unsigned item){
    if(item>10u)return 0;
    for(unsigned i=0;i<SOM_GATHER_RING_SLOTS;i++){
        if(ring[i]==0xFFu||(ring[i]&0x0Fu)!=item)continue;
        const unsigned code=ring[i]>>4;
        return code>=2u&&code<=12u&&!(code&1u);
    }
    for(unsigned i=0;i<SOM_GATHER_RING_SLOTS;i++)if(ring[i]==0xFFu)return 1;
    return 0;
}
static inline SomGatherRefusal *som_gather_find(SomGather *g,uint32_t id){
    for(unsigned i=0;i<SOM_GATHER_REFUSALS;i++)if(g->refused[i].id==id)return &g->refused[i];
    return NULL;
}
/* Remember a refusal (the oldest goes when the list is full). */
static inline void som_gather_refuse(SomGather *g,uint32_t id,unsigned item,unsigned why,uint32_t ring_sig){
    SomGatherRefusal *r=som_gather_find(g,id);
    if(!r){
        memmove(g->refused+1,g->refused,sizeof(g->refused)-sizeof(g->refused[0]));
        r=&g->refused[0];
    }
    r->id=id;r->item=(uint8_t)item;r->why=(uint8_t)why;r->ring_sig=ring_sig;
}
/* May item `id` be tried now? A ring refusal is lifted once the ring has
 * changed and can take it (counted as a retry); a change that still leaves
 * no room is noted, so the next try waits for another change. */
static inline int som_gather_may_try(SomGather *g,uint32_t id,const uint8_t ring[SOM_GATHER_RING_SLOTS]){
    SomGatherRefusal *r=som_gather_find(g,id);
    if(!r)return 1;
    if(r->why!=SOM_GATHER_WHY_RING)return 0;
    const uint32_t sig=som_gather_ring_sig(ring);
    if(sig==r->ring_sig)return 0;                    /* nothing changed */
    if(!som_gather_ring_can_take(ring,r->item)){r->ring_sig=sig;return 0;}
    memset(r,0,sizeof(*r));g->retries++;
    return 1;
}
/* Item `id` reserved by another companion than `who`. */
static inline int som_gather_reserved(const SomGather *g,uint32_t id,unsigned who){
    for(unsigned k=0;k<SOM_GATHER_MEMBERS;k++)if(k!=who&&g->trip[k].id==id)return 1;
    return 0;
}
static inline void som_gather_start(SomGather *g,unsigned who,uint32_t id,unsigned long now){
    g->trip[who].id=id;g->trip[who].started=now;g->trip[who].blocked=0;g->trips++;
}
static inline void som_gather_end(SomGather *g,unsigned who,int collected){
    if(!g->trip[who].id)return;
    if(collected)g->collected++;else g->aborted++;
    memset(&g->trip[who],0,sizeof(g->trip[who]));
}
/* The step toward the item this frame (sx, sy in -SPEED..SPEED), 0 when
 * within reach. */
static inline int som_gather_heading(int x,int y,int tx,int ty,int *sx,int *sy){
    const int dx=tx-x,dy=ty-y;
    if(dx*dx+dy*dy<=SOM_GATHER_REACH*SOM_GATHER_REACH/2){*sx=*sy=0;return 0;}
    *sx=dx>SOM_GATHER_SPEED?SOM_GATHER_SPEED:dx<-SOM_GATHER_SPEED?-SOM_GATHER_SPEED:dx;
    *sy=dy>SOM_GATHER_SPEED?SOM_GATHER_SPEED:dy<-SOM_GATHER_SPEED?-SOM_GATHER_SPEED:dy;
    return 1;
}
#endif
