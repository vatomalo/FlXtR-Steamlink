#ifndef FLXTR_SOM_BIOME_H
#define FLXTR_SOM_BIOME_H
/* Biomes for the native map generator (directive 2026-12-22, section 3).
 *
 * A biome is a set of the game's own maps to learn from: WFC takes its tile
 * vocabulary, neighbour rules and terrain proportions from the sample, and
 * the generated map takes the sample's header, so its tile set, palette and
 * tile animation. No art is shipped. Every sample below was generated from on
 * the Turbo ROM (tests/som_biome_test.c with the ROM: 6 of 6 towns each). Pure: no I/O, no globals. */
#include "som_mapgen.h"

#define SBIO_VERSION 1u          /* part of seeds and cache names: change with the tables or the solver */
enum {
    SBIO_FOREST,SBIO_JUNGLE,SBIO_SNOW,SBIO_DESERT,SBIO_SWAMP,
    SBIO_MOUNTAIN,SBIO_VOLCANIC,SBIO_COASTAL,SBIO_RUINS,SBIO_IMPERIAL,
    SBIO_COUNT,SBIO_NONE=SBIO_COUNT
};
/* `dress`: a map with the sample's tile set but other graphics and palette;
 * the town takes its looks from there (0: the sample's own). Map 160, the
 * volcano, is too narrow to learn from; map 64 has the same tiles. */
/* `light`: red, green, blue in 32nds for the town's own palette (0: as is). */
typedef struct {const char *name,*title;uint16_t sample[3],dress;uint8_t light[3];} SomBiome;
static const SomBiome som_biomes[SBIO_COUNT]={
    {"forest","THE GREEN VILLAGE",{102,54,23},0,{0}},
    {"jungle","THE DEEP WOODS",{40,40,40},0,{0}},
    {"snow","THE SNOW VILLAGE",{228,77,76},0,{0}},
    {"desert","THE OASIS",{89,98,89},0,{0}},
    {"swamp","THE LILY MARSH",{103,195,136},0,{0}},
    {"mountain","THE CANYON",{64,64,64},0,{0}},
    {"volcanic","THE EMBER COURT",{64,64,64},160,{34,20,15}},
    {"coastal","THE SHALLOWS",{25,109,25},0,{0}},
    {"ruins","THE BURIED HALL",{111,20,111},0,{0}},
    {"imperial","THE IMPERIAL CITY",{114,115,114},0,{0}},
};
static inline unsigned sbio_find(const char *name){
    for(unsigned i=0;i<SBIO_COUNT;i++)if(name&&!strcmp(name,som_biomes[i].name))return i;
    return SBIO_NONE;
}
static inline int sbio_proven(unsigned map){
    for(unsigned i=0;i<SBIO_COUNT;i++)for(unsigned k=0;k<3u;k++)if(som_biomes[i].sample[k]==map)return 1;
    return 0;
}
/* The biome of one of the game's own outdoor maps, by tile set and palette
 * (header bytes 2 and 0). Interiors, caves and dungeons: SBIO_NONE. */
static inline unsigned sbio_of_map(const uint8_t *rom,unsigned map){
    const uint8_t *h=map<SOMG_MAP?somg_header(rom,map):NULL;
    if(!h)return SBIO_NONE;
    if(map==25u||map==109u)return SBIO_COASTAL;
    switch(h[2]&0x3Fu){
    case 0x00:case 0x02:case 0x05:return SBIO_FOREST;
    case 0x01:return h[1]==0xBEu?SBIO_JUNGLE:h[1]==0xC2u?SBIO_SNOW:SBIO_FOREST;
    case 0x03:case 0x12:return SBIO_DESERT;
    case 0x07:return SBIO_JUNGLE;
    case 0x08:return h[0]==0x88u&&h[1]==0x20u?SBIO_VOLCANIC:SBIO_MOUNTAIN;
    case 0x0D:return SBIO_SNOW;
    case 0x16:return SBIO_SWAMP;
    case 0x18:return SBIO_IMPERIAL;
    case 0x19:return h[0]==0xA0u?SBIO_DESERT:SBIO_SNOW;
    case 0x1F:return h[0]==0x21u?SBIO_DESERT:SBIO_FOREST;
    default:return SBIO_NONE;
    }
}
/* Where a Shadows evening is held. The first at a place: that place itself
 * when it is outdoors, else a village of the land around it (`around`, the
 * biome last walked through). Every further one moves on to another land. */
typedef struct {unsigned biome;uint16_t sample;} SomVenue;
/* A palette set (105 colours at $CC:8000 + 210 * set) no map header names, a
 * copy of set 2E: lent to a town with a light of its own, put back after. */
#define SBIO_PALETTE 0x5Au
#define SBIO_PALETTE_LEN 210u
static inline size_t sbio_palette_at(unsigned set){return 0xC8000u+(size_t)SBIO_PALETTE_LEN*(set&0x7Fu);}
/* Writes the lit copy of the header's palette and points the header at it.
 * 0 when the biome has no light or the palette is animated. */
static inline int sbio_light(uint8_t hdr[8],const uint8_t *rom,unsigned biome,uint8_t out[SBIO_PALETTE_LEN]){
    const uint8_t *l=biome<SBIO_COUNT?som_biomes[biome].light:NULL;
    if(!l||!l[0]||(hdr[1]&0x80u)||hdr[1]==SBIO_PALETTE)return 0;
    for(unsigned i=0;i<SBIO_PALETTE_LEN;i+=2u){
        const unsigned c=somg_w(rom,sbio_palette_at(hdr[1])+i);unsigned v=0;
        for(unsigned k=0;k<3u;k++){const unsigned x=(c>>(5u*k)&31u)*l[k]/32u;v|=(x>31u?31u:x)<<(5u*k);}
        out[i]=(uint8_t)v;out[i+1u]=(uint8_t)(v>>8);
    }
    hdr[1]=SBIO_PALETTE;return 1;
}
/* Graphics, palette and screen setup of the biome's dress map; the tile set
 * must be the same, or the header stays as it is. */
static inline void sbio_dress(uint8_t hdr[8],const uint8_t *rom,unsigned biome){
    const uint8_t *d=biome<SBIO_COUNT&&som_biomes[biome].dress?somg_header(rom,som_biomes[biome].dress):NULL;
    if(d&&d[2]==hdr[2]){hdr[0]=d[0];hdr[1]=d[1];hdr[5]=d[5];}
}
static inline SomVenue sbio_venue(const uint8_t *rom,unsigned map,unsigned around,unsigned round,unsigned forced){
    const unsigned here=sbio_of_map(rom,map);
    SomVenue v;
    if(forced<SBIO_COUNT){v.biome=forced;v.sample=som_biomes[forced].sample[round%3u];return v;}
    v.biome=here<SBIO_COUNT?here:around<SBIO_COUNT?around:SBIO_FOREST;
    if(!round&&here<SBIO_COUNT){v.sample=(uint16_t)map;return v;}
    v.biome=(v.biome+3u*round)%SBIO_COUNT;           /* 3 and 10 share no factor: all lands in turn */
    v.sample=som_biomes[v.biome].sample[(round/SBIO_COUNT+map)%3u];
    return v;
}
#endif
