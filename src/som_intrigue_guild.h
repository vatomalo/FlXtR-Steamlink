#ifndef FLXTR_SOM_INTRIGUE_GUILD_H
#define FLXTR_SOM_INTRIGUE_GUILD_H
/* The Impostor's Guild. A crew keeps a place alive: each has work of their
 * own at several posts, and a small private errand nobody else is told of.
 * One or two among them break what the others mend and strike whoever is
 * alone. A smuggler wants neither: three parcels to the hall, unseen.
 *
 *   work       at the posts; the sum is on the wall for all to see
 *   breakage   a broken post stops work there and wears the place down
 *   the log    a warden alone may read who used a post last
 *   the bell   once each: everybody to the hall, words, then a vote
 *   the end    the work done, the saboteurs sent away, a flight when the
 *              place gives in, or the saboteurs in the majority */
#include "som_intrigue.h"

enum {GD_WORKER,GD_ENGINEER,GD_WARDEN,GD_SABOTEUR,GD_SMUGGLER,GD_ROLES};
enum {GD_E_NONE,GD_E_WORK,GD_E_CLEAN,GD_E_FLIGHT,GD_E_LOST,GD_E_TAKEN,GD_E_UNFINISHED,GD_ENDINGS};
static const char *const gd_ending_name[GD_ENDINGS]={"open","the work done","the saboteurs found","escaped","the place lost","taken over","unfinished"};
static const MpRoleInfo gd_roles[GD_ROLES]={
    {"worker",MP_FAC_TOWN,0,0,0,0,"Do your work, watch the others."},{"engineer",MP_FAC_TOWN,1,0,1,1,"You mend in half the time."},
    {"warden",MP_FAC_TOWN,1,0,1,1,"You may read the log at a post."},{"saboteur",MP_FAC_HOSTILE,1,1,0,0,"Break what they mend. Do not be seen."},
    {"smuggler",MP_FAC_NEUTRAL,1,0,1,0,"Three parcels to the hall. Stay to the end."}};
static const char *const gd_groups[2]={"works with the hands","knows the machines"};
static const MpRuleset gd_ruleset={gd_roles,GD_ROLES,gd_groups,2};
enum {GD_DO_WORK=1,GD_DO_MEND,GD_DO_LOG,GD_DO_BELL,GD_DO_BOARD,GD_DO_DROP,
      GD_DO_BREAK=0x81,GD_DO_TAKE,GD_DO_ERRAND,GD_DO_STRIKE=0xC0};
#define GD_WHOLE 240u
#define GD_PARCELS 3u
#define GD_COOL 85u
#define GD_REST(S) (100u-15u*(S)->difficulty)      /* a saboteur's pause; shorter against somebody who knows the game */

