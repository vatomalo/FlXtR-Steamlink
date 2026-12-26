#ifndef FLXTR_SOM_LOOK_HEADS_H
#define FLXTR_SOM_LOOK_HEADS_H
/* The look packs' word on the game's heads: which profile the ROM really drew,
 * and the views given or completed by hand (som_look_asset.h has the format).
 * Starts from the pack as it was read each time, so it can run again after a
 * reload. Used by play, the creator and the offline tool. */
#include "som_heads.h"
#include "som_look_asset.h"
static inline uint8_t som_look_head_role(char k){
    switch(k){
    case 'o':return 1;case 'h':return 2;case 'H':return 3;case 'g':return 4;case 'k':return 5;case 'K':return 6;
    case 'S':return 7;case 'w':return 15;default:return k>='0'&&k<='7'?(uint8_t)(16+k-'0'):0;
    }
}
static inline void som_look_heads_apply(SomHeadPack *p,const SomLookLibrary *l,SomHeadRig *rigs){
    for(unsigned i=0;i<p->count;i++){
        uint8_t *e=p->data+(size_t)i*SOM_HEAD_ENTRY;const uint8_t *raw=p->raw+(size_t)i*SOM_HEAD_ENTRY;
        memcpy(e,raw,SOM_HEAD_ENTRY);
        for(unsigned h=0;h<l->heads;h++)if(l->head[h].kind==e[0]&&l->head[h].onesided){
            /* the ROM's profile shows the open eye: it is right for that side, and the covered side has no picture */
            const unsigned lacks=l->head[h].covers==2u?SOM_RIG_RIGHT:SOM_RIG_LEFT;
            if(e[SOM_HEAD_FROM+lacks]!=SOM_HEAD_AUTHORED)e[SOM_HEAD_FROM+lacks]=SOM_HEAD_STANDIN;
        }
        for(unsigned h=0;h<l->heads;h++)if(l->head[h].kind==e[0]&&l->head[h].eyes){
            /* eyes the measurement missed: the hair sat too high or too low, and they were taken for hair (B7, 2026-12-26) */
            const int row=l->head[h].eyes;uint8_t *px=som_head_pixels(e,SOM_RIG_FRONT);
            e[SOM_HEAD_EYES+3u]=(uint8_t)row;
            if(e[SOM_HEAD_EYES+2u]==0xFFu)e[SOM_HEAD_EYES+2u]=8u;
            for(int y=row-1;y<=row+2&&y<(int)SOM_HEAD_SIZE;y++)for(int x=4;x<12;x++){
                const unsigned role=px[y*(int)SOM_HEAD_SIZE+x]&0x7Fu;
                if(role==1u||role>=15u)px[y*(int)SOM_HEAD_SIZE+x]&=0x7Fu;
            }
        }
        for(unsigned h=0;h<l->headviews;h++){
            const SomLookHeadView *v=&l->headview[h];
            if(v->kind!=e[0])continue;
            uint8_t *px=som_head_pixels(e,v->view);
            if(v->from!=v->view||v->flip){
                const uint8_t *src=raw+SOM_HEAD_PIXELS+v->from*256u;
                if(v->flip)som_head_flip(px,src);else memcpy(px,src,256u);
                int ex=0,ey=0;
                if(v->view&&som_head_eyes(raw,v->from,&ex,&ey)){
                    uint8_t *eye=v->view==SOM_RIG_LEFT?e+SOM_HEAD_LEFT_EYE:e+SOM_HEAD_EYES+2u*v->view;
                    eye[0]=(uint8_t)(v->flip?SOM_HEAD_SIZE-1-ex:ex);eye[1]=(uint8_t)ey;
                }
            }
            for(unsigned y=0;y<v->h;y++)for(unsigned x=0;x<v->w;x++){
                const char k=l->art[v->art+y*v->w+x];
                if(k!='.')px[(v->y+y)*16u+v->x+x]=k=='_'?0u:(uint8_t)(0x80u|som_look_head_role(k));
            }
            e[SOM_HEAD_FROM+v->view]=SOM_HEAD_AUTHORED;
        }
    }
    p->revision++;
    for(unsigned i=0;rigs&&i<p->count;i++){(void)som_head_rig_measure(som_head_entry(p,i),&rigs[i]);rigs[i].revision=p->revision;}
}
/* The views of a head that are not its own, a bit each (SOM_RIG_*). */
static inline unsigned som_head_standins(const uint8_t *e){
    unsigned m=0;
    for(unsigned v=0;e&&v<4u;v++)if(e[SOM_HEAD_FROM+v]==SOM_HEAD_STANDIN||e[SOM_HEAD_FROM+v]==SOM_HEAD_NONE)m|=1u<<v;
    return m;
}
#endif
