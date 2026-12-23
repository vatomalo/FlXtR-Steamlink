#ifndef FLXTR_SOM_SHADOW_RECORD_H
#define FLXTR_SOM_SHADOW_RECORD_H
/* What stays after a round of the Town of Shadows: the rounds played, wins by
 * side and by role, the last rounds, the challenges done, the pace and the
 * level. It lives in a file of its own, never in the campaign save. Pure: the
 * proxy reads and writes the text, pays the reward and draws the lines.
 *
 * The level grows with the rounds (first two: beginner, up to five: standard,
 * then advanced) until the player sets one. It changes the roles in play and
 * how well the people reason, never what they know. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "som_manaplay_ui.h"

#define SSR_HISTORY 8u
#define SSR_TEXT 2048u
enum {SSR_CALM,SSR_NORMAL,SSR_BRISK,SSR_PACES};
enum {SSR_LEVEL_AUTO,SSR_LEVEL_BEGINNER,SSR_LEVEL_STANDARD,SSR_LEVEL_ADVANCED,SSR_LEVELS};
enum {SSR_C_TOWN,SSR_C_SHADOW,SSR_C_LONER,SSR_C_ALIVE,SSR_C_KEEN,SSR_C_SWIFT,SSR_C_STREAK,SSR_C_LANDS,SSR_CHALLENGES};
static const char *const ssr_pace_name[SSR_PACES]={"calm","normal","brisk"};
static const char *const ssr_level_name[SSR_LEVELS]={"by rounds","beginner","standard","advanced"};
static const char *const ssr_side_name[3]={"Town","Shadows","Loners"};
static const char *const ssr_challenge[SSR_CHALLENGES]={
    "Win with the town","Win as a shadow","Win on your own side","Win and stay alive",
    "Accuse two real culprits","Win by day three","Win three in a row","Play in five lands"};

typedef struct {uint16_t map;uint8_t land,role,winner,won,days,alive,people;} SsrRound;
typedef struct {
    uint8_t pace,level,streak,nhist;
    uint16_t owed;                           /* GP earned and not yet in the purse */
    uint32_t rounds,wins,left;               /* finished, won, walked out of */
    uint32_t side_rounds[3],side_wins[3];
    uint16_t role_rounds[SH_ROLES],role_wins[SH_ROLES];
    uint32_t lands,done;                     /* bit masks */
    SsrRound hist[SSR_HISTORY];              /* newest first */
} SomShadowRecord;

static inline void ssr_init(SomShadowRecord *r){memset(r,0,sizeof(*r));r->pace=SSR_NORMAL;}
static inline unsigned ssr_difficulty(const SomShadowRecord *r){
    if(r->level!=SSR_LEVEL_AUTO)return r->level-1u;
    return r->rounds<2u?MP_DIFF_BEGINNER:r->rounds<6u?MP_DIFF_STANDARD:MP_DIFF_ADVANCED;
}
static inline unsigned ssr_pace_percent(const SomShadowRecord *r){
    return r->pace==SSR_CALM?170u:r->pace==SSR_BRISK?60u:100u;
}
static inline unsigned ssr_bits(uint32_t v){unsigned n=0;for(;v;v&=v-1u)n++;return n;}
/* Different real culprits the player accused out loud. */
static inline unsigned ssr_culprits(const MpShSession *s){
    uint32_t seen=0;
    for(unsigned i=0;i<s->pub.nst;i++){
        const MpStmt *st=&s->pub.st[i];
        if(st->speaker==0&&st->type==MP_S_ACCUSE&&st->subject<s->n&&mp_sh_roles[s->truth.role[st->subject]].evil)
            seen|=1u<<st->subject;
    }
    return ssr_bits(seen);
}
/* A finished round. Returns the GP it earns; *fresh gets the challenges done
 * for the first time. The size of the reward is that of a few field fights:
 * a round lasts minutes, and losing one still pays a little. */
