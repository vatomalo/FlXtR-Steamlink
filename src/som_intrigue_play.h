/* The Expansion of Intrigue in the game: included once by som_ai_proxy.c,
 * after Night Work, whose helpers for a generated place (worker, travel,
 * bench, menus, pilot) it shares. The rules of the four games are in
 * som_intrigue_*.h; this file knows none of them. It gives them a place
 * (map 503), people of the game's own towns, the game's own blue box, and
 * takes the player's buttons back.
 *
 * Everybody's place is kept in the rules' book (ItBody). The engine has the
 * people near the party as actors: those walk by the game's own steps, one
 * cell at a time, and the book follows; the others walk in the book alone.
 *
 * A visit: a merchant's "Games" -> which one, its rules -> the place is made
 * -> travel -> the game -> pay, once -> another, or home. */
#include "som_intrigue_rules.h"
enum {ITV_OFF,ITV_WANTED,ITV_ANSWER,ITV_MAKE,ITV_GO,ITV_PLAY,ITV_PAY,ITV_ASK,ITV_ASK_ANSWER,ITV_HOME,ITV_OUT};
enum {ITV_P_GAME,ITV_P_MORE,ITV_P_SET,ITV_P_RULES};
#define SOM_IT_FILE "/home/apps/retroarch/cores/experimental/som_intrigue.txt"
#define SOM_IT_ROOMS SEX_ROOMS
#define SOM_IT_TOWN 261u                 /* its people, and their colours */
#define SOM_IT_DARK 18u                  /* late afternoon: the glow of a place that matters shows */
#define SOM_IT_REACH 30
#define SOM_IT_SPEECH 260u               /* frames a bubble stays */
static const uint8_t som_it_kinds[8]={0xC7,0xCF,0xC9,0xCA,0xC5,0xC4,0xA6,0xC8};
/* Where each game is at home: chosen by turns, or by the rules (cfg.land). */
static const uint8_t som_it_lands[IT_MODES][6]={
    {SBIO_CASTLE,SBIO_TEMPLE,SBIO_CASTLE,SBIO_FORTRESS,SBIO_CASTLE,SBIO_CASTLE},
    {SBIO_FORTRESS,SBIO_SUBWAY,SBIO_SHIP,SBIO_CAVERN,SBIO_CASTLE,SBIO_SUBWAY},
    {SBIO_FOREST,SBIO_CASTLE,SBIO_IMPERIAL,SBIO_SNOW,SBIO_BLOSSOM,SBIO_TEMPLE},
    {SBIO_CAVERN,SBIO_RUINS,SBIO_SPRINGS,SBIO_TEMPLE,SBIO_ICECAVE,SBIO_JUNGLE}};
static struct {
    unsigned phase,page,mode,origin,land,first,host_slot;char host[MP_NAME];uint32_t seed;unsigned long until;double deadline;
    uint8_t slot[IT_SEATS],fresh[IT_SEATS],asking,chosen,b_was,left,shown;     /* slot: the actor of a seat, 0 none */
    unsigned clock,pace,sim,pilot,goal;MpMenuScript box;ItMenu menu;SomQuit quit;
    unsigned long line_at[IT_LINES],pressed,boxes,talks;uint16_t lines;
    double cost,worst;unsigned long costs;uint8_t busy_was;
} itv;
static unsigned som_it_again;            /* tests: how many more games the test player asks for */
static ItGame it_game;static ItGround it_ground;
static SntTown it_place;                 /* as the worker made it: undressed, for save states */
static ItRecord it_record;static int it_record_ready;
static int som_it_active(void){return itv.phase>=ITV_MAKE;}
static int som_it_on(const uint8_t *ram){return itv.phase>=ITV_GO&&som_mode_is(&mode_state,SOM_MODE_INTRIGUE)&&ram&&(som_word(ram+0xDC)&0x1FFu)==SNT_MAP;}

static const char *const som_it_word[IT_MODES]={"Court","Guild","Mystery","Treasure"};

/* ---- the record ---- */
static void som_it_record_load(void){
    static char text[4096];size_t n=0;
    if(it_record_ready)return;
    it_record_ready=1;it_record_init(&it_record);
    FILE *f=fopen(SOM_IT_FILE,"r");
    if(f){n=fread(text,1,sizeof(text)-1u,f);fclose(f);}
    text[n]=0;
    if(n&&!it_record_read(&it_record,text)){         /* never overwrite what could not be read */
        rename(SOM_IT_FILE,SOM_IT_FILE ".bad");fprintf(stderr,"[som-ai] INTRIGUE record unreadable, kept as .bad\n");
    }
}
static void som_it_record_save(void){
    static char text[4096];const size_t n=it_record_write(&it_record,text,sizeof(text));
    FILE *f=n?fopen(SOM_IT_FILE ".tmp","w"):NULL;int ok=f!=NULL;
    if(f){ok=fwrite(text,1,n,f)==n;if(fflush(f)||fsync(fileno(f)))ok=0;if(fclose(f))ok=0;}
    if(!ok||rename(SOM_IT_FILE ".tmp",SOM_IT_FILE))fprintf(stderr,"[som-ai] INTRIGUE record could not be saved\n");
}

