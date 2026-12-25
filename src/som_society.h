#ifndef FLXTR_SOM_SOCIETY_H
#define FLXTR_SOM_SOCIETY_H
/* The people of the campaign talk to each other (player directive,
 * 2026-12-24: "walk through a settlement and observe its inhabitants talking
 * to one another about events that actually happened"). Written words only.
 *
 *   chronicle   what really happened (the proxy reports it: a general felled,
 *               spared, a truce broken, stores wrecked, something smashed in
 *               the street). Nobody ever talks about anything else as news.
 *   people      a persistent id per villager (map, record, kind), a name, the
 *               trait set of the Town of Shadows (MpTraits) drawn from the
 *               id, what they know, what they think of the party.
 *   knowledge   an event is known to those who saw it, to those who were told
 *               in a conversation, and, after a while, to the talkative ones
 *               (the road brings it). What everyone else says shows that
 *               they do not know it.
 *   talks       two or three people within earshot. Each line answers the
 *               one before: tell, doubt, name the source, judge, agree,
 *               object, interrupt, take a side, give in, settle, quarrel,
 *               part. Minds change and stay changed; quarrels are remembered
 *               and can be made up.
 *
 * Pure: no WRAM, no I/O, no drawing, no globals. `frame` is a clock that
 * stands still while speech may not be shown; `now` is world time. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "som_manaplay.h"

#define SC_EVENTS 16u
#define SC_PEOPLE 64u
#define SC_PAIRS 48u
#define SC_CAST 12u
#define SC_TALKS 2u                 /* conversations at once */
#define SC_RECENT 32u
#define SC_LINE 80u
#define SC_NAME 16u
#define SC_EARSHOT 240              /* px (Manhattan) between two who talk: villages are sparse (half the
                                     * folk have no neighbour within 112), so they call across the street */
#define SC_JOIN 144                 /* px: a third one joins in */
#define SC_MINUTE 3600u
#define SC_GAP 260u                 /* frames between two new talks on a map */
#define SC_TEXT 6144u               /* bytes sc_format needs at most */

/* ---- the chronicle ------------------------------------------------------ */
enum {SC_NONE,SC_SLAIN,SC_LOST,SC_TRUCE,SC_COWED,SC_MERCY,SC_ALLY,SC_BROKEN,SC_HEIR,SC_STORES,SC_SMASHED,
      /* what the party did elsewhere, in the other modes */
      SC_FEAT,SC_FELL,SC_TRAVEL,SC_CARRIED,SC_THEFT,SC_PROWLER,SC_GAME,SC_KINDS};
/* Nobody knows who it was (Night Work), or it was no deed of the party's (a
 * new chief): hearing of it says nothing about the party. */
static inline int sc_nameless(unsigned kind){return kind==SC_HEIR||kind==SC_THEFT||kind==SC_PROWLER;}
static const char *const sc_kind_names[SC_KINDS]={"none","slain","lost","truce","cowed","mercy","ally","broken word",
    "heir","stores","smashed","feat","fell","travel","carried","theft","prowler","game"};
typedef struct {
    uint8_t kind,faction;uint16_t map;uint32_t at,serial;
    char who[SC_NAME],other[SC_NAME];          /* the general; its predecessor, or the thing smashed */
} ScEvent;

/* ---- people ------------------------------------------------------------- */
enum {SC_NOBODY,SC_FOLK,SC_GUARD,SC_NOBLE,SC_DWARF,SC_MERCHANT};
/* The kinds of townsfolk that have no name of their own in the game (from the
 * ROM's own lines per kind). Story characters keep their own words. */
static inline unsigned sc_calling(unsigned kind){
    switch(kind){
    case 0xAF:case 0xB6:case 0xB7:return SC_GUARD;
    case 0xBB:case 0xBC:return SC_NOBLE;
    case 0x9A:return SC_DWARF;
    case 0xCF:return SC_MERCHANT;
    case 0x9F:case 0xAA:case 0xC2:case 0xC3:case 0xC4:case 0xC5:case 0xC6:case 0xC7:case 0xC8:case 0xC9:case 0xCA:return SC_FOLK;
    default:return SC_NOBODY;
    }
}
static inline uint32_t sc_mix(uint32_t a,uint32_t b){
    uint32_t h=a*0x9E3779B9u^(b+0x7F4A7C15u)*0x85EBCA6Bu;
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;return h^h>>15;
}
static inline uint32_t sc_id(unsigned map,unsigned record,unsigned kind){
    return ((map&0x1FFu)<<14|(record&0x3Fu)<<8|(kind&0xFFu))+1u;
}
#define SC_NAMES 48u
/* No two people of one map share a name: the record picks it. */
static const char *(*sc_named)(uint32_t id);            /* somebody with a name of their own (som_character_play.h), or NULL */
static inline const char *sc_name(uint32_t id){
    const char *own=sc_named?sc_named(id):NULL;if(own)return own;
    static const char *const n[SC_NAMES]={"Hale","Mira","Tavik","Elsa","Rook","Faye","Corin","Lio","Wren","Dalla","Pim","Osric",
        "Nell","Bram","Ysmay","Kett","Juno","Marl","Tess","Odo","Ferris","Ansa","Gil","Petra","Hodge","Lena","Ruan","Sella",
        "Dorn","Ivy","Cade","Maude","Thom","Risa","Alder","Bette","Joss","Vera","Colm","Nia","Edrik","Hanna","Leif","Orla",
        "Perrin","Una","Wat","Zella"};
    id-=1u;
    return n[(sc_mix(id>>14,0x4E41u)+((id>>8)&0x3Fu)*5u)%SC_NAMES];
}
static inline void sc_traits(uint32_t id,MpTraits *t){
    MpRng r={(uint64_t)sc_mix(id,0x50u)<<32|sc_mix(id,0x51u)};
    mp_traits_roll(t,&r,50,40);
}
/* How gladly somebody speaks at all (0..1). */
static inline float sc_sociable(const MpTraits *t){
    return 0.5f*mp_tr(t,MP_T_CONFIDENCE)+0.3f*mp_tr(t,MP_T_EMPATHY)+0.2f*(1.0f-mp_tr(t,MP_T_CAUTION));
}
typedef struct {
    uint32_t id,told,saw,swayed,asked,seen;    /* bit masks over the event slots; seen: world time */
    int8_t party;                              /* -4 .. 4: what they think of the party */
    uint8_t met;                               /* remarks and questions to the party */
} ScPerson;
typedef struct {uint32_t a,b,discussed,last;int8_t bond;} ScPair;     /* a < b */

/* Somebody on the map now (the proxy fills it). */
typedef struct {uint32_t id;int x,y;uint8_t slot,away;} ScActor;     /* away: 0 in the picture, 1 just beside it, 2 further */

