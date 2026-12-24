#ifndef FLXTR_SOM_MANAPLAY_H
#define FLXTR_SOM_MANAPLAY_H
/* ManaPlay: social deduction games inside Secret of Mana Ultimate
 * (player's spec 2026-12-12, docs/SOM-MANAPLAY.md). This file is the shared
 * layer every ManaPlay ruleset builds on (MP-A):
 *
 *   - seats: who takes part (human, companion P1-P3, villager), a name and a
 *     personality of 16 traits that the AI's decisions actually read;
 *   - the RULESET: a role table (faction, investigation group, whether the
 *     role threatens the town) and the public role list of a session;
 *   - three separate kinds of knowledge (spec section 5):
 *       MpTruth   (in the ruleset's session) what really is and happened,
 *       MpPublic  what everybody saw and heard: deaths, role reveals,
 *                 structured statements, votes,
 *       MpMind    one participant's own facts, beliefs and claims;
 *     an AI decision is a function of (MpPublic, its own MpMind, its own
 *     traits) and nothing else: MpView carries exactly those;
 *   - structured statements (MpStmt) are the authoritative dialogue; a lie is
 *     a statement whose content differs from the truth, recorded as a claim;
 *     whether it was a lie lives only in the ruleset's truth;
 *   - beliefs: per subject, log-odds that the subject threatens the town,
 *     a credibility (trust) and how much the subject endangers this mind,
 *     updated event by event (no per-frame work), with contradiction
 *     detection gated by the mind's intelligence and memory;
 *   - a deterministic RNG (splitmix64) per session and per mind.
 *
 * Pure C99, no allocation, no I/O: every structure is plain data, so a
 * session saves and resumes as bytes (versioned in the ruleset file). */
#include <stdint.h>
#include <string.h>
#include <math.h>

#define MP_MAX 20u            /* participants in one session */
#define MP_NAME 16u
#define MP_ROLES_MAX 32u
#define MP_FACTS 96u          /* private facts one mind remembers */
#define MP_STMTS 900u         /* public statements in one session */
#define MP_EVENTS 900u
#define MP_CONTRA 24u         /* contradictions one mind can hold open */
#define MP_NIGHTS 32u
#define MP_NONE 0xFFu

/* ---- deterministic random numbers ---- */
typedef struct {uint64_t s;} MpRng;
static inline uint32_t mp_rng_u32(MpRng *r){
    uint64_t z=(r->s+=0x9E3779B97F4A7C15ull);
    z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;
    return (uint32_t)((z^(z>>31))>>32);
}
static inline unsigned mp_rng_below(MpRng *r,unsigned n){return n?mp_rng_u32(r)%n:0u;}
static inline float mp_rng_unit(MpRng *r){return (float)(mp_rng_u32(r)>>8)/16777216.0f;}

/* ---- personality (spec 7): 0..100 each; decisions read them ---- */
enum {
    MP_T_HONESTY,MP_T_INTELLIGENCE,MP_T_OBSERVATION,MP_T_CONFIDENCE,MP_T_PERSUASION,
    MP_T_SUSPICION,MP_T_LOYALTY,MP_T_COURAGE,MP_T_CAUTION,MP_T_AGGRESSION,MP_T_EMPATHY,
    MP_T_RISK,MP_T_DECEPTION,MP_T_MEMORY,MP_T_INDEPENDENCE,MP_T_CONFORMITY,MP_TRAITS
};
typedef struct {uint8_t v[MP_TRAITS];} MpTraits;
static inline float mp_tr(const MpTraits *t,unsigned k){return t&&k<MP_TRAITS?(float)t->v[k]/100.0f:0.5f;}
static const char *const mp_trait_names[MP_TRAITS]={
    "honesty","intelligence","observation","confidence","persuasion","suspicion","loyalty",
    "courage","caution","aggression","empathy","risk","deception","memory","independence","conformity"};
/* A procedural personality: every trait around a centre with spread. */
static inline void mp_traits_roll(MpTraits *t,MpRng *r,unsigned centre,unsigned spread){
    for(unsigned k=0;k<MP_TRAITS;k++){
        int v=(int)centre+(int)mp_rng_below(r,2u*spread+1u)-(int)spread;
        t->v[k]=(uint8_t)(v<5?5:v>95?95:v);
    }
}