/* ---- in and out ---- */
static void som_it_close(uint8_t *ram){
    if(som_it_active()){snt_worker_cancel();snt_worker_hurry(0);gar.benched=0;gar.boy_down=0;(void)ram;}
    const unsigned pilot=itv.pilot,pace=itv.pace;const uint8_t shown=itv.shown;
    memset(&itv,0,sizeof(itv));itv.pilot=pilot;itv.pace=pace;itv.shown=shown;
}
static void som_it_reset(void){som_it_close(NULL);itv.shown=0;}
static int som_it_start(const uint8_t *ram,unsigned mode,uint32_t seed,unsigned land){
    unsigned map=0;const int road=som_road_open(ram,&map);
    if(road<0)return 0;
    if(!road){fprintf(stderr,"[som-ai] INTRIGUE cannot start from map %u\n",map);som_arena_say("No road leads out from here");som_it_close(NULL);return 0;}
    som_it_record_load();
    itv.phase=ITV_MAKE;itv.mode=mode%IT_MODES;itv.origin=map;itv.first=1;itv.seed=seed;itv.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
    const unsigned set=it_record.cfg[itv.mode].land;
    itv.land=land<SBIO_COUNT?land:set<SBIO_COUNT?set:SBIO_NONE;
    char say[80];snprintf(say,sizeof(say),"%s|wait here a moment",it_mode_name[itv.mode]);som_arena_say(say);
    fprintf(stderr,"[som-ai] INTRIGUE %s from map %u, seed %08lX\n",it_mode_word[itv.mode],map,(unsigned long)seed);
    return 1;
}
/* A merchant's "Games": the question comes once the field is idle. */
static void som_it_ask(const uint8_t *ram,const char *host,unsigned slot,uint32_t seed){
    if(!ram||som_exp_active()||itv.phase)return;
    itv.phase=ITV_WANTED;itv.page=ITV_P_GAME;itv.seed=seed;itv.origin=som_word(ram+0xDC)&0x1FFu;itv.until=frame_number+300ul;itv.host_slot=slot;
    snprintf(itv.host,sizeof(itv.host),"%s",host?host:"Trader");
}
/* The pages before a game: which one, and by what rules. */
static size_t som_it_page_text(char *out,size_t cap){
    const ItConfig *c=&it_record.cfg[itv.mode];char n[24];
    if(itv.page==ITV_P_SET)return (size_t)snprintf(out,cap,"%s: %s people, %s time, %s.",som_it_word[itv.mode],it_num(c->people,n),it_length_name[c->length],it_level_name[c->level]);
    if(itv.page==ITV_P_RULES)return (size_t)snprintf(out,cap,"Change what? The twist is %s.",c->twist?"on":"off");
    return (size_t)snprintf(out,cap,"%s",itv.page==ITV_P_MORE?"Or one of these?":"Which game tonight?");
}
static int som_it_page(uint8_t *ram){
    static const char *const label[4][4]={{"Court","Guild","Mystery","More"},{"Treasure","Shadows","Back",""},{"Begin","Rules","Back",""},{"People","Time","Level","Twist"}};
    static const uint8_t count[4]={4,3,3,4};char text[100];
    som_it_page_text(text,sizeof(text));
    return som_exp_ask(ram,text,label[itv.page&3u],count[itv.page&3u]);
}
static void som_it_page_answer(uint8_t *ram){
    const int k=expedition.chosen;ItConfig *c=&it_record.cfg[itv.mode];const ItRules *r;
    itv.phase=ITV_WANTED;itv.until=frame_number+300ul;
    switch(itv.page){
    case ITV_P_GAME:
        if(k<0){som_it_close(NULL);return;}
        if(k==3){itv.page=ITV_P_MORE;return;}
        itv.mode=k==0?IT_COURT:k==1?IT_GUILD:IT_MYSTERY;itv.page=ITV_P_SET;return;
    case ITV_P_MORE:
        if(k==0){itv.mode=IT_HUNT;itv.page=ITV_P_SET;return;}
        if(k==1){char host[MP_NAME];const unsigned slot=itv.host_slot;const uint32_t seed=itv.seed;snprintf(host,sizeof(host),"%s",itv.host);som_it_close(NULL);som_shadow_request(1u,ram,host,slot,seed);return;}
        itv.page=ITV_P_GAME;return;
    case ITV_P_SET:
        if(k==0){som_it_record_save();if(!som_it_start(ram,itv.mode,itv.seed,SBIO_NONE)&&itv.phase)itv.phase=ITV_OFF;return;}
        itv.page=k==1?ITV_P_RULES:ITV_P_GAME;return;
    default:
        r=it_rules(itv.mode);
        if(k==0){c->people++;if(c->people>r->max||c->people>9u)c->people=(uint8_t)(r->min<5u?5u:r->min);}
        else if(k==1)c->length=(uint8_t)((c->length+1u)%IT_LENGTHS);
        else if(k==2)c->level=(uint8_t)((c->level+1u)%IT_LEVELS);
        else if(k==3)c->twist^=1u;
        itv.page=ITV_P_SET;return;}
}
static void som_it_make(uint8_t *ram){
    static SntTown place;                            /* the worker writes here: never the one in play */
    const unsigned map=som_word(ram+0xDC)&0x1FFu,mode=itv.mode,people=it_record.cfg[mode].people;
    snt_worker_hurry(1);
    if((itv.first&&map!=itv.origin)||snt_now_ms()>itv.deadline){
        fprintf(stderr,"[som-ai] INTRIGUE place not made: %s\n",snt_now_ms()>itv.deadline?"too slow":"the party walked off");
        som_arena_say("The game is called off");
        if(itv.first)som_it_close(NULL);else{snt_worker_cancel();snt_worker_hurry(0);itv.phase=ITV_HOME;}
        return;
    }
    if(itv.land>=SBIO_COUNT)itv.land=som_it_lands[mode][sex_mix(itv.seed,it_record.next,mode)%6u];
    const unsigned guests=people-1u>8u?8u:people-1u;
    const uint32_t seed=sex_mix(itv.seed,it_record.next,0x17u+itv.land);
    const int r=snt_worker_request(itv.land,som_biomes[itv.land].sample[0],SOM_IT_ROOMS,guests,seed,&place);
    if(!r){
        if(!snt_worker_slow())return;
        const unsigned quick=sbio_quick(itv.seed,1u<<itv.land);
        fprintf(stderr,"[som-ai] INTRIGUE %s takes too long, the game is in %s\n",som_biomes[itv.land].name,som_biomes[quick].name);
        itv.land=quick;itv.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;return;
    }
    static ItGround ground;static ItGame game;
    int ok=r>0&&place.count>=guests;
    if(ok&&som_overlay_field()&&!ram[0xFF]&&!ram[0xF1]&&!ram[0x52]&&!som_clone_pending){
        const uint64_t deal=(uint64_t)sex_mix(itv.seed,it_record.next,0x5EEDu)<<20^itv.seed;
        static const uint8_t want[IT_MODES]={9,8,9,12};
        ok=it_ground_build(&ground,place.floor,place.plain,(const uint8_t (*)[2])place.mid,place.rooms,want[mode],som_biomes[itv.land].kind,deal)>=(mode==IT_HUNT?8u:6u)&&
           it_begin(&game,&ground,&it_record,mode,som_party_names[som_pad1_member_in(ram)%3u],itv.pilot!=1u,itv.land,deal);
    }else if(ok)return;
    if(!ok){
        const unsigned other=sbio_quick(itv.seed+itv.land,1u<<itv.land);
        fprintf(stderr,"[som-ai] INTRIGUE no ground in %s, trying %s\n",som_biomes[itv.land].name,som_biomes[other].name);
        itv.land=other;itv.seed=sex_mix(itv.seed,3u,5u);return;
    }
    som_gar_unbench(ram);
    for(unsigned i=0;i<guests;i++){                  /* the regulars take the places the ground has for people */
        uint8_t *e=place.records[i];
        if(i+1u<game.n){e[5]=som_it_kinds[game.seat[i+1u].cls&7u];if(npc_rom_verified)e[3]|=0x80u;
            const unsigned c=it_near_floor(&ground.p,e[2],e[3]&0x7Fu);game.body[i+1u].x=(uint8_t)(c%IT_W);game.body[i+1u].y=(uint8_t)(c/IT_W);}
    }
    place.count=game.n-1u;
    snt_people(&place,patched_rom,SOM_IT_TOWN,itv.origin);
    static SntTown raw;raw=place;
    const int gone=som_place_travel(ram,&place,itv.land,SOM_MODE_INTRIGUE,itv.first,map);
    if(gone<0)itv.deadline=0;
    if(gone<=0)return;
    snt_worker_hurry(0);
    it_place=raw;exp_place=place;it_game=game;it_ground=ground;itv.first=0;itv.phase=ITV_GO;itv.until=frame_number+900ul;itv.shown=1;
    memset(itv.slot,0,sizeof(itv.slot));itv.asking=0;itv.clock=0;itv.lines=it_game.nline;memset(itv.line_at,0,sizeof(itv.line_at));memset(&itv.quit,0,sizeof(itv.quit));
    itv.cost=itv.worst=0;itv.costs=0;itv.boxes=itv.talks=0;journal.top=0;
    fprintf(stderr,"[som-ai] INTRIGUE game %lu: %s in %s, %u people, %u places, %s\n",(unsigned long)it_game.number,it_mode_name[mode],som_biomes[itv.land].name,
            it_game.n,it_ground.p.n,it_level_name[it_game.difficulty+1u]);
}