static inline unsigned gd_work_left(const GdBoard *b){unsigned n=0;for(unsigned p=0;p<IT_SPOTS;p++)if(b->need[p]>b->done[p])n+=(unsigned)(b->need[p]-b->done[p]);return n;}
static inline unsigned gd_work_all(const GdBoard *b){unsigned n=0;for(unsigned p=0;p<IT_SPOTS;p++)n+=b->need[p];return n;}
static inline unsigned gd_broken(const GdBoard *b){unsigned n=0;for(unsigned p=0;p<IT_SPOTS;p++)n+=b->broken[p]!=0;return n;}
static int gd_setup(ItGame *s,const ItGround *g){
    GdWork *w=&s->u.gd;MpRng r={s->seed^0x6011Dull};const unsigned n=s->n,posts=g->p.n-1u;
    memset(w,0,sizeof(*w));memset(w->log,0xFF,sizeof(w->log));
    unsigned bad=s->twist&&n>=8u?2u:1u;uint8_t role[IT_SEATS];
    for(unsigned i=0;i<n;i++)role[i]=(uint8_t)(i<bad?GD_SABOTEUR:i==bad?GD_ENGINEER:i==bad+1u?GD_WARDEN:i==bad+2u&&n>=7u?GD_SMUGGLER:GD_WORKER);
    do for(unsigned i=n-1u;i;i--){const unsigned j=mp_rng_below(&r,i+1u);const uint8_t t=role[i];role[i]=role[j];role[j]=t;}
    while(s->difficulty==MP_DIFF_BEGINNER&&role[0]>=GD_SABOTEUR);              /* the first games are honest work */
    memcpy(w->role,role,sizeof(role));
    w->pub.whole=GD_WHOLE;w->pub.threats=(uint8_t)bad;
    for(unsigned i=0;i<n;i++){
        GdSheet *o=&w->own[i];w->pub.calls[i]=1;o->ntask=3;o->cool=GD_COOL;o->errand=0;
        for(unsigned k=0;k<o->ntask;k++){int again;do{again=0;o->task[k]=(uint8_t)(1u+mp_rng_below(&r,posts));for(unsigned j=0;j<k;j++)again|=o->task[j]==o->task[k];}while(again);
            o->left[k]=2;if(gd_roles[role[i]].faction==MP_FAC_TOWN)w->pub.need[o->task[k]]=(uint8_t)(w->pub.need[o->task[k]]+2u);}
        if(gd_roles[role[i]].faction==MP_FAC_TOWN){w->pub.loyal++;if(mp_rng_below(&r,2)){o->errand=(uint8_t)(1u+mp_rng_below(&r,posts));o->errand_left=1;}}
    }
    it_deal(s,role);
    static const uint16_t minutes[IT_LENGTHS]={6,9,13};s->limit=(uint32_t)minutes[s->length%IT_LENGTHS]*3600u/IT_TICK;
    char t[24];const MpRoleInfo *me=&gd_roles[role[0]];
    it_note(s,"The crew is %s strong. %s harm.",it_num(n,t),bad==1u?"One of you means":"Two of you mean");
    it_note(s,"You are the %s. %s",me->name,me->blurb);
    if(role[0]==GD_SABOTEUR)for(unsigned i=1;i<n;i++)if(role[i]==GD_SABOTEUR)it_note(s,"%s is with you.",it_name(s,i));
    if(w->own[0].errand)it_note(s,"One more thing, for you alone: you lost a ring at the %s. Better not tell.",it_spot_name(&g->p,w->own[0].errand));
    return 1;
}
static inline void gd_end(ItGame *s,unsigned ending){
    GdWork *w=&s->u.gd;uint32_t won=0;w->ending=(uint8_t)ending;
    const int loyal=ending==GD_E_WORK||ending==GD_E_CLEAN||ending==GD_E_FLIGHT;
    for(unsigned i=0;i<s->n;i++){
        const unsigned f=gd_roles[w->role[i]].faction,out=s->body[i].out;
        if(f==MP_FAC_TOWN&&loyal&&(ending!=GD_E_FLIGHT||out==IT_FREE))won|=1u<<i;
        if(f==MP_FAC_HOSTILE&&!loyal)won|=1u<<i;
        if(f==MP_FAC_NEUTRAL&&w->own[i].parcels>=GD_PARCELS&&out!=IT_GONE)won|=1u<<i;
    }
    const unsigned grade=!(won&1u)?0u:ending==GD_E_FLIGHT?1u:w->own[0].errand&&!w->own[0].errand_left?3u:2u;
    for(unsigned i=1;i<s->n;i++)if(w->role[0]!=GD_SABOTEUR&&w->role[i]!=GD_SABOTEUR&&(won&1u))s->end.regard[i]=5;
        else if(w->role[0]==GD_SABOTEUR&&w->role[i]!=GD_SABOTEUR)s->end.regard[i]=-6;
    it_over(s,loyal?0u:1u,won,grade,(won&1u)?80u+40u*grade:15u);
    char t[24];unsigned k=0;for(unsigned i=0;i<s->n;i++)if(w->role[i]==GD_SABOTEUR&&k++<2u)it_note(s,"%s was a saboteur%s.",it_name(s,i),i?"":", and you know it");
    it_note(s,ending==GD_E_WORK?"The work is done. This place will stand.":ending==GD_E_CLEAN?"Nobody is left who means harm. The crew breathes again.":
              ending==GD_E_FLIGHT?"%s of the crew got away in time.":ending==GD_E_LOST?"The place is lost, and most of the crew with it.":
              ending==GD_E_TAKEN?"Too few honest hands are left. The place is theirs.":"The shift ends, and the work is not done.",it_num((unsigned)w->pub.loyal,t));
}
static inline unsigned gd_count(const ItGame *s,unsigned faction){unsigned n=0;for(unsigned i=0;i<s->n;i++)n+=!s->body[i].out&&gd_roles[s->u.gd.role[i]].faction==faction;return n;}
static inline void gd_check(ItGame *s){
    GdWork *w=&s->u.gd;
    if(w->ending)return;
    if(!gd_count(s,MP_FAC_HOSTILE)&&!w->pub.flight)gd_end(s,GD_E_CLEAN);
    else if(!gd_work_left(&w->pub))gd_end(s,GD_E_WORK);
    else if(gd_count(s,MP_FAC_HOSTILE)>=gd_count(s,MP_FAC_TOWN)&&!w->pub.flight)gd_end(s,GD_E_TAKEN);
}
/* Someone leaves the game: laid low, or sent away with their role shown. */
static inline void gd_out(ItGame *s,unsigned who,int shown){
    s->body[who].out=IT_GONE;s->pub.alive[who]=0;
    if(!shown)return;
    s->pub.revealed[who]=(uint8_t)(s->u.gd.role[who]+1u);
    (void)mp_pub_event(&s->pub,MP_E_DEATH,(uint8_t)who,s->pub.revealed[who],MP_CAUSE_LYNCH,0);
    for(unsigned i=0;i<s->n;i++){ItView v;MpEvent e={MP_E_DEATH,s->pub.day,(uint8_t)who,s->pub.revealed[who],MP_CAUSE_LYNCH,0};
        v.v=(MpView){&s->pub,&s->mind[i].m,&s->seat[i].traits,&gd_ruleset,s->difficulty};mp_mind_event(&s->mind[i].m,&v.v,&e);}
}
static inline void gd_log(GdWork *w,unsigned at,unsigned who,unsigned hour){
    if(w->log[at][0][0]==who&&w->log[at][0][1]==hour)return;
    memmove(w->log[at]+1,w->log[at],4);w->log[at][0][0]=(uint8_t)who;w->log[at][0][1]=(uint8_t)hour;
}
static void gd_use(ItGame *s,const ItGround *g,unsigned who,unsigned arg){
    GdWork *w=&s->u.gd;GdSheet *o=&w->own[who];const unsigned at=s->body[who].to,hour=it_hour(s),role=w->role[who];
    if(arg>=GD_DO_STRIKE){
        const unsigned x=arg-GD_DO_STRIKE;
        if(role!=GD_SABOTEUR||x>=s->n||s->body[x].out||o->cool||abs((int)s->body[x].x-s->body[who].x)+abs((int)s->body[x].y-s->body[who].y)>4)return;
        o->cool=(uint8_t)GD_REST(s);w->own[who].strikes++;s->stats.goals++;
        if(x==0u&&s->seat[0].human){                /* the player only sleeps a while, and the work there is undone */
            w->own[0].dazed=25;s->body[0].act=IT_ACT_USE;s->body[0].arg=0;s->body[0].left=25;
            for(unsigned k=0;k<w->own[0].ntask;k++)if(w->own[0].left[k]==1u){w->own[0].left[k]=2;if(w->pub.done[w->own[0].task[k]])w->pub.done[w->own[0].task[k]]--;}
            it_note(s,"A blow from behind! When you wake, nobody is there.");return;}
        gd_out(s,x,0);w->body[x]=(uint8_t)(at+1u);w->bodies++;return;
    }
    if(at!=0u)gd_log(w,at,who,hour);
    switch(arg){
    case GD_DO_WORK:
        if(w->pub.broken[at])return;
        for(unsigned k=0;k<o->ntask;k++)if(o->task[k]==at&&o->left[k]){
            o->left[k]--;s->stats.goals++;
            if(gd_roles[role].faction==MP_FAC_TOWN){if(w->pub.done[at]<w->pub.need[at])w->pub.done[at]++;}
            else if(!o->left[k])o->left[k]=2;                              /* it only looked like work */
            break;}
        if(!who&&gd_roles[role].faction==MP_FAC_TOWN){char t[24];it_note(s,"Done here for now. %s parts of the work are left.",it_num(gd_work_left(&w->pub),t));}
        break;
    case GD_DO_MEND:if(w->pub.broken[at]){w->pub.broken[at]=0;s->stats.goals++;if(!who)it_note(s,"The %s runs again.",it_spot_name(&g->p,at));}break;
    case GD_DO_BREAK:if(role==GD_SABOTEUR&&at&&!w->pub.broken[at]&&!o->cool){w->pub.broken[at]=(uint8_t)hour;w->pub.alarms++;o->cool=(uint8_t)(GD_REST(s)/2u);s->stats.goals++;
            if(s->seat[0].human&&who)it_note(s,"A crack, and the lamps flicker. Something broke at the %s!",it_spot_name(&g->p,at));}break;
    case GD_DO_TAKE:if(role==GD_SMUGGLER&&at&&!s->body[who].carry)s->body[who].carry=1;break;
    case GD_DO_DROP:if(role==GD_SMUGGLER&&!at&&s->body[who].carry){s->body[who].carry=0;o->parcels++;s->stats.goals++;if(!who){char t[24];it_note(s,"Hidden. %s of three.",it_num(o->parcels,t));}}break;
    case GD_DO_ERRAND:if(o->errand==at&&o->errand_left){o->errand_left=0;s->stats.goals++;if(!who)it_note(s,"There it is, the ring. Nobody needs to know.");}break;
    case GD_DO_LOG:if(role==GD_WARDEN){
            for(unsigned k=0;k<3u;k++)if(w->log[at][k][0]<s->n&&w->log[at][k][0]!=who){
                const unsigned x=w->log[at][k][0],h=w->log[at][k][1];it_fact(&s->mind[who],MP_F_SAW,h,x,at,0);
                if(w->pub.broken[at]==h)mp_nudge(&s->mind[who].m,&s->seat[who].traits,x,1.4f);
                if(!who)it_note(s,"The log: %s, %s.",it_name(s,x),it_when(hour,h));}
            it_fact(&s->mind[who],MP_F_CLUE,hour,who,at,0);}
        break;
    case GD_DO_BELL:if(w->pub.calls[who]){
            w->pub.calls[who]--;
            for(unsigned p=1;p<g->p.n;p++)if(w->pub.broken[p])it_make_hot(s,w->pub.broken[p],p);
            it_meet(s,1,who,MP_NONE,2);it_note(s,"The bell! %s calls everybody to the %s.",it_name(s,who),it_spot_name(&g->p,0));}break;
    case GD_DO_BOARD:if(w->pub.flight){s->body[who].out=IT_FREE;s->stats.goals++;}break;
    default:break;}
    gd_check(s);
}
static void gd_tick(ItGame *s,const ItGround *g){
    GdWork *w=&s->u.gd;
    if(w->ending)return;
    for(unsigned i=0;i<s->n;i++){if(w->own[i].cool)w->own[i].cool--;if(w->own[i].dazed)w->own[i].dazed--;}
    if(w->pub.flight){
        if(w->pub.flight_left)w->pub.flight_left--;
        unsigned inside=0,free_=0;for(unsigned i=0;i<s->n;i++){inside+=!s->body[i].out;free_+=s->body[i].out==IT_FREE&&gd_roles[w->role[i]].faction==MP_FAC_TOWN;}
        if(inside&&w->pub.flight_left)return;
        const unsigned began=w->pub.loyal;w->pub.loyal=(uint8_t)free_;       /* for the last word */
        gd_end(s,free_*2u>=began?GD_E_FLIGHT:GD_E_LOST);return;
    }
    const unsigned broken=gd_broken(&w->pub);
    if(broken&&s->tick%4u==0u)w->pub.whole=(uint16_t)(w->pub.whole>broken?w->pub.whole-broken:0u);
    if(!w->pub.whole){
        w->pub.flight=1;w->pub.flight_left=85;it_note(s,"It is giving in! Leave everything, to the %s!",it_spot_name(&g->p,0));
        for(unsigned i=0;i<s->n;i++)if(!s->seat[i].human){s->body[i].act=IT_ACT_IDLE;s->body[i].left=1;}
        return;}
    /* somebody lies there: whoever comes by calls all the others */
    if(w->bodies)for(unsigned x=0;x<s->n;x++)if(w->body[x])for(unsigned i=0;i<s->n;i++){
        const unsigned at=w->body[x]-1u;
        if(s->body[i].out||at>=g->p.n||!it_sees(&g->p,s->body[i].x,s->body[i].y,g->p.spot[at].x,g->p.spot[at].y)||g->far[at][IT_CELL(s->body[i].x,s->body[i].y)]>5u)continue;
        if(w->role[i]==GD_SABOTEUR&&w->own[i].cool>GD_COOL-30u)continue;     /* the one who did it walks on */
        w->bodies--;w->body[x]=0;
        it_make_hot(s,it_hour(s),at);
        if(s->tick%IT_HOUR<20u)it_make_hot(s,it_hour(s)-1u,at);
        it_meet(s,2,i,MP_NONE,2);
        it_note(s,"%s finds %s at the %s, struck down! Everybody meets.",it_name(s,i),it_name(s,x),it_spot_name(&g->p,at));return;}
    if(s->tick>=s->limit)gd_end(s,GD_E_UNFINISHED);
}
static inline int gd_alone_with(const ItView *v){                    /* the one other person in sight, or -1 */
    int x=-1;for(unsigned i=0;i<v->n;i++)if(i!=v->v.me->self&&v->at[i]!=IT_UNSEEN){if(x>=0)return -1;x=(int)i;}
    return x;
}
static void gd_decide(const ItView *v,MpRng *r,ItChoice *c){
    const GdBoard *b=(const GdBoard*)v->board;const GdSheet *o=(const GdSheet*)v->mine;const MpTraits *t=v->v.traits;
    const unsigned me=v->v.me->self,role=v->v.me->role,here=IT_CELL(v->self->x,v->self->y);
    const int bad=role==GD_SABOTEUR;
#define GD_AT(P,ARG,TICKS) do{if(v->spot==(P)){c->act=IT_ACT_USE;c->arg=(uint8_t)(ARG);c->ticks=(uint16_t)(TICKS);}else{c->act=IT_ACT_GO;c->to=(uint8_t)(P);}return;}while(0)
    if(b->flight)GD_AT(0u,GD_DO_BOARD,2);
    if(bad){
        const int x=gd_alone_with(v);
        if(!o->cool&&x>=0&&!(v->v.me->team>>x&1u)&&v->spot!=IT_NOWHERE&&v->spot&&v->tick>150u&&
           abs((int)v->g->p.spot[v->spot].x-v->self->x)<3&&v->at[x]==v->spot&&mp_rng_unit(r)<0.35f+0.5f*mp_tr(t,MP_T_AGGRESSION)){
            c->act=IT_ACT_USE;c->arg=(uint8_t)(GD_DO_STRIKE+(unsigned)x);c->ticks=3;return;}
        if(!o->cool&&v->spot<v->g->p.n&&v->spot&&!b->broken[v->spot]&&v->tick>60u){
            unsigned eyes=0;for(unsigned i=0;i<v->n;i++)eyes+=i!=me&&v->at[i]!=IT_UNSEEN&&!(v->v.me->team>>i&1u);
            if(!eyes||(eyes==1u&&mp_rng_unit(r)<0.3f*mp_tr(t,MP_T_RISK))){c->act=IT_ACT_USE;c->arg=GD_DO_BREAK;c->ticks=6;return;}
        }
        if(v->spot<v->g->p.n&&b->broken[v->spot]&&mp_rng_unit(r)<0.25f*mp_tr(t,MP_T_DECEPTION)){c->act=IT_ACT_USE;c->arg=GD_DO_MEND;c->ticks=16;return;}      /* to look good */
    }
    if(role==GD_SMUGGLER&&o->parcels<GD_PARCELS&&v->tick>50u){
        if(v->self->carry)GD_AT(0u,GD_DO_DROP,3);
        unsigned eyes=0;for(unsigned i=0;i<v->n;i++)eyes+=i!=me&&v->at[i]!=IT_UNSEEN;
        if(v->spot<v->g->p.n&&v->spot&&!eyes){c->act=IT_ACT_USE;c->arg=GD_DO_TAKE;c->ticks=6;return;}
        if(mp_rng_unit(r)<0.4f){c->act=IT_ACT_GO;c->to=(uint8_t)(1u+mp_rng_below(r,v->g->p.n-1u));return;}
    }
    if(!bad){
        /* what is broken comes first: the engineer from anywhere, others when near */
        unsigned best=IT_NOWHERE,d=role==GD_ENGINEER?250u:b->whole<GD_WHOLE/2u?40u:14u;
        for(unsigned p=1;p<v->g->p.n;p++)if(b->broken[p]&&v->g->far[p][here]<d){d=v->g->far[p][here];best=p;}
        if(best!=IT_NOWHERE){
            if(v->spot==best&&role==GD_WARDEN&&!it_find(v->mind,MP_F_CLUE,(int)v->hour,(int)me,(int)best)){c->act=IT_ACT_USE;c->arg=GD_DO_LOG;c->ticks=5;return;}
            GD_AT(best,GD_DO_MEND,role==GD_ENGINEER?7u:15u);}
        /* sure enough of somebody to ring the bell */
        float sure;const unsigned top=it_suspect(v,&sure);
        if(b->calls[me]&&top!=MP_NONE&&sure>0.8f-0.2f*mp_tr(t,MP_T_CONFIDENCE)&&v->tick>90u&&v->tick*8u<v->limit*7u)GD_AT(0u,GD_DO_BELL,2);
        if(o->errand&&o->errand_left&&v->tick>80u&&mp_rng_unit(r)<0.3f){
            if(v->spot==o->errand){c->act=IT_ACT_USE;c->arg=GD_DO_ERRAND;c->ticks=7;return;}
            c->act=IT_ACT_GO;c->to=o->errand;return;}
    }
    const unsigned with=it_company(v,r,0);
    if(with!=IT_NOWHERE&&mp_rng_unit(r)<0.10f+0.18f*mp_tr(t,MP_T_CONFIDENCE)){
        c->act=IT_ACT_TALK;c->with=(uint8_t)with;const unsigned k=mp_rng_below(r,3),hour=v->hour-(k&1u);
        c->st=it_stmt(me,k?MP_S_ASK_SAW:MP_S_ASK_PLACE,with,IT_NOWHERE,hour<IT_PAST?IT_PAST:hour,0);return;}
    /* the own work, the nearest post first */
    unsigned best=IT_NOWHERE,d=255;
    for(unsigned k=0;k<o->ntask;k++)if(o->left[k]&&!b->broken[o->task[k]]&&v->g->far[o->task[k]][here]<d){d=v->g->far[o->task[k]][here];best=o->task[k];}
    if(bad&&!o->cool&&mp_rng_unit(r)<0.5f){c->act=IT_ACT_GO;c->to=(uint8_t)(1u+mp_rng_below(r,v->g->p.n-1u));return;}       /* looking for a chance */
    if(best!=IT_NOWHERE)GD_AT(best,GD_DO_WORK,bad?9u:18u);
    /* nothing of one's own left: a round, with an eye on whom one distrusts */
    c->act=IT_ACT_GO;c->to=(uint8_t)(1u+mp_rng_below(r,v->g->p.n-1u));
#undef GD_AT
}
/* The place a seat names for an hour: the truth, unless it was up to something. */
static inline unsigned gd_place_told(const ItMind *q,unsigned hour,unsigned role,const ItView *v,MpRng *r){
    const MpFact *f=it_find(q,MP_F_SELF,(int)hour,-1,-1);unsigned at=f?f->value:0u;
    if(role==GD_SABOTEUR&&(it_hot(v,hour,at)||!f)){                        /* where it had been before, if possible */
        const MpFact *e=hour>IT_PAST?it_find(q,MP_F_SELF,(int)hour-1,-1,-1):NULL;at=e&&e->value!=at?e->value:(at+1u+mp_rng_below(r,v->g->p.n-2u))%v->g->p.n;}
    return at;
}
static void gd_say(ItGame *s,const ItGround *g,unsigned from,unsigned to,const MpStmt *st){
    ItMind *q=&s->mind[to];MpRng *r=&q->m.rng;ItView v;
    if(s->seat[to].human)return;
    it_view(s,g,to,&v);const unsigned role=s->u.gd.role[to];
    if(st->type==MP_S_ASK_PLACE){
        const unsigned at=gd_place_told(q,st->night,role,&v,r);const MpFact *f=it_find(q,MP_F_SELF,st->night,-1,(int)at);s->stats.lies+=!f;
        if(!f)q->m.lied=1;
        (void)it_say(s,g,from,it_stmt(to,MP_S_PLACE,MP_NONE,at,st->night,0));
    }else if(st->type==MP_S_ASK_SAW){
        for(unsigned f=q->m.nfact;f-->0u;){const MpFact *x=&q->m.fact[f];
            if(x->kind!=MP_F_SAW||x->subject==from||(x->night!=st->night&&!x->mask)||(role==GD_SABOTEUR&&(q->m.team>>x->subject&1u)))continue;
            (void)it_say(s,g,from,it_stmt(to,MP_S_SAW,x->subject,x->value,x->night,x->mask));return;}
        (void)it_say(s,g,from,it_stmt(to,MP_S_SILENT,MP_NONE,IT_NOWHERE,0,0));
    }else if(st->type==MP_S_ACCUSE&&st->subject==to)(void)it_say(s,g,from,it_stmt(to,MP_S_DENY,MP_NONE,IT_NOWHERE,0,0));
}
static void gd_speak(const ItView *v,MpRng *r,MpStmt *st){
    const ItMind *q=v->mind;const unsigned me=v->v.me->self,role=v->v.me->role;const MpTraits *t=v->v.traits;
    const int bad=role==GD_SABOTEUR;float sure;const unsigned top=it_suspect(v,&sure);
    if(!v->meet_round){
        /* the strongest thing seen; else where one was when it happened */
        const MpFact *best=NULL;
        for(unsigned f=q->m.nfact;f-->0u;){const MpFact *x=&q->m.fact[f];
            if(x->kind!=MP_F_SAW||x->subject>=v->n||!v->in[x->subject]||(q->m.team>>x->subject&1u))continue;
            if((x->mask&2u)&&x->night+2u>=v->hour){best=x;break;}
            if(it_hot(v,x->night,x->value)&&!best)best=x;}
        if(best&&(!bad||mp_rng_unit(r)<0.6f)){*st=it_stmt(me,MP_S_SAW,best->subject,best->value,best->night,best->mask);return;}
        if(bad&&mp_rng_unit(r)<0.45f*mp_tr(t,MP_T_DECEPTION)&&v->nhot){      /* an invented sight */
            unsigned x=MP_NONE,n=0;for(unsigned i=0;i<v->n;i++)if(v->in[i]&&i!=me&&!(q->m.team>>i&1u)&&mp_rng_below(r,++n)==0u)x=i;
            *st=it_stmt(me,MP_S_SAW,x,v->hot[v->nhot-1u][1],v->hot[v->nhot-1u][0],0);return;}
        const unsigned hour=v->nhot?v->hot[v->nhot-1u][0]:v->hour;
        *st=it_stmt(me,MP_S_PLACE,MP_NONE,gd_place_told(q,hour,role,v,r),hour,0);return;
    }
    unsigned accused=0;for(unsigned e=0;e<it_ears(q);e++)accused+=q->ear[e].type==MP_S_ACCUSE&&q->ear[e].subject==me&&q->ear[e].day==v->v.pub->day;
    if(accused>=2u){*st=it_stmt(me,mp_rng_below(r,2)?MP_S_DENY:MP_S_CLAIM_ROLE,MP_NONE,IT_NOWHERE,0,0);st->role=(uint8_t)(bad||role==GD_SMUGGLER?GD_WORKER:role);return;}
    if(top!=MP_NONE&&sure>0.45f-0.25f*mp_tr(t,MP_T_CONFIDENCE)){*st=it_stmt(me,MP_S_ACCUSE,top,IT_NOWHERE,0,0);st->confidence=(uint8_t)(40.0f+60.0f*sure);return;}
    unsigned ok=MP_NONE;for(unsigned i=0;i<v->n;i++)if(v->in[i]&&i!=me&&v->v.me->evil[i]<-1.4f&&mp_tr(t,MP_T_EMPATHY)>0.5f)ok=i;
    *st=it_stmt(me,ok!=MP_NONE?MP_S_DEFEND:MP_S_SILENT,ok,IT_NOWHERE,0,0);
}
static unsigned gd_vote(const ItView *v,MpRng *r){
    const ItMind *q=v->mind;float sure;unsigned top=it_suspect(v,&sure);const unsigned me=v->v.me->self;(void)r;
    if(v->v.me->role==GD_SABOTEUR){                                         /* with the crowd, against anybody else */
        unsigned n[IT_SEATS]={0},b=0;for(unsigned e=0;e<it_ears(q);e++){const MpStmt *o=&q->ear[e];if(o->type==MP_S_ACCUSE&&o->day==v->v.pub->day&&o->subject<v->n&&!(q->m.team>>o->subject&1u))n[o->subject]++;}
        top=MP_NONE;for(unsigned i=0;i<v->n;i++)if(v->in[i]&&n[i]>b){b=n[i];top=i;}
        return b>=2u||(b&&mp_tr(v->v.traits,MP_T_RISK)>0.5f)?top:0xFEu;}
    if(top==MP_NONE||top==me)return 0xFEu;
    return sure>0.40f+0.22f*mp_tr(v->v.traits,MP_T_CAUTION)-0.10f*mp_tr(v->v.traits,MP_T_SUSPICION)?top:0xFEu;
}
static void gd_verdict(ItGame *s,const ItGround *g){
    unsigned best=0xFEu,most=0,tie=0,in=0;char t[24];(void)g;
    for(unsigned i=0;i<s->n;i++){in+=!s->body[i].out;const unsigned k=it_votes(s,i);if(k>most){most=k;best=i;tie=0;}else if(k&&k==most)tie=1;}
    const unsigned skip=it_votes(s,0xFEu);it_meet_over(s);
    if(best<s->n&&!tie&&most>skip){
        gd_out(s,best,1);it_note(s,"%s votes. %s is sent away. %s was a %s.",it_num(most,t),it_name(s,best),it_name(s,best),gd_roles[s->u.gd.role[best]].name);
        if(!best&&s->seat[0].human){gd_end(s,s->u.gd.role[0]==GD_SABOTEUR&&gd_count(s,MP_FAC_HOSTILE)==0u?GD_E_CLEAN:GD_E_UNFINISHED);return;}
    }else it_note(s,"The crew cannot agree. Back to work, and keep your eyes open.");
    for(unsigned i=0;i<s->n;i++)if(s->u.gd.role[i]==GD_SABOTEUR&&s->u.gd.own[i].cool<40u)s->u.gd.own[i].cool=40;
    gd_check(s);
}
/* ---- the player ---- */
enum {GD_A_NONE,GD_A_USE,GD_A_PLACE,GD_A_SAW,GD_A_STRIKE,GD_A_SAY,GD_A_VOTE};
static unsigned gd_menu(const ItGame *s,const ItGround *g,ItMenu *m){
    const GdWork *w=&s->u.gd;const GdSheet *o=&w->own[0];const unsigned who=s->talk.seat,at=s->talk.spot,role=w->role[0];
    if(s->phase==IT_PH_MEET){
        if(who==IT_NOWHERE)return 0;
        if(s->meet.step==IT_M_VOTE){snprintf(m->text,sizeof(m->text),"%s: Whom do we send away?",it_name(s,who));it_opt(m,"You",GD_A_VOTE,who);it_opt(m,"Nobody",GD_A_VOTE,0xFEu);it_opt(m,"Wait",GD_A_NONE,0);return m->n;}
        snprintf(m->text,sizeof(m->text),"%s: Well? Speak up.",it_name(s,who));
        it_opt(m,"Accuse",GD_A_SAY,0);it_opt(m,"Defend",GD_A_SAY,1);it_opt(m,"Alibi",GD_A_SAY,2);it_opt(m,"I saw",GD_A_SAY,3);return m->n;
    }
    if(who!=IT_NOWHERE){
        snprintf(m->text,sizeof(m->text),"%s: Yes?",it_name(s,who));
        it_opt(m,"Where?",GD_A_PLACE,0);it_opt(m,"Who?",GD_A_SAW,0);
        if(role==GD_SABOTEUR&&!o->cool)it_opt(m,"Strike",GD_A_STRIKE,who);
        it_opt(m,"Leave",GD_A_NONE,0);return m->n;
    }
    snprintf(m->text,sizeof(m->text),"The %s.",it_spot_name(&g->p,at));
    if(w->pub.flight&&!at)it_opt(m,"Get out",GD_A_USE,GD_DO_BOARD);
    else if(!at){if(role==GD_SMUGGLER&&s->body[0].carry)it_opt(m,"Hide it",GD_A_USE,GD_DO_DROP);if(w->pub.calls[0])it_opt(m,"Ring the bell",GD_A_USE,GD_DO_BELL);}
    else{
        if(w->pub.broken[at])it_opt(m,"Mend",GD_A_USE,GD_DO_MEND);
        else{for(unsigned k=0;k<o->ntask;k++)if(o->task[k]==at&&o->left[k]){it_opt(m,"Work",GD_A_USE,GD_DO_WORK);break;}
            if(role==GD_SABOTEUR&&!o->cool)it_opt(m,"Break",GD_A_USE,GD_DO_BREAK);}
        if(role==GD_WARDEN)it_opt(m,"Log",GD_A_USE,GD_DO_LOG);
        if(role==GD_SMUGGLER&&!s->body[0].carry&&o->parcels<GD_PARCELS)it_opt(m,"Take",GD_A_USE,GD_DO_TAKE);
        if(o->errand==at&&o->errand_left)it_opt(m,"Ring",GD_A_USE,GD_DO_ERRAND);
    }
    if(m->n&&m->n<4u)it_opt(m,"Leave",GD_A_NONE,0);
    return m->n;
}
static void gd_choose(ItGame *s,const ItGround *g,unsigned act,unsigned arg){
    GdWork *w=&s->u.gd;const unsigned who=s->talk.seat,hour=it_hour(s);MpStmt st=mp_stmt(0,MP_S_SILENT);
    s->talk.seat=s->talk.spot=IT_NOWHERE;
    if(act==GD_A_VOTE){s->in.vote=(uint8_t)arg;s->in.ready=1;return;}
    if(act==GD_A_SAY){
        if(arg<2u)st=it_stmt(0,arg?MP_S_DEFEND:MP_S_ACCUSE,who,IT_NOWHERE,0,0);
        else if(arg==2u){const unsigned h=s->nhot?s->hot[s->nhot-1u].hour:hour;const MpFact *f=it_find(&s->mind[0],MP_F_SELF,(int)h,-1,-1);st=it_stmt(0,MP_S_PLACE,MP_NONE,f?f->value:0u,h,0);}
        else{const MpFact *f=NULL;for(unsigned k=s->mind[0].m.nfact;k-->0u&&!f;){const MpFact *x=&s->mind[0].m.fact[k];if(x->kind==MP_F_SAW&&x->subject==who)f=x;}
            if(f)st=it_stmt(0,MP_S_SAW,who,f->value,f->night,f->mask);}
        s->in.st=st;s->in.ready=1;return;
    }
    if(s->phase!=IT_PH_PLAY)return;
    if(act==GD_A_USE){
        const unsigned t=arg==GD_DO_WORK?(w->role[0]==GD_SABOTEUR?9u:14u):arg==GD_DO_MEND?(w->role[0]==GD_ENGINEER?7u:15u):arg==GD_DO_BREAK?6u:arg==GD_DO_TAKE?6u:arg==GD_DO_LOG?5u:arg==GD_DO_ERRAND?7u:2u;
        it_player_use(s,g,arg,t);return;}
    if(act==GD_A_STRIKE){it_player_use(s,g,GD_DO_STRIKE+arg,2);return;}
    if((act==GD_A_PLACE||act==GD_A_SAW)&&who<s->n){
        const unsigned h=s->nhot&&s->hot[s->nhot-1u].hour+3u>=hour?s->hot[s->nhot-1u].hour:hour;
        st=it_stmt(0,act==GD_A_PLACE?MP_S_ASK_PLACE:MP_S_ASK_SAW,who,IT_NOWHERE,h,0);s->stats.talk++;(void)it_say(s,g,who,st);gd_say(s,g,0,who,&st);}
}
static void gd_status(const ItGame *s,const ItGround *g,char *out,size_t cap){
    const GdWork *w=&s->u.gd;const unsigned all=gd_work_all(&w->pub),left=gd_work_left(&w->pub);
    if(s->phase==IT_PH_END)snprintf(out,cap,"The shift is over: %s",gd_ending_name[w->ending%GD_ENDINGS]);
    else if(s->phase==IT_PH_MEET)snprintf(out,cap,s->meet.step==IT_M_VOTE?"The vote: talk to somebody":s->meet.sent?"Your word: talk to somebody":"The crew meets: listen");
    else if(w->pub.flight)snprintf(out,cap,"GET OUT! To the %s",it_spot_name(&g->p,0));
    else snprintf(out,cap,"Work %u/%u  The place %u%%%s",all-left,all,w->pub.whole*100u/GD_WHOLE,gd_broken(&w->pub)?"  BROKEN":"");
}
static void gd_journal(const ItGame *s,const ItGround *g,ItRow row,void *x){
    const GdWork *w=&s->u.gd;const GdSheet *o=&w->own[0];const ItMind *q=&s->mind[0];char t[160];const unsigned hour=it_hour(s);
    IT_R(IT_INK_YOU,"You are the %s. %s",gd_roles[w->role[0]].name,gd_roles[w->role[0]].blurb);
    if(s->end.over){IT_R(s->end.won?IT_INK_GOOD:IT_INK_BAD,"The end: %s.",gd_ending_name[w->ending%GD_ENDINGS]);
        for(unsigned i=1;i<s->n;i++)IT_R(s->end.winners>>i&1u?IT_INK_GOOD:IT_INK_TEXT,"%s: %s",it_name(s,i),gd_roles[w->role[i]].name);}
    else if(w->role[0]==GD_SABOTEUR)for(unsigned i=1;i<s->n;i++)if(q->m.team>>i&1u)IT_R(IT_INK_BAD,"%s is with you.",it_name(s,i));
    IT_R(IT_INK_TITLE,"Your work:");
    for(unsigned k=0;k<o->ntask;k++)IT_R(o->left[k]?IT_INK_TEXT:IT_INK_DIM,"  %s: %s",it_spot_name(&g->p,o->task[k]),o->left[k]?o->left[k]==1u?"half done":"to do":"done");
    if(o->errand)IT_R(o->errand_left?IT_INK_TEXT:IT_INK_DIM,"  your ring at the %s%s",it_spot_name(&g->p,o->errand),o->errand_left?"":": found");
    if(w->role[0]==GD_SMUGGLER)IT_R(IT_INK_TEXT,"  parcels hidden: %u of %u",o->parcels,GD_PARCELS);
    IT_R(IT_INK_TITLE,"The posts:");
    for(unsigned p=1;p<g->p.n;p++)if(w->pub.need[p]||w->pub.broken[p])IT_R(w->pub.broken[p]?IT_INK_BAD:w->pub.done[p]>=w->pub.need[p]?IT_INK_DIM:IT_INK_TEXT,"  %s: %u of %u%s",it_spot_name(&g->p,p),w->pub.done[p],w->pub.need[p],w->pub.broken[p]?", BROKEN":"");
    IT_R(IT_INK_TITLE,"The crew:");
    for(unsigned i=1;i<s->n;i++){
        if(s->pub.revealed[i])IT_R(IT_INK_DIM,"%s: sent away, a %s",it_name(s,i),gd_roles[s->pub.revealed[i]-1u].name);
        else if(s->body[i].out==IT_GONE&&!w->body[i])IT_R(IT_INK_DIM,"%s: struck down",it_name(s,i));
        else IT_R(IT_INK_TEXT,"%s",it_name(s,i));
        unsigned shown=0;
        for(unsigned f=q->m.nfact;f-->0u&&shown<2u;){const MpFact *k=&q->m.fact[f];if(k->kind==MP_F_SAW&&k->subject==i&&(k->mask||shown==0u)){shown++;
            IT_R(k->mask&2u?IT_INK_BAD:IT_INK_DIM,"  you saw: %s %s%s",it_spot_name(&g->p,k->value),it_when(hour,k->night),k->mask&2u?", meddling":k->mask?", with a bundle":"");}}
        for(unsigned e=0;e<it_ears(q);e++)if(q->ear[e].type==MP_S_PLACE&&q->ear[e].speaker==i)IT_R(IT_INK_DIM,"  says: %s %s",it_spot_name(&g->p,q->ear[e].subject2),it_when(hour,q->ear[e].night));
        if(it_find(q,MP_F_LIE,-1,(int)i,-1))IT_R(IT_INK_BAD,"  Their story does not hold.");
    }
}
static const void *gd_board(const ItGame *s){return &s->u.gd.pub;}
static const void *gd_sheet(const ItGame *s,unsigned who){return &s->u.gd.own[who];}
static const char *gd_mark(const ItGame *s,const ItGround *g,unsigned spot,unsigned *look){
    const GdWork *w=&s->u.gd;*look=w->pub.broken[spot]?3u:spot&&w->pub.done[spot]>=w->pub.need[spot]?2u:0u;
    for(unsigned k=0;k<w->own[0].ntask;k++)if(w->own[0].task[k]==spot&&w->own[0].left[k]&&!w->pub.broken[spot])*look=1;
    if(!spot)*look=w->pub.flight?1u:0u;
    return it_spot_name(&g->p,spot);
}
static const ItRules gd_rules={&gd_ruleset,6,9,gd_setup,gd_tick,gd_decide,gd_use,gd_say,gd_speak,gd_vote,gd_verdict,gd_menu,gd_choose,gd_status,gd_journal,gd_board,gd_sheet,gd_mark};
#endif
