#ifndef FLXTR_SOM_OBJECT_ART_H
#define FLXTR_SOM_OBJECT_ART_H
/* Pictures of world objects (som_object_catalogue.h art sources), decoded
 * once from the player's own ROM and checked by checksum; nothing stored
 * or shipped. Each decoder fills a SomObjArt (24 x 32, foot at the bottom
 * middle) and returns 0 when the ROM bytes are not the ones measured.
 *
 *  - Treasure chest: the chest a defeated monster leaves (object 0xEA).
 *    Real-ROM run 2026-12-02 (map 52, a killed monster turned chest): OAM
 *    tiles 0x68 / 0x6A (mirrored) / 0x6C / 0x6E (mirrored), palette 6. The
 *    six characters it uses are stored plainly at D8:6540 (0x68, 0x69,
 *    0x78, 0x79, 0x6C, 0x6D in that order), 192 bytes, FNV-1a 0xD5E9B399.
 *    The picture is 24 x 24: columns c0 c1 mirror(c0), three rows. Its
 *    colours are numbers 1-4, 8-10 and 15 of sprite palette 6 while the game
 *    shows it, measured from CGRAM (eight numbers, not one ROM table).
 *  - Native consumables: ring icon 157 + item id. Turbo's icon expansion
 *    (D0:CA8B) reads 24 bytes a character from D2:8400: 16 bytes of
 *    bitplanes 0/1 (two a row) and 8 bytes of bitplane 2; four characters
 *    make the 16 x 16 icon (TL TR BL BR), value 7 is clear. Colours: row
 *    133 + item id of the 10-byte table at D2:C900 (BGR555, values 1-5).
 *    All 11 matched the live ring's VRAM pixel for pixel (2026-12-02).
 *  - Placeholders: stone and crate have no native sprite. A plain shape in
 *    the material's ramp, said to be a placeholder wherever it is listed. */
#include <stdint.h>
#include <string.h>
#include "som_world_objects.h"

#define SOM_CHEST_ROM 0xD86540u
#define SOM_CHEST_BYTES 192u
#define SOM_CHEST_FNV 0xD5E9B399u
#define SOM_ICON_ROM 0xD28400u          /* 3bpp icons, 96 bytes each */
#define SOM_ICON_COLOURS_ROM 0xD2C900u  /* 5 BGR555 colours a row */
#define SOM_ICON_ITEM_FIRST 157u
#define SOM_ICON_COLOUR_FIRST 133u
#define SOM_ITEM_ICON_BYTES (96u*SOM_NATIVE_ITEMS)
#define SOM_ICON_COLOUR_BYTES (10u*SOM_NATIVE_ITEMS)
#define SOM_ICON_FNV 0x747D87A2u        /* the 11 consumable icons (Turbo, measured) */

static inline void som_objart_rgb(SomObjArt *art,unsigned i,uint16_t bgr){
    const unsigned r=bgr&31u,g=(bgr>>5)&31u,b=(bgr>>10)&31u;
    art->rgb[i][0]=(uint8_t)(r<<3|r>>2);art->rgb[i][1]=(uint8_t)(g<<3|g>>2);art->rgb[i][2]=(uint8_t)(b<<3|b>>2);
}
static inline void som_objart_finish(SomObjArt *art){
    som_obj_art_bounds(art);
    art->ready=1;
}
/* Brightness ranks 1 (darkest) .. 5 of the colours used, for chips. */
static inline void som_objart_rank(SomObjArt *art){
    unsigned lum[16],used[16],n=0;
    for(unsigned i=1;i<16u;i++){
        int any=0;
        for(int y=0;y<SOM_OBJ_ART_H&&!any;y++)for(int x=0;x<SOM_OBJ_ART_W;x++)if(art->px[y][x]==i){any=1;break;}
        if(any){used[n++]=i;lum[i]=art->rgb[i][0]*3u+art->rgb[i][1]*6u+art->rgb[i][2];}
    }
    for(unsigned a=0;a<n;a++){
        unsigned below=0;
        for(unsigned b=0;b<n;b++)below+=lum[used[b]]<lum[used[a]];
        art->shade[used[a]]=(uint8_t)(1u+(n>1u?below*4u/(n-1u):2u));
    }
}

static inline unsigned som_objart_4bpp(const uint8_t *q,int x,int y){
    const int bit=7-x;
    return ((q[2*y]>>bit)&1u)|((q[2*y+1]>>bit)&1u)<<1|((q[16+2*y]>>bit)&1u)<<2|((q[17+2*y]>>bit)&1u)<<3;
}
/* chars: the 192 ROM bytes at D8:6540. */
static const uint16_t som_chest_cgram[16]={0,0x18C4,0x08E1,0x0943,0x09C6,0,0,0,
                                           0x08C9,0x096B,0x09CF,0,0,0,0,0x3DEF};
