#ifndef FLXTR_SOM_FOLK_H
#define FLXTR_SOM_FOLK_H
/* The people of the world: who they are, where they are at this hour, what
 * they do for a living, what they say, and the work they give (docs/SOM-FOLK.md).
 *
 * All of it is data: assets/world/, checked and compiled by tools/som_world.py
 * into one tab-separated text ("the pack") read here once at start. How
 * somebody LOOKS is not here: the same id is a person of assets/characters.
 *
 * Somebody is a key (a hash of the id), never an actor slot. Where they are
 * follows from the hour alone, so nobody has to be simulated while away.
 * What a save keeps is only what happened: who was met, what they think of
 * the party, tags, employment, skills, an errand in hand.
 *
 * Pure: no WRAM, no I/O, no allocation. Tested by tests/som_folk_test.c. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "som_goods.h"

#define FK_TEXT (512u*1024u)
#define FK_TOWNS 32u
#define FK_PLACES 224u
#define FK_JOBS 64u
#define FK_FOLK 256u
#define FK_DAYS 1024u
#define FK_KIN 384u
#define FK_SERVES 192u
#define FK_NODES 1600u
#define FK_CONDS 3200u
#define FK_PAGES 3200u
#define FK_ANSWERS 1200u
#define FK_EFFECTS 640u
#define FK_UI 96u
#define FK_SKILLS 16u
#define FK_WORKS 8u
#define FK_NONE 0xFFFFu
#define FK_PAGE 92u                 /* letters in one box: three lines of FK_COLS */
#define FK_COLS 30u
#define FK_OPTIONS 4u
#define FK_ROW 31u                  /* columns the options of one box may take */
#define FK_HOUR 3000u               /* frames of field play: a day is twenty minutes */
#define FK_SAVE (16u*1024u)
#define FK_LIVE 9u                  /* the game's actor slots 3..11 */
#define FK_ONMAP 24u                /* residents of one map at one hour, near and far */

enum {FK_T_GREET,FK_T_JOBS,FK_T_SERVICE,FK_T_WORK,FK_T_SELF,FK_T_FAMILY,FK_T_TOWN,FK_T_NEWS,FK_T_WAY,FK_T_TRADE,FK_T_FACTION,
      FK_T_PAST,FK_T_HELP,FK_T_BYE,FK_T_HAIL,FK_T_HAND,FK_T_BACK,FK_T_NODE,FK_TOPICS};
static const char *const fk_topic_names[FK_TOPICS]={"greet","jobs","service","work","self","family","town","news","way","trade","faction",
      "past","help","bye","hail","hand","back","node"};
enum {FK_C_TIME,FK_C_REL,FK_C_MET,FK_C_HIRED,FK_C_RANK,FK_C_SHIFT,FK_C_SKILL,FK_C_FLAG,FK_C_TAG,FK_C_GOLD,FK_C_NEWS,FK_C_DAY,FK_C_AWAY,
      FK_C_WARM,FK_C_FORMAL,FK_C_HUMOUR,FK_C_WARY,FK_C_BOLD,FK_C_AMBITION,FK_C_HONEST,FK_C_SOCIAL,FK_C_PATIENT,FK_C_ERRAND,FK_C_PARTY,FK_C_KNOWS,
      FK_C_SHORT,FK_C_PLENTY,FK_C_SAFE,FK_C_RAID,FK_C_LOAD,FK_C_FAME,FK_CONDITIONS};
static const char *const fk_cond_names[FK_CONDITIONS]={"time","relationship","met","hired","rank","shift","skill","flag","tag","gold","news","day","away",
      "warmth","formality","humour","suspicion","confidence","ambition","honesty","sociability","patience","errand","party","knows",
      "short","plenty","safe","raid","load","fame"};
#define FK_TRAITS 9u
enum {FK_A_NEXT,FK_A_CLOSE,FK_A_TOPICS,FK_A_ACCEPT,FK_A_SHIFT,FK_A_QUIT,FK_A_SERVICE,FK_ACTIONS};
static const char *const fk_action_names[FK_ACTIONS]={"next","close","topics","accept_job","start_shift","leave_job","service"};
enum {FK_E_REL,FK_E_TAG,FK_E_UNTAG,FK_E_GOLD,FK_E_SKILL,FK_EFFECT_KINDS};
static const char *const fk_effect_names[FK_EFFECT_KINDS]={"relationship","tag","untag","gold","skill"};
enum {FK_V_HEAL,FK_V_MEAL,FK_V_ROOM,FK_V_TRAIN,FK_V_SHOP,FK_V_NEWS,FK_V_GOODS,FK_SERVICES};
static const char *const fk_service_names[FK_SERVICES]={"heal","meal","room","train","shop","news","goods"};
enum {FK_Q_CHOICE,FK_Q_DELIVER,FK_Q_PATROL,FK_TASKS};
static const char *const fk_task_names[FK_TASKS]={"choice","deliver","patrol"};
enum {FK_O_ANY,FK_O_FOLK,FK_O_JOB,FK_O_TOWN,FK_O_HIRE,FK_OWNERS};         /* who may say it, by how close it is to them */
static const char *const fk_owner_names[FK_OWNERS]={"any","folk","job","town","hire"};

typedef struct {uint32_t id,name;} FkTown;
typedef struct {uint32_t id,name,where;uint16_t map;uint8_t x,y,face,town,kind;} FkPlace;   /* kind: 'h'ome 'w'ork 'p'ublic 's'treet 'b'eat */
typedef struct {uint32_t id,name,rank[4];uint16_t pay;uint8_t skill,from,to,ranks;} FkJob;
typedef struct {
    uint32_t id,name,key;uint16_t home,work,day,days,kin,kins,serve,serves,flag_min_max;
    uint8_t town,job,hires,kind,prio,flag,native_n;uint8_t trait[FK_TRAITS];
    struct {uint16_t map;uint8_t record,kind;} native[4];               /* the game's own villager; none: a resident */
} FkFolk;
typedef struct {uint8_t from,to;uint16_t place;} FkDay;
typedef struct {uint32_t who,word;} FkKin;
typedef struct {uint8_t kind;uint16_t arg,price;} FkServe;
typedef struct {uint8_t key,op;int16_t value,value2;} FkCond;            /* op: 0 ==, 1 >=, 2 <=, 3 != */
typedef struct {uint32_t text,small,arg;uint8_t action,skill,kind;uint32_t good,bad;} FkAnswer;
typedef struct {uint8_t kind;int16_t value;} FkEffect;
typedef struct {uint32_t id,owner_id;uint16_t cond,page,answer,effect,owner;uint8_t kind,topic,conds,pages,answers,effects,task;} FkNode;
typedef struct {uint32_t key,text;} FkUi;
typedef struct {
    char text[FK_TEXT];unsigned used;
    FkTown town[FK_TOWNS];FkPlace place[FK_PLACES];FkJob job[FK_JOBS];FkFolk folk[FK_FOLK];FkDay day[FK_DAYS];FkKin kin[FK_KIN];
    FkServe serve[FK_SERVES];FkCond cond[FK_CONDS];uint32_t page[FK_PAGES];FkAnswer answer[FK_ANSWERS];FkEffect effect[FK_EFFECTS];
    FkNode node[FK_NODES];FkUi ui[FK_UI];uint32_t skill[FK_SKILLS];
    unsigned towns,places,jobs,folks,days,kins,serves,conds,pages,answers,effects,nodes,uis,skills,errors;char note[96];
    SgRules goods;uint8_t served[FK_SERVICES];                  /* the good a service uses, + 1 */
} FkPack;

/* What a save keeps. */
typedef struct {uint8_t met;int8_t rel;uint16_t day,tags;} FkMem;
typedef struct {uint32_t job,boss;uint8_t on,rank,rep,shifts,hero,steady;uint16_t last;} FkWork;
typedef struct {uint8_t kind,stage,count;uint16_t boss,target,due;uint32_t task;uint8_t work;} FkErrand;   /* stage 1: to do, 2: go back */
typedef struct {
    FkMem mem[FK_FOLK];FkWork work[FK_WORKS];uint16_t skill[3][FK_SKILLS];FkErrand errand;
    uint16_t map,here[64];                                      /* whom we brought to this map: by the map's record */
    SgState goods;
} FkState;

