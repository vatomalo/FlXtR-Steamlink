#include <assert.h>
#include <stdio.h>
#include "../src/som_lineage.h"

int main(void){
    SomLineageTrack t;som_lineage_init(&t);
    const uint32_t BAND=0xEC286001u;
    /* slot 1: a Chobin Hood made from record 3 of the war band */
    for(int f=0;f<5;f++)assert(!som_lineage_observe(&t,286,1,1,0x03,100,200,BAND,3,7));
    assert(!som_lineage_enc(&t,1,7));                       /* its record says so; no lineage needed */
    /* the game promotes it in place: Ma Goblin, record link gone, new generation */
    assert(som_lineage_observe(&t,286,1,1,0x0E,84,226,0,-1,8)&&t.made==1);   /* moved 42 px, as measured */
    assert(som_lineage_enc(&t,1,8)==BAND&&t.l[1].record==3&&t.l[1].from==0x03);
    assert(!som_lineage_enc(&t,1,7));                       /* not the old occupant's */
    for(int f=0;f<5;f++)som_lineage_observe(&t,286,1,1,0x0E,110+f,200,0,-1,8);
    assert(som_lineage_enc(&t,1,8)==BAND);                  /* it keeps it while it lives */
    /* it dies: the lineage ends; the slot's next occupant has none */
    som_lineage_observe(&t,286,1,0,0x0E,0,0,0,-1,8);
    assert(!som_lineage_enc(&t,1,8));
    som_lineage_observe(&t,286,1,1,0x0E,300,300,0,-1,9);
    assert(!som_lineage_enc(&t,1,9));
    /* a native Ma Goblin of the map (never a member) gets nothing */
    som_lineage_observe(&t,286,2,1,0x0E,50,50,0,-1,4);
    assert(!som_lineage_enc(&t,2,4));
    /* an unverified change (Chobin Hood -> Rabite) is no lineage */
    som_lineage_observe(&t,286,0,1,0x03,10,10,BAND,1,2);
    assert(!som_lineage_observe(&t,286,0,1,0x00,10,10,0,-1,3)&&!som_lineage_enc(&t,0,3));
    /* a jump (the slot reused elsewhere the same frame) is no lineage */
    som_lineage_observe(&t,286,0,1,0x03,10,10,BAND,1,4);
    assert(!som_lineage_observe(&t,286,0,1,0x0E,150,10,0,-1,5));
    /* a non-member that transforms: nothing to inherit */
    som_lineage_observe(&t,286,2,1,0x03,60,60,0,-1,6);
    assert(!som_lineage_observe(&t,286,2,1,0x0E,60,60,0,-1,7));
    /* another map forgets */
    som_lineage_observe(&t,286,1,1,0x03,100,200,BAND,3,20);
    som_lineage_observe(&t,286,1,1,0x0E,100,200,0,-1,21);
    assert(som_lineage_enc(&t,1,21)==BAND);
    som_lineage_observe(&t,130,1,1,0x0E,100,200,0,-1,21);
    assert(!som_lineage_enc(&t,1,21));
    puts("som_lineage_test: ok");
    return 0;
}
