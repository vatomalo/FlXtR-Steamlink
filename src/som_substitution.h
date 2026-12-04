#ifndef FLXTR_SOM_SUBSTITUTION_H
#define FLXTR_SOM_SUBSTITUTION_H
/* Environmental Kawarimi (Steel and Shadow II, 8.1): when the Ninja's
 * armed substitution fires, a physical world object near him may take his
 * place. He appears where the object stood and the SAME object (same id,
 * contents, owner, flags) is moved to where he stood: no clone, no log.
 *
 * This file is the pure part: which objects may serve as an anchor and
 * which one is best. The proxy validates the terrain (open tiles, no exit,
 * no wall between), other objects and monsters, and moves the object.
 *
 * Compatible: on the ground on the hero's map and layer, intact or damaged,
 * drawn, MOVABLE, light enough, not a lidded / lockable container (a chest)
 * and not one of the game's own consumables lying around. A campfire is not
 * movable, so it never qualifies. */
#include <stdint.h>
#include "som_world_objects.h"

#define SOM_SUBST_REACH 80        /* px: farthest anchor from the hero's feet */
#define SOM_SUBST_MIN 20          /* px: nearer is no escape (and the feet would overlap) */
#define SOM_SUBST_FOE_CLEAR 28    /* px: the anchor must be at least this far from the attacker */
#define SOM_SUBST_MAX_WEIGHT 150u /* a barrel (140) or crate (120) yes, a chest (180) no */
#define SOM_SUBST_MAX 8u          /* candidates the proxy validates, best first */

enum {
    SOM_SUBST_OK,
    SOM_SUBST_NOT_ON_GROUND,
    SOM_SUBST_OTHER_MAP,
    SOM_SUBST_OTHER_LAYER,
    SOM_SUBST_UNDRAWN,
    SOM_SUBST_IMMOVABLE,
    SOM_SUBST_TOO_HEAVY,
    SOM_SUBST_LIDDED,
    SOM_SUBST_NATIVE_ITEM,
    SOM_SUBST_REASONS
};
static const char *const som_subst_reason_names[SOM_SUBST_REASONS]={
    "ok","not on the ground","other map","other layer","not drawn","immovable",
    "too heavy","lidded container","consumable"};

static inline unsigned som_subst_compatible(const SomWorldObject *o,unsigned map,unsigned layer){
    if(!som_obj_on_ground(o))return SOM_SUBST_NOT_ON_GROUND;
    if(o->map!=map)return SOM_SUBST_OTHER_MAP;
    if(o->layer!=layer)return SOM_SUBST_OTHER_LAYER;
    if(o->undrawn)return SOM_SUBST_UNDRAWN;
    const SomObjDef *d=som_obj_def(o->kind);
    if(!(d->caps&SOM_OBJ_MOVABLE))return SOM_SUBST_IMMOVABLE;
    if(d->weight>SOM_SUBST_MAX_WEIGHT)return SOM_SUBST_TOO_HEAVY;
    if((d->caps&(SOM_OBJ_LIDDED|SOM_OBJ_LOCKABLE))||(o->flags&SOM_OBJF_LOCKED))return SOM_SUBST_LIDDED;
    if(d->caps&SOM_OBJ_NATIVE_ITEM)return SOM_SUBST_NATIVE_ITEM;
    return SOM_SUBST_OK;
}

/* The Kusarigama's chain can drag it (Steel and Shadow II 8.3): like a
 * substitution anchor, but a lidded container or a consumable lying around
 * may be pulled too, if light enough (a chest is not: too heavy). */
static inline unsigned som_chain_pull_compatible(const SomWorldObject *o,unsigned map,unsigned layer){
    const unsigned r=som_subst_compatible(o,map,layer);
    return r==SOM_SUBST_LIDDED||r==SOM_SUBST_NATIVE_ITEM?SOM_SUBST_OK:r;
}

/* Score of an anchor at (ox,oy) for a hero at (hx,hy) escaping an attacker
 * at (fx,fy) (has_foe 0: the escape direction (ex,ey) alone counts).
 * Negative: not usable. Larger is better: farther from the attacker, on
 * the escape side, then nearer the hero. */
static inline long som_subst_score(int32_t hx,int32_t hy,int32_t ox,int32_t oy,
                                   int has_foe,int32_t fx,int32_t fy,int ex,int ey){
    const long dx=ox-hx,dy=oy-hy;
    const long d2=dx*dx+dy*dy;
    if(d2<(long)SOM_SUBST_MIN*SOM_SUBST_MIN||d2>(long)SOM_SUBST_REACH*SOM_SUBST_REACH)return -1;
    long score=0;
    if(has_foe){
        const long ax=ox-fx,ay=oy-fy,bx=hx-fx,by=hy-fy;
        if(ax*ax+ay*ay<(long)SOM_SUBST_FOE_CLEAR*SOM_SUBST_FOE_CLEAR)return -1;
        const long away=dx*bx+dy*by;         /* > 0: away from him, 0: sideways */
        if(away<0)return -1;                 /* never toward (or past) the attacker */
        const long b=(bx<0?-bx:bx)+(by<0?-by:by);
        score+=b?away*64/b:0;
    }
    const long along=dx*ex+dy*ey;            /* escape side first */
    if(along<0&&!has_foe)return -1;
    score+=along*64;
    score+=(long)SOM_SUBST_REACH*SOM_SUBST_REACH-d2;
    return score;
}

/* The usable candidates of `in` (n), best first, into `out` (at most max).
 * Ties keep the lower id first, so the choice does not depend on slots. */
static inline unsigned som_subst_rank(SomWorldObject *const *in,unsigned n,unsigned map,unsigned layer,
                                      int32_t hx,int32_t hy,int has_foe,int32_t fx,int32_t fy,
                                      int ex,int ey,SomWorldObject **out,unsigned max){
    long score[SOM_SUBST_MAX];
    unsigned got=0;
    if(max>SOM_SUBST_MAX)max=SOM_SUBST_MAX;
    for(unsigned i=0;i<n;i++){
        SomWorldObject *o=in[i];
        if(!o||som_subst_compatible(o,map,layer)!=SOM_SUBST_OK)continue;
        const long s=som_subst_score(hx,hy,o->x,o->y,has_foe,fx,fy,ex,ey);
        if(s<0)continue;
        unsigned at=got;
        while(at>0&&(score[at-1]<s||(score[at-1]==s&&out[at-1]->id>o->id)))at--;
        if(at>=max)continue;
        const unsigned last=got<max?got:max-1u;
        for(unsigned k=last;k>at;k--){out[k]=out[k-1];score[k]=score[k-1];}
        out[at]=o;score[at]=s;
        if(got<max)got++;
    }
    return got;
}

/* The exchange itself: the object stands where the hero stood. Identity,
 * contents (children keep `parent` = this id), owner, flags and durability
 * are untouched; only the place changes. */
static inline void som_subst_place(SomWorld *w,SomWorldObject *o,int32_t x,int32_t y){
    o->x=x;o->y=y;
    o->shake_until=0;
    som_world_touch(w);
}
#endif
