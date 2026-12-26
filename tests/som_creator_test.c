#include <assert.h>
#include <string.h>
#include <ctype.h>
#include "../src/som_creator.h"
#include "../src/som_look_base.h"

#define BIT(k) (1u<<RETRO_DEVICE_ID_JOYPAD_##k)
static SomLookLibrary lib;
static SomAppearance applied;
static SomHeadPack hp;
static int send(SomCreator *m,int slot,unsigned b,const SomCreatorPointer *p){
    return som_creator_input(m,slot,(uint16_t)b,p,&applied,0,&lib,&hp);
}
static int tap(SomCreator *m,unsigned b){const int r=send(m,0,b,NULL);send(m,m->active?0:-1,0,NULL);return r;}
static void page(SomCreator *m,unsigned p){for(unsigned i=0;m->page!=p;i++){assert(i<SOM_CP_COUNT);tap(m,BIT(R));}}
static void row(SomCreator *m,unsigned kind,unsigned arg){
    SomCreatorRow r[SOM_CREATOR_ROWS];const unsigned n=som_creator_rows(m,&lib,r);
    for(unsigned i=0;i<n;i++)if(r[i].kind==kind&&r[i].arg==arg){while(m->row!=i)tap(m,BIT(DOWN));return;}
    assert(!"row");
}
/* Hair that falls apart is not offered, lots draw only real hairstyles, and who wears an old one keeps it. */
static void hair_offered(void){
    static uint8_t raw[10u+4u*SOM_HEAD_ENTRY];memcpy(raw,"SOMHEAD4",8);raw[8]=4;
    const uint8_t kinds[4]={0x81,0x9A,0xB7,0xC6};                         /* hair, horns, a helmet, hair */
    for(unsigned i=0;i<4u;i++)raw[10u+i*SOM_HEAD_ENTRY]=kinds[i];
    SomHeadPack four;memset(&four,0,sizeof(four));assert(som_heads_parse(&four,raw,sizeof(raw))&&four.count==4u);
    static SomCreator m;memset(&m,0,sizeof(m));som_appearance_init(&m.look);m.heads=4;m.seed=5;
    unsigned seen=0,helmet=0;
    for(unsigned i=0;i<SOM_OWN_STYLES+3u;i++){
        som_creator_step(&m,(SomCreatorRow){SOM_CR_HAIR,0},1,NULL,&four);
        assert(strcmp(m.look.hair,"head.9a"));seen+=!strncmp(m.look.hair,"head.",5);helmet+=!strcmp(m.look.hair,"head.b7");
    }
    assert(seen==3u&&helmet==1u&&!strcmp(m.look.hair,"native"));
    for(unsigned i=0;i<300u;i++){som_creator_random_page(&m,SOM_CP_HAIR,NULL,&four);assert(strcmp(m.look.hair,"head.9a")&&strcmp(m.look.hair,"head.b7"));}
    som_look_id_set(m.look.hair,"head.9a");assert(som_creator_hair_at(&m.look,&four)==SOM_OWN_STYLES+1u);
    som_creator_step(&m,(SomCreatorRow){SOM_CR_HAIR,0},1,NULL,&four);assert(!strcmp(m.look.hair,"head.b7"));
    som_heads_free(&four);
}
int main(void){
    hair_offered();
    static uint8_t ram[0x20000];
    assert(som_creator_slot(ram)==-1);
    ram[0xA156]=ram[0xA20F]=3;
    assert(som_creator_slot(ram)==0);
    assert(som_look_pack_parse(&lib,som_look_base)&&!lib.errors);
    som_appearance_init(&applied);
    /* opens by itself, cancel keeps nothing, X opens again, accept confirms once */
    {SomCreator m={0};
     assert(send(&m,0,BIT(B),NULL)==SOM_CREATOR_CAPTURE&&m.active);
     assert(send(&m,0,BIT(B),NULL)==SOM_CREATOR_CAPTURE&&m.active);          /* still held: not an accept */
     send(&m,0,0,NULL);send(&m,0,BIT(RIGHT),NULL);assert(m.look.skin==1);send(&m,0,0,NULL);
     assert(send(&m,0,BIT(A),NULL)==SOM_CREATOR_CAPTURE&&!m.active);
     assert(send(&m,0,BIT(A),NULL)==SOM_CREATOR_CAPTURE&&send(&m,0,0,NULL)==SOM_CREATOR_CAPTURE);
     assert(send(&m,0,BIT(B),NULL)==SOM_CREATOR_PASS);send(&m,0,0,NULL);
     assert(send(&m,0,BIT(X),NULL)==SOM_CREATOR_CAPTURE&&m.active&&m.look.skin==0);
     send(&m,0,0,NULL);assert(send(&m,0,BIT(B),NULL)==SOM_CREATOR_CONFIRM&&!m.active);
     assert(send(&m,0,BIT(B),NULL)==SOM_CREATOR_CAPTURE);
     assert(send(&m,-1,0,NULL)==SOM_CREATOR_PASS);}
    /* hair: wraps, and the colour row below it */
    {SomCreator m={0};send(&m,0,0,NULL);page(&m,SOM_CP_HAIR);row(&m,SOM_CR_HAIR,0);
     tap(&m,BIT(LEFT));assert(!strcmp(m.look.hair,"own.spiky"));
     tap(&m,BIT(RIGHT));assert(!strcmp(m.look.hair,"native"));
     row(&m,SOM_CR_HAIRCOL,0);tap(&m,BIT(RIGHT));assert(m.look.hair_colour==1);}
    /* every row of every page is reachable, steps both ways, and undo comes back to the start */
    {SomCreator m={0};send(&m,0,0,NULL);m.anims=10;
     for(unsigned p=0;p<SOM_CP_COUNT;p++){
        if(!som_creator_page_on(&m,p))continue;                 /* people's pages: not for a hero */
        page(&m,p);
        SomCreatorRow r[SOM_CREATOR_ROWS];const unsigned n=som_creator_rows(&m,&lib,r);
        assert(n&&n<SOM_CREATOR_ROWS);
        for(unsigned i=0;i<n;i++){
            tap(&m,BIT(RIGHT));
            if(m.editing)tap(&m,BIT(B));
            tap(&m,BIT(DOWN));assert(m.active);
        }
     }
     for(unsigned i=0;i<200u;i++)tap(&m,BIT(L2));
     som_creator_reset_page(&m,SOM_CP_BODY);}
    /* somebody of the world: their page and clothes, no hero's name or class; only what the body has */
    {SomCreator m={0};m.people=1;send(&m,0,0,NULL);m.anims=10;m.person=1;m.slots=1u<<SOM_LS_TOP;m.channels=1u<<SOM_LC_UPPER;
     assert(som_creator_page_on(&m,SOM_CP_PERSON)&&som_creator_page_on(&m,SOM_CP_CLOTHES)&&!som_creator_page_on(&m,SOM_CP_IDENTITY));
     unsigned items=0;
     for(unsigned p=0;p<SOM_CP_COUNT;p++){
        if(!som_creator_page_on(&m,p))continue;
        m.page=(uint8_t)p;SomCreatorRow r[SOM_CREATOR_ROWS];const unsigned n=som_creator_rows(&m,&lib,r);
        for(unsigned i=0;i<n;i++){if(r[i].kind==SOM_CR_ITEM){assert(r[i].arg==SOM_LS_TOP);items++;}assert(r[i].kind!=SOM_CR_BUILD&&r[i].kind!=SOM_CR_SHAPE&&r[i].kind!=SOM_CR_HAIR);}
     }
     assert(items);}
    /* clothes are found in the game: no page offers any, and nothing here takes them off or puts them on */
    {SomCreator m={0};send(&m,0,0,NULL);m.anims=10;
     for(unsigned p=0;p<SOM_CP_COUNT;p++){
        if(!som_creator_page_on(&m,p))continue;
        m.page=(uint8_t)p;SomCreatorRow r[SOM_CREATOR_ROWS];const unsigned n=som_creator_rows(&m,&lib,r);
        for(unsigned i=0;i<n;i++){
            if(r[i].kind==SOM_CR_ITEM)assert(!som_gear_slot(r[i].arg));
            if(r[i].kind==SOM_CR_CHANNEL)assert(r[i].arg<SOM_LC_HEADWEAR||r[i].arg>SOM_LC_SLEEVES);
        }
     }
     som_look_id_set(m.look.item[SOM_LS_TOP].id,"top.fieldvest");som_look_id_set(m.look.item[SOM_LS_FACE].id,"face.fox");m.look.colour[SOM_LC_UPPER]=(SomLookColour){1,9,8,7};
     const SomAppearance was=m.look;
     for(unsigned t=0;t<40u;t++){som_creator_step(&m,(SomCreatorRow){SOM_CR_RANDOM_ALL,0},1,&lib,&hp);
        for(unsigned i=0;i<SOM_GEAR_SLOTS;i++)assert(!memcmp(&m.look.item[som_gear_slots[i]],&was.item[som_gear_slots[i]],sizeof(SomLookItem)));}
     som_creator_step(&m,(SomCreatorRow){SOM_CR_RESET_ALL,0},1,&lib,&hp);
     assert(!strcmp(m.look.item[SOM_LS_TOP].id,"top.fieldvest")&&!strcmp(m.look.item[SOM_LS_FACE].id,"face.fox")&&m.look.colour[SOM_LC_UPPER].set&&!m.look.build);}
    /* undo and redo */
    {SomCreator m={0};send(&m,0,0,NULL);
     tap(&m,BIT(RIGHT));tap(&m,BIT(RIGHT));assert(m.look.skin==2);
     tap(&m,BIT(L2));assert(m.look.skin==1);tap(&m,BIT(L2));assert(m.look.skin==0);
     tap(&m,BIT(R2));tap(&m,BIT(R2));assert(m.look.skin==2);}
    /* an item with sides, its colour through the sliders */
    {SomCreator m={0};send(&m,0,0,NULL);page(&m,SOM_CP_HAIR);row(&m,SOM_CR_ITEM,SOM_LS_FRINGE);
     tap(&m,BIT(RIGHT));assert(m.look.item[SOM_LS_FRINGE].id[0]);
     while(strcmp(m.look.item[SOM_LS_FRINGE].id,"fringe.veil"))tap(&m,BIT(RIGHT));
     row(&m,SOM_CR_SIDE,SOM_LS_FRINGE);tap(&m,BIT(RIGHT));assert(m.look.item[SOM_LS_FRINGE].side==SOM_SIDE_RIGHT);
     row(&m,SOM_CR_ITEMCOL,SOM_LS_FRINGE);tap(&m,BIT(Y));assert(m.editing==1);
     tap(&m,BIT(DOWN));tap(&m,BIT(DOWN));assert(m.slider==2);
     const int v=m.hsv[2];tap(&m,BIT(RIGHT));assert(m.hsv[2]>v||v==255);
     tap(&m,BIT(B));assert(!m.editing&&m.active&&m.look.item[SOM_LS_FRINGE].colour.set);}
    /* random fills only its own page; reset empties it; both can be undone */
    {SomCreator m={0};send(&m,0,0,NULL);page(&m,SOM_CP_EYES);tap(&m,BIT(SELECT));
     assert(m.look.colour[SOM_LC_EYES].set&&!m.look.skin&&!strcmp(m.look.hair,"native"));
     row(&m,SOM_CR_RESET,0);tap(&m,BIT(Y));assert(som_appearance_native(&m.look));
     tap(&m,BIT(L2));assert(m.look.colour[SOM_LC_EYES].set);}
    /* mouse and touch: a row's arrow, the page bar, a slider, accept */
    {SomCreator m={0};send(&m,0,0,NULL);
     SomCreatorPointer t={SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W-6,SOM_CREATOR_LIST_Y+4,1},up={0,0,0};
     send(&m,0,0,&t);assert(m.look.skin==1);send(&m,0,0,&t);assert(m.look.skin==1);send(&m,0,0,&up);   /* one tap, one step */
     t.x=SOM_CREATOR_LIST_X+70;send(&m,0,0,&t);assert(m.look.skin==0);send(&m,0,0,&up);
     t=(SomCreatorPointer){SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W-6,36,1};send(&m,0,0,&t);assert(m.page==SOM_CP_FACE);send(&m,0,0,&up);
     page(&m,SOM_CP_COLOURS);tap(&m,BIT(Y));assert(m.editing==1);
     t=(SomCreatorPointer){SOM_CREATOR_LIST_X+20+120,SOM_CREATOR_LIST_Y+3*SOM_CREATOR_ROW_H+2,1};send(&m,0,0,&t);assert(m.slider==2);
     send(&m,0,0,&t);assert(m.hsv[2]==255);send(&m,0,0,&up);
     t=(SomCreatorPointer){200,208,1};send(&m,0,0,&t);assert(!m.editing&&m.active);send(&m,0,0,&up);
     assert(send(&m,0,0,&t)==SOM_CREATOR_CONFIRM);}
    uint8_t palette[32]={0};
    som_creator_tint(palette,1,3);
    assert(!palette[10]&&!palette[11]&&palette[12]&&palette[14]);
    assert(!palette[8]&&!palette[16]&&!palette[30]);
    som_creator_tint(palette,0,3);
    assert(palette[10]&&palette[11]);
    /* a head pack: parse, roles, the hero's palette entry for each role */
    static uint8_t pk[10+2*SOM_HEAD_ENTRY3];
    memcpy(pk,"SOMHEAD3",8);pk[8]=2;
    uint8_t *e=pk+10;
    e[0]=0x9D;e[1]=10;e[4]=20;e[7]=30;e[10]=1;e[11]=200;e[12]=0;e[13]=0;
    e[41+256+5*16+5]=3;e[41+256+6*16+5]=6;e[41+256+7*16+5]=16;
    e[41+5*16+5]=6;e[41+2*256+5*16+5]=6;
    e[35]=0xFF;e[36]=0xFF;e[37]=7;e[38]=11;e[39]=0xFF;e[40]=0xFF;
    memset(&hp,0,sizeof(hp));
    assert(!som_heads_parse(&hp,pk,10));
    assert(som_heads_parse(&hp,pk,sizeof(pk))&&hp.count==2&&som_head_entry(&hp,0)[0]==0x9D&&!som_head_entry(&hp,2));
    assert(som_head_role(som_head_entry(&hp,0),1,5,5)==3&&som_head_role(som_head_entry(&hp,0),1,5,6)==6);
    {SomHeadRig rig;                                 /* no hairstyle marked: nothing to wear */
     assert(!som_head_rig_measure(som_head_entry(&hp,0),&rig)&&!rig.valid);}
    assert(som_head_hair(som_head_entry(&hp,0),2)[0]==30);
    {int x=0,y=0;
     assert(!som_head_eyes(som_head_entry(&hp,0),0,&x,&y));                     /* from behind: none */
     assert(som_head_eyes(som_head_entry(&hp,0),1,&x,&y)&&x==7&&y==11);
     x=y=0;assert(som_head_eyes(som_head_entry(&hp,0),2,&x,&y)&&x==7&&y==11);} /* side: the front's */
    /* a version 3 file is read as four views: the left one a mirror, and says so */
    {const uint8_t *h=som_head_entry(&hp,0);
     assert(som_head_role(h,2,5,5)==6&&som_head_role(h,3,10,5)==6&&!som_head_role(h,3,5,5));
     assert(h[SOM_HEAD_FROM+2]==SOM_HEAD_ROM&&h[SOM_HEAD_FROM+3]==SOM_HEAD_MIRROR&&!som_head_standins(h));
     /* a version 4 file: its own left profile is kept as it is */
     static uint8_t p4[10+SOM_HEAD_ENTRY];memcpy(p4,"SOMHEAD4\1\0",10);memcpy(p4+10,h,SOM_HEAD_ENTRY);
     p4[10+SOM_HEAD_PIXELS+3*256+5*16+2]=0x83;p4[10+SOM_HEAD_FROM+3]=SOM_HEAD_AUTHORED;
     SomHeadPack four;memset(&four,0,sizeof(four));assert(som_heads_parse(&four,p4,sizeof(p4))&&four.count==1);
     assert(som_head_role(som_head_entry(&four,0),3,2,5)==3&&!som_head_role(som_head_entry(&four,0),2,13,5));
     assert(!som_heads_parse(&four,p4,sizeof(p4)-1)&&!four.count);}
    uint8_t live[32]={0};
    live[2*13]=31;                                   /* entry 13: pure red */
    assert(som_head_index(e,0,6,live)==6&&som_head_index(e,1,5,live)==6&&som_head_index(e,2,7,live)==7);
    assert(som_head_index(e,1,3,live)==3&&som_head_index(e,0,15,live)==15&&som_head_index(e,0,0,live)==0);
    assert(som_head_index(e,0,16,live)==13);        /* the extra red: the nearest hero colour */
    som_heads_free(&hp);
    /* colour: hair entries 2-4 (and the sprite's 8), nothing else */
    uint8_t pal[32];memset(pal,0,sizeof(pal));
    som_hair_tint(pal,0,1);
    assert((pal[4]|pal[5])&&(pal[8]|pal[9])&&!pal[2]&&!pal[10]&&!pal[16]);
    som_hair_tint(pal,2,4);
    assert(pal[16]|pal[17]);
    memset(pal,0,sizeof(pal));som_hair_tint(pal,1,0);
    for(unsigned i=0;i<32u;i++)assert(!pal[i]);
}