/* ---- people ---- */
/* Which actor is whom: by the look, then the nearest to where the book has it. */
static unsigned som_it_match(uint8_t *ram){
    unsigned n=0,used=0;
    for(unsigned i=1;i<it_game.n;i++)if(itv.slot[i])used|=1u<<itv.slot[i];
    for(unsigned i=1;i<it_game.n;i++){
        ItBody *b=&it_game.body[i];const unsigned kind=som_it_kinds[it_game.seat[i].cls&7u];
        const uint8_t *o=ram+0xE000u+0x200u*itv.slot[i];
        if(itv.slot[i]&&(o[0]!=1u||o[0x3D]!=kind)){itv.slot[i]=0;b->live=0;b->want=0;}
        if(!itv.slot[i]&&!b->out)for(unsigned s=3;s<12u;s++){
            const uint8_t *a=ram+0xE000u+0x200u*s;
            if(a[0]!=1u||a[0x3D]!=kind||(used>>s&1u))continue;
            itv.slot[i]=(uint8_t)s;itv.fresh[i]=1;used|=1u<<s;break;
        }
        n+=itv.slot[i]!=0;
    }
    return n;
}
static uint8_t *som_it_actor(uint8_t *ram,unsigned seat){
    if(!seat||seat>=it_game.n||!itv.slot[seat])return NULL;
    uint8_t *o=ram+0xE000u+0x200u*itv.slot[seat];
    return o[0]==1u&&o[0x3D]==som_it_kinds[it_game.seat[seat].cls&7u]?o:NULL;
}
static void som_it_people(uint8_t *ram){
    static const uint8_t face[4]={0x00,0x01,0x02,0x82};
    if(frame_number%15ul==0ul)(void)som_it_match(ram);
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int hx=(int)som_word(h+2)/16,hy=(int)som_word(h+4)/16;
    if(!it_game.body[0].out||it_game.phase==IT_PH_END)if(it_floor(&it_ground.p,hx,hy)&&it_ground.far[0][IT_CELL(hx,hy)]!=255u){it_game.body[0].x=(uint8_t)hx;it_game.body[0].y=(uint8_t)hy;}
    it_game.body[0].live=1;
    for(unsigned i=1;i<it_game.n;i++){
        ItBody *b=&it_game.body[i];uint8_t *o=som_it_actor(ram,i);
        if(!o){b->live=0;continue;}
        if(b->out){o[0]=0;itv.slot[i]=0;b->live=0;continue;}                  /* gone from here */
        const int x=(int)som_word(o+2),y=(int)som_word(o+4);const int busy=o[0x0A]||o[0x42];
        b->live=1;
        if(itv.fresh[i]){                            /* the engine puts it where it began: the book knows better */
            itv.fresh[i]=0;
            if(x/16!=b->x||y/16!=b->y){som_put_word(o+2,(uint16_t)(16u*b->x+8u));som_put_word(o+4,(uint16_t)(16u*b->y+8u));}
            continue;}
        if(busy)continue;
        if(x/16!=b->x||y/16!=b->y){
            if(it_floor(&it_ground.p,x/16,y/16)&&it_ground.far[0][IT_CELL(x/16,y/16)]!=255u){b->x=(uint8_t)(x/16);b->y=(uint8_t)(y/16);}
            else{som_put_word(o+2,(uint16_t)(16u*b->x+8u));som_put_word(o+4,(uint16_t)(16u*b->y+8u));}
            continue;}
        if(b->want){
            SomNpcWalk walk={SNT_MAP,itv.slot[i],o[0x3D],(unsigned)x,(unsigned)y,(unsigned)(b->want-1u)&3u,16u};
            const int nx=b->x+it_dx[walk.dir],ny=b->y+it_dy[walk.dir];
            if(!npc_rom_verified||som_npc_walk_refusal(ram,0x20000u,&walk))continue;
            if(nx==(int)it_game.body[0].x&&ny==(int)it_game.body[0].y){b->want=0;continue;}         /* never through the player */
            som_npc_apply_walk(ram,&walk);
            if(o[6])o[6]=(uint8_t)((o[6]&0x80u)|1u);                          /* a stroll: a pixel a frame, a cell a tick */
            if(o[7])o[7]=(uint8_t)((o[7]&0x80u)|1u);
            b->x=(uint8_t)nx;b->y=(uint8_t)ny;b->want=0;b->tries=0;continue;}
        if((b->act==IT_ACT_TALK||it_game.phase==IT_PH_MEET)&&!o[0x1C]){       /* looks at whom it talks to */
            const unsigned w=it_game.phase==IT_PH_MEET?it_game.meet.turn:b->with;
            if(w<it_game.n&&w!=i){const int dx=(int)it_game.body[w].x-b->x,dy=(int)it_game.body[w].y-b->y;if(dx||dy)o[0x10]=face[abs(dx)>abs(dy)?dx>0?2:3:dy>0?1:0];}
        }
    }
}
static int som_it_beside(uint8_t *ram){                                      /* who the hero stands before, or -1 */
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const unsigned f=h[0x10];
    const int fx=f==2u?1:f==0x82u?-1:0,fy=fx?0:f==1u?1:-1;int best=-1,near_=1<<20;
    for(unsigned i=1;i<it_game.n;i++){
        const uint8_t *o=som_it_actor(ram,i);
        if(!o)continue;
        const int dx=(int)som_word(o+2)-(int)som_word(h+2),dy=(int)som_word(o+4)-(int)som_word(h+4),along=dx*fx+dy*fy,across=abs(fx?dy:dx),d=abs(dx)+abs(dy);
        if(along>=-2&&along<=SOM_IT_REACH&&across<=18&&d<near_){near_=d;best=(int)i;}
    }
    return best;
}