/* What the play layer knows of the moment. */
typedef struct {
    uint32_t clock,gold;uint8_t hero,town_wary;int8_t party;const uint8_t *flags;char news[80];
    int (*present)(const FkFolk *f);                             /* is one of the game's own people there at all just now */
} FkNow;
enum {FK_B_END,FK_B_TEXT,FK_B_MENU};
typedef struct {uint8_t kind,options;char text[FK_PAGE+8u];char option[FK_OPTIONS][24];} FkBox;
/* What a talk asks of the game; the play layer takes it and clears it. */
typedef struct {int32_t gold;uint8_t heal,hours,wake;uint16_t event;uint8_t changed;} FkWish;
enum {FK_S_NONE,FK_S_NODE,FK_S_ASK,FK_S_TOPICS,FK_S_LINE,FK_S_TASK,FK_S_SERVICE};
typedef struct {
    uint8_t stage,more,then,named,said;uint16_t folk,node,at;
    uint16_t task[3];uint8_t tasks,step,quality,work,hours;
    uint8_t item[FK_OPTIONS+1u],items;                          /* what the options on show mean */
    char line[320];unsigned from;                               /* what is being said, page by page */
} FkTalk;
typedef struct {FkPack p;FkState s;FkTalk t;FkWish wish;} FkWorld;

static inline uint32_t fk_hash(const char *s){uint32_t h=2166136261u;for(;*s;s++)h=(h^(uint8_t)*s)*16777619u;return h?h:1u;}
static inline uint32_t fk_mix(uint32_t a,uint32_t b){uint32_t h=a*0x9E3779B9u^(b+0x7F4A7C15u)*0x85EBCA6Bu;h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;return h^h>>15;}
static inline const char *fk_s(const FkPack *p,uint32_t at){return p->text+at;}
static inline unsigned fk_hour(uint32_t clock){return (clock/FK_HOUR+8u)%24u;}      /* a new world begins at eight */
static inline unsigned fk_day(uint32_t clock){return (clock/FK_HOUR+8u)/24u;}
static inline int fk_within(unsigned h,unsigned from,unsigned to){return from<=to?h>=from&&h<to:h>=from||h<to;}

/* ---- the pack ------------------------------------------------------------ */
static inline unsigned fk_named(const char *s,const char *const *list,unsigned n){for(unsigned i=0;i<n;i++)if(!strcmp(s,list[i]))return i;return FK_NONE;}
#define FK_FIND(NAME,TYPE,FIELD,COUNT) static inline unsigned NAME(const FkPack *p,const char *id){ \
    for(unsigned i=0;i<p->COUNT;i++){if(!strcmp(fk_s(p,p->FIELD[i].id),id))return i;} \
    return FK_NONE;}
FK_FIND(fk_town,FkTown,town,towns)
FK_FIND(fk_place,FkPlace,place,places)
FK_FIND(fk_job,FkJob,job,jobs)
FK_FIND(fk_folk,FkFolk,folk,folks)
#undef FK_FIND
static inline unsigned fk_by_key(const FkPack *p,uint32_t key){for(unsigned i=0;i<p->folks;i++)if(p->folk[i].key==key)return i;return FK_NONE;}
static inline unsigned fk_native(const FkPack *p,unsigned map,unsigned record,unsigned kind){
    for(unsigned i=0;i<p->folks;i++)for(unsigned k=0;k<p->folk[i].native_n;k++)
        if(p->folk[i].native[k].map==map&&p->folk[i].native[k].record==record&&p->folk[i].native[k].kind==kind)return i;
    return FK_NONE;
}
static inline unsigned fk_node(const FkPack *p,const char *id){for(unsigned i=0;i<p->nodes;i++)if(!strcmp(fk_s(p,p->node[i].id),id))return i;return FK_NONE;}
static inline const char *fk_ui(const FkPack *p,const char *key,const char *other){
    const uint32_t h=fk_hash(key);for(unsigned i=0;i<p->uis;i++)if(p->ui[i].key==h)return fk_s(p,p->ui[i].text);return other;
}
static inline void fk_bad(FkPack *p,const char *what,const char *line){if(!p->errors++)snprintf(p->note,sizeof(p->note),"%s: %.70s",what,line);}
/* Reads a pack; a line it does not understand is counted and left out. */
static inline int fk_parse(FkPack *p,const char *text){
    memset(p,0,sizeof(*p));
    const size_t size=strlen(text);
    if(size+2u>sizeof(p->text)||strncmp(text,"som-folk 1\n",11u)){fk_bad(p,"not a pack",text);return 0;}
    memcpy(p->text+1,text,size);p->used=(unsigned)size+1u;             /* offset 0: the empty text */
    FkFolk *who=NULL;FkNode *node=NULL;
    for(char *line=p->text+1,*next;*line;line=next){
        next=strchr(line,'\n');if(next)*next++=0;else next=line+strlen(line);
        if(line[0]&&line[1]!='\t')continue;
        char *f[24];unsigned n=0;f[n++]=line;
        for(char *c=line;*c;c++)if(*c=='\t'){*c=0;if(n<24u)f[n++]=c+1;}
#define FK_AT(i) ((uint32_t)((i)<n?f[i]-p->text:0))
#define FK_N(i) ((i)<n?atoi(f[i]):0)
#define FK_ROOM(count,most) if((count)>=(most)){fk_bad(p,"too many",line);continue;}
        switch(line[0]){
        case 'U':FK_ROOM(p->uis,FK_UI)p->ui[p->uis++]=(FkUi){fk_hash(f[1]),FK_AT(2)};break;
        case 'L':FK_ROOM(p->skills,FK_SKILLS)p->skill[p->skills++]=FK_AT(1);break;
        case 'W':FK_ROOM(p->towns,FK_TOWNS)p->town[p->towns++]=(FkTown){FK_AT(1),FK_AT(2)};break;
        case 'P':{FK_ROOM(p->places,FK_PLACES)
            const unsigned t=n>8u?fk_town(p,f[2]):FK_NONE;if(t==FK_NONE){fk_bad(p,"place",f[1]);break;}
            p->place[p->places++]=(FkPlace){FK_AT(1),FK_AT(8),0,(uint16_t)FK_N(3),(uint8_t)FK_N(4),(uint8_t)FK_N(5),(uint8_t)FK_N(6),(uint8_t)t,(uint8_t)f[7][0]};break;}
        case 'J':{FK_ROOM(p->jobs,FK_JOBS)
            if(n<8u){fk_bad(p,"job",line);break;}
            FkJob *j=&p->job[p->jobs++];*j=(FkJob){FK_AT(1),FK_AT(2),{0},(uint16_t)FK_N(6),(uint8_t)FK_N(3),(uint8_t)FK_N(4),(uint8_t)FK_N(5),0};
            for(unsigned i=7;i<n&&j->ranks<4u;i++)j->rank[j->ranks++]=FK_AT(i);
            break;}
        case 'F':{FK_ROOM(p->folks,FK_FOLK)
            if(n<11u){fk_bad(p,"person",line);who=NULL;break;}
            const unsigned t=fk_town(p,f[3]),j=fk_job(p,f[4]),home=fk_place(p,f[7]),work=fk_place(p,f[8]);
            if(t==FK_NONE||j==FK_NONE||(f[7][0]!='-'&&home==FK_NONE)||(f[8][0]!='-'&&work==FK_NONE)){fk_bad(p,"person",f[1]);who=NULL;break;}
            who=&p->folk[p->folks++];who->id=FK_AT(1);who->name=FK_AT(2);who->town=(uint8_t)t;who->job=(uint8_t)j;
            {const unsigned h=fk_job(p,f[5]);who->hires=(uint8_t)(h==FK_NONE?255u:h);}
            who->kind=(uint8_t)strtoul(f[6],NULL,16);who->home=(uint16_t)home;who->work=(uint16_t)work;
            for(unsigned i=0;i<FK_TRAITS;i++)who->trait[i]=(uint8_t)(f[9][i]>='0'&&f[9][i]<='9'?f[9][i]-'0':5);
            who->prio=(uint8_t)FK_N(10);who->key=fk_hash(fk_s(p,who->id));
            who->day=(uint16_t)p->days;who->kin=(uint16_t)p->kins;who->serve=(uint16_t)p->serves;break;}
        case 'M':if(who&&who->native_n<4u&&n>3u){const unsigned k=who->native_n++;who->native[k].map=(uint16_t)FK_N(1);who->native[k].record=(uint8_t)FK_N(2);who->native[k].kind=(uint8_t)strtoul(f[3],NULL,16);
                if(!k)who->key=((who->native[0].map&0x1FFu)<<14|(who->native[0].record&0x3Fu)<<8|who->native[0].kind)+1u;}break;     /* sc_id */
        case 'D':{FK_ROOM(p->days,FK_DAYS)const unsigned at=n>3u?fk_place(p,f[3]):FK_NONE;if(!who||at==FK_NONE){fk_bad(p,"day",line+2);break;}
            p->day[p->days++]=(FkDay){(uint8_t)FK_N(1),(uint8_t)FK_N(2),(uint16_t)at};who->days++;break;}
        case 'R':if(who&&n>3u){who->flag=(uint8_t)FK_N(1);who->flag_min_max=(uint16_t)(FK_N(2)<<8|FK_N(3));}break;
        case 'K':FK_ROOM(p->kins,FK_KIN)if(who&&n>2u){p->kin[p->kins++]=(FkKin){FK_AT(1),FK_AT(2)};who->kins++;}break;
        case 'S':{FK_ROOM(p->serves,FK_SERVES)const unsigned k=fk_named(f[1],fk_service_names,FK_SERVICES);if(!who||k==FK_NONE){fk_bad(p,"service",f[1]);break;}
            p->serve[p->serves++]=(FkServe){(uint8_t)k,(uint16_t)FK_N(2),(uint16_t)FK_N(3)};who->serves++;break;}
        case 'N':case 'Q':{node=NULL;FK_ROOM(p->nodes,FK_NODES)
            if(n<5u){fk_bad(p,"node",line);break;}
            const unsigned o=fk_named(f[2],fk_owner_names,FK_OWNERS),t=line[0]=='N'?fk_named(f[4],fk_topic_names,FK_TOPICS):fk_named(f[4],fk_task_names,FK_TASKS);
            unsigned at=0;if(o==FK_O_FOLK)at=fk_folk(p,f[3]);else if(o==FK_O_JOB||o==FK_O_HIRE)at=fk_job(p,f[3]);else if(o==FK_O_TOWN)at=fk_town(p,f[3]);
            if(o==FK_NONE||t==FK_NONE||at==FK_NONE){fk_bad(p,"node",f[1]);break;}
            node=&p->node[p->nodes++];*node=(FkNode){.id=FK_AT(1),.owner=(uint16_t)at,.kind=(uint8_t)o,.topic=(uint8_t)(line[0]=='N'?t:FK_TOPICS),.task=(uint8_t)t,
                .cond=(uint16_t)p->conds,.page=(uint16_t)p->pages,.answer=(uint16_t)p->answers,.effect=(uint16_t)p->effects};break;}
        case 'C':{FK_ROOM(p->conds,FK_CONDS)const unsigned k=n>3u?fk_named(f[1],fk_cond_names,FK_CONDITIONS):FK_NONE;
            if(k==FK_NONE){fk_bad(p,"condition",n>1u?f[1]:"");if(node){node->topic=FK_TOPICS;node->task=FK_TASKS;}break;}   /* never said, rather than always */
            if(node){p->cond[p->conds++]=(FkCond){(uint8_t)k,(uint8_t)FK_N(2),(int16_t)FK_N(3),(int16_t)FK_N(4)};node->conds++;}break;}
        case 'X':FK_ROOM(p->pages,FK_PAGES)if(node){p->page[p->pages++]=FK_AT(1);node->pages++;}break;
        case 'A':{FK_ROOM(p->answers,FK_ANSWERS)const unsigned k=n>4u?fk_named(f[3],fk_action_names,FK_ACTIONS):FK_NONE;if(!node||k==FK_NONE){fk_bad(p,"answer",line+2);break;}
            p->answer[p->answers++]=(FkAnswer){FK_AT(1),FK_AT(2),FK_AT(4),(uint8_t)k,(uint8_t)FK_N(5),0,FK_AT(6),FK_AT(7)};node->answers++;break;}
        case 'E':{FK_ROOM(p->effects,FK_EFFECTS)const unsigned k=n>2u?fk_named(f[1],fk_effect_names,FK_EFFECT_KINDS):FK_NONE;if(!node||k==FK_NONE){fk_bad(p,"effect",line+2);break;}
            p->effect[p->effects++]=(FkEffect){(uint8_t)k,(int16_t)FK_N(2)};node->effects++;break;}
        case 'G':FK_ROOM(p->goods.goods,SG_GOODS)p->goods.good[p->goods.goods++]=(SgGood){FK_AT(1),FK_AT(2),FK_AT(3),(uint16_t)FK_N(4)};break;
        case 'H':{const unsigned j=n>3u?fk_job(p,f[1]):FK_NONE;if(j>=SG_JOBS){fk_bad(p,"goods of",line+2);break;}
            p->goods.uses[j]=(uint8_t)FK_N(2);p->goods.makes[j]=(uint8_t)FK_N(3);break;}
        case 'O':{FK_ROOM(p->goods.roads,SG_ROADS)const unsigned a=n>2u?fk_town(p,f[1]):FK_NONE,b=n>2u?fk_town(p,f[2]):FK_NONE;
            if(a==FK_NONE||b==FK_NONE){fk_bad(p,"road",line+2);break;}
            p->goods.road[p->goods.roads].a=(uint8_t)a;p->goods.road[p->goods.roads++].b=(uint8_t)b;break;}
        case 'Y':{const unsigned t=n>1u?fk_town(p,f[1]):FK_NONE;if(t==FK_NONE){fk_bad(p,"country",line+2);break;}
            for(unsigned i=2;i<n;i++)if((unsigned)FK_N(i)<SG_MAPS)p->goods.country[FK_N(i)]=(uint8_t)(t+1u);
            break;}
        case 'B':{FK_ROOM(p->goods.lands,SG_LANDS)if(n<3u||(unsigned)FK_N(2)>=p->goods.goods){fk_bad(p,"land",line+2);break;}
            p->goods.brings[p->goods.lands].land=fk_hash(f[1]);p->goods.brings[p->goods.lands++].good=(uint8_t)FK_N(2);break;}
        case 'V':{const unsigned k=n>2u?fk_named(f[1],fk_service_names,FK_SERVICES):FK_NONE;if(k==FK_NONE){fk_bad(p,"service",line+2);break;}
            p->served[k]=(uint8_t)(FK_N(2)+1);break;}
        case '#':break;
        default:break;
        }
#undef FK_AT
#undef FK_N
#undef FK_ROOM
    }
    {   static uint8_t makers[SG_TOWNS][SG_GOODS],users[SG_TOWNS][SG_GOODS],eaters[SG_TOWNS];
        memset(makers,0,sizeof(makers));memset(users,0,sizeof(users));memset(eaters,0,sizeof(eaters));p->goods.towns=p->towns;
        for(unsigned i=0;i<p->folks;i++){const FkFolk *q=&p->folk[i];eaters[q->town]++;
            for(unsigned g=0;g<p->goods.goods;g++){makers[q->town][g]=(uint8_t)(makers[q->town][g]+(p->goods.makes[q->job]>>g&1u));users[q->town][g]=(uint8_t)(users[q->town][g]+(p->goods.uses[q->job]>>g&1u));}}
        sg_settle(&p->goods,makers,users,eaters);}
    return p->folks&&p->places&&p->nodes;
}

