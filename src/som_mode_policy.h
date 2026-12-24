#ifndef FLXTR_SOM_MODE_POLICY_H
#define FLXTR_SOM_MODE_POLICY_H
/* One lifecycle for every non-campaign mode (roadmap A6/C1,
 * docs/SOM-ULTIMATE-ARCHITECTURE.md §3 "Mode entry/exit").
 *
 * Pure: no I/O, no globals. It works on plain structs and on a WRAM image
 * (7E:0000-7E:FFFF at least). The proxy keeps the glue: the map change
 * scripts, the log lines, the arena's fights, the region's rooms.
 *
 * Each mode has one policy row (som_mode_policies[]):
 *   - entry conditions and how the mode is left;
 *   - inventory scope: kept, temporary (gains dropped on defeat), restored;
 *   - class availability;
 *   - defeat behaviour and the party's condition afterwards;
 *   - reward policy;
 *   - save rule: save states and native (inn) saves inside, and what a
 *     loaded state does with or without the mode's section;
 *   - party and AI restoration, the map to return to, temporary entities.
 *
 * One state machine (SomModeState) runs them all:
 *
 *     idle --begin--> entering --arrived--> active --end--> exiting --left--> idle
 *                         \--timeout (never arrived)--> idle      |
 *                      active --walked out of the mode's maps----/ (normal end)
 *
 * som_mode_begin() takes a snapshot of what an exit may have to restore:
 * the party's HP, MP and positions, the item ring (7E:CC48, 11 slots), the
 * AI settings the glue hands in, the map and transition to return to. The
 * state packs into a fixed 128-byte record (som_mode_pack) for the save
 * state, so a state taken inside a mode comes back consistent. */
#include <stdint.h>
#include <string.h>
#include "som_arena.h"

enum {SOM_MODE_NONE=0,SOM_MODE_ARENA,SOM_MODE_REGION,SOM_MODE_MANAPLAY,SOM_MODE_EXPEDITION,SOM_MODE_LISTS,SOM_MODE_SPY,SOM_MODE_INTRIGUE,SOM_MODE_COUNT};
enum {SOM_MODE_IDLE=0,SOM_MODE_ENTERING,SOM_MODE_ACTIVE,SOM_MODE_EXITING,SOM_MODE_PHASES};
/* Why a mode ended. */
enum {SOM_MODE_END_NONE=0,SOM_MODE_END_NORMAL,SOM_MODE_END_DEFEAT,SOM_MODE_END_ABANDON,SOM_MODE_END_FAILED};
/* Inventory scope. */
enum {SOM_INV_KEPT=0,        /* what is gained or used stays so */
      SOM_INV_TEMPORARY,     /* gains kept on a normal exit; on defeat each item is cut back to its entry count */
      SOM_INV_RESTORED};     /* the ring as it was at entry, on every exit */
/* Defeat (all party members at 0 HP inside the mode). */
enum {SOM_DEFEAT_NATIVE=0,   /* the game's own game over */
      SOM_DEFEAT_CARRY_OUT,  /* stood up and taken back the way the party came */
      SOM_DEFEAT_SEND_HOME,  /* stood up and taken to the mode's home (keeper) */
      SOM_DEFEAT_OUT_OF_GAME};/* a game within the field: the seat loses, play goes on */
/* The party's HP and MP at the end. */
enum {SOM_VITALS_KEEP=0,SOM_VITALS_STAND_UP,SOM_VITALS_ENTRY};
enum {SOM_REWARD_NONE=0,SOM_REWARD_MODE_GOLD,SOM_REWARD_CHESTS,SOM_REWARD_NATIVE};
enum {SOM_CLASSES_ALL=0,SOM_CLASSES_FROZEN};
enum {SOM_AI_KEEP=0,SOM_AI_RESTORE};
/* A loaded save state, by what it holds. */
enum {SOM_LOAD_RESUME=0,     /* the mode goes on from the state's record */
      SOM_LOAD_ADOPT,        /* no record: the mode goes on from here, snapshot taken now */
      SOM_LOAD_SEND_HOME,    /* no record: the party is sent to the mode's home */
      SOM_LOAD_ABANDON};     /* the mode is not in states: it ends */
