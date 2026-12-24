#include <assert.h>
#include <stdio.h>
#include "../src/som_lab_pilot.h"
#define B(id) ((uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_##id))
int main(void){
    SomLabView v={0};SomLabPilot p={0};
    v.idle=1;v.distance=24;v.basic=B(B);v.away=B(LEFT);
    assert(som_lab_hands(LAB_BASIC)&&som_lab_hands(LAB_TACTICAL));
    assert(!som_lab_hands(3)&&!som_lab_healed(LAB_TACTICAL)&&som_lab_healed(LAB_BASIC_HEALED));
    assert(som_lab_tactical(LAB_TACTICAL_HEALED)&&!som_lab_tactical(LAB_BASIC));
    /* Monk intercepts the observed attack; explicit release prevents a held X. */
    v.cls=1;v.threat=1;
    assert(som_lab_buttons(&p,&v,1)==B(X));
    assert(som_lab_buttons(&p,&v,2)==0);
    v.threat=0;
    assert(som_lab_buttons(&p,&v,3)==(B(L2)|B(X)));
    assert(som_lab_buttons(&p,&v,4)==0);
    assert(som_lab_buttons(&p,&v,5)==B(B));
    /* New round resets timing, genuine Ninja substitution chord. */
    v.cls=2;v.threat=1;
    assert(som_lab_buttons(&p,&v,0)==B(DOWN));
    assert(som_lab_buttons(&p,&v,1)==0);
    assert(som_lab_buttons(&p,&v,2)==B(DOWN));
    assert(som_lab_buttons(&p,&v,3)==(B(DOWN)|B(A)));
    assert(som_lab_buttons(&p,&v,4)==0);
    /* Never try Shunshin with a ranged weapon. No MP means no spell. */
    v.weapon=6;v.lined=1;
    assert(som_lab_special(&v,0)==B(Y));
    v.cls=3;v.mp=0;assert(som_lab_special(&v,0)==0);
    v.mp=20;assert(som_lab_special(&v,0)==B(X));
    v.cls=6;v.familiar=1;assert(som_lab_special(&v,0)==0);
    v.cls=15;assert(som_lab_special(&v,0)==(B(L2)|B(X)|B(DOWN)));
    /* Busy hero does not start a new action. */
    v.idle=0;assert(som_lab_buttons(&p,&v,0)==B(B));
    puts("som_lab_pilot_test: ok");return 0;
}
