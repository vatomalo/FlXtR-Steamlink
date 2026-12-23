#ifndef FLXTR_SOM_MANAPLAY_SHADOWS_H
#define FLXTR_SOM_MANAPLAY_SHADOWS_H
/* Town of Shadows (ManaPlay game one, spec section 2): hidden roles, nights
 * of secret actions, days of talk, nominations, trials and judgement.
 *
 * One session is one plain struct (MpShSession). mp_sh_step() advances it a
 * phase at a time and stops when a human seat must decide (MP_STEP_WAIT; the
 * host answers with mp_sh_input_*) or the game ends. The engine holds the
 * truth; every decision goes through an MpView (public record + the
 * decider's own mind + its own traits), so no participant's choice can read
 * another's role (tests/som_manaplay_test.c checks it).
 *
 * Night order (2.6): jail > witch control > sabotage (blocks) > frame >
 * protection (heal, guard, vest) > attacks (faction, lone hunter, jailor) >
 * forgery > silence > information (investigate, watch, track, read) > medium.
 * Visits are what watchers and trackers see; the Shadow Ninja's are hidden.
 *
 * Victory (2.4, checked after every death): town when no threat lives;
 * hostile when no threat but them lives and they hold half the votes; the
 * Lone Hunter when it is the last threat and at most one other lives; a
 * draw after max_days. Neutrals: Trickster when lynched, Survivor alive at
 * the end, Witch alive when the town did not win. */
#include "som_manaplay.h"
#include <stdio.h>

enum {
    SH_VILLAGER,SH_INVESTIGATOR,SH_WATCHMAN,SH_SHAMAN,SH_KNIGHT,SH_TRACKER,SH_MEDIUM,SH_MAYOR,
    SH_JAILOR,SH_MENTALIST,
    SH_ASSASSIN,SH_NINJA,SH_MASTERMIND,SH_FORGER,SH_SABOTEUR,SH_SILENCER,
    SH_TRICKSTER,SH_HUNTER,SH_SURVIVOR,SH_WITCH,
    SH_ROLES
};
enum {SH_G_WATCH,SH_G_TEND,SH_G_BLADE,SH_G_HEARTH,SH_G_ASK,SH_GROUPS};
static const char *const mp_sh_group_names[SH_GROUPS]={
    "watches others","tends and shields","carries a blade","keeps to the hearth","asks questions"};
static const MpRoleInfo mp_sh_roles[SH_ROLES]={
    {"Villager",    MP_FAC_TOWN,   SH_G_HEARTH,0,0,0,"No night power. Listens, reasons and votes."},
    {"Investigator",MP_FAC_TOWN,   SH_G_ASK,   0,0,1,"Each night learns what someone's work looks like: one of five kinds."},
    {"Watchman",    MP_FAC_TOWN,   SH_G_WATCH, 0,0,1,"Watches a house at night and sees who comes to it."},
    {"Shaman",      MP_FAC_TOWN,   SH_G_TEND,  0,1,2,"Protects someone each night; once, herself."},
    {"Knight",      MP_FAC_TOWN,   SH_G_BLADE, 0,0,2,"Guards someone; fights and kills an attacker, and falls doing it."},
    {"Tracker",     MP_FAC_TOWN,   SH_G_WATCH, 0,0,1,"Follows someone at night and learns where they went."},
    {"Medium",      MP_FAC_TOWN,   SH_G_TEND,  0,1,1,"Hears one of the dead each night: whom they suspected."},
    {"Mayor",       MP_FAC_TOWN,   SH_G_HEARTH,0,1,1,"May reveal by day: three votes from then on."},
    {"Jailor",      MP_FAC_TOWN,   SH_G_BLADE, 0,1,1,"Jails someone at dusk, questions them, may execute once wrongly."},
    {"Mentalist",   MP_FAC_TOWN,   SH_G_WATCH, 0,0,1,"Reads whether someone meant harm last night. Not a verdict."},
    {"Assassin",    MP_FAC_HOSTILE,SH_G_BLADE, 1,1,0,"Carries out the shadows' kill each night."},
    {"Shadow Ninja",MP_FAC_HOSTILE,SH_G_HEARTH,1,1,0,"Unseen by watchers and trackers; frames someone each night."},
    {"Mastermind",  MP_FAC_HOSTILE,SH_G_HEARTH,1,1,0,"Chooses the shadows' target."},
    {"Forger",      MP_FAC_HOSTILE,SH_G_WATCH, 1,1,0,"Makes tonight's victim look like someone else."},
    {"Saboteur",    MP_FAC_HOSTILE,SH_G_ASK,   1,1,0,"Spoils someone's night action."},
    {"Silencer",    MP_FAC_HOSTILE,SH_G_ASK,   1,1,0,"Someone cannot speak tomorrow."},
    {"Trickster",   MP_FAC_NEUTRAL,SH_G_HEARTH,0,1,0,"Wins by being voted out."},
    {"Lone Hunter", MP_FAC_NEUTRAL,SH_G_BLADE, 1,1,0,"Kills alone each night; wins as the last one standing."},
    {"Survivor",    MP_FAC_NEUTRAL,SH_G_TEND,  0,0,0,"Three cloaks against attacks; wins by living."},
    {"Witch",       MP_FAC_NEUTRAL,SH_G_TEND,  0,1,0,"Bends someone's action onto another; wins if the town does not."},
};
static const MpRuleset mp_sh_ruleset={mp_sh_roles,SH_ROLES,mp_sh_group_names,SH_GROUPS};

enum {MP_STEP_OK,MP_STEP_WAIT,MP_STEP_END};
enum {MP_POOL_BEGINNER,MP_POOL_STANDARD,MP_POOL_ADVANCED,MP_POOL_RANDOM,MP_POOL_CUSTOM};
enum {   /* what a human seat is asked for */
    MP_ASK_NONE,MP_ASK_NIGHT,MP_ASK_TEAM_TARGET,MP_ASK_SPEAK,MP_ASK_DEFENCE,MP_ASK_NOMINATE,
    MP_ASK_VERDICT,MP_ASK_JAIL,MP_ASK_EXECUTE,MP_ASK_MAYOR
};
/* what really happened (for the post-game reveal only) */
enum {MP_TL_KILL,MP_TL_SAVED,MP_TL_GUARD,MP_TL_BLOCK,MP_TL_FRAME,MP_TL_FORGE,MP_TL_CONTROL,MP_TL_SILENCE,
      MP_TL_EXECUTE,MP_TL_VEST,MP_TL_JAIL,MP_TL_HUNT,MP_TL_LIE};
typedef struct {uint8_t kind,night,a,b;} MpTruthLog;
#define MP_TLOG 384u

typedef struct {
    uint8_t role[MP_MAX];
    uint8_t act[MP_MAX],act2[MP_MAX];    /* tonight's chosen targets (MP_NONE: none) */
    uint8_t team_target,jailed,execute,exec_left,killer;
    uint8_t lynched[MP_MAX];             /* trickster wins */
    uint8_t stmt_lie[MP_STMTS];          /* 1: that public statement was false */
    uint8_t pending_dead[MP_MAX],pending_cause[MP_MAX],pending_forged[MP_MAX],npending;
    uint8_t silence_next;
    uint8_t went[MP_MAX],went_night;     /* last night's visits as eyes could see them (never the ninja) */
    MpTruthLog tlog[MP_TLOG];uint16_t ntlog;
} MpShTruth;

typedef struct {
    unsigned games,days,lynches,lynch_hits,lies,invest,invest_hits,saves;
    unsigned wins[MP_FACTIONS+1];        /* town, hostile, neutral(hunter), draw */
} MpShStats;

#define MP_SH_MAGIC 0x4D505348u        /* "MPSH" */
#define MP_SH_VERSION 3u
typedef struct {
    uint32_t magic,version,size;
    uint64_t seed;
    uint8_t n,difficulty,max_days,pool;
    uint8_t winner,done,wait_seat,wait_kind;
    uint8_t trials,defendant,cursor,speak_left;
    uint8_t tried[MP_MAX];
    uint32_t winners;                    /* seats that won */
    uint32_t guests,scared;              /* never killed at night; attacked once already */
    uint8_t input[MP_MAX],input2[MP_MAX];uint32_t input_set;
    MpStmt human_stmt[MP_MAX];uint32_t human_stmt_set;
    MpRng rng;
    MpSeat seat[MP_MAX];
    MpPublic pub;
    MpMind mind[MP_MAX];
    MpShTruth truth;
} MpShSession;

static inline MpView mp_sh_view(const MpShSession *s,unsigned who){
    MpView v;v.pub=&s->pub;v.me=&s->mind[who];v.traits=&s->seat[who].traits;
    v.rules=&mp_sh_ruleset;v.difficulty=s->difficulty;
    return v;
}
static inline void mp_sh_tlog(MpShSession *s,uint8_t kind,uint8_t a,uint8_t b){
    if(s->truth.ntlog>=MP_TLOG)return;
    MpTruthLog *l=&s->truth.tlog[s->truth.ntlog++];l->kind=kind;l->night=s->pub.day;l->a=a;l->b=b;
}
static inline int mp_sh_is(const MpShSession *s,unsigned who,unsigned role){return who<s->n&&s->truth.role[who]==role;}
static inline unsigned mp_sh_fac(const MpShSession *s,unsigned who){return mp_sh_roles[s->truth.role[who]].faction;}

