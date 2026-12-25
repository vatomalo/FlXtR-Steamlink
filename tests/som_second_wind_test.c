/* Second wind: one knockdown gives nothing, a pin gives one way out. */
#include <assert.h>
#include <stdio.h>
#include "../src/som_second_wind.h"
static uint32_t now=1000;
static int run(SomSecondWind *s,unsigned n,int down,int striking){int r=0;while(n--)r=swind_frame(s,now++,1,down,striking);return r;}
int main(void){
    SomSecondWind s={0};
    assert(!run(&s,50,0,0)&&!run(&s,65,1,0)&&!run(&s,1,0,0));       /* a single knockdown: as in the game */
    run(&s,SWIND_CHANCE,0,0);assert(!run(&s,65,1,0)&&!run(&s,1,0,0)); /* there was time to act: still nothing */
    run(&s,6,0,0);run(&s,65,1,0);                                     /* pinned: down again 7 frames later */
    assert(swind_frame(&s,now++,1,0,0)==2);
    assert(run(&s,SWIND_GUARD-1u,0,0)==1&&!run(&s,1,0,0));            /* one second, then over */
    run(&s,65,1,0);assert(!run(&s,1,0,0));                            /* and not again at once */
    s=(SomSecondWind){0};run(&s,65,1,0);run(&s,5,0,0);run(&s,65,1,0);
    assert(swind_frame(&s,now++,1,0,0)==2&&run(&s,10,0,0)==1&&run(&s,20,0,1)==1);
    assert(!run(&s,1,0,0)&&!run(&s,1,0,1));                           /* one blow of one's own, then it is over */
    s=(SomSecondWind){0};run(&s,65,1,0);run(&s,5,0,0);run(&s,65,1,0);
    assert(!swind_frame(&s,now++,0,0,0)&&!run(&s,1,0,0));             /* dead, or away from the field */
    /* an archer for a minute: a hit whenever it can land */
    s=(SomSecondWind){0};unsigned down=0,longest=0,freed=0;
    for(unsigned f=0,shot=0;f<3600u;f++){
        const int g=swind_frame(&s,now++,1,down>0,0);
        if(down){down--;freed=0;}else{freed++;if(freed>longest)longest=freed;}
        if(++shot>=72u){shot=0;if(!g&&!down)down=65;}
    }
    assert(longest>=SWIND_CHANCE);
    /* alone: a pygmy for four seconds, not again for eight, then as before */
    SomAlone a={0};unsigned small=0,shrunk=0;
    for(unsigned f=0;f<SAIL_LASTS+SAIL_REST;f++){small+=shrunk;if(sail_frame(&a,1,0x0200u))shrunk=0;else shrunk=1;}
    assert(small<=SAIL_LASTS&&small>=SAIL_LASTS-2u);
    a=(SomAlone){0};for(unsigned f=0;f<3600u;f++)assert(!sail_frame(&a,0,0x0200u)&&!sail_frame(&a,1,0x2000u)&&!sail_frame(&a,0,0));
    puts("PASS second wind: one knockdown as ever, a pin gives one way out");
    return 0;
}
