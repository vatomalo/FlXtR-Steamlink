#include <assert.h>
#include <stdio.h>
#include "../src/som_cleric.h"
static SomClericView party(void){
    SomClericView v={0};
    v.ally[1]=(SomClericAlly){1,30,100,100,0};v.ally[2]=(SomClericAlly){1,40,80,80,0};
    v.foe[0]=(SomClericFoe){1,60,0,0};
    v.hp=50;v.max=60;v.mp=20;v.max_mp=20;v.smite_ready=1;
    return v;
}
#define IS(v,w,t) do{const SomClericChoice c=som_cleric_choose(&v);assert(c.what==(w)&&c.target==(t));}while(0)
int main(void){
    SomClericView v=party();
    IS(v,CLERIC_SHIELD,2u);                            /* healthy: the frailest is shielded */
    v.ally[2].shielded=1;IS(v,CLERIC_SHIELD,1u);
    v.ally[1].shielded=1;IS(v,CLERIC_JUDGE,0u);
    v.foe[0].judged=1;IS(v,CLERIC_SMITE,0u);
    v.smite_ready=0;IS(v,CLERIC_NONE,0u);
    v.ally[1].hp=90;IS(v,CLERIC_HEAL,1u);              /* healing never waits for the light */
    v.ally[2].hp=20;IS(v,CLERIC_HEAL,2u);              /* the worst off, by share */
    v.ally[2].distance=CLERIC_ALLY_REACH+1;IS(v,CLERIC_HEAL,1u);
    v.ally[1].hp=0;v.ally[2].ok=0;v.smite_ready=1;IS(v,CLERIC_SMITE,0u);   /* the dead are not healed */

    v=party();v.ally[1].ok=v.ally[2].ok=0;             /* alone */
    IS(v,CLERIC_JUDGE,0u);
    v.foe[0].undead=1;IS(v,CLERIC_SMITE,0u);           /* undead need no mark */
    v.foe[0].distance=CLERIC_FOE_REACH+1;IS(v,CLERIC_SELF,0u);
    v.hp=v.max;IS(v,CLERIC_NONE,0u);

    v=party();v.foe[0].ok=0;v.hp=v.max;IS(v,CLERIC_NONE,0u);   /* no fight: no shield, no MP */

    v=party();v.companion=1;v.ally[1].hp=85;IS(v,CLERIC_SHIELD,2u);
    v.mp=10;IS(v,CLERIC_NONE,0u);                      /* half the MP is kept for healing */
    v.ally[1].hp=79;IS(v,CLERIC_HEAL,1u);

    assert(som_cleric_heal(20,24,100)==30&&som_cleric_heal(20,25,100)==20);
    assert(som_cleric_smite(40,0)==30&&som_cleric_smite(40,1)==60&&som_cleric_smite(1,0)==1);
    SomClericShield s={10,100};
    assert(som_cleric_shield_take(&s,5,4)==4&&s.left==6);
    assert(som_cleric_shield_take(&s,5,50)==6&&!som_cleric_shield_up(&s,5));
    assert(som_cleric_shield_take(&s,5,50)==0);
    s=(SomClericShield){10,100};
    assert(som_cleric_shield_take(&s,100,4)==0&&!s.left);      /* run out */
    puts("som_cleric: ok");
    return 0;
}
