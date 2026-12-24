#ifndef FLXTR_SOM_INTRIGUE_MYSTERY_H
#define FLXTR_SOM_INTRIGUE_MYSTERY_H
/* Mysteries of Mana. Something happened here yesterday. The day is made
 * first: who was where at each of five hours, who did it, what was left
 * behind. People remember their own day and whom they met in it, nothing
 * else. Evidence never lies: three marks of whoever did it, the way to where
 * it was hidden, the hour. A person may lie: the one who did it, a helper,
 * and one innocent with a secret of their own.
 *
 * my_solve() is the proof that a case can be reasoned out: from what can be
 * found and what honest people can say, one name is left. No case without
 * that is ever played (tests/som_intrigue_test.c). */
#include "som_intrigue.h"

enum {MY_THEFT,MY_RELIC,MY_MISSING,MY_SABOTAGE,MY_FRAUD,MY_HAUNT,MY_PLOT,MY_KINDS};
enum {MY_C_NONE,MY_C_SHOE,MY_C_LEAD,MY_C_TIME,MY_C_HAND,MY_C_TRADE,MY_C_LOOT,MY_C_TWO};
enum {MY_RESIDENT,MY_CULPRIT,MY_HELPER,MY_DETECTIVE,MY_ROLES};
enum {MY_E_NONE,MY_E_PROVEN,MY_E_RIGHT,MY_E_SETTLED,MY_E_TOWN,MY_E_FREED,MY_E_WRONG,MY_E_LATE,MY_ENDINGS};
static const char *const my_ending_name[MY_ENDINGS]={"open","proven","convicted","settled in private","found out by the others","walked free","an innocent blamed","never solved"};
static const MpRoleInfo my_roles[MY_ROLES]={
    {"resident",MP_FAC_TOWN,0,0,0,0,"You saw what you saw."},{"culprit",MP_FAC_HOSTILE,1,1,1,0,"You did it."},
    {"helper",MP_FAC_HOSTILE,1,1,1,0,"You keep watch for a friend."},{"detective",MP_FAC_TOWN,0,0,1,0,"Find out who did it."}};
static const char *const my_groups[2]={"nothing to hide","something to hide"};
static const MpRuleset my_ruleset={my_roles,MY_ROLES,my_groups,2};
static const struct {const char *title,*brief,*loot,*loot_name;} my_kind[MY_KINDS]={
    {"A theft","The harvest purse was taken from the %s.","The purse! Still full.","the harvest purse"},
    {"The singing stone","The singing stone is gone from the %s. The spirits are restless.","The singing stone! It hums in your hand.","the singing stone"},
    {"Somebody is missing","Little Timo was last seen at the %s. Nobody has seen him since.","Timo! Tied up, and very angry.","little Timo"},
    {"Sabotage","Somebody broke what stands at the %s. It was no accident.","The missing part, wrapped in cloth.","the missing part"},
    {"A false ledger","The ledger at the %s was changed. A great deal of gold is missing.","The true pages of the ledger!","the true pages"},
    {"Lights in the night","Wailing and strange lights at the %s. People are afraid to sleep.","A lamp, a horn and a sheet. So much for ghosts.","the ghost"},
    {"A plot","A plan against the elder was made at the %s. Two people know of it.","The letter, with both seals on it.","the sealed letter"}};
static const char *const my_shoe[3]={"boots","sandals","clogs"},*const my_hand[2]={"right","left"};
static const char *const my_trade[8]={"smith","baker","gardener","miller","scribe","trader","healer","guard"};
static const char *const my_stuff[4]={"soot","earth and flour dust","ink","candle wax and herbs"};
#define MY_STUFF(T) ((T)>>1)

/* Does this look fit a mark? 1 yes, -1 no, 0 it says nothing of a person. */
static inline int my_fits(const MyBoard *b,unsigned who,unsigned kind,unsigned value){
    switch(kind){
    case MY_C_SHOE:return b->shoe[who]==value?1:-1;
    case MY_C_HAND:return b->hand[who]==value?1:-1;
    case MY_C_TRADE:return MY_STUFF(b->trade[who])==value?1:-1;
    default:return 0;}
}
/* Who is left when the marks and what honest people saw are laid together:
 * bits of seats. A name is struck off when two others say they stood with
 * them elsewhere at that hour (one could be a helper). */
