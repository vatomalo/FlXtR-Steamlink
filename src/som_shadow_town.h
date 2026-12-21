#ifndef FLXTR_SOM_SHADOW_TOWN_H
#define FLXTR_SOM_SHADOW_TOWN_H
/* Alpha venue adapter. The WFC board owns geometry, MpWorld alone owns the
 * hidden-role session. No WRAM writes, no access to other seats' private minds
 * and no simulation while a modal panel is open. A later native map venue can
 * use the same seat mapping and game logic. */
#include "som_shadow_agents.h"
#include "som_manaplay_ui.h"

enum { SWT_B=1u, SWT_Y=2u, SWT_SELECT=4u, SWT_START=8u, SWT_UP=16u,
       SWT_DOWN=32u, SWT_LEFT=64u, SWT_RIGHT=128u, SWT_A=256u, SWT_X=512u };
enum { SWT_FIELD, SWT_TALK, SWT_CLAIM, SWT_JOURNAL, SWT_PAUSE };
/* Only the most recently left field map may supply shop residents. It is
 * invalidated on every map change and on reset/load by the proxy. */
typedef struct {SaTownRoster current,previous;uint8_t seen;} SwRosterCache;
static inline void swt_observe(SwRosterCache *c,const uint8_t *ram){
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=15u||ram[0xD0]||ram[0x7D]==1u)return;
    const uint16_t map=(uint16_t)((ram[0xDC]|(unsigned)ram[0xDD]<<8)&0x1FFu);
    if(!c->seen||c->current.map!=map){c->previous=c->current;c->seen=1;}
    sa_city_capture(&c->current,ram);
}
typedef struct {
    SaSession city;
    MpWorld game;
    SaPoint pos[MP_MAX],home[MP_MAX];
    MpJournal journal;
    uint32_t clock;
    uint16_t previous;
    uint8_t active,panel,selected,target,options,actions[MPW_OPTS],claim_role;
    uint8_t resumed_panel;
    char prompt[96];
    char labels[MPW_OPTS][24];
} SwTown;

static inline int swt_occupied(const SwTown *v,SaPoint p,unsigned end,unsigned skip){
    for(unsigned i=0;i<end;i++)if(i!=skip&&!v->game.gone[i]&&!sa_dist(v->pos[i],p))return 1;
    return 0;
}
/* Stable unique spawns on reachable cells even when NPC positions coincide. */
static inline SaPoint swt_spawn(const SwTown *v,SaPoint wanted,unsigned seat){
    SaPoint best={2,3};unsigned distance=SA_W+SA_H;
    for(unsigned y=1;y<SA_H-1;y++)for(unsigned x=1;x<SA_W-1;x++){
        SaPoint here={(uint8_t)x,(uint8_t)y};
        if(!sa_city_walkable(&v->city,x,y)||swt_occupied(v,here,seat,MP_NONE))continue;
        unsigned d=sa_dist(wanted,here);
        if(d<distance){distance=d;best=here;}
    }
    return best;
}
static inline int swt_begin_roster(SwTown *v,const uint8_t *ram,const SaTownRoster *roster,unsigned player,const char *host,unsigned host_slot,uint32_t seed){
    memset(v,0,sizeof(*v));
    if(!ram||!roster->peaceful||player>=3u||(ram[0xED]&0x80u))return 0;
    uint8_t slots[SA_TOWN_PEOPLE];unsigned heroes=0;
    for(unsigned h=0;h<3u;h++)if(ram[0xE000u+0x200u*h]==1u)heroes|=1u<<h;
    if(!(heroes&(1u<<player)))return 0;
    sa_begin(&v->city,seed,8,0);
    if(!sa_city_from_roster(&v->city,roster))return 0;
    for(unsigned i=0;i<v->city.town_count;i++)slots[i]=v->city.townspeople[i].slot;
    static const char *const names[3]={"Boy","Girl","Sprite"};
    if(!mpw_begin(&v->game,v->city.city_map,player,heroes,slots,v->city.town_count,names,host,host_slot,1,seed))return 0;
    for(unsigned i=0;i<v->game.s.n;i++){
        const uint8_t obj=v->game.seat_obj[i];
        SaPoint wanted={(uint8_t)(SA_W/2u),(uint8_t)(SA_H/2u)};
        if(!(obj&MPW_HERO))for(unsigned j=0;j<v->city.town_count;j++)
            if(v->city.townspeople[j].slot==obj){wanted=v->city.townspeople[j].pos;break;}
        v->pos[i]=v->home[i]=swt_spawn(v,wanted,i);
    }
    v->target=MP_NONE;v->active=1;return 1;
}
static inline int swt_begin(SwTown *v,const uint8_t *ram,unsigned player,const char *host,unsigned host_slot,uint32_t seed){
    SaTownRoster roster;sa_city_capture(&roster,ram);
    return swt_begin_roster(v,ram,&roster,player,host,host_slot,seed);
}
/* Shops with too few seats can invite the actual residents of the immediately
 * preceding peaceful map. The shopkeeper becomes a distinct off-map seat;
 * its surrogate slot is never sent to the native engine. No invented people. */
