#ifndef FLXTR_SOM_HAT_FIT_H
#define FLXTR_SOM_HAT_FIT_H
/* A hat presses the hair down. Hats were drawn on top of the hairstyle, so
 * spikes, loops and puffs stood above and beside them, and hoods and caps were
 * only dyed hair (player, 2026-12-26: "some hats look weird").
 *
 *   tuck N      hair is gone from N rows over the eyes upward; what shows
 *               beside the brim slopes away from under it
 *   tuck all    all hair is inside (a hood): the bare head, and the hood's own
 *               drawing over it
 *
 * The result is a hairstyle edit like any other (som_hair_styles.h), so the
 * sprite tiles, the body shapes, the creator and the villagers show the same. */
#include "som_hair_styles.h"
#include "som_look_asset.h"
#define SOM_HAT_WAYS 8u
typedef struct { uint8_t valid,none;uint64_t key;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];SomHairEdit edit; } SomHatEntry;
typedef struct { SomHatEntry e[3][SOM_HAT_WAYS];unsigned next[3];unsigned long hits,misses; } SomHatCache;
/* The hat that presses this look's hair, or NULL. */
static inline const SomLookAsset *som_hat_of(const SomLookLibrary *lib,const SomAppearance *a){
    if(!lib||!a||!a->item[SOM_LS_HEAD].id[0])return NULL;
    const int at=som_look_find(lib,a->item[SOM_LS_HEAD].id);
    return at>=0&&lib->asset[at].tuck?&lib->asset[at]:NULL;
}
/* Is (x, y) of the upright picture above the hat's edge? Beside the head the edge falls away. */
static inline int som_hat_over(const SomLookAsset *hat,const SomFrameRig *r,int x,int y){
    if(hat->tuck==SOM_TUCK_ALL)return 1;
    const int head2=r->view==SOM_RIG_RIGHT?r->skull2-2:r->view==SOM_RIG_LEFT?r->skull2+2:r->skull2;
    const int off=(abs(2*x-head2)>>1)-7;
    return y<r->skull.y-(int)hat->tuck+(off>0?off:0);
}
/* hair: the hairstyle's edit on this picture (NULL: his own hair). salt: what made it, and the colours it was fitted to.
 * NULL: nothing to change, use hair. */
static inline const SomHairEdit *som_hat_press(SomHatCache *cache,const SomLookAsset *hat,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],
                                               unsigned facing,const SomHairEdit *hair,uint64_t salt){
    if(!hat||who>2u)return NULL;
    uint64_t key=(salt^facing)*1099511628211ull;
    for(const char *c=hat->id;*c;c++){key^=(uint8_t)*c;key*=1099511628211ull;}
    for(unsigned i=0;i<SOM_HAT_WAYS;i++){
        const SomHatEntry *e=&cache->e[who][i];
        if(e->valid&&e->key==key&&!memcmp(e->img,img,sizeof(e->img))){cache->hits++;return e->none?NULL:&e->edit;}
    }
    cache->misses++;
    SomHatEntry *e=&cache->e[who][cache->next[who]++%SOM_HAT_WAYS];
    memcpy(e->img,img,sizeof(e->img));e->key=key;e->valid=1;e->none=0;
    if(hat->tuck==SOM_TUCK_ALL){
        if(som_hair_style_edit(SOM_OWN_BALD,who,img,0,0,facing,&e->edit))return &e->edit;
        e->none=1;return NULL;
    }
    static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;static SomHairEdit t;SomFrameRig r;
    if(!som_rig_measure_parts(img,who,som_rig_hint(facing),&r,up,&q)||r.hidden){e->none=1;return NULL;}
    if(hair)som_edit_turn(hair,&t,r.orient);
    else{memset(&t,0,sizeof(t));memset(t.px,0xFF,sizeof(t.px));}
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        const int ux=x-SOM_EDIT_MARGIN,uy=y-SOM_EDIT_MARGIN;
        const int in=ux>=0&&uy>=0&&ux<SOM_RIG_BOX&&uy<SOM_RIG_BOX;
        const unsigned at=in?q.at[uy][ux]:SOM_PT_NONE;
        const int his=in&&(at==SOM_PT_HAIR||at==SOM_PT_HAIRLINE||at==SOM_PT_BAND);
        if(t.px[y][x]==0xFFu?!his:!t.px[y][x])continue;
        if(som_hat_over(hat,&r,ux,uy)){t.px[y][x]=0;t.any=1;}
        else if(som_hat_over(hat,&r,ux,uy-1)){t.px[y][x]=2u;t.any=1;}        /* the shadow under the edge */
    }
    if(r.orient)som_edit_turn(&t,&e->edit,4u-r.orient);else e->edit=t;
    e->edit.x0=e->edit.y0=-SOM_EDIT_MARGIN;
    if(!e->edit.any){e->none=1;return NULL;}
    return &e->edit;
}
/* What made a look's hair on a picture: its style, and the colours a borrowed head was matched to. */
static inline uint64_t som_hat_salt(const SomAppearance *a,const uint8_t *pal){
    uint64_t salt=1469598103934665603ull;
    for(const char *c=a->hair;*c;c++){salt^=(uint8_t)*c;salt*=1099511628211ull;}
    for(unsigned i=0;pal&&i<32u;i++){salt^=pal[i];salt*=1099511628211ull;}
    return salt;
}
#endif
