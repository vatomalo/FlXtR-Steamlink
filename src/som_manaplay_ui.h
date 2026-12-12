#ifndef FLXTR_SOM_MANAPLAY_UI_H
#define FLXTR_SOM_MANAPLAY_UI_H
/* The GAMES page of the ACT menu: Town of Shadows with a controller
 * (MP-B's interface). Pure: buttons in (libretro joypad bits), 32-column
 * text lines out; the proxy draws them like its other ACT pages.
 *
 *   LOBBY    Players (Left/Right), Difficulty (Left/Right), Start (B).
 *   PLAY     the town's talk scrolls in at reading pace (B: next line at
 *            once); when it is the player's turn a choice list appears.
 *   JOURNAL  Y: what only the player knows (own role, own night results),
 *            the public claims and deaths. Up/Down scroll, Y/A back.
 *   REVEAL   after the game: everybody's real role, who won, lies told and
 *            what really happened at night.
 *
 * The player is seat 0. Seats 1 and 2 are the companions (AI, with their own
 * secret roles); the rest are townsfolk. Nothing here reads the truth while
 * the game runs except the player's own role and the post-game reveal. */
#include "som_manaplay_shadows.h"
#include "som_manaplay_text.h"

#define MP_UI_COLS 32u
#define MP_UI_LINES 18u
#define MP_UI_LOG 64u
#define MP_UI_LOG_SHOWN 9u
enum {MP_UI_LOBBY,MP_UI_PLAY,MP_UI_JOURNAL,MP_UI_REVEAL};
/* Who invites the player to a table (talking to them in the world). */
enum {MP_HOST_NONE,MP_HOST_NEKO,MP_HOST_MERCHANT,MP_HOST_VILLAGER};
#define MP_NEKO_KIND 0x99u      /* map-record object id of Neko (all 16 Neko records) */

/* The NPC talked to, from the game's own data: Neko by its object id
 * (obj+0x3D), a merchant when its talk event sets the shop flag itself
 * (`30 FA n`, n < 16: som-decomp docs/cutscene-engine.md 14). Turbo keeps its
 * scripts behind 3-byte pointers at E0:6000 + 3*id (as som_arena.h, Watts);
 * the original game's word tables (banks C9/CA) are the fallback. `rom` is
 * the headerless HiROM image. Returns MP_HOST_NEKO/MERCHANT or 0. */
#define MP_TURBO_EVENTS 0x206000u
static inline unsigned mp_host_kind(const uint8_t *rom,size_t size,unsigned kind,unsigned event){
    if(kind==MP_NEKO_KIND)return MP_HOST_NEKO;
    if(!rom)return MP_HOST_NONE;
    event&=0x7FFu;
    size_t a=0,b=0;
    const size_t p=MP_TURBO_EVENTS+3u*event;
    if(p+3u<=size&&rom[p+2u]>=0xC0u){
        a=((size_t)(rom[p+2u]-0xC0u)<<16)|rom[p]|(size_t)rom[p+1u]<<8;b=a+0x180u;
        if(p+6u<=size&&rom[p+5u]>=0xC0u){   /* the next event's start ends this one when it follows */
            const size_t n=((size_t)(rom[p+5u]-0xC0u)<<16)|rom[p+3u]|(size_t)rom[p+4u]<<8;
            if(n>a&&n<b)b=n;
        }
    }else{
        const size_t base=(size_t)(event<0x400u?0x09u:0x0Au)<<16;const unsigned i=event&0x3FFu;
        if(base+0x800u>size)return MP_HOST_NONE;
        a=base+(rom[base+2u*i]|(unsigned)rom[base+2u*i+1u]<<8);
        const size_t e=i<1023u?base+(rom[base+2u*i+2u]|(unsigned)rom[base+2u*i+3u]<<8):a+64u;
        b=e>a&&e-a<=0x400u?e:a+0x100u;
    }
    if(b+2u>size)return MP_HOST_NONE;
    for(size_t k=a;k+2u<b;k++)
        if(rom[k]==0x30u&&rom[k+1u]==0xFAu&&rom[k+2u]<16u)return MP_HOST_MERCHANT;
    return MP_HOST_NONE;
}
enum {MP_INK_TEXT,MP_INK_TITLE,MP_INK_CURSOR,MP_INK_DIM,MP_INK_NOTE,MP_INK_DEATH,MP_INK_YOU,MP_INK_GOOD,MP_INK_BAD};
enum {   /* speaking menu */
    MP_SAY_SILENT,MP_SAY_SHARE,MP_SAY_CLAIM,MP_SAY_ACCUSE,MP_SAY_DEFEND,MP_SAY_ALIBI,MP_SAY_READING,
    MP_SAY_CHALLENGE,MP_SAY_ASK,MP_SAY_COUNT
};
static const char *const mp_say_names[MP_SAY_COUNT]={
    "Stay silent","Share what I learned","Claim a role...","Accuse...","Defend...","Say where I was...",
    "Report a reading (any)...","Challenge...","Ask where they were..."};
