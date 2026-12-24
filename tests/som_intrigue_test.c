/* The Expansion of Intrigue without a ROM: tournaments of the computer
 * against itself in every mode, on grounds of rooms and corridors, and what
 * must always hold: a mystery can be solved, nobody decides by what it
 * cannot know, a game saved goes on as it would have, a reward is paid once.
 *   som-intrigue-test [games] [mode] [part]   part: 0-2 one level, 3 leaks, 4 saves, 5 cases
 * The parts do not depend on each other and may run side by side. */
#include <assert.h>
#include <math.h>
#include <time.h>
#include "som_intrigue_rules.h"
#include "som_manaplay_invite.h"

static void ground(ItGround *g,unsigned want,uint64_t seed){
    MpRng r={seed};uint8_t floor[IT_CELLS/8u],mid[6][2];
    for(;;){
        memset(floor,0,sizeof(floor));int px=20,py=32;
#define DIG(X,Y) do{const int x_=(X),y_=(Y);if(x_>0&&y_>0&&x_<(int)IT_W-1&&y_<(int)IT_H-1)floor[IT_CELL(x_,y_)>>3]|=(uint8_t)(1u<<(IT_CELL(x_,y_)&7u));}while(0)
        for(int y=28;y<38;y++)for(int x=14;x<27;x++)DIG(x,y);
        for(unsigned k=0;k<6u;k++){
            const int w=5+(int)mp_rng_below(&r,6),h=4+(int)mp_rng_below(&r,4),x0=2+(int)mp_rng_below(&r,(unsigned)(29-w)),y0=3+(int)mp_rng_below(&r,(unsigned)(34-h));
            for(int y=y0;y<y0+h;y++)for(int x=x0;x<x0+w;x++)DIG(x,y);
            const int cx=x0+w/2,cy=y0+h/2;mid[k][0]=(uint8_t)cx;mid[k][1]=(uint8_t)cy;
            for(int x=px;x!=cx;x+=cx>x?1:-1){DIG(x,py);DIG(x,py+1);}
            for(int y=py;y!=cy;y+=cy>y?1:-1){DIG(cx,y);DIG(cx+1,y);}
            px=cx;py=cy;
        }
        if(it_ground_build(g,floor,NULL,mid,6,want,(unsigned)(seed%IT_KINDS),seed)>=(want<9u?want:9u))return;
    }
}
static double now_us(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (double)t.tv_sec*1e6+(double)t.tv_nsec/1e3;}
static ItGame s,t;static ItGround g,h;
static unsigned wants(unsigned mode){return mode==IT_HUNT?12u:mode==IT_GUILD?8u:9u;}
static void begin(ItRecord *rec,unsigned mode,uint64_t seed,int level,unsigned people){
    rec->cfg[mode].level=(uint8_t)(level+1);rec->cfg[mode].people=(uint8_t)people;
    ground(&g,wants(mode),seed*31u+mode);
    if(!it_begin(&s,&g,rec,mode,"Boy",0,0,seed*7919u+mode)){fprintf(stderr,"mode %u seed %llu does not begin\n",mode,(unsigned long long)seed);abort();}
}
static void play(void){
    s.nnote=0;
    for(uint32_t k=0;s.phase!=IT_PH_END;k++){it_tick(&s,&g);s.nnote=0;assert(k<30000u);}
}
/* ---- a mystery holds together ---- */
static void test_cases(void){
    unsigned kinds=0,helpers=0,liars=0,late=0;ItRecord rec;it_record_init(&rec);
    for(unsigned k=0;k<3000u;k++){
        begin(&rec,IT_MYSTERY,k+1u,(int)(k%3u),6u+k%4u);
        const MyCase *c=&s.u.my;kinds|=1u<<c->pub.kind;helpers+=c->mate!=MP_NONE;liars+=c->liar!=MP_NONE;late+=c->pub.lo!=c->pub.hi;
        assert(my_solve(&s)==1u<<c->culprit);
        assert(c->pub.scene!=c->hide&&c->pub.scene&&c->hide);
        for(unsigned i=1;i<s.n;i++){
            /* nobody was at the scene but those who did it */
            assert((c->place[i][c->slot]==c->pub.scene)==(i==c->culprit||i==c->mate));
            /* and nobody remembers what they were not there to see */
            for(unsigned f=0;f<s.mind[i].m.nfact;f++){const MpFact *x=&s.mind[i].m.fact[f];
                if(x->kind==MP_F_SELF)assert(c->place[i][x->night]==x->value);
                if(x->kind==MP_F_SAW)assert(c->place[i][x->night]==x->value&&c->place[x->subject][x->night]==x->value);
                assert(x->kind!=MP_F_CLUE);
                assert(x->kind==MP_F_SELF||x->kind==MP_F_SAW||x->kind==MP_F_MOTIVE);}
        }
    }
    assert(kinds==(1u<<MY_KINDS)-1u&&helpers>300u&&liars>1000u&&late>500u);
    printf("mysteries: 3000 cases, each leaves one name; %u with a helper, %u with an innocent liar\n",helpers,liars);
}
/* ---- nobody decides by what it cannot know ----
 * Everything hidden from a seat is replaced by other things; the seat must
 * decide the same. */
