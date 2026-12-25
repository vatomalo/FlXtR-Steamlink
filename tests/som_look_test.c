/* The appearance component: text form, migration, palettes, packs, mirroring. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_look_comp.h"
#include "../src/som_look_base.h"
static SomLookLibrary lib;
int main(void){
    char text[8192];SomAppearance a,b,p[3],q[3];
    som_appearance_init(&a);
    assert(som_appearance_native(&a)&&!som_appearance_layered(&a));
    a.skin=2;a.hair_colour=3;a.outfit=SOM_OUTFIT_NO_HEADGEAR;a.build=1;som_look_id_set(a.hair,"head.b1");
    a.colour[SOM_LC_EYES]=(SomLookColour){1,1,2,3};
    som_look_id_set(a.item[SOM_LS_EAR].id,"ear.hoop");a.item[SOM_LS_EAR].side=SOM_SIDE_RIGHT;a.item[SOM_LS_EAR].colour=(SomLookColour){1,9,8,7};
    som_look_id_set(a.item[SOM_LS_NECK].id,"some.pack-that-is-gone");
    assert(som_appearance_format(&a,text,sizeof(text))&&som_appearance_parse(text,&b,NULL));
    assert(!memcmp(&a,&b,sizeof(a))&&som_appearance_hash(&a)==som_appearance_hash(&b));
    /* a missing pack's id survives saving; a cut or foreign text is refused */
    assert(!strcmp(b.item[SOM_LS_NECK].id,"some.pack-that-is-gone"));
    text[strlen(text)/2]=0;assert(!som_appearance_parse(text,&b,NULL));
    assert(!som_appearance_parse("",&b,NULL)&&!som_appearance_parse("hello\n",&b,NULL));
    for(size_t cap=0;cap<200u;cap++){char s[200];(void)som_appearance_format(&a,s,cap);}
    p[0]=a;som_appearance_init(&p[1]);p[2]=a;p[2].skin=4;
    assert(som_party_looks_format(p,text,sizeof(text))&&som_party_looks_parse(text,q)==7u&&!memcmp(p,q,sizeof(p)));
    text[strlen(text)-20]=0;assert(som_party_looks_parse(text,q)!=7u);
    /* a full look fits the space a save state gives it (4096) */
    for(unsigned w=0;w<3u;w++){for(unsigned i=0;i<SOM_LC_COUNT;i++)p[w].colour[i].set=1;
        for(unsigned i=0;i<SOM_LS_COUNT;i++){memset(p[w].item[i].id,'x',SOM_LOOK_ID-1u);p[w].item[i].id[SOM_LOOK_ID-1u]=0;p[w].item[i].colour.set=1;}}
    {const size_t n=som_party_looks_format(p,text,sizeof(text));printf("largest party text %zu bytes\n",n);assert(n&&n<4096u);}
    /* the older record's three bytes */
    som_appearance_from_look1(&b,(const uint8_t[3]){1,0,2});assert(b.skin==1&&!strcmp(b.hair,"native")&&b.hair_colour==2);
    som_appearance_from_look1(&b,(const uint8_t[3]){255,255,255});           /* damaged: still something valid */
    assert(som_look_id_ok(b.hair));
    /* ramps go dark to light */
    {uint8_t r[3][3];SomLookColour c={1,200,40,60};som_look_ramp(&c,r);
     assert(som_look_luma(r[0])<som_look_luma(r[1])&&som_look_luma(r[1])<som_look_luma(r[2]));}
    /* the built-in pack: complete, and mirrored only as declared */
    assert(som_look_pack_parse(&lib,som_look_base)==37u&&!lib.errors);
    for(unsigned i=0;i<lib.count;i++)for(unsigned who=0;who<3u;who++)for(unsigned v=0;v<4u;v++){
        const SomLookAsset *t=&lib.asset[i];int m0=0,m1=0,l0=0,l1=0;
        const SomLookView *left=som_look_view(t,who,v,0,&m0,&l0);
        assert(left||!l0||t->sided);
        if(t->sided){                                  /* worn right = the exact mirror from the exchanged profile */
            const SomLookView *right=som_look_view(t,who,v==2u?3u:v==3u?2u:v,1,&m1,&l1);
            assert(left==right&&m0!=m1);
        }
    }
    /* a one-sided pack never invents the other profile */
    {static SomLookLibrary one;int m=0,lack=0;
     som_look_pack_parse(&one,"som-look-pack 1 t\nasset t.one\nname ONE\nslot ornament\nview right crown 0 0\n|oo\n|oo\nend\n"
                              "asset t.two\nname TWO\nslot ornament\nmirror missing\nview right crown 0 0\n|oo\n|oo\nend\n");
     assert(one.count==2u&&one.asset[0].missing==(1u<<SOM_RIG_BACK|1u<<SOM_RIG_FRONT|1u<<SOM_RIG_LEFT));
     assert(!som_look_view(&one.asset[0],0,SOM_RIG_LEFT,0,&m,&lack)&&lack);
     /* a stand-in only where the author asked for one, and still reported */
     assert(som_look_view(&one.asset[1],0,SOM_RIG_LEFT,0,&m,&lack)&&m&&lack&&(one.asset[1].missing>>SOM_RIG_LEFT&1u));}
    /* a bad pack is refused line by line, never a crash */
    {static SomLookLibrary bad;
     som_look_pack_parse(&bad,"som-look-pack 1 x\nasset\nview nowhere x y z\n|zz\nasset UPPER!\nslot what\nend\nfix\nhead zz\n|oooo\nend\nend\n");
     assert(!bad.count&&bad.errors);
     static char junk[4096];uint32_t s=7;
     for(unsigned r=0;r<2000u;r++){static SomLookLibrary j;memset(&j,0,sizeof(j));
        const size_t n=strlen(som_look_base),at=som_look_rand(&s)%(n-3000u);
        memcpy(junk,"som-look-pack 1 j\n",18);memcpy(junk+18,som_look_base+at,3000);junk[3018]=0;
        for(unsigned k=0;k<12u;k++)junk[18u+som_look_rand(&s)%3000u]=(char)(32u+som_look_rand(&s)%95u);
        som_look_pack_parse(&j,junk);}}
    /* companions of the game's one-sided heads */
    som_appearance_init(&a);som_look_id_set(a.hair,"head.b1");
    assert(som_look_active(&lib,&a)&&som_look_worn(&lib,&a,SOM_LS_FRINGE).side==SOM_SIDE_RIGHT);
    puts("som_look_test ok");
    return 0;
}