/* ---- where everybody is -------------------------------------------------- */
static inline int fk_about(const FkFolk *f,const uint8_t *flags){
    if(!f->flag||!flags)return 1;
    const unsigned v=flags[f->flag]&15u;return v>=(unsigned)(f->flag_min_max>>8)&&v<=(unsigned)(f->flag_min_max&255u);
}
static inline unsigned fk_whereabouts(const FkPack *p,const FkFolk *f,unsigned hour){
    for(unsigned i=0;i<f->days;i++){const FkDay *d=&p->day[f->day+i];if(fk_within(hour,d->from,d->to))return d->place;}
    return f->home;
}
static inline int fk_at_home(const FkPack *p,const FkFolk *f,unsigned hour){return f->home!=FK_NONE&&fk_whereabouts(p,f,hour)==f->home;}
/* Residents who are on `map` now, those who matter most first, one to a spot. */
static inline unsigned fk_cast(const FkPack *p,const uint8_t *flags,unsigned map,uint32_t clock,uint16_t *out,unsigned most){
    unsigned n=0;const unsigned hour=fk_hour(clock);uint16_t all[32];uint16_t *const want=out;const unsigned room=most;out=all;most=32u;
    for(unsigned i=0;i<p->folks;i++){
        const FkFolk *f=&p->folk[i];const unsigned at=f->native_n?FK_NONE:fk_whereabouts(p,f,hour);
        if(at==FK_NONE||p->place[at].map!=map||!fk_about(f,flags))continue;
        /* the day brings somebody else to the front, so a full street is not always the same one */
        const uint32_t rank=(uint32_t)f->prio*64u+fk_mix(f->key,fk_day(clock))%64u;
        unsigned k=n<most?n++:most;
        for(;k;k--){const FkFolk *g=&p->folk[out[k-1u]];if((uint32_t)g->prio*64u+fk_mix(g->key,fk_day(clock))%64u>=rank)break;if(k<most)out[k]=out[k-1u];}
        if(k<most)out[k]=(uint16_t)i;
    }
    unsigned kept=0;
    for(unsigned i=0;i<n&&kept<room;i++){
        int taken=0;for(unsigned k=0;k<kept;k++)taken|=fk_whereabouts(p,&p->folk[want[k]],hour)==fk_whereabouts(p,&p->folk[all[i]],hour);
        if(!taken)want[kept++]=all[i];
    }
    return kept;
}

