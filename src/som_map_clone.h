#ifndef FLXTR_SOM_MAP_CLONE_H
#define FLXTR_SOM_MAP_CLONE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    SOM_CLONE_HEADER_TABLE=0x87000, SOM_CLONE_PIECE_TABLE=0x85000,
    SOM_CLONE_EVENT_TABLE=0x84000, SOM_CLONE_TRANSITIONS=0x83000,
    SOM_CLONE_BANK=0x80000, SOM_CLONE_NOOP=0x7df,
    SOM_CLONE_NOOP_PTR=0x206000+3*SOM_CLONE_NOOP
};
typedef struct {
    const char *name;
    uint16_t id,template_id,arrival;
    uint16_t header_start,event_start;
    const uint8_t *objects;            /* native eight-byte object records */
    const uint16_t *events;             /* explicit tile event words, first trigger first */
    uint8_t object_count,event_count;
    int8_t tile_set,palette;
} SomCloneMap;

/* Native map IDs in the unused tail of the audited Turbo table.
 * The pilot starts empty. Template NPCs and their events stay in map 128. */
static const SomCloneMap som_clone_maps[]={
    {"Mountain Monastery",497,128,130,0xe068,0x2f40,NULL,NULL,0,0,-1,-1}
};
enum { SOM_CLONE_COUNT=sizeof(som_clone_maps)/sizeof(som_clone_maps[0]) };

static inline unsigned som_clone_word(const uint8_t *p){
    return p[0]|((unsigned)p[1]<<8);
}
static inline void som_clone_put(uint8_t *p,unsigned word){
    p[0]=(uint8_t)word;p[1]=(uint8_t)(word>>8);
}
static inline const SomCloneMap *som_clone_by_id(unsigned map){
    for(unsigned i=0;i<SOM_CLONE_COUNT;i++)
        if(som_clone_maps[i].id==map)return &som_clone_maps[i];
    return NULL;
}
static inline int som_clone_blank(const uint8_t *p,unsigned n){
    for(unsigned i=0;i<n;i++)if(p[i]!=0xffu)return 0;
    return 1;
}

static inline int som_clone_patch(uint8_t *rom,size_t size,const SomCloneMap *map){
    if(!rom||size<0x237641u||map->id<2u||map->id>=510u||map->template_id>=511u||
       map->arrival>=0x400u||map->object_count>8u||(map->object_count&&!map->objects))return 0;
    const unsigned id=map->id,source=map->template_id;
    const uint8_t *header_table=rom+SOM_CLONE_HEADER_TABLE;
    const uint8_t *piece_table=rom+SOM_CLONE_PIECE_TABLE;
    const uint8_t *event_table=rom+SOM_CLONE_EVENT_TABLE;
    const unsigned h0=som_clone_word(header_table+2u*source);
    const unsigned p0=som_clone_word(piece_table+2u*source);
    const unsigned p1=som_clone_word(piece_table+2u*(source+1u));
    if(som_clone_word(header_table+2u*(source+1u))<h0+8u||p1<=p0)return 0;
    if((som_clone_word(rom+SOM_CLONE_TRANSITIONS+4u*map->arrival)&0x1ffu)!=source)return 0;
    const uint8_t *tables[]={header_table,piece_table,event_table};
    for(unsigned table=0;table<3u;table++){
        const unsigned empty=som_clone_word(tables[table]+2u*(id-1u));
        for(unsigned n=id;n<=id+2u;n++)
            if(som_clone_word(tables[table]+2u*n)!=empty)return 0;
    }
    for(unsigned n=0;n<0x400u;n++){
        const unsigned target=som_clone_word(rom+SOM_CLONE_TRANSITIONS+4u*n)&0x1ffu;
        if(target>=id-1u&&target<=id+1u)return 0;
    }
    const unsigned noop=som_clone_word(rom+SOM_CLONE_NOOP_PTR)|
                        ((unsigned)rom[SOM_CLONE_NOOP_PTR+2u]<<16);
    if(noop!=0xe37640u||rom[noop-0xc00000u])return 0;
    const unsigned header_size=8u+8u*map->object_count;
    const uint8_t *source_header=rom+SOM_CLONE_BANK+h0;
    const unsigned event_size=2u*(64u+(source_header[3]&3u));
    if((unsigned)map->header_start+header_size>65535u||
       (unsigned)map->event_start+event_size>65535u)return 0;
    uint8_t *header=rom+SOM_CLONE_BANK+map->header_start;
    uint8_t *events=rom+SOM_CLONE_BANK+map->event_start;
    if(!som_clone_blank(header,header_size)||!som_clone_blank(events,event_size)||
       map->event_count>event_size/2u||(map->event_count&&!map->events))return 0;
    for(unsigned n=0;n<map->event_count;n++)if(map->events[n]>=0x1000u)return 0;

    memcpy(header,source_header,8);
    header[3]&=(uint8_t)~4u;               /* no inherited map-entry event */
    if(map->tile_set>=0)header[2]=(uint8_t)((header[2]&0xc0u)|(map->tile_set&0x3f));
    if(map->palette>=0)header[1]=(uint8_t)((header[1]&0x80u)|(map->palette&0x7f));
    if(map->object_count)memcpy(header+8,map->objects,8u*map->object_count);
    for(unsigned n=0;n<event_size/2u;n++)
        som_clone_put(events+2u*n,n<map->event_count?map->events[n]:SOM_CLONE_NOOP);
    som_clone_put(rom+SOM_CLONE_HEADER_TABLE+2u*id,map->header_start);
    som_clone_put(rom+SOM_CLONE_HEADER_TABLE+2u*(id+1u),map->header_start+header_size);
    som_clone_put(rom+SOM_CLONE_PIECE_TABLE+2u*id,p0);
    som_clone_put(rom+SOM_CLONE_PIECE_TABLE+2u*(id+1u),p1);
    som_clone_put(rom+SOM_CLONE_EVENT_TABLE+2u*id,map->event_start);
    som_clone_put(rom+SOM_CLONE_EVENT_TABLE+2u*(id+1u),map->event_start+event_size);
    return 1;
}

#endif