/* ---- the blue box ---- */
static int som_it_note(uint8_t *ram){
    static MpInvite note;char text[100];
    if(!it_game.nnote||ram[0xD0])return 0;
    snprintf(text,sizeof(text),"%s",it_game.note[0]);
    if(!mp_note_build(&note,text,0u)){                                        /* too long for the box: never lost */
        fprintf(stderr,"[som-ai] INTRIGUE note too long: %s\n",text);som_overlay_say(&overlay,text,240u);
    }else if(!mp_invite_run(ram,&note,0))return 0;
    fprintf(stderr,"[som-ai] INTRIGUE note: %s\n",text);
    memmove(it_game.note,it_game.note+1,sizeof(it_game.note[0])*(IT_NOTES-1u));it_game.nnote--;itv.boxes++;
    return 1;
}
/* What somebody answers the player goes into the box, not only over the head. */
static void som_it_replies(uint16_t from){
    for(uint16_t k=from;k!=it_game.nline;k++){
        const ItLine *l=&it_game.line[k%IT_LINES];
        if(l->who&&l->who<it_game.n&&l->to==0u)it_note(&it_game,"%s: %s",it_name(&it_game,l->who),l->text);}
}
static void som_it_choose(unsigned act,unsigned arg){
    const uint16_t from=it_game.nline;
    fprintf(stderr,"[som-ai] INTRIGUE the player: act %u arg %u (seat %u, spot %u)\n",act,arg,it_game.talk.seat,it_game.talk.spot);
    it_rules(it_game.mode)->choose(&it_game,&it_ground,act,arg);
    som_it_replies(from);
}
/* The rules' menu for whom or what the player stands before, in the game's own box. */
static int som_it_menu(uint8_t *ram){
    const char *label[4];
    memset(&itv.menu,0,sizeof(itv.menu));
    if(!it_rules(it_game.mode)->menu(&it_game,&it_ground,&itv.menu)||!itv.menu.n){it_game.talk.seat=it_game.talk.spot=IT_NOWHERE;return 0;}
    if(itv.menu.n==1u&&it_game.talk.seat==IT_NOWHERE){som_it_choose(itv.menu.act[0],itv.menu.arg[0]);return 1;}      /* one thing to do: done */
    for(unsigned i=0;i<4u;i++)label[i]=itv.menu.label[i];
    if(!mp_menu_build(&itv.box,itv.menu.text,label,itv.menu.n)){
        fprintf(stderr,"[som-ai] INTRIGUE menu too long: %s\n",itv.menu.text);it_game.talk.seat=it_game.talk.spot=IT_NOWHERE;return 0;}
    if(!mp_invite_run(ram,&itv.box.v,0))return 0;
    itv.asking=1;itv.chosen=0;itv.busy_was=0;itv.talks++;return 1;
}
static void som_it_answer(uint8_t *ram){
    const int k=mp_menu_answer(ram,&itv.box);
    if(k>=0&&!itv.chosen)itv.chosen=(uint8_t)(k+1);                          /* the first reading counts: the pointer runs on */
    if(ram[0xD0]){itv.busy_was=1;return;}
    if(!itv.busy_was&&!itv.chosen)return;
    itv.asking=0;itv.b_was=1;
    if(!itv.chosen||itv.chosen>itv.menu.n){it_game.talk.seat=it_game.talk.spot=IT_NOWHERE;it_game.talk.page=0;return;}
    som_it_choose(itv.menu.act[itv.chosen-1u],itv.menu.arg[itv.chosen-1u]);
    if(it_game.talk.seat!=IT_NOWHERE||it_game.talk.spot!=IT_NOWHERE)itv.asking=2;       /* another page follows */
}