/* ---- talks -------------------------------------------------------------- */
enum {SC_T_NEWS,SC_T_MEND,SC_T_QUIET,SC_T_REMARK};
enum {SC_A_OPEN,SC_A_TELL,SC_A_HEAR,SC_A_SOURCE,SC_A_JUDGE,SC_A_ANSWER,SC_A_THIRD,SC_A_SETTLE,SC_A_PART,SC_A_REPLY,SC_A_LAST,SC_A_END};
typedef struct {
    uint8_t on,n,topic,ev,act,speaker,differ,sided,cut;
    uint32_t serial,id[3],until,next;
    char line[SC_LINE];                        /* shown while frame < until */
} ScTalk;
typedef struct {
    ScEvent event[SC_EVENTS];uint32_t serial;
    ScPerson person[SC_PEOPLE];ScPair pair[SC_PAIRS];
    /* not saved */
    ScTalk talk[SC_TALKS];
    uint32_t rng,ready,remark_ready;uint16_t map,recent[SC_RECENT];uint8_t recent_at;
    struct {uint32_t id,ready,remark;} rest[SC_CAST];
} ScWorld;

static inline uint32_t sc_rand(ScWorld *w,uint32_t n){
    w->rng=w->rng*1664525u+1013904223u;return n?(w->rng>>8)%n:0u;
}
static inline void sc_hush(ScWorld *w){memset(w->talk,0,sizeof(w->talk));}
static inline void sc_reset(ScWorld *w,uint32_t seed){memset(w,0,sizeof(*w));w->rng=seed|1u;w->map=0xFFFFu;}
static inline ScPerson *sc_find(ScWorld *w,uint32_t id){
    for(unsigned i=0;i<SC_PEOPLE;i++)if(w->person[i].id==id)return &w->person[i];
    return NULL;
}
/* The record of `id`, made when missing (the one not seen for longest goes). */
static inline ScPerson *sc_person(ScWorld *w,uint32_t id,uint32_t now){
    ScPerson *p=sc_find(w,id);
    if(!p){
        p=&w->person[0];
        for(unsigned i=0;i<SC_PEOPLE;i++){
            if(!w->person[i].id){p=&w->person[i];break;}
            if(w->person[i].seen<p->seen)p=&w->person[i];
        }
        memset(p,0,sizeof(*p));p->id=id;
    }
    p->seen=now;return p;
}
static inline ScPair *sc_pair(ScWorld *w,uint32_t a,uint32_t b,uint32_t now){
    if(a>b){const uint32_t t=a;a=b;b=t;}
    ScPair *old=&w->pair[0];
    for(unsigned i=0;i<SC_PAIRS;i++){
        if(w->pair[i].a==a&&w->pair[i].b==b)return &w->pair[i];
        if(!w->pair[i].a){if(old->a)old=&w->pair[i];}
        else if(old->a&&w->pair[i].last<old->last)old=&w->pair[i];
    }
    memset(old,0,sizeof(*old));old->a=a;old->b=b;old->last=now;
    old->bond=(int8_t)((int)(sc_mix(a,b)%4u)-1);           /* neighbours start between cool and friendly */
    return old;
}
/* The pair as remembered, without making room for it (looking costs nobody
 * their memory). */
static inline const ScPair *sc_peek(const ScWorld *w,uint32_t a,uint32_t b,ScPair *blank){
    if(a>b){const uint32_t t=a;a=b;b=t;}
    for(unsigned i=0;i<SC_PAIRS;i++)if(w->pair[i].a==a&&w->pair[i].b==b)return &w->pair[i];
    memset(blank,0,sizeof(*blank));blank->a=a;blank->b=b;blank->bond=(int8_t)((int)(sc_mix(a,b)%4u)-1);
    return blank;
}
static inline void sc_step(int8_t *v,int d){const int n=*v+d;*v=(int8_t)(n>4?4:n<-4?-4:n);}
static inline void sc_copy(char *out,const char *in){
    size_t n=0;
    for(;in&&in[n]&&n<SC_NAME-1u;n++)out[n]=in[n]=='|'||in[n]=='\n'?' ':in[n];
    out[n]=0;
}
/* An event in one sentence, for a talk in the text box (src/som_folk_play.h). */
static inline int sc_headline(const ScEvent *e,char *out,size_t cap){
    static const char *const form[SC_KINDS]={NULL,"%s has fallen. The road is safer for it.","A party of heroes ran from %s.","There is a truce with %s, of all people.",
        "%s backed down without a fight.","They let %s live. Imagine that.","%s fights beside the heroes now.","Somebody broke their word to %s.",
        "%s leads the camp now.","The camp of %s has lost its stores.","Somebody smashed things here in the street.",
        "The heroes beat %s in the arena.","The heroes lost to %s in the arena.","The heroes came back from %s.","The heroes were carried home from %s.",
        "Something was stolen in %s. No trace.","A prowler was driven off in %s.","The heroes are good at %s, they say."};
    if(!e->kind||e->kind>=SC_KINDS)return 0;
    snprintf(out,cap,form[e->kind],e->who[0]?e->who:"a chieftain");return 1;
}
/* Something happened. The oldest event makes room, and what people knew of
 * that one goes with it. Returns its slot. */
static inline unsigned sc_event(ScWorld *w,unsigned kind,unsigned faction,unsigned map,const char *who,const char *other,uint32_t now){
    unsigned at=0;
    if(!kind||kind>=SC_KINDS)return SC_EVENTS;
    for(unsigned i=0;i<SC_EVENTS;i++){             /* the same again within five minutes is the same news */
        const ScEvent *e=&w->event[i];char name[SC_NAME];sc_copy(name,who);
        if(e->kind==kind&&e->map==map&&!strcmp(e->who,name)&&now>=e->at&&now-e->at<5u*SC_MINUTE)return i;
    }
    for(unsigned i=0;i<SC_EVENTS;i++){
        if(!w->event[i].kind){at=i;break;}
        if(w->event[i].serial<w->event[at].serial)at=i;
    }
    const uint32_t keep=~(1u<<at);
    for(unsigned i=0;i<SC_PEOPLE;i++){
        ScPerson *p=&w->person[i];p->told&=keep;p->saw&=keep;p->swayed&=keep;p->asked&=keep;}
    for(unsigned i=0;i<SC_PAIRS;i++)w->pair[i].discussed&=keep;
    for(unsigned i=0;i<SC_TALKS;i++)if(w->talk[i].on&&w->talk[i].topic!=SC_T_QUIET&&w->talk[i].topic!=SC_T_MEND&&w->talk[i].ev==at)
        memset(&w->talk[i],0,sizeof(w->talk[i]));
    ScEvent *e=&w->event[at];memset(e,0,sizeof(*e));
    e->kind=(uint8_t)kind;e->faction=(uint8_t)faction;e->map=(uint16_t)map;e->at=now;e->serial=++w->serial;
    sc_copy(e->who,who);sc_copy(e->other,other);
    return at;
}
static inline void sc_witness(ScWorld *w,uint32_t id,unsigned ev,uint32_t now){
    if(ev<SC_EVENTS)sc_person(w,id,now)->saw|=1u<<ev;
}
/* The road brings news to the talkative, each after their own while. What
 * happened in a street stays there until somebody tells it. */
