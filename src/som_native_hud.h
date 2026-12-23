#ifndef FLXTR_SOM_NATIVE_HUD_H
#define FLXTR_SOM_NATIVE_HUD_H
/* The game's own party HUD never loads (player, 2026-12-23: "remove the
 * original HUD the same way you did with the text boxes").
 *
 * Everything the game draws of it hangs on one byte per hero, the column of
 * his panel (7E:0A55, 0A65, 0A75), written by the routine that places the
 * frames ($C1:E113, called from the two HUD set-ups only). The numbers
 * ($C1:E339), the gauges in the vblank ($C0:C238), the controller marks
 * ($C0:BF51) and the portrait sprites ($C1:E621) all skip a hero whose byte
 * is zero. So that routine returns at once, in the ROM image in memory, and
 * nothing of the HUD reaches the screen: nothing to capture, nothing to rub
 * out. The portraits' tiles are still loaded; our panels read them from there.
 *
 * Pure: no I/O, no globals. som-decomp docs/maps.md, docs/graphics.md. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SOM_NH_PLACE 0x1E113u                /* file offset, headerless */
#define SOM_NH_ANCHOR 0x0A55u                /* one per hero, 16 apart */
#define SOM_NH_Y 199                         /* the portraits' row */
#define SOM_NH_TILES 0xFD00u                 /* VRAM bytes: sprite tiles 1E8.. in two rows of 16 */
#define SOM_NH_MAP 0xB640u                   /* VRAM bytes: BG3 rows of the frames and numbers */
#define SOM_NH_MAP_LEN 0xC0u

/* The routine as this build of the game has it: 1 live, 2 returning at once,
 * 0 not the code we know. */
static inline int som_nh_state(const uint8_t *rom,size_t size){
    static const uint8_t rest[13]={0x20,0xAF,0x00,0xCF,0x7E,0xD0,0x01,0x60,0xC2,0x10,0xAF,0x00,0xE0};
    if(!rom||size<SOM_NH_PLACE+64u||memcmp(rom+SOM_NH_PLACE+1u,rest,sizeof(rest)))return 0;
    return rom[SOM_NH_PLACE]==0xE2u?1:rom[SOM_NH_PLACE]==0x60u?2:0;
}
static inline int som_nh_set(uint8_t *rom,size_t size,int on){
    if(!som_nh_state(rom,size))return 0;
    rom[SOM_NH_PLACE]=on?0xE2u:0x60u;                                   /* SEP : RTS */
    return 1;
}
/* Would the game show its HUD now? (the test its own sprites make) */
static inline int som_nh_wanted(const uint8_t *r){return r&&r[0xCF00]!=0u&&r[0x52]==0u&&r[0xE8]!=3u;}
/* Where the game would put hero `who`'s portrait; 0 when it would not. */
static inline int som_nh_place(const uint8_t *r,unsigned who,int *x,int *y){
    static const uint8_t column[3][3]={{0x4D,0,0},{0x48,0x52,0},{0x43,0x4D,0x57}};
    unsigned n=0,at=0;
    if(!som_nh_wanted(r)||who>2u)return 0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t on=r[0xE000u+0x200u*k];
        if(!on||on>=0x80u){if(k==who)return 0;continue;}
        if(k<who)at++;
        n++;
    }
    *x=((column[n-1u][at]&31)-2)*8;*y=SOM_NH_Y;
    return 1;
}
/* A state saved while the game's HUD was up brings it back: columns in the
 * RAM, frames in the video RAM. 1 when it was cleared. */
static inline int som_nh_clear(uint8_t *r,uint8_t *vram){
    if(!r||!vram||!(r[SOM_NH_ANCHOR]|r[SOM_NH_ANCHOR+16u]|r[SOM_NH_ANCHOR+32u]))return 0;
    for(unsigned k=0;k<3u;k++)r[SOM_NH_ANCHOR+16u*k]=0;
    memset(vram+SOM_NH_MAP,0,SOM_NH_MAP_LEN);
    return 1;
}
/* A hero's 16x16 portrait as colour numbers 0-15 (0 clear) and the colour
 * numbers' 15-bit colours (the game's working copy at 7E:0700). */
static inline void som_nh_portrait(const uint8_t *r,const uint8_t *vram,unsigned who,uint8_t px[256],uint16_t color[16]){
    const unsigned row=(r[0xE093u+0x200u*who]>>1)&7u;
    for(unsigned c=0;c<16u;c++)color[c]=(uint16_t)(r[0x700u+32u*row+2u*c]|r[0x701u+32u*row+2u*c]<<8);
    for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++){
        const uint8_t *t=vram+SOM_NH_TILES+64u*who+(y>>3)*512u+(x>>3)*32u+2u*(y&7u);
        const unsigned b=7u-(x&7u);
        px[y*16u+x]=(uint8_t)((t[0]>>b&1)|(t[1]>>b&1)<<1|(t[16]>>b&1)<<2|(t[17]>>b&1)<<3);
    }
}
#endif