/* ---- role lists (2.5) ---- */
static inline unsigned mp_sh_build_roles(unsigned n,unsigned pool,MpRng *r,uint8_t *out){
    static const uint8_t town_order[]={SH_INVESTIGATOR,SH_SHAMAN,SH_WATCHMAN,SH_JAILOR,SH_KNIGHT,SH_TRACKER,
        SH_MAYOR,SH_MENTALIST,SH_MEDIUM,SH_INVESTIGATOR,SH_VILLAGER,SH_TRACKER,SH_VILLAGER,SH_WATCHMAN,SH_VILLAGER};
    static const uint8_t town_easy[]={SH_INVESTIGATOR,SH_SHAMAN,SH_WATCHMAN,SH_VILLAGER,SH_MAYOR,SH_VILLAGER,
        SH_INVESTIGATOR,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER,SH_VILLAGER};
    static const uint8_t hostile_order[]={SH_ASSASSIN,SH_MASTERMIND,SH_NINJA,SH_SILENCER,SH_FORGER,SH_SABOTEUR};
    static const uint8_t neutral_order[]={SH_SURVIVOR,SH_TRICKSTER,SH_HUNTER,SH_WITCH};
    if(n<5u)n=5u;
    if(n>MP_MAX)n=MP_MAX;
    unsigned hostile=(n*3u+5u)/10u,neutral=n<=6u?0u:n<=9u?1u:n<=13u?2u:n<=16u?3u:4u;
    if(pool==MP_POOL_BEGINNER){neutral=neutral>1u?1u:neutral;}
    unsigned town=n-hostile-neutral,k=0;
    const uint8_t *to=pool==MP_POOL_BEGINNER?town_easy:town_order;
    if(pool==MP_POOL_RANDOM){
        for(unsigned i=0;i<town;i++){
            unsigned pick;int ok;
            do{pick=mp_rng_below(r,10u);ok=1;
               if(mp_sh_roles[pick].unique)for(unsigned j=0;j<k;j++)if(out[j]==pick)ok=0;
            }while(!ok);
            out[k++]=(uint8_t)pick;
        }
        if(town>=4u){int inv=0;for(unsigned j=0;j<k;j++)inv|=out[j]==SH_INVESTIGATOR;if(!inv)out[0]=SH_INVESTIGATOR;}
    }else for(unsigned i=0;i<town;i++)out[k++]=to[i];
    for(unsigned i=0;i<hostile;i++)out[k++]=pool==MP_POOL_BEGINNER&&i>=2u?SH_ASSASSIN:hostile_order[i];
    for(unsigned i=0;i<neutral;i++)out[k++]=pool==MP_POOL_BEGINNER?SH_SURVIVOR:
        neutral_order[pool==MP_POOL_RANDOM?(i+mp_rng_below(r,4u))%4u:i];
    /* a beginner list never holds two assassins: the second becomes a silencer */
    for(unsigned i=0,a=0;i<k;i++)if(out[i]==SH_ASSASSIN&&a++)out[i]=SH_SILENCER;
    for(unsigned i=0,w=0;i<k;i++)if(out[i]==SH_WITCH&&w++)out[i]=SH_SURVIVOR;
    for(unsigned i=0,h=0;i<k;i++)if(out[i]==SH_HUNTER&&h++)out[i]=SH_SURVIVOR;
    return k;
}

/* ---- setup ---- */
static inline void mp_sh_setup(MpShSession *s,const MpSeat *seats,unsigned n,unsigned pool,
                               unsigned difficulty,uint64_t seed,const uint8_t *custom_roles){
    memset(s,0,sizeof(*s));
    if(n>MP_MAX)n=MP_MAX;
    if(n<5u)n=5u;
    s->magic=MP_SH_MAGIC;s->version=MP_SH_VERSION;s->size=(uint32_t)sizeof(*s);
    s->seed=seed;s->rng.s=seed;s->n=(uint8_t)n;s->difficulty=(uint8_t)difficulty;s->pool=(uint8_t)pool;
    s->max_days=(uint8_t)(n+4u);s->wait_seat=MP_NONE;s->defendant=MP_NONE;
    for(unsigned i=0;i<n;i++)s->seat[i]=seats[i];
    uint8_t roles[MP_MAX];
    if(pool==MP_POOL_CUSTOM&&custom_roles)memcpy(roles,custom_roles,n);
    else mp_sh_build_roles(n,pool,&s->rng,roles);
    for(unsigned i=n;i-->1u;){unsigned j=mp_rng_below(&s->rng,i+1u);uint8_t t=roles[i];roles[i]=roles[j];roles[j]=t;}
    MpPublic *p=&s->pub;
    p->n=(uint8_t)n;p->mayor=MP_NONE;p->phase=MP_PH_NIGHT;
    for(unsigned i=0;i<n;i++){s->truth.role[i]=roles[i];p->alive[i]=1;p->role_count[roles[i]]++;}
    uint32_t team=0;
    for(unsigned i=0;i<n;i++)if(mp_sh_roles[roles[i]].faction==MP_FAC_HOSTILE)team|=1u<<i;
    for(unsigned i=0;i<n;i++){
        mp_mind_init(&s->mind[i],p,&mp_sh_ruleset,(uint8_t)i,roles[i],
                     mp_sh_roles[roles[i]].faction==MP_FAC_HOSTILE?team:0u,seed);
        if(roles[i]==SH_SURVIVOR)s->mind[i].charges=3;
        if(roles[i]==SH_SHAMAN)s->mind[i].charges=1;
        for(unsigned j=0;j<n;j++)if(team>>j&1u&&s->mind[i].team>>j&1u)s->mind[i].known[j]=(uint8_t)(roles[j]+1u);
    }
    s->truth.exec_left=1;s->truth.jailed=MP_NONE;s->truth.team_target=MP_NONE;s->truth.silence_next=MP_NONE;
    p->day=0;
}

