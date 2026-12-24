#ifndef FLXTR_SOM_BIOME_H
#define FLXTR_SOM_BIOME_H
/* The biome registry: the one table every generated place is made from.
 *
 * A biome is a set of the game's own maps to learn from: WFC takes its tile
 * vocabulary, neighbour rules and terrain proportions from the sample, and
 * the generated map takes the sample's header, so its tile set, palette and
 * tile animation. No art is shipped. How the maps were found, measured and
 * looked at: tools/som_biome_audit.c, docs/SOM-BIOMES.md. Every sample below
 * was generated from on the Turbo ROM (tests/som_biome_test.c with the ROM).
 *
 * Left out on purpose, too slow for the Steam Link: 20 (ruins, 15 s of its
 * processor), 109 (coast, never holds on its own tiles), 115, 98 as an oasis.
 *
 * Beyond the looks each biome says how a place is laid out, what lives there
 * (the monsters the game itself puts on that tile set), what the place does
 * to people walking in it, how dark it is and which song it plays.
 * Pure: no I/O, no globals. */
#include "som_native_town.h"

#define SBIO_VERSION 4u          /* part of seeds and cache names: change with the tables or the solver */
enum {
    SBIO_FOREST,SBIO_JUNGLE,SBIO_SNOW,SBIO_DESERT,SBIO_SWAMP,
    SBIO_MOUNTAIN,SBIO_VOLCANIC,SBIO_COASTAL,SBIO_RUINS,SBIO_IMPERIAL,
    /* registry 2: found by the audit of 2026-12-23 (saved records keep the numbers above) */
    SBIO_BLOSSOM,SBIO_CAVERN,SBIO_SPRINGS,SBIO_ICECAVE,SBIO_TEMPLE,
    SBIO_CASTLE,SBIO_SUBWAY,SBIO_FORTRESS,SBIO_SHIP,
    /* registry 3, 2026-12-25 */
    SBIO_FROSTWOOD,SBIO_PALACE,SBIO_ROYAL,SBIO_MOONLIT,
    SBIO_COUNT,SBIO_NONE=SBIO_COUNT
};
enum {SBIO_OPEN,                 /* a village or clearing: `sample` holds three to choose from */
      SBIO_ROOMS};               /* hall, rooms, corridors (snt_plan_rooms): learns from all of `sample` at once */
enum {SBIO_NATURE,SBIO_SETTLED,SBIO_UNDERGROUND,SBIO_SACRED,SBIO_TECH};     /* what kind of place */
/* What the place does to people. An Artificer in the party turns SPARK
 * against the monsters (som_expedition.h). */
enum {SBIO_CALM,SBIO_HEAT,SBIO_FROST,SBIO_SPORES,SBIO_SPARK,SBIO_ROCKFALL,SBIO_HAZARDS};
/* `dress`: a map with the sample's tile set but other graphics and palette;
 * the place takes its looks from there (0: the sample's own).
 * `light`: red, green, blue in 32nds for the place's own palette (0: as is).
 * `dark`: percent of darkness, as in som_light_maps (0: daylight).
 * `song`: the game's canned event 0x700+song starts it (0: the music goes on).
 * `loot`: ring item of its chests. `foe`: native monster ids, weakest first. */
