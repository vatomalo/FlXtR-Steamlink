/* The Swordsman's timed parry (src/som_fencing.h, Phase F-I Wave D). */
#include <stdio.h>
#include <string.h>
#include "../src/som_fencing.h"
static int failures;
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#c);failures++;}}while(0)
int main(void){
    SomParry p;memset(&p,0,sizeof(p));
    /* startup, active, then a whiff */
    CHECK(som_parry_press(&p,100,0)==SOM_PARRY_OK);
    CHECK(som_parry_phase(&p,100)==SOM_PARRY_STARTUP_PHASE);
    CHECK(!som_parry_can_catch(&p,101,SOM_PARRY_HIT_MELEE,1,0,10,0));     /* startup catches nothing */
    CHECK(som_parry_phase(&p,102)==SOM_PARRY_ACTIVE_PHASE);
    CHECK(som_parry_can_catch(&p,102,SOM_PARRY_HIT_MELEE,1,0,10,0));
    CHECK(som_parry_can_catch(&p,109,SOM_PARRY_HIT_PROJECTILE,1,0,10,3));
    CHECK(!som_parry_can_catch(&p,105,SOM_PARRY_HIT_SPELL,1,0,10,0));     /* magic */
    CHECK(!som_parry_can_catch(&p,105,SOM_PARRY_HIT_HEAVY,1,0,10,0));     /* a guard breaker */
    CHECK(!som_parry_can_catch(&p,105,SOM_PARRY_HIT_MELEE,1,0,-10,0));    /* from behind */
    CHECK(!som_parry_can_catch(&p,105,SOM_PARRY_HIT_MELEE,1,0,2,20));     /* from the side */
    CHECK(som_parry_press(&p,105,0)==SOM_PARRY_NO_AGAIN);                 /* no re-press mid-window */
    CHECK(!som_parry_native_off(&p,100)&&!som_parry_native_off(&p,109)); /* the game's pose plays while open */
    for(uint32_t f=100;f<110;f++)CHECK(!som_parry_tick(&p,f,0));
    CHECK(som_parry_tick(&p,110,0)==SOM_PARRY_TICK_WHIFF);                /* the window ended: a whiff */
    CHECK(som_parry_native_off(&p,115)&&!som_parry_native_off(&p,126));
    CHECK(som_parry_guard_down(&p,110)&&som_parry_guard_down(&p,125)&&!som_parry_guard_down(&p,126));
    CHECK(som_parry_phase(&p,115)==SOM_PARRY_RECOVERY_PHASE);
    CHECK(som_parry_press(&p,120,0)==SOM_PARRY_NO_RECOVERING);            /* no cancelling the recovery */
    /* a catch: window closes, whiffs forgiven, short gap before the next */
    CHECK(som_parry_press(&p,200,0)==SOM_PARRY_OK);
    CHECK(som_parry_can_catch(&p,204,SOM_PARRY_HIT_MELEE,0,1,0,12));
    som_parry_caught(&p,204);
    CHECK(p.whiffs==0&&!p.open&&!som_parry_guard_down(&p,205));
    CHECK(!som_parry_tick(&p,215,0));
    CHECK(som_parry_press(&p,210,0)==SOM_PARRY_NO_AGAIN);
    CHECK(som_parry_press(&p,214,0)==SOM_PARRY_OK);
    /* busy: no parry out of an attack's recovery */
    SomParry b;memset(&b,0,sizeof(b));
    CHECK(som_parry_press(&b,50,1)==SOM_PARRY_NO_BUSY&&!b.open);
    /* three whiffs in a row lock the parry out */
    SomParry r;memset(&r,0,sizeof(r));
    uint32_t t=1000;
    for(int i=0;i<3;i++){
        CHECK(som_parry_press(&r,t,0)==SOM_PARRY_OK);
        t+=SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE;CHECK(som_parry_tick(&r,t,0)==SOM_PARRY_TICK_WHIFF);
        t+=SOM_PARRY_RECOVERY+1u;
    }
    CHECK(som_parry_press(&r,t,0)==SOM_PARRY_NO_LOCKED);
    CHECK(som_parry_phase(&r,t)==SOM_PARRY_LOCKED_PHASE);
    CHECK(!som_parry_guard_down(&r,t));                                   /* a locked parry is still a guard */
    t+=SOM_PARRY_LOCKOUT;CHECK(som_parry_press(&r,t,0)==SOM_PARRY_OK);
    /* whiffs far apart do not form a row */
    SomParry s;memset(&s,0,sizeof(s));t=5000;
    for(int i=0;i<4;i++){
        CHECK(som_parry_press(&s,t,0)==SOM_PARRY_OK);
        t+=SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE;CHECK(som_parry_tick(&s,t,0)==SOM_PARRY_TICK_WHIFF);
        t+=SOM_PARRY_STREAK_GAP+1u;
    }
    CHECK(s.whiffs==1&&!s.locked_until);
    /* held through the window: the ordinary guard, no recovery; still a miss */
    SomParry h;memset(&h,0,sizeof(h));t=9000;
    for(int i=0;i<2;i++){
        CHECK(som_parry_press(&h,t,0)==SOM_PARRY_OK);
        t+=SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE;
        CHECK(som_parry_tick(&h,t,1)==SOM_PARRY_TICK_GUARD);
        CHECK(!som_parry_guard_down(&h,t)&&!som_parry_native_off(&h,t));
        t+=3u;
    }
    CHECK(som_parry_press(&h,t,0)==SOM_PARRY_OK);                         /* press, hold, let go, again: */
    t+=SOM_PARRY_STARTUP+SOM_PARRY_ACTIVE;CHECK(som_parry_tick(&h,t,1)==SOM_PARRY_TICK_GUARD);
    CHECK(som_parry_press(&h,t+1u,0)==SOM_PARRY_NO_LOCKED);               /* the third miss locks it out */
    CHECK(!som_parry_guard_down(&h,t+1u));                                /* but the guard still works */
    /* the front cone */
    CHECK(som_parry_front(1,0,8,8));
    CHECK(!som_parry_front(1,0,0,8));
    CHECK(!som_parry_front(-1,0,8,0));
    /* footwork: absolute classification against the facing (right) */
    CHECK(som_fence_rel(1,0,1,0)==SOM_FREL_TOWARD&&som_fence_rel(-1,0,1,0)==SOM_FREL_AWAY);
    CHECK(som_fence_rel(0,1,1,0)==SOM_FREL_SIDE&&som_fence_rel(0,0,1,0)==SOM_FREL_NONE);
    CHECK(som_fence_rel(1,1,1,0)==SOM_FREL_TOWARD);                       /* a diagonal forward */
    CHECK(som_step_pick(SOM_FREL_TOWARD,0,0,0,0)==SOM_STEP_ADVANCE);
    CHECK(som_step_pick(SOM_FREL_AWAY,0,0,0,0)==SOM_STEP_RETREAT);
    CHECK(som_step_pick(SOM_FREL_SIDE,0,0,0,1)==SOM_STEP_PASS);
    CHECK(som_step_pick(SOM_FREL_AWAY,1,SOM_STEP_RETREAT,8,0)==SOM_STEP_DISENGAGE);
    CHECK(som_step_pick(SOM_FREL_AWAY,1,SOM_STEP_RETREAT,30,0)==SOM_STEP_PIVOT);
    CHECK(som_step_pick(SOM_FREL_SIDE,1,SOM_STEP_ADVANCE,3,0)==SOM_STEP_PIVOT);   /* pivot only mid-step */
    CHECK(som_step_pick(SOM_FREL_SIDE,1,SOM_STEP_ADVANCE,3,1)==SOM_STEP_NONE);    /* a lock: no pivot */
    CHECK(som_steps[SOM_STEP_DISENGAGE].speed*som_steps[SOM_STEP_DISENGAGE].frames>
          som_steps[SOM_STEP_RETREAT].speed*som_steps[SOM_STEP_RETREAT].frames);
    if(!failures)puts("som_fencing: ok");
    return failures!=0;
}
