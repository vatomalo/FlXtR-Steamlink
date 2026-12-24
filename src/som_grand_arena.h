#ifndef FLXTR_SOM_GRAND_ARENA_H
#define FLXTR_SOM_GRAND_ARENA_H
/* The Grand Arena: Watts' lists. Named fighters with a class, a temper, a
 * home land and a career; ratings and divisions; duels, team battles, tag,
 * survival, gauntlets, cups and leagues; and a book that is settled exactly
 * once per match.
 *
 * Pure: no I/O, no globals. The fights themselves are the game's own: the
 * proxy (som_grand_arena_play.h) puts a fighter in as a general's stand-in
 * (som_general.h, som_general_discipline.h), so a fighter's class is what the
 * generals of the world already do, and its skill is the tactic rank they
 * already have. Nothing here is a second combat engine. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "som_biome.h"
#include "som_ecology.h"

#define SGA_FIGHTERS 24u
#define SGA_PLAYER 0xFEu                 /* the party's seat in a bracket */
#define SGA_NOBODY 0xFFu
#define SGA_HEROES 3u
#define SGA_CLASSES 16u                  /* = SOM_DISCIPLINE_COUNT */
#define SGA_HABITS 8u                    /* = SOM_HABITS of som_enemy_tactics.h */
#define SGA_START 800                    /* rating of a newcomer */

enum {SGA_DUEL,SGA_TEAM,SGA_TAG,SGA_SURVIVAL,SGA_GAUNTLET,SGA_CUP,SGA_LEAGUE,SGA_PRACTICE,SGA_RUSH,SGA_FREE,SGA_WAR,SGA_FORMATS};
static const char *const sga_format_names[SGA_FORMATS]={"Duel","Team battle","Tag battle","Survival","Gauntlet","Cup","League","Practice","Boss rush","Free for all","Faction war"};
enum {SGA_T_AGGRESSIVE,SGA_T_DEFENSIVE,SGA_T_TECHNICAL,SGA_T_EVASIVE,SGA_T_OPPORTUNIST,SGA_T_SUPPORT,SGA_TEMPERS};
static const char *const sga_temper_names[SGA_TEMPERS]={"fierce","steady","clever","quick","sly","helpful"};

typedef struct {
    const char *name,*title;
    uint8_t species,gclass,temper,home,faction;   /* home: a land of the biome registry */
    int16_t rating;                               /* at the start of its career */
} SgaFighterDef;
/* Weakest first. Every species swings its own weapon on ordinary maps. */
static const SgaFighterDef sga_fighters[SGA_FIGHTERS]={
    {"Rill","the Eager",0x06,SOM_GCLASS_HUNTER,SGA_T_OPPORTUNIST,SBIO_FOREST,SOM_FAC_GOBLIN,700},
    {"Pip","Quickpaw",0x00,SOM_GCLASS_MONK,SGA_T_AGGRESSIVE,SBIO_FOREST,SOM_FAC_NATURAL,740},
    {"Bramble","of the Hedge",0x02,SOM_GCLASS_KNIGHT,SGA_T_DEFENSIVE,SBIO_BLOSSOM,SOM_FAC_NATURAL,790},
    {"Tolla","the Bowstring",0x03,SOM_GCLASS_HUNTER,SGA_T_EVASIVE,SBIO_FOREST,SOM_FAC_GOBLIN,840},
    {"Grubb","Two Pots",0x0E,SOM_GCLASS_SHAMAN,SGA_T_SUPPORT,SBIO_JUNGLE,SOM_FAC_GOBLIN,880},
    {"Morg","the Patient",0x12,SOM_GCLASS_KNIGHT,SGA_T_DEFENSIVE,SBIO_SWAMP,SOM_FAC_UNDEAD,930},
    {"Kesh","Sandfoot",0x25,SOM_GCLASS_HUNTER,SGA_T_EVASIVE,SBIO_DESERT,SOM_FAC_NATURAL,970},
    {"Varn","Greyhide",0x1F,SOM_GCLASS_MONK,SGA_T_AGGRESSIVE,SBIO_JUNGLE,SOM_FAC_WOLF,1010},
    {"Hoot","Nightcall",0x15,SOM_GCLASS_SHADOW,SGA_T_OPPORTUNIST,SBIO_SNOW,SOM_FAC_NATURAL,1050},
    {"Ossa","the Unburied",0x36,SOM_GCLASS_MONK,SGA_T_AGGRESSIVE,SBIO_RUINS,SOM_FAC_UNDEAD,1090},
    {"Hale","Shieldbearer",0x3E,SOM_GCLASS_KNIGHT,SGA_T_DEFENSIVE,SBIO_IMPERIAL,SOM_FAC_KNIGHT,1130},
    {"Nix","of the Deep Ice",0x11,SOM_GCLASS_HUNTER,SGA_T_TECHNICAL,SBIO_ICECAVE,SOM_FAC_NATURAL,1170},
    {"Marrow","Barrowkeeper",0x35,SOM_GCLASS_SHAMAN,SGA_T_SUPPORT,SBIO_RUINS,SOM_FAC_UNDEAD,1210},
    {"Sable","the Unseen",0x48,SOM_GCLASS_SHADOW,SGA_T_OPPORTUNIST,SBIO_CASTLE,SOM_FAC_NINJA,1260},
    {"Ferro","Ironclaw",0x47,SOM_GCLASS_KNIGHT,SGA_T_TECHNICAL,SBIO_SUBWAY,SOM_FAC_NATURAL,1310},
    {"Quill","Captain of the Shallows",0x41,SOM_GCLASS_HUNTER,SGA_T_EVASIVE,SBIO_COASTAL,SOM_FAC_KNIGHT,1360},
    {"Shell","Stormlance",0x43,SOM_GCLASS_KNIGHT,SGA_T_DEFENSIVE,SBIO_TEMPLE,SOM_FAC_NATURAL,1410},
    {"Dren","the Faithful",0x4E,SOM_GCLASS_KNIGHT,SGA_T_TECHNICAL,SBIO_CASTLE,SOM_FAC_KNIGHT,1470},
    {"Umbra","Nobody's Shadow",0x4D,SOM_GCLASS_SHADOW,SGA_T_OPPORTUNIST,SBIO_CAVERN,SOM_FAC_UNDEAD,1530},
    {"Gael","the Griffin",0x3B,SOM_GCLASS_HUNTER,SGA_T_EVASIVE,SBIO_MOUNTAIN,SOM_FAC_NATURAL,1590},
    {"Volk","Red Winter",0x50,SOM_GCLASS_MONK,SGA_T_AGGRESSIVE,SBIO_SNOW,SOM_FAC_WOLF,1660},
    {"Aurel","the Doomsworn",0x51,SOM_GCLASS_MONK,SGA_T_TECHNICAL,SBIO_FORTRESS,SOM_FAC_UNDEAD,1740},
    {"Kage","Master of None",0x53,SOM_GCLASS_SHADOW,SGA_T_TECHNICAL,SBIO_IMPERIAL,SOM_FAC_NINJA,1830},
    {"Terminus","the Last Engine",0x52,SOM_GCLASS_KNIGHT,SGA_T_AGGRESSIVE,SBIO_SHIP,SOM_FAC_KNIGHT,1930},
};

