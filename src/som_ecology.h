#ifndef FLXTR_SOM_ECOLOGY_H
#define FLXTR_SOM_ECOLOGY_H
/* Wild Kingdom (Phase E-II): factions, encounters and their camps.
 *
 * How enemies appear (verified on the Turbo ROM, docs/SOM-PHASE-E-WILD-KINGDOM.md):
 * the game spawns monsters from the 8-byte object records of the map it
 * loads, three monster slots at a time, refilling a slot from the nearest
 * eligible record after a kill. On a combat map (header byte 7 = 0xFF) every
 * slot has a large fixed graphics buffer, so any ordinary species drawn by
 * the game's own spawner is clean. Re-skinning a live monster at run time is
 * NOT (it garbled a Rabite turned Kid Goblin). So an encounter here is a set
 * of record patches applied to the ROM copy before the core loads it: the
 * game itself then spawns, draws, moves, fights, kills and refills the camp.
 * Nothing per frame, no actor slot is ever written by this module.
 *
 * Every patch names the bytes it expects; an encounter whose records differ
 * (another ROM, another hack) is skipped whole.
 *
 * Species capabilities: only what was measured. +0x1ED as a bite cooldown
 * is verified for the Rabite only; `fights` means the species moved toward
 * and damaged a level-5 boy within 300 frames when spawned from a patched
 * record on map 130 (2026-12-02). Kid Goblin did not (it stays passive), so
 * it is never used as a fighter.
 *
 * Pure: no WRAM, no I/O. Tested by tests/som_ecology_test.c. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "som_object_catalogue.h"

enum {SOM_FAC_NATURAL,SOM_FAC_GOBLIN,SOM_FAC_WOLF,SOM_FAC_UNDEAD,SOM_FAC_NINJA,SOM_FAC_KNIGHT,SOM_FAC_COUNT};
static const char *const som_fac_names[SOM_FAC_COUNT]={"natural","goblin","wolf","undead","ninja","knight"};

enum {SOM_ROLE_GENERAL,SOM_ROLE_WARRIOR,SOM_ROLE_ARCHER,SOM_ROLE_SHAMAN,SOM_ROLE_SCOUT,SOM_ROLE_COUNT};
static const char *const som_eco_role_names[SOM_ROLE_COUNT]={"general","warrior","archer","shaman","scout"};

/* General disciplines (labels and tactics personality; no hero-only code). */
enum {SOM_GCLASS_WARLORD,SOM_GCLASS_SHAMAN,SOM_GCLASS_HUNTER,SOM_GCLASS_KNIGHT,SOM_GCLASS_SHADOW,SOM_GCLASS_COUNT};
static const char *const som_gclass_names[SOM_GCLASS_COUNT]={"Warlord","Shaman","Hunter","Knight","Shadow"};

/* Verified species capabilities. */
enum {SOM_SPC_FIGHTS=1u,SOM_SPC_HUMANOID=2u,SOM_SPC_RANGED=4u,SOM_SPC_BITE_GAUGE=8u};
static inline unsigned som_eco_species_caps(unsigned species){
    switch(species){
    case 0x00:return SOM_SPC_FIGHTS|SOM_SPC_BITE_GAUGE;                  /* Rabite: +0x1ED, som-decomp rabite.md */
    case 0x03:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID|SOM_SPC_RANGED;     /* Chobin Hood: arrows */
    case 0x0B:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Goblin */
    case 0x0E:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Ma Goblin */
    case 0x19:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Chess Knight */
    case 0x1F:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Werewolf */
    case 0x06:return SOM_SPC_HUMANOID;                                   /* Kid Goblin: passive */
    default:return 0;                                                    /* not measured */
    }
}

/* One record change: the record at `index` of the map's list must read
 * (x, y, kind) = from_* now; it becomes (to_x, to_y, to_kind). */
typedef struct {
    uint8_t index;
    uint8_t from_x,from_y,from_kind;
    uint8_t to_x,to_y,to_kind,role;
} SomEcoMember;
/* A camp supply around the camp centre, in pixels from it. `item`: the
 * native consumable of an item, the contents of a barrel or chest
 * (0xFF: empty). */
typedef struct {uint8_t kind,item;int8_t dx,dy;uint8_t flags;} SomEcoProp;
enum {SOM_ECO_PROP_LIT=1u,SOM_ECO_PROP_SOLID=2u};

#define SOM_ECO_MEMBERS 6u
#define SOM_ECO_PROPS 10u
typedef struct {
    uint32_t id;                    /* persistent encounter id */
    const char *what;
    uint16_t map;
    uint8_t faction,gclass;
    uint8_t camp_tx,camp_ty;        /* tiles */
    uint8_t level_band;             /* members are held to party level + this, the general + 2 more */
    uint8_t members;
    SomEcoMember m[SOM_ECO_MEMBERS];
    uint8_t props;
    SomEcoProp p[SOM_ECO_PROPS];
} SomEcoEncounter;