static inline int swt_begin_nearby(SwTown *v,const uint8_t *ram,const SwRosterCache *cache,unsigned player,const char *host,unsigned host_slot,uint32_t seed){
    if(swt_begin(v,ram,player,host,host_slot,seed))return 1;
    if(!ram||!cache||!cache->seen||!cache->previous.peaceful||!cache->previous.count||
       cache->current.map!=((ram[0xDC]|(unsigned)ram[0xDD]<<8)&0x1FFu)||cache->previous.map==cache->current.map)return 0;
    SaTownRoster roster=cache->previous,current;sa_city_capture(&current,ram);
    unsigned remote_host=MP_NONE;
    if(roster.count<SA_TOWN_PEOPLE)for(unsigned i=0;i<current.count;i++)if(current.person[i].slot==host_slot){
        SaTownPerson p=current.person[i];p.slot=16u;roster.person[roster.count++]=p;remote_host=16u;break;
    }
    return swt_begin_roster(v,ram,&roster,player,host,remote_host,seed);
}
static inline unsigned swt_near(const SwTown *v){
    unsigned who=MP_NONE,best=2;
    for(unsigned i=1;i<v->game.s.n;i++)if(!v->game.gone[i]){
        unsigned d=sa_dist(v->pos[0],v->pos[i]);
        if(d<best){best=d;who=i;}
    }
    return who;
}
static inline int swt_move(SwTown *v,unsigned who,int dx,int dy){
    int x=v->pos[who].x+dx,y=v->pos[who].y+dy;
    if(!sa_city_walkable(&v->city,x,y))return 0;
    SaPoint p={(uint8_t)x,(uint8_t)y};
    /* The human may pass between resident markers; clustered spawns must
     * never block a corridor or trap the player. NPCs avoid other seats. */
    if(who&&swt_occupied(v,p,v->game.s.n,who))return 0;
    v->pos[who]=p;return 1;
}
/* Resident motion depends only on the public phase and a deterministic clock,
 * never on the private outcome/target of an AI's night action. */
static inline void swt_walk(SwTown *v){
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    for(unsigned i=1;i<v->game.s.n;i++){
        if(v->game.gone[i]||v->game.over||swt_near(v)==i)continue;
        if(v->game.night){
            SaPoint p=v->pos[i],goal=v->home[i];
            int x=goal.x>p.x?1:goal.x<p.x?-1:0,y=goal.y>p.y?1:goal.y<p.y?-1:0;
            if(x&&swt_move(v,i,x,0))continue;
            if(y)swt_move(v,i,0,y);
        }else{
            unsigned d=(v->clock/90u+i+v->city.city_seed)%4u;
            /* A little local activity; do not wander more than three cells from home. */
            int x=v->pos[i].x+dx[d],y=v->pos[i].y+dy[d];
            if(x>0&&y>0&&x<SA_W-1&&y<SA_H-1&&
               sa_dist((SaPoint){(uint8_t)x,(uint8_t)y},v->home[i])<=3u)swt_move(v,i,dx[d],dy[d]);
        }
    }
}
static inline void swt_open_talk(SwTown *v,unsigned who){
    const char *labels[MPW_OPTS];
    if(who==MP_NONE||v->game.over||!mpw_caught_up(&v->game))return;
    const unsigned n=mpw_menu(&v->game,who,v->prompt,sizeof(v->prompt),labels,v->actions);
    if(!n)return;
    for(unsigned i=0;i<n;i++)snprintf(v->labels[i],sizeof(v->labels[i]),"%s",labels[i]);
    v->target=(uint8_t)who;v->selected=0;v->options=(uint8_t)n;v->panel=SWT_TALK;
}
/* Report a cover story using only the public role pool, including deliberately
 * false claims. This is a human input to the existing private-knowledge engine. */
