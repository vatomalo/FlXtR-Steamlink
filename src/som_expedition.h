#ifndef FLXTR_SOM_EXPEDITION_H
#define FLXTR_SOM_EXPEDITION_H
/* The Expedition: Watts sends the party on a trip through the lands of the
 * biome registry. Five places in a row, each made for this trip; the monsters
 * the game itself puts on such ground live there, stronger the deeper it
 * goes. When a place is clear the party takes a relic, then picks one of two
 * roads, a plain one or a risky one that pays double, or goes home with the gold.
 *
 * Pure: the run, its roads, monsters, relics, dangers and lasting records.
 * No I/O, no globals; the proxy generates the places on its worker thread,
 * walks the party there and carries out what this decides. */
#include <stdio.h>
#include <string.h>
#include "som_biome.h"

#define SEX_DEPTHS 5u
#define SEX_FOES SNT_MAX                /* records of a place: 9 */
#define SEX_ROOMS 5u
enum {SEX_R_CHARM,SEX_R_HERBS,SEX_R_EDGE,SEX_R_COIN,SEX_R_FEATHER,SEX_R_CLOVER,SEX_RELICS};
static const struct {const char *name,*what;} sex_relic[SEX_RELICS]={
    {"Charm","dangers hurt half"},{"Herbs","more healing"},{"Edge","weaker monsters"},
    {"Coin","more gold"},{"Feather","stand up once"},{"Clover","double gifts"}};
typedef struct {uint8_t biome,risky;} SexRoad;
typedef struct {
    uint32_t seed;
    uint8_t depth,level,relics,feather_spent;    /* depth: 1 to SEX_DEPTHS */
    uint32_t seen;                               /* biomes visited, one bit each */
    SexRoad here,road[2];
    uint8_t offer[2];                            /* relics offered now */
    unsigned gold,kills;
} SexRun;
typedef struct {uint32_t runs,finished,places,kills,gold;uint8_t deepest;uint32_t lands;} SexRecord;

static inline uint32_t sex_mix(uint32_t seed,uint32_t a,uint32_t b){
    uint32_t h=seed^a*0x9E3779B9u^b*0x85EBCA6Bu;
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;return h^h>>15;
}
static inline unsigned sex_has(const SexRun *r,unsigned relic){return r->relics>>relic&1u;}
/* The land's usual monster level: the middle of its list. */
static inline unsigned sex_land_level(unsigned biome,const uint8_t *records){
    unsigned t=0;for(unsigned i=0;i<SBIO_FOES;i++)t+=records[29u*som_biomes[biome].foe[i]];
    return t/SBIO_FOES;
}
/* Monster level wanted in a place: a little under the party at first. */
static inline unsigned sex_level(const SexRun *r){
    const unsigned lv=r->level*(55u+10u*r->depth)/100u+(r->here.risky?3u:0u);
    return lv<1u?1u:lv>70u?70u:lv;
}
/* A land for a road: not seen yet, its own monsters near the party's level. */
static inline unsigned sex_land(const SexRun *r,const uint8_t *records,uint32_t roll,uint32_t not_these){
    unsigned best=SBIO_NONE,score=~0u;
    for(unsigned b=0;b<SBIO_COUNT;b++){
        if((r->seen|not_these)>>b&1u)continue;
        const unsigned lv=sex_land_level(b,records),d=lv>r->level?lv-r->level:(r->level-lv)/2u;
        const unsigned s=d*3u+sex_mix(roll,b,7u)%40u;
        if(s<score){score=s;best=b;}
    }
    return best<SBIO_COUNT?best:roll%SBIO_COUNT;
}
/* The two roads out of a cleared place: a plain and a risky one. */
static inline void sex_roads(SexRun *r,const uint8_t *records){
    const uint32_t roll=sex_mix(r->seed,r->depth,11u);
    r->road[0].biome=(uint8_t)sex_land(r,records,roll,0);r->road[0].risky=0;
    r->road[1].biome=(uint8_t)sex_land(r,records,roll^0x5A5A5A5Au,1u<<r->road[0].biome);r->road[1].risky=1;
}
/* Two different relics the party does not have; 0 when none are left. */
static inline unsigned sex_offers(SexRun *r){
    unsigned have[SEX_RELICS],n=0;
    for(unsigned i=0;i<SEX_RELICS;i++)if(!sex_has(r,i))have[n++]=i;
    if(n<2u)return 0;
    const uint32_t roll=sex_mix(r->seed,r->depth,23u);
    const unsigned a=roll%n,b=(a+1u+(roll>>8)%(n-1u))%n;
    r->offer[0]=(uint8_t)have[a];r->offer[1]=(uint8_t)have[b];
    return 2;
}
static inline void sex_begin(SexRun *r,uint32_t seed,unsigned level,const uint8_t *records,unsigned biome){
    memset(r,0,sizeof(*r));r->seed=seed;r->level=(uint8_t)(level<1u?1u:level>99u?99u:level);r->depth=1;
    r->here.biome=(uint8_t)(biome<SBIO_COUNT?biome:sex_land(r,records,sex_mix(seed,0,3u),1u<<SBIO_SHIP));   /* slow to make: never the land the party waits for */
    r->seen=1u<<r->here.biome;
}
static inline void sex_take_road(SexRun *r,unsigned which){
    r->here=r->road[which&1u];r->depth++;r->seen|=1u<<r->here.biome;
}
static inline uint32_t sex_place_seed(const SexRun *r){return sex_mix(r->seed,r->depth,100u+r->here.biome+(r->here.risky?50u:0u));}