/* ---- seats ---- */
enum {MP_SEAT_VILLAGER,MP_SEAT_COMPANION,MP_SEAT_RECURRING,MP_SEAT_GUEST};
typedef struct {
    char name[MP_NAME];
    uint8_t human;        /* 1: a person decides for this seat */
    uint8_t kind;         /* MP_SEAT_* */
    uint8_t pad;          /* companion: 1..3 = P1..P3 */
    uint8_t cls;          /* class identity, flavour only: never a role hint */
    uint16_t npc_id;      /* recurring NPC id for persistent history, 0 none */
    MpTraits traits;
} MpSeat;

/* ---- rulesets ---- */
enum {MP_FAC_TOWN,MP_FAC_HOSTILE,MP_FAC_NEUTRAL,MP_FACTIONS};
typedef struct {
    const char *name;
    uint8_t faction;
    uint8_t group;        /* what an investigation of it shows */
    uint8_t evil;         /* 1: a threat the town must remove (hostile, lone killers) */
    uint8_t unique;       /* at most one in a session */
    uint8_t info;         /* 1: an information role others want to protect or kill */
    const char *blurb;
} MpRoleInfo;
typedef struct {
    const MpRoleInfo *roles;unsigned nroles;
    const char *const *group_names;unsigned ngroups;
} MpRuleset;

/* ---- public record ---- */
enum {   /* statement types (spec 10) */
    MP_S_CLAIM_ROLE,     /* role */
    MP_S_INVEST,         /* subject, value = group, night */
    MP_S_WATCH,          /* subject watched, subject2 = a visitor (MP_NONE: nobody), night */
    MP_S_TRACK,          /* subject followed, subject2 = where it went (MP_NONE: nowhere), night */
    MP_S_MENTAL,         /* subject, value 1 = harmful intent, night */
    MP_S_ALIBI,          /* subject2 = whom I visited (MP_NONE: stayed home), night */
    MP_S_ACCUSE,         /* subject, confidence */
    MP_S_DEFEND,         /* subject */
    MP_S_CONTRADICT,     /* subject = the one challenged, ref = their statement */
    MP_S_VOTE_REC,       /* subject */
    MP_S_QUESTION,       /* subject: where were you last night? */
    MP_S_ASK_CLAIM,      /* subject: what is your role? */
    MP_S_AGREE,          /* ref */
    MP_S_DISAGREE,       /* ref */
    MP_S_DENY,           /* (to an accusation) */
    MP_S_CONFESS,        /* role */
    MP_S_SILENT,
    MP_S_SAVED,          /* subject protected and attacked, night */
    MP_S_MEDIUM,         /* subject = the dead, subject2 = whom the dead suspected */
    MP_S_ASK_PROTECT,
    MP_S_REVISE,         /* ref = my earlier statement, explained away */
    /* Expansion of Intrigue (som_intrigue.h): places, trades and politics.
     * `night` is the hour spoken of, `subject2` a place. */
    MP_S_PLACE,          /* subject2: where I was at that hour */
    MP_S_SAW,            /* subject at subject2, value 1 = carrying something, 2 = meddling there */
    MP_S_CLUE,           /* value = which piece of evidence, subject2 = where it lay */
    MP_S_MOTIVE,         /* subject, value = why */
    MP_S_SITE,           /* subject2, value = worth (0 empty) */
    MP_S_ASK_SAW,        /* subject: whom did you see? */
    MP_S_ASK_PLACE,      /* subject: where were you at that hour? */
    MP_S_ASK_SITE,       /* subject: what do you know of these places? */
    MP_S_JOIN,           /* subject: shall we work together? */
    MP_S_PART,           /* subject: our ways part here */
    MP_S_YES,
    MP_S_NO,
    MP_S_OFFER,          /* subject, value = gold */
    MP_S_PLEDGE,         /* subject = whom (or 0x40 + law), value 1 for, 0 against */
    MP_S_ASK_PLEDGE,     /* the same, asked for */
    MP_S_BROKEN,         /* subject broke its word */
    MP_S_THREAT,         /* subject: do it, or the council hears of it */
    MP_S_FOUND,          /* subject2: something is wrong here */
    MP_S_GREET,
    MP_S_THANK,
    MP_S_TYPES
};
static const char *const mp_stmt_names[MP_S_TYPES]={
    "claim","invest","watch","track","mental","alibi","accuse","defend","contradict","vote-rec",
    "question","ask-claim","agree","disagree","deny","confess","silent","saved","medium",
    "ask-protect","revise","place","saw","clue","motive","site","ask-saw","ask-place","ask-site","join","part",
    "yes","no","offer","pledge","ask-pledge","broken","threat","found","greet","thank"};