static void scramble(ItGame *x,unsigned me){
    MpRng r={x->seed^0xBADu};
    for(unsigned i=0;i<x->n;i++)if(i!=me){
        ItMind *q=&x->mind[i];
        for(unsigned f=0;f<q->m.nfact;f++){q->m.fact[f].subject=(uint8_t)mp_rng_below(&r,x->n);q->m.fact[f].value^=1u;}
        for(unsigned k=0;k<MP_MAX;k++){q->m.evil[k]=-q->m.evil[k];q->m.trust[k]=1;}
        q->nseen=0;q->m.rng.s^=99u;q->m.lied^=1u;
        for(unsigned k=0;k<MP_TRAITS;k++)x->seat[i].traits.v[k]=(uint8_t)(100u-x->seat[i].traits.v[k]);
    }
    x->rng.s^=0x1234u;x->seed^=0x77u;
    switch(x->mode){
    case IT_MYSTERY:{MyCase *c=&x->u.my;const unsigned role=x->mind[me].m.role;
        if(role!=MY_CULPRIT&&role!=MY_HELPER){do c->culprit=(uint8_t)(1u+mp_rng_below(&r,x->n-1u));while(c->culprit==me);c->mate=MP_NONE;}
        c->liar=MP_NONE;if(role!=MY_CULPRIT)c->moved^=1u;c->truth_place=1;
        for(unsigned i=0;i<x->n;i++)if(i!=me){for(unsigned k=0;k<IT_PAST;k++)c->place[i][k]=0;c->motive[i]=0;c->got[i]^=0x7Fu;}
        const unsigned bits=my_bits(&x->mind[me])|c->pub.shown;
        for(unsigned k=0;k<c->pub.nclue;k++)if(!(bits>>k&1u)&&!(role==MY_CULPRIT&&c->clue[k].kind==MY_C_LEAD))c->clue[k]=(MyClue){MY_C_SHOE,2,3,0};
        break;}
    case IT_GUILD:{GdWork *w=&x->u.gd;
        for(unsigned i=0;i<x->n;i++)if(i!=me){w->role[i]=(uint8_t)mp_rng_below(&r,GD_ROLES);w->own[i].errand^=1u;w->own[i].cool^=7u;w->own[i].parcels^=1u;for(unsigned k=0;k<w->own[i].ntask;k++)w->own[i].left[k]^=1u;}
        for(unsigned p=0;p<IT_SPOTS;p++)for(unsigned k=0;k<3u;k++)w->log[p][k][0]=(uint8_t)mp_rng_below(&r,x->n);
        for(unsigned i=0;i<x->n;i++)w->body[i]=0;
        break;}
    case IT_COURT:{CtCourt *c=&x->u.ct;
        for(unsigned i=0;i<x->n;i++)if(i!=me){CtSheet *o=&c->own[i];o->goal=(uint8_t)mp_rng_below(&r,CT_GOALS);o->target=(uint8_t)mp_rng_below(&r,x->n);o->gold^=31u;o->stance^=0xFFu;o->letter^=1u;o->forged^=1u;memset(o->word,1,sizeof(o->word));o->fear^=1u;for(unsigned k=0;k<CT_CLAIMS;k++)o->like[k]=(int8_t)-o->like[k];}
        for(unsigned i=0;i<x->n;i++)c->sin[i]^=1u;
        for(unsigned p=0;p<IT_SPOTS;p++)c->secret[p]=(uint8_t)mp_rng_below(&r,x->n+1u);
        c->proof_true^=1u;break;}
    case IT_HUNT:{ThHunt *h=&x->u.th;
        for(unsigned i=0;i<x->n;i++)if(i!=me){ThSheet *o=&h->own[i];o->load^=7u;o->ally=(uint8_t)mp_rng_below(&r,x->n);o->plan^=1u;o->trap^=1u;for(unsigned p=0;p<IT_SPOTS;p++){o->worth[p]^=3u;o->open[p]^=1u;}h->pot[i]^=9u;}
        for(unsigned p=0;p<IT_SPOTS;p++){h->worth[p]=(uint8_t)mp_rng_below(&r,10);h->open[p]^=1u;h->trap[p]=(uint8_t)mp_rng_below(&r,x->n);}
        break;}
    default:break;}
}
static unsigned long leak_checks;
static uint64_t k_seed(unsigned i){return s.tick*131u+i;}
static void leak_check(void){
    for(unsigned i=0;i<s.n;i++){
        if(s.body[i].out)continue;
        t=s;scramble(&t,i);ItView a,b;ItChoice ca,cb;memset(&ca,0,sizeof(ca));memset(&cb,0,sizeof(cb));
        const ItRules *r=it_rules(s.mode);MpRng ra={k_seed(i)},rb=ra;
        it_view(&s,&g,i,&a);r->decide(&a,&ra,&ca);it_view(&t,&g,i,&b);r->decide(&b,&rb,&cb);
        if(memcmp(&ca,&cb,sizeof(ca))){fprintf(stderr,"LEAK mode %u seat %u role %u tick %u: act %u/%u to %u/%u with %u/%u arg %u/%u\n",s.mode,i,s.mind[i].m.role,s.tick,ca.act,cb.act,ca.to,cb.to,ca.with,cb.with,ca.arg,cb.arg);abort();}
        leak_checks++;
        if(s.phase==IT_PH_MEET){
            MpStmt sa=mp_stmt((uint8_t)i,MP_S_SILENT),sb=sa;ra.s=rb.s=i+77u;
            it_view(&s,&g,i,&a);r->speak(&a,&ra,&sa);const unsigned va=r->vote(&a,&ra);it_view(&t,&g,i,&b);r->speak(&b,&rb,&sb);
            if(memcmp(&sa,&sb,sizeof(sa))||va!=r->vote(&b,&rb)){fprintf(stderr,"LEAK at a meeting, mode %u seat %u role %u\n",s.mode,i,s.mind[i].m.role);abort();}
            leak_checks++;
        }
    }
}
static void test_leaks(unsigned mode){
    ItRecord rec;it_record_init(&rec);
    for(unsigned k=0;k<60u;k++){begin(&rec,mode,900u+k,(int)(k%3u),7u);
        for(uint32_t n=0;s.phase!=IT_PH_END&&n<30000u;n++){it_tick(&s,&g);s.nnote=0;if(n%23u==0u||(s.phase==IT_PH_MEET&&n%5u==0u))leak_check();}}
}
/* A game saved in the middle goes on exactly as it would have. */
static void test_save(unsigned mode){
    static uint8_t buf[IT_SAVE_SIZE];ItRecord rec;it_record_init(&rec);
    for(unsigned k=0;k<12u;k++){
        begin(&rec,mode,300u+k,1,7u);
        for(unsigned n=0;n<200u+90u*k&&s.phase!=IT_PH_END;n++){it_tick(&s,&g);s.nnote=0;}
        assert(it_save(&s,&g,buf,sizeof(buf))==IT_SAVE_SIZE&&it_load(&t,&h,buf,sizeof(buf)));
        assert(!memcmp(&g,&h,sizeof(g)));
        for(unsigned n=0;n<400u;n++){it_tick(&s,&g);s.nnote=0;it_tick(&t,&h);t.nnote=0;}
        for(size_t o=0;o<sizeof(s);o++)if(((uint8_t*)&s)[o]!=((uint8_t*)&t)[o]){fprintf(stderr,"save differs at %zu (body %zu mind %zu line %zu note %zu stats %zu u %zu) mode %u game %u\n",o,offsetof(ItGame,body),offsetof(ItGame,mind),offsetof(ItGame,line),offsetof(ItGame,note),offsetof(ItGame,stats),offsetof(ItGame,u),mode,k);abort();}
        buf[777]^=1u;assert(!it_load(&t,&h,buf,sizeof(buf)));
        assert(!it_load(&t,&h,buf,sizeof(buf)-1u));
    }
}
static void test_record(void){
    static ItRecord a,b;static char text[4096];it_record_init(&a);
    a.cfg[1].people=9;a.cfg[2].twist=0;a.regard[3]=-40;a.met[3]=2;a.next=7;
    begin(&a,IT_MYSTERY,5,1,7u);play();s.end.won=1;s.end.gp=150;s.end.regard[1]=20;
    const unsigned owed=a.owed;assert(it_settle(&a,&s)==150u&&a.owed==owed+150u);
    assert(it_settle(&a,&s)==0u&&a.owed==owed+150u&&a.played[IT_MYSTERY]==1u);           /* once */
    assert(it_record_write(&a,text,sizeof(text))&&it_record_read(&b,text)&&!memcmp(&a,&b,sizeof(a)));
    assert(!it_record_read(&b,"som-intrigue 1\nsum x"));assert(!it_record_read(&b,"other"));
}
/* Everything the box is asked to show fits it: every note of whole games,
 * every menu for whom and what the player can stand before. A player who
 * presses this and that never breaks a game. */
