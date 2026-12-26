#ifndef FLXTR_SOM_HEADS_H
#define FLXTR_SOM_HEADS_H
/* The game's own heads as hair styles (player, 2026-11-27: drawn hair caps
 * "were the worst! can't we use ingame hairstyles?" ... "all humans").
 *
 * tools/som_head_pack.py reads every person's head from the player's ROM
 * (16 x 16 per facing, colours by role: 1 outline, 2-4 hair, 5-7 skin,
 * 15 white, 16+ other colours). Each frame, before the core draws, this
 * finds the hero's sprite pieces in the OAM shadow and works out, for each
 * of their 8 x 8 tiles that the head covers, the tile the core should draw
 * instead (through the sprite atlas hook, retro_flxtr_set_obj_lookup): the
 * borrowed head inside its 16 x 16 square, the game's own pixels outside it,
 * and the hero's old hair cleared where the new head has none. The core then
 * draws it like any sprite: its priority, clipping and the real background
 * through every transparent pixel. Colours are the hero's own palette:
 * hair on the hair entries (so the creator's hair colour applies), skin on
 * the hero's skin, other colours on the nearest hero colour.
 *
 * Limits: a tile the game draws twice (the girl's and the sprite's mirrored
 * halves facing up and down) carries one picture, so the head is mirrored
 * there; the game's blank tiles are left alone, so a head wider than the
 * hero's own pieces is cut at their edge. Same code for all three heroes. */
#include <stdint.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "som_armour.h"
#include "som_hair_styles.h"
#include "som_anatomy.h"

#define SOM_HEAD_SIZE 16
#define SOM_HEAD_EYES 35u
#define SOM_HEAD_PIXELS 41u
#define SOM_HEAD_ENTRY3 (SOM_HEAD_PIXELS+3u*SOM_HEAD_SIZE*SOM_HEAD_SIZE)
/* Four views, numbered as SOM_RIG_*: back, front, right, left. "Right" is what
 * a hero facing right shows: his own right side. The game draws one profile
 * (facing right) and flips it, so version 4 keeps, per view, where the picture
 * is from; nothing downstream flips a head any more.
 * Entry: the 41 bytes of version 3, four 16 x 16 views, the left view's eye,
 * then from[4]. A version 3 file is read as version 4 with a flipped left. */
#define SOM_HEAD_LEFT_EYE (SOM_HEAD_PIXELS+4u*SOM_HEAD_SIZE*SOM_HEAD_SIZE)
#define SOM_HEAD_FROM (SOM_HEAD_LEFT_EYE+2u)
#define SOM_HEAD_ENTRY (SOM_HEAD_FROM+4u)
#define SOM_HEADS_MAX 96u
enum { SOM_HEAD_NONE,                      /* not drawn, nothing to show */
       SOM_HEAD_ROM,                       /* the game's own picture */
       SOM_HEAD_MIRROR,                    /* the other profile in a mirror, and both sides are the same */
       SOM_HEAD_STANDIN,                   /* the same on a head whose sides differ: not right, reported */
       SOM_HEAD_AUTHORED };                /* replaced or completed by a look pack */
/* raw: as read; data: with the look packs' corrections, made again when they change */
typedef struct { uint8_t *data; unsigned count; uint8_t *raw; unsigned revision; } SomHeadPack;

