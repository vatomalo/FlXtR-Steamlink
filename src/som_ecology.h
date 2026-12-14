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
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "som_object_catalogue.h"

enum {SOM_FAC_NATURAL,SOM_FAC_GOBLIN,SOM_FAC_WOLF,SOM_FAC_UNDEAD,SOM_FAC_NINJA,SOM_FAC_KNIGHT,SOM_FAC_COUNT};
static const char *const som_fac_names[SOM_FAC_COUNT]={"natural","goblin","wolf","undead","ninja","imperial"};

enum {SOM_ROLE_GENERAL,SOM_ROLE_WARRIOR,SOM_ROLE_ARCHER,SOM_ROLE_SHAMAN,SOM_ROLE_SCOUT,SOM_ROLE_COUNT};
static const char *const som_eco_role_names[SOM_ROLE_COUNT]={"general","warrior","archer","shaman","scout"};

/* General disciplines (labels and tactics personality; no hero-only code). */
/* Appended only: the generals file stores the number. */
enum {SOM_GCLASS_WARLORD,SOM_GCLASS_SHAMAN,SOM_GCLASS_HUNTER,SOM_GCLASS_KNIGHT,SOM_GCLASS_SHADOW,SOM_GCLASS_MONK,
      SOM_GCLASS_MENTALIST,SOM_GCLASS_COUNT};
static const char *const som_gclass_names[SOM_GCLASS_COUNT]={"Warlord","Shaman","Hunter","Knight","Shadow","Monk",
    "Mentalist"};