#define P(k) SOM_OBJ_KIND_##k,0xFFu
#define IT(n) SOM_OBJ_KIND_ITEM,(n)
/* Authored encounters (verified maps). Map 23: the forest east of the
 * Water Palace road; the party arrives at tile (85, 92) and the clearing
 * west of the bridge (x 60-69, y 86-94) is open ground (walk layer 1,
 * 2026-12-02). Four records become the camp: Ma Goblin (level 11) leads,
 * three Chobin Hood archers (level 7) guard it. All other records keep
 * their native monsters. */
static const SomEcoEncounter som_eco_encounters[]={
    {0xEC023001u,"goblin woodland camp",23,SOM_FAC_GOBLIN,SOM_GCLASS_SHAMAN,65,90,2,4,
     {{8, 66,87,0x02, 65,88,0x0E,SOM_ROLE_GENERAL},
      {9, 56,56,0x02, 62,90,0x03,SOM_ROLE_ARCHER},
      {16,61,81,0x01, 68,90,0x03,SOM_ROLE_ARCHER},
      {4, 50,79,0x04, 65,92,0x03,SOM_ROLE_ARCHER}},
     8,{{P(LANTERN),-8,-26,SOM_ECO_PROP_LIT},
        {SOM_OBJ_KIND_BARREL,0,-58,-22,SOM_ECO_PROP_SOLID},     /* Candy inside */
        {P(BARREL),-58,-4,SOM_ECO_PROP_SOLID},
        {P(CRATE),58,-20,SOM_ECO_PROP_SOLID},
        {SOM_OBJ_KIND_CHEST,1,40,44,SOM_ECO_PROP_SOLID},       /* Chocolate inside */
        {IT(0),-30,28,0},          /* Candy */
        {IT(4),24,30,0},           /* Medical Herb */
        {P(STONE),-40,46,0}}},
};
#undef P
#undef IT
#define SOM_ECO_ENCOUNTERS (sizeof(som_eco_encounters)/sizeof(som_eco_encounters[0]))

static inline uint32_t som_eco_mix(uint32_t a,uint32_t b){
    uint32_t h=a*0x9E3779B1u^(b+0x7F4A7C15u+(a<<6)+(a>>2));
    h^=h>>16;h*=0x85EBCA6Bu;h^=h>>13;
    return h;
}
static inline const SomEcoEncounter *som_eco_for_map(unsigned map){
    for(unsigned i=0;i<SOM_ECO_ENCOUNTERS;i++)if(som_eco_encounters[i].map==map)return &som_eco_encounters[i];
    return NULL;
}
static inline unsigned som_eco_index(const SomEcoEncounter *e){return (unsigned)(e-som_eco_encounters);}
/* World-object placement key of camp prop `i` (never 0; distinct from the
 * population's keys by its salt). */
static inline uint32_t som_eco_prop_key(const SomEcoEncounter *e,unsigned i){
    uint32_t h=som_eco_mix(e->id,0xCA4B0000u|i);
    return h|1u;
}

/* ROM layout (unheadered offsets, Turbo 4 MB and the 2 MB original alike):
 * header table 0x87000 (word per map) into bank 0x80000; 8-byte header,
 * then 8-byte object records up to the next map's header. */
#define SOM_ECO_HEADER_TABLE 0x87000u
#define SOM_ECO_BANK 0x80000u
static inline unsigned som_eco_word(const uint8_t *p){return (unsigned)(p[0]|p[1]<<8);}
/* Offset of record `index` of `map`, 0 when the map has fewer. */
static inline size_t som_eco_record(const uint8_t *rom,size_t size,unsigned map,unsigned index){
    if(size<SOM_ECO_HEADER_TABLE+2u*(map+2u))return 0;
    const unsigned h0=som_eco_word(rom+SOM_ECO_HEADER_TABLE+2u*map);
    const unsigned h1=som_eco_word(rom+SOM_ECO_HEADER_TABLE+2u*(map+1u));
    if(h1<=h0+8u)return 0;
    const size_t at=SOM_ECO_BANK+h0+8u+8u*index;
    if(at+8u>SOM_ECO_BANK+h1||at+8u>size)return 0;
    return at;
}
/* Header byte 7 is 0xFF on combat maps (measured, see top). */
static inline int som_eco_combat_map(const uint8_t *rom,size_t size,unsigned map){
    if(size<SOM_ECO_HEADER_TABLE+2u*(map+1u))return 0;
    const size_t h=SOM_ECO_BANK+som_eco_word(rom+SOM_ECO_HEADER_TABLE+2u*map);
    return h+8u<=size&&rom[h+7]==0xFFu;
}
/* Checks an encounter against the ROM: 1 when every member record reads
 * what it expects (an ordinary record: flag 0, always eligible, event 0x001). */