/* ---- AI decisions: each reads only its MpView ---- */
static inline float mp_sh_noise(MpMind *m,const MpTraits *t,float scale){
    return (mp_rng_unit(&m->rng)-0.5f)*scale*(1.3f-mp_tr(t,MP_T_INTELLIGENCE));
}
static inline int mp_sh_claims_info(const MpPublic *p,unsigned who){
    return p->claim[who]&&mp_sh_roles[p->claim[who]-1u].info!=0;
}
/* the role I will claim when pressed (true for the town, a cover otherwise) */
static inline unsigned mp_sh_ai_cover(const MpView *v){
    const MpMind *m=v->me;const MpPublic *p=v->pub;
    if(m->faction==MP_FAC_TOWN)return m->role;
    if(m->role==SH_SURVIVOR&&mp_tr(v->traits,MP_T_HONESTY)>0.5f)return SH_SURVIVOR;
    const float dec=mp_tr(v->traits,MP_T_DECEPTION)*(v->difficulty==MP_DIFF_BEGINNER?0.5f:1.0f)+
                    0.1f*(float)v->difficulty;
    /* a clever liar keeps the investigation group of its real role */
    unsigned best=SH_VILLAGER;float bs=-1e9f;
    MpRng rr=m->rng;
    for(unsigned k=0;k<SH_ROLES;k++){
        if(mp_sh_roles[k].faction!=MP_FAC_TOWN||!p->role_count[k])continue;
        float sc=mp_rng_unit(&rr)*0.6f;
        if(mp_sh_roles[k].group==mp_sh_roles[m->role].group)sc+=1.2f*dec;
        if(mp_sh_roles[k].info==1u)sc+=0.9f*dec;
        if(k==SH_MAYOR)sc-=5;                      /* the game verifies a mayor */
        if(mp_sh_roles[k].unique&&mp_claimants(p,k,m->self,NULL))sc-=3;
        if(k==SH_VILLAGER)sc+=0.4f*(1.0f-dec);
        if(sc>bs){bs=sc;best=k;}
    }
    return best;
}
static inline unsigned mp_sh_pick(const MpView *v,MpMind *scratch,float (*score)(const MpView*,unsigned)){
    unsigned best=MP_NONE;float bs=-1e9f;
    for(unsigned i=0;i<v->pub->n;i++){
        if(!v->pub->alive[i]||i==v->me->self)continue;
        float sc=score(v,i)+mp_sh_noise(scratch,v->traits,1.5f);
        if(sc>bs){bs=sc;best=i;}
    }
    return best;
}
/* Asked to their face where they were last night (also under pressure). */
static inline unsigned mp_sh_ai_cover(const MpView *v);
static inline void mp_sh_ai_alibi(const MpView *v,MpStmt *out){
    const MpMind *m=v->me;const MpPublic *p=v->pub;MpMind scratch=*m;
    const unsigned night=p->day,me=m->self,cover=m->cover_role?m->cover_role-1u:mp_sh_ai_cover(v);
    const int honest_side=m->faction==MP_FAC_TOWN||m->role==SH_SURVIVOR;
    out->type=MP_S_ALIBI;out->night=(uint8_t)night;
    const MpFact *f=mp_mind_find(m,MP_F_VISITED,(uint8_t)night);
    const uint8_t real=f?f->subject:MP_NONE;
    if(honest_side||!f||!f->value)out->subject2=real==MP_NONE?MP_NONE:(uint8_t)(real+2u);
    else if(mp_sh_roles[cover].info&&mp_tr(v->traits,MP_T_DECEPTION)>0.4f){   /* "I was at X's" */
        unsigned alt=MP_NONE;
        for(unsigned i=0;i<p->n;i++)if(p->alive[i]&&i!=me&&i!=real&&!(m->team>>i&1u)&&
                                       (alt==MP_NONE||mp_rng_unit(&scratch.rng)<0.4f))alt=i;
        out->subject2=alt==MP_NONE?MP_NONE:(uint8_t)(alt+2u);
    }else out->subject2=MP_NONE;                /* "I stayed home" */
}
static inline float mp_sc_unknown_suspect(const MpView *v,unsigned i){
    const MpMind *m=v->me;
    if(m->known[i])return -50;
    for(unsigned f=0;f<m->nfact;f++)if((m->fact[f].kind==MP_F_INVEST||m->fact[f].kind==MP_F_MENTAL)&&
                                       m->fact[f].subject==i)return -20;
    const float pe=mp_prob(m->evil[i]);
    return pe+0.5f*(1.0f-2.0f*fabsf(pe-0.5f))+0.2f*m->danger[i];
}
static inline float mp_sc_suspect(const MpView *v,unsigned i){
    const MpMind *m=v->me;
    if(m->known[i]&&!mp_sh_roles[m->known[i]-1u].evil)return -50;
    return 2.0f*mp_prob(m->evil[i])+0.2f*m->danger[i];
}
static inline float mp_sc_protect(const MpView *v,unsigned i){
    const MpMind *m=v->me;const MpPublic *p=v->pub;
    float sc=-2.0f*mp_prob(m->evil[i])+0.3f*m->trust[i];
    if(p->mayor==i)sc+=2.5f;
    if(mp_sh_claims_info(p,i))sc+=1.2f;
    return sc;
}
static inline float mp_sc_kill(const MpView *v,unsigned i){
    const MpMind *m=v->me;const MpPublic *p=v->pub;
    if(m->team>>i&1u)return -100;
    float sc=0.4f*m->danger[i];
    if(mp_sh_claims_info(p,i))sc+=1.5f+0.3f*m->trust[i];
    if(p->mayor==i)sc+=1.0f;
    /* the town's favourite suspect is more useful alive */
    sc-=1.5f*mp_prob(m->evil[i])*mp_tr(v->traits,MP_T_INTELLIGENCE);
    return sc;
}
static inline float mp_sc_block(const MpView *v,unsigned i){
    const MpMind *m=v->me;const MpPublic *p=v->pub;
    if(m->team>>i&1u)return -100;
    float sc=0.5f*m->danger[i];
    if(p->claim[i])sc+=mp_sh_roles[p->claim[i]-1u].info?1.0f:0.0f;
    return sc;
}
static inline float mp_sc_frame(const MpView *v,unsigned i){
    const MpMind *m=v->me;
    if(m->team>>i&1u)return -100;
    return 2.0f*mp_prob(m->evil[i])+0.3f*m->danger[i];
}
static inline float mp_sc_hunt(const MpView *v,unsigned i){
    return 0.6f*v->me->danger[i]+(mp_sh_claims_info(v->pub,i)?0.8f:0.0f);
}
static inline unsigned mp_sh_ai_team_target(const MpView *v){
    MpMind scratch=*v->me;return mp_sh_pick(v,&scratch,mp_sc_kill);
}
static inline void mp_sh_ai_night(const MpView *v,uint8_t *t1,uint8_t *t2){
    const MpMind *m=v->me;MpMind scratch=*m;
    *t1=*t2=MP_NONE;
    switch(m->role){
    case SH_INVESTIGATOR:case SH_MENTALIST:*t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_unknown_suspect);break;
    case SH_TRACKER:*t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_suspect);break;
    case SH_WATCHMAN:case SH_KNIGHT:*t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_protect);break;
    case SH_SHAMAN:{
        float mine=0;for(unsigned i=0;i<v->pub->n;i++)mine+=m->danger[i];
        if(m->charges&&mine>2.5f+3.0f*mp_tr(v->traits,MP_T_COURAGE))*t1=m->self;
        else *t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_protect);
        break;}
    case SH_SURVIVOR:{
        float mine=0;for(unsigned i=0;i<v->pub->n;i++)mine+=m->danger[i];
        if(m->charges&&(mine>1.5f||mp_rng_unit(&scratch.rng)<0.25f+0.4f*mp_tr(v->traits,MP_T_CAUTION)))*t1=m->self;
        break;}
    case SH_NINJA:case SH_SABOTEUR:case SH_SILENCER:case SH_FORGER:{
        const MpFact *f=mp_mind_find(m,MP_F_TEAM_TARGET,v->pub->day+1u);
        if(m->role==SH_FORGER){*t1=f?f->subject:MP_NONE;break;}
        *t1=(uint8_t)mp_sh_pick(v,&scratch,m->role==SH_NINJA?mp_sc_frame:mp_sc_block);
        break;}
    case SH_HUNTER:*t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_hunt);break;
    case SH_WITCH:
        *t1=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_block);
        *t2=(uint8_t)mp_sh_pick(v,&scratch,mp_sc_protect);
        if(*t2==*t1)*t2=MP_NONE;
        break;
    default:break;
    }
}
static inline unsigned mp_sh_ai_jail(const MpView *v){
    MpMind scratch=*v->me;return mp_sh_pick(v,&scratch,mp_sc_unknown_suspect);
}
static inline int mp_sh_ai_execute(const MpView *v,unsigned jailed){
    if(jailed>=v->pub->n)return 0;
    const float pe=mp_prob(v->me->evil[jailed]);
    return pe>0.72f+0.18f*mp_tr(v->traits,MP_T_CAUTION)-0.1f*mp_tr(v->traits,MP_T_AGGRESSION);
}
static inline int mp_sh_ai_mayor(const MpView *v){
    const MpMind *m=v->me;
    if(m->role!=SH_MAYOR||v->pub->mayor!=MP_NONE)return 0;
    float mine=0;for(unsigned i=0;i<v->pub->n;i++)mine+=m->danger[i];
    return mine>1.5f||v->pub->day>=2u+(unsigned)(3.0f*mp_tr(v->traits,MP_T_CAUTION));
}
static inline unsigned mp_sh_pressure(const MpPublic *p,unsigned who){
    unsigned c=0;
    for(unsigned i=0;i<p->nst;i++){
        const MpStmt *s=&p->st[i];
        if(s->day==p->day&&s->subject==who&&(s->type==MP_S_ACCUSE||s->type==MP_S_CONTRADICT||s->type==MP_S_VOTE_REC))c++;
    }
    return c;
}
/* How hot a seat is in public today (a hostile's estimate of the town's view). */
static inline float mp_sh_heat(const MpPublic *p,const MpMind *m,unsigned who){
    return (float)mp_sh_pressure(p,who)+1.5f*mp_prob(m->evil[who]);
}
static inline int mp_sh_said_today(const MpPublic *p,unsigned who,unsigned type,unsigned subject){
    for(unsigned i=0;i<p->nst;i++){
        const MpStmt *s=&p->st[i];
        if(s->day==p->day&&s->speaker==who&&s->type==type&&(subject==MP_NONE||s->subject==subject))return 1;
    }
    return 0;
}
/* One discussion statement (or none). The fact it reports comes from the
 * mind; a lie is built from the mind's cover story. */