/* Entry conditions (bits). */
enum {SOM_ENTER_FIELD_IDLE=1u,   /* player in control, no event, no other mode */
      SOM_ENTER_SOURCE_MAP=2u,   /* only from the mode's source maps (glue decides which) */
      SOM_ENTER_MIN_LEVEL=4u,    /* party level >= min_level */
      SOM_ENTER_KEEPER=8u,       /* the keeper opened it (Luka) */
      SOM_ENTER_PEOPLE=16u};     /* enough people on the map (ManaPlay) */
/* How the mode is left (bits). */
enum {SOM_EXIT_GATE=1u,          /* a gate inside (arena: Down at the door) */
      SOM_EXIT_WALK_OUT=2u,      /* walking off the mode's maps */
      SOM_EXIT_GAME_END=4u,      /* the game inside ends (ManaPlay) */
      SOM_EXIT_MAP_CHANGE=8u};   /* any map change ends it (ManaPlay) */
/* Temporary entities removed when the mode ends (bits). */
enum {SOM_CLEAN_ROOM_LIST=1u,    /* the arena's object list (7E:C800) */
      SOM_CLEAN_MONSTERS=2u,     /* the mode's monsters in the three slots */
      SOM_CLEAN_TRIP_OBJECTS=4u, /* world objects of the last trip (on the next trip) */
      SOM_CLEAN_SESSION=8u};     /* the game session and its seats (ManaPlay) */
/* What the glue must do when a mode ends (som_mode_end's result, bits). */
enum {SOM_ACT_RING_DROP_GAINS=1u,SOM_ACT_RING_RESTORE=2u,SOM_ACT_VITALS_ENTRY=4u,SOM_ACT_STAND_UP=8u,
      SOM_ACT_GO_BACK=16u,       /* the transition back (snapshot), else home */
      SOM_ACT_GO_HOME=32u,       /* the mode's home transition */
      SOM_ACT_CLEAN=64u,         /* the policy's cleanup bits */
      SOM_ACT_AI_RESTORE=128u};

#define SOM_MODE_REGION_MAP 500u          /* SOMG_MAP: maps 500-502 */
#define SOM_MODE_REGION_SLOTS 3u          /* SOMG_SLOTS */
#define SOM_MODE_REGION_HOME 148u         /* transition to map 137, the hall below Luka */
#define SOM_MODE_REGION_HOME_MAP 137u
#define SOM_MODE_REGION_LEVEL 4u          /* the gate opens at party level 4 */
#define SOM_MODE_NO_TRANSITION 0xFFFFu

typedef struct {
    const char *name;
    uint16_t map_first,map_last;     /* the mode's own maps; 0 = in place (the map it began on) */
    uint16_t home_transition;        /* where the party goes when the way back is lost */
    uint16_t home_map;
    uint8_t min_level;
    uint8_t enter_needs;             /* SOM_ENTER_* */
    uint8_t exit_by;                 /* SOM_EXIT_* */
    uint8_t inventory;               /* SOM_INV_* */
    uint8_t classes;                 /* SOM_CLASSES_* */
    uint8_t defeat;                  /* SOM_DEFEAT_* */
    uint8_t defeat_vitals;           /* SOM_VITALS_* after a defeat */
    uint8_t exit_vitals;             /* SOM_VITALS_* after a normal exit */
    uint8_t reward;                  /* SOM_REWARD_* */
    uint8_t ai;                      /* SOM_AI_* on exit */
    uint8_t cleanup;                 /* SOM_CLEAN_* */
    uint8_t save_states;             /* 1: RetroArch states may be taken inside */
    uint8_t native_saves;            /* 1: the game's own saves (inns) can happen inside */
    uint8_t load_with;               /* SOM_LOAD_* for a state with the mode's record */
    uint8_t load_without;            /* SOM_LOAD_* for a state standing in the mode without it */
    uint16_t enter_frames;           /* entering longer than this without arriving: failed */
} SomModePolicy;

