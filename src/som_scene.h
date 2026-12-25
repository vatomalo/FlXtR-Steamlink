#ifndef FLXTR_SOM_SCENE_H
#define FLXTR_SOM_SCENE_H
/* Little scenes away from the towns: people met on the road, in the woods, in
 * a cave, each with something going on (docs/SOM-FOLK.md, "On the road").
 *
 * The scenes are data (assets/world/scenes, compiled into som_scene_base.h).
 * Here: which scene is due where and when, and where on the map there is room
 * for it. Pure: no work RAM, no I/O (tests/som_scene_test.c). The game side
 * is som_scene_play.h. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "som_society.h"
#include "som_tile_semantics.h"
#include "som_object_catalogue.h"

enum {SN_FIELDS=1,SN_WOODS=2,SN_WATER=4,SN_MOUNTAINS=8,SN_SNOW=16,SN_CAVES=32,SN_DESERT=64,SN_RUINS=128};
enum {SN_NOTHING,SN_CANDY,SN_CHOCOLATE,SN_HERB,SN_WALNUT,SN_GOLD,SN_REST};
#define SN_PEOPLE 3u
#define SN_HERE 2u                  /* scenes on one map at most */
#define SN_SEEN 32u                 /* so many others come before one is met again */
#define SN_BLOCK 6u                 /* hours a scene stays: come back within them and it is still there */
#define SN_CHANCE 75u               /* percent: a map has a scene in such a block */
typedef struct {uint8_t kind;int8_t dx,dy;uint8_t face;const char *talk;} SnPerson;      /* tiles from the middle */
typedef struct {uint8_t kind;int8_t dx,dy;} SnThing;                                     /* pixels from the middle's foot */
typedef struct {uint8_t who;const char *text;} SnLine;
typedef struct {
    const char *id;uint8_t lands,from,to,after,gift,giver;
    uint8_t wants,needer,reward;const char *thanks,*follows;      /* somebody needs a thing (SN_CANDY..SN_HERB); the scene one meets after helping */
    uint8_t people,things,lines;
    SnPerson person[SN_PEOPLE];SnThing thing[3];SnLine line[4];
} SnScene;
#include "som_scene_base.h"
#define SN_SCENES (sizeof(sn_scenes)/sizeof(sn_scenes[0]))
#define SN_NONE 0xFFFFu

/* What land a map is, by its tile set (all of them looked at in the game,
 * 2026-12-26). Towers, palaces full of machines, the Pure Land and the
 * fortress stay empty: nobody walks there. */
static inline unsigned sn_land(unsigned map,unsigned tileset){
    if(map==25u||map==109u||map==128u)return SN_WATER|SN_FIELDS;
    if(map==23u)return SN_WOODS|SN_FIELDS;
    switch(tileset){
    case 1u:case 5u:case 7u:return SN_WOODS;
    case 2u:return SN_FIELDS;
    case 3u:case 33u:return SN_DESERT;
    case 10u:return SN_CAVES;
    case 12u:return SN_MOUNTAINS;
    case 13u:return SN_SNOW;
    case 14u:case 15u:case 22u:case 23u:return SN_RUINS;
    default:return 0;
    }
}
static inline uint32_t sn_hash(const char *s){uint32_t h=2166136261u;while(*s){h^=(uint8_t)*s++;h*=16777619u;}return h?h:1u;}
static inline unsigned sn_find(uint32_t hash){for(unsigned i=0;i<SN_SCENES;i++)if(sn_hash(sn_scenes[i].id)==hash)return i;return SN_NONE;}
static inline int sn_hour_fits(const SnScene *s,unsigned h){return s->from==s->to||(s->from<s->to?h>=s->from&&h<s->to:h>=s->from||h<s->to);}

#define SN_HELPED 16u
typedef struct {uint32_t seen[SN_SEEN],helped[SN_HELPED];unsigned at,helps;} SnMemory;
static inline int sn_was_helped(const SnMemory *m,uint32_t hash){for(unsigned i=0;i<SN_HELPED;i++)if(m->helped[i]==hash)return 1;return 0;}
static inline void sn_help(SnMemory *m,uint32_t hash){if(!sn_was_helped(m,hash)){m->helped[m->helps%SN_HELPED]=hash;m->helps=(m->helps+1u)%SN_HELPED;}}
static inline int sn_was_seen(const SnMemory *m,uint32_t hash){for(unsigned i=0;i<SN_SEEN;i++)if(m->seen[i]==hash)return 1;return 0;}
static inline void sn_see(SnMemory *m,uint32_t hash){if(!sn_was_seen(m,hash)){m->seen[m->at%SN_SEEN]=hash;m->at=(m->at+1u)%SN_SEEN;}}

/* The scene due on this map in this block of hours, or SN_NONE. `news`: bit
 * per SC_* kind heard of lately; a scene about it goes before the others half
 * of the time. `nth`: the first or second of the map, `other` the first;
 * `most`: the actor slots the map leaves. */
