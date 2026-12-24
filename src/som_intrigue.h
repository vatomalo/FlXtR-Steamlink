#ifndef FLXTR_SOM_INTRIGUE_H
#define FLXTR_SOM_INTRIGUE_H
/* ManaPlay, Expansion of Intrigue: the one engine under the Royal Court, the
 * Impostor's Guild, the Mysteries of Mana and the Treasure Hunters
 * (docs/SOM-INTRIGUE.md). It stands on som_manaplay.h: seats, traits,
 * statements, minds, credibility and contradictions are those of the Town of
 * Shadows. What it adds:
 *
 *   ground   a generated place with named spots, every one reachable
 *   bodies   people walk, use what stands at a spot, stop to talk
 *   sight    who sees whom, where, at what hour: a memory each has alone
 *   speech   a statement reaches whom it is said to and who stands near
 *   meeting  everybody together: speakers in turn, then a vote
 *   record   regulars who remember the player, wins, a reward paid once
 *
 * A ruleset (ItRules) gives the rest. Its AI decides from an ItView and
 * nothing else: the public board, its own sheet, its own mind, whom it sees
 * now. The truth is in the game struct and never in a view.
 *
 * Pure C99: no I/O, no allocation. ItGame is plain data, so a game saves as
 * bytes (it_save). The live half is som_intrigue_play.h. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "som_manaplay.h"

#define IT_W 32u
#define IT_H 40u
#define IT_CELLS (IT_W*IT_H)
#define IT_SEATS 10u
#define IT_SPOTS 12u
#define IT_NOWHERE 0xFFu
#define IT_UNSEEN 0xFEu
#define IT_TICK 16u                    /* frames in a tick: one step of 16 px */
#define IT_HOUR 60u                    /* ticks in an hour of the game: 16 s */
#define IT_PAST 5u                     /* hours before the game began (a mystery's day) */
#define IT_EARS 40u
#define IT_LINES 48u
#define IT_NOTES 8u
#define IT_HOT 8u
#define IT_SIGHT 6
enum {IT_COURT,IT_GUILD,IT_MYSTERY,IT_HUNT,IT_MODES};
static const char *const it_mode_name[IT_MODES]={"Royal Court","Impostor's Guild","Mysteries of Mana","Treasure Hunters"};
static const char *const it_mode_word[IT_MODES]={"court","guild","mystery","hunt"};

/* ---- the ground ---- */
enum {IT_K_NATURE,IT_K_SETTLED,IT_K_UNDER,IT_K_SACRED,IT_K_TECH,IT_KINDS};
static const char *const it_place_names[IT_KINDS][IT_SPOTS+2u]={
    {"square","well","mill","shrine","barn","orchard","ford","old oak","beehives","smithy","cabin","woodpile","pasture","bridge"},
    {"great hall","kitchen","armoury","library","chapel","cellar","gallery","treasury","guardroom","archive","bath","still room","stables","tower"},
    {"main shaft","pump","forge","lamp room","store","ore bins","winch","spring","tool rack","powder room","side shaft","mess","sump","assay desk"},
    {"nave","altar","font","crypt","bell rope","scriptorium","vestry","relic shrine","cloister","almonry","choir","sanctum","ossuary","garden"},
    {"bridge deck","boiler","pumps","signal room","stores","engine","workshop","sickbay","hold","chart room","coal bunk","condenser","crew room","cranes"}};
typedef struct {uint8_t x,y,name,kind;} ItSpot;      /* kind: which list of names */
typedef struct {
    uint8_t floor[IT_CELLS/8u];
    ItSpot spot[IT_SPOTS];uint8_t n;
} ItPlan;                                             /* what is saved */
typedef struct {ItPlan p;uint8_t far[IT_SPOTS][IT_CELLS];} ItGround;   /* 255: not reached */
#define IT_CELL(x,y) ((unsigned)(y)*IT_W+(unsigned)(x))
static inline int it_floor(const ItPlan *p,int x,int y){
    return x>0&&y>0&&x<(int)IT_W-1&&y<(int)IT_H-1&&(p->floor[IT_CELL(x,y)>>3]>>(IT_CELL(x,y)&7u)&1u);
}
static const int8_t it_dx[4]={0,0,1,-1},it_dy[4]={-1,1,0,0};          /* the game's walk: up, down, right, left */
static inline void it_flood(const ItPlan *p,unsigned from,uint8_t *far){
    uint16_t q[IT_CELLS];unsigned h=0,t=0;
    memset(far,255,IT_CELLS);far[from]=0;q[t++]=(uint16_t)from;
    while(h<t){
        const unsigned c=q[h++];const int x=(int)(c%IT_W),y=(int)(c/IT_W);
        for(unsigned d=0;d<4u;d++)if(it_floor(p,x+it_dx[d],y+it_dy[d])){
            const unsigned e=IT_CELL(x+it_dx[d],y+it_dy[d]);
            if(far[e]==255u){far[e]=(uint8_t)(far[c]<253u?far[c]+1u:253u);q[t++]=(uint16_t)e;}
        }
    }
}
static inline unsigned it_near_floor(const ItPlan *p,int x,int y){
    unsigned best=IT_CELLS;int d=1<<20;
    for(int j=1;j<(int)IT_H-1;j++)for(int i=1;i<(int)IT_W-1;i++)if(it_floor(p,i,j)){
        const int e=(i-x)*(i-x)+(j-y)*(j-y);if(e<d){d=e;best=IT_CELL(i,j);}}
    return best;
}
static inline void it_ground_again(ItGround *g){for(unsigned s=0;s<g->p.n;s++)it_flood(&g->p,IT_CELL(g->p.spot[s].x,g->p.spot[s].y),g->far[s]);}
/* The floor as generated, the middles of its rooms, and as many spots as
 * wanted: the meeting place by the arrival, the rooms, then always the place
 * farthest from all the others. Every spot is reached from every other, or
 * the ground is refused (0). */
static inline unsigned it_ground_build(ItGround *g,const uint8_t floor[IT_CELLS/8u],const uint8_t *plain,const uint8_t (*mid)[2],unsigned rooms,
                                       unsigned want,unsigned kind,uint64_t seed){
    MpRng r={seed^0x6702u};uint8_t least[IT_CELLS];
    memset(g,0,sizeof(*g));memcpy(g->p.floor,floor,sizeof(g->p.floor));
    if(want>IT_SPOTS)want=IT_SPOTS;
    kind%=IT_KINDS;
    ItPlan sight=g->p;                               /* places are where people can be seen: plain NULL is everywhere */
    if(plain){unsigned n=0;for(unsigned i=0;i<sizeof(sight.floor);i++){sight.floor[i]&=plain[i];for(unsigned k=0;k<8u;k++)n+=sight.floor[i]>>k&1u;}if(n<60u)return 0;}
    const unsigned first=it_near_floor(&sight,20,31);
    if(first>=IT_CELLS)return 0;
    uint8_t names[IT_SPOTS+2u];for(unsigned i=0;i<IT_SPOTS+2u;i++)names[i]=(uint8_t)i;
    for(unsigned i=IT_SPOTS+1u;i>1u;i--){const unsigned j=1u+mp_rng_below(&r,i);const uint8_t t=names[i];names[i]=names[j];names[j]=t;}
#define IT_ADD(C) do{const unsigned c_=(C);ItSpot *s_=&g->p.spot[g->p.n];s_->x=(uint8_t)(c_%IT_W);s_->y=(uint8_t)(c_/IT_W);\
        s_->name=names[g->p.n];s_->kind=(uint8_t)kind;it_flood(&g->p,c_,g->far[g->p.n]);\
        for(unsigned i_=0;i_<IT_CELLS;i_++)if(g->far[g->p.n][i_]<least[i_])least[i_]=g->far[g->p.n][i_];\
        g->p.n++;}while(0)
    memset(least,255,sizeof(least));IT_ADD(first);
    for(unsigned k=0;k<rooms&&g->p.n<want;k++){
        const unsigned c=it_near_floor(&sight,mid[k][0],mid[k][1]);
        if(c<IT_CELLS&&g->far[0][c]!=255u&&least[c]>=5u)IT_ADD(c);
    }
    while(g->p.n<want){
        unsigned best=IT_CELLS,score=0;
        for(unsigned i=0;i<IT_CELLS;i++){
            const int x=(int)(i%IT_W),y=(int)(i/IT_W);unsigned open=0;
            if(!it_floor(&sight,x,y)||g->far[0][i]==255u||least[i]<5u)continue;
            for(unsigned d=0;d<4u;d++)open+=(unsigned)it_floor(&g->p,x+it_dx[d],y+it_dy[d]);
            if(open<3u)continue;
            const unsigned v=least[i]*8u+open*4u+mp_rng_below(&r,8u);if(v>score){score=v;best=i;}
        }
        if(best>=IT_CELLS)break;
        IT_ADD(best);
    }
#undef IT_ADD
    return g->p.n>=6u?g->p.n:0u;
}
static inline const char *it_spot_name(const ItPlan *p,unsigned s){
    return s<p->n?it_place_names[p->spot[s].kind%IT_KINDS][p->spot[s].name%(IT_SPOTS+2u)]:"road";
}
/* The spot a cell belongs to: near enough to use what stands there. */
static inline unsigned it_spot_at(const ItGround *g,unsigned cell){
    unsigned best=IT_NOWHERE,d=3u;
    for(unsigned s=0;s<g->p.n;s++)if(g->far[s][cell]<d){d=g->far[s][cell];best=s;}
    return best;
}
static inline int it_sees(const ItPlan *p,int ax,int ay,int bx,int by){
    const int dx=bx-ax,dy=by-ay,n=abs(dx)>abs(dy)?abs(dx):abs(dy);
    if(n>IT_SIGHT)return 0;
    for(int i=1;i<n;i++)if(!it_floor(p,ax+(dx*i*2+(dx<0?-n:n))/(2*n),ay+(dy*i*2+(dy<0?-n:n))/(2*n)))return 0;
    return 1;
}

