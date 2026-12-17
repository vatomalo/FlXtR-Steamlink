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
#define SOM_HEAD_ENTRY (SOM_HEAD_PIXELS+3u*SOM_HEAD_SIZE*SOM_HEAD_SIZE)
#define SOM_HEADS_MAX 96u
typedef struct { uint8_t *data; unsigned count; } SomHeadPack;

static inline void som_heads_free(SomHeadPack *p){free(p->data);p->data=NULL;p->count=0;}
static inline int som_heads_parse(SomHeadPack *p,const uint8_t *bytes,size_t size){
    som_heads_free(p);
    if(!bytes||size<10u||memcmp(bytes,"SOMHEAD3",8))return 0;
    const unsigned n=bytes[8]|(unsigned)bytes[9]<<8;
    if(!n||n>SOM_HEADS_MAX||size<10u+(size_t)n*SOM_HEAD_ENTRY)return 0;
    p->data=(uint8_t*)malloc((size_t)n*SOM_HEAD_ENTRY);
    if(!p->data)return 0;
    memcpy(p->data,bytes+10,(size_t)n*SOM_HEAD_ENTRY);
    p->count=n;
    return 1;
}
static inline const uint8_t *som_head_entry(const SomHeadPack *p,unsigned i){
    return p->data&&i<p->count?p->data+(size_t)i*SOM_HEAD_ENTRY:NULL;
}
/* RGB of the source's own hair (dark, mid, light), k 0..2. */
static inline const uint8_t *som_head_hair(const uint8_t *e,unsigned k){return e+1u+3u*(k<3u?k:2u);}
/* The role at (x, y) of view 0 up, 1 down, 2 side (facing right). */
static inline uint8_t som_head_role(const uint8_t *e,unsigned view,int x,int y){
    if(x<0||y<0||x>=SOM_HEAD_SIZE||y>=SOM_HEAD_SIZE||view>2u)return 0;
    return e[SOM_HEAD_PIXELS+view*SOM_HEAD_SIZE*SOM_HEAD_SIZE+(unsigned)y*SOM_HEAD_SIZE+(unsigned)x]&0x7Fu;
}
/* The head's eye centre in view 0-2 (the pack measured it): 1 if known.
 * A side view without one borrows the front's. */
static inline int som_head_eyes(const uint8_t *e,unsigned view,int *x,int *y){
    if(!e||view>2u)return 0;
    const uint8_t *p=e+SOM_HEAD_EYES+2u*view;
    if(p[0]==0xFFu&&view==2u)p=e+SOM_HEAD_EYES+2u;
    if(p[0]==0xFFu)return 0;
    *x=p[0];*y=p[1];
    return 1;
}
/* A head's lower facial attachment landmark, measured from semantic skin
 * pixels rather than the 16x16 rectangle.  This is cached by the ROM-derived
 * asset pack at load time in the final build; the bounded scan here also
 * keeps legacy SOMHEAD3 packs readable. */
static inline SomAnatomyPoint som_head_neck(const uint8_t *e,unsigned view){
    SomAnatomyPoint p={8,14};
    if(!e)return p;
    if(view>=3u)view=1u;
    int ex=8,ey=12;
    if(!som_head_eyes(e,view,&ex,&ey)&&!som_head_eyes(e,1u,&ex,&ey)){
        ex=8;ey=12;
    }
    if(view==0u)ex=SOM_HEAD_SIZE-1-ex;
    int best_y=-1,sum_x=0,count=0;
    for(int y=ey+2;y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
        const uint8_t role=som_head_role(e,view,x,y);
        if(role<5u||role>7u||x<ex-5||x>ex+5)continue;
        if(y>best_y){best_y=y;sum_x=x;count=1;}
        else if(y==best_y){sum_x+=x;count++;}
    }
    if(count){p.x=(int16_t)(sum_x/count);p.y=(int16_t)best_y;}
    else {p.x=(int16_t)ex;p.y=(int16_t)(ey+4);}
    return p;
}
static inline uint8_t som_head_hair_role(const uint8_t *e,unsigned view,int x,int y);
/* Asset-authored semantic measurements for all four facing variants.  The
 * role map encodes face, hair and skin independently, so these landmarks do
 * not depend on transparent rectangle padding. */
