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
int main(void){
    build();
    const SomEcoEncounter *e=som_eco_for_map(23);
    assert(e&&som_eco_general_species(e)==0x0E&&som_eco_member_species(e,0x03)&&!som_eco_member_species(e,0x04));
    assert(som_eco_record(rom,ROM_SIZE,23,24)&&!som_eco_record(rom,ROM_SIZE,23,25));
    assert(som_eco_combat_map(rom,ROM_SIZE,23)&&som_eco_matches(rom,ROM_SIZE,e));
    /* every member a verified fighter; the passive Kid Goblin never is */
    for(unsigned i=0;i<e->members;i++)assert(som_eco_species_caps(e->m[i].to_kind)&SOM_SPC_FIGHTS);
    assert(!(som_eco_species_caps(0x06)&SOM_SPC_FIGHTS)&&(som_eco_species_caps(0x00)&SOM_SPC_BITE_GAUGE));
    unsigned skipped=9;uint8_t live[SOM_ECO_ENCOUNTERS];
    static uint8_t before[ROM_SIZE];memcpy(before,rom,ROM_SIZE);
    /* only map 23 exists in this ROM: the others are skipped */
    assert(som_eco_apply(rom,ROM_SIZE,&skipped,live)==1&&skipped==SOM_ECO_ENCOUNTERS-1u&&live[0]==1u);
    for(unsigned i=1;i<SOM_ECO_ENCOUNTERS;i++)assert(!live[i]);
    const uint8_t *g=rom+som_eco_record(rom,ROM_SIZE,23,8);
    assert(g[2]==65&&g[3]==88&&g[5]==0x0E&&g[0]==0&&g[1]==0x0F&&g[4]==0x40&&g[6]==1&&g[7]==0xC0);
    unsigned changed=0;for(size_t i=0;i<ROM_SIZE;i++)changed+=rom[i]!=before[i];
    assert(changed==12);                           /* x, y and kind of four records */
    /* applied twice: the records no longer match, nothing changes */
    memcpy(before,rom,ROM_SIZE);
    assert(som_eco_apply(rom,ROM_SIZE,&skipped,live)==0&&skipped==SOM_ECO_ENCOUNTERS&&!live[0]&&!memcmp(before,rom,ROM_SIZE));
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
    for(unsigned i=0;i<SOM_ECO_ENCOUNTERS;i++){
        const SomEcoEncounter *x=&som_eco_encounters[i];unsigned generals=0;
        assert(som_eco_by_id(x->id)==x&&x->members<=SOM_ECO_MEMBERS&&x->props<=SOM_ECO_PROPS);
        for(unsigned k=0;k<x->members;k++){
            assert(som_eco_species_caps(x->m[k].to_kind)&SOM_SPC_FIGHTS);
            generals+=x->m[k].role==SOM_ROLE_GENERAL;
            for(unsigned j=0;j<SOM_ECO_ENCOUNTERS;j++)for(unsigned q=0;q<som_eco_encounters[j].members;q++)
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
        uint8_t none[SOM_ECO_ENCOUNTERS];memset(none,0,sizeof(none));
        assert(!som_eco_member_of(23,8,none,NULL));                   /* not applied: not a member */
        const SomEcoEncounter *w=som_eco_by_id(0xEC031001u);
        assert(w&&som_eco_member_of(31,6,NULL,NULL)&&som_eco_general_record(w)==2&&!som_eco_next_for_map(31,w));
    }
    /* the real ROM, when given: every encounter matches it */
    const char *path=getenv("SOM_ROM");
    FILE *f=path?fopen(path,"rb"):NULL;
    if(f){
        static uint8_t real[0x400000];
        const size_t n=fread(real,1,sizeof(real),f);fclose(f);
        assert(n==sizeof(real));
        assert(som_eco_apply(real,n,&skipped,live)==SOM_ECO_ENCOUNTERS&&skipped==0);
        puts("som ecology: real ROM: every encounter applied");
    }
    puts("som ecology: ok");
    return 0;
}