/* ---- divisions ---- */
#define SGA_DIVISIONS 8u
static const struct {const char *name;int16_t from;} sga_division[SGA_DIVISIONS]={
    {"Novice",0},{"Bronze",900},{"Silver",1050},{"Gold",1200},{"Platinum",1350},{"Champion",1500},{"Grandmaster",1650},{"Mana Legend",1800}};
static inline unsigned sga_div(int rating){
    unsigned d=0;while(d+1u<SGA_DIVISIONS&&rating>=sga_division[d+1u].from)d++;return d;
}
/* The tactic rank (som_enemy_tactics.h, 1 veteran to 5 general) a fighter
 * thinks with: what makes a higher division harder is how it fights. */
static inline unsigned sga_skill(int rating){const unsigned d=sga_div(rating);return d<1u?1u:d>5u?5u:d;}

/* ---- the book ---- */
typedef struct {int16_t rating;uint16_t wins,losses,best;int16_t streak;} SgaCareer;      /* streak below 0: losses in a row */
typedef struct {
    SgaCareer c;
    uint16_t beat_us,lost_to_us;         /* against the party */
    uint8_t met;int8_t grudge;           /* 0 to 9: how much it wants to meet the party again */
    uint8_t habit[SGA_HEROES][SGA_HABITS];
    uint32_t hurt[8];                    /* by the heroes' weapon */
} SgaFighter;
enum {SGA_EV_NONE,SGA_EV_CUP,SGA_EV_LEAGUE};
#define SGA_GOODS 4u                     /* what the medal merchant has: see som_arena_hub.h */
#define SGA_SEATS 8u
#define SGA_LEAGUE_SEATS 6u
typedef struct {
    uint8_t kind,round,seats,land,over;
    uint8_t seat[SGA_SEATS];             /* cup: who is still in, in bracket order; league: the table */
    uint8_t points[SGA_SEATS];
    uint32_t seed;
    uint8_t champion,runner_up;
} SgaEvent;
typedef struct {
    uint32_t next,settled,owed;          /* the next match's number; the last one settled; gold not handed over yet */
    uint32_t medals,dealt,taken,counters;
    SgaCareer hero[SGA_HEROES],team;
    struct {uint16_t wins,losses,kos;} cls[SGA_CLASSES];
    uint16_t survival,gauntlet,cups,leagues,seconds,rush,wars;
    uint32_t rush_frames;                /* the quickest rush through that many bosses */
    uint32_t fastest;                    /* frames of the quickest won duel, 0 none */
    SgaFighter f[SGA_FIGHTERS];
    SgaEvent ev;
    uint8_t last_champion,last_runner;   /* of the last cup */
    uint32_t spent;uint8_t goods[SGA_GOODS];             /* medals given for goods; goods bought and not handed over yet */
} SgaBook;

static inline uint32_t sga_mix(uint32_t s,uint32_t a,uint32_t b){
    uint32_t h=s^a*0x9E3779B9u^b*0x85EBCA6Bu;
    h^=h>>15;h*=0x2C1B3C6Du;h^=h>>12;h*=0x297A2D39u;return h^h>>15;
}
static inline void sga_book_new(SgaBook *b){
    memset(b,0,sizeof(*b));b->next=1u;
    for(unsigned i=0;i<SGA_HEROES;i++)b->hero[i].rating=SGA_START;
    b->team.rating=SGA_START;
    for(unsigned i=0;i<SGA_FIGHTERS;i++)b->f[i].c.rating=sga_fighters[i].rating;
    b->last_champion=b->last_runner=SGA_NOBODY;b->ev.champion=b->ev.runner_up=SGA_NOBODY;
}

/* ---- ratings: Elo ---- */
/* Expected score of `a` against `b`, in thousandths (400 points: ten to one). */
static inline unsigned sga_expect(int a,int b){
    static const uint16_t t[17]={500,571,640,703,760,809,849,882,909,930,947,960,969,977,983,987,990};     /* every 50 points */
    const int d=a>b?a-b:b-a;unsigned i=(unsigned)d/50u,p;
    if(i>=16u)p=990u;else p=t[i]+(t[i+1u]-t[i])*((unsigned)d%50u)/50u;
    return a>=b?p:1000u-p;
}
static inline unsigned sga_games(const SgaCareer *c){return (unsigned)c->wins+c->losses;}
/* A newcomer finds its place quickly, a veteran moves slowly. */
static inline int sga_k(const SgaCareer *c){const unsigned n=sga_games(c);return n<10u?48:n<30u?32:20;}
static inline int sga_delta(const SgaCareer *me,int other,int won){
    const int e=(int)sga_expect(me->rating,other);int d=sga_k(me)*((won?1000:0)-e)/1000;
    if(won&&d<1)d=1;
    if(!won&&d>-1)d=-1;
    return d;
}
static inline void sga_result(SgaCareer *c,int won,int delta){
    int r=c->rating+delta;r=r<100?100:r>3000?3000:r;c->rating=(int16_t)r;
    if(won){if(c->wins<65535u)c->wins++;c->streak=(int16_t)(c->streak>0?(c->streak<9999?c->streak+1:9999):1);
            if((unsigned)c->streak>c->best)c->best=(uint16_t)c->streak;}
    else{if(c->losses<65535u)c->losses++;c->streak=(int16_t)(c->streak<0?(c->streak>-9999?c->streak-1:-9999):-1);}
}

