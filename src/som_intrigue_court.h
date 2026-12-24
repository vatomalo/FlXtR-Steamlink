#ifndef FLXTR_SOM_INTRIGUE_COURT_H
#define FLXTR_SOM_INTRIGUE_COURT_H
/* Royal Court. The old king is dead. For a few days a council sits: one law
 * a day, and on the last day the crown. Everybody has a voice of some weight,
 * a purse, and one thing they want and tell nobody. Between the councils
 * they talk: ask for a vote, buy one, make a pact, hold a letter over
 * somebody, or read it aloud and call for a trial. Votes are open, so a
 * broken word is seen, and remembered by whoever it was given to. */
#include "som_intrigue.h"

enum {CT_G_CROWN,CT_G_MAKER,CT_G_RUIN,CT_G_LAW,CT_G_WEALTH,CT_G_SPY,CT_GOALS};
enum {CT_E_NONE,CT_E_CROWNED,CT_E_NOBODY,CT_ENDINGS};
static const char *const ct_ending_name[CT_ENDINGS]={"open","a new crown","no crown"};
static const MpRoleInfo ct_roles[CT_GOALS]={
    {"claimant",MP_FAC_NEUTRAL,0,0,0,0,"The crown is yours by right. Get it."},{"kingmaker",MP_FAC_NEUTRAL,0,0,0,0,"Your friend must have the crown."},
    {"rival",MP_FAC_NEUTRAL,1,0,0,0,"See your enemy judged and cast down."},{"lawgiver",MP_FAC_NEUTRAL,0,0,0,0,"One law matters more than any crown."},
    {"purse",MP_FAC_NEUTRAL,1,0,0,0,"A voice has a price. Leave here rich."},{"spy",MP_FAC_NEUTRAL,1,0,0,0,"Read what they hide. Two letters will do."}};
