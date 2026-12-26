#ifndef FLXTR_SOM_SPY_H
#define FLXTR_SOM_SPY_H
/* Night work: Neko's contracts (player, 2026-12-24: "it plays like tenchu and
 * you have to sneak up on enemies"). One hero, alone, at night, in a place
 * made for the job. Guards walk their rounds; they see ahead of them, and
 * less far in the dark, and hear steps and noises: that is a danger, and a
 * way to call one over. One clean blow on a guard
 * who does not know is its end. Bring back the scroll, or see to a captain,
 * then get out the way you came in.
 *
 * Pure: the contract, the rounds, eyes and ears, the marks and the pay, the
 * lasting record. No I/O, no globals. The proxy makes the place, moves the
 * monsters that are the guards and lets the game's own combat do the rest.
 * A guard acts only on what it could see or hear: positions within its
 * sight, footsteps, a companion's cry. Never on the player's buttons. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "som_expedition.h"

#define SPY_GUARDS 8u
#define SPY_LIVE 3u                      /* the game's three monster slots */
#define SPY_TORCHES 3u
#define SPY_NOBODY 0xFFu
enum {SPY_SCROLL,SPY_CAPTAIN,SPY_KINDS};
enum {SPY_CALM,SPY_WONDER,SPY_ALERT,SPY_SEARCH,SPY_DOWN,SPY_STATES};
static const char *const spy_state_names[SPY_STATES]={"calm","wonders","alert","searches","down"};
enum {SPY_UP,SPY_RIGHT,SPY_DOWNWARD,SPY_LEFT};
static const int8_t spy_dx[4]={0,1,0,-1},spy_dy[4]={-1,0,1,0};

typedef struct {
    int x,y;                             /* px, feet */
    uint8_t state,dir,leg,species;
    uint8_t post[2][2];                  /* the two ends of its round, tiles */
    uint8_t goal[2];                     /* where it looks when it wonders or searches */
    uint8_t to[2],next[2],has;           /* the walk: its end, the next tile, one is chosen */
    uint16_t doubt;                      /* 0..SPY_SURE */
    uint16_t wait,left;                  /* frames it stands; frames left to look around */
    uint16_t lost;                       /* alert: frames without a sight of the hero */
} SpyGuard;
typedef struct {
    uint32_t seed,number;
    uint8_t kind,n,captain,taken,ready;  /* ready: the job is done, get out */
    uint8_t scroll[2],torch[SPY_TORCHES][2],torches,land;
    SpyGuard g[SPY_GUARDS];
    uint16_t far[SOMG_CELLS];            /* steps from the way in */
    /* for the mark */
    uint32_t frames;uint16_t alarms,silent,open,wondered;
} SpyJob;

/* ---- the contract ---- */
static inline uint32_t spy_seed(uint32_t seed,uint32_t number){return sex_mix(seed,number,777u);}
static inline unsigned spy_guards(uint32_t number){const unsigned n=4u+(number+1u)/2u;return n>SPY_GUARDS?SPY_GUARDS:n;}
/* Who stands guard: people and near-people, worse ones on later contracts.
 * No goblins (0x0B): they call for help, and the game writes the helper over
 * whoever it finds, also over the guard before the hero (2026-12-24). */
static inline unsigned spy_species(uint32_t number,uint32_t roll){
    static const uint8_t kind[5]={0x03,0x1F,0x19,0x3E,0x48};     /* archer, werewolf, chess knight, armoured man, dark ninja */
    const unsigned top=number<2u?2u:number<4u?3u:number<7u?4u:5u,low=top>3u?top-3u:0u;
    return kind[low+roll%(top-low)];
}
static inline int spy_tile_open(const SntTown *t,int x,int y){
    for(unsigned d=0;d<4u;d++)if(!snt_floor(t,x+somg_dx[d],y+somg_dy[d]))return 0;
    return snt_floor(t,x,y);
}
/* Steps to every tile from one tile. */
static inline void spy_steps(const SntTown *t,unsigned x,unsigned y,uint16_t far[SOMG_CELLS]){
    uint16_t q[SOMG_CELLS];unsigned head=0,n=0;
    memset(far,0xFF,SOMG_CELLS*sizeof(far[0]));
    if(!snt_floor(t,(int)x,(int)y))return;
    far[y*SOMG_W+x]=0;q[n++]=(uint16_t)(y*SOMG_W+x);
    while(head<n){
        const unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){
            const int nx=(int)(c%SOMG_W)+somg_dx[d],ny=(int)(c/SOMG_W)+somg_dy[d];
            if(!snt_floor(t,nx,ny))continue;
            const unsigned k=(unsigned)ny*SOMG_W+(unsigned)nx;
            if(far[k]==0xFFFFu){far[k]=(uint16_t)(far[c]+1u);q[n++]=(uint16_t)k;}
        }
    }
}
/* The straight way from the entrance to the prize: way[s] is the tile s steps
 * in. Returns its length. */
