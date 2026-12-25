#ifndef FLXTR_SOM_CHARACTER_H
#define FLXTR_SOM_CHARACTER_H
/* Persons: everybody who lasts has a look of their own (docs/SOM-CHARACTERS.md).
 *
 * A person is a key (who they are: never an actor slot), a seed, a body
 * family, an occupation, a faction, one SomAppearance (the person) and a
 * SomDress per occasion (the clothes): the heroes' own records, drawn by the
 * heroes' own compositor. What nobody changed is made from the seed again
 * whenever it is needed; only differences are stored.
 *
 * The vocabulary (bodies, hair, dyes, occupations, factions, regions, authored
 * people, presets) is data: assets/characters/ *.json, checked and compiled by
 * tools/som_characters.py into the short text read here once, at start.
 * Pure: no WRAM, no I/O, no drawing, no allocation. */
#include <stdarg.h>
#include "som_look_comp.h"
#include "som_wardrobe.h"

#define SOM_CC_TEXT 24u
#define SOM_CC_BODIES 40u
#define SOM_CC_KINDS 32u
#define SOM_CC_HAIRS 64u
#define SOM_CC_REGIONS 16u
#define SOM_CC_SCHEMES 8u
#define SOM_CC_JOBS 32u
#define SOM_CC_FITS 640u
#define SOM_CC_FACTIONS 16u
#define SOM_CC_PEOPLE 256u
#define SOM_CC_PRESETS 32u
#define SOM_CC_LINES (96u*1024u)
#define SOM_CC_NONE 255u
enum { SOM_CT_WORK,SOM_CT_CASUAL,SOM_CT_SLEEP,SOM_CT_FORMAL,SOM_CT_COMBAT,SOM_CT_REGIONAL,SOM_CT_DISGUISE,SOM_CT_COUNT };
static const char *const som_ct_names[SOM_CT_COUNT]={"work","casual","sleep","formal","combat","regional","disguise"};
enum { SOM_PC_VILLAGER,SOM_PC_GENERAL,SOM_PC_FIGHTER,SOM_PC_TEMPLATE,SOM_PC_CLASSES };
static const char *const som_pc_names[SOM_PC_CLASSES]={"villager","general","fighter","template"};
enum { SOM_AGE_CHILD,SOM_AGE_YOUNG,SOM_AGE_ADULT,SOM_AGE_ELDER,SOM_AGES };
static const char *const som_age_names[SOM_AGES]={"child","young","adult","elder"};
enum { SOM_BODY_OWN=3,SOM_BODY_BEAST=4 };          /* SomCBody.who: 0-2 a hero's body, else the game's own picture */
enum { SOM_TONE_OWN,SOM_TONE_MAIN,SOM_TONE_SECOND,SOM_TONE_ACCENT,SOM_TONE_LEATHER,SOM_TONE_METAL,SOM_TONE_DARK,SOM_TONE_LIGHT,SOM_TONES };
static const char *const som_tone_names[SOM_TONES]={"own","main","second","accent","leather","metal","dark","light"};
enum { SOM_STYLE_PLAIN,SOM_STYLE_NEAT,SOM_STYLE_BRIGHT,SOM_STYLE_WORN,SOM_STYLES_N };
static const char *const som_style_names[SOM_STYLES_N]={"plain","neat","bright","worn"};

typedef struct { char id[SOM_CC_TEXT];uint8_t who,kind,builds,styles;char role[16];uint32_t slots,channels; } SomCBody;
typedef struct { uint8_t kind,sex,age,job;struct{uint8_t body,weight;}may[4]; } SomCKind;   /* sex 1 man, 2 woman; job NONE: by region */
typedef struct { char hair[SOM_LOOK_ID];uint8_t sex,ages,hat; } SomCHair;     /* hat 1: a hat of one's own, 2: a helmet, only with a uniform */
typedef struct { char id[SOM_CC_TEXT];uint16_t map[24];uint8_t maps,schemes,skins,coats;uint32_t scheme[SOM_CC_SCHEMES][3],skin[6],hair[10];uint8_t job[8],weight[8],jobs,faction; } SomCRegion;
typedef struct { char id[SOM_CC_TEXT];uint8_t like,uniform,wealth[2],build[4],builds,faction; } SomCJob;   /* like: whose clothes it has where it names none */
#define SOM_CC_OF_REGION 128u              /* SomCFit.job: 128 + a region, its own dress */
typedef struct { uint8_t job,ctx,slot,role,sex,poor,rich,n;char asset[8][SOM_LOOK_ID]; } SomCFit;    /* asset "-": nothing there; sex 3: anybody */
typedef struct { char id[SOM_CC_TEXT];uint32_t main,second,accent;struct{uint8_t slot,from,side;char asset[SOM_LOOK_ID];}mark[6];uint8_t marks; } SomCFaction;
typedef struct { char id[32],name[16];uint8_t cls,n;uint32_t key[4];uint32_t text; } SomCPerson;    /* text: its lines in l->line */
typedef struct { char id[SOM_CC_TEXT];uint32_t text; } SomCPreset;
typedef struct {
    SomCBody body[SOM_CC_BODIES];SomCKind kind[SOM_CC_KINDS];SomCHair hair[SOM_CC_HAIRS];SomCRegion region[SOM_CC_REGIONS];
    SomCJob job[SOM_CC_JOBS];SomCFit fit[SOM_CC_FITS];SomCFaction faction[SOM_CC_FACTIONS];SomCPerson person[SOM_CC_PEOPLE];SomCPreset preset[SOM_CC_PRESETS];
    unsigned bodies,kinds,hairs,regions,jobs,fits,factions,people,presets,errors;
    uint32_t grey[3],leather[5],metal[3],eyes[8];
    char line[SOM_CC_LINES];unsigned used;char note[96];
} SomCast;

/* Somebody. */
typedef struct {
    uint32_t key,seed;char id[32],name[16];
    uint8_t cls,body,job,faction,region,age,sex,wealth,style,rank,kind;
    uint8_t outfit;                       /* 0: as the occasion asks, n: always occasion n-1 */
    SomAppearance look;                   /* the person: no clothes in it */
    SomDress dress[SOM_CT_COUNT];
} SomCharacter;
/* What is known before the look is made. Fields at NONE follow from the rest. */
typedef struct {
    uint32_t key,seed;uint8_t cls,kind,body,job,faction,age,rank,scars;uint16_t map,record;
    float confidence;const char *name;
} SomCharSpec;

