/* Generals: persistent named elite monsters (EXPERIMENTAL, opt-in).
 *
 * Phase D of docs/SOM-ULTIMATE-AUDIT.md. A general is one monster species
 * on one home map with a rank and a memory kept in a small versioned text
 * file. Each visit to the home map, the first live monster of the species
 * becomes the general:
 *   - name label over it, palette tinted (gold, crimson from rank 3) in its
 *     own monster palette shadow 7E:DFA0 + slot * 0x20 (as the familiar);
 *   - HP and max HP (+0x182/+0x184) = its own max * (1 + rank);
 *   - bite cooldown +0x1ED (Rabite: set to 99 after each bite and counted
 *     down per frame, som-decomp rabite.md 5.3) held at most
 *     99 - 12 * rank, so it bites more often as it rises.
 * Memory: damage taken per hero weapon type (HP drops while the boy holds
 * that weapon, ram 7E:E1E4 & 7; an approximation, the girl, sprite or magic
 * may have dealt it), encounters, defeats, wins (the boy's HP reached 0
 * while it lived) and escapes (the hero left the map). Killing it or losing
 * to it raises its rank (max SOM_GEN_MAX_RANK): it comes back stronger.
 * Adaptation: the weapon that hurt it most when it last fell is its
 * nemesis; while the boy holds it and its bite is recharging, it backs
 * away from him (1 px per frame, only onto open ground), so it lunges from
 * range instead of trading blows.
 * Pure functions on WRAM and text; no I/O. */
#ifndef FLXTR_SOM_GENERAL_H
#define FLXTR_SOM_GENERAL_H

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "som_bunshin.h"
#include "som_class_palette.h"
#include "som_ecology.h"

#define SOM_GEN_MAX 64u
#define SOM_GEN_MAX_RANK 5u
#define SOM_GEN_MONSTER_BASE 0xE600u
#define SOM_GEN_OBJECT 0x200u
#define SOM_GEN_PALETTE 0xDFA0u
#define SOM_GEN_KEEP_AWAY 40          /* px (Manhattan) it keeps from a nemesis weapon */
#define SOM_GEN_RETINT_FRAMES 60ul
#define SOM_GEN_FILE_TAG "SOMGENERALS 5"
#define SOM_GEN_FILE_TAG_V4 "SOMGENERALS 4"
#define SOM_GEN_FILE_TAG_V3 "SOMGENERALS 3"
#define SOM_GEN_FILE_TAG_V2 "SOMGENERALS 2"
#define SOM_GEN_FILE_TAG_V1 "SOMGENERALS 1"
#define SOM_GEN_HEROES 3u
#define SOM_GEN_HABITS 8u                  /* = SOM_HABITS of som_enemy_tactics.h */

typedef struct {
    char name[24];
    unsigned species, home_map, rank;
    unsigned encounters, defeats, wins, escapes;
    unsigned damage[8];               /* lifetime damage taken per weapon type */
    int nemesis;                      /* weapon type, -1 = none yet */
    uint8_t habit[SOM_GEN_HEROES][SOM_GEN_HABITS];  /* habits seen per hero (v2) */
    /* v3: identity of an encounter general (Wild Kingdom). id 0 = a legacy
     * general (the Rabbite Elite): defeats raise its rank and it returns.
     * An encounter general (id != 0) that is killed stays dead; its camp
     * names a successor (gen + 1, another name) once enough world time has
     * passed (v4, below; v3 counted visits, which re-entry could farm). */
    uint32_t id;
    unsigned faction,gclass,status,gen,visits_dead;   /* visits_dead: v3 only, read and ignored */
    char title[32];
    /* v4: world time (frames of the world clock, som_gen_died) of a dead
     * encounter general: when it fell, when its camp has recovered (counts
     * its lost supplies and starts recruiting), when recruiting is done, and
     * when the successor takes the camp. `recovered`: the recovery is done
     * (recruit_at and successor_at are then final). */
    uint32_t died_at,recover_at,recruit_at,successor_at;
    unsigned recovered,lost;
    /* v5: what it remembers of the party in words (src/som_parley.h). */
    uint8_t met,truces,spared,broken;  /* talked; peace made; its life given; truces the party broke */
    int8_t relation;                   /* -4 .. 4 */
    uint8_t last;                      /* the last outcome (SOM_PAR_*) */
    uint8_t by,slain_with;             /* hero who hurt it most (3 none); weapon that felled its predecessor (8 none) */
    uint32_t talked_at;                /* world time */
} SomGeneral;
enum {SOM_GEN_ALIVE=0,SOM_GEN_DEAD=1};
/* An arena stand-in for a camp's general (the arena_camp test command):
 * home map = the arena (no camp is ever placed there), id = the encounter id
 * XOR SOM_GEN_ARENA_KEY (never a real camp's: those ids already use every
 * bit). Never written to any file or save. */