static inline unsigned spy_way(const SntTown *t,const uint16_t far[SOMG_CELLS],unsigned goal,uint16_t way[SOMG_CELLS]){
    unsigned c=goal,n=far[goal];
    way[n]=(uint16_t)c;
    for(unsigned s=n;s;s--){
        unsigned on=c;
        for(unsigned pass=0;pass<2u&&on==c;pass++)for(unsigned d=0;d<4u;d++){        /* through the open rather than along a wall */
            const int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
            if(!(pass?snt_floor(t,x,y):spy_tile_open(t,x,y))||far[(unsigned)y*SOMG_W+(unsigned)x]!=s-1u)continue;
            on=(unsigned)y*SOMG_W+(unsigned)x;break;
        }
        c=on;way[s-1u]=(uint16_t)c;
    }
    return n;
}
/* A place to stand on the way, `from` steps in or a little farther. */
static inline unsigned spy_on_way(const SntTown *t,const uint16_t *way,unsigned from,unsigned to){
    for(unsigned s=from;s<=to;s++)if(spy_tile_open(t,way[s]%SOMG_W,way[s]/SOMG_W))return s;
    return 0;
}
/* Draws the contract up over a finished place. 0: this place holds none. */
static inline int spy_draw(SpyJob *j,const SntTown *t,uint32_t seed,uint32_t number,unsigned land){
    static uint16_t round_[SOMG_CELLS];
    memset(j,0,sizeof(*j));
    j->seed=spy_seed(seed,number);j->number=number;j->land=(uint8_t)land;j->captain=SPY_NOBODY;
    j->kind=(uint8_t)(number%2u?SPY_CAPTAIN:SPY_SCROLL);
    sex_distances(t,j->far);
    unsigned most=0,goal=SOMG_CELLS;
    for(unsigned i=0;i<SOMG_CELLS;i++)
        if(j->far[i]!=0xFFFFu&&j->far[i]>most&&spy_tile_open(t,(int)(i%SOMG_W),(int)(i/SOMG_W))){most=j->far[i];goal=i;}
    if(goal==SOMG_CELLS||most<20u)return 0;
    j->scroll[0]=(uint8_t)(goal%SOMG_W);j->scroll[1]=(uint8_t)(goal/SOMG_W);
    /* posts: the first by the prize, the next two walk on the straight way to
     * it, from the third contract on a second one by the prize; the others
     * spread over the place. None near the way in. */
    static uint16_t way[SOMG_CELLS];const unsigned length=spy_way(t,j->far,goal,way);
    const unsigned want=spy_guards(number);
    for(unsigned k=0;k<want;k++){
        unsigned best=SOMG_CELLS,score=0,far_end=SOMG_CELLS;
        if(k==1u||k==2u){                            /* rounds that cross the hero's */
            unsigned a=length*(k==1u?60u:35u)/100u;if(a<12u)a=12u;
            const unsigned s=a+3u<length?spy_on_way(t,way,a,a+3u):0,e=s&&s+11u<length?spy_on_way(t,way,s+7u,s+11u):0;
            if(e){
                unsigned near=99u;
                for(unsigned o=0;o<k;o++){const unsigned d=(unsigned)(abs((int)(way[s]%SOMG_W)-(int)j->g[o].post[0][0])+abs((int)(way[s]/SOMG_W)-(int)j->g[o].post[0][1]));if(d<near)near=d;}
                if(near>=5u){best=way[s];far_end=way[e];}
            }
        }
        const int prize=!k||(k==3u&&number>=2u);
        for(unsigned i=0;i<SOMG_CELLS&&far_end==SOMG_CELLS;i++){
            const int x=(int)(i%SOMG_W),y=(int)(i/SOMG_W);
            if(j->far[i]==0xFFFFu||j->far[i]<12u||!spy_tile_open(t,x,y))continue;
            unsigned near=99u;
            for(unsigned o=0;o<k;o++){const unsigned d=(unsigned)(abs(x-(int)j->g[o].post[0][0])+abs(y-(int)j->g[o].post[0][1]));if(d<near)near=d;}
            if(near<5u)continue;
            if(prize)near=99u-(unsigned)(abs(x-(int)j->scroll[0])+abs(y-(int)j->scroll[1]));
            const unsigned s=4u*near+sex_mix(j->seed,i,k)%9u;
            if(s>score){score=s;best=i;}
        }
        if(best==SOMG_CELLS)break;
        SpyGuard *g=&j->g[j->n];
        memset(g,0,sizeof(*g));
        g->post[0][0]=g->post[1][0]=(uint8_t)(best%SOMG_W);g->post[0][1]=g->post[1][1]=(uint8_t)(best/SOMG_W);
        /* its round: another spot some way off, over the floor */
        spy_steps(t,best%SOMG_W,best/SOMG_W,round_);
        unsigned other=far_end<SOMG_CELLS?far_end:best;score=0;
        for(unsigned i=0;i<SOMG_CELLS&&far_end==SOMG_CELLS;i++){
            if(round_[i]<5u||round_[i]>11u||j->far[i]<9u||!spy_tile_open(t,(int)(i%SOMG_W),(int)(i/SOMG_W)))continue;
            const unsigned s=1u+sex_mix(j->seed,i,40u+k)%1000u;
            if(s>score){score=s;other=i;}
        }
        g->post[1][0]=(uint8_t)(other%SOMG_W);g->post[1][1]=(uint8_t)(other/SOMG_W);
        g->x=16*(int)g->post[0][0]+8;g->y=16*(int)g->post[0][1]+8;g->leg=1;
        g->dir=(uint8_t)(sex_mix(j->seed,k,3u)&3u);g->species=(uint8_t)spy_species(number,sex_mix(j->seed,k,5u));
        if(g->species==0x03u){                       /* arrows hurt: one archer to three guards, no more */
            unsigned archers=0;for(unsigned o=0;o<j->n;o++)archers+=j->g[o].species==0x03u;
            if(3u*archers>j->n)g->species=0x1F;
        }
        j->n++;
    }
    if(j->n<3u)return 0;
    if(j->kind==SPY_CAPTAIN)j->captain=0;
    /* light to keep out of: by a guard's post, one step aside */
    for(unsigned k=0;k<j->n&&j->torches<SPY_TORCHES;k+=2u){
        const SpyGuard *g=&j->g[k];
        for(unsigned d=0;d<4u;d++){
            const int x=(int)g->post[0][0]+2*spy_dx[(d+k)&3u],y=(int)g->post[0][1]+2*spy_dy[(d+k)&3u];
            if(!spy_tile_open(t,x,y))continue;
            j->torch[j->torches][0]=(uint8_t)x;j->torch[j->torches][1]=(uint8_t)y;j->torches++;break;
        }
    }
    return 1;
}