/* Verified species capabilities. */
enum {SOM_SPC_FIGHTS=1u,SOM_SPC_HUMANOID=2u,SOM_SPC_RANGED=4u,SOM_SPC_BITE_GAUGE=8u,SOM_SPC_UNDEAD=16u};
static inline unsigned som_eco_species_caps(unsigned species){
    switch(species){
    case 0x00:return SOM_SPC_FIGHTS|SOM_SPC_BITE_GAUGE;                  /* Rabite: +0x1ED, som-decomp rabite.md */
    case 0x03:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID|SOM_SPC_RANGED;     /* Chobin Hood: arrows */
    case 0x0B:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Goblin */
    case 0x0E:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Ma Goblin */
    case 0x19:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Chess Knight */
    case 0x1F:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Werewolf */
    /* 2026-12-03, same probe (all ten records of map 130, 300 frames):
     * Beast Zombie, Armored Man and Dark Ninja walked up and killed the
     * level-5 boy; Ghoul and Dark Knight walked toward him without reaching
     * him in time, and both spawn from ordinary records in the game itself
     * (Ghoul maps 44/45, Dark Knight map 42). */
    case 0x35:return SOM_SPC_FIGHTS|SOM_SPC_UNDEAD;                      /* Beast Zombie */
    case 0x36:return SOM_SPC_FIGHTS|SOM_SPC_UNDEAD;                      /* Ghoul */
    case 0x3E:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Armored Man */
    case 0x48:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Dark Ninja */
    case 0x4E:return SOM_SPC_FIGHTS|SOM_SPC_HUMANOID;                    /* Dark Knight */
    case 0x06:return SOM_SPC_HUMANOID;                                   /* Kid Goblin: passive */
    case 0x12:return SOM_SPC_UNDEAD;                                     /* Zombie: never moved (scripted rises?) */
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
    uint8_t generated;              /* 0: authored; 1: made by som_eco_compile */
    uint16_t entry;                 /* transition whose spawn window holds the general (0xFFFF: none known) */
} SomEcoEncounter;

#define P(k) SOM_OBJ_KIND_##k,0xFFu
#define IT(n) SOM_OBJ_KIND_ITEM,(n)
/* Authored encounters (verified maps). The game fills its three monster
 * slots in record order, so the Wave A camps make the general their lowest
 * record (it comes in with the first slots). */
/* Authored encounters (verified maps). Map 23: the forest east of the
 * Water Palace road; the party arrives at tile (85, 92) and the clearing
 * west of the bridge (x 60-69, y 86-94) is open ground (walk layer 1,
 * 2026-12-02). Four records become the camp: Ma Goblin (level 11) leads,
 * three Chobin Hood archers (level 7) guard it. All other records keep
 * their native monsters. */
static const SomEcoEncounter som_eco_authored[]={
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
        {P(STONE),-40,46,0}},0,0xFFFFu},
    /* Wave A (2026-12-03). Maps, records and open ground chosen from the map
     * catalogue of ~/data/som-db (map_record) and the tiles the party has
     * walked (som-ai.sqlite walked_cells); members never leave walked tiles. */
    /* Map 31, forest north-east of Pandora's road (records: Chobin Hood,
     * Blat, Mushboom, levels 3-7): next to maps 196 and 303, where the game
     * keeps its own scripted Werewolf records. The west end of the open
     * ground y 19-21, x 23-27 becomes the den of a pack of four (Werewolf,
     * level 9): close enough to the way in from map 30 (transition 0x07F,
     * tile (11, 9)) that the game spawns the pack on entry (it fills its
     * slots only from records near the camera, and again after a kill). */
    {0xEC031001u,"werewolf den",31,SOM_FAC_WOLF,SOM_GCLASS_HUNTER,24,20,2,4,
     {{2, 31,19,0x03, 24,20,0x1F,SOM_ROLE_GENERAL},
      {4, 27,30,0x02, 23,21,0x1F,SOM_ROLE_WARRIOR},
      {5, 23,13,0x0A, 26,20,0x1F,SOM_ROLE_WARRIOR},
      {6, 24,14,0x0A, 25,21,0x1F,SOM_ROLE_SCOUT}},
     5,{{P(STONE),40,8,0},
        {P(STONE),72,-8,0},
        {P(STONE),-16,-14,0},
        {IT(4),56,10,0},           /* Medical Herb: what the pack left of a traveller */
        {IT(0),88,4,0}},0,0xFFFFu},          /* Candy */
    /* Map 28 (Chobin Hood x10, level 7), the next forest west: a barrow on
     * the open ground y 17-18, x 28-37. Beast Zombie (41) leads three Ghouls
     * (31); both are held to the party's level. */
    {0xEC028001u,"barrow of the restless",28,SOM_FAC_UNDEAD,SOM_GCLASS_SHAMAN,32,18,2,4,
     {{3, 25,19,0x03, 32,18,0x35,SOM_ROLE_GENERAL},
      {4, 32,20,0x03, 30,18,0x36,SOM_ROLE_WARRIOR},
      {7, 36,21,0x03, 34,18,0x36,SOM_ROLE_WARRIOR},
      {8, 25,24,0x03, 31,17,0x36,SOM_ROLE_WARRIOR}},
     6,{{P(CANDLE),-56,-12,SOM_ECO_PROP_LIT},
        {P(CANDLE),56,-12,SOM_ECO_PROP_LIT},
        {P(STONE),-72,6,0},        /* grave stones */
        {P(STONE),72,6,0},
        {SOM_OBJ_KIND_CHEST,1,40,-14,SOM_ECO_PROP_SOLID},       /* Chocolate inside */
        {IT(4),-40,10,0}},0,0xFFFFu},
    /* Map 286 (Kid Goblin, Green Drop, Blat, one Goblin; levels 5-12),
     * near Gaia's Navel: a war band on the clearing y 19-21, x 22-34. A
     * Goblin brawler chief (12, a Monk general: the fists, Wave D), two Ma Goblins (11), one Chobin Hood archer. */
    {0xEC286001u,"goblin war band",286,SOM_FAC_GOBLIN,SOM_GCLASS_MONK,25,20,2,4,
     {{0, 19,20,0x0A, 25,20,0x0B,SOM_ROLE_GENERAL},
      {8, 20,16,0x0A, 23,20,0x0E,SOM_ROLE_WARRIOR},
      {6, 43,18,0x0B, 27,20,0x0E,SOM_ROLE_WARRIOR},
      {5, 32,40,0x0A, 26,19,0x03,SOM_ROLE_ARCHER}},
     6,{{P(LANTERN),-16,-24,SOM_ECO_PROP_LIT},
        {SOM_OBJ_KIND_BARREL,0,64,0,SOM_ECO_PROP_SOLID},       /* Candy inside */
        {P(BARREL),88,0,SOM_ECO_PROP_SOLID},
        {P(CRATE),-32,16,SOM_ECO_PROP_SOLID},
        {SOM_OBJ_KIND_CHEST,1,112,-16,SOM_ECO_PROP_SOLID},     /* Chocolate inside */
        {IT(4),40,16,0}},0,0xFFFFu},
    /* Map 42 (levels 39-50; graphics set 26 like the Ghoul maps 44/45), a
     * fortress hall (seen 2026-12-03, the row y 45 runs along its wall): an
     * Imperial patrol. Imperial is an attribution: Armored Man, Dark Knight
     * and Dark Ninja share the scripted records of maps 382-390. Records
     * 42/22/41 already stand in a row at y 45 (x 85, 88, 91); 20 joins it
     * between them as the general. */
    {0xEC042001u,"imperial patrol",42,SOM_FAC_KNIGHT,SOM_GCLASS_KNIGHT,88,45,2,4,
     {{20,87,35,0x41, 87,45,0x4E,SOM_ROLE_GENERAL},
      {22,88,45,0x41, 88,45,0x3E,SOM_ROLE_WARRIOR},
      {41,91,45,0x4E, 91,45,0x3E,SOM_ROLE_WARRIOR},
      {42,85,45,0x4E, 85,45,0x3E,SOM_ROLE_WARRIOR}},
     5,{{P(CRATE),-40,28,SOM_ECO_PROP_SOLID},           /* the hall's floor below the wall row */
        {P(CRATE),40,28,SOM_ECO_PROP_SOLID},
        {P(LANTERN),0,36,SOM_ECO_PROP_LIT},
        {P(BARREL),72,28,SOM_ECO_PROP_SOLID},
        {SOM_OBJ_KIND_CHEST,4,-72,28,SOM_ECO_PROP_SOLID}},0,0xFFFFu},   /* Medical Herb inside */
};
#undef P
#undef IT
#define SOM_ECO_AUTHORED (sizeof(som_eco_authored)/sizeof(som_eco_authored[0]))

