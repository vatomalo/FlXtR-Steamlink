#include <assert.h>
#include <stdio.h>
#include "../src/som_shadow_agents.h"

/* The race is one a person can win, and lose: somebody who walks at the pad's
 * pace, nearest box first, and needs REACT frames to look into each. It used to
 * be over in ten seconds, whatever the player did. */
static unsigned race(unsigned react,int thief,unsigned end[4]){
    memset(end,0,4u*sizeof(*end));
    for(unsigned seed=0;seed<600;seed++){
        SaSession s;sa_begin(&s,seed*7919u+1u,8,seed%3u);
        SaAgent *me=&s.agent[0],*rival=&s.agent[1];unsigned looked=0,wait=0;
        while(!s.result){
            const int ready=sa_exit_ready(&s,0);
            if(wait)wait--;
            else if(!ready&&!me->stun&&s.ticks%8u==0){
                SaPoint to=sa_exits[me->pos.x>9];
                if(thief&&sa_have(&s,1)&&(looked==(1u<<SA_BOXES)-1u||sa_dist(me->pos,rival->pos)<=1)){
                    to=rival->pos;                 /* two shoves: down, and what it carries */
                    if(sa_dist(me->pos,to)<=1){sa_action(&s,0,SA_STEAL,0);to=me->pos;}
                }else if(sa_have(&s,0)<SA_ITEMS){
                    unsigned best=255,box=0;
                    if(looked==(1u<<SA_BOXES)-1u)looked=0;
                    for(unsigned i=0;i<SA_BOXES;i++)if(!(looked>>i&1u)&&sa_dist(me->pos,sa_boxes[i])<best){best=sa_dist(me->pos,sa_boxes[i]);box=i;}
                    to=sa_boxes[box];
                    if(best<=1){sa_action(&s,0,SA_SEARCH,0);looked|=1u<<box;wait=react;to=me->pos;}
                }
                if(sa_dist(me->pos,to))sa_route(&s,me,to);
            }
            sa_tick(&s,ready);
        }
        end[s.result]++;
    }
    return end[1];
}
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
    for(unsigned k=0;k<6;k++){
        static const unsigned react[]={60,180,300};unsigned end[4];
        race(react[k%3u],k>=3u,end);
        printf("Shadow Rivalry, %3u frames for each box%s: won %u, lost %u, drawn %u of 600\n",react[k%3u],k<3u?"":", taking from the rival",end[1],end[2],end[3]);
        assert(k<3u?end[1]>60&&end[1]<300:end[1]>400&&end[1]<590);
    }
    return 0;
}