static inline uint32_t my_solve(const ItGame *s){
    const MyCase *c=&s->u.my;uint32_t left=0;
    for(unsigned i=1;i<s->n;i++){
        int fits=1;unsigned with=0;
        for(unsigned k=0;k<c->pub.nclue;k++)if(my_fits(&c->pub,i,c->clue[k].kind,c->clue[k].value)<0)fits=0;
        for(unsigned o=1;o<s->n;o++)if(o!=i&&o!=c->liar&&o!=c->culprit&&o!=c->mate&&it_find(&s->mind[o],MP_F_SAW,c->slot,(int)i,-1))with++;
        if(fits&&with<2u)left|=1u<<i;
    }
    return left;
}
static inline void my_clue(MyCase *c,unsigned kind,unsigned value,unsigned spot){
    c->clue[c->pub.nclue++]=(MyClue){(uint8_t)kind,(uint8_t)value,(uint8_t)spot,0};
}
static inline int my_deal(ItGame *s,const ItGround *g,MpRng *r){
    MyCase *c=&s->u.my;const unsigned n=s->n,spots=g->p.n;
    memset(c,0,sizeof(*c));memset(&s->pub.role_count,0,sizeof(s->pub.role_count));
    c->pub.kind=(uint8_t)mp_rng_below(r,MY_KINDS);
    c->culprit=(uint8_t)(1u+mp_rng_below(r,n-1u));c->mate=c->liar=MP_NONE;c->accused=MP_NONE;
    if(c->pub.kind==MY_PLOT||(s->difficulty>=MP_DIFF_ADVANCED&&n>=7u&&mp_rng_below(r,3)==0u))do c->mate=(uint8_t)(1u+mp_rng_below(r,n-1u));while(c->mate==c->culprit);
    c->pub.scene=(uint8_t)(1u+mp_rng_below(r,spots-1u));
    do c->hide=(uint8_t)(1u+mp_rng_below(r,spots-1u));while(c->hide==c->pub.scene);
    c->slot=(uint8_t)(1u+mp_rng_below(r,3));
    /* how people look: trades differ, the marks fit one person only */
    uint8_t trade[8];for(unsigned i=0;i<8u;i++)trade[i]=(uint8_t)i;
    for(unsigned i=7;i;i--){const unsigned j=mp_rng_below(r,i+1u);const uint8_t t=trade[i];trade[i]=trade[j];trade[j]=t;}
    for(unsigned i=1;i<n;i++){c->pub.trade[i]=trade[(i-1u)&7u];c->pub.shoe[i]=(uint8_t)mp_rng_below(r,3);c->pub.hand[i]=mp_rng_below(r,5)<2u;}
    c->pub.shoe[0]=0;c->pub.trade[0]=7;
    /* the day. At the hour itself the innocent are together in twos and
     * threes; nobody else is where it happens. */
    uint8_t order[IT_SEATS];unsigned free_=0;
    for(unsigned i=1;i<n;i++){
        for(unsigned h=0;h<IT_PAST;h++)c->place[i][h]=(uint8_t)(1u+mp_rng_below(r,spots-1u));
        if(i!=c->culprit&&i!=c->mate)order[free_++]=(uint8_t)i;
    }
    for(unsigned i=free_;i>1u;i--){const unsigned j=mp_rng_below(r,i);const uint8_t t=order[i-1u];order[i-1u]=order[j];order[j]=t;}
    uint8_t group[IT_SEATS]={0};unsigned groups=0,used=1u<<c->pub.scene|1u<<c->hide;
    for(unsigned i=0;i<free_;){
        unsigned size=free_-i==4u?2u:free_-i<=3u?free_-i:2u+mp_rng_below(r,2),at=0;
        for(unsigned k=0;k<40u;k++){at=1u+mp_rng_below(r,spots-1u);if(!(used>>at&1u))break;}
        used|=1u<<at;
        for(unsigned k=0;k<size&&i<free_;k++,i++){c->place[order[i]][c->slot]=(uint8_t)at;group[order[i]]=(uint8_t)size;}
        groups++;
    }
    c->place[c->culprit][c->slot]=c->pub.scene;c->place[c->culprit][c->slot+1u]=c->hide;
    if(c->mate!=MP_NONE)c->place[c->mate][c->slot]=c->pub.scene;
    /* what was left behind */
    my_clue(c,MY_C_SHOE,c->pub.shoe[c->culprit],c->pub.scene);
    my_clue(c,MY_C_LEAD,c->hide,c->pub.scene);
    if(c->mate!=MP_NONE)my_clue(c,MY_C_TWO,0,c->pub.scene);
    my_clue(c,MY_C_TRADE,MY_STUFF(c->pub.trade[c->culprit]),c->hide);
    const int hand=s->difficulty<MP_DIFF_ADVANCED;                /* the clever cases leave one mark less */
    unsigned tool=c->hide;                                        /* later on the tool lies where no trail leads */
    if(hand&&s->difficulty>=MP_DIFF_STANDARD)do tool=1u+mp_rng_below(r,spots-1u);while(tool==c->hide||tool==c->pub.scene);
    if(hand)my_clue(c,MY_C_HAND,c->pub.hand[c->culprit],tool);
    my_clue(c,MY_C_LOOT,0,c->hide);
    c->pub.lo=c->pub.hi=c->slot;
    if(s->difficulty>=MP_DIFF_STANDARD){                          /* the hour is not told, only the time between */
        if(mp_rng_below(r,2))c->pub.lo--;else c->pub.hi++;
        my_clue(c,MY_C_TIME,c->slot,c->pub.scene);
    }
    /* nobody else fits every mark, unless two people can vouch for them */
    for(unsigned i=1;i<n;i++){
        if(i==c->culprit)continue;
        int fits=1;for(unsigned k=0;k<c->pub.nclue;k++)if(my_fits(&c->pub,i,c->clue[k].kind,c->clue[k].value)<0)fits=0;
        if(fits&&(i==c->mate||group[i]<3u))c->pub.shoe[i]=(uint8_t)((c->pub.shoe[i]+1u+mp_rng_below(r,2))%3u);
    }
    /* one innocent has a secret of their own */
    if(s->twist&&free_>=4u){
        for(unsigned k=0;k<free_;k++)if(group[order[k]]==2u||k+1u==free_){c->liar=order[k];break;}
    }
    uint8_t role[IT_SEATS]={MY_DETECTIVE};
    for(unsigned i=1;i<n;i++)role[i]=i==c->culprit?MY_CULPRIT:i==c->mate?MY_HELPER:MY_RESIDENT;
    memset(s->mind,0,sizeof(s->mind));
    for(unsigned i=0;i<n;i++){memset(s->mind[i].saw,0xFF,sizeof(s->mind[i].saw));s->mind[i].self[0]=0xFF;}
    it_deal(s,role);
    /* a memory of one's own day, and of nothing more */
    for(unsigned i=1;i<n;i++)for(unsigned h=0;h<IT_PAST;h++){
        it_fact(&s->mind[i],MP_F_SELF,h,i,c->place[i][h],0);
        for(unsigned o=1;o<n;o++)if(o!=i&&c->place[o][h]==c->place[i][h]&&(h==c->slot||mp_rng_unit(r)<0.5f+0.5f*mp_tr(&s->seat[i].traits,MP_T_OBSERVATION)))
            it_fact(&s->mind[i],MP_F_SAW,h,o,c->place[i][h],o==c->culprit&&h==c->slot+1u?1u:0u);
    }
    /* reasons: the true one, and two that lead astray; two people know each */
    for(unsigned i=0;i<IT_SEATS;i++)c->motive[i]=MP_NONE;
    for(unsigned k=0;k<3u;k++){
        const unsigned who=k?1u+mp_rng_below(r,n-1u):c->culprit;if(c->motive[who]!=MP_NONE)continue;
        c->motive[who]=(uint8_t)mp_rng_below(r,6);
        for(unsigned j=0,o;j<2u;j++){do o=1u+mp_rng_below(r,n-1u);while(o==who);
            if(!it_find(&s->mind[o],MP_F_MOTIVE,-1,(int)who,-1))it_fact(&s->mind[o],MP_F_MOTIVE,0,who,c->motive[who],0);}
    }
    /* the place the one who did it will name: with a helper, where others
     * really were; else where they had been earlier */
    c->truth_place=c->place[c->culprit][c->slot?c->slot-1u:0u];
    if(c->truth_place==c->pub.scene||c->truth_place==c->hide||c->mate!=MP_NONE)for(unsigned i=0;i<free_;i++){c->truth_place=c->place[order[i]][c->slot];if(mp_rng_below(r,2))break;}
    if(c->mate!=MP_NONE)s->mind[c->mate].m.lied=s->mind[c->culprit].m.lied=1;
    s->mind[c->culprit].m.lied=1;
    if(c->liar!=MP_NONE)s->mind[c->liar].m.lied=1;
    return groups&&my_solve(s)==1u<<c->culprit;
}
static int my_setup(ItGame *s,const ItGround *g){
    MpRng r={s->seed^0x3157E51ull};
    int ok=0;for(unsigned k=0;k<60u&&!ok;k++)ok=my_deal(s,g,&r);
    if(!ok)return 0;
    const MyCase *c=&s->u.my;
    static const uint16_t minutes[IT_LENGTHS]={6,9,13};
    s->limit=(uint32_t)minutes[s->length%IT_LENGTHS]*3600u/IT_TICK;s->nhot=0;
    if(c->pub.lo==c->pub.hi){s->hot[0].hour=c->slot;s->hot[0].spot=c->pub.scene;s->nhot=1;}
    char text[100];snprintf(text,sizeof(text),my_kind[c->pub.kind].brief,it_spot_name(&g->p,c->pub.scene));it_note(s,"%s",text);
    if(c->pub.lo==c->pub.hi)it_note(s,"It was %s. Nobody has left since. Find out who did it.",it_when(99,c->slot));
    else it_note(s,"It was %s or %s. Nobody has left since.",it_when(99,c->pub.lo),it_when(99,c->pub.hi));
    it_note(s,"Search where it happened, ask people, then accuse one. A judge comes before nightfall.");
    return 1;
}
/* ---- what people say ---- */
static inline unsigned my_place_told(const MyCase *c,unsigned who,unsigned hour){
    if(hour==c->slot){
        if(who==c->culprit||who==c->mate)return c->truth_place;
        if(who==c->liar)return c->place[who][hour?hour-1u:hour+1u];
    }
    if(who==c->culprit&&hour==c->slot+1u)return c->truth_place;      /* the hour it was hidden */
    return hour<IT_PAST?c->place[who][hour]:IT_NOWHERE;
}
static inline void my_answer_saw(ItGame *s,const ItGround *g,unsigned who,unsigned to,unsigned hour){
    MyCase *c=&s->u.my;MpRng *r=&s->mind[who].m.rng;const MpTraits *t=&s->seat[who].traits;
    if(hour==c->slot&&who==c->mate){(void)it_say(s,g,to,it_stmt(who,MP_S_SAW,c->culprit,c->truth_place,hour,0));s->stats.lies++;return;}
    if(hour==c->slot&&who==c->culprit){
        if(mp_rng_unit(r)<mp_tr(t,MP_T_DECEPTION)*0.8f){        /* puts it on somebody who has no friends near */
            unsigned x=MP_NONE,k=0;for(unsigned i=1;i<s->n;i++)if(i!=who&&i!=c->mate&&mp_rng_below(r,++k)==0u)x=i;
            (void)it_say(s,g,to,it_stmt(who,MP_S_SAW,x,c->pub.scene,hour,0));s->stats.lies++;return;}
        (void)it_say(s,g,to,it_stmt(who,MP_S_SILENT,MP_NONE,IT_NOWHERE,hour,0));return;
    }
    /* first what has not been told to this listener; the live hours count too */
    const ItMind *q=&s->mind[who];
    for(unsigned pass=0;pass<2u;pass++)for(unsigned f=0;f<q->m.nfact;f++){
        const MpFact *x=&q->m.fact[f];
        if(x->kind!=MP_F_SAW||x->subject==to||(pass?!(x->mask&&x->night>=IT_PAST):x->night!=hour))continue;
        int told=0;const ItMind *o=&s->mind[to];
        for(unsigned e=0;e<it_ears(o)&&!told;e++)told=o->ear[e].speaker==who&&o->ear[e].type==MP_S_SAW&&o->ear[e].subject==x->subject&&o->ear[e].night==x->night&&o->ear[e].subject2==x->value;
        if(told)continue;
        (void)it_say(s,g,to,it_stmt(who,MP_S_SAW,x->subject,x->value,x->night,x->mask));return;
    }
    (void)it_say(s,g,to,it_stmt(who,MP_S_SILENT,MP_NONE,IT_NOWHERE,hour,0));
}
static inline void my_gossip(ItGame *s,const ItGround *g,unsigned who,unsigned to){
    ItMind *q=&s->mind[who];MpRng *r=&q->m.rng;unsigned pick=0,k=0;
    for(unsigned f=0;f<q->m.nfact;f++)if(q->m.fact[f].kind==MP_F_MOTIVE&&q->m.fact[f].subject!=to&&q->m.fact[f].subject!=who&&mp_rng_below(r,++k)==0u)pick=f;
    ItView v;it_view(s,g,who,&v);float sure;const unsigned top=it_suspect(&v,&sure);
    if(k&&(mp_rng_below(r,3)||sure<0.4f))(void)it_say(s,g,to,it_stmt(who,MP_S_MOTIVE,q->m.fact[pick].subject,IT_NOWHERE,0,q->m.fact[pick].value));
    else if(top!=MP_NONE&&top!=to&&top&&(sure>0.3f||mp_tr(&s->seat[who].traits,MP_T_SUSPICION)>0.6f))(void)it_say(s,g,to,it_stmt(who,MP_S_ACCUSE,top,IT_NOWHERE,0,0));
    else(void)it_say(s,g,to,it_stmt(who,MP_S_SILENT,MP_NONE,IT_NOWHERE,0,0));
}
/* How many marks a seat holds against somebody; a mark that does not fit
 * counts far more the other way. */
