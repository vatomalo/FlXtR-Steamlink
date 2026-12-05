/* Kage Bunshin: shadow clones of the hero (proxy-side, no game objects).
 *
 * Clones are positions the proxy keeps beside the hero. They copy every
 * step he takes, one axis at a time, and stop at walls (the map's own tile
 * attributes, cidwel/som-decomp docs/hero-movement.md 7 and
 * tools/som_memory.py classify_tile; anything uncertain counts as a wall).
 * They are drawn over the video frame from the hero's own sprite pieces.
 *
 *  - A monster touching a clone makes it explode: every live monster in the
 *    blast takes damage through the game's pending-damage byte +0x1F1, so
 *    targets flinch, are knocked back and die normally (as the familiar).
 *  - A monster touching the hero swaps him into the clone farthest from it
 *    (substitution); the spot he left explodes.
 *  - The player can swap into any clone (A, aimed with the D-pad).
 *
 * One SomBunshin per hero (Phase F-I 6.1): each Ninja's clones are his own
 * pool, with his own lifetime, ids, Shunshin mode, False Opening pin and
 * substitution; casting never takes another hero's clones. Pure functions
 * on WRAM; no I/O. */
#ifndef FLXTR_SOM_BUNSHIN_H
#define FLXTR_SOM_BUNSHIN_H
#include "som_move_trigger.h"
#include <stdint.h>
#include "som_damage.h"
#include <stdlib.h>
#include <string.h>
#include "som_move_trigger.h"

#define SOM_BUN_COUNT 2u
#define SOM_BUN_FRAMES 600ul        /* clones last 10 s */
#define SOM_BUN_SPACING 24
#define SOM_BUN_SPACING_Y 32         /* clones above / below the hero */
#define SOM_BUN_TOUCH_X 14          /* monster touching a clone, px */
#define SOM_BUN_TOUCH_Y 12
#define SOM_BUN_HERO_TOUCH_X 18     /* a little wider: swap before the bite */
#define SOM_BUN_HERO_TOUCH_Y 14
#define SOM_BUN_BLAST_X 40
#define SOM_BUN_BLAST_Y 32
#define SOM_BUN_SWAP_COOLDOWN 30ul
#define SOM_BUN_SWAP_MIN 12            /* px: closer clones are not swap targets */
#define SOM_BUN_MONSTER_BASE 0xE600u
#define SOM_BUN_OBJECT 0x200u
#define SOM_BUN_BOOMS 6u
#define SOM_BUN_BOOM_FRAMES 28ul

typedef struct {
    int x[SOM_BUN_COUNT],y[SOM_BUN_COUNT];
    int ox[SOM_BUN_COUNT],oy[SOM_BUN_COUNT];   /* formation spot, from the hero */
    uint8_t alive[SOM_BUN_COUNT];
    int hero_x,hero_y;              /* hero position the clones last followed */
    unsigned long until,swap_ready;
    unsigned map;
    /* Set by the caller after som_bun_spawn (which clears the pool). */
    uint32_t id[SOM_BUN_COUNT];     /* clone ids, unique for the session */
    uint32_t gen;                   /* the cast: a new one for every spawn */
    unsigned owner;                 /* hero 0-2 */
    int shunshin;                   /* explosive Shunshin clones: no swap, no lure */
    unsigned long pin_until;        /* False Opening: clones stay where he stood */
    unsigned long false_open_until,false_open_reopen_at;
    unsigned long advance_until;    /* his own advance: no automatic substitution */
    unsigned unseen;                /* frames his figure was not in the OAM (6.2) */
} SomBunshin;

typedef struct {                    /* explosion or smoke puff, world px */
    int x,y,smoke;
    unsigned long start;
} SomBoom;

static inline unsigned som_bun_u16(const uint8_t *p){return (unsigned)(p[0]|p[1]<<8);}

/* One map tile the hero can surely stand on. `place` is the hero's +0x0B
 * byte: bit 7 = second tile layer, bits 0-1 = floor height. */
