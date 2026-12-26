/* The ultimate as a super (player, 2026-12-26: "ultimates still do not work as
 * they used to, remember all the King of Fighters moves"): X at a full meter
 * cancels whatever strike plays into a rush of the class's power moves on the
 * monster in front, and the finisher has its own power move. The moves are the
 * game's own animations of the melee weapon in hand (the glove for casters).
 *
 * The rush takes the lock, else the nearest monster in front, else one that
 * stands close; never another one later. With nobody there it is played on the
 * spot. He cannot be hurt while it lasts. A second X goes to the finisher. */
#ifndef FLXTR_SOM_SUPER_RUSH_H
#define FLXTR_SOM_SUPER_RUSH_H
#include <stdint.h>
#include <stdlib.h>

#define SRU_STEPS 8u
#define SRU_REACH 112              /* px, Manhattan: in front */
#define SRU_CLOSE 56               /* px: on any side */
#define SRU_TAIL 96ul              /* frames: the longest a last move holds him */
#define SRU_STAND 20               /* px from the monster he strikes from */
enum{SRU_OWN=0,SRU_ROUND=1,SRU_BEHIND=2};  /* where each strike comes from */
#define SRU_Q(v) (uint8_t)(0x10u+(v))  /* a quick swing, variant 0-3 */
typedef struct{uint8_t n,gap,from,finish,lv[SRU_STEPS];}SruPlan;
/* By class. lv: power levels (the animation, first hit 8 to 12 frames in) or quick
 * swings; gap: frames until the next move
 * cancels this one; finish: the finisher's level. No row (n 0): the Swordsman
 * has Arsenal Mastery, the Necromancer the Reaper. */
static const SruPlan sru_plans[16]={
    [1]={8,11,SRU_OWN,   6,{SRU_Q(1),SRU_Q(0),SRU_Q(3),1,SRU_Q(2),2,5,3}},   /* Hundred Fists */
    [2]={6,13,SRU_ROUND, 7,{4,5,1,4,5,3}},       /* Hisatsu: from every side */
    [3]={3,20,SRU_OWN,   5,{3,5,3}},             /* Arcane Ascension */
    [4]={3,20,SRU_OWN,   3,{2,5,3}},             /* Divine Incarnation */
    [5]={3,20,SRU_BEHIND,5,{5,2,5}},             /* Abyssal Ascension */
    [6]={3,20,SRU_OWN,   3,{3,2,3}},             /* Dragons Descent */
    [7]={5,14,SRU_ROUND, 5,{5,1,5,2,5}},         /* Dance of Stars */
    [8]={6,13,SRU_OWN,   7,{1,3,5,2,4,5}},       /* Limitless Flow */
    [9]={5,12,SRU_BEHIND,4,{4,1,3,4,5}},         /* Shadow Dominion */
    [10]={5,15,SRU_ROUND,7,{3,5,4,3,5}},         /* Mushin */
    [11]={4,16,SRU_OWN,  7,{2,5,3,5}},           /* Unlimited Arrow Works */
    [12]={5,14,SRU_OWN,  7,{4,5,3,4,5}},         /* Wild Hunt */
    [14]={3,20,SRU_OWN,  5,{2,3,5}},             /* Grand Artillery */
    [15]={4,18,SRU_BEHIND,6,{5,3,5,2}},          /* Chronostasis */
};
typedef struct{uint8_t step,cls,tail;unsigned long posed;int8_t foe;uint8_t foe_id;uint16_t hp,map;unsigned long next,until;int x0,y0;}SruRush;

/* Where strike `step` stands, dx,dy = hero - monster at the start. */
static inline void sru_place(unsigned from,unsigned step,int dx,int dy,int *ox,int *oy){
    int sx=0,sy=0;
    if(abs(dx)>=abs(dy))sx=dx>=0?1:-1;else sy=dy>=0?1:-1;
    unsigned turn=from==SRU_ROUND?step%4u:from==SRU_BEHIND?(step&1u?0u:2u):0u;
    if(from==SRU_ROUND&&turn==1u)turn=2u;
    else if(from==SRU_ROUND&&turn==2u)turn=1u;               /* own, behind, one side, the other */
    while(turn--){const int t=sx;sx=-sy;sy=t;}
    *ox=sx*SRU_STAND;*oy=sy*SRU_STAND;
}
/* The facing from ox,oy (his place beside the monster) to it. */
static inline uint8_t sru_face(int ox,int oy){return ox>0?0x82u:ox<0?0x02u:oy>0?0x00u:0x01u;}
/* Half a finisher over the whole rush, at least 1 a strike. */
static inline unsigned sru_damage(unsigned blow,unsigned n){const unsigned d=n?blow/(2u*n):0u;return d?d:1u;}
#endif