/* ---- the visit ---- */
static void som_it_over(void){
    const unsigned gp=it_settle(&it_record,&it_game);
    som_it_record_save();
    fprintf(stderr,"[som-ai] INTRIGUE game %lu over: %s, %s, grade %u, %u GP; %lu ticks, %lu acts, %lu talks, %lu lines, %lu boxes; %.3f ms a frame, worst %.3f\n",
            (unsigned long)it_game.number,it_ending_name(it_game.mode,it_ending(&it_game)),it_game.end.won?"won":"not won",it_game.end.grade,gp,(unsigned long)it_game.tick,
            (unsigned long)it_game.stats.use,(unsigned long)it_game.stats.talk,(unsigned long)it_game.stats.said,itv.boxes,itv.costs?itv.cost/(double)itv.costs:0.0,itv.worst);
    if(it_game.end.won){
        static const char *const known_as[IT_MODES]={"the Court","the Guild","the Mystery","the Hunt"};
        som_soc_news(SC_GAME,0,known_as[it_game.mode%IT_MODES],"",itv.origin);}
    char say[90];snprintf(say,sizeof(say),"%s|%u GP",it_game.end.won?it_game.end.grade>=3u?"Splendid!":"You did it!":"Not this time",gp);
    som_overlay_say(&overlay,say,240u);
}
static void som_it_play(uint8_t *ram){
    if(itv.asking==1u){som_it_answer(ram);return;}
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;     /* a box or a ring: the world waits */
    som_place_keep(ram);
    if(itv.asking==2u){itv.asking=0;if(!som_it_menu(ram))itv.asking=0;return;}
    som_it_people(ram);
    if(som_it_note(ram))return;
    if(it_game.phase==IT_PH_END){som_it_over();itv.phase=ITV_PAY;itv.until=frame_number+240ul;return;}
    const double t0=test_enabled?snt_now_ms():0;const unsigned steps=itv.pace?itv.pace:1u;
    for(unsigned k=0;k<steps&&!it_game.nnote;k++)it_part(&it_game,&it_ground,itv.clock++);
    if(t0){const double ms=(snt_now_ms()-t0)/steps;itv.cost+=ms;itv.costs++;if(ms>itv.worst)itv.worst=ms;}
    for(;itv.lines!=it_game.nline;itv.lines++){
        const ItLine *l=&it_game.line[itv.lines%IT_LINES];itv.line_at[itv.lines%IT_LINES]=frame_number;
        if(test_enabled)fprintf(stderr,"[som-ai] INTRIGUE %s: %s\n",it_name(&it_game,l->who),l->text);}
    const unsigned b=(som_intro_physical_buttons()|itv.sim)&(1u<<RETRO_DEVICE_ID_JOYPAD_B),pressed=b&&!itv.b_was;itv.b_was=b!=0;
    if(!pressed||(it_game.body[0].act==IT_ACT_USE&&it_game.body[0].left))return;
    const int who=som_it_beside(ram);const unsigned cell=IT_CELL(it_game.body[0].x,it_game.body[0].y),spot=it_spot_at(&it_ground,cell);
    it_game.talk.page=0;it_game.talk.seat=who>0?(uint8_t)who:IT_NOWHERE;it_game.talk.spot=who>0?IT_NOWHERE:(uint8_t)spot;
    if(who<=0&&(spot==IT_NOWHERE||it_game.phase!=IT_PH_PLAY)){it_game.talk.spot=IT_NOWHERE;return;}
    if(who>0&&it_game.body[who].act!=IT_ACT_USE){it_game.body[who].act=IT_ACT_TALK;it_game.body[who].with=0;it_game.body[who].left=12;}
    (void)som_it_menu(ram);
}
static void som_it_frame(void){
    uint8_t *ram=som_live_wram();
    if(!itv.phase||!ram)return;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    if(itv.phase==ITV_WANTED||itv.phase==ITV_ANSWER){
        if(map!=itv.origin||(itv.phase==ITV_WANTED&&frame_number>itv.until)){som_it_close(NULL);return;}
        if(itv.phase==ITV_ANSWER){if(som_exp_answered(ram))som_it_page_answer(ram);return;}
        som_it_record_load();
        if(som_overlay_field()&&!ram[0xD0]&&!ram[0xFF]&&!ram[0xF1]&&!ram[0x52]&&ram[0x7D]!=1u&&!som_manual_disciplines&&som_it_page(ram))itv.phase=ITV_ANSWER;
        return;
    }
    if(itv.phase==ITV_MAKE){som_it_make(ram);return;}
    if(!som_mode_is(&mode_state,SOM_MODE_INTRIGUE)){                         /* home, or never arrived */
        fprintf(stderr,"[som-ai] INTRIGUE visit over (%s)\n",som_mode_end_names[mode_state.ended<=SOM_MODE_END_FAILED?mode_state.ended:0]);
        som_it_close(ram);return;
    }
    if(itv.phase==ITV_ASK_ANSWER){
        if(!som_exp_answered(ram))return;
        if(expedition.chosen==0){if(som_it_again)som_it_again--;itv.phase=ITV_MAKE;itv.land=SBIO_NONE;itv.seed=sex_mix(itv.seed,it_record.next,9u);itv.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;}
        else itv.phase=ITV_HOME;
        return;
    }
    if(map!=SNT_MAP)return;
    if(itv.phase<=ITV_ASK&&ram[0xE4]==1u&&(gar.benched&6u))som_gar_bench(ram,gar.benched&6u);     /* the game may bring them back */
    if(itv.phase==ITV_PLAY){
        const unsigned both=(1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
        const int leaves=!itv.asking&&som_quit_frame(&itv.quit,ram,"Leave the game? It will not count.");
        if(leaves||(som_intro_physical_buttons()&both)==both){
            itv.left=1;itv.phase=ITV_HOME;it_record.left++;if(it_record.next<it_game.number)it_record.next=it_game.number;som_it_record_save();
            fprintf(stderr,"[som-ai] INTRIGUE game %lu left\n",(unsigned long)it_game.number);return;
        }
        if(itv.quit.stage==2u)return;
        som_it_play(ram);return;
    }
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;
    if(itv.phase==ITV_GO){
        if(mode_state.phase!=SOM_MODE_ACTIVE||som_clone_pending)return;
        som_gar_bench(ram,7u&~(1u<<(som_pad1_member_in(ram)%3u)));
        const unsigned n=som_it_match(ram);
        fprintf(stderr,"[som-ai] INTRIGUE the game begins: %u of %u people in the picture\n",n,it_game.n-1u);
        som_overlay_say(&overlay,"B talks and works|START to leave, SELECT journal",240u);
        itv.phase=ITV_PLAY;itv.b_was=1;
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const unsigned at=IT_CELL(som_word(h+2)/16u%IT_W,som_word(h+4)/16u%IT_H);
        if(!(it_place.plain[at>>3]>>(at&7u)&1u)&&!itv.pilot){itv.goal=IT_SEATS;itv.pilot=3u;itv.until=frame_number+400ul;}      /* arrived under the front wall: in they come */
        return;
    }
    if(frame_number<itv.until&&itv.phase!=ITV_HOME)return;
    if(itv.phase==ITV_PAY){
        if(it_record.owed){
            const uint8_t pay[4]={0x36,(uint8_t)it_record.owed,(uint8_t)(it_record.owed>>8),0x00};
            if(!som_arena_script(ram,pay,4u))return;
            fprintf(stderr,"[som-ai] INTRIGUE paid %lu GP\n",(unsigned long)it_record.owed);
            it_record.owed=0;som_it_record_save();
        }
        itv.phase=ITV_ASK;
    }else if(itv.phase==ITV_ASK){
        static const char *const label[2]={"Again","Home"};
        if(som_exp_ask(ram,"That was a good game. Another one?",label,2u))itv.phase=ITV_ASK_ANSWER;
    }else if(itv.phase==ITV_HOME){
        som_gar_unbench(ram);
        if(!som_arena_go(ram,som_mode_way_out(&mode_state),0))return;
        gar.benched=0;
        const unsigned act=som_mode_end(&mode_state,SOM_MODE_END_NORMAL,(uint32_t)frame_number);
        som_mode_apply(&mode_state,act,ram);som_mode_log("leaving");
        som_arena_say(itv.left?"The others play on without you":"Good night, and good luck");
        itv.phase=ITV_OUT;
    }
}

/* ---- save states ----
 * The game, the ground and the place itself: the map's data is in the ROM
 * image, which no state holds. */
typedef struct {
    char magic[8];uint32_t size,land,seed,benched,song;uint16_t bench_hp[3],origin;uint8_t bench_mp[3],phase,left;
    uint32_t clock;uint8_t game[IT_SAVE_SIZE];SntTown place;uint32_t sum;
} SomItState;
static int som_it_savable(void){return itv.phase==ITV_PLAY&&som_mode_is(&mode_state,SOM_MODE_INTRIGUE)&&mode_state.phase==SOM_MODE_ACTIVE&&!som_clone_pending;}
static size_t som_it_state_size(void){return som_it_savable()?sizeof(SomItState):0u;}
static size_t som_it_state_write(uint8_t *out,size_t cap){
    static SomItState t;
    if(cap<sizeof(t))return 0;
    memset(&t,0,sizeof(t));memcpy(t.magic,"SOMINTR1",8);t.size=sizeof(t);t.land=itv.land;t.seed=itv.seed;t.benched=gar.benched;t.song=snt_song_before;t.origin=(uint16_t)itv.origin;
    for(unsigned i=0;i<3u;i++){t.bench_hp[i]=gar.bench_hp[i];t.bench_mp[i]=(uint8_t)gar.bench_mp[i];}
    t.phase=(uint8_t)itv.phase;t.clock=itv.clock;t.place=it_place;
    it_game.talk.seat=it_game.talk.spot=itv.asking?it_game.talk.spot:IT_NOWHERE;
    if(!it_save(&it_game,&it_ground,t.game,sizeof(t.game)))return 0;
    t.sum=it_sum((const uint8_t*)&t,offsetof(SomItState,sum));memcpy(out,&t,sizeof(t));return sizeof(t);
}
/* After the state's memory and mode record are in place. 1: the game goes on. */
static int som_it_state_read(const uint8_t *in,size_t n){
    static SomItState t;size_t size=0;uint8_t *live=backend_rom?backend_rom(&size):NULL;
    som_it_close(NULL);
    if(!som_mode_is(&mode_state,SOM_MODE_INTRIGUE))return 0;
    int ok=in&&n==sizeof(t);
    if(ok){memcpy(&t,in,sizeof(t));ok=!memcmp(t.magic,"SOMINTR1",8)&&t.size==sizeof(t)&&t.sum==it_sum((const uint8_t*)&t,offsetof(SomItState,sum))&&t.land<SBIO_COUNT&&t.place.count<=SNT_MAX;}
    if(ok)ok=it_load(&it_game,&it_ground,t.game,sizeof(t.game));
    if(ok)ok=snt_space(live,size,native_town_installed)&&snt_space(patched_rom,som_rom_size,native_town_installed);
    som_exp_reset();som_gar_reset();som_spy_reset();
    if(!ok){                                          /* the mode without its game: only the way home is left */
        fprintf(stderr,"[som-ai] INTRIGUE state unreadable: the party goes home\n");
        itv.phase=ITV_HOME;itv.left=1;return 0;}
    it_place=t.place;exp_place=t.place;snt_put_lit_place(live,&exp_place,t.land,1);if(t.song)snt_song_before=(uint8_t)t.song;
    itv.phase=ITV_PLAY;itv.mode=it_game.mode;itv.land=t.land;itv.seed=t.seed;itv.origin=t.origin;itv.clock=t.clock;itv.lines=it_game.nline;itv.b_was=1;itv.shown=1;
    gar.benched=t.benched;for(unsigned i=0;i<3u;i++){gar.bench_hp[i]=t.bench_hp[i];gar.bench_mp[i]=t.bench_mp[i];}
    som_it_record_load();
    fprintf(stderr,"[som-ai] INTRIGUE game %lu goes on from the state: %s, tick %lu\n",(unsigned long)it_game.number,it_mode_name[it_game.mode],(unsigned long)it_game.tick);
    return 1;
}

/* ---- the picture ---- */
static int som_it_drawn(const uint8_t *ram){return itv.phase==ITV_PLAY&&som_it_on(ram)&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu;}
/* What stands at a place, from the game's own world objects. */
static unsigned som_it_prop(unsigned spot,unsigned *flags){
    *flags=0;
    if(it_game.mode==IT_HUNT){
        const ThHunt *h=&it_game.u.th;
        if(!spot||spot==h->pub.lever){*flags=!spot||h->pub.lever_down?SOM_OBJF_LIT:0u;return SOM_OBJ_KIND_TORCH;}
        if(h->own[0].open[spot])*flags=SOM_OBJF_OPEN;
        return SOM_OBJ_KIND_CHEST;}
    if(!spot){*flags=SOM_OBJF_LIT;return SOM_OBJ_KIND_CAMPFIRE;}
    if(it_game.mode==IT_GUILD){*flags=it_game.u.gd.pub.broken[spot]?0u:SOM_OBJF_LIT;return spot&1u?SOM_OBJ_KIND_LANTERN:SOM_OBJ_KIND_TORCH;}      /* a broken post is a dark one */
    static const uint8_t thing[6]={SOM_OBJ_KIND_CRATE,SOM_OBJ_KIND_BARREL,SOM_OBJ_KIND_BAG,SOM_OBJ_KIND_CHEST,SOM_OBJ_KIND_FIREWOOD,SOM_OBJ_KIND_CRATE};
    return thing[(it_ground.p.spot[spot].name+spot)%6u];
}
static void som_it_props(uint8_t *frame,unsigned width,unsigned height,size_t pitch,const uint8_t *depth,unsigned depth_pitch){
    const uint8_t *ram=som_live_wram();
    if(!som_it_drawn(ram))return;
    SomFxTarget t={frame,width,height,pitch,pixel_format,width>=512u?2u:1u,height>=400u?2u:1u,depth,depth_pitch,NULL,0,0};
    const uint8_t *hero=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const unsigned layer=hero[0x0B]&0x80u?1u:0u,cam=layer?0xACu:0xA8u;
    for(unsigned k=0;k<it_ground.p.n+(it_game.mode==IT_GUILD?it_game.n:0u);k++){
        SomWorldObject o;memset(&o,0,sizeof(o));unsigned flags=0,spot=k;
        if(k>=it_ground.p.n){                         /* somebody was struck down here, and nobody has come by yet */
            const unsigned who=k-it_ground.p.n;if(!it_game.u.gd.body[who])continue;
            spot=it_game.u.gd.body[who]-1u;if(spot>=it_ground.p.n)continue;
            o.kind=SOM_OBJ_KIND_BAG;
        }else o.kind=(uint8_t)som_it_prop(spot,&flags);
        o.id=1;o.state=SOM_OBJ_INTACT;o.map=SNT_MAP;o.layer=(uint8_t)layer;o.flags=(uint8_t)flags;
        o.x=16*(int)it_ground.p.spot[spot].x+8+(k>=it_ground.p.n?14:0);o.y=16*(int)it_ground.p.spot[spot].y-2;
        const int fx=(int)(int16_t)(uint16_t)(o.x-(int32_t)som_word(ram+cam)),fy=(int)(int16_t)(uint16_t)(o.y-(int32_t)som_word(ram+cam+2u));
        if(fx<-32||fy<-8||fx>(int)(width/t.sx)+32||fy>(int)(height/t.sy)+80)continue;
        const SomObjArt *art=som_world_art_of(&o);
        if(!art->ready)continue;
        SomFxBox front[SOM_OBJ_ACTORS];unsigned fronts=0;
        for(unsigned a=0;a<SOM_OBJ_ACTORS;a++){
            const uint8_t *p=ram+0xE000u+0x200u*a;if(p[0]!=1u)continue;
            const int ay=(int)(int16_t)(uint16_t)(som_word(p+4)-som_word(ram+cam+2u)),ax=(int)(int16_t)(uint16_t)(som_word(p+2)-som_word(ram+cam));
            if(ay<=fy||ay-48>fy||ax<fx-48||ax>fx+48)continue;
            front[fronts++]=(SomFxBox){ax-16,ay-44,ax+16,ay+8};}
        t.front=front;t.fronts=fronts;som_fx_draw_object(&t,art,&o,fx,fy,frame_number);
    }
}
/* A place that matters to the player glows; a broken one flickers red. */
static void som_it_lights(const uint8_t *ram,int ox,int oy){
    if(!som_it_drawn(ram))return;
    const unsigned beat=(unsigned)(frame_number%96ul),swell=beat<48u?beat:96u-beat,fire=itv.land==SBIO_SNOW||itv.land==SBIO_ICECAVE?25u:100u;      /* on snow a little is much */
    for(unsigned i=0;i<it_ground.p.n;i++){
        unsigned look=0;(void)it_rules(it_game.mode)->mark(&it_game,&it_ground,i,&look);unsigned flags=0;const unsigned prop=som_it_prop(i,&flags);
        const int x=ox+16*(int)it_ground.p.spot[i].x+8,y=oy+16*(int)it_ground.p.spot[i].y-4;
        if(look==1u)som_light_add(&light_scene,x,y,34+(int)swell/6,(230u+swell*2u)*fire/100u,(185u+swell*2u)*fire/100u,60u*fire/100u);
        else if(look==3u)som_light_add(&light_scene,x,y,36,frame_number%32ul<18ul?330u:150u,40u,30u);
        else if((flags&SOM_OBJF_LIT)&&prop!=SOM_OBJ_KIND_CHEST)som_light_add(&light_scene,x,y,prop==SOM_OBJ_KIND_CAMPFIRE?52:30,170u*fire/100u,125u*fire/100u,70u*fire/100u);
    }
}
static void som_it_view(uint8_t *ram,int look,unsigned width,unsigned height,size_t pitch){
    int hx,hy;
    if(!som_it_drawn(ram)||ram[0xD0]||ram[0x7D]==1u||!som_hero_screen(&hx,&hy))return;
    const uint32_t pale=som_overlay_color(pixel_format,190,205,255),gold=som_overlay_color(pixel_format,255,223,143),white=som_overlay_color(pixel_format,255,255,255),red=som_overlay_color(pixel_format,255,130,110);
    const uint8_t *boy=ram+0xE000u;const int ox=hx-(int)som_word(boy+2),oy=hy-(int)som_word(boy+4),near_=som_it_beside(ram);
    char line[96];
    if(it_game.phase==IT_PH_MEET&&it_game.meet.step==IT_M_GATHER)snprintf(line,sizeof(line),"Everybody to the %s",it_spot_name(&it_ground.p,0));
    else it_rules(it_game.mode)->status(&it_game,&it_ground,line,sizeof(line));
    if(it_game.body[0].act==IT_ACT_USE&&it_game.body[0].left)snprintf(line,sizeof(line),"Working%.*s",(int)(1u+frame_number/20ul%3ul),"...");
    som_overlay_label(overlay_frame,width,height,pitch,pixel_format,line,128,3,1,pale);
    /* speech first: it has its place, the names go round it */
    unsigned bubbles=0;
    for(uint16_t k=it_game.nline;k&&bubbles<3u&&(uint16_t)(it_game.nline-k)<8u;k--){
        const ItLine *l=&it_game.line[(k-1u)%IT_LINES];const unsigned long at=itv.line_at[(k-1u)%IT_LINES];int x,y;unsigned slot;
        if(!at||frame_number>at+SOM_IT_SPEECH||l->who>=it_game.n)continue;
        int newer=0;for(uint16_t j=k;j!=it_game.nline;j++)newer|=it_game.line[j%IT_LINES].who==l->who;       /* one at a time from each */
        if(newer)continue;
        slot=l->who?itv.slot[l->who]:som_pad1_member_in(ram)%3u;
        if((l->who&&!slot)||!som_talker_at(ram,slot,&x,&y)||!som_look_point(look,&x,&y)||x<0||x>256||y<0||y>200)continue;
        bubbles+=(unsigned)som_bubble(width,height,pitch,l->text,x,y,24u,som_overlay_color(pixel_format,36,30,58),white);
    }
    for(unsigned i=1;i<it_game.n;i++){
        const uint8_t *o=som_it_actor(ram,i);
        if(!o)continue;
        const char *name=it_name(&it_game,i);int x=ox+(int)som_word(o+2),y=oy+(int)som_word(o+4)-40;
        if(!som_look_point(look,&x,&y)||y<14)continue;
        const int half=2*(int)strlen(name);int hidden=0;
        for(unsigned b=0;b<bubble_n;b++)hidden|=x-half<bubble_at[b].x+bubble_at[b].w&&x+half>bubble_at[b].x&&y<bubble_at[b].y+bubble_at[b].h&&y+6>bubble_at[b].y;
        if(!hidden)som_tiny_label(overlay_frame,width,height,pitch,pixel_format,name,x-half,y,60u,(int)i==near_?white:gold);
    }
    const unsigned here=near_>0?IT_NOWHERE:it_spot_at(&it_ground,IT_CELL(it_game.body[0].x,it_game.body[0].y));
    if(here<it_ground.p.n){
        unsigned mark=0;const char *name=it_rules(it_game.mode)->mark(&it_game,&it_ground,here,&mark);
        int x=ox+16*(int)it_ground.p.spot[here].x+8,y=oy+16*(int)it_ground.p.spot[here].y+10;
        if(som_look_point(look,&x,&y)&&y<206&&y>=14)som_tiny_label(overlay_frame,width,height,pitch,pixel_format,name,x-2*(int)strlen(name),y,60u,mark==3u?red:mark==2u?pale:white);
    }
}
/* The JOURNAL page while a game of these runs, and after it. */
static int som_it_journals(void){return itv.shown&&it_game.n&&!town.active;}
/* It is read, scrolled and closed; at home again Y turns back to Shadows. */
static uint16_t som_it_journal_keys(uint16_t pressed){
    if(!som_it_journals())return pressed;
    if(som_it_read_at==frame_number)return 0;
    if(!som_it_active()&&pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_Y)){itv.shown=0;journal.top=0;return 0;}
    if(som_it_active()&&pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_SELECT))return 1u<<RETRO_DEVICE_ID_JOYPAD_A;      /* opened with it, closed with it */
    return (uint16_t)(pressed&((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_A)));
}
static int som_it_reads(const uint8_t *ram){return itv.phase==ITV_PLAY&&!itv.asking&&som_it_on(ram)&&!ram[0xD0]&&!ram[0xFF]&&!ram[0xF1]&&!ram[0x52]&&ram[0x7D]!=1u;}
typedef struct {char (*all)[MP_UI_COLS+1u];uint8_t *ink;unsigned n;} SomItRows;
static void som_it_row(void *x,unsigned ink,const char *text){
    static const uint8_t inks[6]={MP_INK_TITLE,MP_INK_TEXT,MP_INK_DIM,MP_INK_GOOD,MP_INK_BAD,MP_INK_NOTE};
    SomItRows *r=x;mp_journal_row(r->all,r->ink,&r->n,inks[ink%6u],text);
}
static unsigned som_it_journal_lines(char out[MP_UI_LINES][MP_UI_COLS+1u],uint8_t *ink){
    static char all[MP_JOURNAL_ROWS][MP_UI_COLS+1u];static uint8_t inks[MP_JOURNAL_ROWS];
    SomItRows r={all,inks,0};char t[100];unsigned k=0;
    it_rules(it_game.mode)->journal(&it_game,&it_ground,som_it_row,&r);
    som_it_row(&r,IT_INK_TITLE,"Heard last:");
    for(uint16_t j=it_game.nline;j&&(uint16_t)(it_game.nline-j)<10u;j--){const ItLine *l=&it_game.line[(j-1u)%IT_LINES];snprintf(t,sizeof(t),"%s: %s",it_name(&it_game,l->who),l->text);som_it_row(&r,IT_INK_DIM,t);}
    snprintf(t,sizeof(t),"Played %lu, won %lu",(unsigned long)it_record.played[it_game.mode],(unsigned long)it_record.won[it_game.mode]);som_it_row(&r,IT_INK_DIM,t);
    const unsigned rows=MP_UI_LINES-2u;
    snprintf(out[k],MP_UI_COLS+1u,"%s",it_mode_name[it_game.mode]);ink[k++]=MP_INK_TITLE;
    if(journal.top+rows>r.n)journal.top=(uint16_t)(r.n>rows?r.n-rows:0u);
    for(unsigned i=journal.top;i<r.n&&k<MP_UI_LINES-1u;i++){memcpy(out[k],all[i],MP_UI_COLS+1u);ink[k++]=inks[i];}
    while(k<MP_UI_LINES-1u){snprintf(out[k],MP_UI_COLS+1u," ");ink[k++]=MP_INK_DIM;}
    snprintf(out[k],MP_UI_COLS+1u,som_it_active()?"Up/Down scroll  A close":"Up/Down  A close  Y Shadows");ink[k++]=MP_INK_DIM;
    return k;
}