/* The encounters in play: the authored ones, then (after som_eco_compile)
 * the generated ones. One table per program; filled at ROM load. */
#define SOM_ECO_MAX 64u
static SomEcoEncounter som_eco_encounters[SOM_ECO_MAX];
static unsigned som_eco_count_;
static int som_eco_ready_;
/* Back to the authored encounters only. */
static inline void som_eco_reset(void){
    memset(som_eco_encounters,0,sizeof(som_eco_encounters));
    for(unsigned i=0;i<SOM_ECO_AUTHORED;i++){
        som_eco_encounters[i]=som_eco_authored[i];
        som_eco_encounters[i].entry=0xFFFFu;
    }
    som_eco_count_=SOM_ECO_AUTHORED;som_eco_ready_=1;
}
static inline unsigned som_eco_n(void){if(!som_eco_ready_)som_eco_reset();return som_eco_count_;}

static inline uint32_t som_eco_mix(uint32_t a,uint32_t b){
    uint32_t h=a*0x9E3779B1u^(b+0x7F4A7C15u+(a<<6)+(a>>2));
    h^=h>>16;h*=0x85EBCA6Bu;h^=h>>13;
    return h;
}
/* Encounters of `map`, in table order: first with prev = NULL, then the
 * next after prev; NULL when there are no more. */
static inline const SomEcoEncounter *som_eco_next_for_map(unsigned map,const SomEcoEncounter *prev){
    for(unsigned i=prev?(unsigned)(prev-som_eco_encounters)+1u:0u;i<som_eco_n();i++)
        if(som_eco_encounters[i].map==map)return &som_eco_encounters[i];
    return NULL;
}
static inline const SomEcoEncounter *som_eco_for_map(unsigned map){return som_eco_next_for_map(map,NULL);}
/* Appends an encounter made outside the compiler (the generated room). */
static inline int som_eco_add(const SomEcoEncounter *e){
    if(!som_eco_ready_)som_eco_reset();
    if(som_eco_count_>=SOM_ECO_MAX)return 0;
    for(unsigned i=0;i<som_eco_count_;i++)if(som_eco_encounters[i].id==e->id)return 0;
    som_eco_encounters[som_eco_count_++]=*e;
    return 1;
}
static inline const SomEcoEncounter *som_eco_by_id(uint32_t id){
    for(unsigned i=0;i<som_eco_n();i++)if(som_eco_encounters[i].id==id)return &som_eco_encounters[i];
    return NULL;
}
static inline unsigned som_eco_index(const SomEcoEncounter *e){return (unsigned)(e-som_eco_encounters);}
/* World-object placement key of camp prop `i` (never 0; distinct from the
 * population's keys by its salt). */
static inline uint32_t som_eco_prop_key(const SomEcoEncounter *e,unsigned i){
    uint32_t h=som_eco_mix(e->id,0xCA4B0000u|i);
    return h|1u;
}
/* The key of camp prop `i` under general generation `gen`: a successor's
 * camp is stocked anew (generation 0 keeps the original key, so camps
 * placed before world time keep their supplies). */