static inline int mp_sh_ai_speak(const MpView *v,MpStmt *out,unsigned phase){
    const MpMind *m=v->me;const MpPublic *p=v->pub;const MpTraits *t=v->traits;
    MpMind scratch=*m;
    const unsigned me=m->self,night=p->day;   /* last night's number = today's day */
    const unsigned pressure=mp_sh_pressure(p,me);
    const int honest_side=m->faction==MP_FAC_TOWN||(m->role==SH_SURVIVOR);
    const unsigned cover=m->cover_role?m->cover_role-1u:mp_sh_ai_cover(v);
    *out=mp_stmt((uint8_t)me,MP_S_SILENT);out->day=p->day;out->phase=(uint8_t)phase;
    out->confidence=(uint8_t)(30+60*mp_tr(t,MP_T_CONFIDENCE));
    /* answer a challenge */
    for(unsigned i=p->nst;i-->0;){
        const MpStmt *s=&p->st[i];
        if(s->day!=p->day)break;
        if(s->type==MP_S_CONTRADICT&&s->subject==me&&!mp_sh_said_today(p,me,MP_S_REVISE,MP_NONE)&&
           !mp_sh_said_today(p,me,MP_S_ACCUSE,s->speaker)){
            if(!honest_side&&mp_tr(t,MP_T_DECEPTION)>0.55f){
                if(mp_rng_unit(&scratch.rng)<0.5f){out->type=MP_S_REVISE;out->ref=s->ref;}
                else{out->type=MP_S_ACCUSE;out->subject=s->speaker;}
            }else if(honest_side&&mp_tr(t,MP_T_CONFIDENCE)>0.4f){out->type=MP_S_ACCUSE;out->subject=s->speaker;}
            else out->type=MP_S_DENY;
            return 1;
        }
    }
    /* on trial or under pressure: claim, then account for last night */
    const int defend_now=phase==MP_PH_DEFENCE||pressure>=1u+(unsigned)(2.0f*mp_tr(t,MP_T_COURAGE));
    if(defend_now&&!m->claim_role&&!(m->role==SH_TRICKSTER&&mp_rng_unit(&scratch.rng)<0.5f)){
        out->type=MP_S_CLAIM_ROLE;out->role=(uint8_t)(m->role==SH_TRICKSTER?
            mp_rng_below(&scratch.rng,10u):cover);
        return 1;
    }
    if(defend_now&&night&&night<MP_NIGHTS&&!m->said_visit[night]){
        mp_sh_ai_alibi(v,out);
        return 1;
    }
    if(phase==MP_PH_DEFENCE)return 0;
    /* report what I learned (or what I pretend I learned) */
    const float urgency=0.15f*(float)p->day;
    float will=0.25f+0.3f*mp_tr(t,MP_T_CONFIDENCE)+0.25f*mp_tr(t,MP_T_COURAGE)-0.3f*mp_tr(t,MP_T_CAUTION)+urgency;
    if(honest_side&&night&&night<MP_NIGHTS){
        for(unsigned f=m->nfact;f-->0;){
            const MpFact *x=&m->fact[f];
            if(x->night!=night)continue;
            unsigned type=MP_S_TYPES;
            float notable=0;
            if(x->kind==MP_F_INVEST){type=MP_S_INVEST;notable=mp_p_evil_group(p,v->rules,x->value)>0.4f?0.6f:0.0f;}
            if(x->kind==MP_F_WATCH&&x->mask){type=MP_S_WATCH;notable=mp_night_died(p,x->subject,night)?0.8f:0.2f;}
            if(x->kind==MP_F_TRACK&&x->value!=MP_NONE){type=MP_S_TRACK;notable=mp_night_died(p,x->value,night)?0.8f:0.1f;}
            if(x->kind==MP_F_MENTAL){type=MP_S_MENTAL;notable=x->value?0.7f:0.0f;}
            if(x->kind==MP_F_MEDIUM){type=MP_S_MEDIUM;notable=0.3f;}
            if(x->kind==MP_F_SAVED){type=MP_S_SAVED;notable=0.3f;}
            if(x->kind==MP_F_JAIL_TALK&&x->value<SH_ROLES&&mp_sh_roles[x->value].faction!=MP_FAC_TOWN){
                type=MP_S_ACCUSE;notable=0.8f;}
            if(type==MP_S_TYPES||(m->reported[night]>>x->kind&1u))continue;
            if(will+notable<0.6f)continue;
            if(!m->claim_role&&type!=MP_S_ACCUSE){out->type=MP_S_CLAIM_ROLE;out->role=(uint8_t)m->role;return 1;}
            out->type=(uint8_t)type;out->night=(uint8_t)night;out->subject=x->subject;out->value=x->value;
            out->confidence=(uint8_t)(55+40*mp_tr(t,MP_T_CONFIDENCE));
            if(type==MP_S_WATCH){
                out->subject2=MP_NONE;
                for(unsigned b=0;b<p->n;b++)if(x->mask>>b&1u){out->subject2=(uint8_t)b;
                    if(mp_night_died(p,x->subject,night))break;}
                if(mp_sh_said_today(p,me,MP_S_WATCH,x->subject))continue;
            }
            if(type==MP_S_TRACK)out->subject2=x->value;
            if(type==MP_S_MEDIUM)out->subject2=x->value;
            return 1;
        }
    }
    /* a liar's report, kept consistent with the cover and the claimed visit */
    if(!honest_side&&night&&night<MP_NIGHTS&&mp_sh_roles[cover].info==1u&&cover!=SH_MAYOR&&cover!=SH_JAILOR&&
       cover!=SH_MEDIUM&&!(m->reported[night]&0x0Fu)&&mp_tr(t,MP_T_DECEPTION)*(v->difficulty?1.0f:0.6f)>0.3f&&will>0.35f){
        if(!m->claim_role){out->type=MP_S_CLAIM_ROLE;out->role=(uint8_t)cover;return 1;}
        unsigned victim=MP_NONE;
        for(unsigned i=0;i<p->n;i++)if(mp_night_died(p,i,night))victim=i;
        unsigned target=MP_NONE;float hot=-1;
        for(unsigned i=0;i<p->n;i++){
            if(!p->alive[i]||i==me||(m->team>>i&1u)||p->mayor==i)continue;
            const float h=mp_sh_heat(p,m,i)+mp_rng_unit(&scratch.rng)*0.8f;
            if(h>hot){hot=h;target=i;}
        }
        if(target!=MP_NONE){
            out->night=(uint8_t)night;out->subject=(uint8_t)target;
            out->confidence=(uint8_t)(50+45*mp_tr(t,MP_T_PERSUASION));
            const int frame=mp_rng_unit(&scratch.rng)<0.35f+0.5f*mp_tr(t,MP_T_RISK)||night>1u;
            if(cover==SH_INVESTIGATOR){out->type=MP_S_INVEST;out->value=frame?SH_G_BLADE:SH_G_HEARTH;}
            else if(cover==SH_MENTALIST){out->type=MP_S_MENTAL;out->value=(uint8_t)frame;}
            else if(cover==SH_TRACKER&&victim!=MP_NONE){out->type=MP_S_TRACK;out->subject2=(uint8_t)victim;}
            else if(cover==SH_WATCHMAN&&victim!=MP_NONE){out->type=MP_S_WATCH;out->subject=(uint8_t)victim;out->subject2=(uint8_t)target;}
            else{out->type=MP_S_INVEST;out->value=frame?SH_G_BLADE:SH_G_HEARTH;}
            return 1;
        }
    }
    /* challenge a contradiction I noticed */
    for(unsigned c=0;c<m->ncontra;c++){
        const MpContra *k=&m->contra[c];
        if(k->raised)continue;
        unsigned liar=mp_prob(m->evil[k->a])>mp_prob(m->evil[k->b])?k->a:k->b;
        if(liar==me||!p->alive[liar]||(m->team>>liar&1u))continue;
        if(mp_sh_said_today(p,me,MP_S_CONTRADICT,MP_NONE))break;          /* one challenge a day */
        if(mp_prob(m->evil[liar])<0.55f+0.15f*mp_tr(t,MP_T_CAUTION)-0.2f*mp_tr(t,MP_T_SUSPICION))continue;
        unsigned raised=0;                                               /* nobody piles on */
        for(unsigned i=0;i<p->nst;i++)raised+=p->st[i].day==p->day&&p->st[i].type==MP_S_CONTRADICT&&p->st[i].subject==liar;
        if(raised)continue;
        out->type=MP_S_CONTRADICT;out->subject=(uint8_t)liar;out->ref=liar==k->a?k->sa:k->sb;
        if(out->ref==MP_REF_NONE)out->ref=liar==k->a?k->sb:k->sa;
        return 1;
    }
    /* accuse */
    float top=0;unsigned suspect=mp_mind_top(m,p,&top);
    if(!honest_side){   /* hostile, witch, hunter: push the town toward a townsperson */
        suspect=MP_NONE;float hot=-1;
        for(unsigned i=0;i<p->n;i++){
            if(!p->alive[i]||i==me||(m->team>>i&1u))continue;
            const float h=mp_sh_heat(p,m,i)+0.6f*m->danger[i];
            if(h>hot){hot=h;suspect=i;}
        }
        top=hot>1.2f?3.0f:-3.0f;
    }
    if(m->role==SH_TRICKSTER){suspect=mp_rng_below(&scratch.rng,p->n);top=suspect<p->n&&p->alive[suspect]&&suspect!=me?3.0f:-3.0f;}
    const float thr=mp_logit(0.62f+0.2f*mp_tr(t,MP_T_CAUTION)-0.22f*mp_tr(t,MP_T_AGGRESSION));
    if(suspect<p->n&&top>thr&&!mp_sh_said_today(p,me,MP_S_ACCUSE,suspect)){
        out->type=MP_S_ACCUSE;out->subject=(uint8_t)suspect;
        out->confidence=(uint8_t)(35+55*mp_tr(t,MP_T_PERSUASION));
        return 1;
    }
    /* defend someone I trust (a hostile shields a teammate only when it is safe) */
    for(unsigned i=0;i<p->n;i++){
        if(!p->alive[i]||i==me||mp_sh_pressure(p,i)==0||mp_sh_said_today(p,me,MP_S_DEFEND,i))continue;
        int want;
        if(m->team>>i&1u)want=mp_tr(t,MP_T_LOYALTY)>0.6f&&mp_sh_heat(p,m,i)<2.5f*(1.0f+mp_tr(t,MP_T_RISK))&&
                              mp_tr(t,MP_T_INTELLIGENCE)<0.75f;
        else want=honest_side&&(m->trust[i]>1.2f||(m->known[i]&&!mp_sh_roles[m->known[i]-1u].evil))&&
                  mp_rng_unit(&scratch.rng)<0.3f+0.5f*mp_tr(t,MP_T_EMPATHY);
        if(want){out->type=MP_S_DEFEND;out->subject=(uint8_t)i;return 1;}
    }
    return 0;
}
static inline unsigned mp_sh_ai_nominate(const MpView *v){
    const MpMind *m=v->me;const MpPublic *p=v->pub;const MpTraits *t=v->traits;
    unsigned tally[MP_MAX]={0},lead=MP_NONE,lead_n=0;
    for(unsigned i=0;i<p->nev;i++){
        const MpEvent *e=&p->ev[i];
        if(e->kind==MP_E_NOMINATE&&e->day==p->day&&e->b<p->n&&++tally[e->b]>lead_n){lead_n=tally[e->b];lead=e->b;}
    }
    unsigned best=MP_NONE;float bs=-1e9f;
    for(unsigned i=0;i<p->n;i++){
        if(!p->alive[i]||i==m->self)continue;
        float sc;
        if(m->faction==MP_FAC_TOWN||m->role==SH_SURVIVOR)sc=m->evil[i];
        else if(m->team>>i&1u)sc=-10;
        else sc=mp_logit(mp_clampf(mp_sh_heat(p,m,i)/4.0f,0.05f,0.95f));
        if(i==lead)sc+=1.5f*mp_tr(t,MP_T_CONFORMITY)-0.5f*mp_tr(t,MP_T_INDEPENDENCE);
        if(sc>bs){bs=sc;best=i;}
    }
    const float thr=mp_logit(0.6f+0.25f*mp_tr(t,MP_T_CAUTION)-0.2f*mp_tr(t,MP_T_AGGRESSION));
    if(m->role==SH_TRICKSTER)return MP_NONE;
    return bs>thr?best:MP_NONE;
}
static inline unsigned mp_sh_ai_verdict(const MpView *v,unsigned defendant){
    const MpMind *m=v->me;const MpPublic *p=v->pub;const MpTraits *t=v->traits;
    if(defendant>=p->n)return MP_V_ABSTAIN;
    unsigned guilty=0,innocent=0;
    for(unsigned i=0;i<p->nev;i++){
        const MpEvent *e=&p->ev[i];
        if(e->kind==MP_E_VOTE&&e->day==p->day&&e->b==defendant){
            if(e->c==MP_V_GUILTY)guilty+=e->d;
            if(e->c==MP_V_INNOCENT)innocent+=e->d;
        }
    }
    const unsigned alive=mp_alive_count(p);
    if(m->faction==MP_FAC_HOSTILE||m->role==SH_WITCH||m->role==SH_HUNTER){
        if(m->team>>defendant&1u){
            /* a clever teammate joins a lost cause to keep its own name clean */
            if(guilty*2u>alive&&mp_tr(t,MP_T_INTELLIGENCE)>0.6f&&mp_tr(t,MP_T_LOYALTY)<0.8f)return MP_V_GUILTY;
            return MP_V_INNOCENT;
        }
        return MP_V_GUILTY;
    }
    if(m->role==SH_TRICKSTER){MpMind sc=*m;return mp_rng_below(&sc.rng,3u);}
    float pe=mp_prob(m->evil[defendant]);
    if(m->role==SH_SURVIVOR)pe=0.5f+0.3f*(guilty>innocent?1.0f:-1.0f)*mp_tr(t,MP_T_CONFORMITY);
    pe+=0.12f*mp_tr(t,MP_T_CONFORMITY)*(guilty>innocent?1.0f:guilty<innocent?-1.0f:0.0f);
    if(pe>0.5f+0.18f*mp_tr(t,MP_T_CAUTION)-0.12f*mp_tr(t,MP_T_AGGRESSION))return MP_V_GUILTY;
    if(pe<0.38f)return MP_V_INNOCENT;
    return MP_V_ABSTAIN;
}