/* ---- a match ---- */
#define SGA_MAX_FOES 3u
enum {SGA_COURT,SGA_YARD,SGA_HALLS,SGA_TEMPLATES};      /* open ground; a hall and a side room; a hall and rooms */
static const char *const sga_template_names[SGA_TEMPLATES]={"open ground","the twin yards","the long halls"};
typedef struct {
    uint8_t format,ranked,wins_needed,foes,foe[SGA_MAX_FOES];    /* fighters; SGA_NOBODY: a nameless one */
    uint8_t land,layout,heroes;                                  /* heroes at once on the field */
    uint32_t number,seed;
} SgaMatch;
static inline unsigned sga_rooms(unsigned layout){return layout==SGA_COURT?0u:layout==SGA_YARD?2u:4u;}
/* Its rating decides, a grudge or a finished feud pulls, chance does the rest. */
static inline unsigned sga_pick(const SgaBook *b,int rating,uint32_t seed,uint32_t not_these,uint32_t only){
    unsigned best=SGA_NOBODY;int score=1<<30;
    for(unsigned i=0;i<SGA_FIGHTERS;i++){
        if((not_these>>i&1u)||!(only>>i&1u))continue;
        const int d=abs((int)b->f[i].c.rating-rating);
        const int s=d+(int)(sga_mix(seed,i,5u)%90u)-(d<350?14*b->f[i].grudge:0);
        if(s<score){score=s;best=i;}
    }
    return best;
}
static inline uint32_t sga_all(void){return SGA_FIGHTERS>=32u?~0u:(1u<<SGA_FIGHTERS)-1u;}
static inline int sga_rating_of(const SgaBook *b,unsigned who){return who<SGA_FIGHTERS?b->f[who].c.rating:b->team.rating;}
/* The rating the party enters a format with: the hero's own in a duel. */
static inline SgaCareer *sga_career(SgaBook *b,unsigned format,unsigned hero){
    return format==SGA_DUEL||format==SGA_CUP||format==SGA_LEAGUE||format==SGA_FREE?&b->hero[hero%SGA_HEROES]:&b->team;
}
/* Rounds a duel takes: the higher the stake the longer. */
static inline unsigned sga_wins_needed(unsigned format,unsigned cup_round,int rating){
    if(format==SGA_CUP)return cup_round>=2u?3u:2u;              /* a final is best of five */
    if(format==SGA_DUEL)return sga_div(rating)>=5u?3u:2u;
    return 1u;
}
static inline unsigned sga_land_of(const SgaMatch *m,uint32_t seed){
    /* a duel is held at the opponent's home every other time */
    if(m->foe[0]<SGA_FIGHTERS&&(seed&1u))return sga_fighters[m->foe[0]].home;
    return sga_mix(seed,3u,m->format)%SBIO_COUNT;
}
static inline void sga_arrange(const SgaBook *b,SgaMatch *m,unsigned format,int rating,unsigned party,uint32_t only){
    memset(m,0,sizeof(*m));memset(m->foe,SGA_NOBODY,sizeof(m->foe));
    m->format=(uint8_t)format;m->number=b->next;m->seed=sga_mix(0x57A775u,b->next,format);
    m->ranked=format!=SGA_PRACTICE;
    m->heroes=(uint8_t)(format==SGA_DUEL||format==SGA_CUP||format==SGA_LEAGUE||format==SGA_TAG||format==SGA_FREE?1u:party?party:1u);
    const unsigned n=format==SGA_TEAM||format==SGA_TAG?(party<2u?2u:party>3u?3u:party):format==SGA_SURVIVAL||format==SGA_GAUNTLET||format==SGA_RUSH?0u:format==SGA_FREE?3u:1u;
    uint32_t used=0;
    for(unsigned k=0;k<n;k++){
        const unsigned f=sga_pick(b,rating,sga_mix(m->seed,k,9u),used,only);
        if(f>=SGA_FIGHTERS)break;
        m->foe[k]=(uint8_t)f;used|=1u<<f;m->foes++;
    }
    m->wins_needed=(uint8_t)sga_wins_needed(format,0,rating);
    m->land=(uint8_t)sga_land_of(m,m->seed);
    m->layout=(uint8_t)((m->foes==1u&&format!=SGA_PRACTICE)||format==SGA_FREE||format==SGA_WAR?SGA_COURT:sga_mix(m->seed,7u,1u)%SGA_TEMPLATES);
}
/* How strong a fighter is made against a party of this level: within a
 * narrow band. What the rating really buys is its skill, above. */
static inline unsigned sga_level(int foe,int me,unsigned party_level){
    int p=100+(foe-me)/25;p=p<85?85:p>118?118:p;
    const unsigned lv=party_level*(unsigned)p/100u;return lv<1u?1u:lv>70u?70u:lv;
}
/* A named fighter's HP over an ordinary monster of that level, in percent.
 * Capped low on purpose: a better fighter defends better, it is no sponge. */
static inline unsigned sga_hp_percent(int rating,unsigned heroes){
    const unsigned d=sga_div(rating);
    return (150u+6u*d)*(heroes>=3u?130u:heroes==2u?115u:100u)/100u;
}
/* Monsters of a survival wave (or a gauntlet's horde). */
static inline unsigned sga_wave_foes(unsigned wave){return wave<2u?2u:3u;}
static inline unsigned sga_wave_level(unsigned party,unsigned wave){
    const unsigned lv=party*(55u+6u*wave)/100u+wave/3u;return lv<1u?1u:lv>70u?70u:lv;
}
static inline int sga_wave_named(unsigned wave){return wave%5u==0u;}      /* every fifth: a fighter of the lists */
#define SGA_WAVES 99u
#define SGA_STAGES 5u
/* The gauntlet: horde, duel, pair, horde, a champion; nobody is healed in between. */
static inline unsigned sga_gauntlet_foes(unsigned stage){static const uint8_t n[SGA_STAGES]={2,1,2,3,1};return n[stage%SGA_STAGES];}
static inline int sga_gauntlet_named(unsigned stage){return stage%SGA_STAGES==1u||stage%SGA_STAGES==2u||stage%SGA_STAGES==4u;}

/* ---- where they stand: the arrival is at (21,37), walking left to about (17,37) ---- */
/* `n` spots on open ground, six to thirteen steps from the arrival and apart
 * from each other. 0: this place holds no fair fight. */