static inline void som_heads_free(SomHeadPack *p){free(p->data);free(p->raw);p->data=p->raw=NULL;p->count=0;}
static inline uint8_t *som_head_pixels(uint8_t *e,unsigned view){return e+SOM_HEAD_PIXELS+view*SOM_HEAD_SIZE*SOM_HEAD_SIZE;}
static inline void som_head_flip(uint8_t *to,const uint8_t *from){
    uint8_t t[SOM_HEAD_SIZE*SOM_HEAD_SIZE];
    for(unsigned y=0;y<SOM_HEAD_SIZE;y++)for(unsigned x=0;x<SOM_HEAD_SIZE;x++)t[y*SOM_HEAD_SIZE+x]=from[y*SOM_HEAD_SIZE+SOM_HEAD_SIZE-1u-x];
    memcpy(to,t,sizeof(t));
}
static inline int som_heads_parse(SomHeadPack *p,const uint8_t *bytes,size_t size){
    som_heads_free(p);
    if(!bytes||size<10u||memcmp(bytes,"SOMHEAD",7)||(bytes[7]!='3'&&bytes[7]!='4'))return 0;
    const unsigned n=bytes[8]|(unsigned)bytes[9]<<8;
    const size_t each=bytes[7]=='3'?SOM_HEAD_ENTRY3:SOM_HEAD_ENTRY;
    if(!n||n>SOM_HEADS_MAX||size<10u+(size_t)n*each)return 0;
    p->data=(uint8_t*)calloc(n,SOM_HEAD_ENTRY);p->raw=(uint8_t*)malloc((size_t)n*SOM_HEAD_ENTRY);
    if(!p->data||!p->raw){som_heads_free(p);return 0;}
    for(unsigned i=0;i<n;i++){
        uint8_t *e=p->data+(size_t)i*SOM_HEAD_ENTRY;
        memcpy(e,bytes+10+(size_t)i*each,each);
        if(each==SOM_HEAD_ENTRY){for(unsigned v=0;v<4u;v++)if(e[SOM_HEAD_FROM+v]>SOM_HEAD_AUTHORED)e[SOM_HEAD_FROM+v]=SOM_HEAD_NONE;continue;}
        som_head_flip(som_head_pixels(e,3u),som_head_pixels(e,2u));
        const uint8_t *eye=e+SOM_HEAD_EYES+4u;
        e[SOM_HEAD_LEFT_EYE]=eye[0]<SOM_HEAD_SIZE?(uint8_t)(SOM_HEAD_SIZE-1u-eye[0]):0xFFu;e[SOM_HEAD_LEFT_EYE+1u]=eye[1];
        e[SOM_HEAD_FROM]=e[SOM_HEAD_FROM+1u]=e[SOM_HEAD_FROM+2u]=SOM_HEAD_ROM;e[SOM_HEAD_FROM+3u]=SOM_HEAD_MIRROR;
    }
    memcpy(p->raw,p->data,(size_t)n*SOM_HEAD_ENTRY);
    p->count=n;p->revision++;
    return 1;
}
static inline const uint8_t *som_head_entry(const SomHeadPack *p,unsigned i){
    return p->data&&i<p->count?p->data+(size_t)i*SOM_HEAD_ENTRY:NULL;
}
/* RGB of the source's own hair (dark, mid, light), k 0..2. */
static inline const uint8_t *som_head_hair(const uint8_t *e,unsigned k){return e+1u+3u*(k<3u?k:2u);}
/* The role at (x, y) of a view: 0 back, 1 front, 2 right, 3 left. */
static inline uint8_t som_head_role(const uint8_t *e,unsigned view,int x,int y){
    if(x<0||y<0||x>=SOM_HEAD_SIZE||y>=SOM_HEAD_SIZE||view>3u)return 0;
    return e[SOM_HEAD_PIXELS+view*SOM_HEAD_SIZE*SOM_HEAD_SIZE+(unsigned)y*SOM_HEAD_SIZE+(unsigned)x]&0x7Fu;
}
/* The head's eye centre in a view (the pack measured it): 1 if known.
 * A side view without one borrows the front's. */
static inline int som_head_eyes(const uint8_t *e,unsigned view,int *x,int *y){
    if(!e||view>3u)return 0;
    const uint8_t *p=view==3u?e+SOM_HEAD_LEFT_EYE:e+SOM_HEAD_EYES+2u*view;
    if(p[0]==0xFFu&&view>=2u)p=e+SOM_HEAD_EYES+2u;
    if(p[0]==0xFFu)return 0;
    *x=p[0];*y=p[1];
    return 1;
}
/* The hero's palette entry for a role: skin is 5-7 for the boy, 6-7 for the
 * girl and the sprite (their 5 is clothes); extras the nearest colour. */
static inline uint8_t som_head_index(const uint8_t *e,unsigned who,uint8_t role,const uint8_t pal[32]){
    if(!role)return 0;
    if(role<=4u||role==15u)return role;
    if(role<=7u)return who==0u?role:(uint8_t)(role==5u?6u:role);
    const unsigned k=role-16u;
    if(k>=8u||k>=e[10])return 1;
    const uint8_t *rgb=e+11u+3u*k;
    unsigned best=1,dist=~0u;
    for(unsigned i=1;i<16u;i++){
        const unsigned c=pal[2u*i]|(unsigned)pal[2u*i+1u]<<8;
        const int dr=(int)((c&31u)<<3)-rgb[0],dg=(int)(((c>>5)&31u)<<3)-rgb[1],db=(int)(((c>>10)&31u)<<3)-rgb[2];
        const unsigned d=(unsigned)(dr*dr+dg*dg+db*db);
        if(d<dist){dist=d;best=i;}
    }
    return (uint8_t)best;
}
/* Hair only (player, 2026-11-27: "use mask to remove the face and
 * shoulders keeping just the hair"): the pixels the pack marked as the
 * hairstyle (bit 0x80: above the brows, hair colours, what touches them).
 * Face, eyes, skin and shoulders are dropped: the hero keeps his own. */
static inline uint8_t som_head_hair_role(const uint8_t *e,unsigned view,int x,int y){
    if(x<0||y<0||x>=SOM_HEAD_SIZE||y>=SOM_HEAD_SIZE||view>3u||!e)return 0;
    const uint8_t raw=e[SOM_HEAD_PIXELS+view*SOM_HEAD_SIZE*SOM_HEAD_SIZE+(unsigned)y*SOM_HEAD_SIZE+(unsigned)x];
    return raw&0x80u?(uint8_t)(raw&0x7Fu):0u;            /* the pack marked the hairstyle by shape */
}
/* ---- ManaRig: a ROM head worn on a hero picture (som_anatomy.h) ----
 * The head pack's four views (back, front, right, left) are rigged
 * once per head with the same measurement as the heroes: the skull socket
 * is the eye line at the face's centre (front), the eye (side) and the
 * crown's centre plus the head's own crown-to-eye distance (back). */
