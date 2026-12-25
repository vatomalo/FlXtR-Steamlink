/* Townsfolk as persons: always the same, not all alike, and only where the
 * picture has something to repaint (src/som_npc_look.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_npc_look.h"
#include "../src/som_look_base.h"
static SomLookLibrary lib;
int main(void){
    assert(som_look_pack_parse(&lib,som_look_base)&&!lib.errors);
    const unsigned kinds=sizeof(som_npc_kinds)/sizeof(som_npc_kinds[0]);
    for(unsigned i=0;i<kinds;i++){
        const SomNpcKind *k=&som_npc_kinds[i];
        assert(strlen(k->role)==15u&&strspn(k->role,"ohscdxw")==15u&&k->role[0]=='o'&&k->role[14]=='w');
        assert(sc_calling(k->kind)!=SC_NOBODY);           /* only people without a name of their own in the story */
        SomNpcPerson a,b;unsigned differ=0,worn=0;
        for(unsigned rec=0;rec<32u;rec++){
            const uint32_t id=sc_id(131,rec,k->kind);
            som_npc_person(id,k->kind,.6f,0,&lib,&a);som_npc_person(id,k->kind,.6f,0,&lib,&b);
            assert(!memcmp(&a,&b,sizeof(a)));              /* every visit */
            som_npc_person(sc_id(131,rec+1u,k->kind),k->kind,.6f,0,&lib,&b);differ+=memcmp(&a,&b,sizeof(a))!=0;
            for(unsigned s=0;s<SOM_LS_COUNT;s++)if(a.look.item[s].id[0]){worn++;assert(som_look_find(&lib,a.look.item[s].id)>=0);}
        }
        assert(sc_calling(k->kind)==SC_GUARD?!differ:differ>16u);   /* the watch is in uniform */
        assert(k->wear[0]||!worn);
    }
    /* a dressed picture: paint stays on the picture's own colours */
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];uint8_t pal[32]={0};
    for(unsigned c=1;c<16u;c++){const unsigned v=(c*2u)|(c*2u)<<5|(c*2u)<<10;pal[2u*c]=(uint8_t)v;pal[2u*c+1u]=(uint8_t)(v>>8);}
    for(int y=8;y<40;y++)for(int x=16;x<32;x++)img[y][x]=(uint8_t)(1+(x+y)%15);
    static SomNpcFrame f;SomNpcPerson p;
    som_npc_person(sc_id(131,3,0xC4),0xC4,.6f,0,&lib,&p);
    p.hair=som_npc_rgb(0xC08A3C);memset(&p.look,0,sizeof(p.look));som_appearance_init(&p.look);
    assert(som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,0xC4,SOM_RIG_FRONT,0,&p,&lib,&f)&&f.n);
    for(unsigned i=0;i<f.n;i++){
        assert(f.px[i].native&&img[f.px[i].y][f.px[i].x]==f.px[i].native);
        assert(strchr("hcd",som_npc_kinds[10].role[f.px[i].native-1u])!=NULL);
    }
    /* somebody else, or an empty picture: nothing */
    assert(!som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,0x40,SOM_RIG_FRONT,0,&p,&lib,&f)&&!f.n);
    memset(img,0,sizeof(img));assert(!som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,0xC4,SOM_RIG_FRONT,0,&p,&lib,&f));
    puts("som_npc_look_test ok");
    return 0;
}