static inline int sga_wide(const SntTown *t,int x,int y){
    for(int oy=-1;oy<=1;oy++)for(int ox=-1;ox<=1;ox++)if(!snt_floor(t,x+ox,y+oy))return 0;
    return 1;
}
static inline unsigned sga_spots(const SntTown *t,uint32_t seed,unsigned n,uint8_t spot[SGA_MAX_FOES][2]){
    static uint16_t far[SOMG_CELLS],q[SOMG_CELLS];unsigned head=0,tail=0,wide=0;
    memset(far,0xFF,sizeof(far));
    const unsigned start=37u*SOMG_W+18u;
    if(!snt_floor(t,18,37))return 0;
    far[start]=0;q[tail++]=(uint16_t)start;
    while(head<tail){
        const unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){
            const int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
            if(!snt_floor(t,x,y))continue;
            const unsigned k=(unsigned)y*SOMG_W+(unsigned)x;
            if(far[k]==0xFFFFu){far[k]=(uint16_t)(far[c]+1u);q[tail++]=(uint16_t)k;}
        }
    }
    for(unsigned i=0;i<SOMG_CELLS;i++)if(far[i]<=14u)wide+=(unsigned)sga_wide(t,(int)(i%SOMG_W),(int)(i/SOMG_W));
    if(wide<24u)return 0;                            /* too cramped to step aside in */
    unsigned have=0;
    for(unsigned k=0;k<n&&k<SGA_MAX_FOES;k++){
        unsigned best=SOMG_CELLS,score=~0u;
        for(unsigned i=0;i<SOMG_CELLS;i++){
            const int x=(int)(i%SOMG_W),y=(int)(i/SOMG_W);
            if(far[i]<6u||far[i]>13u||!sga_wide(t,x,y))continue;
            int crowded=0;
            for(unsigned j=0;j<have;j++)crowded|=abs(x-spot[j][0])+abs(y-spot[j][1])<4;
            if(crowded)continue;
            const unsigned s=4u*(unsigned)abs((int)far[i]-8)+sga_mix(seed,i,k)%6u;
            if(s<score){score=s;best=i;}
        }
        if(best==SOMG_CELLS)break;
        spot[have][0]=(uint8_t)(best%SOMG_W);spot[have][1]=(uint8_t)(best/SOMG_W);have++;
    }
    return have;
}

/* ---- matches nobody plays ---- */
/* Two fighters trade blows by the same things the arena's fights turn on:
 * the class (guard, reach, burst, mending), the temper and the skill. The
 * same seed gives the same fight. Returns 1 when `a` wins. */
typedef struct {unsigned turns,left;} SgaSim;
typedef struct {int hit,guard,evade,burst,mend;} SgaStyle;
static inline SgaStyle sga_style(unsigned gclass,unsigned temper){
    static const SgaStyle c[SOM_GCLASS_COUNT]={
        [SOM_GCLASS_WARLORD]={56,16,10,16,0},[SOM_GCLASS_SHAMAN]={52,12,14,8,5},[SOM_GCLASS_HUNTER]={56,8,20,14,0},
        [SOM_GCLASS_KNIGHT]={53,25,5,14,0},[SOM_GCLASS_SHADOW]={54,6,22,20,0},[SOM_GCLASS_MONK]={59,14,10,16,0},
        [SOM_GCLASS_MENTALIST]={55,10,16,18,0}};
    static const int8_t t[SGA_TEMPERS][3]={{4,-5,-1},{-3,5,0},{0,2,2},{-2,-2,5},{1,-2,2},{0,1,1}};
    SgaStyle s=c[gclass<SOM_GCLASS_COUNT?gclass:0u];const int8_t *a=t[temper<SGA_TEMPERS?temper:0u];
    s.hit+=a[0];s.guard+=a[1];s.evade+=a[2];
    if(s.guard<0)s.guard=0;
    return s;
}
static inline int sga_sim(unsigned ca,unsigned ta,int ra,unsigned cb,unsigned tb,int rb,uint32_t seed,SgaSim *out){
    const SgaStyle s[2]={sga_style(ca,ta),sga_style(cb,tb)};
    const int skill[2]={(ra-rb)/32,(rb-ra)/32};
    int hp[2]={300,300};unsigned turn=0;uint32_t r=sga_mix(seed,ca*16u+ta,cb*16u+tb);
    for(;turn<120u&&hp[0]>0&&hp[1]>0;turn++){
        r=sga_mix(r,turn,0x51u);
        const unsigned me=r>>30&1u,he=1u-me;         /* who gets the opening */
        const int roll=(int)(r%100u),answer=(int)(r>>8&127u)*100/128;
        if(roll>=s[me].hit+skill[me])continue;
        if(answer<s[he].evade+skill[he]/2)continue;  /* it stepped out of it */
        int d=14+(int)(r>>16&7u);
        if((int)(r>>20&127u)*100/128<s[me].burst)d*=2;
        if((int)(r>>24&63u)*100/64<s[he].guard+skill[he]/2){
            d/=3;if(s[he].guard>=20)hp[me]-=5;       /* blocked, and answered */
        }
        hp[he]-=d;
        if(s[me].mend&&(turn&7u)==7u&&hp[me]<200)hp[me]+=s[me].mend*3;
    }
    const int a=hp[0]==hp[1]?(int)(r&1u):hp[0]>hp[1];
    if(out){out->turns=turn;out->left=(unsigned)(a?hp[0]:hp[1])/3u;}
    return a;
}
static inline int sga_sim_fighters(const SgaBook *b,unsigned x,unsigned y,uint32_t seed,SgaSim *out){
    return sga_sim(sga_fighters[x].gclass,sga_fighters[x].temper,b->f[x].c.rating,
                   sga_fighters[y].gclass,sga_fighters[y].temper,b->f[y].c.rating,seed,out);
}
/* Two fighters met without the party: their careers go on. Returns the winner. */
static inline unsigned sga_away(SgaBook *b,unsigned x,unsigned y,uint32_t seed){
    const int won=sga_sim_fighters(b,x,y,seed,NULL);
    const int dx=sga_delta(&b->f[x].c,b->f[y].c.rating,won),dy=sga_delta(&b->f[y].c,b->f[x].c.rating,!won);
    sga_result(&b->f[x].c,won,dx/2);sga_result(&b->f[y].c,!won,dy/2);     /* the lists stay in order: half the step */
    return won?x:y;
}