static inline int sc_road_by(uint32_t id,float s,const ScEvent *e,uint32_t now);
static inline int sc_road(uint32_t id,const ScEvent *e,uint32_t now){
    if(!e->kind||e->kind==SC_SMASHED||now<e->at)return 0;
    MpTraits t;sc_traits(id,&t);
    return sc_road_by(id,sc_sociable(&t),e,now);
}
static inline int sc_road_by(uint32_t id,float s,const ScEvent *e,uint32_t now){
    if(!e->kind||e->kind==SC_SMASHED||now<e->at||s<0.45f)return 0;
    return now-e->at>=SC_MINUTE/2u+sc_mix(id,e->serial)%(uint32_t)(SC_MINUTE*(1.0f+8.0f*(1.0f-s)));
}
static inline int sc_knows(ScWorld *w,uint32_t id,unsigned ev,uint32_t now){
    if(ev>=SC_EVENTS||!w->event[ev].kind)return 0;
    const ScPerson *p=sc_find(w,id);
    return (p&&((p->told|p->saw)>>ev&1u))||sc_road(id,&w->event[ev],now);
}
/* All they know, a bit per event. */
static inline uint32_t sc_known(ScWorld *w,uint32_t id,uint32_t now){
    const ScPerson *p=sc_find(w,id);uint32_t m=p?p->told|p->saw:0u;
    MpTraits t;sc_traits(id,&t);const float s=sc_sociable(&t);
    for(unsigned e=0;e<SC_EVENTS;e++)if(sc_road_by(id,s,&w->event[e],now))m|=1u<<e;
    return m;
}
/* +1: right, or good news; -1: wrong, or a worry. By temperament, until
 * somebody changes their mind. */
static inline int sc_stance(ScWorld *w,uint32_t id,unsigned ev){
    MpTraits t;sc_traits(id,&t);
#define T(x) mp_tr(&t,MP_T_##x)
    float v=0.0f;
    switch(w->event[ev].kind){
    case SC_SLAIN:v=T(COURAGE)+T(AGGRESSION)-T(EMPATHY)-T(CAUTION)+0.3f;break;
    case SC_LOST:v=T(EMPATHY)+T(LOYALTY)-T(SUSPICION)-T(AGGRESSION);break;
    case SC_TRUCE:case SC_MERCY:v=T(EMPATHY)+T(HONESTY)-T(SUSPICION)-T(AGGRESSION)+0.1f;break;
    case SC_COWED:v=T(COURAGE)+T(CONFIDENCE)-2.0f*T(CAUTION)+0.2f;break;
    case SC_ALLY:v=T(RISK)+T(EMPATHY)-T(SUSPICION)-T(CAUTION);break;
    case SC_BROKEN:v=T(AGGRESSION)+T(DECEPTION)-T(HONESTY)-T(LOYALTY)-0.2f;break;
    case SC_HEIR:v=T(COURAGE)-T(CAUTION);break;
    case SC_STORES:v=T(AGGRESSION)+T(RISK)-T(EMPATHY)-T(CAUTION)+0.1f;break;
    case SC_FEAT:v=T(COURAGE)+T(CONFIDENCE)-T(CAUTION);break;
    case SC_FELL:case SC_CARRIED:v=T(EMPATHY)+T(LOYALTY)-T(SUSPICION)-T(AGGRESSION);break;
    case SC_TRAVEL:v=T(COURAGE)+T(RISK)-T(CAUTION)-T(SUSPICION)+0.3f;break;
    case SC_GAME:v=T(EMPATHY)+sc_sociable(&t)-T(SUSPICION)-0.1f;break;
    default:v=T(RISK)+T(AGGRESSION)-T(HONESTY)-T(CAUTION)-0.4f;break;
    }
#undef T
    const ScPerson *p=sc_find(w,id);
    int s=v>=0.0f?1:-1;
    return p&&(p->swayed>>ev&1u)?-s:s;
}
/* They learn it; it colours what they think of the party (a new chief in a
 * camp is no deed of the party's). */
static inline void sc_learn(ScWorld *w,uint32_t id,unsigned ev,uint32_t now){
    ScPerson *p=sc_person(w,id,now);
    if((p->told|p->saw)>>ev&1u)return;
    p->told|=1u<<ev;
    if(!sc_nameless(w->event[ev].kind))sc_step(&p->party,sc_stance(w,id,ev));
}

/* ---- words -------------------------------------------------------------- */
/* Which of `n` ways to say it: one not used lately. */
static inline unsigned sc_pick(ScWorld *w,unsigned group,unsigned n){
    unsigned best=0,age=0;const unsigned from=sc_rand(w,n);
    for(unsigned k=0;k<n;k++){
        const unsigned v=(from+k)%n;const uint16_t key=(uint16_t)(group*16u+v+1u);
        unsigned a=SC_RECENT+1u;
        for(unsigned i=0;i<SC_RECENT;i++)if(w->recent[(w->recent_at+SC_RECENT-1u-i)%SC_RECENT]==key){a=i;break;}
        if(a>age){age=a;best=v;}
    }
    w->recent[w->recent_at++%SC_RECENT]=(uint16_t)(group*16u+best+1u);w->recent_at%=SC_RECENT;
    return best;
}
/* Was any way of saying this used lately? (small talk is then left out) */
static inline int sc_stale(const ScWorld *w,unsigned group){
    for(unsigned i=0;i<SC_RECENT;i++)if(w->recent[i]&&(w->recent[i]-1u)/16u==group)return 1;
    return 0;
}
static inline const char *sc_chief(unsigned faction){
    static const char *const c[6]={"wild one","goblin chief","wolf chief","grave lord","ninja captain","imperial captain"};
    return c[faction<6u?faction:0u];
}
/* %W the general, %O the other name or thing, %F its kind, %A %B %C the talkers. */
static inline void sc_say(const ScWorld *w,ScTalk *t,const char *text){
    const ScEvent *e=&w->event[t->ev%SC_EVENTS];size_t n=0;
    for(;*text&&n+1u<SC_LINE;text++){
        if(*text!='%'){t->line[n++]=*text;continue;}
        const char c=*++text;
        const char *s=c=='W'?e->who:c=='O'?e->other:c=='F'?sc_chief(e->faction):c=='A'?sc_name(t->id[0]):
                      c=='B'&&t->n>1u?sc_name(t->id[1]):c=='C'&&t->n>2u?sc_name(t->id[2]):"";
        while(*s&&n+1u<SC_LINE)t->line[n++]=*s++;
        if(!c)break;
    }
    t->line[n]=0;
}
#define SC_SAY(group,...) do{static const char *const v_[]={__VA_ARGS__};\
    sc_say(w,t,v_[sc_pick(w,(group),(unsigned)(sizeof(v_)/sizeof(v_[0])))]);}while(0)
enum {SC_G_OPEN=1,SC_G_COLD,SC_G_KNEW,SC_G_NEW,SC_G_DOUBT,SC_G_SAW,SC_G_ROAD,SC_G_TOLD,SC_G_AGREE,SC_G_OBJECT,SC_G_CUT,SC_G_SIDE,
      SC_G_BLAME,SC_G_GIVE,SC_G_MIDDLE,SC_G_QUARREL,SC_G_PART,SC_G_ACCEPT,SC_G_REFUSE,SC_G_QUIET,SC_G_HUSH,SC_G_HELLO,SC_G_WARY,
      SC_G_AGAIN,SC_G_MEND,SC_G_SHORT,SC_G_TELL=32,SC_G_JUDGE=64,SC_G_REMARK=128};
