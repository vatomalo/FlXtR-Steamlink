#ifndef FLXTR_SOM_SHADOW_WALK_H
#define FLXTR_SOM_SHADOW_WALK_H
/* Where the people of the Town of Shadows go, and how: by day they stand near
 * someone they spoke up for or keep an eye on someone they accused, at a
 * trial they gather round, at night they go home. Pure: a grid of open cells
 * in, one step direction out; the proxy walks them with the game's own actor
 * walk. Goals come from what was said aloud only, so nobody's place gives
 * away what the player could not know. */
#include <stdint.h>
#include <string.h>
#include "som_manaplay_world.h"

#define SWK_W 64u
#define SWK_H 64u
#define SWK_NONE 0xFFFFu
#define SWK_CELL(x,y) ((uint16_t)((y)*SWK_W+(x)))
#define SWK_NEAR 4u                    /* cells: by someone's house */
typedef struct {
    uint8_t open[SWK_W*SWK_H/8u];      /* cells people may stand on */
    uint16_t home[MP_MAX],at[MP_MAX],goal[MP_MAX];
    uint8_t wait[MP_MAX];              /* times the way was taken: then stay a while */
    uint32_t rng;uint8_t n,seen_phase,seen_day,ready;
} SomShadowWalk;

static inline int swk_open(const SomShadowWalk *s,unsigned c){return c<SWK_W*SWK_H&&(s->open[c>>3]>>(c&7u)&1u);}
static inline void swk_set(SomShadowWalk *s,unsigned x,unsigned y){
    if(x<SWK_W&&y<SWK_H)s->open[SWK_CELL(x,y)>>3]|=(uint8_t)(1u<<(SWK_CELL(x,y)&7u));}
static inline unsigned swk_dist(unsigned a,unsigned b){
    const int dx=(int)(a%SWK_W)-(int)(b%SWK_W),dy=(int)(a/SWK_W)-(int)(b/SWK_W);
    return (unsigned)((dx<0?-dx:dx)+(dy<0?-dy:dy));}
static inline uint32_t swk_rand(SomShadowWalk *s,uint32_t n){
    s->rng=s->rng*1664525u+1013904223u;return n?(s->rng>>16)%n:0u;}
static inline void swk_begin(SomShadowWalk *s,unsigned n,uint32_t seed){
    memset(s,0,sizeof(*s));s->n=(uint8_t)(n<MP_MAX?n:MP_MAX);s->rng=seed|1u;s->seen_phase=255u;
    for(unsigned i=0;i<MP_MAX;i++)s->home[i]=s->at[i]=s->goal[i]=SWK_NONE;
}
/* The open cell nearest to `want` steps from `centre` that nobody aims for. */
static inline unsigned swk_place(SomShadowWalk *s,unsigned who,unsigned centre,unsigned want){
    unsigned best=SWK_NONE,score=~0u;
    const int cx=(int)(centre%SWK_W),cy=(int)(centre/SWK_W);
    for(int y=cy-7;y<=cy+7;y++)for(int x=cx-7;x<=cx+7;x++){
        if(x<1||y<1||x>=(int)SWK_W-1||y>=(int)SWK_H-1)continue;
        const unsigned c=SWK_CELL((unsigned)x,(unsigned)y);
        if(!swk_open(s,c))continue;
        int taken=0;
        for(unsigned i=0;i<s->n&&!taken;i++)
            if(i!=who&&((s->goal[i]!=SWK_NONE&&swk_dist(s->goal[i],c)<2u)||(s->at[i]!=SWK_NONE&&swk_dist(s->at[i],c)<1u)))taken=1;
        if(taken)continue;
        const unsigned d=swk_dist(c,centre),off=d>want?d-want:want-d;
        const unsigned sc=off*16u+swk_rand(s,12u);
        if(sc<score){score=sc;best=c;}
    }
    return best;
}
/* Whom seat `i` spoke for or against last, aloud: its seat, *against set. */
static inline unsigned swk_tie(const MpPublic *p,unsigned heard,unsigned i,int *against){
    for(unsigned k=heard<p->nst?heard:p->nst;k-->0u;){
        const MpStmt *st=&p->st[k];
        if(st->speaker!=i||st->subject>=p->n||st->subject==i)continue;
        if(st->type==MP_S_DEFEND){*against=0;return st->subject;}
        if(st->type==MP_S_ACCUSE){*against=1;return st->subject;}
    }
    return MP_NONE;
}
/* New goals when the hour changes. `spot` is the square (day). */
static inline void swk_plan(SomShadowWalk *s,const MpWorld *w,unsigned spot){
    const MpPublic *p=&w->s.pub;
    const unsigned trial=!w->night&&p->phase>=MP_PH_DEFENCE&&p->phase<=MP_PH_JUDGE&&w->s.defendant<w->s.n;
    const uint8_t phase=w->over?3u:w->night?1u:trial?2u:0u;
    if(phase==s->seen_phase&&p->day==s->seen_day)return;
    s->seen_phase=phase;s->seen_day=p->day;
    for(unsigned i=0;i<s->n;i++)s->goal[i]=SWK_NONE;
    for(unsigned i=0;i<s->n;i++){
        if(s->home[i]==SWK_NONE||w->gone[i])continue;          /* heroes follow the game */
        s->wait[i]=0;
        if(phase==1u){s->goal[i]=s->home[i];continue;}
        if(phase==2u){
            const unsigned d=w->s.defendant,mid=s->at[d]!=SWK_NONE?s->at[d]:spot;
            s->goal[i]=(uint16_t)(i==d?s->at[i]:swk_place(s,i,mid,3u));continue;}
        if(phase==3u){s->goal[i]=(uint16_t)swk_place(s,i,spot,2u);continue;}
        int against=0;const unsigned tie=swk_tie(p,w->shown_st,i,&against);
        const unsigned social=w->s.seat[i].traits.v[MP_T_EMPATHY];
        if(tie!=MP_NONE&&s->at[tie]!=SWK_NONE&&!w->gone[tie])
            s->goal[i]=(uint16_t)swk_place(s,i,s->home[tie]!=SWK_NONE?s->home[tie]:s->at[tie],against?5u:2u);
        else s->goal[i]=(uint16_t)swk_place(s,i,social>=50u?spot:s->home[i],social>=50u?3u:2u);
    }
}
/* The next step of `who` toward its goal: 0 up, 1 down, 2 right, 3 left, or
 * -1 to stand. A breadth-first search from the goal; other people block. */