#define SOM_GEN_ARENA_MAP 361u
#define SOM_GEN_ARENA_KEY 0x00A12E7Au
/* A fighter of the Grand Arena (som_grand_arena.h): the generated ground is
 * its home map, the low byte of its id the fighter. Never written either. */
#define SOM_GEN_LISTS_MAP 503u
#define SOM_GEN_LISTS_ID 0x5A6A0000u
static inline int som_gen_arena(const SomGeneral *g){return g->id&&(g->home_map==SOM_GEN_ARENA_MAP||g->home_map==SOM_GEN_LISTS_MAP);}
/* World time of succession, in frames of the world clock (60 a second of
 * field play; the clock is saved with the save and with every save state,
 * so neither re-entering a map nor loading a state makes time pass). */
#define SOM_GEN_MINUTE 3600u
#define SOM_GEN_RECOVER (10u*SOM_GEN_MINUTE)          /* death -> the camp takes stock */
#define SOM_GEN_RECRUIT (5u*SOM_GEN_MINUTE)           /* recovery -> recruits gathered, with all supplies */
#define SOM_GEN_RECRUIT_PER_LOST (5u*SOM_GEN_MINUTE)  /* + per camp supply lost (broken, taken) */
#define SOM_GEN_RECRUIT_LOST_MAX 4u                   /* counted up to this many */
#define SOM_GEN_SUCCESSOR_GAP (5u*SOM_GEN_MINUTE)     /* recruits -> the successor takes the camp */

typedef struct {
    int slot;                         /* monster slot 0-2, -1 = not on the field */
    unsigned map;
    unsigned prev_hp;
    unsigned damage[8];               /* this encounter, by the boy's weapon */
    unsigned unknown_damage;          /* this encounter, source not verifiable */
    int fed;                          /* the caller credits damage from attributed hits
                                       * (shared combat events): no HP-drop guess here */
    int done;                         /* fell or won this visit: no new election */
    int hero_was_down;
    int backing;                      /* currently backing away (for the log) */
    int away;                         /* raiding another map: its palette is carried */
    unsigned max_hp;                  /* its boosted max HP, kept if the game resets it */
    unsigned long elected_at;
    unsigned long last_tint;
    uint8_t tinted[32];
} SomGeneralLive;

enum { SOM_GEN_NONE = 0, SOM_GEN_ELECTED, SOM_GEN_DEFEATED, SOM_GEN_WON, SOM_GEN_ESCAPED,
       SOM_GEN_BACKING, SOM_GEN_STANDING, SOM_GEN_VANISHED };


static inline unsigned som_gen_u16(const uint8_t *p){return (unsigned)(p[0]|p[1]<<8);}
static inline void som_gen_put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline uint8_t *som_gen_object(uint8_t *ram,int slot){
    return ram+SOM_GEN_MONSTER_BASE+(unsigned)slot*SOM_GEN_OBJECT;
}
static inline int som_gen_alive(const uint8_t *o){
    return o[0]==1u&&o[0x180]<0x80u&&!(som_gen_u16(o+0x190)&0x8000u);
}
/* A monster that was killed: its slot shows the dying marker +0x180 = 0xF9
 * or the chest 0xEA (live 2026-11-14), or status bit 0x8000. Anything else
 * (slot cleared, another object written over it) is not a defeat. */