/* ---- human input ---- */
static inline int mp_sh_need(MpShSession *s,unsigned who,unsigned kind,uint8_t *value){
    if(!s->seat[who].human)return 0;
    if(s->input_set>>who&1u){*value=s->input[who];s->input_set&=~(1u<<who);s->wait_kind=MP_ASK_NONE;return 0;}
    s->wait_seat=(uint8_t)who;s->wait_kind=(uint8_t)kind;
    return 1;
}
static inline void mp_sh_input(MpShSession *s,unsigned who,uint8_t value){
    if(who<s->n){s->input[who]=value;s->input_set|=1u<<who;}
}
/* The witch's second target (where the controlled action goes). */
static inline void mp_sh_input2(MpShSession *s,unsigned who,uint8_t value){if(who<s->n)s->input2[who]=value;}
/* A human statement for the current speaking turn (any content: a lie is allowed). */
static inline void mp_sh_input_stmt(MpShSession *s,unsigned who,const MpStmt *st){
    if(who<s->n){s->human_stmt[who]=*st;s->human_stmt_set|=1u<<who;}
}

/* ---- statements: commit and judge truth (truth side only) ---- */
static inline int mp_sh_stmt_false(const MpShSession *s,const MpStmt *st){
    const unsigned sp=st->speaker;
    const MpMind *m=&s->mind[sp];
    switch(st->type){
    case MP_S_CLAIM_ROLE:return st->role!=s->truth.role[sp];
    case MP_S_CONFESS:return st->role!=s->truth.role[sp];
    case MP_S_INVEST:case MP_S_WATCH:case MP_S_TRACK:case MP_S_MENTAL:case MP_S_MEDIUM:case MP_S_SAVED:{
        const unsigned kind=st->type==MP_S_INVEST?MP_F_INVEST:st->type==MP_S_WATCH?MP_F_WATCH:
            st->type==MP_S_TRACK?MP_F_TRACK:st->type==MP_S_MENTAL?MP_F_MENTAL:st->type==MP_S_MEDIUM?MP_F_MEDIUM:MP_F_SAVED;
        for(unsigned i=0;i<m->nfact;i++){
            const MpFact *f=&m->fact[i];
            if(st->type==MP_S_WATCH&&f->kind==MP_F_WITNESS&&f->night==st->night&&f->subject==st->subject&&
               f->value==st->subject2)return 0;                     /* seen by the way, not on watch */
            if(f->kind!=kind||f->night!=st->night)continue;
            if(st->type==MP_S_WATCH)return !(f->subject==st->subject&&(st->subject2==MP_NONE?f->mask==0:(f->mask>>st->subject2&1u)));
            if(st->type==MP_S_TRACK||st->type==MP_S_MEDIUM)return !(f->subject==st->subject&&f->value==st->subject2);
            if(st->type==MP_S_SAVED)return f->subject!=st->subject;
            return !(f->subject==st->subject&&f->value==st->value);
        }
        return 1;}
    case MP_S_ALIBI:{
        const MpFact *f=mp_mind_find(m,MP_F_VISITED,st->night);
        const uint8_t real=f&&f->subject!=MP_NONE?(uint8_t)(f->subject+2u):MP_NONE;
        return real!=st->subject2;}
    default:return 0;
    }
}
static inline void mp_sh_say(MpShSession *s,MpStmt *st){
    MpPublic *p=&s->pub;
    if(p->nst>=MP_STMTS||st->type==MP_S_SILENT)return;
    st->id=p->nst;st->day=p->day;st->evseq=p->nev;
    const int lie=mp_sh_stmt_false(s,st);
    s->truth.stmt_lie[p->nst]=(uint8_t)lie;
    p->st[p->nst++]=*st;
    MpMind *m=&s->mind[st->speaker];
    if(lie){m->lied=1;mp_sh_tlog(s,MP_TL_LIE,st->speaker,st->type);}
    if(st->type==MP_S_CLAIM_ROLE&&st->role==SH_MAYOR&&s->truth.role[st->speaker]==SH_MAYOR&&p->mayor==MP_NONE){
        p->mayor=st->speaker;mp_pub_event(p,MP_E_MAYOR,st->speaker,0,0,0);}   /* the game verifies a mayor */
    if(st->type==MP_S_CLAIM_ROLE){p->claim[st->speaker]=(uint8_t)(st->role+1u);m->claim_role=(uint8_t)(st->role+1u);
        if(!m->cover_role)m->cover_role=(uint8_t)(st->role+1u);}
    if(st->type==MP_S_ALIBI&&st->night<MP_NIGHTS)m->said_visit[st->night]=st->subject2==MP_NONE?1:st->subject2;
    if(st->night<MP_NIGHTS){
        const unsigned kind=st->type==MP_S_INVEST?MP_F_INVEST:st->type==MP_S_WATCH?MP_F_WATCH:st->type==MP_S_TRACK?MP_F_TRACK:
            st->type==MP_S_MENTAL?MP_F_MENTAL:st->type==MP_S_MEDIUM?MP_F_MEDIUM:st->type==MP_S_SAVED?MP_F_SAVED:32u;
        if(kind<32u){
            m->reported[st->night]|=(uint16_t)(1u<<kind);
            if(!m->said_visit[st->night]&&st->type!=MP_S_MEDIUM)   /* reporting a visit is claiming it */
                m->said_visit[st->night]=(uint8_t)(st->subject+2u);
        }
    }
}

