#ifndef FLXTR_SOM_ENEMY_TELLS_H
#define FLXTR_SOM_ENEMY_TELLS_H
/* Enemy telegraphs for ordinary monsters (Steel and Shadow II, Wave D item
 * 6 / section 10 readability).
 *
 *   WIND-UP: a monster next to a hero with its swing ready (gauge +0x1ED at
 *     0, the native script may swing at once) first shows "!" for
 *     SOM_TELL_WINDUP frames, its swing held that long with the measured
 *     lever (the gauge is only ever raised, som_enemy_tactics.h). The game
 *     still decides and throws the attack; it only comes late enough to be
 *     read. Once per approach: re-armed by its next attack, after
 *     SOM_TELL_REARM frames, or when the heroes step away.
 *   OPEN: after a monster's attack ends, "OPEN" over it for SOM_TELL_OPEN
 *     frames: its recovery, the window to punish.
 * Not for bosses, the familiar or species that never swing (the caller
 * filters). Pure: the caller fills a view per slot and applies the hold. */
#include <stdint.h>
#include <string.h>

#define SOM_TELL_SLOTS 3u
#define SOM_TELL_REACH 40         /* px (Manhattan): a hero this close: a swing may come */
#define SOM_TELL_AWAY 56          /* px: all heroes farther: the wind-up re-arms */
#define SOM_TELL_WINDUP 10ul
#define SOM_TELL_OPEN 24ul
#define SOM_TELL_REARM 90ul

enum {SOM_TELL_NONE,SOM_TELL_WINDUP_SHOWN,SOM_TELL_OPEN_SHOWN};

typedef struct {
    uint8_t attacking,armed_out;   /* in an attack pose last frame; wind-up spent */
    uint8_t kind;                  /* the tell shown */
    unsigned long until,spent_at;
    uint32_t windups,opens;        /* stats */
} SomTellSlot;
typedef struct {SomTellSlot s[SOM_TELL_SLOTS];} SomTells;

typedef struct {
    int valid;                     /* an ordinary monster that swings */
    int attacking;                 /* pose 0x20/0x80 */
    int free;                      /* pose 0: not hurt, not casting */
    unsigned gauge;                /* +0x1ED */
    int d;                         /* Manhattan px to the nearest hero on its layer (large: none) */
} SomTellView;

static inline void som_tells_clear(SomTells *t){memset(t,0,sizeof(*t));}

/* One slot, one frame. Returns the gauge to hold (0: none). */
static inline unsigned som_tell_frame(SomTells *t,unsigned slot,const SomTellView *v,unsigned long frame){
    if(slot>=SOM_TELL_SLOTS)return 0;
    SomTellSlot *s=&t->s[slot];
    if(!v->valid){memset(s,0,sizeof(*s));return 0;}
    if(v->attacking){
        s->attacking=1;
        if(s->kind==SOM_TELL_WINDUP_SHOWN)s->kind=SOM_TELL_NONE;
        return 0;
    }
    if(s->attacking){                                /* its attack just ended */
        s->attacking=0;s->armed_out=0;
        s->kind=SOM_TELL_OPEN_SHOWN;s->until=frame+SOM_TELL_OPEN;s->opens++;
        return 0;
    }
    if(s->kind&&frame>=s->until)s->kind=SOM_TELL_NONE;
    if(s->armed_out&&(v->d>SOM_TELL_AWAY||frame-s->spent_at>=SOM_TELL_REARM))s->armed_out=0;
    if(s->kind==SOM_TELL_WINDUP_SHOWN)
        return (unsigned)(s->until-frame);           /* keep the swing held to the end of the tell */
    if(!s->armed_out&&v->free&&v->gauge==0u&&v->d<=SOM_TELL_REACH){
        s->kind=SOM_TELL_WINDUP_SHOWN;s->until=frame+SOM_TELL_WINDUP;
        s->armed_out=1;s->spent_at=frame;s->windups++;
        return (unsigned)SOM_TELL_WINDUP;
    }
    return 0;
}
#endif