static const uint8_t mp_ui_sizes[4]={7,10,12,15};
static const char *const mp_ui_diffs[4]={"Beginner","Standard","Advanced","Master"};

typedef struct {
    uint8_t screen,size_i,diff,cursor,top,stage,say,pick,role,active;
    uint8_t alt_pick;            /* witch: the first choice while picking the second */
    uint16_t shown_st,shown_ev;
    uint32_t next_line_at,frame;
    char log[MP_UI_LOG][MP_UI_COLS+1u];uint8_t log_ink[MP_UI_LOG];uint16_t nlog;
    uint16_t games,wins;         /* this run of the game */
    uint8_t host;                /* MP_HOST_*: who invited the player to this table */
    char host_name[MP_NAME];
    MpShSession s;
} MpUi;

static const char *const mp_ui_names[]={"Hale","Mira","Tobin","Elsa","Rook","Faye","Corin","Lio","Wren","Dalla",
    "Pim","Osric","Nell","Bram","Ysolde","Kett","Juno"};

static inline void mp_ui_log(MpUi *u,const char *text,uint8_t ink){
    /* word-wrap to 32 columns */
    char buf[256];snprintf(buf,sizeof(buf),"%s",text);
    const char *p=buf;int first=1;
    while(*p){
        char line[MP_UI_COLS+1u];
        size_t len=strlen(p),cut=len;
        const size_t room=first?MP_UI_COLS:MP_UI_COLS-2u;
        if(len>room){cut=room;while(cut>0&&p[cut]!=' ')cut--;if(!cut)cut=room;}
        snprintf(line,sizeof(line),"%s%.*s",first?"":"  ",(int)cut,p);
        if(u->nlog>=MP_UI_LOG){memmove(u->log,u->log+1,sizeof(u->log[0])*(MP_UI_LOG-1u));
            memmove(u->log_ink,u->log_ink+1,MP_UI_LOG-1u);u->nlog=MP_UI_LOG-1u;}
        snprintf(u->log[u->nlog],MP_UI_COLS+1u,"%s",line);u->log_ink[u->nlog++]=ink;
        p+=cut;while(*p==' ')p++;first=0;
    }
}
static inline void mp_ui_start(MpUi *u,const char *const party[3],uint64_t seed){
    MpSeat seats[MP_MAX];memset(seats,0,sizeof(seats));
    const unsigned n=mp_ui_sizes[u->size_i%4u];
    MpRng r={seed^0x5EEDu};
    unsigned order[17];for(unsigned i=0;i<17;i++)order[i]=i;
    for(unsigned i=16;i>0;i--){unsigned j=mp_rng_below(&r,i+1u),t=order[i];order[i]=order[j];order[j]=t;}
    for(unsigned i=0;i<n;i++){
        if(i<3u){snprintf(seats[i].name,MP_NAME,"%s",i==0?"You":party[i]);seats[i].kind=MP_SEAT_COMPANION;seats[i].pad=(uint8_t)(i+1u);}
        else{snprintf(seats[i].name,MP_NAME,"%s",mp_ui_names[order[i-3u]]);seats[i].kind=MP_SEAT_VILLAGER;}
        if(i==3u&&u->host&&u->host_name[0])snprintf(seats[i].name,MP_NAME,"%s",u->host_name);
        mp_traits_roll(&seats[i].traits,&r,50,35);
    }
    seats[0].human=1;
    const unsigned pool=u->diff==0?MP_POOL_BEGINNER:u->diff==1?MP_POOL_STANDARD:MP_POOL_ADVANCED;
    mp_sh_setup(&u->s,seats,n,pool,u->diff,seed,NULL);
    u->screen=MP_UI_PLAY;u->active=1;u->nlog=0;u->shown_st=u->shown_ev=0;u->cursor=u->top=u->stage=0;
    char line[96];
    mp_ui_log(u,"The square fills as the lanterns are lit. Someone here is not who they say.",MP_INK_NOTE);
    snprintf(line,sizeof(line),"Your secret role: %s.",mp_sh_roles[u->s.truth.role[0]].name);
    mp_ui_log(u,line,MP_INK_YOU);
    mp_ui_log(u,mp_sh_roles[u->s.truth.role[0]].blurb,MP_INK_YOU);
    if(mp_sh_roles[u->s.truth.role[0]].faction==MP_FAC_HOSTILE){
        char team[96]="Your fellow shadows:";
        for(unsigned i=1;i<n;i++)if(u->s.mind[0].team>>i&1u){strncat(team," ",sizeof(team)-strlen(team)-1u);
            strncat(team,u->s.seat[i].name,sizeof(team)-strlen(team)-1u);}
        mp_ui_log(u,team,MP_INK_YOU);
    }
}
/* Feed one public item (event or statement) into the log, in order. */
static inline int mp_ui_feed_one(MpUi *u){
    const MpPublic *p=&u->s.pub;char text[200],line[240];
    /* events and statements in the order they happened */
    while(u->shown_ev<p->nev){
        if(u->shown_st<p->nst&&p->st[u->shown_st].evseq<=u->shown_ev)break;
        const MpEvent *e=&p->ev[u->shown_ev];
        u->shown_ev++;
        const char *who=e->a<p->n?u->s.seat[e->a].name:"";
        switch(e->kind){
        case MP_E_NIGHT:snprintf(line,sizeof(line),"Night %u falls. Doors are barred.",e->a);mp_ui_log(u,line,MP_INK_DIM);return 1;
        case MP_E_DAY:snprintf(line,sizeof(line),"-- Day %u --",e->a);mp_ui_log(u,line,MP_INK_TITLE);return 1;
        case MP_E_DEATH:
            snprintf(line,sizeof(line),"%s %s. They were the %s.",who,
                     e->c==MP_CAUSE_LYNCH?"is led to the gallows":e->c==MP_CAUSE_EXECUTED?"was executed in the jail":
                     "was found dead this morning",e->b?mp_sh_roles[e->b-1u].name:"?");
            mp_ui_log(u,line,MP_INK_DEATH);return 1;
        case MP_E_SILENCED:snprintf(line,sizeof(line),"%s cannot speak today.",who);mp_ui_log(u,line,MP_INK_NOTE);return 1;
        case MP_E_MAYOR:snprintf(line,sizeof(line),"%s shows the Mayor's seal: three votes.",who);mp_ui_log(u,line,MP_INK_NOTE);return 1;
        case MP_E_TRIAL:snprintf(line,sizeof(line),"%s is put on trial.",who);mp_ui_log(u,line,MP_INK_NOTE);return 1;
        case MP_E_VERDICT:snprintf(line,sizeof(line),"Verdict on %s: %u guilty, %u innocent.",who,e->b,e->c);
            mp_ui_log(u,line,MP_INK_NOTE);return 1;
        case MP_E_NEUTRAL_WIN:snprintf(line,sizeof(line),"%s laughs on the way up. The Trickster wins!",who);mp_ui_log(u,line,MP_INK_BAD);return 1;
        case MP_E_END:
            snprintf(line,sizeof(line),"The game is over: %s.",e->a==MP_FAC_TOWN?"the town is safe":e->a==MP_FAC_HOSTILE?
                     "the shadows rule the town":e->a==MP_FAC_NEUTRAL?"the Lone Hunter stands alone":"nobody wins");
            mp_ui_log(u,line,MP_INK_TITLE);return 1;
        default:break;
        }
    }
    if(u->shown_st<p->nst){
        const MpStmt *st=&p->st[u->shown_st++];
        mp_text_stmt(text,sizeof(text),p,u->s.seat,&mp_sh_ruleset,st);
        snprintf(line,sizeof(line),"%s: %s",u->s.seat[st->speaker].name,text);
        mp_ui_log(u,line,st->speaker==0?MP_INK_YOU:MP_INK_TEXT);
        return 1;
    }
    return 0;
}
static inline int mp_ui_caught_up(const MpUi *u){return u->shown_st>=u->s.pub.nst&&u->shown_ev>=u->s.pub.nev;}
/* The player must choose now (and has not answered yet). */
static inline int mp_ui_asking(const MpUi *u){
    return u->s.wait_kind!=MP_ASK_NONE&&u->s.wait_seat==0&&!(u->s.input_set&1u)&&!(u->s.human_stmt_set&1u)&&
           mp_ui_caught_up(u)&&!u->s.done;
}
/* Seats a prompt may pick (alive, not the player unless allowed). */
static inline unsigned mp_ui_targets(const MpUi *u,uint8_t *out,int with_self,int with_nobody){
    unsigned k=0;
    for(unsigned i=0;i<u->s.n;i++)if(u->s.pub.alive[i]&&(with_self||i!=0u))out[k++]=(uint8_t)i;
    if(with_nobody)out[k++]=MP_NONE;
    return k;
}
/* The options of the current prompt (as text) and how many. */
static inline unsigned mp_ui_options(const MpUi *u,char opt[MP_MAX+MP_S_TYPES][MP_UI_COLS+1u],uint8_t *val){
    const MpShSession *s=&u->s;unsigned k=0;uint8_t t[MP_MAX+1];
    const unsigned kind=s->wait_kind;
    if(kind==MP_ASK_VERDICT){snprintf(opt[0],MP_UI_COLS+1u,"Guilty");val[0]=MP_V_GUILTY;
        snprintf(opt[1],MP_UI_COLS+1u,"Innocent");val[1]=MP_V_INNOCENT;
        snprintf(opt[2],MP_UI_COLS+1u,"Abstain");val[2]=MP_V_ABSTAIN;return 3;}
    if(kind==MP_ASK_EXECUTE){snprintf(opt[0],MP_UI_COLS+1u,"Execute them");val[0]=1;
        snprintf(opt[1],MP_UI_COLS+1u,"Let them go at dawn");val[1]=0;return 2;}
    if(kind==MP_ASK_SPEAK||kind==MP_ASK_DEFENCE){
        if(u->stage==0){for(unsigned i=0;i<MP_SAY_COUNT;i++){snprintf(opt[k],MP_UI_COLS+1u,"%s",mp_say_names[i]);val[k++]=(uint8_t)i;}return k;}
        if(u->stage==1&&u->say==MP_SAY_CLAIM){
            for(unsigned r=0;r<SH_ROLES;r++)if(s->pub.role_count[r]||r==s->truth.role[0]){
                snprintf(opt[k],MP_UI_COLS+1u,"%s%s",mp_sh_roles[r].name,r==s->truth.role[0]?" (true)":"");val[k++]=(uint8_t)r;}
            return k;
        }
        if(u->stage==2&&u->say==MP_SAY_READING){
            for(unsigned g=0;g<SH_GROUPS;g++){snprintf(opt[k],MP_UI_COLS+1u,"%s",mp_sh_group_names[g]);val[k++]=(uint8_t)g;}
            return k;
        }
        const unsigned n=mp_ui_targets(u,t,0,u->say==MP_SAY_ALIBI);
        for(unsigned i=0;i<n;i++){snprintf(opt[k],MP_UI_COLS+1u,"%s",t[i]==MP_NONE?"Home all night":s->seat[t[i]].name);val[k++]=t[i];}
        return k;
    }
    /* seat pickers */
    const int nobody=kind==MP_ASK_NOMINATE||kind==MP_ASK_NIGHT||kind==MP_ASK_JAIL;
    const int self=kind==MP_ASK_NIGHT&&(s->truth.role[0]==SH_SHAMAN||s->truth.role[0]==SH_SURVIVOR);
    const unsigned n=mp_ui_targets(u,t,self,nobody);
    for(unsigned i=0;i<n;i++){
        /* the shadows never pick one of their own */
        if(kind==MP_ASK_TEAM_TARGET&&t[i]!=MP_NONE&&(s->mind[0].team>>t[i]&1u))continue;
        if(t[i]==MP_NONE)snprintf(opt[k],MP_UI_COLS+1u,"%s",kind==MP_ASK_NOMINATE?"Nobody":"Stay in tonight");
        else snprintf(opt[k],MP_UI_COLS+1u,"%s%s",s->seat[t[i]].name,
                      s->pub.claim[t[i]]?"":"");
        val[k++]=t[i];
    }
    return k;
}
static inline const char *mp_ui_prompt(const MpUi *u){
    switch(u->s.wait_kind){
    case MP_ASK_NIGHT:{
        const unsigned r=u->s.truth.role[0];
        if(r==SH_WITCH)return u->stage?"Whose action goes where?":"Whose action do you bend?";
        return r==SH_INVESTIGATOR?"Whom do you investigate?":r==SH_WATCHMAN?"Whose house do you watch?":
               r==SH_SHAMAN?"Whom do you protect?":r==SH_KNIGHT?"Whom do you guard?":r==SH_TRACKER?"Whom do you follow?":
               r==SH_MENTALIST?"Whose mind do you read?":r==SH_NINJA?"Whom do you frame?":r==SH_SABOTEUR?"Whose night do you spoil?":
               r==SH_SILENCER?"Whom do you silence?":r==SH_HUNTER?"Whom do you hunt?":r==SH_SURVIVOR?"Wear a cloak tonight?":"Tonight:";}
    case MP_ASK_TEAM_TARGET:return "The shadows' target tonight:";
    case MP_ASK_SPEAK:return u->stage?"About whom?":"Your turn to speak:";
    case MP_ASK_DEFENCE:return u->stage?"About whom?":"You are on trial. Speak:";
    case MP_ASK_NOMINATE:return "Put someone on trial?";
    case MP_ASK_VERDICT:return "Your verdict:";
    case MP_ASK_JAIL:return "Whom do you jail tonight?";
    case MP_ASK_EXECUTE:return "Your prisoner. Execute?";
    default:return "";
    }
}
/* Last night's own result as a statement (truthful). */
static inline int mp_ui_share(const MpUi *u,MpStmt *st){
    const MpMind *m=&u->s.mind[0];const unsigned night=u->s.pub.day;
    for(unsigned f=m->nfact;f-->0;){
        const MpFact *x=&m->fact[f];
        if(x->night!=night)continue;
        *st=mp_stmt(0,MP_S_SILENT);st->night=(uint8_t)night;st->subject=x->subject;st->value=x->value;st->confidence=70;
        if(x->kind==MP_F_INVEST){st->type=MP_S_INVEST;return 1;}
        if(x->kind==MP_F_WATCH){st->type=MP_S_WATCH;st->subject2=MP_NONE;
            for(unsigned b=0;b<u->s.n;b++)if(x->mask>>b&1u)st->subject2=(uint8_t)b;
            return 1;}
        if(x->kind==MP_F_TRACK){st->type=MP_S_TRACK;st->subject2=x->value;return 1;}
        if(x->kind==MP_F_MENTAL){st->type=MP_S_MENTAL;return 1;}
        if(x->kind==MP_F_MEDIUM){st->type=MP_S_MEDIUM;st->subject2=x->value;return 1;}
        if(x->kind==MP_F_SAVED){st->type=MP_S_SAVED;return 1;}
    }
    return 0;
}
static inline void mp_ui_answer(MpUi *u,uint8_t v){
    MpShSession *s=&u->s;
    const unsigned kind=s->wait_kind;
    if(kind==MP_ASK_SPEAK||kind==MP_ASK_DEFENCE){
        MpStmt st=mp_stmt(0,MP_S_SILENT);st.confidence=60;st.night=s->pub.day;
        if(u->stage==0){
            u->say=v;
            if(v==MP_SAY_SILENT){mp_sh_input_stmt(s,0,&st);return;}
            if(v==MP_SAY_SHARE){if(!mp_ui_share(u,&st))mp_ui_log(u,"(You learned nothing last night.)",MP_INK_DIM);
                mp_sh_input_stmt(s,0,&st);return;}
            u->stage=1;u->cursor=u->top=0;return;
        }
        if(u->say==MP_SAY_READING&&u->stage==1){u->pick=v;u->stage=2;u->cursor=u->top=0;return;}
        switch(u->say){
        case MP_SAY_CLAIM:st.type=MP_S_CLAIM_ROLE;st.role=v;break;
        case MP_SAY_ACCUSE:st.type=MP_S_ACCUSE;st.subject=v;st.confidence=75;break;
        case MP_SAY_DEFEND:st.type=MP_S_DEFEND;st.subject=v;break;
        case MP_SAY_ALIBI:st.type=MP_S_ALIBI;st.subject2=v==MP_NONE?MP_NONE:(uint8_t)(v+2u);break;
        case MP_SAY_READING:st.type=MP_S_INVEST;st.subject=u->pick;st.value=v;st.confidence=70;break;
        case MP_SAY_CHALLENGE:{
            st.type=MP_S_CONTRADICT;st.subject=v;
            for(unsigned i=s->pub.nst;i-->0;)if(s->pub.st[i].speaker==v&&s->pub.st[i].type!=MP_S_SILENT){st.ref=(uint16_t)i;break;}
            break;}
        case MP_SAY_ASK:st.type=MP_S_QUESTION;st.subject=v;break;
        default:break;
        }
        mp_sh_input_stmt(s,0,&st);u->stage=0;return;
    }
    if(kind==MP_ASK_NIGHT&&s->truth.role[0]==SH_WITCH&&u->stage==0&&v!=MP_NONE){u->alt_pick=v;u->stage=1;u->cursor=u->top=0;return;}
    if(kind==MP_ASK_NIGHT&&s->truth.role[0]==SH_WITCH&&u->stage==1){mp_sh_input2(s,0,v);mp_sh_input(s,0,u->alt_pick);u->stage=0;return;}
    mp_sh_input(s,0,v);
}
/* One frame of the GAMES page. Returns 1 to close the menu (A in the lobby). */
static inline int mp_ui_press(MpUi *u,uint16_t pressed,const char *const party[3],uint64_t seed){
    const uint16_t B=1u<<0,Y=1u<<1,UP=1u<<4,DOWN=1u<<5,LEFT=1u<<6,RIGHT=1u<<7,A=1u<<8,X=1u<<9;
    (void)X;
    if(u->screen==MP_UI_LOBBY){
        if(pressed&(UP|DOWN))u->cursor=(uint8_t)((u->cursor+((pressed&DOWN)?1u:3u))%(u->active?4u:3u));
        if(pressed&(LEFT|RIGHT)){
            const int d=(pressed&RIGHT)?1:3;
            if(u->cursor==0)u->size_i=(uint8_t)((u->size_i+d)%4);
            if(u->cursor==1)u->diff=(uint8_t)((u->diff+d)%4);
        }
        if(pressed&B){
            if(u->cursor==2){mp_ui_start(u,party,seed);u->games++;}
            else if(u->cursor==3&&u->active)u->screen=u->s.done?MP_UI_REVEAL:MP_UI_PLAY;
        }
        if(pressed&A)return 1;
        return 0;
    }
    if(u->screen==MP_UI_JOURNAL||u->screen==MP_UI_REVEAL){
        if(pressed&UP&&u->top)u->top--;
        if(pressed&DOWN)u->top++;
        if(pressed&(A|Y|B)){
            if(u->screen==MP_UI_REVEAL&&(pressed&B)){u->screen=MP_UI_LOBBY;u->active=0;u->cursor=2;}
            else u->screen=u->s.done&&u->screen==MP_UI_REVEAL?MP_UI_LOBBY:MP_UI_PLAY;
            u->top=0;
        }
        return 0;
    }
    /* PLAY */
    if(pressed&Y){u->screen=MP_UI_JOURNAL;u->top=0;return 0;}
    if(pressed&A){
        if(u->stage){u->stage=0;u->cursor=u->top=0;}
        else{u->screen=MP_UI_LOBBY;u->cursor=3;}
        return 0;
    }
    const int asking=mp_ui_asking(u);
    if(!asking){
        if(pressed&B){if(!mp_ui_feed_one(u)&&u->s.done){u->screen=MP_UI_REVEAL;u->top=0;}}
        return 0;
    }
    char opt[MP_MAX+MP_S_TYPES][MP_UI_COLS+1u];uint8_t val[MP_MAX+MP_S_TYPES];
    const unsigned n=mp_ui_options(u,opt,val);
    if(!n)return 0;
    if(pressed&UP)u->cursor=(uint8_t)((u->cursor+n-1u)%n);
    if(pressed&DOWN)u->cursor=(uint8_t)((u->cursor+1u)%n);
    if(u->cursor>=n)u->cursor=0;
    if(pressed&B){const uint8_t v=val[u->cursor];u->cursor=0;u->top=0;mp_ui_answer(u,v);}
    return 0;
}
/* Open the lobby for a host met in the world: Neko runs a full table, a
 * merchant a quick one, a villager a small beginner game. */
