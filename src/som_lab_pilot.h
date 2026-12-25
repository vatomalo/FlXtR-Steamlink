#ifndef FLXTR_SOM_LAB_PILOT_H
#define FLXTR_SOM_LAB_PILOT_H
/* Deterministic laboratory controller, not companion AI. It emits ordinary
 * pad buttons only, never damage, MP, HP, or position writes. The calling
 * Arena harness provides its walking/basic attack controller as fallback.
 */
#include <stdint.h>
#include "vendor/libretro.h"

#define LAB_BTN(id) ((uint16_t)(1u << RETRO_DEVICE_ID_JOYPAD_##id))
enum { LAB_BASIC_HEALED=4, LAB_BASIC=5, LAB_TACTICAL=6, LAB_TACTICAL_HEALED=7 };
typedef struct {
    uint32_t last, special_ready, defend_ready, super_ready;
    unsigned sequence, count, alternate;
} SomLabPilot;
typedef struct {
    unsigned cls, distance, weapon, mp, hp, max_hp;
    int idle, threat, lined, familiar;
    uint16_t away, basic;
    int super;                      /* the ultimate: 1 = the meter is full, 2 = it runs */
} SomLabView;

static inline int som_lab_hands(unsigned pilot){return pilot>=LAB_BASIC_HEALED&&pilot<=LAB_TACTICAL_HEALED;}
static inline int som_lab_healed(unsigned pilot){return pilot==LAB_BASIC_HEALED||pilot==LAB_TACTICAL_HEALED;}
static inline int som_lab_tactical(unsigned pilot){return pilot==LAB_TACTICAL||pilot==LAB_TACTICAL_HEALED;}

/* Map only documented physical controls. A policy observes opportunities; it
 * cannot guarantee a skill is unlocked, accepted or hits. The telemetry is
 * responsible for those distinctions. No action is chosen for a busy hero. */
static inline uint16_t som_lab_special(const SomLabView *v,unsigned alternate){
    const uint16_t move=LAB_BTN(L2)|LAB_BTN(X);
    switch(v->cls){
    case 0: return v->distance<=42u?move:0;                         /* Whirlwind */
    case 1: return v->distance<=30u?move:0;                         /* Hundred fists */
    case 2: return v->distance<=48u&&v->weapon<4u?move:             /* Shunshin, only with a short weapon */
                   v->distance<=96u&&v->lined?LAB_BTN(Y):0;          /* equipped throw/jutsu */
    case 3: return v->mp&&v->distance<=96u?LAB_BTN(X):0;            /* equipped spell */
    case 4: return v->mp&&v->max_hp&&v->hp*2u<v->max_hp?LAB_BTN(X):0; /* equipped support spell, not a damage benchmark */
    case 5: case 6: return !v->familiar&&v->distance<=96u?LAB_BTN(X):0; /* summon */
    case 7: return v->mp&&v->distance<=80u?LAB_BTN(X):0;            /* equipped support spell */
    case 8: return v->lined&&v->distance>40u&&v->distance<=96u?LAB_BTN(X):
                   v->distance>=24u&&v->distance<=56u?LAB_BTN(Y):0;  /* bow / spear */
    case 9: return v->distance<=64u?move:0;                         /* Shadowstep */
    case 10:return v->distance<=48u?(alternate&1u?move:LAB_BTN(X)):0; /* Issen / Iai */
    case 11:return v->lined&&v->distance<=96u?move:0;               /* Volley */
    case 12:return v->distance<=64u?(alternate&1u?move:LAB_BTN(X)):0; /* Grand Cross / Holy Water */
    case 13:return v->distance<=80u?move:0;                         /* Reaper, if unlocked */
    case 14:return v->distance<=32u?(alternate&1u?move:LAB_BTN(X)):0; /* mine / bomb */
    case 15:return v->distance<=64u?move|LAB_BTN(DOWN):0;            /* psychic horizon, not mind-control in a duel */
    default:return 0;
    }
}

/* now is elapsed game frames in THIS round. Each press is followed by an
 * explicit release: don't let another button (e.g. R2) swallow X release.
 * Guard and dodge are driven by an observed enemy attack pose, not hidden
 * incoming damage. The Ninja's Down, Down+A is executed as real input. */
static inline uint16_t som_lab_buttons(SomLabPilot *p,const SomLabView *v,uint32_t now){
    if(now<p->last){SomLabPilot empty={0};*p=empty;}
    p->last=now;
    if(p->sequence==1u){                                            /* release */
        p->sequence=0;return 0;
    }
    if(p->sequence==2u){                                            /* bounded guard, then release */
        if(p->count){p->count--;return LAB_BTN(R2);}
        p->sequence=0;return 0;
    }
    if(p->sequence==3u){                                            /* D, release, D, D+A, release */
        const unsigned n=p->count++;
        if(n==0u)return 0;
        if(n==1u)return LAB_BTN(DOWN);
        if(n==2u)return LAB_BTN(DOWN)|LAB_BTN(A);
        p->sequence=0;return 0;
    }
    if(!v->idle)return v->basic;                                    /* normal buffering still runs */
    if(v->threat&&now>=p->defend_ready&&v->distance<=(v->cls==1u?112u:60u)){
        p->defend_ready=now+75u;
        if(v->cls==1u){p->sequence=1;return LAB_BTN(X);}             /* intercept */
        if(v->cls==2u&&v->distance<=40u){p->sequence=3;p->count=0;return LAB_BTN(DOWN);}
        if(v->distance<=36u&&v->away&&(v->cls==9u||v->cls==11u||v->cls==14u)){
            p->sequence=1;return v->away|LAB_BTN(A);                /* dodge away */
        }
        p->sequence=2;p->count=11;return LAB_BTN(R2);
    }
    if(v->super&&now>=p->super_ready&&v->distance<=80u){            /* X, and X again for the finisher */
        p->super_ready=now+(v->super==1?240u:90u);
        p->special_ready=now+30u;p->sequence=1;return LAB_BTN(X);
    }
    if(now>=p->special_ready){
        const uint16_t b=som_lab_special(v,p->alternate);
        if(b){
            p->special_ready=now+((v->cls==5u||v->cls==6u||v->cls==13u)?600u:180u);
            p->alternate++;p->sequence=1;return b;
        }
    }
    return v->basic;
}
#undef LAB_BTN
#endif