static const char *const sc_tell[SC_KINDS][2]={{"",""},
    {"The travellers killed %W, the %F.","%W, the %F, is dead. The travellers did it."},
    {"The travellers fought %W, the %F, and lost.","%W, the %F, beat the travellers."},
    {"The travellers made peace with %W, the %F.","%W, the %F, gave the travellers a truce."},
    {"%W, the %F, ran from the travellers.","One look at them, and %W, the %F, fled."},
    {"The travellers beat %W, the %F, and let it live.","%W, the %F, yielded and was spared."},
    {"%W, the %F, fought beside the travellers.","The travellers and %W, the %F, are allies now."},
    {"The travellers broke their word to %W, the %F.","%W, the %F, gave them passage. They struck anyway."},
    {"%O is dead, but %W leads that camp now.","That camp has a new %F: %W."},
    {"The travellers wrecked the stores of %W, the %F.","%W, the %F, lost the stores to the travellers."},
    {"The travellers smashed a %O, right here.","Someone broke the %O. It was the travellers."},
    {"The travellers beat %W in the arena.","%W lost to the travellers. The whole arena saw it."},
    {"%W beat the travellers in the arena.","The travellers fought %W in the arena, and lost."},
    {"The travellers walked through %W and came back.","They were in %W, and all three are home again."},
    {"The travellers were carried home from %W.","%W was too much for the travellers."},
    {"There was a theft in %W. Nobody saw a face.","Someone robbed the guards in %W, at night."},
    {"The guards in %W drove off a prowler.","A prowler was caught in %W, and got away."},
    {"The travellers won at %W!","Nobody beats those three at %W."}};
static const char *const sc_judge[SC_KINDS][2][2]={{{"",""},{"",""}},          /* [0] against, [1] for */
    {{"Another will come, and an angry one.","Killing brings more killing."},{"Good. The road is safer.","About time somebody did it."}},
    {{"Then who will keep us safe?","They should have stayed away."},{"At least they tried.","I hope they are not badly hurt."}},
    {{"Peace? With that kind?","A truce like that never lasts."},{"Talking beats fighting.","I will sleep better tonight."}},
    {{"It will be back, and not alone.","Fear does not last."},{"Ha! I would have liked to see that.","That will teach them."}},
    {{"It will come back for all of us.","Mercy? They will regret it."},{"That took more courage than killing.","Even that kind can change."}},
    {{"Who fights beside such a creature?","I do not trust friends like that."},{"Strange friends are still friends.","Better with us than against us."}},
    {{"Then what is their word to us worth?","Shameful. A promise is a promise."},{"Nobody owes that kind a promise.","War is war."}},
    {{"So it starts all over again.","Will it never end?"},{"New ones make mistakes.","We got through the last one."}},
    {{"Hungry raiders come to our doors.","And who will they rob now?"},{"No stores, no raids.","Let them go hungry for once."}},
    {{"And who will pay for it?","Have they no manners?"},{"It was old anyway.","Nobody was hurt. Let it be."}},
    {{"Fighting for show. What for?","All that noise for a few medals."},{"I would have paid to see that!","Then they can look after themselves."}},
    {{"So they are not that strong.","Pride comes before a fall."},{"To stand up there takes courage.","They will win the next one."}},
    {{"Who knows what follows them home?","Better to stay where one belongs."},{"Then the road is open again.","I would like to hear that story."}},
    {{"I said that place is no good.","They should have turned back."},{"Good that they are alive.","I will bring them some soup."}},
    {{"Lock your doors tonight.","So nothing is safe any more."},{"The guards had it coming.","Clever, whoever it was."}},
    {{"It will try our doors next.","Prowlers never come alone."},{"Good. The guards are awake.","Then we can sleep."}},
    {{"Have they nothing better to do?","They must have cheated."},{"I want to play them once.","It is good to hear laughter."}}};
static const char *const sc_remark[SC_KINDS][2]={{"",""},
    {"You killed %W. I hope you know what you began.","You felled %W! Well done!"},
    {"%W beat you. Will you lead them here?","I heard about %W. Are you all right?"},
    {"You made peace with %W? Fools.","Thank you for the peace with %W."},
    {"%W will be back. Then what?","%W ran from you? Ha!"},
    {"You let %W live. Why?","You spared %W. That was kind."},
    {"You keep bad company. %W, of all.","So %W fights for you now?"},
    {"I know what your word is worth. Ask %W.","You fooled %W? Clever."},
    {"%W leads that camp now. Be careful.","A new chief, %W. You can take that one."},
    {"The camp of %W is hungry now. Thanks to you.","No stores for %W. Good work!"},
    {"You broke that %O. I saw you.","Mind the %O next time!"},
    {"Do not start with me as with %W.","You beat %W! I heard all of it."},
    {"%W was too strong for you?","Next time you will beat %W."},
    {"You bring the dust of %W in here.","You were in %W? Tell me of it!"},
    {"%W is no place for you. You saw it.","You are on your feet again. Good."},
    {"There are thieves about. I watch everyone.","Mind your purse. There are thieves about."},
    {"Out at night, were you?","The guards caught a prowler, they say."},
    {"You and your games.","One game of %W with me, some day?"}};