static inline uint32_t som_cc_mix(uint32_t a,uint32_t b){
    uint32_t h=a*0x9E3779B9u^(b+0x7F4A7C15u)*0x85EBCA6Bu;
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;return h^h>>15;
}
static inline uint32_t som_char_seed(uint32_t key,unsigned cls){const uint32_t s=som_cc_mix(key,0x53454544u+cls);return s?s:1u;}
#define SOM_CC_INDEX(name,list,count) static inline unsigned name(const SomCast *c,const char *id){\
    for(unsigned i=0;i<c->count;i++){if(!strcmp(c->list[i].id,id))return i;}\
    return SOM_CC_NONE;}
SOM_CC_INDEX(som_cast_body,body,bodies)
SOM_CC_INDEX(som_cast_region,region,regions)
SOM_CC_INDEX(som_cast_job,job,jobs)
SOM_CC_INDEX(som_cast_faction,faction,factions)
SOM_CC_INDEX(som_cast_preset,preset,presets)
#undef SOM_CC_INDEX
static inline const SomCKind *som_cast_kind(const SomCast *c,unsigned kind){
    for(unsigned i=0;i<c->kinds;i++)if(c->kind[i].kind==kind)return &c->kind[i];
    return NULL;
}
/* the picture the game itself has for a kind, as a body */
static inline unsigned som_cast_own_body(const SomCast *c,unsigned kind){
    for(unsigned i=0;i<c->bodies;i++)if(c->body[i].who==SOM_BODY_OWN&&c->body[i].kind==kind)return i;
    return SOM_CC_NONE;
}
static inline unsigned som_cast_region_of(const SomCast *c,unsigned map){
    for(unsigned r=0;r<c->regions;r++)for(unsigned i=0;i<c->region[r].maps;i++)if(c->region[r].map[i]==map)return r;
    return c->regions?som_cc_mix(map>>3,0x524547u)%c->regions:SOM_CC_NONE;      /* an unlisted map: with its neighbours */
}

