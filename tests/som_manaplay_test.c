/* ManaPlay (MP-A + MP-B) checks: complete Town of Shadows sessions, the
 * individual-knowledge boundary, contradictions, a lying human seat,
 * determinism, save/resume and AI-only tournaments. */
#include "../src/som_manaplay_shadows.h"
#include "../src/som_manaplay_text.h"
#include "../src/som_manaplay_ui.h"
#include "../src/som_manaplay_world.h"
#include "../src/som_manaplay_invite.h"
#include <assert.h>
#include <stdlib.h>
#include <time.h>

static const char *const names[]={"Boy","Girl","Sprite","Hale","Mira","Tobin","Elsa","Rook","Faye","Corin",
    "Lio","Wren","Dalla","Pim","Osric","Nell","Bram","Ysolde","Kett","Juno"};

static void make_seats(MpSeat *seats,unsigned n,uint64_t seed,int centre){
    MpRng r={seed*7919u+11u};
    for(unsigned i=0;i<n;i++){
        memset(&seats[i],0,sizeof(seats[i]));
        snprintf(seats[i].name,MP_NAME,"%s",names[i%20u]);
        seats[i].kind=i<3u?MP_SEAT_COMPANION:MP_SEAT_VILLAGER;seats[i].pad=(uint8_t)(i<3u?i+1u:0u);
        mp_traits_roll(&seats[i].traits,&r,centre<0?50u:(unsigned)centre,centre<0?40u:10u);
    }
}
static int play(MpShSession *s,unsigned max){return mp_sh_run(s,max);}

static void transcript(const MpShSession *s,unsigned days){
    char line[192];
    unsigned st=0;
    for(unsigned e=0;e<s->pub.nev;e++){
        const MpEvent *ev=&s->pub.ev[e];
        if(ev->day>days)break;
        if(ev->kind==MP_E_DAY){
            printf("  -- day %u --\n",ev->a);
        }
        if(ev->kind==MP_E_DEATH)printf("  * %s died (%s), shown as %s\n",s->seat[ev->a].name,
            ev->c==MP_CAUSE_LYNCH?"voted out":ev->c==MP_CAUSE_EXECUTED?"executed":"in the night",
            mp_sh_roles[ev->b-1u].name);
        if(ev->kind==MP_E_DAY||ev->kind==MP_E_TRIAL){
            while(st<s->pub.nst&&s->pub.st[st].day<=ev->day){
                const MpStmt *x=&s->pub.st[st];
                if(x->day==ev->day&&(ev->kind==MP_E_DAY?x->phase==MP_PH_DISCUSS:1)){
                    mp_text_stmt(line,sizeof(line),&s->pub,s->seat,&mp_sh_ruleset,x);
                    printf("    %-7s%s %s\n",s->seat[x->speaker].name,s->truth.stmt_lie[st]?"*":":",line);
                }
                st++;
            }
        }
        if(ev->kind==MP_E_TRIAL)printf("  > %s on trial\n",s->seat[ev->a].name);
        if(ev->kind==MP_E_VERDICT)printf("  > verdict on %s: %u guilty, %u innocent -> %s\n",s->seat[ev->a].name,
                                         ev->b,ev->c,ev->d?"guilty":"spared");
        if(ev->kind==MP_E_MAYOR)printf("  ! %s reveals as the Mayor\n",s->seat[ev->a].name);
    }
}

/* Every decision function reads an MpView only. Change everybody else's
 * true role in a copy: no decision may change. */
static void leak_check(const MpShSession *s){
    static MpShSession a,b;
    a=*s;b=*s;
    MpRng r={99};
    for(unsigned i=0;i<b.n;i++)b.truth.role[i]=(uint8_t)mp_rng_below(&r,SH_ROLES);
    for(unsigned i=0;i<s->n;i++){
        if(!s->pub.alive[i])continue;
        b.truth.role[i]=a.truth.role[i];   /* own role may stay: it is own knowledge */
        MpView va=mp_sh_view(&a,i),vb=mp_sh_view(&b,i);
        MpStmt sa,sb;
        const int ka=mp_sh_ai_speak(&va,&sa,MP_PH_DISCUSS),kb=mp_sh_ai_speak(&vb,&sb,MP_PH_DISCUSS);
        assert(ka==kb&&!memcmp(&sa,&sb,sizeof(sa)));
        assert(mp_sh_ai_nominate(&va)==mp_sh_ai_nominate(&vb));
        for(unsigned d=0;d<s->n;d++)assert(mp_sh_ai_verdict(&va,d)==mp_sh_ai_verdict(&vb,d));
        uint8_t x1,y1,x2,y2;mp_sh_ai_night(&va,&x1,&y1);mp_sh_ai_night(&vb,&x2,&y2);
        assert(x1==x2&&y1==y2);
        assert(mp_sh_ai_team_target(&va)==mp_sh_ai_team_target(&vb));
        for(unsigned j=0;j<s->n;j++)if(j!=i)b.truth.role[j]=(uint8_t)mp_rng_below(&r,SH_ROLES);
    }
}