/* ---- the state ----------------------------------------------------------- */
static inline FkWork *fk_work(FkWorld *w,uint32_t job,int make){
    FkWork *slot=NULL;
    for(unsigned i=0;i<FK_WORKS;i++){if(w->s.work[i].job==job)return &w->s.work[i];if(!w->s.work[i].on&&(!slot||w->s.work[i].shifts<slot->shifts))slot=&w->s.work[i];}
    if(!make||!slot)return NULL;
    memset(slot,0,sizeof(*slot));slot->job=job;return slot;
}
static inline void fk_reset(FkState *s){memset(s,0,sizeof(*s));s->map=FK_NONE;memset(s->here,0xFF,sizeof(s->here));}
static inline size_t fk_write(const FkWorld *w,char *out,size_t cap){
    size_t n=0;const FkState *s=&w->s;
#define FK_PUT(...) do{const int put_=snprintf(out+n,cap-n,__VA_ARGS__);if(put_<0||(size_t)put_>=cap-n)return 0;n+=(size_t)put_;}while(0)
    FK_PUT("folk 1\n");
    for(unsigned i=0;i<w->p.folks;i++){const FkMem *m=&s->mem[i];if(m->met||m->rel||m->tags)FK_PUT("m %x %u %d %u %x\n",w->p.folk[i].key,m->met,m->rel,m->day,m->tags);}
    for(unsigned i=0;i<FK_WORKS;i++){const FkWork *k=&s->work[i];if(k->job)FK_PUT("w %x %x %u %u %u %u %u %u %u\n",k->job,k->boss,k->on,k->rank,k->rep,k->shifts,k->hero,k->steady,k->last);}
    for(unsigned h=0;h<3u;h++)for(unsigned i=0;i<w->p.skills;i++)if(s->skill[h][i])FK_PUT("s %u %x %u\n",h,fk_hash(fk_s(&w->p,w->p.skill[i])),s->skill[h][i]);
    if(s->errand.stage&&s->errand.boss<w->p.folks){const FkErrand *e=&s->errand;
        FK_PUT("e %u %u %u %x %x %u %x %u\n",e->kind,e->stage,e->count,w->p.folk[e->boss].key,e->target<w->p.folks?w->p.folk[e->target].key:0u,e->due,e->task,e->work);}
    if(s->goods.tick){FK_PUT("l %x %u %x %u\n",(unsigned)s->goods.tick,s->goods.load,s->goods.load?fk_hash(fk_s(&w->p,w->p.town[s->goods.from%w->p.towns].id)):0u,s->goods.paid);
        for(unsigned t=0;t<w->p.towns;t++){FK_PUT("g %x",fk_hash(fk_s(&w->p,w->p.town[t].id)));for(unsigned g=0;g<w->p.goods.goods;g++)FK_PUT(" %u",s->goods.stock[t][g]);FK_PUT("\n");}}
    if(s->map!=FK_NONE){FK_PUT("h %u",s->map);for(unsigned r=0;r<64u;r++)if(s->here[r]<w->p.folks)FK_PUT(" %u %x",r,w->p.folk[s->here[r]].key);FK_PUT("\n");}
#undef FK_PUT
    return n;
}
/* People, jobs and skills the pack no longer has are left out. */
static inline int fk_read(FkWorld *w,const char *text){
    fk_reset(&w->s);memset(&w->t,0,sizeof(w->t));memset(&w->wish,0,sizeof(w->wish));
    if(!text||strncmp(text,"folk 1\n",7u))return 0;
    FkState *s=&w->s;unsigned works=0;
    for(const char *l=text;*l;){
        char line[1200];const char *e=strchr(l,'\n');const size_t n=e?(size_t)(e-l):strlen(l);
        snprintf(line,sizeof(line),"%.*s",(int)(n<sizeof(line)?n:sizeof(line)-1u),l);l+=n+(e!=NULL);
        unsigned a,b,c,d,f,g,h,i,j;int r;
        if(sscanf(line,"m %x %u %d %u %x",&a,&b,&r,&c,&d)==5){const unsigned k=fk_by_key(&w->p,a);if(k!=FK_NONE)s->mem[k]=(FkMem){(uint8_t)b,(int8_t)(r<-20?-20:r>20?20:r),(uint16_t)c,(uint16_t)d};}
        else if(sscanf(line,"w %x %x %u %u %u %u %u %u %u",&a,&b,&c,&d,&f,&g,&h,&i,&j)==9&&works<FK_WORKS)
            s->work[works++]=(FkWork){a,b,(uint8_t)(c!=0u),(uint8_t)(d>3u?3u:d),(uint8_t)f,(uint8_t)g,(uint8_t)(h%3u),(uint8_t)(i!=0u),(uint16_t)j};
        else if(sscanf(line,"s %u %x %u",&a,&b,&c)==3&&a<3u){for(unsigned k=0;k<w->p.skills;k++)if(fk_hash(fk_s(&w->p,w->p.skill[k]))==b)s->skill[a][k]=(uint16_t)c;}
        else if(sscanf(line,"e %u %u %u %x %x %u %x %u",&a,&b,&c,&d,&f,&g,&h,&i)==8){
            const unsigned boss=fk_by_key(&w->p,d),who=fk_by_key(&w->p,f);
            if(a<FK_TASKS&&boss!=FK_NONE&&i<FK_WORKS&&(who!=FK_NONE||a==FK_Q_PATROL))s->errand=(FkErrand){(uint8_t)a,(uint8_t)b,(uint8_t)c,(uint16_t)boss,(uint16_t)who,(uint16_t)g,h,(uint8_t)i};
        }else if(sscanf(line,"l %x %u %x %u",&a,&b,&c,&d)==4){
            s->goods.tick=a;
            for(unsigned t=0;t<w->p.towns;t++){for(unsigned g2=0;g2<w->p.goods.goods;g2++)s->goods.stock[t][g2]=(uint8_t)w->p.goods.want[t][g2];
                if(b&&b<=w->p.goods.goods&&fk_hash(fk_s(&w->p,w->p.town[t].id))==c){s->goods.load=(uint8_t)b;s->goods.from=(uint8_t)t;s->goods.paid=(uint16_t)d;}}
        }else if(line[0]=='g'&&line[1]==' '){
            char *p=line+2;const uint32_t key=(uint32_t)strtoul(p,&p,16);
            for(unsigned t=0;t<w->p.towns;t++)if(fk_hash(fk_s(&w->p,w->p.town[t].id))==key)
                for(unsigned g2=0;g2<w->p.goods.goods;g2++){char *was=p;const unsigned v=(unsigned)strtoul(p,&p,10);if(p==was)break;s->goods.stock[t][g2]=(uint8_t)(v>SG_FULL?SG_FULL:v);}
        }else if(line[0]=='h'){
            char *p=line+1;s->map=(uint16_t)strtoul(p,&p,10);
            while(*p){char *was=p;const unsigned rec=(unsigned)strtoul(p,&p,10);const uint32_t key=(uint32_t)strtoul(p,&p,16);if(p==was)break;if(rec<64u)s->here[rec]=(uint16_t)fk_by_key(&w->p,key);}
        }
    }
    return 1;
}
static inline void fk_like(FkWorld *w,unsigned who,int by){
    int v=w->s.mem[who].rel+by;w->s.mem[who].rel=(int8_t)(v<-20?-20:v>20?20:v);w->wish.changed=1;
}
/* A skill's level, nought to nine: ten points for the first, then ever more. */
static inline unsigned fk_level(unsigned points){unsigned l=0;for(unsigned need=10u;l<9u&&points>=need;need+=10u*(++l+1u)){}return l;}

