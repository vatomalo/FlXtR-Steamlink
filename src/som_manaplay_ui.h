#ifndef FLXTR_SOM_MANAPLAY_UI_H
#define FLXTR_SOM_MANAPLAY_UI_H
/* The JOURNAL page of the ACT menu: what the player knows in the Town of
 * Shadows game played in the town (som_manaplay_world.h). The game itself is
 * played in the world; this page only remembers (player, 2026-12-12: keep the
 * old GAMES tab "as a journal"). Pure: buttons in (libretro joypad bits),
 * 32-column text lines out; the proxy draws them like its other ACT pages.
 *
 *   during a game  your role, what you learned at night, everyone's claims
 *                  and who died, then what was said (newest last)
 *   after it       the truth: every role, who won, the lies, the nights
 *   Up/Down scroll, Y switches journal/truth once the game is over, A closes.
 *
 * Nothing here reads the truth while the game runs except the player's own
 * role, and deaths show only once the game has announced them. */
#include "som_manaplay_world.h"

#define MP_UI_COLS 32u
#define MP_UI_LINES 18u
#define MP_JOURNAL_ROWS 160u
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
typedef struct {uint8_t truth,record;uint16_t top;} MpJournal;

/* One frame of the page. Returns 1 to close the menu. */
static inline int mp_journal_press(MpJournal *j,const MpWorld *w,uint16_t pressed){
    const uint16_t Y=1u<<1,UP=1u<<4,DOWN=1u<<5,A=1u<<8;
    if(pressed&UP&&j->top)j->top--;
    if(pressed&DOWN)j->top++;
    if(pressed&Y&&w->s.n&&(w->over||!w->active)){j->truth^=1u;j->top=0;}
    return (pressed&A)!=0;
}
/* Word-wrapped rows. */
static inline void mp_journal_row(char all[][MP_UI_COLS+1u],uint8_t *ink,unsigned *n,uint8_t colour,const char *text){
    const char *p=text;int first=1;
    while(*p&&*n<MP_JOURNAL_ROWS){
        const size_t room=first?MP_UI_COLS:MP_UI_COLS-2u;size_t len=strlen(p),cut=len;
        if(len>room){cut=room;while(cut>0&&p[cut]!=' ')cut--;if(!cut)cut=room;}
        snprintf(all[*n],MP_UI_COLS+1u,"%s%.*s",first?"":"  ",(int)cut,p);ink[(*n)++]=colour;
        p+=cut;while(*p==' ')p++;first=0;
    }
}
/* The page's lines (line 0 is the title row). */
static inline unsigned mp_journal_lines(MpJournal *j,const MpWorld *w,char out[MP_UI_LINES][MP_UI_COLS+1u],uint8_t *ink){
    unsigned k=0;const MpShSession *s=&w->s;
#define MP_LINE(INK,...) do{if(k<MP_UI_LINES){snprintf(out[k],MP_UI_COLS+1u,__VA_ARGS__);ink[k++]=(INK);}}while(0)
    if(!s->n){
        MP_LINE(MP_INK_TITLE,"JOURNAL");
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_TEXT,"No Town of Shadows game yet.");
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_NOTE,"X: Enter Town of Shadows");
        MP_LINE(MP_INK_NOTE,"Select+L in a populated town");
        MP_LINE(MP_INK_NOTE,"also enters the native venue.");
        MP_LINE(MP_INK_NOTE,"Talk to a merchant or villager");
        MP_LINE(MP_INK_NOTE,"to accept an invitation.");
        MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_DIM,"Here you will find your role,");
        MP_LINE(MP_INK_DIM,"what you learned, who claims");
        MP_LINE(MP_INK_DIM,"what and what was said.");
        while(k<MP_UI_LINES-1u)MP_LINE(MP_INK_DIM," ");
        MP_LINE(MP_INK_DIM,"Y record");
        return k;
    }
    const int ended=w->over||!w->active;
    if(!ended)j->truth=0;
    static char all[MP_JOURNAL_ROWS][MP_UI_COLS+1u];static uint8_t allink[MP_JOURNAL_ROWS];unsigned n=0;
    char text[200];