static inline int som_gen_killed(const uint8_t *o,unsigned last_hp){
    if(last_hp==0u)return 1;
    return o[0]==1u&&(o[0x180]==0xF9u||o[0x180]==0xEAu||(som_gen_u16(o+0x190)&0x8000u));
}
static inline unsigned som_gen_map(const uint8_t *ram){return som_gen_u16(ram+0xDC)&0x1FFu;}
static inline int som_gen_field(const uint8_t *ram){
    return ram[0xE000]==1u&&ram[0x00E4]==1u&&ram[0x00E6]==0x0Fu;
}
static inline unsigned som_gen_cooldown_cap(unsigned rank){
    const int cap=99-12*(int)rank;
    return (unsigned)(cap<40?40:cap);
}
static inline unsigned som_gen_tint_profile(unsigned rank){
    return rank>=3u?SOM_PAL_DARK_CRIMSON:SOM_PAL_DIVINE_GOLD;
}

/* The built-in roster when no file exists yet. */
static inline unsigned som_gen_defaults(SomGeneral *g){
    memset(g,0,sizeof(*g));
    snprintf(g->name,sizeof(g->name),"RABBITE ELITE");
    g->species=0x00;g->home_map=130;g->rank=1;g->nemesis=-1;g->by=3;g->slain_with=8;   /* Rabites west of Potos */
    return 1;
}

/* Encounter generals (Wild Kingdom, src/som_ecology.h). */
static inline void som_gen_upper(char *s){for(;*s;s++)if(*s>='a'&&*s<='z')*s=(char)(*s-32);}
static inline void som_gen_name_generation(SomGeneral *g,const SomEcoEncounter *e,uint32_t seed){
    som_eco_general_name(e->faction,e->id,g->gen,seed,g->name,sizeof(g->name),g->title,sizeof(g->title));
    som_gen_upper(g->name);som_gen_upper(g->title);
}
/* The roster index of encounter `e`'s general, created (generation 0) when
 * missing; -1 when the roster is full. */
static inline int som_gen_for_encounter(SomGeneral *g,unsigned *count,unsigned max,const SomEcoEncounter *e,
                                        uint32_t seed){
    for(unsigned i=0;i<*count;i++)if(g[i].id==e->id)return (int)i;
    if(*count>=max)return -1;
    SomGeneral *n=&g[*count];memset(n,0,sizeof(*n));
    n->id=e->id;n->species=som_eco_general_species(e);n->home_map=e->map;n->rank=1;n->nemesis=-1;
    n->faction=e->faction;n->gclass=e->gclass;n->status=SOM_GEN_ALIVE;n->by=3;n->slain_with=8;
    som_gen_name_generation(n,e,seed);
    return (int)(*count)++;
}
/* An encounter general fell at world time `now`: dead in this timeline,
 * with its camp's provisional deadlines (recovery fixes the last two). */
static inline void som_gen_died(SomGeneral *g,uint32_t now){
    g->status=SOM_GEN_DEAD;g->visits_dead=0;
    g->died_at=now;g->recover_at=now+SOM_GEN_RECOVER;
    g->recruit_at=g->recover_at+SOM_GEN_RECRUIT;g->successor_at=g->recruit_at+SOM_GEN_SUCCESSOR_GAP;
    g->recovered=0;g->lost=0;
}
/* A dead general from before world time (a v3 file or save): its deadlines
 * start now, so an old save gives no instant successor. */
static inline void som_gen_migrate(SomGeneral *g,uint32_t now){
    if(g->id&&g->status==SOM_GEN_DEAD&&!g->died_at&&!g->recover_at)som_gen_died(g,now);
}
enum {SOM_GEN_TIME_NONE=0,SOM_GEN_TIME_RECOVERED=1,SOM_GEN_TIME_SUCCESSOR=2};
/* The camp of dead general g at world time `now`, analytically (its map
 * need not be loaded: nothing of an unloaded camp changes while it is not
 * loaded, so how many supplies it lost is known when it is next entered).
 * `lost`: the camp's supplies broken or taken (used only when the recovery
 * is reached here). Returns a mask of SOM_GEN_TIME_*: the recovery reached
 * (recruit_at, successor_at fixed: each lost supply delays the recruits),
 * and a successor made (a new generation with another name, rank 1, no
 * memory of the party; the dead general's identity is not reused). */