/* ---- tests ---- */
/* The test player. 1: the rules' own mind plays seat 0, with the hero's real
 * legs. 2: hands: walks up to people and places, presses B, picks answers by
 * a dice, as somebody who does not know the game. */
static int som_it_piloted(void){return itv.pilot&&itv.phase>=ITV_GO;}
static uint16_t som_it_pilot(void){
    uint8_t *ram=som_live_wram();itv.sim=0;
    if(!ram||!som_it_piloted())return 0;
    const uint16_t B=1u<<RETRO_DEVICE_ID_JOYPAD_B,R=1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT;const unsigned beat=(unsigned)(frame_number%64ul);
    static uint32_t dice=77u;
    static unsigned long shut;                       /* asked many times a frame */
    if(!ram[0xD0])shut=frame_number;
    else if(itv.pilot==3u&&itv.until)itv.until=frame_number+400ul;             /* the walk in waits for the opening words */
    const unsigned open=(unsigned)(frame_number-shut);
    if(ram[0xD0]){
        if(itv.asking||itv.phase==ITV_ASK_ANSWER){                            /* a menu: now and then one to the right, then B */
            const unsigned beat=open%200u<136u?64u:open%200u-136u;            /* once the words stand */
            if(!beat)dice=dice*1664525u+1013904223u;
            const unsigned right=itv.phase==ITV_ASK_ANSWER?(som_it_again?0u:1u):dice>>13&3u;
            for(unsigned k=0;k<right;k++)if(beat>=8u+10u*k&&beat<11u+10u*k)return R;
            return beat>=44u&&beat<47u?B:0u;}
        return frame_number%40ul<3ul?B:0u;}
    if(itv.phase!=ITV_PLAY||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP||it_game.phase==IT_PH_END||som_manual_disciplines)return 0;
    const ItBody *b=&it_game.body[0];unsigned at=IT_NOWHERE,who=IT_NOWHERE;
    if(itv.pilot==3u){                                                        /* one walk, and there it stands */
        if(itv.until&&frame_number>itv.until){itv.pilot=0;return 0;}
        if(itv.goal<IT_SEATS)who=itv.goal;else at=itv.goal-IT_SEATS;
        if(who<it_game.n&&som_it_beside(ram)==(int)who&&!itv.asking){it_game.body[who].act=IT_ACT_WAIT;it_game.body[who].left=60;itv.pilot=0;return 0;}
        if(at<it_ground.p.n&&it_spot_at(&it_ground,IT_CELL(b->x,b->y))==at&&it_ground.far[at][IT_CELL(b->x,b->y)]<2u){itv.pilot=0;return 0;}
    }else if(itv.pilot==1u){
        if(b->act==IT_ACT_GO)at=b->to;else if(b->act==IT_ACT_SEEK)who=b->with;else return 0;
    }else{
        if(b->act==IT_ACT_USE&&b->left)return 0;
        static unsigned long turn;static unsigned goal;
        if(frame_number>turn){turn=frame_number+420ul;dice=dice*1664525u+1013904223u;goal=dice>>9;}
        if(it_game.phase==IT_PH_MEET||goal%5u<3u){who=1u+goal/7u%(it_game.n-1u);if(!som_it_actor(ram,who)){who=IT_NOWHERE;at=0;}}else at=goal/7u%it_ground.p.n;
    }
    int gx,gy;
    if(who<it_game.n){gx=16*(int)it_game.body[who].x+8;gy=16*(int)it_game.body[who].y+8;}
    else if(at<it_ground.p.n){gx=16*(int)it_ground.p.spot[at].x+8;gy=16*(int)it_ground.p.spot[at].y+8;}
    else return 0;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const int dx=gx-(int)som_word(h+2),dy=gy-(int)som_word(h+4);
    if(itv.pilot==2u&&abs(dx)+abs(dy)<(who<it_game.n?26:14)){
        if(beat<4u)return abs(dx)>abs(dy)?dx>0?R:1u<<RETRO_DEVICE_ID_JOYPAD_LEFT:dy>0?1u<<RETRO_DEVICE_ID_JOYPAD_DOWN:1u<<RETRO_DEVICE_ID_JOYPAD_UP;
        if(beat>=20u&&beat<24u){itv.sim=B;return B;}
        return 0;}
    return som_pilot_buttons(ram,gx,gy,0);
}
/* intrigue MODE SEED [LAND] / intrigue_menu / intrigue_pilot on|hands|off /
 * intrigue_pace N / intrigue_again N / intrigue_set MODE PEOPLE LENGTH LEVEL TWIST /
 * intrigue_to PLACE / intrigue_beside SEAT / intrigue_info / intrigue_end / intrigue_reload */