static inline unsigned ssr_finish(SomShadowRecord *r,const MpWorld *w,unsigned land,uint32_t *fresh){
    const MpShSession *s=&w->s;const unsigned role=s->truth.role[0]%SH_ROLES,side=mp_sh_roles[role].faction%3u;
    const unsigned won=s->winners&1u,alive=s->pub.alive[0]!=0,keen=ssr_culprits(s);
    r->rounds++;r->wins+=won;r->side_rounds[side]++;r->side_wins[side]+=won;
    r->role_rounds[role]++;r->role_wins[role]=(uint16_t)(r->role_wins[role]+won);
    r->streak=won?(uint8_t)(r->streak<255u?r->streak+1u:255u):0u;
    if(land<32u)r->lands|=1u<<land;
    memmove(r->hist+1,r->hist,sizeof(r->hist[0])*(SSR_HISTORY-1u));
    r->hist[0]=(SsrRound){(uint16_t)w->map,(uint8_t)land,(uint8_t)role,s->winner,(uint8_t)won,s->pub.day,(uint8_t)alive,s->n};
    if(r->nhist<SSR_HISTORY)r->nhist++;
    uint32_t now=0;
    if(won&&side==0u)now|=1u<<SSR_C_TOWN;
    if(won&&side==1u)now|=1u<<SSR_C_SHADOW;
    if(won&&side==2u)now|=1u<<SSR_C_LONER;
    if(won&&alive)now|=1u<<SSR_C_ALIVE;
    if(side!=1u&&keen>=2u)now|=1u<<SSR_C_KEEN;
    if(won&&s->pub.day<=3u)now|=1u<<SSR_C_SWIFT;
    if(r->streak>=3u)now|=1u<<SSR_C_STREAK;
    if(ssr_bits(r->lands)>=5u)now|=1u<<SSR_C_LANDS;
    const uint32_t first=now&~r->done;r->done|=now;
    if(fresh)*fresh=first;
    const unsigned gp=50u+(won?100u:0u)+(side!=1u?25u*(keen>4u?4u:keen):0u)+200u*ssr_bits(first);
    r->owed=(uint16_t)(r->owed+gp>9999u?9999u:r->owed+gp);   /* written with the round: paid once, never twice */
    return gp;
}

/* ---- text file ---- */
static inline size_t ssr_write(const SomShadowRecord *r,char *out,size_t cap){
    size_t k=0;
#define SSR_OUT(...) do{const int got=snprintf(out+k,cap-k,__VA_ARGS__);if(got<0||(size_t)got>=cap-k)return 0;k+=(size_t)got;}while(0)
    if(!cap)return 0;
    SSR_OUT("SOMSHADOWS 1\nset %u %u\nrounds %lu %lu %lu %u\n",r->pace,r->level,(unsigned long)r->rounds,
            (unsigned long)r->wins,(unsigned long)r->left,r->streak);
    for(unsigned i=0;i<3u;i++)SSR_OUT("side %u %lu %lu\n",i,(unsigned long)r->side_rounds[i],(unsigned long)r->side_wins[i]);
    for(unsigned i=0;i<SH_ROLES;i++)if(r->role_rounds[i])SSR_OUT("role %u %u %u\n",i,r->role_rounds[i],r->role_wins[i]);
    SSR_OUT("marks %lx %lx\n",(unsigned long)r->lands,(unsigned long)r->done);
    for(unsigned i=0;i<r->nhist;i++){const SsrRound *h=&r->hist[i];
        SSR_OUT("last %u %u %u %u %u %u %u %u\n",h->map,h->land,h->role,h->winner,h->won,h->days,h->alive,h->people);}
    if(r->owed)SSR_OUT("owed %u\n",r->owed);       /* a core from before this line skips it */
    SSR_OUT("end\n");
#undef SSR_OUT
    return k;
}
/* Returns 0 and a fresh record when the text is not a whole valid record. */
static inline int ssr_read(SomShadowRecord *r,const char *text){
    SomShadowRecord n;ssr_init(&n);int ended=0;
    if(!text||strncmp(text,"SOMSHADOWS 1\n",13)){ssr_init(r);return 0;}
    for(const char *p=strchr(text,'\n');p&&*++p&&!ended;p=strchr(p,'\n')){
        unsigned a,b,c;unsigned long x,y,z;unsigned h[8];
        if(sscanf(p,"set %u %u",&a,&b)==2){if(a>=SSR_PACES||b>=SSR_LEVELS)break;n.pace=(uint8_t)a;n.level=(uint8_t)b;}
        else if(sscanf(p,"rounds %lu %lu %lu %u",&x,&y,&z,&a)==4){
            if(y>x||a>255u)break;
            n.rounds=(uint32_t)x;n.wins=(uint32_t)y;n.left=(uint32_t)z;n.streak=(uint8_t)a;}
        else if(sscanf(p,"side %u %lu %lu",&a,&x,&y)==3){if(a>=3u||y>x)break;n.side_rounds[a]=(uint32_t)x;n.side_wins[a]=(uint32_t)y;}
        else if(sscanf(p,"role %u %u %u",&a,&b,&c)==3){if(a>=SH_ROLES||c>b||b>65535u)break;n.role_rounds[a]=(uint16_t)b;n.role_wins[a]=(uint16_t)c;}
        else if(sscanf(p,"marks %lx %lx",&x,&y)==2){n.lands=(uint32_t)x;n.done=(uint32_t)y&((1u<<SSR_CHALLENGES)-1u);}
        else if(sscanf(p,"last %u %u %u %u %u %u %u %u",h,h+1,h+2,h+3,h+4,h+5,h+6,h+7)==8){
            if(n.nhist>=SSR_HISTORY||h[0]>0x1FFu||h[2]>=SH_ROLES||h[3]>MP_FACTIONS)break;
            n.hist[n.nhist++]=(SsrRound){(uint16_t)h[0],(uint8_t)h[1],(uint8_t)h[2],(uint8_t)h[3],(uint8_t)h[4],(uint8_t)h[5],(uint8_t)h[6],(uint8_t)h[7]};}
        else if(sscanf(p,"owed %u",&a)==1){if(a>9999u)break;n.owed=(uint16_t)a;}
        else if(!strncmp(p,"end\n",4))ended=1;
    }
    if(!ended){ssr_init(r);return 0;}
    *r=n;return 1;
}

