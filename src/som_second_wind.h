#ifndef FLXTR_SOM_SECOND_WIND_H
#define FLXTR_SOM_SECOND_WIND_H
/* No hero is pinned to the ground. A knockdown takes 65 frames, and an
 * archer's next arrow could land 7 frames after it: against a wall that went
 * on until death, with nothing the player could do (measured 2026-12-24,
 * Night Work). One knockdown stays what it was. Knocked down again before
 * there was time to act, a hero gets up with a second wind: hits pass by for
 * a second, or until the first blow of their own is over: ended at its first
 * frame, the next arrow met the wind-up and nothing was gained. A way out,
 * not a weapon: one blow, then the guard is gone. Pure rules; the live half clears the game's hit records. */
#include <stdint.h>
#define SWIND_CHANCE 40u      /* free frames that count as a chance to act */
#define SWIND_GUARD 60u       /* frames of the second wind */
#define SWIND_REST 180u       /* after one, this long until the next */
typedef struct {uint8_t down,pinned,on,struck;uint32_t up,until,ready;} SomSecondWind;
/* One frame of one hero. `down`: lies knocked down; `striking`: its own blow
 * is under way; `able`: alive on a field in play. Returns 1 while guarded,
 * 2 in the frame the guard begins. */
static inline int swind_frame(SomSecondWind *s,uint32_t now,int able,int down,int striking){
    if(!able){s->down=s->pinned=s->on=s->struck=0;s->up=0;return 0;}
    if(down){
        if(!s->down){
            s->down=1;
            if(s->up&&now-s->up<SWIND_CHANCE)s->pinned=1;
        }
        s->on=0;return 0;
    }
    int begun=0;
    if(s->down){
        s->down=0;s->up=now;
        if(s->pinned&&now>=s->ready){s->on=1;s->struck=0;s->until=now+SWIND_GUARD;s->ready=now+SWIND_GUARD+SWIND_REST;begun=1;}
        s->pinned=0;
    }
    if(s->on&&(now>=s->until||(s->struck&&!striking)))s->on=0;
    if(s->on&&striking)s->struck=1;
    return s->on?1+begun:0;
}
/* Pygmy and Barrel have no timer in the game: a Midge Mallet, Remedy or a
 * friend ends them. A hero who fights alone has none of these, and a pygmy's
 * blows do nothing: a duel stood still for minutes or ended in one bite of
 * 253 (measured 2026-12-25, Marrow). Alone, they pass after four seconds and
 * cannot come back for eight. With the party at hand nothing changes. */
#define SAIL_BITS 0x0600u
#define SAIL_LASTS 240u
#define SAIL_REST 480u
typedef struct {uint16_t held,rest;} SomAlone;
/* One frame of a hero. 1: take the ailment away now. */
static inline int sail_frame(SomAlone *a,int alone,unsigned status){
    if(!alone){a->held=a->rest=0;return 0;}
    if(a->rest)a->rest--;
    if(!(status&SAIL_BITS)){a->held=0;return 0;}
    if(!a->rest&&++a->held<SAIL_LASTS)return 0;
    if(!a->rest)a->rest=SAIL_REST;
    a->held=0;return 1;
}
#endif