/* ---- cups and leagues ---- */
static inline int sga_event_open(const SgaBook *b){return b->ev.kind!=SGA_EV_NONE&&!b->ev.over;}
static inline void sga_event_begin(SgaBook *b,unsigned kind,int rating){
    SgaEvent *e=&b->ev;memset(e,0,sizeof(*e));
    e->kind=(uint8_t)kind;e->seed=sga_mix(0xC0B5u,b->next,kind);e->champion=e->runner_up=SGA_NOBODY;
    e->seats=kind==SGA_EV_CUP?SGA_SEATS:SGA_LEAGUE_SEATS;e->land=(uint8_t)(sga_mix(e->seed,1u,2u)%SBIO_COUNT);
    uint32_t used=0;
    for(unsigned k=0;k<e->seats;k++)e->seat[k]=SGA_NOBODY;
    const unsigned mine=sga_mix(e->seed,3u,4u)%e->seats;e->seat[mine]=SGA_PLAYER;
    for(unsigned k=0;k<e->seats;k++){
        if(k==mine)continue;
        /* a spread of strength around the party's: some below, one or two above */
        const int want=rating-120+(int)(sga_mix(e->seed,k,6u)%300u);
        const unsigned f=sga_pick(b,want,sga_mix(e->seed,k,8u),used,sga_all());
        e->seat[k]=(uint8_t)f;if(f<SGA_FIGHTERS)used|=1u<<f;
    }
}
static inline unsigned sga_event_mine(const SgaEvent *e){
    for(unsigned k=0;k<e->seats;k++)if(e->seat[k]==SGA_PLAYER)return k;
    return SGA_NOBODY;
}
/* League rounds: the circle method. Seat 0 stays, the others turn. */
static inline unsigned sga_league_pair(unsigned round,unsigned seat){
    const unsigned n=SGA_LEAGUE_SEATS-1u;
    if(!seat){for(unsigned s=1;s<=n;s++)if(2u*(s-1u)%n==round%n)return s;return 1u;}
    const unsigned o=(round+n-(seat-1u))%n;          /* partners add up to the round */
    return o==seat-1u?0u:o+1u;
}
/* Whom the party meets now; SGA_NOBODY when the event is over. */
static inline unsigned sga_event_foe(const SgaEvent *e){
    const unsigned mine=sga_event_mine(e);
    if(e->over||mine>=e->seats)return SGA_NOBODY;
    return e->seat[e->kind==SGA_EV_CUP?mine^1u:sga_league_pair(e->round,mine)];
}
static inline unsigned sga_event_rounds(const SgaEvent *e){return e->kind==SGA_EV_CUP?3u:SGA_LEAGUE_SEATS-1u;}
static inline unsigned sga_league_place(const SgaEvent *e,unsigned seat){
    unsigned p=1;for(unsigned k=0;k<e->seats;k++)p+=k!=seat&&(e->points[k]>e->points[seat]||(e->points[k]==e->points[seat]&&k<seat));
    return p;
}
/* The party's match of this round is decided: play the others, close the
 * round. A cup lost is played to its end without the party. */
static inline void sga_event_advance(SgaBook *b,int won){
    SgaEvent *e=&b->ev;
    if(!sga_event_open(b))return;
    if(e->kind==SGA_EV_LEAGUE){
        for(unsigned k=0;k<e->seats;k++){
            const unsigned o=sga_league_pair(e->round,k);if(o<k)continue;
            const unsigned x=e->seat[k],y=e->seat[o];
            if(x==SGA_PLAYER||y==SGA_PLAYER)e->points[(x==SGA_PLAYER)==(won!=0)?k:o]+=3u;
            else if(x<SGA_FIGHTERS&&y<SGA_FIGHTERS)e->points[sga_away(b,x,y,sga_mix(e->seed,e->round,k))==x?k:o]+=3u;
        }
        if(++e->round<sga_event_rounds(e))return;
        e->over=1;
        for(unsigned k=0;k<e->seats;k++){const unsigned p=sga_league_place(e,k);if(p==1u)e->champion=e->seat[k];else if(p==2u)e->runner_up=e->seat[k];}
    }else for(;;){
        unsigned n=0;uint8_t next[SGA_SEATS],lost=SGA_NOBODY;memset(next,SGA_NOBODY,sizeof(next));
        for(unsigned k=0;k+1u<e->seats;k+=2u){
            const unsigned x=e->seat[k],y=e->seat[k+1u];unsigned w;
            if(x==SGA_PLAYER||y==SGA_PLAYER)w=won?SGA_PLAYER:x==SGA_PLAYER?y:x;
            else if(x>=SGA_FIGHTERS)w=y;
            else if(y>=SGA_FIGHTERS)w=x;
            else w=sga_away(b,x,y,sga_mix(e->seed,e->round,k));
            lost=(uint8_t)(w==x?y:x);next[n++]=(uint8_t)w;
        }
        memcpy(e->seat,next,sizeof(next));e->seats=(uint8_t)n;e->round++;
        if(n==1u){e->over=1;e->champion=next[0];e->runner_up=lost;break;}
        if(sga_event_mine(e)<n)return;               /* still in: the next round waits */
    }
    if(e->kind==SGA_EV_CUP){b->last_champion=e->champion;b->last_runner=e->runner_up;}
}

/* ---- the pay ---- */
/* Gold and medals for a win. Beating someone far below pays next to nothing;
 * the arena is no place to farm. */
static inline unsigned sga_gold(const SgaMatch *m,int me,int foe,unsigned stage){
    if(m->format==SGA_PRACTICE)return 0;
    if(m->format==SGA_SURVIVAL)return stage>20u?2000u:5u*stage*stage;
    if(m->format==SGA_GAUNTLET)return stage>=SGA_STAGES?900u:60u*stage;
    if(m->format==SGA_RUSH)return stage>15u?3000u:200u*stage;
    const unsigned chance=1000u-sga_expect(me,foe);              /* how likely the loss was */
    return (120u+60u*sga_div(foe))*m->wins_needed*chance/500u*(m->format==SGA_WAR?3u:m->foes?m->foes:1u);
}
static inline unsigned sga_medals(const SgaMatch *m,int me,int foe,unsigned stage){
    if(m->format==SGA_PRACTICE)return 0;
    if(m->format==SGA_SURVIVAL)return stage/3u;
    if(m->format==SGA_GAUNTLET)return stage>=SGA_STAGES?6u:stage/2u;
    if(m->format==SGA_RUSH)return stage>10u?10u:stage;
    const unsigned chance=1000u-sga_expect(me,foe);
    return chance<100u?0u:chance<300u?1u:chance<600u?2u:3u;
}
static inline unsigned sga_event_prize(const SgaEvent *e,int champion){return champion?(e->kind==SGA_EV_CUP?2500u:2000u):600u;}

