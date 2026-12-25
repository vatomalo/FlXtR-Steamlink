#ifndef FLXTR_SOM_HEAD_GEN_H
#define FLXTR_SOM_HEAD_GEN_H
/* The game's own heads, read from the player's ROM by the core itself, so
 * every device has them and nothing made from the ROM is shipped. The same
 * rules as tools/som_head_pack.py, step for step; its file and this one are
 * equal byte for byte (tools/som_look_tool.c, "headpack"). */
#include "som_art_gen.h"
#include "som_heads.h"
#define SOM_HEAD_GEN_CELL 96
#define SOM_HEAD_GEN_SIZE (10u+SOM_HEADS_MAX*SOM_HEAD_ENTRY3)
typedef struct { int c[3]; } SomHeadRgb;
static inline int som_hg_lum100(SomHeadRgb c){return c.c[0]*30+c.c[1]*59+c.c[2]*11;}
static inline void som_hg_hsv(SomHeadRgb c,double o[3]){
    const double r=c.c[0]/255.0,g=c.c[1]/255.0,b=c.c[2]/255.0;
    const double hi=r>g?(r>b?r:b):(g>b?g:b),lo=r<g?(r<b?r:b):(g<b?g:b),d=hi-lo;
    o[2]=hi;o[0]=o[1]=0;
    if(hi==lo)return;
    o[1]=d/hi;
    const double rc=(hi-r)/d,gc=(hi-g)/d,bc=(hi-b)/d;
    double h=(r==hi?bc-gc:g==hi?2.0+rc-bc:4.0+gc-rc)/6.0;
    if(h<0)h+=1.0;
    o[0]=h;
}
static inline int som_hg_skin(SomHeadRgb c){
    double h[3];som_hg_hsv(c,h);
    return h[0]>=0.02&&h[0]<=0.13&&h[1]>=0.15&&h[1]<=0.62&&h[2]>=0.55&&c.c[0]>=150;
}
/* k*2/(n-1), rounded to the nearest, halves to the even one, at most 2 */
static inline unsigned som_hg_third(unsigned k,unsigned n){
    const unsigned d=n-1u,q=2u*k/d,r=2u*k%d;
    const unsigned v=q+(2u*r>d||(2u*r==d&&(q&1u)));
    return v>2u?2u:v;
}
static inline void som_hg_sort(unsigned *list,unsigned n,const SomHeadRgb *pal){           /* by brightness, stable */
    for(unsigned i=1;i<n;i++)for(unsigned j=i;j&&som_hg_lum100(pal[list[j]])<som_hg_lum100(pal[list[j-1u]]);j--){
        const unsigned t=list[j];list[j]=list[j-1u];list[j-1u]=t;
    }
}
static inline int som_hg_is_skin(uint8_t r){return r>=5u&&r<=7u;}
/* The eyes' middle. 0: none seen. */
static inline int som_hg_eyes(const uint8_t im[16][16],int *ex,int *ey){
    int sx=0,sy=0,n=0;
    for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(im[y][x]==15u){sx+=x;sy+=y;n++;}
    if(n>=2){*ex=sx/n;*ey=sy/n;return 1;}
    for(int y=8;y<16;y++){
        sx=sy=n=0;
        for(int r=y;r<16&&r<=y+1;r++){
            if(r>y&&!n)break;
            for(int x=0;x<16;x++){
                int l=0,g=0;
                if(!im[r][x]||som_hg_is_skin(im[r][x]))continue;
                for(int k=x-3;k<x;k++)if(k>=0)l|=som_hg_is_skin(im[r][k]);
                for(int k=x+1;k<x+4;k++)if(k<16)g|=som_hg_is_skin(im[r][k]);
                if(l&&g){sx+=x;sy+=r;n++;}
            }
        }
        if(n>=2){*ex=sx/n;*ey=sy/n;return 1;}
    }
    return 0;
}
/* One person: 1 and the entry, 0 not a head. */
static inline int som_hg_head(const uint8_t *rom,size_t size,unsigned id,uint8_t *e){
    SomArtRom g={rom,size,0};
    const unsigned kind=id>=0x80u&&id<=0x82u?id-0x80u:id;              /* the heroes have their own tables */
    static uint8_t im[SOM_HEAD_GEN_CELL*SOM_HEAD_GEN_CELL];uint8_t raw[3][16][16];
    for(unsigned dir=0;dir<3u;dir++){
        SomArtStep st[256];SomArtPiece p[20],row[20];unsigned m=0;
        if(!som_art_script(&g,som_art_actor(&g,kind).ordinary,0u,dir,st)||g.bad)return 0;
        const unsigned n=som_art_pieces(&g,kind,-1,st[0].frame,st[0].flags,p);
        if(g.bad||!n)return 0;
        int top=p[0].y,l=SOM_HEAD_GEN_CELL,r=-1;
        for(unsigned i=1;i<n;i++)if(p[i].y<top)top=p[i].y;
        for(unsigned i=0;i<n;i++)if(p[i].y==top)row[m++]=p[i];
        memset(im,0,sizeof(im));
        (void)som_art_render(&g,row,m,im,SOM_HEAD_GEN_CELL,40,60,NULL,0);
        const int y0=60+top;
        if(g.bad||y0<0||y0+16>SOM_HEAD_GEN_CELL)return 0;
        for(int y=y0;y<y0+16;y++)for(int x=0;x<SOM_HEAD_GEN_CELL;x++)if(im[y*SOM_HEAD_GEN_CELL+x]){if(x<l)l=x;if(x>r)r=x;}
        if(r<0)return 0;
        const int x0=(l+r+1)/2-8;
        for(int y=0;y<16;y++)for(int x=0;x<16;x++)
            raw[dir][y][x]=x0+x>=0&&x0+x<SOM_HEAD_GEN_CELL?im[(y0+y)*SOM_HEAD_GEN_CELL+x0+x]:0u;
    }
    /* the sixteen colours and what each one is */
    uint16_t c15[15];som_art_colours(&g,kind,c15);
    if(g.bad)return 0;
    SomHeadRgb pal[16];memset(pal,0,sizeof(pal));
    for(unsigned i=0;i<15u;i++)for(unsigned k=0;k<3u;k++)pal[i+1u].c[k]=(c15[i]>>(5u*k)&31)*255/31;
    unsigned count[16]={0},used[16],nu=0;uint8_t role[16]={0};
    for(unsigned d=0;d<3u;d++)for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++){
        const unsigned v=raw[d][y][x]&15u;if(v&&!count[v]++)used[nu++]=v;
    }
    unsigned skin[16],ns=0,hair[16],nh=0;
    for(unsigned i=0;i<nu;i++)if(som_hg_lum100(pal[used[i]])<8000)role[used[i]]=1;
    for(unsigned i=0;i<nu;i++)if(!role[used[i]]&&som_hg_skin(pal[used[i]]))skin[ns++]=used[i];
    som_hg_sort(skin,ns,pal);
    for(unsigned k=0;k<ns;k++)role[skin[k]]=(uint8_t)(ns>1u?5u+som_hg_third(k,ns):7u);
    for(unsigned i=0;i<nu;i++){
        const SomHeadRgb p=pal[used[i]];
        if(!role[used[i]]&&p.c[0]>=215&&p.c[1]>=215&&p.c[2]>=215&&count[used[i]]<=12u)role[used[i]]=15;
    }
    unsigned lead=0;
    for(unsigned i=0;i<nu;i++)if(!role[used[i]]&&(!lead||count[used[i]]>count[lead]))lead=used[i];
    if(!lead)return 0;
    double lh[3];som_hg_hsv(pal[lead],lh);
    for(unsigned i=0;i<nu;i++)if(!role[used[i]]){
        double h[3];som_hg_hsv(pal[used[i]],h);
        double d=h[0]>lh[0]?h[0]-lh[0]:lh[0]-h[0];if(1.0-d<d)d=1.0-d;
        if(used[i]==lead||(lh[1]<0.18&&h[1]<0.25)||(lh[1]>=0.18&&d<0.09))hair[nh++]=used[i];
    }
    som_hg_sort(hair,nh,pal);
    for(unsigned k=0;k<nh;k++)role[hair[k]]=(uint8_t)(nh>1u?2u+som_hg_third(k,nh):3u);
    unsigned extra[8],ne=0;
    for(unsigned i=0;i<nu;i++)if(!role[used[i]]){if(ne<8u){extra[ne]=used[i];role[used[i]]=(uint8_t)(16u+ne++);}else role[used[i]]=1;}
    SomHeadRgb ramp[3];unsigned nr=0;
    for(unsigned want=2;want<5u;want++){
        unsigned pick[16],np=0;
        for(unsigned k=0;k<nh;k++)if(role[hair[k]]==want)pick[np++]=hair[k];
        if(np)ramp[nr++]=pal[pick[np/2u]];
    }
    if(!nr)return 0;
    while(nr<3u){ramp[nr]=ramp[nr-1u];nr++;}
    /* a person? skin, hair and a whole head from the front */
    unsigned spx=0,hpx=0,rows=0;
    for(unsigned y=0;y<16u;y++){int any=0;for(unsigned x=0;x<16u;x++){const uint8_t k=role[raw[1][y][x]&15u];if(!raw[1][y][x])continue;any=1;spx+=som_hg_is_skin(k)!=0;hpx+=k>=2u&&k<=4u;}rows+=(unsigned)any;}
    if(spx<10u||hpx<10u||rows<10u)return 0;
    uint8_t coded[3][16][16];int ex[3]={0},ey[3]={0},have[3];
    for(unsigned d=0;d<3u;d++){
        for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++)coded[d][y][x]=raw[d][y][x]?role[raw[d][y][x]&15u]:0u;
        have[d]=som_hg_eyes((const uint8_t(*)[16])coded[d],&ex[d],&ey[d]);
    }
    if(!have[1]){                                  /* hair over the face: its middle, above the chin */
        int chin=-1;for(int y=0;y<16;y++)for(int x=0;x<16;x++)if(som_hg_is_skin(coded[1][y][x]))chin=y;
        if(chin<0)chin=12;
        ex[1]=8;ey[1]=chin>3?chin-3:0;have[1]=1;
    }
    have[0]=0;                                      /* from behind: placed as from the front */
    memset(e,0,SOM_HEAD_ENTRY3);
    e[0]=(uint8_t)id;
    for(unsigned i=0;i<3u;i++)for(unsigned k=0;k<3u;k++)e[1u+3u*i+k]=(uint8_t)ramp[i].c[k];
    e[10]=(uint8_t)ne;
    for(unsigned i=0;i<ne;i++)for(unsigned k=0;k<3u;k++)e[11u+3u*i+k]=(uint8_t)pal[extra[i]].c[k];
    for(unsigned d=0;d<3u;d++){
        e[SOM_HEAD_EYES+2u*d]=have[d]?(uint8_t)ex[d]:0xFFu;e[SOM_HEAD_EYES+2u*d+1u]=have[d]?(uint8_t)ey[d]:0xFFu;
        /* the hairstyle by shape: above the brows, hair colours, and what touches them */
        const int line=have[d]?ey[d]:ey[1];
        uint8_t keep[16][16],grow[16][16];
        for(int y=0;y<16;y++)for(int x=0;x<16;x++){const uint8_t v=coded[d][y][x];keep[y][x]=v&&(y<line-2||(v>=2u&&v<=4u));}
        for(unsigned t=0;t<2u;t++){
            memcpy(grow,keep,sizeof(grow));
            for(int y=0;y<16;y++)for(int x=0;x<16;x++){
                const uint8_t v=coded[d][y][x];
                if(keep[y][x]||!v||som_hg_is_skin(v)||v==15u)continue;
                for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)if(y+j>=0&&y+j<16&&x+i>=0&&x+i<16&&keep[y+j][x+i])grow[y][x]=1;
            }
            memcpy(keep,grow,sizeof(keep));
        }
        for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++)
            e[SOM_HEAD_PIXELS+d*256u+16u*y+x]=(uint8_t)(coded[d][y][x]|(keep[y][x]?0x80u:0u));
    }
    return 1;
}
/* The whole pack (version 3) into out[SOM_HEAD_GEN_SIZE]. Returns its size, 0: no heads here. */
static inline size_t som_head_pack_make(const uint8_t *rom,size_t size,uint8_t *out){
    /* not people, not a whole head, or the heroes again: looked at one by one (som_head_pack.py) */
    static const uint8_t leave[]={0x8A,0x8B,0xA3,0xA5,0xAD,0xAF,0xB3,0xC1,0xCC,0xD0,0xD2,0xDF,0xE1,0xE2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8};
    unsigned n=0;
    if(!rom||size<0x200000u)return 0;
    memcpy(out,"SOMHEAD3",8u);
    for(unsigned id=0x80;id<0x100u&&n<SOM_HEADS_MAX;id++)
        if(!memchr(leave,(int)id,sizeof(leave)))n+=(unsigned)som_hg_head(rom,size,id,out+10u+(size_t)n*SOM_HEAD_ENTRY3);
    out[8]=(uint8_t)n;out[9]=0;
    return n?10u+(size_t)n*SOM_HEAD_ENTRY3:0u;
}
#endif