static void test_full_game_and_transcript(void){
    static MpSeat seats[MP_MAX];static MpShSession s;
    make_seats(seats,12,4,-1);
    mp_sh_setup(&s,seats,12,MP_POOL_STANDARD,MP_DIFF_STANDARD,20261212u,NULL);
    printf("Town of Shadows, 12 players, seed 20261212. Roles (hidden from play):\n ");
    for(unsigned i=0;i<12;i++)printf(" %s=%s",seats[i].name,mp_sh_roles[s.truth.role[i]].name);
    printf("\n");
    int r=MP_STEP_OK;unsigned steps=0,leaks=0;
    while(r==MP_STEP_OK&&steps<4000){
        r=mp_sh_step(&s);steps++;
        if(s.pub.phase==MP_PH_NOMINATE||s.pub.phase==MP_PH_NIGHT){leak_check(&s);leaks++;}
    }
    assert(r==MP_STEP_END&&s.done);
    transcript(&s,3);
    printf("  ... game over on day %u: %s. Winners:",s.pub.day,
           s.winner==MP_FAC_TOWN?"the town":s.winner==MP_FAC_HOSTILE?"the shadows":s.winner==MP_FAC_NEUTRAL?"the Lone Hunter":"a draw");
    for(unsigned i=0;i<12;i++)if(s.winners>>i&1u)printf(" %s",seats[i].name);
    printf(" (%u leak checks passed)\n",leaks);
    /* the post-game truth: every lie is in the truth log only */
    unsigned lies=0;for(unsigned i=0;i<s.pub.nst;i++)lies+=s.truth.stmt_lie[i];
    printf("  %u statements, %u of them false\n",s.pub.nst,lies);
}

static void test_determinism_and_resume(void){
    static MpSeat seats[MP_MAX];static MpShSession a,b,c;static uint8_t buf[sizeof(MpShSession)+16];
    make_seats(seats,10,8,-1);
    mp_sh_setup(&a,seats,10,MP_POOL_STANDARD,MP_DIFF_ADVANCED,777u,NULL);
    mp_sh_setup(&b,seats,10,MP_POOL_STANDARD,MP_DIFF_ADVANCED,777u,NULL);
    assert(!memcmp(&a,&b,sizeof(a)));
    while(!a.done&&a.pub.day<2)mp_sh_step(&a);
    const size_t len=mp_sh_save(&a,buf,sizeof(buf));
    assert(len);
    assert(mp_sh_load(&c,buf,len));
    uint8_t roles_before[MP_MAX];memcpy(roles_before,c.truth.role,MP_MAX);
    buf[100]^=1;assert(!mp_sh_load(&b,buf,len));buf[100]^=1;   /* corrupted: refused */
    play(&a,5000);play(&c,5000);
    assert(!memcmp(roles_before,a.truth.role,MP_MAX));          /* resume never rerolls */
    assert(!memcmp(&a,&c,sizeof(a)));
    mp_sh_setup(&b,seats,10,MP_POOL_STANDARD,MP_DIFF_ADVANCED,777u,NULL);play(&b,5000);
    assert(!memcmp(&a,&b,sizeof(a)));
    printf("PASS determinism + save/resume (%zu bytes per session)\n",sizeof(MpShSession));
}

/* B saw X at the victim's house; X says it stayed home. A third mind
 * notices and blames the less credible side; the watcher itself blames X. */