/* ---- settling: once for each match number ---- */
typedef struct {
    int won;unsigned stage,hero,cls;uint32_t frames,dealt,taken,counters;
    uint8_t beaten;                       /* named fighters put down, bit k of m->foe */
} SgaOutcome;
typedef struct {int done,delta;unsigned gold,medals;int promoted,event_over,champion;} SgaSettled;
static inline SgaSettled sga_settle(SgaBook *b,const SgaMatch *m,const SgaOutcome *o){
    SgaSettled s;memset(&s,0,sizeof(s));
    if(!m->number||m->number<=b->settled||m->number!=b->next)return s;       /* settled already, or not this book's */
    s.done=1;b->settled=m->number;b->next=m->number+1u;
    b->dealt+=o->dealt;b->taken+=o->taken;b->counters+=o->counters;
    if(m->format==SGA_PRACTICE)return s;
    SgaCareer *me=sga_career(b,m->format,o->hero);
    const int was=me->rating;int foe=0;unsigned named=0;
    for(unsigned k=0;k<m->foes&&k<SGA_MAX_FOES;k++)if(m->foe[k]<SGA_FIGHTERS){foe+=b->f[m->foe[k]].c.rating;named++;}
    if(named)foe/=(int)named;else foe=was;
    s.gold=o->won||m->format==SGA_SURVIVAL||m->format==SGA_GAUNTLET||m->format==SGA_RUSH?sga_gold(m,was,foe,o->stage):0u;
    s.medals=o->won||m->format==SGA_SURVIVAL||m->format==SGA_GAUNTLET||m->format==SGA_RUSH?sga_medals(m,was,foe,o->stage):0u;
    if(m->format==SGA_SURVIVAL){if(o->stage>b->survival)b->survival=(uint16_t)o->stage;}
    else if(m->format==SGA_GAUNTLET){if(o->stage>b->gauntlet)b->gauntlet=(uint16_t)o->stage;}
    else if(m->format==SGA_RUSH){
        if(o->stage>b->rush||(o->stage&&o->stage==b->rush&&o->frames<b->rush_frames)){b->rush=(uint16_t)o->stage;b->rush_frames=o->frames;}
    }
    else if(m->ranked){
        if(m->format==SGA_WAR&&o->won&&b->wars<65535u)b->wars++;
        s.delta=sga_delta(me,foe,o->won);
        for(unsigned k=0;k<m->foes&&k<SGA_MAX_FOES;k++)if(m->foe[k]<SGA_FIGHTERS){
            SgaFighter *f=&b->f[m->foe[k]];
            sga_result(&f->c,!o->won,sga_delta(&f->c,was,!o->won)/2);
            f->met=1;
            if(o->won){f->lost_to_us++;if(f->grudge<9)f->grudge=(int8_t)(f->grudge+2>9?9:f->grudge+2);}
            else{f->beat_us++;if(f->grudge>0)f->grudge--;}
        }
        sga_result(me,o->won,s.delta);
        s.promoted=(int)sga_div(me->rating)-(int)sga_div(was);
        if(o->cls<SGA_CLASSES){if(o->won)b->cls[o->cls].wins++;else b->cls[o->cls].losses++;}
        if(o->won&&m->format==SGA_DUEL&&o->frames&&(!b->fastest||o->frames<b->fastest))b->fastest=o->frames;
    }
    if(o->cls<SGA_CLASSES)for(unsigned k=0;k<SGA_MAX_FOES;k++)b->cls[o->cls].kos=(uint16_t)(b->cls[o->cls].kos+(o->beaten>>k&1u));
    if((m->format==SGA_CUP||m->format==SGA_LEAGUE)&&sga_event_open(b)){
        sga_event_advance(b,o->won);
        if(b->ev.over){
            s.event_over=1;s.champion=b->ev.champion==SGA_PLAYER;
            if(s.champion){s.gold+=sga_event_prize(&b->ev,1);s.medals+=10u;if(b->ev.kind==SGA_EV_CUP)b->cups++;else b->leagues++;}
            else if(b->ev.runner_up==SGA_PLAYER){s.gold+=sga_event_prize(&b->ev,0);s.medals+=4u;b->seconds++;}
        }
    }
    b->medals+=s.medals;b->owed+=s.gold;
    if(b->owed>60000u)b->owed=60000u;
    return s;
}

/* ---- tag battles: when the other side changes its fighter ---- */
#define SGA_TAG_WAIT 480ul               /* frames between two changes, for either side */
#define SGA_TAG_REST 30u                 /* percent a waiting fighter gets back at most */
/* The one to send in for `on` (HP in percent; state 3: waits), or -1. */
static inline int sga_tag_next(const uint8_t *state,const unsigned *percent,unsigned n,unsigned on,int down){
    int best=-1;
    for(unsigned k=0;k<n;k++)if(k!=on&&state[k]==3u&&(best<0||percent[k]>percent[best]))best=(int)k;
    if(best<0||down)return best;
    return on<n&&percent[on]<35u&&percent[best]>=percent[on]+20u?best:-1;
}

/* ---- faction war: a banner, a host, a commander ---- */
#define SGA_WAR_FRAMES 14400ul           /* four minutes */
typedef struct {int hold;unsigned troops,tick;int commander;} SgaWar;     /* hold 0..100: 100 is ours */
enum {SGA_WAR_ON,SGA_WAR_WON,SGA_WAR_LOST};
static inline void sga_war_begin(SgaWar *w){w->hold=50;w->troops=12u;w->tick=0;w->commander=0;}
/* One frame: who stands by the banner. The commander steps in (`commander`
 * becomes 1) once the banner leans our way or half the host is gone. */
