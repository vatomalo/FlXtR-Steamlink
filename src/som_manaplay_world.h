#ifndef FLXTR_SOM_MANAPLAY_WORLD_H
#define FLXTR_SOM_MANAPLAY_WORLD_H
/* Town of Shadows played in the town itself (player, 2026-12-12: "the games
 * should always be in towns using the environment and the villagers"). The
 * players are the people standing on the map: the party and every villager
 * present. Pure logic, no WRAM: the proxy feeds the seats in, draws what this
 * says (bubbles over the speaker, name tags, night), runs the talk menus in
 * the game's own text box and hides who died.
 *
 *   day      the villagers' statements appear over their heads one at a time;
 *            walk up to someone and press B: Accuse / Defend / Ask / Claim
 *   trial    the accused stands trial; talk to anyone: Guilty / Innocent
 *   night    the town goes dark; walk to someone and press B for your
 *            role's action (Investigate, Protect, ...), or just wait
 *   deaths   the dead leave the map (back when the party leaves the area)
 *   end      everyone's true role over their head, the winners in the box
 *
 * Every decision of the villagers comes from som_manaplay_shadows.h, which
 * sees only what each of them may know. */
#include "som_manaplay_shadows.h"
#include "som_manaplay_text.h"

#define MPW_HERO 0x80u                /* seat_obj flag: a hero slot (0-2), not an NPC */
#define MPW_FPS 60u
#define MPW_LOOK_TIME (120u*MPW_FPS)  /* each morning: ask around, before the town talks */
#define MPW_SPEAK_WAIT (20u*MPW_FPS)  /* the player's turn in the talk, then silence */
#define MPW_VOTE_WAIT (40u*MPW_FPS)
#define MPW_NIGHT_WAIT (75u*MPW_FPS)
#define MPW_REST_TIME (45u*MPW_FPS)   /* a night without a night power: watch, or sleep */
#define MPW_NOTES 6u
#define MPW_OPTS 4u
enum {MPW_A_NONE,MPW_A_ACCUSE,MPW_A_DEFEND,MPW_A_ASK,MPW_A_CLAIM,MPW_A_NIGHT,MPW_A_TEAM,MPW_A_JAIL,
      MPW_A_NOMINATE,MPW_A_GUILTY,MPW_A_INNOCENT,MPW_A_EXECUTE,MPW_A_SPARE,
      MPW_A_WHERE,MPW_A_DOUBT,MPW_A_WORK,MPW_A_READY,MPW_A_VOTE};

typedef struct {
    MpShSession s;
    uint8_t active,over,night,host;
    uint16_t map;
    uint8_t seat_obj[MP_MAX];         /* object slot of each seat (| MPW_HERO for heroes) */
    uint8_t gone[MP_MAX];             /* 1: the proxy should hide this seat (dead) */
    uint16_t shown_st,shown_ev;
    uint8_t say_seat;char say[160];uint32_t say_until;
    char note[MPW_NOTES][96];uint8_t nnote,notes_shown;
    uint32_t now,wait_since,reveal_until;
    uint8_t asked;                    /* the wait_kind the clock runs for */
    MpStmt pending;uint8_t has_pending;
    uint8_t by_house;                 /* the seat whose house the player stands by (the proxy says) */
    uint32_t look_left,rest_left;     /* frames left to ask around / of a night at rest */
    uint8_t look_day,rest_night;      /* the day and night these were given for */
    uint8_t asked_of[MP_MAX];         /* questions answered today: bit 0 where, 1 doubt, 2 work */
    uint8_t acted,seen_night;         /* used their role tonight; last night looked at */
    const char *lesson[3];            /* said at: the first evening (two), the first morning */
    uint16_t pace;                    /* percent of the waits and bubbles; 0 = 100 */
} MpWorld;
static inline uint32_t mpw_wait(const MpWorld *w,uint32_t frames){return w->pace?frames*w->pace/100u:frames;}