static inline int som_eco_matches(const uint8_t *rom,size_t size,const SomEcoEncounter *e){
    if(!som_eco_combat_map(rom,size,e->map))return 0;
    for(unsigned i=0;i<e->members;i++){
        const SomEcoMember *m=&e->m[i];
        const size_t at=som_eco_record(rom,size,e->map,m->index);
        if(!at)return 0;
        const uint8_t *r=rom+at;
        if(r[0]!=0u||r[1]!=0x0Fu||(r[2]&0x7Fu)!=m->from_x||(r[3]&0x7Fu)!=m->from_y||r[5]!=m->from_kind||
           r[6]!=0x01u||r[7]!=0xC0u)return 0;
        if(!(som_eco_species_caps(m->to_kind)&SOM_SPC_FIGHTS))return 0;
    }
    return 1;
}
/* Applies every matching encounter. Returns encounters applied; `skipped`
 * (may be NULL) counts the ones whose records differ. */
static inline unsigned som_eco_apply(uint8_t *rom,size_t size,unsigned *skipped,uint32_t *mask){
    unsigned applied=0,skip=0;
    if(mask)*mask=0;
    for(unsigned i=0;i<SOM_ECO_ENCOUNTERS;i++){
        const SomEcoEncounter *e=&som_eco_encounters[i];
        if(!som_eco_matches(rom,size,e)){skip++;continue;}
        if(mask&&i<32u)*mask|=1u<<i;
        for(unsigned k=0;k<e->members;k++){
            const SomEcoMember *m=&e->m[k];
            uint8_t *r=rom+som_eco_record(rom,size,e->map,m->index);
            r[2]=(uint8_t)((r[2]&0x80u)|(m->to_x&0x7Fu));
            r[3]=(uint8_t)((r[3]&0x80u)|(m->to_y&0x7Fu));
            r[5]=m->to_kind;
        }
        applied++;
    }
    if(skipped)*skipped=skip;
    return applied;
}

/* The general of an encounter: species of its general member. */
static inline unsigned som_eco_general_species(const SomEcoEncounter *e){
    for(unsigned i=0;i<e->members;i++)if(e->m[i].role==SOM_ROLE_GENERAL)return e->m[i].to_kind;
    return 0xFFu;
}
/* Is `species` a member species of the encounter? */
static inline int som_eco_member_species(const SomEcoEncounter *e,unsigned species){
    for(unsigned i=0;i<e->members;i++)if(e->m[i].to_kind==species)return 1;
    return 0;
}

/* Deterministic names: one per (faction, generation). A successor (the
 * next generation of the same encounter) always gets another name. */
static const char *const som_eco_given[SOM_FAC_COUNT][8]={
    {"Old Thorn","Bramble","Moss","Fern","Rook","Sedge","Burr","Hazel"},
    {"Gruk","Snag","Rakka","Brugg","Mogg","Zirk","Hobb","Varn"},
    {"Varg","Fenra","Lupo","Garm","Skoll","Hati","Ulric","Wulfa"},
    {"Ashen Bone","Morth","Vael","Grimm","Ossa","Sorrow","Cairn","Hollow"},
    {"Kuro","Kage","Yami","Shiden","Ren","Tsubaki","Fumi","Jin"},
    {"Ren","Aldric","Brand","Corvin","Daven","Edda","Falk","Galen"},
};
static const char *const som_eco_title[SOM_FAC_COUNT][4]={
    {"of the Glade","the Old","of the Roots","the Wild"},
    {"Keeper of the Hollow","the Firebrand","Totem Warden","Root Chieftain"},
    {"the Moonfang","Pack Alpha","the Grey Hunter","Night Howler"},
    {"the Unburied","Crypt Lord","the Pale","Grave Warden"},
    {"Shadow of the Road","the Silent","Night Blade","the Unseen"},
    {"Vanguard Captain","the Iron Fist","Shield of the Order","the Steadfast"},
};
/* "Gruk" and "Keeper of the Hollow" for generation `gen` of encounter `id`. */
static inline void som_eco_general_name(unsigned faction,uint32_t id,unsigned gen,uint32_t seed,
                                        char *name,size_t nsize,char *title,size_t tsize){
    if(faction>=SOM_FAC_COUNT)faction=SOM_FAC_NATURAL;
    const uint32_t h=som_eco_mix(id^seed,0);
    const unsigned first=(unsigned)(h%8u);
    if(name)snprintf(name,nsize,"%s",som_eco_given[faction][(first+gen)%8u]);   /* distinct per generation */
    if(title)snprintf(title,tsize,"%s",som_eco_title[faction][(unsigned)((h>>8)+gen)%4u]);
}
/* Level held for a member: party level + band (+2 for the general), never
 * above the species' own level (only ever lowered). */
static inline unsigned som_eco_level_cap(const SomEcoEncounter *e,unsigned party_level,int general){
    return party_level+e->level_band+(general?2u:0u);
}
/* Scales one stat from the species level down to `cap` (rounded up, >= 1). */
static inline unsigned som_eco_scale_down(unsigned value,unsigned level,unsigned cap){
    if(!level||cap>=level||!value)return value;
    const unsigned v=(value*cap+level-1u)/level;
    return v?v:1u;
}
#endif