/* ---- the monsters of a place ---- */
#define SEX_OUT 3u                       /* monsters in play at once: the game has three slots */
static inline unsigned sex_foe_count(const SexRun *r){
    const unsigned n=3u+r->depth+(r->here.risky?1u:0u);return n>SEX_FOES?SEX_FOES:n;
}
/* Walking distance from the arrival, 0xFFFF where nobody can walk. */
static inline void sex_distances(const SntTown *t,uint16_t far[SOMG_CELLS]){
    uint16_t q[SOMG_CELLS];unsigned head=0,n=0;
    memset(far,0xFF,SOMG_CELLS*sizeof(far[0]));
    const unsigned start=37u*SOMG_W+21u;far[start]=0;q[n++]=(uint16_t)start;
    while(head<n){
        const unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){
            const int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
            if(!snt_floor(t,x,y))continue;
            const unsigned k=(unsigned)y*SOMG_W+(unsigned)x;
            if(far[k]==0xFFFFu){far[k]=(uint16_t)(far[c]+1u);q[n++]=(uint16_t)k;}
        }
    }
}
/* Puts the place's monsters in its map records: groups in the rooms, or over
 * the ground of a place without rooms; never near the arrival, always on
 * ground the party can reach. The last one, farthest in, is the champion.
 * Returns how many were placed (0: this place holds no fight). */
static inline unsigned sex_place_foes(const SexRun *r,SntTown *t,const uint8_t *records){
    static uint16_t far[SOMG_CELLS];sex_distances(t,far);
    const uint32_t seed=sex_place_seed(r);
    const unsigned want=sex_foe_count(r);unsigned n=0,most=0;
    for(unsigned i=0;i<SOMG_CELLS;i++)if(far[i]!=0xFFFFu&&far[i]>most)most=far[i];
    memset(t->records,0,sizeof(t->records));
    for(unsigned k=0;k<want;k++){
        const int champion=k+1u==want;
        unsigned best=SOMG_CELLS,score=~0u;
        /* where it should stand: its room's middle, or a share of the way in */
        const unsigned room=t->rooms?champion?t->rooms-1u:k*t->rooms/(want-1u):0u;
        const unsigned way=champion?most:10u+(most>10u?(most-10u)*(k+1u)/want:0u);
        for(unsigned i=0;i<SOMG_CELLS;i++){
            const int x=(int)(i%SOMG_W),y=(int)(i/SOMG_W);
            if(far[i]==0xFFFFu||far[i]<9u||!snt_floor(t,x-1,y)||!snt_floor(t,x+1,y)||!snt_floor(t,x,y-1)||!snt_floor(t,x,y+1))continue;
            unsigned s;
            if(t->rooms)s=4u*(unsigned)(abs(x-(int)t->mid[room][0])+abs(y-(int)t->mid[room][1]));
            else s=4u*(unsigned)abs((int)far[i]-(int)way);
            int crowded=0;
            for(unsigned j=0;j<n;j++)crowded|=abs(x-(int)t->records[j][2])+abs(y-(int)t->records[j][3])<3;
            if(crowded)continue;
            s+=sex_mix(seed,i,k)%4u;
            if(s<score){score=s;best=i;}
        }
        if(best==SOMG_CELLS)continue;
        uint8_t *e=t->records[n++];
        e[0]=0;e[1]=n<=SEX_OUT?0x0F:0xFF;   /* the game holds three: the others wait their turn */
        e[2]=(uint8_t)(best%SOMG_W);e[3]=(uint8_t)(best/SOMG_W);e[4]=0x40;
        e[5]=(uint8_t)sbio_foe(r->here.biome,records,sex_level(r),sex_mix(seed,k,41u));e[6]=0x01;e[7]=0xC0;
    }
    t->count=n;t->hdr[7]=0xFF;                   /* the three monster slots, as on the game's fighting maps */
    return n;
}
/* The native monster's own HP times this, in percent: the lands' monsters have
 * levels of their own, so they are brought toward the level wanted. */
