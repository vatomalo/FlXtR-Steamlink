#ifndef FLXTR_SOM_HAIR_STYLES_H
#define FLXTR_SOM_HAIR_STYLES_H
/* Hair styles made from the hero's own hair (player, 2026-11-27: game heads
 * are "so glitchy but not samurai clothing?" ... chose "Both": own-hair
 * styles first, game heads as an extra).
 *
 * Like the Samurai armour, nothing is pasted in: each frame the hero's
 * composed picture (som_armour_compose: palette indices of every piece the
 * game draws this frame) is read, and the style is worked out from his real
 * hair in that very frame, so it follows every pose and turn:
 *   BALD      the hair goes, the skull under it is skin;
 *   SHORT     a neat cap over the skull in his hair colours;
 *   LONG      his hair goes on down: curtains beside the face from the
 *             front, over the back from behind, behind the head from the side;
 *   PONYTAIL  a cord and a tail down the back (from behind and the side);
 *   SPIKY     points along the top of his hair.
 * The facing comes from the frame too (two eyes: front, one: side, none:
 * back): the facing byte lags behind the drawn pose during turns.
 * Output: an edit canvas (screen positions around the hero): 0xFF unchanged,
 * 0 clear, else the palette index to show. The proxy applies it through the
 * sprite tiles (som_heads.h) where the hero has pixels, and paints the rest
 * (additions beside him) on the frame. Pure. */
#include "som_anatomy.h"
#include <stdint.h>
#include <string.h>

enum { SOM_OWN_NATIVE, SOM_OWN_BALD, SOM_OWN_SHORT, SOM_OWN_LONG, SOM_OWN_PONYTAIL, SOM_OWN_SPIKY, SOM_OWN_STYLES };
static const char *const som_own_style_names[SOM_OWN_STYLES]={"NATIVE","BALD","SHORT","LONG","PONYTAIL","SPIKY"};

#define SOM_EDIT_BOX 64
#define SOM_EDIT_MARGIN 8      /* the canvas starts this far up-left of the composed box */
typedef struct {
    int x0,y0;                 /* screen position of canvas (0, 0) */
    uint8_t px[SOM_EDIT_BOX][SOM_EDIT_BOX];
    uint8_t asym[SOM_EDIT_BOX][SOM_EDIT_BOX];  /* 1: not mirror-safe (a borrowed head's hair) */
    int any;
    int full;                  /* px holds every cell of the picture (som_body_shape.h): a tile drawn twice is split by value */
} SomHairEdit;
enum { SOM_VIEW_BACK, SOM_VIEW_FRONT, SOM_VIEW_RIGHT, SOM_VIEW_LEFT, SOM_VIEW_NONE };

static inline void som_edit_put(SomHairEdit *e,int bx,int by,uint8_t v){
    const int x=bx+SOM_EDIT_MARGIN,y=by+SOM_EDIT_MARGIN;
    if(x<0||y<0||x>=SOM_EDIT_BOX||y>=SOM_EDIT_BOX)return;
    e->px[y][x]=v;e->any=1;
}
/* An edit a quarter turn or more clockwise. */
static inline void som_edit_turn(const SomHairEdit *from,SomHairEdit *to,unsigned k){
    k&=3u;
    som_rig_turn_image(&from->px[0][0],&to->px[0][0],SOM_EDIT_BOX,k);
    som_rig_turn_image(&from->asym[0][0],&to->asym[0][0],SOM_EDIT_BOX,k);
    to->x0=from->x0;to->y0=from->y0;to->any=from->any;to->full=from->full;
}
/* A strand shade for an added hair pixel: dark edges, light streaks. */
static inline uint8_t som_strand(int x,int y,int edge){
    if(edge)return 2u;
    return ((x+(y>>2))&3)==0?2u:((x+y)%5==0?4u:3u);
}

/* The hero's own hair off his head, for whatever comes in its place: every
 * pixel of it in the picture and its line, wherever it blew. Under it is skin
 * inside the skull (new_top: how high), his clothes over the body, nothing
 * beside them. up, r and q: the upright picture, its rig and its parts. */
