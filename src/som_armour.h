#ifndef FLXTR_SOM_ARMOUR_H
#define FLXTR_SOM_ARMOUR_H
/* Visible armour on the heroes' native sprites (Phase C.2).
 *
 * A hero is drawn from 2-4 OAM pieces (16x16) whose tiles the game uploads
 * per animation frame: boy and girl rows 0x1C0-0x1CF, sprite 0x1E0-0x1E7
 * (0x1E8+ are the HUD portraits). Measured on the Turbo ROM (scratchpad probe
 * arm.c, 2026-11-26) over standing, walking in four directions and swings:
 *   boy    hair 2,3,4; shirt 8,9 with dark stripes 10 - 8/9 are also the
 *          face, so the torso starts below the last hair row of the top piece;
 *          arms 5,6,7; trousers 11,12; gloves/boots 13,14.
 *   girl   hair 2,3,4 (and bow 8,9); face 5,6,7,15; dress 10,11,12 (top and
 *          skirt); the torso is the 6 rows under her hair.
 *   sprite hair 2,3,4,8 hanging beside the face; tunic 10,11,12 (also in the
 *          cap), so the torso starts at the first tunic row 9+ rows down.
 * The mask is therefore palette index AND body band, per hero and per frame:
 * it follows every pose the game draws and never takes the face, hands, hair,
 * legs or the weapon (separate tiles). Pixels covered by other sprites or
 * scenery are left alone by the painter (it only replaces a pixel that still
 * shows the native colour).
 *
 * The outfit is data (SomOutfit): layers per body slot with their own colours,
 * separate from discipline and stats. Only the torso layer is drawn so far. */
#include <stdint.h>
#include <string.h>
#include "som_planar_cache.h"
#include "som_hero_pal.h"

#define SOM_ARMOUR_BOX 48
enum { SOM_SLOT_TORSO, SOM_SLOT_COUNT };      /* head, arms, legs, ... later */

typedef struct {
    uint8_t torso;          /* bit per palette index */
    uint8_t hair;
} SomArmourIdx;
typedef struct {
    uint16_t torso_mask, hair_mask;
    uint8_t neck_from_hair; /* 1: below the last hair row; 0: first torso row */
    uint8_t head_rows;      /* rows from the top that are never torso */
    uint8_t head_scan;      /* rows from the top searched for hair */
    uint8_t height;         /* torso rows */
} SomArmourBody;
static const SomArmourBody som_armour_body[3]={
    {(1u<<8)|(1u<<9)|(1u<<10),(1u<<2)|(1u<<3)|(1u<<4),1,14,16,8},  /* boy: head 14 rows */
    {(1u<<10)|(1u<<11)|(1u<<12),(1u<<2)|(1u<<3)|(1u<<4),1,14,18,6},/* girl */
    {(1u<<10)|(1u<<11)|(1u<<12),0,0,9,0,8},                        /* sprite */
};

/* A hero's own body piece (not the weapon, not the HUD portrait). */
static inline int som_armour_piece(const uint8_t *e,unsigned who){
    const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8),row=tile&~0x10u;
    const int body=(row>=0x1C0u&&row<0x1D0u&&(who||row<0x1C8u))||(row>=0x1E0u&&row<0x1E8u);
    return body&&((e[3]>>1)&7u)==som_hero_pal(who)&&e[1]<0xC0u;
}
static inline unsigned som_armour_tile_pixel(const uint8_t *vram,unsigned tile,unsigned px,unsigned py){
    const unsigned word=(tile&0x100u?0x7000u:0x6000u)+(tile&0xFFu)*16u;
    const uint8_t *t=vram+((word*2u)&0xFFFFu);
    const unsigned bit=7u-px;
    return ((t[2u*py]>>bit)&1u)|(((t[2u*py+1u]>>bit)&1u)<<1)|
           (((t[16u+2u*py]>>bit)&1u)<<2)|(((t[16u+2u*py+1u]>>bit)&1u)<<3);
}
/* Fetch each planar tile row once, in screen order. */
static inline const uint8_t *som_armour_row(const uint8_t *vram,unsigned tile,unsigned u,unsigned v){
    const unsigned tt=(tile&256u)|((tile+u+16u*(v>>3))&255u);
    const unsigned word=(tt&256u?0x7000u:0x6000u)+(tt&255u)*16u;
    return vram+((word*2u)&0xFFFFu)+2u*(v&7u);
}
/* Composes hero `who` from OAM (0x220 bytes) and VRAM into a 48x48 index
 * image at screen (*x0,*y0), lower OAM entries on top. 0 if not drawn. */