/* Numbers as words (the game's text box has no digits). */
static inline const char *mpw_num(unsigned n){
    static const char *const w[]={"no","one","two","three","four","five","six","seven","eight","nine","ten",
        "eleven","twelve","thirteen","fourteen","fifteen","sixteen","seventeen","eighteen","nineteen","twenty"};
    return n<=20u?w[n]:"many";
}
static inline void mpw_note(MpWorld *w,const char *text){
    if(w->nnote>=MPW_NOTES)return;
    /* Long lines are cut to the note width on purpose. */
    char *dst=w->note[w->nnote++];
    size_t n=strlen(text);
    if(n>=sizeof(w->note[0]))n=sizeof(w->note[0])-1u;
    memcpy(dst,text,n);dst[n]='\0';
}
/* Who stands in an object slot, for the caller to say: name and nature. 0: nobody known. */
static int (*mpw_person)(unsigned slot,const char **name,MpTraits *nature);
static inline int mpw_taken(const MpSeat *seats,unsigned n,const char *name){
    for(unsigned i=0;i<n;i++)if(!strncmp(seats[i].name,name,MP_NAME-1u))return 1;
    return 0;
}
/* Seats: the controlled hero first (the player), the other heroes, then the
 * villagers (their object slots). Needs 5 people (the game's minimum). */
static inline int mpw_begin(MpWorld *w,unsigned map,unsigned player_hero,unsigned heroes,
                            const uint8_t *npc_slot,unsigned npcs,const char *const hero_names[3],
                            const char *host_name,unsigned host_slot,unsigned difficulty,uint64_t seed){
    static const char *const names[]={"Hale","Mira","Tavik","Elsa","Rook","Faye","Corin","Lio","Wren","Dalla",
        "Pim","Osric","Nell","Bram","Ysmay","Kett","Juno"};
    MpSeat seats[MP_MAX];memset(seats,0,sizeof(seats));
    uint8_t obj[MP_MAX];unsigned n=0;
    MpRng r={seed^0xC0FFEEu};
    obj[n]=(uint8_t)(MPW_HERO|player_hero);snprintf(seats[n].name,MP_NAME,"%s",hero_names[player_hero%3u]);
    seats[n].human=1;seats[n].kind=MP_SEAT_COMPANION;n++;
    for(unsigned h=0;h<3u;h++)if(h!=player_hero&&(heroes>>h&1u)){
        obj[n]=(uint8_t)(MPW_HERO|h);snprintf(seats[n].name,MP_NAME,"%s",hero_names[h]);seats[n].kind=MP_SEAT_COMPANION;n++;}
    unsigned order[17];for(unsigned i=0;i<17u;i++)order[i]=i;
    for(unsigned i=16;i>0;i--){unsigned j=mp_rng_below(&r,i+1u),t=order[i];order[i]=order[j];order[j]=t;}
    unsigned named=0;
    for(unsigned i=0;i<npcs&&n<MP_MAX;i++){
        obj[n]=npc_slot[i];
        if(host_name&&host_name[0]&&npc_slot[i]==host_slot)snprintf(seats[n].name,MP_NAME,"%s",host_name);
        else{
            const char *name=NULL;MpTraits t;
            if(!mpw_person||!mpw_person(npc_slot[i],&name,&t)||!name||mpw_taken(seats,n,name))
                do name=names[order[named++%17u]];while(named<17u&&mpw_taken(seats,n,name));
            snprintf(seats[n].name,MP_NAME,"%s",name);
        }
        seats[n].kind=MP_SEAT_VILLAGER;n++;
    }
    if(n<5u)return 0;
    for(unsigned i=0;i<n;i++)mp_traits_roll(&seats[i].traits,&r,50,35);
    if(mpw_person)for(unsigned i=0;i<n;i++)if(!(obj[i]&MPW_HERO)){const char *name=NULL;MpTraits t;if(mpw_person(obj[i],&name,&t))seats[i].traits=t;}
    memset(w,0,sizeof(*w));
    mp_sh_setup(&w->s,seats,n,difficulty>=MP_DIFF_ADVANCED?MP_POOL_ADVANCED:difficulty?MP_POOL_STANDARD:MP_POOL_BEGINNER,difficulty,seed,NULL);
    /* In the town a round is played on foot: no standstill of a quarter hour. */
    w->s.max_days=(uint8_t)(4u+n/2u);
    w->s.guests=1u;                   /* the player is never found dead: only a vote ends their part */
    memcpy(w->seat_obj,obj,n);
    w->active=1;w->pace=100;w->by_house=MP_NONE;w->map=(uint16_t)map;w->say_seat=MP_NONE;
    const MpRoleInfo *me=&mp_sh_roles[w->s.truth.role[0]];
    char line[96];
    mpw_note(w,"The lanterns are lit. Someone here is not who they say.");
    snprintf(line,sizeof(line),"You are the %s. %s",me->name,me->blurb);mpw_note(w,line);
    if(me->faction==MP_FAC_HOSTILE){
        char team[96]="Your fellow shadows:";
        for(unsigned i=1;i<n;i++)if(w->s.mind[0].team>>i&1u){
            strncat(team," ",sizeof(team)-strlen(team)-1u);strncat(team,w->s.seat[i].name,sizeof(team)-strlen(team)-1u);}
        mpw_note(w,team);
    }
    return 1;
}
static inline unsigned mpw_seat_of_obj(const MpWorld *w,unsigned obj){
    for(unsigned i=0;i<w->s.n;i++)if(w->seat_obj[i]==obj)return i;
    return MP_NONE;
}
static inline int mpw_player_turn(const MpWorld *w){
    return !w->s.done&&w->s.wait_seat==0&&w->s.wait_kind!=MP_ASK_NONE&&
           !(w->s.input_set&1u)&&!(w->s.human_stmt_set&1u);
}
static inline int mpw_caught_up(const MpWorld *w){return w->shown_st>=w->s.pub.nst&&w->shown_ev>=w->s.pub.nev;}
/* The next public item: a statement becomes a bubble over its speaker, an
 * event a note (the game's text box) or a change of the world (night, a death). */