typedef struct { unsigned removed,skull,body; } SomHeadStrip;
/* Half a skull's width. From the front the rig sees only the face between two
 * curtains of hair: a skull that narrow was a cone. */
static inline int som_skull_half(const SomFrameRig *r){return r->skull_half<5?5:r->skull_half;}
static inline void som_head_strip(SomHairEdit *out,const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,
                                  const SomFrameRig *r,const SomRigParts *q,int new_top,SomHeadStrip *n){
    const int E=r->skull.y,a=som_skull_half(r),back=r->view==SOM_RIG_BACK,bottom=back?E+2:E-2,h=E-2-new_top>0?E-2-new_top:1;
    unsigned count[16]={0},cloth=who?12u:12u,most=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(q->at[y][x]==SOM_PT_CLOTH&&up[y][x]<15u)count[up[y][x]]++;
    for(unsigned c=2;c<15u;c++)if(count[c]>most){most=count[c];cloth=c;}
    const int robe=who==2u&&back;if(robe)cloth=11u;      /* from behind only the sprite's hem shows: the robe is green */
    /* the trunk: from the neck to the pelvis, further for a robe that ends at the feet */
    const int ax=2*r->pelvis.x-r->neck2,ay=2*(r->pelvis.y-r->neck.y),len=ax*ax+ay*ay,half=who==1u?8:9;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        if(q->at[y][x]!=SOM_PT_HAIR&&q->at[y][x]!=SOM_PT_HAIRLINE)continue;
        const int d2=2*x-r->skull2,dx2=d2<0?-d2:d2;
        const int in=y>=new_top&&y<=bottom&&dx2<=2*a&&(y>=E-3||d2*d2*h*h+4*(E-2-y)*(E-2-y)*a*a<=4*a*a*h*h);
        uint8_t c=0;
        if(in){c=(uint8_t)(dx2>=2*a-1||y<=new_top?6u:7u);n->skull++;}
        else if(robe&&y>E+2&&y<r->ground.y-1&&(2*x-r->neck2<=15&&r->neck2-2*x<=15)){             /* the collar under the hair, then the robe */
            const int w=2*x-r->neck2,off=w<0?-w:w;
            if(y>r->neck.y||off<=9+2*(y-E-3)){c=y<=r->neck.y+1?10u:(uint8_t)cloth;n->body++;}
        }
        else if(len){
            const int bx=2*x-r->neck2,by=2*(y-r->neck.y),along=bx*ax+by*ay;
            const long cross=(long)bx*ay-(long)by*ax,off=cross<0?-cross:cross;
            if(along>=0&&(along<=len||(who==2u&&y<r->ground.y-2&&along<=2*len))&&off*off<=(long)half*half*len){
                c=(uint8_t)(off*off>(long)(half-2)*(half-2)*len?1u:cloth);n->body++;
            }
        }
        som_edit_put(out,x,y,c);n->removed++;
    }
}
/* His own headband goes with his hair (player, 2026-12-26: "some hair is still
 * off"): it hung beside the face and showed through from behind. On the
 * forehead it stays, a class's plate sits there. nape: what is under it there. */