static inline int som_bun_tile_open(const uint8_t *ram,int x,int y,unsigned place){
    unsigned id;
    const uint8_t *a=som_move_tile(ram,x,y,place,&id);
    if(!a)return 0;
    const unsigned floor=place&3u;
    /* All collision inputs are live: the 8-bit attribute and ground byte,
     * plus floor. Cache only classification, never stale map coordinates.
     * Direct-mapped entries are tagged by the complete input. */
    static uint32_t terrain_cache[256];
    const unsigned key=(unsigned)a[0]|((unsigned)a[2]<<8)|(floor<<16);
    const unsigned bucket=(key^(key>>8)^(key>>16)*73u)&255u;
    const uint32_t entry=terrain_cache[bucket];
    if((entry>>2)==key&&(entry&2u))return entry&1u;
    const unsigned terrain=a[0]&7u,ground=a[2];
    int open=1;
    if((a[0]&8u)||terrain==3u)open=0;
    if((terrain==1u||terrain==2u)&&(floor==1u||floor==2u)&&terrain!=floor)open=0;
    if((ground&0xF0u)==0x10u&&(ground&7u)>=4u)open=0;
    if((ground>=0x30u&&ground<=0x3Fu&&ground!=0x31u&&ground!=0x32u)||
       (ground>=0xD0u&&ground<=0xD2u))open=0;
    terrain_cache[bucket]=(key<<2)|2u|(unsigned)open;
    return open;
}
/* The hero's 13x9 box at (x, y) is on open tiles inside the map. */
static inline int som_bun_spot_open(const uint8_t *ram,int x,int y,unsigned place){
    const int w=(int)som_bun_u16(ram+0xC0),h=(int)som_bun_u16(ram+0xC2);
    if(x<8||y<8||x>w-8||y>h-8)return 0;
    /* The predicate is constant within a 16x16 tile. This 13x9 box
     * touches at most four tiles, not nine distinct sample points. */
    const int x0=x-6,x1=x+6,y0=y-4,y1=y+4;
    if(!som_bun_tile_open(ram,x0,y0,place))return 0;
    if((x0>>4)!=(x1>>4)&&!som_bun_tile_open(ram,x1,y0,place))return 0;
    if((y0>>4)!=(y1>>4)){
        if(!som_bun_tile_open(ram,x0,y1,place))return 0;
        if((x0>>4)!=(x1>>4)&&!som_bun_tile_open(ram,x1,y1,place))return 0;
    }
    return 1;
}
typedef struct {
    int x,y;
    enum SomMoveBoundary boundary;
} SomMoveSweep;

/* Step the actor center at pixel resolution, with the original collision
 * footprint. Native region classification uses the center, not the box. */
static inline SomMoveSweep som_move_sweep_mode(const uint8_t *ram,int x,int y,int tx,int ty,
                                              unsigned place,int terrain){
    SomMoveSweep result={x,y,som_move_event_at(ram,x,y,place)};
    if(result.boundary!=SOM_MOVE_CLEAR)return result;
    if(tx<-2048||ty<-2048||tx>=4096||ty>=4096){
        result.boundary=SOM_MOVE_BLOCKED;
        return result;
    }
    const int dx=tx-x,dy=ty-y;
    const int steps=abs(dx)>abs(dy)?abs(dx):abs(dy);
    for(int i=1;i<=steps;i++){
        const int px=x+dx*i/steps,py=y+dy*i/steps;
        result.boundary=som_move_event_at(ram,px,py,place);
        if(result.boundary!=SOM_MOVE_CLEAR)return result;
        if(terrain&&!som_bun_spot_open(ram,px,py,place)){
            result.boundary=SOM_MOVE_BLOCKED;
            return result;
        }
        result.x=px;result.y=py;
    }
    if(terrain&&!steps&&!som_bun_spot_open(ram,x,y,place))result.boundary=SOM_MOVE_BLOCKED;
    return result;
}

static inline SomMoveSweep som_move_sweep(const uint8_t *ram,int x,int y,int tx,int ty,
                                         unsigned place){
    return som_move_sweep_mode(ram,x,y,tx,ty,place,1);
}

static inline int som_move_event_free(const uint8_t *ram,int x,int y,int tx,int ty,unsigned place){
    return som_move_sweep_mode(ram,x,y,tx,ty,place,0).boundary==SOM_MOVE_CLEAR;
}