/* ---- words --------------------------------------------------------------- */
static inline void fk_number(unsigned v,char *out,size_t cap){           /* the game's letters have no figures */
    static const char *const one[]={"no","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen","fourteen",
        "fifteen","sixteen","seventeen","eighteen","nineteen"},*const ten[]={"","","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    if(v>9999u){snprintf(out,cap,"a great deal of");return;}
    size_t n=0;out[0]=0;
    if(v>=1000u){n+=(size_t)snprintf(out+n,cap-n,"%s thousand",one[v/1000u]);v%=1000u;if(!v||n>=cap)return;n+=(size_t)snprintf(out+n,cap-n," ");}
    if(n<cap&&v>=100u){n+=(size_t)snprintf(out+n,cap-n,"%s hundred",one[v/100u]);v%=100u;if(!v||n>=cap)return;n+=(size_t)snprintf(out+n,cap-n," ");}
    if(n>=cap)return;
    if(v<20u)snprintf(out+n,cap-n,"%s",one[v]);
    else if(v%10u)snprintf(out+n,cap-n,"%s-%s",ten[v/10u],one[v%10u]);
    else snprintf(out+n,cap-n,"%s",ten[v/10u]);
}
static inline const char *fk_phase(unsigned h){return h<5u||h>=22u?"night":h<12u?"morning":h<18u?"afternoon":"evening";}
static inline FkWork *fk_boss_work(FkWorld *w,const FkFolk *f){return f->hires<w->p.jobs?fk_work(w,fk_hash(fk_s(&w->p,w->p.job[f->hires].id)),0):NULL;}
static inline unsigned fk_pay(const FkWorld *w,unsigned town,unsigned job,const FkWork *k){return w->p.job[job].pay*(4u+(k?k->rank:0u))*sg_wage(&w->p.goods,&w->s.goods,town,job)/400u;}
/* What a service costs today: its good's price in that town. */
static inline unsigned fk_cost(const FkWorld *w,unsigned who,const FkServe *s){
    const unsigned good=w->p.served[s->kind],town=w->p.folk[who].town;return good&&w->s.goods.tick?sg_known(&w->s.goods,sg_price(&w->s.goods,town,good-1u,s->price)):s->price;
}
/* The good that is spoken of: {goods} by what the line is about. */
static inline const char *fk_good(const FkWorld *w,unsigned g){return g<w->p.goods.goods?fk_s(&w->p,w->p.goods.good[g].name):"things";}
/* {name} and its kind, by what is true now. An unknown one is left out. */
static inline void fk_fill(FkWorld *w,unsigned who,const FkNow *now,const char *text,char *out,size_t cap){
    const FkFolk *f=&w->p.folk[who];size_t n=0;
    for(const char *c=text;*c&&n+1u<cap;c++){
        const char *e=*c=='{'?strchr(c,'}'):NULL;
        if(!e){out[n++]=*c;continue;}
        char k[24],v[80]="";snprintf(k,sizeof(k),"%.*s",(int)(e-c-1<23?e-c-1:23),c+1);
        const FkErrand *q=&w->s.errand;FkWork *job=fk_boss_work(w,f);
        if(!strcmp(k,"name"))snprintf(v,sizeof(v),"%s",fk_s(&w->p,f->name));
        else if(!strcmp(k,"hero"))snprintf(v,sizeof(v),"\x01");         /* the game writes the name itself */
        else if(!strcmp(k,"town"))snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.town[f->town].name));
        else if(!strcmp(k,"job"))snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.job[f->job].name));
        else if(!strcmp(k,"offer")&&f->hires<w->p.jobs)snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.job[f->hires].name));
        else if(!strcmp(k,"pay")&&f->hires<w->p.jobs)fk_number(fk_pay(w,f->town,f->hires,job),v,sizeof(v));
        else if(!strcmp(k,"short"))snprintf(v,sizeof(v),"%s",fk_good(w,sg_short(&w->p.goods,&w->s.goods,f->town)));
        else if(!strcmp(k,"plenty"))snprintf(v,sizeof(v),"%s",fk_good(w,sg_plenty(&w->p.goods,&w->s.goods,f->town)));
        else if(!strcmp(k,"load")&&w->s.goods.load)snprintf(v,sizeof(v),"%s",fk_good(w,w->s.goods.load-1u));
        else if(!strcmp(k,"market")){const unsigned g=w->s.goods.load?w->s.goods.load-1u:sg_plenty(&w->p.goods,&w->s.goods,f->town),
            m=g<w->p.goods.goods?sg_market(&w->p.goods,&w->s.goods,g,f->town):SG_NONE;snprintf(v,sizeof(v),"%s",m<w->p.towns?fk_s(&w->p,w->p.town[m].name):"the next town");}
        else if(!strcmp(k,"rank")&&f->hires<w->p.jobs&&job&&w->p.job[f->hires].ranks)snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.job[f->hires].rank[job->rank%w->p.job[f->hires].ranks]));
        else if(!strcmp(k,"from")&&f->hires<w->p.jobs)fk_number((w->p.job[f->hires].from+11u)%12u+1u,v,sizeof(v));
        else if(!strcmp(k,"to")&&f->hires<w->p.jobs)fk_number((w->p.job[f->hires].to+11u)%12u+1u,v,sizeof(v));
        else if(!strcmp(k,"phase"))snprintf(v,sizeof(v),"%s",fk_phase(fk_hour(now->clock)));
        else if(!strcmp(k,"news"))snprintf(v,sizeof(v),"%s",now->news);
        else if(!strcmp(k,"target")&&q->stage&&q->target<w->p.folks)snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.folk[q->target].name));
        else if(!strcmp(k,"where")&&q->stage&&q->target<w->p.folks){const FkFolk *g=&w->p.folk[q->target];
            const unsigned at=g->work!=FK_NONE&&g->native_n?g->work:fk_whereabouts(&w->p,g,fk_hour(now->clock));if(at<w->p.places)snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.place[at].name));}
        else if(!strncmp(k,"kin:",4u))for(unsigned i=0;i<f->kins;i++)if(!strcmp(fk_s(&w->p,w->p.kin[f->kin+i].word),k+4)){
            const unsigned g=fk_folk(&w->p,fk_s(&w->p,w->p.kin[f->kin+i].who));if(g!=FK_NONE)snprintf(v,sizeof(v),"%s",fk_s(&w->p,w->p.folk[g].name));}
        for(const char *q2=v;*q2&&n+1u<cap;q2++)out[n++]=*q2;
        c=e;
    }
    out[n]=0;
}
/* One box of `text` from `*from` on: whole words on three lines. 1: there is more. */
static inline int fk_page(const char *text,unsigned *from,char *out,size_t cap){
    unsigned at=*from,col=0,row=0,stop=0;size_t n=0,kept=0;       /* stop, kept: the last end of a sentence */
    while(text[at]==' ')at++;
    while(text[at]){
        unsigned len=0;while(text[at+len]&&text[at+len]!=' ')len++;
        const unsigned wide=len+(memchr(text+at,1,len)?7u:0u);           /* a hero's name: up to eight letters */
        if(col&&col+1u+wide>FK_COLS){if(row==2u)break;row++;col=0;out[n++]='|';}
        else if(col){out[n++]=' ';col++;}
        if(n+len+2u>=cap)break;
        memcpy(out+n,text+at,len);n+=len;col+=wide;at+=len;
        while(text[at]==' ')at++;
        if(n&&strchr(".!?",out[n-1u])&&n>=20u){stop=at;kept=n;}
    }
    if(text[at]&&stop){at=stop;n=kept;}                          /* a box ends where a sentence does */
    while(n&&(out[n-1u]=='|'||out[n-1u]==' '))n--;
    out[n]=0;*from=at;return text[at]!=0;
}

