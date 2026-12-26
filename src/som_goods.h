#ifndef FLXTR_SOM_GOODS_H
#define FLXTR_SOM_GOODS_H
/* What the towns have, need and pay (docs/SOM-FOLK.md, "Goods").
 *
 * Every settlement keeps a stock of a few goods, 0..40, 20 is enough. Who
 * lives there decides it: a farmer makes food, a cook uses it, everybody
 * eats. Four times a day each stock moves towards what its people can keep
 * up, and traders carry some of every good down the roads from where there
 * is more to where there is less. Camps the party has beaten or made peace
 * with make a town's country safe (more comes in); lost fights and broken
 * words bring raids (less of everything, and the roads stay empty).
 *
 * Nothing is simulated in between: a stock is a number per town and good,
 * and a week away is 28 small steps at once.
 *
 * Pure. Tested by tests/som_goods_test.c. */
#include <stdint.h>
#include <string.h>
#define SG_GOODS 8u
#define SG_TOWNS 32u
#define SG_JOBS 64u
#define SG_ROADS 32u
#define SG_MAPS 512u
#define SG_FULL 40
#define SG_ENOUGH 20
#define SG_LOW 12                   /* short of it: people talk, prices rise */
#define SG_HIGH 28                  /* plenty */
#define SG_TICKS_DAY 4u
#define SG_LOAD 6                   /* what one load takes from a stock and gives another */
#define SG_NONE 0xFFu
#define SG_LANDS 32u
#define SG_FAME 3u                 /* arena wins people still talk about, at most */
typedef struct {uint32_t id,name,load;uint16_t price;} SgGood;           /* texts of the pack; price of a load */
typedef struct {
    SgGood good[SG_GOODS];uint8_t uses[SG_JOBS],makes[SG_JOBS];           /* one bit per good */
    struct {uint8_t a,b;} road[SG_ROADS];uint8_t country[SG_MAPS];        /* town + 1 */
    int8_t want[SG_TOWNS][SG_GOODS];                                      /* the stock its people can keep up */
    struct {uint32_t land;uint8_t good;} brings[SG_LANDS];                /* what a kind of land (hash of its name) is good for */
    unsigned goods,roads,towns,lands;
} SgRules;
typedef struct {
    uint8_t stock[SG_TOWNS][SG_GOODS];uint32_t tick;uint8_t load,from;uint16_t paid;   /* load: good + 1 */
    uint8_t safe[SG_TOWNS],raid[SG_TOWNS],fame;                           /* of the moment, not saved */
} SgState;