static inline unsigned som_gen_advance(SomGeneral *g,const SomEcoEncounter *e,uint32_t now,unsigned lost,uint32_t seed){
    if(!g->id||g->status!=SOM_GEN_DEAD)return SOM_GEN_TIME_NONE;
    unsigned what=SOM_GEN_TIME_NONE;
    if(!g->recovered&&now>=g->recover_at){
        if(lost>SOM_GEN_RECRUIT_LOST_MAX)lost=SOM_GEN_RECRUIT_LOST_MAX;
        g->recovered=1;g->lost=lost;
        g->recruit_at=g->recover_at+SOM_GEN_RECRUIT+lost*SOM_GEN_RECRUIT_PER_LOST;
        g->successor_at=g->recruit_at+SOM_GEN_SUCCESSOR_GAP;
        what|=SOM_GEN_TIME_RECOVERED;
    }
    if(!g->recovered||now<g->successor_at)return what;
    const uint32_t id=g->id;const unsigned gen=g->gen+1u;
    const unsigned species=g->species,map=g->home_map,faction=g->faction,gclass=g->gclass;
    const unsigned with=g->nemesis>=0?(unsigned)g->nemesis:8u;
    memset(g,0,sizeof(*g));
    g->id=id;g->gen=gen;g->species=species;g->home_map=map;g->faction=faction;g->gclass=gclass;
    g->rank=1;g->nemesis=-1;g->status=SOM_GEN_ALIVE;g->by=3;g->slain_with=(uint8_t)with;
    som_gen_name_generation(g,e,seed);
    return what|SOM_GEN_TIME_SUCCESSOR;
}

/* Text: the tag line, then one general per line:
 * species map rank encounters defeats wins escapes d0..d7 nemesis
 *   h<24 hex bytes: 3 heroes x 8 habits>                          (v2)
 *   e<id hex>.<faction>.<class>.<status>.<gen>.<visits>              (v3)
 *   t<died>.<recover>.<recruit>.<successor>.<recovered>.<lost> (hex) (v4)
 *   p<met>.<truces>.<spared>.<broken>.<relation>.<last>.<by>.<with>.<talked hex> (v5)
 *   name|title
 * Version 4 on has a second line "C <world clock>" (som_gen_parse_clock).
 * Version 1-4 files still load (no habits / no identity: legacy; no world
 * time: a dead general's deadlines start when it is read, som_gen_migrate). */