/* ---- what somebody would say ---------------------------------------------- */
static inline int fk_cond(FkWorld *w,unsigned who,const FkNow *now,const FkCond *c){
    const FkFolk *f=&w->p.folk[who];const FkMem *m=&w->s.mem[who];const FkWork *k=fk_boss_work(w,f);int v=0;const unsigned hour=fk_hour(now->clock);
    switch(c->key){
    case FK_C_TIME:return c->op==0?fk_within(hour,(unsigned)c->value,(unsigned)c->value2):c->op==1?hour>=(unsigned)c->value:hour<(unsigned)c->value;
    case FK_C_REL:v=m->rel;break;
    case FK_C_MET:v=m->met;break;
    case FK_C_HIRED:v=k&&k->on?1+k->steady:0;break;
    case FK_C_RANK:v=k?k->rank:0;break;
    case FK_C_SHIFT:v=k&&k->on&&k->last!=fk_day(now->clock)+1u&&f->hires<w->p.jobs&&fk_within(hour,w->p.job[f->hires].from,w->p.job[f->hires].to)&&!w->s.errand.stage;break;
    case FK_C_SKILL:v=f->hires<w->p.jobs?(int)fk_level(w->s.skill[now->hero%3u][w->p.job[f->hires].skill%FK_SKILLS]):0;break;
    case FK_C_FLAG:v=now->flags?now->flags[c->value2&255]&15:0;break;
    case FK_C_TAG:v=(m->tags>>(c->value&15)&1)?c->value:-1;break;
    case FK_C_GOLD:v=now->gold>30000u?30000:(int)now->gold;break;
    case FK_C_NEWS:v=now->news[0]!=0;break;
    case FK_C_DAY:v=(int)(fk_day(now->clock)%7u);break;
    case FK_C_AWAY:v=m->met?(int)fk_day(now->clock)-m->day:0;break;
    case FK_C_ERRAND:v=w->s.errand.stage&&w->s.errand.target==who?1:w->s.errand.stage&&w->s.errand.boss==who?2:0;break;
    case FK_C_PARTY:v=now->party;break;
    case FK_C_KNOWS:v=0;for(unsigned i=0;i<f->kins;i++){const unsigned g=fk_folk(&w->p,fk_s(&w->p,w->p.kin[f->kin+i].who));if(g!=FK_NONE&&w->s.mem[g].met)v++;}break;
    case FK_C_SHORT:v=w->s.goods.tick&&sg_short(&w->p.goods,&w->s.goods,f->town)!=SG_NONE;break;
    case FK_C_PLENTY:v=w->s.goods.tick&&sg_plenty(&w->p.goods,&w->s.goods,f->town)!=SG_NONE;break;
    case FK_C_SAFE:v=w->s.goods.safe[f->town];break;
    case FK_C_RAID:v=w->s.goods.raid[f->town];break;
    case FK_C_FAME:v=w->s.goods.fame;break;
    case FK_C_LOAD:v=w->s.goods.load?w->s.goods.from==f->town?2:1:0;break;
    default:v=c->key>=FK_C_WARM&&c->key<FK_C_WARM+(int)FK_TRAITS?f->trait[c->key-FK_C_WARM]:0;
    }
    return c->op==0?v==c->value:c->op==1?v>=c->value:c->op==2?v<=c->value:v!=c->value;
}
static inline int fk_fits(FkWorld *w,unsigned who,const FkNow *now,const FkNode *n){
    const FkFolk *f=&w->p.folk[who];
    switch(n->kind){case FK_O_FOLK:if(n->owner!=who)return -1;break;case FK_O_JOB:if(n->owner!=f->job)return -1;break;
        case FK_O_TOWN:if(n->owner!=f->town)return -1;break;case FK_O_HIRE:if(n->owner!=f->hires)return -1;break;default:break;}
    for(unsigned i=0;i<n->conds;i++)if(!fk_cond(w,who,now,&w->p.cond[n->cond+i]))return -1;
    static const uint8_t near_[FK_OWNERS]={0,12,5,2,8};          /* their own words before their trade's before anybody's */
    return near_[n->kind]+(n->conds>6u?6:n->conds)*3;
}
/* The best thing to say on a topic; among equals another one each day and time asked. */
static inline unsigned fk_pick(FkWorld *w,unsigned who,const FkNow *now,unsigned topic,unsigned said){
    int best=-1;unsigned at=FK_NONE,same=0;
    const uint32_t roll=fk_mix(w->p.folk[who].key+topic*31u,fk_day(now->clock)*8u+(said&7u));
    for(unsigned i=0;i<w->p.nodes;i++){
        const FkNode *n=&w->p.node[i];if(n->topic!=topic)continue;
        const int s=fk_fits(w,who,now,n);if(s<0||s<best)continue;
        if(s>best){best=s;same=0;at=i;}
        same++;if(same>1u&&fk_mix(roll,same)%same==0u)at=i;
    }
    return at;
}
static inline void fk_say(FkWorld *w,const FkNow *now,const char *text,unsigned then){
    char raw[320];fk_fill(w,w->t.folk,now,text,raw,sizeof(raw));
    if(!w->t.named){w->t.named=1;snprintf(w->t.line,sizeof(w->t.line),"%s:%.300s",fk_s(&w->p,w->p.folk[w->t.folk].name),raw);}
    else snprintf(w->t.line,sizeof(w->t.line),"%s",raw);
    w->t.from=0;w->t.stage=FK_S_LINE;w->t.then=(uint8_t)then;
}
static inline void fk_effects(FkWorld *w,const FkNode *n,const FkNow *now){
    FkMem *m=&w->s.mem[w->t.folk];
    for(unsigned i=0;i<n->effects;i++){const FkEffect *e=&w->p.effect[n->effect+i];
        if(e->kind==FK_E_REL)fk_like(w,w->t.folk,e->value);
        else if(e->kind==FK_E_TAG)m->tags|=(uint16_t)(1u<<(e->value&15));
        else if(e->kind==FK_E_UNTAG)m->tags&=(uint16_t)~(1u<<(e->value&15));
        else if(e->kind==FK_E_GOLD)w->wish.gold+=e->value;
        else if(e->kind==FK_E_SKILL&&e->value>=0&&e->value<(int)FK_SKILLS)w->s.skill[now->hero%3u][e->value]+=5u;
        w->wish.changed=1;}
}
static inline void fk_go(FkWorld *w,const FkNow *now,unsigned node){
    if(node==FK_NONE){w->t.stage=FK_S_TOPICS;return;}
    const FkNode *n=&w->p.node[node];w->t.node=(uint16_t)node;w->t.at=0;fk_effects(w,n,now);
    if(n->pages)fk_say(w,now,fk_s(&w->p,w->p.page[n->page]),FK_S_NODE);else w->t.stage=FK_S_ASK;
}

/* ---- work ----------------------------------------------------------------- */
static inline unsigned fk_tasks(const FkWorld *w,unsigned job,uint32_t roll,uint16_t *out,unsigned most){
    unsigned n=0;uint16_t all[64];unsigned have=0;
    for(unsigned i=0;i<w->p.nodes&&have<64u;i++){const FkNode *q=&w->p.node[i];if(q->topic==FK_TOPICS&&q->task<FK_TASKS&&q->owner==job)all[have++]=(uint16_t)i;}
    while(n<most&&have){const unsigned k=fk_mix(roll,n)%have;out[n++]=all[k];all[k]=all[--have];}
    return n;
}
static inline void fk_shift_end(FkWorld *w,const FkNow *now){
    FkTalk *t=&w->t;const FkFolk *f=&w->p.folk[t->folk];const FkJob *j=&w->p.job[f->hires];FkWork *k=&w->s.work[t->work%FK_WORKS];
    const unsigned pay=fk_pay(w,f->town,f->hires,k),good=t->tasks?t->quality*100u/t->tasks:0u,tip=pay*good/400u;
    uint16_t *skill=&w->s.skill[now->hero%3u][j->skill%FK_SKILLS];const unsigned was=fk_level(*skill);
    *skill=(uint16_t)(*skill+3u+t->quality*3u);k->shifts=(uint8_t)(k->shifts<255u?k->shifts+1u:255u);k->last=(uint16_t)(fk_day(now->clock)+1u);k->hero=(uint8_t)(now->hero%3u);
    k->rep=(uint8_t)(k->rep+1u+(good>=60u)>250u?250u:k->rep+1u+(good>=60u));
    fk_like(w,t->folk,good>=60u?2:good>=30u?1:0);
    if(w->s.goods.tick)for(unsigned g=0;g<w->p.goods.goods;g++)if(w->p.goods.makes[f->hires]>>g&1u)sg_add(&w->s.goods,f->town,g,good>=60u?3:good>=30u?2:1);   /* the town has what was made */
    w->wish.gold+=(int32_t)(pay+tip);w->wish.hours=t->hours;w->wish.changed=1;
    unsigned rank=k->rep>=24u?3u:k->rep>=12u?2u:k->rep>=5u?1u:0u;if(rank>=j->ranks)rank=j->ranks?j->ranks-1u:0u;
    char paid[80],text[256];fk_number(pay+tip,paid,sizeof(paid));
    const int up=rank>k->rank,steady=!k->steady&&k->shifts>=3u;if(up)k->rank=(uint8_t)rank;if(steady)k->steady=1;
    snprintf(text,sizeof(text),"%s %s %s.%s%s%s%s%s",fk_ui(&w->p,good>=60u?"shift.good":good>=30u?"shift.fair":"shift.poor","That is the day's work."),
        fk_ui(&w->p,"shift.pay","Your pay, in gold:"),paid,up?" ":"",up?fk_ui(&w->p,"shift.rank","From today you are my {rank}."):"",
        steady?" ":"",steady?fk_ui(&w->p,"shift.steady","The place is yours for good, if you want it."):"",
        !up&&!steady&&fk_level(*skill)>was?fk_ui(&w->p,"shift.skill"," You are getting better at this."):"");
    t->tasks=0;fk_say(w,now,text,FK_S_TOPICS);
}
static inline void fk_task(FkWorld *w,const FkNow *now){
    FkTalk *t=&w->t;
    if(t->step>=t->tasks){fk_shift_end(w,now);return;}
    const FkNode *n=&w->p.node[t->task[t->step]];t->node=t->task[t->step];t->at=0;
    if(n->pages)fk_say(w,now,fk_s(&w->p,w->p.page[n->page]),FK_S_TASK);else{t->step++;fk_task(w,now);}
}
/* Somebody of this town who can be found, not the boss. */
static inline unsigned fk_receiver(const FkWorld *w,unsigned boss,const FkNow *now,uint32_t roll){
    unsigned best=FK_NONE;uint32_t most=0;
    for(unsigned i=0;i<w->p.folks;i++){const FkFolk *g=&w->p.folk[i];
        if(i==boss||g->town!=w->p.folk[boss].town||!g->native_n||!fk_about(g,now->flags)||(now->present&&!now->present(g))||(g->work==FK_NONE&&g->home==FK_NONE))continue;
        const uint32_t v=fk_mix(roll,g->key)|1u;if(v>most){most=v;best=i;}}
    return best;
}
static inline void fk_shift(FkWorld *w,const FkNow *now){
    FkTalk *t=&w->t;const FkFolk *f=&w->p.folk[t->folk];FkWork *k=fk_boss_work(w,f);
    if(!k||!k->on||k->last==fk_day(now->clock)+1u||w->s.errand.stage){fk_say(w,now,fk_ui(&w->p,"shift.none","Nothing for you now. Come back another day."),FK_S_TOPICS);return;}
    const FkJob *j=&w->p.job[f->hires];const uint32_t roll=fk_mix(f->key,fk_day(now->clock)*3u+now->hero);
    t->work=(uint8_t)(k-w->s.work);t->step=t->quality=0;
    t->tasks=(uint8_t)fk_tasks(w,f->hires,roll,t->task,3u);
    const unsigned left=fk_within(fk_hour(now->clock),j->from,j->to)?(j->to+24u-fk_hour(now->clock))%24u:0u;t->hours=(uint8_t)(left>4u?4u:left?left:1u);
    for(unsigned i=0;i<t->tasks;i++){const FkNode *q=&w->p.node[t->task[i]];if(q->task==FK_Q_CHOICE)continue;
        /* a round on foot is the whole shift */
        const unsigned who=q->task==FK_Q_DELIVER?fk_receiver(w,t->folk,now,roll):FK_NONE;
        if(q->task==FK_Q_DELIVER&&who==FK_NONE)break;
        w->s.errand=(FkErrand){q->task,1,0,t->folk,(uint16_t)who,(uint16_t)(fk_day(now->clock)+1u),fk_hash(fk_s(&w->p,q->id)),t->work};
        w->wish.changed=1;t->tasks=0;fk_say(w,now,fk_s(&w->p,w->p.page[q->page]),FK_S_NONE);return;}
    unsigned n=0;for(unsigned i=0;i<t->tasks;i++)if(w->p.node[t->task[i]].task==FK_Q_CHOICE)t->task[n++]=t->task[i];
    t->tasks=(uint8_t)n;
    if(!n){t->tasks=0;fk_say(w,now,fk_ui(&w->p,"shift.none","Nothing for you now. Come back another day."),FK_S_TOPICS);return;}
    fk_task(w,now);
}
/* The errand's own step in a talk: 1 when it took the talk. */
static inline int fk_errand_talk(FkWorld *w,const FkNow *now){
    FkErrand *e=&w->s.errand;FkTalk *t=&w->t;
    if(!e->stage)return 0;
    if(e->stage==1u&&e->kind==FK_Q_DELIVER&&e->target==t->folk){
        const unsigned n=fk_pick(w,t->folk,now,FK_T_HAND,0);e->stage=2;fk_like(w,t->folk,1);
        if(n!=FK_NONE)fk_go(w,now,n);else fk_say(w,now,"For me? Thank you.",FK_S_TOPICS);
        return 1;
    }
    if(e->boss==t->folk&&(e->stage==2u||fk_day(now->clock)>e->due)){
        const int late=fk_day(now->clock)>e->due;t->work=e->work;t->tasks=1;t->quality=late?0u:1u;t->hours=1;
        memset(e,0,sizeof(*e));fk_shift_end(w,now);return 1;
    }
    return 0;
}