/* ---- the regulars ----
 * The same faces turn up at every table, with the same nature, and they
 * remember the player (ItRecord.regard). */
#define IT_REGULARS 16u
typedef struct {const char *name;uint8_t look;const char *nature;int8_t lean[MP_TRAITS];} ItRegular;
/* lean: honesty int obs conf persuasion suspicion loyalty courage caution aggression empathy risk deception memory independence conformity */
static const ItRegular it_regular[IT_REGULARS]={
    {"Hale",0,"steady and plain",{38,0,5,5,0,-10,35,15,10,-15,15,-15,-38,10,0,5}},
    {"Mira",1,"quick and watchful",{10,35,40,5,5,20,0,0,15,-10,0,-5,0,35,20,-20}},
    {"Tobin",2,"easily led",{10,-30,-15,-25,-15,-15,20,-20,10,-20,25,-10,-20,-15,-40,40}},
    {"Elsa",3,"proud and sharp",{-5,20,5,40,25,10,-10,20,-15,25,-25,15,10,10,30,-30}},
    {"Rook",4,"a born liar",{-42,20,10,25,35,5,-35,10,5,5,-25,25,42,10,20,-15}},
    {"Faye",5,"kind to a fault",{25,5,10,-10,10,-35,25,-5,5,-38,42,-10,-30,5,-10,15}},
    {"Corin",6,"hungry for gold",{-20,15,5,15,20,5,-30,10,-10,15,-30,35,25,0,20,-10}},
    {"Lio",7,"reckless",{0,-15,-10,30,5,-10,5,42,-42,30,0,42,0,-20,15,-10}},
    {"Wren",3,"quiet, forgets nothing",{15,25,35,-30,-20,15,10,-10,30,-25,5,-20,-5,42,15,-5}},
    {"Dalla",5,"suspicious of all",{10,10,25,15,-5,42,-10,10,20,15,-20,-10,0,20,25,-25}},
    {"Pim",2,"a gossip",{-5,-10,20,20,30,10,-15,-5,-20,0,15,10,10,10,-15,20}},
    {"Osric",0,"old and correct",{30,20,-10,20,10,15,30,-10,25,0,-5,-30,-25,-5,5,20}},
    {"Nell",1,"plays both sides",{-30,30,20,5,30,10,-38,-5,20,-15,-5,5,38,20,15,0}},
    {"Bram",4,"loud and loyal",{25,-20,-10,38,5,5,42,35,-25,35,5,15,-25,-10,-5,10}},
    {"Ysolde",7,"cool and clever",{-10,42,20,25,25,10,-5,5,20,0,-15,0,20,25,35,-30}},
    {"Kett",6,"nervous",{5,0,15,-40,-15,30,5,-38,40,-20,15,-25,-5,10,-25,25}}};
static inline void it_traits(MpTraits *t,unsigned who){
    MpRng r={0xFACE00u+who};
    for(unsigned k=0;k<MP_TRAITS;k++){const int v=50+it_regular[who%IT_REGULARS].lean[k]+(int)mp_rng_below(&r,9u)-4;t->v[k]=(uint8_t)(v<5?5:v>95?95:v);}
}

/* ---- settings and the lasting record ---- */
enum {IT_LEVEL_AUTO,IT_LEVEL_BEGINNER,IT_LEVEL_STANDARD,IT_LEVEL_ADVANCED,IT_LEVELS};
enum {IT_SHORT,IT_NORMAL,IT_LONG,IT_LENGTHS};
typedef struct {uint8_t people,length,level,twist,land;} ItConfig;    /* people 5..9; twist: the ruleset's own switch; land: 255 = by turns */
static const char *const it_length_name[IT_LENGTHS]={"short","normal","long"};
static const char *const it_level_name[IT_LEVELS]={"rising level","easy","fair","hard"};
typedef struct {uint8_t won,grade,people,land;uint16_t minutes;} ItPast;
typedef struct {
    ItConfig cfg[IT_MODES];
    uint32_t played[IT_MODES],won[IT_MODES],best[IT_MODES],left,next;
    ItPast last[IT_MODES][4];uint8_t nlast[IT_MODES];
    int8_t regard[IT_REGULARS];uint16_t met[IT_REGULARS];
    uint32_t owed,settled;               /* GP not yet in the purse; the last game counted */
} ItRecord;
static inline void it_record_init(ItRecord *r){
    memset(r,0,sizeof(*r));
    static const uint8_t people[IT_MODES]={8,8,7,6};
    for(unsigned m=0;m<IT_MODES;m++){r->cfg[m].people=people[m];r->cfg[m].length=IT_NORMAL;r->cfg[m].twist=1;r->cfg[m].land=255u;}
}
static inline unsigned it_level(const ItRecord *r,unsigned mode){
    const unsigned l=r->cfg[mode%IT_MODES].level;
    if(l!=IT_LEVEL_AUTO)return l-1u;
    return r->played[mode%IT_MODES]<2u?MP_DIFF_BEGINNER:r->played[mode%IT_MODES]<6u?MP_DIFF_STANDARD:MP_DIFF_ADVANCED;
}
/* One line for each thing kept, numbers only: the file stays readable. */
static inline size_t it_record_write(const ItRecord *r,char *out,size_t cap){
    size_t n=0;
#define IT_P(...) do{const int k_=snprintf(out+n,cap-n,__VA_ARGS__);if(k_<0||(size_t)k_>=cap-n)return 0;n+=(size_t)k_;}while(0)
    IT_P("som-intrigue 1\nsum %lu %lu %lu %lu\n",(unsigned long)r->left,(unsigned long)r->next,(unsigned long)r->owed,(unsigned long)r->settled);
    for(unsigned m=0;m<IT_MODES;m++){
        const ItConfig *c=&r->cfg[m];
        IT_P("mode %u %lu %lu %lu %u %u %u %u %u\n",m,(unsigned long)r->played[m],(unsigned long)r->won[m],(unsigned long)r->best[m],c->people,c->length,c->level,c->twist,c->land);
        for(unsigned k=r->nlast[m];k-->0u;)IT_P("past %u %u %u %u %u %u\n",m,r->last[m][k].won,r->last[m][k].grade,r->last[m][k].people,r->last[m][k].land,r->last[m][k].minutes);
    }
    for(unsigned i=0;i<IT_REGULARS;i++)if(r->met[i]||r->regard[i])IT_P("who %u %d %u\n",i,r->regard[i],r->met[i]);
    IT_P("end\n");
#undef IT_P
    return n;
}
static inline void it_record_past(ItRecord *r,unsigned m,ItPast p){
    memmove(r->last[m]+1,r->last[m],3u*sizeof(ItPast));r->last[m][0]=p;if(r->nlast[m]<4u)r->nlast[m]++;
}
static inline int it_record_read(ItRecord *out,const char *t){
    ItRecord r;it_record_init(&r);unsigned long a,b,c,d;unsigned m,e,f,g,h,k;int reg;
    if(!t||sscanf(t,"som-intrigue %u",&m)!=1||m!=1u||!strstr(t,"\nend"))return 0;
    for(const char *p=strchr(t,'\n');p&&*++p;p=strchr(p,'\n')){
        if(!strncmp(p,"sum ",4)){if(sscanf(p+4,"%lu %lu %lu %lu",&a,&b,&c,&d)!=4)return 0;r.left=(uint32_t)a;r.next=(uint32_t)b;r.owed=(uint32_t)(c>9999ul?9999ul:c);r.settled=(uint32_t)d;}
        else if(!strncmp(p,"mode ",5)){
            if(sscanf(p+5,"%u %lu %lu %lu %u %u %u %u %u",&m,&a,&b,&c,&e,&f,&g,&h,&k)!=9||m>=IT_MODES)return 0;
            r.played[m]=(uint32_t)a;r.won[m]=(uint32_t)b;r.best[m]=(uint32_t)c;
            ItConfig *q=&r.cfg[m];q->people=(uint8_t)(e<5u?5u:e>9u?9u:e);q->length=(uint8_t)(f%IT_LENGTHS);q->level=(uint8_t)(g%IT_LEVELS);q->twist=(uint8_t)(h&1u);q->land=(uint8_t)k;
        }else if(!strncmp(p,"past ",5)){
            if(sscanf(p+5,"%u %u %u %u %u %u",&m,&e,&f,&g,&h,&k)!=6||m>=IT_MODES)return 0;
            it_record_past(&r,m,(ItPast){(uint8_t)e,(uint8_t)f,(uint8_t)g,(uint8_t)h,(uint16_t)k});
        }else if(!strncmp(p,"who ",4)){
            if(sscanf(p+4,"%u %d %u",&m,&reg,&e)!=3||m>=IT_REGULARS)return 0;
            r.regard[m]=(int8_t)(reg<-100?-100:reg>100?100:reg);r.met[m]=(uint16_t)e;
        }
    }
    *out=r;return 1;
}

