/* The appearance component: text form, migration, palettes, packs, mirroring. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_look_comp.h"
#include "../src/som_look_heads.h"
#include "../src/som_look_base.h"
#include "../src/som_wardrobe.h"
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
    /* the body: build and own proportions together, inside what a picture can take, and back from the text */
    {SomAppearance s;int8_t v[SOM_SH_COUNT];som_appearance_init(&s);assert(!som_appearance_shape(&s,v));
     s.build=SOM_BUILD_GIANT;s.shape[SOM_SH_SHOULDERS]=2;s.shape[SOM_SH_NECK]=-1;assert(som_appearance_shape(&s,v)&&v[SOM_SH_SHOULDERS]==2&&v[SOM_SH_NECK]==-1);
     assert(som_appearance_format(&s,text,sizeof(text))&&som_appearance_parse(text,&b,NULL)&&!memcmp(&s,&b,sizeof(s)));
     s.build=250u;(void)som_appearance_shape(&s,v);}
    /* the longest wardrobe fits with the longest looks, comes back whole, and an older reader still finds the looks */
    {static char all[24576];static SomWardrobe w[3],v[3];SomAppearance full;som_appearance_init(&full);
     strcpy(full.hair,"abcdefghijklmnopqrstuvw");
     for(unsigned i=0;i<SOM_LC_COUNT;i++)full.colour[i]=(SomLookColour){1,255,254,253};
     for(unsigned i=0;i<SOM_LS_COUNT;i++){strcpy(full.item[i].id,"abcdefghijklmnopqrstuvw");full.item[i].side=SOM_SIDE_RIGHT;full.item[i].colour=(SomLookColour){1,1,2,3};}
     for(unsigned i=0;i<3u;i++){p[i]=full;for(unsigned o=1;o<SOM_WD_COUNT;o++){som_dress_take(&full,&w[i].d[o]);w[i].d[o].outfit=(uint8_t)(o%3u);}}
     const size_t n=som_party_looks_format(p,all,sizeof(all)),m=som_wardrobe_format(w,all,sizeof(all),n);
     printf("longest looks and outfits %zu bytes\n",m);assert(n&&m>n&&m<20480u);
     assert(som_wardrobe_parse(all,v)==3u*(SOM_WD_COUNT-1u)&&!memcmp(w,v,sizeof(w)));
     assert(som_party_looks_parse(all,q)==7u&&!memcmp(p,q,sizeof(p)));
     /* cut anywhere: whole outfits or none, never a mixture */
     for(size_t cut=n;cut<m;cut+=37u){static char part[24576];memcpy(part,all,cut);part[cut]=0;const unsigned got=som_wardrobe_parse(part,v);unsigned same=0;
        for(unsigned i=0;i<3u;i++)for(unsigned o=1;o<SOM_WD_COUNT;o++)if(v[i].d[o].set){same++;assert(!memcmp(&v[i].d[o],&w[i].d[o],sizeof(SomDress)));}
        assert(same==got);}
     assert(som_wardrobe_pick(&w[0],SOM_WD_COMBAT,SOM_WD_WILDS)==SOM_WD_COMBAT);w[0].d[SOM_WD_COMBAT].set=0;
     assert(som_wardrobe_pick(&w[0],SOM_WD_COMBAT,SOM_WD_WILDS)==SOM_WD_WILDS&&som_wardrobe_pick(&w[0],SOM_WD_COMBAT,0)==SOM_WD_ALWAYS);}
    /* the older record's three bytes */
    som_appearance_from_look1(&b,(const uint8_t[3]){1,0,2});assert(b.skin==1&&!strcmp(b.hair,"native")&&b.hair_colour==2);
    som_appearance_from_look1(&b,(const uint8_t[3]){255,255,255});           /* damaged: still something valid */
    assert(som_look_id_ok(b.hair));
    /* ramps go dark to light */
    {uint8_t r[3][3];SomLookColour c={1,200,40,60};som_look_ramp(&c,r);
     assert(som_look_luma(r[0])<som_look_luma(r[1])&&som_look_luma(r[1])<som_look_luma(r[2]));}
    /* the built-in pack: complete, and mirrored only as declared */
    assert(som_look_pack_parse(&lib,som_look_base)==185u&&!lib.errors);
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
    /* four views of a head: completed by hand, stand-ins named, and undone by a reload */
    {static uint8_t f[10+2*SOM_HEAD_ENTRY3];memcpy(f,"SOMHEAD3\2\0",10);
     for(unsigned i=0;i<2u;i++){uint8_t *e=f+10+i*SOM_HEAD_ENTRY3;e[0]=(uint8_t)(0x11+i);e[37]=8;e[38]=10;e[39]=10;e[40]=10;
        for(unsigned v=0;v<3u;v++){uint8_t *px=e+41+v*256u;for(int y=1;y<8;y++)for(int x=3;x<13;x++)px[y*16+x]=0x83;for(int y=8;y<15;y++)for(int x=4;x<12;x++)px[y*16+x]=7;}
        e[41+2*256+4*16+12]=0x84;}                      /* a light lock at the profile's edge */
     static SomHeadPack hp;static SomHeadRig rig[2];static SomLookLibrary hl;
     assert(som_heads_parse(&hp,f,sizeof(f)));
     som_look_pack_parse(&hl,"som-look-pack 1 h\nhead 11 onesided covers right\nhead 12 onesided\n"
                             "headview 12 left at 3 4\n|h_\nheadview 12 back from back flip\nheadview 12 left sideways\nheadview 12 left at 15 0\n|hh\n");
     assert(hl.heads==2u&&hl.headviews==2u&&hl.errors==2u&&hl.head[0].covers==2u);
     som_look_heads_apply(&hp,&hl,rig);
     assert(som_head_standins(som_head_entry(&hp,0))==1u<<SOM_RIG_RIGHT&&!som_head_standins(som_head_entry(&hp,1)));
     assert(som_head_role(som_head_entry(&hp,1),3,3,4)==2&&!som_head_role(som_head_entry(&hp,1),3,4,4));
     assert(som_head_role(som_head_entry(&hp,1),2,12,4)==4);          /* the right profile is untouched */
     assert(rig[0].valid&&rig[0].view[3].skull.x==5&&rig[0].view[2].skull.x==10);
     memset(&hl,0,sizeof(hl));som_look_heads_apply(&hp,&hl,rig);
     assert(som_head_role(som_head_entry(&hp,1),3,3,4)==4&&!som_head_standins(som_head_entry(&hp,0)));}
    /* an ear ring on the far ear does not move to the near one */
    {static SomLookLibrary e;static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];uint8_t pal16[32];memset(pal16,0x21,sizeof(pal16));
     som_look_pack_parse(&e,"som-look-pack 1 e\nasset t.ring\nname RING\nslot ear\nsided\nview front ear 0 0\n|ww\nview left ear 0 0\n|ww\n"
                            "view right ear 0 0\n|ww\nview back none\nend\n");
     assert(e.count==1u&&e.notes==1u);                /* and the pack's author is told */
     for(int y=8;y<20;y++)for(int x=16;x<32;x++)img[y][x]=y<15?3:7;
     img[17][28]=15;for(int y=20;y<32;y++)for(int x=17;x<31;x++)img[y][x]=11;
     static SomLookCache c;SomAppearance l;som_appearance_init(&l);som_look_id_set(l.item[SOM_LS_EAR].id,"t.ring");
     for(unsigned side=0;side<2u;side++){
        l.item[SOM_LS_EAR].side=(uint8_t)side;
        SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])img,NULL,pal16,&l,&e,0,SOM_RIG_RIGHT,0,0,255u,NULL};
        const SomLookFrame *fr=som_look_dress(&c,&in,0);assert(fr&&fr->rig.view==SOM_RIG_RIGHT);
        assert(side?fr->n>0:fr->n==0&&fr->hidden);}}
    /* which animation: the number and state, the script's frames, never a guess */
    assert(som_anim_family(0,1)==SOM_ANIM_WALK&&som_anim_family(0x20,1)==SOM_ANIM_ATTACK&&som_anim_family(0x80,4)==SOM_ANIM_TECHNIQUE);
    assert(som_anim_family(0x40,0x86)==SOM_ANIM_KNOCKDOWN&&som_anim_family(0,0x7F)==SOM_ANIM_UNKNOWN);
    {static uint8_t rom[0x120000];static SomAnimTrack t;uint8_t o[0x200]={0};
     for(unsigned a=0;a<SOM_ANIM_POSES*3u;a++){rom[0x110000+SOM_ART_POSES+2*a]=0x00;rom[0x110001+SOM_ART_POSES+2*a]=0x80;}
     rom[0x118000]=0xFF;                               /* every pose empty, but: */
     rom[0x110000+SOM_ART_POSES+0]=0x10;               /* standing at 8010: one step */
     rom[0x118010]=1;rom[0x118011]=5;rom[0x118012]=0xFF;
     rom[0x110000+SOM_ART_POSES+6]=0x20;               /* walking at 8020: two steps, then a jump to 8040 */
     rom[0x118020]=1;rom[0x118021]=7;rom[0x118022]=1;rom[0x118023]=8;rom[0x118024]=0xF1;rom[0x118025]=0x40;rom[0x118026]=0x80;
     rom[0x118040]=1;rom[0x118041]=9;rom[0x118042]=0xFF;
     o[0x17]=0x80;
     o[0x16]=0x12;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_IDLE&&t.exact==1);
     o[0x11]=1;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_IDLE&&t.kept==1);     /* the number is a tick ahead */
     o[0x16]=0x22;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_WALK);
     o[0x16]=0x42;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_WALK&&t.exact==3);  /* past the jump */
     o[0x11]=6;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_WALK&&t.kept==2);
     o[0x11]=7;assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_WALK&&t.found==1);     /* neither number: by the address */
     o[0x16]=0x90;for(unsigned i=1;i<3u;i++)assert(som_anim_track(&t,o,rom,sizeof(rom))==SOM_ANIM_UNKNOWN&&t.unknown==i);
     static uint8_t small[16];memset(&t,0,sizeof(t));(void)som_anim_track(&t,o,small,sizeof(small));}   /* a cut ROM: no crash */
    /* corrections for one move */
    {static SomLookLibrary m;som_look_pack_parse(&m,"som-look-pack 1 m\nfix t.a boy front * 1 0\nfix t.a boy front family:walk 2 0\nfix t.a boy front family:nothing 3 0\n");
     assert(m.fixes==2u&&m.family_fixes==1u&&m.errors==1u);
     assert(som_look_fix_find(&m,"t.a",0,1,SOM_ANIM_WALK,1)->dx==2&&som_look_fix_find(&m,"t.a",0,1,SOM_ANIM_IDLE,1)->dx==1&&
            som_look_fix_find(&m,"t.a",0,1,SOM_ANIM_UNKNOWN,1)->dx==1);
     char line[160];assert(som_look_fix_format(&m.fix[1],line,sizeof(line))&&strstr(line,"family:walk"));}
    puts("som_look_test ok");
    return 0;
}