/* ---- one conversation ---------------------------------------------------- */
static inline const ScActor *sc_actor(const ScActor *c,unsigned n,uint32_t id){
    for(unsigned i=0;i<n;i++)if(c[i].id==id)return &c[i];
    return NULL;
}
static inline int sc_apart(const ScActor *a,const ScActor *b){return abs(a->x-b->x)+abs(a->y-b->y);}
static inline int sc_busy(const ScWorld *w,uint32_t id){
    for(unsigned i=0;i<SC_TALKS;i++)if(w->talk[i].on)for(unsigned k=0;k<w->talk[i].n;k++)if(w->talk[i].id[k]==id)return 1;
    return 0;
}
static inline unsigned sc_rest(ScWorld *w,uint32_t id){
    unsigned free_at=0;
    for(unsigned i=0;i<SC_CAST;i++){
        if(w->rest[i].id==id)return i;
        if(!w->rest[i].id||w->rest[i].ready<w->rest[free_at].ready)free_at=i;
    }
    w->rest[free_at].id=id;w->rest[free_at].ready=w->rest[free_at].remark=0;return free_at;
}
static inline void sc_speak(ScTalk *t,unsigned who,uint32_t frame){
    t->speaker=(uint8_t)who;
    t->until=frame+(t->cut?55u:90u+(uint32_t)strlen(t->line)*3u);
    t->next=t->until+(t->cut?0u:16u);t->cut=0;
}
static inline void sc_close(ScWorld *w,ScTalk *t,uint32_t frame){
    for(unsigned k=0;k<t->n;k++){
        MpTraits p;sc_traits(t->id[k],&p);
        w->rest[sc_rest(w,t->id[k])].ready=frame+600u+(uint32_t)(2400.0f*(1.0f-sc_sociable(&p)))+sc_rand(w,300u);
    }
    w->ready=frame+SC_GAP+sc_rand(w,SC_GAP);
    memset(t,0,sizeof(*t));
}
static inline unsigned sc_topic(const ScWorld *w,uint32_t known,uint32_t a,uint32_t b);
static inline uint32_t sc_known(ScWorld *w,uint32_t id,uint32_t now);
static inline unsigned sc_calling_of(uint32_t id){return sc_calling((id-1u)&0xFFu);}
/* What their work makes them say about an event; NULL: nothing special. */
static inline const char *sc_trade(uint32_t id,unsigned kind){
    switch(sc_calling_of(id)){
    case SC_MERCHANT:return kind==SC_STORES?"Raiders with empty stores rob carts first.":kind==SC_SLAIN?"Perhaps my carts can pass again.":
        kind==SC_TRUCE?"Peace is good for trade.":kind==SC_LOST?"Then I will hire guards for my carts.":kind==SC_SMASHED?"That is good ware, gone.":
        kind==SC_HEIR?"New chief, new tolls on the road.":NULL;
    case SC_GUARD:return kind==SC_SMASHED?"I keep an eye on those three.":kind==SC_LOST?"Then we must hold the gate ourselves.":
        kind==SC_HEIR?"I will double the watch.":kind==SC_BROKEN?"I will watch their hands, then.":kind==SC_COWED?"It fled? Then I know where to look.":NULL;
    case SC_NOBLE:return kind==SC_SMASHED?"In my day there was order here.":kind==SC_ALLY?"One should choose better company.":NULL;
    case SC_DWARF:return kind==SC_STORES?"Good stores, wasted. A shame.":kind==SC_SMASHED?"We build, they break.":NULL;
    default:return NULL;
    }
}
/* The next line of `t`. 0: the talk is over. */
static inline int sc_line(ScWorld *w,ScTalk *t,uint32_t now,uint32_t frame){
    MpTraits a,b;sc_traits(t->id[0],&a);sc_traits(t->id[t->n>1u?1:0],&b);
    ScPair *p=t->n>1u?sc_pair(w,t->id[0],t->id[1],now):NULL;
    const unsigned ev=t->ev;const uint32_t bit=1u<<ev;
#define TA(x) mp_tr(&a,MP_T_##x)
#define TB(x) mp_tr(&b,MP_T_##x)
    if(p)p->last=now;
    for(;;)switch(t->act){
    case SC_A_OPEN:
        t->act=t->topic==SC_T_NEWS?SC_A_TELL:SC_A_REPLY;
        if(t->topic==SC_T_MEND){SC_SAY(SC_G_MEND,"%B, about our quarrel. Peace?","%B, I was too harsh with you.");sc_speak(t,0,frame);return 1;}
        if(t->topic==SC_T_QUIET){SC_SAY(SC_G_OPEN,"%B! Any news?","Anything new, %B?","Heard anything, %B?");sc_speak(t,0,frame);return 1;}
        if(sc_sociable(&a)<0.42f)break;                       /* the quiet ones come to the point */
        if(p->bond<0)SC_SAY(SC_G_COLD,"You there, %B. Listen.","%B. You should hear this.");
        else SC_SAY(SC_G_HELLO,"%B, have you heard?","Say, %B!","%B! Come, listen.");
        sc_speak(t,0,frame);return 1;
    case SC_A_TELL:
        sc_say(w,t,sc_tell[w->event[ev].kind][sc_pick(w,SC_G_TELL+w->event[ev].kind,2u)]);
        t->act=SC_A_HEAR;sc_speak(t,0,frame);return 1;
    case SC_A_HEAR:{
        const int knew=sc_knows(w,t->id[1],ev,now);
        sc_learn(w,t->id[1],ev,now);sc_learn(w,t->id[0],ev,now);
        if(t->n>2u)sc_learn(w,t->id[2],ev,now);
        p->discussed|=bit;
        t->act=SC_A_JUDGE;
        if(knew){SC_SAY(SC_G_KNEW,"So I heard.","I know. Everyone talks of it.","Yes, I heard that too.");}
        else if(TB(SUSPICION)>0.55f&&p->bond<2){t->act=SC_A_SOURCE;SC_SAY(SC_G_DOUBT,"Who told you that?","Says who?","Are you sure, %A?");}
        else SC_SAY(SC_G_NEW,"No! Really?","That is news to me.","You do not say!");
        sc_speak(t,1,frame);return 1;}
    case SC_A_SOURCE:{
        const ScPerson *me=sc_find(w,t->id[0]);
        t->act=SC_A_JUDGE;
        if(me&&(me->saw&bit))SC_SAY(SC_G_SAW,"I saw it with my own eyes.","I was standing right there.");
        else if(sc_road(t->id[0],&w->event[ev],now))SC_SAY(SC_G_ROAD,"It is the talk of the road.","A traveller told me.");
        else SC_SAY(SC_G_TOLD,"A neighbour told me.","People here talk, you know.");
        sc_speak(t,0,frame);return 1;}
    case SC_A_JUDGE:{
        const int sa=sc_stance(w,t->id[0],ev),sb=sc_stance(w,t->id[1],ev);
        const unsigned k=w->event[ev].kind;
        t->differ=sa!=sb;t->act=SC_A_ANSWER;
        t->cut=t->differ&&TB(AGGRESSION)>0.6f;                 /* they will not hear it to the end */
        {const char *trade=sc_rand(w,2u)?sc_trade(t->id[0],k):NULL;
         sc_say(w,t,trade?trade:sc_judge[k][sa>0][sc_pick(w,SC_G_JUDGE+k*2u+(sa>0),2u)]);}
        sc_speak(t,0,frame);
        return 1;}
    case SC_A_ANSWER:{
        const unsigned k=w->event[ev].kind;const int sb=sc_stance(w,t->id[1],ev);
        if(!t->differ){
            SC_SAY(SC_G_AGREE,"My thoughts exactly.","True enough.","I say the same.");
            {const char *trade=sc_trade(t->id[1],k);if(trade&&sc_rand(w,2u))sc_say(w,t,trade);}
            sc_step(&p->bond,1);t->act=t->n>2u?SC_A_THIRD:SC_A_PART;
        }else{
            if(TB(AGGRESSION)>0.6f)SC_SAY(SC_G_CUT,"No, no, no! Listen to me!","Stop right there, %A!");
            else if(sc_sociable(&b)<0.42f)SC_SAY(SC_G_OBJECT,"I see it differently.","I am not so sure.");
            else sc_say(w,t,sc_judge[k][sb>0][sc_pick(w,SC_G_JUDGE+k*2u+(sb>0),2u)]);
            t->act=t->n>2u?SC_A_THIRD:SC_A_SETTLE;
        }
        sc_speak(t,1,frame);return 1;}
    case SC_A_THIRD:{
        const int sc=sc_stance(w,t->id[2],ev),sa=sc_stance(w,t->id[0],ev);
        if(!t->differ&&sc==sa){t->act=SC_A_PART;break;}        /* nothing to add */
        if(!t->differ){                                       /* the odd one out */
            const unsigned k=w->event[ev].kind;
            sc_say(w,t,sc_judge[k][sc>0][sc_pick(w,SC_G_JUDGE+k*2u+(sc>0),2u)]);t->act=SC_A_PART;
        }else{
            const int with_a=sc==sa;
            t->sided=with_a?1:2;t->act=SC_A_SETTLE;
            ScPair blank;const ScPair *q=sc_peek(w,t->id[2],t->id[with_a?1:0],&blank);
            if(q->bond<0){
                if(with_a)SC_SAY(SC_G_BLAME,"You always talk like that, %B.","%B, you never listen.");
                else SC_SAY(SC_G_BLAME,"You always talk like that, %A.","%A, you never listen.");
            }else if(with_a)SC_SAY(SC_G_SIDE,"%A has a point.","Leave %A be. It is true.");
            else SC_SAY(SC_G_SIDE,"%B has a point.","Leave %B be. It is true.");
        }
        sc_speak(t,2,frame);return 1;}
    case SC_A_SETTLE:{
        /* the one who gives in: B hears A's case, unless B has the third with them */
        const int turn=t->sided==2?0:1;
        const float push=turn?TA(PERSUASION)+0.5f*TA(CONFIDENCE):TB(PERSUASION)+0.5f*TB(CONFIDENCE);
        const float hold=turn?TB(INDEPENDENCE)+0.5f*TB(CONFIDENCE)-0.3f*TB(CONFORMITY):TA(INDEPENDENCE)+0.5f*TA(CONFIDENCE)-0.3f*TA(CONFORMITY);
        t->act=SC_A_PART;
        if(push+(t->sided?0.35f:0.0f)+0.08f*(float)p->bond>hold+0.1f){
            ScPerson *m=sc_person(w,t->id[turn],now);
            m->swayed^=bit;                                    /* and stays changed */
            if(!sc_nameless(w->event[ev].kind))sc_step(&m->party,sc_stance(w,t->id[turn],ev));
            sc_step(&p->bond,1);
            SC_SAY(SC_G_GIVE,"Hm. Perhaps you are right.","I had not seen it that way.","Fair enough. You win.");
        }else if(TA(EMPATHY)+TB(EMPATHY)>0.9f){
            SC_SAY(SC_G_MIDDLE,"Let us wait and see, then.","We can both be right.");
        }else{
            sc_step(&p->bond,-2);t->act=SC_A_END;              /* no goodbye */
            SC_SAY(SC_G_QUARREL,"There is no talking to you!","We will never agree on this.");
        }
        sc_speak(t,(unsigned)turn,frame);return 1;}
    case SC_A_REPLY:
        if(t->topic==SC_T_QUIET){                              /* asked for news, and has some: the roles turn */
            const unsigned e=sc_topic(w,sc_known(w,t->id[1],now),t->id[1],t->id[0]);
            if(e<SC_EVENTS){
                const uint32_t q=t->id[0];t->id[0]=t->id[1];t->id[1]=q;
                t->topic=SC_T_NEWS;t->ev=(uint8_t)e;t->serial=w->event[e].serial;t->act=SC_A_TELL;
                return sc_line(w,t,now,frame);
            }
        }
        t->act=SC_A_PART;
        if(t->topic==SC_T_MEND){
            if(TB(EMPATHY)+0.1f*(float)p->bond>0.25f){p->bond=1;SC_SAY(SC_G_ACCEPT,"It is forgotten, %A.","Peace. I missed our talks.");}
            else{t->act=SC_A_END;SC_SAY(SC_G_REFUSE,"Not yet, %A.","Leave me be.");}
        }else switch(sc_calling_of(t->id[1])){                 /* their work */
        case SC_GUARD:SC_SAY(SC_G_QUIET,"Nothing at my post.","All quiet. I like it so.");break;
        case SC_MERCHANT:SC_SAY(SC_G_QUIET,"Only prices, %A.","Buy something, then we talk.");break;
        default:SC_SAY(SC_G_QUIET,"Nothing. A quiet day.","No news from the road.","Not a word, %A.");break;
        }
        sc_speak(t,1,frame);return 1;
    case SC_A_PART:
        t->act=SC_A_END;
        if(sc_sociable(&a)<0.42f&&t->topic!=SC_T_QUIET)break;
        if(t->topic==SC_T_QUIET)SC_SAY(SC_G_SHORT,"Quiet suits me.","Let it stay that way.","Then back to work.");
        else SC_SAY(SC_G_PART,"Well, take care, %B.","I must get on. Goodbye!","We will talk again.");
        sc_speak(t,0,frame);return 1;
    default:return 0;
    }
#undef TA
#undef TB
}
static inline ScTalk *sc_free(ScWorld *w,unsigned limit){
    unsigned on=0;ScTalk *t=NULL;
    for(unsigned i=0;i<SC_TALKS;i++)if(w->talk[i].on)on++;else if(!t)t=&w->talk[i];
    return on<limit?t:NULL;
}
/* What `a` would tell `b`: the newest event they have not been over together. */
static inline unsigned sc_topic(const ScWorld *w,uint32_t known,uint32_t a,uint32_t b){
    ScPair blank;known&=~sc_peek(w,a,b,&blank)->discussed;unsigned best=SC_EVENTS;
    for(unsigned e=0;e<SC_EVENTS;e++)
        if((known>>e&1u)&&(best==SC_EVENTS||w->event[e].serial>w->event[best].serial))best=e;
    return best;
}
/* Start a talk between two of the cast, when somebody wants to. */
static inline int sc_start(ScWorld *w,const ScActor *c,unsigned n,unsigned limit,uint32_t now,uint32_t frame){
    ScTalk *t=sc_free(w,limit);
    if(!t||n<2u)return 0;
    float want=0.0f;int x=-1,y=-1;unsigned topic=0,event=SC_EVENTS;uint32_t known[SC_CAST];
    if(n>SC_CAST)n=SC_CAST;
    for(unsigned i=0;i<n;i++)known[i]=sc_known(w,c[i].id,now);
    for(unsigned i=0;i<n;i++){
        if(c[i].away>1u||sc_busy(w,c[i].id)||frame<w->rest[sc_rest(w,c[i].id)].ready)continue;
        MpTraits a;sc_traits(c[i].id,&a);const float s=sc_sociable(&a);
        for(unsigned k=0;k<n;k++){
            if(k==i||c[k].away>1u||(c[i].away&&c[k].away)||sc_busy(w,c[k].id)||sc_apart(&c[i],&c[k])>SC_EARSHOT||frame<w->rest[sc_rest(w,c[k].id)].ready)continue;
            ScPair blank;const ScPair *p=sc_peek(w,c[i].id,c[k].id,&blank);
            const unsigned e=sc_topic(w,known[i],c[i].id,c[k].id);unsigned what=SC_T_NEWS;float v;
            if(e<SC_EVENTS&&!(p->bond<=-3&&mp_tr(&a,MP_T_SUSPICION)>0.5f))v=2.0f+((known[k]>>e&1u)?0.0f:0.6f);
            else if(p->bond<=-2&&mp_tr(&a,MP_T_EMPATHY)>0.45f&&!sc_stale(w,SC_G_MEND)){what=SC_T_MEND;v=1.2f;}
            else if(!sc_stale(w,SC_G_QUIET)&&s>0.45f&&p->bond>=0){what=SC_T_QUIET;v=0.4f;}
            else continue;
            v+=s+0.1f*(float)p->bond+0.001f*(float)sc_rand(w,500u)-0.004f*(float)sc_apart(&c[i],&c[k]);
            if(v<0.05f)v=0.05f;
            if(v>want){want=v;x=(int)i;y=(int)k;topic=what;event=e;}
        }
    }
    if(x<0)return 0;
    memset(t,0,sizeof(*t));
    t->on=1;t->n=2;t->topic=(uint8_t)topic;t->ev=(uint8_t)(event<SC_EVENTS?event:0u);t->act=SC_A_OPEN;
    t->serial=topic==SC_T_NEWS?w->event[event].serial:0u;
    t->id[0]=c[x].id;t->id[1]=c[y].id;
    if(topic==SC_T_NEWS){                              /* somebody close by joins in */
        int best=SC_JOIN+1;
        for(unsigned k=0;k<n;k++){
            if((int)k==x||(int)k==y||c[k].away>1u||sc_busy(w,c[k].id))continue;
            MpTraits q;sc_traits(c[k].id,&q);
            const int d=sc_apart(&c[k],&c[x]),e=sc_apart(&c[k],&c[y]);
            if(d>SC_JOIN||e>SC_JOIN||d+e>=2*best||sc_sociable(&q)<0.35f)continue;
            best=(d+e+1)/2;t->id[2]=c[k].id;t->n=3;
        }
    }
    return sc_line(w,t,now,frame);
}
/* A word to the party in passing. */
static inline int sc_hail(ScWorld *w,const ScActor *c,unsigned n,int hx,int hy,unsigned limit,uint32_t now,uint32_t frame){
    if(frame<w->remark_ready)return 0;
    ScTalk *t=sc_free(w,limit);
    if(!t)return 0;
    for(unsigned i=0;i<n;i++){
        if(abs(c[i].x-hx)+abs(c[i].y-hy)>44||sc_busy(w,c[i].id))continue;
        const unsigned r=sc_rest(w,c[i].id);
        if(frame<w->rest[r].remark)continue;
        MpTraits a;sc_traits(c[i].id,&a);
        w->rest[r].remark=frame+3600u;
        if(sc_sociable(&a)<0.40f)continue;                     /* some just look */
        memset(t,0,sizeof(*t));t->on=1;t->n=1;t->topic=SC_T_REMARK;t->act=SC_A_END;t->id[0]=c[i].id;
        ScPerson *p=sc_person(w,c[i].id,now);
        unsigned e=SC_EVENTS;
        for(unsigned k=0;k<SC_EVENTS;k++)if(sc_knows(w,c[i].id,k,now)&&(e==SC_EVENTS||w->event[k].serial>w->event[e].serial))e=k;
        if(e<SC_EVENTS&&!sc_stale(w,SC_G_REMARK+w->event[e].kind)){
            t->ev=(uint8_t)e;(void)sc_pick(w,SC_G_REMARK+w->event[e].kind,1u);
            sc_say(w,t,sc_remark[w->event[e].kind][sc_stance(w,c[i].id,e)>0]);
        }else if(p->party<=-2||(!p->met&&mp_tr(&a,MP_T_SUSPICION)>0.65f))SC_SAY(SC_G_WARY,"Keep walking, stranger.","I have nothing to say to you.");
        else if(p->met)SC_SAY(SC_G_AGAIN,"Back again?","Oh, you again. Welcome.");
        else SC_SAY(SC_G_HELLO,"Hello there!","Good day, travellers.");
        if(p->met<255u)p->met++;
        w->remark_ready=frame+480u;sc_speak(t,0,frame);
        return 1;
    }
    return 0;
}
/* The party stands next to a speaker who does not trust them: they stop. */
static inline int sc_overheard(ScWorld *w,ScTalk *t,const ScActor *c,unsigned n,int hx,int hy){
    if(t->n<2u||t->act==SC_A_END)return 0;
    for(unsigned k=0;k<t->n;k++){
        const ScActor *a=sc_actor(c,n,t->id[k]);const ScPerson *p=sc_find(w,t->id[k]);MpTraits q;
        if(!a||!p||p->party>-1||abs(a->x-hx)+abs(a->y-hy)>30)continue;
        sc_traits(t->id[k],&q);
        if(mp_tr(&q,MP_T_SUSPICION)<0.6f)continue;
        SC_SAY(SC_G_HUSH,"Not now. We are not alone.","Hush! They are listening.");
        t->act=SC_A_END;t->speaker=(uint8_t)k;return 1;
    }
    return 0;
}
/* One frame in which speech may show. `c`: the people in the picture;
 * hx,hy: the player's hero; `limit`: talks allowed at once (0: none new).
 * Returns a mask of the talks that began a line (for the log). */