/* ---- a game ---- */
enum {IT_PH_BRIEF,IT_PH_PLAY,IT_PH_MEET,IT_PH_END};
enum {IT_ACT_IDLE,IT_ACT_GO,IT_ACT_SEEK,IT_ACT_USE,IT_ACT_TALK,IT_ACT_WAIT,IT_ACTS};
enum {IT_IN,IT_GONE,IT_FREE};           /* body.out: in the game, out of it, out of it and safe */
typedef struct {
    uint8_t x,y,act,to,with,arg,out,carry;
    uint16_t left,tries;                 /* ticks of the act; steps that failed in a row */
    uint8_t live,want;                   /* live: the game's own actor walks; want: the step it is asked to take + 1 */
    MpStmt st;                           /* what it goes to say */
} ItBody;
typedef struct {
    MpMind m;
    MpStmt ear[IT_EARS];uint8_t near_;   /* what was said within its hearing, a ring */
    uint8_t nseen;                       /* statements heard in all, for the ring */
    uint8_t saw[IT_SEATS][3];            /* the last it noted of each: hour, spot, what */
    uint8_t self[2];
} ItMind;
typedef struct {uint8_t who,to;uint16_t tick;MpStmt st;char text[100];} ItLine;
enum {IT_M_NONE,IT_M_GATHER,IT_M_SPEAK,IT_M_VOTE,IT_M_TELL};
typedef struct {
    uint8_t step,kind,caller,subject,turn,round,rounds,sent,spot;
    uint8_t vote[IT_SEATS];uint16_t until;
} ItMeet;
typedef struct {
    uint32_t act[IT_ACTS],use,talk,said,lies,caught,again,meetings,votes,goals;uint64_t kinds;   /* kinds: bits of statement types */
    uint16_t by_talk[IT_SEATS],by_bad[IT_SEATS],by_lie[IT_SEATS];       /* who did what: for the reports */
} ItStats;
typedef struct {uint8_t spot,seat,page,arg;} ItTalk;    /* what the player's talk is about: a seat, or IT_NOWHERE and a spot */
typedef struct {
    uint8_t kind,scene,lo,hi,nclue,shown,tell,looks_n;
    uint8_t shoe[IT_SEATS],hand[IT_SEATS],trade[IT_SEATS];
} MyBoard;
#define MY_CLUES 7u
typedef struct {uint8_t kind,value,spot,pad;} MyClue;
typedef struct {
    MyBoard pub;
    uint8_t culprit,mate,slot,hide,liar,truth_place,moved,confessed;
    uint8_t place[IT_SEATS][IT_PAST],motive[IT_SEATS],asked[IT_SEATS][4];
    MyClue clue[MY_CLUES];uint8_t got[IT_SEATS];   /* got: bits of clues found, own */
    uint8_t recovered,accused,verdict,ending,fresh,talked;
    uint8_t want[IT_SEATS];               /* the AI's own thread: whom it still means to ask */
} MyCase;
#define GD_TASKS 4u
typedef struct {
    uint8_t need[IT_SPOTS],done[IT_SPOTS],broken[IT_SPOTS],hall,alarms;
    uint16_t whole;uint8_t flight;uint16_t flight_left;
    uint8_t calls[IT_SEATS],loyal,threats;     /* how many of each began the game: told to all */
} GdBoard;
typedef struct {
    uint8_t task[GD_TASKS],left[GD_TASKS],ntask,errand,errand_left,parcels,cool,strikes,log_spot,dazed;
} GdSheet;
typedef struct {
    GdBoard pub;GdSheet own[IT_SEATS];
    uint8_t role[IT_SEATS],log[IT_SPOTS][3][2];  /* who used a post last: seat, hour */
    uint8_t body[IT_SEATS],bodies;               /* laid low and not yet found: spot + 1 */
    uint8_t ending;
} GdWork;
#define CT_LAWS 5u
#define CT_CLAIMS 3u
#define CT_CROWN CT_LAWS                          /* a matter: a law, or the crown */
typedef struct {
    uint8_t day,days,law[4],nlaw,passed,failed;   /* bits of laws */
    uint8_t claimant[CT_CLAIMS],nclaim,weight[IT_SEATS],standing[IT_SEATS],guilty,crowned;   /* guilty: how many; crowned: seat + 1 */
    uint8_t bloc[IT_SEATS],fallen[IT_SEATS],trials;    /* a pact is announced: the lowest seat in it + 1 */
    uint16_t left;                                /* ticks until the council meets */
} CtBoard;
typedef struct {
    uint8_t goal,target,want,gold,stance;         /* what it wants; stance: bits of laws it favours */
    uint8_t letter,forged,found;                  /* seat a letter in its hands is about + 1; its own forgery; letters read */
    int8_t like[CT_CLAIMS];
    uint8_t asked[IT_SEATS],given[IT_SEATS];      /* whom it asked: bits of matters; whom it paid */
    uint8_t word[CT_LAWS+1u];                     /* its word: 0 none; laws: 1 against, 2 for; crown: seat + 1 */
    uint8_t fear;                                 /* who holds a letter over it + 1 */
    uint8_t ask_by,ask_what,ask_how,ask_gold;     /* somebody waits for its answer: seat + 1, matter, how, gold */
    uint8_t broke;
} CtSheet;
typedef struct {
    CtBoard pub;CtSheet own[IT_SEATS];
    uint8_t secret[IT_SPOTS],sin[IT_SEATS],ending;   /* a letter lies at a spot: seat + 1; who has something to hide */
    uint8_t proof_true,meets,bribes,threats,broken;
} CtCourt;
typedef struct {
    uint8_t lock[IT_SPOTS],lever,lever_down;      /* lock: 0 none, 1 needs two, 2 the lever. The old maps show both */
    uint8_t home[IT_SEATS];
} ThBoard;
typedef struct {
    uint8_t worth[IT_SPOTS],ally,plan,load,items,trap,stun,robbed,betrayed;   /* worth: known + 1; plan: spot + 1 agreed with the ally */
    uint8_t ask_by,ask_plan;                      /* somebody waits for an answer: seat + 1 */
    uint8_t open[IT_SPOTS];                       /* seen with its own eyes: emptied */
} ThSheet;
typedef struct {
    ThBoard pub;ThSheet own[IT_SEATS];
    uint8_t worth[IT_SPOTS],trap[IT_SPOTS],open[IT_SPOTS],pot[IT_SEATS];   /* trap: seat + 1; pot: brought out */
    uint8_t ending,thefts,pacts,shared;
} ThHunt;
typedef struct {uint8_t over,won,grade,side;uint16_t gp;uint32_t winners;int16_t regard[IT_SEATS];} ItEnd;
typedef struct ItGame {
    uint32_t magic,size;
    uint8_t mode,phase,n,difficulty,length,twist,land,pace;
    uint64_t seed;uint32_t number,tick,limit;
    MpSeat seat[IT_SEATS];uint8_t who[IT_SEATS];      /* the regular in each seat (255 the player) */
    ItBody body[IT_SEATS];ItMind mind[IT_SEATS];MpPublic pub;
    ItMeet meet;ItTalk talk;
    struct {uint8_t hour,spot;} hot[IT_HOT];uint8_t nhot;      /* told to all: something was done there then */
    ItLine line[IT_LINES];uint16_t nline;
    uint8_t said[IT_SEATS][MP_S_TYPES];uint16_t echo[16];uint8_t necho;
    char note[IT_NOTES][100];uint8_t nnote;
    struct {uint8_t ready,vote;MpStmt st;} in;        /* the player's word at a meeting */
    MpRng rng;ItStats stats;ItEnd end;
    union {MyCase my;GdWork gd;CtCourt ct;ThHunt th;} u;
} ItGame;
#define IT_MAGIC 0x31544E49u           /* INT1: change with the layout */

typedef struct {
    MpView v;const ItMind *mind;const ItGround *g;const ItBody *self;
    const void *board,*mine;             /* the ruleset's public board; this seat's own sheet */
    const uint8_t (*hot)[2];uint8_t nhot,n,mode,phase,meet_kind,meet_subject,meet_caller,meet_round;
    uint8_t at[IT_SEATS];                /* where someone in sight stands: spot, IT_NOWHERE on the way, IT_UNSEEN */
    uint8_t busy[IT_SEATS];              /* in sight: what it is doing (IT_ACT_*) */
    uint8_t in[IT_SEATS];                /* still in the game: told to all */
    uint8_t spot;uint32_t tick,limit;uint8_t hour;
} ItView;
typedef struct {uint8_t act,to,with,arg;uint16_t ticks;MpStmt st;} ItChoice;
typedef struct {
    char text[100];char label[4][16];uint8_t act[4],arg[4];unsigned n;
} ItMenu;
typedef void (*ItRow)(void *ctx,unsigned ink,const char *text);
enum {IT_INK_TITLE,IT_INK_TEXT,IT_INK_DIM,IT_INK_GOOD,IT_INK_BAD,IT_INK_YOU};
typedef struct {
    const MpRuleset *roles;unsigned min,max;
    int (*setup)(ItGame*,const ItGround*);
    void (*tick)(ItGame*,const ItGround*);                         /* once a tick while playing */
    void (*decide)(const ItView*,MpRng*,ItChoice*);
    void (*use)(ItGame*,const ItGround*,unsigned seat,unsigned arg);     /* an act at a spot is done */
    void (*tell)(ItGame*,const ItGround*,unsigned from,unsigned to,const MpStmt*);  /* what the hearer does about it, after hearing */
    void (*speak)(const ItView*,MpRng*,MpStmt*);
    unsigned (*vote)(const ItView*,MpRng*);
    void (*verdict)(ItGame*,const ItGround*);
    unsigned (*menu)(const ItGame*,const ItGround*,ItMenu*);
    void (*choose)(ItGame*,const ItGround*,unsigned act,unsigned arg);
    void (*status)(const ItGame*,const ItGround*,char*,size_t);
    void (*journal)(const ItGame*,const ItGround*,ItRow,void*);
    const void *(*board)(const ItGame*);const void *(*sheet)(const ItGame*,unsigned);
    const char *(*mark)(const ItGame*,const ItGround*,unsigned spot,unsigned *look);     /* what the player sees standing at a spot */
} ItRules;
/* a row of the journal; a journal has `row`, `x` and char t[160] */
#define IT_R(INK,...) do{snprintf(t,sizeof(t),__VA_ARGS__);row(x,(INK),t);}while(0)
static const ItRules *it_rules(unsigned mode);