static inline int swk_step(SomShadowWalk *s,unsigned who,const uint16_t *also,unsigned nalso){
    static uint8_t dist[SWK_W*SWK_H];static uint16_t queue[SWK_W*SWK_H];
    const unsigned from=s->at[who],to=s->goal[who];
    if(from==SWK_NONE||to==SWK_NONE||from==to||!swk_open(s,to))return -1;
    if(s->wait[who]>8u)return -1;
    memset(dist,255,sizeof(dist));
    unsigned h=0,t=0;queue[t++]=(uint16_t)to;dist[to]=0;
    static const int step[4]={-(int)SWK_W,(int)SWK_W,1,-1};
    while(h<t&&dist[from]==255u){
        const unsigned c=queue[h++];
        if(dist[c]>=250u)continue;
        for(unsigned d=0;d<4u;d++){
            const unsigned e=(unsigned)((int)c+step[d]);
            if(e>=SWK_W*SWK_H||dist[e]!=255u||(!swk_open(s,e)&&e!=from))continue;
            dist[e]=(uint8_t)(dist[c]+1u);queue[t++]=(uint16_t)e;
        }
    }
    if(dist[from]==255u)return -1;
    int best=-1;unsigned near=dist[from];
    for(unsigned d=0;d<4u;d++){
        const unsigned e=(unsigned)((int)from+step[d]);int taken=0;
        if(e>=SWK_W*SWK_H||dist[e]>=near)continue;
        for(unsigned i=0;i<s->n&&!taken;i++)if(i!=who&&s->at[i]==e)taken=1;
        for(unsigned i=0;i<nalso&&!taken;i++)if(also[i]==e)taken=1;
        if(!taken){near=dist[e];best=(int)d;}
    }
    if(best<0)s->wait[who]++;
    return best;
}
/* The seat whose house is nearest to `cell` (MP_NONE: not by any). */
static inline unsigned swk_house(const SomShadowWalk *s,const MpWorld *w,unsigned cell){
    unsigned best=MP_NONE,d=SWK_NEAR+1u;
    if(cell==SWK_NONE)return MP_NONE;
    for(unsigned i=0;i<s->n;i++){
        if(s->home[i]==SWK_NONE||w->gone[i])continue;
        const unsigned k=swk_dist(s->home[i],cell);
        if(k<d){d=k;best=i;}
    }
    return best;
}
#endif
