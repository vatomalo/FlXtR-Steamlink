#ifndef FLXTR_SOM_BODY_SHAPE_H
#define FLXTR_SOM_BODY_SHAPE_H
/* Body profiles: a hero picture with whole pixel rows and columns put in or
 * taken out where they do not hurt - the middle of the chest, the thighs,
 * the neck, the body's own axis - so outlines, faces, hands and feet stay
 * the pixels they were. The feet stay on their ground, the head on its neck.
 * It is a drawing only: position, reach and collision are the game's.
 *
 * In: the picture and the hairstyle's edit of it. Out: the shaped picture
 * (its canvas starts sx, sy further up-left) and one edit that turns the
 * game's sprite into it, through the same tiles and paint as a hairstyle.
 * Play and the creator both call som_body_shape. */
#include "som_look_comp.h"

typedef struct {
    uint64_t key;
    int sx,sy;
    uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
    SomHairEdit edit;
    SomFrameRig rig;                      /* the picture's own rig, moved with its pixels */
} SomBodyShaped;
#define SOM_BODY_WAYS 24u
typedef struct { SomBodyShaped entry[3][SOM_BODY_WAYS];unsigned next[3];unsigned long hits,misses; } SomBodyCache;
typedef struct { int row[SOM_EDIT_BOX],wide[SOM_EDIT_BOX],axis,front; } SomBodyWarp;   /* front: 0 facing us or away, 1 right, -1 left */

