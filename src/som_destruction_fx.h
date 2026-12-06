#ifndef FLXTR_SOM_DESTRUCTION_FX_H
#define FLXTR_SOM_DESTRUCTION_FX_H
/* Drawing world objects and their destruction (som_world_objects.h).
 *
 * The native game has no debris animation to borrow: its grass, bush and
 * rock cuts swap the map tile and play a sound, and no sprite appears
 * (measured 2026-12-02: OAM identical, frame by frame, between a cut and a
 * no-cut swing; the player saw the same). So a broken object comes apart in
 * its own native pixels: the picture is cut into 4 x 4 chips that fly out
 * and fall, coloured through the material's ramp (som_materials.h), and
 * thin out over the last frames. The ramp belongs to the effect only; no
 * palette of the game is touched.
 *
 * Everything is integer, fixed-point 1/16 px, deterministic from the object
 * id. Bounded: SOM_FX_MAX effects x SOM_FX_CHIPS chips, no allocation.
 * Drawn in native screen space into the frame before lighting and the
 * camera zoom, like the proxy's other world effects. */
#include <stdint.h>
#include <string.h>
#include "som_overlay.h"
#include "som_world_objects.h"

#define SOM_FX_MAX 4u
#define SOM_FX_CHIP 4
#define SOM_FX_CHIPS ((SOM_OBJ_ART_W/SOM_FX_CHIP)*(SOM_OBJ_ART_H/SOM_FX_CHIP))
#define SOM_FX_FRAMES 34u
#define SOM_FX_FADE 12u

typedef struct {
    int32_t x,y;            /* chip's top-left, world px * 16 */
    int32_t vx,vy;          /* px/16 per frame */
    int32_t floor;          /* world y * 16 where it stops falling */
    uint8_t cx,cy;          /* chip source in the art */
} SomFxChip;
typedef struct {
    unsigned long start;
    uint32_t object;        /* id, for the record */
    uint16_t map;
    uint8_t layer,material,count,active;
    SomFxChip chip[SOM_FX_CHIPS];
} SomFxShatter;
typedef struct {SomFxShatter fx[SOM_FX_MAX];} SomFxPool;

static inline uint32_t som_fx_rand(uint32_t *s){*s=*s*1103515245u+12345u;return (*s>>16)&0x7FFFu;}

/* Start the shatter of `o` (art: its picture). Takes the oldest effect when
 * all are busy, so it never fails and never grows. */
static inline SomFxShatter *som_fx_shatter(SomFxPool *p,const SomWorldObject *o,const SomObjArt *art,
                                           unsigned long frame){
    unsigned pick=0;
    for(unsigned i=0;i<SOM_FX_MAX;i++){
        if(!p->fx[i].active){pick=i;break;}
        if(p->fx[i].start<p->fx[pick].start)pick=i;
    }
    SomFxShatter *f=&p->fx[pick];
    memset(f,0,sizeof(*f));
    f->start=frame;f->object=o->id;f->map=o->map;f->layer=o->layer;f->material=o->material;f->active=1;
    uint32_t seed=o->id*2654435761u+7u;
    const int left=(int)o->x-SOM_OBJ_ART_W/2,top=(int)o->y-art->bottom-1;
    for(int cy=0;cy<SOM_OBJ_ART_H;cy+=SOM_FX_CHIP)for(int cx=0;cx<SOM_OBJ_ART_W;cx+=SOM_FX_CHIP){
        int any=0;
        for(int y=0;y<SOM_FX_CHIP&&!any;y++)for(int x=0;x<SOM_FX_CHIP;x++)any|=art->px[cy+y][cx+x]!=0;
        if(!any||f->count>=SOM_FX_CHIPS)continue;
        SomFxChip *c=&f->chip[f->count++];
        c->cx=(uint8_t)cx;c->cy=(uint8_t)cy;
        c->x=(int32_t)(left+cx)*16;c->y=(int32_t)(top+cy)*16;
        /* out from the middle, upward, a little random */
        const int dx=cx+SOM_FX_CHIP/2-SOM_OBJ_ART_W/2;
        c->vx=dx*3+(int32_t)(som_fx_rand(&seed)%17u)-8;
        c->vy=-28-(int32_t)(som_fx_rand(&seed)%24u)-(SOM_OBJ_ART_H-cy)/2;
        c->floor=((int32_t)o->y-2+(int32_t)(som_fx_rand(&seed)%7u))*16;
    }
    return f;
}
/* One frame of motion; ends the effect after SOM_FX_FRAMES. */
static inline void som_fx_step(SomFxPool *p,unsigned long frame){
    for(unsigned i=0;i<SOM_FX_MAX;i++){
        SomFxShatter *f=&p->fx[i];
        if(!f->active)continue;
        if(frame-f->start>=SOM_FX_FRAMES){f->active=0;continue;}
        for(unsigned k=0;k<f->count;k++){
            SomFxChip *c=&f->chip[k];
            if(c->y>=c->floor&&c->vy>=0){c->vx=c->vx*3/4;c->y=c->floor;c->vy=0;}   /* landed: slides to rest */
            else c->vy+=6;                                                            /* gravity */
            c->x+=c->vx;c->y+=c->vy;
            if(c->y>c->floor&&c->vy>0)c->y=c->floor;
        }
    }
}
static inline unsigned som_fx_active(const SomFxPool *p){
    unsigned n=0;
    for(unsigned i=0;i<SOM_FX_MAX;i++)n+=p->fx[i].active;
    return n;
}
static inline void som_fx_clear(SomFxPool *p){memset(p,0,sizeof(*p));}