static inline unsigned sn_pick(const SnMemory *m,unsigned map,unsigned land,uint32_t block,unsigned hour,uint32_t news,unsigned nth,unsigned other,unsigned most){
    const uint32_t r=sc_mix(sc_mix(map,block),0x5343u+nth);
    if(!land||r%100u>=(nth?SN_CHANCE/2u:SN_CHANCE))return SN_NONE;
    int thanks=0;for(unsigned i=0;i<SN_SCENES;i++)thanks|=sn_scenes[i].follows&&sn_was_helped(m,sn_hash(sn_scenes[i].follows))&&!sn_was_seen(m,sn_hash(sn_scenes[i].id));
    for(unsigned round=(r>>8&1u)&&(news||thanks)?0u:1u;round<3u;round++){       /* the news, and people met before; the others not met lately; any */
        unsigned n=0,take=SN_NONE;
        for(unsigned i=0;i<SN_SCENES;i++){
            const SnScene *s=&sn_scenes[i];
            if(!(s->lands&land)||!sn_hour_fits(s,hour)||i==other||s->people>most)continue;
            if(s->after?!(news>>s->after&1u):round==0u&&!s->follows)continue;
            if(s->follows&&!sn_was_helped(m,sn_hash(s->follows)))continue;
            if(round<2u&&sn_was_seen(m,sn_hash(s->id)))continue;
            n++;if(sc_mix(r,n)%n==0u)take=i;                           /* each as likely */
        }
        if(take!=SN_NONE)return take;
    }
    return SN_NONE;
}

/* ---- room for it ---- */
typedef struct {int x,y;} SnTile;
#define SN_FAR_X 13                 /* the game makes people within 12 x 10 tiles: they are there before one sees them */
#define SN_FAR_Y 11
#define SN_QUIET_X 13
#define SN_QUIET_Y 11
#define SN_STEPS_MOST 90u           /* and not at the other end of the world */
typedef struct {int x,y;uint8_t keep;} SnRecord;     /* somebody of the map's own list; keep: not to be sent away */
static uint16_t sn_step[128u*128u];  /* steps + 1 from the last start, 0 not reached */
/* From everywhere one can walk to, how far it is. never through a passage. `queue` holds them by distance. */
static inline unsigned sn_walk(const SomSemMap *m,SnTile from,unsigned most,uint16_t *queue){
    static const int8_t d[4][2]={{1,0},{-1,0},{0,1},{0,-1}};
    memset(sn_step,0,sizeof(sn_step));
    if(from.x<0||from.y<0||from.x>=(int)m->w||from.y>=(int)m->h)return 0;
    unsigned head=0,tail=0;
    sn_step[from.y*128+from.x]=1;queue[tail++]=(uint16_t)(from.y*128+from.x);
    while(head<tail){
        const unsigned at=queue[head++];const int x=(int)(at&127u),y=(int)(at>>7);
        if(sn_step[at]>most)continue;
        for(unsigned k=0;k<4u;k++){
            const int nx=x+d[k][0],ny=y+d[k][1];if(nx<0||ny<0||nx>=(int)m->w||ny>=(int)m->h)continue;
            const unsigned j=(unsigned)ny*128u+(unsigned)nx;
            if(sn_step[j]||!som_sem_open(m,(unsigned)nx,(unsigned)ny)||som_sem_trigger(m,(unsigned)nx,(unsigned)ny))continue;
            sn_step[j]=(uint16_t)(sn_step[at]+1u);queue[tail++]=(uint16_t)j;
        }
    }
    return tail;
}
#define SN_NEAR(ax,ay,bx,by,w,h) (abs((ax)-(bx))<=(w)&&abs((ay)-(by))<=(h))
/* An open patch off every passage that the hero can walk to: the people in
 * its middle, a way round them. A field map has three actor slots in all, so
 * where a scene stands no monster waits: a place with none is taken before
 * one with a few, and never one with somebody who matters (a camp, the
 * game's own people, chests). */
static inline int sn_spot(const SomSemMap *m,const SomSemIndex *ix,SnTile hero,const SnRecord *rec,unsigned recs,unsigned people,const SnTile *not_near,uint32_t seed,SnTile *out){
    static uint16_t queue[128u*128u];
    const unsigned reached=sn_walk(m,hero,SN_STEPS_MOST,queue);const int wide=people>1u?3:1;
    unsigned n=0,best=99u;
    for(unsigned q=0;q<reached;q++){
        const int x=(int)(queue[q]&127u),y=(int)(queue[q]>>7);
        if(SN_NEAR(x,y,hero.x,hero.y,SN_FAR_X-1,SN_FAR_Y-1)||(not_near&&SN_NEAR(x,y,not_near->x,not_near->y,30,26)))continue;
        int ok=x>=wide&&y>=2&&x+wide<(int)m->w&&y+2<(int)m->h;
        for(int b=-1;b<=2&&ok;b++)for(int a=-wide;a<=wide&&ok;a++)
            ok=som_sem_open(m,(unsigned)(x+a),(unsigned)(y+b))&&!som_sem_protected(ix,(unsigned)(x+a),(unsigned)(y+b));
        unsigned with=0;
        for(unsigned i=0;i<recs&&ok;i++){
            if(!SN_NEAR(rec[i].x,rec[i].y,x,y,SN_QUIET_X,SN_QUIET_Y))continue;
            if(rec[i].keep)ok=0;
            with++;
        }
        if(!ok||with>4u||with>best)continue;
        if(with<best){best=with;n=0;}
        n++;if(sc_mix(seed,n)%n==0u)*out=(SnTile){x,y};
    }
    return best!=99u;
}
#endif