/* ---- a talk ---------------------------------------------------------------- */
static inline int fk_open(FkWorld *w,unsigned who,const FkNow *now){
    if(who>=w->p.folks)return 0;
    memset(&w->t,0,sizeof(w->t));w->t.folk=(uint16_t)who;
    const unsigned n=fk_pick(w,who,now,FK_T_GREET,w->s.mem[who].met);
    FkMem *m=&w->s.mem[who];
    if(!fk_errand_talk(w,now)){if(n==FK_NONE)return 0;fk_go(w,now,n);}
    if(m->met&&m->day!=fk_day(now->clock)&&m->rel<5)fk_like(w,who,1);    /* somebody who comes by again */
    m->met=(uint8_t)(m->met<255u?m->met+1u:255u);m->day=(uint16_t)fk_day(now->clock);w->wish.changed=1;
    return 1;
}
static inline unsigned fk_topics(FkWorld *w,const FkNow *now,uint8_t *out){
    unsigned n=0;const FkFolk *f=&w->p.folk[w->t.folk];
    for(unsigned t=FK_T_JOBS;t<FK_T_BYE;t++){
        if(t==FK_T_SERVICE?!f->serves:fk_pick(w,w->t.folk,now,t,0)==FK_NONE)continue;
        out[n++]=(uint8_t)t;
    }
    return n;
}
static inline void fk_option(FkBox *b,const char *s){if(b->options<FK_OPTIONS)snprintf(b->option[b->options++],sizeof(b->option[0]),"%s",s);}
static inline unsigned fk_row(const FkBox *b){unsigned n=0;for(unsigned i=0;i<b->options;i++)n+=(unsigned)strlen(b->option[i])+2u;return n;}
static inline const char *fk_topic_label(const FkWorld *w,unsigned t){char k[32];snprintf(k,sizeof(k),"topic.%s",fk_topic_names[t]);return fk_ui(&w->p,k,fk_topic_names[t]);}
/* The next box of the talk. Call it once per box shown. */
static inline void fk_box(FkWorld *w,const FkNow *now,FkBox *b){
    FkTalk *t=&w->t;memset(b,0,sizeof(*b));
    for(unsigned turn=0;turn<12u;turn++){
        switch(t->stage){
        case FK_S_LINE:
            if(fk_page(t->line,&t->from,b->text,sizeof(b->text)))b->kind=FK_B_TEXT;
            else{b->kind=FK_B_TEXT;t->stage=t->then;}
            if(!b->text[0])break;
            return;
        case FK_S_NODE:{                                    /* the page is read: the next, then what they ask */
            const FkNode *n=&w->p.node[t->node];
            if(++t->at<n->pages)fk_say(w,now,fk_s(&w->p,w->p.page[n->page+t->at]),FK_S_NODE);
            else if(n->answers)t->stage=FK_S_ASK;
            else t->stage=n->topic==FK_T_BYE?FK_S_NONE:FK_S_TOPICS;
            break;}
        case FK_S_TASK:case FK_S_ASK:{
            if(t->node==FK_NONE){fk_task(w,now);break;}     /* the answer is given: the next task */
            const FkNode *n=&w->p.node[t->node];b->kind=FK_B_MENU;t->items=0;
            snprintf(b->text,sizeof(b->text),"%s",fk_ui(&w->p,t->stage==FK_S_TASK?"ask.task":"ask.answer","What do you say?"));
            for(unsigned i=0;i<n->answers&&i<FK_OPTIONS;i++){const FkAnswer *a=&w->p.answer[n->answer+i];t->item[t->items++]=(uint8_t)i;fk_option(b,fk_s(&w->p,a->small?a->small:a->text));}
            return;}
        case FK_S_TOPICS:{
            uint8_t all[FK_TOPICS];const unsigned n=fk_topics(w,now,all);
            if(!n||t->said>24u){t->stage=FK_S_NONE;break;}
            if(t->more>=n)t->more=0;
            b->kind=FK_B_MENU;t->items=0;snprintf(b->text,sizeof(b->text),"%s",fk_ui(&w->p,t->said?"ask.else":"ask.topic","What would you like?"));
            const int bye=t->said!=0;                            /* first once they have talked: tapping through a talk ends it */
            if(bye){fk_option(b,fk_ui(&w->p,"option.bye","Bye"));t->item[t->items++]=255u;}
            for(unsigned i=t->more;i<n&&b->options<2u+(unsigned)bye+(n-t->more==3u&&!t->more?1u:0u);i++){
                fk_option(b,fk_topic_label(w,all[i]));t->item[t->items++]=all[i];if(fk_row(b)>FK_ROW-12u&&b->options>1u+(unsigned)bye)break;}
            if(b->options-(unsigned)bye<n&&b->options<3u+(unsigned)bye){fk_option(b,fk_ui(&w->p,"option.more","More"));t->item[t->items++]=254u;}
            if(!bye){fk_option(b,fk_ui(&w->p,"option.bye","Bye"));t->item[t->items++]=255u;}
            return;}
        case FK_S_SERVICE:{
            const FkFolk *f=&w->p.folk[t->folk];const FkServe *s=&w->p.serve[f->serve+t->at];char price[64],key[32],raw[320];
            if(s->kind==FK_V_GOODS){
                char all[160];const int sell=w->s.goods.load!=0;const unsigned g=sell?w->s.goods.load-1u:sg_offer(&w->p.goods,&w->s.goods,f->town);
                if(g>=w->p.goods.goods||!w->s.goods.tick){fk_say(w,now,fk_ui(&w->p,"goods.none","We have nothing to spare here. Ask in another town."),FK_S_TOPICS);break;}
                fk_number(sell?sg_sell_price(&w->p.goods,&w->s.goods,f->town):sg_buy_price(&w->p.goods,&w->s.goods,f->town,g),price,sizeof(price));
                snprintf(all,sizeof(all),"%s %s%s %s%s",fk_ui(&w->p,sell?"goods.sell":"goods.buy",sell?"You carry":"I can spare"),fk_s(&w->p,w->p.goods.good[g].load),
                    fk_ui(&w->p,sell?"goods.pay":"goods.cost",sell?". I pay":". It is"),price,fk_ui(&w->p,"service.gold"," gold."));
                unsigned from=0;b->kind=FK_B_MENU;(void)fk_page(all,&from,b->text,sizeof(b->text));
                fk_option(b,fk_ui(&w->p,"option.no","No"));fk_option(b,fk_ui(&w->p,sell?"option.sell":"option.buy",sell?"Sell":"Buy"));
                if(t->at+1u<f->serves)fk_option(b,fk_ui(&w->p,"option.other","What else?"));
                return;}
            const unsigned cost=fk_cost(w,t->folk,s);
            snprintf(key,sizeof(key),"service.%s",fk_service_names[s->kind]);fk_number(cost,price,sizeof(price));if(price[0]>='a'&&price[0]<='z')price[0]=(char)(price[0]-32);
            snprintf(raw,sizeof(raw),"%s%s%s%s",fk_ui(&w->p,key,"At your service."),cost?" ":"",cost?price:"",cost?fk_ui(&w->p,"service.gold"," gold?"):"");
            unsigned from=0;b->kind=FK_B_MENU;(void)fk_page(raw,&from,b->text,63u);
            fk_option(b,fk_ui(&w->p,"option.no","No"));fk_option(b,fk_ui(&w->p,"option.yes","Yes"));
            if(t->at+1u<f->serves)fk_option(b,fk_ui(&w->p,"option.other","What else?"));
            return;}
        default:b->kind=FK_B_END;return;
        }
    }
    b->kind=FK_B_END;t->stage=FK_S_NONE;
}
static inline void fk_serve(FkWorld *w,const FkNow *now,const FkServe *s){
    if(s->kind==FK_V_GOODS){
        const unsigned town=w->p.folk[w->t.folk].town;SgState *q=&w->s.goods;
        if(q->load){w->wish.gold+=(int32_t)sg_sell_price(&w->p.goods,q,town);sg_sold(q,town);w->wish.changed=1;fk_like(w,w->t.folk,1);
            fk_say(w,now,fk_ui(&w->p,"goods.sold","A fair trade. Come again."),FK_S_TOPICS);return;}
        const unsigned g=sg_offer(&w->p.goods,q,town);if(g>=w->p.goods.goods){w->t.stage=FK_S_TOPICS;return;}
        const unsigned cost=sg_buy_price(&w->p.goods,q,town,g);
        if(cost>now->gold){fk_say(w,now,fk_ui(&w->p,"service.poor","You have not got the gold for it."),FK_S_TOPICS);return;}
        w->wish.gold-=(int32_t)cost;sg_bought(q,town,g,cost);w->wish.changed=1;
        fk_say(w,now,fk_ui(&w->p,"goods.bought","It is yours. They pay best for {load} in {market}."),FK_S_TOPICS);return;
    }
    const unsigned cost=fk_cost(w,w->t.folk,s);
    if(cost>now->gold){fk_say(w,now,fk_ui(&w->p,"service.poor","You have not got the gold for it."),FK_S_TOPICS);return;}
    w->wish.gold-=(int32_t)cost;w->wish.changed=1;
    switch(s->kind){
    case FK_V_HEAL:w->wish.heal=3;break;
    case FK_V_MEAL:w->wish.heal=1;w->wish.hours=1;break;
    case FK_V_ROOM:w->wish.heal=3;w->wish.wake=1;break;
    case FK_V_TRAIN:w->s.skill[now->hero%3u][s->arg%FK_SKILLS]+=8u;break;
    case FK_V_SHOP:w->wish.event=s->arg;w->t.stage=FK_S_NONE;return;
    default:break;
    }
    char key[32];snprintf(key,sizeof(key),"done.%s",fk_service_names[s->kind]);
    if(s->kind==FK_V_NEWS&&!now->news[0]){w->wish.gold+=(int32_t)cost;snprintf(key,sizeof(key),"done.nonews");}
    if(s->price)fk_like(w,w->t.folk,1);
    fk_say(w,now,fk_ui(&w->p,key,"There you are."),FK_S_TOPICS);
}
/* The player chose option k of the menu last shown (-1: went away). */
static inline void fk_choose(FkWorld *w,const FkNow *now,int k){
    FkTalk *t=&w->t;
    if(k<0){t->stage=FK_S_NONE;t->tasks=0;return;}
    if(t->stage==FK_S_SERVICE){
        const FkFolk *f=&w->p.folk[t->folk];
        if(k==0)t->stage=FK_S_TOPICS;else if(k==2)t->at=(uint16_t)((t->at+1u)%f->serves);else fk_serve(w,now,&w->p.serve[f->serve+t->at]);
        return;
    }
    if((unsigned)k>=t->items){t->stage=FK_S_NONE;return;}
    if(t->stage==FK_S_TOPICS){
        const unsigned what=t->item[k];
        if(what==254u){t->more=(uint8_t)(t->more+2u);return;}
        if(what==255u){const unsigned n=fk_pick(w,t->folk,now,FK_T_BYE,t->said);if(n!=FK_NONE)fk_go(w,now,n);else t->stage=FK_S_NONE;return;}
        t->more=0;t->said++;
        if(what==FK_T_SERVICE){t->at=0;t->stage=FK_S_SERVICE;return;}
        fk_go(w,now,fk_pick(w,t->folk,now,what,t->said));return;
    }
    const FkNode *n=&w->p.node[t->node];const FkAnswer *a=&w->p.answer[n->answer+t->item[k]];
    if(t->stage==FK_S_TASK){                                /* how the work was done */
        const FkFolk *f=&w->p.folk[t->folk];const unsigned have=fk_level(w->s.skill[now->hero%3u][w->p.job[f->hires].skill%FK_SKILLS]);
        const int good=have>=a->skill;t->quality=(uint8_t)(t->quality+good);t->step++;
        fk_say(w,now,fk_s(&w->p,good||!a->bad?a->good:a->bad),FK_S_NONE);t->then=FK_S_TASK;t->node=FK_NONE;return;
    }
    switch(a->action){
    case FK_A_NEXT:fk_go(w,now,fk_node(&w->p,fk_s(&w->p,a->arg)));break;
    case FK_A_TOPICS:t->stage=FK_S_TOPICS;break;
    case FK_A_ACCEPT:{const FkFolk *f=&w->p.folk[t->folk];
        FkWork *j=f->hires<w->p.jobs?fk_work(w,fk_hash(fk_s(&w->p,w->p.job[f->hires].id)),1):NULL;
        if(!j){fk_say(w,now,fk_ui(&w->p,"job.full","You have too much work already."),FK_S_TOPICS);break;}
        j->on=1;j->boss=f->key;j->hero=(uint8_t)(now->hero%3u);fk_like(w,t->folk,1);
        fk_say(w,now,fk_ui(&w->p,"job.taken","Then it is settled. Ask me when you want to start."),FK_S_TOPICS);break;}
    case FK_A_SHIFT:fk_shift(w,now);break;
    case FK_A_QUIT:{FkWork *j=fk_boss_work(w,&w->p.folk[t->folk]);if(j){j->on=0;j->steady=0;}w->wish.changed=1;
        fk_say(w,now,fk_ui(&w->p,"job.left","As you wish. The door stays open."),FK_S_TOPICS);break;}
    case FK_A_SERVICE:t->at=0;t->stage=w->p.folk[t->folk].serves?FK_S_SERVICE:FK_S_TOPICS;break;
    default:t->stage=FK_S_NONE;
    }
}
/* On a round: is the hero at the next post? Returns the posts left + 1, 0 when nothing changed. */
static inline unsigned fk_patrol(FkWorld *w,unsigned map,int x,int y){
    FkErrand *e=&w->s.errand;if(e->stage!=1u||e->kind!=FK_Q_PATROL||e->boss>=w->p.folks)return 0;
    unsigned posts=0,left=0;int hit=0;const unsigned town=w->p.folk[e->boss].town;
    for(unsigned i=0;i<w->p.places&&posts<8u;i++){const FkPlace *q=&w->p.place[i];if(q->kind!='b'||q->town!=town)continue;
        const int dx=x-(q->x*16+8),dy=y-(q->y*16+8);
        if(!(e->count>>posts&1u)&&q->map==map&&dx*dx+dy*dy<40*40){e->count|=(uint8_t)(1u<<posts);hit=1;}
        left+=!(e->count>>posts&1u);posts++;}
    if(!left){e->stage=2;hit=1;}
    if(!hit)return 0;
    w->wish.changed=1;return left+1u;
}
#endif