#define SBIO_FOES 6u
typedef struct {
    const char *name,*title;uint16_t sample[3],dress;uint8_t light[3];
    uint8_t layout,kind,hazard,dark,song,loot,foe[SBIO_FOES];
} SomBiome;
static const SomBiome som_biomes[SBIO_COUNT]={
    {"forest","THE GREEN VILLAGE",{102,54,23},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_CALM,0,0x05,1,{0x00,0x04,0x01,0x02,0x14,0x29}},
    {"jungle","THE DEEP WOODS",{39,41,40},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_SPORES,0,0,4,{0x0A,0x03,0x1F,0x14,0x15,0x10}},
    {"snow","THE SNOW VILLAGE",{228,77,76},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_FROST,0,0x24,1,{0x15,0x16,0x18,0x1B,0x1D,0x34}},
    {"desert","THE OASIS",{89,89,89},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_HEAT,0,0x1B,1,{0x16,0x17,0x24,0x32,0x25,0x1C}},
    {"swamp","THE LILY MARSH",{195,103,195},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_SPORES,0,0x02,4,{0x05,0x0C,0x18,0x2C,0x4E,0x39}},
    {"mountain","THE STATUE COURT",{160,21,0},0,{0},SBIO_ROOMS,SBIO_SACRED,SBIO_ROCKFALL,0,0x06,1,{0x16,0x1B,0x2B,0x29,0x28,0x4C}},
    {"volcanic","THE EMBER CAVES",{348,321,323},0,{0},SBIO_ROOMS,SBIO_UNDERGROUND,SBIO_HEAT,0,0x06,2,{0x0F,0x26,0x37,0x28,0x4B,0x4A}},
    {"coastal","THE SHALLOWS",{25,25,25},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_CALM,0,0x05,1,{0x01,0x06,0x05,0x0C,0x18,0x43}},
    {"ruins","THE BURIED HALL",{120,117,0},0,{0},SBIO_ROOMS,SBIO_SACRED,SBIO_ROCKFALL,0,0x04,4,{0x38,0x2C,0x48,0x35,0x51,0x4C}},
    {"imperial","THE IMPERIAL CITY",{115,114,115},0,{0},SBIO_OPEN,SBIO_SETTLED,SBIO_CALM,0,0x14,2,{0x07,0x0D,0x1F,0x34,0x3E,0x48}},
    {"blossom","THE BLOSSOM WOOD",{52,106,52},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_CALM,0,0,3,{0x04,0x02,0x14,0x10,0x15,0x36}},
    {"cavern","THE OLD MINE",{292,321,323},0,{0},SBIO_ROOMS,SBIO_UNDERGROUND,SBIO_ROCKFALL,45,0x06,1,{0x06,0x0A,0x15,0x13,0x4F,0x42}},
    {"springs","THE UNDERGROUND SPRINGS",{278,286,277},0,{0},SBIO_ROOMS,SBIO_UNDERGROUND,SBIO_CALM,35,0,4,{0x05,0x0C,0x2C,0x11,0x3C,0x40}},
    {"icecave","THE FROZEN CAVE",{370,321,323},0,{0},SBIO_ROOMS,SBIO_UNDERGROUND,SBIO_FROST,40,0x24,1,{0x16,0x1B,0x34,0x3A,0x11,0x30}},
    {"temple","THE FLOODED TEMPLE",{416,412,414},0,{0},SBIO_ROOMS,SBIO_SACRED,SBIO_CALM,30,0x2A,3,{0x0C,0x39,0x4A,0x46,0x51,0x43}},
    {"castle","THE CASTLE HALLS",{391,384,378},0,{0},SBIO_ROOMS,SBIO_SETTLED,SBIO_CALM,35,0x14,2,{0x07,0x0D,0x23,0x3E,0x48,0x4E}},
    {"subway","THE SUNKEN STATION",{42,43,0},0,{0},SBIO_ROOMS,SBIO_TECH,SBIO_SPARK,45,0x10,2,{0x36,0x4F,0x4D,0x31,0x2F,0x41}},
    {"fortress","THE SKY FORTRESS",{244,249,248},0,{0},SBIO_ROOMS,SBIO_TECH,SBIO_SPARK,40,0x10,3,{0x4F,0x4D,0x4A,0x3D,0x44,0x52}},
    {"ship","THE SAND SHIP",{98,99,98},0,{0},SBIO_OPEN,SBIO_TECH,SBIO_CALM,0,0x1B,1,{0x24,0x25,0x34,0x3E,0x48,0x31}},
    {"frostwood","THE FROST WOOD",{49,49,49},0,{0},SBIO_OPEN,SBIO_NATURE,SBIO_FROST,0,0x24,3,{0x15,0x16,0x18,0x1B,0x1D,0x34}},
    {"palace","THE ICE PALACE",{352,359,0},0,{0},SBIO_ROOMS,SBIO_SETTLED,SBIO_FROST,20,0x24,3,{0x16,0x1B,0x34,0x3A,0x11,0x30}},
    {"royal","THE ROYAL HALLS",{36,37,0},0,{0},SBIO_ROOMS,SBIO_SETTLED,SBIO_CALM,0,0x14,2,{0x07,0x0D,0x23,0x3E,0x48,0x4E}},
    {"moonlit","THE MOONLIT VILLAGE",{102,102,102},102,{17,20,34},SBIO_OPEN,SBIO_NATURE,SBIO_CALM,15,0x05,3,{0x00,0x04,0x01,0x02,0x14,0x29}},
};
/* The maps a biome learns from at once (rooms) or first (open). */
static inline unsigned sbio_samples(unsigned biome,uint16_t out[3]){
    unsigned n=0;
    if(biome<SBIO_COUNT)for(unsigned k=0;k<3u;k++){
        const uint16_t s=som_biomes[biome].sample[k];int had=!s;
        for(unsigned j=0;j<n;j++)had|=out[j]==s;
        if(!had)out[n++]=s;
    }
    return n;
}
/* The canned event that starts a biome's song; 0 when this ROM's event is not
 * the plain "SOUND 1, song; RETURN" one. */