static inline void mpw_feed(MpWorld *w){
    const MpPublic *p=&w->s.pub;char text[160];
    while(w->shown_ev<p->nev&&!(w->shown_st<p->nst&&p->st[w->shown_st].evseq<=w->shown_ev)){
        const MpEvent *e=&p->ev[w->shown_ev++];
        const char *who=e->a<p->n?w->s.seat[e->a].name:"";
        switch(e->kind){
        case MP_E_NIGHT:
            w->night=1;
            mpw_note(w,"Evening falls and the doors close. Night begins.");
            for(unsigned i=0;i<2u;i++)if(w->lesson[i]){mpw_note(w,w->lesson[i]);w->lesson[i]=NULL;}
            return;
        case MP_E_DAY:w->night=0;snprintf(text,sizeof(text),"Morning comes. Day %s.",mpw_num(e->a));mpw_note(w,text);
            if(w->lesson[2]){mpw_note(w,w->lesson[2]);w->lesson[2]=NULL;}
            return;
        case MP_E_DEATH:
            snprintf(text,sizeof(text),"%s %s. %s was the %s.",who,
                     e->c==MP_CAUSE_LYNCH?"is led away by the town":e->c==MP_CAUSE_EXECUTED?"was executed in the night":
                     "was found dead",who,e->b?mp_sh_roles[e->b-1u].name:"?");
            mpw_note(w,text);
            if(e->a<p->n)w->gone[e->a]=1;
            return;
        case MP_E_TRIAL:snprintf(text,sizeof(text),"%s is put on trial! Hear the defence, then vote.",who);mpw_note(w,text);return;
        case MP_E_VERDICT:snprintf(text,sizeof(text),"Verdict on %s: %s guilty, %s innocent.",who,mpw_num(e->b),mpw_num(e->c));mpw_note(w,text);return;
        case MP_E_MAYOR:snprintf(text,sizeof(text),"%s shows the Mayor's seal!",who);mpw_note(w,text);return;
        case MP_E_NEUTRAL_WIN:snprintf(text,sizeof(text),"%s laughs all the way: the Trickster wins!",who);mpw_note(w,text);return;
        default:break;
        }
    }
    if(w->shown_st<p->nst){
        const MpStmt *st=&p->st[w->shown_st++];
        if(st->type==MP_S_SILENT)return;
        mp_text_stmt(text,sizeof(text),p,w->s.seat,&mp_sh_ruleset,st);
        w->say_seat=st->speaker;memcpy(w->say,text,sizeof(w->say));w->say[sizeof(w->say)-1]=0;
        const unsigned len=(unsigned)strlen(w->say);
        w->say_until=w->now+mpw_wait(w,110u+len*5u);
    }
}
/* Whoever waits by a house at night may see who comes to it. Someone busy
 * with their own errand sees less. The ninja is never seen. */
