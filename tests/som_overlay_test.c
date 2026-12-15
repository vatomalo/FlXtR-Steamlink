#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_overlay.h"

static void bounds(const uint16_t *pixels,unsigned width,unsigned height,
                   unsigned *left,unsigned *top,unsigned *right,unsigned *bottom){
    *left=width;*top=height;*right=*bottom=0;
    for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++)if(pixels[y*width+x]){
        if(x<*left)*left=x;
        if(x>*right)*right=x;
        if(y<*top)*top=y;
        if(y>*bottom)*bottom=y;
    }
}

int main(void){
    static uint16_t frame[224][256];
    SomOverlay bubble,modal;
    assert(som_overlay_set(&bubble,"^abcdefghijklmnopqrstuvwxyz123456|line two",60));
    memset(frame,0,sizeof(frame));
    som_overlay_draw((uint8_t*)frame,256,224,sizeof(frame[0]),0,&bubble,128,80);
    unsigned l,t,r,b;bounds(&frame[0][0],256,224,&l,&t,&r,&b);
    assert(r-l+1u<=136u&&b-t+1u<40u); /* compact 3x5 thought text */

    assert(som_overlay_set(&modal,"abcdefghijklmnopqrstuvwxyz123456|line two",60));
    memset(frame,0,sizeof(frame));
    som_overlay_draw((uint8_t*)frame,256,224,sizeof(frame[0]),0,&modal,-1,-1);
    bounds(&frame[0][0],256,224,&l,&t,&r,&b);
    assert(r-l+1u>136u&&b-t+1u>=27u); /* status box keeps the 5x7 face */
    assert(b>=224u/2u);                 /* at the bottom, in the HUD box */

    SomOverlay top;                     /* '~': the same box at the top, clear of the HUD */
    assert(som_overlay_set(&top,"~abcdefghijklmnopqrstuvwxyz123456|line two",60)&&top.top&&!top.speech_bubble);
    assert(!strcmp(top.lines[0],"abcdefghijklmnopqrstuvwxyz123456"));
    memset(frame,0,sizeof(frame));
    som_overlay_draw((uint8_t*)frame,256,224,sizeof(frame[0]),0,&top,-1,-1);
    bounds(&frame[0][0],256,224,&l,&t,&r,&b);
    assert(r-l+1u>136u&&t<16u&&b<224u/2u);
    puts("som overlay: compact speech bubble, unchanged modal font, top box");
    return 0;
}