typedef struct {
    uint16_t id,ref;          /* ref: a statement this one answers (0xFFFF none) */
    uint8_t speaker,type,subject,subject2;
    uint8_t role;             /* claimed role, MP_NONE none */
    uint8_t value;            /* group / harmful flag */
    uint8_t night,day;
    uint8_t confidence;       /* 0..100: how firmly it is said */
    uint8_t phase;
    uint16_t evseq;           /* public events that existed when it was said (ordering) */
} MpStmt;
#define MP_REF_NONE 0xFFFFu

enum {   /* public events */
    MP_E_NIGHT,          /* a = night number */
    MP_E_DAY,            /* a = day number */
    MP_E_DEATH,          /* a = who, b = revealed role, c = cause (MP_CAUSE_*) */
    MP_E_SILENCED,       /* a */
    MP_E_MAYOR,          /* a revealed as the mayor (the game verifies it) */
    MP_E_NOMINATE,       /* a voter, b nominee (MP_NONE: no one) */
    MP_E_TRIAL,          /* a on trial */
    MP_E_VOTE,           /* a voter, b defendant, c = MP_V_* , d = weight */
    MP_E_VERDICT,        /* a defendant, b guilty votes, c innocent votes, d 1 = guilty */
    MP_E_NEUTRAL_WIN,    /* a won (trickster's lynch) */
    MP_E_JAILED,         /* a jailed tonight (public in this ruleset: the cell is in the square) */
    MP_E_END             /* a = winning faction (MP_FACTIONS: draw) */
};
enum {MP_CAUSE_NIGHT,MP_CAUSE_HUNTER,MP_CAUSE_LYNCH,MP_CAUSE_EXECUTED,MP_CAUSE_GUARD};
enum {MP_V_ABSTAIN,MP_V_GUILTY,MP_V_INNOCENT};
typedef struct {uint8_t kind,day,a,b,c,d;} MpEvent;

enum {MP_PH_LOBBY,MP_PH_NIGHT,MP_PH_MORNING,MP_PH_DISCUSS,MP_PH_NOMINATE,MP_PH_DEFENCE,
      MP_PH_JUDGE,MP_PH_DUSK,MP_PH_END};
typedef struct {
    uint8_t n,day,phase,round;
    uint8_t alive[MP_MAX];
    uint8_t revealed[MP_MAX];     /* role + 1 after death (may be forged), 0 unknown */
    uint8_t claim[MP_MAX];        /* latest public role claim: role + 1 */
    uint8_t silenced[MP_MAX];     /* day the seat cannot speak, 0 none */
    uint8_t mayor;                /* revealed mayor seat or MP_NONE */
    uint8_t role_count[MP_ROLES_MAX];   /* the session's public role list */
    uint16_t nst,nev;
    MpStmt st[MP_STMTS];
    MpEvent ev[MP_EVENTS];
} MpPublic;

static inline unsigned mp_alive_count(const MpPublic *p){
    unsigned c=0;for(unsigned i=0;i<p->n;i++)c+=p->alive[i]!=0;return c;
}
static inline int mp_pub_event(MpPublic *p,uint8_t kind,uint8_t a,uint8_t b,uint8_t c,uint8_t d){
    if(p->nev>=MP_EVENTS)return -1;
    MpEvent *e=&p->ev[p->nev++];e->kind=kind;e->day=p->day;e->a=a;e->b=b;e->c=c;e->d=d;
    return (int)p->nev-1;
}
static inline MpStmt mp_stmt(uint8_t speaker,uint8_t type){
    MpStmt s;memset(&s,0,sizeof(s));
    s.speaker=speaker;s.type=type;s.subject=s.subject2=s.role=MP_NONE;s.ref=MP_REF_NONE;s.confidence=50;
    return s;
}

