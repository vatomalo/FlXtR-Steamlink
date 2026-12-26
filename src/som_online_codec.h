#ifndef FLXTR_SOM_ONLINE_CODEC_H
#define FLXTR_SOM_ONLINE_CODEC_H
/* Playing together: the host's finished picture and sound, small enough for a
 * home line (som_online_link.h carries them). Pure; no clocks, no sockets.
 *
 * Picture: RGB565, 8x8 blocks. A block is the last picture's (SKIP), the last
 * picture's moved with the camera (MOVE), or new, with 1, 2, 4 or 16 colours
 * of its own, or whole. Pixel art seldom needs more. The two sides keep the
 * same last picture, so every message has to arrive, in order (TCP).
 * Sound: IMA ADPCM, stereo, 4 bits a sample.
 * The reader trusts nothing: every length is checked before it is used. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define SON_MAX_W 512u
#define SON_MAX_H 480u
#define SON_BLOCKS ((SON_MAX_W/8u)*(SON_MAX_H/8u))
#define SON_VIDEO_MAX (8u+SON_BLOCKS*130u)
enum { SON_SKIP, SON_MOVE, SON_NEW, SON_RUN=64 };
typedef struct {
    uint16_t w,h;int8_t dx,dy;uint8_t fresh;
    uint16_t last[SON_MAX_W*SON_MAX_H],now[SON_MAX_W*SON_MAX_H];
} SonPicture;
static inline void son_reset(SonPicture *p){p->w=p->h=0;p->dx=p->dy=0;p->fresh=1;}
/* A frame of the frontend's into p->now, by whole steps, at most 512x480.
 * format: 0 0RGB1555, 1 XRGB8888, 2 RGB565 (libretro's numbers). 0: no picture. */