static const char *const ct_groups[2]={"speaks openly","keeps something back"};
static const MpRuleset ct_ruleset={ct_roles,CT_GOALS,ct_groups,2};
static const char *const ct_law[CT_LAWS]={"the salt tax","the long war","the open harbour","the temple tithe","the pardon"};
static const char *const ct_office[IT_SEATS]={"envoy","chancellor","marshal","treasurer","abbot","guild master","admiral","judge","steward","countess"};
enum {CT_M_LAW=1,CT_M_TRIAL,CT_M_CROWN};
enum {CT_DO_SEARCH=1,CT_DO_FORGE=0x81,CT_DO_TRIAL=2};
enum {CT_NO=1,CT_FOR=2,CT_GUILTY=1,CT_CLEAR=2,CT_ABSTAIN=0xFE};
#define CT_GIFT 20u
#define CT_FORGE_PRICE 30u
#define CT_RICH 130u
static inline uint16_t ct_day_ticks(const ItGame *s){static const uint16_t t[IT_LENGTHS]={170,230,300};return t[s->length%IT_LENGTHS];}
static inline unsigned ct_weigh(const ItGame *s,unsigned what){unsigned n=0;for(unsigned i=0;i<s->n;i++)if(s->meet.vote[i]==what)n+=s->u.ct.pub.weight[i];return n;}
static inline int ct_claims(const CtBoard *b,unsigned who){for(unsigned k=0;k<b->nclaim;k++)if(b->claimant[k]==who)return (int)k;return -1;}
static inline unsigned ct_today(const CtBoard *b){return b->day<b->nlaw?b->law[b->day]:CT_CROWN;}
static int ct_setup(ItGame *s,const ItGround *g){
    CtCourt *c=&s->u.ct;MpRng r={s->seed^0xC0427ull};const unsigned n=s->n;memset(c,0,sizeof(*c));
    c->pub.nlaw=(uint8_t)(2u+(s->length%IT_LENGTHS?1u:0u));c->pub.days=(uint8_t)(c->pub.nlaw+1u);
    uint8_t law[CT_LAWS],seat[IT_SEATS]={0},goal[IT_SEATS]={0};
    for(unsigned i=0;i<CT_LAWS;i++)law[i]=(uint8_t)i;
    for(unsigned i=CT_LAWS-1u;i;i--){const unsigned j=mp_rng_below(&r,i+1u);const uint8_t t=law[i];law[i]=law[j];law[j]=t;}
    memcpy(c->pub.law,law,c->pub.nlaw);
    for(unsigned i=0;i<n;i++)seat[i]=(uint8_t)i;
    for(unsigned i=n-1u;i;i--){const unsigned j=mp_rng_below(&r,i+1u);const uint8_t t=seat[i];seat[i]=seat[j];seat[j]=t;}
    c->pub.nclaim=n>=8u?3u:2u;
    for(unsigned k=0;k<n;k++){
        const unsigned i=seat[k];
        goal[i]=(uint8_t)(k<c->pub.nclaim?CT_G_CROWN:k==c->pub.nclaim?CT_G_MAKER:k==c->pub.nclaim+1u?CT_G_RUIN:k==c->pub.nclaim+2u?CT_G_LAW:CT_G_MAKER+mp_rng_below(&r,CT_GOALS-1u));
        if(k<c->pub.nclaim)c->pub.claimant[k]=(uint8_t)i;
    }
    for(unsigned i=0;i<n;i++){
        CtSheet *o=&c->own[i];o->goal=goal[i];o->gold=(uint8_t)(40u+10u*mp_rng_below(&r,5));o->stance=(uint8_t)mp_rng_u32(&r);o->target=MP_NONE;
        c->pub.weight[i]=(uint8_t)(1u+mp_rng_below(&r,3));c->pub.standing[i]=2;
        for(unsigned k=0;k<c->pub.nclaim;k++)o->like[k]=(int8_t)((int)mp_rng_below(&r,41)-20);
        if(goal[i]==CT_G_CROWN)c->pub.weight[i]=2;
        if(goal[i]==CT_G_MAKER){do o->target=c->pub.claimant[mp_rng_below(&r,c->pub.nclaim)];while(o->target==i);}
        if(goal[i]==CT_G_RUIN){do o->target=(uint8_t)mp_rng_below(&r,n);while(o->target==i);}
        if(goal[i]==CT_G_LAW){o->target=c->pub.law[mp_rng_below(&r,c->pub.nlaw)];o->want=(uint8_t)(CT_NO+mp_rng_below(&r,2));o->stance=(uint8_t)(o->want==CT_FOR?o->stance|1u<<o->target:o->stance&~(1u<<o->target));}
    }
    /* the game is made easier or harder by the weight of your voice and your purse */
    c->pub.weight[0]=(uint8_t)(s->difficulty==MP_DIFF_BEGINNER?3u:s->difficulty==MP_DIFF_STANDARD?2u:1u);c->own[0].gold=(uint8_t)(90u-20u*s->difficulty);
    /* four letters lie about; each tells the truth about somebody */
    const unsigned letters=n>=8u?5u:4u;
    for(unsigned k=0;k<letters;k++){unsigned at,x;do at=1u+mp_rng_below(&r,g->p.n-1u);while(c->secret[at]);do x=mp_rng_below(&r,n);while(c->sin[x]);
        c->sin[x]=1;c->secret[at]=(uint8_t)(x+1u);}
    it_deal(s,goal);
    for(unsigned i=0;i<n;i++)for(unsigned k=0;k<n;k++)if(k!=i)s->mind[i].m.trust[k]=(mp_rng_unit(&r)-0.4f)*1.6f;
    c->pub.left=ct_day_ticks(s);
    s->limit=(uint32_t)c->pub.days*(ct_day_ticks(s)+240u);
    const CtSheet *o=&c->own[0];char t[24];
    it_note(s,"The old king is dead. The council sits for %s days, and then gives the crown.",it_num(c->pub.days,t));
    if(c->pub.nclaim==3u)it_note(s,"%s, %s and %s claim it.",it_name(s,c->pub.claimant[0]),it_name(s,c->pub.claimant[1]),it_name(s,c->pub.claimant[2]));
    else it_note(s,"%s and %s claim it.",it_name(s,c->pub.claimant[0]),it_name(s,c->pub.claimant[1]));
    if(o->goal==CT_G_MAKER)it_note(s,"What you want: %s must wear the crown.",it_name(s,o->target));
    else if(o->goal==CT_G_RUIN)it_note(s,"What you want: %s judged by the council. A letter would help.",it_name(s,o->target));
    else if(o->goal==CT_G_LAW)it_note(s,"What you want: %s must %s.",ct_law[o->target%CT_LAWS],o->want==CT_FOR?"pass":"fall");
    else it_note(s,"What you want: %s",ct_roles[o->goal].blurb);
    return 1;
}
static inline int ct_won(const ItGame *s,unsigned i){
    const CtCourt *c=&s->u.ct;const CtSheet *o=&c->own[i];
    switch(o->goal){
    case CT_G_CROWN:return c->pub.crowned==i+1u;
    case CT_G_MAKER:return c->pub.crowned==o->target+1u;
    case CT_G_RUIN:return c->pub.fallen[o->target%IT_SEATS]!=0;
    case CT_G_LAW:return ((o->want==CT_FOR?c->pub.passed:c->pub.failed)>>o->target&1u)!=0;
    case CT_G_WEALTH:return o->gold>=CT_RICH;
    default:return o->found>=2u;}
}
static inline void ct_end(ItGame *s){
    CtCourt *c=&s->u.ct;uint32_t w=0;c->ending=c->pub.crowned?CT_E_CROWNED:CT_E_NOBODY;
    for(unsigned i=0;i<s->n;i++)if(ct_won(s,i))w|=1u<<i;
    const CtSheet *o=&c->own[0];const unsigned grade=w&1u?(o->broke?2u:3u):0u;
    for(unsigned i=1;i<s->n;i++){
        const float t=s->mind[i].m.trust[0];s->end.regard[i]=(int16_t)(t*8.0f);
        if(c->own[i].goal==CT_G_CROWN&&c->pub.crowned==i+1u&&c->own[0].word[CT_CROWN]==i+1u)s->end.regard[i]=(int16_t)(s->end.regard[i]+15);}
    it_over(s,c->pub.crowned?0u:1u,w,grade,(w&1u)?100u+20u*grade:20u);
}
/* ---- what somebody thinks of a matter: from its own sheet, its trust, and the public board ---- */
typedef struct {CtSheet o;} CtMine;
static inline float ct_likes(const ItView *v,unsigned x){
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const unsigned me=v->v.me->self;const int k=ct_claims(b,x);
    if(k<0)return -9;
    if(o->goal==CT_G_CROWN)return x==me?9.0f:-2.0f+0.5f*v->v.me->trust[x];
    float f=(float)o->like[k]/16.0f+0.7f*v->v.me->trust[x]+0.25f*(float)b->standing[x];
    if(o->goal==CT_G_MAKER)f+=x==o->target?6.0f:0;
    if(o->goal==CT_G_RUIN&&x==o->target)f-=5.0f;
    if(b->bloc[me]&&b->bloc[me]==b->bloc[x])f+=1.2f;
    return f;
}
static inline unsigned ct_choice(const ItView *v){             /* for the crown: a seat */
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const MpTraits *t=v->v.traits;unsigned best=CT_ABSTAIN;float f=-8;
    for(unsigned k=0;k<b->nclaim;k++){const unsigned x=b->claimant[k];
        if(b->fallen[x])continue;
        float g=ct_likes(v,x);
        if(o->word[CT_CROWN]==x+1u)g+=5.0f*mp_tr(t,MP_T_HONESTY)+2.0f*mp_tr(t,MP_T_LOYALTY)-1.0f;       /* a word given */
        if(o->fear&&o->word[CT_CROWN]==x+1u)g+=2.0f*(1.0f-mp_tr(t,MP_T_COURAGE));
        if(g>f){f=g;best=x;}}
    return best;
}
static inline unsigned ct_lawvote(const ItView *v,unsigned law){
    const CtSheet *o=(const CtSheet*)v->mine;const MpTraits *t=v->v.traits;const unsigned own=o->stance>>law&1u?CT_FOR:CT_NO;
    if(o->goal==CT_G_LAW&&o->target==law)return o->want;
    if(o->word[law]&&o->word[law]!=own)return mp_tr(t,MP_T_HONESTY)+0.4f*mp_tr(t,MP_T_LOYALTY)+(o->fear?0.3f*(1.0f-mp_tr(t,MP_T_COURAGE)):0.0f)>0.62f?o->word[law]:own;
    return o->word[law]?o->word[law]:own;
}
/* Does it give its word for this? gold in hand helps, more so with some. */
static inline int ct_agrees(const ItView *v,unsigned from,unsigned what,unsigned how,unsigned gold,MpRng *r){
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const MpTraits *t=v->v.traits;
    float f=0.55f*v->v.me->trust[from]+(mp_rng_unit(r)-0.5f);
    if(b->bloc[v->v.me->self]&&b->bloc[v->v.me->self]==b->bloc[from])f+=0.8f;
    if(what==CT_CROWN){
        if(o->goal==CT_G_CROWN||b->fallen[(how-1u)%IT_SEATS])return 0;
        unsigned best=CT_ABSTAIN;float top=-9;for(unsigned k=0;k<b->nclaim;k++){const float g=ct_likes(v,b->claimant[k]);if(g>top){top=g;best=b->claimant[k];}}
        f+=best==how-1u?1.0f:0.8f*(ct_likes(v,how-1u)-top);
        if(o->word[what]&&o->word[what]!=how)f-=2.5f*mp_tr(t,MP_T_HONESTY);
    }else{
        f+=(o->stance>>what&1u)==(how==CT_FOR)?0.9f:-0.8f;
        if(o->goal==CT_G_LAW&&o->target==what)f+=o->want==how?3.0f:-6.0f;
        if(o->word[what]&&o->word[what]!=how)f-=2.0f*mp_tr(t,MP_T_HONESTY);
    }
    f+=(float)gold/20.0f*(1.7f-1.5f*mp_tr(t,MP_T_HONESTY)+(o->goal==CT_G_WEALTH?0.9f:0.0f));
    return f>0.35f;
}
static inline MpStmt ct_pledge(unsigned who,unsigned type,unsigned what,unsigned how){
    return what==CT_CROWN?it_stmt(who,type,how-1u,IT_NOWHERE,what,1):it_stmt(who,type,0x40u+what,IT_NOWHERE,what,how==CT_FOR);
}
/* Somebody answers what was asked of it, with or without gold on the table. */
static inline void ct_answer(ItGame *s,const ItGround *g,unsigned who,unsigned to,unsigned what,unsigned how,unsigned gold,int yes){
    CtCourt *c=&s->u.ct;CtSheet *o=&c->own[who],*f=&c->own[to];
    if(!yes){(void)it_say(s,g,to,it_stmt(who,MP_S_NO,to,IT_NOWHERE,0,0));return;}
    if(gold&&f->gold>=gold){f->gold=(uint8_t)(f->gold-gold);o->gold=(uint8_t)(o->gold+gold>250u?250u:o->gold+gold);c->bribes++;}
    o->word[what]=(uint8_t)how;s->stats.goals++;
    s->mind[to].m.trust[who]=mp_clampf(s->mind[to].m.trust[who]+0.4f,-3,3);
    (void)it_say(s,g,to,ct_pledge(who,MP_S_PLEDGE,what,how));
}
static inline void ct_pact(ItGame *s,unsigned a,unsigned b){
    CtBoard *p=&s->u.ct.pub;const uint8_t id=p->bloc[a]?p->bloc[a]:p->bloc[b]?p->bloc[b]:(uint8_t)(a<b?a+1u:b+1u);
    p->bloc[a]=p->bloc[b]=id;s->mind[a].m.trust[b]=mp_clampf(s->mind[a].m.trust[b]+0.7f,-3,3);s->mind[b].m.trust[a]=mp_clampf(s->mind[b].m.trust[a]+0.7f,-3,3);
}
static void ct_tell(ItGame *s,const ItGround *g,unsigned from,unsigned to,const MpStmt *st){
    CtCourt *c=&s->u.ct;CtSheet *o=&c->own[to];ItMind *q=&s->mind[to];MpRng *r=&q->m.rng;const MpTraits *t=&s->seat[to].traits;ItView v;
    const unsigned what=st->night<=CT_CROWN?st->night:CT_CROWN,how=st->type==MP_S_OFFER||st->type==MP_S_THREAT?st->role:what==CT_CROWN?st->subject+1u:st->value?CT_FOR:CT_NO;
    const int ask=st->type==MP_S_ASK_PLEDGE||st->type==MP_S_OFFER;
    if(ask){c->own[from].asked[to]|=(uint8_t)(1u<<what);if(st->type==MP_S_OFFER&&!s->seat[from].human)c->own[from].given[to]|=(uint8_t)(1u<<what);}
    if(s->seat[to].human){
        if(ask||st->type==MP_S_THREAT||st->type==MP_S_JOIN){o->ask_by=(uint8_t)(from+1u);o->ask_what=(uint8_t)(st->type==MP_S_JOIN?0xFFu:what);o->ask_how=(uint8_t)how;o->ask_gold=st->type==MP_S_OFFER?st->value:0u;if(st->type==MP_S_THREAT)o->fear=(uint8_t)(from+1u);}
        return;}
    it_view(s,g,to,&v);
    switch(st->type){
    case MP_S_ASK_PLEDGE:ct_answer(s,g,to,from,what,how,0,ct_agrees(&v,from,what,how,0,r));break;
    case MP_S_OFFER:{
        const int yes=ct_agrees(&v,from,what,how,st->value,r)&&c->own[from].gold>=st->value;
        if(!yes&&mp_tr(t,MP_T_HONESTY)>0.6f)q->m.trust[from]=mp_clampf(q->m.trust[from]-0.6f,-3,3);     /* an insult */
        ct_answer(s,g,to,from,what,how,st->value,yes);break;}
    case MP_S_THREAT:
        c->own[from].asked[to]|=0x80u;c->threats++;q->m.trust[from]=mp_clampf(q->m.trust[from]-1.5f,-3,3);
        if(mp_tr(t,MP_T_COURAGE)+0.5f*mp_rng_unit(r)<0.85f&&!(o->goal==CT_G_CROWN&&what==CT_CROWN)){o->fear=(uint8_t)(from+1u);ct_answer(s,g,to,from,what,how,0,1);}
        else (void)it_say(s,g,from,it_stmt(to,MP_S_NO,from,IT_NOWHERE,0,0));
        break;
    case MP_S_JOIN:
        if(q->m.trust[from]+0.8f*mp_tr(t,MP_T_EMPATHY)-0.6f*mp_tr(t,MP_T_INDEPENDENCE)+0.5f*mp_rng_unit(r)>0.55f){ct_pact(s,from,to);(void)it_say(s,g,from,it_stmt(to,MP_S_YES,from,IT_NOWHERE,0,0));}
        else (void)it_say(s,g,from,it_stmt(to,MP_S_NO,from,IT_NOWHERE,0,0));
        break;
    case MP_S_GREET:{                                         /* a word about how it means to vote, or about somebody */
        const unsigned d=ct_today(&c->pub);const unsigned x=ct_choice(&v);
        if(q->m.trust[from]>-0.5f&&mp_rng_below(r,2)&&d<CT_LAWS&&mp_tr(t,MP_T_INDEPENDENCE)<0.8f){const unsigned y=ct_lawvote(&v,d);(void)it_say(s,g,from,ct_pledge(to,MP_S_PLEDGE,d,y));if(!o->word[d])o->word[d]=(uint8_t)y;}
        else if(x<s->n&&x!=to&&q->m.trust[from]>0.2f)(void)it_say(s,g,from,it_stmt(to,MP_S_DEFEND,x,IT_NOWHERE,0,0));
        else{unsigned w=MP_NONE;float low=-0.4f;for(unsigned i=0;i<s->n;i++)if(i!=to&&i!=from&&q->m.trust[i]<low){low=q->m.trust[i];w=i;}
            (void)it_say(s,g,from,it_stmt(to,w==MP_NONE?MP_S_SILENT:MP_S_ACCUSE,w,IT_NOWHERE,0,0));}
        q->m.trust[from]=mp_clampf(q->m.trust[from]+0.15f,-3,3);break;}
    default:break;}
}
static inline int ct_letter_use(const ItView *v){             /* 2 read it aloud, 1 hold it over them, 0 keep */
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const MpTraits *t=v->v.traits;const unsigned x=o->letter-1u;
    if(!o->letter||x==v->v.me->self||b->fallen[x%IT_SEATS])return 0;
    if(o->goal==CT_G_RUIN&&x==o->target)return 2;
    if((o->goal==CT_G_CROWN||o->goal==CT_G_MAKER)&&ct_claims(b,x)>=0&&x!=o->target)return 2;
    if(b->bloc[x]&&b->bloc[x]==b->bloc[v->v.me->self])return 0;
    return mp_tr(t,MP_T_HONESTY)>0.65f&&v->v.me->trust[x]<0.0f?2:mp_tr(t,MP_T_AGGRESSION)+mp_tr(t,MP_T_DECEPTION)>1.0f?1:0;
}
static void ct_use(ItGame *s,const ItGround *g,unsigned who,unsigned arg){
    CtCourt *c=&s->u.ct;CtSheet *o=&c->own[who];const unsigned at=s->body[who].to;(void)g;
    if(arg==CT_DO_SEARCH){
        if(c->secret[at]){
            const unsigned x=c->secret[at]-1u;c->secret[at]=0;o->found++;s->stats.goals++;
            if(x!=who){o->letter=(uint8_t)(x+1u);o->forged=0;}else c->sin[who]=0;                      /* one's own: into the fire */
            if(!who){if(x)it_note(s,"A letter in a careful hand. What it says of %s should never be read aloud.",it_name(s,x));else it_note(s,"A letter about you! You burn it at once.");}
        }else{it_fact(&s->mind[who],MP_F_SITE,it_hour(s),who,at,1);if(!who)it_note(s,"Dust, bills and old sermons. Nothing here.");}
    }else if(arg==CT_DO_FORGE&&o->gold>=CT_FORGE_PRICE&&o->target<s->n&&!o->letter){
        o->gold=(uint8_t)(o->gold-CT_FORGE_PRICE);o->letter=(uint8_t)(o->target+1u);o->forged=1;s->stats.lies++;
        if(!who)it_note(s,"A fine letter. The seal is almost right. It speaks badly of %s.",it_name(s,o->target));
    }else if(arg==CT_DO_TRIAL&&o->letter&&!at&&c->pub.trials<2u*c->pub.days){
        const unsigned x=o->letter-1u;c->proof_true=(uint8_t)(!o->forged);c->pub.trials++;o->letter=0;
        it_meet(s,CT_M_TRIAL,who,x,1);it_note(s,"%s holds up a letter and calls the council. It is about %s!",it_name(s,who),it_name(s,x));
        for(unsigned i=0;i<s->n;i++)if(i!=x&&i!=who){            /* everybody may look at the seal */
            const int sharp=mp_rng_unit(&s->rng)<0.25f+0.5f*mp_tr(&s->seat[i].traits,MP_T_OBSERVATION);
            mp_nudge(&s->mind[i].m,&s->seat[i].traits,x,c->proof_true?1.6f:sharp?-1.0f:0.9f);
            if(!c->proof_true&&sharp)s->mind[i].m.trust[who]=mp_clampf(s->mind[i].m.trust[who]-1.4f,-3,3);}
    }
}
static void ct_decide(const ItView *v,MpRng *r,ItChoice *c){
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const MpTraits *t=v->v.traits;
    const unsigned me=v->v.me->self,today=ct_today(b),spots=v->g->p.n;const float x=mp_rng_unit(r);
    const int use=ct_letter_use(v);
    if(use==2&&b->left>20u&&b->trials<2u*b->days){
        if(v->spot==0u){c->act=IT_ACT_USE;c->arg=CT_DO_TRIAL;c->ticks=3;}else{c->act=IT_ACT_GO;c->to=0;}
        return;}
    /* what it works for: its candidate, its law, or whatever the day brings */
    unsigned what=today,how=0;
    if(o->goal==CT_G_LAW&&!((b->passed|b->failed)>>o->target&1u)){what=o->target;how=o->want;}
    else if((o->goal==CT_G_CROWN||o->goal==CT_G_MAKER)&&(today==CT_CROWN||x<0.75f)){what=CT_CROWN;how=(o->goal==CT_G_CROWN?me:o->target)+1u;if(b->fallen[how-1u])how=0;}
    else if(today<CT_LAWS)how=ct_lawvote(v,today);
    else{const unsigned k=ct_choice(v);how=k<v->n?k+1u:0u;}
    unsigned best=IT_NOWHERE,n=0;int again=0;
    if(how)for(unsigned i=0;i<v->n;i++){
        if(i==me||v->at[i]==IT_UNSEEN||v->busy[i]==IT_ACT_TALK||(what==CT_CROWN&&how==i+1u))continue;
        int given=0;for(unsigned e=0;e<it_ears(v->mind);e++){const MpStmt *k=&v->mind->ear[e];if(k->type==MP_S_PLEDGE&&k->speaker==i&&k->night==what)given=what==CT_CROWN?k->subject+1u==how:k->value==(how==CT_FOR);}
        if(given)continue;
        const int before=o->asked[i]>>what&1u;
        if(before&&(o->given[i]>>what&1u))continue;
        if(before&&(o->gold<CT_GIFT||mp_tr(t,MP_T_HONESTY)>0.72f))continue;
        if(mp_rng_below(r,++n)==0u){best=i;again=before;}}
    if(use==1&&how&&v->at[o->letter-1u]!=IT_UNSEEN&&!(o->asked[o->letter-1u]>>7&1u)){
        const unsigned k=o->letter-1u;c->act=IT_ACT_TALK;c->with=(uint8_t)k;c->st=it_stmt(me,MP_S_THREAT,k,IT_NOWHERE,what,0);c->st.role=(uint8_t)how;return;}
    /* a pause between two talks: a hall where everybody talks at once is a market */
    if(x>0.42f+0.33f*mp_tr(t,MP_T_CONFIDENCE)+0.05f*(float)v->v.difficulty){
        if(x>0.9f){c->act=IT_ACT_GO;c->to=(uint8_t)mp_rng_below(r,spots);}else{c->act=IT_ACT_WAIT;c->ticks=(uint16_t)(14u+mp_rng_below(r,20));}
        return;}
    const float push=(o->goal<=CT_G_MAKER||o->goal==CT_G_LAW?0.45f:0.15f)+0.25f*mp_tr(t,MP_T_PERSUASION);
    if(best!=IT_NOWHERE&&x<push){
        c->act=IT_ACT_TALK;c->with=(uint8_t)best;
        if(again){const unsigned gold=CT_GIFT+(o->gold>70u&&mp_tr(t,MP_T_RISK)>0.5f?20u:0u);c->st=it_stmt(me,MP_S_OFFER,best,IT_NOWHERE,what,gold);c->st.role=(uint8_t)how;}
        else c->st=ct_pledge(me,MP_S_ASK_PLEDGE,what,how);
        return;}
    /* papers */
    const int nosy=o->goal==CT_G_SPY||(o->goal==CT_G_RUIN&&!o->letter);
    if(!o->letter&&o->goal==CT_G_RUIN&&!b->fallen[o->target]&&b->day&&o->gold>=CT_FORGE_PRICE&&mp_tr(t,MP_T_HONESTY)<0.55f&&v->spot<spots&&v->spot){
        unsigned eyes=0;for(unsigned i=0;i<v->n;i++)eyes+=i!=me&&v->at[i]!=IT_UNSEEN;
        if(!eyes){c->act=IT_ACT_USE;c->arg=CT_DO_FORGE;c->ticks=14;return;}}
    if((nosy&&x<0.9f)||(x<push+0.12f+0.25f*(1.0f-mp_tr(t,MP_T_HONESTY)))){
        if(v->spot<spots&&v->spot&&!it_find(v->mind,MP_F_SITE,-1,(int)me,(int)v->spot)){c->act=IT_ACT_USE;c->arg=CT_DO_SEARCH;c->ticks=(uint16_t)(nosy?7u:12u);return;}
        unsigned at=IT_NOWHERE,k=0;for(unsigned p=1;p<spots;p++)if(!it_find(v->mind,MP_F_SITE,-1,(int)me,(int)p)&&mp_rng_below(r,++k)==0u)at=p;
        if(at!=IT_NOWHERE){c->act=IT_ACT_GO;c->to=(uint8_t)at;return;}}
    const unsigned with=it_company(v,r,0);
    if(with!=IT_NOWHERE){
        c->act=IT_ACT_TALK;c->with=(uint8_t)with;
        const int pact=!b->bloc[me]&&!b->bloc[with]&&v->v.me->trust[with]>0.4f&&mp_tr(t,MP_T_LOYALTY)>0.45f;
        c->st=it_stmt(me,pact?MP_S_JOIN:MP_S_GREET,with,IT_NOWHERE,0,0);return;}
    c->act=IT_ACT_GO;c->to=(uint8_t)mp_rng_below(r,spots);
}
static void ct_tick(ItGame *s,const ItGround *g){
    CtCourt *c=&s->u.ct;(void)g;
    if(c->ending)return;
    if(c->pub.left&&--c->pub.left)return;
    const unsigned what=ct_today(&c->pub);
    if(what==CT_CROWN){
        unsigned left=0;for(unsigned k=0;k<c->pub.nclaim;k++)left+=!c->pub.fallen[c->pub.claimant[k]];
        if(!left){it_note(s,"Nobody is left who may claim the crown. The council rules on without a king.");ct_end(s);return;}
        it_meet(s,CT_M_CROWN,MP_NONE,MP_NONE,1);it_note(s,"The horns call to the %s. Today the crown is given!",it_spot_name(&g->p,0));}
    else{it_meet(s,CT_M_LAW,MP_NONE,what,1);it_note(s,"The horns call to the %s. The council votes on %s.",it_spot_name(&g->p,0),ct_law[what]);}
}
static void ct_speak(const ItView *v,MpRng *r,MpStmt *st){
    const unsigned me=v->v.me->self,x=v->meet_subject;const MpTraits *t=v->v.traits;const int shy=mp_rng_unit(r)>0.35f+0.6f*mp_tr(t,MP_T_CONFIDENCE);
    if(v->meet_kind==CT_M_TRIAL){
        if(me==x)*st=it_stmt(me,MP_S_DENY,MP_NONE,IT_NOWHERE,0,0);
        else if(me==v->meet_caller||(v->v.me->trust[x%MP_MAX]<-0.5f&&!shy))*st=it_stmt(me,MP_S_ACCUSE,x,IT_NOWHERE,0,0);
        else if(v->v.me->trust[x%MP_MAX]>0.6f)*st=it_stmt(me,MP_S_DEFEND,x,IT_NOWHERE,0,0);
        return;}
    if(shy)return;
    const CtSheet *o=(const CtSheet*)v->mine;
    if(v->meet_kind==CT_M_LAW)*st=ct_pledge(me,MP_S_PLEDGE,x,o->word[x%CT_LAWS]&&mp_tr(t,MP_T_DECEPTION)>0.5f?o->word[x%CT_LAWS]:ct_lawvote(v,x%CT_LAWS));
    else{const unsigned k=ct_choice(v);if(k<v->n&&k!=me)*st=ct_pledge(me,MP_S_PLEDGE,CT_CROWN,k+1u);else if(k==me)*st=it_stmt(me,MP_S_GREET,(me+1u)%v->n,IT_NOWHERE,0,0);}
}
static unsigned ct_vote(const ItView *v,MpRng *r){
    const CtBoard *b=(const CtBoard*)v->board;const CtSheet *o=(const CtSheet*)v->mine;const unsigned me=v->v.me->self,x=v->meet_subject;(void)r;
    if(v->meet_kind==CT_M_LAW)return ct_lawvote(v,x%CT_LAWS);
    if(v->meet_kind==CT_M_CROWN)return ct_choice(v);
    if(me==x)return CT_CLEAR;
    if(me==v->meet_caller||(o->goal==CT_G_RUIN&&o->target==x)||(o->fear==x+1u))return CT_GUILTY;
    if(o->goal==CT_G_MAKER&&o->target==x)return CT_CLEAR;
    float f=mp_prob(v->v.me->evil[x])-0.5f-0.28f*v->v.me->trust[x]+0.1f*v->v.me->trust[v->meet_caller%MP_MAX];
    if(b->bloc[me]&&b->bloc[me]==b->bloc[x])f-=0.35f*mp_tr(v->v.traits,MP_T_LOYALTY);
    if(o->goal==CT_G_CROWN&&ct_claims(b,x)>=0)f+=0.3f*(1.0f-mp_tr(v->v.traits,MP_T_HONESTY));
    return f>0.08f?CT_GUILTY:CT_CLEAR;
}
/* The votes are open: whoever was promised otherwise knows it now. */
static inline void ct_words_kept(ItGame *s,unsigned what){
    CtCourt *c=&s->u.ct;uint32_t liars=0;
    for(unsigned i=0;i<s->n;i++){
        ItMind *q=&s->mind[i];uint32_t done=0;
        for(unsigned k=it_ears(q);k-->0u;){                       /* the newest word of each counts */
            const MpStmt *e=&q->ear[(q->near_+k)%IT_EARS];
            if(q->nseen<IT_EARS)e=&q->ear[k];
            if(e->type!=MP_S_PLEDGE||e->night!=what||e->speaker>=s->n||done>>e->speaker&1u)continue;
            done|=1u<<e->speaker;
            const unsigned vote=s->meet.vote[e->speaker];
            if(vote==0xFFu||vote==(what==CT_CROWN?e->subject:e->value?CT_FOR:CT_NO)){q->m.trust[e->speaker]=mp_clampf(q->m.trust[e->speaker]+0.3f,-3,3);continue;}
            if(what==CT_CROWN&&c->pub.fallen[e->subject%IT_SEATS])continue;
            q->m.trust[e->speaker]=mp_clampf(q->m.trust[e->speaker]-1.4f,-3,3);it_fact(q,MP_F_LIE,it_hour(s),e->speaker,0,1u);liars|=1u<<e->speaker;s->stats.caught++;}
    }
    for(unsigned i=0;i<s->n;i++)if(liars>>i&1u){c->broken++;c->own[i].broke++;if(c->pub.standing[i])c->pub.standing[i]--;if(c->pub.weight[i]>1u&&!c->pub.standing[i])c->pub.weight[i]--;
        c->pub.bloc[i]=0;}
}
static void ct_verdict(ItGame *s,const ItGround *g){
    CtCourt *c=&s->u.ct;const unsigned kind=s->meet.kind,x=s->meet.subject,caller=s->meet.caller;char t[24],u[24];(void)g;
    if(kind==CT_M_TRIAL){
        const unsigned yes=ct_weigh(s,CT_GUILTY),no=ct_weigh(s,CT_CLEAR);it_meet_over(s);
        if(yes>no){c->pub.fallen[x]=1;c->pub.guilty++;c->pub.weight[x]=0;c->pub.standing[x]=0;c->pub.bloc[x]=0;it_note(s,"%s voices against %s. %s is judged, and has no voice here any more.",it_num(yes,t),it_num(no,u),it_name(s,x));}
        else{if(c->pub.standing[caller])c->pub.standing[caller]--;if(c->pub.weight[caller]>1u)c->pub.weight[caller]--;it_note(s,"%s voices for %s. %s goes free, and %s looks foolish.",it_num(no,t),it_name(s,x),it_name(s,x),it_name(s,caller));}
        for(unsigned i=0;i<s->n;i++)if(i==x&&i!=caller)s->mind[i].m.trust[caller]=-3;
        if(c->pub.left<40u)c->pub.left=40;
        return;}
    if(kind==CT_M_LAW){
        const unsigned law=x%CT_LAWS,yes=ct_weigh(s,CT_FOR),no=ct_weigh(s,CT_NO);
        if(yes>no)c->pub.passed|=(uint8_t)(1u<<law);else c->pub.failed|=(uint8_t)(1u<<law);
        ct_words_kept(s,law);it_meet_over(s);c->pub.day++;c->pub.left=ct_day_ticks(s);
        it_note(s,"%s for %s, %s against. %s",it_num(yes,t),ct_law[law],it_num(no,u),yes>no?"It is law.":"It falls.");
        for(unsigned i=0;i<s->n;i++){memset(c->own[i].asked,0,sizeof(c->own[i].asked));c->own[i].ask_by=0;}
        return;}
    unsigned best=0,top=0,tie=0;
    for(unsigned k=0;k<c->pub.nclaim;k++){const unsigned i=c->pub.claimant[k],w=c->pub.fallen[i]?0u:ct_weigh(s,i)*8u+c->pub.standing[i];if(w>top){top=w;best=i;tie=0;}else if(w&&w==top)tie=1;}
    ct_words_kept(s,CT_CROWN);
    if(!tie&&top>=8u){c->pub.crowned=(uint8_t)(best+1u);it_note(s,"%s voices! The crown goes to %s!",it_num(top/8u,t),it_name(s,best));}
    else it_note(s,"The voices are even. There will be no king this year.");
    ct_end(s);
}
/* ---- the player ---- */
enum {CT_A_NONE,CT_A_PAGE,CT_A_ASK_FOR,CT_A_ASK_NO,CT_A_CROWN,CT_A_GIFT,CT_A_PACT,CT_A_THREAT,CT_A_TALK,CT_A_YES,CT_A_REFUSE,CT_A_USE,CT_A_SAY,CT_A_VOTE};
static unsigned ct_menu(const ItGame *s,const ItGround *g,ItMenu *m){
    const CtCourt *c=&s->u.ct;const CtSheet *o=&c->own[0];const unsigned w=s->talk.seat,today=ct_today(&c->pub);char t[24];
    if(s->phase==IT_PH_MEET){
        if(w==IT_NOWHERE)return 0;
        const int vote=s->meet.step==IT_M_VOTE,a=vote?CT_A_VOTE:CT_A_SAY;
        if(s->meet.kind==CT_M_TRIAL){snprintf(m->text,sizeof(m->text),"%s: %s?",it_name(s,w),it_name(s,s->meet.subject));it_opt(m,"Guilty",(unsigned)a,CT_GUILTY);it_opt(m,"Innocent",(unsigned)a,CT_CLEAR);}
        else if(s->meet.kind==CT_M_LAW){snprintf(m->text,sizeof(m->text),"%s: On %s?",it_name(s,w),ct_law[s->meet.subject%CT_LAWS]);it_opt(m,"For",(unsigned)a,CT_FOR);it_opt(m,"Against",(unsigned)a,CT_NO);}
        else{snprintf(m->text,sizeof(m->text),"%s: Who shall it be?",it_name(s,w));for(unsigned k=0;k<c->pub.nclaim;k++)if(!c->pub.fallen[c->pub.claimant[k]])it_opt(m,it_name(s,c->pub.claimant[k]),(unsigned)a,c->pub.claimant[k]);}
        return m->n;}
    if(w!=IT_NOWHERE){
        if(o->ask_by==w+1u){
            if(o->ask_what==0xFFu)snprintf(m->text,sizeof(m->text),"%s: Do we have a pact?",it_name(s,w));
            else if(o->ask_what==CT_CROWN)snprintf(m->text,sizeof(m->text),"%s: The crown for %s?",it_name(s,w),it_name(s,o->ask_how-1u));
            else snprintf(m->text,sizeof(m->text),"%s: %s %s?%s%s",it_name(s,w),o->ask_how==CT_FOR?"For":"Against",ct_law[o->ask_what%CT_LAWS],o->ask_gold?" Gold: ":"",o->ask_gold?it_num(o->ask_gold,t):"");
            it_opt(m,"Yes",CT_A_YES,0);it_opt(m,"No",CT_A_REFUSE,0);return m->n;}
        switch(s->talk.page){
        case 1:snprintf(m->text,sizeof(m->text),"Your vote on %s:",ct_law[today%CT_LAWS]);it_opt(m,"For it",CT_A_ASK_FOR,today);it_opt(m,"Against it",CT_A_ASK_NO,today);it_opt(m,"Back",CT_A_PAGE,0);return m->n;
        case 2:snprintf(m->text,sizeof(m->text),"Your voice for the crown:");for(unsigned k=0;k<c->pub.nclaim;k++)if(!c->pub.fallen[c->pub.claimant[k]]&&c->pub.claimant[k]!=w)it_opt(m,it_name(s,c->pub.claimant[k]),CT_A_CROWN,c->pub.claimant[k]);it_opt(m,"Back",CT_A_PAGE,0);return m->n;
        case 3:snprintf(m->text,sizeof(m->text),"%s: Go on.",it_name(s,w));
            if(o->asked[w]&&o->gold>=CT_GIFT)it_opt(m,"Gold",CT_A_GIFT,CT_GIFT);
            if(o->letter==w+1u)it_opt(m,"Threaten",CT_A_THREAT,0);else it_opt(m,"Pact",CT_A_PACT,0);
            it_opt(m,"Gossip",CT_A_TALK,0);it_opt(m,"Back",CT_A_PAGE,0);return m->n;
        default:snprintf(m->text,sizeof(m->text),"%s, the %s: Yes?",it_name(s,w),ct_office[w%IT_SEATS]);
            if(today<CT_LAWS)it_opt(m,"Law",CT_A_PAGE,1);
            it_opt(m,"Crown",CT_A_PAGE,2);it_opt(m,"More",CT_A_PAGE,3);it_opt(m,"Leave",CT_A_NONE,0);return m->n;}}
    const unsigned at=s->talk.spot;
    snprintf(m->text,sizeof(m->text),"The %s.",it_spot_name(&g->p,at));
    if(!at){if(o->letter){snprintf(m->text,sizeof(m->text),"Read the letter about %s to the council?",it_name(s,o->letter-1u));it_opt(m,"Read it",CT_A_USE,CT_DO_TRIAL);}else return 0;}
    else{it_opt(m,"Search",CT_A_USE,CT_DO_SEARCH);if(o->goal==CT_G_RUIN&&!o->letter&&o->gold>=CT_FORGE_PRICE)it_opt(m,"Forge",CT_A_USE,CT_DO_FORGE);}
    it_opt(m,"Leave",CT_A_NONE,0);return m->n;
}
static void ct_choose(ItGame *s,const ItGround *g,unsigned act,unsigned arg){
    CtCourt *c=&s->u.ct;CtSheet *o=&c->own[0];const unsigned w=s->talk.seat;MpStmt st=it_stmt(0,MP_S_GREET,w,IT_NOWHERE,0,0);
    if(act==CT_A_PAGE){s->talk.page=(uint8_t)arg;return;}
    s->talk.seat=s->talk.spot=IT_NOWHERE;s->talk.page=0;
    if(act==CT_A_VOTE){s->in.vote=(uint8_t)arg;s->in.ready=1;return;}
    if(act==CT_A_SAY){
        if(s->meet.kind==CT_M_TRIAL)s->in.st=it_stmt(0,arg==CT_GUILTY?MP_S_ACCUSE:MP_S_DEFEND,s->meet.subject,IT_NOWHERE,0,0);
        else{const unsigned what=s->meet.kind==CT_M_LAW?s->meet.subject%CT_LAWS:CT_CROWN;const unsigned how=what==CT_CROWN?arg+1u:arg;s->in.st=ct_pledge(0,MP_S_PLEDGE,what,how);o->word[what]=(uint8_t)how;}
        s->in.ready=1;return;}
    if(s->phase!=IT_PH_PLAY)return;
    if(act==CT_A_USE){it_player_use(s,g,arg,arg==CT_DO_SEARCH?7u:arg==CT_DO_FORGE?14u:2u);return;}
    if(w>=s->n)return;
    if(act==CT_A_YES||act==CT_A_REFUSE){
        const unsigned what=o->ask_what,how=o->ask_how,gold=o->ask_gold;o->ask_by=0;
        if(what==0xFFu){if(act==CT_A_YES)ct_pact(s,0,w);(void)it_say(s,g,w,it_stmt(0,act==CT_A_YES?MP_S_YES:MP_S_NO,w,IT_NOWHERE,0,0));}
        else ct_answer(s,g,0,w,what,how,gold,act==CT_A_YES);
        return;}
    switch(act){
    case CT_A_ASK_FOR:st=ct_pledge(0,MP_S_ASK_PLEDGE,arg%CT_LAWS,CT_FOR);o->want=o->goal==CT_G_LAW?o->want:CT_FOR;c->own[0].given[w]=CT_FOR;break;
    case CT_A_ASK_NO:st=ct_pledge(0,MP_S_ASK_PLEDGE,arg%CT_LAWS,CT_NO);c->own[0].given[w]=CT_NO;break;
    case CT_A_CROWN:st=ct_pledge(0,MP_S_ASK_PLEDGE,CT_CROWN,arg+1u);c->own[0].given[w]=(uint8_t)(0x80u|(arg+1u));break;
    case CT_A_GIFT:case CT_A_THREAT:{                             /* for what was asked of them last */
        const unsigned k=o->given[w],crown=!k||k&0x80u;unsigned what=crown?CT_CROWN:ct_today(&c->pub),how=crown?(k?k&0x7Fu:o->goal==CT_G_CROWN?1u:o->goal==CT_G_MAKER?o->target+1u:c->pub.claimant[0]+1u):k;
        if(!crown&&what==CT_CROWN)return;
        st=it_stmt(0,act==CT_A_GIFT?MP_S_OFFER:MP_S_THREAT,w,IT_NOWHERE,what,act==CT_A_GIFT?arg:0u);st.role=(uint8_t)how;break;}
    case CT_A_PACT:st=it_stmt(0,MP_S_JOIN,w,IT_NOWHERE,0,0);break;
    case CT_A_TALK:break;
    default:return;}
    s->stats.talk++;(void)it_say(s,g,w,st);ct_tell(s,g,0,w,&st);
}
static void ct_status(const ItGame *s,const ItGround *g,char *out,size_t cap){
    const CtCourt *c=&s->u.ct;const unsigned d=ct_today(&c->pub);(void)g;
    if(s->phase==IT_PH_END)snprintf(out,cap,c->pub.crowned?"%s wears the crown":"No crown this year",it_name(s,c->pub.crowned-1u));
    else if(s->phase==IT_PH_MEET)snprintf(out,cap,s->meet.step==IT_M_VOTE?"Your vote: talk to somebody":s->meet.sent?"Your word: talk to somebody":"The council sits");
    else snprintf(out,cap,"Day %u/%u: %s in %us  Gold %u",c->pub.day+1u,c->pub.days,d<CT_LAWS?ct_law[d]:"the crown",(unsigned)c->pub.left*IT_TICK/60u,c->own[0].gold);
}
static void ct_journal(const ItGame *s,const ItGround *g,ItRow row,void *x){
    const CtCourt *c=&s->u.ct;const CtSheet *o=&c->own[0];const ItMind *q=&s->mind[0];char t[160];(void)g;
    if(o->goal==CT_G_MAKER)IT_R(IT_INK_YOU,"You want the crown for %s.",it_name(s,o->target));
    else if(o->goal==CT_G_RUIN)IT_R(IT_INK_YOU,"You want %s judged and cast down.",it_name(s,o->target));
    else if(o->goal==CT_G_LAW)IT_R(IT_INK_YOU,"You want %s to %s.",ct_law[o->target%CT_LAWS],o->want==CT_FOR?"pass":"fall");
    else if(o->goal==CT_G_WEALTH)IT_R(IT_INK_YOU,"You want to leave with %u gold.",CT_RICH);
    else IT_R(IT_INK_YOU,"%s",ct_roles[o->goal].blurb);
    IT_R(IT_INK_TEXT,"Your voice weighs %u. Gold %u.%s%s",c->pub.weight[0],o->gold,o->letter?" A letter about ":"",o->letter?it_name(s,o->letter-1u):"");
    if(s->end.over)IT_R(s->end.won?IT_INK_GOOD:IT_INK_BAD,s->end.won?"You got what you wanted.":"You did not get what you wanted.");
    IT_R(IT_INK_TITLE,"The council:");
    for(unsigned k=0;k<c->pub.nlaw;k++){const unsigned l=c->pub.law[k];IT_R(k==c->pub.day?IT_INK_TEXT:IT_INK_DIM,"  Day %u: %s%s",k+1u,ct_law[l],c->pub.passed>>l&1u?": passed":c->pub.failed>>l&1u?": fell":"");}
    IT_R(IT_INK_DIM,"  Day %u: the crown",c->pub.days);
    IT_R(IT_INK_TITLE,"The people:");
    for(unsigned i=1;i<s->n;i++){
        const int cl=ct_claims(&c->pub,i)>=0;
        if(s->end.over)IT_R(s->end.winners>>i&1u?IT_INK_GOOD:IT_INK_TEXT,"%s wanted: %s",it_name(s,i),ct_roles[c->own[i].goal].name);
        else if(c->pub.fallen[i])IT_R(IT_INK_DIM,"%s, the %s: judged",it_name(s,i),ct_office[i]);
        else IT_R(IT_INK_TEXT,"%s, the %s: weight %u%s",it_name(s,i),ct_office[i],c->pub.weight[i],cl?", claims the crown":"");
        if(c->pub.bloc[i]){char b[80];size_t n=0;b[0]=0;for(unsigned k=0;k<s->n;k++)if(k!=i&&c->pub.bloc[k]==c->pub.bloc[i]&&n<sizeof(b)-20u)n+=(size_t)snprintf(b+n,sizeof(b)-n,"%s%s",n?", ":"",it_name(s,k));if(n)IT_R(IT_INK_DIM,"  pact with %s",b);}
        for(unsigned e=0;e<it_ears(q);e++){const MpStmt *p=&q->ear[e];if(p->type!=MP_S_PLEDGE||p->speaker!=i)continue;
            if(p->night==CT_CROWN)IT_R(IT_INK_GOOD,"  promised the crown to %s",it_name(s,p->subject));
            else if(!((c->pub.passed|c->pub.failed)>>p->night&1u))IT_R(IT_INK_GOOD,"  promised: %s %s",p->value?"for":"against",ct_law[p->night%CT_LAWS]);}
        if(it_find(q,MP_F_LIE,-1,(int)i,-1))IT_R(IT_INK_BAD,"  broke a promise");
    }
}
static const void *ct_board(const ItGame *s){return &s->u.ct.pub;}
static const void *ct_sheet(const ItGame *s,unsigned who){return &s->u.ct.own[who];}
static const char *ct_mark(const ItGame *s,const ItGround *g,unsigned spot,unsigned *look){
    *look=!spot&&s->u.ct.own[0].letter?1u:it_find(&s->mind[0],MP_F_SITE,-1,0,(int)spot)?2u:0u;return it_spot_name(&g->p,spot);
}
static const ItRules ct_rules={&ct_ruleset,6,10,ct_setup,ct_tick,ct_decide,ct_use,ct_tell,ct_speak,ct_vote,ct_verdict,ct_menu,ct_choose,ct_status,ct_journal,ct_board,ct_sheet,ct_mark};
#endif
