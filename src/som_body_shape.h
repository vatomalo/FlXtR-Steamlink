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
} SomBodyShaped;
#define SOM_BODY_WAYS 24u
typedef struct { SomBodyShaped entry[3][SOM_BODY_WAYS];unsigned next[3];unsigned long hits,misses; } SomBodyCache;
typedef struct { int row[SOM_EDIT_BOX],wide[SOM_EDIT_BOX],axis,front; } SomBodyWarp;   /* front: 0 facing us or away, 1 right, -1 left */

static inline void som_body_warp_make(const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,const SomFrameRig *r,const SomLookSockets *s,const int8_t shape[SOM_SH_COUNT],SomBodyWarp *w){
    const int m=SOM_EDIT_MARGIN,neck=r->neck.y+m,pelvis=r->pelvis.y+m,ground=r->ground.y+m;
    const int torso_cut=(neck+pelvis+1)/2,leg_cut=pelvis+2;
    int torso=shape[SOM_SH_TORSO],legs=shape[SOM_SH_LEG_LENGTH],nk=shape[SOM_SH_NECK];
    const int leg_room=ground-pelvis-4,torso_room=pelvis-neck-4;            /* crouched or sitting: what is there to take or stretch */
    if(legs<0&&-legs>leg_room)legs=leg_room>0?-leg_room:0;
    if(legs>0&&leg_room<1)legs=0;
    if(torso<0&&-torso>torso_room)torso=torso_room>0?-torso_room:0;
    if(torso>0&&torso_room<1)torso=0;
    int face=neck;                                     /* the last row of the face: a bowed head's eyes lie below its neck */
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)
        if(y+m>face&&som_rig_class_at(&up[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y)==SOM_PX_EYE)face=y+m;
    if(face>neck)nk=torso=0;
    if(nk<0){                                          /* a neck is there to take: not an eye of a bowed head, not the lap */
        if(torso_room<0||r->eye.y+2>=r->neck.y)nk=0;
        for(int x=0;x<SOM_RIG_BOX;x++)if(r->neck.y<0||r->neck.y>=SOM_RIG_BOX||
            som_rig_class_at(&up[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,r->neck.y)==SOM_PX_EYE){nk=0;break;}
    }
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
    SomFrameRig rig;SomLookSockets sockets;static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];
    if(!som_rig_measure_upright(img,who,hint,&rig,up))return NULL;
    SomBodyShaped *e=&cache->entry[who][cache->next[who]++%SOM_BODY_WAYS];
    e->key=0;
    som_look_sockets((const uint8_t(*)[SOM_RIG_BOX])up,who,&rig,&sockets);
    SomBodyWarp w;som_body_warp_make((const uint8_t(*)[SOM_RIG_BOX])up,who,&rig,&sockets,shape,&w);
    static uint8_t plain[SOM_EDIT_BOX][SOM_EDIT_BOX],worn[SOM_EDIT_BOX][SOM_EDIT_BOX];
    memset(plain,0,sizeof(plain));
    for(int y=0;y<SOM_RIG_BOX;y++)memcpy(plain[y+SOM_EDIT_MARGIN]+SOM_EDIT_MARGIN,img[y],SOM_RIG_BOX);
    memcpy(worn,plain,sizeof(worn));
    if(hair)for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)if(hair->px[y][x]!=0xFFu)worn[y][x]=hair->px[y][x];
    som_body_apply(&w,rig.orient,plain);som_body_apply(&w,rig.orient,worn);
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
    e->key=key;
    return e;
}
#endif