/* ---- private knowledge ---- */
enum {
    MP_F_INVEST,         /* subject, value = group */
    MP_F_WATCH,          /* subject watched, mask = visitors seen */
    MP_F_TRACK,          /* subject followed, value = where it went (MP_NONE) */
    MP_F_MENTAL,         /* subject, value 1 harmful */
    MP_F_SAVED,          /* subject: my protection stopped an attack on it */
    MP_F_ATTACKED,       /* I was attacked and survived */
    MP_F_BLOCKED,        /* my action did not happen */
    MP_F_VISITED,        /* subject: whom I really visited (MP_NONE home), value 1 harmful */
    MP_F_MEDIUM,         /* subject = the dead, value = whom they suspected */
    MP_F_JAIL_TALK,      /* subject jailed, value = the role it told me */
    MP_F_TEAM_TARGET,    /* subject: my faction's kill target tonight */
    MP_F_CONTROLLED,     /* someone moved my action */
    MP_F_LEARNED_ROLE,   /* subject, value = its true role (the witch's touch) */
    MP_F_WITNESS,        /* standing by subject's house I saw value come (the player only) */
    MP_F_GUARD_FOUGHT,   /* I guarded subject and fought its attacker */
    /* Expansion of Intrigue: `night` is the hour, `value` a place */
    MP_F_SELF,           /* I was at value */
    MP_F_SAW,            /* subject at value; mask 1 carrying something, 2 meddling */
    MP_F_CLUE,           /* value = which piece of evidence, subject = who showed it (me: found it) */
    MP_F_MOTIVE,         /* subject, value = why */
    MP_F_SITE,           /* value, mask = worth + 1, subject = who says so (me: seen) */
    MP_F_LIE             /* subject told me something I know to be false */
};
typedef struct {uint8_t kind,night,subject,value;uint32_t mask;} MpFact;
typedef struct {uint8_t a,b;uint16_t sa,sb;uint8_t raised,weight;} MpContra;

typedef struct {
    uint8_t self,role,faction,charges;   /* charges: my own uses left (vests, self-heal) */
    uint32_t team;                /* seats known to share my faction (hostile), me included */
    MpFact fact[MP_FACTS];uint8_t nfact;
    float evil[MP_MAX];           /* log-odds: subject threatens the town */
    float trust[MP_MAX];          /* credibility of its word, about -3..3 */
    float danger[MP_MAX];         /* how much it endangers me */
    uint8_t known[MP_MAX];        /* role + 1, certain (reveal, team, mayor) */
    uint16_t seen_st,seen_ev;
    uint8_t claim_role;           /* role + 1 I said publicly */
    uint8_t cover_role;           /* role + 1 I intend to claim (a lie when hostile) */
    uint8_t said_visit[MP_NIGHTS];/* target + 2 claimed for that night: 1 = home */
    uint16_t reported[MP_NIGHTS]; /* bit per fact kind already reported for that night */
    MpContra contra[MP_CONTRA];uint8_t ncontra;
    uint16_t accused_today;       /* statements against me today */
    uint8_t lied,spoke_round;
    MpRng rng;
} MpMind;

/* What one participant may look at when it decides: nothing else. */
typedef struct {
    const MpPublic *pub;
    const MpMind *me;
    const MpTraits *traits;      /* its own personality */
    const MpRuleset *rules;
    uint8_t difficulty;          /* MP_DIFF_*: reasoning quality, never information */
} MpView;
enum {MP_DIFF_BEGINNER,MP_DIFF_STANDARD,MP_DIFF_ADVANCED,MP_DIFF_MASTER};

static inline float mp_prob(float lo){return 1.0f/(1.0f+expf(-lo));}
static inline float mp_logit(float p){if(p<0.01f)p=0.01f;if(p>0.99f)p=0.99f;return logf(p/(1.0f-p));}
static inline float mp_clampf(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}

static inline void mp_mind_fact(MpMind *m,uint8_t kind,uint8_t night,uint8_t subject,uint8_t value,uint32_t mask){
    if(m->nfact>=MP_FACTS){memmove(m->fact,m->fact+1,sizeof(MpFact)*(MP_FACTS-1u));m->nfact=MP_FACTS-1u;}
    MpFact *f=&m->fact[m->nfact++];f->kind=kind;f->night=night;f->subject=subject;f->value=value;f->mask=mask;
}
static inline const MpFact *mp_mind_find(const MpMind *m,uint8_t kind,uint8_t night){
    for(unsigned i=m->nfact;i-->0;)if(m->fact[i].kind==kind&&m->fact[i].night==night)return &m->fact[i];
    return NULL;
}

/* Public prior: the share of threats in the role list among the living. */
static inline float mp_prior_evil(const MpPublic *p,const MpRuleset *r){
    unsigned evil=0,all=0;
    for(unsigned k=0;k<r->nroles&&k<MP_ROLES_MAX;k++){
        unsigned c=p->role_count[k];
        for(unsigned i=0;i<p->n;i++)if(!p->alive[i]&&p->revealed[i]==k+1u&&c)c--;
        all+=c;if(r->roles[k].evil)evil+=c;
    }
    return all?(float)evil/(float)all:0.25f;
}
/* P(threat | an investigation showed group g), from the public role list. */
static inline float mp_p_evil_group(const MpPublic *p,const MpRuleset *r,unsigned g){
    unsigned evil=0,all=0;
    for(unsigned k=0;k<r->nroles&&k<MP_ROLES_MAX;k++){
        if(r->roles[k].group!=g)continue;
        unsigned c=p->role_count[k];
        for(unsigned i=0;i<p->n;i++)if(!p->alive[i]&&p->revealed[i]==k+1u&&c)c--;
        all+=c;if(r->roles[k].evil)evil+=c;
    }
    return all?((float)evil+0.25f)/((float)all+0.5f):mp_prior_evil(p,r);
}