typedef struct {
    uint16_t asset_id;
    uint8_t valid,hair_top[4],hair_l[4],hair_r[4],hair_bottom[4];
    unsigned revision;                   /* of the pack: a changed head is composed again */
    SomFrameRig view[4];                 /* SOM_RIG_* */
    int16_t skull2[4];                    /* each view's skull, x in half pixels */
} SomHeadRig;
static inline int som_head_rig_measure(const uint8_t *e,SomHeadRig *rig){
    memset(rig,0,sizeof(*rig));
    if(!e)return 0;
    rig->asset_id=e[0];
    uint8_t img[SOM_HEAD_SIZE][SOM_HEAD_SIZE];
    /* the left profile is measured in a mirror, as a right one, and turned back */
    const unsigned hints[4]={SOM_RIG_BACK,SOM_RIG_FRONT,SOM_RIG_RIGHT,SOM_RIG_RIGHT};
    int front_drop=9;
    for(unsigned v=0;v<4u;v++){
        const unsigned order=v==0u?1u:v==1u?0u:v;      /* front first: the back borrows its eye distance */
        const int side=order>=2u,flip=order==3u;
        int top=SOM_HEAD_SIZE,l=SOM_HEAD_SIZE,r=-1,b=-1;
        for(int y=0;y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
            const int u=flip?SOM_HEAD_SIZE-1-x:x;
            img[y][x]=som_head_role(e,order,u,y);
            if(som_head_hair_role(e,order,u,y)){if(y<top)top=y;if(y>b)b=y;if(x<l)l=x;if(x>r)r=x;}
        }
        if(r<0)return 0;
        rig->hair_top[order]=(uint8_t)top;rig->hair_bottom[order]=(uint8_t)b;
        rig->hair_l[order]=(uint8_t)l;rig->hair_r[order]=(uint8_t)r;
        SomFrameRig *f=&rig->view[order];
        if(!som_rig_measure(&img[0][0],SOM_HEAD_SIZE,SOM_HEAD_SIZE,SOM_HEAD_SIZE,SOM_RIG_DONOR,hints[order],
                            front_drop,4,3,f))return 0;
        /* the pack's measured eyes are the authored landmark where present */
        int ex,ey;
        if(order!=0u&&som_head_eyes(e,order,&ex,&ey)&&(order==1u||e[order==3u?SOM_HEAD_LEFT_EYE:SOM_HEAD_EYES+4u]!=0xFFu)){
            if(flip)ex=SOM_HEAD_SIZE-1-ex;
            /* the drawing outranks a mark more than two rows from every eye
             * white that has skin beside it (81 and E5: marked in the hair) */
            int wx=0,wy=0,wn=0,near=0;
            for(int y=0;side&&y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
                if(img[y][x]!=15u)continue;
                int face=0;
                for(int d=-3;d<=3;d++)face|=x+d>=0&&x+d<SOM_HEAD_SIZE&&img[y][x+d]>=5u&&img[y][x+d]<=7u;
                if(!face)continue;
                wx+=x;wy+=y;wn++;
                near|=y-ey<=2&&ey-y<=2;
            }
            if(wn&&!near){ex=wx/wn;ey=wy/wn;f->crown.y=(int16_t)top;}
            else if(side&&!wn&&ex<5)ex=10;       /* he looks right: no eye at the back of the head (E9) */
            f->eye=(SomAnatomyPoint){(int16_t)ex,(int16_t)ey};f->skull=f->eye;
        }
        f->view=(uint8_t)order;
        f->source=SOM_RIG_SOURCE_AUTHORED;
        {   /* the middle of the head in half pixels: between the eyes, else the hair's own */
            int wl=99,wr=-1;
            for(int y=f->skull.y-2;y<=f->skull.y+2;y++)for(int x=0;x<SOM_HEAD_SIZE;x++)
                if(y>=0&&y<SOM_HEAD_SIZE&&img[y][x]==15u&&som_rig_class_at(&img[0][0],SOM_HEAD_SIZE,SOM_HEAD_SIZE,SOM_HEAD_SIZE,SOM_RIG_DONOR,x,y)==SOM_PX_EYE){
                    if(x<wl)wl=x;
                    if(x>wr)wr=x;
                }
            rig->skull2[order]=(int16_t)(side?2*(flip?SOM_HEAD_SIZE-1-f->skull.x:f->skull.x):order==1u&&wr>wl?wl+wr:l+r);
        }
        if(flip){
            SomAnatomyPoint *pts[]={&f->crown,&f->eye,&f->skull,&f->chin,&f->neck,&f->ground,&f->pelvis,
                                    &f->shoulder_l,&f->shoulder_r,&f->hand_l,&f->hand_r};
            for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++)pts[i]->x=(int16_t)(SOM_HEAD_SIZE-1-pts[i]->x);
            rig->hair_l[order]=(uint8_t)(SOM_HEAD_SIZE-1-r);rig->hair_r[order]=(uint8_t)(SOM_HEAD_SIZE-1-l);
        }
        if(order==1u)front_drop=f->skull.y-f->crown.y;
    }
    rig->valid=1;
    return 1;
}
static inline unsigned som_head_view_of(unsigned rig_view){
    return rig_view<=SOM_RIG_LEFT?rig_view:SOM_RIG_RIGHT;
}
/* Where the head's 16 x 16 square goes on the picture (canvas pixels), for
 * the picture's view: socket to socket. Each profile has its own picture. */