static inline unsigned sc_tick(ScWorld *w,const ScActor *c,unsigned n,unsigned map,int hx,int hy,unsigned limit,uint32_t now,uint32_t frame){
    unsigned began=0;
    if(w->map!=map){                                   /* another place: nothing said there goes on here */
        w->map=(uint16_t)map;sc_hush(w);memset(w->rest,0,sizeof(w->rest));
        w->ready=frame+150u;w->remark_ready=frame+240u;
    }
    if(limit>SC_TALKS)limit=SC_TALKS;
    for(unsigned i=0;i<SC_TALKS;i++){
        ScTalk *t=&w->talk[i];
        if(!t->on)continue;
        int here=1;
        for(unsigned k=0;k<t->n;k++)here&=sc_actor(c,n,t->id[k])!=NULL;
        if(!here){sc_close(w,t,frame);continue;}       /* somebody left */
        if(frame<t->next)continue;
        if(sc_overheard(w,t,c,n,hx,hy)){sc_speak(t,t->speaker,frame);began|=1u<<i;continue;}
        if(sc_line(w,t,now,frame))began|=1u<<i;else sc_close(w,t,frame);
    }
    if(limit){
        uint8_t was[SC_TALKS];for(unsigned i=0;i<SC_TALKS;i++)was[i]=w->talk[i].on;
        if(!sc_hail(w,c,n,hx,hy,limit,now,frame)&&frame>=w->ready){
            w->ready=frame+40u;(void)sc_start(w,c,n,limit,now,frame);
        }
        for(unsigned i=0;i<SC_TALKS;i++)if(w->talk[i].on&&!was[i])began|=1u<<i;
    }
    return began;
}