static inline void mp_mind_init(MpMind *m,const MpPublic *p,const MpRuleset *r,uint8_t self,uint8_t role,
                                uint32_t team,uint64_t seed){
    memset(m,0,sizeof(*m));
    m->self=self;m->role=role;m->faction=role<r->nroles?r->roles[role].faction:MP_FAC_TOWN;m->team=team|(1u<<self);
    m->rng.s=seed^(0xA5A5u+(uint64_t)self*0x9E37ull);
    const float prior=mp_logit(mp_prior_evil(p,r));
    for(unsigned i=0;i<MP_MAX;i++){m->evil[i]=prior;m->trust[i]=0;m->danger[i]=0;}
    m->known[self]=(uint8_t)(role+1u);m->evil[self]=r->roles[role].evil?6.0f:-6.0f;
    for(unsigned i=0;i<p->n;i++)if(i!=self&&(m->team>>i&1u)){m->evil[i]=6.0f;m->trust[i]=3.0f;}
}
/* Whether this mind knows subject's real role. */
static inline int mp_mind_knows(const MpMind *m,unsigned who){return who<MP_MAX&&m->known[who]!=0;}
static inline float mp_cred(const MpMind *m,unsigned who){
    if(who>=MP_MAX)return 0;
    if(who==m->self)return 1.0f;
    return (1.0f-mp_prob(m->evil[who]))*(0.6f+0.4f*mp_clampf(m->trust[who]/3.0f,-1.0f,1.0f));
}
/* An honest mind sees evidence pointing at threats; a hostile mind reads the
 * same statements but already knows its own team, so the town's beliefs it
 * keeps are an estimate of what the town thinks (used for framing). */
static inline void mp_nudge(MpMind *m,const MpTraits *t,unsigned who,float delta){
    if(who>=MP_MAX||who==m->self)return;
    if(m->known[who]){return;}
    if(delta>0)delta*=0.75f+0.5f*mp_tr(t,MP_T_SUSPICION);
    m->evil[who]=mp_clampf(m->evil[who]+delta,-6.0f,6.0f);
}
/* Two statements cannot both be true. A mind that knows one side is honest
 * (its own) blames the other; otherwise the blame follows prior suspicion. */
static inline void mp_conflict(MpMind *m,const MpTraits *t,uint8_t a,uint8_t b,uint16_t sa,uint16_t sb,float weight){
    if(a>=MP_MAX||b>=MP_MAX||a==b)return;
    if(m->ncontra<MP_CONTRA){
        MpContra *c=&m->contra[m->ncontra++];c->a=a;c->b=b;c->sa=sa;c->sb=sb;c->raised=0;
        c->weight=(uint8_t)mp_clampf(weight*30.0f,1,255);
    }
    if(a==m->self&&!m->lied){mp_nudge(m,t,b,weight*1.6f);m->trust[b]-=1.0f;return;}
    if(b==m->self&&!m->lied){mp_nudge(m,t,a,weight*1.6f);m->trust[a]-=1.0f;return;}
    const float pa=mp_prob(m->evil[a]),pb=mp_prob(m->evil[b]);
    float share=(pa+0.1f)/(pa+pb+0.2f);
    if(m->known[a])share=0;
    if(m->known[b])share=1;
    mp_nudge(m,t,a,weight*share);mp_nudge(m,t,b,weight*(1.0f-share));
    m->trust[a]-=0.3f;m->trust[b]-=0.3f;
}
/* Does the mind notice? Clever, attentive minds catch more. */
static inline int mp_notices(MpMind *m,const MpTraits *t,unsigned difficulty,unsigned age_days){
    float p=0.30f+0.55f*mp_tr(t,MP_T_INTELLIGENCE)+0.15f*mp_tr(t,MP_T_OBSERVATION);
    p+=0.08f*(float)difficulty-0.08f;
    const float keep=1.0f+4.0f*mp_tr(t,MP_T_MEMORY);   /* days a statement stays in mind */
    if((float)age_days>keep)p*=0.35f;
    return mp_rng_unit(&m->rng)<p;
}