static void test_contradiction(void){
    static MpSeat seats[MP_MAX];static MpShSession s;
    make_seats(seats,7,3,70);
    const uint8_t roles[7]={SH_WATCHMAN,SH_ASSASSIN,SH_VILLAGER,SH_VILLAGER,SH_INVESTIGATOR,SH_MASTERMIND,SH_SHAMAN};
    mp_sh_setup(&s,seats,7,MP_POOL_CUSTOM,MP_DIFF_MASTER,5u,roles);
    /* undo the shuffle: put the roles where we want them */
    memset(s.pub.role_count,0,sizeof(s.pub.role_count));
    for(unsigned i=0;i<7;i++){s.truth.role[i]=roles[i];s.pub.role_count[roles[i]]++;}
    const uint32_t team=(1u<<1)|(1u<<5);
    for(unsigned i=0;i<7;i++)mp_mind_init(&s.mind[i],&s.pub,&mp_sh_ruleset,(uint8_t)i,roles[i],
                                          mp_sh_roles[roles[i]].faction==MP_FAC_HOSTILE?team:0u,5u);
    /* night 1: the assassin (1) visits 3, who dies; the watchman (0) watched 3 */
    s.pub.day=1;s.pub.alive[3]=0;s.pub.revealed[3]=SH_VILLAGER+1u;
    mp_pub_event(&s.pub,MP_E_DEATH,3,SH_VILLAGER+1u,MP_CAUSE_NIGHT,0);
    s.pub.ev[s.pub.nev-1].day=1;
    mp_mind_fact(&s.mind[0],MP_F_WATCH,1,3,0,1u<<1);
    mp_mind_fact(&s.mind[1],MP_F_VISITED,1,3,1,0);
    MpStmt w=mp_stmt(0,MP_S_WATCH);w.subject=3;w.subject2=1;w.night=1;w.confidence=80;mp_sh_say(&s,&w);
    MpStmt al=mp_stmt(1,MP_S_ALIBI);al.subject2=MP_NONE;al.night=1;mp_sh_say(&s,&al);
    assert(!s.truth.stmt_lie[0]&&s.truth.stmt_lie[1]);
    MpView v2=mp_sh_view(&s,2),v0=mp_sh_view(&s,0);
    const float before=s.mind[2].evil[1];
    mp_mind_catch_up(&s.mind[2],&v2);mp_mind_catch_up(&s.mind[0],&v0);
    printf("  villager's belief that Girl is a threat: %.0f%% -> %.0f%%; contradictions noticed: %u\n",
           100*mp_prob(before),100*mp_prob(s.mind[2].evil[1]),s.mind[2].ncontra);
    assert(s.mind[2].evil[1]>before+1.0f);
    assert(s.mind[2].ncontra>=1u);
    assert(mp_prob(s.mind[0].evil[1])>0.85f);
    /* the watcher challenges on its turn */
    MpStmt out;MpView vw=mp_sh_view(&s,0);
    assert(mp_sh_ai_speak(&vw,&out,MP_PH_DISCUSS));
    char line[160];
    if(out.type==MP_S_CONTRADICT){mp_sh_say(&s,&out);mp_text_stmt(line,sizeof(line),&s.pub,s.seat,&mp_sh_ruleset,&out);
        printf("  %s: %s\n",s.seat[0].name,line);}
    assert(out.type==MP_S_CONTRADICT||out.type==MP_S_ACCUSE);
    assert(out.subject==1);
    /* the challenged assassin answers by personality */
    MpView va=mp_sh_view(&s,1);mp_mind_catch_up(&s.mind[1],&va);
    MpStmt ans;assert(mp_sh_ai_speak(&va,&ans,MP_PH_DISCUSS));
    mp_text_stmt(line,sizeof(line),&s.pub,s.seat,&mp_sh_ruleset,&ans);
    printf("  %s: %s\n",s.seat[1].name,line);
    printf("PASS contradiction detection\n");
}

