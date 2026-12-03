#ifndef FLXTR_SOM_POPULATION_H
#define FLXTR_SOM_POPULATION_H
/* Automatic, deterministic, persistent population of the game's own maps
 * with world objects (Phase E, semantic population).
 *
 * Input: the map's semantic index (som_tile_semantics.h) and its population
 * profile. Output: real objects in the world registry (som_world_objects.h),
 * the same ones the player lifts, throws, eats and breaks.
 *
 * Four layers, runtime always winning:
 *   native map -> generated placements -> authored overrides -> runtime state.
 * Every generated placement has a stable key: (anchor id, slot number). The
 * anchor id comes from map, type and tile, never from generation order, so
 * adding a slot or a signature never shifts other keys. A key is recorded in
 * the world the moment its placement is decided (made or rolled out), and a
 * recorded key is never generated again: an eaten Candy stays eaten, a broken
 * barrel stays broken, a moved candle stays where it was put, also after the
 * map is left, the game is reloaded or the population rules change.
 * Migration rule: new slots and new signatures add new keys and so appear;
 * removed ones leave what was already made alone.
 *
 * Navigation: solid objects go only on open floor cells at the foot of a
 * wall, never on or next to a trigger, door or return tile, never within two
 * tiles of an actor, and only when a flood fill from the map's entrances
 * still reaches every cell it reached before (minus the cell itself).
 * Things put on tables and counters are not solid.
 *
 * Pure: no WRAM, no I/O. Tested on its own (tests/som_population_test.c). */
#include <stdint.h>
#include <string.h>
#include "som_tile_semantics.h"
#include "som_world_objects.h"

typedef enum {
    SOM_POP_NONE,
    SOM_POP_RESIDENTIAL,SOM_POP_KITCHEN,SOM_POP_TAVERN,SOM_POP_INN,SOM_POP_SHOP,SOM_POP_WORKSHOP,
    SOM_POP_BLACKSMITH,SOM_POP_LIBRARY,SOM_POP_CASTLE,SOM_POP_TEMPLE,SOM_POP_BARRACKS,SOM_POP_CAVE,
    SOM_POP_MINE,SOM_POP_FOREST,SOM_POP_DUNGEON,SOM_POP_GRAVEYARD,SOM_POP_ABANDONED,SOM_POP_MILITARY,
    SOM_POP_COUNT
} SomPopProfile;
static const char *const som_pop_names[SOM_POP_COUNT]={"none","residential","kitchen","tavern","inn",
    "shop","workshop","blacksmith","library","castle","temple","barracks","cave","mine","forest",
    "dungeon","graveyard","abandoned","military"};
static inline unsigned som_pop_named(const char *name){
    for(unsigned p=0;p<SOM_POP_COUNT;p++)if(name&&!strcmp(name,som_pop_names[p]))return p;
    return SOM_POP_COUNT;
}

/* Authored map profiles (verified map ids, Turbo ROM: rendered from the ROM's
 * own pieces and visited live, 2026-12-02). Gaia's Navel caves and the Dwarf
 * Village rooms; the Tropicallo room (290), the village itself (287, many
 * villagers) and every unlisted map are left alone, except that recognised
 * tables and counters anywhere get the non-solid things on them. */
typedef struct {uint16_t map;uint8_t profile;} SomPopMap;
static const SomPopMap som_pop_maps[]={
    {73,SOM_POP_CAVE},{284,SOM_POP_CAVE},{285,SOM_POP_CAVE},{286,SOM_POP_CAVE},{288,SOM_POP_CAVE},
    {289,SOM_POP_CAVE},{291,SOM_POP_CAVE},
    {292,SOM_POP_INN},           /* three beds, a counter, a table with two chairs */
    {293,SOM_POP_SHOP},          /* a counter, an armour stand */
    {294,SOM_POP_BLACKSMITH},    /* Watts */
    {295,SOM_POP_CAVE},          /* a cave room inside the village */
    {296,SOM_POP_RESIDENTIAL},   /* beds, a table on a rug */
    {297,SOM_POP_RESIDENTIAL},
};
#define SOM_POP_PROTECTED_MAP(m) ((m)==290u||(m)==287u)

/* One placement in a cluster: kind (and native item), where on the anchor
 * in 1/16ths of its width and height (foot point), chance in percent. */
enum {SOM_SLOT_LIT=1u,SOM_SLOT_SOLID=2u};
typedef struct {uint8_t kind,item;uint8_t fx,fy;uint8_t chance,flags;} SomPopSlot;
/* A cluster: the slots one anchor of `type` gets in maps of `profile`;
 * `max` anchors of that type per map get it (0: all), at least `spacing`
 * tiles apart. */