/* ---- the compiled text ---------------------------------------------------- */
static inline int som_cc_hex(const char *s,uint32_t *v){unsigned x=0;if(strlen(s)!=6u||sscanf(s,"%x",&x)!=1)return 0;*v=x;return 1;}
static inline unsigned som_cc_words(char *s,char *w[],unsigned most){
    unsigned n=0;
    for(char *p=s;*p&&n<most;){while(*p==' ')*p++=0;if(!*p)break;w[n++]=p;while(*p&&*p!=' ')p++;}
    return n;
}
static inline int som_cast_keep(SomCast *c,const char *s){
    const size_t n=strlen(s);
    if(c->used+n+2u>=SOM_CC_LINES)return 0;
    memcpy(c->line+c->used,s,n);c->used+=(unsigned)n;c->line[c->used++]='\n';c->line[c->used]=0;return 1;
}
/* Reads one pack; more may follow (a later person or preset of the same id wins). Returns lines understood. */
static inline unsigned som_cast_parse(SomCast *c,const char *text){
    unsigned good=0,line_no=0;int headed=0,keep=0;
#define SOM_CC_BAD(what) do{c->errors++;if(!c->note[0])snprintf(c->note,sizeof(c->note),"line %u: %s",line_no,what);}while(0)
#define SOM_CC_NAME(dst,src) snprintf(dst,sizeof(dst),"%.*s",(int)sizeof(dst)-1,src)
    for(const char *p=text;p&&*p;){
        const char *eol=strchr(p,'\n');const size_t len=eol?(size_t)(eol-p):strlen(p);
        char s[420],whole[420];char *w[40];
        const char *at=p;p=eol?eol+1:p+len;line_no++;
        if(!len||at[0]=='#')continue;
        if(len>=sizeof(s)){SOM_CC_BAD("too long");continue;}
        memcpy(s,at,len);s[len]=0;if(s[len-1u]=='\r')s[len-1u]=0;
        strcpy(whole,s);
        const unsigned n=som_cc_words(s,w,40u);
        if(!n)continue;
        if(!headed){if(n<2u||strcmp(w[0],"som-cast")||strcmp(w[1],"1")){SOM_CC_BAD("not a som-cast 1 text");return 0;}headed=1;continue;}
        if(keep){                                   /* a person's or a preset's own lines */
            if(!som_cast_keep(c,whole)){SOM_CC_BAD("no room");return good;}
            if(!strcmp(w[0],"endperson")){keep=0;good++;}
            continue;
        }
        if(!strcmp(w[0],"body")&&n>=8u&&c->bodies<SOM_CC_BODIES){       /* body ID WHO KIND ROLE SLOTS CHANNELS FLAGS */
            SomCBody *b=&c->body[c->bodies];memset(b,0,sizeof(*b));SOM_CC_NAME(b->id,w[1]);
            unsigned kind=0,sl=0,ch=0,fl=0;sscanf(w[3],"%x",&kind);
            if(sscanf(w[5],"%x",&sl)!=1||sscanf(w[6],"%x",&ch)!=1||sscanf(w[7],"%x",&fl)!=1||atoi(w[2])>4){SOM_CC_BAD("body");continue;}
            b->who=(uint8_t)atoi(w[2]);b->kind=(uint8_t)kind;b->slots=sl;b->channels=ch;b->builds=fl&1u;b->styles=fl>>1&1u;
            if(strcmp(w[4],"-"))SOM_CC_NAME(b->role,w[4]);
            c->bodies++;
        }else if(!strcmp(w[0],"kind")&&n>=5u&&c->kinds<SOM_CC_KINDS){   /* kind HEX SEX AGE JOB BODY WEIGHT.. */
            SomCKind *k=&c->kind[c->kinds];memset(k,0,sizeof(*k));unsigned v=0;sscanf(w[1],"%x",&v);k->kind=(uint8_t)v;
            k->sex=(uint8_t)atoi(w[2]);k->age=(uint8_t)atoi(w[3]);k->job=(uint8_t)som_cast_job(c,w[4]);
            for(unsigned i=5,q=0;i+1u<n&&q<4u;i+=2u,q++){
                k->may[q].body=(uint8_t)som_cast_body(c,w[i]);k->may[q].weight=(uint8_t)atoi(w[i+1u]);if(k->may[q].body==SOM_CC_NONE)SOM_CC_BAD("kind: no such body");}
            c->kinds++;
        }else if(!strcmp(w[0],"hair")&&n>=5u&&c->hairs<SOM_CC_HAIRS){   /* hair STYLE SEX AGES HAT */
            SomCHair *h=&c->hair[c->hairs++];memset(h,0,sizeof(*h));SOM_CC_NAME(h->hair,w[1]);
            h->sex=(uint8_t)atoi(w[2]);h->ages=(uint8_t)atoi(w[3]);h->hat=(uint8_t)atoi(w[4]);
        }else if(!strcmp(w[0],"shades")&&n>=3u){                          /* shades grey|leather|metal|eyes RGB.. */
            uint32_t *to=!strcmp(w[1],"grey")?c->grey:!strcmp(w[1],"leather")?c->leather:!strcmp(w[1],"metal")?c->metal:!strcmp(w[1],"eyes")?c->eyes:NULL;
            const unsigned most=!strcmp(w[1],"leather")?5u:!strcmp(w[1],"eyes")?8u:3u;
            if(!to||n-2u!=most){SOM_CC_BAD("shades");continue;}
            for(unsigned i=0;i<most;i++)if(!som_cc_hex(w[2u+i],&to[i]))SOM_CC_BAD("colour");
        }else if(!strcmp(w[0],"region")&&n>=2u&&c->regions<SOM_CC_REGIONS){
            SomCRegion *r=&c->region[c->regions++];memset(r,0,sizeof(*r));SOM_CC_NAME(r->id,w[1]);r->faction=SOM_CC_NONE;
        }else if(!strcmp(w[0],"faction")&&n>=5u&&c->factions<SOM_CC_FACTIONS){
            SomCFaction *f=&c->faction[c->factions];memset(f,0,sizeof(*f));SOM_CC_NAME(f->id,w[1]);
            if(!som_cc_hex(w[2],&f->main)||!som_cc_hex(w[3],&f->second)||!som_cc_hex(w[4],&f->accent)){SOM_CC_BAD("faction colours");continue;}
            c->factions++;
        }else if(!strcmp(w[0],"job")&&n>=7u&&c->jobs<SOM_CC_JOBS){      /* job ID LIKE UNIFORM POOR RICH FACTION BUILD.. */
            SomCJob *j=&c->job[c->jobs++];memset(j,0,sizeof(*j));SOM_CC_NAME(j->id,w[1]);j->like=(uint8_t)som_cast_job(c,w[2]);j->uniform=(uint8_t)atoi(w[3]);
            j->wealth[0]=(uint8_t)atoi(w[4]);j->wealth[1]=(uint8_t)atoi(w[5]);j->faction=(uint8_t)som_cast_faction(c,w[6]);
            for(unsigned i=7;i<n&&j->builds<4u;i++)j->build[j->builds++]=(uint8_t)atoi(w[i]);
        }else if(!strcmp(w[0],"mark")&&n>=6u&&som_cast_faction(c,w[1])!=SOM_CC_NONE){       /* mark FACTION FROM SLOT ASSET SIDE */
            SomCFaction *f=&c->faction[som_cast_faction(c,w[1])];const int slot=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,w[3]);
            if(slot<0||f->marks>=6u||!som_look_id_ok(w[4])){SOM_CC_BAD("mark");continue;}
            f->mark[f->marks].slot=(uint8_t)slot;f->mark[f->marks].from=(uint8_t)atoi(w[2]);f->mark[f->marks].side=(uint8_t)atoi(w[5]);SOM_CC_NAME(f->mark[f->marks].asset,w[4]);f->marks++;
        }else if(!strcmp(w[0],"in")&&n>=4u&&som_cast_region(c,w[1])!=SOM_CC_NONE){          /* in REGION WHAT .. */
            SomCRegion *r=&c->region[som_cast_region(c,w[1])];
            if(!strcmp(w[2],"maps"))for(unsigned i=3;i<n&&r->maps<24u;i++)r->map[r->maps++]=(uint16_t)atoi(w[i]);
            else if(!strcmp(w[2],"scheme")&&n==6u&&r->schemes<SOM_CC_SCHEMES){uint32_t *q=r->scheme[r->schemes++];if(!som_cc_hex(w[3],q)||!som_cc_hex(w[4],q+1)||!som_cc_hex(w[5],q+2))SOM_CC_BAD("scheme");}
            else if(!strcmp(w[2],"skin"))for(unsigned i=3;i<n&&r->skins<6u;i++){if(!som_cc_hex(w[i],&r->skin[r->skins++]))SOM_CC_BAD("skin");}
            else if(!strcmp(w[2],"hair"))for(unsigned i=3;i<n&&r->coats<10u;i++){if(!som_cc_hex(w[i],&r->hair[r->coats++]))SOM_CC_BAD("hair colour");}
            else if(!strcmp(w[2],"jobs"))for(unsigned i=3;i+1u<n&&r->jobs<8u;i+=2u){r->job[r->jobs]=(uint8_t)som_cast_job(c,w[i]);r->weight[r->jobs]=(uint8_t)atoi(w[i+1u]);if(r->job[r->jobs++]==SOM_CC_NONE)SOM_CC_BAD("region job");}
            else if(!strcmp(w[2],"faction"))r->faction=(uint8_t)som_cast_faction(c,w[3]);
            else SOM_CC_BAD("region line");
        }else if(!strcmp(w[0],"fit")&&n>=9u&&c->fits<SOM_CC_FITS){      /* fit JOB|@REGION CTX SLOT TONE SEX POOR RICH ASSET.. */
            SomCFit *f=&c->fit[c->fits];memset(f,0,sizeof(*f));
            const int ctx=som_look_name_index(som_ct_names,SOM_CT_COUNT,w[2]),slot=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,w[3]),role=som_look_name_index(som_tone_names,SOM_TONES,w[4]);
            const unsigned of=w[1][0]=='@'?som_cast_region(c,w[1]+1):som_cast_job(c,w[1]);
            f->job=(uint8_t)(of!=SOM_CC_NONE&&w[1][0]=='@'?SOM_CC_OF_REGION+of:of);
            if(of==SOM_CC_NONE||ctx<0||slot<0||role<0){SOM_CC_BAD("fit");continue;}
            f->ctx=(uint8_t)ctx;f->slot=(uint8_t)slot;f->role=(uint8_t)role;f->sex=(uint8_t)atoi(w[5]);f->poor=(uint8_t)atoi(w[6]);f->rich=(uint8_t)atoi(w[7]);
            for(unsigned i=8;i<n&&f->n<8u;i++)SOM_CC_NAME(f->asset[f->n++],w[i]);
            c->fits++;
        }else if(!strcmp(w[0],"person")&&n>=5u){                          /* person ID NAME CLASS KEY.. ; lines ; endperson */
            unsigned at_=0;while(at_<c->people&&strcmp(c->person[at_].id,w[1]))at_++;
            if(at_>=SOM_CC_PEOPLE){SOM_CC_BAD("too many people");keep=1;continue;}
            SomCPerson *q=&c->person[at_];if(at_==c->people)c->people++;
            memset(q,0,sizeof(*q));SOM_CC_NAME(q->id,w[1]);SOM_CC_NAME(q->name,w[2]);
            const int cls=som_look_name_index(som_pc_names,SOM_PC_CLASSES,w[3]);q->cls=(uint8_t)(cls<0?0:cls);
            for(unsigned i=4;i<n&&q->n<4u;i++){unsigned v=0;if(sscanf(w[i],"%x",&v)==1)q->key[q->n++]=v;}
            q->text=c->used;keep=1;continue;
        }else if(!strcmp(w[0],"preset")&&n>=2u&&c->presets<SOM_CC_PRESETS){
            unsigned at_=som_cast_preset(c,w[1]);if(at_==SOM_CC_NONE)at_=c->presets++;
            SOM_CC_NAME(c->preset[at_].id,w[1]);c->preset[at_].text=c->used;keep=1;continue;
        }else{SOM_CC_BAD("not understood");continue;}
        good++;
    }
    return good;
}