/* A human seat that lies: claims Investigator and reports a fake result. */
static void test_human_liar(void){
    static MpSeat seats[MP_MAX];static MpShSession s;
    make_seats(seats,8,21,-1);seats[0].human=1;
    mp_sh_setup(&s,seats,8,MP_POOL_STANDARD,MP_DIFF_STANDARD,42u,NULL);
    MpRng r={5};unsigned asks=0,lies=0;int claimed=0;
    for(unsigned guard=0;guard<20000;guard++){
        const int res=mp_sh_step(&s);
        if(res==MP_STEP_END)break;
        if(res!=MP_STEP_WAIT)continue;
        assert(s.wait_seat==0);asks++;
        uint8_t pick=(uint8_t)mp_rng_below(&r,s.n);
        switch(s.wait_kind){
        case MP_ASK_SPEAK:case MP_ASK_DEFENCE:{
            MpStmt st=mp_stmt(0,MP_S_SILENT);
            if(!claimed&&s.truth.role[0]!=SH_INVESTIGATOR){st.type=MP_S_CLAIM_ROLE;st.role=SH_INVESTIGATOR;claimed=1;}
            else if(claimed==1){st.type=MP_S_INVEST;st.subject=pick;st.value=SH_G_BLADE;st.night=s.pub.day;claimed=2;}
            else if(mp_rng_below(&r,3)==0){st.type=MP_S_ACCUSE;st.subject=pick;}
            mp_sh_input_stmt(&s,0,&st);break;}
        case MP_ASK_VERDICT:mp_sh_input(&s,0,(uint8_t)mp_rng_below(&r,3));break;
        default:mp_sh_input(&s,0,pick);break;
        }
    }
    assert(s.done);
    for(unsigned i=0;i<s.pub.nst;i++)if(s.pub.st[i].speaker==0)lies+=s.truth.stmt_lie[i];
    printf("PASS human seat (%s): %u prompts answered, %u of its statements false, game ended day %u\n",
           mp_sh_roles[s.truth.role[0]].name,asks,lies,s.pub.day);
}

static void batch(const char *label,unsigned n,unsigned games,unsigned pool,unsigned diff,int centre,MpShStats *out){
    static MpSeat seats[MP_MAX];static MpShSession s;
    MpShStats st;memset(&st,0,sizeof(st));
    unsigned trick=0,surv=0,unresolved=0;
    const clock_t t0=clock();
    for(unsigned g=0;g<games;g++){
        make_seats(seats,n,g*31u+n,centre);
        mp_sh_setup(&s,seats,n,pool,diff,0xC0FFEEu+g*7919u+n,NULL);
        if(play(&s,20000)!=MP_STEP_END){unresolved++;continue;}
        mp_sh_tally(&s,&st);
        for(unsigned i=0;i<n;i++)if(s.winners>>i&1u){trick+=s.truth.role[i]==SH_TRICKSTER;surv+=s.truth.role[i]==SH_SURVIVOR;}
    }
    const double ms=1000.0*(double)(clock()-t0)/CLOCKS_PER_SEC/games;
    printf("  %-28s n=%2u: town %4.1f%%  shadows %4.1f%%  hunter %4.1f%%  draw %4.1f%% | days %.1f | lynch acc %4.1f%% (%u) |"
           " invest acc %4.1f%% | lies/game %.1f | trickster %u survivor %u | %.2f ms/game\n",
           label,n,100.0*st.wins[0]/st.games,100.0*st.wins[1]/st.games,100.0*st.wins[2]/st.games,100.0*st.wins[3]/st.games,
           (double)st.days/st.games,st.lynches?100.0*st.lynch_hits/st.lynches:0.0,st.lynches,
           st.invest?100.0*st.invest_hits/st.invest:0.0,(double)st.lies/st.games,trick,surv,ms);
    assert(!unresolved);
    if(out)*out=st;
}


/* The JOURNAL page over a town game: empty before, only what the player knows
 * while it runs (deaths once announced), the truth after (Y). */