static inline int som_obj_art_chest(SomObjArt *art,const uint8_t *chars,uint32_t expect){
    memset(art,0,sizeof(*art));
    if(!chars||(expect&&som_obj_fnv(chars,SOM_CHEST_BYTES)!=expect))return 0;
    /* character number (into the six stored) per 8 x 8 cell, and mirror */
    static const uint8_t layout[3][3][2]={{{0,0},{1,0},{0,1}},{{2,0},{3,0},{2,1}},{{4,0},{5,0},{4,1}}};
    const int top=SOM_OBJ_ART_H-24;
    for(int r=0;r<3;r++)for(int c=0;c<3;c++){
        const uint8_t *q=chars+32u*layout[r][c][0];
        for(int y=0;y<8;y++)for(int x=0;x<8;x++){
            const unsigned v=som_objart_4bpp(q,x,y);
            art->px[top+r*8+y][c*8+(layout[r][c][1]?7-x:x)]=(uint8_t)v;
        }
    }
    for(unsigned i=1;i<16u;i++)som_objart_rgb(art,i,som_chest_cgram[i]);
    som_objart_finish(art);
    som_objart_rank(art);
    return 1;
}
/* icons: the 11 consumable icons (96 bytes each, from icon 157);
 * colours: their 11 colour rows (10 bytes each, from row 133). */
static inline int som_obj_art_icon(SomObjArt *art,const uint8_t *icons,const uint8_t *colours,unsigned item){
    memset(art,0,sizeof(*art));
    if(!icons||!colours||item>=SOM_NATIVE_ITEMS)return 0;
    const uint8_t *ic=icons+96u*item,*co=colours+10u*item;
    const int left=(SOM_OBJ_ART_W-16)/2,top=SOM_OBJ_ART_H-16;
    for(int t=0;t<4;t++){
        const uint8_t *q=ic+24*t;
        for(int y=0;y<8;y++){
            const unsigned p0=q[2*y],p1=q[2*y+1],p2=q[16+y];
            for(int x=0;x<8;x++){
                const int bit=7-x;
                const unsigned v=((p2>>bit)&1u)<<2|((p1>>bit)&1u)<<1|((p0>>bit)&1u);
                if(v==7u||v==0u)continue;
                art->px[top+(t/2)*8+y][left+(t%2)*8+x]=(uint8_t)v;
            }
        }
    }
    for(unsigned i=0;i<5u;i++)som_objart_rgb(art,i+1u,(uint16_t)(co[2*i]|co[2*i+1]<<8));
    som_objart_finish(art);
    som_objart_rank(art);
    return 1;
}
/* Placeholders (no native picture exists): stone - a rounded lump;
 * crate - a plank box; candle - a wax stick in a dish; lantern - a frame
 * round a glass; torch - a stick with a wrapped head; campfire - crossed
 * logs in a ring of stones; firewood - three stacked logs; bag - a tied
 * sack. Colours: the material's ramp plus a dark outline; the
 * candle and lantern have a flame (colours 6, 7) only when lit. */