/* Who claimed role r (alive or dead), besides `except`. */
static inline unsigned mp_claimants(const MpPublic *p,unsigned r,unsigned except,uint32_t *mask){
    unsigned c=0;if(mask)*mask=0;
    for(unsigned i=0;i<p->n;i++){
        if(i==except)continue;
        if(p->claim[i]==r+1u||(!p->alive[i]&&p->revealed[i]==r+1u)){c++;if(mask)*mask|=1u<<i;}
    }
    return c;
}
static inline int mp_night_died(const MpPublic *p,unsigned who,unsigned night){
    for(unsigned i=0;i<p->nev;i++){
        const MpEvent *e=&p->ev[i];
        if(e->kind==MP_E_DEATH&&e->a==who&&e->day==night&&
           (e->c==MP_CAUSE_NIGHT||e->c==MP_CAUSE_HUNTER||e->c==MP_CAUSE_GUARD))return 1;
    }
    return 0;
}
/* The last alibi `who` gave for a night (target + 2, 1 home, 0 none). */
static inline uint16_t mp_alibi_of(const MpPublic *p,unsigned who,unsigned night,uint8_t *where){
    for(unsigned i=p->nst;i-->0;){
        const MpStmt *s=&p->st[i];
        if(s->speaker==who&&s->type==MP_S_ALIBI&&s->night==night){*where=s->subject2;return (uint16_t)i;}
    }
    return MP_REF_NONE;
}