static inline int som_armour_compose(const uint8_t *oam,const uint8_t *vram,unsigned who,
                                     uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],int *x0,int *y0){
    int l=512,t=512,r=-512,b=-512;
    uint8_t pieces[128];
    unsigned count=0;
    for(unsigned j=0;j<128u;j++){
        const uint8_t *e=oam+4u*j;
        if(!som_armour_piece(e,who))continue;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u)continue;
        pieces[count++]=(uint8_t)j;
        int x=e[0]+256*(int)(hb&1u);if(x>=256)x-=512;
        const int y=e[1];   /* measured: OAM y is the screen row */
        if(x<l)l=x;
        if(x+16>r)r=x+16;
        if(y<t)t=y;
        if(y+16>b)b=y+16;
    }
    if(r<=l||b<=t||r-l>SOM_ARMOUR_BOX||b-t>SOM_ARMOUR_BOX)return 0;
    /* Exact pose cache: ordered relative piece geometry and all four live
     * tiles per piece. Screen translation and palette changes do not
     * invalidate an index image. Unusually complex poses bypass the cache.
     * Keep four recent poses per actor (walking/idle frames often recur). */
    enum { CACHE_PIECES=8, CACHE_WAYS=4, KEY_BYTES=132*CACHE_PIECES };
    typedef struct {
        unsigned count;
        uint8_t key[KEY_BYTES],image[SOM_ARMOUR_BOX*SOM_ARMOUR_BOX];
    } SomArmourPose;
    static SomArmourPose poses[3][CACHE_WAYS];
    static unsigned next[3];
    uint8_t key[KEY_BYTES];
    SomArmourPose *store=NULL;
    if(who<3u&&count<=CACHE_PIECES){
        uint8_t *k=key;
        for(unsigned i=0;i<count;i++){
            const unsigned j=pieces[i];
            const uint8_t *e=oam+4u*j;
            const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
            int x=e[0]+256*(int)(hb&1u);if(x>=256)x-=512;
            const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
            *k++=(uint8_t)(x-l);*k++=(uint8_t)(e[1]-t);
            *k++=(uint8_t)(e[3]&0xC0u);*k++=0;
            for(unsigned v=0;v<2;v++)for(unsigned u=0;u<2;u++){
                memcpy(k,som_armour_row(vram,tile,u,v*8u),32);k+=32;
            }
        }
        for(unsigned i=0;i<CACHE_WAYS;i++){
            SomArmourPose *p=&poses[who][i];
            if(p->count==count&&!memcmp(p->key,key,(size_t)(k-key))){
                memcpy(img,p->image,sizeof(p->image));*x0=l;*y0=t;return 1;
            }
        }
        store=&poses[who][next[who]++%CACHE_WAYS];
        store->count=count;memcpy(store->key,key,(size_t)(k-key));
    }
    memset(img,0,SOM_ARMOUR_BOX*SOM_ARMOUR_BOX);
    while(count){
        const unsigned j=pieces[--count];
        const uint8_t *e=oam+4u*j;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        int x=e[0]+256*(int)(hb&1u);if(x>=256)x-=512;
        const int y=e[1];   /* measured: OAM y is the screen row */
        const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
        const unsigned flip=(e[3]>>6)&1u,vflip=(e[3]>>7)&1u;
        for(unsigned py=0;py<16u;py++)for(unsigned half=0;half<2u;half++){
            const uint8_t *p=som_armour_row(vram,tile,half^flip,py^(vflip*15u));
            uint8_t *dst=img[y-t+(int)py]+(x-l)+8u*half;
            if(!(p[0]|p[1]|p[16]|p[17]))continue;
            const uint8_t *row=som_planar_row(p,flip);
            for(unsigned px=0;px<8u;px++)if(row[px])dst[px]=row[px];
        }
    }
    if(store)memcpy(store->image,img,sizeof(store->image));
    *x0=l;*y0=t;
    return 1;
}
/* What the SNES draws over hero `who`: every sprite piece earlier in OAM than
 * the hero's own front-most piece (sprites overlap by OAM order whatever their
 * BG priority, so the core's depth cannot tell one hero from another; player,
 * 2026-11-27: "if player is on top of player depth is not respected"). Marks
 * their opaque pixels in a SOM_ARMOUR_COVER square whose top-left is screen
 * (cx, cy). Returns the count marked. */