/* The prize is taken: the watch changes. The nearest calm guards leave their
 * rounds for the way out (one, from the fourth contract on two). They walk
 * there; nobody appears. Returns how many. */
static inline unsigned spy_stir(SpyJob *j,const SntTown *t){
    static uint16_t way[SOMG_CELLS];uint8_t sent[SPY_GUARDS]={0};unsigned n=0;
    const unsigned length=spy_way(t,j->far,(unsigned)j->scroll[1]*SOMG_W+j->scroll[0],way),want=j->number>=3u?2u:1u;
    for(;n<want;n++){
        unsigned s=0,e=0;
        for(unsigned a=12u+n*8u;a+3u<length&&!e;a++){
            s=spy_on_way(t,way,a,a);
            if(s)e=spy_on_way(t,way,s+3u,s+11u<length?s+11u:length-1u);
        }
        if(!e)break;
        unsigned best=SPY_GUARDS,least=0xFFFFu;
        for(unsigned k=0;k<j->n;k++){
            const SpyGuard *g=&j->g[k];
            const int d=abs(g->x/16-(int)(way[s]%SOMG_W))+abs(g->y/16-(int)(way[s]/SOMG_W));
            if(g->state==SPY_CALM&&!sent[k]&&k!=j->captain&&(unsigned)d<least){least=(unsigned)d;best=k;}
        }
        if(best==SPY_GUARDS)break;
        SpyGuard *g=&j->g[best];sent[best]=1;
        g->post[0][0]=(uint8_t)(way[s]%SOMG_W);g->post[0][1]=(uint8_t)(way[s]/SOMG_W);
        g->post[1][0]=(uint8_t)(way[e]%SOMG_W);g->post[1][1]=(uint8_t)(way[e]/SOMG_W);
        g->leg=0;g->wait=60u;g->has=0;
    }
    return n;
}