static inline void som_head_band_off(SomHairEdit *out,const SomFrameRig *r,const SomRigParts *q,uint8_t nape){
    const int E=r->skull.y,a=som_skull_half(r),behind=r->view==SOM_RIG_BACK;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        if(q->at[y][x]!=SOM_PT_BAND)continue;
        const int d2=2*x-r->skull2,a2=d2<0?-d2:d2;
        if(!behind&&y<E-1&&a2<=2*a+2)continue;
        som_edit_put(out,x,y,behind&&y<=E+2&&a2<=2*a?nape:0u);
    }
}
/* Seen from the side: the column his face ends at, -1 from any other. */
static inline int som_head_front(const SomFrameRig *r,const SomRigParts *q){
    if(r->view!=SOM_RIG_RIGHT&&r->view!=SOM_RIG_LEFT)return -1;
    int front=-1;
    for(int y=r->skull.y-1;y<=r->skull.y+2;y++)for(int x=0;x<SOM_RIG_BOX;x++)
        if(y>=0&&y<SOM_RIG_BOX&&q->at[y][x]==SOM_PT_FACE&&(front<0||(r->view==SOM_RIG_RIGHT?x>front:x<front)))front=x;
    return front;
}
/* A skull with its brow two rows over the eyes: H rows of dome with a flat top; down to the neck where low. */
static inline int som_in_dome(int d2,int y,int E,int a,int H,int low){
    const int t=E-2-y;
    if(t>=H||y>(low?E+2:E-2))return 0;
    if(t<=0)return d2*d2<=4*a*a;
    return d2*d2*H*H+4*t*t*a*a<=4*a*a*H*H;
}
/* A pixel nothing on the head may cover: his face, and an arm before it. */
static inline int som_head_keeps(const SomRigParts *q,int x,int y){
    if(x<0||y<0||x>=SOM_RIG_BOX||y>=SOM_RIG_BOX)return 0;
    const unsigned t=q->at[y][x];
    return t==SOM_PT_FACE||t==SOM_PT_ARM||t==SOM_PT_ARMLINE;
}
/* Hanging hair falls over the shoulders (rows below neck); an arm beside the head is before it. */
static inline void som_edit_hang(SomHairEdit *out,const SomRigParts *q,int neck,int x,int y,uint8_t v){
    if(!som_head_keeps(q,x,y)||(y>neck&&q->at[y][x]!=SOM_PT_FACE))som_edit_put(out,x,y,v);
}
/* One of the styles on the upright picture up (r its rig, q its parts). */
static inline int som_hair_style_upright(unsigned style,unsigned who,const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],
                                         const SomFrameRig *r,const SomRigParts *q,SomHairEdit *out){
    memset(out->px,0xFF,sizeof(out->px));memset(out->asym,0,sizeof(out->asym));out->any=0;out->full=0;
    if(style==SOM_OWN_NATIVE||style>=SOM_OWN_STYLES||r->hidden)return 0;
    const uint8_t (*img)[48]=up;
    #define SOM_OWN(x,y) ((x)>=0&&(y)>=0&&(x)<48&&(y)<48&&q->at[y][x]==SOM_PT_HAIR)
    /* his hair's box: what hangs on the skull, not what blows behind it */
    const int L=r->hair.l,R=r->hair.r,cx=(r->skull2+1)>>1;
    const unsigned view=r->view;
    const int ey=r->skull.y;
    const int E=ey;                                    /* the eye line */
    const int back=view==SOM_VIEW_BACK;
    if(style==SOM_OWN_BALD||style==SOM_OWN_SHORT){
        /* The skull: a dome as wide as his face this frame (skin around the
         * eyes, +1 each side), from the brows up nine rows; from behind the
         * width last seen and down to the neck. Every hair pixel goes; inside
         * the dome it is skin (bald) or a cap of his hair colours (short). */
        const int a=som_skull_half(r),front=som_head_front(r,q),right=view==SOM_RIG_RIGHT,side=front>=0;
        /* from the side the skull ends where the face does, and goes down to the neck behind it */
        const int dcx2=side?2*(right?front+1-a:front-1+a):r->skull2;
        SomHeadStrip off={0,0,0};
        som_head_strip(out,up,who,r,q,E-9,&off);
        som_head_band_off(out,r,q,style==SOM_OWN_BALD?7u:3u);
        const int base=E-2,bh=7,H=bh+1;
        #define SOM_IN_DOME(px,py) som_in_dome(2*(px)-dcx2,(py),E,a,H,back?1:!side?0:right?((px)<front-4?1:0):((px)>front+4?1:0))
        for(int y=0;y<48;y++)for(int x=0;x<48;x++){
            const unsigned c=img[y][x],t=q->at[y][x];
            const int in=SOM_IN_DOME(x,y);
            const int edge=in&&(!SOM_IN_DOME(x-1,y)||!SOM_IN_DOME(x+1,y)||!SOM_IN_DOME(x,y-1));
            const int old=t==SOM_PT_HAIR||t==SOM_PT_HAIRLINE,band=t==SOM_PT_BAND||t==SOM_PT_LINE;
            if(!in){                                      /* bare skull the strip left outside the dome */
                const uint8_t was=out->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];
                if(y<E&&(was==6u||was==7u))som_edit_put(out,x,y,0);
                continue;
            }
            if(!old&&!((back||(side&&y>=E-1&&(right?x<front-4:x>front+4)))&&band)&&(c||y>=E))continue;
            uint8_t v;
            const int d=2*x-dcx2,dx=d<0?-d:d,nape=!back&&y>base;
            if(edge)v=1u;
            else if(style==SOM_OWN_SHORT&&(back||nape||y<E-3||(side&&(right?x<front-3:x>front+3))))v=som_strand(x,y,dx>=2*a-2);
            else v=(uint8_t)(dx>=2*a-2||y<base-bh+2||(back&&y>E)?6u:7u);
            som_edit_put(out,x,y,v);
        }
        #undef SOM_IN_DOME
        return out->any;
    }
    if(style==SOM_OWN_SPIKY){
        /* five tufts out of the top of his hair, leaning outwards; first their
         * shapes, then one line round them all. They may rise over the picture's
         * own top row (they stopped there: loose dots, 2026-12-26). */
        enum { TOP=SOM_EDIT_MARGIN };
        uint8_t m[48+TOP][48];memset(m,0,sizeof(m));
        for(int i=-2;i<=2;i++){
            const int foot=cx+i*(R-L>=11?(R-L-2)/4:2),lean=i<0?-1:i>0?1:0,high=i==0?5:i==1||i==-1?5:3;
            if(foot<2||foot>45)continue;
            int t=-1;
            for(int y=0;y<E-2&&t<0;y++)if(SOM_OWN(foot,y))t=y;
            if(t<0)continue;
            for(int k=-2;k<high;k++){
                const int mid=foot+(k>0?lean*(k+1)/2:0),w=k<2?1:0;
                for(int d=-w;d<=w;d++){
                    const int x=mid+d,y=t-k;
                    if(x<1||x>46||y<1-TOP||y>=48||(y>=0&&img[y][x]&&!SOM_OWN(x,y)&&!(img[y][x]==1u&&y<E-6)))continue;
                    m[y+TOP][x]=(uint8_t)(d==(lean<0?-w:w)&&w?2u:k>=high-2?4u:3u);
                }
            }
        }
        for(int y=1-TOP;y<47;y++)for(int x=1;x<47;x++){
            if(m[y+TOP][x]){som_edit_put(out,x,y,m[y+TOP][x]);continue;}
            if((y>=0&&img[y][x])||!(m[y+TOP][x-1]||m[y+TOP][x+1]||m[y+TOP+1][x]||(y>1-TOP&&m[y+TOP-1][x])))continue;
            som_edit_put(out,x,y,1u);
        }
        return out->any;
    }
    /* LONG and PONYTAIL add hair to the native one. They hang from the skull, at one place on the
     * head in every picture: native hair that blows about would drag them along. */
    const int hb=E-3,half=who==2u?8:6;                  /* the hairline row; a head's half width with its hair */
    const int hl=(r->skull2-2*half+1)>>1,hr=(r->skull2+2*half)>>1,floor_y=r->orient?55:r->ground.y;           /* hair ends on the ground a crouch brings near */
    const int lying=r->orient||r->torso,nape=E+(who?8:3);                   /* down is not along his back then: shorter */
    if(style==SOM_OWN_LONG){
        if(view==SOM_VIEW_FRONT&&hl<hr){
            /* curtains beside the face, from the hairline to below the chin */
            const int end=lying?E+4:E+8<floor_y?E+8:floor_y;
            for(int y=hb;y<=end;y++){
                for(int k=0;k<3;k++){
                    const int xl=hl+k-1,xr=hr-k+1;
                    const int edge=k==0||y==end;
                    if(k==1||!SOM_OWN(xl,y))som_edit_hang(out,q,r->neck.y,xl,y,edge?1u:som_strand(xl,y,k==1));
                    if(k==1||!SOM_OWN(xr,y))som_edit_hang(out,q,r->neck.y,xr,y,edge?1u:som_strand(xr,y,k==1));
                }
            }
        }else if(back){
            /* down the back: the hair's width at its bottom, eight rows more */
            int end=lying?nape+1:nape+9;if(end>floor_y)end=floor_y;
            const int l=hl+1,rr=hr-1;
            for(int y=E+3;y<=end;y++){                 /* from the head itself: his own hair may lie elsewhere */
                const int shrink=y>end-2?y-(end-2):0;
                for(int x=l+shrink;x<=rr-shrink;x++){
                    const int edge=x==l+shrink||x==rr-shrink||y==end;
                    if(!SOM_OWN(x,y)||y>nape)som_edit_hang(out,q,r->neck.y,x,y,edge?1u:som_strand(x,y,0));
                }
            }
        }else if(view==SOM_VIEW_RIGHT||view==SOM_VIEW_LEFT){
            /* behind the head: from the back edge of the hair, down */
            const int right=view==SOM_VIEW_RIGHT;
            const int edgex=right?hl:hr;
            const int end=lying?E+5:E+9<floor_y?E+9:floor_y;
            for(int y=hb;y<=end;y++)for(int k=0;k<5;k++){
                const int x=right?edgex+k-1:edgex-k+1;
                if(x<0||x>=48||(y<48&&img[y][x]&&!SOM_OWN(x,y)&&img[y][x]!=1u))continue;
                const int edge=k==0||k==4||y==end;
                som_edit_hang(out,q,r->neck.y,x,y,edge?1u:som_strand(x,y,k==3));
            }
        }
        return out->any;
    }
    if(style==SOM_OWN_PONYTAIL){
        if(back){
            const int y0=E+5;                          /* tied where the skull ends, whatever his own hair does */
            int end=lying?y0+4:nape+10;if(end>floor_y)end=floor_y;
            for(int x=cx-2;x<=cx+2;x++)som_edit_hang(out,q,r->neck.y,x,y0-1,1u);                       /* the cord: dark, every hero's outline */
            for(int y=y0;y<=end;y++){
                const int w=y>end-3?1:2;
                for(int x=cx-w;x<=cx+w;x++)
                    som_edit_hang(out,q,r->neck.y,x,y,(x==cx-w||x==cx+w||y==end)?1u:som_strand(x,y,0));
            }
        }else if(view==SOM_VIEW_RIGHT||view==SOM_VIEW_LEFT){
            const int right=view==SOM_VIEW_RIGHT;
            const int edgex=right?hl:hr;
            for(int k=0;k<10;k++){
                const int y=hb-3+k,x=right?edgex-1-k/3:edgex+1+k/3;
                for(int d=-1;d<=1;d++){
                    const int xx=x+d;
                    if(xx<0||xx>=48||(y>=0&&y<48&&img[y][xx]&&!SOM_OWN(xx,y)))continue;
                    som_edit_hang(out,q,r->neck.y,xx,y,(d!=0||k==9||k==0)?1u:som_strand(xx,y,0));
                }
            }
        }
        return out->any;
    }
    #undef SOM_OWN
    return 0;
}
/* The style for hero `who` on his composed frame img (box origin at screen
 * bx0, by0), made with his head upright and turned back with it. facing: the
 * byte +0x10, for a picture nobody checked. Returns 1 if anything changes. */
static inline int som_hair_style_edit(unsigned style,unsigned who,const uint8_t (*img)[48],int bx0,int by0,
                                      unsigned facing,SomHairEdit *out){
    static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts parts;static SomHairEdit turned;SomFrameRig rig;
    out->any=out->full=0;
    if(!som_rig_measure_parts(img,who,som_rig_hint(facing),&rig,up,&parts))return 0;
    SomHairEdit *to=rig.orient?&turned:out;
    (void)som_hair_style_upright(style,who,(const uint8_t(*)[SOM_RIG_BOX])up,&rig,&parts,to);
    if(rig.orient)som_edit_turn(&turned,out,4u-rig.orient);
    out->x0=bx0-SOM_EDIT_MARGIN;out->y0=by0-SOM_EDIT_MARGIN;
    return out->any;
}
#endif