#define SOM_ARMOUR_COVER 64
static inline unsigned som_armour_cover_front(const uint8_t *oam,const uint8_t *vram,unsigned front,int cx,int cy,
                                              uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER]){
    memset(cover,0,SOM_ARMOUR_COVER*SOM_ARMOUR_COVER);
    unsigned n=0;
    for(unsigned j=0;j<front;j++){
        const uint8_t *e=oam+4u*j;
        const unsigned hb=(oam[512u+j/4u]>>(2u*(j%4u)))&3u;
        if(hb&2u||e[1]>=0xE0u)continue;            /* large pieces, or parked off screen */
        int x=e[0]+256*(int)(hb&1u);if(x>=256)x-=512;
        const int y=e[1];
        if(x+16<=cx||x>=cx+SOM_ARMOUR_COVER||y+16<=cy||y>=cy+SOM_ARMOUR_COVER)continue;
        const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
        const unsigned flip=(e[3]>>6)&1u,vflip=(e[3]>>7)&1u;
        for(unsigned py=0;py<16u;py++){
            const unsigned Y=(unsigned)(y+(int)py-cy);
            if(Y>=SOM_ARMOUR_COVER)continue;
            for(unsigned half=0;half<2u;half++){
                const uint8_t *p=som_armour_row(vram,tile,half^flip,py^(vflip*15u));
                const unsigned opaque=p[0]|p[1]|p[16]|p[17];
                if(!opaque)continue;
                for(unsigned px=0;px<8u;px++){
                    const unsigned X=(unsigned)(x-cx)+8u*half+px;
                    if(X<SOM_ARMOUR_COVER&&(opaque&(1u<<(px^(flip?0u:7u))))){
                        cover[Y][X]=1;
                        n++;
                    }
                }
            }
        }
    }
    return n;
}
static inline unsigned som_armour_cover(const uint8_t *oam,const uint8_t *vram,unsigned who,int cx,int cy,
                                        uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER]){
    unsigned front=128u;
    for(unsigned j=0;j<128u&&front==128u;j++)if(som_armour_piece(oam+4u*j,who))front=j;
    return som_armour_cover_front(oam,vram,front,cx,cy,cover);
}
/* Torso band of a composed hero: rows [*from, *to). 0 if none. */
static inline int som_armour_torso_rows(const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],unsigned who,
                                        int *from,int *to){
    if(who>2u)return 0;
    const SomArmourBody *b=&som_armour_body[who];
    int top=-1;
    for(int y=0;y<SOM_ARMOUR_BOX&&top<0;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]){top=y;break;}
    if(top<0)return 0;
    int neck=-1;
    if(b->neck_from_hair){
        for(int y=top;y<top+b->head_scan&&y<SOM_ARMOUR_BOX;y++)
            for(int x=0;x<SOM_ARMOUR_BOX;x++)
                if(img[y][x]&&(b->hair_mask>>img[y][x]&1u)){neck=y+1;break;}
        if(neck<top+b->head_rows)neck=top+b->head_rows;
    }else{
        for(int y=top+b->head_rows;y<SOM_ARMOUR_BOX&&neck<0;y++)
            for(int x=0;x<SOM_ARMOUR_BOX;x++)
                if(img[y][x]&&(b->torso_mask>>img[y][x]&1u)){neck=y;break;}
    }
    if(neck<0||neck>=SOM_ARMOUR_BOX)return 0;
    *from=neck;*to=neck+b->height>SOM_ARMOUR_BOX?SOM_ARMOUR_BOX:neck+b->height;
    return 1;
}
/* 1 where the torso layer goes. Returns the pixel count. */
static inline unsigned som_armour_torso_mask(const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],unsigned who,
                                             uint8_t mask[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],int *from){
    memset(mask,0,SOM_ARMOUR_BOX*SOM_ARMOUR_BOX);
    int a,z;
    if(!som_armour_torso_rows(img,who,&a,&z))return 0;
    unsigned n=0;
    const uint16_t want=som_armour_body[who].torso_mask;
    for(int y=a;y<z;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++)
        if(img[y][x]&&(want>>img[y][x]&1u)){mask[y][x]=1;n++;}
    *from=a;
    return n;
}

/* Outfits: colours per layer, independent of class and stats. Shade is
 * chosen from the native index's rank in the torso set (light, mid, dark);
 * lacing every third row from the neck. */
typedef struct { uint8_t rgb[3][3]; uint8_t lacing[3]; uint8_t lace_every; } SomArmourLayer;
typedef struct { const char *name; SomArmourLayer layer[SOM_SLOT_COUNT]; } SomOutfit;
enum { SOM_OUTFIT_NONE, SOM_OUTFIT_SAMURAI, SOM_OUTFIT_WEAPONMASTER, SOM_OUTFITS };
static const SomOutfit som_outfits[SOM_OUTFITS]={
    {"none",{{{{0}},{0},0}}},
    /* lacquered lamellar: crimson plates, golden lacing */
    {"Samurai",{{{{206,44,52},{150,26,38},{92,16,28}},{232,184,72},3}}},
    /* tempered steel plates over a dark teal coat, brass seams */
    {"Weaponmaster",{{{{170,199,205},{94,139,151},{38,78,94}},{224,183,92},3}}},
};
/* Colour for a masked pixel: index c (native), row from the neck. */
static inline const uint8_t *som_armour_colour(const SomOutfit *o,unsigned slot,unsigned who,unsigned c,int row){
    const SomArmourLayer *L=&o->layer[slot];
    if(L->lace_every&&row%L->lace_every==L->lace_every-1)return L->lacing;
    unsigned rank=0;
    const uint16_t set=som_armour_body[who>2u?0u:who].torso_mask;
    for(unsigned k=1;k<c;k++)if(set>>k&1u)rank++;
    return L->rgb[rank>2u?2u:rank];
}
/* Shoulder plates (sode): the boy's arms (indices 5, 6, 7) in the first
 * SOM_ARMOUR_SODE_ROWS rows of the torso band take the armour colour too, so
 * the cuirass reads as one piece and not as patches between the arms
 * (player, 2026-11-26: "red shirt patches"). */
#define SOM_ARMOUR_SODE_ROWS 4
static const uint16_t som_armour_sode_mask[3]={(1u<<5)|(1u<<6)|(1u<<7),0,0};
static inline unsigned som_armour_sode(const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],unsigned who,int from,
                                       uint8_t mask[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX]){
    if(who>2u||!som_armour_sode_mask[who])return 0;
    unsigned n=0;
    for(int y=from;y<from+SOM_ARMOUR_SODE_ROWS&&y<SOM_ARMOUR_BOX;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)
            if(img[y][x]&&(som_armour_sode_mask[who]>>img[y][x]&1u)&&!mask[y][x]){mask[y][x]=2;n++;}
    return n;
}
/* Cache geometry only, never final screen colours or occlusion. A pose
 * can move, change palette, or pass behind another actor without invalidation.
 * Exact image comparison also handles custom sprites and savestate loads. */