static inline void mpw_witness(MpWorld *w){
    MpShSession *s=&w->s;const unsigned night=s->truth.went_night,house=w->by_house;
    if(night==w->seen_night)return;
    w->seen_night=(uint8_t)night;
    const unsigned acted=w->acted;w->acted=0;
    if(mp_mind_find(&s->mind[0],MP_F_ATTACKED,(uint8_t)night))
        mpw_note(w,"Someone came for you in the dark. You got away. Who knew where you were?");
    if(house>=s->n||!s->pub.alive[0]||s->mind[0].role==SH_WATCHMAN)return;
    MpRng r={s->seed^(0x5EE0u+night*131u)};
    for(unsigned i=1;i<s->n;i++){
        if(s->truth.went[i]!=house||mp_rng_unit(&r)>=(acted?0.35f:0.75f))continue;
        char text[96];
        mp_mind_fact(&s->mind[0],MP_F_WITNESS,(uint8_t)night,(uint8_t)house,(uint8_t)i,0);
        snprintf(text,sizeof(text),"By %s's house you saw %s in the dark.",s->seat[house].name,s->seat[i].name);
        mpw_note(w,text);
        return;                                       /* one face is all the dark gives */
    }
}
/* A default for a prompt the player let pass. */
static inline void mpw_timeout(MpWorld *w){
    MpShSession *s=&w->s;
    switch(s->wait_kind){
    case MP_ASK_SPEAK:case MP_ASK_DEFENCE:{MpStmt st=mp_stmt(0,MP_S_SILENT);mp_sh_input_stmt(s,0,&st);break;}
    case MP_ASK_VERDICT:mp_sh_input(s,0,MP_V_ABSTAIN);break;
    case MP_ASK_EXECUTE:case MP_ASK_MAYOR:mp_sh_input(s,0,0);break;
    case MP_ASK_TEAM_TARGET:{MpView v=mp_sh_view(s,0);mp_sh_input(s,0,(uint8_t)mp_sh_ai_team_target(&v));break;}
    default:mp_sh_input(s,0,MP_NONE);break;
    }
}
/* One frame. Returns 1 while the game runs. */
static inline int mpw_tick(MpWorld *w){
    if(!w->active)return 0;
    w->now++;
    if(w->over){
        if(w->now>=w->reveal_until&&!w->nnote){w->active=0;w->night=0;}
        return w->active;
    }
    if(w->nnote)return 1;                              /* the proxy shows the notes first */
    if(w->say_seat!=MP_NONE&&w->now<w->say_until)return 1;
    w->say_seat=MP_NONE;
    if(!mpw_caught_up(w)){mpw_feed(w);return 1;}
    if(w->s.done){
        char text[96];
        snprintf(text,sizeof(text),"%s %s",w->s.winner==MP_FAC_TOWN?"The town is safe.":w->s.winner==MP_FAC_HOSTILE?
                 "The shadows rule the town.":w->s.winner==MP_FAC_NEUTRAL?"The Lone Hunter stands alone.":"Nobody wins.",
                 w->s.winners&1u?"You won!":"You lost.");
        mpw_note(w,text);
        w->over=1;w->night=0;w->reveal_until=w->now+12u*MPW_FPS;
        return 1;
    }
    /* Time of the player's own: the morning to ask around, and a night to
     * watch when the role has no errand. The town waits; so do the clocks
     * while a text box is open (the proxy does not tick then). */
    if(w->s.pub.alive[0]&&w->s.pub.phase==MP_PH_DISCUSS&&w->look_day!=w->s.pub.day){
        w->look_day=w->s.pub.day;w->look_left=mpw_wait(w,MPW_LOOK_TIME);memset(w->asked_of,0,sizeof(w->asked_of));
    }
    if(w->look_left){if(!w->s.pub.alive[0])w->look_left=0;else{w->look_left--;return 1;}}
    if(w->s.pub.alive[0]&&w->night&&w->s.pub.phase==MP_PH_NIGHT&&w->s.wait_kind==MP_ASK_NONE&&
       w->rest_night!=w->s.pub.day+1u&&!mp_sh_night_errand(&w->s,0)){
        w->rest_night=(uint8_t)(w->s.pub.day+1u);w->rest_left=mpw_wait(w,MPW_REST_TIME);
    }
    if(w->rest_left){w->rest_left--;return 1;}
    if(mpw_player_turn(w)){
        if(w->asked!=w->s.wait_kind){w->asked=w->s.wait_kind;w->wait_since=w->now;}
        if((w->s.wait_kind==MP_ASK_SPEAK||w->s.wait_kind==MP_ASK_DEFENCE)&&w->has_pending){
            mp_sh_input_stmt(&w->s,0,&w->pending);w->has_pending=0;
        }else{
            const unsigned k=w->s.wait_kind;
            const uint32_t limit=k==MP_ASK_SPEAK||k==MP_ASK_DEFENCE?MPW_SPEAK_WAIT:
                                 k==MP_ASK_NIGHT||k==MP_ASK_TEAM_TARGET||k==MP_ASK_JAIL?MPW_NIGHT_WAIT:MPW_VOTE_WAIT;
            if(w->now-w->wait_since>=mpw_wait(w,limit))mpw_timeout(w);
            else return 1;
        }
    }
    w->asked=MP_ASK_NONE;
    mp_sh_step(&w->s);
    mpw_witness(w);
    return 1;
}
/* Seconds left for the player's current choice (0: none). */
static inline unsigned mpw_seconds_left(const MpWorld *w){
    if(w->over||!w->active)return 0;
    if(w->look_left||w->rest_left)return ((w->look_left?w->look_left:w->rest_left)+MPW_FPS-1u)/MPW_FPS;
    if(!mpw_player_turn(w)||!mpw_caught_up(w)||w->nnote)return 0;
    const unsigned k=w->s.wait_kind;
    const uint32_t limit=mpw_wait(w,k==MP_ASK_SPEAK||k==MP_ASK_DEFENCE?MPW_SPEAK_WAIT:
                         k==MP_ASK_NIGHT||k==MP_ASK_TEAM_TARGET||k==MP_ASK_JAIL?MPW_NIGHT_WAIT:MPW_VOTE_WAIT);
    const uint32_t used=w->asked==k?w->now-w->wait_since:0u;
    return used>=limit?0u:(limit-used+MPW_FPS-1u)/MPW_FPS;
}
/* One line for the top of the screen: what is going on and what you can do. */
static inline void mpw_status(const MpWorld *w,char *out,size_t cap){
    const MpShSession *s=&w->s;const unsigned left=mpw_seconds_left(w);
    if(w->over){snprintf(out,cap,"Shadows: the truth");return;}
    if(!s->pub.alive[0]){snprintf(out,cap,"Shadows day %u: you watch from beyond",s->pub.day);return;}
    if(w->look_left){snprintf(out,cap,"Day %u: ask people. Done: meeting",s->pub.day);return;}
    if(w->rest_left){snprintf(out,cap,"Night %u: watch, or a door: sleep",s->pub.day+1u);return;}
    if(left){
        const unsigned r=s->truth.role[0];
        switch(s->wait_kind){
        case MP_ASK_NIGHT:snprintf(out,cap,"Night: visit someone (%s)",mp_sh_roles[r].name);return;
        case MP_ASK_TEAM_TARGET:snprintf(out,cap,"Night: visit the shadows' target");return;
        case MP_ASK_JAIL:snprintf(out,cap,"Dusk: talk to whom you jail");return;
        case MP_ASK_EXECUTE:snprintf(out,cap,"Night: talk to your prisoner");return;
        case MP_ASK_NOMINATE:snprintf(out,cap,"Talk to someone to accuse them");return;
        case MP_ASK_VERDICT:snprintf(out,cap,"Trial of %s: talk to vote",
                                     s->defendant<s->n?s->seat[s->defendant].name:"?");return;
        case MP_ASK_DEFENCE:                       /* the accused speaks, then everyone may */
            if(s->defendant)snprintf(out,cap,"Trial of %s: your word? Talk",s->defendant<s->n?s->seat[s->defendant].name:"?");
            else snprintf(out,cap,"You are on trial! Talk to someone");
            return;
        default:snprintf(out,cap,"Your turn: talk to someone");return;
        }
    }
    if(w->nnote||!mpw_caught_up(w)){               /* the news of the day or night come first */
        if(s->pub.phase!=MP_PH_DISCUSS||w->nnote){snprintf(out,cap,w->night?"Night %u":"Day %u",w->night?s->pub.day+1u:s->pub.day?s->pub.day:1u);return;}
    }
    /* the others are busy: what they do, and what a talk can do meanwhile */
    switch(s->pub.phase){
    case MP_PH_DISCUSS:snprintf(out,cap,"Meeting: listen, or talk to vote");return;
    case MP_PH_NOMINATE:snprintf(out,cap,"The town picks someone for trial");return;
    case MP_PH_DEFENCE:snprintf(out,cap,"Trial of %s: hear them",s->defendant<s->n?s->seat[s->defendant].name:"?");return;
    case MP_PH_JUDGE:snprintf(out,cap,"The town votes on %s",s->defendant<s->n?s->seat[s->defendant].name:"?");return;
    default:break;
    }
    snprintf(out,cap,w->night?"Night %u: something stirs":"Day %u",w->night?s->pub.day+1u:s->pub.day?s->pub.day:1u);
}
/* The talk menu for seat `who` (the game's text box): a prompt and up to 4
 * options. Returns the option count (0: let them say nothing). */
