/* Environmental Kawarimi: which world objects may take the Ninja's place
 * (src/som_substitution.h). The real-ROM half is
 * tools/som_headless/scenarios/kawarimi_barrel.txt. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_substitution.h"

static SomWorld w;

int main(void){
    som_world_init(&w);
    const unsigned map=52;
    /* hero at 200,200, attacker touching him from the left at 186,200 */
    SomWorldObject *barrel=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,map,0,250,200,3);
    SomWorldObject *crate=som_world_spawn(&w,SOM_OBJ_KIND_CRATE,map,0,200,260,SOM_OBJ_NONE);
    SomWorldObject *chest=som_world_spawn(&w,SOM_OBJ_KIND_CHEST,map,0,230,200,SOM_OBJ_NONE);
    SomWorldObject *fire=som_world_spawn(&w,SOM_OBJ_KIND_CAMPFIRE,map,0,240,210,SOM_OBJ_NONE);
    SomWorldObject *candy=som_world_spawn(&w,SOM_OBJ_KIND_ITEM,map,0,235,195,SOM_OBJ_NONE);
    SomWorldObject *behind=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,map,0,150,200,SOM_OBJ_NONE);
    SomWorldObject *upper=som_world_spawn(&w,SOM_OBJ_KIND_STONE,map,1,240,200,SOM_OBJ_NONE);
    SomWorldObject *far=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,map,0,300,200,SOM_OBJ_NONE);
    SomWorldObject *close=som_world_spawn(&w,SOM_OBJ_KIND_BAG,map,0,210,200,SOM_OBJ_NONE);
    assert(barrel&&crate&&chest&&fire&&candy&&behind&&upper&&far&&close);

    /* 1. compatibility */
    assert(som_subst_compatible(barrel,map,0)==SOM_SUBST_OK);
    assert(som_subst_compatible(crate,map,0)==SOM_SUBST_OK);
    assert(som_subst_compatible(chest,map,0)==SOM_SUBST_TOO_HEAVY);
    assert(som_subst_compatible(fire,map,0)==SOM_SUBST_IMMOVABLE);
    assert(som_subst_compatible(candy,map,0)==SOM_SUBST_NATIVE_ITEM);
    assert(som_subst_compatible(upper,map,0)==SOM_SUBST_OTHER_LAYER);
    assert(som_subst_compatible(barrel,map+1,0)==SOM_SUBST_OTHER_MAP);
    barrel->undrawn=1;assert(som_subst_compatible(barrel,map,0)==SOM_SUBST_UNDRAWN);barrel->undrawn=0;
    barrel->where=SOM_AT_HELD;assert(som_subst_compatible(barrel,map,0)==SOM_SUBST_NOT_ON_GROUND);
    barrel->where=SOM_AT_GROUND;
    barrel->state=SOM_OBJ_DESTROYED;assert(som_subst_compatible(barrel,map,0)==SOM_SUBST_NOT_ON_GROUND);
    barrel->state=SOM_OBJ_DAMAGED;assert(som_subst_compatible(barrel,map,0)==SOM_SUBST_OK);
    barrel->state=SOM_OBJ_INTACT;

    /* 1b. the chain may drag a consumable, not a chest or a campfire */
    assert(som_chain_pull_compatible(candy,map,0)==SOM_SUBST_OK);
    assert(som_chain_pull_compatible(barrel,map,0)==SOM_SUBST_OK);
    assert(som_chain_pull_compatible(chest,map,0)==SOM_SUBST_TOO_HEAVY);
    assert(som_chain_pull_compatible(fire,map,0)==SOM_SUBST_IMMOVABLE);

    /* 2. ranking: away from the attacker; behind (toward him), too far and
     *    too close never; the right-hand barrel beats the crate below */
    SomWorldObject *all[9]={barrel,crate,chest,fire,candy,behind,upper,far,close},*out[SOM_SUBST_MAX];
    unsigned n=som_subst_rank(all,9,map,0,200,200,1,186,200,1,0,out,SOM_SUBST_MAX);
    assert(n==2);
    assert(out[0]==barrel&&out[1]==crate);

    /* 3. no attacker (a hit): the escape direction decides; behind it is refused */
    n=som_subst_rank(all,9,map,0,200,200,0,0,0,0,1,out,SOM_SUBST_MAX);
    assert(n==3&&out[0]==crate&&out[1]==barrel&&out[2]==behind);   /* sideways ties: lower id */
    n=som_subst_rank(all,9,map,0,200,200,0,0,0,-1,0,out,SOM_SUBST_MAX);
    assert(n==2&&out[0]==behind);     /* left: the barrel behind; the crate (sideways) after */

    /* 4. an attacker standing next to the anchor makes it unusable */
    n=som_subst_rank(all,9,map,0,200,200,1,255,205,-1,0,out,SOM_SUBST_MAX);
    for(unsigned i=0;i<n;i++)assert(out[i]!=barrel);

    /* 5. the exchange keeps identity, contents, owner, flags and children */
    SomWorldObject *inside=som_world_spawn(&w,SOM_OBJ_KIND_ITEM,map,0,250,200,SOM_OBJ_NONE);
    inside->where=SOM_AT_INSIDE;inside->parent=barrel->id;
    barrel->owner=77;barrel->flags=SOM_OBJF_OPEN;
    const uint32_t id=barrel->id,gen=w.gen;
    const unsigned before=som_world_active_count(&w);
    som_subst_place(&w,barrel,200,200);
    assert(barrel->id==id&&barrel->x==200&&barrel->y==200&&barrel->contents==3);
    assert(barrel->owner==77&&barrel->flags==SOM_OBJF_OPEN&&barrel->where==SOM_AT_GROUND);
    assert(som_world_active_count(&w)==before);            /* nothing duplicated */
    assert(w.gen!=gen&&w.dirty);                            /* saved with the world */
    assert(som_world_children(&w,id)==1);
    assert(som_world_validate(&w)==0);
    printf("som_substitution_test: ok\n");
    return 0;
}
