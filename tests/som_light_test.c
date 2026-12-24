/* Dynamic lighting light map (src/som_light.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_light.h"

static uint16_t frame[224][256];

static void fill(uint16_t v){for(int y=0;y<224;y++)for(int x=0;x<256;x++)frame[y][x]=v;}

int main(void){
    static SomLightScene s;
    const uint16_t grey=(uint16_t)(16u<<11|32u<<5|16u);       /* RGB565 mid grey */

    /* bright map, nothing lit: no work, the picture is untouched */
    s.ambient=s.target=SOM_LIGHT_ONE;som_light_begin(&s);
    assert(!som_light_step(&s));

    /* a dark map fades in by SOM_LIGHT_FADE per frame, never jumps */
    s.target=som_light_ambient_for(60u);
    assert(s.target==SOM_LIGHT_ONE-153u);
    assert(som_light_step(&s)&&s.ambient==SOM_LIGHT_ONE-SOM_LIGHT_FADE);
    for(int i=0;i<40;i++)som_light_step(&s);
    assert(s.ambient==s.target);
    assert(som_light_ambient_for(200u)==som_light_ambient_for(90u));

    /* a lantern in the dark: bright at its centre, dim far away */
    som_light_begin(&s);
    som_light_add(&s,128,112,64,230,190,120);
    som_light_build(&s);fill(grey);
    som_light_apply(&s,(uint8_t*)frame,256,224,512,2);
    const unsigned centre_r=frame[112][128]>>11,far_r=frame[8][8]>>11;
    assert(centre_r>16u);                     /* lit past the original */
    assert(far_r==16u*s.ambient/256u);        /* ambient only */
    assert((frame[112][128]&31u)<centre_r);   /* warm: less blue than red */

    /* bright map: only the bolt's cells change */
    s.ambient=s.target=SOM_LIGHT_ONE;som_light_begin(&s);
    som_light_add(&s,40,40,20,200,80,0);
    som_light_build(&s);fill(grey);
    som_light_apply(&s,(uint8_t*)frame,256,224,512,2);
    assert(frame[200][200]==grey&&frame[40][40]!=grey);

    /* channels clamp instead of wrapping */
    som_light_begin(&s);
    som_light_add(&s,128,112,90,400,400,400);
    som_light_build(&s);fill(0xFFFFu);
    som_light_apply(&s,(uint8_t*)frame,256,224,512,2);
    assert(frame[112][128]==0xFFFFu);

    /* a shade pool swallows light, even a lantern inside it */
    s.ambient=s.target=SOM_LIGHT_ONE;som_light_begin(&s);
    som_light_add(&s,128,112,40,200,200,200);
    som_light_shade(&s,128,112,72,200u);
    assert(som_light_step(&s));
    som_light_build(&s);fill(grey);
    som_light_apply(&s,(uint8_t*)frame,256,224,512,2);
    assert((frame[112][128]>>11)<16u&&frame[8][8]==grey);
    /* lights off screen are dropped; the list never overflows */
    som_light_begin(&s);
    som_light_add(&s,-500,10,30,100,100,100);
    assert(s.count==0);
    for(int i=0;i<40;i++)som_light_add(&s,10,10,10,1,1,1);
    assert(s.count==SOM_LIGHT_MAX);

    /* 512 x 448 frames use 16 px cells over the same corners */
    static uint16_t hd[448][512];
    s.ambient=s.target=som_light_ambient_for(50u);som_light_begin(&s);
    som_light_build(&s);
    for(int y=0;y<448;y++)for(int x=0;x<512;x++)hd[y][x]=grey;
    som_light_apply(&s,(uint8_t*)hd,512,448,1024,2);
    assert((hd[447][511]>>11)==16u*s.ambient/256u);

    /* a beam lights the ground ahead, not behind, not beside; a wall ends it */
    for(unsigned way=0;way<4u;way++){
        static const int8_t wx[4]={1,-1,0,0},wy[4]={0,0,1,-1};
        const int dx=wx[way],dy=wy[way];
#define GAIN(ahead,side) s.gain[0][(112+dy*(ahead)+dx*(side))/8][(128+dx*(ahead)+dy*(side))/8]
        som_light_begin(&s);s.ambient=s.target=100u;
        SomBeam *b=som_light_beam(&s,128,112,dx,dy,64,200u,200u,200u);assert(b);
        som_light_build(&s);
        assert(GAIN(24,0)>180u&&GAIN(48,16)>130u&&GAIN(-16,0)==100u&&GAIN(0,40)==100u&&GAIN(88,0)==100u&&GAIN(24,40)==100u);
        for(unsigned k=0;k<SOM_LIGHT_RAYS/2u;k++)b->reach[k]=16;                     /* a wall on one side of the fan */
        som_light_build(&s);
        assert(GAIN(48,-24)==100u&&GAIN(48,24)>120u);
    }
    som_light_begin(&s);assert(!s.beams);
    for(int i=0;i<9;i++)(void)som_light_beam(&s,10,10,1,0,40,9u,9u,9u);
    assert(s.beams==SOM_LIGHT_BEAMS&&!som_light_beam(&s,0,0,1,0,40,1u,1u,1u));

    /* map list: set, replace, clear */
    SomLightMaps m;memset(&m,0,sizeof(m));
    som_light_map_set(&m,160u,70u);som_light_map_set(&m,30u,40u);
    som_light_map_set(&m,160u,95u);
    assert(som_light_map_percent(&m,160u)==90u&&m.count==2u);
    som_light_map_set(&m,160u,0u);
    assert(som_light_map_percent(&m,160u)==0u&&som_light_map_percent(&m,30u)==40u&&m.count==2u);
    /* Gaia's Navel is dark out of the box; a file line can light it again */
    memset(&m,0,sizeof(m));som_light_maps_builtin(&m);
    assert(som_light_map_percent(&m,285u)==65u&&som_light_map_percent(&m,287u)==45u&&
           som_light_map_percent(&m,131u)==0u);
    som_light_map_set(&m,285u,0u);
    assert(som_light_map_percent(&m,285u)==0u);
    puts("som_light_test: ok");
    return 0;
}