static inline unsigned mpw_menu(const MpWorld *w,unsigned who,char *prompt,size_t cap,
                                const char *label[MPW_OPTS],uint8_t action[MPW_OPTS]){
    const MpShSession *s=&w->s;
    if(w->over||who>=s->n||who==0||!s->pub.alive[who]||!s->pub.alive[0])return 0;
    const char *name=s->seat[who].name;const unsigned r=s->truth.role[0];
    const int turn=mpw_player_turn(w);const unsigned k=turn?s->wait_kind:MP_ASK_NONE;
    unsigned n=0;
#define OPT(L,A) do{label[n]=(L);action[n++]=(uint8_t)(A);}while(0)
    if(w->look_left){
        snprintf(prompt,cap,"%s: You want to ask me something?",name);
        OPT("Where",MPW_A_WHERE);OPT("Doubts",MPW_A_DOUBT);OPT("Work",MPW_A_WORK);OPT("Done",MPW_A_READY);
    }else if(w->rest_left){
        snprintf(prompt,cap,"%s's door is shut. Sleep until morning?",name);
        OPT("Watch",MPW_A_NONE);OPT("Sleep",MPW_A_READY);
    }else if(k==MP_ASK_NIGHT){
        static const char *const verb[SH_ROLES]={0};(void)verb;
        const char *v=r==SH_INVESTIGATOR?"Investigate":r==SH_WATCHMAN?"Watch":r==SH_SHAMAN?"Protect":r==SH_KNIGHT?"Guard":
                      r==SH_TRACKER?"Follow":r==SH_MENTALIST?"Read":r==SH_MEDIUM?"Ask":r==SH_NINJA?"Frame":
                      r==SH_FORGER?"Disguise":r==SH_SABOTEUR?"Spoil":r==SH_SILENCER?"Silence":r==SH_HUNTER?"Hunt":
                      r==SH_WITCH?"Bend":r==SH_SURVIVOR?"Hide":r==SH_ASSASSIN?"Strike":"Visit";
        snprintf(prompt,cap,"%s's door in the dark.",name);
        OPT(v,MPW_A_NIGHT);OPT("Leave",MPW_A_NONE);
    }else if(k==MP_ASK_TEAM_TARGET){
        snprintf(prompt,cap,"%s sleeps. Tonight's target?",name);
        OPT("Target",MPW_A_TEAM);OPT("Leave",MPW_A_NONE);
    }else if(k==MP_ASK_JAIL){
        snprintf(prompt,cap,"%s: Me? To the jail?",name);
        OPT("Jail",MPW_A_JAIL);OPT("Leave",MPW_A_NONE);
    }else if(k==MP_ASK_EXECUTE){
        snprintf(prompt,cap,"Your prisoner %s waits.",s->truth.jailed<s->n?s->seat[s->truth.jailed].name:"?");
        OPT("Execute",MPW_A_EXECUTE);OPT("Spare",MPW_A_SPARE);
    }else if(k==MP_ASK_VERDICT){
        snprintf(prompt,cap,"%s: How do you vote on %s?",name,s->defendant<s->n?s->seat[s->defendant].name:"?");
        OPT("Guilty",MPW_A_GUILTY);OPT("Innocent",MPW_A_INNOCENT);
    }else if(k==MP_ASK_NOMINATE){
        snprintf(prompt,cap,"%s: Put me on trial?",name);
        OPT("Accuse",MPW_A_NOMINATE);OPT("Leave",MPW_A_NONE);
    }else if(!w->night){
        snprintf(prompt,cap,"%s: Yes?",name);
        OPT("Accuse",MPW_A_ACCUSE);OPT("Ask",MPW_A_ASK);OPT("Claim",MPW_A_CLAIM);
        if(s->pub.phase==MP_PH_DISCUSS)OPT("Vote",MPW_A_VOTE);else OPT("Defend",MPW_A_DEFEND);
    }
#undef OPT
    return n;
}
/* A question in the morning. The answer is what this person would say aloud:
 * it stands over their head, in the journal, and the others hear it too, so
 * it can be held against them later. */