static inline void som_obj_art_placeholder_lit(SomObjArt *art,unsigned kind,int lit);
static inline void som_obj_art_placeholder(SomObjArt *art,unsigned kind){som_obj_art_placeholder_lit(art,kind,1);}
static inline void som_obj_art_placeholder_lit(SomObjArt *art,unsigned kind,int lit){
    memset(art,0,sizeof(*art));
    const SomMaterialDef *m=som_material(som_obj_def(kind)->material);
    art->rgb[1][0]=24;art->rgb[1][1]=20;art->rgb[1][2]=16;
    for(unsigned i=0;i<4u;i++)memcpy(art->rgb[i+2u],m->ramp[i],3);
    const int B=SOM_OBJ_ART_H-1,cx=SOM_OBJ_ART_W/2;
    art->rgb[6][0]=255;art->rgb[6][1]=200;art->rgb[6][2]=80;     /* flame */
    art->rgb[7][0]=255;art->rgb[7][1]=250;art->rgb[7][2]=210;    /* flame core */
    if(kind==SOM_OBJ_KIND_CANDLE){
        static const uint8_t wax[3]={236,226,200},wax2[3]={196,180,150};
        memcpy(art->rgb[4],wax,3);memcpy(art->rgb[3],wax2,3);
        for(int y=0;y<8;y++)for(int x=-1;x<=1;x++)art->px[B-10+y][cx+x]=(uint8_t)(x<0?3u:4u);
        for(int x=-3;x<=3;x++){art->px[B-2][cx+x]=2u;art->px[B-1][cx+x]=(uint8_t)(x==-3||x==3?1u:2u);}
        art->px[B-11][cx]=1u;                                    /* wick */
        if(lit){art->px[B-12][cx]=6u;art->px[B-13][cx]=7u;art->px[B-13][cx-1]=6u;art->px[B-14][cx]=6u;}
    }else if(kind==SOM_OBJ_KIND_LANTERN){
        for(int y=0;y<12;y++)for(int x=-4;x<=4;x++){
            const int frame=x==-4||x==4||y==0||y==11||y==1;
            unsigned v=frame?(y<2?3u:2u):(lit?(y>=4&&y<=8&&x>=-1&&x<=1?7u:6u):1u);
            art->px[B-11+y][cx+x]=(uint8_t)v;
        }
        art->px[B-13][cx]=2u;art->px[B-12][cx-1]=2u;art->px[B-12][cx+1]=2u;   /* handle */
    }else if(kind==SOM_OBJ_KIND_STONE){
        for(int y=0;y<10;y++)for(int x=-7;x<=7;x++){
            const int dy=y-5,dx=x;
            const int d=dx*dx*36+dy*dy*49;           /* ellipse 7 x 5 (scaled) */
            if(d>49*36)continue;
            unsigned v=d>40*36?1u:(dx+dy<-4?5u:dx+dy<0?4u:dx+dy<4?3u:2u);
            art->px[B-9+y][cx+x]=(uint8_t)v;
        }
    }else if(kind==SOM_OBJ_KIND_TORCH){
        for(int y=0;y<14;y++){art->px[B-13+y][cx]=(uint8_t)(y<4?5u:3u);art->px[B-13+y][cx+1]=(uint8_t)(y<4?4u:2u);}
        art->px[B][cx-1]=1u;art->px[B][cx+2]=1u;
        if(lit)for(int y=0;y<6;y++)for(int x=-1;x<=2;x++){
            const int edge=x==-1||x==2||y==0;
            if(edge&&((x+y)&1))continue;                         /* ragged flame */
            art->px[B-19+y][cx+x]=(uint8_t)(y>=2&&x>=0&&x<=1?7u:6u);
        }
    }else if(kind==SOM_OBJ_KIND_CAMPFIRE){
        static const uint8_t stone[3]={120,116,110};
        memcpy(art->rgb[5],stone,3);
        for(int x=-10;x<=10;x++){                                /* ring of stones */
            const int y=B-1-((x*x)/40);
            art->px[y][cx+x]=(uint8_t)((x&3)?5u:1u);art->px[y+1>B?B:y+1][cx+x]=1u;
        }
        for(int i=-7;i<=7;i++){                                  /* crossed logs */
            art->px[B-4+i/3][cx+i]=(uint8_t)(i&1?2u:3u);
            art->px[B-4-i/3][cx+i]=(uint8_t)(i&1?3u:4u);
        }
        if(lit)for(int y=0;y<10;y++){
            const int w=y<3?1:y<6?3:4;
            for(int x=-w;x<=w;x++){
                if(y<3&&x&&((y+x)&1))continue;
                art->px[B-15+y][cx+x]=(uint8_t)(y>=5&&x>=-1&&x<=1?7u:6u);
            }
        }
    }else if(kind==SOM_OBJ_KIND_FIREWOOD){
        static const int8_t logs[3][2]={{-5,0},{5,0},{0,-5}};
        for(unsigned l=0;l<3u;l++)for(int y=0;y<5;y++)for(int x=-5;x<=5;x++){
            const int end=x==5;                                 /* the cut end shows rings */
            unsigned v=y==0||y==4||x==-5?1u:end?(y==2?2u:4u):(y==1?5u:3u);
            art->px[B-4+logs[l][1]+y][cx+logs[l][0]+x]=(uint8_t)v;
        }
    }else if(kind==SOM_OBJ_KIND_BAG){
        for(int y=0;y<14;y++){
            const int w=y<3?2:y<5?3:(y<12?6:5);
            for(int x=-w;x<=w;x++){
                const int edge=x==-w||x==w||y==13;
                art->px[B-13+y][cx+x]=(uint8_t)(edge?1u:(y==4?2u:(x<-2?3u:x>2?5u:4u)));
            }
        }
        art->px[B-14][cx-1]=1u;art->px[B-14][cx+1]=1u;          /* tied neck */
    }else{
        for(int y=0;y<18;y++)for(int x=-10;x<=9;x++){
            const int edge=y==0||y==17||x==-10||x==9;
            unsigned v=edge?1u:(y<5?5u:(y%5==4?2u:((x+10)%7==0?3u:4u)));
            art->px[B-17+y][cx+x]=(uint8_t)v;
        }
    }
    som_objart_finish(art);
    for(unsigned i=0;i<16u;i++)art->shade[i]=(uint8_t)(i<=5u?i:5u);
}
#endif