/* ---- differences: "colour CH RGB|none", "item SLOT ID|none SIDE [RGB]", "hair", "skin", "dress CTX".. ---- */
static inline SomLookColour som_cc_rgb(uint32_t c){return (SomLookColour){1,(uint8_t)(c>>16),(uint8_t)(c>>8),(uint8_t)c};}
static inline int som_dress_slot_of(unsigned slot){for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(som_dress_slots[i]==slot)return (int)i;return -1;}
static inline int som_dress_channel_of(unsigned ch){for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)if(som_dress_channels[i]==ch)return (int)i;return -1;}
/* One line onto somebody. ctx: the occasion later clothes lines are for. 1: understood. */
static inline int som_char_line(SomCharacter *p,const char *line,unsigned *ctx){
    char k[16]="",a[32]="",b[32]="",d[32]="",e[32]="";
    const int n=sscanf(line,"%15s %31s %31s %31s %31s",k,a,b,d,e);
    if(n<2)return 0;
    if(!strcmp(k,"dress")){                       /* dress CTX on|off */
        const int i=som_look_name_index(som_ct_names,SOM_CT_COUNT,a);if(i<0)return 0;
        *ctx=(unsigned)i;SomDress *q=&p->dress[i];
        if(n>2&&!strcmp(b,"off"))memset(q,0,sizeof(*q));
        else if(n>2&&!strcmp(b,"new")){memset(q,0,sizeof(*q));q->set=1;}
        else q->set=1;
        return 1;
    }
    if(!strcmp(k,"hair")&&som_look_id_ok(a)){som_look_id_set(p->look.hair,a);return 1;}
    if(!strcmp(k,"skin")){p->look.skin=(uint8_t)(atoi(a)&7);return 1;}
    if(!strcmp(k,"hair_colour")){p->look.hair_colour=(uint8_t)(atoi(a)&31);return 1;}
    if(!strcmp(k,"build")){const int v=atoi(a);if(v<0||v>=(int)SOM_BUILDS)return 0;p->look.build=(uint8_t)v;return 1;}
    if(!strcmp(k,"shape")){int v[SOM_SH_COUNT];
        if(sscanf(line,"%*s %d %d %d %d %d %d %d",v,v+1,v+2,v+3,v+4,v+5,v+6)!=(int)SOM_SH_COUNT)return 0;
        for(unsigned i=0;i<SOM_SH_COUNT;i++)p->look.shape[i]=(int8_t)(v[i]<-4?-4:v[i]>4?4:v[i]);
        return 1;}
    if(!strcmp(k,"colour")&&n>=3){
        const int ch=som_look_name_index(som_look_channel_names,SOM_LC_COUNT,a);if(ch<0)return 0;
        const int at=som_dress_channel_of((unsigned)ch);
        SomLookColour *to=at<0?&p->look.colour[ch]:&p->dress[*ctx].colour[at];
        if(!strcmp(b,"none")){memset(to,0,sizeof(*to));return 1;}
        return som_look_rgb_parse(b,to);
    }
    if(!strcmp(k,"item")&&n>=3){
        const int slot=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,a);if(slot<0)return 0;
        const int at=som_dress_slot_of((unsigned)slot);
        SomLookItem *to=at<0?&p->look.item[slot]:&p->dress[*ctx].item[at];
        memset(to,0,sizeof(*to));
        if(!strcmp(b,"none"))return 1;
        const int side=n>=4?som_look_name_index(som_look_side_names,SOM_SIDES,d):0;
        if(side<0||!som_look_id_ok(b))return 0;
        som_look_id_set(to->id,b);to->side=(uint8_t)side;
        if(n>=5)(void)som_look_rgb_parse(e,&to->colour);
        return 1;
    }
    return 0;
}
/* Lines up to "endperson" (or the end). What concerns the making of the person goes to `spec`, the rest onto p; either may be NULL. */
static inline void som_char_lines(const SomCast *c,const char *text,SomCharSpec *spec,SomCharacter *p){
    unsigned ctx=SOM_CT_WORK;
    while(text&&*text){
        const char *eol=strchr(text,'\n');const size_t len=eol?(size_t)(eol-text):strlen(text);
        char s[160],k[16]="",a[32]="";
        if(len<sizeof(s)){
            memcpy(s,text,len);s[len]=0;
            if(!strncmp(s,"endperson",9))return;
            if(sscanf(s,"%15s %31s",k,a)==2){
                unsigned v=0;
                if(!strcmp(k,"seed")){if(spec&&sscanf(a,"%x",&v)==1&&v)spec->seed=v;}
                else if(!strcmp(k,"body")){if(spec)spec->body=(uint8_t)som_cast_body(c,a);}
                else if(!strcmp(k,"job")){if(spec)spec->job=(uint8_t)som_cast_job(c,a);}
                else if(!strcmp(k,"faction")){if(spec)spec->faction=(uint8_t)som_cast_faction(c,a);}
                else if(!strcmp(k,"age")){const int i=som_look_name_index(som_age_names,SOM_AGES,a);if(spec&&i>=0)spec->age=(uint8_t)i;}
                else if(!strcmp(k,"wear")){const int i=som_look_name_index(som_ct_names,SOM_CT_COUNT,a);if(p)p->outfit=(uint8_t)(i+1);}
                else if(p)(void)som_char_line(p,s,&ctx);
            }
        }
        text=eol?eol+1:text+len;
    }
}