typedef struct {
    uint8_t valid,torso_valid;
    int from,to,top,bottom;
    int8_t left[SOM_ARMOUR_BOX],right[SOM_ARMOUR_BOX];
    int8_t solid_left[SOM_ARMOUR_BOX],solid_right[SOM_ARMOUR_BOX];
    uint8_t image[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
    uint8_t mask[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
    unsigned count;
} SomArmourGeometry;

static inline const SomArmourGeometry *som_armour_geometry(
    const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],unsigned who){
    static SomArmourGeometry cache[3][4];
    static unsigned next[3];
    if(who>=3u)return NULL;
    for(unsigned i=0;i<4u;i++){
        SomArmourGeometry *g=&cache[who][i];
        if(g->valid&&!memcmp(g->image,img,sizeof(g->image)))return g;
    }
    SomArmourGeometry *g=&cache[who][next[who]++&3u];
    memset(g,0,sizeof(*g));g->valid=1;g->top=g->bottom=-1;
    memcpy(g->image,img,sizeof(g->image));
    for(int y=0;y<SOM_ARMOUR_BOX;y++){
        int l=-1,r=-1,sl=-1,sr=-1;
        for(int x=0;x<SOM_ARMOUR_BOX;x++){
            if(img[y][x]){if(l<0)l=x;r=x;}
            if(img[y][x]>1u){if(sl<0)sl=x;sr=x;}
        }
        g->left[y]=(int8_t)l;g->right[y]=(int8_t)r;
        g->solid_left[y]=(int8_t)sl;g->solid_right[y]=(int8_t)sr;
        if(l>=0){if(g->top<0)g->top=y;g->bottom=y;}
    }
    g->torso_valid=(uint8_t)som_armour_torso_rows(img,who,&g->from,&g->to);
    if(g->torso_valid){
        g->count=som_armour_torso_mask(img,who,g->mask,&g->from);
        if(g->count)g->count+=som_armour_sode(img,who,g->from,g->mask);
    }
    return g;
}
/* Headgear (player, 2026-11-26: "might look better with a kabuto", then
 * "do more armors"): drawn art per class, front / back / side (left = the
 * side mirrored), 20x14 (player, 2026-11-27: "too small"), placed on the head the game draws this frame: row
 * SOM_HEAD_TOP sits on the top row of the head, centred on its top rows.
 * Letters: K outline, A main, a highlight, D shade, G accent, W trim,
 * R / r second colour (the kabuto's crimson); '.' see-through. */
#define SOM_HEAD_W 20
#define SOM_HEAD_H 14
#define SOM_HEAD_TOP 3      /* 3 rows lower than drawn: the brim sits on the bandana (player, 2026-11-26) */
enum { SOM_HEAD_FRONT, SOM_HEAD_BACK, SOM_HEAD_SIDE };
enum { SOM_HEAD_KABUTO, SOM_HEAD_NINJA, SOM_HEAD_HUNTER, SOM_HEAD_MAGE, SOM_HEAD_ARCHER, SOM_HEAD_MONK, SOM_HEAD_NECRO, SOM_HEAD_WEAPONMASTER, SOM_HEADS };
static const char *const som_head_art[SOM_HEADS][3][SOM_HEAD_H]={
    {
     {"....................","....................","....................","G..................G","GG................GG",".GG...KKKKKKKK...GG.","..GGKKaaAAaaAAKKGG..","...KaaAAAAAAAAAAK...","..KaAAAAAAAAAAAAAK..",".KAAAAGGGGGGGGAAAAK.","KRRKKKKKKKKKKKKKKRRK","KRr..............rRK","KRr..............rRK",".Kr..............rK."},
     {"....................","....................","....................","....................","....................","......KKKKKKKK......","....KKaaAAaaAAKK....","...KaaAAAAAAAAAAK...","..KaAAAAAAAAAAAAAK..",".KAAAAAAAAAAAAAAAAK.","KRRRRRRRRRRRRRRRRRRK","KrRGRRGRRGGRRGRRGRrK","KrrRRRRRRRRRRRRRRrrK",".KKrrrrrrrrrrrrrrKK."},
     {"....................","....................","....................","...................G","..................GG","......KKKKKKKK...GG.","....KKaaAAaaAAKKGG..","...KaaAAAAAAAAAAK...","..KaAAAAAAAAAAAAAK..",".KAAAAAAAAAAAAGGGAK.","KRRRRRKKKKKKKKKKKKK.","KrRRRRK...K.........","KrrRRK..............",".KKrK..............."}},  /* kabuto */
    {
     {"....................","....................","....................","....................","....................","....................","....................","....KKKKKKKKKKKK....","KAAAKGaaaaaaaaGKAAAK","KDDDKGGWWGGWWGGKDDDK","....KKKKKKKKKKKK....","....................","....................","...................."},
     {"....................","....................","....................","....................","....................","....................","....................","....................","KAAAAAAAAAAAAAAAAAAK","KDDDDDDKKDDKKDDDDDDK",".......KAA.KAAK.....","......KAKKKAKKAK....",".....KAK..AK..KAK...",".....KK...K....KK..."},
     {"....................","....................","....................","....................","....................","....................","....................","...............KKKK.","KK.KAAAAAAAAAAAKGaaK","KAKKDDDDDDDDDDDKGGGK",".KAAK..........KKKK.","..KAAK..............","...KK...............","...................."}},  /* ninja */
    {
     {"....................","....................","....................","....KKKKKKKKKKKK....","...KaaAAAAAAAAAAK...","...KaAAAAAAAAAAAK...","...KGGGGGGGGGGGGK...",".KKKKKKKKKKKKKKKKKK.","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","....................","...................."},
     {"....................","....................","....................","....KKKKKKKKKKKK....","...KaaAAAAAAAAAAK...","...KaAAAAAAAAAAAK...","...KGGGGGGGGGGGGK...",".KKKKKKKKKKKKKKKKKK.","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","....................","...................."},
     {"....................","....................","....................",".....KKKKKKKKKKK....","....KaaAAAaAAAAAK...","....KaAAAAAAAAAAK...","....KGGGGGGGGGGGK...","KKKKKKKKKKKKKKKKKKKK","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","....................","...................."}},  /* hunter */
    {
     {"........KK..KK......",".......KaA.KaAK.....","......KaAAKaAAK.....","......KaAAKaAADK....",".....KaAAAaAAAADK...",".....KaAAAaAAAADK...","....KaAAAAAAAAAADK..","....KGGGGGGGGGGGGK..",".KKKKKKKKKKKKKKKKKK.","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","...................."},
     {"........KK..KK......",".......KaA.KaAK.....","......KaAAKaAAK.....","......KaAAKaAADK....",".....KaAAAaAAAADK...",".....KaAAAaAAAADK...","....KaAAAAAAAAAADK..","....KGGGGGGGGGGGGK..",".KKKKKKKKKKKKKKKKKK.","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","...................."},
     {"..KK................","..KaKK..............","...KaAKK..KK........","....KaAADKAADK......",".....KaAAAaAAADK....",".....KaAAAaAAAADK...","....KaAAAAAAAAAADK..","....KGGGGGGGGGGGGK..","KKKKKKKKKKKKKKKKKKKK","KaaAAAAAAAAAAAAAAADK",".KKKKKKKKKKKKKKKKKK.","....................","....................","...................."}},  /* mage */
    {
     {"....................","....................","....................","................G...","...............GG...","....KKKKKKKKKKGGK...","...KaaAAAAAAAAGAAK..","..KaAAAAAAAAAAAAADK.",".KKKKKKKKKKKKKKKKKK.","....................","....................","....................","....................","...................."},
     {"....................","....................","....................","................G...","...............GG...","....KKKKKKKKKKGGK...","...KaaAAAAAAAAGAAK..","..KaAAAAAAAAAAAAADK.",".KKKKKKKKKKKKKKKKKK.","....................","....................","....................","....................","...................."},
     {"....................","....................","....................",".G..................",".GG.................","..GGKKKKKKKKKK......","...KaaAAAAAAAAAK....","..KaAAAAAAAAAAAAKK..",".KKKKKKKKKKKKKKKAAKK","...............KKK..","....................","....................","....................","...................."}},  /* archer */
    {
     {"....................","....................","....................","....................","....................","....................","....................","....................","....................","..KAAAAAAAAAAAAAAK..","..KDDDDDDDDDDDDDDK..","....................","....................","...................."},
     {"....................","....................","....................","....................","....................","....................","....................","....................","....................","..KAAAAAAAAAAAAAAK..","..KDDDDKKDDKKDDDDK..","......KAAKKAAK......",".....KAKKAAKKAK.....",".....KK..KK..KK....."},
     {"....................","....................","....................","....................","....................","....................","....................","....................","....................","KK.KAAAAAAAAAAAAAK..","KAKKDDDDDDDDDDDDDK..",".KAAK...............","..KK................","...................."}},  /* monk */
    {
     {"....................","....................","....................","....................",".....KKKKKKKKKK.....","...KKaaAAAaAAAAKK...","..KaaAAAAAAAAAAAAK..",".KaAWWWWWWWWWWWAADK.",".KAAK..........KADK.","KAAK............KADK","KAD..............DDK","KAD..............DDK",".KD..............DK.","...................."},
     {"....................","....................","....................","....................","....................","...KKaaAAAaAAAAKK...","..KaaAAWAAAWAAAAAK..",".KaAAAAWAAAWAAAAADK.",".KAAAAAWAAAWAAAAADK.","KAAAAAAWAAAWAAAAAADK","KAAAAAAAAAAAAAAAADDK","KADDAAAAAAAAAAAADDDK",".KKDDDDDDDDDDDDDDKK.","...................."},
     {"....................","....................","....................","....................",".....KKKKKKKKKK.....","...KKaaAAAaAAAAKK...","..KaaAAAAAAAAAAAAK..",".KaAAAAAAAAAAAAWWWWK","KAAAAAAAAKAAAK......","KAAAAAAAK.AAK.......","KAAAAAAK..AK........","KDDAAAK...K.........",".KKDDK..............","...................."}},  /* necro */
    {
     {"....................","....................","....................",".......KAAAAK.......",".....KAaaaaAAAK.....","....KAAAAGGAAAAK....","...KAAAAWWWWAAAAK...","..KAAAAAAAAAAAAAAK..","..KDD..........DDK..","..KDD..........DDK..","...KK..........KK...","....................","....................","...................."},
     {"....................","....................","....................",".......KAAAAK.......",".....KAAAAAAAAK.....","....KAAAWWWWAAAK....","...KAAAAAAAAAAAAK...","..KAAAAAGGGGAAAAAK..","..KAAAAAAAAAAAAAAK..","...KDDDDDDDDDDDDK...","....................","....................","....................","...................."},
     {"....................","....................","....................",".......KAAAK........",".....KAaaaAAAAK.....","....KAAAAAAAAAAK....","...KAAAAAAAAWWWAK...","..KAAAAAAAAAAAAAAAK.","..KDDD..........DDK.","..KDD...............","...KK...............","....................","....................","...................."}}, /* weaponmaster helm */
};
/* Personality: rows that flutter (tails, feathers) per headgear and view
 * (front, back, side), first..last row, 0,0 none. They sway one pixel,
 * row by row, every 8 frames. */
static const uint8_t som_head_flutter[SOM_HEADS][3][2]={
    {{0,0},{0,0},{0,0}},          /* kabuto */
    {{0,0},{10,13},{10,12}},      /* hagane: knot tails */
    {{0,0},{0,0},{0,0}},          /* hunter */
    {{0,2},{0,2},{0,2}},          /* mage: the hat's tip */
    {{3,4},{3,4},{3,4}},          /* archer: the feather */
    {{0,0},{11,13},{11,12}},      /* monk: hachimaki tails */
    {{0,0},{0,0},{0,0}},          /* necro */
    {{0,0},{0,0},{0,0}},          /* weaponmaster */
};
/* Colours per headgear, in the letter order "KAaDGWRr". */
static const uint8_t som_head_rgb[SOM_HEADS][8][3]={
    {{24,20,28},{44,40,58},{96,92,120},{30,28,40},{232,184,72},{232,232,220},{180,36,44},{110,20,32}},  /* kabuto */
    {{16,16,22},{58,60,78},{98,102,124},{36,36,50},{196,204,214},{0,0,0},{0,0,0},{0,0,0}},            /* ninja */
    {{24,16,10},{92,58,32},{132,92,56},{62,38,20},{170,30,36},{0,0,0},{0,0,0},{0,0,0}},               /* hunter */
    {{20,12,36},{92,52,168},{140,104,214},{60,30,112},{240,200,80},{0,0,0},{0,0,0},{0,0,0}},          /* mage */
    {{14,30,14},{52,128,52},{100,176,84},{32,84,32},{214,40,40},{0,0,0},{0,0,0},{0,0,0}},             /* archer */
    {{48,48,56},{236,236,232},{255,255,255},{168,168,176},{0,0,0},{240,240,240},{0,0,0},{0,0,0}},     /* monk: white hachimaki */
    {{8,8,10},{40,38,44},{70,68,80},{24,22,28},{0,0,0},{226,218,190},{0,0,0},{0,0,0}},                /* necro */
    {{19,33,42},{91,136,148},{171,204,211},{43,77,92},{224,183,92},{47,121,132},{0,0,0},{0,0,0}},    /* weaponmaster */
};
static inline const uint8_t *som_head_colour(unsigned head,char k){
    static const char letters[]="KAaDGWRr";
    if(head>=SOM_HEADS)return NULL;
    for(unsigned i=0;i<8u;i++)if(letters[i]==k)return som_head_rgb[head][i];
    return NULL;
}
/* Where the headgear goes in the composed image: its top-left (*kx, *ky). */
static inline int som_head_place(const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],int *kx,int *ky){
    int top=-1;
    for(int y=0;y<SOM_ARMOUR_BOX&&top<0;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]){top=y;break;}
    if(top<0)return 0;
    int l=SOM_ARMOUR_BOX,r=-1;
    for(int y=top;y<top+6&&y<SOM_ARMOUR_BOX;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;}
    if(r<l)return 0;
    *kx=(l+r+1)/2-SOM_HEAD_W/2;*ky=top-SOM_HEAD_TOP;
    return 1;
}
/* The headgear's letter at (u, v) for a hero facing `facing` (+0x10) at
 * frame `frame` (fluttering rows sway). */
