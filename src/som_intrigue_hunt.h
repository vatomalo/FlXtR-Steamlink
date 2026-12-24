#ifndef FLXTR_SOM_INTRIGUE_HUNT_H
#define FLXTR_SOM_INTRIGUE_HUNT_H
/* Treasure Hunters. An old place opens for a short while. Each hunter has a
 * scrap of map that tells what lies at some of the sites. Two chests take
 * two people to open, one waits for a lever. What is found must be carried
 * out through the gate before it shuts, and a full bag makes slow feet.
 * What others found is known only to those who saw it; what they tell may
 * be true. */
#include "som_intrigue.h"

enum {TH_HUNTER,TH_ROLES};
enum {TH_E_NONE,TH_E_ALL,TH_E_SHUT,TH_E_EMPTY,TH_ENDINGS};
static const char *const th_ending_name[TH_ENDINGS]={"open","all got out","some were shut in","nobody got out with anything"};
static const MpRoleInfo th_roles[TH_ROLES]={{"hunter",MP_FAC_NEUTRAL,0,0,0,0,"Take what you can carry, and be out in time."}};
static const char *const th_groups[1]={"a hunter"};
static const MpRuleset th_ruleset={th_roles,TH_ROLES,th_groups,1};
enum {TH_DO_OPEN=1,TH_DO_LEVER,TH_DO_OUT,TH_DO_TRAP=0x81,TH_DO_ROB=0xC0};
static const char *th_find_name(unsigned worth){
    static const char *const n[10]={"nothing","a bent spoon","a string of beads","a silver cup","a purse of old gold","a carved idol","a bell of pure silver","a sword of the old kings","a crown of sea pearls","the heart of the mountain"};
    return n[worth>9u?9u:worth];
}
static int th_setup(ItGame *s,const ItGround *g){
    ThHunt *h=&s->u.th;MpRng r={s->seed^0x7EA5ull};const unsigned spots=g->p.n;uint8_t role[IT_SEATS]={0};memset(h,0,sizeof(*h));
    uint8_t o[IT_SPOTS];for(unsigned i=0;i<spots;i++)o[i]=(uint8_t)i;
    for(unsigned i=spots-1u;i>1u;i--){const unsigned j=1u+mp_rng_below(&r,i);const uint8_t t=o[i];o[i]=o[j];o[j]=t;}
    static const uint8_t worth[IT_SPOTS]={0,9,8,7,6,5,4,4,3,2,1,0};
    for(unsigned i=1;i<spots;i++){h->worth[o[i]]=worth[i];h->pub.lock[o[i]]=(uint8_t)(i==1u||i==3u?1u:i==2u?2u:0u);}
    h->pub.lever=o[spots-1u];h->worth[h->pub.lever]=0;
    for(unsigned i=0;i<s->n;i++){
        ThSheet *q=&h->own[i];q->trap=1;
        q->worth[h->pub.lever]=1;q->worth[0]=1;
        for(unsigned k=0;k<(i?3u+s->difficulty:6u-s->difficulty);k++){const unsigned p=1u+mp_rng_below(&r,spots-1u);q->worth[p]=(uint8_t)(h->worth[p]+1u);}
    }
    it_deal(s,role);
    for(unsigned i=0;i<s->n;i++)for(unsigned k=0;k<s->n;k++)if(k!=i)s->mind[i].m.trust[k]=(mp_rng_unit(&r)-0.4f)*1.4f;
    static const uint16_t sec[IT_LENGTHS]={80,110,150};s->limit=(uint32_t)sec[s->length%IT_LENGTHS]*60u/IT_TICK;
    it_note(s,"The old gate stands open, but not for long. Take what you find; be at the %s in time.",it_spot_name(&g->p,0));
    unsigned best=0;for(unsigned p=1;p<spots;p++)if(h->own[0].worth[p]>h->own[0].worth[best])best=p;
    it_note(s,"Your scrap of map: at the %s lies %s.",it_spot_name(&g->p,best),th_find_name(h->own[0].worth[best]-1u));
    it_note(s,"Two of the chests need two people. One waits for the lever at the %s.",it_spot_name(&g->p,h->pub.lever));
    return 1;
}
static inline void th_end(ItGame *s){
    ThHunt *h=&s->u.th;unsigned top=0,home=0,better=0;uint32_t w=0;
    for(unsigned i=0;i<s->n;i++){home+=h->pub.home[i]!=0;if(h->pub.home[i]&&h->pot[i]>top)top=h->pot[i];}
    for(unsigned i=0;i<s->n;i++)if(top&&h->pub.home[i]&&h->pot[i]==top)w|=1u<<i;
    for(unsigned i=1;i<s->n;i++){better+=h->pot[i]>h->pot[0];
        if(h->own[0].betrayed==i+1u)s->end.regard[i]=-20;else if(h->own[i].ally==1u)s->end.regard[i]=8;}
    h->ending=(uint8_t)(!top?TH_E_EMPTY:home==s->n?TH_E_ALL:TH_E_SHUT);
    const unsigned mine=h->pub.home[0]?h->pot[0]:0u;
    it_over(s,top?0u:1u,w,w&1u?3u:mine&&better==1u?2u:mine?1u:0u,mine*10u+(w&1u?40u:0u));
    char t[24];unsigned k=0;while(k<s->n&&!(w>>k&1u))k++;
    if(top)it_note(s,"The gate falls shut. The best find of the day, worth %s, is %s%s.",it_num(top,t),k?"with ":"yours",k?it_name(s,k):"");
    else it_note(s,"The gate falls shut. Nobody brought anything out.");
}
static inline void th_break(ItGame *s,unsigned who){
    ThHunt *h=&s->u.th;const unsigned a=h->own[who].ally;if(!a)return;
    h->own[who].ally=h->own[who].plan=0;h->own[a-1u].ally=h->own[a-1u].plan=0;
}
static inline void th_take(ItGame *s,unsigned who,unsigned worth){
    ThSheet *o=&s->u.th.own[who];o->load=(uint8_t)(o->load+worth);o->items++;s->body[who].carry=o->items>3u?3u:o->items;
}
static void th_use(ItGame *s,const ItGround *g,unsigned who,unsigned arg){
    ThHunt *h=&s->u.th;ThSheet *o=&h->own[who];const unsigned at=s->body[who].to;char t[24];
    if(arg>=TH_DO_ROB){
        const unsigned x=arg-TH_DO_ROB;
        if(x>=s->n||x==who||s->body[x].out||abs((int)s->body[x].x-s->body[who].x)+abs((int)s->body[x].y-s->body[who].y)>4)return;
        ThSheet *v=&h->own[x];const int friend_=o->ally==x+1u;
        const float a=mp_tr(&s->seat[who].traits,MP_T_AGGRESSION)+mp_tr(&s->seat[who].traits,MP_T_COURAGE),d=mp_tr(&s->seat[x].traits,MP_T_COURAGE)+mp_tr(&s->seat[x].traits,MP_T_SUSPICION);
        const int ok=v->load&&mp_rng_unit(&s->rng)<(friend_?0.85f:0.45f+0.25f*(a-d));
        o->robbed++;if(friend_){v->betrayed=(uint8_t)(who+1u);th_break(s,who);}
        if(ok){const unsigned take=(v->load+1u)/2u;v->load=(uint8_t)(v->load-take);if(v->items)v->items--;s->body[x].carry=v->items>3u?3u:v->items;th_take(s,who,take);v->stun=8;h->thefts++;s->stats.goals++;}
        else{o->stun=18;}
        s->mind[x].m.trust[who]=-3;mp_nudge(&s->mind[x].m,&s->seat[x].traits,who,3.0f);
        for(unsigned i=0;i<s->n;i++)if(i!=who&&i!=x&&!s->body[i].out&&it_sees(&g->p,s->body[i].x,s->body[i].y,s->body[who].x,s->body[who].y))s->mind[i].m.trust[who]=mp_clampf(s->mind[i].m.trust[who]-1.5f,-3,3);
        if(!who)it_note(s,ok?"Half of what %s carried is yours now.":"%s was ready for you. You see stars.",it_name(s,x));
        if(!x)it_note(s,ok?"%s tears at your bag and is gone with half of it!":"%s reached for your bag, and got your elbow.",it_name(s,who));
        return;}
    switch(arg){
    case TH_DO_OPEN:{
        if(!at)return;
        if(h->open[at]){o->open[at]=1;if(!who)it_note(s,"Empty. Somebody was here before you.");
            for(unsigned e=0;e<it_ears(&s->mind[who]);e++){const MpStmt *k=&s->mind[who].ear[e];if(k->type==MP_S_SITE&&k->subject2==at&&k->value>=4u)s->mind[who].m.trust[k->speaker]-=0.1f;}
            return;}
        unsigned mate=IT_NOWHERE;
        if(h->pub.lock[at]==1u){
            if(o->ally&&!s->body[o->ally-1u].out&&g->far[at][IT_CELL(s->body[o->ally-1u].x,s->body[o->ally-1u].y)]<=4u)mate=o->ally-1u;
            else{if(!who)it_note(s,"The lid is too heavy for one. You need a partner here.");return;}}
        if(h->pub.lock[at]==2u&&!h->pub.lever_down){if(!who)it_note(s,"Iron bars. Somewhere there must be a lever.");return;}
        if(h->trap[at]&&h->trap[at]!=who+1u){const unsigned x=h->trap[at]-1u;h->trap[at]=0;o->stun=20;if(!who)it_note(s,"A snare! Somebody left this for you.");if(!x)it_note(s,"A cry from afar: your snare caught %s.",it_name(s,who));return;}
        const unsigned worth=h->worth[at];h->open[at]=1;s->stats.goals++;
        for(unsigned i=0;i<s->n;i++)if(!s->body[i].out&&it_sees(&g->p,s->body[i].x,s->body[i].y,g->p.spot[at].x,g->p.spot[at].y))h->own[i].open[at]=1;
        /* was it as they said? */
        for(unsigned i=0;i<s->n;i++)if(i==who||i==mate)for(unsigned e=0;e<it_ears(&s->mind[i]);e++){const MpStmt *k=&s->mind[i].ear[e];
            if(k->type!=MP_S_SITE||k->subject2!=at||k->speaker>=s->n)continue;
            const int d=(int)k->value-(int)worth;
            if(d>=3||d<=-3){s->mind[i].m.trust[k->speaker]=mp_clampf(s->mind[i].m.trust[k->speaker]-1.6f,-3,3);it_fact(&s->mind[i],MP_F_LIE,it_hour(s),k->speaker,at,1u);s->stats.caught++;}
            else s->mind[i].m.trust[k->speaker]=mp_clampf(s->mind[i].m.trust[k->speaker]+0.6f,-3,3);}
        if(mate!=IT_NOWHERE){const unsigned half=worth/2u;h->shared++;th_take(s,who,worth-half);th_take(s,mate,half);o->plan=h->own[mate].plan=0;
            if(!who||!mate)it_note(s,"Together! The lid moves: %s. You share it with %s.",th_find_name(worth),it_name(s,who?who:mate));}
        else if(worth){th_take(s,who,worth);if(!who)it_note(s,"You found %s! Worth %s.",th_find_name(worth),it_num(worth,t));}
        else if(!who)it_note(s,"Nothing but dust.");
        break;}
    case TH_DO_LEVER:if(at==h->pub.lever&&!h->pub.lever_down){h->pub.lever_down=1;s->stats.goals++;it_note(s,"A rumble goes through the walls. Somewhere bars slide up.");}break;
    case TH_DO_TRAP:if(at&&o->trap&&!h->open[at]&&!h->trap[at]){o->trap=0;h->trap[at]=(uint8_t)(who+1u);if(!who)it_note(s,"A cord, a bent branch. Whoever opens this will regret it.");}break;
    case TH_DO_OUT:if(!at){h->pub.home[who]=1;h->pot[who]=o->load;s->body[who].out=IT_FREE;s->stats.goals++;if(!who)it_note(s,"You are out, with finds worth %s.",it_num(o->load,t));}break;
    default:break;}
}
static void th_tick(ItGame *s,const ItGround *g){
    ThHunt *h=&s->u.th;unsigned in=0;
    if(h->ending)return;
    for(unsigned i=0;i<s->n;i++){in+=!s->body[i].out;if(h->own[i].stun)h->own[i].stun--;}
    if(!in||s->tick>=s->limit){th_end(s);return;}
    if(s->tick+110u==s->limit)it_note(s,"Stones fall from the arch. The gate will not hold much longer!");
    if(s->tick%4u==0u)for(unsigned i=0;i<s->n;i++)if(!s->body[i].out){const unsigned at=it_spot_at(g,IT_CELL(s->body[i].x,s->body[i].y));if(at<g->p.n&&h->open[at])h->own[i].open[at]=1;}      /* an open lid is seen */
}
/* What a seat believes a site holds: its own map, what it saw, what it was
 * told and by whom. */