/* ---- the generator --------------------------------------------------------- */
static inline uint32_t som_cc_soft(uint32_t c,unsigned style,float confidence){
    int r=(int)(c>>16&255u),g=(int)(c>>8&255u),b=(int)(c&255u);const int y=(r*77+g*150+b*29)>>8;
    const int keep=style==SOM_STYLE_WORN?170:style==SOM_STYLE_PLAIN||confidence<0.4f?205:style==SOM_STYLE_BRIGHT?296:256;
    int *v[3]={&r,&g,&b};
    for(unsigned i=0;i<3u;i++){*v[i]=y+(*v[i]-y)*keep/256;*v[i]=*v[i]<0?0:*v[i]>255?255:*v[i];}
    return (uint32_t)r<<16|(uint32_t)g<<8|(uint32_t)b;
}
/* The n-th of `count`: neighbours of one map never get the same one while there are enough
 * (their records differ and the stride shares no factor with the count). */
static inline unsigned som_cc_turn(uint32_t home,uint32_t turn,unsigned count){
    static const uint8_t stride[]={7,11,5,13,17,3,1};
    if(count<2u)return 0;
    for(unsigned i=0;i<sizeof(stride);i++){unsigned a=stride[i],b=count;while(b){const unsigned t=a%b;a=b;b=t;}if(a==1u)return (home+turn*stride[i])%count;}
    return (home+turn)%count;
}
static inline int som_cc_fits(const SomCast *c,const SomLookLibrary *lib,unsigned body,unsigned slot,const char *asset){
    const int i=som_look_find(lib,asset);
    return i>=0&&lib->asset[i].slot==slot&&(c->body[body].slots>>slot&1u)&&(c->body[body].who>2u||(lib->asset[i].bodies>>c->body[body].who&1u));
}
/* Everybody's look, the same every time. */
static inline void som_char_make(const SomCast *c,const SomLookLibrary *lib,const SomCharSpec *in,SomCharacter *p){
    SomCharSpec s=*in;
    memset(p,0,sizeof(*p));som_appearance_init(&p->look);
    if(!c->bodies||!c->jobs||!c->regions)return;
    const SomCKind *k=som_cast_kind(c,s.kind);
    const uint32_t own=som_char_seed(s.key,s.cls);
    if(!s.seed)s.seed=own;
    const uint32_t h=som_cc_mix(s.seed,0x4C4Bu),g=som_cc_mix(s.seed,0x5745u),q=som_cc_mix(s.seed,0x464Du);
    const uint32_t home=som_cc_mix(s.map,0x5649u);
    const uint32_t turn=s.seed==own&&s.cls==SOM_PC_VILLAGER?s.record:s.seed==own&&s.cls!=SOM_PC_GENERAL?s.key&0xFFu:som_cc_mix(s.seed,0x5455u)>>4;
    p->key=s.key;p->seed=s.seed;p->cls=s.cls;p->kind=s.kind;p->rank=s.rank;
    p->region=(uint8_t)som_cast_region_of(c,s.map);
    const SomCRegion *r=&c->region[p->region%c->regions];
    p->age=s.age!=SOM_CC_NONE?s.age:k?k->age:SOM_AGE_ADULT;p->sex=k?k->sex:(uint8_t)(1u+(h>>27&1u));
    /* the body: one of those this kind may have */
    p->body=s.body;
    if(p->body==SOM_CC_NONE||p->body>=c->bodies){
        p->body=SOM_CC_NONE;
        unsigned all=0;for(unsigned i=0;k&&i<4u;i++)all+=k->may[i].weight;
        if(all){unsigned v=som_cc_turn(home>>5,turn,all);for(unsigned i=0;i<4u;i++){if(v<k->may[i].weight){p->body=k->may[i].body;break;}v-=k->may[i].weight;}}
        if(p->body==SOM_CC_NONE)p->body=(uint8_t)som_cast_own_body(c,s.kind);
        if(p->body==SOM_CC_NONE)p->body=(uint8_t)som_cast_body(c,s.cls==SOM_PC_GENERAL||s.cls==SOM_PC_FIGHTER?"beast.common":p->sex==2u?"human.woman":"human.man");
    }
    if(p->body>=c->bodies)p->body=0;
    const SomCBody *b=&c->body[p->body];
    if(b->who<2u)p->sex=(uint8_t)(b->who+1u);
    /* what they do, whom they belong to */
    p->job=s.job!=SOM_CC_NONE&&s.job<c->jobs?s.job:k?k->job:SOM_CC_NONE;
    if(p->job==SOM_CC_NONE){
        unsigned all=0;for(unsigned i=0;i<r->jobs;i++)all+=r->weight[i];
        unsigned v=all?som_cc_turn(home>>9,turn,all):0u;
        for(unsigned i=0;i<r->jobs;i++){if(v<r->weight[i]){p->job=r->job[i];break;}v-=r->weight[i];}
    }
    if(p->job>=c->jobs)p->job=0;
    const SomCJob *j=&c->job[p->job];
    p->faction=s.faction!=SOM_CC_NONE&&s.faction<c->factions?s.faction:j->faction!=SOM_CC_NONE?j->faction:r->faction;
    p->wealth=(uint8_t)(j->wealth[0]+(j->wealth[1]>j->wealth[0]?(h>>8)%(unsigned)(j->wealth[1]-j->wealth[0]+1u):0u));
    p->style=(uint8_t)((h>>12)%SOM_STYLES_N);
    if(p->wealth>2u&&p->style==SOM_STYLE_WORN)p->style=SOM_STYLE_NEAT;
    /* the person */
    SomAppearance *a=&p->look;
    const uint32_t coat=p->age==SOM_AGE_ELDER?c->grey[(g>>3)%3u]:r->coats?r->hair[som_cc_turn(home>>3,turn,r->coats)]:0x6A4024u;
    if(b->channels>>SOM_LC_HAIR&1u)a->colour[SOM_LC_HAIR]=som_cc_rgb(coat);
    if((b->channels>>SOM_LC_SKIN&1u)&&r->skins&&(b->who<3u||(q&1u)))a->colour[SOM_LC_SKIN]=som_cc_rgb(r->skin[som_cc_turn(home>>7,turn+(q>>9&1u),r->skins)]);
    if(b->channels>>SOM_LC_EYES&1u)a->colour[SOM_LC_EYES]=som_cc_rgb(c->eyes[(q>>5)%8u]);
    if(b->builds&&j->builds)a->build=(uint8_t)(j->build[(q>>8)%j->builds]%SOM_BUILDS);
    if(b->styles){                                            /* a hairstyle for this body and age */
        unsigned fit[SOM_CC_HAIRS],n=0;
        for(unsigned i=0;i<c->hairs;i++)if((c->hair[i].sex&p->sex)&&(c->hair[i].ages>>p->age&1u)&&(!c->hair[i].hat||c->hair[i].hat==(j->uniform?2u:1u)))fit[n++]=i;
        if(n)som_look_id_set(a->hair,c->hair[fit[som_cc_turn(home>>11,turn,n)]].hair);
    }
    #define SOM_CC_PUT(where,name,tint,left) do{if(som_cc_fits(c,lib,p->body,where,name)){SomLookItem *t_=&a->item[where];\
        som_look_id_set(t_->id,name);t_->side=(uint8_t)(left);if(tint)t_->colour=som_cc_rgb(tint);}}while(0)
    const unsigned face=som_cc_turn(home>>13,turn,30u);        /* 2 x 3 x 5: brows, beard, eyes together */
    if(face%2u)SOM_CC_PUT(SOM_LS_BROWS,q>>12&1u?"brow.strong":"brow.arched",0u,0u);
    if(p->sex==1u&&p->age>=SOM_AGE_ADULT)switch(p->age==SOM_AGE_ELDER?1u+face%2u:face%6u){
        case 1u:SOM_CC_PUT(SOM_LS_BEARD,"beard.full",0u,0u);break;
        case 2u:SOM_CC_PUT(SOM_LS_BEARD,"beard.short",0u,0u);break;
        case 3u:SOM_CC_PUT(SOM_LS_BEARD,"beard.moustache",0u,0u);break;
        default:break;}
    switch(face%5u){
        case 1u:SOM_CC_PUT(SOM_LS_EYES,"eyes.narrow",0u,0u);break;
        case 2u:SOM_CC_PUT(SOM_LS_EYES,p->sex==2u?"eyes.lashes":"eyes.sharp",0u,0u);break;
        case 3u:SOM_CC_PUT(SOM_LS_EYES,"eyes.wide",0u,0u);break;
        default:break;}
    if((q>>16)%5u==0u)SOM_CC_PUT(SOM_LS_EAR,q>>20&1u?"ear.stud":"ear.hoop",0u,q>>21&1u);
    if(p->sex==2u&&b->who<3u&&(q>>22)%4u==0u)SOM_CC_PUT(SOM_LS_ORNAMENT,q>>25&1u?"orn.ribbon":"orn.clip",r->scheme[turn%(r->schemes?r->schemes:1u)][2],q>>26&1u);
    if(s.scars)SOM_CC_PUT(SOM_LS_SCAR,s.scars>2u||(q&8u)?"scar.eye":"scar.cheek",0u,q>>4&1u);
    /* the clothes: one colour scheme for all of them */
    static const uint32_t plain[3]={0x7A5C40u,0x5A6470u,0xC49A3Cu};
    const uint32_t *scheme=r->schemes?r->scheme[som_cc_turn(home>>17,turn,r->schemes)]:plain;
    const SomCFaction *f=p->faction<c->factions?&c->faction[p->faction]:NULL;
    const int inuniform=f&&(j->uniform||s.cls==SOM_PC_GENERAL||s.cls==SOM_PC_FIGHTER);
    uint32_t tone[SOM_TONES];
    for(unsigned i=0;i<SOM_TONES;i++)tone[i]=0;
    tone[SOM_TONE_LEATHER]=c->leather[(g>>5)%5u];tone[SOM_TONE_METAL]=c->metal[(g>>9)%3u];tone[SOM_TONE_DARK]=0x3A3640u;tone[SOM_TONE_LIGHT]=0xD8D0BCu;
    for(unsigned ctx=0;ctx<SOM_CT_COUNT;ctx++){
        SomDress *d=&p->dress[ctx];
        const int uniform=inuniform&&(ctx==SOM_CT_WORK||ctx==SOM_CT_COMBAT||ctx==SOM_CT_FORMAL||s.cls!=SOM_PC_VILLAGER);
        const unsigned off=ctx==SOM_CT_CASUAL?1u:0u;            /* off duty: the same colours the other way round */
        tone[SOM_TONE_MAIN]=uniform?f->main:som_cc_soft(scheme[off],p->style,s.confidence);
        tone[SOM_TONE_SECOND]=uniform?f->second:som_cc_soft(scheme[off^1u],p->style,s.confidence);
        tone[SOM_TONE_ACCENT]=uniform?f->accent:scheme[2];
        /* whose clothes: the region's own, the job's, or those of the job it is like */
        unsigned from=ctx==SOM_CT_REGIONAL?SOM_CC_OF_REGION+p->region:p->job;int has=0;
        for(unsigned step=0;step<4u&&!has;step++){
            for(unsigned i=0;i<c->fits&&!has;i++)has=c->fit[i].job==from&&c->fit[i].ctx==ctx;
            if(!has)from=from>=SOM_CC_OF_REGION?p->job:from<c->jobs?c->job[from].like:SOM_CC_NONE;
        }
        for(unsigned i=0;has&&i<c->fits;i++){
            const SomCFit *t=&c->fit[i];
            if(t->job!=from||!(t->sex&p->sex)||t->ctx!=ctx||p->wealth<t->poor||p->wealth>t->rich||!t->n)continue;
            const char *id=t->asset[som_cc_mix(s.seed,0x100u*ctx+t->slot)%t->n];
            const int at=som_dress_slot_of(t->slot);
            d->set=1;
            if(at<0||id[0]=='-'||!som_cc_fits(c,lib,p->body,t->slot,id))continue;
            som_look_id_set(d->item[at].id,id);d->item[at].side=(uint8_t)(g>>28&1u);
            memset(&d->item[at].colour,0,sizeof(SomLookColour));
            if(t->role!=SOM_TONE_OWN)d->item[at].colour=som_cc_rgb(tone[t->role]);
        }
        if(!d->set)continue;
        /* whatever of the body's own cloth still shows goes with it */
        static const struct{uint8_t ch,role;}under[]={{SOM_LC_UPPER,SOM_TONE_MAIN},{SOM_LC_SLEEVES,SOM_TONE_MAIN},{SOM_LC_LOWER,SOM_TONE_SECOND},{SOM_LC_FEET,SOM_TONE_LEATHER},{SOM_LC_HEADWEAR,SOM_TONE_ACCENT}};
        for(unsigned i=0;i<sizeof(under)/sizeof(under[0]);i++){const int at=som_dress_channel_of(under[i].ch);if(at>=0&&(b->channels>>under[i].ch&1u))d->colour[at]=som_cc_rgb(tone[under[i].role]);}
        for(unsigned i=0;uniform&&i<f->marks;i++)if(s.rank>=f->mark[i].from&&som_cc_fits(c,lib,p->body,f->mark[i].slot,f->mark[i].asset)){
            const int at=som_dress_slot_of(f->mark[i].slot);
            SomLookItem *to=at>=0?&d->item[at]:&a->item[f->mark[i].slot];
            memset(to,0,sizeof(*to));som_look_id_set(to->id,f->mark[i].asset);to->side=f->mark[i].side;to->colour=som_cc_rgb(tone[SOM_TONE_ACCENT]);
        }
    }
    #undef SOM_CC_PUT
    if(s.name)snprintf(p->name,sizeof(p->name),"%.15s",s.name);
}
static inline const SomCPerson *som_cast_person(const SomCast *c,uint32_t key,unsigned cls){
    for(unsigned i=0;i<c->people;i++)if(c->person[i].cls==cls)for(unsigned q=0;q<c->person[i].n;q++)if(c->person[i].key[q]==key)return &c->person[i];
    return NULL;
}
/* Made from the seed, then what an author wrote, then what was changed in this save. */
static inline void som_char_resolve(const SomCast *c,const SomLookLibrary *lib,SomCharSpec s,const char *changes,SomCharacter *p){
    const SomCPerson *who=som_cast_person(c,s.key,s.cls);const char *authored=who?c->line+who->text:NULL;
    if(who)s.key=who->key[0];                                 /* one person under several records: one look */
    som_char_lines(c,authored,&s,NULL);som_char_lines(c,changes,&s,NULL);
    if(who&&!s.name)s.name=who->name;
    som_char_make(c,lib,&s,p);
    som_char_lines(c,authored,NULL,p);som_char_lines(c,changes,NULL,p);
    if(who)snprintf(p->id,sizeof(p->id),"%.31s",who->id);
    else snprintf(p->id,sizeof(p->id),"%s.%06x",som_pc_names[p->cls%SOM_PC_CLASSES],(unsigned)p->key);
}
/* What they wear on an occasion, as one look: what every renderer draws. */
static inline unsigned som_char_wearing(const SomCharacter *p,unsigned occasion){
    unsigned ctx=p->outfit&&p->outfit<=SOM_CT_COUNT?p->outfit-1u:occasion;
    if(ctx>=SOM_CT_COUNT||!p->dress[ctx].set)ctx=p->dress[SOM_CT_WORK].set?SOM_CT_WORK:SOM_CT_CASUAL;
    return ctx;
}
static inline void som_char_look(const SomCharacter *p,unsigned occasion,SomAppearance *out){
    *out=p->look;
    if(p->dress[som_char_wearing(p,occasion)].set)som_dress_put(&p->dress[som_char_wearing(p,occasion)],out);
}

