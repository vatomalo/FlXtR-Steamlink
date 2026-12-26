/* The pause menu's ITEMS page (src/som_item_menu.h). Real ROM: pause_*.txt. */
#include <assert.h>
enum { RETRO_DEVICE_ID_JOYPAD_B=0,RETRO_DEVICE_ID_JOYPAD_UP=4,RETRO_DEVICE_ID_JOYPAD_DOWN=5,RETRO_DEVICE_ID_JOYPAD_LEFT=6,RETRO_DEVICE_ID_JOYPAD_RIGHT=7,RETRO_DEVICE_ID_JOYPAD_A=8,RETRO_DEVICE_ID_JOYPAD_X=9 };
#include "../src/som_item_menu.h"
#define P(n) (uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_##n)
static const char *name(unsigned id){static char n[24];snprintf(n,sizeof(n),"Item with a long name%02u",id%100u);return n;}
int main(void){
    uint8_t bag[12];memset(bag,0xFF,12);
    SomItemMenu m={1,0,0,""};SomItemHero h[3]={{1,60,292,0,0},{0},{1,999,999,99,99}};char out[33];
    assert(!som_item_rows(bag)&&som_item_press(&m,P(B),0)==SOM_ITEM_NONE&&som_item_press(&m,P(DOWN),0)==SOM_ITEM_NONE&&!m.row);
    bag[0]=0xE4;bag[1]=0x26;bag[2]=0x20;
    assert(som_item_rows(bag)==3u&&som_item_kind(bag[0])==4u&&som_item_many(bag[0])==7u&&som_item_many(bag[1])==1u&&!som_item_many(0xFF));
    assert(!som_item_allowed(SOM_IT_ROPE,0x80)&&som_item_allowed(SOM_IT_ROPE,0x40)&&!som_item_allowed(SOM_IT_DRUM,0x40)&&som_item_allowed(SOM_IT_DRUM,0x80)&&som_item_allowed(0,0));
    assert(som_item_press(&m,P(UP),3)==SOM_ITEM_NONE&&m.row==2u&&som_item_press(&m,P(DOWN),3)==SOM_ITEM_NONE&&!m.row);
    assert(som_item_press(&m,P(B),3)==SOM_ITEM_USE&&som_item_press(&m,P(X),3)==SOM_ITEM_NONE&&m.who==1u&&!som_item_press(&m,P(LEFT),3)&&!m.who);
    m.row=2;assert(som_item_press(&m,P(B),1)==SOM_ITEM_USE&&!m.row);          /* the last one went: never past the end */
    for(unsigned v=0;v<4096u;v++){                                            /* whatever is in memory: the lines fit */
        for(unsigned i=0;i<11u;i++)bag[i]=(uint8_t)(v*37u+i*(v|1u)*13u);
        m.row=(uint8_t)(v%14u);m.who=(uint8_t)(v%3u);
        for(unsigned l=0;l<SOM_ITEM_LINES;l++)assert(som_item_line(&m,bag,(uint8_t)v,h,name,l,out)&&strlen(out)<=32u);
    }
    assert(!som_item_line(&m,bag,0,h,name,SOM_ITEM_LINES,out));
    assert(som_item_press(&m,P(A),3)==SOM_ITEM_CLOSED&&!m.open);
    puts("PASS: the items page");return 0;
}