/* ---- eyes and ears ---- */
#define SPY_SURE 256u                    /* doubt: now it knows */
#define SPY_WONDERS 96u                  /* doubt: now it goes to look */
#define SPY_RUN_HEARD 88                 /* px: someone running */
#define SPY_WALK_HEARD 34                /* px: someone walking, and not for long */
#define SPY_CRY_HEARD 128                /* px: an alarm */
#define SPY_SWING_HEARD 80               /* px: a weapon through empty air: a noise to lure with */
#define SPY_LOSES 420u                   /* frames without a sight before it gives a chase up */
enum {SPY_STILL,SPY_WALKS,SPY_RUNS};
/* How far it sees someone who stands in this light (256 = daylight). Small
 * (player, 2026-12-24: "use small radius and sound"): the ears do the rest. */
static inline int spy_sight(unsigned light){return 40+(int)((light>256u?256u:light)*48u>>8);}
static inline int spy_dist(int dx,int dy){dx=dx<0?-dx:dx;dy=dy<0?-dy:dy;return dx>dy?dx+dy/2:dy+dx/2;}
/* Nothing but floor between two points of the place. */
static inline int spy_line(const SntTown *t,int x,int y,int tx,int ty){
    const int dx=tx-x,dy=ty-y,n=(abs(dx)>abs(dy)?abs(dx):abs(dy))/6;
    for(int i=1;i<n;i++)if(!snt_floor(t,(x+dx*i/n)/16,(y+dy*i/n)/16))return 0;
    return 1;
}
/* Within the wedge it looks along. A guard who hunts looks wider. */
static inline int spy_in_view(const SpyGuard *g,int hx,int hy,unsigned light){
    const int dx=hx-g->x,dy=hy-g->y;
    const int ahead=dx*spy_dx[g->dir]+dy*spy_dy[g->dir],across=abs(dx*spy_dy[g->dir])+abs(dy*spy_dx[g->dir]);
    const int hunts=g->state==SPY_ALERT||g->state==SPY_SEARCH;
    int range=spy_sight(light);if(hunts)range+=range/3;
    return ahead>0&&ahead<=range&&across<=8+(hunts?ahead:ahead*2/3);
}
static inline int spy_sees(const SpyGuard *g,const SntTown *t,int hx,int hy,unsigned light){
    return spy_in_view(g,hx,hy,light)&&spy_line(t,g->x,g->y,hx,hy);
}
static inline unsigned spy_toward(int dx,int dy){return abs(dx)>abs(dy)?dx>0?SPY_RIGHT:SPY_LEFT:dy>0?SPY_DOWNWARD:SPY_UP;}
static inline void spy_look_at(SpyGuard *g,int x,int y){g->goal[0]=(uint8_t)(x/16);g->goal[1]=(uint8_t)(y/16);g->left=300u;}
/* One frame of one guard's senses. `pace`: SPY_STILL, SPY_WALKS, SPY_RUNS.
 * Returns the new state when it changed, else SPY_STATES. */
