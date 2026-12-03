/* Wild Kingdom encounters: record matching, patching, refusals, names. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/som_ecology.h"

#define ROM_SIZE 0x100000u
static uint8_t rom[ROM_SIZE];
/* Map 23's header and 25 ordinary records as in the Turbo ROM, map 24 after. */
static void build(void){
    memset(rom,0,sizeof(rom));
    const unsigned h0=0x9390u,h1=h0+8u+25u*8u;
    rom[SOM_ECO_HEADER_TABLE+46]=(uint8_t)h0;rom[SOM_ECO_HEADER_TABLE+47]=(uint8_t)(h0>>8);
    rom[SOM_ECO_HEADER_TABLE+48]=(uint8_t)h1;rom[SOM_ECO_HEADER_TABLE+49]=(uint8_t)(h1>>8);
    uint8_t *h=rom+SOM_ECO_BANK+h0;
    const uint8_t head[8]={0xC1,0x99,0x81,0x04,0x80,0x04,0x00,0xFF};memcpy(h,head,8);
    static const uint8_t xy[25][3]={{63,89,4},{40,71,4},{39,72,4},{38,62,4},{50,79,4},{32,57,4},{79,55,4},
        {76,36,4},{66,87,2},{56,56,2},{64,62,2},{81,35,2},{57,30,2},{53,34,2},{47,42,2},{26,39,2},
        {61,81,1},{38,55,1},{25,62,1},{74,63,1},{36,38,1},{74,30,0},{48,76,0},{79,45,0},{19,36,0}};
    for(unsigned i=0;i<25;i++){
        uint8_t *r=h+8+8*i;
        r[0]=0;r[1]=0x0F;r[2]=xy[i][0];r[3]=xy[i][1];r[4]=0x40;r[5]=xy[i][2];r[6]=0x01;r[7]=0xC0;
    }
}
/* a test map: open everywhere except column x = 66 and the tile (60, 88) */
static int test_open(const void *ctx,unsigned tx,unsigned ty){(void)ctx;return tx!=66u&&!(tx==60u&&ty==88u);}
static int none_open(const void *ctx,unsigned tx,unsigned ty){(void)ctx;(void)tx;(void)ty;return 0;}
int main(void){
    build();
    const SomEcoEncounter *e=som_eco_for_map(23);
    assert(e&&som_eco_general_species(e)==0x0E&&som_eco_member_species(e,0x03)&&!som_eco_member_species(e,0x04));
    assert(som_eco_record(rom,ROM_SIZE,23,24)&&!som_eco_record(rom,ROM_SIZE,23,25));
    assert(som_eco_combat_map(rom,ROM_SIZE,23)&&som_eco_matches(rom,ROM_SIZE,e));
    /* every member a verified fighter; the passive Kid Goblin never is */
    for(unsigned i=0;i<e->members;i++)assert(som_eco_species_caps(e->m[i].to_kind)&SOM_SPC_FIGHTS);
    assert(!(som_eco_species_caps(0x06)&SOM_SPC_FIGHTS)&&(som_eco_species_caps(0x00)&SOM_SPC_BITE_GAUGE));
    unsigned skipped=9;uint8_t live[SOM_ECO_MAX];
    static uint8_t before[ROM_SIZE];memcpy(before,rom,ROM_SIZE);
    /* only map 23 exists in this ROM: the others are skipped */
    assert(som_eco_apply(rom,ROM_SIZE,&skipped,live)==1&&skipped==SOM_ECO_AUTHORED-1u&&live[0]==1u);
    for(unsigned i=1;i<SOM_ECO_AUTHORED;i++)assert(!live[i]);
    const uint8_t *g=rom+som_eco_record(rom,ROM_SIZE,23,8);
    assert(g[2]==65&&g[3]==88&&g[5]==0x0E&&g[0]==0&&g[1]==0x0F&&g[4]==0x40&&g[6]==1&&g[7]==0xC0);
    unsigned changed=0;for(size_t i=0;i<ROM_SIZE;i++)changed+=rom[i]!=before[i];
    assert(changed==12);                           /* x, y and kind of four records */
    /* applied twice: the records no longer match, nothing changes */
    memcpy(before,rom,ROM_SIZE);
    assert(som_eco_apply(rom,ROM_SIZE,&skipped,live)==0&&skipped==SOM_ECO_AUTHORED&&!live[0]&&!memcmp(before,rom,ROM_SIZE));
    /* another ROM (a record differs) or a non-combat map: skipped whole */
    build();rom[SOM_ECO_BANK+0x9390u+8u+8u*16u+6u]=0x02;
    assert(!som_eco_matches(rom,ROM_SIZE,e));
    build();rom[SOM_ECO_BANK+0x9390u+7u]=0x16;
    assert(!som_eco_matches(rom,ROM_SIZE,e));
    assert(!som_eco_matches(rom,0x80000u,e));     /* too small */
    /* names: deterministic, a successor always another name */
    char a[32],b[32],t[32];
    som_eco_general_name(SOM_FAC_GOBLIN,e->id,0,7,a,sizeof(a),t,sizeof(t));
    som_eco_general_name(SOM_FAC_GOBLIN,e->id,0,7,b,sizeof(b),NULL,0);assert(!strcmp(a,b)&&t[0]);
    for(unsigned gen=1;gen<8;gen++){som_eco_general_name(SOM_FAC_GOBLIN,e->id,gen,7,b,sizeof(b),NULL,0);assert(strcmp(a,b));}
    /* level hold */
    assert(som_eco_level_cap(e,5,0)==7&&som_eco_level_cap(e,5,1)==9);
    assert(som_eco_scale_down(300,11,9)==246&&som_eco_scale_down(160,7,7)==160&&som_eco_scale_down(1,11,1)==1);
    /* prop keys: distinct, never 0 */
    for(unsigned i=0;i<e->props;i++){assert(som_eco_prop_key(e,i));for(unsigned k=0;k<i;k++)assert(som_eco_prop_key(e,i)!=som_eco_prop_key(e,k));}
    /* the table: ids distinct, every member a verified fighter, exactly one
     * general, no record shared by two encounters of a map */
    for(unsigned i=0;i<som_eco_n();i++){
        const SomEcoEncounter *x=&som_eco_encounters[i];unsigned generals=0;
        assert(som_eco_by_id(x->id)==x&&x->members<=SOM_ECO_MEMBERS&&x->props<=SOM_ECO_PROPS);
        for(unsigned k=0;k<x->members;k++){
            assert(som_eco_species_caps(x->m[k].to_kind)&SOM_SPC_FIGHTS);
            generals+=x->m[k].role==SOM_ROLE_GENERAL;
            for(unsigned j=0;j<som_eco_n();j++)for(unsigned q=0;q<som_eco_encounters[j].members;q++)
                assert((j==i&&q==k)||som_eco_encounters[j].map!=x->map||som_eco_encounters[j].m[q].index!=x->m[k].index);
        }
        assert(generals==1&&som_eco_general_record(x)>=0);
        for(unsigned j=0;j<i;j++)assert(som_eco_encounters[j].id!=x->id);
    }
    assert(!(som_eco_species_caps(0x12)&SOM_SPC_FIGHTS));          /* Zombie never moved */
    /* record identity: +0x034 = 16 * record */
    {   static uint8_t ram[0x10000];
        uint8_t *a1=ram+0xE800u;                                  /* monster slot 1 */
        a1[0x34]=0x80;assert(som_eco_actor_record(ram,1)==-1);    /* cache 8 not active */
        ram[0xC880]=0x81;ram[0xC882]=0x00;ram[0xC883]=0x08;assert(som_eco_actor_record(ram,1)==8);
        assert(som_eco_actor_record(ram,0)==-1&&som_eco_actor_record(ram,3)==-1);
        ram[0xC883]=0x06;assert(som_eco_actor_record(ram,1)==-1);  /* cache 8 is slot 0's */
        ram[0xC883]=0x08;a1[0x34]=0x88;assert(som_eco_actor_record(ram,1)==-1);
        a1[0x34]=0x00;a1[0x35]=0x03;assert(som_eco_actor_record(ram,1)==-1);   /* past 48 records */
        /* changed in place by the game (a promoted Ma Goblin): +0x034 = 0,
         * cache 0 active but another actor's */
        a1[0x35]=0;ram[0xC800]=0x81;ram[0xC802]=0x00;ram[0xC803]=0x06;
        assert(som_eco_actor_record(ram,1)==-1&&som_eco_actor_record(ram,0)==0);
        const SomEcoEncounter *who=NULL;
        const SomEcoMember *m=som_eco_member_of(23,8,NULL,&who);
        assert(m&&who==e&&m->role==SOM_ROLE_GENERAL&&m->to_kind==0x0E);
        assert(!som_eco_member_of(23,5,NULL,NULL)&&!som_eco_member_of(24,8,NULL,NULL)&&!som_eco_member_of(23,-1,NULL,NULL));
        uint8_t none[SOM_ECO_MAX];memset(none,0,sizeof(none));
        assert(!som_eco_member_of(23,8,none,NULL));                   /* not applied: not a member */
        const SomEcoEncounter *w=som_eco_by_id(0xEC031001u);
        assert(w&&som_eco_member_of(31,6,NULL,NULL)&&som_eco_general_record(w)==2&&!som_eco_next_for_map(31,w));
    }
    /* stage B: a supply on its spot, moved off a wall, never onto a member
     * or another supply, refused when nothing is open */
    {   int32_t x=0,y=0,x2=0,y2=0;uint8_t taken[4]={0,0,0,0};
        /* the Candy (dx -30, dy 28) at tile (63, 92): open, no member there */
        assert(som_eco_place_prop(e,5,test_open,NULL,taken,0,&x,&y)==1&&x==65*16+8-30&&y==90*16+8+28);
        /* taken by an earlier supply: the next free tile */
        taken[0]=(uint8_t)(x>>4);taken[1]=(uint8_t)(y>>4);
        assert(som_eco_place_prop(e,5,test_open,NULL,taken,1,&x2,&y2)==2&&((x2>>4)!=(x>>4)||(y2>>4)!=(y>>4)));
        /* the lantern (dx -8, dy -26) falls on the general's spawn tile (65, 88): moved, not onto x 66 */
        assert(som_eco_place_prop(e,0,test_open,NULL,taken,0,&x,&y)==2);
        assert(!((x>>4)==65&&(y>>4)==88)&&(x>>4)!=66);
        assert(som_eco_place_prop(e,0,none_open,NULL,taken,0,&x,&y)==0);
    }
    /* loot: deterministic, one item below rank 3, two from it, keys distinct per generation */
    {   uint8_t a[2],b[2];
        assert(som_eco_loot(e,0,1,a)==1&&som_eco_loot(e,0,1,b)==1&&a[0]==b[0]&&a[0]<SOM_NATIVE_ITEMS);
        assert(som_eco_loot(e,0,3,a)==2&&a[1]<SOM_NATIVE_ITEMS);
        assert(som_eco_loot_key(e,0,0)!=som_eco_loot_key(e,1,0)&&som_eco_loot_key(e,0,0)!=som_eco_loot_key(e,0,1));
        assert((som_eco_loot_key(e,0,0)&1u)&&som_eco_loot_key(e,0,0)!=som_eco_prop_key(e,0));
    }
    /* camp kinds are playable now, with placeholder art */
    {   const unsigned k[4]={SOM_OBJ_KIND_TORCH,SOM_OBJ_KIND_CAMPFIRE,SOM_OBJ_KIND_FIREWOOD,SOM_OBJ_KIND_BAG};
        for(unsigned i=0;i<4;i++)assert(som_obj_kind_playable(k[i])&&som_obj_def(k[i])->art==SOM_ART_PLACEHOLDER);
        assert(som_obj_def(SOM_OBJ_KIND_TORCH)->light&&som_obj_def(SOM_OBJ_KIND_CAMPFIRE)->light&&
               (som_obj_def(SOM_OBJ_KIND_CAMPFIRE)->caps&SOM_OBJ_SOLID)&&(som_obj_def(SOM_OBJ_KIND_BAG)->caps&SOM_OBJ_CONTAINER));
        for(unsigned t=0;t<SOM_ECO_TEMPLATES;t++)for(unsigned i=0;i<som_eco_templates[t].props;i++)
            assert(som_obj_kind_playable(som_eco_templates[t].p[i].kind));
    }
    /* the compiler on the synthetic ROM: map 23 holds an authored camp
     * and there are no transitions, so nothing is generated */
    {   build();unsigned maps=9;
        assert(som_eco_compile(rom,ROM_SIZE,0,&maps)==0&&maps==0&&som_eco_n()==SOM_ECO_AUTHORED);
        assert(som_eco_map_refusal(rom,ROM_SIZE,23,NULL,NULL));    /* refused (fewer transitions, authored) */
        assert(som_eco_map_refusal(rom,ROM_SIZE,24,NULL,NULL));   /* no header */
    }
    /* the real ROM, when given: every encounter matches it; the compiler is
     * deterministic, respects its constraints, and a seed changes it */
    const char *path=getenv("SOM_ROM");
    FILE *f=path?fopen(path,"rb"):NULL;
    if(f){
        static uint8_t real[0x400000],copy[0x400000];
        const size_t n=fread(real,1,sizeof(real),f);fclose(f);
        assert(n==sizeof(real));
        memcpy(copy,real,n);
        som_eco_reset();
        assert(som_eco_apply(copy,n,&skipped,live)==SOM_ECO_AUTHORED&&skipped==0);
        unsigned maps=0;
        const unsigned made=som_eco_compile(real,n,0,&maps);
        assert(made>=20u&&maps>=10u&&som_eco_n()==SOM_ECO_AUTHORED+made);
        static SomEcoEncounter first[SOM_ECO_MAX];memcpy(first,som_eco_encounters,sizeof(first));
        assert(som_eco_compile(real,n,0,NULL)==made&&!memcmp(first,som_eco_encounters,sizeof(first)));
        for(unsigned i=SOM_ECO_AUTHORED;i<som_eco_n();i++){
            const SomEcoEncounter *x=&som_eco_encounters[i];
            unsigned ord=0,lv=0;
            assert(x->generated&&!som_eco_map_refusal(real,n,x->map,&ord,&lv)&&ord>=6u&&lv>=4u);
            assert(x->members>=3u&&x->members<=4u&&x->m[0].role==SOM_ROLE_GENERAL&&(x->id>>28)==0xDu);
            for(unsigned k=0;k<x->members;k++){
                assert(som_eco_species_caps(x->m[k].to_kind)&SOM_SPC_FIGHTS);
                assert(x->m[k].to_x==x->m[k].from_x&&x->m[k].to_y==x->m[k].from_y);    /* records keep their tiles */
                assert(!k||x->m[k].index>x->m[0].index);                               /* the general comes first */
                assert(abs(x->m[k].to_x-x->camp_tx)+abs(x->m[k].to_y-x->camp_ty)<=10);
            }
            for(unsigned j=0;j<SOM_ECO_AUTHORED;j++)assert(som_eco_encounters[j].map!=x->map);
        }
        /* no boss, scripted or tiny map ever gets one */
        for(unsigned i=SOM_ECO_AUTHORED;i<som_eco_n();i++){
            size_t at=0;const unsigned cnt=som_eco_records(real,n,som_eco_encounters[i].map,&at);
            for(unsigned k=0;k<cnt;k++){const uint8_t *r=real+at+8u*k;
                assert(!(r[5]>=0x57u&&r[5]<0x80u)&&!(r[5]<0x57u&&!som_eco_ordinary(r)));}
        }
        assert(som_eco_apply(real,n,&skipped,live)==som_eco_n()&&skipped==0);
        /* another seed: another layout (ids differ), same constraints */
        som_eco_compile(real,n,7,NULL);
        unsigned same=0;
        for(unsigned i=SOM_ECO_AUTHORED;i<som_eco_n();i++)
            for(unsigned j=SOM_ECO_AUTHORED;j<SOM_ECO_AUTHORED+made;j++)same+=som_eco_encounters[i].id==first[j].id;
        assert(same==0u&&som_eco_n()>SOM_ECO_AUTHORED);
        printf("som ecology: real ROM: %u generated on %u maps, every encounter applied\n",made,maps);
        som_eco_reset();
    }
    puts("som ecology: ok");
    return 0;
}
