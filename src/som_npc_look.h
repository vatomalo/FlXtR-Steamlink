#ifndef FLXTR_SOM_NPC_LOOK_H
#define FLXTR_SOM_NPC_LOOK_H
/* A villager in the game's own picture, recoloured and with what suits it.
 *
 * The picture's colours are read as the boy's (hair 2-4, skin 5-7, clothes
 * 11-14, white 15) and dressed by the party's own compositor
 * (som_look_comp.h), so every asset, socket and rule is the same. The game's
 * pixels stay the game's: hair, skin and cloth are repainted where they show,
 * no silhouette is cut, so there are no builds and no other hairstyles here:
 * those are for people with a human body (som_char_render.h). Which kinds, and
 * what each colour of their palette is, is data: assets/characters/bodies. */
#include <ctype.h>
#include "som_look_comp.h"
typedef struct {
    SomAppearance look;                   /* items and eyes */
    SomLookColour hair,skin,cloth[2];     /* on the kind's own colours */
} SomNpcPerson;
#define SOM_NPC_PIXELS 900u
typedef struct { int8_t x,y;uint8_t r,g,b,native; } SomNpcPixel;     /* native: the game's colour under it, 0 none */
typedef struct { unsigned n;SomNpcPixel px[SOM_NPC_PIXELS]; } SomNpcFrame;
/* Dresses a picture in its own colours. `pal`: its sixteen live ones; role: what colours 1-15 are (o outline, h hair,
 * s skin, c and d clothes, x left as it is, w white). 1: something changed. */
static inline int som_npc_dress(const uint8_t raw[SOM_RIG_BOX][SOM_RIG_BOX],const uint8_t pal[32],const char *role,unsigned hint,unsigned sway,
                                const SomNpcPerson *p,const SomLookLibrary *lib,SomNpcFrame *f){
    static SomLookCache cache;                             /* only its working space: the caller keeps finished pictures */
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
    f->n=0;
    if(!role||strlen(role)!=15u)return 0;
    /* dark to light within each part */
    uint8_t rgb[16][3],as[16]={0},mine[32]={0},want[16][3];uint8_t luma[16],paint[16]={0};
    for(unsigned c=0;c<16u;c++){som_look_pal_rgb(pal,c,rgb[c]);luma[c]=(uint8_t)som_look_luma(rgb[c]);memcpy(want[c],rgb[c],3);}
    for(unsigned c=1;c<16u;c++){
        const char part=(char)tolower((unsigned char)role[c-1u]);
        unsigned below=0,all=0;
        for(unsigned i=1;i<16u;i++)if(tolower((unsigned char)role[i-1u])==part){all++;below+=luma[i]<luma[c]||(luma[i]==luma[c]&&i<c);}
        const unsigned third=all>1u?below*2u/(all-1u):1u;
        as[c]=(uint8_t)(part=='o'?1u:part=='h'?2u+third:part=='s'?(all==2u?6u+below:5u+third):part=='w'?15u:part=='d'?13u:11u+(third>1u));
        const SomLookColour *to=part=='h'?&p->hair:part=='s'?&p->skin:part=='c'?&p->cloth[0]:part=='d'?&p->cloth[1]:NULL;
        if(!to||!to->set)continue;
        uint8_t ramp[3][3];som_look_ramp(to,ramp);
        memcpy(want[c],ramp[all==1u?1u:all==2u?(below?2u:0u):third],3);paint[c]=1;
    }
    int any=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){const unsigned c=raw[y][x]&15u;img[y][x]=as[c];any|=c!=0;}
    if(!any)return 0;
    for(unsigned c=1;c<16u;c++){                            /* the boy's sixteen as this person's (repainted ones included) */
        const unsigned v=(want[c][0]>>3)|(unsigned)(want[c][1]>>3)<<5|(unsigned)(want[c][2]>>3)<<10;
        mine[2u*as[c]]=(uint8_t)v;mine[2u*as[c]+1u]=(uint8_t)(v>>8);
    }
    static uint8_t seen[SOM_EDIT_BOX][SOM_EDIT_BOX];memset(seen,0,sizeof(seen));
    if(som_look_active(lib,&p->look)){
        SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])img,NULL,mine,&p->look,lib,0u,hint,0u,sway,255u,NULL};
        memset(cache.known,0,sizeof(cache.known));
        const SomLookFrame *d=som_look_dress(&cache,&in,0);
        for(unsigned i=0;d&&i<d->n&&f->n<SOM_NPC_PIXELS;i++){
            const SomLookPixel *q=&d->px[i];
            const int in_box=q->x>=0&&q->y>=0&&q->x<SOM_RIG_BOX&&q->y<SOM_RIG_BOX;
            f->px[f->n++]=(SomNpcPixel){q->x,q->y,q->r,q->g,q->b,(uint8_t)(in_box?raw[q->y][q->x]&15u:0u)};
            seen[q->y+SOM_EDIT_MARGIN][q->x+SOM_EDIT_MARGIN]=1;
        }
    }
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        const unsigned c=raw[y][x]&15u;
        if(!c||!paint[c]||seen[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]||f->n>=SOM_NPC_PIXELS)continue;
        f->px[f->n++]=(SomNpcPixel){(int8_t)x,(int8_t)y,want[c][0],want[c][1],want[c][2],(uint8_t)c};
    }
    return f->n!=0;
}
#endif
