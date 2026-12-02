#ifndef FLXTR_SOM_TILE_SEMANTICS_H
#define FLXTR_SOM_TILE_SEMANTICS_H
/* What the tiles of a loaded map are: tables, beds, counters, chairs, wall
 * feet, protected passages (Phase E, semantic population).
 *
 * The source is the map the game itself keeps in work RAM while the party is
 * on it (som-decomp docs/maps.md 3-5, checked live on the Turbo ROM in the
 * Dwarf Village inn, map 292, 2026-12-02):
 *   - 16 x 16 tile ids, 128 a row: 7F:0000 layer 1, 7F:4000 layer 2;
 *   - 4 attribute bytes per id: 7F:B800 layer 1, 7F:BC00 layer 2
 *     (b0 & 7 == 3 solid, b0 bit 3 layer switch, b1 bit 4 return door,
 *     b1 bit 7 trigger, ids 0xBD-0xFF painted triggers and marker clones);
 *   - the map's tile set is header byte 2 & 0x3F (ROM C8:7000 + 2 * map),
 *     which fixes what every id means: signatures are (tile set, layer, ids).
 * There is no other cache to keep: the whole map is in WRAM from the load on,
 * so recognition runs once per map load (and again only when an event
 * rebuilds pieces, seen as a changed layer checksum), never per frame and
 * never on the picture. The snes9x tile caches hold pixels, not places.
 *
 * In the houses the furniture is drawn on layer 2 while the party walks on
 * layer 1, where the same cells are solid (inn 292: table and beds id 0x29,
 * 13 07 00 00). Signatures therefore match the picture layer and collision
 * is read from the walking layer.
 *
 * Pure: the caller passes a SomSemMap view of WRAM. Tested on its own
 * (tests/som_population_test.c) and on the real ROM
 * (tools/som_headless/scenarios/semantic_*.txt). */
#include <stdint.h>
#include <string.h>
#include "som_object_catalogue.h"   /* SomLightPreset */

typedef enum {
    SOM_SEM_UNKNOWN,SOM_SEM_FLOOR,SOM_SEM_WALL,SOM_SEM_TABLE,SOM_SEM_CHAIR,SOM_SEM_BENCH,
    SOM_SEM_BED,SOM_SEM_BOOKSHELF,SOM_SEM_CABINET,SOM_SEM_BARREL,SOM_SEM_CRATE,SOM_SEM_CHEST,
    SOM_SEM_FIREPLACE,SOM_SEM_TORCH,SOM_SEM_CANDLE,SOM_SEM_FORGE,SOM_SEM_WINDOW,SOM_SEM_DOOR,
    SOM_SEM_STAIRS,SOM_SEM_WATER,SOM_SEM_TREE,SOM_SEM_ROCK,SOM_SEM_GRASS,SOM_SEM_FLOWER,
    SOM_SEM_ALTAR,SOM_SEM_CRYSTAL,SOM_SEM_COUNTER,SOM_SEM_WORKBENCH,SOM_SEM_GRAVE,
    SOM_SEM_WALL_FOOT,            /* open floor along the foot of a wall: storage, torches */
    SOM_SEM_COUNT
} SomSemType;
static const char *const som_sem_names[SOM_SEM_COUNT]={
    "unknown","floor","wall","table","chair","bench","bed","bookshelf","cabinet","barrel","crate",
    "chest","fireplace","torch","candle","forge","window","door","stairs","water","tree","rock",
    "grass","flower","altar","crystal","counter","workbench","grave","wall foot"};

enum {
    SOM_TILE_SUPPORTS_ITEMS=1u<<0,SOM_TILE_SUPPORTS_ACTORS=1u<<1,SOM_TILE_LIGHT_ANCHOR=1u<<2,
    SOM_TILE_WALL_ANCHOR=1u<<3,SOM_TILE_WALKABLE=1u<<4,SOM_TILE_SOLID=1u<<5,SOM_TILE_PROTECTED=1u<<6,
    SOM_TILE_DESTRUCTIBLE=1u<<7,SOM_TILE_RESOURCE=1u<<8,SOM_TILE_WATER_ACCESS=1u<<9,
    SOM_TILE_INTERACTABLE=1u<<10,SOM_TILE_FURNITURE=1u<<11,SOM_TILE_NAV_CRITICAL=1u<<12
};

/* A furniture signature: the picture ids of one complete piece.
 * ids[r][c] = 0xFF matches any id. With `stretch` the middle column (1)
 * repeats one or more times and the last column (2) closes it (counters). */