/* ---- small words ---- */
static inline unsigned it_hour(const ItGame *s){return IT_PAST+s->tick/IT_HOUR;}
static inline const char *it_name(const ItGame *s,unsigned who){return who<s->n?s->seat[who].name:"nobody";}
static inline const char *it_num(unsigned n,char out[24]){
    static const char *const low[20]={"no","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen",
        "fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
    static const char *const ten[10]={"","","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    if(n<20u)snprintf(out,24u,"%s",low[n]);
    else if(n<100u)snprintf(out,24u,"%s%s%s",ten[n/10u],n%10u?" ":"",n%10u?low[n%10u]:"");
    else snprintf(out,24u,"countless");
    return out;
}
static inline const char *it_when(unsigned now,unsigned hour){
    static const char *const past[IT_PAST]={"in the morning","at noon","at dusk","in the evening","at midnight"};
    if(hour<IT_PAST)return past[hour];
    return hour>=now?"just now":hour+1u>=now?"a moment ago":hour+3u>=now?"a while ago":"earlier";
}
/* A sentence that begins with a number or a name still begins like one. */
static inline void it_proper(char *t){
    int start=1;
    for(;*t;t++){
        if(start&&*t>='a'&&*t<='z')*t=(char)(*t-32);
        if(*t!=' ')start=*t=='.'||*t=='!'||*t=='?';}
}
static inline void it_note(ItGame *s,const char *fmt,...){
    if(s->nnote>=IT_NOTES){memmove(s->note,s->note+1,sizeof(s->note[0])*(IT_NOTES-1u));s->nnote=IT_NOTES-1u;}
    va_list a;va_start(a,fmt);vsnprintf(s->note[s->nnote],sizeof(s->note[0]),fmt,a);va_end(a);it_proper(s->note[s->nnote++]);
}

/* ---- memory ----
 * Full, it forgets a passing sight of the game first, never what it knows
 * of the day before or a piece of evidence. */
static inline void it_fact(ItMind *q,unsigned kind,unsigned hour,unsigned subject,unsigned value,uint32_t mask){
    MpMind *m=&q->m;
    if(m->nfact>=MP_FACTS){
        unsigned k=0;while(k<m->nfact&&!((m->fact[k].kind==MP_F_SAW||m->fact[k].kind==MP_F_SELF)&&m->fact[k].night>=IT_PAST))k++;
        if(k==m->nfact)k=0;
        memmove(m->fact+k,m->fact+k+1u,sizeof(MpFact)*(m->nfact-k-1u));m->nfact--;
    }
    mp_mind_fact(m,(uint8_t)kind,(uint8_t)hour,(uint8_t)subject,(uint8_t)value,mask);
}
static inline const MpFact *it_find(const ItMind *q,unsigned kind,int hour,int subject,int value){
    for(unsigned i=q->m.nfact;i-->0u;){const MpFact *f=&q->m.fact[i];
        if(f->kind==kind&&(hour<0||f->night==hour)&&(subject<0||f->subject==subject)&&(value<0||f->value==value))return f;}
    return NULL;
}
static inline unsigned it_ears(const ItMind *q){return q->nseen<IT_EARS?q->nseen:IT_EARS;}
static inline int it_hot(const ItView *v,unsigned hour,unsigned spot){
    for(unsigned i=0;i<v->nhot;i++)if(v->hot[i][0]==hour&&v->hot[i][1]==spot)return 1;
    return 0;
}
/* One statement reaches one mind. The words of others are weighed against
 * what it saw itself, then against what still others said. Told the same
 * thing twice, nobody believes it more. */
static inline int it_hear(ItMind *q,const ItView *v,const MpStmt *st){
    MpMind *m=&q->m;const MpTraits *t=v->v.traits;const unsigned sp=st->speaker,x=st->subject;int caught=0;
    if(sp==m->self||sp>=v->n)return 0;
    const unsigned ears=it_ears(q);
    for(unsigned i=0;i<ears;i++){const MpStmt *o=&q->ear[i];
        if(o->speaker==sp&&o->type==st->type&&o->subject==x&&o->subject2==st->subject2&&o->night==st->night&&o->value==st->value&&o->role==st->role)return 0;}
    const float c=mp_cred(m,sp);
#define IT_LIAR(W) do{mp_nudge(m,t,sp,(W));m->trust[sp]=mp_clampf(m->trust[sp]-1.5f,-3,3);it_fact(q,MP_F_LIE,st->night,sp,st->subject2,1u);caught=1;}while(0)
    if(st->type==MP_S_PLACE){
        const MpFact *saw=it_find(q,MP_F_SAW,st->night,(int)sp,-1),*here=it_find(q,MP_F_SELF,st->night,-1,st->subject2);
        /* In an hour of the past everybody stayed in one place. In an hour of
         * the game people come through several, and to name one of them is no
         * lie; to keep quiet about the place where it happened is. */
        const int live=st->night>=IT_PAST;int hidden=0;
        if(live&&!it_hot(v,st->night,st->subject2))for(unsigned i=0;i<v->nhot;i++)hidden|=v->hot[i][0]==st->night&&it_find(q,MP_F_SAW,st->night,(int)sp,v->hot[i][1])!=NULL;
        if(live?hidden:saw&&!it_find(q,MP_F_SAW,st->night,(int)sp,st->subject2))IT_LIAR(2.4f);
        else if(saw)m->trust[sp]+=0.3f;
        else if(!live&&here&&mp_notices(m,t,v->v.difficulty,0))IT_LIAR(1.4f);          /* I was there, and you were not */
        else for(unsigned i=0;i<ears;i++){const MpStmt *o=&q->ear[i];
            if(o->type==MP_S_SAW&&o->subject==sp&&o->night==st->night&&o->subject2!=st->subject2&&(!live||it_hot(v,o->night,o->subject2))&&mp_notices(m,t,v->v.difficulty,0)){
                mp_conflict(m,t,o->speaker,(uint8_t)sp,MP_REF_NONE,MP_REF_NONE,1.6f);caught=1;break;}}
    }else if(st->type==MP_S_SAW&&x<v->n){
        if(x==m->self){
            const MpFact *mine=it_find(q,MP_F_SELF,st->night,-1,-1);
            const int whole=m->nfact<MP_FACTS||st->night<IT_PAST||(m->nfact&&it_find(q,MP_F_SELF,(int)st->night-1,-1,-1));       /* nothing of that hour forgotten */
            if(mine&&whole&&!it_find(q,MP_F_SELF,st->night,-1,st->subject2)&&!m->lied)IT_LIAR(3.0f);
            else m->danger[sp]+=0.5f;
        }else{
            const MpFact *own=it_find(q,MP_F_SAW,st->night,(int)x,-1);
            if(own&&!it_find(q,MP_F_SAW,st->night,(int)x,st->subject2)){if(st->night<IT_PAST)IT_LIAR(2.2f);}
            else{
                if(it_hot(v,st->night,st->subject2))mp_nudge(m,t,x,(st->value&2u?2.6f:1.7f)*c);
                else if(st->value)mp_nudge(m,t,x,(st->value&2u?1.6f:0.5f)*c);
                for(unsigned i=0;i<ears;i++){const MpStmt *o=&q->ear[i];
                    if(o->type==MP_S_PLACE&&o->speaker==x&&o->night==st->night&&o->subject2!=st->subject2&&st->night<IT_PAST&&mp_notices(m,t,v->v.difficulty,0)){
                        mp_conflict(m,t,(uint8_t)sp,(uint8_t)x,MP_REF_NONE,MP_REF_NONE,1.6f);caught=1;break;}}
            }
        }
    }else if(st->type==MP_S_MOTIVE&&x<v->n){
        if(!it_find(q,MP_F_MOTIVE,-1,(int)x,st->value))it_fact(q,MP_F_MOTIVE,0,x,st->value,1u<<sp);
        mp_nudge(m,t,x,0.35f*c);
    }else if(st->type==MP_S_BROKEN&&x<v->n)m->trust[x]=mp_clampf(m->trust[x]-0.8f*c,-3,3);
    else if(st->type<=MP_S_REVISE)mp_mind_hear(m,&v->v,st);
#undef IT_LIAR
    m->trust[sp]=mp_clampf(m->trust[sp],-3.0f,3.0f);
    q->ear[q->near_]=*st;q->near_=(uint8_t)((q->near_+1u)%IT_EARS);if(q->nseen<255u)q->nseen++;
    return caught;
}

/* ---- the view ---- */
static inline void it_view(const ItGame *s,const ItGround *g,unsigned who,ItView *v){
    const ItRules *r=it_rules(s->mode);const ItBody *b=&s->body[who];
    memset(v,0,sizeof(*v));
    v->v=(MpView){&s->pub,&s->mind[who].m,&s->seat[who].traits,r->roles,s->difficulty};
    v->mind=&s->mind[who];v->g=g;v->self=b;v->board=r->board(s);v->mine=r->sheet(s,who);
    v->hot=(const uint8_t(*)[2])(const void*)s->hot;v->nhot=s->nhot;v->n=s->n;v->mode=s->mode;v->phase=s->phase;
    v->meet_kind=s->meet.kind;v->meet_subject=s->meet.subject;v->meet_caller=s->meet.caller;v->meet_round=s->meet.round;
    v->tick=s->tick;v->limit=s->limit;v->hour=(uint8_t)it_hour(s);v->spot=(uint8_t)it_spot_at(g,IT_CELL(b->x,b->y));
    for(unsigned i=0;i<IT_SEATS;i++){
        v->at[i]=IT_UNSEEN;v->in[i]=i<s->n&&s->body[i].out==IT_IN;
        if(i>=s->n||s->body[i].out||!it_sees(&g->p,b->x,b->y,s->body[i].x,s->body[i].y))continue;
        v->at[i]=(uint8_t)it_spot_at(g,IT_CELL(s->body[i].x,s->body[i].y));v->busy[i]=s->body[i].act;
    }
}

/* ---- speech ---- */
static inline size_t it_words(char *out,size_t cap,const ItGame *s,const ItGround *g,const MpStmt *st,unsigned turn);
/* Who hears it: whom it is said to, and whoever stands within a few steps and
 * listens. At a meeting everybody. Returns the listeners. */
static inline uint32_t it_say(ItGame *s,const ItGround *g,unsigned to,MpStmt st){
    const unsigned sp=st.speaker;uint32_t ear=0;
    if(sp>=s->n)return 0;
    st.id=0xFFFEu;st.day=s->pub.day;st.phase=s->phase;
    for(unsigned i=0;i<s->n;i++){
        if(i==sp||s->body[i].out)continue;
        const int near_=abs((int)s->body[i].x-(int)s->body[sp].x)<=3&&abs((int)s->body[i].y-(int)s->body[sp].y)<=3&&
                        it_sees(&g->p,s->body[i].x,s->body[i].y,s->body[sp].x,s->body[sp].y);
        if(i==to||s->phase==IT_PH_MEET||(near_&&(s->seat[i].human||mp_rng_unit(&s->rng)<0.3f+0.6f*mp_tr(&s->seat[i].traits,MP_T_OBSERVATION))))ear|=1u<<i;
    }
    for(unsigned i=0;i<s->n;i++)if(ear>>i&1u){
        ItView v;it_view(s,g,i,&v);s->stats.caught+=(uint32_t)it_hear(&s->mind[i],&v,&st);}
    if(st.type==MP_S_CLAIM_ROLE&&s->phase==IT_PH_MEET)s->pub.claim[sp]=(uint8_t)(st.role+1u);
    /* the words */
    char text[100]={0};const unsigned turn=s->said[sp][st.type%MP_S_TYPES]++;
    it_words(text,sizeof(text),s,g,&st,turn);it_proper(text);
    uint32_t h=2166136261u;for(const char *p=text;*p;p++)h=(h^(uint8_t)*p)*16777619u;
    const uint16_t e=(uint16_t)(h^h>>16);
    for(unsigned i=0;i<16u;i++)if(s->echo[i]==e){s->stats.again++;break;}
    s->echo[s->necho++&15u]=e;s->stats.said++;s->stats.kinds|=1ull<<(st.type&63u);
    if((ear&1u)||!sp){
        ItLine *l=&s->line[s->nline++%IT_LINES];l->who=(uint8_t)sp;l->to=(uint8_t)to;l->tick=(uint16_t)s->tick;l->st=st;memcpy(l->text,text,sizeof(text));
    }
    return ear;
}
static inline MpStmt it_stmt(unsigned who,unsigned type,unsigned subject,unsigned place,unsigned hour,unsigned value){
    MpStmt st=mp_stmt((uint8_t)who,(uint8_t)type);st.subject=(uint8_t)subject;st.subject2=(uint8_t)place;st.night=(uint8_t)hour;st.value=(uint8_t)value;return st;
}
static inline const char *it_pick(const char *const *v,unsigned n,unsigned turn,unsigned who){return v[(turn+who*3u)%n];}
/* Words for a statement: several for each, taken in turn by each speaker, in
 * the manner of who speaks: the sure ones say it flat, the careful ask. */
static inline size_t it_words(char *out,size_t cap,const ItGame *s,const ItGround *g,const MpStmt *st,unsigned turn){
    const unsigned w=st->speaker,v=turn+w;const MpTraits *t=&s->seat[w].traits;
    const char *a=st->subject<s->n?s->seat[st->subject].name:"nobody",*p=it_spot_name(&g->p,st->subject2),*when=it_when(it_hour(s),st->night);
    const int bold=mp_tr(t,MP_T_CONFIDENCE)>0.6f,soft=mp_tr(t,MP_T_EMPATHY)>0.65f;int k=0;
#define IT_W4(A,B,C,D,...) k=snprintf(out,cap,(v&3u)==0?(A):(v&3u)==1?(B):(v&3u)==2?(C):(D),__VA_ARGS__)
    switch(st->type){
    case MP_S_PLACE:
        if(bold)IT_W4("The %s, %s. Ask anyone.","I was at the %s %s. Write it down.","The %s. I was there %s, no secret.","You want to know? The %s, %s.",p,when);
        else IT_W4("I was at the %s %s.","Let me think. The %s, %s.","The %s, I believe, %s.","I was only at the %s %s.",p,when);
        break;
    case MP_S_SAW:
        if(st->value&2u)IT_W4("I saw %s do something to the %s %s.","%s had their hands on the %s %s.","%s was meddling with the %s %s. I saw it.","It was %s at the %s %s. Not working, either.",a,p,when);
        else if(st->value&1u)IT_W4("%s carried something away from the %s %s.","I saw %s near the %s %s with a bundle.","%s left the %s %s, hiding something.","A bundle, yes. %s had it at the %s %s.",a,p,when);
        else if(bold)IT_W4("%s was at the %s %s. I am sure.","I saw %s at the %s %s. Plain as day.","%s? The %s, %s.","%s stood by the %s %s.",a,p,when);
        else IT_W4("I think I saw %s at the %s %s.","%s was at the %s %s, if I remember right.","There was %s, at the %s %s.","%s passed by the %s %s.",a,p,when);
        break;
    case MP_S_ASK_SAW:IT_W4("%s, whom did you see %s?","Who was about, %s, %s?","%s, did you notice anybody %s?","Tell me, %s, who was with you %s?",a,when);break;
    case MP_S_ASK_PLACE:IT_W4("%s, where were you %s?","And you, %s? Where were you %s?","%s, tell me where you were %s.","Where could I have found you, %s, %s?",a,when);break;
    case MP_S_ASK_SITE:IT_W4("%s, found anything worth the walk?","What do you know of this place, %s?","%s, shall we trade what we know?","Any luck, %s?",a);break;
    case MP_S_SITE:
        if(!st->value)IT_W4("The %s is empty. Save your feet.","Nothing at the %s. I looked.","Do not bother with the %s.","The %s? Dust and spiders.",p);
        else if(st->value>=4u)IT_W4("There is a real prize at the %s.","The %s! I would go there first.","They say the best of it lies at the %s.","The %s holds something great.",p);
        else IT_W4("There is something at the %s.","The %s is worth a look.","A little something lies at the %s.","I would try the %s.",p);
        break;
    case MP_S_JOIN:IT_W4("%s, shall we do this together?","Two pairs of hands are better, %s. Join me?","%s, let us share what we find.","I could use a partner, %s.",a);break;
    case MP_S_PART:IT_W4("Our ways part here, %s.","I go on alone, %s.","This was all, %s. Good luck.","No more sharing, %s.",a);break;
    case MP_S_YES:k=snprintf(out,cap,"%s",(turn%7u)==6u?"So be it.":(turn%7u)==5u?"Good. I like that.":(turn%7u)==4u?"With you? Gladly.":(v&3u)==0?"Agreed.":(v&3u)==1?"Very well. You have my word.":(v&3u)==2?"Yes. Let us do that.":bold?"Done!":"All right, then.");break;
    case MP_S_NO:k=snprintf(out,cap,"%s",(turn%9u)==8u?"My mind is made up.":(turn%9u)==7u?"Ask me again another day.":(turn%9u)==6u?"What would people say?":(turn%9u)==5u?"I cannot. Do not press me.":(turn%9u)==4u?(bold?"Never.":"Better not."):(v&3u)==0?(soft?"I am sorry, no.":"No."):(v&3u)==1?"I would rather not.":(v&3u)==2?"Not for that.":bold?"You must be joking.":"Ask somebody else.");break;
    case MP_S_MOTIVE:{
        static const char *const why[6]={"is deep in debt","carries an old grudge","was passed over","guards a secret","wanted it for years","quarrelled about it"};
        IT_W4("%s %s, you know.","Between us, %s %s.","They say %s %s.","%s %s. I say no more.",a,why[st->value%6u]);break;}
    case MP_S_OFFER:{char n[24];IT_W4("%s, %s gold is yours. You know what I want.","%s, would %s gold help you decide?","Take this, %s. %s gold, no questions.","%s, my friend. %s gold for your trouble.",a,it_num(st->value,n));break;}
    case MP_S_BROKEN:IT_W4("%s gave their word and broke it!","So much for the word of %s.","%s promised me otherwise. Remember that.","I will not forget this, %s.",a);break;
    case MP_S_THREAT:IT_W4("%s, I hold a letter you would not like read aloud.","Think well, %s. I know what you did.","%s, some papers should stay in a drawer. Agreed?","It would be a pity, %s, if the council heard.",a);break;
    case MP_S_FOUND:IT_W4("Come quickly! Something is wrong at the %s!","Everybody! To the hall! It is the %s!","The %s! Somebody was here!","Look at the %s! This was no accident!",p);break;
    case MP_S_GREET:IT_W4("Well met, %s.","%s. A word?","Ah, %s.","Good to see you, %s.",a);break;
    case MP_S_THANK:IT_W4("I will not forget it, %s.","My thanks, %s.","That was good of you, %s.","You have a friend in me, %s.",a);break;
    case MP_S_ACCUSE:
        if(bold)IT_W4("It was %s. I would swear to it.","%s did it. Look at them!","I say %s, and I say it aloud.","Enough! It is %s.",a);
        else IT_W4("I do not trust %s.","Something about %s is not right.","Has nobody else watched %s?","I keep thinking of %s.",a);
        break;
    case MP_S_DEFEND:IT_W4("Leave %s alone.","I believe %s.","Not %s. You have the wrong one.","%s has done nothing.",a);break;
    case MP_S_DENY:k=snprintf(out,cap,"%s",(v&3u)==0?"That is not true!":(v&3u)==1?"I did nothing of the kind.":(v&3u)==2?"Prove it, then!":soft?"Why would I? Please, think.":"You have it all wrong.");break;
    case MP_S_CONFESS:k=snprintf(out,cap,"%s",(v&3u)==0?"All right. It was me.":(v&3u)==1?"I cannot carry this any longer. I did it.":(v&3u)==2?"Yes. Yes, I did it. Are you content?":"It was me. I never meant it to go so far.");break;
    case MP_S_REVISE:
        IT_W4("I was not honest before. I was at the %s %s.","Fine! The %s, %s. It was private.","Do not tell anyone. I was at the %s %s.","The truth, then: the %s, %s.",p,when);break;
    case MP_S_CLAIM_ROLE:k=snprintf(out,cap,(v&1u)?"I am a %s, and nothing else.":"Me? A %s. Ask around.",st->role<it_rules(s->mode)->roles->nroles?it_rules(s->mode)->roles->roles[st->role].name:"nobody");break;
    case MP_S_CONTRADICT:IT_W4("%s, that is not what was seen.","Your story has a hole in it, %s.","%s, that cannot be.","You were not there, %s. I would know.",a);break;
    case MP_S_AGREE:k=snprintf(out,cap,(v&1u)?"So it was. I say the same.":"That is how I see it too.");break;
    case MP_S_SILENT:k=snprintf(out,cap,"%s",(v&3u)==0?"I have nothing to add.":(v&3u)==1?"Let the others speak.":(v&3u)==2?"I saw nothing that matters.":"I do not know. Truly.");break;
    case MP_S_CLUE:IT_W4("Look what lay at the %s.","This was at the %s. See for yourselves.","The %s had more to tell than any of you.","I found this at the %s.",p);break;
    default:k=snprintf(out,cap,"...");break;
    }
#undef IT_W4
    /* pledges need the ruleset's own words */
    if(st->type==MP_S_PLEDGE||st->type==MP_S_ASK_PLEDGE){
        static const char *const law[CT_LAWS]={"the salt tax","the long war","the open harbour","the temple tithe","the pardon"};
        const int ask=st->type==MP_S_ASK_PLEDGE;
        const char *l=law[(st->subject-0x40u)%CT_LAWS];const unsigned y=(turn+w*5u)%6u;
#define IT_W6(A,B,C,D,E,F,...) k=snprintf(out,cap,y==0u?(A):y==1u?(B):y==2u?(C):y==3u?(D):y==4u?(E):(F),__VA_ARGS__)
        if(st->subject>=0x40u&&ask&&st->value)IT_W6("Will you vote for %s?","I need your voice for %s.","Would you help me carry %s?","Say yes to %s, and I am in your debt.","What do you say to %s? I am for it.","Stand with me for %s.",l);
        else if(st->subject>=0x40u&&ask)IT_W6("Will you vote against %s?","Help me stop %s.","We cannot allow %s. Are you with me?","Say no to %s, and I am in your debt.","What good was ever in %s? Vote it down.","Stand with me against %s.",l);
        else if(st->subject>=0x40u&&st->value)IT_W6("I will vote for %s.","You can count on me for %s.","Yes to %s. That is my word.","I have always been for %s.","%s has my voice.","Very well: I am for %s.",l);
        else if(st->subject>=0x40u)IT_W6("I will vote against %s.","You can count on me against %s.","No to %s. That is my word.","I never liked %s.","%s will not have my voice.","Very well: I am against %s.",l);
        else if(st->subject==w&&ask)k=snprintf(out,cap,"%s",y==0u?"I want the crown, and I need you. What say you?":y==1u?"Will you stand by me when the crown is given?":y==2u?"This land needs a steady hand. Mine. Are you with me?":y==3u?"Give me your voice, and I will not forget it.":y==4u?"I would rule well. Do you not think so?":"When they call for a name, will you say mine?");
        else if(ask)IT_W6("The crown should go to %s. Are you with us?","Will you stand by %s when the crown is given?","%s would rule well. Lend us your voice.","I speak for %s. Will you, too?","We are many who want %s. Join us.","When they ask for a name, say %s.",a);
        else IT_W6("%s has my voice for the crown.","I will stand by %s.","It shall be %s, then.","My word on it: %s.","I say %s, and I will say it aloud.","%s. Yes. I can live with that.",a);
#undef IT_W6
    }
    if(k>0&&out[0]>='a'&&out[0]<='z')out[0]=(char)(out[0]-32);
    return k<0?0u:(size_t)k<cap?(size_t)k:cap-1u;
}

/* ---- something was done, and everybody is told where and when ---- */
static inline void it_make_hot(ItGame *s,unsigned hour,unsigned spot){
    for(unsigned i=0;i<s->nhot;i++)if(s->hot[i].hour==hour&&s->hot[i].spot==spot)return;
    if(s->nhot>=IT_HOT){memmove(s->hot,s->hot+1,sizeof(s->hot[0])*(IT_HOT-1u));s->nhot=IT_HOT-1u;}
    s->hot[s->nhot].hour=(uint8_t)hour;s->hot[s->nhot++].spot=(uint8_t)spot;
    for(unsigned i=0;i<s->n;i++){                     /* what each saw there means something now */
        ItMind *q=&s->mind[i];
        for(unsigned f=0;f<q->m.nfact;f++){const MpFact *x=&q->m.fact[f];
            if(x->kind==MP_F_SAW&&x->night==hour&&x->value==spot)mp_nudge(&q->m,&s->seat[i].traits,x->subject,x->mask&2u?3.0f:1.5f);}
    }
}
/* What people see of each other, a few times an hour. */
static inline void it_look(ItGame *s,const ItGround *g){
    const unsigned hour=it_hour(s);uint8_t at[IT_SEATS];
    for(unsigned i=0;i<s->n;i++)at[i]=(uint8_t)(s->body[i].out?IT_UNSEEN:it_spot_at(g,IT_CELL(s->body[i].x,s->body[i].y)));
    for(unsigned i=0;i<s->n;i++){
        ItMind *q=&s->mind[i];
        if(s->body[i].out)continue;
        if(at[i]!=IT_NOWHERE&&(q->self[0]!=hour||q->self[1]!=at[i])){q->self[0]=(uint8_t)hour;q->self[1]=at[i];it_fact(q,MP_F_SELF,hour,i,at[i],0);}
        for(unsigned k=0;k<s->n;k++){
            if(k==i||at[k]>=IT_SPOTS||!it_sees(&g->p,s->body[i].x,s->body[i].y,s->body[k].x,s->body[k].y))continue;
            const unsigned what=(s->body[k].carry?1u:0u)|(s->body[k].act==IT_ACT_USE&&(s->body[k].arg&0x80u)?2u:0u);
            if(q->saw[k][0]==hour&&q->saw[k][1]==at[k]&&(q->saw[k][2]&what)==what)continue;
            if(!s->seat[i].human&&!what&&mp_rng_unit(&s->rng)>0.35f+0.6f*mp_tr(&s->seat[i].traits,MP_T_OBSERVATION))continue;
            q->saw[k][0]=(uint8_t)hour;q->saw[k][1]=at[k];q->saw[k][2]=(uint8_t)what;
            it_fact(q,MP_F_SAW,hour,k,at[k],what);
            if(what&2u)mp_nudge(&q->m,&s->seat[i].traits,k,2.2f);
        }
    }
}

/* ---- walking ----
 * One step toward a spot, or toward someone. Another body in the way: round
 * it, wait, and after a while past it (nobody stands in a doorway for ever). */
static inline int it_taken(const ItGame *s,unsigned who,unsigned cell){
    for(unsigned i=0;i<s->n;i++)if(i!=who&&!s->body[i].out&&IT_CELL(s->body[i].x,s->body[i].y)==cell)return 1;
    return 0;
}
static inline int it_step(const ItGame *s,const ItGround *g,unsigned who,uint32_t roll){
    static uint8_t chase[IT_CELLS];const ItBody *b=&s->body[who];const uint8_t *far;
    if(b->act==IT_ACT_SEEK){
        if(b->with>=s->n)return -1;
        it_flood(&g->p,IT_CELL(s->body[b->with].x,s->body[b->with].y),chase);far=chase;
    }else{if(b->to>=g->p.n)return -1;far=g->far[b->to];}
    const unsigned here=far[IT_CELL(b->x,b->y)];int best=-1;unsigned bs=here+(b->tries>3u?2u:1u);
    for(unsigned k=0;k<4u;k++){
        const unsigned d=(k+roll)&3u;const int x=b->x+it_dx[d],y=b->y+it_dy[d];
        if(!it_floor(&g->p,x,y))continue;
        const unsigned c=IT_CELL(x,y);
        if(it_taken(s,who,c)&&(b->live||b->tries<8u))continue;
        if(far[c]<bs){bs=far[c];best=(int)d;}
    }
    return best;
}

/* ---- meetings ---- */
static inline void it_meet(ItGame *s,unsigned kind,unsigned caller,unsigned subject,unsigned rounds){
    if(s->phase!=IT_PH_PLAY)return;
    s->phase=IT_PH_MEET;s->pub.day++;s->stats.meetings++;
    memset(&s->meet,0,sizeof(s->meet));
    s->meet.kind=(uint8_t)kind;s->meet.caller=(uint8_t)caller;s->meet.subject=(uint8_t)subject;s->meet.rounds=(uint8_t)rounds;s->meet.step=IT_M_GATHER;
    s->meet.until=(uint16_t)(90u);s->in.ready=0;
    memset(s->meet.vote,0xFF,sizeof(s->meet.vote));
    for(unsigned i=0;i<s->n;i++){s->body[i].act=IT_ACT_GO;s->body[i].to=0;s->body[i].left=0;s->body[i].tries=0;}
}
static inline unsigned it_votes(const ItGame *s,unsigned what){unsigned n=0;for(unsigned i=0;i<s->n;i++)n+=s->meet.vote[i]==what;return n;}
static inline void it_meet_over(ItGame *s){
    if(s->phase==IT_PH_MEET)s->phase=IT_PH_PLAY;
    s->meet.step=IT_M_NONE;s->in.ready=0;
    for(unsigned i=0;i<s->n;i++){s->body[i].act=IT_ACT_IDLE;s->body[i].left=(uint16_t)(1u+i);}
}
static inline void it_meet_tick(ItGame *s,const ItGround *g){
    const ItRules *r=it_rules(s->mode);ItMeet *m=&s->meet;
    if(m->until)m->until--;
    if(m->step==IT_M_GATHER){
        unsigned away=0;for(unsigned i=0;i<s->n;i++)away+=!s->body[i].out&&g->far[0][IT_CELL(s->body[i].x,s->body[i].y)]>5u;
        if(away&&m->until)return;
        m->step=IT_M_SPEAK;m->turn=0;m->round=0;m->until=0;return;
    }
    if(m->step==IT_M_SPEAK){
        if(m->until&&!(m->sent&&s->in.ready))return;
        while(m->turn<s->n&&s->body[m->turn].out)m->turn++;
        if(m->turn>=s->n){m->turn=0;m->sent=0;if(++m->round>=m->rounds){m->step=IT_M_VOTE;m->until=0;}return;}
        const unsigned who=m->turn;MpStmt st=mp_stmt((uint8_t)who,MP_S_SILENT);
        if(s->seat[who].human){
            if(!m->sent){m->sent=1;m->until=80;s->in.ready=0;return;}         /* 21 s to say something */
            m->sent=0;if(s->in.ready)st=s->in.st;
            s->in.ready=0;
        }else{ItView v;it_view(s,g,who,&v);r->speak(&v,&s->mind[who].m.rng,&st);}
        st.speaker=(uint8_t)who;
        if(st.type!=MP_S_SILENT||!s->seat[who].human){(void)it_say(s,g,IT_NOWHERE,st);m->until=(uint16_t)(st.type==MP_S_SILENT?6u:12u);}
        m->turn++;return;
    }
    if(m->step==IT_M_VOTE){
        if(!m->sent){
            for(unsigned i=0;i<s->n;i++)if(!s->body[i].out&&!s->seat[i].human){
                ItView v;it_view(s,g,i,&v);m->vote[i]=(uint8_t)r->vote(&v,&s->mind[i].m.rng);s->stats.votes++;}
            m->sent=1;m->until=(uint16_t)(s->seat[0].human&&!s->body[0].out?110u:4u);s->in.ready=0;return;
        }
        if(m->until&&!s->in.ready&&s->seat[0].human&&!s->body[0].out)return;
        if(s->seat[0].human&&!s->body[0].out){m->vote[0]=s->in.ready?s->in.vote:0xFFu;s->in.ready=0;}
        r->verdict(s,g);
        if(s->phase==IT_PH_MEET&&m->step==IT_M_VOTE)it_meet_over(s);
    }
}

/* ---- a tick ---- */
static inline void it_do(ItGame *s,const ItGround *g,unsigned who,const ItChoice *c){
    ItBody *b=&s->body[who];const unsigned here=it_spot_at(g,IT_CELL(b->x,b->y));
    b->act=c->act<IT_ACTS?c->act:IT_ACT_WAIT;b->to=c->to;b->with=c->with;b->arg=c->arg;b->left=c->ticks?c->ticks:1u;b->st=c->st;b->tries=0;b->want=0;
    s->stats.act[b->act]++;
    if(b->act==IT_ACT_GO&&b->to==here)b->act=IT_ACT_WAIT;
    if(b->act==IT_ACT_USE&&here==IT_NOWHERE)b->act=IT_ACT_WAIT;
    if(b->act==IT_ACT_USE)b->to=(uint8_t)here;
    if((b->act==IT_ACT_SEEK||b->act==IT_ACT_TALK)&&(b->with>=s->n||b->with==who||s->body[b->with].out)){b->act=IT_ACT_WAIT;b->left=4;}
    if(b->act==IT_ACT_TALK)b->act=IT_ACT_SEEK;
}
static inline void it_talk_now(ItGame *s,const ItGround *g,unsigned who){
    ItBody *b=&s->body[who],*o=&s->body[b->with];MpStmt st=b->st;st.speaker=(uint8_t)who;const unsigned to=b->with;
    b->act=IT_ACT_TALK;b->left=10;s->stats.talk++;s->stats.by_talk[who]++;
    if(!s->seat[to].human&&o->act!=IT_ACT_USE){o->act=IT_ACT_TALK;o->with=(uint8_t)who;o->left=11;}
    (void)it_say(s,g,to,st);
    it_rules(s->mode)->tell(s,g,who,to,&st);
}
/* One body, once a tick. */
static inline void it_body_tick(ItGame *s,const ItGround *g,unsigned who){
    ItBody *b=&s->body[who];const ItRules *r=it_rules(s->mode);
    if(who>=s->n||b->out||s->phase==IT_PH_END||s->phase==IT_PH_BRIEF)return;
    const int human=s->seat[who].human;
    if(human&&b->act!=IT_ACT_USE)return;
    if(b->act==IT_ACT_GO||b->act==IT_ACT_SEEK){
        const int near_=b->act==IT_ACT_GO?g->far[b->to<g->p.n?b->to:0][IT_CELL(b->x,b->y)]<=(it_taken(s,who,IT_CELL(g->p.spot[b->to<g->p.n?b->to:0].x,g->p.spot[b->to<g->p.n?b->to:0].y))?2:s->phase==IT_PH_MEET?3:1):
            abs((int)s->body[b->with].x-(int)b->x)+abs((int)s->body[b->with].y-(int)b->y)<=2;
        b->want=0;
        if(near_){
            if(b->act==IT_ACT_SEEK){if(s->phase==IT_PH_PLAY)it_talk_now(s,g,who);else b->act=IT_ACT_IDLE;}
            else{b->act=s->phase==IT_PH_MEET?IT_ACT_WAIT:IT_ACT_IDLE;b->left=1;}
            return;
        }
        if(b->act==IT_ACT_SEEK&&(s->body[b->with].out||++b->left>200u)){b->act=IT_ACT_IDLE;return;}      /* it got away */
        const int d=it_step(s,g,who,mp_rng_u32(&s->rng));
        if(d<0){if(b->tries<1000u)b->tries++;if(b->tries>60u){b->act=IT_ACT_IDLE;b->tries=0;}return;}
        if(b->live){b->want=(uint8_t)(d+1);if(b->tries<1000u)b->tries++;if(b->tries>90u){b->act=IT_ACT_IDLE;b->tries=0;b->want=0;}}
        else{
            if(b->carry>2u&&(s->tick+who)%4u==0u)return;             /* a heavy load */
            b->x=(uint8_t)(b->x+it_dx[d]);b->y=(uint8_t)(b->y+it_dy[d]);b->tries=0;
        }
        return;
    }
    if(b->left){b->left--;if(b->left)return;}
    if(b->act==IT_ACT_USE){
        const unsigned arg=b->arg;b->act=IT_ACT_IDLE;s->stats.use++;s->stats.by_bad[who]=(uint16_t)(s->stats.by_bad[who]+(arg>>7&1u));
        if(it_spot_at(g,IT_CELL(b->x,b->y))==b->to)r->use(s,g,who,arg);      /* it stayed until it was done */
        return;
    }
    if(human||s->phase!=IT_PH_PLAY)return;
    ItView v;ItChoice c;memset(&c,0,sizeof(c));c.act=IT_ACT_WAIT;c.to=c.with=IT_NOWHERE;c.ticks=6;
    it_view(s,g,who,&v);r->decide(&v,&s->mind[who].m.rng,&c);it_do(s,g,who,&c);
}
static inline void it_world_tick(ItGame *s,const ItGround *g){
    if(s->phase==IT_PH_BRIEF){if(!s->nnote)s->phase=IT_PH_PLAY;return;}
    if(s->phase==IT_PH_END)return;
    s->tick++;
    if(s->phase==IT_PH_MEET)it_meet_tick(s,g);
    else{it_rules(s->mode)->tick(s,g);if(s->tick%4u==0u)it_look(s,g);}
}
/* Everything at once (tests, tournaments). In the game the parts of a tick
 * fall on different frames: it_part. */
static inline void it_tick(ItGame *s,const ItGround *g){it_world_tick(s,g);for(unsigned i=0;i<s->n;i++)it_body_tick(s,g,i);}
static inline void it_part(ItGame *s,const ItGround *g,unsigned frame){
    const unsigned k=frame%IT_TICK;if(!k)it_world_tick(s,g);else if(k<=s->n)it_body_tick(s,g,k-1u);
}

/* ---- begin, end, save ---- */
static inline void it_over(ItGame *s,unsigned side,uint32_t winners,unsigned grade,unsigned gp){
    if(s->phase==IT_PH_END)return;
    s->phase=IT_PH_END;s->end.over=1;s->end.side=(uint8_t)side;s->end.winners=winners;s->end.won=(uint8_t)(winners&1u);
    s->end.grade=(uint8_t)grade;s->end.gp=(uint16_t)gp;
}
/* n people, the player in seat 0. `human` 0: the computer plays that seat too. */
static inline int it_begin(ItGame *s,const ItGround *g,const ItRecord *rec,unsigned mode,const char *player,int human,unsigned land,uint64_t seed){
    if(mode>=IT_MODES)return 0;
    const ItRules *r=it_rules(mode);const ItConfig *c=&rec->cfg[mode];
    memset(s,0,sizeof(*s));
    s->magic=IT_MAGIC;s->size=sizeof(*s);s->mode=(uint8_t)mode;s->seed=seed;s->number=rec->next+1u;s->rng.s=seed^0x17A16u;
    s->n=(uint8_t)(c->people<r->min?r->min:c->people>r->max?r->max:c->people);s->difficulty=(uint8_t)it_level(rec,mode);
    s->length=c->length;s->twist=c->twist;s->land=(uint8_t)land;s->pace=100;
    /* the regulars who come tonight: no two with the same look */
    uint8_t order[IT_REGULARS];for(unsigned i=0;i<IT_REGULARS;i++)order[i]=(uint8_t)i;
    for(unsigned i=IT_REGULARS-1u;i;i--){const unsigned j=mp_rng_below(&s->rng,i+1u);const uint8_t t=order[i];order[i]=order[j];order[j]=t;}
    unsigned looks=0,at=1;
    snprintf(s->seat[0].name,MP_NAME,"%s",player&&player[0]?player:"Boy");s->seat[0].human=(uint8_t)(human!=0);s->seat[0].kind=MP_SEAT_COMPANION;s->who[0]=255u;
    {MpRng t={seed^0xB0Bu};mp_traits_roll(&s->seat[0].traits,&t,55,25);}
    for(unsigned i=0;i<IT_REGULARS&&at<s->n;i++){
        const ItRegular *p=&it_regular[order[i]];
        if(looks>>p->look&1u)continue;
        looks|=1u<<p->look;s->who[at]=order[i];snprintf(s->seat[at].name,MP_NAME,"%s",p->name);
        s->seat[at].kind=MP_SEAT_RECURRING;s->seat[at].npc_id=(uint16_t)(order[i]+1u);s->seat[at].cls=p->look;it_traits(&s->seat[at].traits,order[i]);at++;
    }
    s->n=(uint8_t)at;s->pub.n=s->n;s->pub.day=0;memset(s->pub.alive,0,sizeof(s->pub.alive));s->pub.mayor=MP_NONE;
    for(unsigned i=0;i<s->n;i++){
        s->pub.alive[i]=1;
        const unsigned c0=it_near_floor(&g->p,(int)g->p.spot[0].x+(int)(i%4u)*2-3,(int)g->p.spot[0].y+(int)(i/4u)*2-2);
        s->body[i].x=(uint8_t)(c0%IT_W);s->body[i].y=(uint8_t)(c0/IT_W);s->body[i].to=IT_NOWHERE;s->body[i].left=(uint16_t)(2u+mp_rng_below(&s->rng,3u*s->n));s->body[i].act=IT_ACT_WAIT;
        memset(s->mind[i].saw,0xFF,sizeof(s->mind[i].saw));s->mind[i].self[0]=0xFF;
    }
    s->talk.seat=s->talk.spot=IT_NOWHERE;
    if(!r->setup(s,g))return 0;
    for(unsigned i=1;i<s->n;i++){const int reg=rec->regard[s->who[i]];s->mind[i].m.trust[0]=mp_clampf(s->mind[i].m.trust[0]+(float)reg/50.0f,-2,2);}   /* they remember */
    return 1;
}
/* The roles are dealt: the public list, and each mind knows its own (and,
 * among the hostile, each other). */
static inline void it_deal(ItGame *s,const uint8_t *role){
    const MpRuleset *r=it_rules(s->mode)->roles;uint32_t team=0;
    for(unsigned i=0;i<s->n;i++){s->pub.role_count[role[i]]++;if(r->roles[role[i]].faction==MP_FAC_HOSTILE)team|=1u<<i;}
    for(unsigned i=0;i<s->n;i++)mp_mind_init(&s->mind[i].m,&s->pub,r,(uint8_t)i,role[i],team>>i&1u?team:0u,s->seed^(i*0x9E37u));
}
/* The game is settled once: a second call, or a game loaded again after it
 * was counted, changes nothing. Returns the GP added. */
static inline unsigned it_settle(ItRecord *rec,const ItGame *s){
    const unsigned m=s->mode;
    if(!s->end.over||rec->settled>=s->number)return 0;
    rec->settled=s->number;if(rec->next<s->number)rec->next=s->number;
    rec->played[m]++;rec->won[m]+=s->end.won;if(s->end.grade>rec->best[m])rec->best[m]=s->end.grade;
    it_record_past(rec,m,(ItPast){s->end.won,s->end.grade,s->n,s->land,(uint16_t)(s->tick*IT_TICK/3600u)});
    for(unsigned i=1;i<s->n;i++)if(s->who[i]<IT_REGULARS){
        const unsigned w=s->who[i];int v=rec->regard[w]+s->end.regard[i];
        rec->regard[w]=(int8_t)(v<-100?-100:v>100?100:v);if(rec->met[w]<65535u)rec->met[w]++;
    }
    rec->owed+=s->end.gp;return s->end.gp;
}
static inline uint32_t it_sum(const uint8_t *p,size_t n){uint32_t h=2166136261u;for(size_t i=0;i<n;i++)h=(h^p[i])*16777619u;return h;}
#define IT_SAVE_SIZE (sizeof(ItGame)+sizeof(ItPlan)+4u)
static inline size_t it_save(const ItGame *s,const ItGround *g,uint8_t *out,size_t cap){
    if(cap<IT_SAVE_SIZE)return 0;
    memcpy(out,s,sizeof(*s));memcpy(out+sizeof(*s),&g->p,sizeof(g->p));
    const uint32_t c=it_sum(out,sizeof(*s)+sizeof(g->p));memcpy(out+sizeof(*s)+sizeof(g->p),&c,4);return IT_SAVE_SIZE;
}
static inline int it_load(ItGame *s,ItGround *g,const uint8_t *in,size_t n){
    uint32_t c,magic,size;
    if(n!=IT_SAVE_SIZE)return 0;
    memcpy(&c,in+n-4u,4);memcpy(&magic,in,4);memcpy(&size,in+4,4);
    if(c!=it_sum(in,n-4u)||magic!=IT_MAGIC||size!=sizeof(ItGame))return 0;
    ItPlan p;memcpy(&p,in+sizeof(ItGame),sizeof(p));
    if(p.n<6u||p.n>IT_SPOTS||in[offsetof(ItGame,mode)]>=IT_MODES||in[offsetof(ItGame,n)]>IT_SEATS)return 0;
    memcpy(s,in,sizeof(*s));memset(g,0,sizeof(*g));g->p=p;it_ground_again(g);return 1;
}
/* The player begins to use the spot he stands at. */
static inline void it_player_use(ItGame *s,const ItGround *g,unsigned arg,unsigned ticks){
    ItChoice c={IT_ACT_USE,IT_NOWHERE,IT_NOWHERE,(uint8_t)arg,(uint16_t)ticks,{0}};it_do(s,g,0,&c);
}
static inline void it_opt(ItMenu *m,const char *label,unsigned act,unsigned arg){
    if(m->n>=4u)return;
    snprintf(m->label[m->n],sizeof(m->label[0]),"%s",label);m->act[m->n]=(uint8_t)act;m->arg[m->n++]=(uint8_t)arg;
}
/* The mind's best suspect among those still in, or MP_NONE. */
static inline unsigned it_suspect(const ItView *v,float *sure){
    unsigned best=MP_NONE;float b=-9;
    for(unsigned i=0;i<v->n;i++){if(!v->in[i]||i==v->v.me->self||(v->v.me->team>>i&1u))continue;if(v->v.me->evil[i]>b){b=v->v.me->evil[i];best=i;}}
    if(sure)*sure=mp_prob(b);
    return best;
}
/* The nearest person in sight who is free to talk, `mask` of whom to leave alone. */
static inline unsigned it_company(const ItView *v,MpRng *r,uint32_t not_){
    unsigned best=IT_NOWHERE,n=0;
    for(unsigned i=0;i<v->n;i++)if(i!=v->v.me->self&&v->at[i]!=IT_UNSEEN&&!(not_>>i&1u)&&v->busy[i]!=IT_ACT_TALK&&mp_rng_below(r,++n)==0u)best=i;
    return best;
}
#endif