/* ---- what changed ---------------------------------------------------------- */
#define SOM_CC_PUTF(...) do{const int m_=snprintf(out+n,cap-n,__VA_ARGS__);if(m_<0||(size_t)m_>=cap-n)return 0;n+=(size_t)m_;}while(0)
static inline size_t som_cc_item_line(char *out,size_t cap,size_t n,unsigned slot,const SomLookItem *t){
    if(!t->id[0])SOM_CC_PUTF("item %s none\n",som_look_slot_names[slot]);
    else{
        SOM_CC_PUTF("item %s %s %s",som_look_slot_names[slot],t->id,som_look_side_names[t->side%SOM_SIDES]);
        if(t->colour.set)SOM_CC_PUTF(" %02x%02x%02x",t->colour.r,t->colour.g,t->colour.b);
        SOM_CC_PUTF("\n");
    }
    return n;
}
static inline size_t som_cc_colour_line(char *out,size_t cap,size_t n,unsigned ch,const SomLookColour *t){
    if(t->set)SOM_CC_PUTF("colour %s %02x%02x%02x\n",som_look_channel_names[ch],t->r,t->g,t->b);
    else SOM_CC_PUTF("colour %s none\n",som_look_channel_names[ch]);
    return n;
}
/* The lines that turn `was` into `p` (both made with the same body, job and seed). 0: does not fit; *none: nothing differs. */
static inline size_t som_char_diff(const SomCharacter *was,const SomCharacter *p,char *out,size_t cap,size_t n){
    const SomAppearance *a=&was->look,*b=&p->look;
    #define SOM_CC_STEP(x) do{const size_t k_=(x);if(!k_)return 0;n=k_;}while(0)
    if(was->outfit!=p->outfit&&p->outfit)SOM_CC_PUTF("wear %s\n",som_ct_names[(p->outfit-1u)%SOM_CT_COUNT]);
    if(strcmp(a->hair,b->hair))SOM_CC_PUTF("hair %s\n",b->hair);
    if(a->skin!=b->skin)SOM_CC_PUTF("skin %u\n",(unsigned)b->skin);
    if(a->hair_colour!=b->hair_colour)SOM_CC_PUTF("hair_colour %u\n",(unsigned)b->hair_colour);
    if(a->build!=b->build)SOM_CC_PUTF("build %u\n",(unsigned)b->build);
    if(memcmp(a->shape,b->shape,sizeof(a->shape)))SOM_CC_PUTF("shape %d %d %d %d %d %d %d\n",b->shape[0],b->shape[1],b->shape[2],b->shape[3],b->shape[4],b->shape[5],b->shape[6]);
    for(unsigned i=0;i<SOM_LC_COUNT;i++)if(som_dress_channel_of(i)<0&&memcmp(&a->colour[i],&b->colour[i],sizeof(a->colour[i])))SOM_CC_STEP(som_cc_colour_line(out,cap,n,i,&b->colour[i]));
    for(unsigned i=0;i<SOM_LS_COUNT;i++)if(som_dress_slot_of(i)<0&&memcmp(&a->item[i],&b->item[i],sizeof(a->item[i])))SOM_CC_STEP(som_cc_item_line(out,cap,n,i,&b->item[i]));
    for(unsigned x=0;x<SOM_CT_COUNT;x++){
        const SomDress *u=&was->dress[x],*v=&p->dress[x];
        if(!memcmp(u,v,sizeof(*u)))continue;
        SOM_CC_PUTF("dress %s %s\n",som_ct_names[x],v->set?"on":"off");
        if(!v->set)continue;
        for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)if(memcmp(&u->colour[i],&v->colour[i],sizeof(u->colour[i])))SOM_CC_STEP(som_cc_colour_line(out,cap,n,som_dress_channels[i],&v->colour[i]));
        for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(memcmp(&u->item[i],&v->item[i],sizeof(u->item[i])))SOM_CC_STEP(som_cc_item_line(out,cap,n,som_dress_slots[i],&v->item[i]));
    }
    #undef SOM_CC_STEP
    return n;
}
/* The people of a save who are not as their seed makes them. One text, the file and the save state's section alike:
 *   som-people 1
 *   person KEY CLASS NAME      seed, body, job, faction, age when chosen; then the differences
 *   endperson */
