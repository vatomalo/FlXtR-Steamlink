/* Characters as data (src/som_character.h, som_char_json.h, som_npc_look.h):
 * the same person every time, a settlement of different people, uniforms that
 * leave the person alone, what is kept in a save, and JSON there and back. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_character.h"
#include "../src/som_char_json.h"
#include "../src/som_npc_look.h"
#include "../src/som_look_base.h"
#include "../src/som_character_base.h"
static SomLookLibrary lib;static SomCast cast;static SomPeople people,again;
static SomCharSpec villager(unsigned map,unsigned rec,unsigned kind){
    return (SomCharSpec){(((uint32_t)map<<14)|rec<<8|kind)+1u,0,SOM_PC_VILLAGER,(uint8_t)kind,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,0,0,(uint16_t)map,(uint16_t)rec,.6f,NULL};
}
static uint64_t looks(const SomCharacter *p,unsigned ctx){SomAppearance a;som_char_look(p,ctx,&a);return som_appearance_hash(&a);}
int main(void){
    assert(som_look_pack_parse(&lib,som_look_base)&&!lib.errors);
    assert(som_cast_parse(&cast,som_character_base)&&!cast.errors);
    assert(cast.bodies&&cast.jobs>=14u&&cast.factions>=8u&&cast.people>=3u&&cast.presets);
    /* the same every time; everything worn exists and fits the body */
    static SomCharacter a,b;
    for(unsigned k=0;k<cast.kinds;k++)for(unsigned rec=0;rec<32u;rec++){
        const SomCharSpec s=villager(131+k,rec,cast.kind[k].kind);
        som_char_resolve(&cast,&lib,s,NULL,&a);som_char_resolve(&cast,&lib,s,NULL,&b);
        assert(!memcmp(&a,&b,sizeof(a))&&a.seed&&a.body<cast.bodies&&a.job<cast.jobs&&a.id[0]);
        for(unsigned c=0;c<SOM_CT_COUNT;c++){
            SomAppearance l;som_char_look(&a,c,&l);
            for(unsigned i=0;i<SOM_LS_COUNT;i++)if(l.item[i].id[0]){
                assert(som_look_find(&lib,l.item[i].id)>=0);
                assert(cast.body[a.body].slots>>i&1u);
            }
        }
    }
    /* a settlement of one kind: nobody twice in a row, most of them unlike each other */
    unsigned alike=0;static uint64_t h[24];
    for(unsigned rec=0;rec<24u;rec++){som_char_resolve(&cast,&lib,villager(113,rec,0xC4),NULL,&a);h[rec]=looks(&a,SOM_CT_WORK);for(unsigned j=0;j<rec;j++)alike+=h[j]==h[rec];}
    assert(!alike);
    /* guards: one uniform, different people */
    const unsigned guard=som_cast_job(&cast,"guard");assert(guard<cast.jobs);
    unsigned same=0,faces=0;static SomCharacter g[12];
    for(unsigned i=0;i<12u;i++){SomCharSpec s=villager(505,i,0xC4);s.job=(uint8_t)guard;   /* a place of nobody we know */
        som_char_resolve(&cast,&lib,s,NULL,&g[i]);}
    for(unsigned i=1;i<12u;i++){
        same+=!memcmp(&g[i].dress[SOM_CT_WORK].colour[som_dress_channel_of(SOM_LC_UPPER)],&g[0].dress[SOM_CT_WORK].colour[som_dress_channel_of(SOM_LC_UPPER)],sizeof(SomLookColour));
        faces+=strcmp(g[i].look.hair,g[0].look.hair)||memcmp(&g[i].look.colour[SOM_LC_HAIR],&g[0].look.colour[SOM_LC_HAIR],sizeof(SomLookColour));
    }
    assert(same==11u&&faces>=9u);
    /* a general's rank shows, the general stays the same */
    SomCharSpec s={77u,0,SOM_PC_GENERAL,0x4E,SOM_CC_NONE,(uint8_t)som_cast_job(&cast,"soldier"),(uint8_t)som_cast_faction(&cast,"imperial"),SOM_CC_NONE,0,0,361,0,.9f,"FALK"};
    uint64_t was=0;unsigned changed=0;
    for(unsigned rank=0;rank<6u;rank++){s.rank=(uint8_t)rank;som_char_resolve(&cast,&lib,s,NULL,&a);assert(!strcmp(a.name,"FALK"));const uint64_t now=looks(&a,SOM_CT_COMBAT);changed+=rank&&now!=was;was=now;}
    assert(changed>=2u);
    /* authored: Tobin, whoever asks; a change is kept as the difference only */
    const SomCPerson *who=som_cast_person(&cast,villager(131,9,0xC4).key,SOM_PC_VILLAGER);
    assert(who&&!strcmp(who->id,"potos.blacksmith.01"));
    s=villager(131,9,0xC4);som_char_resolve(&cast,&lib,s,NULL,&a);assert(!strcmp(a.name,"Tobin"));
    som_people_reset(&people);b=a;
    assert(som_people_keep(&people,&cast,&lib,s,0,&b)&&!people.count);        /* nothing changed: nothing kept */
    snprintf(b.look.hair,sizeof(b.look.hair),"head.c0");b.look.colour[SOM_LC_HAIR]=som_cc_rgb(0x102030);b.outfit=SOM_CT_FORMAL+1u;
    snprintf(b.dress[SOM_CT_WORK].item[som_dress_slot_of(SOM_LS_BOOTS)].id,SOM_LOOK_ID,"%s","");
    assert(som_people_keep(&people,&cast,&lib,s,0,&b)&&people.count==1u&&people.n<400u);
    static SomCharacter c;som_char_resolve(&cast,&lib,s,som_people_lines(&people,s.key,s.cls),&c);
    for(unsigned x=0;x<SOM_CT_COUNT;x++)assert(looks(&b,x)==looks(&c,x));
    assert(som_char_wearing(&c,SOM_CT_WORK)==SOM_CT_FORMAL&&looks(&a,SOM_CT_WORK)!=looks(&c,SOM_CT_WORK));
    /* the save: whole, cut anywhere, spoiled, full */
    assert(som_people_read(&again,people.text)==1u&&again.n==people.n&&!memcmp(again.text,people.text,people.n));
    static char cut[SOM_PEOPLE_TEXT];
    for(size_t n=0;n<people.n;n++){memcpy(cut,people.text,n);cut[n]=0;assert(som_people_read(&again,cut)<=(n+1u>=people.n));}
    for(size_t n=0;n<people.n;n++)for(unsigned v=0;v<3u;v++){memcpy(cut,people.text,people.n+1u);cut[n]="\n~0"[v];som_people_read(&again,cut);som_char_resolve(&cast,&lib,s,som_people_lines(&again,s.key,s.cls),&c);assert(c.body<cast.bodies);}
    unsigned kept=0;
    for(unsigned i=0;i<2000u;i++){SomCharSpec z=villager(200u+i/40u,i%40u,0xC4);som_char_resolve(&cast,&lib,z,NULL,&c);snprintf(c.look.hair,SOM_LOOK_ID,"head.c3");c.look.colour[SOM_LC_HAIR]=som_cc_rgb(i+1u);
        if(!som_people_keep(&people,&cast,&lib,z,0,&c))break;
        kept++;}
    assert(kept>150u&&people.n<SOM_PEOPLE_TEXT&&som_people_find(&people,s.key,s.cls)&&som_people_read(&again,people.text)==people.count);
    som_people_drop(&people,s.key,s.cls);assert(!som_people_find(&people,s.key,s.cls)&&people.count==kept);
    /* JSON there and back, for everybody of a town, in every outfit */
    static char json[16384],lines[8192];static SomCJ j;
    for(unsigned rec=0;rec<40u;rec++){
        s=villager(131,rec,0xC4+rec%2u);som_char_resolve(&cast,&lib,s,NULL,&a);
        assert(som_cj_write(&cast,&a,json,sizeof(json))&&som_cj_read(&j,json));
        unsigned left=0;assert(som_cj_lines(&j,&lib,lines,sizeof(lines),&left)&&!left);
        s.key=0x700000u+rec;som_char_resolve(&cast,&lib,s,lines,&b);
        for(unsigned x=0;x<SOM_CT_COUNT;x++)if(looks(&a,x)!=looks(&b,x)){printf("rec %u outfit %s differs\n%s\n%s\n",rec,som_ct_names[x],json,lines);return 1;}
        if(rec<4u)for(size_t n=0;json[n];n++){char keep=json[n];json[n]=0;assert(!som_cj_read(&j,json)||n+2u>=strlen(json)+2u);json[n]=keep;}
    }
    assert(!som_cj_read(&j,"")&&!som_cj_read(&j,"[]")&&!som_cj_read(&j,"{\"a\":}")&&!som_cj_read(&j,"{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":{\"a\":1}}}}}}}}"));
    /* a dressed picture: paint only on the picture's own colours */
    static const char role[]="oshhccdddwsscco";
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];uint8_t pal[32]={0};
    for(unsigned i=1;i<16u;i++){const unsigned v=(i*2u)|(i*2u)<<5|(i*2u)<<10;pal[2u*i]=(uint8_t)v;pal[2u*i+1u]=(uint8_t)(v>>8);}
    for(int y=8;y<40;y++)for(int x=16;x<32;x++)img[y][x]=(uint8_t)(1+(x+y)%15);
    static SomNpcFrame f;SomNpcPerson p;memset(&p,0,sizeof(p));som_appearance_init(&p.look);p.hair=som_cc_rgb(0xC08A3C);
    assert(som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,role,SOM_RIG_FRONT,0,&p,&lib,&f)&&f.n);
    for(unsigned i=0;i<f.n;i++)assert(img[f.px[i].y][f.px[i].x]==f.px[i].native&&role[f.px[i].native-1u]=='h');
    memset(img,0,sizeof(img));assert(!som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,role,SOM_RIG_FRONT,0,&p,&lib,&f));
    printf("som_character_test ok: %u kept in a full save\n",kept);
    return 0;
}
