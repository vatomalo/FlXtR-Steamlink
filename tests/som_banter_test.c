#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include "../src/som_banter.h"
#include "../src/som_progress.h"

int main(void){
    SomBanter b;
    som_banter_init(&b);
    som_banter_event(&b,BANTER_TRAVEL,0,5,60);
    assert(som_banter_tick(&b,60,5,7,1)&&b.length==2&&b.branch==1);
    assert(som_banter_tick(&b,175,5,7,1)&&b.speaker[b.turn]==1);
    som_banter_event(&b,BANTER_WOUNDED,2,5,180);
    assert(som_banter_tick(&b,180,5,7,1)&&b.active==BANTER_WOUNDED+1&&b.speaker[0]==2);
    assert(b.memories[0].topic==BANTER_WOUNDED);
    assert(!som_banter_tick(&b,181,5,7,0));
    som_banter_event(&b,BANTER_WOUNDED,2,5,182);
    assert(!b.pending.at);
    som_banter_event(&b,BANTER_ARRIVAL,0,6,7000);
    assert(!som_banter_tick(&b,7000,7,7,1));
    som_banter_event(&b,BANTER_INTERCEPT,0,7,7080);
    assert(!som_banter_tick(&b,7080,7,6,1));
    som_banter_event(&b,BANTER_TRAVEL,0,7,7081);
    assert(som_banter_tick(&b,7081,7,6,1)&&b.speaker[0]==1&&b.speaker[1]==2);
    som_banter_init(&b);
    som_banter_event(&b,BANTER_TRAVEL,0,5,120);
    assert(som_banter_tick(&b,120,5,7,1)&&b.length==3);
    assert(som_banter_tick(&b,350,5,7,1));
    assert(som_banter_tick(&b,351,5,7,1)&&b.speaker[b.turn]==2);
    SomProgress p,q;
    som_prog_fresh(&p,1);
    char text[SOM_PROG_TEXT_MAX];
    assert(som_prog_format(&p,text,sizeof(text)));
    assert(som_prog_parse(text,strlen(text),&q)==SOM_PROG_OK&&!q.banter_set);
    p.banter_set=1;p.banter_profile[0]=3;p.banter_profile[1]=1;p.banter_profile[2]=100;
    assert(som_prog_format(&p,text,sizeof(text)));
    assert(som_prog_parse(text,strlen(text),&q)==SOM_PROG_OK&&q.banter_set&&q.banter_profile[2]==100);
    puts("ManaBanter: scheduling, private speaker masks, interruption and persistence passed");
}