static inline int my_against(const MyCase *c,unsigned bits,unsigned who,unsigned *fits){
    int n=0;unsigned f=0;
    for(unsigned k=0;k<c->pub.nclue;k++)if(bits>>k&1u){const int d=my_fits(&c->pub,who,c->clue[k].kind,c->clue[k].value);n+=d>0?1:d<0?-3:0;f+=d>0;}
    if(fits)*fits=f;
    return n;
}
static inline int my_caught(const ItMind *q,unsigned who){
    if(it_find(q,MP_F_LIE,-1,(int)who,-1))return 1;
    for(unsigned i=0;i<it_ears(q);i++)if(q->ear[i].type==MP_S_PLACE&&q->ear[i].speaker==who)
        for(unsigned k=0;k<it_ears(q);k++)if(q->ear[k].type==MP_S_SAW&&q->ear[k].subject==who&&q->ear[k].night==q->ear[i].night&&q->ear[k].subject2!=q->ear[i].subject2)return 1;
    return 0;
}
static inline void my_end(ItGame *s,unsigned ending){
    MyCase *c=&s->u.my;c->ending=(uint8_t)ending;
    static const uint8_t grade[MY_ENDINGS]={0,3,2,3,1,1,0,0};static const uint8_t gp[MY_ENDINGS]={0,180,120,140,50,40,0,0};
    const int caught=ending==MY_E_PROVEN||ending==MY_E_RIGHT||ending==MY_E_TOWN;
    uint32_t w=ending==MY_E_PROVEN||ending==MY_E_RIGHT||ending==MY_E_SETTLED?1u:0u;
    if(!caught)w|=1u<<c->culprit|(c->mate!=MP_NONE?1u<<c->mate:0u);
    if(caught)for(unsigned i=1;i<s->n;i++)if(i!=c->culprit&&i!=c->mate){w|=1u<<i;if(w&1u)s->end.regard[i]=6;}
    if(ending==MY_E_WRONG&&c->accused<s->n)s->end.regard[c->accused]=-30;
    if(ending==MY_E_SETTLED)s->end.regard[c->culprit]=40;else if(w&1u)s->end.regard[c->culprit]=-15;
    it_over(s,caught?0u:1u,w,grade[ending],gp[ending]+(c->recovered?40u:0u));
}
static inline void my_hearing(ItGame *s,unsigned caller,unsigned whom){
    MyCase *c=&s->u.my;c->accused=(uint8_t)whom;
    it_meet(s,1,caller,whom,1);
    c->pub.shown|=c->got[caller];
    unsigned f;(void)f;
    for(unsigned i=0;i<s->n;i++)for(unsigned k=0;k<c->pub.nclue;k++)if(c->pub.shown>>k&1u){
        const int d=my_fits(&c->pub,whom,c->clue[k].kind,c->clue[k].value);
        if(d)mp_nudge(&s->mind[i].m,&s->seat[i].traits,whom,d>0?1.3f:-2.4f);}
}
static void my_tell(ItGame *s,const ItGround *g,unsigned from,unsigned to,const MpStmt *st){
    MyCase *c=&s->u.my;MpRng *r=&s->mind[to].m.rng;const MpTraits *t=&s->seat[to].traits;
    c->talked|=(uint8_t)(from==0?1u:0u);
    if(s->seat[to].human)return;
    switch(st->type){
    case MP_S_ASK_PLACE:{
        const unsigned at=my_place_told(c,to,st->night);
        s->stats.lies+=at!=c->place[to][st->night%IT_PAST];
        (void)it_say(s,g,from,it_stmt(to,MP_S_PLACE,MP_NONE,at,st->night,0));break;}
    case MP_S_ASK_SAW:my_answer_saw(s,g,to,from,st->night);break;
    case MP_S_GREET:my_gossip(s,g,to,from);break;
    case MP_S_ACCUSE:case MP_S_MOTIVE:if(st->subject==to)(void)it_say(s,g,from,it_stmt(to,MP_S_DENY,MP_NONE,IT_NOWHERE,0,0));break;
    case MP_S_CONTRADICT:{
        unsigned fits;const int marks=my_against(c,c->got[from],to,&fits),caught=my_caught(&s->mind[from],to);
        if(to==c->liar&&caught){                         /* only a private matter */
            s->mind[to].m.lied=0;c->liar=MP_NONE;(void)it_say(s,g,from,it_stmt(to,MP_S_REVISE,MP_NONE,c->place[to][c->slot],c->slot,0));
            (void)it_say(s,g,from,it_stmt(to,MP_S_PLACE,MP_NONE,c->place[to][c->slot],c->slot,0));break;}
        if(to==c->culprit&&marks>=2&&mp_rng_unit(r)<0.16f*(float)marks+(caught?0.25f:0.0f)+0.4f*(mp_tr(t,MP_T_EMPATHY)-0.5f)+0.4f*(0.5f-mp_tr(t,MP_T_COURAGE))){
            c->confessed|=(uint8_t)(1u<<(from&7u));(void)it_say(s,g,from,it_stmt(to,MP_S_CONFESS,MP_NONE,IT_NOWHERE,0,0));break;}
        s->mind[to].m.trust[from]=mp_clampf(s->mind[to].m.trust[from]-0.8f,-3,3);
        (void)it_say(s,g,from,it_stmt(to,MP_S_DENY,MP_NONE,IT_NOWHERE,0,0));break;}
    default:break;}
}
/* ---- acts at a spot ---- */
#define MY_USE_SEARCH 1u
#define MY_USE_MOVE 0x81u
#define MY_USE_ACCUSE 0x40u
static void my_use(ItGame *s,const ItGround *g,unsigned who,unsigned arg){
    MyCase *c=&s->u.my;const unsigned at=s->body[who].to;
    if(arg>=MY_USE_ACCUSE&&arg<0x80u){my_hearing(s,who,arg-MY_USE_ACCUSE);return;}
    if(arg==MY_USE_MOVE){                                 /* it is carried to a better place, and that can be seen */
        for(unsigned k=0;k<c->pub.nclue;k++)if(c->clue[k].kind==MY_C_LOOT&&c->clue[k].spot==at){
            unsigned to;do to=1u+mp_rng_below(&s->rng,g->p.n-1u);while(to==at||to==c->pub.scene);
            c->clue[k].spot=(uint8_t)to;c->moved=1;s->body[who].carry=1;}
        return;
    }
    for(unsigned k=0;k<c->pub.nclue;k++){
        if(c->clue[k].spot!=at||(c->got[who]>>k&1u))continue;
        if(!s->seat[who].human&&mp_rng_unit(&s->rng)>0.45f+0.5f*mp_tr(&s->seat[who].traits,MP_T_OBSERVATION)+0.05f*(float)s->difficulty)return;    /* overlooked: look again */
        c->got[who]|=(uint8_t)(1u<<k);it_fact(&s->mind[who],MP_F_CLUE,it_hour(s),who,k,0);s->stats.goals++;
        const unsigned kind=c->clue[k].kind,v=c->clue[k].value;
        if(kind==MY_C_LOOT&&!c->recovered){c->recovered=(uint8_t)(who+1u);}
        if(!who){
            switch(kind){
            case MY_C_SHOE:it_note(s,"Footprints. Whoever stood here wore %s.",my_shoe[v]);break;
            case MY_C_LEAD:it_note(s,"A trail of drops and broken straw. It leads toward the %s.",it_spot_name(&g->p,v));break;
            case MY_C_TIME:it_note(s,"A burnt-down candle. By its length, it was %s.",it_when(99,v));break;
            case MY_C_HAND:it_note(s,"A knot, tied by somebody who uses the %s hand.",my_hand[v]);break;
            case MY_C_TRADE:it_note(s,"Fingermarks of %s on the wood.",my_stuff[v]);break;
            case MY_C_LOOT:it_note(s,"%s",my_kind[c->pub.kind].loot);break;
            default:it_note(s,"The dust is trodden twice over. Two people were here.");break;}
        }
        return;
    }
    it_fact(&s->mind[who],MP_F_SITE,it_hour(s),who,at,1);      /* nothing (more) here */
    if(!who)it_note(s,"Nothing more to find at the %s.",it_spot_name(&g->p,at));
}
/* ---- decisions ----
 * Knowledge here: the public board, the own marks (facts), the ears. */