typedef struct {
    uint8_t profile,type,max,spacing,chance;
    uint8_t slots;
    SomPopSlot slot[5];
} SomPopCluster;
#define I(n) SOM_OBJ_KIND_ITEM,(n)
#define K(k) SOM_OBJ_KIND_##k,SOM_OBJ_NONE
/* Native consumables are the food: 0 Candy, 1 Chocolate, 2 Royal Jam,
 * 3 Faerie Walnut, 4 Medical Herb. A table is 3 x 3 tiles (the top two rows
 * are its top), a counter n x 2 (the top row is its top). */
static const SomPopCluster som_pop_clusters[]={
    {SOM_POP_INN,SOM_SEM_TABLE,0,0,100,4,{{K(CANDLE),8,6,100,SOM_SLOT_LIT},{I(0),4,9,100,0},{I(1),12,9,70,0},
                                         {I(3),8,10,30,0}}},
    {SOM_POP_RESIDENTIAL,SOM_SEM_TABLE,0,0,100,4,{{K(CANDLE),8,6,100,SOM_SLOT_LIT},{I(0),4,9,80,0},
                                                 {I(4),12,9,50,0},{I(2),8,10,20,0}}},
    {SOM_POP_NONE,SOM_SEM_TABLE,0,0,100,2,{{K(CANDLE),8,6,100,SOM_SLOT_LIT},{I(0),5,9,60,0}}},
    {SOM_POP_INN,SOM_SEM_COUNTER,0,0,100,3,{{K(CANDLE),2,7,100,SOM_SLOT_LIT},{I(4),8,8,70,0},{I(3),12,8,40,0}}},
    {SOM_POP_SHOP,SOM_SEM_COUNTER,0,0,100,3,{{K(CANDLE),2,7,100,SOM_SLOT_LIT},{I(4),7,8,80,0},{I(1),11,8,60,0}}},
    {SOM_POP_NONE,SOM_SEM_COUNTER,0,0,100,1,{{K(CANDLE),2,7,100,SOM_SLOT_LIT}}},
    /* storage along the walls */
    {SOM_POP_INN,SOM_SEM_WALL_FOOT,2,4,40,1,{{K(BARREL),8,10,100,SOM_SLOT_SOLID}}},
    {SOM_POP_RESIDENTIAL,SOM_SEM_WALL_FOOT,2,4,35,1,{{K(BARREL),8,10,100,SOM_SLOT_SOLID}}},
    {SOM_POP_SHOP,SOM_SEM_WALL_FOOT,2,3,50,1,{{K(CRATE),8,10,100,SOM_SLOT_SOLID}}},
    {SOM_POP_BLACKSMITH,SOM_SEM_WALL_FOOT,6,2,70,2,{{K(CRATE),8,10,40,SOM_SLOT_SOLID},{K(STONE),8,10,60,0}}},
    {SOM_POP_BLACKSMITH,SOM_SEM_WALL_FOOT,2,5,60,1,{{K(LANTERN),8,9,100,SOM_SLOT_LIT}}},
    /* caves: lanterns left by the dwarves, stores, loose stones */
    {SOM_POP_CAVE,SOM_SEM_WALL_FOOT,5,6,55,1,{{K(LANTERN),8,9,100,SOM_SLOT_LIT}}},
    {SOM_POP_CAVE,SOM_SEM_WALL_FOOT,3,5,30,1,{{K(BARREL),8,10,100,SOM_SLOT_SOLID}}},
    {SOM_POP_CAVE,SOM_SEM_WALL_FOOT,2,5,25,1,{{K(CRATE),8,10,100,SOM_SLOT_SOLID}}},
    {SOM_POP_CAVE,SOM_SEM_WALL_FOOT,4,3,30,1,{{K(STONE),8,10,100,0}}},
    /* outdoors (World Awakens Wave C, 2026-12-03): the foot of cliffs and
     * trees on woodland and field combat maps. Nothing solid, so no path can
     * be cut; sparse: a few stones, some firewood, now and then a herb.
     * Appended: the keys of the rules above (their index) do not move. */
    {SOM_POP_FOREST,SOM_SEM_WALL_FOOT,3,8,35,1,{{K(STONE),8,10,100,0}}},
    {SOM_POP_FOREST,SOM_SEM_WALL_FOOT,2,10,25,1,{{K(FIREWOOD),8,10,100,0}}},
    {SOM_POP_FOREST,SOM_SEM_WALL_FOOT,1,12,20,1,{{I(4),8,10,100,0}}},
};
#undef I
#undef K
#define SOM_POP_CLUSTERS (sizeof(som_pop_clusters)/sizeof(som_pop_clusters[0]))

