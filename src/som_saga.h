#ifndef FLXTR_SOM_SAGA_H
#define FLXTR_SOM_SAGA_H
/* Seeded three-act stories for the generated region (docs/SOM-SAGA.md).
 *
 * A trip through the region is one story in three acts, one per room:
 *   act I   the hook          room 1: drive off the camp ({foe})
 *   act II  the complication  room 2: recover {relic} (the room's chest)
 *   act III the resolution    room 3: defeat {chief}, the camp's general
 * Every act has a fixed goal and fixed placeholders, so any act I part fits
 * any act II and any act III part: the parts are interchangeable. A local
 * LLM writes them offline (tools/som_saga_writer.py) into
 * src/som_saga_parts.h; the game only picks them by the trip's seed and
 * fills in the placeholders. Nothing here needs a network or a model.
 *
 * Placeholders: {place} the region's name, {giver} who asked for help,
 * {foe} the room's camp ("goblin camp"), {chief} its general's name,
 * {relic} what act II recovers (written by that act II part). */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    const char *intro;      /* on entering the room: one or two overlay pages */
    const char *goal;       /* one line, the act's objective */
    const char *done;       /* when the goal is met */
    const char *relic;      /* act II only: the thing recovered ("the miller's ledger") */
} SomSagaPart;
#include "som_saga_parts.h"     /* som_saga_act1/2/3[] and their counts */

enum {SOM_SAGA_ACTS=3,SOM_SAGA_COLS=32,SOM_SAGA_TEXT=256,SOM_SAGA_PAGES=4,SOM_SAGA_PAGE=2*(SOM_SAGA_COLS+1)};

typedef struct {
    uint32_t seed;
    uint16_t part[SOM_SAGA_ACTS];
    char place[20],giver[24];
    char foe[SOM_SAGA_ACTS][28],chief[SOM_SAGA_ACTS][24];
} SomSaga;

static inline uint32_t som_saga_mix(uint32_t a,uint32_t b){
    uint32_t h=a*0x9E3779B1u^b*0x85EBCA77u;
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;h^=h>>15;
    return h;
}
static inline unsigned som_saga_count(unsigned act){
    return act==0?(unsigned)SOM_SAGA_ACT1_COUNT:act==1?(unsigned)SOM_SAGA_ACT2_COUNT:(unsigned)SOM_SAGA_ACT3_COUNT;
}
static inline const SomSagaPart *som_saga_part(const SomSaga *s,unsigned act){
    const SomSagaPart *list=act==0?som_saga_act1:act==1?som_saga_act2:som_saga_act3;
    return &list[s->part[act]%som_saga_count(act)];
}
/* The story of a trip: one part per act, the region's name and who asked. */
static inline void som_saga_pick(SomSaga *s,uint32_t seed){
    static const char *const head[]={"Moss","Fern","Thorn","Briar","Willow","Elder","Bramble","Dusk",
                                     "Amber","Mist","Rook","Hazel","Ash","Glimmer","Sorrel","Wren"};
    static const char *const tail[]={"glen","wood","dell","hollow","vale","reach","shade","brook"};
    static const char *const giver[]={"the old ranger","a woodcutter","the herbalist","a worried farmer",
                                      "the miller","a young scout","the innkeeper","a travelling monk"};
    memset(s,0,sizeof(*s));
    s->seed=seed;
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++)s->part[a]=(uint16_t)(som_saga_mix(seed,0x41435431u+a)%som_saga_count(a));
    const uint32_t h=som_saga_mix(seed,0x504C4143u);
    snprintf(s->place,sizeof(s->place),"%s%s",head[h%16u],tail[(h>>8)%8u]);
    snprintf(s->giver,sizeof(s->giver),"%s",giver[(h>>16)%8u]);
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++){snprintf(s->foe[a],sizeof(s->foe[a]),"the camp");snprintf(s->chief[a],sizeof(s->chief[a]),"its chief");}
}
/* The general's given name as the ecology makes it ("Brugg", "Keeper of the
 * Hollow"); a sentence that starts with it gets its capital in expand. */
static inline void som_saga_set_chief(SomSaga *s,unsigned act,const char *name){
    if(act<SOM_SAGA_ACTS&&name&&*name)snprintf(s->chief[act],sizeof(s->chief[act]),"%s",name);
}
static inline void som_saga_set_foe(SomSaga *s,unsigned act,const char *what){
    if(act<SOM_SAGA_ACTS&&what&&*what)snprintf(s->foe[act],sizeof(s->foe[act]),"the %s",what);
}
/* Fills in the placeholders of `text` for act `act`. Unknown ones stay as
 * written (the writer's validator refuses them). */
static inline size_t som_saga_expand(const SomSaga *s,unsigned act,const char *text,char *out,size_t cap){
    size_t o=0;
    if(!cap)return 0;
    const unsigned a=act<SOM_SAGA_ACTS?act:SOM_SAGA_ACTS-1u;
    for(const char *p=text?text:"";*p&&o+1u<cap;){
        const char *v=NULL;size_t skip=0;
        if(*p=='{'){
            static const char *const keys[]={"{place}","{giver}","{foe}","{chief}","{relic}"};
            for(unsigned k=0;k<5u&&!v;k++)if(!strncmp(p,keys[k],strlen(keys[k]))){
                skip=strlen(keys[k]);
                v=k==0?s->place:k==1?s->giver:k==2?s->foe[a]:k==3?s->chief[a]:som_saga_part(s,1)->relic;
                if(!v)v="";
            }
        }
        if(v){
            /* a sentence that starts with a placeholder starts with a capital */
            const int cap_first=o==0||(o>=2&&(out[o-2]=='.'||out[o-2]=='!'||out[o-2]=='?')&&out[o-1]==' ');
            for(size_t i=0;v[i]&&o+1u<cap;i++)out[o++]=(char)(i==0&&cap_first&&v[i]>='a'&&v[i]<='z'?v[i]-32:v[i]);
            p+=skip;
        }else out[o++]=*p++;
    }
    out[o]=0;
    return o;
}
/* Progress through a trip's story, as save states keep it (the region's
 * section, docs/SOM-MAPGEN.md "Save states"). One bit per act:
 *   shown   the act's intro and goal were given (its room entered);
 *   seen    its goal's foe was seen up (acts I and III need that first);
 *   done    its goal was met;
 *   rewarded the ending's reward chest was granted.
 * The current act is the first not done; the active objective the last act
 * shown and not done (none: 0xFF). */
