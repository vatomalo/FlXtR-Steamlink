/* Twin Arsenal graph (src/som_twin_arsenal.h). */
#include <stdio.h>
#include <string.h>
#include "../src/som_twin_arsenal.h"
static int failures;
#define CHECK(c) do{if(!(c)){fprintf(stderr,"FAIL %s:%d %s\n",__FILE__,__LINE__,#c);failures++;}}while(0)
static unsigned tech(unsigned from,unsigned ev,unsigned in,unsigned dir){
    const SomArsenalLink *l=som_arsenal_next(from,ev,in,dir);return l?l->technique:SOM_ATECH_NONE;
}
int main(void){
    /* A: rapier hit, Y -> axe cleave */
    CHECK(tech(1,SOM_AEV_HIT,SOM_AIN_Y,SOM_ADIR_NONE)==SOM_ATECH_NEEDLE_HAMMER);
    CHECK(som_arsenal_next(1,SOM_AEV_HIT,SOM_AIN_Y,SOM_ADIR_NONE)->weapon==2u);
    /* a rapier hit and B is the ordinary string (no link) */
    CHECK(tech(1,SOM_AEV_HIT,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_NONE);
    /* B: axe stagger -> thrust; plain axe hit -> quick follow-up */
    CHECK(tech(2,SOM_AEV_HIT|SOM_AEV_STAGGER,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_SHATTER_PIERCE);
    CHECK(tech(2,SOM_AEV_HIT,SOM_AIN_B,SOM_ADIR_TOWARD)==SOM_ATECH_FOLLOW);
    /* D before B: knockback wins */
    CHECK(tech(2,SOM_AEV_HIT|SOM_AEV_STAGGER|SOM_AEV_KNOCKBACK,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_PURSUIT);
    CHECK(som_arsenal_next(2,SOM_AEV_HIT|SOM_AEV_KNOCKBACK,SOM_AIN_B,SOM_ADIR_NONE)->pursue);
    /* E: away from the target wins over everything but a block */
    CHECK(tech(2,SOM_AEV_HIT|SOM_AEV_KNOCKBACK,SOM_AIN_B,SOM_ADIR_AWAY)==SOM_ATECH_FALLING_STEEL);
    /* F: a crowd */
    CHECK(tech(2,SOM_AEV_HIT|SOM_AEV_MULTI|SOM_AEV_STAGGER,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_IRON_NEEDLE);
    /* C: a block opens both answers from any weapon */
    CHECK(tech(1,SOM_AEV_GUARD,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_REVERSAL);
    CHECK(som_arsenal_next(1,SOM_AEV_GUARD,SOM_AIN_Y,SOM_ADIR_NONE)->weapon==2u);
    /* a miss opens nothing; the axe's miss commits, the rapier's does not */
    CHECK(tech(2,SOM_AEV_WHIFF,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_NONE);
    CHECK(tech(1,SOM_AEV_WHIFF,SOM_AIN_Y,SOM_ADIR_NONE)==SOM_ATECH_NONE);
    CHECK(som_arsenal_commits(2,SOM_AEV_WHIFF));
    CHECK(!som_arsenal_commits(1,SOM_AEV_WHIFF));
    CHECK(!som_arsenal_commits(2,SOM_AEV_HIT));
    /* Wave D: a parry's answers; the held guard's Reversal never answers a parry */
    CHECK(tech(1,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_NONE)==SOM_ATECH_RIPOSTE);
    CHECK(tech(2,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_TOWARD)==SOM_ATECH_SWORD_COUNTER);
    CHECK(tech(1,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_ANY)==SOM_ATECH_SWORD_COUNTER);   /* sideways */
    CHECK(tech(1,SOM_AEV_PARRY,SOM_AIN_Y,SOM_ADIR_NONE)==SOM_ATECH_AXE_REVERSAL);
    CHECK(som_arsenal_next(1,SOM_AEV_PARRY,SOM_AIN_Y,SOM_ADIR_AWAY)->weapon==2u);
    CHECK(som_arsenal_next(1,SOM_AEV_PARRY,SOM_AIN_B,SOM_ADIR_NONE)->weapon==1u);
    CHECK(tech(1,SOM_AEV_GUARD,SOM_AIN_B,SOM_ADIR_TOWARD)==SOM_ATECH_REVERSAL);
    /* footwork moves: the Fleche walks first and commits on a miss */
    CHECK(som_footwork_links[SOM_FW_FLECHE].level==1u&&som_footwork_links[SOM_FW_FLECHE].pursue&&som_footwork_links[SOM_FW_FLECHE].technique==SOM_ATECH_FLECHE);
    CHECK(som_arsenal_commits_after(1,SOM_AEV_WHIFF,SOM_ATECH_FLECHE));
    CHECK(!som_arsenal_commits_after(1,SOM_AEV_WHIFF,SOM_ATECH_STOP_THRUST));
    CHECK(!som_arsenal_commits_after(1,SOM_AEV_HIT,SOM_ATECH_FLECHE));
    /* Arsenal Mastery: rapier, rapier, axe, axe, rapier; only the opener walks */
    CHECK(SOM_MASTERY_STEPS==5u);
    CHECK(som_mastery_links[0].pursue&&!som_mastery_links[1].pursue&&!som_mastery_links[4].pursue);
    CHECK(som_mastery_links[0].weapon==1u&&som_mastery_links[2].weapon==2u&&som_mastery_links[3].weapon==2u&&
          som_mastery_links[4].weapon==1u);
    for(size_t i=0;i<SOM_MASTERY_STEPS;i++)CHECK(som_mastery_links[i].level<=2u);   /* no 2-second level 4 */
    /* the HUD hint */
    unsigned in=9;
    CHECK(!strcmp(som_arsenal_hint(1,SOM_AEV_HIT,&in),"Needle and Hammer")&&in==SOM_AIN_Y);
    CHECK(!strcmp(som_arsenal_hint(2,SOM_AEV_HIT|SOM_AEV_STAGGER,&in),"Shatter and Pierce")&&in==SOM_AIN_B);
    CHECK(!*som_arsenal_hint(2,SOM_AEV_WHIFF,&in));
    CHECK(!strcmp(som_arsenal_hint(2,SOM_AEV_PARRY,&in),"Riposte")&&in==SOM_AIN_B);
    /* every link plays a sword or an axe move with a name */
    for(size_t i=0;i<SOM_ARSENAL_LINKS;i++){
        CHECK(som_arsenal_links[i].weapon==1u||som_arsenal_links[i].weapon==2u);
        CHECK(som_arsenal_links[i].name&&*som_arsenal_links[i].name);
    }
    if(!failures)puts("som_twin_arsenal: ok");
    return failures!=0;
}