static inline char som_head_at(unsigned head,unsigned facing,int u,int v,unsigned long frame){
    if(head>=SOM_HEADS||u<0||v<0||u>=SOM_HEAD_W||v>=SOM_HEAD_H)return '.';
    const int side=facing==0x02u||facing==0x82u;
    const unsigned art=side?SOM_HEAD_SIDE:facing==0x00u?SOM_HEAD_BACK:SOM_HEAD_FRONT;
    if(facing==0x82u)u=SOM_HEAD_W-1-u;
    const uint8_t *f=som_head_flutter[head][art];
    if(f[1]&&v>=f[0]&&v<=f[1]&&(((frame>>3)+(unsigned long)v)&1ul)){
        u+=side?1:(v&1)?1:-1;                 /* the tail streams back, or sways */
        if(u<0||u>=SOM_HEAD_W)return '.';
    }
    return som_head_art[head][art][v][u];
}
/* A glint runs across the gold and steel every 2 s. */
static inline int som_head_glint(int u,unsigned long frame){
    const unsigned long t=frame%120ul;
    return t<(unsigned long)SOM_HEAD_W*2ul&&(unsigned long)u==t/2ul;
}
/* The class's look: headgear (or -1) and torso outfit.
 * Classes 0..15 (som_disciplines.h). */