/* Material colour of a native colour number (1 outline .. 5 highlight). */
static inline const uint8_t *som_fx_ramp(unsigned material,unsigned v){
    static const uint8_t outline[3]={24,20,16};
    const SomMaterialDef *d=som_material(material);
    return v<=1u?outline:d->ramp[v-2u>3u?3u:v-2u];
}

/* ---- drawing ----
 * Screen mapping is the caller's: (sx0, sy0) = world minus the camera of the
 * object's layer, in native pixels; `scale_x/scale_y` 2 for the 512-wide HD
 * frame. Occlusion, as the SNES would order it:
 *  - scenery drawn in front of priority-2 sprites (core depth 45, 46, 49 in
 *    mode 1: BG2/BG1 high, BG3 high) keeps its pixel;
 *  - a sprite pixel (depth 36/40/44/48) inside the screen box of an actor
 *    standing in front of the object (feet lower on screen) keeps its pixel. */
typedef struct {int x0,y0,x1,y1;} SomFxBox;
typedef struct {
    uint8_t *frame;unsigned width,height;size_t pitch;int format;
    unsigned sx,sy;
    const uint8_t *depth;unsigned depth_pitch;
    const SomFxBox *front;unsigned fronts;
    int clip_y;                      /* >0: nothing drawn from this native row down (the party HUD) */
} SomFxTarget;

static inline int som_fx_covered(const SomFxTarget *t,int x,int y){
    if(!t->depth)return 0;
    const unsigned d=t->depth[(size_t)(unsigned)y*t->depth_pitch+(unsigned)x]&31u;
    if(d==13u||d==14u||d==17u)return 1;
    if(d==4u||d==8u||d==12u||d==16u)
        for(unsigned i=0;i<t->fronts;i++)
            if(x>=t->front[i].x0&&x<t->front[i].x1&&y>=t->front[i].y0&&y<t->front[i].y1)return 1;
    return 0;
}
/* One native pixel (sx x sy frame pixels) of colour `ink` (frame format). */
static inline void som_fx_put(const SomFxTarget *t,int x,int y,uint32_t ink,int occlude){
    if(x<0||y<0||x>=(int)(t->width/t->sx)||y>=(int)(t->height/t->sy))return;
    if(t->clip_y>0&&y>=t->clip_y)return;
    if(occlude&&som_fx_covered(t,x,y))return;
    const unsigned fx=(unsigned)x*t->sx,fy=(unsigned)y*t->sy;
    for(unsigned r=0;r<t->sy;r++){
        uint8_t *row=t->frame+(size_t)(fy+r)*t->pitch;
        if(t->format==1){uint32_t *p=(uint32_t*)(void*)row+fx;p[0]=ink;if(t->sx>1u)p[1]=ink;}
        else{uint16_t *p=(uint16_t*)(void*)row+fx;p[0]=(uint16_t)ink;if(t->sx>1u)p[1]=(uint16_t)ink;}
    }
}
static inline void som_fx_dot(const SomFxTarget *t,int x,int y,const uint8_t *rgb,int occlude){
    som_fx_put(t,x,y,som_overlay_color(t->format,rgb[0],rgb[1],rgb[2]),occlude);
}
/* The intact (or damaged) object; foot centre at screen (fx, fy). Damaged
 * objects show cracks: every pixel darkened along a diagonal band per lost
 * point of durability. */