#define SOM_SIG_ANY 0xFFu
typedef struct {
    const char *name;
    uint8_t tileset,layer;              /* layer 1 or 2: where the picture is */
    uint8_t w,h,stretch;
    uint8_t ids[3][3];
    uint8_t type;
    uint16_t flags;
    uint8_t light;                      /* SomLightPreset of the piece itself */
} SomSemSig;
/* Verified on the Turbo ROM, tile set 10 (Gaia's Navel and the Dwarf Village
 * houses 292-297): the native renderer (scratchpad maprender.py over the
 * ROM's own piece lists, tile words and characters) and live WRAM in 292. */
static const SomSemSig som_sem_sigs[]={
    {"dwarf table",10,2,3,3,0,{{0x86,0x87,0x88},{0x9A,0x9B,0x9C},{0x9D,0x9E,0x9F}},SOM_SEM_TABLE,
     SOM_TILE_SUPPORTS_ITEMS|SOM_TILE_FURNITURE|SOM_TILE_SOLID|SOM_TILE_INTERACTABLE,SOM_LIGHT_P_NONE},
    {"dwarf bed",10,2,2,3,0,{{0xB0,0xB1,0},{0xB2,0xB3,0},{0xB4,0xB5,0}},SOM_SEM_BED,
     SOM_TILE_FURNITURE|SOM_TILE_SOLID|SOM_TILE_SUPPORTS_ACTORS,SOM_LIGHT_P_NONE},
    {"dwarf counter",10,2,3,2,1,{{0x8A,0x8B,0x8C},{0x9D,0x9E,0x9F},{0,0,0}},SOM_SEM_COUNTER,
     SOM_TILE_SUPPORTS_ITEMS|SOM_TILE_FURNITURE|SOM_TILE_SOLID|SOM_TILE_INTERACTABLE,SOM_LIGHT_P_NONE},
    {"dwarf chair (left)",10,2,1,1,0,{{0xA3,0,0}},SOM_SEM_CHAIR,
     SOM_TILE_FURNITURE|SOM_TILE_SUPPORTS_ACTORS,SOM_LIGHT_P_NONE},
    {"dwarf chair (right)",10,2,1,1,0,{{0xA5,0,0}},SOM_SEM_CHAIR,
     SOM_TILE_FURNITURE|SOM_TILE_SUPPORTS_ACTORS,SOM_LIGHT_P_NONE},
};
#define SOM_SEM_SIGS (sizeof(som_sem_sigs)/sizeof(som_sem_sigs[0]))

/* The live map, as the proxy sees it in WRAM. */
typedef struct {
    unsigned map,tileset,walk_layer;    /* walk_layer: 1 or 2 (hero +0x00B bit 7) */
    unsigned w,h;                       /* tiles (map extents / 16), at most 128 */
    const uint8_t *ids[2];              /* layer 1, layer 2: 128 ids a row */
    const uint8_t *attr[2];             /* 4 bytes per id */
} SomSemMap;

static inline unsigned som_sem_id(const SomSemMap *m,unsigned layer,unsigned x,unsigned y){
    return m->ids[layer-1u][y*128u+x];
}
static inline const uint8_t *som_sem_attr(const SomSemMap *m,unsigned layer,unsigned x,unsigned y){
    return m->attr[layer-1u]+4u*som_sem_id(m,layer,x,y);
}
/* Walkable on the walking layer: not solid, not outside the map. */
static inline int som_sem_open(const SomSemMap *m,unsigned x,unsigned y){
    if(x>=m->w||y>=m->h)return 0;
    return (som_sem_attr(m,m->walk_layer,x,y)[0]&7u)!=3u;
}
/* A cell the game itself uses for a passage, event or door: never covered. */
static inline int som_sem_trigger(const SomSemMap *m,unsigned x,unsigned y){
    for(unsigned l=1;l<=2u;l++){
        const unsigned id=som_sem_id(m,l,x,y);
        const uint8_t *a=m->attr[l-1u]+4u*id;
        if(id>=0xBDu||(a[1]&0x90u)||(a[0]&8u))return 1;
    }
    return 0;
}

/* One recognised feature. id is stable: map, walking layer, origin, type. */
#define SOM_SEM_MAX 96u
typedef struct {
    uint32_t id;
    uint16_t map;uint8_t type,sig;      /* sig: index in som_sem_sigs, 0xFF for generic */
    uint8_t tx,ty,tw,th;                /* tiles */
    uint16_t flags;uint8_t light;
} SomSemAnchor;
typedef struct {
    unsigned map,tileset;
    uint32_t checksum;                  /* of both layers' ids: a piece rebuild changes it */
    unsigned count,dropped;
    unsigned recognitions;              /* how often the map was scanned (cost check) */
    SomSemAnchor a[SOM_SEM_MAX];
    uint8_t protect[128u*128u/8u];      /* protected cells (triggers and their neighbours) */
} SomSemIndex;