static inline void som_body_warp_make(const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],const uint8_t at[SOM_RIG_BOX][SOM_RIG_BOX],const SomFrameRig *r,const SomLookSockets *s,const int8_t shape[SOM_SH_COUNT],SomBodyWarp *w){
    const int m=SOM_EDIT_MARGIN,neck=r->neck.y+m,pelvis=r->pelvis.y+m,ground=r->ground.y+m;
    const int torso_cut=(neck+pelvis+1)/2,leg_cut=pelvis+2;
    int torso=shape[SOM_SH_TORSO],legs=shape[SOM_SH_LEG_LENGTH],nk=shape[SOM_SH_NECK];
    const int leg_room=ground-pelvis-4,torso_room=pelvis-neck-4;            /* crouched or sitting: what is there to take or stretch */
    if(legs<0&&-legs>leg_room)legs=leg_room>0?-leg_room:0;
    if(legs>0&&leg_room<1)legs=0;
    if(torso<0&&-torso>torso_room)torso=torso_room>0?-torso_room:0;
    if(torso>0&&torso_room<1)torso=0;
    int face=neck,eyes=0;                              /* the last row of the face: a bowed head's eyes lie below its neck */
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)
        if(up[y][x]==15u&&at[y][x]==SOM_PT_FACE&&y+m>eyes)eyes=y+m;
    if(eyes>face){face=eyes;nk=torso=0;}
    if(nk<0&&(torso_room<0||eyes+2>=neck))nk=0;        /* the row taken is the one above the neck: not an eye, nor the skin under it */
    int y=SOM_EDIT_BOX-1;
    for(int from=SOM_EDIT_BOX-1;y>=0;){
        w->row[y--]=from;
        const int d=from==leg_cut?legs:from==torso_cut?torso:from==neck?nk:0;
        for(int k=0;k<d&&y>=0;k++)w->row[y--]=from;
        from-=1+(d<0?-d:0);
        if(from<0)while(y>=0)w->row[y--]=-1;
    }
    /* widths by zone of the source row, never more than one pixel from the row above */
    int zone[SOM_EDIT_BOX];
    for(int i=0;i<SOM_EDIT_BOX;i++)
        zone[i]=i<=face?0:i<=neck+4&&i<=pelvis?shape[SOM_SH_SHOULDERS]:i<=pelvis?shape[SOM_SH_WAIST]:i<=pelvis+2?shape[SOM_SH_HIPS]:shape[SOM_SH_LEGS];
    for(int i=1;i<SOM_EDIT_BOX;i++){if(zone[i]>zone[i-1]+1)zone[i]=zone[i-1]+1;if(zone[i]<zone[i-1]-1)zone[i]=zone[i-1]-1;}
    for(int i=0;i<SOM_EDIT_BOX;i++)w->wide[i]=w->row[i]<0?0:zone[w->row[i]];
    w->axis=((s->x2[SOM_LK_WAIST][0]+1)>>1)+m;
    w->front=r->view==SOM_RIG_RIGHT?1:r->view==SOM_RIG_LEFT?-1:0;
}
static inline unsigned som_body_from(const SomBodyWarp *w,const uint8_t from[SOM_EDIT_BOX][SOM_EDIT_BOX],int x,int y){
    if(w->row[y]<0)return 0;
    const int d=w->wide[y],a=d<0?-d:d,sign=d<0?-1:1;
    /* seen from the side a body has a chest and a back: the first pixel is the chest's */
    const int near=w->front?sign*((a+1)/2):d,far=w->front?sign*(a/2):d;
    const int right=w->front>=0?near:far,left=w->front>=0?far:near;
    int sx;
    if(x<w->axis){sx=x+left;if(sx>=w->axis)sx=w->axis-1;}
    else{sx=x-right;if(sx<w->axis)sx=w->axis;}
    return sx<0||sx>=SOM_EDIT_BOX?0u:from[w->row[y]][sx];
}
static inline void som_body_point(const SomBodyWarp *w,SomAnatomyPoint *p,int16_t *x2){
    const int m=SOM_EDIT_MARGIN,x=p->x+m;int y=p->y+m,at=-1;
    for(int i=0;i<SOM_EDIT_BOX;i++)if(w->row[i]>=0&&w->row[i]<=y)at=i;         /* a row taken out: the one above it */
    if(at<0)return;
    y=at;
    const int d=w->wide[y],a=d<0?-d:d,sign=d<0?-1:1,near=w->front?sign*((a+1)/2):d,far=w->front?sign*(a/2):d;
    const int right=w->front>=0?near:far,left=w->front>=0?far:near;
    int nx=x<w->axis-1?x-left:x>w->axis?x+right:x;                           /* the middle stays the middle */
    if(x2)*x2=(int16_t)(*x2+2*(nx-x));
    p->x=(int16_t)(nx-m);p->y=(int16_t)(y-m);
}
static inline void som_body_rig(const SomBodyWarp *w,SomFrameRig *r){
    SomAnatomyPoint *pts[]={&r->crown,&r->eye,&r->chin,&r->ground,&r->pelvis,&r->shoulder_l,&r->shoulder_r,&r->hand_l,&r->hand_r,&r->grip,&r->eye_l,&r->eye_r};
    som_body_point(w,&r->skull,&r->skull2);som_body_point(w,&r->neck,&r->neck2);
    for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++)som_body_point(w,pts[i],NULL);
}
static inline void som_body_apply(const SomBodyWarp *w,unsigned turn,uint8_t c[SOM_EDIT_BOX][SOM_EDIT_BOX]){
    static uint8_t up[SOM_EDIT_BOX][SOM_EDIT_BOX],out[SOM_EDIT_BOX][SOM_EDIT_BOX];
    som_rig_turn_image(&c[0][0],&up[0][0],SOM_EDIT_BOX,turn);
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)out[y][x]=(uint8_t)som_body_from(w,(const uint8_t(*)[SOM_EDIT_BOX])up,x,y);
    som_rig_turn_image(&out[0][0],&c[0][0],SOM_EDIT_BOX,(4u-turn)&3u);
}
/* salt: whatever else the hairstyle's edit depends on (its id, the palette). NULL: the body as it is. */
static inline const SomBodyShaped *som_body_shape(SomBodyCache *cache,const int8_t shape[SOM_SH_COUNT],unsigned who,unsigned hint,
                                                  const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],const SomHairEdit *hair,uint64_t salt){
    if(who>2u)return NULL;
    uint64_t key=som_rig_fingerprint(&img[0][0],SOM_RIG_BOX*SOM_RIG_BOX,who)^salt*7u;
    for(unsigned i=0;i<SOM_SH_COUNT;i++){key^=(uint8_t)shape[i];key*=1099511628211ull;}
    key^=hint|(hair?0x100u:0u);key*=1099511628211ull;key=key?key:1u;
    for(unsigned i=0;i<SOM_BODY_WAYS;i++)if(cache->entry[who][i].key==key){cache->hits++;return &cache->entry[who][i];}
    cache->misses++;
    SomFrameRig rig;SomLookSockets sockets;static SomRigParts parts;
    static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],at[SOM_RIG_BOX][SOM_RIG_BOX],lies[SOM_RIG_BOX][SOM_RIG_BOX];
    if(!som_rig_measure_parts(img,who,hint,&rig,up,&parts))return NULL;
    SomBodyShaped *e=&cache->entry[who][cache->next[who]++%SOM_BODY_WAYS];
    e->key=0;
    /* the body is cut across itself: in the frame it stands in, not its head's */
    const unsigned turn=rig.torso,k=(turn-rig.orient)&3u;
    som_rig_turn_image(&up[0][0],&lies[0][0],SOM_RIG_BOX,k);som_rig_turn_image(&parts.at[0][0],&at[0][0],SOM_RIG_BOX,k);
    som_rig_turn_rig(&rig,k);
    memset(&sockets,0,sizeof(sockets));som_look_sockets_of(0,(const uint8_t(*)[SOM_RIG_BOX])at,who,&rig,&sockets);
    SomBodyWarp w;som_body_warp_make((const uint8_t(*)[SOM_RIG_BOX])lies,(const uint8_t(*)[SOM_RIG_BOX])at,&rig,&sockets,shape,&w);
    static uint8_t plain[SOM_EDIT_BOX][SOM_EDIT_BOX],worn[SOM_EDIT_BOX][SOM_EDIT_BOX];
    memset(plain,0,sizeof(plain));
    for(int y=0;y<SOM_RIG_BOX;y++)memcpy(plain[y+SOM_EDIT_MARGIN]+SOM_EDIT_MARGIN,img[y],SOM_RIG_BOX);
    memcpy(worn,plain,sizeof(worn));
    if(hair)for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)if(hair->px[y][x]!=0xFFu)worn[y][x]=hair->px[y][x];
    som_body_apply(&w,turn,plain);som_body_apply(&w,turn,worn);
    /* the canvas moves so that the grown picture still starts inside it */
    int l=SOM_EDIT_BOX,t=SOM_EDIT_BOX;
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)if(plain[y][x]){if(x<l)l=x;if(y<t)t=y;}
    e->sx=l<SOM_EDIT_MARGIN?SOM_EDIT_MARGIN-l:0;e->sy=t<SOM_EDIT_MARGIN?SOM_EDIT_MARGIN-t:0;
    memset(e->img,0,sizeof(e->img));memset(&e->edit,0,sizeof(e->edit));
    e->edit.any=e->edit.full=1;
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        const int fx=x-e->sx,fy=y-e->sy,nx=fx-SOM_EDIT_MARGIN,ny=fy-SOM_EDIT_MARGIN;
        const int in=fx>=0&&fy>=0;
        const unsigned v=in?worn[fy][fx]:0u,p=in?plain[fy][fx]:0u;
        const unsigned was=nx>=0&&ny>=0&&nx<SOM_RIG_BOX&&ny<SOM_RIG_BOX?img[ny][nx]:0u;
        const int ix=x-SOM_EDIT_MARGIN,iy=y-SOM_EDIT_MARGIN;
        if(ix>=0&&iy>=0&&ix<SOM_RIG_BOX&&iy<SOM_RIG_BOX)e->img[iy][ix]=(uint8_t)p;
        e->edit.px[y][x]=v?(uint8_t)v:was||p?0u:0xFFu;
    }
    som_body_rig(&w,&rig);som_rig_turn_rig(&rig,4u-turn);           /* every socket went where its pixel went */
    e->rig=rig;som_rig_shift(&e->rig,e->sx,e->sy);
    e->key=key;
    return e;
}
#endif
