/* The game's own HUD kept from loading (src/som_native_hud.h). */
#include <assert.h>
#include <stdio.h>
#include "../src/som_native_hud.h"
static uint8_t rom[0x20000],ram[0x20000],vram[0x10000];
int main(void){
    static const uint8_t code[14]={0xE2,0x20,0xAF,0x00,0xCF,0x7E,0xD0,0x01,0x60,0xC2,0x10,0xAF,0x00,0xE0};
    assert(!som_nh_state(rom,sizeof(rom))&&!som_nh_set(rom,sizeof(rom),0)&&!rom[SOM_NH_PLACE]);   /* unknown code stays */
    memcpy(rom+SOM_NH_PLACE,code,sizeof(code));
    assert(som_nh_state(rom,sizeof(rom))==1&&som_nh_set(rom,sizeof(rom),0)&&som_nh_state(rom,sizeof(rom))==2);
    assert(som_nh_set(rom,sizeof(rom),1)&&!memcmp(rom+SOM_NH_PLACE,code,sizeof(code)));
    int x=-1,y=-1;ram[0xCF00]=1;ram[0xE000]=1;
    assert(som_nh_place(ram,0,&x,&y)&&x==88&&y==199&&!som_nh_place(ram,1,&x,&y));                 /* alone: the middle */
    ram[0xE400]=1;assert(som_nh_place(ram,0,&x,&y)&&x==48&&som_nh_place(ram,2,&x,&y)&&x==128);
    ram[0xE200]=1;assert(som_nh_place(ram,0,&x,&y)&&x==8&&som_nh_place(ram,1,&x,&y)&&x==88&&som_nh_place(ram,2,&x,&y)&&x==168);
    ram[0xE200]=0x81;assert(!som_nh_place(ram,1,&x,&y)&&som_nh_place(ram,2,&x,&y)&&x==128);
    ram[0x52]=1;assert(!som_nh_place(ram,0,&x,&y));ram[0x52]=0;ram[0xE8]=3;assert(!som_nh_place(ram,0,&x,&y));
    ram[0xE8]=0;ram[0xCF00]=0;assert(!som_nh_place(ram,0,&x,&y));                                 /* the ending */
    memset(vram,7,sizeof(vram));assert(!som_nh_clear(ram,vram));ram[0x0A65]=0x4D;
    assert(som_nh_clear(ram,vram)&&!ram[0x0A65]&&!vram[SOM_NH_MAP]&&!vram[SOM_NH_MAP+SOM_NH_MAP_LEN-1u]&&
           vram[SOM_NH_MAP-1u]==7&&vram[SOM_NH_MAP+SOM_NH_MAP_LEN]==7);
    memset(vram,0,sizeof(vram));vram[SOM_NH_TILES+64u]=0x80;vram[SOM_NH_TILES+64u+512u+32u+15u]=1;ram[0xE293]=0x04;ram[0x740u+2u]=0x1F;
    uint8_t px[256];uint16_t color[16];som_nh_portrait(ram,vram,1,px,color);
    assert(px[0]==1&&px[255]==2&&px[1]==0&&color[1]==0x1F);
    puts("PASS native HUD: patch and back, places, states, portraits");
    return 0;
}