#define SOM_PEOPLE_TEXT 24576u
#define SOM_PEOPLE_HEAD "som-people 1\n"
typedef struct { char text[SOM_PEOPLE_TEXT];size_t n;unsigned count,revision; } SomPeople;
static inline void som_people_reset(SomPeople *w){w->n=sizeof(SOM_PEOPLE_HEAD)-1u;memcpy(w->text,SOM_PEOPLE_HEAD,sizeof(SOM_PEOPLE_HEAD));w->count=0;w->revision++;}
static inline char *som_people_find(SomPeople *w,uint32_t key,unsigned cls){
    char head[48];snprintf(head,sizeof(head),"\nperson %08x %s ",(unsigned)key,som_pc_names[cls%SOM_PC_CLASSES]);
    char *p=w->n?strstr(w->text,head):NULL;return p?p+1:NULL;
}
static inline const char *som_people_lines(SomPeople *w,uint32_t key,unsigned cls){const char *p=som_people_find(w,key,cls);p=p?strchr(p,'\n'):NULL;return p?p+1:NULL;}
static inline void som_people_drop(SomPeople *w,uint32_t key,unsigned cls){
    char *p=som_people_find(w,key,cls),*e=p?strstr(p,"\nendperson\n"):NULL;
    if(!e)return;
    e+=11;memmove(p,e,w->n-(size_t)(e-w->text)+1u);w->n-=(size_t)(e-p);w->count--;w->revision++;
}
/* Keeps somebody as they are now. spec: how they are made; picked: bits of what was chosen (1 seed 2 body 4 job 8 faction 16 age).
 * 0: no room, nothing changed. */