static inline unsigned sex_hp_percent(const SexRun *r,unsigned species,int champion,const uint8_t *records){
    const unsigned own=records[29u*species]?records[29u*species]:1u,want=sex_level(r);
    unsigned p=100u*(want+6u)/(own+6u);
    p=p<25u?25u:p>300u?300u:p;
    if(r->here.risky)p=p*5u/4u;
    if(champion)p*=2u;
    if(sex_has(r,SEX_R_EDGE))p=p*4u/5u;
    return p;
}

/* ---- the dangers of the land ---- */
#define SEX_WARN 75u                     /* frames between the mark and the blow */
#define SEX_REACH 26                     /* px */
static inline const char *sex_danger_name(unsigned hazard){
    static const char *const n[SBIO_HAZARDS]={"","embers","frost","spores","sparks","falling rock"};
    return n[hazard<SBIO_HAZARDS?hazard:0u];
}
/* Frames from one danger to the next; 0: a calm place. */
static inline unsigned sex_danger_every(const SexRun *r){
    if(som_biomes[r->here.biome].hazard==SBIO_CALM)return 0;
    return r->here.risky?360u:540u;
}
/* What it takes from someone standing in the mark, of their most HP. */
static inline unsigned sex_danger_damage(const SexRun *r,unsigned max_hp,int monster){
    unsigned d=max_hp*(monster?12u:7u+r->depth)/100u;
    if(!monster&&sex_has(r,SEX_R_CHARM))d/=2u;
    return d<1u?1u:d>200u?200u:d;
}

/* ---- the pay ---- */
static inline unsigned sex_pay(const SexRun *r){
    unsigned gp=(80u+60u*r->depth)*(r->here.risky?2u:1u);
    if(r->depth==SEX_DEPTHS)gp+=1500u;
    if(sex_has(r,SEX_R_COIN))gp+=gp/2u;
    return gp;
}
static inline unsigned sex_heal_percent(const SexRun *r){return sex_has(r,SEX_R_HERBS)?60u:25u;}

/* ---- the record: a text file of its own ---- */
static inline unsigned sex_bits(uint32_t v){unsigned n=0;for(;v;v&=v-1u)n++;return n;}
static inline size_t sex_write(const SexRecord *r,char *out,size_t cap){
    const int n=snprintf(out,cap,"SOMEXPEDITION 1\nruns %lu %lu\nplaces %lu\nkills %lu\ngold %lu\ndeepest %u\nlands %lx\nend\n",
        (unsigned long)r->runs,(unsigned long)r->finished,(unsigned long)r->places,(unsigned long)r->kills,
        (unsigned long)r->gold,r->deepest,(unsigned long)r->lands);
    return n>0&&(size_t)n<cap?(size_t)n:0u;
}
static inline int sex_read(SexRecord *r,const char *text){
    unsigned long a,b,c,d,e,l;unsigned deep;int used=0;
    memset(r,0,sizeof(*r));
    if(!text||sscanf(text,"SOMEXPEDITION 1 runs %lu %lu places %lu kills %lu gold %lu deepest %u lands %lx end%n",
                     &a,&b,&c,&d,&e,&deep,&l,&used)!=7||!used||b>a||deep>SEX_DEPTHS)return 0;
    r->runs=(uint32_t)a;r->finished=(uint32_t)b;r->places=(uint32_t)c;r->kills=(uint32_t)d;r->gold=(uint32_t)e;
    r->deepest=(uint8_t)deep;r->lands=(uint32_t)l;
    return 1;
}
#endif