static const SomModePolicy som_mode_policies[SOM_MODE_COUNT]={
    /* the campaign: no lifecycle */
    {"campaign",0,0,SOM_MODE_NO_TRANSITION,0,0,0,0,SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_NATIVE,
     SOM_VITALS_KEEP,SOM_VITALS_KEEP,SOM_REWARD_NATIVE,SOM_AI_KEEP,0,1,1,SOM_LOAD_RESUME,SOM_LOAD_RESUME,0},
    /* Watts' arena (som_arena.h): story room 361, sent in by Watts' yes,
     * out by Down at the gate. Items used stay used; the waves pay gold;
     * beaten: stood up at 1 HP and carried back the way the party came. */
    {"arena",SOM_ARENA_MAP,SOM_ARENA_MAP,SOM_ARENA_HOME,294u,0,SOM_ENTER_FIELD_IDLE,SOM_EXIT_GATE,
     SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_CARRY_OUT,SOM_VITALS_STAND_UP,SOM_VITALS_KEEP,SOM_REWARD_MODE_GOLD,
     SOM_AI_KEEP,SOM_CLEAN_ROOM_LIST|SOM_CLEAN_MONSTERS,1,0,SOM_LOAD_RESUME,SOM_LOAD_ADOPT,600u},
    /* The generated region (som_mapgen.h, docs/SOM-MAPGEN.md): maps
     * 500-502 through Luka's torch gate in map 137; out at the last room's
     * exit (or any way off the slots). Chests are the reward; what a trip
     * gives is kept when the party walks out. Beaten (roadmap C2): back to
     * Luka's hall, every item cut back to its count at entry (trip items
     * lost, items used stay used), HP and MP as at entry. */
    {"region",SOM_MODE_REGION_MAP,SOM_MODE_REGION_MAP+SOM_MODE_REGION_SLOTS-1u,SOM_MODE_REGION_HOME,
     SOM_MODE_REGION_HOME_MAP,SOM_MODE_REGION_LEVEL,
     SOM_ENTER_FIELD_IDLE|SOM_ENTER_SOURCE_MAP|SOM_ENTER_MIN_LEVEL|SOM_ENTER_KEEPER,SOM_EXIT_WALK_OUT,
     SOM_INV_TEMPORARY,SOM_CLASSES_ALL,SOM_DEFEAT_SEND_HOME,SOM_VITALS_ENTRY,SOM_VITALS_KEEP,SOM_REWARD_CHESTS,
     SOM_AI_KEEP,SOM_CLEAN_TRIP_OBJECTS,1,0,SOM_LOAD_RESUME,SOM_LOAD_ADOPT,600u},
    /* ManaPlay, Town of Shadows (som_manaplay*.h): a game in place, on the
     * town map, with its villagers. The session is not in save states, so a
     * load ends it; leaving the map ends it. No items, no rewards yet. */
    {"manaplay",0,0,SOM_MODE_NO_TRANSITION,0,0,SOM_ENTER_FIELD_IDLE|SOM_ENTER_PEOPLE,
     SOM_EXIT_GAME_END|SOM_EXIT_MAP_CHANGE,SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_OUT_OF_GAME,SOM_VITALS_KEEP,
     SOM_VITALS_KEEP,SOM_REWARD_NONE,SOM_AI_KEEP,SOM_CLEAN_SESSION,1,1,SOM_LOAD_ABANDON,SOM_LOAD_ABANDON,0},
    /* The Expedition (som_expedition.h): generated lands one after another
     * in the shared map 503, sent in by Watts, home by the way the party
     * came. Beaten: stood up at 1 HP and carried back; what was earned
     * stays. No states inside: the place is not in them. */
    {"expedition",503u,503u,SOM_ARENA_HOME,294u,0,SOM_ENTER_FIELD_IDLE,SOM_EXIT_GATE,
     SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_CARRY_OUT,SOM_VITALS_STAND_UP,SOM_VITALS_KEEP,SOM_REWARD_MODE_GOLD,
     SOM_AI_KEEP,SOM_CLEAN_MONSTERS,0,0,SOM_LOAD_ABANDON,SOM_LOAD_ABANDON,600u},
    /* The Grand Arena (som_grand_arena.h): matches on generated ground, sent
     * in by Watts. A match lost ends the match, never the visit (the mode's
     * own rule, som_gar_down). The party leaves with the HP, MP and items it
     * came with; what it won is in the arena's book. No states inside. */
    {"lists",503u,503u,SOM_ARENA_HOME,294u,0,SOM_ENTER_FIELD_IDLE,SOM_EXIT_GATE,
     SOM_INV_RESTORED,SOM_CLASSES_ALL,SOM_DEFEAT_CARRY_OUT,SOM_VITALS_ENTRY,SOM_VITALS_ENTRY,SOM_REWARD_MODE_GOLD,
     SOM_AI_KEEP,SOM_CLEAN_MONSTERS,0,0,SOM_LOAD_ABANDON,SOM_LOAD_ABANDON,600u},
    /* Neko's night work (som_spy.h): one hero alone in a guarded place. Down:
     * the job is lost and the hero carried home, HP and MP as at entry. */
    {"spy",503u,503u,SOM_ARENA_HOME,294u,0,SOM_ENTER_FIELD_IDLE,SOM_EXIT_GATE,
     SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_CARRY_OUT,SOM_VITALS_ENTRY,SOM_VITALS_KEEP,SOM_REWARD_MODE_GOLD,
     SOM_AI_KEEP,SOM_CLEAN_MONSTERS,0,0,SOM_LOAD_ABANDON,SOM_LOAD_ABANDON,600u},
    /* The Expansion of Intrigue (som_intrigue.h): court, guild, mystery and
     * hunt, played by one hero among the regulars. Nobody is hurt; the game
     * and its place are in save states, so a load goes on with it. */
    {"intrigue",503u,503u,SOM_ARENA_HOME,294u,0,SOM_ENTER_FIELD_IDLE,SOM_EXIT_GATE,
     SOM_INV_KEPT,SOM_CLASSES_ALL,SOM_DEFEAT_CARRY_OUT,SOM_VITALS_ENTRY,SOM_VITALS_KEEP,SOM_REWARD_MODE_GOLD,
     SOM_AI_KEEP,SOM_CLEAN_SESSION,1,0,SOM_LOAD_RESUME,SOM_LOAD_ABANDON,600u},
};
static inline const SomModePolicy *som_mode_policy(unsigned mode){
    return mode<SOM_MODE_COUNT?&som_mode_policies[mode]:&som_mode_policies[0];
}
static inline const char *som_mode_name(unsigned mode){return som_mode_policy(mode)->name;}
static const char *const som_mode_phase_names[SOM_MODE_PHASES]={"idle","entering","active","exiting"};
static const char *const som_mode_end_names[]={"none","normal","defeat","abandon","failed"};