static inline uint32_t som_sem_anchor_id(unsigned map,unsigned type,unsigned x,unsigned y){
    uint32_t h=2166136261u;
    const unsigned v[4]={map,type,x,y};
    for(unsigned i=0;i<4u;i++){h^=v[i]&0xFFFFu;h*=16777619u;h^=v[i]>>16;h*=16777619u;}
    return h|1u;                        /* never 0 */
}
static inline uint32_t som_sem_checksum(const SomSemMap *m){
    uint32_t h=2166136261u;
    for(unsigned l=0;l<2u;l++)for(unsigned y=0;y<m->h;y++){
        const uint8_t *row=m->ids[l]+y*128u;
        for(unsigned x=0;x<m->w;x++){h^=row[x];h*=16777619u;}
    }
    return h^(m->map<<20)^m->tileset;
}
static inline int som_sem_protected(const SomSemIndex *ix,unsigned x,unsigned y){
    return x<128u&&y<128u&&(ix->protect[(y*128u+x)>>3]>>((y*128u+x)&7u)&1u);
}

static inline int som_sem_match(const SomSemMap *m,const SomSemSig *s,unsigned x,unsigned y,unsigned *width){
    if(y+s->h>m->h||x+s->w>m->w)return 0;
    if(!s->stretch){
        for(unsigned r=0;r<s->h;r++)for(unsigned c=0;c<s->w;c++){
            const unsigned want=s->ids[r][c];
            if(want!=SOM_SIG_ANY&&som_sem_id(m,s->layer,x+c,y+r)!=want)return 0;
        }
        *width=s->w;return 1;
    }
    for(unsigned r=0;r<s->h;r++)if(som_sem_id(m,s->layer,x,y+r)!=s->ids[r][0])return 0;
    unsigned c=1;
    for(;x+c<m->w;c++){
        int mid=1;
        for(unsigned r=0;r<s->h&&mid;r++)mid=som_sem_id(m,s->layer,x+c,y+r)==s->ids[r][1];
        if(!mid)break;
    }
    if(c==1u)return 0;                  /* at least one middle column */
    int closed=x+c<m->w;
    for(unsigned r=0;r<s->h&&closed;r++)closed=som_sem_id(m,s->layer,x+c,y+r)==s->ids[r][2];
    *width=c+(closed?1u:0u);
    return 1;
}
static inline SomSemAnchor *som_sem_push(SomSemIndex *ix,unsigned type,unsigned sig,unsigned x,unsigned y,
                                         unsigned w,unsigned h,unsigned flags,unsigned light){
    if(ix->count>=SOM_SEM_MAX){ix->dropped++;return NULL;}
    SomSemAnchor *a=&ix->a[ix->count++];
    a->id=som_sem_anchor_id(ix->map,type,x,y);a->map=(uint16_t)ix->map;a->type=(uint8_t)type;a->sig=(uint8_t)sig;
    a->tx=(uint8_t)x;a->ty=(uint8_t)y;a->tw=(uint8_t)w;a->th=(uint8_t)h;a->flags=(uint16_t)flags;a->light=(uint8_t)light;
    return a;
}
/* Scan the whole map once: furniture by signature (each cell belongs to one
 * piece at most), protected cells, then the open feet of walls (every third
 * one, deterministic). */
static inline void som_sem_build(SomSemIndex *ix,const SomSemMap *m){
    memset(ix->a,0,sizeof(ix->a));memset(ix->protect,0,sizeof(ix->protect));
    ix->map=m->map;ix->tileset=m->tileset;ix->count=0;ix->dropped=0;ix->recognitions++;
    ix->checksum=som_sem_checksum(m);
    static uint8_t used[128u*128u/8u];
    memset(used,0,sizeof(used));
#define SOM_SEM_USED(x,y) (used[((y)*128u+(x))>>3]>>(((y)*128u+(x))&7u)&1u)
#define SOM_SEM_MARK(x,y) (used[((y)*128u+(x))>>3]|=(uint8_t)(1u<<(((y)*128u+(x))&7u)))
    for(unsigned s=0;s<SOM_SEM_SIGS;s++){
        const SomSemSig *g=&som_sem_sigs[s];
        if(g->tileset!=m->tileset)continue;
        for(unsigned y=0;y<m->h;y++)for(unsigned x=0;x<m->w;x++){
            unsigned w;
            if(SOM_SEM_USED(x,y)||!som_sem_match(m,g,x,y,&w))continue;
            int free_=1;
            for(unsigned r=0;r<g->h&&free_;r++)for(unsigned c=0;c<w;c++)if(SOM_SEM_USED(x+c,y+r)){free_=0;break;}
            if(!free_)continue;
            for(unsigned r=0;r<g->h;r++)for(unsigned c=0;c<w;c++)SOM_SEM_MARK(x+c,y+r);
            som_sem_push(ix,g->type,s,x,y,w,g->h,g->flags,g->light);
        }
    }
    for(unsigned y=0;y<m->h;y++)for(unsigned x=0;x<m->w;x++){
        if(!som_sem_trigger(m,x,y))continue;
        for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
            const int px=(int)x+dx,py=(int)y+dy;
            if(px<0||py<0||px>=128||py>=128)continue;
            ix->protect[((unsigned)py*128u+(unsigned)px)>>3]|=(uint8_t)(1u<<(((unsigned)py*128u+(unsigned)px)&7u));
        }
    }
    unsigned feet=0;
    for(unsigned y=1;y<m->h;y++)for(unsigned x=0;x<m->w;x++){
        if(SOM_SEM_USED(x,y)||!som_sem_open(m,x,y)||som_sem_open(m,x,y-1u)||SOM_SEM_USED(x,y-1u)||
           som_sem_protected(ix,x,y))continue;
        if(feet++%3u)continue;
        som_sem_push(ix,SOM_SEM_WALL_FOOT,0xFFu,x,y,1,1,SOM_TILE_WALKABLE|SOM_TILE_WALL_ANCHOR|SOM_TILE_LIGHT_ANCHOR,
                     SOM_LIGHT_P_NONE);
    }