static inline SomAnatomyOrigin som_head_origin(const SomFrameRig *host,SomAnatomyPoint host_socket,
                                               const SomHeadRig *head,SomAttachMode mode){
    const unsigned v=som_head_view_of(host->view);
    const SomFrameRig *d=&head->view[v];
    const SomAnatomyPoint s=mode==SOM_ATTACH_NECK?d->neck:d->skull;
    return som_anatomy_attach((SomAnatomyOrigin){0,0},host_socket,s);
}
typedef struct { unsigned drawn,kept_face,removed,skull; } SomHeadStats;
/* Compose a ROM head's hairstyle onto the upright picture up as an edit
 * (som_hair_styles.h): the hero's own hair goes (som_head_strip), the new hair
 * is drawn in his palette, and neither his face nor an arm before it is
 * covered. The new hair is marked asymmetric: the proxy paints it where a tile
 * is drawn twice mirrored. One function for play, the creator and the tools. */
static inline int som_head_compose(SomHairEdit *out,const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,
                                   const SomFrameRig *host,const SomRigParts *parts,int socket2,int socket_y,
                                   const uint8_t *e,const SomHeadRig *head,const uint8_t pal[32],
                                   SomAnatomyOrigin *placed,SomHeadStats *stats){
    memset(out->px,0xFF,sizeof(out->px));memset(out->asym,0,sizeof(out->asym));out->any=0;
    out->x0=-SOM_EDIT_MARGIN;out->y0=-SOM_EDIT_MARGIN;
    if(stats)memset(stats,0,sizeof(*stats));
    if(!e||!head||!head->valid||!host||!host->valid||host->hidden||who>2u)return 0;
    const unsigned v=som_head_view_of(host->view);
    /* skull to skull, in half pixels: a face's middle lies between two */
    const SomAnatomyOrigin o={(socket2-head->skull2[v]+256)/2-128,socket_y-head->view[v].skull.y};
    if(placed)*placed=o;
    const int E=socket_y;
    SomHeadStrip off={0,0,0};
    som_head_strip(out,up,who,host,parts,o.y+head->hair_top[v],&off);
    if(stats){stats->removed=off.removed;stats->skull=off.skull;}
    const int behind=host->view==SOM_RIG_BACK;
    som_head_band_off(out,host,parts,3u);
    if(behind)for(int y=E-2;y<=E+2;y++)for(int x=0;x<SOM_RIG_BOX;x++){       /* the back of the neck is under hair, not bare */
        if(y<0||y>=SOM_RIG_BOX)continue;
        const uint8_t c=out->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];
        if(c==6u||c==7u)som_edit_put(out,x,y,c==6u||y==E+2?2u:3u);
    }
    for(int hv=0;hv<SOM_HEAD_SIZE;hv++)for(int hu=0;hu<SOM_HEAD_SIZE;hu++){
        const uint8_t role=som_head_hair_role(e,v,hu,hv);
        if(!role)continue;
        const int x=o.x+hu,y=o.y+hv;
        if(som_head_keeps(parts,x,y)&&!(host->view==SOM_RIG_BACK&&y>E)){       /* down his back it falls over his arms */if(stats&&parts->at[y][x]==SOM_PT_FACE)stats->kept_face++;continue;}
        const int ex=x+SOM_EDIT_MARGIN,ey=y+SOM_EDIT_MARGIN;
        if(ex<0||ey<0||ex>=SOM_EDIT_BOX||ey>=SOM_EDIT_BOX)continue;
        uint8_t c=som_head_index(e,who,role,pal);
        if(behind&&((y>=E-2&&(role==1u||role>=15u))||(y>=E-6&&c==15u))&&                       /* a shadow or a collar low at the back reads as eyes and teeth */
           som_head_role(e,v,hu-1,hv)&&som_head_role(e,v,hu+1,hv)&&som_head_role(e,v,hu,hv-1))c=role==1u?2u:3u;
        out->px[ey][ex]=c;out->asym[ey][ex]=1;out->any=1;
        if(stats)stats->drawn++;
    }
    /* 3. the bare skull shows only under or between the new hair: what sticks
     * out in front of it (a helmet's or a hood's narrower side view) goes.
     * The forehead rows stay, and so does a bald crown between its hair. */
    for(int y=0;y<E-2&&y<SOM_RIG_BOX;y++){
        const int ey=y+SOM_EDIT_MARGIN;
        int l=SOM_EDIT_BOX,r=-1;
        for(int x=0;x<SOM_EDIT_BOX;x++)if(out->asym[ey][x]){if(x<l)l=x;r=x;}
        for(int x=0;x<SOM_RIG_BOX;x++){
            const int ex=x+SOM_EDIT_MARGIN;
            const uint8_t c=out->px[ey][ex];
            if((c!=6u&&c!=7u)||out->asym[ey][ex])continue;
            if(ex>l&&ex<r){                                   /* between two tufts no wider than a parting: air, not skin */
                int a=ex,b=ex;while(a>l&&!out->asym[ey][a])a--;while(b<r&&!out->asym[ey][b])b++;
                if(b-a>3)continue;
            }
            int under=0;
            for(int up=0;up<ey&&!under;up++)under=out->asym[up][ex];
            if(!under){out->px[ey][ex]=0;if(stats&&stats->skull)stats->skull--;}
        }
    }
    /* 4. from the side the bare forehead ends where his face does: his own hair
     * overhung it, and a skull that wide stuck out like a spike. */
    if(host->view==SOM_RIG_RIGHT||host->view==SOM_RIG_LEFT){
        const int right=host->view==SOM_RIG_RIGHT,front=som_head_front(host,parts);
        if(front>=0)for(int y=0;y<E&&y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
            uint8_t *c=&out->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];
            if((*c!=6u&&*c!=7u)||out->asym[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN])continue;
            const int past=right?x-front:front-x;
            if(past>0)*c=past==1?1u:0u;
        }
    }
    /* 5. no holes between the new hair and his cheek */
    if(!behind)for(int y=E-2;y<=E+3;y++)for(int x=1;x<SOM_RIG_BOX-1;x++){
        if(y<0||y>=SOM_RIG_BOX||out->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]!=0)continue;
        int l=0,r=0;
        for(int d=1;d<=4;d++)for(int k=-1;k<=1;k+=2){
            const int u=x+k*d;if(u<0||u>=SOM_RIG_BOX)continue;
            const uint8_t c=out->px[y+SOM_EDIT_MARGIN][u+SOM_EDIT_MARGIN];
            if(c==0xFFu?up[y][u]:c){if(k<0)l=1;else r=1;}
        }
        if(l&&r)out->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]=6u;
    }
    return out->any;
}
/* How well a head fits a hero, from its composition on the standing
 * pictures: the share of its hairstyle that had to give way to the face
 * (a head built for a longer face). Shown in the creator. */