static inline size_t som_gen_format_clock(const SomGeneral *g,unsigned count,uint32_t clock,char *out,size_t size){
    size_t n=(size_t)snprintf(out,size,"%s\nC %lu\n",SOM_GEN_FILE_TAG,(unsigned long)clock);
    for(unsigned i=0;i<count&&n<size;i++){
        const SomGeneral *e=&g[i];
        char habits[2u*SOM_GEN_HEROES*SOM_GEN_HABITS+1u];
        for(unsigned k=0;k<SOM_GEN_HEROES*SOM_GEN_HABITS;k++)
            snprintf(habits+2u*k,3,"%02X",e->habit[k/SOM_GEN_HABITS][k%SOM_GEN_HABITS]);
        n+=(size_t)snprintf(out+n,size-n,"%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %d h%s e%08X.%u.%u.%u.%u.%u"
            " t%lX.%lX.%lX.%lX.%u.%u p%u.%u.%u.%u.%d.%u.%u.%u.%lX %s|%s\n",
            e->species,e->home_map,e->rank,e->encounters,e->defeats,e->wins,e->escapes,
            e->damage[0],e->damage[1],e->damage[2],e->damage[3],e->damage[4],e->damage[5],
            e->damage[6],e->damage[7],e->nemesis,habits,(unsigned)e->id,e->faction,e->gclass,e->status,
            e->gen,e->visits_dead,(unsigned long)e->died_at,(unsigned long)e->recover_at,
            (unsigned long)e->recruit_at,(unsigned long)e->successor_at,e->recovered,e->lost,
            e->met,e->truces,e->spared,e->broken,e->relation,e->last,e->by,e->slain_with,(unsigned long)e->talked_at,e->name,e->title);
    }
    return n<size?n:size;
}
static inline size_t som_gen_format(const SomGeneral *g,unsigned count,char *out,size_t size){
    return som_gen_format_clock(g,count,0u,out,size);
}
/* The world clock of a v4 text; 0 (and *found 0) when it has none. */
static inline uint32_t som_gen_parse_clock(const char *text,int *found){
    unsigned long c=0;const char *l=text?strchr(text,'\n'):NULL;
    const int ok=l&&(!strncmp(text,SOM_GEN_FILE_TAG "\n",sizeof(SOM_GEN_FILE_TAG))||
                     !strncmp(text,SOM_GEN_FILE_TAG_V4 "\n",sizeof(SOM_GEN_FILE_TAG_V4)))&&sscanf(l+1,"C %lu",&c)==1;
    if(found)*found=ok;
    return ok?(uint32_t)c:0u;
}
/* Number of generals read (0 on a bad tag or no valid line). */
static inline unsigned som_gen_parse(const char *text,SomGeneral *g,unsigned max){
    if(!text)return 0;
    const int v5=strncmp(text,SOM_GEN_FILE_TAG "\n",sizeof(SOM_GEN_FILE_TAG))==0;
    const int v4=v5||strncmp(text,SOM_GEN_FILE_TAG_V4 "\n",sizeof(SOM_GEN_FILE_TAG_V4))==0;
    const int v3=v4||strncmp(text,SOM_GEN_FILE_TAG_V3 "\n",sizeof(SOM_GEN_FILE_TAG_V3))==0;
    const int v2=v3||strncmp(text,SOM_GEN_FILE_TAG_V2 "\n",sizeof(SOM_GEN_FILE_TAG_V2))==0;
    if(!v2&&strncmp(text,SOM_GEN_FILE_TAG_V1 "\n",sizeof(SOM_GEN_FILE_TAG_V1))!=0)return 0;
    const char *line=strchr(text,'\n');
    unsigned count=0;
    while(line&&*++line&&count<max){
        SomGeneral e;memset(&e,0,sizeof(e));e.by=3;e.slain_with=8;
        int used=0;
        if(sscanf(line,"%u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %d %n",&e.species,&e.home_map,
                  &e.rank,&e.encounters,&e.defeats,&e.wins,&e.escapes,&e.damage[0],&e.damage[1],
                  &e.damage[2],&e.damage[3],&e.damage[4],&e.damage[5],&e.damage[6],&e.damage[7],
                  &e.nemesis,&used)==16&&used>0){
            const char *p=line+used;
            int hex=v2&&*p=='h';
            for(unsigned d=1;hex&&d<=2u*SOM_GEN_HEROES*SOM_GEN_HABITS;d++){
                const char c=p[d];
                hex=(c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f');
            }
            if(hex&&p[1u+2u*SOM_GEN_HEROES*SOM_GEN_HABITS]==' '){
                p++;
                for(unsigned k=0;k<SOM_GEN_HEROES*SOM_GEN_HABITS;k++,p+=2){
                    unsigned v=0;
                    for(unsigned d=0;d<2u;d++){
                        const char c=p[d];
                        v=v*16u+(unsigned)(c<='9'?c-'0':(c|0x20)-'a'+10);
                    }
                    e.habit[k/SOM_GEN_HABITS][k%SOM_GEN_HABITS]=(uint8_t)v;
                }
                while(*p==' ')p++;
            }
            if(v3&&*p=='e'){
                unsigned id=0,f=0,c=0,st=0,gen=0,vis=0;int got=0;
                if(sscanf(p,"e%8X.%u.%u.%u.%u.%u %n",&id,&f,&c,&st,&gen,&vis,&got)==6&&got>0&&
                   f<SOM_FAC_COUNT&&c<SOM_GCLASS_COUNT&&st<=SOM_GEN_DEAD){
                    e.id=id;e.faction=f;e.gclass=c;e.status=st;e.gen=gen;e.visits_dead=vis;p+=got;
                }
            }
            if(v4&&*p=='t'){
                unsigned long d=0,r=0,q=0,sc=0;unsigned rc=0,lo=0;int got=0;
                if(sscanf(p,"t%lX.%lX.%lX.%lX.%u.%u %n",&d,&r,&q,&sc,&rc,&lo,&got)==6&&got>0&&rc<=1u){
                    e.died_at=(uint32_t)d;e.recover_at=(uint32_t)r;e.recruit_at=(uint32_t)q;e.successor_at=(uint32_t)sc;
                    e.recovered=rc;e.lost=lo;p+=got;
                }
            }
            if(v5&&*p=='p'){
                unsigned m=0,tr=0,sp=0,br=0,la=0,by=0,wi=0;int re=0,got=0;unsigned long ta=0;
                if(sscanf(p,"p%u.%u.%u.%u.%d.%u.%u.%u.%lX %n",&m,&tr,&sp,&br,&re,&la,&by,&wi,&ta,&got)==9&&got>0&&
                   m<=1u&&tr<256u&&sp<256u&&br<256u&&re>=-4&&re<=4&&la<8u&&by<=3u&&wi<=8u){
                    e.met=(uint8_t)m;e.truces=(uint8_t)tr;e.spared=(uint8_t)sp;e.broken=(uint8_t)br;e.relation=(int8_t)re;
                    e.last=(uint8_t)la;e.by=(uint8_t)by;e.slain_with=(uint8_t)wi;e.talked_at=(uint32_t)ta;p+=got;
                }
            }
            size_t k=0;
            for(;*p&&*p!='\n'&&*p!='|'&&k+1<sizeof(e.name);p++)e.name[k++]=*p;
            e.name[k]=0;
            if(*p=='|'){
                size_t t=0;
                for(p++;*p&&*p!='\n'&&t+1<sizeof(e.title);p++)e.title[t++]=*p;
                e.title[t]=0;
            }
            if(e.species<0x80u&&e.home_map<0x200u&&e.rank>=1u&&e.rank<=SOM_GEN_MAX_RANK&&
               e.nemesis>=-1&&e.nemesis<8&&k)g[count++]=e;
        }
        line=strchr(line,'\n');
    }
    return count;
}

static inline void som_gen_reset_live(SomGeneralLive *l){
    memset(l,0,sizeof(*l));l->slot=-1;
}
static inline int som_gen_heaviest(const unsigned damage[8]){
    int best=-1;unsigned most=0;
    for(int w=0;w<8;w++)if(damage[w]>most){most=damage[w];best=w;}
    return best;
}

#define SOM_GEN_SOURCE_UNKNOWN 8u
/* Only the boy is up and fighting (the girl and the sprite absent or down). */
static inline int som_gen_boy_alone(const uint8_t *ram){
    for(unsigned h=1;h<SOM_GEN_HEROES;h++){
        const uint8_t *o=ram+0xE000u+0x200u*h;
        if(o[0]==1u&&som_gen_u16(o+0x184)&&som_gen_u16(o+0x182))return 0;
    }
    return 1;
}
static inline void som_gen_credit(SomGeneralLive *l,unsigned source,unsigned amount){
    if(source<8u)l->damage[source]+=amount;else l->unknown_damage+=amount;
}
/* The whole party is down: every hero present has 0 HP (the boy alone
 * falling is not a win while the girl or the sprite still fights). */
static inline int som_gen_party_down(const uint8_t *ram){
    unsigned present=0;
    for(unsigned h=0;h<SOM_GEN_HEROES;h++){
        const uint8_t *o=ram+0xE000u+0x200u*h;
        if(o[0]!=1u||!som_gen_u16(o+0x184))continue;
        present++;
        if(som_gen_u16(o+0x182))return 0;
    }
    return present>0u;
}
/* Elects and boosts the general if it is not on the field yet; `skip` is a
 * monster slot that must not be chosen (the familiar), -1 for none. */
static inline int som_gen_elect(const SomGeneral *g,SomGeneralLive *l,uint8_t *ram,unsigned long frame,
                                int skip){
    const unsigned map=som_gen_map(ram);
    if(l->map!=map){som_gen_reset_live(l);l->map=map;}
    if(l->slot>=0||l->done||map!=g->home_map||g->status!=SOM_GEN_ALIVE||!som_gen_field(ram))return SOM_GEN_NONE;
    /* an encounter general is the actor made from its own record (record
     * identity, som_ecology.h): a pack of one species still has one leader */
    const SomEcoEncounter *e=g->id?som_eco_by_id(g->id):NULL;
    if(g->id&&!e)return SOM_GEN_NONE;     /* its camp is not in this layout (another seed or ROM) */
    const int record=e?som_eco_general_record(e):-1;
    for(int slot=0;slot<3;slot++){
        uint8_t *o=som_gen_object(ram,slot);
        if(slot==skip||!som_gen_alive(o)||o[0x180]!=g->species)continue;
        if(record>=0&&som_eco_actor_record(ram,(unsigned)slot)!=record)continue;
        /* legacy: HP x (1 + rank); an encounter general (a stronger
         * species to begin with): x (2 + rank) / 2 */
        unsigned hp=g->id?som_gen_u16(o+0x184)*(2u+g->rank)/2u:som_gen_u16(o+0x184)*(1u+g->rank);
        if(hp>999u)hp=999u;
        som_gen_put16(o+0x184,hp);som_gen_put16(o+0x182,hp);
        uint8_t *pal=ram+SOM_GEN_PALETTE+(unsigned)slot*0x20u;
        som_pal_apply(pal,som_gen_tint_profile(g->rank));
        memcpy(l->tinted,pal,32);
        l->slot=slot;l->prev_hp=hp;l->last_tint=frame;l->elected_at=frame;l->max_hp=hp;
        memset(l->damage,0,sizeof(l->damage));
        l->hero_was_down=som_gen_party_down(ram);
        return SOM_GEN_ELECTED;
    }
    return SOM_GEN_NONE;
}

/* Records the end of an encounter in the general's memory. */
static inline void som_gen_conclude(SomGeneral *g,SomGeneralLive *l,int outcome){
    g->encounters++;
    for(int w=0;w<8;w++)g->damage[w]+=l->damage[w];
    if(outcome==SOM_GEN_DEFEATED){
        g->defeats++;
        const int heaviest=som_gen_heaviest(l->damage);
        if(heaviest>=0)g->nemesis=heaviest;
    }else if(outcome==SOM_GEN_WON)g->wins++;
    else if(outcome==SOM_GEN_ESCAPED)g->escapes++;
    if(outcome==SOM_GEN_DEFEATED&&g->id){g->status=SOM_GEN_DEAD;g->visits_dead=0;}   /* killed: stays dead (the
                                                    * caller stamps the world time: som_gen_died) */
    else if((outcome==SOM_GEN_DEFEATED||outcome==SOM_GEN_WON)&&g->rank<SOM_GEN_MAX_RANK)g->rank++;
    l->slot=-1;l->done=1;
}

/* One frame. Returns an event (DEFEATED/WON/ESCAPED end the encounter and
 * update `g`; BACKING/STANDING report a change of the adaptation). */
static inline int som_gen_tick(SomGeneral *g,SomGeneralLive *l,uint8_t *ram,unsigned long frame){
    if(l->slot<0)return SOM_GEN_NONE;
    if(som_gen_map(ram)!=l->map){som_gen_conclude(g,l,SOM_GEN_ESCAPED);return SOM_GEN_ESCAPED;}
    if(!som_gen_field(ram))return SOM_GEN_NONE;      /* menu, event, transition: wait */
    uint8_t *o=som_gen_object(ram,l->slot);
    /* Damage is credited to the boy's weapon only while he fights alone:
     * with the girl or the sprite up, the hit could be theirs (or magic),
     * so it goes to the unknown-source count instead of a guess. */
    const unsigned weapon=som_gen_boy_alone(ram)?(ram[0xE1E4]&7u):SOM_GEN_SOURCE_UNKNOWN;
    if(!som_gen_alive(o)||o[0x180]!=g->species){
        if(!som_gen_killed(o,l->prev_hp)){           /* gone without a fight: no record */
            l->slot=-1;l->done=1;
            return SOM_GEN_VANISHED;
        }
        if(l->prev_hp&&!l->fed)som_gen_credit(l,weapon,l->prev_hp);   /* the killing blow */
        som_gen_conclude(g,l,SOM_GEN_DEFEATED);
        return SOM_GEN_DEFEATED;
    }
    /* Off its home map the game rebuilds the stats (live: 160 -> 40 in
     * Potos); keep the boost, and full HP stays full. */
    if(l->max_hp&&som_gen_u16(o+0x184)!=l->max_hp){
        if(som_gen_u16(o+0x182)>=som_gen_u16(o+0x184))som_gen_put16(o+0x182,l->max_hp);
        som_gen_put16(o+0x184,l->max_hp);
    }
    const unsigned hp=som_gen_u16(o+0x182);
    if(hp<l->prev_hp&&!l->fed)som_gen_credit(l,weapon,l->prev_hp-hp);
    l->prev_hp=hp;
    const int hero_down=som_gen_party_down(ram);
    if(hero_down&&!l->hero_was_down){
        som_gen_conclude(g,l,SOM_GEN_WON);
        return SOM_GEN_WON;
    }
    l->hero_was_down=hero_down;
    /* +0x1ED is the bite cooldown of the Rabite only (verified); other
     * species use it for other things, so it is left alone for them. */
    const unsigned cap=som_gen_cooldown_cap(g->rank);
    if((som_eco_species_caps(g->species)&SOM_SPC_BITE_GAUGE)&&o[0x1ED]>cap)o[0x1ED]=(uint8_t)cap;
    if(!l->away&&frame-l->last_tint>=SOM_GEN_RETINT_FRAMES){
        uint8_t *pal=ram+SOM_GEN_PALETTE+(unsigned)l->slot*0x20u;
        if(memcmp(pal,l->tinted,32)!=0){             /* the game reloaded it */
            som_pal_apply(pal,som_gen_tint_profile(g->rank));
            memcpy(l->tinted,pal,32);
        }
        l->last_tint=frame;
    }
    /* Adaptation: back away from its nemesis weapon while the bite recharges. */
    int back=0;
    if(g->nemesis>=0&&weapon==(unsigned)g->nemesis&&(som_eco_species_caps(g->species)&SOM_SPC_BITE_GAUGE)&&
       o[0x1ED]>20u&&o[0x1C]!=0x40u){
        const int mx=(int)som_gen_u16(o+2),my=(int)som_gen_u16(o+4);
        const int hx=(int)som_gen_u16(ram+0xE002),hy=(int)som_gen_u16(ram+0xE004);
        const int dx=mx-hx,dy=my-hy;
        if(abs(dx)+abs(dy)<SOM_GEN_KEEP_AWAY){
            const int sx=dx>0?1:dx<0?-1:0,sy=dy>0?1:dy<0?-1:0;
            const unsigned place=o[0x0B];
            if(sx&&som_bun_spot_open(ram,mx+sx,my,place)){som_gen_put16(o+2,(unsigned)(mx+sx));back=1;}
            if(sy&&som_bun_spot_open(ram,(int)som_gen_u16(o+2),my+sy,place)){
                som_gen_put16(o+4,(unsigned)(my+sy));back=1;
            }
        }
    }
    if(back!=l->backing){l->backing=back;return back?SOM_GEN_BACKING:SOM_GEN_STANDING;}
    return SOM_GEN_NONE;
}

/* "RABBITE ELITE R2" */
static inline void som_gen_label(const SomGeneral *g,char *out,size_t size){
    if(!size)return;
    if(g->id&&g->title[0]){                    /* "GRUK KEEPER OF THE HOLLOW", cut to fit */
        size_t n=0;
        for(const char *p=g->name;*p&&n+1<size;p++)out[n++]=*p;
        if(n+1<size)out[n++]=' ';
        for(const char *p=g->title;*p&&n+1<size;p++)out[n++]=*p;
        out[n]=0;
    }else snprintf(out,size,"%s R%u",g->name,g->rank);
}

#endif