static int som_it_command(const char *command){
    uint8_t *ram=som_live_wram();char mode[16]="",land[32]="";unsigned v,a,b,c,d;
    if(!ram||!on_turbo)return 0;
    if(!strncmp(command,"intrigue_pilot",14)){itv.pilot=strstr(command,"off")?0:strstr(command,"hands")?2u:1u;return 1;}
    if(sscanf(command,"intrigue_pace %u",&v)==1){itv.pace=v>32u?32u:v;return 1;}
    if(sscanf(command,"intrigue_again %u",&v)==1){som_it_again=v;return 1;}
    if(!strcmp(command,"intrigue_menu")){som_it_ask(ram,"Trader",MP_NONE,(uint32_t)frame_number);return itv.phase==ITV_WANTED;}
    if(!strcmp(command,"intrigue_reload")){it_record_ready=0;som_it_record_load();return 1;}
    if(sscanf(command,"intrigue_set %15s %u %u %u %u",mode,&a,&b,&c,&d)==5){
        som_it_record_load();for(unsigned m=0;m<IT_MODES;m++)if(!strcmp(mode,it_mode_word[m])){ItConfig *q=&it_record.cfg[m];q->people=(uint8_t)(a<5u?5u:a>9u?9u:a);q->length=(uint8_t)(b%IT_LENGTHS);q->level=(uint8_t)(c%IT_LEVELS);q->twist=(uint8_t)(d&1u);return 1;}
        return 0;}
    if((sscanf(command,"intrigue_to %u",&v)==1||(sscanf(command,"intrigue_beside %u",&v)==1&&(v+=1000u)))&&itv.phase==ITV_PLAY){   /* the hero walks there by himself */
        const int seat=v>=1000u;v%=1000u;if(seat?!v||v>=it_game.n:v>=it_ground.p.n)return 0;
        itv.goal=seat?v:IT_SEATS+v;itv.pilot=3u;itv.until=0;return 1;}
    if(!strcmp(command,"intrigue_end")&&itv.phase==ITV_PLAY){it_over(&it_game,0,1u,2u,100u);return 1;}
    if(!strcmp(command,"intrigue_info")){
        som_it_record_load();unsigned live=0;for(unsigned i=1;i<it_game.n;i++)live+=itv.slot[i]!=0;
        fprintf(stderr,"[som-ai] INTRIGUE info: phase %u, game %lu %s, tick %lu of %lu, step %u, %u of %u actors, owed %lu, next %lu, played %lu/%lu/%lu/%lu, left %lu, boxes %lu, talks %lu, benched %u\n",itv.phase,(unsigned long)it_game.number,
                it_mode_word[it_game.mode],(unsigned long)it_game.tick,(unsigned long)it_game.limit,it_game.phase,live,it_game.n?it_game.n-1u:0u,(unsigned long)it_record.owed,(unsigned long)it_record.next,
                (unsigned long)it_record.played[0],(unsigned long)it_record.played[1],(unsigned long)it_record.played[2],(unsigned long)it_record.played[3],(unsigned long)it_record.left,itv.boxes,itv.talks,gar.benched);
        for(unsigned i=0;itv.phase>=ITV_GO&&i<it_game.n;i++){const ItBody *q=&it_game.body[i];const uint8_t *o=ram+0xE000u+0x200u*(i?itv.slot[i]:0u);
            fprintf(stderr,"[som-ai] INTRIGUE info %s at %u,%u act %u to %u with %u left %u tries %u out %u, actor %u at %u,%u\n",it_name(&it_game,i),q->x,q->y,q->act,q->to,q->with,q->left,q->tries,q->out,itv.slot[i],som_word(o+2)/16u,som_word(o+4)/16u);}
        return 1;}
    if(sscanf(command,"intrigue %15s %u %31s",mode,&v,land)>=2)for(unsigned m=0;m<IT_MODES;m++)if(!strcmp(mode,it_mode_word[m])){som_it_close(NULL);return som_it_start(ram,m,v,sbio_find(land));}
    return 0;
}