/* Fold one new public statement into a mind (spec 6 + 9). */
static inline void mp_mind_hear(MpMind *m,const MpView *v,const MpStmt *s){
    const MpPublic *p=v->pub;const MpRuleset *r=v->rules;const MpTraits *t=v->traits;
    const unsigned sp=s->speaker;
    if(sp==m->self||sp>=p->n)return;
    const float c=mp_cred(m,sp);
    const unsigned age=p->day>=s->day?(unsigned)(p->day-s->day):0u;
    switch(s->type){
    case MP_S_CLAIM_ROLE:{
        if(s->role>=r->nroles)break;
        if(r->roles[s->role].faction==MP_FAC_HOSTILE){mp_nudge(m,t,sp,6.0f);break;}
        /* changed story */
        for(unsigned i=0;i<p->nst&&i<s->id;i++){
            const MpStmt *o=&p->st[i];
            if(o->speaker==sp&&o->type==MP_S_CLAIM_ROLE&&o->role!=s->role&&mp_notices(m,t,v->difficulty,age)){
                mp_nudge(m,t,sp,1.8f);m->trust[sp]-=1.2f;break;
            }
        }
        if(m->role==s->role&&r->roles[s->role].unique&&!m->lied){mp_nudge(m,t,sp,4.0f);m->trust[sp]=-3;break;}
        uint32_t others=0;
        const unsigned n=mp_claimants(p,s->role,sp,&others);
        if(n>=p->role_count[s->role]&&p->role_count[s->role]){
            for(unsigned i=0;i<p->n;i++)if(others>>i&1u){
                if(!p->alive[i]&&p->revealed[i]==s->role+1u){mp_nudge(m,t,sp,2.5f);break;}
                if(mp_notices(m,t,v->difficulty,0))mp_conflict(m,t,sp,(uint8_t)i,s->id,MP_REF_NONE,1.4f);
            }
        }else if(!p->role_count[s->role])mp_nudge(m,t,sp,3.0f);   /* not even in the game */
        break;}
    case MP_S_INVEST:{
        if(s->subject>=p->n)break;
        const unsigned x=s->subject,g=s->value;
        if(x==m->self){
            if(r->roles[m->role].group!=g&&!m->lied)mp_nudge(m,t,sp,2.0f);
            else m->trust[sp]+=0.6f;
            if(m->faction==MP_FAC_HOSTILE&&r->roles[m->role].group==g)m->danger[sp]+=2.0f;
            break;
        }
        if(m->known[x]){
            if(r->roles[m->known[x]-1u].group!=g)mp_nudge(m,t,sp,2.2f);
            else{m->trust[sp]+=0.5f;if(m->faction==MP_FAC_HOSTILE&&(m->team>>x&1u))m->danger[sp]+=2.5f;}
            break;
        }
        const float d=mp_clampf(mp_logit(mp_p_evil_group(p,r,g))-mp_logit(mp_prior_evil(p,r)),-3.0f,3.0f);
        mp_nudge(m,t,x,d*c*(0.6f+0.4f*mp_tr(t,MP_T_INTELLIGENCE)));
        if(p->claim[x]&&r->roles[p->claim[x]-1u].group!=g&&mp_notices(m,t,v->difficulty,age))
            mp_conflict(m,t,sp,(uint8_t)x,s->id,MP_REF_NONE,1.2f);
        break;}
    case MP_S_WATCH:case MP_S_TRACK:{
        if(s->subject>=p->n)break;
        const unsigned x=s->subject,y=s->subject2;
        const unsigned visitor=s->type==MP_S_WATCH?y:x,place=s->type==MP_S_WATCH?x:y;
        if(visitor>=p->n||place>=p->n)break;
        if(visitor==m->self&&!m->lied){
            const MpFact *f=mp_mind_find(m,MP_F_VISITED,s->night);
            if(!f||f->subject!=place){mp_nudge(m,t,sp,3.0f);m->trust[sp]-=1.5f;}
            else m->danger[sp]+=1.0f;
            break;
        }
        if(mp_night_died(p,place,s->night)){
            const unsigned cl=p->claim[visitor];
            const int protector=cl&&!r->roles[cl-1u].evil&&r->roles[cl-1u].info==2u;
            mp_nudge(m,t,visitor,(protector?0.9f:2.6f)*c);
        }else mp_nudge(m,t,visitor,0.3f*c);
        uint8_t where=MP_NONE;
        const uint16_t al=mp_alibi_of(p,visitor,s->night,&where);
        if(al!=MP_REF_NONE&&where!=place+2u&&mp_notices(m,t,v->difficulty,age))
            mp_conflict(m,t,sp,(uint8_t)visitor,s->id,al,1.6f);
        break;}
    case MP_S_MENTAL:
        if(s->subject>=p->n)break;
        if(s->subject==m->self&&!m->lied){
            const MpFact *f=mp_mind_find(m,MP_F_VISITED,s->night);
            const int mine=f&&f->value;
            if(mine!=(int)s->value)mp_nudge(m,t,sp,1.5f);
            break;
        }
        mp_nudge(m,t,s->subject,(s->value?1.8f:-0.6f)*c);
        break;
    case MP_S_ALIBI:{
        /* against an earlier watch/track report */
        for(unsigned i=0;i<p->nst&&i<s->id;i++){
            const MpStmt *o=&p->st[i];
            if(o->night!=s->night)continue;
            int seen=-1;
            if(o->type==MP_S_WATCH&&o->subject2==sp)seen=o->subject;
            if(o->type==MP_S_TRACK&&o->subject==sp&&o->subject2!=MP_NONE)seen=o->subject2;
            if(seen>=0&&s->subject2!=(uint8_t)(seen+2)&&mp_notices(m,t,v->difficulty,age))
                mp_conflict(m,t,o->speaker,(uint8_t)sp,(uint16_t)i,s->id,1.6f);
        }
        break;}
    case MP_S_ACCUSE:case MP_S_VOTE_REC:
        if(s->subject>=p->n)break;
        if(s->subject==m->self){
            m->danger[sp]+=1.0f;
            if(!r->roles[m->role].evil)mp_nudge(m,t,sp,0.25f+0.35f*mp_tr(t,MP_T_SUSPICION));
            break;
        }
        mp_nudge(m,t,s->subject,(s->type==MP_S_ACCUSE?0.35f:0.2f)*c*((float)s->confidence/60.0f)*
                 (0.6f+0.8f*mp_tr(t,MP_T_CONFORMITY)-0.3f*mp_tr(t,MP_T_INDEPENDENCE)));
        break;
    case MP_S_DEFEND:
        if(s->subject<p->n&&s->subject!=m->self)mp_nudge(m,t,s->subject,-0.25f*c);
        if(s->subject==m->self)m->trust[sp]+=0.3f;
        break;
    case MP_S_CONTRADICT:
        if(s->subject<p->n&&s->subject!=m->self)mp_nudge(m,t,s->subject,0.5f*c);
        if(s->subject==m->self)m->danger[sp]+=1.2f;
        break;
    case MP_S_CONFESS:mp_nudge(m,t,sp,6.0f);break;
    case MP_S_SAVED:
        if(s->subject<p->n&&!mp_night_died(p,s->subject,s->night))m->trust[sp]+=0.2f;
        break;
    case MP_S_MEDIUM:
        if(s->subject2<p->n)mp_nudge(m,t,s->subject2,0.6f*c);
        break;
    case MP_S_REVISE:
        mp_nudge(m,t,sp,0.4f);m->trust[sp]-=0.4f;
        break;
    default:break;
    }
    m->trust[sp]=mp_clampf(m->trust[sp],-3.0f,3.0f);
}

