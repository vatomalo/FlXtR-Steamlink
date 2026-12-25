#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_render_policy.h"

static uint8_t ram[0x20000];
static SomRenderPolicy policy;
static void actor(unsigned slot,unsigned hp){
    uint8_t *a=ram+0xE000u+0x200u*slot;a[0]=1;
    a[0x182]=(uint8_t)hp;a[0x183]=(uint8_t)(hp>>8);
}
static void update(int menu,int creator,unsigned previous){
    som_render_policy_update(&policy,ram,1,1,menu,creator,0,previous);
}
int main(void){
    memset(ram,0,sizeof(ram));ram[0xE4]=1;ram[0xE6]=0x0F;ram[0xDC]=130;
    actor(0,50);update(0,0,130);
    assert(policy.context==SOM_RENDER_EXPLORATION);
    assert(som_render_policy_allows(&policy,SOM_RV_CHARACTER|SOM_RV_WORLD));
    ram[0xE600]=1;ram[0xE782]=8;ram[0xE783]=0;update(0,0,130);
    assert(policy.context==SOM_RENDER_COMBAT&&som_render_policy_allows(&policy,SOM_RV_PROJECTILES));
    ram[0xD0]=0x80;update(0,0,130);
    assert(policy.context==SOM_RENDER_DIALOGUE&&!som_render_policy_allows(&policy,SOM_RV_PROJECTILES));
    ram[0xD0]=1;update(0,0,130);
    assert(policy.context==SOM_RENDER_CUTSCENE&&!policy.visible);
    ram[0xD0]=0;ram[0x1801]=0x80;ram[0x1812]=2;update(0,0,130);
    assert(policy.context==SOM_RENDER_COMBAT&&
           som_render_policy_allows(&policy,SOM_RV_COMBAT_UI)); /* leftovers of the opening: no menu is up */
    ram[0x1812]=0;ram[0x7D]=1;update(0,0,130);
    assert(policy.context==SOM_RENDER_NATIVE_MENU&&
           !som_render_policy_allows(&policy,SOM_RV_WORLD)); /* inventory/equipment/magic */
    ram[0x1801]=0;ram[0x1812]=2;update(0,0,130);
    assert(policy.context==SOM_RENDER_NATIVE_MENU);
    ram[0x1812]=0;
    ram[0xD0]=0;ram[0x7D]=1;update(0,0,130);
    assert(policy.context==SOM_RENDER_RING&&som_render_policy_allows(&policy,SOM_RV_HAIR_ARMOUR));
    assert(!som_render_policy_allows(&policy,SOM_RV_SUMMONS));
    ram[0x7D]=0;update(0,0,131);
    assert(policy.context==SOM_RENDER_TRANSITION&&!policy.visible);
    ram[0xDC]=131;ram[0x29]=7;update(0,0,131);
    assert(policy.context==SOM_RENDER_TRANSITION);
    ram[0x29]=0;ram[0xE182]=0;ram[0xE183]=0;update(0,0,131);
    assert(policy.context==SOM_RENDER_GAME_OVER&&!policy.visible);
    update(1,0,131);
    assert(policy.context==SOM_RENDER_CUSTOM_MENU&&
           som_render_policy_allows(&policy,SOM_RV_MENU_PREVIEW)&&
           !som_render_policy_allows(&policy,SOM_RV_WORLD));
    actor(1,1);update(0,0,131);
    assert(policy.party_alive); /* P2/P3 keep the shared policy alive too. */
    assert(som_render_policy_allows(&policy,SOM_RV_HAIR_ARMOUR));
    update(0,1,131);
    assert(policy.context==SOM_RENDER_CREATOR&&
           som_render_policy_allows(&policy,SOM_RV_MENU_PREVIEW));
    som_render_policy_update(&policy,ram,0,0,0,0,0,131);
    assert(policy.context==SOM_RENDER_TITLE); /* invalid runtime never leaks sprites */
    som_render_policy_update(&policy,ram,1,1,0,0,1,131);
    assert(policy.context==SOM_RENDER_ALTERNATE&&som_render_policy_allows(&policy,SOM_RV_WORLD));
    puts("SOM render policy: contexts and visibility gates passed");
    {   /* a prompt value for one frame, without an event, is the text engine passing through */
        SomRenderSettle t;memset(&t,0,sizeof(t));SomRenderPolicy q;memset(&q,0,sizeof(q));
        q.valid=1;q.map=52;q.context=SOM_RENDER_COMBAT;q.visible=SOM_RV_GAMEPLAY;som_render_policy_settle(&q,&t);
        SomRenderPolicy d=q;d.context=SOM_RENDER_DIALOGUE;d.visible=0;
        SomRenderPolicy x=d;som_render_policy_settle(&x,&t);assert(x.context==SOM_RENDER_COMBAT);
        x=q;som_render_policy_settle(&x,&t);
        x=d;som_render_policy_settle(&x,&t);x=d;som_render_policy_settle(&x,&t);assert(x.visible==SOM_RV_GAMEPLAY);
        x=d;som_render_policy_settle(&x,&t);assert(x.context==SOM_RENDER_DIALOGUE);     /* it stays: believed */
        x=q;som_render_policy_settle(&x,&t);x=d;x.event=1;som_render_policy_settle(&x,&t);assert(x.context==SOM_RENDER_DIALOGUE);   /* an event: at once */
    }
    return 0;
}