static inline unsigned sbio_song_event(const uint8_t *rom,size_t size,unsigned biome){
    const unsigned song=biome<SBIO_COUNT?som_biomes[biome].song:0u;
    if(!song||size<0x400000u)return 0;
    const uint8_t *p=rom+0x206000u+3u*(0x700u+song);
    const size_t at=(size_t)(p[0]|p[1]<<8|(p[2]&0x3F)<<16);
    return at+6u<=size&&rom[at]==0x40u&&rom[at+1u]==1u&&rom[at+5u]==0?0x700u+song:0u;
}
static inline unsigned sbio_find(const char *name){
    for(unsigned i=0;i<SBIO_COUNT;i++)if(name&&!strcmp(name,som_biomes[i].name))return i;
    return SBIO_NONE;
}
/* A land that is made in a second or two on the slowest device, for when
 * another keeps the party waiting. `not_these`: bits of lands to avoid. */
static inline unsigned sbio_quick(uint32_t roll,uint32_t not_these){
    static const uint8_t quick[6]={SBIO_SPRINGS,SBIO_FORTRESS,SBIO_TEMPLE,SBIO_CAVERN,SBIO_SUBWAY,SBIO_FOREST};
    for(unsigned i=0;i<6u;i++){const unsigned b=quick[(roll+i)%6u];if(!(not_these>>b&1u))return b;}
    return quick[roll%6u];
}
static inline int sbio_proven(unsigned map){
    for(unsigned i=0;i<SBIO_COUNT;i++)for(unsigned k=0;k<3u;k++)if(map&&som_biomes[i].sample[k]==map)return 1;
    return 0;
}
/* The biome of one of the game's own maps, by tile set, graphics and palette
 * (header bytes 2, 0 and 1). Houses and shops: SBIO_NONE, the land around them
 * decides. */