static inline void som_fx_draw_object(const SomFxTarget *t,const SomObjArt *art,const SomWorldObject *o,
                                      int fx,int fy,unsigned long frame){
    if(!art->ready)return;
    int shake=0;
    if(frame<o->shake_until)shake=((frame&1ul)?1:-1)*(o->shake_until-frame>SOM_OBJ_SHAKE/2u?2:1);
    const int left=fx-SOM_OBJ_ART_W/2+shake,top=fy-art->bottom-1;
    const unsigned lost=o->max_durability>o->durability?(unsigned)(o->max_durability-o->durability):0u;
    uint32_t ink[16];
    for(unsigned i=0;i<16u;i++)ink[i]=som_overlay_color(t->format,art->rgb[i][0],art->rgb[i][1],art->rgb[i][2]);
    /* clipped once; rows walked with pointers (the A9 pays for per-pixel checks) */
    const int vw=(int)(t->width/t->sx),vh=(int)(t->height/t->sy);
    int x0=left<0?-left:0,x1=left+SOM_OBJ_ART_W>vw?vw-left:SOM_OBJ_ART_W;
    int y0=top<0?-top:0;
    int y1=top+SOM_OBJ_ART_H>vh?vh-top:SOM_OBJ_ART_H;
    if(t->clip_y>0&&top+y1>t->clip_y)y1=t->clip_y-top;   /* never over the party HUD */
    if(x0<art->left)x0=art->left;                   /* only the picture's opaque box */
    if(x1>art->right+1)x1=art->right+1;
    if(y0<art->top)y0=art->top;
    for(int y=y0;y<y1;y++){
        const int sy=top+y;
        const uint8_t *d=t->depth?t->depth+(size_t)(unsigned)sy*t->depth_pitch:NULL;
        /* actor boxes this row crosses */
        SomFxBox row_front[16];unsigned rf=0;
        for(unsigned i=0;i<t->fronts&&rf<16u;i++)
            if(sy>=t->front[i].y0&&sy<t->front[i].y1)row_front[rf++]=t->front[i];
        for(unsigned r=0;r<t->sy;r++){
            uint8_t *line=t->frame+(size_t)((unsigned)sy*t->sy+r)*t->pitch;
            for(int x=x0;x<x1;x++){
                unsigned v=art->px[y][x];
                if(!v)continue;
                const int sx=left+x;
                if(d){
                    const unsigned z=d[sx];
                    if(z==45u||z==46u||z==49u)continue;               /* scenery in front */
                    if(rf&&(z==36u||z==40u||z==44u||z==48u)){
                        int hidden=0;
                        for(unsigned i=0;i<rf&&!hidden;i++)hidden=sx>=row_front[i].x0&&sx<row_front[i].x1;
                        if(hidden)continue;                           /* an actor in front */
                    }
                }
                if(lost&&art->shade[v]>1u&&((unsigned)(x*3+y*5)%11u)<lost)v=1u;  /* cracks: outline colour */
                const unsigned fx=(unsigned)sx*t->sx;
                if(t->format==1){uint32_t *p=(uint32_t*)(void*)line+fx;p[0]=ink[v];if(t->sx>1u)p[1]=ink[v];}
                else{uint16_t *p=(uint16_t*)(void*)line+fx;p[0]=(uint16_t)ink[v];if(t->sx>1u)p[1]=(uint16_t)ink[v];}
            }
        }
    }
}
/* The same cached picture, flat: no depth, overlap, crack or shake work
 * (a solid object past the full-draw budget: visible, cheap). */