/* band: the boy's own bandana repainted (palette work, it follows every
 * frame the game draws); sash: a diagonal band across the torso, mirrored
 * with the facing (player, 2026-11-27: "hagane would serve a lot better as a
 * palette hack ... monk would look really cool with a asymetric sash"). */
enum { SOM_BAND_NONE, SOM_BAND_HAGANE, SOM_BAND_HACHIMAKI };
typedef struct { int head; uint8_t torso,band,sash,bald,robe; } SomClassLook; /* torso = SOM_OUTFIT_* */
static inline SomClassLook som_class_look(unsigned cls){
    SomClassLook l={-1,0,0,0,0,0};
    switch(cls){
    case 10: l.head=SOM_HEAD_KABUTO;l.torso=SOM_OUTFIT_SAMURAI;break;   /* Bushido */
    case 8:  l.head=SOM_HEAD_WEAPONMASTER;l.torso=SOM_OUTFIT_WEAPONMASTER;break; /* Weapon Flow */
    case 2:  l.band=SOM_BAND_HAGANE;break;             /* Ninjutsu: the bandana, steel and navy */
    case 12: l.head=SOM_HEAD_HUNTER;break;             /* Vampire Hunting */
    case 3:  l.head=SOM_HEAD_MAGE;break;               /* Magic */
    case 11: l.head=SOM_HEAD_ARCHER;break;             /* Archery */
    case 1:  l.sash=1;break;   /* Martial Arts: saffron robe and kasaya. No drawn
                                  * bald head: the player found the game slow with it (2026-11-27) */
    case 13: l.robe=1;break;   /* Necromancy: no hat (player, 2026-11-27: "necromancer
                                  * hat sucks"), pale skin and black hair (palette), a long robe */
    default: break;
    }
    return l;
}
/* The boy's bandana (measured, composed sprite facing down 2026-11-27):
 * palette indices 8, 9, 10 in the head rows (hair 2-4, eyes 15, skin 5-7);
 * the old note "8/9 are also the face" was the bandana. */