static inline float th_guess(const ItView *v,unsigned p){
    const ThSheet *o=(const ThSheet*)v->mine;
    if(!p||o->open[p])return 0;
    if(o->worth[p])return (float)(o->worth[p]-1u);
    float sum=3.3f,w=1.0f;
    for(unsigned e=0;e<it_ears(v->mind);e++){const MpStmt *k=&v->mind->ear[e];if(k->type!=MP_S_SITE||k->subject2!=p||k->speaker>=v->n)continue;
        const float c=2.2f*mp_cred(v->v.me,k->speaker)+(o->ally==k->speaker+1u?1.0f:0.0f);if(c>0){sum+=c*(float)k->value;w+=c;}}
    return sum/w;
}
/* What it tells about a site: to a friend the truth, to a rival whatever
 * keeps that one away from the best. */
static inline MpStmt th_told(const ItView *v,MpRng *r,unsigned to,int *lie){
    const ThSheet *o=(const ThSheet*)v->mine;const MpTraits *t=v->v.traits;unsigned p=IT_NOWHERE,n=0,best=0;float top=-1;
    for(unsigned k=1;k<v->g->p.n;k++)if(o->worth[k]&&k!=0u){
        if(mp_rng_below(r,++n)==0u)p=k;
        const float w=o->open[k]?0.0f:(float)(o->worth[k]-1u);if(w>top){top=w;best=k;}}
    *lie=0;if(p==IT_NOWHERE)return it_stmt(v->v.me->self,MP_S_SILENT,MP_NONE,IT_NOWHERE,0,0);
    unsigned worth=o->open[p]?0u:o->worth[p]-1u;
    if(o->ally!=to+1u&&mp_rng_unit(r)<0.75f*mp_tr(t,MP_T_DECEPTION)-0.25f*mp_tr(t,MP_T_HONESTY)-0.15f*v->v.me->trust[to]){
        if(mp_rng_below(r,2)){p=best;worth=0;}else worth=worth<4u?7u:0u;
        *lie=1;}
    else if(o->ally==to+1u&&best){p=best;worth=o->open[p]?0u:o->worth[p]-1u;}
    return it_stmt(v->v.me->self,MP_S_SITE,MP_NONE,p,0,worth);
}
static inline unsigned th_heavy(const ItView *v){           /* the chest for two it would go for, + 1 */
    const ThBoard *b=(const ThBoard*)v->board;unsigned best=0;float f=1.5f;
    for(unsigned p=1;p<v->g->p.n;p++)if(b->lock[p]==1u){const float w=th_guess(v,p);if(w>f){f=w;best=p+1u;}}
    return best;
}
static inline int th_joins(const ItView *v,unsigned from,MpRng *r){
    const ThSheet *o=(const ThSheet*)v->mine;const MpTraits *t=v->v.traits;
    return !o->ally&&v->v.me->trust[from]+0.9f*mp_tr(t,MP_T_EMPATHY)+0.5f*mp_tr(t,MP_T_LOYALTY)-0.9f*mp_tr(t,MP_T_INDEPENDENCE)-0.5f*mp_tr(t,MP_T_SUSPICION)+0.6f*mp_rng_unit(r)>0.25f;
}
static inline void th_pact(ItGame *s,unsigned a,unsigned b,unsigned plan){
    ThHunt *h=&s->u.th;h->own[a].ally=(uint8_t)(b+1u);h->own[b].ally=(uint8_t)(a+1u);h->own[a].plan=h->own[b].plan=(uint8_t)plan;h->pacts++;
}
static void th_tell(ItGame *s,const ItGround *g,unsigned from,unsigned to,const MpStmt *st){
    ItMind *q=&s->mind[to];MpRng *r=&q->m.rng;ItView v;ThSheet *o=&s->u.th.own[to];
    if(s->seat[to].human){if(st->type==MP_S_JOIN){o->ask_by=(uint8_t)(from+1u);o->ask_plan=st->night;}return;}
    it_view(s,g,to,&v);
    if(st->type==MP_S_ASK_SITE){
        if(q->m.trust[from]<-0.8f&&mp_rng_below(r,2)){(void)it_say(s,g,from,it_stmt(to,MP_S_NO,from,IT_NOWHERE,0,0));return;}
        int lie;const MpStmt a=th_told(&v,r,from,&lie);if(lie){s->stats.lies++;s->stats.by_lie[to]++;q->m.lied=1;}(void)it_say(s,g,from,a);
        /* and wants something for it */
        if(!s->seat[from].human){ItView w;it_view(s,g,from,&w);const MpStmt b=th_told(&w,&s->mind[from].m.rng,to,&lie);if(lie){s->stats.lies++;s->stats.by_lie[from]++;s->mind[from].m.lied=1;}(void)it_say(s,g,to,b);}
    }else if(st->type==MP_S_JOIN){
        const int yes=!s->u.th.own[from].ally&&th_joins(&v,from,r);
        if(yes)th_pact(s,from,to,st->night?st->night:th_heavy(&v));
        (void)it_say(s,g,from,it_stmt(to,yes?MP_S_YES:MP_S_NO,from,IT_NOWHERE,0,0));
    }else if(st->type==MP_S_PART&&o->ally==from+1u)th_break(s,to);
}
static void th_decide(const ItView *v,MpRng *r,ItChoice *c){
    const ThBoard *b=(const ThBoard*)v->board;const ThSheet *o=(const ThSheet*)v->mine;const MpTraits *t=v->v.traits;
    const unsigned me=v->v.me->self,here=IT_CELL(v->self->x,v->self->y),spots=v->g->p.n,left=v->limit-v->tick;
#define TH_AT(P,ARG,TICKS) do{if(v->spot==(P)){c->act=IT_ACT_USE;c->arg=(uint8_t)(ARG);c->ticks=(uint16_t)(TICKS);}else{c->act=IT_ACT_GO;c->to=(uint8_t)(P);}return;}while(0)
    if(o->stun){c->act=IT_ACT_WAIT;c->ticks=o->stun;return;}
    const float way=(float)v->g->far[0][here]*(o->items>2u?1.7f:1.25f)+4.0f+70.0f*mp_tr(t,MP_T_CAUTION)*(o->load?1.0f:0.3f);
    if((float)left<way)TH_AT(0u,TH_DO_OUT,2);
    /* somebody with a bag, and nobody else about */
    unsigned eyes=0,x=IT_NOWHERE;for(unsigned i=0;i<v->n;i++)if(i!=me&&v->at[i]!=IT_UNSEEN){eyes++;x=i;}
    const int rogue=mp_tr(t,MP_T_AGGRESSION)+0.5f*mp_tr(t,MP_T_RISK)-0.7f*mp_tr(t,MP_T_HONESTY)>0.42f;
    if(eyes==1u&&v->spot<spots&&v->at[x]==v->spot&&rogue&&o->robbed<2u&&v->tick>150u&&
       (o->ally!=x+1u||mp_tr(t,MP_T_LOYALTY)<0.4f)&&mp_rng_unit(r)<0.5f){c->act=IT_ACT_USE;c->arg=(uint8_t)(TH_DO_ROB+x);c->ticks=2;return;}
    if(o->ally&&o->plan){                                      /* the chest for two: be there, wait a little */
        const unsigned p=o->plan-1u,a=o->ally-1u;
        if(p<spots&&!o->open[p]&&v->in[a]){
            if(v->spot==p){if(v->at[a]==p){c->act=IT_ACT_USE;c->arg=TH_DO_OPEN;c->ticks=6;return;}if(mp_rng_below(r,10)){c->act=IT_ACT_WAIT;c->ticks=6;return;}}
            else{c->act=IT_ACT_GO;c->to=(uint8_t)p;return;}}
    }
    const unsigned with=it_company(v,r,0);const float say=mp_rng_unit(r);
    if(with!=IT_NOWHERE&&say<0.16f+0.22f*mp_tr(t,MP_T_CONFIDENCE)){
        unsigned asked=0;for(unsigned e=0;e<it_ears(v->mind);e++)asked+=v->mind->ear[e].speaker==with&&(v->mind->ear[e].type==MP_S_SITE||v->mind->ear[e].type==MP_S_NO);
        const unsigned heavy=th_heavy(v);
        if(!o->ally&&heavy&&v->v.me->trust[with]+mp_tr(t,MP_T_EMPATHY)-mp_tr(t,MP_T_INDEPENDENCE)>-0.1f&&asked<3u){c->act=IT_ACT_TALK;c->with=(uint8_t)with;c->st=it_stmt(me,MP_S_JOIN,with,IT_NOWHERE,heavy,0);return;}
        if(asked<2u){c->act=IT_ACT_TALK;c->with=(uint8_t)with;c->st=it_stmt(me,MP_S_ASK_SITE,with,IT_NOWHERE,0,0);return;}
    }
    /* the best for the way it costs, as far as it knows */
    unsigned best=IT_NOWHERE,rich=0;float f=0.045f;
    for(unsigned p=1;p<spots;p++){
        float w=th_guess(v,p);
        if(b->lock[p]==1u)w*=0.0f;
        if(b->lock[p]==2u&&!b->lever_down){if(w>3.0f)rich=1;w=0;}
        if(w<=0)continue;
        w=w/((float)v->g->far[p][here]+9.0f)*(0.8f+0.4f*mp_rng_unit(r));
        if(w>f){f=w;best=p;}}
    if(!b->lever_down&&(rich||best==IT_NOWHERE)&&3.5f/((float)v->g->far[b->lever][here]+12.0f)>f)TH_AT(b->lever,TH_DO_LEVER,5);
    if(best!=IT_NOWHERE){
        if(v->spot==best&&o->trap&&eyes==0u&&o->worth[best]==1u&&mp_tr(t,MP_T_DECEPTION)>0.45f){c->act=IT_ACT_USE;c->arg=TH_DO_TRAP;c->ticks=6;return;}
        TH_AT(best,TH_DO_OPEN,8);}
    if(o->trap&&eyes==0u&&v->spot<spots&&v->spot&&!o->open[v->spot]&&b->lock[v->spot]&&mp_tr(t,MP_T_DECEPTION)>0.5f){c->act=IT_ACT_USE;c->arg=TH_DO_TRAP;c->ticks=6;return;}
    if(!o->load&&left>200u){c->act=IT_ACT_GO;c->to=(uint8_t)(1u+mp_rng_below(r,spots-1u));return;}
    TH_AT(0u,TH_DO_OUT,2);
#undef TH_AT
}
static void th_speak(const ItView *v,MpRng *r,MpStmt *st){(void)v;(void)r;(void)st;}      /* hunters hold no meetings */
static unsigned th_vote(const ItView *v,MpRng *r){(void)v;(void)r;return 0xFFu;}
static void th_verdict(ItGame *s,const ItGround *g){(void)g;it_meet_over(s);}
/* ---- the player ---- */
enum {TH_A_NONE,TH_A_USE,TH_A_ASK,TH_A_JOIN,TH_A_PART,TH_A_YES,TH_A_NO};
static unsigned th_menu(const ItGame *s,const ItGround *g,ItMenu *m){
    const ThHunt *h=&s->u.th;const ThSheet *o=&h->own[0];const unsigned w=s->talk.seat,at=s->talk.spot;
    if(s->body[0].out)return 0;
    if(w!=IT_NOWHERE){
        if(o->ask_by==w+1u){snprintf(m->text,sizeof(m->text),"%s: Partners? We share the heavy chests.",it_name(s,w));it_opt(m,"Yes",TH_A_YES,0);it_opt(m,"No",TH_A_NO,0);return m->n;}
        snprintf(m->text,sizeof(m->text),"%s: %s",it_name(s,w),s->body[w].carry?"Do not look at my bag.":"Any luck?");
        it_opt(m,"Ask",TH_A_ASK,0);it_opt(m,o->ally==w+1u?"Part":"Join",o->ally==w+1u?TH_A_PART:TH_A_JOIN,0);
        if(s->body[w].carry)it_opt(m,"Rob",TH_A_USE,TH_DO_ROB+w);
        it_opt(m,"Leave",TH_A_NONE,0);return m->n;}
    snprintf(m->text,sizeof(m->text),"The %s.",it_spot_name(&g->p,at));
    if(!at)it_opt(m,"Go out",TH_A_USE,TH_DO_OUT);
    else if(at==h->pub.lever){if(!h->pub.lever_down)it_opt(m,"Pull",TH_A_USE,TH_DO_LEVER);else return 0;}
    else{if(o->open[at])return 0;it_opt(m,"Open",TH_A_USE,TH_DO_OPEN);if(o->trap)it_opt(m,"Snare",TH_A_USE,TH_DO_TRAP);}
    it_opt(m,"Leave",TH_A_NONE,0);return m->n;
}
static void th_choose(ItGame *s,const ItGround *g,unsigned act,unsigned arg){
    ThHunt *h=&s->u.th;ThSheet *o=&h->own[0];const unsigned w=s->talk.seat,at=s->talk.spot;
    s->talk.seat=s->talk.spot=IT_NOWHERE;
    if(s->phase!=IT_PH_PLAY||s->body[0].out)return;
    if(act==TH_A_USE){
        if(o->stun){it_note(s,"Your head still spins.");return;}
        (void)at;it_player_use(s,g,arg,arg==TH_DO_OPEN?8u:arg==TH_DO_LEVER?5u:arg==TH_DO_TRAP?6u:2u);return;}
    if(w>=s->n)return;
    if(act==TH_A_YES||act==TH_A_NO){const unsigned plan=o->ask_plan;o->ask_by=0;if(act==TH_A_YES&&!h->own[w].ally&&!o->ally)th_pact(s,0,w,plan);
        (void)it_say(s,g,w,it_stmt(0,act==TH_A_YES?MP_S_YES:MP_S_NO,w,IT_NOWHERE,0,0));
        if(act==TH_A_YES&&plan)it_note(s,"%s goes ahead to the %s.",it_name(s,w),it_spot_name(&g->p,plan-1u));
        return;}
    MpStmt st;
    if(act==TH_A_ASK)st=it_stmt(0,MP_S_ASK_SITE,w,IT_NOWHERE,0,0);
    else if(act==TH_A_JOIN){unsigned plan=0;float f=-1;ItView v;it_view(s,g,0,&v);for(unsigned p=1;p<g->p.n;p++)if(h->pub.lock[p]==1u&&!o->open[p]){const float k=th_guess(&v,p);if(k>f){f=k;plan=p+1u;}}
        st=it_stmt(0,MP_S_JOIN,w,IT_NOWHERE,plan,0);}
    else if(act==TH_A_PART)st=it_stmt(0,MP_S_PART,w,IT_NOWHERE,0,0);
    else return;
    s->stats.talk++;(void)it_say(s,g,w,st);th_tell(s,g,0,w,&st);
    if(act==TH_A_JOIN&&o->ally==w+1u&&o->plan)it_note(s,"Meet %s at the %s, and open it together.",it_name(s,w),it_spot_name(&g->p,o->plan-1u));
}
static void th_status(const ItGame *s,const ItGround *g,char *out,size_t cap){
    const ThHunt *h=&s->u.th;const unsigned sec=(unsigned)((s->limit>s->tick?s->limit-s->tick:0u)*IT_TICK/60u);(void)g;
    if(s->phase==IT_PH_END)snprintf(out,cap,"The gate is shut. You brought out %u",h->pub.home[0]?h->pot[0]:0u);
    else if(s->body[0].out)snprintf(out,cap,"You are out with %u. The others follow",h->pot[0]);
    else snprintf(out,cap,"Gate shuts in %u:%02u  Bag %u%s%s",sec/60u,sec%60u,h->own[0].load,h->own[0].ally?"  With ":"",h->own[0].ally?it_name(s,h->own[0].ally-1u):"");
}
static void th_journal(const ItGame *s,const ItGround *g,ItRow row,void *x){
    const ThHunt *h=&s->u.th;const ThSheet *o=&h->own[0];const ItMind *q=&s->mind[0];char t[160];
    IT_R(IT_INK_YOU,"Your bag: worth %u, %u finds.",o->load,o->items);
    if(s->end.over){IT_R(IT_INK_TITLE,"Brought out:");for(unsigned i=0;i<s->n;i++)IT_R(s->end.winners>>i&1u?IT_INK_GOOD:h->pub.home[i]?IT_INK_TEXT:IT_INK_DIM,"  %s: %s%u",it_name(s,i),h->pub.home[i]?"":"shut in, lost ",h->pub.home[i]?h->pot[i]:h->own[i].load);}
    IT_R(IT_INK_TITLE,"The sites:");
    for(unsigned p=1;p<g->p.n;p++){
        const char *lock=h->pub.lock[p]==1u?" (needs two)":h->pub.lock[p]==2u?h->pub.lever_down?" (bars are up)":" (barred)":"";
        if(p==h->pub.lever)IT_R(h->pub.lever_down?IT_INK_DIM:IT_INK_TEXT,"  %s: a lever%s",it_spot_name(&g->p,p),h->pub.lever_down?", pulled":"");
        else if(o->open[p])IT_R(IT_INK_DIM,"  %s: empty",it_spot_name(&g->p,p));
        else if(o->worth[p])IT_R(IT_INK_GOOD,"  %s: %s, %u%s",it_spot_name(&g->p,p),th_find_name(o->worth[p]-1u),o->worth[p]-1u,lock);
        else IT_R(IT_INK_TEXT,"  %s: unknown%s",it_spot_name(&g->p,p),lock);
        for(unsigned e=0;e<it_ears(q);e++)if(q->ear[e].type==MP_S_SITE&&q->ear[e].subject2==p&&!o->open[p])IT_R(IT_INK_DIM,"    %s says: %s",it_name(s,q->ear[e].speaker),!q->ear[e].value?"nothing":q->ear[e].value>=4u?"a prize":"something");}
    IT_R(IT_INK_TITLE,"The hunters:");
    for(unsigned i=1;i<s->n;i++)IT_R(it_find(q,MP_F_LIE,-1,(int)i,-1)?IT_INK_BAD:IT_INK_TEXT,"  %s%s%s",it_name(s,i),o->ally==i+1u?", your partner":h->pub.home[i]?", gone home":"",it_find(q,MP_F_LIE,-1,(int)i,-1)?", told you a lie":"");
}
static const void *th_board(const ItGame *s){return &s->u.th.pub;}
static const void *th_sheet(const ItGame *s,unsigned who){return &s->u.th.own[who];}
static const char *th_mark(const ItGame *s,const ItGround *g,unsigned spot,unsigned *look){
    const ThHunt *h=&s->u.th;const ThSheet *o=&h->own[0];*look=!spot?(s->limit<s->tick+140u?1u:0u):o->open[spot]?2u:o->worth[spot]>4u||o->plan==spot+1u?1u:0u;return it_spot_name(&g->p,spot);
}
static const ItRules th_rules={&th_ruleset,4,8,th_setup,th_tick,th_decide,th_use,th_tell,th_speak,th_vote,th_verdict,th_menu,th_choose,th_status,th_journal,th_board,th_sheet,th_mark};
#endif