static int spy_ears=100;                    /* how far the hero is heard, in 100: what he wears */
static inline unsigned spy_sense(SpyGuard *g,const SntTown *t,int hx,int hy,unsigned light,unsigned pace,int *seen_out){
    if(g->state==SPY_DOWN)return SPY_STATES;
    const int d=spy_dist(hx-g->x,hy-g->y),seen=spy_sees(g,t,hx,hy,light);
    if(seen_out)*seen_out=seen;
    if(g->state==SPY_ALERT){
        if(seen||d<28){g->lost=0;spy_look_at(g,hx,hy);}
        else if(++g->lost>=SPY_LOSES){g->state=SPY_SEARCH;g->doubt=SPY_WONDERS;g->left=300u;g->wait=0;return SPY_SEARCH;}
        return SPY_STATES;
    }
    unsigned up=0;
    if(seen){const int range=spy_sight(light);up=d<30?48u:3u+(unsigned)(range>d?(range-d)/6:0);if(g->state==SPY_SEARCH)up*=2u;}
    else if(pace==SPY_RUNS&&d<SPY_RUN_HEARD*spy_ears/100)up=6u;
    else if(pace==SPY_WALKS&&d<SPY_WALK_HEARD*spy_ears/100)up=1u;
    if(up){g->doubt=(uint16_t)(g->doubt+up>SPY_SURE?SPY_SURE:g->doubt+up);}
    else if(g->doubt)g->doubt--;
    if(g->doubt>=SPY_SURE&&seen){g->state=SPY_ALERT;g->lost=0;spy_look_at(g,hx,hy);return SPY_ALERT;}   /* only eyes make it sure */
    if(up&&g->doubt>=SPY_WONDERS){
        spy_look_at(g,hx,hy);
        if(g->state==SPY_CALM){g->state=SPY_WONDER;g->wait=45u;g->dir=(uint8_t)spy_toward(hx-g->x,hy-g->y);return SPY_WONDER;}
    }
    if((g->state==SPY_WONDER||g->state==SPY_SEARCH)&&!g->left&&g->doubt<SPY_WONDERS){g->state=SPY_CALM;g->wait=30u;return SPY_CALM;}
    return SPY_STATES;
}
/* A cry, a blow, a falling companion near by: it comes to look. */
static inline int spy_hears_cry(SpyGuard *g,int x,int y,int reach){
    if(g->state==SPY_DOWN||g->state==SPY_ALERT||spy_dist(x-g->x,y-g->y)>reach)return 0;
    if(g->doubt<SPY_WONDERS)g->doubt=SPY_WONDERS;
    g->state=SPY_SEARCH;g->wait=20u;spy_look_at(g,x,y);return 1;
}
/* How far the hero is heard now, for the ring on the ground. */
static inline int spy_loud(unsigned pace){return (pace==SPY_RUNS?SPY_RUN_HEARD:pace==SPY_WALKS?SPY_WALK_HEARD:0)*spy_ears/100;}
/* May this blow end it? It must not know: calm or wondering, and the one who
 * strikes out of its sight, close by. */
static inline int spy_silent(const SpyGuard *g,int hx,int hy,unsigned light){
    return (g->state==SPY_CALM||g->state==SPY_WONDER||g->state==SPY_SEARCH)&&spy_dist(hx-g->x,hy-g->y)<=52&&!spy_in_view(g,hx,hy,light);
}

/* ---- the rounds ---- */
/* One step of a guard who does not fight: 1 px, on every second frame, along
 * the floor; at each end it stands and looks around. `far`: scratch, filled
 * once for every tile walked, not on every frame. */
static inline void spy_walk(SpyGuard *g,const SntTown *t,uint32_t frame,uint16_t far[SOMG_CELLS]){
    if(g->state==SPY_DOWN||g->state==SPY_ALERT)return;
    if(g->wait){
        g->wait--;
        if(!(g->state==SPY_WONDER&&g->left)&&g->wait<1000u&&g->wait%50u==25u)g->dir=(uint8_t)((g->dir+(g->wait/50u&1u?1u:3u))&3u);
        return;
    }
    const int looks=g->state==SPY_WONDER||g->state==SPY_SEARCH;
    if(looks&&g->left)g->left--;
    if(frame&1u&&g->state!=SPY_SEARCH)return;
    const uint8_t *to=looks&&g->left?g->goal:g->post[g->leg&1u];
    const int tx=16*(int)to[0]+8,ty=16*(int)to[1]+8,cx=g->x/16,cy=g->y/16;
    if(abs(g->x-tx)<=1&&abs(g->y-ty)<=1){
        if(looks&&g->left){g->left=0;g->wait=120u;}
        else{g->leg^=1u;g->wait=100u;}
        return;
    }
    if(g->to[0]!=to[0]||g->to[1]!=to[1]){g->to[0]=to[0];g->to[1]=to[1];g->has=0;}
    if(g->has&&abs(g->x-16*(int)g->next[0]-8)<=1&&abs(g->y-16*(int)g->next[1]-8)<=1)g->has=0;
    if(!g->has){
        g->next[0]=to[0];g->next[1]=to[1];
        if(cx!=(int)to[0]||cy!=(int)to[1]){
            unsigned best;int pick=-1;
            spy_steps(t,to[0],to[1],far);
            best=cx>=0&&cy>=0&&cx<(int)SOMG_W&&cy<(int)SOMG_H?far[(unsigned)cy*SOMG_W+(unsigned)cx]:0xFFFFu;
            for(unsigned d=0;d<4u;d++){              /* straight on while that is as short */
                const unsigned way=(g->dir+d)&3u;const int x=cx+spy_dx[way],y=cy+spy_dy[way];
                if(!snt_floor(t,x,y))continue;
                const unsigned f=far[(unsigned)y*SOMG_W+(unsigned)x];
                if(f<best){best=f;pick=(int)way;}
            }
            if(pick<0){if(looks)g->left=0;else g->leg^=1u;g->wait=100u;return;}
            g->next[0]=(uint8_t)(cx+spy_dx[pick]);g->next[1]=(uint8_t)(cy+spy_dy[pick]);
        }
        g->has=1;
    }
    const int gx=16*(int)g->next[0]+8,gy=16*(int)g->next[1]+8;
    const int dx=gx-g->x,dy=gy-g->y;
    g->dir=(uint8_t)spy_toward(dx,dy);
    if(abs(dx)>abs(dy))g->x+=dx>0?1:-1;else g->y+=dy>0?1:-1;
}