/* ---- a question to the party, in the text box ----------------------------- */
/* What `id` wants to know from the party after a talk: an event they know and
 * have not asked about. SC_EVENTS: nothing, or not from a stranger. */
static inline unsigned sc_question_about(ScWorld *w,uint32_t id,uint32_t now){
    MpTraits a;sc_traits(id,&a);
    const ScPerson *p=sc_find(w,id);
    if(sc_sociable(&a)<0.42f||(p&&p->party<=-3))return SC_EVENTS;
    unsigned best=SC_EVENTS;
    for(unsigned e=0;e<SC_EVENTS;e++)
        if(sc_knows(w,id,e,now)&&!(p&&(p->asked>>e&1u))&&(best==SC_EVENTS||w->event[e].serial>w->event[best].serial))best=e;
    return best;
}
/* The words. Returns the number of answers (0: only news, no question). */
static inline unsigned sc_question(const ScWorld *w,uint32_t id,unsigned ev,char *out,size_t size){
    const ScEvent *e=&w->event[ev];char q[56];
    if(e->kind==SC_HEIR){snprintf(out,size,"%s:%s is dead, but %s leads that camp now. Be careful.",sc_name(id),e->other,e->who);return 0;}
    const char *who=e->kind==SC_SMASHED?e->other:e->who;
    switch(e->kind){
#define Q(k,f) case k:snprintf(q,sizeof(q),f,who);break
    Q(SC_SLAIN,"Did you kill %s?");Q(SC_LOST,"Did %s really beat you?");Q(SC_TRUCE,"You made peace with %s?");
    Q(SC_COWED,"Did %s flee from you?");Q(SC_MERCY,"You let %s live?");Q(SC_ALLY,"Is %s your friend now?");
    Q(SC_BROKEN,"Did you break your word to %s?");Q(SC_STORES,"Did you wreck the stores of %s?");
    Q(SC_FEAT,"Did you beat %s in the arena?");Q(SC_FELL,"Did %s beat you in the arena?");Q(SC_TRAVEL,"Were you really in %s?");
    Q(SC_CARRIED,"Were you hurt in %s?");Q(SC_THEFT,"The theft in %s. Was it you?");Q(SC_PROWLER,"The prowler in %s. Was it you?");
    Q(SC_GAME,"Did you win at %s?");
    default:snprintf(q,sizeof(q),"Did you break the %s here?",who);break;
#undef Q
    }
    snprintf(out,size,"%s:%s",sc_name(id),q);
    return 3;
}
static const char *const sc_answers[3]={"Yes","No","Why ask"};
/* What comes of the answer. Everything in the chronicle is true, so No is a
 * lie: who saw it, or trusts nobody, is not fooled. */
