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
 * of a figure; a popped clone frees the monster to decide again. Pure.
 *
 * Several Ninjas (Phase F-I 6.4): the figures are every owner's clones (the
 * caller lays them out owner * SOM_DECEIVE_PER + k, each with its owner and
 * clone id) and (hx, hy) is the nearest real hero. The last clone rule is
 * per owner: one owner's final clone is never a lure, whatever the others
 * have out. A belief names the figure and its clone id: a new clone in the
 * same place in the layout is not the one it chased. A monster fooled for
 * SOM_DECEIVE_MAX_FRAMES sees through it (som_deceive_expire): it goes for
 * the hero until that clone is gone. One SomDeceive for the whole party. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SOM_DECEIVE_FOES 3u
#define SOM_DECEIVE_OWNERS 3u        /* heroes that may own clones */
#define SOM_DECEIVE_PER 2u           /* clones per owner (SOM_BUN_COUNT) */
#define SOM_DECEIVE_CLONES (SOM_DECEIVE_OWNERS*SOM_DECEIVE_PER)
#define SOM_DECEIVE_MAX_FRAMES 360u  /* 6 s chasing one clone: seen through */
#define SOM_DECEIVE_SIGHT 128       /* px (Manhattan): a monster this close to a figure decides */
#define SOM_DECEIVE_HERO_REACH 40   /* px (Manhattan): the real hero this close: no deception */
#define SOM_DECEIVE_CLOSE 64        /* px (Manhattan): deciding this close to the hero, it is not
                                     * fooled (the native scripts' widest acquire range, B7) */
#define SOM_DECEIVE_HOLD 20u        /* frames the swing gauge is held while it closes in */
#define SOM_DECEIVE_COMMIT_FRAMES 12u /* frames a monster has gone for its clone... */
#define SOM_DECEIVE_COMMIT_PX 8     /* ...and px it has closed on it: committed (Shadow Exchange) */
#define SOM_DECEIVE_NONE (-2)
#define SOM_DECEIVE_HERO (-1)

typedef struct {
    int8_t belief[SOM_DECEIVE_FOES];
    uint8_t logged[SOM_DECEIVE_FOES];   /* the belief last reported (caller's log) */
    uint32_t fooled;                    /* monsters that went for a clone (stats) */
    unsigned long since[SOM_DECEIVE_FOES]; /* frame it chose its clone (caller: som_deceive_note) */
    int d0[SOM_DECEIVE_FOES];           /* px to that clone then */
    uint8_t reopened[SOM_DECEIVE_FOES]; /* False Opening: the next decision ignores CLOSE */
    uint32_t belief_id[SOM_DECEIVE_FOES];  /* clone id of the believed figure */
    uint32_t prev_id[SOM_DECEIVE_FOES];    /* the clone it believed in before */
    uint32_t seen_id[SOM_DECEIVE_FOES];    /* seen through (max duration): not chosen again */
} SomDeceive;

typedef struct {
    int alive;
    int x,y;
    unsigned owner;                     /* hero 0-2 */
    uint32_t id;                        /* clone id (0 in pure tests) */
} SomDeceiveFigure;

/* Standing clones of figure i's owner. */
static inline unsigned som_deceive_owner_standing(const SomDeceiveFigure clone[SOM_DECEIVE_CLONES],unsigned i){
    unsigned n=0;
    for(unsigned k=0;k<SOM_DECEIVE_CLONES;k++)n+=clone[k].alive&&clone[k].owner==clone[i].owner?1u:0u;
    return n;
}
/* Figure i may lure: standing, not its owner's last clone. */
static inline int som_deceive_lure(const SomDeceiveFigure clone[SOM_DECEIVE_CLONES],unsigned i){
    return i<SOM_DECEIVE_CLONES&&clone[i].alive&&som_deceive_owner_standing(clone,i)>=2u;
}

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
    int b=d->belief[slot];
    if(b>=0&&(b>=(int)SOM_DECEIVE_CLONES||!som_deceive_lure(clone,(unsigned)b)||
              clone[b].id!=d->belief_id[slot]))b=SOM_DECEIVE_NONE;
    if(b==SOM_DECEIVE_HERO&&d->seen_id[slot]){         /* seen through: until that clone is gone */
        int gone=1;
        for(unsigned i=0;i<SOM_DECEIVE_CLONES;i++)if(clone[i].alive&&clone[i].id==d->seen_id[slot])gone=0;
        if(gone){d->seen_id[slot]=0;b=SOM_DECEIVE_NONE;}
    }
    if(b!=SOM_DECEIVE_NONE)return d->belief[slot]=(int8_t)b;
    int best=SOM_DECEIVE_HERO,near=som_deceive_dist(mx,my,hx,hy);
    for(unsigned i=0;i<SOM_DECEIVE_CLONES;i++){
        if(!som_deceive_lure(clone,i)||(d->seen_id[slot]&&clone[i].id==d->seen_id[slot]))continue;
        const int c=som_deceive_dist(mx,my,clone[i].x,clone[i].y);
        if(c<near){near=c;best=(int)i;}
    }
    if(near>SOM_DECEIVE_SIGHT)return d->belief[slot]=SOM_DECEIVE_NONE;
    if(best>=0&&!d->reopened[slot]&&som_deceive_dist(mx,my,hx,hy)<=SOM_DECEIVE_CLOSE)best=SOM_DECEIVE_HERO;
    d->reopened[slot]=0;
    if(best>=0){d->fooled++;d->prev_id[slot]=d->belief_id[slot];d->belief_id[slot]=clone[best].id;}
    return d->belief[slot]=(int8_t)best;
}