#define SOM_BAND_ROWS 13
static inline const uint8_t *som_band_colour(unsigned band,unsigned index){
    static const uint8_t hagane[3][3]={{46,46,54},{28,28,34},{12,12,16}};   /* black cloth (player, 2026-11-27) */
    static const uint8_t hachi[3][3]={{252,252,248},{220,220,214},{170,168,166}};
    if(index<8u||index>10u||band==SOM_BAND_NONE)return NULL;
    return band==SOM_BAND_HAGANE?hagane[index-8u]:hachi[index-8u];
}
/* The hagane's metal plate on the forehead (player, 2026-11-27: "black with
 * a metal plate in the front"): band columns bl..br (the bandana's extent
 * this frame), facing +0x10. 0 cloth, 1 steel, 2 steel highlight, 3 rim. */
static inline int som_hagane_plate_at(int x,int bl,int br,unsigned facing){
    if(br<bl||facing==0x00u)return 0;                 /* from behind: the knot */
    int a,b;
    if(facing==0x02u){a=br-4;b=br;}                    /* side: the front end */
    else if(facing==0x82u){a=bl;b=bl+4;}
    else{const int c=(bl+br)/2;a=c-3;b=c+3;}
    if(x<a||x>b)return 0;
    if(x==a||x==b)return 3;
    return x==a+1?2:1;
}
/* The sash: torso pixel (x, row v from the neck) of a hero facing `facing`
 * whose torso spans columns l..r. 0 none, 1 cloth, 2 its fold (player: "like a
 * Shaolin Monks robe": the kasaya over one shoulder). */
static inline int som_sash_at(int x,int v,int l,int r,unsigned facing){
    if(r<=l)return 0;
    const int mirror=facing==0x82u||facing==0x00u;           /* left, back: the other shoulder */
    const int u=mirror?r-x:x-l;
    const int d=u-(v*(r-l))/8+1;                               /* shoulder to the opposite hip */
    return d>=0&&d<=4?(d==0||d==4?2:1):0;   /* a maroon kasaya drape between two gold hems */
}
/* The Monk's shaved head (player, 2026-11-27: "monk should not have hair";
 * the first cut, recolouring the hair inside an ellipse, "is not looking
 * good"): drawn art per facing in his own skin shades, with a white
 * hachimaki, anchored on the face the game draws this frame (the eyes, or
 * the bandana from behind), so it follows every pose. Letters: o outline,
 * H scalp shine, L light skin, M mid, D dark, W band, w band shade, R the
 * band's red mark, T a tail (flutters), _ keep the game's pixel (hair or
 * bandana there turn skin), . nothing (the game's pixel is cut away). */