typedef struct {uint8_t shown,seen,done,rewarded;} SomSagaProgress;
enum {SOM_SAGA_PROGRESS_SIZE=16,SOM_SAGA_PROGRESS_VERSION=1,SOM_SAGA_NO_OBJECTIVE=0xFF};
static inline unsigned som_saga_progress_act(const SomSagaProgress *p){
    unsigned a=0;
    while(a<SOM_SAGA_ACTS&&(p->done>>a&1u))a++;
    return a;
}
static inline unsigned som_saga_progress_objective(const SomSagaProgress *p){
    for(unsigned a=SOM_SAGA_ACTS;a-->0;)if((p->shown>>a&1u)&&!(p->done>>a&1u))return a;
    return SOM_SAGA_NO_OBJECTIVE;
}
static inline uint32_t som_saga_progress_sum(const uint8_t *p,size_t n){
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}
/* 16 bytes: version, shown, seen, done, rewarded, current act, objective,
 * 0, the story's key (som_saga_mix of base seed and trip), FNV-1a. */
static inline void som_saga_progress_encode(const SomSagaProgress *p,uint32_t key,uint8_t out[SOM_SAGA_PROGRESS_SIZE]){
    memset(out,0,SOM_SAGA_PROGRESS_SIZE);
    out[0]=SOM_SAGA_PROGRESS_VERSION;
    out[1]=p->shown;out[2]=p->seen;out[3]=p->done;out[4]=p->rewarded;
    out[5]=(uint8_t)som_saga_progress_act(p);out[6]=(uint8_t)som_saga_progress_objective(p);
    for(unsigned i=0;i<4u;i++)out[8+i]=(uint8_t)(key>>(8u*i));
    const uint32_t h=som_saga_progress_sum(out,12);
    for(unsigned i=0;i<4u;i++)out[12+i]=(uint8_t)(h>>(8u*i));
}
enum {SOM_SAGA_PROGRESS_OK=1,SOM_SAGA_PROGRESS_NONE=0,SOM_SAGA_PROGRESS_BAD=-1,SOM_SAGA_PROGRESS_OTHER=-2};
/* NONE: all zero (written before act progress was kept). BAD: checksum,
 * version or contradicting bits. OTHER: another trip's story. */
static inline int som_saga_progress_decode(const uint8_t in[SOM_SAGA_PROGRESS_SIZE],uint32_t key,SomSagaProgress *p){
    int zero=1;
    for(unsigned i=0;i<SOM_SAGA_PROGRESS_SIZE;i++)zero&=!in[i];
    if(zero)return SOM_SAGA_PROGRESS_NONE;
    const uint32_t h=(uint32_t)in[12]|(uint32_t)in[13]<<8|(uint32_t)in[14]<<16|(uint32_t)in[15]<<24;
    if(in[0]!=SOM_SAGA_PROGRESS_VERSION||h!=som_saga_progress_sum(in,12))return SOM_SAGA_PROGRESS_BAD;
    SomSagaProgress q={in[1],in[2],in[3],in[4]};
    const uint8_t all=(uint8_t)((1u<<SOM_SAGA_ACTS)-1u);
    if((q.shown|q.seen|q.done)&~all||q.rewarded>1u||(q.done&~q.shown)||(q.rewarded&&!(q.done>>(SOM_SAGA_ACTS-1)&1u))||
       in[5]!=som_saga_progress_act(&q)||in[6]!=som_saga_progress_objective(&q))return SOM_SAGA_PROGRESS_BAD;
    const uint32_t k=(uint32_t)in[8]|(uint32_t)in[9]<<8|(uint32_t)in[10]<<16|(uint32_t)in[11]<<24;
    if(k!=key)return SOM_SAGA_PROGRESS_OTHER;
    *p=q;
    return SOM_SAGA_PROGRESS_OK;
}
/* Word wrap into overlay pages of two lines of SOM_SAGA_COLS ("a|b").
 * Returns the number of pages; text past the last page is dropped. */
static inline unsigned som_saga_pages(const char *text,char pages[][SOM_SAGA_PAGE],unsigned max){
    unsigned np=0,line=0;size_t col=0,o=0;
    const char *p=text?text:"";
    while(*p&&np<max){
        while(*p==' ')p++;
        if(!*p)break;
        size_t w=0;while(p[w]&&p[w]!=' ')w++;
        if(w>SOM_SAGA_COLS)w=SOM_SAGA_COLS;             /* a word longer than a line is cut */
        if(col&&col+1u+w>SOM_SAGA_COLS){
            if(line==0){pages[np][o++]='|';line=1;col=0;}
            else{pages[np][o]=0;np++;line=0;col=0;o=0;if(np>=max)break;}
        }
        if(col){pages[np][o++]=' ';col++;}
        memcpy(pages[np]+o,p,w);o+=w;col+=w;p+=w;
        while(*p&&*p!=' ')p++;
    }
    if(np<max&&o){pages[np][o]=0;np++;}
    return np;
}
#endif
