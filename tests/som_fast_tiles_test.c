/* The tile code of patches/...-fast-tiles.patch and the camera's row against
 * the plain per-pixel loops they replace: random tiles, depths, clips. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define RGB_LOW_BITS_MASK 0x0821
#define RGB_REMOVE_LOW_BITS_MASK (~RGB_LOW_BITS_MASK)
#define ALPHA_BITS_MASK 0
static uint16_t COLOR_ADD(uint16_t a,uint16_t b){
    unsigned r=(a>>11)+(b>>11),g=((a>>6)&31u)+((b>>6)&31u),l=(a&31u)+(b&31u);
    r=r>31?31:r;g=g>31?31:g;l=l>31?31:l;return (uint16_t)(r<<11|g<<6|(g>>4)<<5|l);
}
#define COLOR_ADD1_2(C1,C2) (((((C1)&RGB_REMOVE_LOW_BITS_MASK)+((C2)&RGB_REMOVE_LOW_BITS_MASK))>>1)+(((C1)&(C2)&RGB_LOW_BITS_MASK)|ALPHA_BITS_MASK))
#include "../build/flxtr_fast_tiles.h"
#include "../src/som_camera.h"
static uint32_t seed=1;
static uint32_t rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
int main(void){
#ifndef FLXTR_FAST_TILES
#error "no fast tiles on this machine"
#endif
    uint16_t pal[256],s[2][8],sub[8];uint8_t z[2][8],sz[8],px[4];unsigned whole=0;
    for(unsigned round=0;round<4000000u;round++){
        if(round%4096u==0)for(unsigned i=0;i<256;i++)pal[i]=(uint16_t)rnd();
        const uint32_t r=rnd(),way=r&7u;const uint8_t z1=(uint8_t)(way==7u?rnd():(rnd()&63u)),z2=(uint8_t)(z1+3u);
        for(unsigned i=0;i<8;i++){
            s[0][i]=s[1][i]=(uint16_t)rnd();sub[i]=(uint16_t)rnd();
            z[0][i]=z[1][i]=(uint8_t)(way==7u?rnd():way&1u?0:rnd()&63u);
            sz[i]=(uint8_t)(way&2u?33u:way==4u?0:way==7u?rnd():rnd()&3u);
        }
        for(unsigned i=0;i<4;i++)px[i]=(uint8_t)(r&256u?(rnd()&15u):1u+rnd()%255u);
        const uint16_t fixed=(uint16_t)rnd();const int half=(r>>9)&1u,flip=(r>>10)&1u;
        uint32_t w=flxtr_get4(px);if(flip)w=__builtin_bswap32(w);
        for(unsigned n=0;n<4;n++){
            const uint8_t p=px[flip?3u-n:n];
            if(z1>z[0][2+n]&&p){
                s[0][2+n]=!half||!sz[2+n]?pal[p]:sz[2+n]==1?COLOR_ADD(pal[p],fixed):(uint16_t)COLOR_ADD1_2(pal[p],sub[2+n]);
                z[0][2+n]=z2;
            }
        }
        whole+=(unsigned)flxtr_all4(w,flxtr_get4(z[1]+2),z1);
        if(half)flxtr_write4_half(s[1]+2,z[1]+2,sub+2,sz+2,w,pal,z1,z2,fixed);else flxtr_write4(s[1]+2,z[1]+2,w,pal,z1,z2);
        assert(!memcmp(s[0],s[1],sizeof(s[0]))&&!memcmp(z[0],z[1],sizeof(z[0])));
    }
    for(unsigned round=0;round<20000u;round++){
        uint8_t d[70];uint16_t p[2][70];const unsigned from=rnd()%6u,to=from+rnd()%64u;const uint16_t back=(uint16_t)rnd();
        for(unsigned i=0;i<70;i++){d[i]=(uint8_t)(rnd()%3u?(round&1u?0:33):rnd()%2u*0x81u);p[0][i]=p[1][i]=(uint16_t)rnd();}
        for(unsigned i=from;i<to;i++)if(!d[i])p[0][i]=back;
        flxtr_backdrop(p[1]+from,d+from,d+to,back);
        assert(!memcmp(p[0],p[1],sizeof(p[0])));
    }
    unsigned fast=0;
    for(unsigned round=0;round<20000u;round++){
        static uint16_t in[256],out[514];static uint8_t cols[512];SomCamRow row;
        const unsigned n=round&1u?512u:256u,step=round%16u==5u?70000u+rnd()%60000u:16384u+rnd()%49153u;uint32_t at=rnd()%(100u<<16);
        for(unsigned i=0;i<256;i++)in[i]=(uint16_t)rnd();
        for(unsigned i=0;i<n;i++,at+=step)cols[i]=(uint8_t)(at>>16>255u?255u:at>>16);
        out[n]=0x1234;som_cam_row_plan(&row,cols,n);fast+=(unsigned)row.fast;som_cam_row16(&row,in,out);
        for(unsigned i=0;i<n;i++)assert(out[i]==in[cols[i]]);
        assert(out[n]==0x1234);
    }
    assert(whole>100000u);
    printf("fast tiles: 4000000 groups the same (%u whole), 20000 backdrops, 20000 camera rows (%u by table)\n",whole,fast);
    return 0;
}