/* Outdoor maps by what they are, not by a list: combat maps (ROM header
 * byte 7 = 0xFF) on tile set 1 (woodland: maps 16, 23, 27, 39-41, 49, 52-54,
 * 60) or 2 (the fields round Potos: 25, 109, 128-130) get the forest profile
 * when no authored profile names them (Turbo ROM headers, som.sqlite
 * map_header, 2026-12-03; 23, 52, 129, 130 seen live). */
#define SOM_POP_OUTDOOR_TILESET(t) ((t)==1u||(t)==2u)
static inline unsigned som_pop_profile_of(unsigned map);
static inline unsigned som_pop_profile_auto(unsigned map,unsigned tileset,int combat){
    const unsigned p=som_pop_profile_of(map);
    if(p!=SOM_POP_NONE)return p;
    return combat&&SOM_POP_OUTDOOR_TILESET(tileset)?SOM_POP_FOREST:SOM_POP_NONE;
}
static inline unsigned som_pop_profile_of(unsigned map){
    for(unsigned i=0;i<sizeof(som_pop_maps)/sizeof(som_pop_maps[0]);i++)
        if(som_pop_maps[i].map==map)return som_pop_maps[i].profile;
    return SOM_POP_NONE;
}
static inline uint32_t som_pop_hash(uint32_t a,uint32_t b,uint32_t c){
    uint32_t h=2166136261u;
    const uint32_t v[3]={a,b,c};
    for(unsigned i=0;i<3u;i++)for(unsigned k=0;k<4u;k++){h^=(v[i]>>(8u*k))&0xFFu;h*=16777619u;}
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;
    return h;
}
/* The key of slot `slot` of the cluster rule `rule` on anchor `anchor`. */
static inline uint32_t som_pop_key(uint32_t anchor,unsigned rule,unsigned slot){
    return som_pop_hash(anchor,0x504F5000u|rule<<4|slot,0x51u)|1u;
}

typedef struct {
    unsigned made,kept,rolled_out,refused_nav,refused_full,anchors_used;
} SomPopReport;
/* Actors to keep clear of (px), e.g. villagers and the party. */
typedef struct {int32_t x[16],y[16];unsigned count;} SomPopActors;

static inline int som_pop_near_actor(const SomPopActors *act,int32_t x,int32_t y){
    if(!act)return 0;
    for(unsigned i=0;i<act->count;i++){
        const int32_t dx=act->x[i]-x,dy=act->y[i]-y;
        if(dx*dx+dy*dy<32*32)return 1;
    }
    return 0;
}
static inline int som_pop_solid_near(const SomWorld *w,unsigned map,int32_t x,int32_t y,int r){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_on_ground(o)||o->map!=map)continue;
        const int32_t dx=o->x-x,dy=o->y-y;
        if(dx*dx+dy*dy<r*r)return 1;
    }
    return 0;
}
/* Populate one map. `profile` SOM_POP_NONE: only the surface clusters that
 * apply everywhere. New solid objects are refused where they would cut
 * cells off from the entries (som_sem_reach). Returns objects made. */