static inline int som_head_rig_measure(const uint8_t *e,SomHeadRig *rig){
    if(!e||!rig)return 0;
    memset(rig,0,sizeof(*rig));rig->asset_id=e[0];
    unsigned max_w=0,max_h=0;
    for(unsigned face=0;face<SOM_FACE_COUNT;face++){
        const unsigned view=face==SOM_FACE_UP?0u:face==SOM_FACE_DOWN?1u:2u;
        const int mirror=face==SOM_FACE_LEFT;
        int left=SOM_HEAD_SIZE,top=SOM_HEAD_SIZE,right=-1,bottom=-1;
        int hair_l=SOM_HEAD_SIZE,hair_t=SOM_HEAD_SIZE,hair_r=-1,hair_b=-1;
        int ex=8,ey=12; (void)som_head_eyes(e,view,&ex,&ey);
        if(view==0u){ex=SOM_HEAD_SIZE-1-ex;}
        if(mirror)ex=SOM_HEAD_SIZE-1-ex;
        for(int y=0;y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
            const int xx=mirror?SOM_HEAD_SIZE-1-x:x;
            if(som_head_role(e,view,x,y)){
                if(xx<left)left=xx;
                if(xx>right)right=xx;
                if(y<top)top=y;
                if(y>bottom)bottom=y;
            }
            if(som_head_hair_role(e,view,x,y)){
                if(xx<hair_l)hair_l=xx;
                if(xx>hair_r)hair_r=xx;
                if(y<hair_t)hair_t=y;
                if(y>hair_b)hair_b=y;
            }
        }
        if(right<left||bottom<top)return 0;
        const unsigned width=(unsigned)(right-left+1),height=(unsigned)(bottom-top+1);
        if(width>max_w)max_w=width;
        if(height>max_h)max_h=height;
        rig->hair_min[face]=(SomAnatomyPoint){(int16_t)(hair_l==SOM_HEAD_SIZE?left:hair_l),(int16_t)(hair_t==SOM_HEAD_SIZE?top:hair_t)};
        rig->hair_max[face]=(SomAnatomyPoint){(int16_t)(hair_r<0?right:hair_r),(int16_t)(hair_b<0?bottom:hair_b)};
        rig->face_centre[face]=(SomAnatomyPoint){(int16_t)ex,(int16_t)ey};
        rig->neck[face]=som_head_neck(e,view);
        if(mirror)rig->neck[face].x=(int16_t)(SOM_HEAD_SIZE-1-rig->neck[face].x);
        int chin_y=-1,chin_x=0,n=0;
        for(int y=ey+2;y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
            const unsigned c=som_head_role(e,view,x,y);
            if(c<5u||c>7u||abs((mirror?SOM_HEAD_SIZE-1-x:x)-ex)>5)continue;
            if(y>chin_y){chin_y=y;chin_x=mirror?SOM_HEAD_SIZE-1-x:x;n=1;}
            else if(y==chin_y){chin_x+=mirror?SOM_HEAD_SIZE-1-x:x;n++;}
        }
        rig->chin[face]=n?(SomAnatomyPoint){(int16_t)(chin_x/n),(int16_t)chin_y}:
            rig->neck[face];
    }
    rig->width=(uint8_t)max_w;rig->height=(uint8_t)max_h;
    rig->profile=(uint8_t)(max_w*4u<max_h?1u:max_w>max_h?2u:0u);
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
    if(x<0||y<0||x>=SOM_HEAD_SIZE||y>=SOM_HEAD_SIZE||view>2u||!e)return 0;
    const uint8_t raw=e[SOM_HEAD_PIXELS+view*SOM_HEAD_SIZE*SOM_HEAD_SIZE+(unsigned)y*SOM_HEAD_SIZE+(unsigned)x];
    return raw&0x80u?(uint8_t)(raw&0x7Fu):0u;            /* the pack marked the hairstyle by shape */
}
/* The tiles to draw instead this frame: tile -> 64 colour indices. */
typedef struct {
    uint8_t has[512];
    uint8_t pixels[512][64];
    /* where each hero's head went this frame (for the class headband) */
    uint8_t on[3],view[3],mirror[3];
    int hx[3],hy[3],eye[3];
    const uint8_t *entry[3];
} SomHeadTiles;

/* One hero: who 0..2, head entry e, OAM shadow oam (544 bytes), VRAM, the
 * hero's live palette (16 BGR555). Returns how many tiles it replaced. */