static inline int son_take(SonPicture *p,const void *data,unsigned w,unsigned h,size_t pitch,unsigned format){
    if(!data||w<8u||h<8u)return 0;
    const unsigned sx=(w+SON_MAX_W-1u)/SON_MAX_W,sy=(h+SON_MAX_H-1u)/SON_MAX_H;
    const unsigned ow=w/sx&~7u,oh=h/sy&~7u;
    if(!ow||!oh)return 0;
    if(ow!=p->w||oh!=p->h){p->w=(uint16_t)ow;p->h=(uint16_t)oh;p->fresh=1;}
    for(unsigned y=0;y<oh;y++){
        const uint8_t *row=(const uint8_t*)data+(size_t)y*sy*pitch;uint16_t *o=p->now+(size_t)y*ow;
        if(format==2u&&sx==1u)memcpy(o,row,ow*2u);
        else if(format==1u){const uint32_t *s=(const uint32_t*)(const void*)row;
            for(unsigned x=0;x<ow;x++){const uint32_t c=s[x*sx];o[x]=(uint16_t)((c>>8&0xF800u)|(c>>5&0x07E0u)|(c>>3&0x1Fu));}}
        else{const uint16_t *s=(const uint16_t*)(const void*)row;
            for(unsigned x=0;x<ow;x++){const uint16_t c=s[x*sx];o[x]=format==2u?c:(uint16_t)((c<<1&0xFFC0u)|(c>>4&0x20u)|(c&0x1Fu));}}
    }
    return 1;
}
static inline int son_same(const uint16_t *a,const uint16_t *b,unsigned w){
    for(unsigned y=0;y<8u;y++)if(memcmp(a+(size_t)y*w,b+(size_t)y*w,16))return 0;
    return 1;
}
/* How well does the last picture, moved, fit? Samples of 16 pixels. */
static inline unsigned son_fit(const SonPicture *p,int dx,int dy){
    unsigned n=0;
    for(unsigned y=20;y+20u<p->h;y+=19u)for(unsigned x=24;x+40u<p->w;x+=48u){
        const int sx=(int)x+dx,sy=(int)y+dy;
        if(sx<0||sy<0||sx+16>(int)p->w||sy>=(int)p->h)continue;
        n+=!memcmp(p->now+(size_t)y*p->w+x,p->last+(size_t)sy*p->w+(size_t)sx,32);
    }
    return n;
}
static inline void son_motion(SonPicture *p){
    const int step=p->w>=512u?2:1,odx=p->dx,ody=p->dy;
    unsigned best=son_fit(p,0,0);
    const unsigned all=((p->h-40u)/19u+1u)*((p->w-64u)/48u+1u);
    p->dx=p->dy=0;
    if(p->w<96u||p->h<64u||best*8u>=all*7u)return;             /* it stands still */
    if(odx||ody){const unsigned n=son_fit(p,odx,ody);if(n>best){best=n;p->dx=(int8_t)odx;p->dy=(int8_t)ody;}if(n*2u>=all)return;}
    for(int dy=-6;dy<=6;dy++)for(int dx=-6;dx<=6;dx++){
        const unsigned n=son_fit(p,dx*step,dy*step);
        if(n>best){best=n;p->dx=(int8_t)(dx*step);p->dy=(int8_t)(dy*step);}
    }
}
/* p->now as a message; it becomes the last picture. The bytes used, 0 no room. */
static inline size_t son_encode(SonPicture *p,uint8_t *out,size_t cap){
    const unsigned w=p->w,h=p->h;size_t n=8;int run=-1;size_t run_at=0;
    if(!w||!h||cap<SON_VIDEO_MAX)return 0;
    if(p->fresh){memset(p->last,0,(size_t)w*h*2u);p->dx=p->dy=0;}else son_motion(p);
    out[0]=p->fresh;out[1]=(uint8_t)(w/8u);out[2]=(uint8_t)(h/8u);out[3]=(uint8_t)p->dx;out[4]=(uint8_t)p->dy;out[5]=out[6]=out[7]=0;
    for(unsigned by=0;by<h;by+=8u)for(unsigned bx=0;bx<w;bx+=8u){
        const uint16_t *b=p->now+(size_t)by*w+bx;const int mx=(int)bx+p->dx,my=(int)by+p->dy;
        int kind=SON_NEW;
        if(son_same(b,p->last+(size_t)by*w+bx,w))kind=SON_SKIP;
        else if((p->dx||p->dy)&&mx>=0&&my>=0&&mx+8<=(int)w&&my+8<=(int)h&&son_same(b,p->last+(size_t)my*w+(size_t)mx,w))kind=SON_MOVE;
        if(kind!=SON_NEW){
            if(run==kind&&out[run_at]>>2<SON_RUN-1)out[run_at]=(uint8_t)(out[run_at]+4u);
            else{run=kind;run_at=n;out[n++]=(uint8_t)kind;}
            continue;
        }
        run=-1;
        uint16_t pal[16];uint8_t ix[64];unsigned c=0,i=0;
        for(;i<64u;i++){
            const uint16_t v=b[(size_t)(i>>3)*w+(i&7u)];unsigned k=0;
            if(i&&v==pal[ix[i-1u]]){ix[i]=ix[i-1u];continue;}
            while(k<c&&pal[k]!=v)k++;
            if(k==c){if(c==16u)break;pal[c++]=v;}
            ix[i]=(uint8_t)k;
        }
        const unsigned bits=i<64u?16u:c==1u?0u:c==2u?1u:c<=4u?2u:4u;
        out[n++]=(uint8_t)(SON_NEW|(bits==16u?4u:bits==0u?0u:bits==1u?1u:bits==2u?2u:3u)<<2|(bits==4u?(c-1u)<<5&0xE0u:0u));
        if(bits==16u){for(unsigned y=0;y<8u;y++){memcpy(out+n,b+(size_t)y*w,16);n+=16;}continue;}
        if(bits==4u)out[n++]=(uint8_t)c;
        const unsigned colours=bits==0u?1u:bits==1u?2u:bits==2u?4u:c;
        while(c<colours)pal[c++]=0;
        memcpy(out+n,pal,colours*2u);n+=colours*2u;
        for(unsigned k=0,per=bits?8u/bits:0u;per&&k<64u;k+=per){
            unsigned v=0;for(unsigned q=0;q<per;q++)v|=(unsigned)ix[k+q]<<(q*bits);
            out[n++]=(uint8_t)v;
        }
    }
    memcpy(p->last,p->now,(size_t)w*h*2u);p->fresh=0;
    return n;
}
/* A message into p->last. 0: broken, nothing to be shown any more. */
static inline int son_decode(SonPicture *p,const uint8_t *in,size_t size){
    if(size<8u)return 0;
    const unsigned w=in[1]*8u,h=in[2]*8u;const int dx=(int8_t)in[3],dy=(int8_t)in[4];size_t n=8;
    if(!w||!h||w>SON_MAX_W||h>SON_MAX_H)return 0;
    if(in[0]){p->w=(uint16_t)w;p->h=(uint16_t)h;memset(p->last,0,(size_t)w*h*2u);}
    else if(w!=p->w||h!=p->h)return 0;
    unsigned run=0,kind=0;
    for(unsigned by=0;by<h;by+=8u)for(unsigned bx=0;bx<w;bx+=8u){
        uint16_t *o=p->now+(size_t)by*w+bx;
        if(!run){
            if(n>=size)return 0;
            const uint8_t op=in[n++];kind=op&3u;
            if(kind==SON_NEW){
                const unsigned form=op>>2&7u;
                if(form==4u){
                    if(size-n<128u)return 0;
                    for(unsigned y=0;y<8u;y++){memcpy(o+(size_t)y*w,in+n,16);n+=16;}
                    continue;
                }
                if(form>4u)return 0;
                const unsigned bits=form==3u?4u:form;unsigned c=form==0u?1u:form==1u?2u:4u;uint16_t pal[16]={0};
                if(form==3u){if(n>=size)return 0;c=in[n++];if(!c||c>16u)return 0;}
                if(size-n<c*2u+bits*8u)return 0;
                memcpy(pal,in+n,c*2u);n+=c*2u;
                for(unsigned k=0;k<64u;k++)
                    o[(size_t)(k>>3)*w+(k&7u)]=pal[bits?in[n+k*bits/8u]>>(k*bits&7u)&((1u<<bits)-1u):0u];
                n+=bits*8u;
                continue;
            }
            if(kind>SON_NEW)return 0;
            run=(op>>2)+1u;
        }
        run--;
        const int sx=(int)bx+(kind==SON_MOVE?dx:0),sy=(int)by+(kind==SON_MOVE?dy:0);
        if(sx<0||sy<0||sx+8>(int)w||sy+8>(int)h)return 0;
        for(unsigned y=0;y<8u;y++)memcpy(o+(size_t)y*w,p->last+((size_t)sy+y)*w+(size_t)sx,16);
    }
    if(run||n!=size)return 0;
    memcpy(p->last,p->now,(size_t)w*h*2u);
    return 1;
}
/* --- sound --- */
typedef struct { int16_t at[2];uint8_t step[2]; } SonSound;
static const int16_t son_steps[89]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
static inline int16_t son_sound_step(SonSound *s,unsigned ch,unsigned code){
    static const int8_t turn[8]={-1,-1,-1,-1,2,4,6,8};
    const int st=son_steps[s->step[ch]];int d=st>>3,v,i;
    if(code&1u)d+=st>>2;
    if(code&2u)d+=st>>1;
    if(code&4u)d+=st;
    v=s->at[ch]+(code&8u?-d:d);i=s->step[ch]+turn[code&7u];
    s->at[ch]=(int16_t)(v>32767?32767:v<-32768?-32768:v);s->step[ch]=(uint8_t)(i<0?0:i>88?88:i);
    return s->at[ch];
}
/* frames stereo samples: one byte each, after 6 bytes of where the sound stands. */
static inline size_t son_sound_pack(SonSound *s,const int16_t *in,size_t frames,uint8_t *out){
    memcpy(out,s->at,4);out[4]=s->step[0];out[5]=s->step[1];
    for(size_t i=0;i<frames;i++){
        unsigned byte=0;
        for(unsigned ch=0;ch<2u;ch++){
            int d=in[i*2u+ch]-s->at[ch];const int st=son_steps[s->step[ch]];unsigned c=0;
            if(d<0){c=8u;d=-d;}
            if(d>=st){c|=4u;d-=st;}
            if(d>=st>>1){c|=2u;d-=st>>1;}
            if(d>=st>>2)c|=1u;
            (void)son_sound_step(s,ch,c);byte|=c<<(ch*4u);
        }
        out[6u+i]=(uint8_t)byte;
    }
    return 6u+frames;
}
static inline size_t son_sound_unpack(const uint8_t *in,size_t size,int16_t *out,size_t cap){
    SonSound s;
    if(size<6u||size-6u>cap||in[4]>88u||in[5]>88u)return 0;
    memcpy(s.at,in,4);s.step[0]=in[4];s.step[1]=in[5];
    for(size_t i=0;i<size-6u;i++){out[i*2u]=son_sound_step(&s,0,in[6u+i]&15u);out[i*2u+1u]=son_sound_step(&s,1,in[6u+i]>>4);}
    return size-6u;
}
#endif
