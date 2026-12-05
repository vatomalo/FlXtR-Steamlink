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
    /* other classes: nothing yet, HP still tracked */
    som_gd_clear(&g);v=view(130,100,0,123);som_gd_frame(&g,0u,&v,1ul,&a);
    assert(!a.event&&g.hp==123u);
    puts("som_general_discipline_test: ok");
    return 0;
}