static inline void mpw_interview(MpWorld *w,unsigned who,unsigned action){
    MpShSession *s=&w->s;char text[96];
    const unsigned bit=1u<<(action-MPW_A_WHERE);
    if(!w->look_left||who>=s->n||!who||!s->pub.alive[who]||(s->guests>>who&1u))return;
    if(w->asked_of[who]&bit){snprintf(text,sizeof(text),"%s: I told you already.",s->seat[who].name);mpw_note(w,text);return;}
    w->asked_of[who]|=(uint8_t)bit;
    MpView v=mp_sh_view(s,who);mp_mind_catch_up(&s->mind[who],&v);
    MpStmt st=mp_stmt((uint8_t)who,MP_S_SILENT);
    st.phase=s->pub.phase;st.day=s->pub.day;st.confidence=(uint8_t)(30+60*mp_tr(v.traits,MP_T_CONFIDENCE));
    if(action==MPW_A_WHERE)mp_sh_ai_alibi(&v,&st);
    else if(action==MPW_A_DOUBT){
        float sure;const unsigned top=mp_mind_top(&s->mind[who],&s->pub,&sure);
        if(top!=MP_NONE&&mp_prob(sure)>0.35f){st.type=MP_S_ACCUSE;st.subject=(uint8_t)top;}
        else{snprintf(text,sizeof(text),"%s: I cannot say yet. Ask me tomorrow.",s->seat[who].name);mpw_note(w,text);return;}
    }else{                                    /* the careful keep their work to themselves */
        const MpMind *m=&s->mind[who];
        if(!m->claim_role&&mp_tr(v.traits,MP_T_CAUTION)>0.4f+0.1f*(float)s->pub.day){
            snprintf(text,sizeof(text),"%s: My work? I would rather not say.",s->seat[who].name);mpw_note(w,text);return;}
        st.type=MP_S_CLAIM_ROLE;st.role=(uint8_t)((m->claim_role?m->claim_role:m->cover_role?m->cover_role:mp_sh_ai_cover(&v)+1u)-1u);
    }
    mp_sh_say(s,&st);
}
/* The player chose `action` while talking to seat `who`. */
static inline void mpw_choose(MpWorld *w,unsigned who,unsigned action){
    MpShSession *s=&w->s;
    if(who>=s->n||w->over)return;
    if(action==MPW_A_READY){w->look_left=w->rest_left=0;return;}
    if(action==MPW_A_VOTE){                       /* enough talk: the meeting goes on to the vote */
        if(mp_sh_end_talk(s)){w->has_pending=0;w->say_until=w->now;}
        return;
    }
    if(action==MPW_A_WHERE||action==MPW_A_DOUBT||action==MPW_A_WORK){mpw_interview(w,who,action);return;}
    MpStmt st=mp_stmt(0,MP_S_SILENT);st.confidence=70;st.night=s->pub.day;st.subject=(uint8_t)who;
    switch(action){
    case MPW_A_ACCUSE:st.type=MP_S_ACCUSE;break;
    case MPW_A_DEFEND:st.type=MP_S_DEFEND;break;
    case MPW_A_ASK:st.type=MP_S_QUESTION;break;
    case MPW_A_CLAIM:{   /* your role, or what you learned about them last night */
        const MpMind *m=&s->mind[0];int told=0;
        for(unsigned f=m->nfact;f-->0&&!told;){
            const MpFact *x=&m->fact[f];
            /* seen at someone's door: tell it to their face */
            if((x->kind==MP_F_WITNESS&&x->value==who)||(x->kind==MP_F_WATCH&&(x->mask>>who&1u))){
                st.type=MP_S_WATCH;st.subject=x->subject;st.subject2=(uint8_t)who;st.night=x->night;told=1;continue;}
            if(x->subject!=who)continue;
            if(x->kind==MP_F_INVEST){st.type=MP_S_INVEST;st.value=x->value;st.night=x->night;told=1;}
            else if(x->kind==MP_F_MENTAL){st.type=MP_S_MENTAL;st.value=x->value;st.night=x->night;told=1;}
            else if(x->kind==MP_F_TRACK){st.type=MP_S_TRACK;st.subject2=x->value;st.night=x->night;told=1;}
        }
        if(!told){st.type=MP_S_CLAIM_ROLE;st.subject=0;st.role=s->truth.role[0];}
        break;}
    case MPW_A_NIGHT:case MPW_A_TEAM:case MPW_A_JAIL:case MPW_A_NOMINATE:
        if(action==MPW_A_NIGHT||action==MPW_A_TEAM)w->acted=1;
        if(mpw_player_turn(w))mp_sh_input(s,0,(uint8_t)who);
        return;
    case MPW_A_GUILTY:case MPW_A_INNOCENT:
        if(mpw_player_turn(w)&&s->wait_kind==MP_ASK_VERDICT)
            mp_sh_input(s,0,action==MPW_A_GUILTY?MP_V_GUILTY:MP_V_INNOCENT);
        return;
    case MPW_A_EXECUTE:case MPW_A_SPARE:
        if(mpw_player_turn(w)&&s->wait_kind==MP_ASK_EXECUTE)mp_sh_input(s,0,action==MPW_A_EXECUTE);
        return;
    default:return;
    }
    /* said out loud now if it is your turn, else at your next turn */
    if(mpw_player_turn(w)&&(s->wait_kind==MP_ASK_SPEAK||s->wait_kind==MP_ASK_DEFENCE))mp_sh_input_stmt(s,0,&st);
    else{w->pending=st;w->has_pending=1;}
}
/* What to write over a seat's head: the name, the role after the game. */
static inline void mpw_tag(const MpWorld *w,unsigned who,char *out,size_t cap){
    const MpShSession *s=&w->s;
    if(w->over)snprintf(out,cap,"%s:%s",s->seat[who].name,mp_sh_roles[s->truth.role[who]].name);
    else if(!s->pub.alive[who])snprintf(out,cap,"%s (dead)",s->seat[who].name);
    else if(s->pub.phase>=MP_PH_DEFENCE&&s->pub.phase<=MP_PH_JUDGE&&s->defendant==who)
        snprintf(out,cap,"%s ON TRIAL",s->seat[who].name);
    else snprintf(out,cap,"%s",s->seat[who].name);
}
#endif