/* ---- the tutorial: said once per idea, in the first rounds ---- */
static inline const char *ssr_lesson(unsigned step){
    static const char *const say[]={
        "Each morning is yours: walk around and question people. The clock shows how long.",
        "Two people who cannot both be right? One lies. The journal keeps every word.",
        "By night, walk to someone and talk to use your role. What you learn is yours alone."};
    return step<3u?say[step]:NULL;
}
/* One plain sentence of advice for the player's first time in a role. */
static inline const char *ssr_role_advice(unsigned role){
    static const char *const say[SH_ROLES]={
        "Your weapon is your vote. Ask those who say little.",
        "Look into one person each night. Tell the town when it can still help.",
        "Watch the door of someone the shadows would fear.",
        "Guard those who have claimed a strong role.",
        "Stand by someone precious. It may cost you your life.",
        "Follow a quiet one. Someone who walks at night has a reason.",
        "The dead tell whom they feared. Weigh it, they can be wrong.",
        "Show your seal when a vote is close, not before.",
        "Jail the one you doubt. A wrong execution weighs on the town.",
        "You read moods, not guilt. A knight means harm too.",
        "Strike whoever knows too much, and grieve loudly by day.",
        "Nobody sees you walk. Put the blame on someone trusted.",
        "Choose the target. Spare those the town already doubts.",
        "Make the dead look like someone else. It breaks their count.",
        "Spoil the night of whoever learns the most.",
        "Silence the voice that would accuse you tomorrow.",
        "Be doubted, not proven. You win if they vote you out.",
        "Trust nobody. You win alone.",
        "Choose no side too early. You only have to live.",
        "Bend a strong hand onto the wrong door."};
    return say[role%SH_ROLES];
}