#undef SOM_SEM_USED
#undef SOM_SEM_MARK
}
/* The anchor covering tile (x, y), or NULL. */
static inline const SomSemAnchor *som_sem_at(const SomSemIndex *ix,unsigned x,unsigned y){
    for(unsigned i=0;i<ix->count;i++){
        const SomSemAnchor *a=&ix->a[i];
        if(x>=a->tx&&x<a->tx+a->tw&&y>=a->ty&&y<a->ty+a->th)return a;
    }
    return NULL;
}
static inline unsigned som_sem_count(const SomSemIndex *ix,unsigned type){
    unsigned n=0;for(unsigned i=0;i<ix->count;i++)n+=ix->a[i].type==type;return n;
}
/* Nearest anchor of a type to a world point (px), for planners and NPCs. */
static inline const SomSemAnchor *som_sem_nearest(const SomSemIndex *ix,unsigned type,int x,int y){
    const SomSemAnchor *best=NULL;long bd=0;
    for(unsigned i=0;i<ix->count;i++){
        const SomSemAnchor *a=&ix->a[i];
        if(a->type!=type)continue;
        const long dx=(long)a->tx*16+a->tw*8-x,dy=(long)a->ty*16+a->th*8-y,d=dx*dx+dy*dy;
        if(!best||d<bd){best=a;bd=d;}
    }
    return best;
}

/* Cells reachable on foot from every protected (entry) cell, with extra
 * blocked cells: used to refuse a solid placement that cuts the map. */
static inline unsigned som_sem_reach(const SomSemMap *m,const SomSemIndex *ix,const uint8_t *blocked){
    static uint16_t queue[128u*128u];
    static uint8_t seen[128u*128u/8u];
    memset(seen,0,sizeof(seen));
    unsigned head=0,tail=0,count=0;
#define SOM_SEM_SEEN(i) (seen[(i)>>3]>>((i)&7u)&1u)
#define SOM_SEM_SEE(i) (seen[(i)>>3]|=(uint8_t)(1u<<((i)&7u)))
#define SOM_SEM_BLOCK(i) (blocked&&(blocked[(i)>>3]>>((i)&7u)&1u))
    for(unsigned y=0;y<m->h;y++)for(unsigned x=0;x<m->w;x++){
        const unsigned i=y*128u+x;
        if(som_sem_protected(ix,x,y)&&som_sem_open(m,x,y)&&!SOM_SEM_BLOCK(i)){SOM_SEM_SEE(i);queue[tail++]=(uint16_t)i;}
    }
    while(head<tail){
        const unsigned i=queue[head++],x=i&127u,y=i>>7;count++;
        const int nx[4]={(int)x+1,(int)x-1,(int)x,(int)x},ny[4]={(int)y,(int)y,(int)y+1,(int)y-1};
        for(unsigned k=0;k<4u;k++){
            if(nx[k]<0||ny[k]<0)continue;
            const unsigned j=(unsigned)ny[k]*128u+(unsigned)nx[k];
            if(SOM_SEM_SEEN(j)||SOM_SEM_BLOCK(j)||!som_sem_open(m,(unsigned)nx[k],(unsigned)ny[k]))continue;
            SOM_SEM_SEE(j);queue[tail++]=(uint16_t)j;
        }
    }
#undef SOM_SEM_SEEN
#undef SOM_SEM_SEE
#undef SOM_SEM_BLOCK
    return count;
}
#endif