static inline unsigned my_bits(const ItMind *q){unsigned b=0;for(unsigned f=0;f<q->m.nfact;f++)if(q->m.fact[f].kind==MP_F_CLUE)b|=1u<<q->m.fact[f].value;return b;}
typedef struct {MyBoard pub;MyClue clue[MY_CLUES];uint8_t got;} MySheet;      /* the marks this seat has found, no others */
static inline unsigned my_left(const ItView *v,const MySheet *m,unsigned hour,uint32_t *mask){
    unsigned n=0;uint32_t left=0;
    for(unsigned i=1;i<v->n;i++){
        int fits=1;uint32_t with=0;if(i==v->v.me->self)continue;
        for(unsigned k=0;k<MY_CLUES;k++)if((m->got>>k&1u)&&my_fits(&m->pub,i,m->clue[k].kind,m->clue[k].value)<0)fits=0;
        for(unsigned e=0;e<it_ears(v->mind);e++){const MpStmt *o=&v->mind->ear[e];
            if(o->type==MP_S_SAW&&o->subject==i&&o->night==hour&&o->subject2!=m->pub.scene)with|=1u<<o->speaker;}
        if(it_find(v->mind,MP_F_SAW,(int)hour,(int)i,-1))with|=3u;              /* seen with one's own eyes */
        if(fits&&!(with&(with-1u))){left|=1u<<i;n++;}
    }
    if(mask)*mask=left;
    return n;
}
static void my_decide(const ItView *v,MpRng *r,ItChoice *c){
    const MySheet *m=(const MySheet*)v->mine;const MpTraits *t=v->v.traits;const unsigned me=v->v.me->self,role=v->v.me->role;
    const unsigned spots=v->g->p.n;
    unsigned lead=IT_NOWHERE,marks=0,hour=m->pub.lo;
    for(unsigned k=0;k<MY_CLUES;k++)if(m->got>>k&1u){
        if(m->clue[k].kind==MY_C_LEAD)lead=m->clue[k].value;
        if(m->clue[k].kind==MY_C_TIME)hour=m->clue[k].value;
        marks+=m->clue[k].kind==MY_C_SHOE||m->clue[k].kind==MY_C_HAND||m->clue[k].kind==MY_C_TRADE;}
    const int keen=role==MY_DETECTIVE||(role==MY_RESIDENT&&mp_tr(t,MP_T_INTELLIGENCE)+mp_tr(t,MP_T_OBSERVATION)>1.45f);
    if(keen){
        const int late=v->limit&&v->tick*4u>v->limit*3u;
        uint32_t left;const unsigned n=my_left(v,m,hour,&left);
        for(unsigned k=0;k<2u;k++){                       /* where it happened, then where the trail leads */
            const unsigned at=k?lead:m->pub.scene;
            if(at>=spots||it_find(v->mind,MP_F_SITE,-1,(int)me,(int)at))continue;
            if(v->spot==at){c->act=IT_ACT_USE;c->arg=MY_USE_SEARCH;c->ticks=(uint16_t)(14u-v->v.difficulty*2u);}
            else{c->act=IT_ACT_GO;c->to=(uint8_t)at;}
            return;
        }
        if((role==MY_DETECTIVE||v->tick*5u>v->limit*3u)&&n==1u&&marks>=2u&&(marks>=3u||it_ears(v->mind)>4u||late)){      /* a neighbour may be quicker than you */
            unsigned x=1;while(!(left>>x&1u))x++;
            if(v->spot==0u){c->act=IT_ACT_USE;c->arg=(uint8_t)(MY_USE_ACCUSE+x);c->ticks=2;}else{c->act=IT_ACT_GO;c->to=0;}
            return;
        }
        if(role==MY_DETECTIVE&&late){                     /* no more time: the best guess */
            unsigned x=MP_NONE;float b=-9;
            for(unsigned i=1;i<v->n;i++)if((!left||(left>>i&1u))&&v->v.me->evil[i]>b){b=v->v.me->evil[i];x=i;}
            if(v->spot==0u){c->act=IT_ACT_USE;c->arg=(uint8_t)(MY_USE_ACCUSE+x);c->ticks=2;}else{c->act=IT_ACT_GO;c->to=0;}
            return;
        }
        if(n>1u&&marks<3u&&mp_rng_below(r,3)==0u){         /* something may lie where no trail leads */
            unsigned best=IT_NOWHERE,d=255;const unsigned here=IT_CELL(v->self->x,v->self->y);
            for(unsigned k=1;k<spots;k++)if(!it_find(v->mind,MP_F_SITE,-1,(int)me,(int)k)&&v->g->far[k][here]<d){d=v->g->far[k][here];best=k;}
            if(best<spots){if(v->spot==best){c->act=IT_ACT_USE;c->arg=MY_USE_SEARCH;c->ticks=12;}else{c->act=IT_ACT_GO;c->to=(uint8_t)best;}return;}
        }
        /* people: someone not asked yet, nearest first; who saw whom, then where they were */
        for(unsigned round=0;round<2u;round++)for(unsigned pass=0;pass<2u;pass++)for(unsigned k=1;k<v->n;k++){
            const unsigned i=1u+(k+me+v->hour)%(v->n-1u);int asked=0;
            if(i==me||(!pass&&v->at[i]==IT_UNSEEN))continue;
            const unsigned want=round?MP_S_PLACE:MP_S_SAW;
            for(unsigned e=0;e<it_ears(v->mind)&&!asked;e++){const MpStmt *o=&v->mind->ear[e];
                asked=o->speaker==i&&(o->night==hour)&&(o->type==want||(want==MP_S_SAW&&o->type==MP_S_SILENT));}
            if(asked)continue;
            if(v->at[i]==IT_UNSEEN&&role!=MY_DETECTIVE)break;
            if(v->at[i]==IT_UNSEEN){                      /* go and look for them: no idea where, so round the places */
                c->act=IT_ACT_GO;c->to=(uint8_t)mp_rng_below(r,spots);return;}
            c->act=IT_ACT_TALK;c->with=(uint8_t)i;c->st=it_stmt(me,round?MP_S_ASK_PLACE:MP_S_ASK_SAW,i,IT_NOWHERE,hour,0);return;
        }
        if(role==MY_DETECTIVE){                           /* all asked, more than one left: press the likeliest */
            for(unsigned i=1;i<v->n;i++)if((left>>i&1u)&&v->at[i]!=IT_UNSEEN&&mp_rng_below(r,2)){
                c->act=IT_ACT_TALK;c->with=(uint8_t)i;c->st=it_stmt(me,MP_S_CONTRADICT,i,IT_NOWHERE,hour,0);return;}
            c->act=IT_ACT_GO;c->to=(uint8_t)mp_rng_below(r,spots);return;
        }
    }
    /* the one who did it, when bold: the thing itself to a better place, while nobody looks */
    if(role==MY_CULPRIT&&lead<spots&&v->tick>150u&&mp_tr(t,MP_T_RISK)>0.45f&&!v->self->carry){
        unsigned near_=0;for(unsigned i=0;i<v->n;i++)near_+=i!=me&&v->at[i]!=IT_UNSEEN;
        if(v->spot==lead&&!near_){c->act=IT_ACT_USE;c->arg=MY_USE_MOVE;c->ticks=8;return;}
        if(mp_rng_unit(r)<0.25f){c->act=IT_ACT_GO;c->to=(uint8_t)lead;return;}
    }
    const float x=mp_rng_unit(r),social=0.25f+0.45f*mp_tr(t,MP_T_CONFIDENCE);
    const unsigned with=it_company(v,r,1u<<0);
    if(with!=IT_NOWHERE&&x<social){                       /* a word with whoever is near */
        c->act=IT_ACT_TALK;c->with=(uint8_t)with;const unsigned k=mp_rng_below(r,4);
        c->st=it_stmt(me,k==0u?MP_S_GREET:k==1u?MP_S_ASK_PLACE:MP_S_ASK_SAW,with,IT_NOWHERE,hour,0);
        if(k==3u){                                        /* volunteers something it saw */
            const MpFact *f=it_find(v->mind,MP_F_SAW,(int)hour,-1,-1);
            if(f&&f->subject!=with&&role==MY_RESIDENT)c->st=it_stmt(me,MP_S_SAW,f->subject,f->value,f->night,f->mask);
        }
        return;
    }
    if(x<social+0.35f){c->act=IT_ACT_GO;c->to=(uint8_t)((x*1000.0f>500.0f)?1u+me%(spots-1u):mp_rng_below(r,spots));return;}      /* to work, or for a stroll */
    c->act=IT_ACT_WAIT;c->ticks=(uint16_t)(10u+mp_rng_below(r,24));
}
static void my_tick(ItGame *s,const ItGround *g){
    MyCase *c=&s->u.my;(void)g;
    if(c->ending)return;
    if(c->confessed&1u&&!s->seat[0].human&&!c->verdict){c->verdict=1;if(mp_tr(&s->seat[0].traits,MP_T_EMPATHY)>0.6f)my_end(s,MY_E_SETTLED);else my_hearing(s,0,c->culprit);return;}
    if(s->tick<s->limit)return;
    /* the judge is here: whoever is surest among the others speaks up */
    unsigned who=1;float best=-9;
    for(unsigned i=1;i<s->n;i++){if(i==c->culprit||i==c->mate)continue;
        ItView v;it_view(s,g,i,&v);float sure;const unsigned top=it_suspect(&v,&sure);
        if(top!=MP_NONE&&top&&sure>best){best=sure;who=i;c->accused=(uint8_t)top;}}
    if(best<0.35f){my_end(s,MY_E_LATE);return;}
    c->verdict=2;my_hearing(s,who,c->accused);
    it_note(s,"The judge is here. %s speaks up: it was %s!",it_name(s,who),it_name(s,c->accused));
}
static void my_speak(const ItView *v,MpRng *r,MpStmt *st){
    const MySheet *m=(const MySheet*)v->mine;const unsigned me=v->v.me->self,x=v->meet_subject;(void)r;
    if(me==x){*st=it_stmt(me,MP_S_DENY,MP_NONE,IT_NOWHERE,0,0);return;}
    if(me==v->meet_caller){*st=it_stmt(me,m->got?MP_S_CLUE:MP_S_ACCUSE,x,m->pub.scene,0,0);return;}
    for(unsigned h=m->pub.lo;h<=m->pub.hi;h++){const MpFact *f=it_find(v->mind,MP_F_SAW,(int)h,(int)x,-1);
        if(f&&v->v.me->role==MY_RESIDENT){*st=it_stmt(me,MP_S_SAW,x,f->value,h,f->mask);return;}}
    const float p=mp_prob(v->v.me->evil[x]);
    *st=it_stmt(me,p>0.55f?MP_S_ACCUSE:p<0.2f?MP_S_DEFEND:MP_S_SILENT,x,IT_NOWHERE,0,0);
}
static unsigned my_vote(const ItView *v,MpRng *r){
    const unsigned x=v->meet_subject,me=v->v.me->self;(void)r;
    if(x==me)return 2;
    if(v->v.me->faction==MP_FAC_HOSTILE)return (v->v.me->team>>x&1u)?2u:1u;       /* glad of another name */
    return mp_prob(v->v.me->evil[x])>0.42f+0.25f*(mp_tr(v->v.traits,MP_T_EMPATHY)-0.5f)?1u:2u;
}
static void my_verdict(ItGame *s,const ItGround *g){
    MyCase *c=&s->u.my;const unsigned x=c->accused,yes=it_votes(s,1),no=it_votes(s,2);char a[24],b[24];(void)g;
    unsigned fits=0;const int marks=my_against(c,c->pub.shown,x,&fits);
    unsigned others=0;for(unsigned i=1;i<s->n;i++)others+=i!=x&&my_against(c,c->pub.shown,i,NULL)==(int)fits;      /* whom the same marks would fit */
    const int proof=marks>=2&&(marks>=3||!others),guilty=proof||yes>no,right=x==c->culprit||x==c->mate;
    it_note(s,"%s say guilty, %s say innocent.%s",it_num(yes,a),it_num(no,b),proof?" But the evidence speaks for itself.":"");
    if(s->meet.caller==0u)my_end(s,!right?guilty?MY_E_WRONG:MY_E_LATE:guilty?proof?MY_E_PROVEN:MY_E_RIGHT:MY_E_FREED);
    else my_end(s,guilty&&right?MY_E_TOWN:guilty?MY_E_WRONG:MY_E_LATE);
    if(c->ending==MY_E_WRONG&&s->meet.caller)s->end.regard[x]=0;
    it_note(s,"%s is %s. It was %s%s%s!",it_name(s,x),guilty?"led away":"let go",it_name(s,c->culprit),c->mate!=MP_NONE?", helped by ":"",c->mate!=MP_NONE?it_name(s,c->mate):"");
}
/* ---- the player ---- */
enum {MY_A_NONE,MY_A_PLACE,MY_A_SAW,MY_A_GOSSIP,MY_A_PAGE,MY_A_PRESS,MY_A_ACCUSE,MY_A_REPORT,MY_A_SPARE,MY_A_SEARCH,MY_A_GUILTY,MY_A_INNOCENT,MY_A_SAY_SAW,MY_A_SAY};
static inline unsigned my_hour(const ItGame *s,unsigned who){
    const MyCase *c=&s->u.my;
    for(unsigned k=0;k<c->pub.nclue;k++)if((c->got[0]>>k&1u)&&c->clue[k].kind==MY_C_TIME)return c->clue[k].value;
    return c->pub.lo+(c->pub.hi>c->pub.lo?c->asked[who%IT_SEATS][0]&1u:0u);
}
static unsigned my_menu(const ItGame *s,const ItGround *g,ItMenu *m){
    const MyCase *c=&s->u.my;const unsigned w=s->talk.seat;(void)g;
    if(s->phase==IT_PH_MEET){
        if(w==IT_NOWHERE)return 0;
        if(s->meet.step==IT_M_VOTE){snprintf(m->text,sizeof(m->text),"%s: And what do you say of %s?",it_name(s,w),it_name(s,c->accused));it_opt(m,"Guilty",MY_A_GUILTY,0);it_opt(m,"Innocent",MY_A_INNOCENT,0);return m->n;}
        snprintf(m->text,sizeof(m->text),"%s: You want to say something?",it_name(s,w));it_opt(m,"Accuse",MY_A_SAY,0);it_opt(m,"Defend",MY_A_SAY,1);it_opt(m,"No",MY_A_NONE,0);return m->n;
    }
    if(w==IT_NOWHERE)return 0;                            /* a spot is searched at once, no question */
    if(w==c->culprit&&(c->confessed&1u)){snprintf(m->text,sizeof(m->text),"%s: What will you do with me?",it_name(s,w));it_opt(m,"Report",MY_A_REPORT,0);it_opt(m,"Let go",MY_A_SPARE,0);return m->n;}
    if(!s->talk.page){
        snprintf(m->text,sizeof(m->text),"%s, %s, %s, %s hand:",it_name(s,w),my_trade[c->pub.trade[w]&7u],my_shoe[c->pub.shoe[w]%3u],my_hand[c->pub.hand[w]&1u]);
        it_opt(m,"Where?",MY_A_PLACE,0);it_opt(m,"Who?",MY_A_SAW,0);it_opt(m,"Talk",MY_A_GOSSIP,0);it_opt(m,"More",MY_A_PAGE,1);
    }else{
        snprintf(m->text,sizeof(m->text),"%s: What is it?",it_name(s,w));
        it_opt(m,"Press",MY_A_PRESS,0);it_opt(m,"Accuse",MY_A_ACCUSE,0);it_opt(m,"Back",MY_A_PAGE,0);
    }
    return m->n;
}
static void my_choose(ItGame *s,const ItGround *g,unsigned act,unsigned arg){
    MyCase *c=&s->u.my;const unsigned w=s->talk.seat;MpStmt st=mp_stmt(0,MP_S_GREET);
    if(act==MY_A_PAGE){s->talk.page=(uint8_t)arg;return;}
    if(s->talk.seat==IT_NOWHERE&&act==MY_A_SEARCH){it_player_use(s,g,MY_USE_SEARCH,8);return;}
    if(act==MY_A_GUILTY||act==MY_A_INNOCENT){s->in.vote=act==MY_A_GUILTY?1u:2u;s->in.ready=1;}
    else if(act==MY_A_SAY){s->in.st=it_stmt(0,arg?MP_S_DEFEND:MP_S_ACCUSE,c->accused,IT_NOWHERE,0,0);s->in.ready=1;}
    else if(w<s->n&&s->phase==IT_PH_PLAY){
        const unsigned h=my_hour(s,w);
        switch(act){
        case MY_A_PLACE:st=it_stmt(0,MP_S_ASK_PLACE,w,IT_NOWHERE,h,0);c->asked[w][0]++;break;
        case MY_A_SAW:st=it_stmt(0,MP_S_ASK_SAW,w,IT_NOWHERE,h,0);c->asked[w][0]++;break;
        case MY_A_GOSSIP:st=it_stmt(0,MP_S_GREET,w,IT_NOWHERE,0,0);break;
        case MY_A_PRESS:st=it_stmt(0,MP_S_CONTRADICT,w,IT_NOWHERE,h,0);break;
        case MY_A_ACCUSE:my_hearing(s,0,w);it_note(s,"To the %s, everybody! You accuse %s.",it_spot_name(&g->p,0),it_name(s,w));s->talk.seat=IT_NOWHERE;return;
        case MY_A_REPORT:my_hearing(s,0,w);it_note(s,"%s comes along quietly.",it_name(s,w));s->talk.seat=IT_NOWHERE;return;
        case MY_A_SPARE:my_end(s,MY_E_SETTLED);it_note(s,"%s gives everything back. Nobody else ever hears of it.",it_name(s,w));s->talk.seat=IT_NOWHERE;return;
        default:s->talk.seat=IT_NOWHERE;return;}
        s->stats.talk++;(void)it_say(s,g,w,st);my_tell(s,g,0,w,&st);
    }
    s->talk.seat=s->talk.spot=IT_NOWHERE;s->talk.page=0;
}
static void my_status(const ItGame *s,const ItGround *g,char *out,size_t cap){
    const MyCase *c=&s->u.my;unsigned n=0;for(unsigned k=0;k<c->pub.nclue;k++)n+=c->got[0]>>k&1u;
    if(s->phase==IT_PH_END)snprintf(out,cap,"The case is closed");
    else if(s->phase==IT_PH_MEET)snprintf(out,cap,s->meet.step==IT_M_VOTE?"Your verdict? Talk to somebody":"The hearing of %s",it_name(s,c->accused));
    else snprintf(out,cap,"Look into the %s. %u clue%s",it_spot_name(&g->p,c->pub.scene),n,n==1u?"":"s");
}
static void my_journal(const ItGame *s,const ItGround *g,ItRow row,void *x){
    const MyCase *c=&s->u.my;const ItMind *q=&s->mind[0];char t[160];
    snprintf(t,sizeof(t),my_kind[c->pub.kind].brief,it_spot_name(&g->p,c->pub.scene));row(x,IT_INK_TEXT,t);
    if(s->end.over){
        IT_R(s->end.won?IT_INK_GOOD:IT_INK_BAD,"The case: %s.",my_ending_name[c->ending%MY_ENDINGS]);
        IT_R(IT_INK_TEXT,"It was %s, %s, at the %s.",it_name(s,c->culprit),it_when(99,c->slot),it_spot_name(&g->p,c->pub.scene));
        if(c->mate!=MP_NONE)IT_R(IT_INK_TEXT,"%s kept watch.",it_name(s,c->mate));
    }
    IT_R(IT_INK_TITLE,"What you found:");
    if(!c->got[0])IT_R(IT_INK_DIM,"Nothing yet. Search the %s.",it_spot_name(&g->p,c->pub.scene));
    for(unsigned k=0;k<c->pub.nclue;k++)if(c->got[0]>>k&1u){const unsigned v=c->clue[k].value;
        switch(c->clue[k].kind){
        case MY_C_SHOE:IT_R(IT_INK_GOOD,"They wore %s.",my_shoe[v]);break;
        case MY_C_LEAD:IT_R(IT_INK_GOOD,"A trail to the %s.",it_spot_name(&g->p,v));break;
        case MY_C_TIME:IT_R(IT_INK_GOOD,"It was %s.",it_when(99,v));break;
        case MY_C_HAND:IT_R(IT_INK_GOOD,"They use the %s hand.",my_hand[v]);break;
        case MY_C_TRADE:IT_R(IT_INK_GOOD,"%s: a %s or a %s.",my_stuff[v],my_trade[v*2u],my_trade[v*2u+1u]);break;
        case MY_C_LOOT:IT_R(IT_INK_GOOD,"You found %s.",my_kind[c->pub.kind].loot_name);break;
        default:IT_R(IT_INK_GOOD,"Two people were there.");break;}}
    IT_R(IT_INK_TITLE,"The people:");
    for(unsigned i=1;i<s->n;i++){
        IT_R(IT_INK_TEXT,"%s: %s, %s, %s hand",it_name(s,i),my_trade[c->pub.trade[i]&7u],my_shoe[c->pub.shoe[i]%3u],my_hand[c->pub.hand[i]&1u]);
        for(unsigned e=0;e<it_ears(q);e++){const MpStmt *o=&q->ear[e];
            if(o->type==MP_S_PLACE&&o->speaker==i&&o->night<IT_PAST)IT_R(IT_INK_DIM,"  says: at the %s %s",it_spot_name(&g->p,o->subject2),it_when(99,o->night));
            if(o->type==MP_S_SAW&&o->subject==i&&o->night<IT_PAST)IT_R(IT_INK_DIM,"  seen by %s: %s %s",it_name(s,o->speaker),it_spot_name(&g->p,o->subject2),it_when(99,o->night));
            if(o->type==MP_S_MOTIVE&&o->subject==i)IT_R(IT_INK_DIM,"  %s knows of a reason",it_name(s,o->speaker));}
        if(it_find(q,MP_F_LIE,-1,(int)i,-1)||my_caught(q,i))IT_R(IT_INK_BAD,"  Their story does not hold.");
    }
}
static const void *my_board(const ItGame *s){return &s->u.my.pub;}
/* One seat's sheet: the marks it has found itself or been shown. The one who
 * did it knows where the thing lies. */
