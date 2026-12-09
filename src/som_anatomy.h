#ifndef FLXTR_SOM_ANATOMY_H
#define FLXTR_SOM_ANATOMY_H
/* Shared, native-pixel anatomy coordinates for both creator and gameplay.
 * Coordinates are local to each unscaled sprite canvas.  Composition is
 * resolved before camera/viewport transforms and uses integer pixel centres.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { int16_t x,y; } SomAnatomyPoint;

typedef enum {
    SOM_BODY_BOY, SOM_BODY_GIRL, SOM_BODY_SPRITE, SOM_BODY_CUSTOM,
    SOM_BODY_COUNT
} SomBodyId;
typedef enum {
    SOM_FACE_UP, SOM_FACE_DOWN, SOM_FACE_RIGHT, SOM_FACE_LEFT,
    SOM_FACE_COUNT
} SomFacing;
typedef enum {
    SOM_ANIM_IDLE, SOM_ANIM_WALK, SOM_ANIM_RUN, SOM_ANIM_ATTACK_PREP,
    SOM_ANIM_ATTACK, SOM_ANIM_RECOVERY, SOM_ANIM_GUARD, SOM_ANIM_PARRY,
    SOM_ANIM_DODGE, SOM_ANIM_HIT, SOM_ANIM_KNOCKDOWN, SOM_ANIM_CAST,
    SOM_ANIM_JUMP, SOM_ANIM_TECHNIQUE, SOM_ANIM_VICTORY,
    SOM_ANIM_FAMILY_COUNT
} SomAnimationFamily;
typedef enum { SOM_RIG_SOURCE_TEMPLATE, SOM_RIG_SOURCE_INFERRED, SOM_RIG_SOURCE_AUTHORED } SomRigSource;

typedef struct {
    const char *asset_id;
    SomAnatomyPoint ground, pelvis, torso, neck[SOM_FACE_COUNT];
    SomAnatomyPoint shoulder_l[SOM_FACE_COUNT], shoulder_r[SOM_FACE_COUNT];
    SomAnatomyPoint hand_l[SOM_FACE_COUNT], hand_r[SOM_FACE_COUNT];
    uint8_t width,height,torso_length,shoulder_width,neck_width,head_profile,socket_source;
} SomBodyRig;

typedef struct {
    uint16_t asset_id; /* stable ROM kind ID, never the menu row */
    SomAnatomyPoint neck[SOM_FACE_COUNT],chin[SOM_FACE_COUNT],face_centre[SOM_FACE_COUNT];
    SomAnatomyPoint hair_min[SOM_FACE_COUNT],hair_max[SOM_FACE_COUNT];
    uint8_t width,height,profile,occlusion_mask,socket_source;
} SomHeadRig;

typedef struct {
    /* Optional hand-authored movement for an animation family/direction.
     * Keep absent entries stable at the body's base socket. */
    SomAnatomyPoint delta[SOM_ANIM_FAMILY_COUNT][SOM_FACE_COUNT];
    uint8_t present[SOM_ANIM_FAMILY_COUNT][SOM_FACE_COUNT];
} SomRigOverrides;

typedef struct { int x,y; } SomAnatomyOrigin;

/* Transform an authored point from source-local pixels into world pixels.
 * Mirroring changes the point with the geometry, including x==0 and width-1. */
static inline SomAnatomyPoint som_anatomy_transform(SomAnatomyPoint p,
        unsigned source_width,int mirror,int scale_num,int scale_den){
    SomAnatomyPoint out={0,0};
    int x=mirror?(int)source_width-1-(int)p.x:(int)p.x;
    if(scale_den<=0)scale_den=1;
    if(scale_num<0)scale_num=0;
    out.x=(int16_t)((x*scale_num+scale_den/2)/scale_den);
    out.y=(int16_t)(((int)p.y*scale_num+scale_den/2)/scale_den);
    return out;
}

/* Neck-socket attachment in one coordinate space.  The sprite origins are
 * independent; no head/body scale is silently applied by this operation. */
static inline SomAnatomyOrigin som_anatomy_attach(SomAnatomyOrigin body_origin,
        SomAnatomyPoint body_neck,SomAnatomyPoint head_neck){
    SomAnatomyOrigin out={body_origin.x+(int)body_neck.x-(int)head_neck.x,
                          body_origin.y+(int)body_neck.y-(int)head_neck.y};
    return out;
}