/* ---- the night ---- */
static inline unsigned mp_sh_kill_order(const MpShSession *s){
    static const uint8_t order[]={SH_ASSASSIN,SH_NINJA,SH_MASTERMIND,SH_SILENCER,SH_FORGER,SH_SABOTEUR};
    for(unsigned k=0;k<sizeof(order);k++)for(unsigned i=0;i<s->n;i++)
        if(s->pub.alive[i]&&s->truth.role[i]==order[k])return i;
    return MP_NONE;
}
static inline void mp_sh_die(MpShSession *s,unsigned who,unsigned cause,int forged){
    if(who<s->n&&s->guests>>who&1u)return;     /* a guest leaves the game by a vote only */
    MpShTruth *t=&s->truth;
    for(unsigned i=0;i<t->npending;i++)if(t->pending_dead[i]==who)return;
    if(t->npending>=MP_MAX)return;
    t->pending_dead[t->npending]=(uint8_t)who;t->pending_cause[t->npending]=(uint8_t)cause;
    t->pending_forged[t->npending]=(uint8_t)forged;t->npending++;
}
/* Roles asked for a target of their own at night. */
static inline int mp_sh_acts(unsigned role){
    static const uint8_t acting[SH_ROLES]={0,1,1,1,1,1,0,0,0,1, 0,1,0,1,1,1, 0,1,1,1};
    return role<SH_ROLES&&acting[role];
}
/* Will this seat be asked anything tonight? */
static inline int mp_sh_night_errand(const MpShSession *s,unsigned who){
    if(mp_sh_acts(s->truth.role[who]))return 1;
    if(s->truth.team_target!=MP_NONE)return 0;
    unsigned chooser=MP_NONE;
    for(unsigned i=0;i<s->n;i++)if(s->pub.alive[i]&&s->truth.role[i]==SH_MASTERMIND)chooser=i;
    return (chooser==MP_NONE?mp_sh_kill_order(s):chooser)==who;
}
/* An AI killer came for a guest once and failed: it does not try again. */
static inline uint8_t mp_sh_other_target(MpShSession *s,unsigned who,uint8_t pick){
    if(pick>=s->n||!((s->guests&s->scared)>>pick&1u))return pick;
    unsigned best=MP_NONE,c=0;
    for(unsigned i=0;i<s->n;i++)
        if(s->pub.alive[i]&&i!=who&&!(s->guests>>i&1u)&&!(s->mind[who].team>>i&1u)&&mp_rng_below(&s->rng,++c)==0u)best=i;
    return (uint8_t)best;
}
static inline int mp_sh_night(MpShSession *s){
    MpPublic *p=&s->pub;MpShTruth *t=&s->truth;
    const uint8_t night=(uint8_t)(p->day+1u);
    /* the shadows agree on a target (their private channel) */
    if(t->team_target==MP_NONE){
        unsigned chooser=MP_NONE;
        for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_MASTERMIND)chooser=i;
        if(chooser==MP_NONE)chooser=mp_sh_kill_order(s);
        if(chooser!=MP_NONE){
            uint8_t pick=MP_NONE;
            MpView v=mp_sh_view(s,chooser);mp_mind_catch_up(&s->mind[chooser],&v);
            if(mp_sh_need(s,chooser,MP_ASK_TEAM_TARGET,&pick))return MP_STEP_WAIT;
            if(!s->seat[chooser].human)pick=mp_sh_other_target(s,chooser,(uint8_t)mp_sh_ai_team_target(&v));
            t->team_target=pick<s->n&&p->alive[pick]&&mp_sh_fac(s,pick)!=MP_FAC_HOSTILE?pick:0xFEu;
            for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&mp_sh_fac(s,i)==MP_FAC_HOSTILE)
                mp_mind_fact(&s->mind[i],MP_F_TEAM_TARGET,night,t->team_target,0,0);
        }else t->team_target=MP_NONE-1u;   /* no shadows left: decided */
    }
    for(unsigned i=0;i<s->n;i++){
        if(!p->alive[i])continue;
        if(t->act[i]!=MP_NONE||t->act2[i]==0xFEu)continue;
        MpView v=mp_sh_view(s,i);mp_mind_catch_up(&s->mind[i],&v);
        uint8_t a=MP_NONE,b=MP_NONE;
        if(s->seat[i].human){
            if(mp_sh_acts(t->role[i])){
                if(mp_sh_need(s,i,MP_ASK_NIGHT,&a))return MP_STEP_WAIT;
                if(t->role[i]==SH_WITCH)b=s->input2[i];
                if(t->role[i]==SH_FORGER)a=t->team_target;
            }
        }else{
            mp_sh_ai_night(&v,&a,&b);
            if(t->role[i]==SH_HUNTER)a=mp_sh_other_target(s,i,a);
        }
        t->act[i]=a<s->n?a:MP_NONE;t->act2[i]=b<s->n?b:0xFEu;   /* 0xFE: decided, no second target */
        if(t->act[i]==MP_NONE)t->act2[i]=0xFEu;
    }
    /* resolve */
    const unsigned killer=mp_sh_kill_order(s);
    uint8_t target[MP_MAX],blocked[MP_MAX]={0},healed[MP_MAX],guard[MP_MAX],vest[MP_MAX]={0},framed[MP_MAX]={0};
    uint8_t harmful[MP_MAX]={0};
    for(unsigned i=0;i<s->n;i++){target[i]=p->alive[i]?t->act[i]:MP_NONE;healed[i]=guard[i]=MP_NONE;}
    if(killer<s->n)target[killer]=t->team_target<s->n?t->team_target:MP_NONE;
    const unsigned jailed=t->jailed;
    if(jailed<s->n&&p->alive[jailed]){target[jailed]=MP_NONE;blocked[jailed]=1;mp_sh_tlog(s,MP_TL_JAIL,0,(uint8_t)jailed);}
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_WITCH&&!blocked[i]&&target[i]<s->n&&t->act2[i]<s->n){
        const unsigned x=target[i];
        if(target[x]!=MP_NONE&&target[x]!=x){target[x]=t->act2[i];mp_mind_fact(&s->mind[x],MP_F_CONTROLLED,night,MP_NONE,0,0);}
        mp_mind_fact(&s->mind[i],MP_F_LEARNED_ROLE,night,(uint8_t)x,t->role[x],0);
        mp_sh_tlog(s,MP_TL_CONTROL,(uint8_t)x,t->act2[i]);harmful[i]=1;
    }
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_SABOTEUR&&!blocked[i]&&target[i]<s->n){
        const unsigned x=target[i];
        if(t->role[x]!=SH_JAILOR){blocked[x]=1;mp_sh_tlog(s,MP_TL_BLOCK,(uint8_t)i,(uint8_t)x);}
        harmful[i]=1;
    }
    for(unsigned i=0;i<s->n;i++)if(blocked[i]&&i!=jailed&&target[i]!=MP_NONE){
        mp_mind_fact(&s->mind[i],MP_F_BLOCKED,night,MP_NONE,0,0);target[i]=MP_NONE;
    }
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_NINJA&&target[i]<s->n&&i!=killer){
        framed[target[i]]=1;harmful[i]=1;mp_sh_tlog(s,MP_TL_FRAME,(uint8_t)i,target[i]);
    }
    for(unsigned i=0;i<s->n;i++){
        if(!p->alive[i]||target[i]>=s->n)continue;
        if(t->role[i]==SH_SHAMAN){
            if(target[i]==i){if(s->mind[i].charges)s->mind[i].charges--;else continue;}
            healed[target[i]]=(uint8_t)i;
        }
        if(t->role[i]==SH_KNIGHT&&target[i]!=i)guard[target[i]]=(uint8_t)i;
        if(t->role[i]==SH_SURVIVOR&&target[i]==i&&s->mind[i].charges){s->mind[i].charges--;vest[i]=1;}
    }
    /* attacks: the shadows', the hunter's, the jailor's */
    unsigned attacks=0;uint8_t att_from[4],att_to[4],att_cause[4];
    if(killer<s->n&&target[killer]<s->n&&!blocked[killer]){att_from[attacks]=(uint8_t)killer;att_to[attacks]=target[killer];att_cause[attacks++]=MP_CAUSE_NIGHT;harmful[killer]=1;}
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_HUNTER&&target[i]<s->n&&attacks<3u){
        att_from[attacks]=(uint8_t)i;att_to[attacks]=target[i];att_cause[attacks++]=MP_CAUSE_HUNTER;harmful[i]=1;}
    uint8_t died[MP_MAX]={0};
    for(unsigned a=0;a<attacks;a++){
        const unsigned from=att_from[a],to=att_to[a];
        if(!p->alive[to]||to==from)continue;
        mp_sh_tlog(s,att_cause[a]==MP_CAUSE_HUNTER?MP_TL_HUNT:MP_TL_KILL,(uint8_t)from,(uint8_t)to);
        if(s->guests>>to&1u){
            s->scared|=1u<<to;mp_mind_fact(&s->mind[to],MP_F_ATTACKED,night,MP_NONE,0,0);continue;
        }
        if(to==jailed){mp_mind_fact(&s->mind[to],MP_F_ATTACKED,night,MP_NONE,0,0);continue;}
        if(guard[to]!=MP_NONE&&p->alive[guard[to]]){
            const unsigned k=guard[to];
            died[from]=!(s->guests>>from&1u);mp_sh_die(s,from,MP_CAUSE_GUARD,0);
            died[k]=!(s->guests>>k&1u);mp_sh_die(s,k,MP_CAUSE_NIGHT,0);
            mp_mind_fact(&s->mind[k],MP_F_GUARD_FOUGHT,night,(uint8_t)to,0,0);
            mp_mind_fact(&s->mind[to],MP_F_ATTACKED,night,MP_NONE,0,0);
            mp_sh_tlog(s,MP_TL_GUARD,(uint8_t)k,(uint8_t)from);
            continue;
        }
        if(healed[to]!=MP_NONE||vest[to]){
            mp_mind_fact(&s->mind[to],MP_F_ATTACKED,night,MP_NONE,0,0);
            if(healed[to]!=MP_NONE){mp_mind_fact(&s->mind[healed[to]],MP_F_SAVED,night,(uint8_t)to,0,0);
                mp_sh_tlog(s,MP_TL_SAVED,healed[to],(uint8_t)to);}
            else mp_sh_tlog(s,MP_TL_VEST,(uint8_t)to,0);
            continue;
        }
        died[to]=1;
    }
    if(jailed<s->n&&t->execute&&p->alive[jailed]&&!(s->guests>>jailed&1u)){
        died[jailed]=1;mp_sh_tlog(s,MP_TL_EXECUTE,0,(uint8_t)jailed);
        if(mp_sh_fac(s,jailed)==MP_FAC_TOWN)t->exec_left=0;
    }
    for(unsigned i=0;i<s->n;i++)if(died[i]&&p->alive[i]){
        int forged=0;
        for(unsigned f=0;f<s->n;f++)if(p->alive[f]&&!died[f]&&t->role[f]==SH_FORGER&&!blocked[f]&&target[f]==i){forged=1;
            harmful[f]=1;mp_sh_tlog(s,MP_TL_FORGE,(uint8_t)f,(uint8_t)i);}
        unsigned cause=MP_CAUSE_NIGHT;
        for(unsigned a=0;a<attacks;a++)if(att_to[a]==i)cause=att_cause[a];
        if(i==jailed&&t->execute)cause=MP_CAUSE_EXECUTED;
        mp_sh_die(s,i,cause,forged);
    }
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_SILENCER&&!blocked[i]&&target[i]<s->n){
        t->silence_next=target[i];harmful[i]=1;mp_sh_tlog(s,MP_TL_SILENCE,(uint8_t)i,target[i]);}
    /* what everyone saw */
    for(unsigned i=0;i<s->n;i++)t->went[i]=p->alive[i]&&target[i]<s->n&&target[i]!=i&&t->role[i]!=SH_NINJA?target[i]:MP_NONE;
    t->went_night=night;
    for(unsigned i=0;i<s->n;i++){
        if(!p->alive[i])continue;
        const uint8_t to=target[i];
        mp_mind_fact(&s->mind[i],MP_F_VISITED,night,to<s->n&&to!=i?to:MP_NONE,harmful[i],0);
    }
    for(unsigned i=0;i<s->n;i++){
        if(!p->alive[i]||target[i]>=s->n)continue;
        const unsigned x=target[i];MpMind *m=&s->mind[i];const MpTraits *tr=&s->seat[i].traits;
        switch(t->role[i]){
        case SH_INVESTIGATOR:{
            const unsigned g=framed[x]?SH_G_BLADE:mp_sh_roles[t->role[x]].group;
            mp_mind_fact(m,MP_F_INVEST,night,(uint8_t)x,(uint8_t)g,0);break;}
        case SH_WATCHMAN:{
            uint32_t seen=0;
            for(unsigned j=0;j<s->n;j++)if(j!=i&&j!=x&&p->alive[j]&&target[j]==x&&t->role[j]!=SH_NINJA&&
                                          mp_rng_unit(&s->rng)<0.65f+0.35f*mp_tr(tr,MP_T_OBSERVATION))seen|=1u<<j;
            mp_mind_fact(m,MP_F_WATCH,night,(uint8_t)x,0,seen);break;}
        case SH_TRACKER:{
            const uint8_t went=t->role[x]==SH_NINJA||target[x]==x?MP_NONE:target[x];
            mp_mind_fact(m,MP_F_TRACK,night,(uint8_t)x,went,0);break;}
        case SH_MENTALIST:mp_mind_fact(m,MP_F_MENTAL,night,(uint8_t)x,(uint8_t)(harmful[x]||framed[x]),0);break;
        default:break;
        }
    }
    for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_MEDIUM){
        unsigned deadc=0,pick=MP_NONE;
        for(unsigned d=0;d<s->n;d++)if(!p->alive[d]&&mp_rng_below(&s->rng,++deadc)==0)pick=d;
        if(pick!=MP_NONE){
            float sc;const unsigned sus=mp_mind_top(&s->mind[pick],p,&sc);
            mp_mind_fact(&s->mind[i],MP_F_MEDIUM,night,(uint8_t)pick,(uint8_t)sus,0);
        }
    }
    if(jailed<s->n&&p->alive[jailed]){
        unsigned jailor=MP_NONE;for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_JAILOR)jailor=i;
        if(jailor!=MP_NONE){
            MpView v=mp_sh_view(s,jailed);
            const unsigned told=s->mind[jailed].claim_role?s->mind[jailed].claim_role-1u:mp_sh_ai_cover(&v);
            mp_mind_fact(&s->mind[jailor],MP_F_JAIL_TALK,night,(uint8_t)jailed,(uint8_t)told,0);
        }
    }
    for(unsigned i=0;i<s->n;i++){t->act[i]=MP_NONE;t->act2[i]=0;}
    t->team_target=MP_NONE;t->jailed=MP_NONE;t->execute=0;
    return MP_STEP_OK;
}