static inline int sg_clip(int v){return v<0?0:v>SG_FULL?SG_FULL:v;}
/* makers and users per town and good, eaters per town; good 0 is what everybody eats */
static inline void sg_settle(SgRules *r,const uint8_t makers[SG_TOWNS][SG_GOODS],const uint8_t users[SG_TOWNS][SG_GOODS],const uint8_t *eaters){
    for(unsigned t=0;t<r->towns;t++)for(unsigned g=0;g<r->goods;g++){
        const int v=SG_ENOUGH-3+9*makers[t][g]-3*users[t][g]-(g?0:eaters[t]/4);
        r->want[t][g]=(int8_t)(v<3?3:v>36?36:v);}
}
static inline void sg_tick(const SgRules *r,SgState *s){
    for(unsigned t=0;t<r->towns;t++)for(unsigned g=0;g<r->goods;g++){
        const int want=sg_clip(r->want[t][g]+2*(s->safe[t]>3u?3:s->safe[t])-4*(s->raid[t]>2u?2:s->raid[t])),d=want-s->stock[t][g];
        s->stock[t][g]=(uint8_t)sg_clip(s->stock[t][g]+(d>0?(d+7)/8:-((7-d)/8)));}
    for(unsigned i=0;i<r->roads;i++){
        const unsigned a=r->road[i].a,b=r->road[i].b;if(s->raid[a]||s->raid[b])continue;     /* nobody sets out */
        for(unsigned g=0;g<r->goods;g++){
            const int d=(int)s->stock[a][g]-s->stock[b][g],by=d/(s->safe[a]&&s->safe[b]?5:8);
            s->stock[a][g]=(uint8_t)(s->stock[a][g]-by);s->stock[b][g]=(uint8_t)(s->stock[b][g]+by);}
    }
}
/* Up to `tick` (a quarter of a day each); more than a week away counts as a week. */
static inline unsigned sg_run(const SgRules *r,SgState *s,uint32_t tick){
    unsigned n=0;
    if(!s->tick){                                             /* a new world, or a save from before: as it has long been */
        uint8_t safe[SG_TOWNS],raid[SG_TOWNS];memcpy(safe,s->safe,sizeof(safe));memcpy(raid,s->raid,sizeof(raid));
        memset(s->safe,0,sizeof(safe));memset(s->raid,0,sizeof(raid));
        for(unsigned t=0;t<r->towns;t++)for(unsigned g=0;g<r->goods;g++)s->stock[t][g]=(uint8_t)r->want[t][g];
        for(n=0;n<40u;n++)sg_tick(r,s);
        memcpy(s->safe,safe,sizeof(safe));memcpy(s->raid,raid,sizeof(raid));s->tick=tick+1u;return n;
    }
    if(tick+1u<s->tick)s->tick=tick+1u;                       /* an older save */
    for(;s->tick<tick+1u&&n<7u*SG_TICKS_DAY;n++){sg_tick(r,s);s->tick++;}
    s->tick=tick+1u;return n;
}
/* What something costs there, by how much there is of the good. */
static inline unsigned sg_percent(unsigned stock){return stock<=6u?160u:stock<=(unsigned)SG_LOW?130u:stock<(unsigned)SG_HIGH?100u:stock<34u?85u:70u;}
static inline unsigned sg_price(const SgState *s,unsigned town,unsigned good,unsigned base){
    const unsigned v=(base*sg_percent(s->stock[town%SG_TOWNS][good%SG_GOODS])+50u)/100u;return base&&!v?1u:v;
}
static inline unsigned sg_short(const SgRules *r,const SgState *s,unsigned town){
    unsigned best=SG_NONE;int low=SG_LOW+1;for(unsigned g=0;g<r->goods;g++)if(s->stock[town][g]<low){low=s->stock[town][g];best=g;}
    return best;
}
static inline unsigned sg_plenty(const SgRules *r,const SgState *s,unsigned town){
    unsigned best=SG_NONE;int high=SG_HIGH-1;for(unsigned g=0;g<r->goods;g++)if(s->stock[town][g]>high){high=s->stock[town][g];best=g;}
    return best;
}
/* What a merchant would part with: what there is most of. */
static inline unsigned sg_offer(const SgRules *r,const SgState *s,unsigned town){
    unsigned best=SG_NONE;int high=SG_ENOUGH-1;for(unsigned g=0;g<r->goods;g++)if(s->stock[town][g]>high){high=s->stock[town][g];best=g;}
    return best;
}
/* Where a good is dearest, not `town` itself. */
static inline unsigned sg_market(const SgRules *r,const SgState *s,unsigned good,unsigned town){
    unsigned best=SG_NONE;int low=SG_FULL+1;for(unsigned t=0;t<r->towns;t++)if(t!=town&&s->stock[t][good]<low){low=s->stock[t][good];best=t;}
    return best;
}
static inline unsigned sg_buy_price(const SgRules *r,const SgState *s,unsigned town,unsigned good){return sg_price(s,town,good,r->good[good].price);}
/* A merchant pays a fifth less than it is worth (so two towns never pass one load to and fro), and for their own town's goods what was paid at most. */
static inline unsigned sg_sell_price(const SgRules *r,const SgState *s,unsigned town){
    const unsigned good=s->load-1u,v=sg_price(s,town,good,r->good[good].price)*4u/5u;
    return town==s->from&&v>s->paid*9u/10u?s->paid*9u/10u:v;
}
static inline void sg_add(SgState *s,unsigned town,unsigned good,int by){s->stock[town][good]=(uint8_t)sg_clip(s->stock[town][good]+by);}
static inline void sg_bought(SgState *s,unsigned town,unsigned good,unsigned paid){sg_add(s,town,good,-SG_LOAD);s->load=(uint8_t)(good+1u);s->from=(uint8_t)town;s->paid=(uint16_t)paid;}
static inline void sg_sold(SgState *s,unsigned town){sg_add(s,town,s->load-1u,SG_LOAD);s->load=0;s->from=0;s->paid=0;}
/* ---- what the other modes leave behind (docs/SOM-FOLK.md, "What you do elsewhere") ---- */
/* The town a map belongs to; far from all of them the one most roads lead to. */
static inline unsigned sg_town_of(const SgRules *r,unsigned map){
    if(map<SG_MAPS&&r->country[map])return r->country[map]-1u;
    unsigned best=0,most=0;for(unsigned t=0;t<r->towns;t++){unsigned n=0;for(unsigned i=0;i<r->roads;i++)n+=r->road[i].a==t||r->road[i].b==t;if(n>most){most=n;best=t;}}
    return best;
}
/* An expedition carried through: what that land has, more from further out. Returns the good, *by how much was new. */
static inline unsigned sg_bring(const SgRules *r,SgState *s,unsigned town,uint32_t land,unsigned places,unsigned *by){
    *by=0;if(!s->tick||town>=r->towns)return SG_NONE;
    for(unsigned i=0;i<r->lands;i++)if(r->brings[i].land==land){
        const unsigned g=r->brings[i].good,was=s->stock[town][g];sg_add(s,town,g,2*(int)(places>4u?4u:places)+2);
        *by=s->stock[town][g]-was;return g;}
    return SG_NONE;
}
/* Whoever won in the arena lately is glad company: a tenth less for each win. */
static inline unsigned sg_known(const SgState *s,unsigned cost){
    const unsigned f=s->fame>SG_FAME?SG_FAME:s->fame,v=(cost*(10u-f)+5u)/10u;return cost&&!v?1u:v;
}
/* Wages where the work's own goods are short: 100, 125, 150 %. */
static inline unsigned sg_wage(const SgRules *r,const SgState *s,unsigned town,unsigned job){
    unsigned low=SG_ENOUGH;for(unsigned g=0;g<r->goods;g++)if((r->makes[job]>>g&1u)&&s->stock[town][g]<low)low=s->stock[town][g];
    return low<=6u?150u:low<=(unsigned)SG_LOW?125u:100u;
}
#endif