enum { SOM_FIT_GOOD, SOM_FIT_ROUGH, SOM_FIT_POOR };
static inline unsigned som_head_fit_grade(const SomHeadStats *s){
    const unsigned total=s->drawn+s->kept_face;
    if(!total)return SOM_FIT_POOR;
    return s->kept_face*10u<=total?SOM_FIT_GOOD:s->kept_face*4u<=total?SOM_FIT_ROUGH:SOM_FIT_POOR;
}
/* The tiles to draw instead this frame: tile -> 64 colour indices. */
typedef struct {
    uint8_t has[512];
    uint8_t pixels[512][64];
} SomHeadTiles;
/* A composed picture with a head, cached by everything it depends on. */
typedef struct {
    uint64_t key;
    SomFrameRig rig;
    SomAnatomyOrigin placed;
    SomHeadStats stats;
    SomHairEdit edit;                    /* x0, y0 relative to the canvas */
} SomHeadCacheEntry;
/* 32 pictures per hero: a walk cycle in four directions plus a swing
 * (real ROM, anatomy_party: 6.6% of lookups missed, 7.5% with 8 ways;
 * mostly first sightings). Untouched ways cost no memory (static). */
#define SOM_HEAD_CACHE_WAYS 32u
typedef struct {
    SomHeadCacheEntry entry[3][SOM_HEAD_CACHE_WAYS];
    unsigned next[3];
    unsigned long hits,misses;
    uint8_t img[3][SOM_RIG_BOX][SOM_RIG_BOX],known[3];uint64_t picture[3];
} SomHeadCache;
static inline uint64_t som_head_cache_key(uint64_t fingerprint,unsigned hint,unsigned revision,
                                          const uint8_t *e,const uint8_t pal[32],const SomRigOverride *fix){
    uint64_t h=fingerprint;
    const uint8_t extra[8]={(uint8_t)hint,e?e[0]:0u,(uint8_t)SOM_RIG_REVISION,(uint8_t)(fix?fix->dx:0),
                            (uint8_t)(fix?fix->dy:0),(uint8_t)(fix!=NULL),(uint8_t)revision,(uint8_t)(revision>>8)};
    for(unsigned i=0;i<8u;i++){h^=extra[i];h*=1099511628211ull;}
    for(unsigned i=0;pal&&i<32u;i++){h^=pal[i];h*=1099511628211ull;}
    h^=(uint64_t)(uintptr_t)e;h*=1099511628211ull;
    return h?h:1u;
}
/* The whole per-hero step: picture -> rig -> head -> edit, through the
 * cache. Returns the entry (edit x0/y0 still canvas-relative) or NULL. */