static inline int som_bun_path_open(const uint8_t *ram,int x,int y,int tx,int ty,unsigned place){
    return som_move_sweep(ram,x,y,tx,ty,place).boundary==SOM_MOVE_CLEAR;
}
static inline unsigned som_bun_alive(const SomBunshin *b){
    unsigned n=0;
    for(unsigned i=0;i<SOM_BUN_COUNT;i++)n+=b->alive[i]?1u:0u;
    return n;
}
static inline void som_bun_clear(SomBunshin *b){memset(b,0,sizeof(*b));}
static inline int som_bun_near(int ax,int ay,int bx,int by,int rx,int ry){
    return abs(ax-bx)<=rx&&abs(ay-by)<=ry;
}
/* Each clone's formation spot is its offset from the hero. */
static inline void som_bun_reform(SomBunshin *b,int hx,int hy){
    for(unsigned i=0;i<SOM_BUN_COUNT;i++){b->ox[i]=b->x[i]-hx;b->oy[i]=b->y[i]-hy;}
    b->hero_x=hx;b->hero_y=hy;
}
/* Two clones either side of the hero, across his facing (a hero facing
 * right gets them above and below). Where that side is blocked a clone
 * stands diagonally behind him, then in front, and only then close beside him; the two
 * never share a spot (live 2026-11-23: a tree below the hero put both at
 * 16 px and they tangled with him). Returns how many found open ground. */
static inline unsigned som_bun_spawn(SomBunshin *b,const uint8_t *ram,int hx,int hy,
                                     unsigned facing,unsigned place,unsigned long frame){
    som_bun_clear(b);
    const int across=(facing&0x7Fu)==0x02u;     /* facing left/right */
    const int fx=(facing&0x7Fu)==0x02u?((facing&0x80u)?-1:1):0;
    const int fy=fx?0:((facing&0x7Fu)==0x01u?1:-1);
    for(unsigned i=0;i<SOM_BUN_COUNT;i++){
        const int sign=i?1:-1;
        const int side=across?SOM_BUN_SPACING_Y:SOM_BUN_SPACING;
        /* across the facing (far, nearer), diagonally behind, diagonally
         * in front, then close beside him */
        const int spot[7][2]={
            {across?0:sign*side,across?sign*side:0},
            {across?0:sign*(side-8),across?sign*(side-8):0},
            {-fx*24+(across?0:sign*16),-fy*24+(across?sign*16:0)},
            {-fx*24+(across?0:sign*24),-fy*24+(across?sign*24:0)},
            {fx*24+(across?0:sign*16),fy*24+(across?sign*16:0)},
            {fx*24+(across?0:sign*24),fy*24+(across?sign*24:0)},
            {across?0:sign*16,across?sign*16:0}};
        for(unsigned k=0;k<7u;k++){
            const int x=hx+spot[k][0],y=hy+spot[k][1];
            if(i&&b->alive[0]&&som_bun_near(x,y,b->x[0],b->y[0],15,15))continue;
            if(som_bun_path_open(ram,hx,hy,x,y,place)){
                b->x[i]=x;b->y[i]=y;b->alive[i]=1;break;
            }
        }
    }
    som_bun_reform(b,hx,hy);
    b->until=frame+SOM_BUN_FRAMES;b->map=som_bun_u16(ram+0xDC);
    return som_bun_alive(b);
}
/* The clones keep their formation: each walks back toward its spot beside
 * the hero, faster than he walks, so one held up by a wall catches up
 * instead of piling onto the hero (live 2026-11-23: two blocked clones
 * stacked on one spot). A jump of more than 16 px (a warp) is not copied:
 * they walk back to him. A swap re-forms them (som_bun_reform). */
