#include <assert.h>
#include <stdio.h>
#include "../src/som_general_discipline.h"

static SomGdView view(int hx,int hy,int attacking,unsigned hp){
    SomGdView v;memset(&v,0,sizeof(v));
    v.mx=100;v.my=100;v.hero=0;v.hx=hx;v.hy=hy;v.d=abs(hx-100)+abs(hy-100);
    v.hero_attacking=attacking;v.hp=hp;
    v.present[0]=1;v.ax[0]=hx;v.ay[0]=hy;v.attacker[0]=attacking;
    return v;
}
int main(void){
    SomGdLive g;SomGdAct a;SomGdView v;
    /* front: the quarter it faces */
    assert(som_gd_front(1,0,100,100,130,110));
    assert(!som_gd_front(1,0,100,100,110,130));          /* more across than along: side */
    assert(!som_gd_front(1,0,100,100,70,100));           /* behind */
    assert(som_gd_absorb(20u)==15u&&som_gd_absorb(1u)==1u&&som_gd_absorb(0u)==0u);

    /* far: nothing */
    som_gd_clear(&g);g.hp=300;
    v=view(200,100,0,300);som_gd_knight(&g,&v,10ul,&a);
    assert(g.stage==SOM_GD_IDLE&&!a.event);
    /* a hero comes close: guard toward it, held */
    v=view(140,104,0,300);som_gd_knight(&g,&v,11ul,&a);
    assert(g.stage==SOM_GD_GUARD&&g.gx==1&&g.gy==0&&a.hold_ground&&a.hold&&a.tell==SOM_GD_TELL_GUARD);
    /* a front melee hit: mostly absorbed, the counter cue starts */
    v=view(124,100,1,280);som_gd_knight(&g,&v,20ul,&a);
    assert(a.refund==15u&&g.stage==SOM_GD_CUE&&g.hp==295u&&a.tell==SOM_GD_TELL_CUE);
    /* the cue runs; the hero stays: the strike lands at its end */
    v=view(124,100,0,295);
    for(unsigned long f=21ul;f<20ul+SOM_GD_COUNTER_CUE;f++){som_gd_knight(&g,&v,f,&a);assert(!a.strike);}
    som_gd_knight(&g,&v,20ul+SOM_GD_COUNTER_CUE,&a);
    assert(a.strike&&a.strike_hero==0u&&g.struck==1u&&g.stage==SOM_GD_IDLE);
    /* cooldown: no new guard at once */
    som_gd_knight(&g,&v,40ul,&a);assert(g.stage==SOM_GD_IDLE);

    /* the hero steps out of the cue: the counter misses */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,290);som_gd_knight(&g,&v,2ul,&a);assert(g.stage==SOM_GD_CUE);
    v=view(170,100,0,297);som_gd_knight(&g,&v,2ul+SOM_GD_COUNTER_CUE,&a);
    assert(!a.strike&&g.missed==1u);

    /* a hit from behind breaks the guard: no refund, an opening */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);   /* guards to the right */
    v=view(76,100,1,280);som_gd_knight(&g,&v,5ul,&a);    /* struck from the left */
    assert(!a.refund&&g.stage==SOM_GD_IDLE&&g.broken==1u&&g.cool_until==5ul+SOM_GD_COOLDOWN&&!strcmp(a.event,"guard broken (side or rear)"));
    /* magic from range (nobody attacking in front): not blocked */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(130,100,0,270);som_gd_knight(&g,&v,3ul,&a);
    assert(!a.refund&&g.broken==1u&&!strcmp(a.event,"guard broken (unseen hit)"));
    /* two heroes: one in front, one behind, both attacking: broken */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,280);v.present[1]=v.attacker[1]=1;v.ax[1]=76;v.ay[1]=100;
    som_gd_knight(&g,&v,4ul,&a);assert(!a.refund&&!strcmp(a.event,"guard broken (side or rear)"));
    /* the nearest hero idle, a second one striking from the front: blocked, its counter */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(90,96,0,290);v.present[1]=v.attacker[1]=1;v.ax[1]=124;v.ay[1]=100;
    som_gd_knight(&g,&v,4ul,&a);assert(a.refund&&g.target==1u);
    som_gd_knight(&g,&v,4ul+SOM_GD_COUNTER_CUE,&a);assert(a.strike&&a.strike_hero==1u);
    /* the guard ends by itself */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    som_gd_knight(&g,&v,1ul+SOM_GD_GUARD_FRAMES,&a);assert(g.stage==SOM_GD_IDLE&&a.event);
    /* busy (its own attack): no guard */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);v.busy=1;som_gd_knight(&g,&v,1ul,&a);assert(g.stage==SOM_GD_IDLE);

    /* protect: a hero near its ward, beyond guard reach: it moves between */
    som_gd_clear(&g);g.hp=300;
    v=view(260,100,0,300);v.ward=1;v.wx=180;v.wy=100;
    som_gd_knight(&g,&v,1ul,&a);
    assert(g.stage==SOM_GD_PROTECT&&a.sx==1&&a.sy==0&&a.event);   /* toward 200,100 */
    v.mx=200;som_gd_knight(&g,&v,2ul,&a);assert(!a.sx&&!a.sy&&!a.event);
    /* Hunter: marks the isolated hero, not the nearest */
    som_gd_clear(&g);
    v=view(130,100,0,300);                       /* hero 0 near, next to hero 1 */
    v.present[1]=1;v.ax[1]=140;v.ay[1]=100;
    v.present[2]=1;v.ax[2]=100;v.ay[2]=200;      /* hero 2 alone below */
    assert(som_gd_isolated(&v)==2);
    som_gd_hunter(&g,&v,1ul,&a);
    assert(g.mark==2u&&a.event&&a.sy==1&&a.sx==0&&a.tell==SOM_GD_TELL_HUNT&&a.hold==12u);
    som_gd_hunter(&g,&v,2ul,&a);assert(!a.event&&a.walk==1);   /* same mark: no new event */
    /* hero 1 drifts a little apart: not enough to change the mark */
    v.ax[1]=150;som_gd_hunter(&g,&v,2ul,&a);assert(g.mark==2u);
    v.ax[1]=140;
    /* its own blow ends: withdraw away from the nearest, swing held */
    v.busy=1;som_gd_hunter(&g,&v,3ul,&a);
    v.busy=0;som_gd_hunter(&g,&v,4ul,&a);
    assert(g.stage==SOM_GD_WITHDRAW&&a.sx==-1&&a.hold&&a.walk==2&&!strcmp(a.event,"strikes and withdraws"));
    som_gd_hunter(&g,&v,10ul,&a);assert(a.sx==-1&&a.hold);
    som_gd_hunter(&g,&v,4ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    /* a swing up close: withdraw, but not again within the cooldown */
    som_gd_clear(&g);v=view(120,100,1,300);
    som_gd_hunter(&g,&v,1ul,&a);assert(!strcmp(a.event,"withdraws from a swing"));
    som_gd_hunter(&g,&v,1ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    som_gd_hunter(&g,&v,2ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    /* alone: the only hero is the mark; close enough: no steering */
    som_gd_clear(&g);v=view(110,100,0,300);som_gd_hunter(&g,&v,1ul,&a);
    assert(g.mark==0u&&!a.sx&&!a.sy);
    /* Monk: presses in on the nearest, its swing free */
    som_gd_clear(&g);g.hp=300;g.next_palm=1000ul;
    v=view(160,100,0,300);som_gd_monk(&g,&v,1ul,&a);
    assert(g.stage==SOM_GD_PRESS&&a.sx==1&&a.walk==1&&!a.hold&&!strcmp(a.event,"presses in"));
    /* a swing starts 30 px away: it reads it; the hit is caught whole */
    v=view(130,100,1,300);v.starting[0]=1;som_gd_monk(&g,&v,2ul,&a);
    assert(g.stage==SOM_GD_READ&&a.tell==SOM_GD_TELL_READ&&!strcmp(a.event,"reads the swing"));
    v.starting[0]=0;v.hp=270;som_gd_monk(&g,&v,8ul,&a);
    assert(a.refund==30u&&g.hp==300u&&g.stage==SOM_GD_CUE&&g.intercepted==1u);
    v.hp=300;som_gd_monk(&g,&v,8ul+SOM_GD_RIPOSTE_CUE,&a);
    assert(a.strike&&!a.heavy&&a.kind==SOM_GD_STRIKE_RIPOSTE&&!strcmp(a.event,"riposte lands"));
    /* no new read inside its cooldown */
    v.starting[0]=1;som_gd_monk(&g,&v,20ul,&a);assert(g.stage!=SOM_GD_READ);
    /* a read with no hit runs out */
    som_gd_clear(&g);g.hp=300;g.next_palm=1000ul;
    v=view(130,100,1,300);v.starting[0]=1;som_gd_monk(&g,&v,1ul,&a);
    v.starting[0]=0;som_gd_monk(&g,&v,1ul+SOM_GD_READ_FRAMES,&a);
    assert(g.stage==SOM_GD_IDLE&&!strcmp(a.event,"read nothing"));
    /* close: the palm winds up (long telegraph), heavy, lands if still close */
    som_gd_clear(&g);g.hp=300;
    v=view(120,100,0,300);som_gd_monk(&g,&v,5ul,&a);
    assert(g.stage==SOM_GD_CUE&&a.tell==SOM_GD_TELL_PALM&&g.next_palm==5ul+SOM_GD_PALM_EVERY);
    som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE-1ul,&a);assert(!a.strike&&a.tell==SOM_GD_TELL_PALM);
    som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE,&a);
    assert(a.strike&&a.heavy&&a.kind==SOM_GD_STRIKE_PALM&&g.palms==1u);
    /* stepped out of the palm: misses */
    som_gd_clear(&g);g.hp=300;
    v=view(120,100,0,300);som_gd_monk(&g,&v,5ul,&a);
    v=view(160,100,0,300);som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE,&a);
    assert(!a.strike&&!strcmp(a.event,"palm strike misses"));
    /* via the class switch */
    som_gd_clear(&g);v=view(160,100,0,300);som_gd_frame(&g,5u,&v,1ul,&a);assert(g.stage==SOM_GD_PRESS);
    /* other classes: nothing yet, HP still tracked */
    som_gd_clear(&g);v=view(130,100,0,123);som_gd_frame(&g,0u,&v,1ul,&a);
    assert(!a.event&&g.hp==123u);
    puts("som_general_discipline_test: ok");
    return 0;
}