static inline SomAnatomyPoint som_anatomy_socket(const SomBodyRig *body,
        const SomRigOverrides *overrides,unsigned facing,unsigned animation){
    SomAnatomyPoint p={0,0};
    if(!body||facing>=SOM_FACE_COUNT)return p;
    p=body->neck[facing];
    if(overrides&&animation<SOM_ANIM_FAMILY_COUNT&&
       overrides->present[animation][facing]){
        p.x=(int16_t)(p.x+overrides->delta[animation][facing].x);
        p.y=(int16_t)(p.y+overrides->delta[animation][facing].y);
    }
    return p;
}

/* Find the body's exposed anatomical neck row in a composed native-pixel
 * canvas.  Palette roles, a bounded head band, and the face centre define the
 * search, so arms, weapon silhouettes, shadows, and transparent padding do
 * not become anchors.  The caller supplies the current frame canvas. */
static inline bool som_anatomy_skin_socket(const uint8_t *pixels,size_t pitch,
        unsigned width,unsigned height,unsigned body_id,int centre_x,int head_top,
        SomAnatomyPoint *socket,unsigned *row_width){
    if(row_width)*row_width=0;
    if(!pixels||!socket||body_id>=SOM_BODY_COUNT||pitch<width||!width||!height)return false;
    const int x0=centre_x-6<0?0:centre_x-6;
    const int x1=centre_x+6>=(int)width?(int)width-1:centre_x+6;
    const int y0=head_top+4<0?0:head_top+4;
    const int y1=head_top+20>=(int)height?(int)height-1:head_top+20;
    int best_y=-1,sum_x=0,count=0;
    for(int y=y0;y<=y1;y++)for(int x=x0;x<=x1;x++){
        const unsigned c=pixels[(size_t)y*pitch+(unsigned)x];
        const bool skin=body_id==SOM_BODY_BOY?c>=5u&&c<=7u:c==6u||c==7u;
        if(!skin)continue;
        if(y>best_y){best_y=y;sum_x=x;count=1;}
        else if(y==best_y){sum_x+=x;count++;}
    }
    if(!count)return false;
    socket->x=(int16_t)(sum_x/count);socket->y=(int16_t)best_y;
    if(row_width)*row_width=(unsigned)count;
    return true;
}

/* Stable body IDs and provisional standing templates. These are fallbacks,
 * not per-frame authored calibration. */
static const SomBodyRig som_body_rigs[SOM_BODY_COUNT]={
    {"native-boy",{8,28},{8,23},{8,17},{{8,12},{8,12},{8,12},{8,12}},
     {{3,14},{3,14},{3,14},{3,14}},{{13,14},{13,14},{13,14},{13,14}},
     {{2,19},{2,19},{2,19},{2,19}},{{14,19},{14,19},{14,19},{14,19}},16,28,11,10,4,0,SOM_RIG_SOURCE_TEMPLATE},
    {"native-girl",{8,28},{8,22},{8,17},{{8,12},{8,12},{8,12},{8,12}},
     {{3,14},{3,14},{3,14},{3,14}},{{13,14},{13,14},{13,14},{13,14}},
     {{2,19},{2,19},{2,19},{2,19}},{{14,19},{14,19},{14,19},{14,19}},16,28,10,10,4,1,SOM_RIG_SOURCE_TEMPLATE},
    {"native-sprite",{10,20},{10,15},{10,11},{{10,7},{10,7},{10,7},{10,7}},
     {{4,9},{4,9},{4,9},{4,9}},{{16,9},{16,9},{16,9},{16,9}},
     {{3,12},{3,12},{3,12},{3,12}},{{17,12},{17,12},{17,12},{17,12}},20,20,9,12,3,2,SOM_RIG_SOURCE_TEMPLATE},
    {"custom",{0,0},{0,0},{0,0},{{0,0},{0,0},{0,0},{0,0}},
     {{0,0},{0,0},{0,0},{0,0}},{{0,0},{0,0},{0,0},{0,0}},
     {{0,0},{0,0},{0,0},{0,0}},{{0,0},{0,0},{0,0},{0,0}},0,0,0,0,0,255,SOM_RIG_SOURCE_TEMPLATE}
};

#endif