static inline void swt_claim(SwTown *v,unsigned role){
    MpWorld *w=&v->game;MpShSession *s=&w->s;
    if(role>=SH_ROLES||!s->pub.role_count[role]||!s->pub.alive[0]||w->over||w->night)return;
    MpStmt st=mp_stmt(0,MP_S_CLAIM_ROLE);st.role=(uint8_t)role;st.subject=0;st.confidence=70;
    if(mpw_player_turn(w)&&(s->wait_kind==MP_ASK_SPEAK||s->wait_kind==MP_ASK_DEFENCE))mp_sh_input_stmt(s,0,&st);
    else{w->pending=st;w->has_pending=1;}
}
static inline void swt_ack(SwTown *v){
    MpWorld *w=&v->game;
    if(w->nnote){memmove(w->note,w->note+1,(MPW_NOTES-1u)*sizeof(w->note[0]));w->nnote--;w->notes_shown++;}
    else if(w->say_seat!=MP_NONE)w->say_until=w->now;
}
/* True while the venue is active. Start pauses, B leaves only from pause or
 * completed results; journal/menus pause timers to make the alpha readable. */
static inline int swt_tick(SwTown *v,uint16_t pad){
    if(!v->active)return 0;
    MpWorld *w=&v->game;MpShSession *s=&w->s;
    const uint16_t press=pad&~v->previous;v->previous=pad;
    if(press&SWT_START){
        if(v->panel==SWT_PAUSE)v->panel=v->resumed_panel;
        else{v->resumed_panel=v->panel;v->panel=SWT_PAUSE;}
        return 1;
    }
    if(v->panel==SWT_PAUSE){if(press&SWT_B)v->active=0;return v->active;}
    if(v->panel==SWT_JOURNAL){
        if((press&SWT_B)||mp_journal_press(&v->journal,w,press))v->panel=SWT_FIELD;
        return 1;
    }
    if(v->panel==SWT_CLAIM){
        if(press&SWT_B){v->panel=SWT_TALK;return 1;}
        if(press&(SWT_UP|SWT_DOWN|SWT_LEFT|SWT_RIGHT)){
            unsigned inc=(press&(SWT_UP|SWT_LEFT))?SH_ROLES-1u:1u;
            do{v->claim_role=(uint8_t)((v->claim_role+inc)%SH_ROLES);}while(!s->pub.role_count[v->claim_role]);
        }
        if(press&SWT_A){swt_claim(v,v->claim_role);v->panel=SWT_FIELD;}
        return 1;
    }
    if(v->panel==SWT_TALK){
        if(press&SWT_B){v->panel=SWT_FIELD;return 1;}
        if(press&(SWT_UP|SWT_LEFT))v->selected=(uint8_t)((v->selected+v->options-1u)%v->options);
        if(press&(SWT_DOWN|SWT_RIGHT))v->selected=(uint8_t)((v->selected+1u)%v->options);
        if(press&SWT_A){
            const unsigned action=v->actions[v->selected];
            if(action==MPW_A_CLAIM&&s->mind[0].faction!=MP_FAC_TOWN){
                v->claim_role=s->mind[0].role;v->panel=SWT_CLAIM;
            }else{mpw_choose(w,v->target,action);v->panel=SWT_FIELD;}
        }
        return 1;
    }
    if(press&SWT_Y){v->panel=SWT_JOURNAL;v->journal.top=0;return 1;}
    if(w->nnote){if(press&SWT_A)swt_ack(v);return 1;}
    if(w->over){if(press&SWT_B)v->active=0;return v->active;}
    if((press&SWT_A)&&w->say_seat!=MP_NONE&&w->now<w->say_until){swt_ack(v);return 1;}
    if((press&SWT_A)&&swt_near(v)!=MP_NONE){swt_open_talk(v,swt_near(v));if(v->panel==SWT_TALK)return 1;}
    /* Night self-actions need no neighbour; other night actions use the resident. */
    if((press&SWT_X)&&mpw_player_turn(w)&&mpw_caught_up(w)&&s->wait_kind==MP_ASK_NIGHT&&
       (s->mind[0].role==SH_SURVIVOR||s->mind[0].role==SH_SHAMAN))mp_sh_input(s,0,0);
    if(press&SWT_X&&mpw_player_turn(w)&&s->wait_kind==MP_ASK_EXECUTE)mp_sh_input(s,0,0);
    v->clock++;
    if((press&(SWT_UP|SWT_DOWN|SWT_LEFT|SWT_RIGHT))||v->clock%8u==0){
        if(pad&SWT_LEFT)swt_move(v,0,-1,0);else if(pad&SWT_RIGHT)swt_move(v,0,1,0);
        else if(pad&SWT_UP)swt_move(v,0,0,-1);else if(pad&SWT_DOWN)swt_move(v,0,0,1);
    }
    if(v->clock%90u==0)swt_walk(v);
    mpw_tick(w);return 1;
}
#endif
