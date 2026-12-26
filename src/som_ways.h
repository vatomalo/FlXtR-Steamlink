#ifndef FLXTR_SOM_WAYS_H
#define FLXTR_SOM_WAYS_H
/* The ways of a generated place (player, 2026-12-26: "doors and stairs that
 * actually connect and also one that always lets you leave").
 *
 * A generated place is one map without events, so its doors, stairs and cave
 * mouths were pictures. This finds the ones a walker can reach and joins them
 * in pairs: into one, out of the other. An entrance is
 *  - a door tile the generator kept for its look, or
 *  - indoors, a tile that was an event tile in most of the places where the
 *    sample maps have it (the plain floor of a map's edge is not), or
 *  - a stair with floor at one end only.
 * One left over leads home, and so does the spot beside the arrival, which
 * every place has. Reads the finished place and the player's ROM; changes
 * neither, so places, seeds and stored towns stay what they were.
 * Pure: no I/O. */
#include "som_biome.h"

#define SWY_MAX 12u
#define SWY_HOME 255u                 /* leads out, not to another way */
typedef struct {
    uint8_t x,y;                      /* the floor in front: where one comes out */
    uint8_t cx,cy;                    /* a cell of the entrance itself */
    uint8_t to;                       /* index of the other end, or SWY_HOME */
    uint8_t stair;
} SwyWay;
typedef struct {
    unsigned n;SwyWay way[SWY_MAX];
    uint8_t cell[SOMG_CELLS];         /* 1 + way index, 0 elsewhere */
    uint8_t hx,hy;                    /* the spot that leads home */
    unsigned shut;                    /* entrances nobody can reach */
} SwyMap;
static inline int swy_floor(const SntTown *t,int x,int y){
    if(!somg_inside(x,y,1))return 0;
    const unsigned i=(unsigned)(y*SOMG_W+x);return t->floor[i>>3]>>(i&7u)&1u;
}
/* Part of a stair, by the tile's ramp byte. */
static inline int swy_ramp(const uint8_t *a1,unsigned l1){return l1<192u&&(a1[4u*l1+2u]>>4)==2u;}
static inline int swy_find(const uint8_t *rom,size_t size,const SntTown *t,unsigned biome,SwyMap *out){
    static uint16_t ev[192u*192u],all[192u*192u];static uint8_t mem[0x10000],kind[SOMG_CELLS];static uint16_t q[SOMG_CELLS],dist[SOMG_CELLS];
    memset(out,0,sizeof(*out));
    if(biome>=SBIO_COUNT||size<0x400000u)return 0;
    uint8_t a1[768],a2[768];somg_attributes(rom,t->hdr,a1,a2);
    const int indoors=som_biomes[biome].layout==SBIO_ROOMS;
    memset(ev,0,sizeof(ev));memset(all,0,sizeof(all));
    if(indoors){
        uint8_t plain[192];uint16_t t1[768],t2[768];
        for(unsigned k=0;k<192u;k++)plain[k]=(uint8_t)k;
        if(somg_tile_words(rom,size,t->hdr[2],t1,t2))for(unsigned k=0;k<192u;k++)if(a1[4u*k+1u]&0x90u)
            for(unsigned p=0;p<192u&&plain[k]==k;p++)if(!(a1[4u*p+1u]&0x90u)&&!memcmp(t1+4u*p,t1+4u*k,8))plain[k]=(uint8_t)p;
        uint16_t s[3];const unsigned ns=sbio_samples(biome,s);
        for(unsigned z=0;z<ns;z++){
            unsigned w1,h1,w2,h2;if(!somg_decode_map(rom,size,s[z],mem,&w1,&h1,&w2,&h2)||w1>128u||h1>128u)continue;
            for(unsigned y=0;y<h1;y++)for(unsigned x=0;x<w1;x++){
                const unsigned l1=mem[y*128u+x],l2=mem[0x4000u+y*128u+x];if(l1>=192u||l2>=192u)continue;
                const unsigned k=plain[l1]*192u+l2;all[k]++;ev[k]=(uint16_t)(ev[k]+((a1[4u*l1+1u]&0x90u)!=0u));
            }
        }
    }
    for(unsigned i=0;i<SOMG_CELLS;i++){
        const unsigned l1=t->layer[0][i],l2=t->layer[1][i];kind[i]=0;if(l1>=192u||l2>=192u)continue;
        const unsigned k=l1*192u+l2;
        if((a1[4u*l1+1u]&0x90u)||(ev[k]&&ev[k]*2u>=all[k]))kind[i]=1;
        else if(swy_ramp(a1,l1))kind[i]=2;
    }
    /* steps from the arrival, for the order */
    memset(dist,0xFF,sizeof(dist));
    {unsigned head=0,tail=0;const unsigned from=37u*SOMG_W+18u;if(t->floor[from>>3]>>(from&7u)&1u){dist[from]=0;q[tail++]=(uint16_t)from;}
     while(head<tail){const unsigned i=q[head++];for(unsigned d=0;d<4u;d++){const int x=(int)(i%SOMG_W)+somg_dx[d],y=(int)(i/SOMG_W)+somg_dy[d];
        const unsigned j=(unsigned)(y*SOMG_W+x);if(swy_floor(t,x,y)&&dist[j]==0xFFFFu){dist[j]=(uint16_t)(dist[i]+1u);q[tail++]=(uint16_t)j;}}}}
    for(unsigned i=0;i<SOMG_CELLS;i++)if(kind[i]==1u||kind[i]==2u){
        const unsigned what=kind[i];unsigned head=0,tail=0,top=SOMG_H,low=0,door=what==1u;q[tail++]=(uint16_t)i;kind[i]=(uint8_t)(what+2u);
        while(head<tail){const unsigned c=q[head++];const unsigned y=c/SOMG_W;if(y<top)top=y;if(y>low)low=y;
            for(unsigned d=0;d<4u;d++){const int nx=(int)(c%SOMG_W)+somg_dx[d],ny=(int)y+somg_dy[d];if(!somg_inside(nx,ny,0))continue;
                const unsigned j=(unsigned)(ny*SOMG_W+nx);if(kind[j]==1u||kind[j]==2u){door|=kind[j]==1u;kind[j]=(uint8_t)(kind[j]+2u);q[tail++]=(uint16_t)j;}}}
        /* the floor in front: below first, then the sides, then above */
        static const int8_t order[4][2]={{0,1},{-1,0},{1,0},{0,-1}};
        unsigned front=SOMG_CELLS,mouth=0,above=0,below=0;
        for(unsigned d=0;d<4u;d++)for(unsigned k=0;k<tail;k++){
            const int x=(int)(q[k]%SOMG_W)+order[d][0],y=(int)(q[k]/SOMG_W)+order[d][1];const unsigned j=(unsigned)(y*SOMG_W+x);
            if(!swy_floor(t,x,y)||kind[j]||dist[j]==0xFFFFu)continue;
            if(d==0u)below++;
            if(d==3u)above++;
            if(front==SOMG_CELLS){front=j;mouth=q[k];}
        }
        if(!door&&(tail<2u||tail>24u||!(above^below)||(above&&below)||low==top))continue;      /* it joins two floors, as stairs do */
        if(front==SOMG_CELLS||tail>40u){out->shut++;continue;}
        if(out->n==SWY_MAX)continue;
        const unsigned w=out->n++;out->way[w]=(SwyWay){(uint8_t)(front%SOMG_W),(uint8_t)(front/SOMG_W),(uint8_t)(mouth%SOMG_W),(uint8_t)(mouth/SOMG_W),SWY_HOME,!door};
        for(unsigned k=0;k<tail;k++)out->cell[q[k]]=(uint8_t)(w+1u);
    }
    /* near with far; of an odd number the nearest leads home */
    uint8_t by[SWY_MAX];for(unsigned k=0;k<out->n;k++){
        const unsigned d=dist[out->way[k].y*SOMG_W+out->way[k].x];unsigned at=k;
        while(at>0u&&dist[out->way[by[at-1u]].y*SOMG_W+out->way[by[at-1u]].x]>d){by[at]=by[at-1u];at--;}
        by[at]=(uint8_t)k;}
    const unsigned odd=out->n&1u;
    for(unsigned a=odd,b=out->n;a+1u<b;a++){b--;out->way[by[a]].to=by[b];out->way[by[b]].to=by[a];}
    /* home: beside the arrival, off the line the party walks in on */
    unsigned best=0xFFFFu;
    for(int y=30;y<=38;y++)for(int x=12;x<=28;x++){
        if(!swy_floor(t,x,y)||out->cell[y*SOMG_W+x])continue;
        const unsigned off=(unsigned)(abs(x-23)*2+abs(y-37)*3)+(abs(x-18)+abs(y-37)<3?40u:0u)+(t->plain[(y*SOMG_W+x)>>3]>>((y*SOMG_W+x)&7)&1u?0u:30u);
        int taken=0;for(unsigned k=0;k<t->count&&k<SNT_MAX;k++)taken|=abs((int)t->records[k][2]-x)+abs((int)(t->records[k][3]&0x7Fu)-y)<2;
        if(!taken&&off<best){best=off;out->hx=(uint8_t)x;out->hy=(uint8_t)y;}
    }
    return best!=0xFFFFu;
}
#endif