static inline int sga_war_step(SgaWar *w,int ours,int theirs,unsigned long frames){
    w->tick++;
    if(ours&&!theirs&&w->tick%18u==0u)w->hold++;
    else if(theirs&&!ours&&w->tick%24u==0u)w->hold--;
    if(!w->commander&&(w->hold>=75||w->troops<=6u))w->commander=1;
    if(w->commander==2||w->hold>=100)return SGA_WAR_WON;                    /* 2: the commander fell */
    if(w->hold<=0)return SGA_WAR_LOST;
    return frames<SGA_WAR_FRAMES?SGA_WAR_ON:w->hold>50?SGA_WAR_WON:SGA_WAR_LOST;
}

/* ---- free for all: whom a fighter goes for ---- */
#define SGA_HERO 3u
/* `d`: distance to each other fighter and to the hero (index 3), 0: not there.
 * `percent`: HP left. The sly take the weakest, the others whom they reach. */
static inline unsigned sga_free_target(unsigned me,unsigned temper,const unsigned d[4],const unsigned percent[4],uint32_t roll){
    unsigned best=SGA_HERO,score=~0u;
    for(unsigned k=0;k<4u;k++){
        if(k==me||!d[k])continue;
        const unsigned s=d[k]*(temper==SGA_T_OPPORTUNIST?20u+percent[k]:100u)/100u+sga_mix(roll,me,k)%90u;
        if(s<score){score=s;best=k;}
    }
    return best;
}

/* ---- words ---- */
/* The habit a fighter noticed most, or -1. Names of som_enemy_tactics.h: block,
 * rush in, retreat, ranged, dodge left, dodge right, clones, whiff. */
static inline int sga_noticed(const SgaFighter *f,unsigned hero){
    int best=-1;unsigned most=59u;
    for(unsigned k=0;k<SGA_HABITS;k++)if(f->habit[hero%SGA_HEROES][k]>most){most=f->habit[hero%SGA_HEROES][k];best=(int)k;}
    return best;
}
/* What it says before a match. At most 60 characters, no digits. */
static inline const char *sga_greeting(const SgaBook *b,unsigned who,unsigned hero,uint32_t roll){
    static const char *const habit[SGA_HABITS]={"Hide behind that guard again. I dare you.","You always rush in. I'll be waiting.",
        "You back away too much. Not today.","No arrows this time. I'll be close.","You step left. Always left.","You step right. Always right.",
        "I know which one of you is real.","You swing at air. I count on it."};
    static const char *const first[SGA_TEMPERS][2]={{"Let's see you bleed!","No talk. Fight!"},{"I can wait. Can you?","Come. My guard is up."},
        {"Show me something new.","I have studied your kind."},{"Try to touch me.","Too slow already."},{"Mind your back.","I like them confident."},
        {"No hard feelings, yes?","May the better one stand."}};
    static const char *const again[3]={"I asked for this rematch!","You beat me. Never again.","I trained for you alone."};
    static const char *const over[2]={"You again? It ended badly for you.","Back for more?"};
    if(who>=SGA_FIGHTERS)return "";
    const SgaFighter *f=&b->f[who];const int n=sga_noticed(f,hero);
    if(n>=0&&roll%3u)return habit[n];
    if(f->met&&f->grudge>=2&&f->c.streak<=0)return again[roll%3u];
    if(f->met&&f->beat_us>f->lost_to_us)return over[roll&1u];
    return first[sga_fighters[who].temper][roll&1u];
}
static inline const char *sga_farewell(const SgaBook *b,unsigned who,int it_won,uint32_t roll){
    static const char *const lost[SGA_TEMPERS]={"Again! Fight me again!","My guard broke. Well struck.","Noted. All of it.","You caught me. Nobody does.",
        "Hm. You looked back.","Well fought, friend."};
    static const char *const won[SGA_TEMPERS]={"Stay down!","Patience wins.","As I read it.","Too slow.","You never saw it.","Get up. You'll do better."};
    if(who>=SGA_FIGHTERS)return "";
    if(!it_won&&b->f[who].grudge>=6&&(roll&1u))return "This is not over between us!";
    return (it_won?won:lost)[sga_fighters[who].temper];
}