/* The caller notes when a monster chose a clone, and how far it was. */
static inline void som_deceive_note(SomDeceive *d,unsigned slot,unsigned long frame,int dist){
    if(slot<SOM_DECEIVE_FOES){d->since[slot]=frame;d->d0[slot]=dist;}
}
/* Verified commitment (Shadow Exchange, section 9): it has gone for its
 * clone for SOM_DECEIVE_COMMIT_FRAMES and closed SOM_DECEIVE_COMMIT_PX on
 * it (dist: px to that clone now). A belief alone is not a commitment. */
static inline int som_deceive_committed(const SomDeceive *d,unsigned slot,unsigned long frame,int dist){
    return slot<SOM_DECEIVE_FOES&&d->belief[slot]>=0&&frame-d->since[slot]>=SOM_DECEIVE_COMMIT_FRAMES&&
           dist<=d->d0[slot]-SOM_DECEIVE_COMMIT_PX;
}
/* Maximum deception: a monster that has chased one clone for
 * SOM_DECEIVE_MAX_FRAMES sees through it and goes for the hero while that
 * clone stands. Returns 1 when it did now. */
static inline int som_deceive_expire(SomDeceive *d,unsigned slot,unsigned long frame){
    if(slot>=SOM_DECEIVE_FOES||d->belief[slot]<0||frame-d->since[slot]<SOM_DECEIVE_MAX_FRAMES)return 0;
    d->seen_id[slot]=d->belief_id[slot]?d->belief_id[slot]:0xFFFFFFFFu;
    d->belief[slot]=SOM_DECEIVE_HERO;d->logged[slot]=0xFF;
    return 1;
}
/* A new clone pool came out: monsters that went for the hero (not seen
 * through) may decide again. */
static inline void som_deceive_new_figures(SomDeceive *d){
    for(unsigned s=0;s<SOM_DECEIVE_FOES;s++)
        if(d->belief[s]==SOM_DECEIVE_HERO&&!d->seen_id[s]){d->belief[s]=SOM_DECEIVE_NONE;d->logged[s]=0xFF;}
}
/* False Opening (section 9): the Ninja's controlled retreat makes a monster
 * decide again, once, and this time near is no protection. */
static inline void som_deceive_reopen(SomDeceive *d,unsigned slot){
    if(slot>=SOM_DECEIVE_FOES)return;
    d->belief[slot]=SOM_DECEIVE_NONE;d->reopened[slot]=1;d->logged[slot]=0xFF;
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
    if(b<0||b>=(int)SOM_DECEIVE_CLONES||clone[b].id!=d->belief_id[slot])return 0;
    if(!som_deceive_lure(clone,(unsigned)b))return 0;   /* its owner's last clone is not a lure */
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