#define SOM_MONK_FRONT_W 13
#define SOM_MONK_FRONT_H 12
static const char som_monk_front[SOM_MONK_FRONT_H][17]={  /* eyes on row 9 */
    "....ooooo....",
    "..ooLLLLLoo..",
    ".oLHHLLLLLMo.",
    ".oHHLLLLLLMo.",
    "oLLLLLLLLLMMo",
    "ooooooooooooo",
    "oWWWWRRRWWWWo",
    "owwwwwRwwwwwo",
    "oMMoooMMoooMo",
    "oM_________Mo",
    "oM_________Mo",
    ".o_________o.",
};
#define SOM_MONK_SIDE_W 16
#define SOM_MONK_SIDE_H 13
static const char som_monk_side[SOM_MONK_SIDE_H][17]={    /* facing right; eye on row 9, column 11 */
    "........oooo....",
    "......ooLLLLoo..",
    ".....oLHHLLLLLo.",
    "....oLHHLLLLLLLo",
    "....oLLLLLLLLLMo",
    "....oooooooooooo",
    "...ooWWWWWWWWRRo",
    "..oTowwwwwwwwwwo",
    "..oTooMMMMMoooMo",
    ".oTo.oMDMMM_____",
    ".oo..oMDDMM_____",
    ".....oMMMMo_____",
    "......oMMMo_____",
};
#define SOM_MONK_BACK_W 13
#define SOM_MONK_BACK_H 15
static const char som_monk_back[SOM_MONK_BACK_H][17]={    /* the band on rows 9-10 */
    "....ooooo....",
    "..ooLLLLLoo..",
    ".oLLHHLLLLMo.",
    ".oLHHLLLLLMo.",
    "oLLLLLLLLLMMo",
    "oLLLLLLLLMMMo",
    "oMLLLLLLLMMDo",
    "oMMLLLLLMMMDo",
    "ooooooooooooo",
    "oWWWWWoWWWWWo",
    "owwwwoWowwwwo",
    "oMMMoWoWoMMDo",
    ".oMMoWoWoMDo.",
    ".oDMoTo.ToDo.",
    "..oooT...ooo.",
};
typedef struct { const char (*art)[17]; int w,h,x,y,mirror; } SomMonkHead;
/* Where the Monk's head goes in the composed image this frame: the art's
 * top-left (x, y; may lie outside the box) and its orientation. Chosen from
 * the sprite itself (the facing byte lags behind the drawn pose while he
 * turns): two eyes front, one eye side, none from behind. */
static inline int som_monk_head(const uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],unsigned facing,SomMonkHead *h){
    (void)facing;
    int top=-1;
    for(int y=0;y<SOM_ARMOUR_BOX&&top<0;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]){top=y;break;}
    if(top<0)return 0;
    const int lim=top+18<SOM_ARMOUR_BOX?top+18:SOM_ARMOUR_BOX;
    int ey=-1,fl=SOM_ARMOUR_BOX,fr=-1;
    for(int y=top;y<lim&&ey<0;y++)
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]==15u){ey=y;if(x<fl)fl=x;if(x>fr)fr=x;}
    memset(h,0,sizeof(*h));
    if(ey<0){                                            /* from behind: the bandana's top row */
        int b=-1;
        for(int y=top+4;y<lim&&b<0;y++)
            for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]>=8u&&img[y][x]<=10u){b=y;break;}
        if(b<0)return 0;
        int l=SOM_ARMOUR_BOX,r=-1;
        for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[b-1][x]){if(x<l)l=x;if(x>r)r=x;}
        if(r<l)return 0;
        h->art=som_monk_back;h->w=SOM_MONK_BACK_W;h->h=SOM_MONK_BACK_H;
        h->x=(l+r+1)/2-SOM_MONK_BACK_W/2;h->y=b-9;
        return 1;
    }
    if(fr-fl>=3){                                        /* two eyes: front */
        h->art=som_monk_front;h->w=SOM_MONK_FRONT_W;h->h=SOM_MONK_FRONT_H;
        h->x=(fl+fr+1)/2-SOM_MONK_FRONT_W/2;h->y=ey-9;
        return 1;
    }
    int l=SOM_ARMOUR_BOX,r=-1;                           /* one eye: side, toward the eye */
    for(int y=top;y<ey;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;}
    h->art=som_monk_side;h->w=SOM_MONK_SIDE_W;h->h=SOM_MONK_SIDE_H;
    h->mirror=2*fl<l+r;
    h->x=h->mirror?fl-(SOM_MONK_SIDE_W-1-11):fl-11;h->y=ey-9;
    return 1;
}
/* The art's letter at (u, v); tails stream back and forth with the frame. */
static inline char som_monk_head_at(const SomMonkHead *h,int u,int v,unsigned long frame){
    if(v<0||v>=h->h||u<0||u>=h->w)return ' ';
    if(h->mirror)u=h->w-1-u;
    char k=h->art[v][u];
    if(k=='T'&&(((frame>>3)+(unsigned long)v+(unsigned long)u)&1ul)&&
       (u==0||v==h->h-1))k='.';                       /* the tails' tips flutter */
    return k;
}
#endif