static const void *my_sheet(const ItGame *s,unsigned who){
    static MySheet m[2];static unsigned at;MySheet *o=&m[at++&1u];const MyCase *c=&s->u.my;
    memset(o,0,sizeof(*o));o->pub=c->pub;o->pub.nclue=0;
    const unsigned bits=my_bits(&s->mind[who])|c->pub.shown;
    for(unsigned k=0;k<c->pub.nclue;k++)if(bits>>k&1u){o->clue[k]=c->clue[k];o->got|=(uint8_t)(1u<<k);}
    if(who==c->culprit&&!c->moved)for(unsigned k=0;k<c->pub.nclue;k++)if(c->clue[k].kind==MY_C_LEAD){o->clue[k]=c->clue[k];o->got|=(uint8_t)(1u<<k);}
    for(unsigned k=0;k<MY_CLUES;k++)if(o->clue[k].kind==MY_C_LOOT)o->clue[k].spot=0;
    return o;
}
static const char *my_mark(const ItGame *s,const ItGround *g,unsigned spot,unsigned *look){
    const MyCase *c=&s->u.my;
    *look=0;
    if(spot==c->pub.scene)*look=1;
    for(unsigned k=0;k<c->pub.nclue;k++)if((c->got[0]>>k&1u)&&c->clue[k].kind==MY_C_LEAD&&c->clue[k].value==spot)*look=1;
    return it_spot_name(&g->p,spot);
}
static const ItRules my_rules={&my_ruleset,6,9,my_setup,my_tick,my_decide,my_use,my_tell,my_speak,my_vote,my_verdict,my_menu,my_choose,my_status,my_journal,my_board,my_sheet,my_mark};
#endif