static inline const SomHeadCacheEntry *som_head_dress(SomHeadCache *cache,
        const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,
        const uint8_t *e,const SomHeadRig *head,const uint8_t pal[32],
        const SomRigOverride *overrides,size_t override_count){
    if(who>2u||!e||!head)return NULL;
    /* the same picture as last frame: comparing is far cheaper than hashing */
    if(!cache->known[who]||memcmp(cache->img[who],img,sizeof(cache->img[who]))){
        memcpy(cache->img[who],img,sizeof(cache->img[who]));cache->known[who]=(uint8_t)(1u+(unsigned)som_rig_known(img,who));
        cache->picture[who]=som_rig_fingerprint(&img[0][0],SOM_RIG_BOX*SOM_RIG_BOX,who);
    }
    const uint64_t fp=cache->picture[who];
    const SomRigOverride *fix=som_rig_override_find(overrides,override_count,fp,who);
    const uint64_t key=som_head_cache_key(fp,cache->known[who]>1u?SOM_RIG_NONE:hint,head->revision,e,pal,fix);
    for(unsigned i=0;i<SOM_HEAD_CACHE_WAYS;i++)
        if(cache->entry[who][i].key==key){cache->hits++;return &cache->entry[who][i];}
    cache->misses++;
    SomHeadCacheEntry *c=&cache->entry[who][cache->next[who]++%SOM_HEAD_CACHE_WAYS];
    c->key=0;
    static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts parts;static SomHairEdit turned;
    if(!som_rig_measure_parts(img,who,hint,&c->rig,up,&parts))return NULL;
    int sx2=c->rig.skull2,sy=c->rig.skull.y;
    if(fix){c->rig.source=SOM_RIG_SOURCE_AUTHORED;sx2+=2*fix->dx;sy+=fix->dy;}
    SomHairEdit *to=c->rig.orient?&turned:&c->edit;
    som_head_compose(to,(const uint8_t(*)[SOM_RIG_BOX])up,who,&c->rig,&parts,sx2,sy,e,head,pal,&c->placed,&c->stats);
    if(c->rig.orient){                                   /* the edit turns back with the head */
        som_edit_turn(&turned,&c->edit,4u-c->rig.orient);
        const SomAnatomyPoint p=som_rig_turn((SomAnatomyPoint){(int16_t)c->placed.x,(int16_t)c->placed.y},4u-c->rig.orient,SOM_RIG_BOX);
        c->placed=(SomAnatomyOrigin){p.x,p.y};
    }
    som_rig_unturn(&c->rig);
    c->key=key;
    return c;
}
/* An edit (an own-hair style, or a borrowed head from som_head_dress)
 * through the hero's tiles: each of his pixels the canvas changes is drawn
 * changed by the core; done[][] marks the canvas cells that went through a
 * tile (the rest the proxy paints, under anything in front of him). Every
 * tile of a hero piece is his own, blank quarters included, except a tile
 * the frame draws twice (the girl's and the sprite's mirrored head halves):
 * it carries one picture for both, so it only takes the mirror-safe edits
 * (the hair removal) and the asymmetric cells are left to the paint.
 * Returns how many tiles changed. */
static inline unsigned som_heads_edit_tiles(SomHeadTiles *out,unsigned who,const uint8_t *oam,const uint8_t *vram,
                                            const SomHairEdit *ed,uint8_t done[SOM_EDIT_BOX][SOM_EDIT_BOX]){
    unsigned n=0;
    memset(done,0,SOM_EDIT_BOX*SOM_EDIT_BOX);
    if(!ed->any)return 0;
    uint8_t uses[512];memset(uses,0,sizeof(uses));
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8);
        for(unsigned q=0;q<4u;q++){
            const unsigned tile=(base&256u)|((base+(q&1u)+16u*(q>>1))&255u);
            if(uses[tile]<255u)uses[tile]++;
        }
    }
    uint8_t mine[512];memset(mine,0,sizeof(mine));
    static uint16_t cell[512][64];                       /* a full edit's shared tiles: where each of their pixels showed first */
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        const int py=o[1];
        if(px+16<=ed->x0||px>=ed->x0+SOM_EDIT_BOX||py+16<=ed->y0||py>=ed->y0+SOM_EDIT_BOX)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8),hflip=(o[3]>>6)&1u,vflip=(o[3]>>7)&1u;
        for(unsigned q=0;q<4u;q++){
            const unsigned tile=(base&256u)|((base+(q&1u)+16u*(q>>1))&255u);
            const int shared=uses[tile]>1u;
            if(out->has[tile]&&!mine[tile])continue;     /* another hero's picture */
            if(mine[tile]&&!shared)continue;
            uint8_t *dst=out->pixels[tile];
            if(!mine[tile]){
                for(unsigned ty=0;ty<8u;ty++){
                    const uint8_t *row=som_armour_row(vram,base,q&1u,(q>>1)*8u+ty);
                    for(unsigned tx=0;tx<8u;tx++){
                        const unsigned bit=7u-tx;
                        dst[ty*8u+tx]=(uint8_t)(((row[0]>>bit)&1u)|(((row[1]>>bit)&1u)<<1)|
                                                (((row[16]>>bit)&1u)<<2)|(((row[17]>>bit)&1u)<<3));
                    }
                }
            }
            int touched=0;
            for(unsigned ty=0;ty<8u;ty++)for(unsigned tx=0;tx<8u;tx++){
                const unsigned ux=(q&1u)*8u+tx,uy=(q>>1)*8u+ty;
                const int sx=px+(int)(hflip?15u-ux:ux),sy=py+(int)(vflip?15u-uy:uy);
                const int cx=sx-ed->x0,cy=sy-ed->y0;
                if(cx<0||cy<0||cx>=SOM_EDIT_BOX||cy>=SOM_EDIT_BOX||(ed->px[cy][cx]==0xFFu&&!(shared&&ed->full)))continue;
                if(shared&&ed->full){                    /* both places agree: the tile; else clear, and both are painted */
                    const unsigned at=ty*8u+tx,v=ed->px[cy][cx]==0xFFu?0u:ed->px[cy][cx];
                    if(!mine[tile]){cell[tile][at]=(uint16_t)(cy*SOM_EDIT_BOX+cx);dst[at]=(uint8_t)v;done[cy][cx]=1;}
                    else if(dst[at]==v)done[cy][cx]=1;
                    else{const unsigned f=cell[tile][at];dst[at]=0;done[cy][cx]=0;done[f/SOM_EDIT_BOX][f%SOM_EDIT_BOX]=0;}
                    touched=1;continue;
                }
                if(shared&&ed->asym[cy][cx])continue;    /* painted instead */
                dst[ty*8u+tx]=ed->px[cy][cx];done[cy][cx]=1;touched=1;
            }
            if(!mine[tile]){mine[tile]=1;if(!out->has[tile]&&touched){out->has[tile]=1;n++;}}
            else if(touched&&!out->has[tile]){out->has[tile]=1;n++;}
        }
    }
    return n;
}
/* Prepared bald and hair frames (tools/som_hair_frames.py): style-tagged
 * pieces keyed by the FNV-1a 64 of their four source tiles. Entries contain
 * 16 x 16 colour indices as stored, before the core applies OAM flips. */