static inline unsigned sbio_of_map(const uint8_t *rom,unsigned map){
    const uint8_t *h=map<SOMG_MAP?somg_header(rom,map):NULL;
    if(!h)return SBIO_NONE;
    if(map==25u||map==109u)return SBIO_COASTAL;
    switch(h[2]&0x3Fu){
    case 0x00:case 0x02:case 0x05:return SBIO_FOREST;
    case 0x01:if((h[1]&0x7Fu)==63u)return SBIO_BLOSSOM;if(map==49u||map==55u)return SBIO_FROSTWOOD;return h[1]==0xBEu?SBIO_JUNGLE:h[1]==0xC2u?SBIO_SNOW:SBIO_FOREST;
    case 0x03:case 0x12:return SBIO_DESERT;
    case 0x07:return SBIO_JUNGLE;
    case 0x08:return SBIO_MOUNTAIN;
    case 0x0A:return (h[1]&0x7Fu)==102u?SBIO_VOLCANIC:(h[1]&0x7Fu)==101u?SBIO_SPRINGS:(h[1]&0x7Fu)==106u?SBIO_ICECAVE:SBIO_CAVERN;
    case 0x0D:return SBIO_SNOW;
    case 0x0F:return (h[1]&0x7Fu)==85u?SBIO_PALACE:(h[1]&0x7Fu)==56u?SBIO_ROYAL:SBIO_CASTLE;
    case 0x14:case 0x15:return SBIO_FORTRESS;
    case 0x16:return SBIO_SWAMP;
    case 0x17:switch(h[1]&0x7Fu){case 47:case 88:case 97:return SBIO_TEMPLE;default:return SBIO_RUINS;}
    case 0x18:return SBIO_IMPERIAL;
    case 0x19:return h[0]==0xA0u?SBIO_DESERT:SBIO_SNOW;
    case 0x1A:case 0x1B:return SBIO_SUBWAY;
    case 0x1E:return SBIO_JUNGLE;            /* the green sanctuaries: their leaves cover people, nothing is made of them */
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
    if(forced<SBIO_COUNT){v.biome=forced;v.sample=som_biomes[forced].sample[som_biomes[forced].layout==SBIO_OPEN?round%3u:0u];return v;}
    v.biome=here<SBIO_COUNT?here:around<SBIO_COUNT?around:SBIO_FOREST;
    if(!round&&here<SBIO_COUNT&&som_biomes[here].layout==SBIO_OPEN){v.sample=(uint16_t)map;return v;}
    v.biome=(v.biome+7u*round)%SBIO_COUNT;           /* 7 and the count share no factor: all lands in turn */
    v.sample=som_biomes[v.biome].sample[som_biomes[v.biome].layout==SBIO_OPEN?(round/SBIO_COUNT+map)%3u:0u];
    return v;
}
/* The monster of a biome nearest to a level (`records`: the game's monster
 * table, 29 bytes each, level first); `roll` picks among the closest two. */
static inline unsigned sbio_foe(unsigned biome,const uint8_t *records,unsigned level,unsigned roll){
    const uint8_t *f=som_biomes[biome<SBIO_COUNT?biome:0u].foe;
    unsigned a=0,b=1;
#define SBIO_FAR(I) abs((int)records[29u*f[I]]-(int)level)
    if(SBIO_FAR(b)<SBIO_FAR(a)){a=1;b=0;}
    for(unsigned i=2;i<SBIO_FOES;i++){if(SBIO_FAR(i)<SBIO_FAR(a)){b=a;a=i;}else if(SBIO_FAR(i)<SBIO_FAR(b))b=i;}
#undef SBIO_FAR
    return f[roll%3u?a:b];
}
/* Every generated place comes through here. A place for people (`rooms` 0)
 * is laid out as its biome says; a place to explore has `rooms` rooms or
 * clearings off the arrival whatever the biome, or is an open village when
 * its tiles hold no plan. `sample` is the map a village learns from. */
static inline int sbio_make(const uint8_t *rom,size_t size,unsigned biome,unsigned sample,unsigned rooms,
                            const SntResident *res,unsigned count,uint32_t seed,SntTown *out,SntReport *rep){
    uint16_t from[3]={0};unsigned n=sbio_samples(biome,from);
    if(!n)return 0;
    const int indoor=som_biomes[biome].layout==SBIO_ROOMS;
    if((indoor||rooms)&&biome!=SBIO_SHIP){  /* no plan of rooms fits the decks of the ship */
        if(!indoor)n=1;                          /* the land's first map: the one whose rooms were looked at */
        if(snt_generate_rooms(rom,size,from,n,res,count,seed,rooms?rooms:4u,indoor,out,rep))return 1;
        if(SOMG_CANCELLED())return 0;
    }
    return (sbio_proven(sample)?snt_generate_report:snt_generate_quick)(rom,size,sample,res,count,seed,out,rep);
}
#endif