static inline unsigned som_heads_hero(SomHeadTiles *out,const uint8_t *e,unsigned who,unsigned facing,
                                      const uint8_t *oam,const uint8_t *vram,const uint8_t pal[32],
                                      const uint8_t body[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],int body_x0,int body_y0){
    if(!e||!oam||!vram||who>2u)return 0;
    /* Anchored on the head's own piece (player, 2026-11-27: "the heads
     * connect badly to animations"): the hero's 16 x 16 piece with the most
     * hair (indices 2-4) this frame, and any piece beside it on the same row
     * with hair (the girl's and the sprite's mirrored halves). Arms, raised
     * hands and the body never move the head. */
    int best=-1,best_hair=0,hp_y=0,hp_l=0,hp_r=0;
    int hair_of[128];
    for(unsigned j=0;j<128u;j++){
        hair_of[j]=0;
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8);
        int count=0;
        for(unsigned v=0;v<16u;v++)for(unsigned half=0;half<2u;half++){
            const uint8_t *row=som_armour_row(vram,base,half,v);
            for(unsigned b=0;b<8u;b++){
                const unsigned c=((row[0]>>b)&1u)|(((row[1]>>b)&1u)<<1)|(((row[16]>>b)&1u)<<2)|(((row[17]>>b)&1u)<<3);
                count+=c>=2u&&c<=4u;
            }
        }
        hair_of[j]=count;
        if(count>best_hair){best_hair=count;best=(int)j;}
    }
    if(best<0||best_hair<6)return 0;
    {
        const uint8_t *o=oam+4u*(unsigned)best;
        const unsigned hb=(oam[512u+(unsigned)best/4u]>>(2u*((unsigned)best%4u)))&3u;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        hp_y=o[1];hp_l=px;hp_r=px+16;
        for(unsigned j=0;j<128u;j++){
            const uint8_t *q=oam+4u*j;
            if(!hair_of[j]||hair_of[j]*4<best_hair||q[1]!=o[1])continue;
            const unsigned hq=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
            int qx=q[0]+256*(int)(hq&1u);if(qx>=256)qx-=512;
            if(qx<hp_l)hp_l=qx;
            if(qx+16>hp_r)hp_r=qx+16;
        }
    }
    const int side=facing==0x02u||facing==0x82u;
    const unsigned view=side?2u:facing==0x00u?0u:1u;
    const int mirror=facing==0x82u;
    /* By the eyes (player, 2026-11-27: "use the eyes to place the
     * hairstyles"): the head's eye centre (the pack's, per view) goes on the
     * hero's own, the mean of his eye whites (index 15) in the head piece and
     * the piece below it this frame. When his eyes do not show (from behind,
     * mid-turn) the last offset seen for this view, relative to the head
     * piece, is used. */
    static int seen[3][3],off_x[3][3]={{0,0,0},{0,0,0},{0,0,0}},off_y[3][3]={{13,13,13},{13,13,13},{13,13,13}};
    {
        int sx_sum=0,sy_sum=0,count=0;
        for(unsigned j=0;view!=0u&&j<128u;j++){
            const uint8_t *q=oam+4u*j;
            if(!som_armour_piece(q,who))continue;
            const unsigned hq=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
            if(hq&2u||q[1]<hp_y||q[1]>hp_y+16)continue;
            int qx=q[0]+256*(int)(hq&1u);if(qx>=256)qx-=512;
            const unsigned base=q[2]|((unsigned)(q[3]&1u)<<8),hflip=(q[3]>>6)&1u,vflip=(q[3]>>7)&1u;
            for(unsigned v=0;v<16u;v++)for(unsigned half=0;half<2u;half++){
                const uint8_t *row=som_armour_row(vram,base,half,v);
                for(unsigned b=0;b<8u;b++){
                    const unsigned c=((row[0]>>b)&1u)|(((row[1]>>b)&1u)<<1)|(((row[16]>>b)&1u)<<2)|(((row[17]>>b)&1u)<<3);
                    const unsigned ux=half*8u+(7u-b);
                    const int ex=qx+(int)(hflip?15u-ux:ux),ey=q[1]+(int)(vflip?15u-v:v);
                    if(c!=15u)continue;
                    if(ey-hp_y<4||ey-hp_y>22)continue;
                    sx_sum+=ex;sy_sum+=ey;count++;
                }
            }
        }
        const int mid=(hp_l+hp_r)/2;
        if(count){
            off_x[who][view]=sx_sum/count-mid;off_y[who][view]=sy_sum/count-hp_y;seen[who][view]=1;   /* rounded down, like the pack */
        }else if(!seen[who][view]&&seen[who][1]){                 /* never seen this way: the front's */
            off_x[who][view]=view==2u?off_x[who][view]:off_x[who][1];off_y[who][view]=off_y[who][1];
        }
    }
    int ey=-1;
    {int ignored_x=8;if(!som_head_eyes(e,view,&ignored_x,&ey)&&!som_head_eyes(e,1u,&ignored_x,&ey))ey=12;}
    int htop=-1;
    for(int y=0;y<SOM_HEAD_SIZE&&htop<0;y++)for(int x=0;x<SOM_HEAD_SIZE;x++)if(som_head_role(e,view,x,y)){htop=y;break;}
    if(htop<0)return 0;
    const int eye=ey;
    /* The caller already composed this exact OAM frame. Use its semantic
     * skin/neck row, bounded around the native head centre; never let an arm
     * or transparent frame edge become the socket. */
    SomAnatomyPoint local_socket={8,12};
    const int local_centre=(hp_l+hp_r)/2-body_x0,local_top=hp_y-body_y0;
    if(!body||!som_anatomy_skin_socket(&body[0][0],SOM_ARMOUR_BOX,SOM_ARMOUR_BOX,
           SOM_ARMOUR_BOX,who,local_centre,local_top,&local_socket,NULL)){
        local_socket=som_body_rigs[who].neck[view];
    }
    const SomAnatomyPoint body_socket={(int16_t)(body_x0+local_socket.x),
                                        (int16_t)(body_y0+local_socket.y)};
    static const uint8_t *head_cache[3];
    static SomHeadRig rig_cache[3];
    if(head_cache[who]!=e){
        if(!som_head_rig_measure(e,&rig_cache[who]))return 0;
        head_cache[who]=e;
    }
    const unsigned head_face=facing==0x00u?SOM_FACE_UP:facing==0x01u?SOM_FACE_DOWN:
        facing==0x82u?SOM_FACE_LEFT:SOM_FACE_RIGHT;
    SomAnatomyPoint head_socket=rig_cache[who].neck[head_face];
    const SomAnatomyOrigin attached=som_anatomy_attach((SomAnatomyOrigin){0,0},body_socket,head_socket);
    const int hx=attached.x,hy=attached.y;
    /* The hero's own hair (and the girl's bow, the sprite's puffs) goes above
     * his eyes where the new hair does not cover it; inside the skull it is
     * skin, so no hole opens over the forehead. His face and headband stay. */
    const int eye_line=hp_y+off_y[who][view],cx=(hp_l+hp_r)/2;
    int hair_top=SOM_HEAD_SIZE;                        /* the new hair's first row */
    for(int y=0;y<SOM_HEAD_SIZE&&hair_top==SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++)
        if(som_head_hair_role(e,view,x,y)){hair_top=y;break;}
    const uint16_t own_hair=who==0u?0x001Cu:who==1u?0x031Cu:0x011Cu;
    out->on[who]=1;out->hx[who]=hx;out->hy[who]=hy;out->eye[who]=eye;out->view[who]=(uint8_t)view;
    out->mirror[who]=(uint8_t)mirror;out->entry[who]=e;
    unsigned n=0;
    for(unsigned j=0;j<128u;j++){
        const uint8_t *o=oam+4u*j;
        if(!som_armour_piece(o,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        int px=o[0]+256*(int)(hb&1u);if(px>=256)px-=512;
        const int py=o[1];
        if(py+16<=hy||py>=hy+SOM_HEAD_SIZE)if(!(py==hp_y&&px+16>hp_l&&px<hp_r))continue;
        const int head_piece=py==hp_y&&px+16>hp_l&&px<hp_r;
        const unsigned base=o[2]|((unsigned)(o[3]&1u)<<8),hflip=(o[3]>>6)&1u,vflip=(o[3]>>7)&1u;
        for(unsigned q=0;q<4u;q++){
            const unsigned tile=(base&256u)|((base+(q&1u)+16u*(q>>1))&255u);   /* as the PPU wraps */
            if(out->has[tile])continue;                  /* drawn twice: the first picture */
            /* the native tile; blank tiles are left alone */
            uint8_t native[64];int any=0;
            for(unsigned ty=0;ty<8u;ty++){
                const uint8_t *row=som_armour_row(vram,base,q&1u,(q>>1)*8u+ty);
                for(unsigned tx=0;tx<8u;tx++){
                    const unsigned bit=7u-tx;
                    const uint8_t c=(uint8_t)(((row[0]>>bit)&1u)|(((row[1]>>bit)&1u)<<1)|
                                              (((row[16]>>bit)&1u)<<2)|(((row[17]>>bit)&1u)<<3));
                    native[ty*8u+tx]=c;any|=c;
                }
            }
            if(!any)continue;
            uint8_t *dst=out->pixels[tile];
            int touched=0;
            for(unsigned ty=0;ty<8u;ty++)for(unsigned tx=0;tx<8u;tx++){
                /* where this tile pixel lands on screen */
                const unsigned ux=(q&1u)*8u+tx,uy=(q>>1)*8u+ty;
                const int sx=px+(int)(hflip?15u-ux:ux),sy=py+(int)(vflip?15u-uy:uy);
                uint8_t c=native[ty*8u+tx];
                const int u=sx-hx,v=sy-hy;
                const uint8_t role=u>=0&&v>=0&&u<SOM_HEAD_SIZE&&v<SOM_HEAD_SIZE?
                    som_head_hair_role(e,view,mirror?SOM_HEAD_SIZE-1-u:u,v):0u;
                const int old_hair=(own_hair>>c&1u)!=0u,old_line=c==1u&&sy<eye_line-4;
                if(role){c=som_head_index(e,who,role,pal);touched=1;}
                else if(head_piece&&sy<eye_line&&(old_hair||old_line)){
                    const int dx=sx-cx<0?cx-sx:sx-cx,top=eye_line-11;
                    /* skin only under the new hair's top: above a shorter style the
                     * old hair's place is clear, not a block of skin */
                    const int skull=sy>=top&&sy>=hy+hair_top&&sy<=eye_line-2&&dx<=5&&!(sy<top+2&&dx>3);
                    c=skull?(uint8_t)(dx>=4||sy<top+1?6u:7u):0u;touched=1;
                }
                dst[ty*8u+tx]=c;
            }
            if(touched){out->has[tile]=1;n++;}
        }
    }
    return n;
}
/* An own-hair style's edits (som_hair_styles.h) through the hero's tiles:
 * each of his pixels the canvas changes is drawn changed by the core;
 * done[][] marks the canvas cells that went through a tile (the rest, beside
 * him, the proxy paints). Returns how many tiles changed. */
static inline unsigned som_heads_edit_tiles(SomHeadTiles *out,unsigned who,const uint8_t *oam,const uint8_t *vram,
                                            const SomHairEdit *ed,uint8_t done[SOM_EDIT_BOX][SOM_EDIT_BOX]){
    unsigned n=0;
    memset(done,0,SOM_EDIT_BOX*SOM_EDIT_BOX);
    if(!ed->any)return 0;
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
            if(out->has[tile])continue;
            uint8_t native[64];int any=0;
            for(unsigned ty=0;ty<8u;ty++){
                const uint8_t *row=som_armour_row(vram,base,q&1u,(q>>1)*8u+ty);
                for(unsigned tx=0;tx<8u;tx++){
                    const unsigned bit=7u-tx;
                    const uint8_t c=(uint8_t)(((row[0]>>bit)&1u)|(((row[1]>>bit)&1u)<<1)|
                                              (((row[16]>>bit)&1u)<<2)|(((row[17]>>bit)&1u)<<3));
                    native[ty*8u+tx]=c;any|=c;
                }
            }
            if(!any)continue;                             /* blank tiles: painted instead */
            uint8_t *dst=out->pixels[tile];
            int touched=0;
            for(unsigned ty=0;ty<8u;ty++)for(unsigned tx=0;tx<8u;tx++){
                const unsigned ux=(q&1u)*8u+tx,uy=(q>>1)*8u+ty;
                const int sx=px+(int)(hflip?15u-ux:ux),sy=py+(int)(vflip?15u-uy:uy);
                const int cx=sx-ed->x0,cy=sy-ed->y0;
                uint8_t c=native[ty*8u+tx];
                if(cx>=0&&cy>=0&&cx<SOM_EDIT_BOX&&cy<SOM_EDIT_BOX&&ed->px[cy][cx]!=0xFFu){
                    c=ed->px[cy][cx];done[cy][cx]=1;touched=1;
                }
                dst[ty*8u+tx]=c;
            }
            if(touched){out->has[tile]=1;n++;}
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
