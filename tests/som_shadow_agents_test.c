#include <assert.h>
#include <stdio.h>
#include "../src/som_shadow_agents.h"

int main(void){
    SaSession a,b;
    for(unsigned seed=0;seed<128;seed++){
        sa_begin(&a,seed,8,seed%3);
        sa_begin(&b,seed,8,seed%3);
        assert(!memcmp(a.original,b.original,sizeof(a.original)));
        for(unsigned i=0;i<SA_ITEMS;i++)
            for(unsigned j=0;j<i;j++)assert(a.original[i]!=a.original[j]);
        for(unsigned tick=0;tick<6000&&!a.result;tick++){
            sa_tick(&a,0);sa_tick(&b,0);
            assert(a.result==b.result);
        }
        assert(a.result==2&&b.result==2);
    }
    sa_begin(&a,100,8,0);
    unsigned box=a.item[0].place;
    a.agent[0].pos=sa_boxes[box];
    a.agent[1].pos=sa_boxes[box];
    assert(sa_action(&a,0,SA_SEARCH,0));
    assert(sa_have(&a,0)==1);
    assert(sa_action(&a,0,SA_HIDE,0));
    assert(sa_have(&a,0)==0&&a.item[0].place==box);
    assert(sa_action(&a,0,SA_TRAP,SA_GLOVE));
    assert(!sa_action(&a,1,SA_DISARM,0));
    assert(sa_action(&a,1,SA_INSPECT,0)&&sa_action(&a,1,SA_DISARM,0));
    assert(sa_action(&a,0,SA_TRAP,SA_CONFETTI));
    assert(sa_action(&a,1,SA_SEARCH,0)&&a.agent[1].stun&&a.item[0].place==box);
    a.agent[1].stun=0;
    assert(sa_action(&a,1,SA_SEARCH,0)&&sa_have(&a,1)==1);
    a.agent[1].stun=1;
    assert(sa_action(&a,0,SA_STEAL,0)&&sa_have(&a,0)==1);
    sa_begin(&a,100,8,0);
    for(unsigned i=0;i<SA_ITEMS;i++){
        a.agent[0].pos=sa_boxes[a.original[i]];
        assert(sa_action(&a,0,SA_SEARCH,0));
    }
    a.agent[0].pos=sa_exits[0];
    for(unsigned i=0;i<89;i++)sa_tick(&a,1);
    assert(!a.result);
    sa_tick(&a,0);
    assert(!a.agent[0].extract);
    for(unsigned i=0;i<90;i++)sa_tick(&a,1);
    assert(a.result==1);
    sa_begin(&a,101,8,0);a.city_ready=1;
    memset(a.city_tiles,SA_CITY_STREET,sizeof(a.city_tiles));
    assert(sa_city_visible(&a,(SaPoint){8,5},(SaPoint){10,5}));
    a.city_tiles[5][9]=SA_CITY_BUILDING;
    assert(!sa_city_visible(&a,(SaPoint){8,5},(SaPoint){10,5}));
    puts("Shadow Agents: seeded matches, extraction, inventory, traps and theft passed");
    return 0;
}