/* ---- the RECORD page of the journal ---- */
#define SSR_ROWS 40u
static inline void ssr_row(char out[33],const char *format,...){
    va_list a;va_start(a,format);vsnprintf(out,33,format,a);va_end(a);
}
static inline unsigned ssr_lines(const SomShadowRecord *r,char out[SSR_ROWS][33],uint8_t *head){
    unsigned k=0;
#define SSR_ROW(HEAD,...) do{if(k<SSR_ROWS){ssr_row(out[k],__VA_ARGS__);head[k++]=(HEAD);}}while(0)
    SSR_ROW(2,"Left/Right pace: %s",ssr_pace_name[r->pace%SSR_PACES]);
    SSR_ROW(2,"Select level: %s",ssr_level_name[r->level%SSR_LEVELS]);
    SSR_ROW(0,"Rounds %lu  won %lu  left %lu",(unsigned long)(r->rounds%100000u),(unsigned long)(r->wins%100000u),(unsigned long)(r->left%10000u));
    for(unsigned i=0;i<3u;i++)SSR_ROW(0,"%-8s %lu won of %lu",ssr_side_name[i],(unsigned long)(r->side_wins[i]%100000u),(unsigned long)(r->side_rounds[i]%100000u));
    SSR_ROW(1,"Challenges %u of %u",ssr_bits(r->done),SSR_CHALLENGES);
    for(unsigned i=0;i<SSR_CHALLENGES;i++)SSR_ROW(r->done>>i&1u?3:0,"%c %s",r->done>>i&1u?'*':'-',ssr_challenge[i]);
    if(r->nhist)SSR_ROW(1,"Last rounds");
    for(unsigned i=0;i<r->nhist;i++){const SsrRound *h=&r->hist[i];
        SSR_ROW(h->won?3:0,"%s %-12s day %u%s",h->won?"won ":"lost",mp_sh_roles[h->role%SH_ROLES].name,h->days,h->alive?"":" fell");}
    unsigned any=0;
    for(unsigned i=0;i<SH_ROLES;i++)if(r->role_rounds[i]){
        if(!any++)SSR_ROW(1,"Roles played");
        SSR_ROW(0,"%-12s %u won of %u",mp_sh_roles[i].name,r->role_wins[i],r->role_rounds[i]);}
#undef SSR_ROW
    return k;
}
/* The journal with its RECORD page: Y goes journal, truth (once the round is
 * over), record. Returns 1 to close, 2 when a setting changed, else 0. */
static inline int ssr_journal_press(SomShadowRecord *r,MpJournal *j,const MpWorld *w,uint16_t pressed){
    const uint16_t SEL=1u<<2,Y=1u<<1,LEFT=1u<<6,RIGHT=1u<<7;
    if(!j->record){
        const int last=!w->s.n||(!w->over&&w->active)||j->truth;
        if((pressed&Y)&&last){j->record=1;j->truth=0;j->top=0;return 0;}
        return mp_journal_press(j,w,pressed);
    }
    if(pressed&Y){j->record=0;j->top=0;return 0;}
    int changed=0;
    if(pressed&LEFT&&r->pace){r->pace--;changed=2;}
    if(pressed&RIGHT&&r->pace+1u<SSR_PACES){r->pace++;changed=2;}
    if(pressed&SEL){r->level=(uint8_t)((r->level+1u)%SSR_LEVELS);changed=2;}
    return mp_journal_press(j,w,(uint16_t)(pressed&~Y))?1:changed;
}
static inline unsigned ssr_journal_lines(const SomShadowRecord *r,MpJournal *j,const MpWorld *w,
                                         const char *version,char out[MP_UI_LINES][MP_UI_COLS+1u],uint8_t *ink){
    if(!j->record)return mp_journal_lines(j,w,out,ink);
    static const uint8_t inks[4]={MP_INK_TEXT,MP_INK_TITLE,MP_INK_NOTE,MP_INK_GOOD};
    char all[SSR_ROWS][33];uint8_t head[SSR_ROWS];
    const unsigned n=ssr_lines(r,all,head),rows=MP_UI_LINES-2u;unsigned k=0;
    snprintf(out[k],MP_UI_COLS+1u,"RECORD  %.24s",version);ink[k++]=MP_INK_TITLE;
    if(j->top+rows>n)j->top=(uint16_t)(n>rows?n-rows:0u);
    for(unsigned i=j->top;i<n&&k<MP_UI_LINES-1u;i++){memcpy(out[k],all[i],33);ink[k++]=inks[head[i]&3u];}
    while(k<MP_UI_LINES-1u){snprintf(out[k],MP_UI_COLS+1u," ");ink[k++]=MP_INK_DIM;}
    snprintf(out[k],MP_UI_COLS+1u,"Up/Down scroll  Y journal");ink[k++]=MP_INK_DIM;
    return k;
}
/* What the opening of a round adds for someone new: the day lessons in the
 * very first round, and advice the first time they get a role (at dusk). */
static inline void ssr_opening(const SomShadowRecord *r,MpWorld *w){
    const unsigned role=w->s.truth.role[0]%SH_ROLES;
    w->pace=(uint16_t)ssr_pace_percent(r);
    if(!r->rounds){                                  /* one idea at a time */
        mpw_note(w,ssr_lesson(0));w->lesson[0]=ssr_lesson(2);w->lesson[2]=ssr_lesson(1);
    }
    if(!r->role_rounds[role])w->lesson[1]=ssr_role_advice(role);
}
#endif
