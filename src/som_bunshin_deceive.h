#ifndef FLXTR_SOM_BUNSHIN_DECEIVE_H
#define FLXTR_SOM_BUNSHIN_DECEIVE_H
/* Bunshin deception (Steel and Shadow II, 8.2): a monster that sees the
 * Ninja and his shadow clones goes for the figure nearest to it, and only
 * finds out which one was real by touching it (a clone explodes).
 *
 * The game's own targeting cannot see a clone: a monster's target is a
 * hero slot (+0x1AC) chosen by its script among valid heroes (som-decomp
 * monster-ai-opcodes.md), and the only status bits that hide a hero from it
 * (0x8460) also stop him acting or make him unhittable. So the deception
 * uses the two levers measured on the Turbo ROM for the enemy tactics
 * (som_enemy_tactics.h): the monster's own hop is steered toward the clone
 * it believes in, and its swing is held while it has not reached it.
 *
 * Never a free shield: when the real hero is within reach of a deceived
 * monster, nothing is held or steered (it may attack him as usual), and
 * the deception never starts a move the game did not start.
 *
 * Only a monster that decides from afar is fooled: one already within
 * SOM_DECEIVE_CLOSE of the hero when it decides goes for him (player's
 * choice 2026-12-04: otherwise the clones are spent as traps and none is
 * left for the substitution when it reaches him), and the last clone
 * standing is never a lure: it stays the substitution's (same day).
 *
 * Belief per monster slot: SOM_DECEIVE_NONE (not decided), SOM_DECEIVE_HERO
 * or a clone index. Decided once, when the monster first comes within sight
 * of a figure; a popped clone frees the monster to decide again. Pure;
 * the caller owns one SomDeceive per clone owner. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SOM_DECEIVE_FOES 3u
#define SOM_DECEIVE_CLONES 2u
#define SOM_DECEIVE_SIGHT 128       /* px (Manhattan): a monster this close to a figure decides */
#define SOM_DECEIVE_HERO_REACH 40   /* px (Manhattan): the real hero this close: no deception */
#define SOM_DECEIVE_CLOSE 64        /* px (Manhattan): deciding this close to the hero, it is not
                                     * fooled (the native scripts' widest acquire range, B7) */
#define SOM_DECEIVE_HOLD 20u        /* frames the swing gauge is held while it closes in */
#define SOM_DECEIVE_NONE (-2)
#define SOM_DECEIVE_HERO (-1)

typedef struct {
    int8_t belief[SOM_DECEIVE_FOES];
    uint8_t logged[SOM_DECEIVE_FOES];   /* the belief last reported (caller's log) */
    uint32_t fooled;                    /* monsters that went for a clone (stats) */
} SomDeceive;

typedef struct {
    int alive;
    int x,y;
} SomDeceiveFigure;

static inline void som_deceive_clear(SomDeceive *d){
    memset(d,0,sizeof(*d));
    for(unsigned s=0;s<SOM_DECEIVE_FOES;s++){d->belief[s]=SOM_DECEIVE_NONE;d->logged[s]=0xFF;}
}
static inline int som_deceive_dist(int ax,int ay,int bx,int by){return abs(ax-bx)+abs(ay-by);}

/* Update the belief of one monster at (mx,my). Returns it. A monster
 * already decided keeps its belief while that figure stands. Ties go to
 * the hero (a monster is never fooled by a clone standing as close). */
static inline int som_deceive_decide(SomDeceive *d,unsigned slot,int mx,int my,int hx,int hy,
                                     const SomDeceiveFigure clone[SOM_DECEIVE_CLONES]){
    if(slot>=SOM_DECEIVE_FOES)return SOM_DECEIVE_HERO;
    unsigned standing=0;
    for(unsigned i=0;i<SOM_DECEIVE_CLONES;i++)standing+=clone[i].alive?1u:0u;
    int b=d->belief[slot];
    if(b>=0&&(b>=(int)SOM_DECEIVE_CLONES||!clone[b].alive||standing<2u))b=SOM_DECEIVE_NONE;
    if(b!=SOM_DECEIVE_NONE)return d->belief[slot]=(int8_t)b;
    int best=SOM_DECEIVE_HERO,near=som_deceive_dist(mx,my,hx,hy);
    for(unsigned i=0;i<SOM_DECEIVE_CLONES&&standing>=2u;i++){
        if(!clone[i].alive)continue;
        const int c=som_deceive_dist(mx,my,clone[i].x,clone[i].y);
        if(c<near){near=c;best=(int)i;}
    }
    if(near>SOM_DECEIVE_SIGHT)return d->belief[slot]=SOM_DECEIVE_NONE;
    if(best>=0&&som_deceive_dist(mx,my,hx,hy)<=SOM_DECEIVE_CLOSE)best=SOM_DECEIVE_HERO;
    if(best>=0)d->fooled++;
    return d->belief[slot]=(int8_t)best;
}

/* What the deceived monster does this frame: steer (sx,sy: sign per axis
 * toward the clone) and hold (frames to hold its swing; 0 none). Returns 0
 * when it is not deceived or the real hero is within reach. */
typedef struct {int sx,sy;unsigned hold;} SomDeceiveAct;
static inline int som_deceive_act(const SomDeceive *d,unsigned slot,int mx,int my,int hx,int hy,
                                  const SomDeceiveFigure clone[SOM_DECEIVE_CLONES],SomDeceiveAct *out){
    memset(out,0,sizeof(*out));
    if(slot>=SOM_DECEIVE_FOES)return 0;
    const int b=d->belief[slot];
    if(b<0||b>=(int)SOM_DECEIVE_CLONES||!clone[b].alive)return 0;
    unsigned standing=0;
    for(unsigned i=0;i<SOM_DECEIVE_CLONES;i++)standing+=clone[i].alive?1u:0u;
    if(standing<2u)return 0;                       /* the last clone is not a lure */
    if(som_deceive_dist(mx,my,hx,hy)<=SOM_DECEIVE_HERO_REACH)return 0;
    const int dx=clone[b].x-mx,dy=clone[b].y-my;
    /* 4-way like the game's own approach: the longer axis first, the other
     * once it is nearly lined up */
    if(abs(dx)>=abs(dy)){out->sx=dx>0?1:dx<0?-1:0;out->sy=abs(dy)>4?(dy>0?1:-1):0;}
    else{out->sy=dy>0?1:-1;out->sx=abs(dx)>4?(dx>0?1:-1):0;}
    out->hold=SOM_DECEIVE_HOLD;
    return 1;
}
#endif