static unsigned page(MpJournal *j,const MpWorld *w,const char *title,int print){
    char lines[MP_UI_LINES][MP_UI_COLS+1u];uint8_t ink[MP_UI_LINES];
    const unsigned n=mp_journal_lines(j,w,lines,ink);
    assert(n==MP_UI_LINES);
    if(print)printf("  +-- %s --------------------------\n",title);
    for(unsigned i=0;i<n;i++){
        assert(strlen(lines[i])<=MP_UI_COLS);
        if(print)printf("  |%-32s|\n",lines[i]);
        for(unsigned s=1;s<w->s.n&&!w->over&&w->active;s++)   /* no death before the game told it */
            if(!w->gone[s]&&!strncmp(lines[i],w->s.seat[s].name,strlen(w->s.seat[s].name))&&strstr(lines[i],"dead"))
                assert(!"journal shows an unannounced death");
    }
    return n;
}
static void test_journal(void){
    static MpWorld w;static MpJournal j;
    const uint16_t Y=1u<<1,DOWN=1u<<5,A=1u<<8;
    memset(&w,0,sizeof(w));
    page(&j,&w,"no game yet",1);
    assert(!mp_journal_press(&j,&w,Y)&&!j.truth&&mp_journal_press(&j,&w,A));
    const uint8_t npc[6]={3,4,5,6,7,8};
    const char *const heroes[3]={"Boy","Girl","Sprite"};
    assert(mpw_begin(&w,257,0,7u,npc,6,heroes,"Neko",4,1,77));
    MpRng r={5};unsigned frames=0,shown=0,scrolls=0;
    while(mpw_tick(&w)&&frames<400000u){
        frames++;
        if(w.nnote){memmove(w.note,w.note+1,sizeof(w.note[0])*(MPW_NOTES-1u));w.nnote--;continue;}
        if(frames%97u==0){
            const unsigned who=1u+mp_rng_below(&r,w.s.n-1u);
            char prompt[96];const char *label[MPW_OPTS];uint8_t act[MPW_OPTS];
            const unsigned n=mpw_menu(&w,who,prompt,sizeof(prompt),label,act);
            if(n)mpw_choose(&w,who,act[mp_rng_below(&r,n)]);
        }
        if(frames%211u==0){
            assert(!mp_journal_press(&j,&w,Y));
            if(!w.over)assert(!j.truth);                 /* no truth while it runs */
            else if(j.truth)mp_journal_press(&j,&w,Y);
            if(frames%633u==0){mp_journal_press(&j,&w,DOWN);scrolls++;}
            page(&j,&w,"journal",shown==6u||shown==40u);shown++;
        }
    }
    assert(!w.active&&w.s.done);
    page(&j,&w,"last game",1);
    assert(!mp_journal_press(&j,&w,Y)&&j.truth);
    char lines[MP_UI_LINES][MP_UI_COLS+1u];uint8_t ink[MP_UI_LINES];
    mp_journal_lines(&j,&w,lines,ink);assert(strstr(lines[0],"TRUTH"));
    page(&j,&w,"the truth",1);
    mp_journal_press(&j,&w,Y);assert(!j.truth);
    printf("PASS journal: %u looks during a %u-frame game (%u scrolls), truth after\n",shown,frames,scrolls);
}

/* The meeting: the talk menu offers the vote, and the vote ends the speeches. */
static void test_vote(void){
    static MpWorld w;const uint8_t npc[5]={3,4,5,6,7};const char *const heroes[3]={"Boy","Girl","Sprite"};
    unsigned voted=0;
    for(unsigned seed=1;seed<40u;seed++){
        assert(mpw_begin(&w,257,0,1u,npc,5,heroes,"Neko",5,1,seed));
        for(unsigned f=0;f<60000u&&mpw_tick(&w);f++){
            if(w.nnote){memmove(w.note,w.note+1,sizeof(w.note[0])*(MPW_NOTES-1u));w.nnote--;continue;}
            if(w.look_left)mpw_choose(&w,1u,MPW_A_READY);
            if(w.s.pub.phase!=MP_PH_DISCUSS||w.look_left||!w.s.pub.alive[0]||w.look_day!=w.s.pub.day)continue;
            unsigned who=1;while(who<w.s.n&&!w.s.pub.alive[who])who++;
            char prompt[96];const char *label[MPW_OPTS];uint8_t act[MPW_OPTS];
            const unsigned n=mpw_menu(&w,who,prompt,sizeof(prompt),label,act);
            assert(n==4u&&act[3]==MPW_A_VOTE&&!strcmp(label[3],"Vote"));
            const unsigned said=w.s.pub.nst;
            mpw_choose(&w,who,MPW_A_VOTE);
            unsigned k=0;while(w.s.pub.phase==MP_PH_DISCUSS&&k++<3000u)mpw_tick(&w);
            assert(w.s.pub.phase!=MP_PH_DISCUSS&&w.s.pub.nst==said);voted++;break;
        }
    }
    assert(voted>20u);printf("PASS vote: %u meetings ended by the player\n",voted);
}
/* In the town: 5 villagers in object slots 3-7 plus the three heroes; the
 * player walks up to people (random seat, random option) as the game asks. */