static inline void som_fx_draw_object_simple(const SomFxTarget *t,const SomObjArt *art,const SomWorldObject *o,
                                             int fx,int fy){
    (void)o;
    if(!art->ready)return;
    const int left=fx-SOM_OBJ_ART_W/2,top=fy-art->bottom-1;
    uint32_t ink[16];
    for(unsigned i=0;i<16u;i++)ink[i]=som_overlay_color(t->format,art->rgb[i][0],art->rgb[i][1],art->rgb[i][2]);
    const int vw=(int)(t->width/t->sx),vh=(int)(t->height/t->sy);
    int x0=left<0?-left:0,x1=left+SOM_OBJ_ART_W>vw?vw-left:SOM_OBJ_ART_W;
    int y0=top<0?-top:0,y1=top+SOM_OBJ_ART_H>vh?vh-top:SOM_OBJ_ART_H;
    if(t->clip_y>0&&top+y1>t->clip_y)y1=t->clip_y-top;
    if(x0<art->left)x0=art->left;
    if(x1>art->right+1)x1=art->right+1;
    if(y0<art->top)y0=art->top;
    for(int y=y0;y<y1;y++){
        const unsigned sy=(unsigned)(top+y);
        for(unsigned r=0;r<t->sy;r++){
            uint8_t *line=t->frame+(size_t)(sy*t->sy+r)*t->pitch;
            for(int x=x0;x<x1;x++){
                const unsigned v=art->px[y][x];
                if(!v)continue;
                const unsigned px=(unsigned)(left+x)*t->sx;
                if(t->format==1){uint32_t *p=(uint32_t*)(void*)line+px;p[0]=ink[v];if(t->sx>1u)p[1]=ink[v];}
                else{uint16_t *p=(uint16_t*)(void*)line+px;p[0]=(uint16_t)ink[v];if(t->sx>1u)p[1]=(uint16_t)ink[v];}
            }
        }
    }
}
/* One shatter; world_to_screen offsets (cam_x, cam_y) of its layer. */
static inline void som_fx_draw_shatter(const SomFxTarget *t,const SomObjArt *art,const SomFxShatter *f,
                                       int cam_x,int cam_y,unsigned long frame){
    if(!f->active||!art->ready)return;
    const unsigned age=(unsigned)(frame-f->start);
    uint32_t ink[8]={0};
    for(unsigned i=1;i<8u;i++){const uint8_t *c=som_fx_ramp(f->material,i);ink[i]=som_overlay_color(t->format,c[0],c[1],c[2]);}
    for(unsigned k=0;k<f->count;k++){
        const SomFxChip *c=&f->chip[k];
        if(age+SOM_FX_FADE>=SOM_FX_FRAMES&&((k+age)&1u))continue;   /* thinning out */
        const int x0=(int)(c->x>>4)-cam_x,y0=(int)(c->y>>4)-cam_y;
        for(int y=0;y<SOM_FX_CHIP;y++)for(int x=0;x<SOM_FX_CHIP;x++){
            const unsigned v=art->px[c->cy+y][c->cx+x];
            if(v)som_fx_put(t,x0+x,y0+y,ink[art->shade[v&15u]&7u],0);
        }
    }
}
/* Debug: collision (green) and hurt (yellow) boxes, red while shaking. */
static inline void som_fx_draw_bounds(const SomFxTarget *t,const SomWorldObject *o,int fx,int fy,unsigned long frame){
    const SomObjKind *k=som_obj_kind(o->kind);
    static const uint8_t green[3]={64,255,96},yellow[3]={255,230,64},red[3]={255,64,64},grey[3]={128,128,128};
    const uint8_t *hurt=!som_obj_live(o)?grey:frame<o->shake_until?red:yellow;
    for(int x=-k->body_w;x<=k->body_w;x++){som_fx_dot(t,fx+x,fy-k->body_h,hurt,0);som_fx_dot(t,fx+x,fy,hurt,0);}
    for(int y=-k->body_h;y<=0;y++){som_fx_dot(t,fx-k->body_w,fy+y,hurt,0);som_fx_dot(t,fx+k->body_w,fy+y,hurt,0);}
    if(!som_obj_live(o))return;
    for(int x=-k->foot_w;x<=k->foot_w;x++){som_fx_dot(t,fx+x,fy-k->foot_up,green,0);som_fx_dot(t,fx+x,fy+k->foot_down,green,0);}
    for(int y=-k->foot_up;y<=k->foot_down;y++){som_fx_dot(t,fx-k->foot_w,fy+y,green,0);som_fx_dot(t,fx+k->foot_w,fy+y,green,0);}
}
#endif