#define SOM_FRAME_ENTRY (16u+256u)
typedef struct { uint8_t *data; unsigned count; } SomFramePack;
static inline void som_frames_free(SomFramePack *p){free(p->data);p->data=NULL;p->count=0;}
static inline int som_frames_parse(SomFramePack *p,const uint8_t *b,size_t size){
    som_frames_free(p);
    if(!b||size<13u||memcmp(b,"SOMHAIRF3",9))return 0;
    const unsigned n=b[9]|(unsigned)b[10]<<8|(unsigned)b[11]<<16|(unsigned)b[12]<<24;
    if(!n||n>65536u||size<13u+(size_t)n*SOM_FRAME_ENTRY)return 0;
    p->data=(uint8_t*)malloc((size_t)n*SOM_FRAME_ENTRY);
    if(!p->data)return 0;
    memcpy(p->data,b+13,(size_t)n*SOM_FRAME_ENTRY);p->count=n;
    return 1;
}
static inline uint64_t som_frame_key_at(const SomFramePack *p,unsigned i){
    const uint8_t *e=p->data+(size_t)i*SOM_FRAME_ENTRY+8u;uint64_t k=0;
    for(unsigned b=0;b<8u;b++)k|=(uint64_t)e[b]<<(8u*b);
    return k;
}
static inline unsigned som_frame_style_at(const SomFramePack *p,unsigned i){
    const uint8_t *e=p->data+(size_t)i*SOM_FRAME_ENTRY;
    return e[0]|(unsigned)e[1]<<8;
}
static inline int som_frame_context_cmp(const SomFramePack *p,unsigned i,unsigned style,unsigned view,
                                        unsigned mirror,int dx,int dy,unsigned hflip,unsigned vflip){
    const uint8_t *e=p->data+(size_t)i*SOM_FRAME_ENTRY;
    const unsigned es=e[0]|(unsigned)e[1]<<8;
    if(es!=style)return es<style?-1:1;
    if(e[2]!=view)return e[2]<view?-1:1;
    if(e[3]!=mirror)return e[3]<mirror?-1:1;
    if((int8_t)e[4]!=dx)return (int8_t)e[4]<dx?-1:1;
    if((int8_t)e[5]!=dy)return (int8_t)e[5]<dy?-1:1;
    if(e[6]!=hflip)return e[6]<hflip?-1:1;
    if(e[7]!=vflip)return e[7]<vflip?-1:1;
    return 0;
}
static inline const uint8_t *som_frames_find(const SomFramePack *p,unsigned style,unsigned view,unsigned mirror,
                                            int dx,int dy,unsigned hflip,unsigned vflip,uint64_t key){
    unsigned lo=0,hi=p->count;
    while(lo<hi){
        const unsigned mid=(lo+hi)/2u;
        const int cmp=som_frame_context_cmp(p,mid,style,view,mirror,dx,dy,hflip,vflip);
        const uint64_t k=som_frame_key_at(p,mid);
        if(!cmp&&k==key)return p->data+(size_t)mid*SOM_FRAME_ENTRY+16u;
        if(cmp<0||(!cmp&&k<key))lo=mid+1u;else hi=mid;
    }
    return NULL;
}
static inline int som_frames_has_style(const SomFramePack *p,unsigned style){
    unsigned lo=0,hi=p->count;
    while(lo<hi){
        const unsigned mid=(lo+hi)/2u,s=som_frame_style_at(p,mid);
        if(s==style)return 1;
        if(s<style)lo=mid+1u;else hi=mid;
    }
    return 0;
}
/* The video memory bytes of tile tt (SNES 4bpp, 32 bytes). */
static inline const uint8_t *som_vram_tile(const uint8_t *vram,unsigned tt){
    const unsigned word=(tt&256u?0x7000u:0x6000u)+(tt&255u)*16u;
    return vram+((word*2u)&0xFFFFu);
}
typedef struct {int x,y,valid;unsigned view,mirror;} SomFrameAnchor;
static inline unsigned som_frame_pixel(const uint8_t *vram,unsigned base,unsigned x,unsigned y){
    const uint8_t *row=som_armour_row(vram,base,x/8u,y);
    const unsigned bit=7u-(x&7u);
    return ((row[0]>>bit)&1u)|(((row[1]>>bit)&1u)<<1)|
           (((row[16]>>bit)&1u)<<2)|(((row[17]>>bit)&1u)<<3);
}
/* Locate this native pose's head from its pixels, using the same eye and
 * hair rules as the offline compiler. No replacement pixels are composed. */