static inline int som_people_keep(SomPeople *w,const SomCast *c,const SomLookLibrary *lib,SomCharSpec spec,unsigned picked,const SomCharacter *p){
    static char block[6144];char *out=block;const size_t cap=sizeof(block);size_t n=0;static SomCharacter was;
    if(!w->n)som_people_reset(w);
    char made[256];size_t m=0;made[0]=0;
    #define SOM_CC_PICK(...) do{const int z_=snprintf(made+m,sizeof(made)-m,__VA_ARGS__);if(z_>0&&(size_t)z_<sizeof(made)-m)m+=(size_t)z_;}while(0)
    if(picked&1u)SOM_CC_PICK("seed %08x\n",(unsigned)p->seed);
    if((picked&2u)&&p->body<c->bodies)SOM_CC_PICK("body %s\n",c->body[p->body].id);
    if((picked&4u)&&p->job<c->jobs)SOM_CC_PICK("job %s\n",c->job[p->job].id);
    if((picked&8u)&&p->faction<c->factions)SOM_CC_PICK("faction %s\n",c->faction[p->faction].id);
    if(picked&16u)SOM_CC_PICK("age %s\n",som_age_names[p->age%SOM_AGES]);
    #undef SOM_CC_PICK
    som_char_resolve(c,lib,spec,made,&was);
    const SomCPerson *who=som_cast_person(c,spec.key,spec.cls);const uint32_t key=who?who->key[0]:spec.key;
    SOM_CC_PUTF("person %08x %s %s\n%s",(unsigned)key,som_pc_names[spec.cls%SOM_PC_CLASSES],p->name[0]?p->name:"-",made);
    const size_t before=n;n=som_char_diff(&was,p,out,cap,n);
    if(!n)return 0;
    const int nothing=n==before&&!picked;
    SOM_CC_PUTF("endperson\n");
    const char *old=som_people_find(w,key,spec.cls);const char *e=old?strstr(old,"\nendperson\n"):NULL;
    if(!nothing&&w->n-(e?(size_t)(e+11-old):0u)+n+1u>sizeof(w->text))return 0;
    som_people_drop(w,key,spec.cls);
    if(!nothing){memcpy(w->text+w->n,block,n+1u);w->n+=n;w->count++;}
    w->revision++;return 1;
}
/* Whole blocks only; anything cut or strange is left out. */
static inline unsigned som_people_read(SomPeople *w,const char *text){
    som_people_reset(w);
    if(!text||strncmp(text,SOM_PEOPLE_HEAD,sizeof(SOM_PEOPLE_HEAD)-1u))return 0;
    for(const char *p=text+sizeof(SOM_PEOPLE_HEAD)-1u;*p;){
        const char *e=strstr(p,"\nendperson\n"),*next=strstr(p+1,"\nperson ");
        if(!e)break;
        if(next&&next<e){p=next+1;continue;}
        unsigned key=0;char cls[16]="";
        const size_t n=(size_t)(e+11-p);
        if(sscanf(p,"person %x %15s",&key,cls)==2&&key&&som_look_name_index(som_pc_names,SOM_PC_CLASSES,cls)>=0&&w->n+n+1u<=sizeof(w->text)&&
           !som_people_find(w,key,(unsigned)som_look_name_index(som_pc_names,SOM_PC_CLASSES,cls))){
            memcpy(w->text+w->n,p,n);w->n+=n;w->text[w->n]=0;w->count++;
        }
        p=e+11;
    }
    return w->count;
}
#undef SOM_CC_PUTF
#endif