/* ---- the mark and the pay ---- */
enum {SPY_THUG,SPY_NINJA,SPY_MASTER,SPY_GRAND,SPY_RANKS};
static const char *const spy_rank_names[SPY_RANKS]={"Thug","Ninja","Master","Grand Master"};
#define SPY_PAR 18000u                   /* frames: five minutes */
static inline unsigned spy_score(const SpyJob *j){
    int s=100-20*(int)j->alarms-10*(int)j->open-2*(int)j->wondered;
    if(j->frames>SPY_PAR)s-=(int)((j->frames-SPY_PAR)/600u);
    s+=3*(int)j->silent;
    return s<0?0u:s>100?100u:(unsigned)s;
}
/* The best mark is for a hunter in the dark, not for one who only slipped
 * by: so many must have fallen without a sound. */
static inline unsigned spy_need(uint32_t number){return number<2u?1u:number<6u?2u:3u;}
static inline unsigned spy_rank(const SpyJob *j){
    const unsigned s=spy_score(j);
    return s>=95u&&!j->alarms&&j->silent>=spy_need(j->number)?SPY_GRAND:s>=75u?SPY_MASTER:s>=45u?SPY_NINJA:SPY_THUG;
}
static inline unsigned spy_pay(const SpyJob *j){
    static const uint8_t part[SPY_RANKS]={50,80,110,150};
    const unsigned base=160u+30u*(j->number>10u?10u:j->number);
    return base*part[spy_rank(j)]/100u;
}

/* ---- the record: a text file of its own ---- */
typedef struct {uint32_t next,done,failed,silent,gold,owed,rank[SPY_RANKS];} SpyRecord;
static inline size_t spy_write(const SpyRecord *r,char *out,size_t cap){
    const int n=snprintf(out,cap,"SOMSPY 1\nnext %lu\njobs %lu %lu\nsilent %lu\ngold %lu %lu\nranks %lu %lu %lu %lu\nend\n",
        (unsigned long)r->next,(unsigned long)r->done,(unsigned long)r->failed,(unsigned long)r->silent,(unsigned long)r->gold,
        (unsigned long)r->owed,(unsigned long)r->rank[0],(unsigned long)r->rank[1],(unsigned long)r->rank[2],(unsigned long)r->rank[3]);
    return n>0&&(size_t)n<cap?(size_t)n:0u;
}
static inline int spy_read(SpyRecord *r,const char *text){
    unsigned long v[10];int used=0;
    memset(r,0,sizeof(*r));
    if(!text||sscanf(text,"SOMSPY 1 next %lu jobs %lu %lu silent %lu gold %lu %lu ranks %lu %lu %lu %lu end%n",
                     &v[0],&v[1],&v[2],&v[3],&v[4],&v[5],&v[6],&v[7],&v[8],&v[9],&used)!=10||!used)return 0;
    if(v[1]!=v[6]+v[7]+v[8]+v[9]||v[0]!=v[1]||v[5]>9999u)return 0;
    r->next=(uint32_t)v[0];r->done=(uint32_t)v[1];r->failed=(uint32_t)v[2];r->silent=(uint32_t)v[3];
    r->gold=(uint32_t)v[4];r->owed=(uint32_t)v[5];
    for(unsigned i=0;i<SPY_RANKS;i++)r->rank[i]=(uint32_t)v[6u+i];
    return 1;
}
/* The job is done and the hero is out: into the record, once. */
static inline unsigned spy_settle(SpyRecord *r,const SpyJob *j){
    if(r->next!=j->number||!j->ready)return 0;
    const unsigned gp=spy_pay(j);
    r->next++;r->done++;r->silent+=j->silent;r->gold+=gp;r->owed+=gp;r->rank[spy_rank(j)]++;
    if(r->owed>9999u)r->owed=9999u;
    return gp;
}
#endif