static inline void som_bun_follow(SomBunshin *b,const uint8_t *ram,int hx,int hy,unsigned place){
    const int jx=hx-b->hero_x,jy=hy-b->hero_y;
    b->hero_x=hx;b->hero_y=hy;
    if(abs(jx)>16||abs(jy)>16)return;          /* not copied; they walk back */
    const int speed=(abs(jx)>abs(jy)?abs(jx):abs(jy))+2>4?(abs(jx)>abs(jy)?abs(jx):abs(jy))+2:4;
    for(unsigned i=0;i<SOM_BUN_COUNT;i++){
        if(!b->alive[i])continue;
        if(!som_bun_spot_open(ram,b->x[i],b->y[i],place)){b->alive[i]=0;continue;}
        int dx=hx+b->ox[i]-b->x[i],dy=hy+b->oy[i]-b->y[i];
        if(dx>speed)dx=speed;else if(dx<-speed)dx=-speed;
        if(dy>speed)dy=speed;else if(dy<-speed)dy=-speed;
        if(dx&&som_bun_path_open(ram,b->x[i],b->y[i],b->x[i]+dx,b->y[i],place))b->x[i]+=dx;
        if(dy&&som_bun_path_open(ram,b->x[i],b->y[i],b->x[i],b->y[i]+dy,place))b->y[i]+=dy;
    }
}
static inline int som_bun_monster_alive(const uint8_t *o){
    return o[0]==1&&o[0x180]<0x80&&!(som_bun_u16(o+0x190)&0x8000u);
}
/* The first live monster (not `skip`, the familiar) touching (x, y), or -1. */
static inline int som_bun_toucher(const uint8_t *ram,int x,int y,int rx,int ry,int skip){
    for(int slot=0;slot<3;slot++){
        if(slot==skip)continue;
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+(unsigned)slot*SOM_BUN_OBJECT;
        if(som_bun_monster_alive(o)&&
           som_bun_near((int)som_bun_u16(o+2),(int)som_bun_u16(o+4),x,y,rx,ry))return slot;
    }
    return -1;
}
/* Queue `damage` on every live monster in the blast, owned by `owner` (hero
 * 0-2, SOM_DMG_NOBODY) as `ability` (som_damage.h). Returns how many. */
static inline unsigned som_bun_blast_by(uint8_t *ram,int x,int y,unsigned damage,int skip,unsigned owner,
                                        unsigned ability){
    unsigned hit=0;
    for(int slot=0;slot<3;slot++){
        if(slot==skip)continue;
        uint8_t *o=ram+SOM_BUN_MONSTER_BASE+(unsigned)slot*SOM_BUN_OBJECT;
        if(!som_bun_monster_alive(o)||
           !som_bun_near((int)som_bun_u16(o+2),(int)som_bun_u16(o+4),x,y,
                         SOM_BUN_BLAST_X,SOM_BUN_BLAST_Y))continue;
        som_damage_queue(o,damage,owner,ability);
        hit++;
    }
    return hit;
}
static inline unsigned som_bun_blast(uint8_t *ram,int x,int y,unsigned damage,int skip){
    return som_bun_blast_by(ram,x,y,damage,skip,SOM_DMG_NOBODY,SOM_ABIL_CLONE_BLAST);
}
/* The clone to swap into (one at least SOM_BUN_SWAP_MIN px from the hero):
 * the one farthest from (fx, fy) when fleeing
 * (flee = 1), else the one lying most in direction (dir_x, dir_y) from the
 * hero, else the first alive. -1 with none. */
static inline int som_bun_pick(const SomBunshin *b,int hx,int hy,int flee,int fx,int fy,
                               int dir_x,int dir_y){
    int best=-1;long best_score=0;
    for(unsigned i=0;i<SOM_BUN_COUNT;i++){
        if(!b->alive[i])continue;
        if(som_bun_near(b->x[i],b->y[i],hx,hy,SOM_BUN_SWAP_MIN-1,SOM_BUN_SWAP_MIN-1))
            continue;                        /* standing on him: no swap */
        long score;
        if(flee)score=labs((long)b->x[i]-fx)+labs((long)b->y[i]-fy);
        else if(dir_x||dir_y)score=(long)(b->x[i]-hx)*dir_x+(long)(b->y[i]-hy)*dir_y;
        else score=-(long)i;
        if(best<0||score>best_score){best=(int)i;best_score=score;}
    }
    return best;
}
static inline void som_bun_boom(SomBoom booms[SOM_BUN_BOOMS],int x,int y,int smoke,
                                unsigned long frame){
    unsigned slot=0;unsigned long oldest=~0ul;
    for(unsigned i=0;i<SOM_BUN_BOOMS;i++){
        if(!booms[i].start){slot=i;break;}
        if(booms[i].start<oldest){oldest=booms[i].start;slot=i;}
    }
    booms[slot].x=x;booms[slot].y=y;booms[slot].smoke=smoke;booms[slot].start=frame?frame:1u;
}
#endif