/* Fold new public events: reveals settle accounts with the living. */
static inline void mp_mind_event(MpMind *m,const MpView *v,const MpEvent *e){
    const MpPublic *p=v->pub;const MpRuleset *r=v->rules;const MpTraits *t=v->traits;
    if(e->kind==MP_E_MAYOR&&e->a<MP_MAX){
        unsigned mayor=MP_ROLES_MAX;
        for(unsigned k=0;k<r->nroles;k++)if(!strcmp(r->roles[k].name,"Mayor"))mayor=k;
        if(mayor<MP_ROLES_MAX)m->known[e->a]=(uint8_t)(mayor+1u);
        m->evil[e->a]=-6.0f;m->trust[e->a]=3.0f;return;
    }
    if(e->kind!=MP_E_DEATH||e->a>=p->n||!e->b)return;
    const unsigned dead=e->a,role=e->b-1u;
    if(role>=r->nroles)return;
    const int evil=r->roles[role].evil;
    if(!(m->team>>dead&1u)){m->known[dead]=e->b;m->evil[dead]=evil?6.0f:-6.0f;}
    /* the dead's story: honest town confirm their reports */
    const int honest=!evil&&p->claim[dead]==e->b;
    for(unsigned i=0;i<p->nst;i++){
        const MpStmt *s=&p->st[i];
        if(s->speaker==dead&&honest&&s->type>=MP_S_INVEST&&s->type<=MP_S_MENTAL&&s->subject<p->n){
            const unsigned x=s->type==MP_S_WATCH?s->subject2:s->subject;
            if(x<p->n&&s->type==MP_S_INVEST)
                mp_nudge(m,t,x,0.8f*(mp_logit(mp_p_evil_group(p,r,s->value))-mp_logit(mp_prior_evil(p,r))));
            else if(x<p->n&&(s->type==MP_S_WATCH||s->type==MP_S_TRACK)){
                const unsigned place=s->type==MP_S_WATCH?s->subject:s->subject2;
                if(place<p->n&&mp_night_died(p,place,s->night))mp_nudge(m,t,x,1.2f);
            }
        }
        if(s->subject!=dead||s->speaker==m->self||s->speaker>=p->n)continue;
        if(s->type==MP_S_ACCUSE||s->type==MP_S_VOTE_REC){
            if(evil)m->trust[s->speaker]+=0.6f;else mp_nudge(m,t,s->speaker,0.25f);
        }
        if(s->type==MP_S_DEFEND){if(evil)mp_nudge(m,t,s->speaker,0.8f);else m->trust[s->speaker]+=0.2f;}
        if(s->type==MP_S_INVEST&&r->roles[role].group!=s->value&&e->c!=MP_CAUSE_NIGHT)mp_nudge(m,t,s->speaker,1.5f);
    }
    for(unsigned i=0;i<p->nev;i++){
        const MpEvent *o=&p->ev[i];
        if(o->kind!=MP_E_VOTE||o->b!=dead||o->a==m->self||o->a>=p->n)continue;
        if(evil&&o->c==MP_V_INNOCENT)mp_nudge(m,t,o->a,0.6f);
        if(!evil&&o->c==MP_V_GUILTY)mp_nudge(m,t,o->a,0.3f*(e->c==MP_CAUSE_LYNCH));
    }
    for(unsigned i=0;i<MP_MAX;i++)m->trust[i]=mp_clampf(m->trust[i],-3.0f,3.0f);
}
/* Catch a mind up with everything public it has not processed. */
static inline void mp_mind_catch_up(MpMind *m,const MpView *v){
    while(m->seen_st<v->pub->nst){const MpStmt *s=&v->pub->st[m->seen_st++];mp_mind_hear(m,v,s);}
    while(m->seen_ev<v->pub->nev){const MpEvent *e=&v->pub->ev[m->seen_ev++];mp_mind_event(m,v,e);}
}
/* The living seat this mind most suspects (excluding itself and, for a
 * hostile mind, its team). */
static inline unsigned mp_mind_top(const MpMind *m,const MpPublic *p,float *score){
    unsigned best=MP_NONE;float bs=-1e9f;
    for(unsigned i=0;i<p->n;i++){
        if(!p->alive[i]||i==m->self||(m->team>>i&1u))continue;
        if(m->evil[i]>bs){bs=m->evil[i];best=i;}
    }
    if(score)*score=bs;
    return best;
}
#endif