/* ---- victory ---- */
static inline int mp_sh_check_end(MpShSession *s){
    const MpPublic *p=&s->pub;
    unsigned town=0,hostile=0,hunter=0,other=0;
    for(unsigned i=0;i<s->n;i++){
        if(!p->alive[i])continue;
        const unsigned r=s->truth.role[i];
        if(mp_sh_roles[r].faction==MP_FAC_TOWN)town++;
        else if(mp_sh_roles[r].faction==MP_FAC_HOSTILE)hostile++;
        else if(r==SH_HUNTER)hunter++;
        else other++;
    }
    unsigned winner=MP_NONE;
    if(!hostile&&!hunter)winner=MP_FAC_TOWN;
    else if(hostile&&!hunter&&(town==0||hostile*2u>=town+hostile+other))winner=MP_FAC_HOSTILE;
    else if(hunter&&!hostile&&town+other<=1u)winner=MP_FAC_NEUTRAL;
    else if(!town&&!hostile&&!hunter)winner=MP_FAC_TOWN;
    else if(p->day>=s->max_days)winner=MP_FACTIONS;
    if(winner==MP_NONE)return 0;
    s->winner=(uint8_t)winner;s->done=1;
    for(unsigned i=0;i<s->n;i++){
        const unsigned r=s->truth.role[i];const unsigned f=mp_sh_roles[r].faction;
        int won=(winner<MP_FAC_NEUTRAL&&f==winner)||(winner==MP_FAC_NEUTRAL&&r==SH_HUNTER);
        if(r==SH_SURVIVOR&&p->alive[i]&&winner!=MP_FACTIONS)won=1;
        if(r==SH_WITCH&&p->alive[i]&&winner!=MP_FAC_TOWN)won=1;
        if(r==SH_TRICKSTER&&s->truth.lynched[i])won=1;
        if(won)s->winners|=1u<<i;
    }
    mp_pub_event(&s->pub,MP_E_END,(uint8_t)winner,0,0,0);
    s->pub.phase=MP_PH_END;
    return 1;
}
static inline void mp_sh_reveal_deaths(MpShSession *s){
    MpPublic *p=&s->pub;MpShTruth *t=&s->truth;
    for(unsigned k=0;k<t->npending;k++){
        const unsigned who=t->pending_dead[k];
        if(!p->alive[who])continue;
        p->alive[who]=0;
        unsigned shown=t->role[who];
        if(t->pending_forged[k]){
            static const uint8_t fakes[]={SH_VILLAGER,SH_SURVIVOR,SH_TRICKSTER,SH_VILLAGER};
            shown=fakes[mp_rng_below(&s->rng,4u)];
            if(shown==t->role[who])shown=SH_VILLAGER==t->role[who]?SH_SURVIVOR:SH_VILLAGER;
        }
        p->revealed[who]=(uint8_t)(shown+1u);
        mp_pub_event(p,MP_E_DEATH,(uint8_t)who,(uint8_t)(shown+1u),t->pending_cause[k],0);
    }
    t->npending=0;
}

