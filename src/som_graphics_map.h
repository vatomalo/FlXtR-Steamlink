#ifndef FLXTR_SOM_GRAPHICS_MAP_H
#define FLXTR_SOM_GRAPHICS_MAP_H

#include <stdint.h>
#include <string.h>

#include "som_move_trigger.h"

enum { SOM_GRAPHICS_MAP_ROWS = 17, SOM_GRAPHICS_MAP_COLUMNS = 18 };

typedef struct {
    int x, y;
    uint8_t height[SOM_GRAPHICS_MAP_ROWS][SOM_GRAPHICS_MAP_COLUMNS];
} SomGraphicsMap;

static inline unsigned som_graphics_map_word(const uint8_t *p){
    return p[0]|((unsigned)p[1]<<8);
}

static inline uint8_t som_graphics_map_relief(const uint8_t *attrs){
    const unsigned terrain=attrs[0]&7u;
    const unsigned priority=attrs[1]&7u;
    const unsigned detail=attrs[2];

    if((attrs[0]&8u)||(attrs[1]&0x10u))return 0;
    if(terrain==3u&&priority>=6u&&!detail)return 6;
    if((terrain==5u||terrain==6u)&&!priority&&!detail)return 6;
    if(!terrain&&(detail&0xf0u)==0x20u)return 3;
    return 0;
}

/* Read relief cues from live BG1 terrain. Floor classes 1 and 2 affect
 * movement and do not specify vertical order. A bridge deck preserves the
 * arrival class, so either floor class can pass beneath it. The renderer
 * still checks native BG1 coverage before exposing a relief face. */
static inline int som_graphics_map_read(SomGraphicsMap *map,const uint8_t *ram,unsigned who){
    memset(map,0,sizeof(*map));
    if(!ram||who>=3u||(ram[0x29]&7u)!=1u||ram[0x7D]==1u||ram[0xD0]||
       ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xF1])return 0;

    const uint8_t *actor=ram+0xE000u+0x200u*who;
    if(actor[0]!=1u||(actor[0x0B]&0x80u))return 0;

    const int width=(int)som_graphics_map_word(ram+0xC0);
    const int height=(int)som_graphics_map_word(ram+0xC2);
    const int view_x=(int)som_graphics_map_word(actor+2)-(int16_t)som_graphics_map_word(actor+0x20);
    const int view_y=(int)som_graphics_map_word(actor+4)-(int16_t)som_graphics_map_word(actor+0x22);
    if(width>2048||height>2048||((width|height)&15)||view_x<0||view_y<0||
       view_x+256>width||view_y+224>height||
       ((unsigned)view_x&511u)!=(som_graphics_map_word(ram+0xA8)&511u)||
       ((unsigned)view_y&511u)!=(som_graphics_map_word(ram+0xAA)&511u))return 0;

    /* Cover a 256x239 frame with a leading tile for faces clipped above
     * the viewport. */
    const int first_x=-(view_x&15)-16;
    const int first_y=-(view_y&15)-16;
    const unsigned first_event=ram[0x4D];
    const int has_events=first_event>=0xBDu&&first_event<=0xC0u;
    int has_relief=0;
    for(int row=0;row<SOM_GRAPHICS_MAP_ROWS;row++){
        const int y=view_y+first_y+row*16;
        for(int column=0;column<SOM_GRAPHICS_MAP_COLUMNS;column++){
            const int x=view_x+first_x+column*16;
            unsigned tile;
            const uint8_t *attrs=som_move_tile(ram,x,y,0,&tile);
            if(attrs&&(!has_events||tile<first_event)){
                const uint8_t relief=som_graphics_map_relief(attrs);
                map->height[row][column]=relief;
                has_relief|=relief!=0;
            }
        }
    }
    if(!has_relief)return 0;
    map->x=first_x;
    map->y=first_y;
    return 1;
}

#endif