static inline uint32_t som_eco_prop_key_gen(const SomEcoEncounter *e,unsigned i,unsigned gen){
    if(!gen)return som_eco_prop_key(e,i);
    return som_eco_mix(e->id^(gen*0x9E3779B1u),0xCA4B0000u|i)|1u;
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
/* `live` (may be NULL; SOM_ECO_MAX entries) marks the applied ones.
 * Encounters sharing a map must not share a record (the second is skipped:
 * its records no longer read as expected). */
static inline unsigned som_eco_apply(uint8_t *rom,size_t size,unsigned *skipped,uint8_t *live){
    unsigned applied=0,skip=0;
    if(live)memset(live,0,SOM_ECO_MAX);
    for(unsigned i=0;i<som_eco_n();i++){
        const SomEcoEncounter *e=&som_eco_encounters[i];
        if(!som_eco_matches(rom,size,e)){skip++;continue;}
        if(live)live[i]=1u;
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
/* Ownership contract (record identity), both ways. The game copies a
 * map's records in order into 16-byte cache slots at 7E:C800 (som-decomp
 * docs/maps.md, "Object slot preparation"). Creating an actor from cache
 * slot c writes c's offset (16 * record) at actor +0x034 and the actor's
 * offset from 7E:E000 at cache +0x02 (0x0600 + 0x200 * monster slot), and
 * marks the cache slot active (bit 7 of +0x00). Measured on map 23: the Ma
 * Goblin of record 8 had +0x034 = 0x0080, cache 8 +0x02 = 0x0800 for its
 * slot. A monster the game changes in place is NOT made from a record:
 * a Goblin turns a Chobin Hood beside it into a Ma Goblin (2026-12-03,
 * map 130, no proxy feature involved) and the new actor reads +0x034 = 0
 * while cache 0 belongs to another actor. So an actor is made from record r
 * only when its +0x034 = 16 r AND cache r is active and points back at it.
 * `ram`: 7E:0000; `slot`: monster slot 0-2. Returns r, or -1. */
static inline int som_eco_actor_record(const uint8_t *ram,unsigned slot){
    if(slot>2u)return -1;
    const uint8_t *actor=ram+0xE600u+0x200u*slot;
    const unsigned v=(unsigned)(actor[0x34]|actor[0x35]<<8);
    if((v&15u)||v>=48u*16u)return -1;
    const uint8_t *cache=ram+0xC800u+v;
    if(!(cache[0]&0x80u)||(unsigned)(cache[2]|cache[3]<<8)!=0x0600u+0x200u*slot)return -1;
    return (int)(v>>4);
}
/* The member of an applied encounter on `map` made from `record` (NULL:
 * none). `live`: som_eco_apply's flags (NULL: all). */
static inline const SomEcoMember *som_eco_member_of(unsigned map,int record,const uint8_t *live,
                                                    const SomEcoEncounter **enc){
    if(record<0)return NULL;
    for(const SomEcoEncounter *e=som_eco_for_map(map);e;e=som_eco_next_for_map(map,e)){
        if(live&&!live[e-som_eco_encounters])continue;
        for(unsigned i=0;i<e->members;i++)if(e->m[i].index==(unsigned)record){
            if(enc)*enc=e;
            return &e->m[i];
        }
    }
    return NULL;
}
/* Record index of the encounter's general, -1 if it has none. */
static inline int som_eco_general_record(const SomEcoEncounter *e){
    for(unsigned i=0;i<e->members;i++)if(e->m[i].role==SOM_ROLE_GENERAL)return e->m[i].index;
    return -1;
}
/* Is `species` a member species of the encounter? */
static inline int som_eco_member_species(const SomEcoEncounter *e,unsigned species){
    for(unsigned i=0;i<e->members;i++)if(e->m[i].to_kind==species)return 1;
    return 0;
}

/* ---- Wave B: the encounter compiler ------------------------------------
 *
 * Deterministic: the same ROM bytes and the same seed always give the same
 * encounters, ids included. It runs once, at ROM load, on the ROM before
 * any record is patched, so the layout is fixed per installation (ROM +
 * seed), not per save file: a save made on another seed finds other camps
 * (its generals of camps that no longer exist are never elected).
 *
 * Stage A only: it chooses records and species. Supplies are placed when
 * the party enters (stage B, the world objects, refused on blocked ground).
 * The solver is small and greedy, with these constraints:
 *   map:   combat map (header byte 7 = 0xFF), at most 48 records (the
 *          game's object cache), no boss record (0x57-0x7F), no monster
 *          record gated by a story flag (scripted fights, scenes), no NPC
 *          record gated by a story flag (story rooms), at least 6 ordinary
 *          monster records (the cohorts leave native wildlife), reachable
 *          (some transition leads in), native level >= 4 (the first rooms
 *          stay as they are) and no authored encounter.
 *   camp:  records keep their tiles (every one is a spawn point the game
 *          itself uses); a general record and 2-3 later records within 10
 *          tiles (Manhattan) of it: one general per cohort of up to four.
 *   spawn: the game fills its three slots in record order from records near
 *          the camera (map load, then after each kill): the general is the
 *          camp's lowest record, and a camp whose general lies in the spawn
 *          window of an entry (|dx| <= 12, |dy| <= 10 tiles of the start tile,
 *          but 5+ tiles away: the party must not arrive inside the camp)
 *          with at most one lower record in that window is preferred.
 *   count: one camp per map, a second on maps with 12+ ordinary records,
 *          12+ tiles from the first; at most SOM_ECO_MAX in all.
 *   faction by the map's native level (highest ordinary species level):
 *          goblin 4-24, wolf 5-34, undead 10+, imperial 30+, ninja 30+,
 *          chosen among those by the seed; species verified fighters only. */
#define SOM_ECO_TRANSITIONS 0x83000u
#define SOM_ECO_LEVELS 0x101C00u          /* species stats, 29 bytes each, byte 0 = level */
#define SOM_ECO_MIN_ORDINARY 6u
#define SOM_ECO_SECOND_AT 12u
static inline int som_eco_ordinary(const uint8_t *r){
    return r[5]<0x57u&&r[0]==0u&&r[1]==0x0Fu&&r[6]==0x01u&&r[7]==0xC0u;
}
/* Records of `map` (count, offset of record 0), 0 when it has no header. */
static inline unsigned som_eco_records(const uint8_t *rom,size_t size,unsigned map,size_t *first){
    if(map>=511u||size<SOM_ECO_HEADER_TABLE+2u*(map+2u))return 0;
    const unsigned h0=som_eco_word(rom+SOM_ECO_HEADER_TABLE+2u*map);
    const unsigned h1=som_eco_word(rom+SOM_ECO_HEADER_TABLE+2u*(map+1u));
    if(h1<=h0+8u||SOM_ECO_BANK+h1>size)return 0;
    if(first)*first=SOM_ECO_BANK+h0+8u;
    return (h1-h0-8u)/8u;
}
/* Why a map cannot hold a generated camp (NULL: it can). */
static inline const char *som_eco_map_refusal(const uint8_t *rom,size_t size,unsigned map,unsigned *ordinary,
                                              unsigned *level){
    size_t at=0;
    const unsigned n=som_eco_records(rom,size,map,&at);
    if(ordinary)*ordinary=0;
    if(level)*level=0;
    if(!n)return "no records";
    if(!som_eco_combat_map(rom,size,map))return "not a combat map";
    if(n>48u)return "more than 48 records";
    unsigned ord=0,lv=0;
    for(unsigned k=0;k<n;k++){
        const uint8_t *r=rom+at+8u*k;
        if(r[5]>=0x57u&&r[5]<0x80u)return "boss";
        if(r[5]<0x57u&&!som_eco_ordinary(r))return "scripted monsters";
        if(r[5]>=0x80u&&r[0]!=0u)return "story NPCs";
        if(som_eco_ordinary(r)){
            ord++;
            if(SOM_ECO_LEVELS+29u*r[5]<size&&rom[SOM_ECO_LEVELS+29u*r[5]]>lv)lv=rom[SOM_ECO_LEVELS+29u*r[5]];
        }
    }
    if(ordinary)*ordinary=ord;
    if(level)*level=lv;
    if(ord<SOM_ECO_MIN_ORDINARY)return "fewer than 6 ordinary monsters";
    if(lv<4u)return "first rooms (native level < 4)";
    for(unsigned i=0;i<som_eco_n();i++)if(som_eco_encounters[i].map==map&&!som_eco_encounters[i].generated)
        return "authored encounter";
    if(size<SOM_ECO_TRANSITIONS+4u*0x400u)return "no transitions";
    for(unsigned t=0;t<0x400u;t++)if((som_eco_word(rom+SOM_ECO_TRANSITIONS+4u*t)&0x1FFu)==map)return NULL;
    return "unreachable (no transition leads in)";
}
/* Faction templates: general species and class, members, supplies. */
typedef struct {
    uint8_t faction,gclass,general,member[3],min_level,max_level;
    const char *what;
    uint8_t props;
    SomEcoProp p[6];
} SomEcoTemplate;
static const SomEcoTemplate som_eco_templates[]={
    {SOM_FAC_GOBLIN,SOM_GCLASS_WARLORD,0x0B,{0x0E,0x03,0x03},4,24,"goblin camp",6,
     {{SOM_OBJ_KIND_CAMPFIRE,0xFF,0,-28,SOM_ECO_PROP_LIT|SOM_ECO_PROP_SOLID},
      {SOM_OBJ_KIND_FIREWOOD,0xFF,-34,-22,0},
      {SOM_OBJ_KIND_BARREL,0,-40,10,SOM_ECO_PROP_SOLID},            /* Candy inside */
      {SOM_OBJ_KIND_CRATE,0xFF,40,8,SOM_ECO_PROP_SOLID},
      {SOM_OBJ_KIND_ITEM,4,24,28,0},
      {SOM_OBJ_KIND_TORCH,0xFF,-20,34,SOM_ECO_PROP_LIT}}},
    {SOM_FAC_GOBLIN,SOM_GCLASS_SHAMAN,0x0E,{0x03,0x03,0x0E},4,24,"goblin hunting party",5,
     {{SOM_OBJ_KIND_CAMPFIRE,0xFF,0,-28,SOM_ECO_PROP_LIT|SOM_ECO_PROP_SOLID},
      {SOM_OBJ_KIND_FIREWOOD,0xFF,30,-22,0},
      {SOM_OBJ_KIND_BAG,0,-36,8,0},                                  /* Candy inside */
      {SOM_OBJ_KIND_ITEM,0,32,20,0},
      {SOM_OBJ_KIND_STONE,0xFF,-24,30,0}}},
    {SOM_FAC_WOLF,SOM_GCLASS_HUNTER,0x1F,{0x1F,0x1F,0x1F},5,34,"werewolf pack",4,
     {{SOM_OBJ_KIND_STONE,0xFF,-32,-12,0},{SOM_OBJ_KIND_STONE,0xFF,36,10,0},
      {SOM_OBJ_KIND_ITEM,0,-20,24,0},
      {SOM_OBJ_KIND_BAG,4,30,-26,0}}},                               /* a traveller's: Medical Herb */
    {SOM_FAC_UNDEAD,SOM_GCLASS_SHAMAN,0x35,{0x36,0x36,0x36},10,99,"restless barrow",5,
     {{SOM_OBJ_KIND_CANDLE,0xFF,-28,-16,SOM_ECO_PROP_LIT},{SOM_OBJ_KIND_CANDLE,0xFF,28,-16,SOM_ECO_PROP_LIT},
      {SOM_OBJ_KIND_STONE,0xFF,0,-32,0},{SOM_OBJ_KIND_ITEM,4,0,28,0},
      {SOM_OBJ_KIND_BAG,3,-40,20,0}}},                               /* grave goods: Faerie Walnut */
    {SOM_FAC_KNIGHT,SOM_GCLASS_KNIGHT,0x4E,{0x3E,0x3E,0x3E},30,99,"imperial outpost",6,
     {{SOM_OBJ_KIND_TORCH,0xFF,-52,-8,SOM_ECO_PROP_LIT},{SOM_OBJ_KIND_TORCH,0xFF,52,-8,SOM_ECO_PROP_LIT},
      {SOM_OBJ_KIND_CRATE,0xFF,-36,24,SOM_ECO_PROP_SOLID},{SOM_OBJ_KIND_CRATE,0xFF,36,24,SOM_ECO_PROP_SOLID},
      {SOM_OBJ_KIND_CHEST,2,-64,24,SOM_ECO_PROP_SOLID},             /* Royal Jam: officers' stores */
      {SOM_OBJ_KIND_FIREWOOD,0xFF,64,24,0}}},
    {SOM_FAC_NINJA,SOM_GCLASS_SHADOW,0x48,{0x48,0x48,0x48},30,99,"ninja hideout",4,
     {{SOM_OBJ_KIND_CANDLE,0xFF,0,-24,SOM_ECO_PROP_LIT},{SOM_OBJ_KIND_STONE,0xFF,-30,10,0},
      {SOM_OBJ_KIND_ITEM,0,30,10,0},
      {SOM_OBJ_KIND_BAG,1,-20,-30,0}}},                              /* Chocolate */
};
#define SOM_ECO_TEMPLATES (sizeof(som_eco_templates)/sizeof(som_eco_templates[0]))

/* Layout identity: FNV-1a of the map record bank and the header table, mixed
 * with the seed. Equal ROM records + equal seed = equal layout. */
static inline uint32_t som_eco_layout(const uint8_t *rom,size_t size,uint32_t seed){
    uint32_t h=2166136261u;
    for(size_t i=SOM_ECO_BANK;i<SOM_ECO_BANK+0x10000u&&i<size;i++){h^=rom[i];h*=16777619u;}
    return som_eco_mix(h,seed);
}
/* The best camp on `map` among unclaimed ordinary records (claimed[k] = 1).
 * Fills `e` (members, centre, entry) and returns 1, 0 when none fits. */
static inline int som_eco_solve_camp(const uint8_t *rom,size_t size,unsigned map,const uint8_t *claimed,
                                     uint32_t layout,int avoid_x,int avoid_y,SomEcoEncounter *e){
    size_t at=0;
    const unsigned n=som_eco_records(rom,size,map,&at);
    long best=-1;
    for(unsigned g=0;g<n;g++){
        const uint8_t *rg=rom+at+8u*g;
        if(claimed[g]||!som_eco_ordinary(rg))continue;
        const int gx=rg[2]&0x7F,gy=rg[3]&0x7F;
        if(avoid_x>=0&&abs(gx-avoid_x)+abs(gy-avoid_y)<12)continue;
        unsigned mem[3],nm=0,spread=0;
        for(unsigned k=g+1u;k<n&&nm<3u;k++){
            const uint8_t *r=rom+at+8u*k;
            const unsigned d=(unsigned)(abs((r[2]&0x7F)-gx)+abs((r[3]&0x7F)-gy));
            if(claimed[k]||!som_eco_ordinary(r)||d>10u)continue;
            mem[nm++]=k;spread+=d;
        }
        if(nm<2u)continue;
        unsigned entry=0xFFFFu;
        for(unsigned t=0;t<0x400u&&entry==0xFFFFu;t++){
            const uint8_t *tr=rom+SOM_ECO_TRANSITIONS+4u*t;
            const unsigned w=som_eco_word(tr);
            if((w&0x1FFu)!=map)continue;
            const int ex=(int)(w>>9),ey=tr[2]>>1;
            if(abs(ex-gx)>12||abs(ey-gy)>10||abs(ex-gx)+abs(ey-gy)<5)continue;   /* in view, not on arrival */
            unsigned lower=0;
            for(unsigned k=0;k<g;k++){
                const uint8_t *r=rom+at+8u*k;
                if(r[5]<0x57u&&abs(ex-(r[2]&0x7F))<=13&&abs(ey-(r[3]&0x7F))<=11)lower++;
            }
            if(lower<=1u)entry=t;
        }
        const long score=(entry!=0xFFFFu?1000000L:0L)+(long)nm*100000L-(long)spread*1000L+
                         (long)(som_eco_mix(layout,map*64u+g)%1000u);
        if(score<=best)continue;
        best=score;
        e->members=(uint8_t)(1u+nm);e->entry=(uint16_t)entry;
        e->camp_tx=(uint8_t)gx;e->camp_ty=(uint8_t)gy;
        e->m[0].index=(uint8_t)g;
        for(unsigned i=0;i<nm;i++)e->m[1u+i].index=(uint8_t)mem[i];
    }
    if(best<0)return 0;
    for(unsigned i=0;i<e->members;i++){
        const uint8_t *r=rom+at+8u*e->m[i].index;
        e->m[i].from_x=e->m[i].to_x=r[2]&0x7Fu;
        e->m[i].from_y=e->m[i].to_y=r[3]&0x7Fu;
        e->m[i].from_kind=r[5];
    }
    return 1;
}
/* Compiles the generated encounters into the table (after the authored
 * ones, which it resets to). `rom`: unheadered, records not yet patched.
 * Returns the number made; `maps` (may be NULL) = maps that got one. */
static inline unsigned som_eco_compile(const uint8_t *rom,size_t size,uint32_t seed,unsigned *maps){
    som_eco_reset();
    const uint32_t layout=som_eco_layout(rom,size,seed);
    unsigned made=0,on=0;
    for(unsigned map=0;map<511u&&som_eco_count_<SOM_ECO_MAX;map++){
        if(map==361u)continue;            /* Watts' arena: never a camp (arena stand-ins, som_general.h) */
        unsigned ordinary=0,level=0;
        if(som_eco_map_refusal(rom,size,map,&ordinary,&level))continue;
        unsigned fit[SOM_ECO_TEMPLATES],nf=0;
        for(unsigned t=0;t<SOM_ECO_TEMPLATES;t++)
            if(level>=som_eco_templates[t].min_level&&level<=som_eco_templates[t].max_level)fit[nf++]=t;
        if(!nf)continue;
        uint8_t claimed[48];memset(claimed,0,sizeof(claimed));
        const unsigned camps=ordinary>=SOM_ECO_SECOND_AT?2u:1u;
        int ax=-1,ay=-1,any=0;
        for(unsigned c=0;c<camps&&som_eco_count_<SOM_ECO_MAX;c++){
            SomEcoEncounter *e=&som_eco_encounters[som_eco_count_];
            memset(e,0,sizeof(*e));
            if(!som_eco_solve_camp(rom,size,map,claimed,layout,ax,ay,e))break;
            const SomEcoTemplate *t=&som_eco_templates[fit[som_eco_mix(layout,map*4u+c)%nf]];
            e->id=0xD0000000u|(som_eco_mix(layout,map*64u+e->m[0].index)&0x0FFFFFFFu);
            e->what=t->what;e->map=(uint16_t)map;e->faction=t->faction;e->gclass=t->gclass;
            /* Wave E (2026-12-06): about one goblin or undead camp in four is
             * led by a Mentalist. A separate roll: the template choice, and
             * so every camp's place, stays as before; the general's species
             * stays the template's (a general saved under it keeps its class). */
            if((t->faction==SOM_FAC_GOBLIN||t->faction==SOM_FAC_UNDEAD)&&
               som_eco_mix(layout,map*4u+c+0x3E7A0000u)%4u==0u)e->gclass=SOM_GCLASS_MENTALIST;
            e->level_band=2;e->generated=1;
            for(unsigned i=0;i<e->members;i++){
                e->m[i].to_kind=i?t->member[i-1u]:t->general;
                e->m[i].role=(uint8_t)(i?(som_eco_species_caps(e->m[i].to_kind)&SOM_SPC_RANGED?
                                         SOM_ROLE_ARCHER:SOM_ROLE_WARRIOR):SOM_ROLE_GENERAL);
                claimed[e->m[i].index]=1u;
            }
            e->props=t->props;memcpy(e->p,t->p,sizeof(t->p));
            if(som_eco_by_id(e->id)){memset(e,0,sizeof(*e));break;}       /* id clash (never seen) */
            som_eco_count_++;made++;any=1;
            ax=e->camp_tx;ay=e->camp_ty;
        }
        on+=(unsigned)any;
    }
    if(maps)*maps=on;
    return made;
}

/* Stage B: where camp supply `i` goes on this map. Its authored spot when
 * that tile is open; else the nearest open tile within two tiles (ring by
 * ring, a fixed order: deterministic for a given map) that is neither a
 * member's spawn tile (a solid prop must not wall a monster in) nor a tile
 * an earlier supply took (`taken`: tile pairs x,y; `ntaken` of them).
 * open(ctx, tx, ty): the map's walkable test. Returns 0 when none fits,
 * 1 on the spot, 2 moved; *x, *y = pixels. */
static inline int som_eco_place_prop(const SomEcoEncounter *e,unsigned i,int (*open)(const void*,unsigned,unsigned),
                                     const void *ctx,const uint8_t *taken,unsigned ntaken,int32_t *x,int32_t *y){
    static const int8_t ring[][2]={{0,0},{1,0},{-1,0},{0,1},{0,-1},{1,1},{-1,1},{1,-1},{-1,-1},
        {2,0},{-2,0},{0,2},{0,-2},{2,1},{-2,1},{2,-1},{-2,-1},{1,2},{-1,2},{1,-2},{-1,-2},{2,2},{-2,2},{2,-2},{-2,-2}};
    const SomEcoProp *p=&e->p[i];
    const int32_t bx=(int32_t)e->camp_tx*16+8+p->dx,by=(int32_t)e->camp_ty*16+8+p->dy;
    for(unsigned r=0;r<sizeof(ring)/sizeof(ring[0]);r++){
        const int32_t px=bx+16*ring[r][0],py=by+16*ring[r][1];
        if(px<0||py<0||px>=128*16||py>=128*16)continue;
        const unsigned tx=(unsigned)px>>4,ty=(unsigned)py>>4;
        int clash=0;
        for(unsigned k=0;k<e->members&&!clash;k++)clash=e->m[k].to_x==tx&&e->m[k].to_y==ty;
        for(unsigned k=0;k<ntaken&&!clash;k++)clash=taken[2*k]==tx&&taken[2*k+1]==ty;
        if(clash||!open(ctx,tx,ty))continue;
        *x=px;*y=py;
        return r?2:1;
    }
    return 0;
}

/* Loot: what a defeated encounter general leaves where it fell (native
 * consumables, ring ids). One item; a second from rank 3. Deterministic
 * from the encounter and the generation. Returns the count (0-2). */
static inline unsigned som_eco_loot(const SomEcoEncounter *e,unsigned gen,unsigned rank,uint8_t out[2]){
    static const uint8_t table[SOM_FAC_COUNT][3]={
        {0,4,1},     /* natural: Candy, Medical Herb, Chocolate */
        {1,0,4},     /* goblin: Chocolate, Candy, Medical Herb */
        {4,0,3},     /* wolf: Medical Herb, Candy, Faerie Walnut */
        {3,4,5},     /* undead: Faerie Walnut, Medical Herb, Cup of Wishes */
        {1,3,2},     /* ninja: Chocolate, Faerie Walnut, Royal Jam */
        {2,4,3},     /* imperial: Royal Jam, Medical Herb, Faerie Walnut */
    };
    const unsigned f=e->faction<SOM_FAC_COUNT?e->faction:SOM_FAC_NATURAL;
    const uint32_t h=som_eco_mix(e->id,0x100Bu+gen);
    out[0]=table[f][h%3u];
    if(rank<3u)return 1;
    out[1]=table[f][(h/3u+1u)%3u];
    return 2;
}
/* World-object key of loot item `i` of generation `gen` (never 0, odd). */
static inline uint32_t som_eco_loot_key(const SomEcoEncounter *e,unsigned gen,unsigned i){
    return som_eco_mix(e->id,0x1007A000u|(gen<<4)|i)|1u;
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