/* One speaking turn: a human's prepared statement or the AI's choice. */
static inline int mp_sh_turn(MpShSession *s,unsigned who){
    MpPublic *p=&s->pub;
    MpView v=mp_sh_view(s,who);mp_mind_catch_up(&s->mind[who],&v);
    MpStmt st;int spoke;
    if(s->seat[who].human){
        if(!(s->human_stmt_set>>who&1u)){
            s->wait_seat=(uint8_t)who;s->wait_kind=p->phase==MP_PH_DEFENCE?MP_ASK_DEFENCE:MP_ASK_SPEAK;
            return MP_STEP_WAIT;
        }
        st=s->human_stmt[who];st.speaker=(uint8_t)who;st.phase=p->phase;s->human_stmt_set&=~(1u<<who);
        spoke=st.type!=MP_S_SILENT;s->wait_kind=MP_ASK_NONE;
    }else{
        spoke=mp_sh_ai_speak(&v,&st,p->phase);
        if(s->truth.role[who]==SH_MAYOR&&p->mayor==MP_NONE&&mp_sh_ai_mayor(&v)){   /* the reveal takes the turn */
            st=mp_stmt((uint8_t)who,MP_S_CLAIM_ROLE);st.role=SH_MAYOR;spoke=1;
        }
    }
    if(spoke){
        if(st.type==MP_S_CONTRADICT)for(unsigned c=0;c<s->mind[who].ncontra;c++){
            MpContra *k=&s->mind[who].contra[c];if(k->a==st.subject||k->b==st.subject)k->raised=1;}
        mp_sh_say(s,&st);
    }
    return MP_STEP_OK;
}
/* The meeting ends now: no more speeches, the nominations are next. */
static inline int mp_sh_end_talk(MpShSession *s){
    if(s->done||s->pub.phase!=MP_PH_DISCUSS)return 0;
    s->pub.round=3u;s->cursor=0;s->wait_kind=MP_ASK_NONE;s->wait_seat=MP_NONE;s->human_stmt_set=0;
    return 1;
}
/* ---- one phase ---- */
static inline unsigned mp_sh_majority(const MpPublic *p){return mp_alive_count(p)/2u+1u;}
static inline int mp_sh_step(MpShSession *s){
    MpPublic *p=&s->pub;MpShTruth *t=&s->truth;
    if(s->done)return MP_STEP_END;
    s->wait_seat=MP_NONE;
    switch(p->phase){
    case MP_PH_NIGHT:{
        if(s->cursor==0){mp_pub_event(p,MP_E_NIGHT,(uint8_t)(p->day+1u),0,0,0);s->cursor=1;
            for(unsigned i=0;i<s->n;i++){t->act[i]=MP_NONE;t->act2[i]=0;}t->team_target=MP_NONE;
            return MP_STEP_OK;}                       /* night has fallen; what happens in it comes next */
        if(mp_sh_night(s)==MP_STEP_WAIT)return MP_STEP_WAIT;
        s->cursor=0;p->phase=MP_PH_MORNING;return MP_STEP_OK;}
    case MP_PH_MORNING:
        p->day++;mp_pub_event(p,MP_E_DAY,p->day,0,0,0);
        mp_sh_reveal_deaths(s);
        for(unsigned i=0;i<s->n;i++)s->tried[i]=0;
        if(t->silence_next<s->n&&p->alive[t->silence_next]){
            p->silenced[t->silence_next]=p->day;mp_pub_event(p,MP_E_SILENCED,t->silence_next,0,0,0);}
        t->silence_next=MP_NONE;s->trials=0;
        if(mp_sh_check_end(s))return MP_STEP_END;
        for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&!s->mind[i].cover_role){
            MpView v=mp_sh_view(s,i);s->mind[i].cover_role=(uint8_t)(mp_sh_ai_cover(&v)+1u);}
        p->phase=MP_PH_DISCUSS;p->round=0;s->cursor=0;return MP_STEP_OK;
    case MP_PH_DISCUSS:
        while(p->round<3u){
            while(s->cursor<s->n){
                const unsigned who=(s->cursor+p->day+p->round)%s->n;
                if(p->alive[who]&&p->silenced[who]!=p->day&&mp_sh_turn(s,who)==MP_STEP_WAIT)return MP_STEP_WAIT;
                s->cursor++;
            }
            p->round++;s->cursor=0;
        }
        p->round=0;p->phase=MP_PH_NOMINATE;
        return MP_STEP_OK;
    case MP_PH_DEFENCE:{
        const unsigned d=s->defendant;
        while(p->round==0&&s->cursor<2u){      /* the accused speaks twice */
            if(d<s->n&&p->alive[d]&&p->silenced[d]!=p->day&&mp_sh_turn(s,d)==MP_STEP_WAIT)return MP_STEP_WAIT;
            s->cursor++;
        }
        if(p->round==0){p->round=1;s->cursor=0;}
        while(s->cursor<s->n){                 /* then one answer each */
            const unsigned who=(s->cursor+p->day)%s->n;
            if(who!=d&&p->alive[who]&&p->silenced[who]!=p->day&&mp_sh_turn(s,who)==MP_STEP_WAIT)return MP_STEP_WAIT;
            s->cursor++;
        }
        p->round=0;s->cursor=0;p->phase=MP_PH_JUDGE;
        return MP_STEP_OK;}
    case MP_PH_NOMINATE:{
        while(s->cursor<s->n){
            const unsigned who=(s->cursor+p->day)%s->n;
            if(!p->alive[who]){s->cursor++;continue;}
            MpView v=mp_sh_view(s,who);mp_mind_catch_up(&s->mind[who],&v);
            uint8_t pick=MP_NONE;
            if(mp_sh_need(s,who,MP_ASK_NOMINATE,&pick))return MP_STEP_WAIT;
            if(!s->seat[who].human)pick=(uint8_t)mp_sh_ai_nominate(&v);
            if(pick<s->n&&(!p->alive[pick]||s->tried[pick]||pick==who))pick=MP_NONE;
            mp_pub_event(p,MP_E_NOMINATE,(uint8_t)who,pick,0,0);
            s->cursor++;
        }
        s->cursor=0;
        unsigned tally[MP_MAX]={0},best=MP_NONE,bn=0;
        for(unsigned i=0;i<p->nev;i++){
            const MpEvent *e=&p->ev[i];
            if(e->kind!=MP_E_NOMINATE||e->day!=p->day||e->b>=s->n)continue;
            int stale=0;   /* only this nomination round counts */
            for(unsigned j=i+1;j<p->nev;j++)if(p->ev[j].kind==MP_E_VERDICT&&p->ev[j].day==p->day)stale=1;
            if(stale)continue;
            tally[e->b]+=e->a==p->mayor?3u:1u;
            if(tally[e->b]>bn){bn=tally[e->b];best=e->b;}
        }
        if(best!=MP_NONE&&bn>=mp_sh_majority(p)){
            s->defendant=(uint8_t)best;s->tried[best]=1;mp_pub_event(p,MP_E_TRIAL,(uint8_t)best,0,0,0);
            p->phase=MP_PH_DEFENCE;p->round=0;
        }else p->phase=MP_PH_DUSK;
        return MP_STEP_OK;}
    case MP_PH_JUDGE:{
        const unsigned d=s->defendant;
        while(s->cursor<s->n){
            const unsigned who=(s->cursor+p->day)%s->n;
            if(!p->alive[who]||who==d){s->cursor++;continue;}
            MpView v=mp_sh_view(s,who);mp_mind_catch_up(&s->mind[who],&v);
            uint8_t vote=MP_V_ABSTAIN;
            if(mp_sh_need(s,who,MP_ASK_VERDICT,&vote))return MP_STEP_WAIT;
            if(!s->seat[who].human)vote=(uint8_t)mp_sh_ai_verdict(&v,d);
            if(vote>MP_V_INNOCENT)vote=MP_V_ABSTAIN;
            mp_pub_event(p,MP_E_VOTE,(uint8_t)who,(uint8_t)d,vote,(uint8_t)(who==p->mayor?3u:1u));
            s->cursor++;
        }
        s->cursor=0;
        unsigned g=0,in=0;
        for(unsigned i=0;i<p->nev;i++){const MpEvent *e=&p->ev[i];
            if(e->kind==MP_E_VOTE&&e->day==p->day&&e->b==d){if(e->c==MP_V_GUILTY)g+=e->d;if(e->c==MP_V_INNOCENT)in+=e->d;}}
        int guilty=g>in;
        for(unsigned i=0;i<p->nev;i++)if(p->ev[i].kind==MP_E_VERDICT&&p->ev[i].day==p->day&&p->ev[i].a==d)guilty=-1;
        if(guilty>=0)mp_pub_event(p,MP_E_VERDICT,(uint8_t)d,(uint8_t)g,(uint8_t)in,(uint8_t)guilty);
        if(guilty>0){
            if(t->role[d]==SH_TRICKSTER){t->lynched[d]=1;mp_pub_event(p,MP_E_NEUTRAL_WIN,(uint8_t)d,0,0,0);}
            p->alive[d]=0;p->revealed[d]=(uint8_t)(t->role[d]+1u);
            mp_pub_event(p,MP_E_DEATH,(uint8_t)d,(uint8_t)(t->role[d]+1u),MP_CAUSE_LYNCH,0);
            if(mp_sh_check_end(s))return MP_STEP_END;
            p->phase=MP_PH_DUSK;
        }else{
            s->trials++;
            p->phase=s->trials<2u?MP_PH_NOMINATE:MP_PH_DUSK;
        }
        s->defendant=MP_NONE;
        return MP_STEP_OK;}
    case MP_PH_DUSK:{
        if(p->day>=s->max_days&&mp_sh_check_end(s))return MP_STEP_END;
        unsigned jailor=MP_NONE;
        for(unsigned i=0;i<s->n;i++)if(p->alive[i]&&t->role[i]==SH_JAILOR)jailor=i;
        if(jailor!=MP_NONE){
            MpView v=mp_sh_view(s,jailor);mp_mind_catch_up(&s->mind[jailor],&v);
            uint8_t pick=MP_NONE,ex=0;
            if(t->jailed==MP_NONE){
                if(mp_sh_need(s,jailor,MP_ASK_JAIL,&pick))return MP_STEP_WAIT;
                if(!s->seat[jailor].human)pick=(uint8_t)mp_sh_ai_jail(&v);
                t->jailed=pick<s->n&&p->alive[pick]&&pick!=jailor?pick:0xFEu;
            }
            if(t->jailed<s->n&&t->exec_left){
                if(mp_sh_need(s,jailor,MP_ASK_EXECUTE,&ex))return MP_STEP_WAIT;
                if(!s->seat[jailor].human)ex=(uint8_t)mp_sh_ai_execute(&v,t->jailed);
                t->execute=ex?1u:0u;
            }
        }
        if(t->jailed==0xFEu)t->jailed=MP_NONE;
        p->phase=MP_PH_NIGHT;s->cursor=0;
        return MP_STEP_OK;}
    default:return MP_STEP_END;
    }
}
/* Run until a human is asked or the game ends. */
static inline int mp_sh_run(MpShSession *s,unsigned max_steps){
    int r=MP_STEP_OK;
    for(unsigned i=0;i<max_steps&&r==MP_STEP_OK;i++)r=mp_sh_step(s);
    return r;
}

/* ---- save / resume (25): the session is plain data ---- */
static inline uint32_t mp_sh_checksum(const uint8_t *b,size_t n){
    uint32_t h=2166136261u;for(size_t i=0;i<n;i++){h^=b[i];h*=16777619u;}return h;
}
static inline size_t mp_sh_save(const MpShSession *s,uint8_t *buf,size_t cap){
    const size_t need=sizeof(*s)+4u;
    if(cap<need)return 0;
    memcpy(buf,s,sizeof(*s));
    const uint32_t c=mp_sh_checksum(buf,sizeof(*s));memcpy(buf+sizeof(*s),&c,4);
    return need;
}
static inline int mp_sh_load(MpShSession *s,const uint8_t *buf,size_t len){
    if(len!=sizeof(*s)+4u)return 0;
    uint32_t c;memcpy(&c,buf+sizeof(*s),4);
    if(c!=mp_sh_checksum(buf,sizeof(*s)))return 0;
    const MpShSession *in=(const MpShSession*)(const void*)buf;
    if(in->magic!=MP_SH_MAGIC||in->version!=MP_SH_VERSION||in->size!=sizeof(*s))return 0;
    memcpy(s,buf,sizeof(*s));
    return 1;
}

/* ---- statistics of a finished game (28) ---- */
static inline void mp_sh_tally(const MpShSession *s,MpShStats *st){
    st->games++;st->days+=s->pub.day;
    st->wins[s->winner<=MP_FACTIONS?s->winner:MP_FACTIONS]++;
    for(unsigned i=0;i<s->pub.nev;i++){
        const MpEvent *e=&s->pub.ev[i];
        if(e->kind==MP_E_DEATH&&e->c==MP_CAUSE_LYNCH){st->lynches++;st->lynch_hits+=mp_sh_roles[s->truth.role[e->a]].evil;}
    }
    for(unsigned i=0;i<s->pub.nst;i++)st->lies+=s->truth.stmt_lie[i];
    for(unsigned i=0;i<s->truth.ntlog;i++)st->saves+=s->truth.tlog[i].kind==MP_TL_SAVED||s->truth.tlog[i].kind==MP_TL_GUARD;
    for(unsigned i=0;i<s->n;i++)for(unsigned f=0;f<s->mind[i].nfact;f++){
        const MpFact *x=&s->mind[i].fact[f];
        if(x->kind!=MP_F_INVEST)continue;
        st->invest++;st->invest_hits+=x->value==mp_sh_roles[s->truth.role[x->subject]].group;
    }
}
#endif