static void test_world(void){
    static MpWorld w;
    const uint8_t npc[5]={3,4,5,6,7};
    const char *const heroes[3]={"Boy","Girl","Sprite"};
    assert(!mpw_begin(&w,257,0,1u,npc,1,heroes,"",0,1,7));          /* 2 people: too few */
    assert(mpw_begin(&w,257,0,7u,npc,5,heroes,"Neko",5,1,20261212));
    assert(w.s.n==8&&w.seat_obj[0]==(MPW_HERO|0)&&w.seat_obj[3]==3&&!strcmp(w.s.seat[5].name,"Neko"));
    assert(mpw_seat_of_obj(&w,7)==7&&mpw_seat_of_obj(&w,9)==MP_NONE);
    MpRng r={11};unsigned notes=0,bubbles=0,talks=0,choices=0,frames=0,deaths=0,nights=0;int was_night=0;
    while(mpw_tick(&w)&&frames<400000u){
        frames++;
        if(w.nnote){notes++;memmove(w.note,w.note+1,sizeof(w.note[0])*(MPW_NOTES-1u));w.nnote--;continue;}
        if(w.say_seat!=MP_NONE&&w.say_until==w.now+90u+strlen(w.say)*3u)bubbles++;
        if(w.night&&!was_night)nights++;
        was_night=w.night;
        char st[64];mpw_status(&w,st,sizeof(st));assert(strlen(st)<40);
        if(frames%97u==0){                         /* walk up to someone, press B */
            const unsigned who=1u+mp_rng_below(&r,w.s.n-1u);
            char prompt[96];const char *label[MPW_OPTS];uint8_t act[MPW_OPTS];
            const unsigned n=mpw_menu(&w,who,prompt,sizeof(prompt),label,act);
            talks++;
            if(n){
                MpMenuScript m;assert(mp_menu_build(&m,prompt,label,n)&&m.n==n&&m.v.len<=MP_INVITE_CAP);
                for(unsigned i=1;i<n;i++)assert(m.stop[i]==m.stop[i-1]+2u);
                mpw_choose(&w,who,act[mp_rng_below(&r,n)]);choices++;
            }
        }
    }
    for(unsigned i=0;i<w.s.n;i++)deaths+=w.gone[i];
    assert(!w.active&&w.s.done);
    printf("PASS town game: %u people, %u bubbles, %u text boxes, %u talks (%u choices), %u nights, %u gone, %u frames (%.0f s)\n",
           w.s.n,bubbles,notes,talks,choices,nights,deaths,frames,frames/60.0);
}

int main(void){
    test_vote();
    test_world();
    test_journal();
    test_full_game_and_transcript();
    test_determinism_and_resume();
    test_contradiction();
    test_human_liar();
    printf("AI-only tournaments (spec 28):\n");
    MpShStats st;
    batch("beginner",8,300,MP_POOL_BEGINNER,MP_DIFF_BEGINNER,-1,&st);
    batch("standard",10,300,MP_POOL_STANDARD,MP_DIFF_STANDARD,-1,&st);
    batch("standard",12,300,MP_POOL_STANDARD,MP_DIFF_STANDARD,-1,&st);
    assert(st.wins[0]>st.games/10u&&st.wins[1]>st.games/10u);   /* neither side trivially wins */
    assert(st.wins[3]*5u<st.games);                              /* stalemates stay rare */
    batch("advanced",15,200,MP_POOL_ADVANCED,MP_DIFF_ADVANCED,-1,&st);
    batch("master random roles",20,100,MP_POOL_RANDOM,MP_DIFF_MASTER,-1,&st);
    printf("Personality changes decisions (12 players, same seeds):\n");
    MpShStats lo,hi;
    batch("everyone cautious (30)",12,200,MP_POOL_STANDARD,MP_DIFF_STANDARD,30,&lo);
    batch("everyone bold (70)",12,200,MP_POOL_STANDARD,MP_DIFF_STANDARD,70,&hi);
    assert(lo.lynches!=hi.lynches||lo.days!=hi.days);
    printf("PASS ManaPlay Town of Shadows\n");
    return 0;
}