static inline unsigned som_population_run(SomWorld *w,const SomSemMap *m,const SomSemIndex *ix,
                                          unsigned profile,uint32_t seed,const SomPopActors *actors,
                                          SomPopReport *rep){
    SomPopReport local;if(!rep)rep=&local;
    memset(rep,0,sizeof(*rep));
    if(SOM_POP_PROTECTED_MAP(m->map))return 0;
    static uint8_t blocked[128u*128u/8u];
    memset(blocked,0,sizeof(blocked));
    unsigned reach=0;int reach_known=0;
    const unsigned layer=m->walk_layer>=2u?1u:0u;
    for(unsigned r=0;r<SOM_POP_CLUSTERS;r++){
        const SomPopCluster *c=&som_pop_clusters[r];
        /* a profile's own rule, or an everywhere rule when the profile has none for the type */
        if(c->profile!=profile){
            if(c->profile!=SOM_POP_NONE)continue;
            int own=0;
            for(unsigned q=0;q<SOM_POP_CLUSTERS&&!own;q++)
                own=som_pop_clusters[q].profile==profile&&som_pop_clusters[q].type==c->type&&profile!=SOM_POP_NONE;
            if(own)continue;
        }
        unsigned used=0;
        uint8_t last_x[16],last_y[16];unsigned lasts=0;
        for(unsigned i=0;i<ix->count;i++){
            const SomSemAnchor *a=&ix->a[i];
            if(a->type!=c->type)continue;
            if(c->max&&used>=c->max)break;
            int spaced=1;
            for(unsigned k=0;k<lasts&&spaced;k++){
                const int dx=(int)a->tx-last_x[k],dy=(int)a->ty-last_y[k];
                spaced=dx*dx+dy*dy>=(int)c->spacing*(int)c->spacing;
            }
            if(!spaced)continue;
            /* the whole cluster on this anchor: rolled once, by its first key */
            const uint32_t k0=som_pop_key(a->id,r,0);
            const int cluster_in=(som_pop_hash(seed,k0,1u)%100u)<c->chance;
            unsigned made_here=0;
            for(unsigned s=0;s<c->slots;s++){
                const SomPopSlot *sl=&c->slot[s];
                const uint32_t key=som_pop_key(a->id,r,s);
                if(som_world_was_placed(w,key)){rep->kept++;made_here++;continue;}
                if(!cluster_in||(som_pop_hash(seed,key,2u)%100u)>=sl->chance){
                    if(!som_world_mark_placed(w,key))rep->refused_full++;
                    else rep->rolled_out++;
                    continue;
                }
                const int32_t x=(int32_t)a->tx*16+(int32_t)a->tw*16*sl->fx/16;
                const int32_t y=(int32_t)a->ty*16+(int32_t)a->th*16*sl->fy/16;
                const int solid=(sl->flags&SOM_SLOT_SOLID)||(som_obj_def(sl->kind)->caps&SOM_OBJ_SOLID);
                if(solid){
                    const unsigned cx=(unsigned)x>>4,cy=(unsigned)y>>4;
                    const unsigned bit=cy*128u+cx;
                    if(!som_sem_open(m,cx,cy)||som_sem_protected(ix,cx,cy)||som_pop_near_actor(actors,x,y)||
                       som_pop_solid_near(w,m->map,x,y,20)){rep->refused_nav++;continue;}   /* not marked: may fit later */
                    if(!reach_known){reach=som_sem_reach(m,ix,blocked);reach_known=1;}
                    blocked[bit>>3]|=(uint8_t)(1u<<(bit&7u));
                    const unsigned after=som_sem_reach(m,ix,blocked);
                    if(after+1u<reach){blocked[bit>>3]&=(uint8_t)~(1u<<(bit&7u));rep->refused_nav++;continue;}
                    reach=after;
                }
                SomWorldObject *o=som_world_spawn_keyed(w,sl->kind,m->map,layer,x,y,SOM_OBJ_NONE,key);
                if(!o){rep->refused_full++;continue;}            /* registry full: not marked, tried again */
                if(sl->kind==SOM_OBJ_KIND_ITEM)o->item=sl->item;
                if(sl->flags&SOM_SLOT_LIT)o->flags|=SOM_OBJF_LIT;
                if(a->flags&SOM_TILE_SUPPORTS_ITEMS)o->flags|=SOM_OBJF_SURFACE;
                if(sl->kind==SOM_OBJ_KIND_BARREL)o->contents=(uint8_t)(som_pop_hash(seed,key,3u)%2u?0u:SOM_OBJ_NONE);
                o->origin=key;
                som_world_mark_placed(w,key);
                rep->made++;made_here++;
            }
            if(made_here){
                used++;rep->anchors_used++;
                if(lasts<16u){last_x[lasts]=a->tx;last_y[lasts]=a->ty;lasts++;}
            }
        }
    }
    return rep->made;
}
/* Forget the generated placements of a map and remove the generated objects
 * still lying untouched there (debug: population rules changed). Objects
 * the player moved off the map, holds or used are not touched. */
static inline unsigned som_population_clear(SomWorld *w,unsigned map,const SomSemIndex *ix){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!o->origin||o->map!=map||o->where!=SOM_AT_GROUND)continue;
        memset(o,0,sizeof(*o));n++;
    }
    /* drop the keys of this map's anchors */
    for(unsigned a=0;a<ix->count;a++)
        for(unsigned r=0;r<SOM_POP_CLUSTERS;r++)
            for(unsigned s=0;s<som_pop_clusters[r].slots;s++)
                som_world_forget_key(w,som_pop_key(ix->a[a].id,r,s));
    som_world_touch(w);
    return n;
}
#endif
