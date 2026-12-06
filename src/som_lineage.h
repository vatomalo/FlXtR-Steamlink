/* Native transformation lineage (Phase F-I Wave F, spec 22 and 4).
 *
 * The game can change a monster in place: a Goblin turns the Chobin Hood
 * beside it into a Ma Goblin (measured 2026-12-03, map 130, no proxy
 * feature involved). The new actor's record link (+0x034) reads 0, so record
 * ownership (som_eco_actor_record) rightly no longer ties it to its camp.
 * Record validation stays as strict as it is; lineage is kept beside it:
 * a slot whose occupant was a VERIFIED camp member (made from one of the
 * encounter's records) and that changes species in place, still alive, on
 * the same map, near where it stood, along a verified transformation, keeps the
 * camp of the actor it came from. The lineage belongs to that occupant (its
 * combat-event generation) and ends with it.
 *
 * Pure: the caller feeds one observation per monster slot per frame. */
#ifndef FLXTR_SOM_LINEAGE_H
#define FLXTR_SOM_LINEAGE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SOM_LINEAGE_SLOTS 3u
/* px: how far the actor may be from where it stood the frame before. The
 * promotion moves it: on map 286 (2026-12-06) the Chobin Hood in slot 1
 * stood at (424,308) and the Ma Goblin it became at (408,334), 42 px, in
 * the same frame. A slot can be reused WITHOUT an empty frame (map 23,
 * 2026-12-07: a Rabite replaced by another Rabite in one frame, 230 px
 * away), but such a newcomer is made from a record (+0x034 set), and a
 * lineage needs the record link gone; with this limit and the verified
 * pair table, that is the guard against an unrelated occupant. */
#define SOM_LINEAGE_STILL 48

/* Transformations seen on the real ROM (from, to species). */
static const uint8_t som_lineage_verified[][2]={
    {0x03u,0x0Eu},                     /* Chobin Hood -> Ma Goblin (a Goblin's promotion, 2026-12-03) */
};
#define SOM_LINEAGE_VERIFIED (sizeof(som_lineage_verified)/sizeof(som_lineage_verified[0]))
static inline int som_lineage_pair(unsigned from,unsigned to){
    for(unsigned i=0;i<SOM_LINEAGE_VERIFIED;i++)
        if(som_lineage_verified[i][0]==from&&som_lineage_verified[i][1]==to)return 1;
    return 0;
}

typedef struct {
    uint32_t enc;                      /* encounter id of the camp it belongs to; 0 none */
    int8_t record;                     /* the member record of its origin */
    uint8_t from,species;              /* species before and now */
    uint32_t gen;                      /* the occupant it belongs to */
    uint8_t valid;
} SomLineage;
typedef struct {
    unsigned map;
    uint8_t seen[SOM_LINEAGE_SLOTS],species[SOM_LINEAGE_SLOTS];
    int x[SOM_LINEAGE_SLOTS],y[SOM_LINEAGE_SLOTS];
    uint32_t enc[SOM_LINEAGE_SLOTS];   /* last frame: its camp (record or lineage); 0 none */
    int8_t record[SOM_LINEAGE_SLOTS];
    SomLineage l[SOM_LINEAGE_SLOTS];
    unsigned made;
} SomLineageTrack;

static inline void som_lineage_init(SomLineageTrack *t){memset(t,0,sizeof(*t));t->map=0xFFFFu;}
/* One slot, one frame. alive: an occupant with HP; enc/record: its camp by
 * its own verified record (0 / -1 when none); gen: its combat-event
 * generation now. Returns 1 when a lineage was made this frame. */
static inline int som_lineage_observe(SomLineageTrack *t,unsigned map,unsigned k,int alive,unsigned species,
                                      int x,int y,uint32_t enc,int record,uint32_t gen){
    if(k>=SOM_LINEAGE_SLOTS)return 0;
    if(map!=t->map){                   /* another map: nothing carries over */
        memset(t->seen,0,sizeof(t->seen));memset(t->l,0,sizeof(t->l));memset(t->enc,0,sizeof(t->enc));
        t->map=map;
    }
    SomLineage *l=&t->l[k];
    int made=0;
    if(!alive){t->seen[k]=0;l->valid=0;return 0;}
    if(t->seen[k]&&species!=t->species[k]&&t->enc[k]&&!enc&&record<0&&
       abs(x-t->x[k])+abs(y-t->y[k])<=SOM_LINEAGE_STILL&&som_lineage_pair(t->species[k],species)){
        l->enc=t->enc[k];l->record=t->record[k];l->from=t->species[k];l->species=(uint8_t)species;
        l->gen=gen;l->valid=1;t->made++;made=1;
    }else if(l->valid&&(l->gen!=gen||l->species!=species))l->valid=0;   /* another occupant */
    t->seen[k]=1;t->species[k]=(uint8_t)species;t->x[k]=x;t->y[k]=y;
    t->enc[k]=enc?enc:(l->valid?l->enc:0u);
    t->record[k]=(int8_t)(enc?record:(l->valid?l->record:-1));
    return made;
}
/* The camp of slot k's occupant (generation gen) by lineage; 0 none. */
static inline uint32_t som_lineage_enc(const SomLineageTrack *t,unsigned k,uint32_t gen){
    if(k>=SOM_LINEAGE_SLOTS||!t->l[k].valid||t->l[k].gen!=gen)return 0;
    return t->l[k].enc;
}
#endif