static inline void mp_ui_invite(MpUi *u,unsigned host,const char *name){
    u->host=(uint8_t)host;snprintf(u->host_name,MP_NAME,"%s",name?name:"");
    if(!u->active){
        u->size_i=host==MP_HOST_NEKO?1u:0u;
        u->diff=host==MP_HOST_NEKO?1u:host==MP_HOST_MERCHANT?1u:0u;
    }
    u->screen=MP_UI_LOBBY;u->cursor=u->active?3u:2u;u->top=0;u->stage=0;
}
/* Advance the game and the reading pace; call once per frame while open. */
static inline void mp_ui_frame(MpUi *u){
    u->frame++;
    if(u->screen!=MP_UI_PLAY||!u->active)return;
    if(!u->s.done&&!mp_ui_asking(u)&&!(u->s.wait_kind!=MP_ASK_NONE&&u->s.wait_seat==0&&
                                        !(u->s.input_set&1u)&&!(u->s.human_stmt_set&1u))){
        if(mp_ui_caught_up(u)){
            const int r=mp_sh_step(&u->s);
            if(r==MP_STEP_END&&u->s.winners&1u)u->wins++;
        }
    }
    if(u->frame>=u->next_line_at&&mp_ui_feed_one(u))u->next_line_at=u->frame+55u;
}
/* The page's lines (line 0 is the title row). */
static inline unsigned mp_ui_lines(MpUi *u,char out[MP_UI_LINES][MP_UI_COLS+1u],uint8_t *ink){
    unsigned k=0;const MpShSession *s=&u->s;
#define MP_LINE(INK,...) do{if(k<MP_UI_LINES){snprintf(out[k],MP_UI_COLS+1u,__VA_ARGS__);ink[k++]=(INK);}}while(0)
    if(u->screen==MP_UI_LOBBY){
        MP_LINE(MP_INK_TITLE,"TOWN OF SHADOWS");
        if(u->host==MP_HOST_NEKO)MP_LINE(MP_INK_NOTE,"Neko deals the cards. Meow.");
        else if(u->host==MP_HOST_MERCHANT)MP_LINE(MP_INK_NOTE,"%.8s closes shop for a game.",u->host_name);
        else if(u->host==MP_HOST_VILLAGER)MP_LINE(MP_INK_NOTE,"%.7s gathers the neighbours.",u->host_name);
        else MP_LINE(MP_INK_NOTE,"Hidden roles, nights, trials.");
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(u->cursor==0?MP_INK_CURSOR:MP_INK_TEXT,"%cPlayers     < %u >",u->cursor==0?'>':' ',mp_ui_sizes[u->size_i%4u]);
        MP_LINE(u->cursor==1?MP_INK_CURSOR:MP_INK_TEXT,"%cDifficulty  < %s >",u->cursor==1?'>':' ',mp_ui_diffs[u->diff%4u]);
        MP_LINE(u->cursor==2?MP_INK_CURSOR:MP_INK_TEXT,"%cStart a new game",u->cursor==2?'>':' ');
        if(u->active)MP_LINE(u->cursor==3?MP_INK_CURSOR:MP_INK_TEXT,"%cBack to the game (day %u)",u->cursor==3?'>':' ',s->pub.day);
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_DIM,"Your companions play too, with");
        MP_LINE(MP_INK_DIM,"their own secret roles.");
        if(u->games)MP_LINE(MP_INK_NOTE,"Games %u  won %u",u->games,u->wins);
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_DIM,"B choose  A close");
        return k;
    }
    if(u->screen==MP_UI_JOURNAL||u->screen==MP_UI_REVEAL){
        char all[96][MP_UI_COLS+1u];uint8_t allink[96];unsigned n=0;
#define MP_ROW(INK,...) do{if(n<96u){snprintf(all[n],MP_UI_COLS+1u,__VA_ARGS__);allink[n++]=(INK);}}while(0)
        if(u->screen==MP_UI_JOURNAL){
            const MpMind *m=&s->mind[0];
            MP_ROW(MP_INK_YOU,"You are the %s.",mp_sh_roles[m->role].name);
            for(unsigned f=0;f<m->nfact;f++){
                const MpFact *x=&m->fact[f];const char *a=x->subject<s->n?s->seat[x->subject].name:"-";
                switch(x->kind){
                case MP_F_INVEST:MP_ROW(MP_INK_GOOD,"N%u %s: %s",x->night,a,mp_sh_group_names[x->value%SH_GROUPS]);break;
                case MP_F_WATCH:{unsigned seen=0;
                    for(unsigned b=0;b<s->n;b++)if(x->mask>>b&1u){
                        MP_ROW(MP_INK_GOOD,"N%u %s came to %s's",x->night,s->seat[b].name,a);seen++;}
                    if(!seen)MP_ROW(MP_INK_GOOD,"N%u nobody came to %s's",x->night,a);
                    break;}
                case MP_F_TRACK:MP_ROW(MP_INK_GOOD,"N%u %s went to %s",x->night,a,x->value<s->n?s->seat[x->value].name:"no one");break;
                case MP_F_MENTAL:MP_ROW(MP_INK_GOOD,"N%u %s: %s",x->night,a,x->value?"meant harm":"calm");break;
                case MP_F_SAVED:MP_ROW(MP_INK_GOOD,"N%u you saved %s",x->night,a);break;
                case MP_F_ATTACKED:MP_ROW(MP_INK_BAD,"N%u you were attacked, survived",x->night);break;
                case MP_F_BLOCKED:MP_ROW(MP_INK_BAD,"N%u your action was spoiled",x->night);break;
                case MP_F_MEDIUM:MP_ROW(MP_INK_GOOD,"N%u %s whispered: %s",x->night,a,x->value<s->n?s->seat[x->value].name:"-");break;
                case MP_F_JAIL_TALK:MP_ROW(MP_INK_GOOD,"N%u %s said: %s",x->night,a,mp_sh_roles[x->value%SH_ROLES].name);break;
                case MP_F_TEAM_TARGET:if(x->subject<s->n)MP_ROW(MP_INK_BAD,"N%u shadows chose %s",x->night,a);break;
                case MP_F_LEARNED_ROLE:MP_ROW(MP_INK_GOOD,"N%u %s is the %s",x->night,a,mp_sh_roles[x->value%SH_ROLES].name);break;
                case MP_F_GUARD_FOUGHT:MP_ROW(MP_INK_GOOD,"N%u you fought for %s",x->night,a);break;
                default:break;
                }
            }
            MP_ROW(MP_INK_TITLE,"The town:");
            for(unsigned i=1;i<s->n;i++){
                const char *state=!s->pub.alive[i]?"dead,":"";
                const unsigned shown=s->pub.revealed[i]?s->pub.revealed[i]:s->pub.claim[i];
                MP_ROW(!s->pub.alive[i]?MP_INK_DIM:MP_INK_TEXT,"%-7s %s%s%s",s->seat[i].name,state,
                       shown?mp_sh_roles[shown-1u].name:"says nothing",
                       s->pub.mayor==i?" (seal)":(!s->pub.revealed[i]&&s->pub.claim[i]?" claims":""));
            }
        }else{
            MP_ROW(MP_INK_TITLE,"%s",s->winner==MP_FAC_TOWN?"The town wins.":s->winner==MP_FAC_HOSTILE?"The shadows win.":
                   s->winner==MP_FAC_NEUTRAL?"The Lone Hunter wins.":"A draw.");
            MP_ROW(s->winners&1u?MP_INK_GOOD:MP_INK_BAD,"%s",s->winners&1u?"You won!":"You lost.");
            for(unsigned i=0;i<s->n;i++){
                unsigned lies=0;for(unsigned k2=0;k2<s->pub.nst;k2++)lies+=s->pub.st[k2].speaker==i&&s->truth.stmt_lie[k2];
                MP_ROW(s->winners>>i&1u?MP_INK_GOOD:MP_INK_TEXT,"%-7s %-12s %s %u lie%s",s->seat[i].name,
                       mp_sh_roles[s->truth.role[i]].name,s->winners>>i&1u?"won ":"    ",lies,lies==1?"":"s");
            }
            MP_ROW(MP_INK_TITLE,"What really happened:");
            for(unsigned l=0;l<s->truth.ntlog;l++){
                const MpTruthLog *t=&s->truth.tlog[l];
                const char *a=t->a<s->n?s->seat[t->a].name:"?",*b=t->b<s->n?s->seat[t->b].name:"?";
                switch(t->kind){
                case MP_TL_KILL:MP_ROW(MP_INK_BAD,"N%u %s went for %s",t->night+1u,a,b);break;
                case MP_TL_HUNT:MP_ROW(MP_INK_BAD,"N%u %s hunted %s",t->night+1u,a,b);break;
                case MP_TL_SAVED:MP_ROW(MP_INK_GOOD,"N%u %s saved %s",t->night+1u,a,b);break;
                case MP_TL_GUARD:MP_ROW(MP_INK_GOOD,"N%u %s fought off %s",t->night+1u,a,b);break;
                case MP_TL_FRAME:MP_ROW(MP_INK_NOTE,"N%u %s framed %s",t->night+1u,a,b);break;
                case MP_TL_FORGE:MP_ROW(MP_INK_NOTE,"N%u %s disguised %s",t->night+1u,a,b);break;
                case MP_TL_BLOCK:MP_ROW(MP_INK_NOTE,"N%u %s spoiled %s's night",t->night+1u,a,b);break;
                case MP_TL_CONTROL:MP_ROW(MP_INK_NOTE,"N%u %s was bent onto %s",t->night+1u,a,b);break;
                case MP_TL_SILENCE:MP_ROW(MP_INK_NOTE,"N%u %s silenced %s",t->night+1u,a,b);break;
                case MP_TL_EXECUTE:MP_ROW(MP_INK_BAD,"N%u the jailor executed %s",t->night+1u,b);break;
                case MP_TL_VEST:MP_ROW(MP_INK_GOOD,"N%u %s's cloak held",t->night+1u,a);break;
                default:break;
                }
            }
        }
        MP_LINE(MP_INK_TITLE,"%s",u->screen==MP_UI_JOURNAL?"JOURNAL - only what you know":"THE TRUTH");
        if(u->top+(MP_UI_LINES-2u)>n)u->top=(uint8_t)(n>MP_UI_LINES-2u?n-(MP_UI_LINES-2u):0u);
        for(unsigned i=u->top;i<n&&k<MP_UI_LINES-1u;i++)MP_LINE(allink[i],"%s",all[i]);
        MP_LINE(MP_INK_DIM,"%s",u->screen==MP_UI_JOURNAL?"Up/Down scroll  Y back":"Up/Down scroll  B new game");
#undef MP_ROW
        return k;
    }
    /* PLAY */
    static const char *const phases[]={"Lobby","Night","Morning","Discussion","Nominations","Defence","Judgement","Dusk","Over"};
    MP_LINE(MP_INK_TITLE,"Day %u - %s - %s",s->pub.day,phases[s->pub.phase%9u],mp_sh_roles[s->truth.role[0]].name);
    const int asking=mp_ui_asking(u);
    const unsigned shown=asking?6u:MP_UI_LOG_SHOWN+5u;
    const unsigned from=u->nlog>shown?u->nlog-shown:0u;
    for(unsigned i=from;i<u->nlog;i++)MP_LINE(u->log_ink[i],"%s",u->log[i]);
    if(asking){
        char opt[MP_MAX+MP_S_TYPES][MP_UI_COLS+1u];uint8_t val[MP_MAX+MP_S_TYPES];
        const unsigned n=mp_ui_options(u,opt,val);
        MP_LINE(MP_INK_YOU,"%s",mp_ui_prompt(u));
        const unsigned rows=MP_UI_LINES-1u-k;
        if(u->cursor<u->top)u->top=u->cursor;
        if(u->cursor>=u->top+rows)u->top=(uint8_t)(u->cursor-rows+1u);
        for(unsigned i=u->top;i<n&&k<MP_UI_LINES-1u;i++)
            MP_LINE(i==u->cursor?MP_INK_CURSOR:MP_INK_TEXT,"%c%s",i==u->cursor?'>':' ',opt[i]);
    }
    while(k<MP_UI_LINES-1u)MP_LINE(MP_INK_DIM," ");
    MP_LINE(MP_INK_DIM,"%s",asking?"B choose  A back  Y journal":s->done&&mp_ui_caught_up(u)?"B: see the truth":"B next  Y journal  A lobby");
#undef MP_LINE
    return k;
}
#endif
