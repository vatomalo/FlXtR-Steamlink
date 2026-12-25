/* Our own blue text box (src/som_text_box.h): the upload patch, and the box
 * followed from the text engine's fields as recorded on the Turbo ROM. */
#include <assert.h>
#include <stdio.h>
#include "../src/som_text_box.h"
static uint8_t r[0x20000],rom[0x140000];
static SomTextBox b;
static void at(uint8_t st,uint8_t kind,uint8_t t,uint8_t l,uint8_t bo,uint8_t ri,uint8_t tall,uint8_t wide){
    r[0xE4]=1;r[0xE6]=15;r[0xD0]=0x81;r[0x1D04]=0x21;r[0x1D05]=1;
    r[0xA170]=st;r[0xA162]=kind;r[0xA165]=t;r[0xA166]=l;r[0xA167]=bo;r[0xA168]=ri;r[0xA16B]=tall;r[0xA16C]=wide;
}
static void type(uint8_t st,uint8_t line,uint8_t row,uint8_t col,const char *t){
    r[0xA170]=st;r[0xA180]=line;r[0xA17C]=row;r[0xA17D]=col;memset(r+0xA1A4,0,33);
    for(unsigned i=0;t[i];i++)r[0xA1A4+i]=(uint8_t)(t[i]=='>'?0x5A:t[i]=='<'?0x5B:t[i]==' '?0x80:0x81+t[i]-'a');
    som_tb_update(&b,r);
}
static uint32_t px[2][512*448];
static unsigned covered(unsigned w,unsigned h){
    memset(px[0],0,sizeof(px[0]));memset(px[1],0xFF,sizeof(px[1]));
    for(int i=0;i<2;i++)som_tb_draw(&b,rom,sizeof(rom),(uint8_t*)px[i],w,h,w*4u,1);
    unsigned n=0;for(unsigned i=0;i<w*h;i++)n+=px[0][i]==px[1][i];
    return n;
}
int main(void){
    static const uint8_t code[9]={0xF0,0x42,0xA2,0x20,0x58,0xAD,0x11,0x1D,0x29},clear[5]={0xA9,0x40,0x1C,0x04,0x1D};
    assert(!som_tb_upload_state(rom,sizeof(rom))&&!som_tb_upload_set(rom,sizeof(rom),0));     /* another game: untouched */
    memcpy(rom+0x1C30,code,9);memcpy(rom+0x1C82,clear,5);
    assert(som_tb_upload_state(rom,sizeof(rom))==1&&som_tb_upload_state(rom,0x2000)==0);
    assert(som_tb_upload_set(rom,sizeof(rom),0)&&som_tb_upload_state(rom,sizeof(rom))==2);
    assert(rom[0x1C32]==0x80&&0x1C34+rom[0x1C33]==0x1C82);
    assert(som_tb_upload_set(rom,sizeof(rom),1)&&!memcmp(rom+0x1C30,code,9));
    memset(rom+SOM_TB_FONT+12,0x7E,31*12);           /* letters: solid blocks */

    at(0x50,0,4,13,5,18,6,28);som_tb_update(&b,r);
    assert(som_tb_open(&b)&&b.win[0].top==4&&b.win[0].full[0]==1&&b.win[0].full[1]==1&&b.win[0].full[2]==8&&b.win[0].full[3]==30);
    assert(covered(256,224)>300);
    at(0x50,0,2,1,7,30,6,28);som_tb_update(&b,r);
    at(0x50,2,1,1,8,30,6,28);som_tb_update(&b,r);    /* the money box: a frame of the old edges first */
    assert(!b.win[1].open&&b.win[0].top==1&&b.win[0].bottom==8);
    at(0x50,2,17,13,18,18,2,9);som_tb_update(&b,r);
    at(0x53,2,16,10,19,20,2,9);type(0x53,0,17,14,"  abc");
    assert(b.win[1].open&&b.win[1].top==16&&b.win[1].left==10&&b.win[1].bottom==19&&b.win[1].right==20);
    at(0x53,0,1,1,8,30,6,28);
    type(0x53,0,2,5,"hello there");assert(b.win[1].line[0].shown==255&&b.win[0].line[0].shown==5);
    type(0x53,0,2,25,"hello there");
    type(0x53,0,2,27," you");assert(b.win[0].line[0].piece==11&&b.win[0].line[0].text[12]==0x81+'y'-'a');   /* a line in two pieces */
    type(0x53,0,4,2,"");assert(b.win[0].line[0].shown==255&&b.win[0].line[0].text[0]==0x88);
    type(0x53,1,4,2,"");type(0x53,1,4,9,"you");assert(b.win[0].line[0].text[0]==0x88&&b.win[0].line[1].shown==9);
    r[0xA1D4]=2;r[0xA1D7]=2;r[0xA1D8]=8;
    type(0x58,2,6,9,">yes>no<");assert(b.win[0].line[2].options==2);
    b.win[0].line[2].options=0;type(0x53,2,6,9,"a>yes>no<");assert(b.win[0].line[2].options==2);   /* "(Yes No)" is typed as text */
    type(0x53,2,6,9,">yes>no<");type(0x58,2,6,9,">yes>no<");
    r[0xA173]=8;type(0x5A,2,8,2,">yes>no<");
    assert(b.choosing&&b.choice==8&&b.win[0].line[2].shown==255&&!som_tb_native(&b));
    const unsigned one=covered(256,224),two=covered(512,448);
    assert(one>30*8*7*8&&two==4*one&&!covered(300,224));
    b.choice=8;covered(256,224);static uint32_t was[256*224];memcpy(was,px[0],sizeof(was));
    b.choice=2;covered(256,224);assert(memcmp(was,px[0],sizeof(was)));                        /* the choice shows */
    r[0xE6]=0x80;som_tb_update(&b,r);assert(!b.bright);r[0xE6]=15;
    type(0x52,0,2,2,"");assert(!b.win[0].line[0].shown&&!b.win[0].line[2].shown);               /* a new page */
    type(0x53,0,2,9,"next");
    at(0x51,0,4,5,5,26,6,30);som_tb_update(&b,r);assert(b.win[0].open&&b.win[0].top==4);
    at(0x00,0,4,15,5,16,6,30);som_tb_update(&b,r);assert(!b.win[0].open);
    r[0xD0]=0;som_tb_update(&b,r);assert(!som_tb_open(&b)&&!covered(256,224));                  /* the event is over */

    som_tb_reset(&b);at(0x53,0,1,1,8,30,6,28);type(0x53,0,2,9,"mid");                           /* a state from mid-talk */
    assert(som_tb_native(&b)&&!som_tb_open(&b));
    at(0x50,0,4,13,5,18,6,28);som_tb_update(&b,r);assert(!som_tb_native(&b)&&som_tb_open(&b));
    puts("PASS text box: upload patch, windows, lines, choices, closing, mid-talk");
    return 0;
}