/* ---- WRAM layout used here (Turbo, som-decomp) ---- */
#define SOM_MODE_PARTY 3u
#define SOM_MODE_ACTOR 0xE000u           /* + 0x200 * member */
#define SOM_MODE_RING 0xCC48u            /* 11 slots: (2*count)<<4 | id, 0xFF empty */
#define SOM_MODE_RING_SLOTS 11u
#define SOM_MODE_AI_BYTES 16u

typedef struct {
    uint8_t present;                 /* max HP != 0 */
    uint16_t hp,x,y;
    uint8_t mp;
} SomModeMember;
typedef struct {
    SomModeMember member[SOM_MODE_PARTY];
    uint8_t ring[SOM_MODE_RING_SLOTS];
    uint8_t ai[SOM_MODE_AI_BYTES];   /* opaque AI/gambit settings from the glue */
    uint16_t origin_map;             /* the map the mode was entered from */
    uint16_t back;                   /* transition back to it, SOM_MODE_NO_TRANSITION if none */
    uint16_t rope;                   /* the Magic Rope's spot (7E:0108) at entry */
} SomModeSnapshot;
typedef struct {
    uint8_t mode,phase,ended;        /* SOM_MODE_*, SOM_MODE_<phase>, SOM_MODE_END_* of the last end */
    uint8_t extra[8];                /* the mode's own words (arena: kind, wave) */
    uint16_t map;                    /* the map it runs on (in-place modes) */
    uint32_t since;                  /* frame the phase began */
    uint32_t entries;                /* entries since the process began (or the state) */
    SomModeSnapshot snap;
} SomModeState;