static unsigned long notes,menus;static size_t longest;static unsigned tight;
static void box_note(const char *t){
    static MpInvite v;notes++;if(strlen(t)>longest)longest=strlen(t);
    if(strlen(t)>96u||!mp_note_build(&v,t,0u)){fprintf(stderr,"NOTE too long (%zu): %s\n",strlen(t),t);tight++;}
}
static void hands(unsigned mode){
    ItRecord rec;it_record_init(&rec);MpRng dice={mode+5u};
    for(unsigned k=0;k<60u;k++){
        rec.cfg[mode].level=(uint8_t)(1u+k%3u);rec.cfg[mode].people=(uint8_t)(5u+k%5u);ground(&g,wants(mode),k*77u+mode);
        assert(it_begin(&s,&g,&rec,mode,"Boy",1,0,k*131u+mode));
        for(uint32_t n=0;s.phase!=IT_PH_END;n++){
            assert(n<30000u);
            while(s.nnote){box_note(s.note[0]);memmove(s.note,s.note+1,sizeof(s.note[0])*(IT_NOTES-1u));s.nnote--;}
            it_tick(&s,&g);
            if(s.phase==IT_PH_END||s.phase==IT_PH_BRIEF)continue;
            if(n%7u==0u&&s.body[0].act!=IT_ACT_USE&&!s.body[0].out){       /* somewhere else */
                const unsigned p=mp_rng_below(&dice,g.p.n);s.body[0].x=g.p.spot[p].x;s.body[0].y=g.p.spot[p].y;}
            if(n%5u||(s.body[0].act==IT_ACT_USE&&s.body[0].left))continue;
            s.talk.page=0;s.talk.seat=s.talk.spot=IT_NOWHERE;
            if(mp_rng_below(&dice,2)||s.phase==IT_PH_MEET){do s.talk.seat=(uint8_t)(1u+mp_rng_below(&dice,s.n-1u));while(s.body[s.talk.seat].out&&mp_rng_below(&dice,20));if(s.body[s.talk.seat].out){s.talk.seat=IT_NOWHERE;continue;}}
            else s.talk.spot=(uint8_t)it_spot_at(&g,IT_CELL(s.body[0].x,s.body[0].y));
            if(s.talk.seat==IT_NOWHERE&&s.talk.spot==IT_NOWHERE)continue;
            for(unsigned page=0;page<4u&&(s.talk.seat!=IT_NOWHERE||s.talk.spot!=IT_NOWHERE);page++){
                ItMenu m;memset(&m,0,sizeof(m));if(!it_rules(mode)->menu(&s,&g,&m))break;
                const char *l[4]={m.label[0],m.label[1],m.label[2],m.label[3]};static MpMenuScript v;menus++;unsigned width=1;
                for(unsigned i=0;i<m.n;i++)width+=(unsigned)strlen(l[i])+2u;
                if(!mp_menu_build(&v,m.text,l,m.n)||width>32u){fprintf(stderr,"MENU too long (%u wide): %s |%s|%s|%s|%s\n",width,m.text,l[0],l[1],l[2],l[3]);tight++;}
                const unsigned c=mp_rng_below(&dice,m.n);it_rules(mode)->choose(&s,&g,m.act[c],m.arg[c]);}
            {char line[120];it_rules(mode)->status(&s,&g,line,sizeof(line));if(strlen(line)>42u){fprintf(stderr,"STATUS too long (%zu): %s\n",strlen(line),line);tight++;}}
        }
        while(s.nnote){box_note(s.note[0]);memmove(s.note,s.note+1,sizeof(s.note[0])*(IT_NOTES-1u));s.nnote--;}
    }
    printf("%s in unsure hands: 60 games to their end; %lu notes, longest %zu, %lu menus\n",it_mode_name[mode],notes,longest,menus);
}
/* ---- tournaments ---- */
typedef struct {double n,x,y,xx,yy,xy;} Corr;
static void corr(Corr *c,double x,double y){c->n++;c->x+=x;c->y+=y;c->xx+=x*x;c->yy+=y*y;c->xy+=x*y;}
static double corr_r(const Corr *c){const double a=c->n*c->xx-c->x*c->x,b=c->n*c->yy-c->y*c->y;return a>0&&b>0?(c->n*c->xy-c->x*c->y)/sqrt(a*b):0;}
int main(int argc,char **argv){
    const unsigned games=argc>1?(unsigned)atoi(argv[1]):150u,only=argc>2?(unsigned)atoi(argv[2]):IT_MODES,part=argc>3?(unsigned)atoi(argv[3]):99u;
    if(part==99u||part==5u){test_cases();test_record();}
    if(part==5u)return 0;
    if(part==99u||!part)printf("%-18s %-5s %5s %6s %6s %6s %6s %6s %6s %6s %6s %6s %5s  endings\n","mode","level","win%","min","talks","uses","said","again%","lies","caught","goals","meets","us/tk");
    for(unsigned m=0;m<IT_MODES;m++){
        if(only<IT_MODES&&only!=m)continue;
        if(part==99u||part==3u)test_leaks(m);
        if(part==99u||part==4u){test_save(m);hands(m);}
        for(int level=0;level<3;level++){if(part!=99u&&part!=(unsigned)level)continue;
            unsigned won=0,end[16]={0},right=0,wrong=0;double ticks=0,talk=0,use=0,said=0,again=0,lies=0,caught=0,goals=0,meets=0,us=0;ItRecord rec;it_record_init(&rec);
            uint64_t kinds=0;uint32_t acts=0;double seats=0,fair=0,pacts=0,shared=0,thefts=0;Corr talker={0},rogue={0},liar={0};unsigned wins[IT_SEATS]={0};
            for(unsigned k=0;k<games;k++){
                begin(&rec,m,5000u+k,level,it_rules(m)->min+k%(it_rules(m)->max-it_rules(m)->min+1u));
                const double a=now_us();play();us+=now_us()-a;
                for(unsigned i=0;i<s.n;i++)for(unsigned f=0;f<s.mind[i].m.nfact;f++)if(s.mind[i].m.fact[f].kind==MP_F_LIE){const MpMind *o=&s.mind[s.mind[i].m.fact[f].subject].m;if(o->lied||o->faction==MP_FAC_HOSTILE||(m==IT_COURT&&s.u.ct.own[s.mind[i].m.fact[f].subject].broke))right++;else wrong++;}
                assert(s.end.over&&s.end.gp<1000u);
                for(unsigned i=0;i<s.n;i++){
                    const MpTraits *t=&s.seat[i].traits;const double live=1.0;(void)live;wins[i]+=s.end.winners>>i&1u;fair+=s.end.winners>>i&1u;seats++;
                    corr(&talker,mp_tr(t,MP_T_CONFIDENCE),s.stats.by_talk[i]*600.0/(s.tick+1u));
                    if(m!=IT_GUILD||s.u.gd.role[i]==GD_SABOTEUR)corr(&rogue,mp_tr(t,MP_T_AGGRESSION)+mp_tr(t,MP_T_RISK)-mp_tr(t,MP_T_HONESTY),s.stats.by_bad[i]);
                    corr(&liar,mp_tr(t,MP_T_DECEPTION)-mp_tr(t,MP_T_HONESTY),m==IT_COURT?s.u.ct.own[i].broke:s.stats.by_lie[i]);}
                if(m==IT_HUNT){pacts+=s.u.th.pacts;shared+=s.u.th.shared;thefts+=s.u.th.thefts;}
                won+=s.end.won;end[it_ending(&s)&15u]++;ticks+=s.tick;talk+=s.stats.talk;use+=s.stats.use;said+=s.stats.said;again+=s.stats.again;
                lies+=s.stats.lies;caught+=s.stats.caught;goals+=s.stats.goals;meets+=s.stats.meetings;kinds|=s.stats.kinds;
                for(unsigned x=0;x<IT_ACTS;x++)if(s.stats.act[x])acts|=1u<<x;
            }
            printf("%-18s %-5d %5.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %6.1f %5.1f ",it_mode_name[m],level,100.0*won/games,ticks/games*IT_TICK/3600.0,talk/games,use/games,said/games,
                   said>0?100.0*again/said:0,lies/games,caught/games,goals/games,meets/games,us/ticks);
            for(unsigned e=0;e<16u;e++)if(end[e])printf(" %s:%u",it_ending_name(m,e),end[e]);
            if(m==IT_HUNT)printf(" pacts %.1f, shared chests %.1f, thefts %.1f a game",pacts/games,shared/games,thefts/games);
            printf("\n    lies noticed: %u of liars, %u of honest; statement types %d; wins of all seats %.1f%%; traits: talk/confidence %+.2f, foul/bold %+.2f, lies/deceit %+.2f\n",right,wrong,__builtin_popcountll(kinds),100.0*fair/seats,corr_r(&talker),corr_r(&rogue),corr_r(&liar));
            if(games>=60u)assert(corr_r(&talker)>0.03);
            assert(kinds&&acts);
        }
    }
    if(part==99u||part==3u)printf("som-intrigue-test: ok, %lu decisions compared with everything hidden replaced\n",leak_checks);
    assert(!tight);
    return 0;
}