/* ---- the book as text: a file of its own ---- */
#define SGA_TEXT 8192u
static inline uint32_t sga_sum(const char *p,size_t n){uint32_t h=2166136261u;while(n--){h^=(uint8_t)*p++;h*=16777619u;}return h;}
static inline size_t sga_write(const SgaBook *b,char *out,size_t cap){
    size_t n=0;
#define PUT(...) do{const int k_=snprintf(out+n,cap-n,__VA_ARGS__);if(k_<0||(size_t)k_>=cap-n)return 0;n+=(size_t)k_;}while(0)
    PUT("SOMARENA 1\nbook %lu %lu %lu %lu %lu %lu %lu\n",(unsigned long)b->next,(unsigned long)b->settled,(unsigned long)b->owed,
        (unsigned long)b->medals,(unsigned long)b->dealt,(unsigned long)b->taken,(unsigned long)b->counters);
    PUT("best %u %u %u %u %u %lu %u %u\n",b->survival,b->gauntlet,b->cups,b->leagues,b->seconds,(unsigned long)b->fastest,b->last_champion,b->last_runner);
    for(unsigned i=0;i<=SGA_HEROES;i++){const SgaCareer *c=i<SGA_HEROES?&b->hero[i]:&b->team;
        PUT("career %u %d %u %u %u %d\n",i,c->rating,c->wins,c->losses,c->best,c->streak);}
    for(unsigned i=0;i<SGA_CLASSES;i++)PUT("class %u %u %u %u\n",i,b->cls[i].wins,b->cls[i].losses,b->cls[i].kos);
    for(unsigned i=0;i<SGA_FIGHTERS;i++){
        const SgaFighter *f=&b->f[i];
        PUT("fighter %u %d %u %u %u %d %u %u %u %d h",i,f->c.rating,f->c.wins,f->c.losses,f->c.best,f->c.streak,f->beat_us,f->lost_to_us,f->met,f->grudge);
        for(unsigned k=0;k<SGA_HEROES*SGA_HABITS;k++)PUT("%02X",f->habit[k/SGA_HABITS][k%SGA_HABITS]);
        for(unsigned k=0;k<8u;k++)PUT(" %lu",(unsigned long)f->hurt[k]);
        PUT("\n");
    }
    PUT("more %u %lu %u\n",b->rush,(unsigned long)b->rush_frames,b->wars);
    PUT("goods %lu %u %u %u %u\n",(unsigned long)b->spent,b->goods[0],b->goods[1],b->goods[2],b->goods[3]);
    const SgaEvent *e=&b->ev;
    PUT("event %u %u %u %u %u %08lX %u %u",e->kind,e->round,e->seats,e->land,e->over,(unsigned long)e->seed,e->champion,e->runner_up);
    for(unsigned k=0;k<SGA_SEATS;k++)PUT(" %u.%u",e->seat[k],e->points[k]);
    PUT("\n");
    const uint32_t sum=sga_sum(out,n);PUT("end %08lX\n",(unsigned long)sum);
#undef PUT
    return n;
}
/* 0, and a new book, when a byte is wrong: nothing is half read. */
static inline int sga_read(SgaBook *out,const char *text){
    sga_book_new(out);
    const char *end=text?strstr(text,"\nend "):NULL;unsigned long sum;
    if(!end||strncmp(text,"SOMARENA 1\n",11)||sscanf(end+5,"%8lX",&sum)!=1||sga_sum(text,(size_t)(end+1-text))!=(uint32_t)sum)return 0;
    SgaBook b;sga_book_new(&b);
    unsigned seen=0;
    for(const char *l=strchr(text,'\n');l&&l<end;l=strchr(l,'\n')){
        l++;unsigned long a[7];unsigned u[10];int r,s,g,used=0;
        if(sscanf(l,"book %lu %lu %lu %lu %lu %lu %lu",a,a+1,a+2,a+3,a+4,a+5,a+6)==7){
            b.next=(uint32_t)a[0];b.settled=(uint32_t)a[1];b.owed=(uint32_t)a[2];b.medals=(uint32_t)a[3];b.dealt=(uint32_t)a[4];b.taken=(uint32_t)a[5];b.counters=(uint32_t)a[6];
            if(!b.next||b.settled>=b.next||b.owed>60000u)return 0;
            seen|=1u;
        }else if(sscanf(l,"best %u %u %u %u %u %lu %u %u",u,u+1,u+2,u+3,u+4,a,u+5,u+6)==8){
            b.survival=(uint16_t)u[0];b.gauntlet=(uint16_t)u[1];b.cups=(uint16_t)u[2];b.leagues=(uint16_t)u[3];b.seconds=(uint16_t)u[4];b.fastest=(uint32_t)a[0];
            b.last_champion=(uint8_t)u[5];b.last_runner=(uint8_t)u[6];
        }else if(sscanf(l,"more %u %lu %u",u,a,u+1)==3){               /* not in the first books: then none */
            b.rush=(uint16_t)u[0];b.rush_frames=(uint32_t)a[0];b.wars=(uint16_t)u[1];
        }else if(sscanf(l,"goods %lu %u %u %u %u",a,u,u+1,u+2,u+3)==5){
            if(a[0]>b.medals)return 0;
            b.spent=(uint32_t)a[0];for(unsigned k=0;k<SGA_GOODS;k++)b.goods[k]=(uint8_t)(u[k]>99u?99u:u[k]);
        }else if(sscanf(l,"career %u %d %u %u %u %d",u,&r,u+1,u+2,u+3,&s)==6&&u[0]<=SGA_HEROES){
            SgaCareer *c=u[0]<SGA_HEROES?&b.hero[u[0]]:&b.team;c->rating=(int16_t)r;c->wins=(uint16_t)u[1];c->losses=(uint16_t)u[2];c->best=(uint16_t)u[3];c->streak=(int16_t)s;
        }else if(sscanf(l,"class %u %u %u %u",u,u+1,u+2,u+3)==4&&u[0]<SGA_CLASSES){
            b.cls[u[0]].wins=(uint16_t)u[1];b.cls[u[0]].losses=(uint16_t)u[2];b.cls[u[0]].kos=(uint16_t)u[3];
        }else if(sscanf(l,"fighter %u %d %u %u %u %d %u %u %u %d h%n",u,&r,u+1,u+2,u+3,&s,u+4,u+5,u+6,&g,&used)==10&&used&&u[0]<SGA_FIGHTERS){
            SgaFighter *f=&b.f[u[0]];f->c.rating=(int16_t)r;f->c.wins=(uint16_t)u[1];f->c.losses=(uint16_t)u[2];f->c.best=(uint16_t)u[3];f->c.streak=(int16_t)s;
            f->beat_us=(uint16_t)u[4];f->lost_to_us=(uint16_t)u[5];f->met=(uint8_t)(u[6]!=0);f->grudge=(int8_t)(g<0?0:g>9?9:g);
            const char *p=l+used;
            for(unsigned k=0;k<SGA_HEROES*SGA_HABITS;k++,p+=2){unsigned v;if(sscanf(p,"%2X",&v)!=1)return 0;f->habit[k/SGA_HABITS][k%SGA_HABITS]=(uint8_t)v;}
            for(unsigned k=0;k<8u;k++){char *q;f->hurt[k]=(uint32_t)strtoul(p,&q,10);p=q;}
        }else if(sscanf(l,"event %u %u %u %u %u %lX %u %u%n",u,u+1,u+2,u+3,u+4,a,u+5,u+6,&used)==8){
            SgaEvent *e=&b.ev;e->kind=(uint8_t)u[0];e->round=(uint8_t)u[1];e->seats=(uint8_t)u[2];e->land=(uint8_t)u[3];e->over=(uint8_t)u[4];e->seed=(uint32_t)a[0];
            e->champion=(uint8_t)u[5];e->runner_up=(uint8_t)u[6];
            if(e->kind>SGA_EV_LEAGUE||e->seats>SGA_SEATS||e->land>=SBIO_COUNT)return 0;
            const char *p=l+used;
            for(unsigned k=0;k<SGA_SEATS;k++){unsigned w,v;int m=0;if(sscanf(p," %u.%u%n",&w,&v,&m)!=2)return 0;
                if(w>=SGA_FIGHTERS&&w!=SGA_PLAYER&&w!=SGA_NOBODY&&!(w==0u))return 0;
                e->seat[k]=(uint8_t)w;e->points[k]=(uint8_t)v;p+=m;}
            seen|=2u;
        }
    }
    if(seen!=3u)return 0;
    *out=b;return 1;
}
#endif