static inline unsigned som_mode_u16(const uint8_t *p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static inline void som_mode_reset(SomModeState *s){memset(s,0,sizeof(*s));s->snap.back=SOM_MODE_NO_TRANSITION;}
static inline int som_mode_busy(const SomModeState *s){return s->phase!=SOM_MODE_IDLE;}
static inline int som_mode_is(const SomModeState *s,unsigned mode){return s->phase!=SOM_MODE_IDLE&&s->mode==mode;}
/* The map belongs to the mode (in place: the map it began on). */
static inline int som_mode_in_area(const SomModeState *s,unsigned map){
    const SomModePolicy *p=som_mode_policy(s->mode);
    if(!p->map_first)return map==s->map;
    return map>=p->map_first&&map<=p->map_last;
}

/* ---- Entry ---- */
typedef struct {
    uint8_t field_idle;              /* E4 1, E6 0F, D0 0, no other move or transition */
    uint8_t from_source;             /* the glue's source-map rule holds */
    uint8_t party_level;
    uint8_t keeper_open;
    uint8_t people;                  /* participants on the map (ManaPlay) */
    uint8_t people_needed;
} SomModeEntry;
enum {SOM_MODE_OK=0,SOM_MODE_REFUSE_BUSY,SOM_MODE_REFUSE_NOT_IDLE,SOM_MODE_REFUSE_SOURCE,SOM_MODE_REFUSE_LEVEL,
      SOM_MODE_REFUSE_KEEPER,SOM_MODE_REFUSE_PEOPLE,SOM_MODE_REFUSE_MODE};
static const char *const som_mode_refusal_names[]={"ok","another mode is running","not in field control",
    "not from this map","party level too low","the keeper has not opened it","too few people","no such mode"};
static inline int som_mode_can_enter(const SomModeState *s,unsigned mode,const SomModeEntry *e){
    if(mode==SOM_MODE_NONE||mode>=SOM_MODE_COUNT)return SOM_MODE_REFUSE_MODE;
    if(som_mode_busy(s))return SOM_MODE_REFUSE_BUSY;
    const SomModePolicy *p=som_mode_policy(mode);
    if((p->enter_needs&SOM_ENTER_FIELD_IDLE)&&!e->field_idle)return SOM_MODE_REFUSE_NOT_IDLE;
    if((p->enter_needs&SOM_ENTER_SOURCE_MAP)&&!e->from_source)return SOM_MODE_REFUSE_SOURCE;
    if((p->enter_needs&SOM_ENTER_MIN_LEVEL)&&e->party_level<p->min_level)return SOM_MODE_REFUSE_LEVEL;
    if((p->enter_needs&SOM_ENTER_KEEPER)&&!e->keeper_open)return SOM_MODE_REFUSE_KEEPER;
    if((p->enter_needs&SOM_ENTER_PEOPLE)&&e->people<e->people_needed)return SOM_MODE_REFUSE_PEOPLE;
    return SOM_MODE_OK;
}

/* ---- Snapshot ---- */
static inline void som_mode_capture(SomModeSnapshot *snap,const uint8_t *ram){
    for(unsigned who=0;who<SOM_MODE_PARTY;who++){
        const uint8_t *o=ram+SOM_MODE_ACTOR+0x200u*who;
        SomModeMember *m=&snap->member[who];
        m->present=som_mode_u16(o+0x184)!=0;
        m->hp=(uint16_t)som_mode_u16(o+0x182);m->mp=o[0x186];
        m->x=(uint16_t)som_mode_u16(o+2);m->y=(uint16_t)som_mode_u16(o+4);
    }
    memcpy(snap->ring,ram+SOM_MODE_RING,SOM_MODE_RING_SLOTS);
    snap->origin_map=(uint16_t)(som_mode_u16(ram+0xDC)&0x1FFu);
    snap->rope=(uint16_t)som_mode_u16(ram+0x108);
}
/* Start a mode (the glue has started the way in). In-place modes are
 * active at once. `back`: the transition back, SOM_MODE_NO_TRANSITION if none.
 * `ai`: SOM_MODE_AI_BYTES of AI settings, or NULL. */
static inline void som_mode_begin(SomModeState *s,unsigned mode,const uint8_t *ram,unsigned back,
                                  const uint8_t *ai,uint32_t frame){
    const uint32_t entries=s->entries;
    som_mode_reset(s);
    s->mode=(uint8_t)mode;s->entries=entries+1u;s->since=frame;
    som_mode_capture(&s->snap,ram);
    s->snap.back=(uint16_t)(back<0x400u?back:SOM_MODE_NO_TRANSITION);
    if(ai)memcpy(s->snap.ai,ai,SOM_MODE_AI_BYTES);
    s->map=s->snap.origin_map;
    s->phase=som_mode_policy(mode)->map_first?SOM_MODE_ENTERING:SOM_MODE_ACTIVE;
}
/* The transition that takes the party out: back the way it came, else home. */
static inline unsigned som_mode_way_out(const SomModeState *s){
    return s->snap.back!=SOM_MODE_NO_TRANSITION?s->snap.back:som_mode_policy(s->mode)->home_transition;
}

/* ---- Exit ---- */
/* Begin the end. Returns the SOM_ACT_* the glue must carry out (the WRAM
 * ones through som_mode_apply). A normal end from a mode the party already
 * walked out of, or a failed entry, needs no way out. */
static inline unsigned som_mode_end(SomModeState *s,unsigned why,uint32_t frame){
    if(s->phase==SOM_MODE_IDLE||s->phase==SOM_MODE_EXITING)return 0;
    const SomModePolicy *p=som_mode_policy(s->mode);
    unsigned act=0;
    const unsigned vitals=why==SOM_MODE_END_DEFEAT?p->defeat_vitals:p->exit_vitals;
    if(p->inventory==SOM_INV_RESTORED&&why!=SOM_MODE_END_FAILED)act|=SOM_ACT_RING_RESTORE;
    if(p->inventory==SOM_INV_TEMPORARY&&why==SOM_MODE_END_DEFEAT)act|=SOM_ACT_RING_DROP_GAINS;
    if(vitals==SOM_VITALS_ENTRY)act|=SOM_ACT_VITALS_ENTRY|SOM_ACT_STAND_UP;
    else if(vitals==SOM_VITALS_STAND_UP)act|=SOM_ACT_STAND_UP;
    if(p->ai==SOM_AI_RESTORE)act|=SOM_ACT_AI_RESTORE;
    if(p->cleanup)act|=SOM_ACT_CLEAN;
    if(why==SOM_MODE_END_DEFEAT){
        if(p->defeat==SOM_DEFEAT_CARRY_OUT)act|=SOM_ACT_GO_BACK;
        else if(p->defeat==SOM_DEFEAT_SEND_HOME)act|=SOM_ACT_GO_HOME;
    }else if(why==SOM_MODE_END_NORMAL&&(p->exit_by&SOM_EXIT_GATE))act|=SOM_ACT_GO_BACK;
    s->ended=(uint8_t)why;s->since=frame;
    s->phase=p->map_first&&(act&(SOM_ACT_GO_BACK|SOM_ACT_GO_HOME))?SOM_MODE_EXITING:SOM_MODE_IDLE;
    return act;
}
/* Each item cut back to its count at entry: gains lost, what was used stays
 * used; emptied slots close up as the game's ring does. Returns how many
 * items were taken. */
static inline unsigned som_mode_ring_drop_gains(uint8_t *ring,const uint8_t *entry){
    unsigned had[16]={0},lost=0,n=0;
    uint8_t out[SOM_MODE_RING_SLOTS];
    for(unsigned i=0;i<SOM_MODE_RING_SLOTS;i++)
        if(entry[i]!=0xFFu)had[entry[i]&15u]+=(entry[i]>>4)/2u;
    memset(out,0xFF,sizeof(out));
    for(unsigned i=0;i<SOM_MODE_RING_SLOTS;i++){
        if(ring[i]==0xFFu)continue;
        const unsigned id=ring[i]&15u,code=ring[i]>>4;
        if(code&1u){out[n++]=ring[i];continue;}      /* not a count we know: left alone */
        unsigned count=code/2u;
        const unsigned keep=count<had[id]?count:had[id];
        lost+=count-keep;had[id]-=keep;
        if(keep)out[n++]=(uint8_t)((keep*2u)<<4|id);
    }
    memcpy(ring,out,sizeof(out));
    return lost;
}
/* The WRAM parts of an end. Stand up: HP 1 for a member at 0 (the glue's
 * carry-out script does the game's own recovery); entry vitals: HP and MP as
 * at entry, capped by the maxima now. */
static inline unsigned som_mode_apply(const SomModeState *s,unsigned act,uint8_t *ram){
    unsigned lost=0;
    uint8_t *ring=ram+SOM_MODE_RING;
    if(act&SOM_ACT_RING_RESTORE)memcpy(ring,s->snap.ring,SOM_MODE_RING_SLOTS);
    else if(act&SOM_ACT_RING_DROP_GAINS)lost=som_mode_ring_drop_gains(ring,s->snap.ring);
    for(unsigned who=0;who<SOM_MODE_PARTY;who++){
        uint8_t *o=ram+SOM_MODE_ACTOR+0x200u*who;
        const unsigned max=som_mode_u16(o+0x184);
        if(!max)continue;
        unsigned hp=som_mode_u16(o+0x182);
        if((act&SOM_ACT_STAND_UP)&&!hp)hp=1u;
        if((act&SOM_ACT_VITALS_ENTRY)&&s->snap.member[who].present){
            hp=s->snap.member[who].hp?s->snap.member[who].hp:1u;
            o[0x186]=s->snap.member[who].mp<o[0x187]?s->snap.member[who].mp:o[0x187];
        }
        if(hp>max)hp=max;
        o[0x182]=(uint8_t)hp;o[0x183]=(uint8_t)(hp>>8);
    }
    return lost;
}

/* ---- The frame ---- */
enum {SOM_MODE_EV_NONE=0,SOM_MODE_EV_ARRIVED,SOM_MODE_EV_LEFT,SOM_MODE_EV_FINISHED,SOM_MODE_EV_FAILED};
/* Call in field play (the map settled). Entering -> active on the mode's
 * maps; entering too long -> idle (failed); active off the maps (walked
 * out) -> idle, a normal end; exiting off the maps -> idle. In-place modes
 * with SOM_EXIT_MAP_CHANGE end when the map changes. */
static inline int som_mode_tick(SomModeState *s,unsigned map,uint32_t frame){
    if(s->phase==SOM_MODE_IDLE)return SOM_MODE_EV_NONE;
    const SomModePolicy *p=som_mode_policy(s->mode);
    const int inside=som_mode_in_area(s,map);
    if(s->phase==SOM_MODE_ENTERING){
        if(inside){s->phase=SOM_MODE_ACTIVE;s->since=frame;return SOM_MODE_EV_ARRIVED;}
        if(p->enter_frames&&frame-s->since>p->enter_frames){
            s->phase=SOM_MODE_IDLE;s->ended=SOM_MODE_END_FAILED;s->since=frame;return SOM_MODE_EV_FAILED;
        }
        return SOM_MODE_EV_NONE;
    }
    if(inside)return SOM_MODE_EV_NONE;
    if(s->phase==SOM_MODE_ACTIVE){
        if(!p->map_first&&!(p->exit_by&SOM_EXIT_MAP_CHANGE))return SOM_MODE_EV_NONE;
        s->phase=SOM_MODE_IDLE;s->ended=p->map_first?SOM_MODE_END_NORMAL:SOM_MODE_END_ABANDON;s->since=frame;
        return SOM_MODE_EV_LEFT;
    }
    s->phase=SOM_MODE_IDLE;s->since=frame;           /* exiting, now outside */
    return SOM_MODE_EV_FINISHED;
}

/* ---- Save states ---- */
#define SOM_MODE_STATE_MAGIC "SOMMODE1"
enum {SOM_MODE_STATE_SIZE=128};
static inline uint32_t som_mode_fnv(const uint8_t *p,unsigned n){
    uint32_t h=2166136261u;
    for(unsigned i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}
static inline void som_mode_put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline void som_mode_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint32_t som_mode_get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
/* Layout version 1, little-endian:
 *   0 magic, 8 version, 12 mode, 13 phase, 14 ended, 16 extra[8],
 *   24 map, 26 origin, 28 back, 30 rope, 32 entries, 36 since,
 *   40 members (3 x 8: present, mp, hp, x, y, pad), 64 ring[11],
 *   76 ai[16], 124 FNV-1a of 0-123. */
static inline void som_mode_pack(const SomModeState *s,uint8_t *out){
    memset(out,0,SOM_MODE_STATE_SIZE);
    memcpy(out,SOM_MODE_STATE_MAGIC,8);
    som_mode_put32(out+8,1u);
    out[12]=s->mode;out[13]=s->phase;out[14]=s->ended;
    memcpy(out+16,s->extra,8);
    som_mode_put16(out+24,s->map);som_mode_put16(out+26,s->snap.origin_map);
    som_mode_put16(out+28,s->snap.back);som_mode_put16(out+30,s->snap.rope);
    som_mode_put32(out+32,s->entries);som_mode_put32(out+36,s->since);
    for(unsigned who=0;who<SOM_MODE_PARTY;who++){
        uint8_t *m=out+40+8u*who;const SomModeMember *e=&s->snap.member[who];
        m[0]=e->present;m[1]=e->mp;som_mode_put16(m+2,e->hp);som_mode_put16(m+4,e->x);som_mode_put16(m+6,e->y);
    }
    memcpy(out+64,s->snap.ring,SOM_MODE_RING_SLOTS);
    memcpy(out+76,s->snap.ai,SOM_MODE_AI_BYTES);
    som_mode_put32(out+SOM_MODE_STATE_SIZE-4,som_mode_fnv(out,SOM_MODE_STATE_SIZE-4));
}
static inline int som_mode_record_is(const uint8_t *in){
    return !memcmp(in,SOM_MODE_STATE_MAGIC,8)&&som_mode_get32(in+8)==1u&&
           som_mode_get32(in+SOM_MODE_STATE_SIZE-4)==som_mode_fnv(in,SOM_MODE_STATE_SIZE-4)&&
           in[12]<SOM_MODE_COUNT&&in[13]<SOM_MODE_PHASES;
}
static inline int som_mode_unpack(SomModeState *s,const uint8_t *in){
    if(!som_mode_record_is(in))return 0;
    som_mode_reset(s);
    s->mode=in[12];s->phase=in[13];s->ended=in[14];
    memcpy(s->extra,in+16,8);
    s->map=(uint16_t)som_mode_u16(in+24);s->snap.origin_map=(uint16_t)som_mode_u16(in+26);
    s->snap.back=(uint16_t)som_mode_u16(in+28);s->snap.rope=(uint16_t)som_mode_u16(in+30);
    s->entries=som_mode_get32(in+32);s->since=som_mode_get32(in+36);
    for(unsigned who=0;who<SOM_MODE_PARTY;who++){
        const uint8_t *m=in+40+8u*who;SomModeMember *e=&s->snap.member[who];
        e->present=m[0];e->mp=m[1];e->hp=(uint16_t)som_mode_u16(m+2);e->x=(uint16_t)som_mode_u16(m+4);e->y=(uint16_t)som_mode_u16(m+6);
    }
    memcpy(s->snap.ring,in+64,SOM_MODE_RING_SLOTS);
    memcpy(s->snap.ai,in+76,SOM_MODE_AI_BYTES);
    if(s->mode==SOM_MODE_NONE)s->phase=SOM_MODE_IDLE;
    return 1;
}
/* A state was loaded. `record`: the state's mode record, or NULL (an older
 * state, or none written). `standing_in`: the mode whose maps the loaded
 * WRAM stands in, as the glue sees it (arena: map 361 with the arena's keep
 * flag; region: maps 500-502), SOM_MODE_NONE outside every mode. `frame`:
 * the frame now (phase clocks restart). Returns SOM_LOAD_* for what was
 * done, and `*was` gets the mode that ran before the load (for its glue). */
static inline int som_mode_on_load(SomModeState *s,const uint8_t *record,unsigned standing_in,const uint8_t *ram,
                                   uint32_t frame,unsigned *was){
    const uint32_t entries=s->entries;
    if(was)*was=som_mode_busy(s)?s->mode:SOM_MODE_NONE;
    SomModeState got;
    const int have=record&&som_mode_unpack(&got,record);
    if(have&&som_mode_busy(&got)&&som_mode_policy(got.mode)->load_with==SOM_LOAD_ABANDON)
        som_mode_reset(&got);                         /* a session not in states (ManaPlay): over */
    if(have&&(standing_in==SOM_MODE_NONE||(som_mode_busy(&got)&&got.mode==standing_in))){
        const int abandoned=record[13]!=SOM_MODE_IDLE&&!som_mode_busy(&got);
        *s=got;s->since=frame;
        if(s->entries<entries)s->entries=entries;
        return abandoned?SOM_LOAD_ABANDON:SOM_LOAD_RESUME;
    }
    if(standing_in==SOM_MODE_NONE){
        som_mode_reset(s);s->entries=entries;
        return was&&*was&&som_mode_policy(*was)->load_with==SOM_LOAD_ABANDON?SOM_LOAD_ABANDON:SOM_LOAD_RESUME;
    }
    /* inside a mode without a record for it */
    const SomModePolicy *p=som_mode_policy(standing_in);
    som_mode_reset(s);s->entries=entries;
    if(p->load_without==SOM_LOAD_ADOPT){
        s->mode=(uint8_t)standing_in;s->phase=SOM_MODE_ACTIVE;s->since=frame;
        som_mode_capture(&s->snap,ram);
        s->snap.back=SOM_MODE_NO_TRANSITION;s->snap.origin_map=p->home_map;
        s->map=s->snap.origin_map;
        return SOM_LOAD_ADOPT;
    }
    if(p->load_without==SOM_LOAD_SEND_HOME){
        s->mode=(uint8_t)standing_in;s->phase=SOM_MODE_EXITING;s->ended=SOM_MODE_END_ABANDON;s->since=frame;
        s->snap.back=SOM_MODE_NO_TRANSITION;
        return SOM_LOAD_SEND_HOME;
    }
    return SOM_LOAD_ABANDON;
}
#endif