#define MP_ROW(INK,...) do{snprintf(text,sizeof(text),__VA_ARGS__);mp_journal_row(all,allink,&n,(INK),text);}while(0)
    if(j->truth){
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
    }else{
            const MpMind *m=&s->mind[0];
            MP_ROW(MP_INK_YOU,"You are the %s. %s",mp_sh_roles[m->role].name,mp_sh_roles[m->role].blurb);
            if(mp_sh_roles[m->role].faction==MP_FAC_HOSTILE){
                char team[96]="Your fellow shadows:";
                for(unsigned i=1;i<s->n;i++)if(m->team>>i&1u){
                    strncat(team," ",sizeof(team)-strlen(team)-1u);strncat(team,s->seat[i].name,sizeof(team)-strlen(team)-1u);}
                MP_ROW(MP_INK_BAD,"%s",team);
            }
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
                case MP_F_WITNESS:MP_ROW(MP_INK_GOOD,"N%u you saw %s at %s's",x->night,x->value<s->n?s->seat[x->value].name:"-",a);break;
                case MP_F_GUARD_FOUGHT:MP_ROW(MP_INK_GOOD,"N%u you fought for %s",x->night,a);break;
                default:break;
                }
            }
            MP_ROW(MP_INK_TITLE,"The town:");
            for(unsigned i=1;i<s->n;i++){
                const int dead=w->gone[i]||(ended&&!s->pub.alive[i]);
                const unsigned shown=dead&&s->pub.revealed[i]?s->pub.revealed[i]:s->pub.claim[i];
                MP_ROW(dead?MP_INK_DIM:MP_INK_TEXT,"%-7s %s%s%s%s",s->seat[i].name,dead?"dead, ":"",
                       shown?mp_sh_roles[shown-1u].name:"says nothing",
                       s->pub.mayor==i?" (seal)":(!(dead&&s->pub.revealed[i])&&s->pub.claim[i]?" claims":""),
                       !dead&&s->pub.phase>=MP_PH_DEFENCE&&s->pub.phase<=MP_PH_JUDGE&&s->defendant==i?" ON TRIAL":"");
            }
            const unsigned heard=w->shown_st<s->pub.nst?w->shown_st:s->pub.nst;
            unsigned said=0;for(unsigned i=0;i<heard;i++)said+=s->pub.st[i].type!=MP_S_SILENT;
            if(said){
                MP_ROW(MP_INK_TITLE,"What was said:");
                unsigned skip=said>24u?said-24u:0u;
                for(unsigned i=0;i<heard;i++){
                    const MpStmt *st=&s->pub.st[i];
                    if(st->type==MP_S_SILENT||(skip&&skip--))continue;
                    char line[160];mp_text_stmt(line,sizeof(line),&s->pub,s->seat,&mp_sh_ruleset,st);
                    MP_ROW(st->speaker==0?MP_INK_YOU:MP_INK_TEXT,"%s: %s",st->speaker==0?"You":s->seat[st->speaker].name,line);
                }
            }
    }
    if(j->truth)MP_LINE(MP_INK_TITLE,"THE TRUTH - %s",w->active?"game over":"last game");
    else if(ended)MP_LINE(MP_INK_TITLE,"JOURNAL - last game");
    else MP_LINE(MP_INK_TITLE,"JOURNAL - %s %u",w->night?"night":"day",s->pub.day?s->pub.day:1u);
    const unsigned rows=MP_UI_LINES-2u;
    if(j->top+rows>n)j->top=(uint16_t)(n>rows?n-rows:0u);
    for(unsigned i=j->top;i<n&&k<MP_UI_LINES-1u;i++)MP_LINE(allink[i],"%s",all[i]);
    while(k<MP_UI_LINES-1u)MP_LINE(MP_INK_DIM," ");
    MP_LINE(MP_INK_DIM,"%s",ended?(j->truth?"Y record  X new Shadows":"Y truth  X new Shadows"):"Up/Down scroll  Y record");
#undef MP_ROW
#undef MP_LINE
    return k;
}
#endif