static inline void sc_answer(ScWorld *w,uint32_t id,unsigned ev,unsigned answer,uint32_t now,char *out,size_t size){
    ScPerson *p=sc_person(w,id,now);const uint32_t bit=1u<<ev;MpTraits a;sc_traits(id,&a);
    sc_learn(w,id,ev,now);p->asked|=bit;if(p->met<255u)p->met++;
    const int s=sc_stance(w,id,ev);const unsigned k=w->event[ev].kind;
    if(answer==1u){
        if((p->saw&bit)||mp_tr(&a,MP_T_SUSPICION)>0.5f){
            sc_step(&p->party,-2);snprintf(out,size,"%s:%s",sc_name(id),(p->saw&bit)?"I saw you! Do not lie to me.":"That is not what I hear. I will remember this.");
        }else snprintf(out,size,"%s:Oh. People do talk a lot.",sc_name(id));
        return;
    }
    if(answer==0u)sc_step(&p->party,s>0?1:mp_tr(&a,MP_T_HONESTY)>0.5f?1:0);     /* an honest word counts, liked or not */
    snprintf(out,size,"%s:%s",sc_name(id),sc_judge[k][s>0][0]);
}

/* ---- text (kept with the generals' record: older cores skip these lines) -- */
static inline size_t sc_format(const ScWorld *w,char *out,size_t cap){
    size_t n=0;char l[128];int k;
#define PUT() do{if(k>0&&n+(size_t)k<cap){memcpy(out+n,l,(size_t)k);n+=(size_t)k;}}while(0)
    if(cap)out[0]=0;
    for(unsigned i=0;i<SC_EVENTS;i++){const ScEvent *e=&w->event[i];if(!e->kind)continue;
        k=snprintf(l,sizeof(l),"NE %u %u %u %u %lX %lX %s|%s\n",i,e->kind,e->faction,e->map,(unsigned long)e->at,(unsigned long)e->serial,e->who,e->other);PUT();}
    for(unsigned i=0;i<SC_PEOPLE;i++){const ScPerson *p=&w->person[i];
        if(!p->id||!(p->told|p->saw|p->swayed|p->asked|p->met|(uint8_t)p->party))continue;
        k=snprintf(l,sizeof(l),"NP %lX %lX %lX %lX %lX %d %u %lX\n",(unsigned long)p->id,(unsigned long)p->told,(unsigned long)p->saw,
                   (unsigned long)p->swayed,(unsigned long)p->asked,p->party,p->met,(unsigned long)p->seen);PUT();}
    for(unsigned i=0;i<SC_PAIRS;i++){const ScPair *p=&w->pair[i];
        if(!p->a||(!p->discussed&&p->bond==(int)(sc_mix(p->a,p->b)%4u)-1))continue;
        k=snprintf(l,sizeof(l),"NB %lX %lX %lX %d %lX\n",(unsigned long)p->a,(unsigned long)p->b,(unsigned long)p->discussed,p->bond,(unsigned long)p->last);PUT();}
#undef PUT
    if(n<cap)out[n]=0;
    return n;
}
/* Replaces what `w` remembers. Bad lines are left out. Returns the events read. */
static inline unsigned sc_parse(ScWorld *w,const char *text){
    unsigned events=0,people=0,pairs=0;
    const uint32_t rng=w->rng;sc_reset(w,rng);
    for(const char *s=text;s&&*s;s=strchr(s,'\n'),s=s?s+1:NULL){
        unsigned long a,b,c,d,e,g;unsigned i,k,f,m;int v,used=0;
        if(!strncmp(s,"NE ",3)&&sscanf(s,"NE %u %u %u %u %lX %lX %n",&i,&k,&f,&m,&a,&b,&used)==6&&used&&
           i<SC_EVENTS&&k&&k<SC_KINDS&&f<6u&&m<0x200u&&!w->event[i].kind){
            ScEvent *x=&w->event[i];const char *t=s+used;size_t z=0;
            x->kind=(uint8_t)k;x->faction=(uint8_t)f;x->map=(uint16_t)m;x->at=(uint32_t)a;x->serial=(uint32_t)b;
            for(;*t&&*t!='|'&&*t!='\n';t++)if(z+1u<SC_NAME&&*t>=32&&*t<127)x->who[z++]=*t;
            z=0;
            if(*t=='|')for(t++;*t&&*t!='\n';t++)if(z+1u<SC_NAME&&*t>=32&&*t<127)x->other[z++]=*t;
            if(x->serial>w->serial)w->serial=x->serial;
            events++;
        }else if(!strncmp(s,"NP ",3)&&people<SC_PEOPLE&&sscanf(s,"NP %lX %lX %lX %lX %lX %d %u %lX",&a,&b,&c,&d,&e,&v,&m,&g)==8&&
                 a&&v>=-4&&v<=4&&m<256u){
            w->person[people++]=(ScPerson){(uint32_t)a,(uint32_t)b,(uint32_t)c,(uint32_t)d,(uint32_t)e,(uint32_t)g,(int8_t)v,(uint8_t)m};
        }else if(!strncmp(s,"NB ",3)&&pairs<SC_PAIRS&&sscanf(s,"NB %lX %lX %lX %d %lX",&a,&b,&c,&v,&d)==5&&a&&a<b&&v>=-4&&v<=4)
            w->pair[pairs++]=(ScPair){(uint32_t)a,(uint32_t)b,(uint32_t)c,(uint32_t)d,(int8_t)v};
    }
    uint32_t live=0;
    for(unsigned i=0;i<SC_EVENTS;i++)if(w->event[i].kind)live|=1u<<i;
    for(unsigned i=0;i<people;i++){ScPerson *p=&w->person[i];p->told&=live;p->saw&=live;p->swayed&=live;p->asked&=live;}
    for(unsigned i=0;i<pairs;i++)w->pair[i].discussed&=live;
    return events;
}
#endif
