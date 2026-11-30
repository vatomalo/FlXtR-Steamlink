#ifndef FLXTR_SOM_MOVE_TRIGGER_H
#define FLXTR_SOM_MOVE_TRIGGER_H

#include <stdint.h>

enum SomMoveBoundary {
    SOM_MOVE_CLEAR,
    SOM_MOVE_BLOCKED,
    SOM_MOVE_EVENT_TILE,
    SOM_MOVE_RETURN_DOOR,
    SOM_MOVE_LAYER_SWITCH
};

static inline const uint8_t *som_move_tile(const uint8_t *ram,int x,int y,unsigned place,
                                           unsigned *id){
    const unsigned w=ram[0xC0u]|((unsigned)ram[0xC1u]<<8);
    const unsigned h=ram[0xC2u]|((unsigned)ram[0xC3u]<<8);
    if(x<0||y<0||x>=2048||y>=2048||(unsigned)x>=w||(unsigned)y>=h)return 0;
    const unsigned index=((unsigned)y>>4)*128u+((unsigned)x>>4);
    const unsigned layer2=(place&0x80u)!=0;
    *id=ram[(layer2?0x14000u:0x10000u)+index];
    return ram+(layer2?0x1BC00u:0x1B800u)+*id*4u;
}

/* C0:B63A compares the native contact tile to $4D. C0:D688 sets
 * the return-door request separately. Query the loaded tiles and attributes
 * so replacements and save-state loads take effect immediately. */
static inline enum SomMoveBoundary som_move_event_at(const uint8_t *ram,int x,int y,
                                                      unsigned place){
    unsigned id;
    const uint8_t *attrs=som_move_tile(ram,x,y,place,&id);
    if(!attrs)return SOM_MOVE_BLOCKED;
    if(attrs[1]&0x10u)return SOM_MOVE_RETURN_DOOR;
    const unsigned base=ram[0x4Du];
    if(base>=0xBDu&&base<=0xC0u&&id>=base)return SOM_MOVE_EVENT_TILE;
    if(attrs[0]&8u)return SOM_MOVE_LAYER_SWITCH;
    return SOM_MOVE_CLEAR;
}

#endif