static inline SomFrameAnchor som_frame_anchor(unsigned who,const uint8_t *oam,const uint8_t *vram){
    SomFrameAnchor a={0,0,0,0,0};
    int minx=INT_MAX,miny=INT_MAX,maxx=INT_MIN;
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8),hf=(o[3]>>6)&1u,vf=(o[3]>>7)&1u;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++){
            const unsigned c=som_frame_pixel(vram,base,x,y);
            if(c<2u||c>4u)continue;
            const int sx=px+(int)(hf?15u-x:x),sy=o[1]+(int)(vf?15u-y:y);
            if(sx<minx)minx=sx;
            if(sx>maxx)maxx=sx;
            if(sy<miny)miny=sy;
        }
    }
    if(minx==INT_MAX)return a;
    a.valid=1;
    const int cx=(minx+maxx+1)/2;
    int sumx=0,sumy=0,count=0,columns[512]={0};
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8),hf=(o[3]>>6)&1u,vf=(o[3]>>7)&1u;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        for(unsigned y=0;y<16u;y++)for(unsigned x=0;x<16u;x++){
            if(som_frame_pixel(vram,base,x,y)!=15u)continue;
            const int sx=px+(int)(hf?15u-x:x),sy=o[1]+(int)(vf?15u-y:y);
            if(sy<miny+3||sy>=miny+24||sx<minx-4||sx>maxx+4)continue;
            sumx+=sx;sumy+=sy;count++;
            if(sx>=-256&&sx<256)columns[sx+256]=1;
        }
    }
    if(!count){a.view=0;a.x=cx;a.y=miny;return a;}
    const int ex=sumx/count,ey=sumy/count;
    unsigned clusters=0;int previous=-9;
    for(int i=0;i<512;i++)if(columns[i]){if(i-previous>2)clusters++;previous=i;}
    if(clusters>=2u){a.view=1;a.x=ex;a.y=ey;}
    else{a.view=2u;a.mirror=ex<cx;a.x=ex;a.y=ey;}
    return a;
}
/* Hero who's pieces the pack knows, as replacement tiles. Returns how many. */
static inline unsigned som_frames_hero(SomHeadTiles *out,const SomFramePack *p,unsigned who,
                                       const uint8_t *oam,const uint8_t *vram,unsigned style){
    unsigned n=0;
    if(!p->count)return 0;
    const SomFrameAnchor anchor=som_frame_anchor(who,oam,vram);
    if(!anchor.valid)return 0;
    uint8_t ambiguous[512]={0};
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8);
        const unsigned hflip=(o[3]>>6)&1u,vflip=(o[3]>>7)&1u;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        const int dx=px-anchor.x,dy=(int)o[1]-anchor.y;
        unsigned tiles[4];uint64_t h=1469598103934665603ull;
        for(unsigned q=0;q<4u;q++){
            tiles[q]=(base&256u)|((base+(q&1u)+16u*(q>>1))&255u);
            const uint8_t *t=som_vram_tile(vram,tiles[q]);
            for(unsigned b=0;b<32u;b++){h^=t[b];h*=1099511628211ull;}
        }
        if(!h)h=1u;
        const uint8_t *pixels=som_frames_find(p,style,anchor.view,anchor.mirror,dx,dy,hflip,vflip,h);
        {   /* FLXTR_SOM_HAIR_DEBUG: pieces with hair (2-4) the pack missed */
            extern unsigned long som_frames_seen,som_frames_hit,som_frames_miss;
            int hair=0;
            for(unsigned q=0;q<4u&&!hair;q++){
                const uint8_t *t=som_vram_tile(vram,tiles[q]);
                for(unsigned y=0;y<8u&&!hair;y++)for(unsigned b=0;b<8u;b++){
                    const unsigned c=((t[2u*y]>>b)&1u)|(((t[2u*y+1u]>>b)&1u)<<1)|(((t[16u+2u*y]>>b)&1u)<<2)|(((t[17u+2u*y]>>b)&1u)<<3);
                    if(c>=2u&&c<=4u){hair=1;break;}
                }
            }
            som_frames_seen++;
            if(pixels)som_frames_hit++;else if(hair){som_frames_miss++;
                static unsigned logged;
                static int dbg=-1;
                if(dbg<0){const char *e=getenv("FLXTR_SOM_HAIR_DEBUG");dbg=e&&!strcmp(e,"1");}
                if(dbg&&logged<12u){logged++;fprintf(stderr,"[som-ai] HAIR miss key %016llx tiles %03X %03X %03X %03X\n",
                    (unsigned long long)h,tiles[0],tiles[1],tiles[2],tiles[3]);}
            }
        }
        if(!pixels)continue;
        for(unsigned q=0;q<4u;q++){
            const unsigned tile=tiles[q];
            if(ambiguous[tile])continue;
            uint8_t candidate[64];
            for(unsigned ty=0;ty<8u;ty++)for(unsigned tx=0;tx<8u;tx++)
                candidate[ty*8u+tx]=pixels[((q>>1)*8u+ty)*16u+(q&1u)*8u+tx];
            if(out->has[tile]){
                if(memcmp(out->pixels[tile],candidate,sizeof(candidate))){out->has[tile]=0;ambiguous[tile]=1;n--;}
                continue;
            }
            memcpy(out->pixels[tile],candidate,sizeof(candidate));
            out->has[tile]=1;n++;
        }
    }
    return n;
}
#endif
