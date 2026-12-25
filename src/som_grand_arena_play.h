/* The Grand Arena in the game: included once by som_ai_proxy.c, after the
 * Expedition, whose helpers for a generated place (worker, travel, menus,
 * dangers of the land, pilot) it shares. The rules, fighters, ratings and the
 * book are in som_grand_arena.h; a named fighter is a general's stand-in, so
 * it fights with the generals' disciplines and the enemy tactics of its rank.
 *
 * A visit: Watts' menu -> a place is made -> travel -> match -> settled in
 * the book, once -> menu -> next match or home. HP, MP and the item ring are
 * those of the entry again when the party leaves (mode policy "lists"). */
#include "som_lab_pilot.h"
enum {GAR_OFF,GAR_MENU,GAR_MENU_ANSWER,GAR_MAKE,GAR_GO,GAR_INTRO,GAR_CALL,GAR_COME,GAR_FIGHT,GAR_BREAK,GAR_RESULT,GAR_PAY,GAR_AFTER,
      GAR_AFTER_ANSWER,GAR_HOME,GAR_OUT,GAR_HUB_MAKE,GAR_HUB_GO,GAR_HUB,GAR_HUB_ANSWER};      /* the castle: som_arena_hub_play.h */
#define SOM_GAR_BOOK_FILE "/home/apps/retroarch/cores/experimental/som_arena_book.txt"
#define SOM_GAR_ROUND_FRAMES 10800ul     /* three minutes, then the healthier side has it */
#define SOM_GAR_NOBODY 0xFFu
static struct {
    unsigned phase,origin,menu;unsigned long until;double deadline;
    SgaMatch m;SgaOutcome out;SgaSettled got;
    unsigned hero,benched,round,won,lost,stage,foes,met,gone,calls,named,played;
    uint8_t species[SGA_MAX_FOES],who[SGA_MAX_FOES],state[SGA_MAX_FOES],slot[SGA_MAX_FOES],spot[SGA_MAX_FOES][2],yielded;
    uint16_t hp[SGA_MAX_FOES],max[SGA_MAX_FOES],guard[SGA_MAX_FOES];uint8_t evade[SGA_MAX_FOES],form[SGA_MAX_FOES],power[SGA_MAX_FOES];   /* as fitted */
    uint16_t bench_hp[3],bench_mp[3];uint8_t boy_down;
    unsigned long began;uint32_t cursor;uint8_t greet,cheered,round_result,leaving,first;
    uint8_t purse[SGA_MAX_FOES][5];      /* species + 1, experience and gold as the game has them */
    unsigned kind;int better;
    /* tag battle */
    unsigned stray[3],select,tag,fallen,rest,changes;uint8_t tag_from,tag_to,tag_down;uint16_t tag_hp;unsigned long tag_at,tagged,foe_tagged;
    /* free for all */
    uint8_t rival[SGA_MAX_FOES],by_foe[SGA_MAX_FOES];unsigned long choose[SGA_MAX_FOES],struck[SGA_MAX_FOES];unsigned brawl;
    /* faction war */
    SgaWar war;uint8_t banner[2];unsigned long fell[SGA_MAX_FOES];
    unsigned bosses;                     /* go home, then to the boss rush */
    unsigned lose;                       /* test command lists_lose */
    unsigned hub;                        /* the visit goes through the castle: home is there after a match */
    unsigned pilot,plays,path;unsigned long asked,blow,off[SGA_MAX_FOES];
    SomLabPilot lab;                      /* per-round, test-only controller */
} gar;
static SgaBook gar_book;static int gar_book_ready;
static SntTown gar_place;
static int som_gar_cell(unsigned hx,unsigned hy,unsigned lo,unsigned hi,uint32_t seed,uint8_t out[2]);
static void som_gar_war_begin(const uint8_t *ram);
static int som_gar_pay(uint8_t *ram);
static unsigned som_gar_back(void){return gar.hub?GAR_HUB_MAKE:GAR_HOME;}
static void som_hub_frame(uint8_t *ram);
static void som_hub_make(uint8_t *ram);
static void som_hub_answer(uint8_t *ram);
static int som_gar_active(void){return gar.phase!=GAR_OFF;}
static int som_gar_practice(void){return gar.phase!=GAR_OFF&&gar.m.format==SGA_PRACTICE;}
static int som_gar_fighting(void){return gar.phase>=GAR_CALL&&gar.phase<=GAR_FIGHT;}

/* ---- the book ---- */
static void som_gar_book_load(void){
    static char text[SGA_TEXT];size_t n=0;
    if(gar_book_ready)return;
    gar_book_ready=1;
    FILE *f=fopen(SOM_GAR_BOOK_FILE,"r");
    if(f){n=fread(text,1,sizeof(text)-1u,f);fclose(f);}
    text[n]=0;
    if(sga_read(&gar_book,text)||!n)return;
    rename(SOM_GAR_BOOK_FILE,SOM_GAR_BOOK_FILE ".bad");      /* never overwrite what could not be read */
    fprintf(stderr,"[som-ai] LISTS book unreadable, kept as .bad: a new one begins\n");
}
static int som_gar_book_save(void){
    static char text[SGA_TEXT];const size_t n=sga_write(&gar_book,text,sizeof(text));
    FILE *f=n?fopen(SOM_GAR_BOOK_FILE ".tmp","w"):NULL;int ok=f!=NULL;
    if(f){ok=fwrite(text,1,n,f)==n;if(fflush(f)||fsync(fileno(f)))ok=0;if(fclose(f))ok=0;}
    if(!ok||rename(SOM_GAR_BOOK_FILE ".tmp",SOM_GAR_BOOK_FILE)){fprintf(stderr,"[som-ai] LISTS book could not be saved\n");return 0;}
    return 1;
}
/* The arena pays through its book alone: while a match runs its monsters
 * carry no experience and no gold in the game's own table. */
static void som_gar_purse(int away){
    size_t size=0;uint8_t *live=backend_rom?backend_rom(&size):NULL;
    if(!live||size<0x400000u)return;
    for(unsigned k=0;k<SGA_MAX_FOES;k++){
        uint8_t *p=gar.purse[k];
        if(!away&&p[0]){uint8_t *r=live+0x101C00u+29u*(p[0]-1u);r[16]=p[1];r[17]=p[2];r[27]=p[3];r[28]=p[4];p[0]=0;}
    }
    if(away)for(unsigned k=0;k<gar.foes;k++){
        int had=0;for(unsigned j=0;j<SGA_MAX_FOES;j++)had|=gar.purse[j][0]==gar.species[k]+1u;
        for(unsigned j=0;j<SGA_MAX_FOES&&!had;j++)if(!gar.purse[j][0]){
            uint8_t *r=live+0x101C00u+29u*gar.species[k],*p=gar.purse[j];
            p[0]=(uint8_t)(gar.species[k]+1u);p[1]=r[16];p[2]=r[17];p[3]=r[27];p[4]=r[28];r[16]=r[17]=r[27]=r[28]=0;had=1;}
    }
}
/* The stand-ins of a round leave the roster; what they learned of the party
 * goes to the fighter's own page. */
static void som_gar_dismiss(void){
    for(unsigned i=0;i<general_count;){
        SomGeneral *g=&generals[i];
        if(!g->id||g->home_map!=SOM_GEN_LISTS_MAP){i++;continue;}
        const unsigned f=(g->id&0xFFu);
        if(f<SGA_FIGHTERS){
            memcpy(gar_book.f[f].habit,g->habit,sizeof(gar_book.f[f].habit));
            for(unsigned w=0;w<8u;w++)gar_book.f[f].hurt[w]+=g->damage[w]+(generals_live[i].slot>=0?generals_live[i].damage[w]:0u);
        }
        general_count--;
        memmove(&generals[i],&generals[i+1u],(general_count-i)*sizeof(generals[0]));
        memmove(&generals_live[i],&generals_live[i+1u],(general_count-i)*sizeof(generals_live[0]));
        som_gen_reset_live(&generals_live[general_count]);
    }
}
static void som_rush_drop(void);
static void som_gar_reset(void){
    som_rush_drop();
    if(!gar.phase)return;
    som_gar_purse(0);som_gar_dismiss();snt_worker_cancel();
    memset(&gar,0,sizeof(gar));memset(expedition.mark,0,sizeof(expedition.mark));
}

/* ---- the bench: heroes who do not fight now ---- */
/* A companion is taken off the field as before it ever joined; it keeps all
 * it has. The game needs the boy's own object, so he is laid down instead. */
static void som_gar_bench(uint8_t *ram,unsigned mask){
    for(unsigned who=1;who<3u;who++){
        uint8_t *o=ram+0xE000u+0x200u*who;
        if(!(mask>>who&1u)||!som_word(o+0x184))continue;
        if(!(gar.benched>>who&1u)){gar.bench_hp[who]=som_word(o+0x182);gar.bench_mp[who]=o[0x186];gar.benched|=1u<<who;
            fprintf(stderr,"[som-ai] LISTS %s waits on the bench\n",som_party_names[who]);}
        o[0]=0;
    }
    if((mask&1u)&&!gar.boy_down){
        gar.boy_down=1;gar.benched|=1u;gar.bench_hp[0]=som_word(ram+0xE182u);
        som_put_word(ram+0xE182u,0);som_put_word(ram+0xE1F1u,0);
        fprintf(stderr,"[som-ai] LISTS %s sits this one out\n",som_party_names[0]);
    }
}
static void som_gar_unbench_one(uint8_t *ram,unsigned who){          /* a companion, beside whoever leads */
    const uint8_t *lead=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);uint8_t *o=ram+0xE000u+0x200u*who;
    if(!who||who>2u||!(gar.benched>>who&1u))return;
    o[0]=1;memcpy(o+2,lead+2,4);o[0x0B]=lead[0x0B];o[0x1C]=0;som_put_word(o+0x1F1,0);
    som_put_word(o+0x182,gar.bench_hp[who]?gar.bench_hp[who]:1u);som_combat_rebase(o);
    gar.benched&=~(1u<<who);
}
static void som_gar_unbench(uint8_t *ram){som_gar_unbench_one(ram,1u);som_gar_unbench_one(ram,2u);}      /* the boy stands up by the game's own script */
static unsigned som_gar_present(const uint8_t *ram){
    unsigned n=0;for(unsigned who=0;who<3u;who++)n+=som_word(ram+0xE184u+0x200u*who)&&(ram[0xE000u+0x200u*who]==1u||(gar.benched>>who&1u));
    return n;
}
static int som_gar_all_down(const uint8_t *ram){
    unsigned up=0;
    for(unsigned who=0;who<3u;who++)if(!(gar.benched>>who&1u)&&ram[0xE000u+0x200u*who]==1u)up+=som_word(ram+0xE182u+0x200u*who)!=0u;
    return !up;
}
static void som_gar_refresh(uint8_t *ram){         /* full HP and MP: the rule of a new round */
    for(unsigned who=0;who<3u;who++){
        uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1u||(gar.benched>>who&1u)||!som_word(o+0x182))continue;
        som_put_word(o+0x182,som_word(o+0x184));o[0x186]=o[0x187];som_put_word(o+0x1F1,0);som_combat_rebase(o);
    }
}

/* ---- entering ---- */
static SgaCareer *som_gar_career(void){return sga_career(&gar_book,gar.m.format,gar.hero);}
static unsigned som_gar_party_level(const uint8_t *ram){return ram[0xE181u]+1u;}
static int som_gar_open(const uint8_t *ram){
    unsigned map=0;const int road=som_road_open(ram,&map);
    if(road<0)return 0;
    if(!road){
        fprintf(stderr,"[som-ai] LISTS cannot open from map %u\n",map);
        som_arena_say("The lists are closed here");return 0;
    }
    som_gar_book_load();
    const unsigned pilot=gar.pilot,plays=gar.plays,path=gar.path;
    memset(&gar,0,sizeof(gar));gar.pilot=pilot;gar.plays=plays;gar.path=path;gar.phase=GAR_MENU;gar.origin=map;gar.hero=som_pad1_member_in(ram)%3u;gar.first=1;
    fprintf(stderr,"[som-ai] LISTS open at map %u: %s, rating %d (%s), team %d, %lu medals, match %lu\n",map,som_party_names[gar.hero],
            gar_book.hero[gar.hero].rating,sga_division[sga_div(gar_book.hero[gar.hero].rating)].name,gar_book.team.rating,
            (unsigned long)gar_book.medals,(unsigned long)gar_book.next);
    return 1;
}
/* Which map a match's ground is learned from. */
static unsigned som_gar_sample(const SgaMatch *m){
    const SomBiome *b=&som_biomes[m->land];
    return b->sample[b->layout==SBIO_OPEN&&!sga_rooms(m->layout)?m->seed%3u:0u];
}
static void som_gar_plan(unsigned format,int rating,unsigned party,uint32_t only,SgaMatch *m){
    sga_arrange(&gar_book,m,format,rating,party,only);
    if(format==SGA_CUP){m->wins_needed=(uint8_t)sga_wins_needed(format,gar_book.ev.round,0);if(gar_book.ev.round==2u)m->land=gar_book.ev.land;}
}
/* While the party walks about the castle or reads a result, the grounds it
 * may ask for next are made in the background, the likeliest first. What is
 * not asked for stays on the disk and is right again the next time. */
static void som_gar_look_ahead(const uint8_t *ram){
    static struct {uint32_t next;unsigned done;int hub;} look={~0u,0,0};
    const int in_hub=gar.phase==GAR_HUB||gar.phase==GAR_HUB_ANSWER||gar.phase==GAR_MENU_ANSWER,after=gar.phase==GAR_PAY||gar.phase==GAR_AFTER||gar.phase==GAR_AFTER_ANSWER;
    if((!in_hub&&!after)||!gar_book_ready||frame_number%20ul)return;
    if(look.next!=gar_book.next||look.hub!=in_hub){look.next=gar_book.next;look.hub=in_hub;look.done=0;}
    const int event=sga_event_open(&gar_book);const unsigned party=som_gar_present(ram);
    for(;look.done<4u;look.done++){
        unsigned format=SGA_DUEL;uint32_t only=sga_all();SgaMatch m;
        if(look.done==0u&&(event||after)){                                       /* the running event, or the same again */
            format=after?gar.m.format:gar_book.ev.kind==SGA_EV_CUP?SGA_CUP:SGA_LEAGUE;
            if(format==SGA_PRACTICE||format==SGA_RUSH)continue;
            if(format==SGA_CUP||format==SGA_LEAGUE){if(!event)continue;only=1u<<sga_event_foe(&gar_book.ev);}
        }else if(look.done==1u&&after){if(gar.m.format!=SGA_DUEL)continue;only=1u<<gar.m.foe[0];}      /* the rematch */
        else if(look.done==0u||look.done==1u){if(look.done==0u)continue;}         /* the registrar's duel */
        else if(after)continue;
        else{if(som_hub_rival(look.done-2u)>=SGA_FIGHTERS)continue;only=1u<<som_hub_rival(look.done-2u);}
        som_gar_plan(format,sga_career(&gar_book,format,gar.hero)->rating,party,only,&m);
        const int r=snt_worker_request(m.land,som_gar_sample(&m),sga_rooms(m.layout),1u,m.seed,NULL);
        if(!r)return;
        fprintf(stderr,"[som-ai] LISTS ground ahead: %s in %s %s\n",sga_format_names[format],som_biomes[m.land].name,r>0?"ready":"failed");
    }
}
/* The next match is drawn up and its ground is made while people talk. */
static void som_gar_draw(const uint8_t *ram,unsigned format,uint32_t only){
    const unsigned party=som_gar_present(ram);
    if(format==SGA_CUP||format==SGA_LEAGUE){
        const unsigned kind=format==SGA_CUP?SGA_EV_CUP:SGA_EV_LEAGUE;
        if(!sga_event_open(&gar_book)||gar_book.ev.kind!=kind){
            sga_event_begin(&gar_book,kind,gar_book.hero[gar.hero].rating);som_gar_book_save();
            fprintf(stderr,"[som-ai] LISTS %s begins in %s: %u seats\n",sga_format_names[format],som_biomes[gar_book.ev.land].name,gar_book.ev.seats);
        }
        only=1u<<sga_event_foe(&gar_book.ev);
    }
    int rating=sga_career(&gar_book,format,gar.hero)->rating;
    if(format==SGA_PRACTICE&&gar.menu==4u){                  /* as chosen in the menu, also when asked again */
        rating+=gar.better;only=0;
        for(unsigned f=0;f<SGA_FIGHTERS;f++)if(sga_fighters[f].gclass==gar.kind)only|=1u<<f;
        for(unsigned f=0,best=SGA_NOBODY;f<=SGA_FIGHTERS;f++){               /* the nearest of them, not a draw */
            if(f==SGA_FIGHTERS){if(best<SGA_FIGHTERS)only=1u<<best;break;}
            if((only>>f&1u)&&(best>=SGA_FIGHTERS||abs(gar_book.f[f].c.rating-rating)<abs(gar_book.f[best].c.rating-rating)))best=f;
        }
    }
    som_gar_plan(format,rating,party,only,&gar.m);
    memset(&gar.out,0,sizeof(gar.out));gar.round=gar.won=gar.lost=gar.stage=0;gar.leaving=0;
    gar.phase=GAR_MAKE;gar.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
    char foe[48]="";if(gar.m.foes)snprintf(foe,sizeof(foe)," against %s",sga_fighters[gar.m.foe[0]].name);
    fprintf(stderr,"[som-ai] LISTS match %lu: %s%s%s, %u foe(s), first to %u, %s, %s\n",(unsigned long)gar.m.number,sga_format_names[format],foe,
            gar.m.foes>1u?" and others":"",gar.m.foes,gar.m.wins_needed,som_biomes[gar.m.land].name,sga_template_names[gar.m.layout]);
    if(gar.first)som_arena_say("The ground is being made ready|wait here a moment");
}
static void som_gar_make(uint8_t *ram){
    static SntTown place;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;const SomBiome *b=&som_biomes[gar.m.land];
    snt_worker_hurry(1);
    if((gar.first&&map!=gar.origin)||snt_now_ms()>gar.deadline){
        snt_worker_cancel();snt_worker_hurry(0);
        fprintf(stderr,"[som-ai] LISTS ground not made: %s\n",snt_now_ms()>gar.deadline?"too slow":"the party walked off");
        som_arena_say("The match is called off");
        if(gar.first)memset(&gar,0,sizeof(gar));else gar.phase=som_gar_back();
        return;
    }
    const int r=snt_worker_request(gar.m.land,som_gar_sample(&gar.m),sga_rooms(gar.m.layout),1u,gar.m.seed,&place);
    if(!r){
        if(!snt_worker_slow())return;
        const unsigned quick=sbio_quick(gar.m.seed,1u<<gar.m.land);
        fprintf(stderr,"[som-ai] LISTS %s takes too long, the match moves to %s\n",b->name,som_biomes[quick].name);
        gar.m.land=(uint8_t)quick;gar.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;return;
    }
    if(r<0||!som_overlay_field()||sga_spots(&place,gar.m.seed,SGA_MAX_FOES,gar.spot)<SGA_MAX_FOES){
        if(r>=0&&!som_overlay_field())return;
        gar.m.land=(uint8_t)((gar.m.land+7u)%SBIO_COUNT);gar.m.seed=sga_mix(gar.m.seed,1u,1u);     /* no fair ground: another land */
        fprintf(stderr,"[som-ai] LISTS no fair ground in %s, trying %s\n",b->name,som_biomes[gar.m.land].name);
        return;
    }
    if(ram[0xFF]||ram[0xF1]||ram[0x52]||som_clone_pending)return;
    memset(place.records,0,sizeof(place.records));place.count=SGA_MAX_FOES;place.hdr[7]=0xFF;
    for(unsigned k=0;k<SGA_MAX_FOES;k++){uint8_t *e=place.records[k];e[1]=0xFF;e[2]=gar.spot[k][0];e[3]=gar.spot[k][1];e[4]=0x40;e[6]=0x01;e[7]=0xC0;}
    som_gar_unbench(ram);
    const int gone=som_place_travel(ram,&place,gar.m.land,SOM_MODE_LISTS,gar.first,map);
    if(gone<0)gar.deadline=0;
    if(gone<=0)return;
    snt_worker_hurry(0);
    gar_place=exp_place=place;gar.first=0;
    exp_run.here.biome=gar.m.land;exp_run.here.risky=0;exp_run.depth=1;exp_run.relics=0;       /* the land's dangers are the Expedition's */
    memset(expedition.mark,0,sizeof(expedition.mark));expedition.danger=0;expedition.cleared=0;
    gar.phase=GAR_GO;
}
static const char *som_gar_foe_name(unsigned k){
    return k<SGA_MAX_FOES&&gar.who[k]<SGA_FIGHTERS?sga_fighters[gar.who[k]].name:"a challenger";
}
/* Who comes now: the match's fighters, or a wave. */
static void som_gar_cast(const uint8_t *ram){
    const uint8_t *records=som_exp_records();const unsigned level=som_gar_party_level(ram);
    memset(gar.who,SGA_NOBODY,sizeof(gar.who));gar.foes=gar.m.foes;gar.named=0;
    for(unsigned k=0;k<gar.m.foes;k++)gar.who[k]=gar.m.foe[k];
    if(gar.m.format==SGA_SURVIVAL||gar.m.format==SGA_GAUNTLET){
        const int gauntlet=gar.m.format==SGA_GAUNTLET;
        gar.foes=gauntlet?sga_gauntlet_foes(gar.stage):sga_wave_foes(gar.stage+1u);
        const unsigned named=gauntlet?(sga_gauntlet_named(gar.stage)?gar.foes:0u):sga_wave_named(gar.stage+1u)?1u:0u;
        uint32_t used=0;
        for(unsigned k=0;k<named;k++){
            const int want=gar_book.team.rating+(gauntlet?40*(int)gar.stage-40:12*(int)gar.stage);
            const unsigned f=sga_pick(&gar_book,want,sga_mix(gar.m.seed,gar.stage,k),used,sga_all());
            gar.who[k]=(uint8_t)f;if(f<SGA_FIGHTERS)used|=1u<<f;
        }
    }
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.who[k]<SGA_FIGHTERS){gar.species[k]=sga_fighters[gar.who[k]].species;gar.named++;continue;}
        const uint32_t roll=sga_mix(gar.m.seed,gar.stage+1u,31u+k);
        gar.species[k]=(uint8_t)sbio_foe(roll%4u?gar.m.land:roll/4u%SBIO_COUNT,records,sga_wave_level(level,gar.stage+1u),roll>>8);
    }
    if(gar.m.format==SGA_WAR){                       /* the commander's own kind, and one of the land */
        const uint32_t roll=sga_mix(gar.m.seed,5u,frame_number&0xFFu);
        gar.foes=SGA_MAX_FOES;gar.species[1]=gar.species[0];gar.species[2]=(uint8_t)sbio_foe(gar.m.land,records,level,roll);
    }
    memset(gar.state,0,sizeof(gar.state));memset(gar.hp,0,sizeof(gar.hp));memset(gar.off,0,sizeof(gar.off));memset(gar.slot,SOM_GAR_NOBODY,sizeof(gar.slot));gar.met=gar.gone=gar.calls=0;gar.yielded=0;gar.cheered=0;
    memset(gar.max,0,sizeof(gar.max));memset(gar.by_foe,0,sizeof(gar.by_foe));memset(gar.choose,0,sizeof(gar.choose));memset(gar.rival,SGA_HERO,sizeof(gar.rival));
    gar.tag=gar.fallen=gar.rest=gar.changes=gar.brawl=0;gar.tagged=gar.foe_tagged=0;
    if(gar.m.format==SGA_TAG)for(unsigned k=1;k<gar.foes;k++)gar.state[k]=3;      /* 3: waits its turn */
    if(gar.m.format==SGA_WAR){gar.state[0]=3;som_gar_war_begin(ram);}
}
/* The entries stay on until the opponent is beaten: an entry switched off
 * takes its monster off the field. The game's own object list, and its command to look at it again. */
static int som_gar_call(uint8_t *ram){
    static const uint8_t refresh[2]={0x09,0x00};
    for(unsigned k=0;k<SGA_MAX_FOES;k++)som_arena_list(ram,k,k<gar.foes&&gar.state[k]<2u,k<gar.foes?gar.species[k]:0u,gar.spot[k][0],gar.spot[k][1]);
    return som_arena_script(ram,refresh,2u);
}
static void som_gar_clear_foes(uint8_t *ram){
    for(unsigned k=0;k<SGA_MAX_FOES;k++)som_arena_list(ram,k,0,0u,gar.spot[k][0],gar.spot[k][1]);
    for(unsigned k=0;k<3u;k++){uint8_t *m=ram+0xE600u+0x200u*k;if((int)k!=familiar.slot&&m[0]==1u&&m[0x180]<0x57u)m[0]=0x80;}
}
/* A fighter of the lists as a general's stand-in: class, tactics, memory. */
static void som_gar_stand_in(uint8_t *ram,unsigned k,unsigned slot){
    const unsigned f=gar.who[k];const SgaFighterDef *d=&sga_fighters[f];const SgaFighter *page=&gar_book.f[f];
    if(general_count>=SOM_GEN_MAX)return;
    SomGeneral *g=&generals[general_count];SomGeneralLive *l=&generals_live[general_count];
    memset(g,0,sizeof(*g));
    g->id=SOM_GEN_LISTS_ID|f;g->species=d->species;g->home_map=SOM_GEN_LISTS_MAP;g->rank=sga_skill(page->c.rating);g->nemesis=-1;g->by=3;g->slain_with=8;
    g->faction=d->faction;g->gclass=d->gclass;g->status=SOM_GEN_ALIVE;
    snprintf(g->name,sizeof(g->name),"%s",d->name);snprintf(g->title,sizeof(g->title),"%s",d->title);som_gen_upper(g->name);som_gen_upper(g->title);
    memcpy(g->habit,page->habit,sizeof(g->habit));
    {unsigned most=0;for(unsigned w=0;w<8u;w++)if(page->hurt[w]>most){most=page->hurt[w];g->nemesis=(int)w;}}
    som_gen_reset_live(l);l->map=SOM_GEN_LISTS_MAP;
    const uint8_t *o=som_gen_object(ram,(int)slot);
    uint8_t *pal=ram+SOM_GEN_PALETTE+slot*0x20u;som_pal_apply(pal,som_gen_tint_profile(g->rank));memcpy(l->tinted,pal,32);
    l->slot=(int)slot;l->prev_hp=l->max_hp=som_word(o+0x184);l->elected_at=l->last_tint=frame_number;l->hero_was_down=som_gen_party_down(ram);
    som_fight_general_elected(general_count++);
}
static unsigned som_gar_scale(unsigned v,unsigned want,unsigned own,unsigned most){
    v=v*(want+6u)/(own+6u);return v>most?most:v;
}
/* A monster made as strong as level `want` is, with `hp`: `own` is the level
 * of its species. Hard to hit or to hurt only as far as that level is. */
static void som_foe_fit(uint8_t *m,unsigned species,unsigned own,unsigned want,unsigned hp){
    const uint8_t *weapon=som_rom_at(0xD01000u+12u*m[0x1E3],12u);
    const unsigned w=weapon?weapon[8]:0u,base=som_exp_records()[29u*species+4u];
    som_put_word(m+0x184,(uint16_t)hp);som_put_word(m+0x182,(uint16_t)hp);som_combat_rebase(m);
    /* combat makes the attack anew from strength and weapon: the strength carries the fitting */
    unsigned power=som_gar_scale(base+w,want,own,own<want?base+w+3u*(want-own):255u),str=power>w+1u?power-w:1u;
    if(str>99u)str=99u;
    m[0x188]=(uint8_t)str;m[0x198]=(uint8_t)(str+w>255u?255u:str+w);m[0x181]=(uint8_t)want;
    som_put_word(m+0x1A5,(uint16_t)som_gar_scale(som_word(m+0x1A5),want,own,999u));
    if(m[0x1A4]>want*2u/3u)m[0x1A4]=(uint8_t)(want*2u/3u);
}
/* Fitted to the match when it steps in: stats of the level wanted, whatever
 * the species' own level. Hard to hit or to hurt only as far as its level is. */
static void som_gar_fit(uint8_t *ram,unsigned k,unsigned slot){
    uint8_t *m=ram+0xE600u+0x200u*slot;const uint8_t *records=som_exp_records();
    const unsigned own=records[29u*gar.species[k]],party=som_gar_party_level(ram),f=gar.who[k];
    const int me=som_gar_career()->rating;
    const unsigned want=f<SGA_FIGHTERS?sga_level(gar_book.f[f].c.rating,me,party):sga_wave_level(party,gar.stage+1u);
    unsigned hp=(30u+5u*want+want*want/25u)*(f<SGA_FIGHTERS?sga_hp_percent(gar_book.f[f].c.rating,gar.m.heroes):60u)/100u;
    if(hp>999u)hp=999u;
    som_foe_fit(m,gar.species[k],own,want,hp);
    gar.max[k]=(uint16_t)hp;if(gar.hp[k]&&gar.hp[k]<hp){hp=gar.hp[k];som_put_word(m+0x182,(uint16_t)hp);som_combat_rebase(m);}   /* called back: as it left */
    gar.hp[k]=(uint16_t)hp;gar.slot[k]=(uint8_t)slot;gar.state[k]=1;gar.met++;gar.form[k]=gar.species[k];gar.power[k]=m[0x188];gar.guard[k]=som_word(m+0x1A5);gar.evade[k]=m[0x1A4];
    fprintf(stderr,"[som-ai] LISTS %s (species %02X, level %u as %u, HP %u, power %u, guard %u, evade %u) steps in, slot %u\n",som_gar_foe_name(k),
            gar.species[k],own,want,hp,m[0x198],som_word(m+0x1A5),m[0x1A4],slot);
    if(f<SGA_FIGHTERS)som_gar_stand_in(ram,k,slot);
}
static void som_gar_beaten(uint8_t *ram,unsigned k,const char *how){
    gar.state[k]=2;gar.gone++;gar.slot[k]=SOM_GAR_NOBODY;gar.fell[k]=frame_number;ram[SOM_ARENA_LIST+16u*k+9u]=0xFF;
    if(gar.m.format==SGA_WAR&&!k)gar.war.commander=2;
    const int ours=!gar.by_foe[k];gar.by_foe[k]=0;
    if(ours&&gar.who[k]<SGA_FIGHTERS&&k<gar.m.foes&&gar.m.foe[k]==gar.who[k])gar.out.beaten|=(uint8_t)(1u<<k);
    fprintf(stderr,"[som-ai] LISTS %s %s, %u left\n",som_gar_foe_name(k),how,gar.foes-gar.gone);
}

/* Called back: a few steps from the hero, or it would be out of sight again. */
static void som_gar_near(const uint8_t *ram,unsigned k){
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    (void)som_gar_cell(som_word(h+2)/16u,som_word(h+4)/16u,4u,8u,sga_mix(gar.m.seed,(uint32_t)frame_number,k),gar.spot[k]);
}
static void som_gar_let_go(unsigned k){            /* its stand-in stops following the slot */
    for(unsigned i=0;i<general_count;i++)if(generals[i].id==(SOM_GEN_LISTS_ID|gar.who[k])&&generals[i].home_map==SOM_GEN_LISTS_MAP){generals_live[i].slot=-1;generals_live[i].done=1;}
}
/* Nobody has hurt anybody for a minute: they cannot reach each other, or do
 * not try. The opponents come in again beside the hero, as hurt as they are. */
#define SOM_GAR_STALL 3600ul
static void som_gar_stall(uint8_t *ram){
    if(frame_number<gar.blow+SOM_GAR_STALL)return;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    gar.blow=frame_number;
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.state[k]!=1u)continue;
        uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];
        fprintf(stderr,"[som-ai] LISTS nobody hurt for a minute: %s at %u,%u with %u HP, hero at %u,%u: called in again\n",som_gar_foe_name(k),
                som_word(m+2)/16u,som_word(m+4)/16u,gar.hp[k],som_word(h+2)/16u,som_word(h+4)/16u);
        som_gar_let_go(k);m[0]=0;ram[SOM_ARENA_LIST+16u*k]&=0x7Fu;
        gar.state[k]=0;gar.slot[k]=SOM_GAR_NOBODY;gar.met--;gar.off[k]=0;som_gar_near(ram,k);
    }
    gar.calls=0;gar.phase=GAR_CALL;
}
/* Follows the opponents, on every frame: they also fall under a message box. */
static void som_gar_foes(uint8_t *ram){
    for(unsigned s=0;s<3u;s++){
        const uint8_t *m=ram+0xE600u+0x200u*s;
        if((int)s==familiar.slot||m[0]!=1u||m[0x180]>=0x57u||!som_word(m+0x182))continue;
        const int r=som_eco_actor_record(ram,s);
        if(r>=0&&(unsigned)r<gar.foes&&!gar.state[r]&&m[0x180]==gar.species[r])som_gar_fit(ram,(unsigned)r,s);
    }
    for(unsigned i=0;i<3u;i++){                        /* some call their own kind to help: that is not in the rules, and holds a place */
        uint8_t *m=ram+0xE600u+0x200u*i;int held=(int)i==familiar.slot||m[0]!=1u||m[0x180]>=0x57u||som_eco_actor_record(ram,i)>=0;
        for(unsigned k=0;k<gar.foes;k++)held|=gar.state[k]==1u&&gar.slot[k]==i;
        gar.stray[i]=held?0u:gar.stray[i]+1u;
        if(gar.stray[i]<30u)continue;
        gar.stray[i]=0;m[0]=0;
        fprintf(stderr,"[som-ai] LISTS slot %u: species %02X came uninvited, sent away\n",i,m[0x180]);
    }
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.state[k]!=1u)continue;
        uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];const int rec=som_eco_actor_record(ram,gar.slot[k]);int same=m[0]==1u&&rec==(int)k;
        if(!same&&m[0]==1u&&rec<0&&m[0x180]<0x57u&&som_word(m+0x182)){     /* some change their shape in a fight: the new one has no record. Same opponent */
            same=1;
        }
        if(same&&som_word(m+0x182)&&m[0x180]<0x57u&&(m[0x180]!=gar.form[k]||som_word(m+0x184)!=gar.max[k])){
            /* a new shape, or loaded again after it was off the screen: with its species' own strength. As fitted, and as hurt as it was */
            fprintf(stderr,"[som-ai] LISTS %s comes back into sight as species %02X (was %02X): HP %u of %u again\n",som_gar_foe_name(k),m[0x180],gar.form[k],gar.hp[k],gar.max[k]);
            gar.form[k]=m[0x180];som_put_word(m+0x182,gar.hp[k]);som_put_word(m+0x184,gar.max[k]);som_combat_rebase(m);
            m[0x188]=gar.power[k];som_put_word(m+0x1A5,gar.guard[k]);if(m[0x1A4]>gar.evade[k])m[0x1A4]=gar.evade[k];
        }
        const unsigned hp=same?som_word(m+0x182):0u;
        if((rec<0||rec==(int)k)&&(m[0x180]>=0x57u||!som_word(m+0x182)))same=1;      /* beaten: the game marks the fallen F9..FF, a chest is EA */
        else if(!same&&m[0]!=1u&&gar.hp[k]){                                         /* unloaded out of sight: the game may bring it back itself */
            if(!gar.off[k])gar.off[k]=frame_number;
            if(frame_number<gar.off[k]+60ul)continue;
        }
        if(!same&&gar.hp[k]){                                               /* off the field unbeaten: that is no win. Call it back */
            som_gar_let_go(k);
            const unsigned gar_slot=gar.slot[k];gar.state[k]=0;gar.slot[k]=SOM_GAR_NOBODY;gar.met--;gar.off[k]=0;
            fprintf(stderr,"[som-ai] LISTS %s left the field with %u HP: called back (slot %u: on %02X species %02X HP %u, made from %04X, record %02X %02X %02X %02X)\n",som_gar_foe_name(k),gar.hp[k],gar_slot,m[0],m[0x180],
                    som_word(m+0x182),som_word(m+0x34),ram[SOM_ARENA_LIST+16u*k],ram[SOM_ARENA_LIST+16u*k+1u],ram[SOM_ARENA_LIST+16u*k+2u],ram[SOM_ARENA_LIST+16u*k+3u]);
            som_gar_near(ram,k);gar.phase=GAR_CALL;continue;
        }
        if(!hp||m[0x180]>=0x57u){gar.hp[k]=0;som_gar_beaten(ram,k,"is down");continue;}
        gar.hp[k]=(uint16_t)hp;gar.off[k]=0;
        const unsigned f=gar.who[k];
        if(f<SGA_FIGHTERS&&gar.foes==1u&&sga_fighters[f].temper!=SGA_T_AGGRESSIVE&&!gar.yielded&&hp*8u<=gar.max[k]&&!som_spell_caught(m)){
            gar.yielded=1;                                                  /* it knows when it is beaten; the fierce never do */
            if((gar.m.seed>>(gar.round&15u))&1u){som_arena_say("I yield!");gar.hp[k]=0;m[0]=0x80;som_gar_beaten(ram,k,"yields");}
        }
    }
    const SomCombatEvent *e;
    while((e=som_cev_next(&combat,&gar.cursor))){
        if(e->kind==SOM_CEV_DAMAGE&&((e->target>=3u&&e->target<6u&&e->owner<3u)||e->target<3u))gar.blow=frame_number;
        if(e->kind==SOM_CEV_DAMAGE&&e->target>=3u&&e->target<6u&&e->owner<3u){gar.out.dealt+=e->damage;for(unsigned k=0;k<gar.foes;k++)if(gar.slot[k]==e->target-3u)gar.by_foe[k]=0;}
        else if(e->kind==SOM_CEV_DAMAGE&&e->target<3u)gar.out.taken+=e->damage;
        else if((e->kind==SOM_CEV_PARRY||e->kind==SOM_CEV_INTERCEPT)&&e->owner<3u)gar.out.counters++;
    }
}
#include "som_grand_arena_formats.h"
/* All who fight are down: this round is lost. They stand up where they fell;
 * the campaign's game over never hears of it. */
static int som_gar_down(uint8_t *ram){
    if(!som_mode_is(&mode_state,SOM_MODE_LISTS))return 0;
    if(!som_gar_fighting())return som_gar_active();
    if(gar.tag&&som_gar_all_down(ram)&&gar.tag!=1u)return 1;              /* somebody is stepping in just now */
    if(!som_gar_all_down(ram))return 1;
    if(gar.m.format==SGA_TAG){som_gar_tag_ask(ram,1);if(gar.tag){(void)som_gar_tag_frame(ram);return 1;}}
    if(!som_arena_carry_home(ram,SOM_ARENA_STAY))return 1;
    som_gar_clear_foes(ram);
    gar.boy_down=0;gar.benched&=6u;gar.tag=0;gar.lost++;gar.round_result=2;gar.out.frames+=(uint32_t)(frame_number-gar.began);
    gar.phase=GAR_BREAK;gar.until=frame_number+150ul;
    fprintf(stderr,"[som-ai] LISTS round %u lost: the party is down\n",gar.round+1u);
    return 1;
}
static void som_gar_round_won(void){
    gar.won++;gar.round_result=1;gar.out.frames+=(uint32_t)(frame_number-gar.began);gar.phase=GAR_BREAK;gar.until=frame_number+110ul;
    fprintf(stderr,"[som-ai] LISTS round %u won in %lu frames\n",gar.round+1u,frame_number-gar.began);
}
/* The names, the stakes, a word before the fight. */
static void som_gar_intro(void){
    char text[110];
    if(gar.m.format==SGA_SURVIVAL)snprintf(text,sizeof(text),"Survival|wave %u, best %u",gar.stage+1u,gar_book.survival);
    else if(gar.m.format==SGA_GAUNTLET)snprintf(text,sizeof(text),"The gauntlet|stage %u of %u",gar.stage+1u,SGA_STAGES);
    else if(gar.round)snprintf(text,sizeof(text),"Round %u|%u to %u",gar.round+1u,gar.won,gar.lost);
    else if(gar.m.format==SGA_WAR)snprintf(text,sizeof(text),"Take the banner!|%s leads the %s host",som_gar_foe_name(0),som_fac_names[sga_fighters[gar.who[0]%SGA_FIGHTERS].faction]);
    else if(gar.foes>1u)snprintf(text,sizeof(text),"%s, %s%s%s|%s",som_gar_foe_name(0),som_gar_foe_name(1),gar.foes>2u?", ":"",gar.foes>2u?som_gar_foe_name(2):"",
                                 gar.m.format==SGA_PRACTICE?"for practice":gar.m.format==SGA_TAG?"one after the other. Select changes yours":gar.m.format==SGA_FREE?"and you: each for itself":"stand together");
    else{
        const SgaFighterDef *d=&sga_fighters[gar.who[0]%SGA_FIGHTERS];
        snprintf(text,sizeof(text),"%s %s|%s, %s, %u-%u",d->name,d->title,sga_division[sga_div(gar_book.f[gar.who[0]%SGA_FIGHTERS].c.rating)].name,
                 som_gclass_names[d->gclass%SOM_GCLASS_COUNT],gar_book.f[gar.who[0]%SGA_FIGHTERS].c.wins,gar_book.f[gar.who[0]%SGA_FIGHTERS].c.losses);
        gar.greet=1;
    }
    som_overlay_say(&overlay,text,gar.round||gar.stage?110u:170u);
    gar.until=frame_number+(gar.round||gar.stage?120ul:gar.greet?360ul:180ul);
}
static void som_gar_settle(void){
    gar.out.won=gar.m.format==SGA_GAUNTLET?gar.stage>=SGA_STAGES:gar.m.format==SGA_SURVIVAL?gar.stage>=SGA_WAVES:gar.won>=gar.m.wins_needed;
    gar.out.stage=gar.stage;gar.out.hero=gar.hero;
    {const unsigned c=som_disc_member_class(&disciplines,gar.hero);gar.out.cls=c<SGA_CLASSES?c:SGA_CLASSES;}
    gar.got=sga_settle(&gar_book,&gar.m,&gar.out);
    if(gar.got.done)som_gar_book_save();
    if(gar.got.done&&gar.m.format!=SGA_PRACTICE)             /* once per match, as the purse */
        som_soc_news(gar.out.won?SC_FEAT:SC_FELL,0,gar.m.format==SGA_SURVIVAL?"the waves":gar.m.format==SGA_GAUNTLET?"the gauntlet":som_gar_foe_name(0),"",SOM_ARENA_MAP);
    gar.played++;
    fprintf(stderr,"[som-ai] LISTS match %lu settled: %s, rating %d (%+d), %u GP, %u medals, dealt %lu, taken %lu, %lu frames\n",
            (unsigned long)gar.m.number,gar.out.won?"won":"lost",som_gar_career()->rating,gar.got.delta,gar.got.gold,gar.got.medals,
            (unsigned long)gar.out.dealt,(unsigned long)gar.out.taken,(unsigned long)gar.out.frames);
    char text[110];const SgaCareer *me=som_gar_career();
    if(gar.m.format==SGA_SURVIVAL)snprintf(text,sizeof(text),"%u wave%s held|%u GP, %u medals",gar.stage,gar.stage==1u?"":"s",gar.got.gold,gar.got.medals);
    else if(gar.m.format==SGA_GAUNTLET)snprintf(text,sizeof(text),"%s|%u GP, %u medals",gar.out.won?"The gauntlet is run!":"The gauntlet holds",gar.got.gold,gar.got.medals);
    else if(gar.m.format==SGA_PRACTICE)snprintf(text,sizeof(text),"Practice over|dealt %lu, taken %lu",(unsigned long)gar.out.dealt,(unsigned long)gar.out.taken);
    else if(gar.got.champion)snprintf(text,sizeof(text),"CHAMPION of the %s!|%u GP, %u medals",gar_book.ev.kind==SGA_EV_CUP?"cup":"league",gar.got.gold,gar.got.medals);
    else if(gar.got.promoted>0)snprintf(text,sizeof(text),"Victory! You are now %s|%d (%+d), %u GP",sga_division[sga_div(me->rating)].name,me->rating,gar.got.delta,gar.got.gold);
    else snprintf(text,sizeof(text),"%s %u to %u|rating %d (%+d), %u GP",gar.out.won?"Victory!":"Defeat.",gar.won,gar.lost,me->rating,gar.got.delta,gar.got.gold);
    som_overlay_say(&overlay,text,240u);
    gar.phase=GAR_PAY;gar.until=frame_number+200ul;
}
/* Gold the book owes, through the game's own GOLD command. The debt is
 * struck out only once the game has taken it. 1: nothing left to hand over. */
static int som_gar_pay(uint8_t *ram){
    const unsigned gp=gar_book.owed;
    if(!gp)return 1;
    const uint8_t pay[4]={0x36,(uint8_t)gp,(uint8_t)(gp>>8),0x00};
    if(!som_arena_script(ram,pay,4u))return 0;
    gar_book.owed=0;som_gar_book_save();
    fprintf(stderr,"[som-ai] LISTS paid %u GP\n",gp);
    return 0;                                        /* the script runs now */
}

/* ---- menus: 4 answers at most, no digits in the game's box ---- */
static int som_gar_menu(uint8_t *ram){
    static const char *const main_[4]={"Duel","Team","Cup","More"},*const more[4]={"Survival","Gauntlet","League","More"};
    char prompt[100];
    static const char *const kind[4]={"Knight","Hunter","Monk","Others"},*const others[3]={"Shaman","Shadow","Back"},*const how[4]={"Gentle","Even","Hard","Master"};
    static const char *const third[4]={"Tag","Melee","War","More"},*const fourth[3]={"Bosses","Practice","Back"};
    if(gar.menu==5u)return som_exp_ask(ram,"One at a time, all at once, or a banner to hold?",third,4u);
    if(gar.menu==6u)return som_exp_ask(ram,"Bosses you have beaten, or some practice?",fourth,3u);
    if(gar.menu==2u)return som_exp_ask(ram,"Practice. Whom will you face?",kind,4u);
    if(gar.menu==3u)return som_exp_ask(ram,"Practice. Whom will you face?",others,3u);
    if(gar.menu==4u)return som_exp_ask(ram,"And how good should they be?",how,4u);
    if(gar.menu)return som_exp_ask(ram,"Waves without end, five stages, or a whole league?",more,4u);
    const unsigned mine=sga_div(gar_book.hero[gar.hero].rating);
    if(sga_event_open(&gar_book))snprintf(prompt,sizeof(prompt),"%s, your %s is not over. What will it be?",sga_division[mine].name,gar_book.ev.kind==SGA_EV_CUP?"cup":"league");
    else snprintf(prompt,sizeof(prompt),"You stand in %s. What will it be?",sga_division[mine].name);
    return som_exp_ask(ram,prompt,main_,4u);
}
static int som_gar_after(uint8_t *ram){
    char prompt[100];const unsigned f=gar.m.foes?gar.m.foe[0]:SGA_NOBODY;
    if(f<SGA_FIGHTERS)snprintf(prompt,sizeof(prompt),"%s: %s",sga_fighters[f].name,sga_farewell(&gar_book,f,!gar.out.won,gar.m.seed>>7));
    else snprintf(prompt,sizeof(prompt),"%s",gar.m.format==SGA_SURVIVAL?"The gates close. Once more?":"The crowd wants more. Once more?");
    const int event=gar.m.format==SGA_CUP||gar.m.format==SGA_LEAGUE;
    if(event&&!sga_event_open(&gar_book)){
        const unsigned c=gar_book.ev.champion;
        if(c<SGA_FIGHTERS)snprintf(prompt,sizeof(prompt),"%s takes the %s. Another?",sga_fighters[c].name,gar_book.ev.kind==SGA_EV_CUP?"cup":"league");
    }
    const char *const way=gar.hub?"Castle":"Home",*const again[2]={"Again",way},*const next[2]={"Next",way},*const duel[3]={"Next","Rematch",way};
    if(gar.m.format==SGA_DUEL)return som_exp_ask(ram,prompt,duel,3u);
    return som_exp_ask(ram,prompt,event&&sga_event_open(&gar_book)?next:again,2u);
}
static void som_gar_answer(const uint8_t *ram){
    const int k=expedition.chosen;
    if(gar.phase==GAR_MENU_ANSWER){
        static const uint8_t main_[4]={SGA_DUEL,SGA_TEAM,SGA_CUP,0},more[4]={SGA_SURVIVAL,SGA_GAUNTLET,SGA_LEAGUE,0},third[4]={SGA_TAG,SGA_FREE,SGA_WAR,0};
        if(k<0||k>3){if(gar.menu){gar.menu=0;gar.phase=GAR_MENU;}else if(gar.hub)gar.phase=GAR_HUB;else{fprintf(stderr,"[som-ai] LISTS nothing chosen\n");memset(&gar,0,sizeof(gar));}return;}
        if(!gar.menu&&k==3){gar.menu=1;gar.phase=GAR_MENU;return;}
        if((gar.menu==1u||gar.menu==5u)&&k==3){gar.menu=gar.menu==1u?5u:6u;gar.phase=GAR_MENU;return;}
        if(gar.menu==6u){
            if(k){gar.menu=k==1?2u:0u;gar.phase=GAR_MENU;return;}
            if(gar.hub){gar.bosses=1;gar.phase=GAR_HOME;return;}                 /* home first: the rush is a visit of its own */
            memset(&gar,0,sizeof(gar));som_rush_open();
            som_live_wram()[0xCF00u+SOM_ARENA_FLAG]=SOM_ARENA_RUSH;return;        /* Watts' room does the rest */
        }
        if(gar.menu>=2u&&gar.menu<=4u){                                    /* practice: a discipline, then how good */
            static const uint8_t kind[4]={SOM_GCLASS_KNIGHT,SOM_GCLASS_HUNTER,SOM_GCLASS_MONK,0},others[3]={SOM_GCLASS_SHAMAN,SOM_GCLASS_SHADOW,0};
            static const int16_t how[4]={-250,0,250,1100};
            if((gar.menu==2u&&k==3)||(gar.menu==3u&&k==2)){gar.menu=gar.menu==2u?3u:2u;gar.phase=GAR_MENU;return;}
            if(gar.menu<4u){gar.kind=gar.menu==2u?kind[k]:others[k];gar.menu=4;gar.phase=GAR_MENU;return;}
            gar.better=how[k];som_gar_draw(ram,SGA_PRACTICE,sga_all());return;
        }
        const unsigned format=gar.menu==5u?third[k]:gar.menu?more[k]:main_[k];
        if((format==SGA_TEAM||format==SGA_TAG)&&som_gar_present(ram)<2u){som_arena_say("A team needs two of you");if(gar.hub)gar.phase=GAR_HUB;else memset(&gar,0,sizeof(gar));return;}
        if(format==SGA_CUP&&sga_event_open(&gar_book)&&gar_book.ev.kind==SGA_EV_LEAGUE){som_gar_draw(ram,SGA_LEAGUE,sga_all());return;}
        if(format==SGA_LEAGUE&&sga_event_open(&gar_book)&&gar_book.ev.kind==SGA_EV_CUP){som_gar_draw(ram,SGA_CUP,sga_all());return;}   /* one at a time */
        som_gar_draw(ram,format,sga_all());return;
    }
    const int rematch=gar.m.format==SGA_DUEL&&k==1;
    if(k==0||rematch)som_gar_draw(ram,gar.m.format,rematch?1u<<gar.m.foe[0]:sga_all());
    else gar.phase=som_gar_back();
}

#include "som_arena_hub_play.h"
/* ---- the frame ---- */
static void som_gar_frame(void){
    uint8_t *ram=som_live_wram();
    if(ram){som_rush_watch(ram);som_hub_goods(ram);}
    if(!gar.phase||!ram)return;
    som_gar_look_ahead(ram);
    if(gar.lose&&gar.phase==GAR_FIGHT){gar.lose=0;for(unsigned who=0;who<3u;who++)if(!(gar.benched>>who&1u))som_put_word(ram+0xE182u+0x200u*who,0);}
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    if(gar.phase==GAR_MENU_ANSWER||gar.phase==GAR_AFTER_ANSWER){if(som_exp_answered(ram))som_gar_answer(ram);return;}
    if(gar.phase==GAR_MAKE){som_gar_make(ram);return;}
    if(gar.phase==GAR_HUB_ANSWER){som_hub_answer(ram);return;}
    if(gar.phase==GAR_HUB_MAKE){som_hub_make(ram);return;}
    if(gar.phase==GAR_MENU){
        if(map!=(gar.hub?SNT_MAP:gar.origin)){memset(&gar,0,sizeof(gar));return;}
        if(gar_book.owed&&!som_gar_pay(ram))return;                          /* a debt from a visit that was cut short */
        if(!gar.until)gar.until=frame_number+900ul;
        if(som_gar_menu(ram)){gar.phase=GAR_MENU_ANSWER;gar.asked=frame_number;gar.until=0;}
        else if(frame_number>=gar.until){fprintf(stderr,"[som-ai] LISTS menu %u would not open\n",gar.menu);if(gar.hub){gar.phase=GAR_HUB;gar.until=0;}else memset(&gar,0,sizeof(gar));}
        return;
    }
    if(!som_mode_is(&mode_state,SOM_MODE_LISTS)){                             /* home, or never arrived */
        fprintf(stderr,"[som-ai] LISTS over (%s): %u match(es) played\n",som_mode_end_names[mode_state.ended<=SOM_MODE_END_FAILED?mode_state.ended:0],gar.played);
        const int bosses=gar.bosses&&mode_state.ended==SOM_MODE_END_NORMAL;
        som_gar_reset();
        if(bosses){som_rush_open();ram[0xCF00u+SOM_ARENA_FLAG]=SOM_ARENA_RUSH;}
        return;
    }
    if(map!=SNT_MAP)return;
    if(gar.phase==GAR_HUB_GO||gar.phase==GAR_HUB){som_hub_frame(ram);return;}
    if(gar.phase>=GAR_INTRO&&gar.phase<=GAR_FIGHT&&ram[0xE4]==1u&&(gar.benched&6u))som_gar_bench(ram,gar.benched&6u);    /* the game may bring them back */
    if(gar.phase>=GAR_COME&&gar.phase<=GAR_FIGHT&&ram[0xE4]==1u&&ram[0xE000]==1u)som_gar_foes(ram);
    const unsigned leave=(1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
    if(gar.phase>=GAR_INTRO&&gar.phase<=GAR_BREAK&&!gar.leaving&&(gar.won<gar.m.wins_needed||gar.m.format==SGA_SURVIVAL||gar.m.format==SGA_GAUNTLET)&&!ram[0xD0]&&(som_intro_physical_buttons()&leave)==leave){
        gar.leaving=1;gar.lost=gar.m.wins_needed;gar.won=0;                  /* giving up is losing the match, not the way home */
        fprintf(stderr,"[som-ai] LISTS the party gives up\n");som_arena_say("You give up the match");
        som_gar_clear_foes(ram);gar.phase=GAR_BREAK;gar.round_result=3;gar.until=frame_number+90ul;
    }
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;
    if(gar.phase==GAR_OUT)return;
    if(gar.phase==GAR_GO){
        if(mode_state.phase!=SOM_MODE_ACTIVE||som_clone_pending)return;
        gar.stage=0;gar.phase=GAR_INTRO;gar.until=0;
        fprintf(stderr,"[som-ai] LISTS on the ground: %s\n",som_biomes[gar.m.land].name);
    }
    if(gar.phase==GAR_INTRO){
        if(!gar.until){
            gar.began=0;som_gar_dismiss();som_gar_cast(ram);som_gar_purse(0);som_gar_purse(1);
            const unsigned active=som_pad1_member_in(ram)%3u;
            if(!(gar.stage&&gar.m.format==SGA_GAUNTLET)&&!(gar.stage&&gar.m.format==SGA_SURVIVAL))som_gar_refresh(ram);
            if(gar.m.heroes==1u&&!gar.benched){gar.hero=active;som_gar_bench(ram,7u&~(1u<<active));}
            som_gar_intro();
        }
        if(gar.greet&&frame_number+180ul>=gar.until){       /* its own words, on two lines */
            char line[80];const char *say=sga_greeting(&gar_book,gar.who[0],gar.hero,gar.m.seed>>4);size_t at=strlen(say);
            if(at>30u)for(at=30u;at&&say[at]!=' ';)at--;
            snprintf(line,sizeof(line),"%.*s%s%s",(int)at,say,say[at]?"|":"",say[at]?say+at+1:"");
            som_overlay_say(&overlay,line,170u);gar.greet=0;
        }
        if(frame_number<gar.until)return;
        gar.phase=GAR_CALL;
    }
    if(gar.m.format==SGA_TAG&&gar.phase>=GAR_CALL&&gar.phase<=GAR_FIGHT){
        const unsigned select=1u<<RETRO_DEVICE_ID_JOYPAD_SELECT,held=som_intro_physical_buttons()&select;
        if(held&&!gar.select)som_gar_tag_ask(ram,0);
        gar.select=held;
        if(som_gar_tag_frame(ram))return;
        som_gar_tag_rules(ram);
    }
    if(gar.m.format==SGA_WAR&&gar.began&&gar.phase>=GAR_CALL&&gar.phase<=GAR_FIGHT){
        const int r=som_gar_war(ram);
        if(r!=SGA_WAR_ON){
            fprintf(stderr,"[som-ai] LISTS the war is %s: banner %d, host %u, commander %s\n",r==SGA_WAR_WON?"won":"lost",gar.war.hold,gar.war.troops,gar.war.commander==2?"down":"not beaten");
            som_gar_clear_foes(ram);som_arena_say(r==SGA_WAR_WON?gar.war.commander==2?"Their commander has fallen!":"The banner is ours!":"The banner is lost");
            if(r==SGA_WAR_WON)som_gar_round_won();
            else{gar.lost++;gar.round_result=2;gar.out.frames+=(uint32_t)(frame_number-gar.began);gar.phase=GAR_BREAK;gar.until=frame_number+150ul;}
            return;
        }
    }
    if(gar.phase==GAR_CALL){
        for(unsigned k=0;k<3u;k++){uint8_t *m=ram+0xE600u+0x200u*k;if((int)k!=familiar.slot&&m[0]&&m[0x180]==0xEAu)m[0]=0;}     /* a chest left lying holds one of the three places */
        if(!som_gar_call(ram))return;
        if(!gar.met&&!gar.gone)gar.cursor=combat.next_seq?combat.next_seq-1u:0u;
        gar.phase=GAR_COME;gar.until=frame_number+150ul;gar.calls++;return;
    }
    if(gar.phase==GAR_COME){
        unsigned missing=0,here=0;for(unsigned k=0;k<gar.foes;k++){missing+=!gar.state[k];here+=gar.state[k]!=0u&&gar.state[k]!=3u;}
        if(missing&&frame_number>=gar.until){
            fprintf(stderr,"[som-ai] LISTS call %u: %u of %u here; slots",gar.calls,gar.met,gar.foes);
            for(unsigned k=0;k<3u;k++){const uint8_t *m=ram+0xE600u+0x200u*k;fprintf(stderr," %02X/%02X/%u@%u,%u",m[0],m[0x180],som_word(m+0x182),som_word(m+2)/16u,som_word(m+4)/16u);}
            fprintf(stderr,"; entries");
            for(unsigned k=0;k<gar.foes;k++){const uint8_t *e=ram+SOM_ARENA_LIST+16u*k;fprintf(stderr," %u:",gar.state[k]);for(unsigned i=0;i<12u;i++)fprintf(stderr,"%02X",e[i]);}
            fprintf(stderr,"; hero %u,%u\n",som_word(ram+0xE002u)/16u,som_word(ram+0xE004u)/16u);
        }
        if(here&&missing&&frame_number>=gar.until&&gar.calls<4u){                                    /* a slot was taken, or the place is out of sight: call the rest nearer */
            for(unsigned k=0;k<gar.foes;k++)if(!gar.state[k])som_gar_near(ram,k);
            gar.phase=GAR_CALL;return;
        }
        if(!missing||(here&&frame_number>=gar.until)){
            for(unsigned k=0;k<gar.foes;k++)if(!gar.state[k]){gar.state[k]=2;gar.gone++;ram[SOM_ARENA_LIST+16u*k+9u]=0xFF;
                fprintf(stderr,"[som-ai] LISTS %s did not come\n",som_gar_foe_name(k));}
            gar.phase=GAR_FIGHT;
            gar.blow=frame_number;
            if(!gar.began){
                gar.began=frame_number;gar.tagged=gar.foe_tagged=frame_number;
                memset(&gar.lab,0,sizeof(gar.lab));
                if(som_lab_hands(gar.pilot)){
                    const unsigned who=som_pad1_member_in(ram)%3u,cls=som_disc_member_class(&disciplines,who);
                    const uint8_t *h=ram+0xE000u+0x200u*who;
                    fprintf(stderr,"[som-ai] LISTS LAB land %s seed %u pilot %u class %u level %u hp %u/%u mp %u/%u\n",
                        som_biomes[gar.m.land].name,(unsigned)gar.m.seed,gar.pilot,cls,
                        cls<SOM_DISCIPLINE_COUNT?som_lv(who,cls):0u,som_word(h+0x182),som_word(h+0x184),
                        (unsigned)h[0x186],(unsigned)h[0x187]);
                }
                som_overlay_say(&overlay,"Fight!",60u);
            }
        }else if(frame_number>=gar.until){
            if(gar.calls<9u){for(unsigned k=0;k<gar.foes;k++)if(!gar.state[k])som_gar_near(ram,k);gar.phase=GAR_CALL;}
            else{fprintf(stderr,"[som-ai] LISTS nobody came: no contest\n");som_arena_say("Nobody came|no contest");gar.phase=som_gar_back();}
            return;
        }else return;
    }
    if(gar.phase==GAR_FIGHT){
        som_place_keep(ram);
        if(gar.m.format==SGA_FREE)som_gar_free(ram);
        if(gar.m.format!=SGA_WAR&&gar.gone>=gar.foes){
            if(gar.m.format==SGA_FREE)fprintf(stderr,"[som-ai] LISTS last one standing: %u blows between the others\n",gar.brawl);
            som_gar_round_won();return;
        }
        som_gar_stall(ram);if(gar.phase!=GAR_FIGHT)return;
        if(gar.m.format!=SGA_CUP&&gar.m.format!=SGA_LEAGUE&&gar.m.format!=SGA_PRACTICE)som_exp_dangers(ram);
        if(!gar.cheered&&gar.named&&gar.foes==1u&&gar.hp[0]*4u<=gar.max[0]){char t[60];gar.cheered=1;snprintf(t,sizeof(t),"%s is reeling!",som_gar_foe_name(0));som_arena_say(t);}
        if(gar.m.format!=SGA_SURVIVAL&&gar.m.format!=SGA_WAR&&gar.m.format!=SGA_TAG&&gar.m.format!=SGA_FREE&&frame_number-gar.began>=SOM_GAR_ROUND_FRAMES){
            unsigned ours=0,most=0,theirs=0,full=0;
            for(unsigned who=0;who<3u;who++)if(!(gar.benched>>who&1u)&&ram[0xE000u+0x200u*who]==1u){ours+=som_word(ram+0xE182u+0x200u*who);most+=som_word(ram+0xE184u+0x200u*who);}
            for(unsigned k=0;k<gar.foes;k++){theirs+=gar.state[k]==1u?gar.hp[k]:0u;full+=gar.max[k];}
            const int win=ours*(full?full:1u)>=theirs*(most?most:1u);
            som_arena_say(win?"Time!|the judges give it to you":"Time!|the judges give it to them");
            som_gar_clear_foes(ram);fprintf(stderr,"[som-ai] LISTS time: %u of %u against %u of %u\n",ours,most,theirs,full);
            if(win)som_gar_round_won();else{gar.lost++;gar.round_result=2;gar.out.frames+=(uint32_t)SOM_GAR_ROUND_FRAMES;gar.phase=GAR_BREAK;gar.until=frame_number+150ul;}
        }
        return;
    }
    if(frame_number<gar.until)return;
    if(gar.phase==GAR_BREAK){
        memset(expedition.mark,0,sizeof(expedition.mark));
        gar.round++;gar.until=0;
        if(gar.m.format==SGA_SURVIVAL||gar.m.format==SGA_GAUNTLET){
            if(gar.round_result==1u){
                gar.stage++;
                if(gar.stage<(gar.m.format==SGA_SURVIVAL?SGA_WAVES:SGA_STAGES)){
                    if(gar.m.format==SGA_SURVIVAL)som_arena_heal(ram,gar.stage%5u?8u:35u);        /* a breath; more after a named one */
                    gar.phase=GAR_INTRO;return;
                }
            }
            gar.phase=GAR_RESULT;
        }else gar.phase=gar.won>=gar.m.wins_needed||gar.lost>=gar.m.wins_needed?GAR_RESULT:GAR_INTRO;
        if(gar.phase==GAR_INTRO)return;
    }
    if(gar.phase==GAR_RESULT){
        som_gar_dismiss();som_gar_purse(0);som_gar_settle();return;
    }
    if(gar.phase==GAR_PAY){
        if(gar.m.format==SGA_TAG&&gar.boy_down){if(som_arena_carry_home(ram,SOM_ARENA_STAY)){gar.boy_down=0;gar.benched&=6u;}return;}
        if(!som_gar_pay(ram))return;
        gar.phase=gar.leaving?som_gar_back():GAR_AFTER;
        return;
    }
    if(gar.phase==GAR_AFTER){if(som_gar_after(ram)){gar.phase=GAR_AFTER_ANSWER;gar.asked=frame_number;}return;}
    if(gar.phase==GAR_HOME){
        som_gar_unbench(ram);
        if(!som_arena_carry_home(ram,som_mode_way_out(&mode_state)))return;       /* stands everybody up, then the way back */
        gar.boy_down=0;gar.benched=0;som_gar_dismiss();som_gar_purse(0);
        const unsigned act=som_mode_end(&mode_state,SOM_MODE_END_NORMAL,(uint32_t)frame_number);
        som_mode_apply(&mode_state,act&~SOM_ACT_VITALS_ENTRY,ram);som_mode_log("leaving");
        char text[64];snprintf(text,sizeof(text),"Until next time|%lu medals in all",(unsigned long)gar_book.medals);
        som_overlay_say(&overlay,text,240u);gar.phase=GAR_OUT;
    }
}
/* The line at the top and the opponents' strength under it. */
static int som_gar_seen(const uint8_t *ram){
    return gar.phase>=GAR_INTRO&&gar.phase<=GAR_BREAK&&ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&!ram[0xD0]&&(som_word(ram+0xDC)&0x1FFu)==SNT_MAP;
}
static void som_gar_view(const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    if(!som_gar_seen(ram))return;
    char line[64];const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    if(gar.m.format==SGA_SURVIVAL)snprintf(line,sizeof(line),"Wave %u: %u left",gar.stage+1u,gar.foes-gar.gone);
    else if(gar.m.format==SGA_GAUNTLET)snprintf(line,sizeof(line),"Stage %u of %u: %u left",gar.stage+1u,SGA_STAGES,gar.foes-gar.gone);
    else if(gar.m.format==SGA_WAR)snprintf(line,sizeof(line),"Banner %d of 100%s, host %u",gar.war.hold,som_gar_banner_way(ram),gar.war.troops);
    else if(gar.m.format==SGA_TAG||gar.m.format==SGA_FREE)snprintf(line,sizeof(line),"%s: %u left",sga_format_names[gar.m.format],gar.foes-gar.gone);
    else snprintf(line,sizeof(line),"%s: %u to %u",sga_format_names[gar.m.format],gar.won,gar.lost);
    som_overlay_label(overlay_frame,width,height,pitch,pixel_format,line,128,3,1,som_overlay_color(pixel_format,255,226,150));
    if(gar.phase!=GAR_FIGHT)return;
    const unsigned n=!gar.named?0u:gar.m.format==SGA_WAR?(gar.war.commander==1?1u:0u):gar.foes;
    for(unsigned k=0;k<n;k++){
        if(gar.who[k]>=SGA_FIGHTERS)continue;
        const unsigned w=60u,x=128u-(n*(w+8u)-8u)/2u+k*(w+8u),y=24u,have=gar.state[k]==3u&&!gar.max[k]?w:(gar.state[k]&1u)&&gar.max[k]?w*gar.hp[k]/gar.max[k]:0u;
        som_overlay_label(overlay_frame,width,height,pitch,pixel_format,som_gar_foe_name(k),(int)(x+w/2u),14,1,som_overlay_color(pixel_format,235,235,245));
        som_overlay_fill(overlay_frame,pitch,pixel_format,(x-1u)*sx,(y-1u)*sy,(w+2u)*sx,5u*sy,som_overlay_color(pixel_format,28,32,48));
        if(have)som_overlay_fill(overlay_frame,pitch,pixel_format,x*sx,y*sy,have*sx,3u*sy,gar.state[k]==3u?som_overlay_color(pixel_format,130,110,120):som_overlay_color(pixel_format,230,90,70));
    }
}
/* The test player: real buttons. In the menus the first answer, or the last
 * one (Home) once it has played enough. */
static int som_gar_piloted(void){return gar.pilot&&gar.phase!=GAR_OFF;}
static int som_gar_hands(void){return som_lab_hands(gar.pilot)&&gar.phase==GAR_FIGHT;}
static int som_gar_command(const char *command);
static uint16_t som_gar_pilot(void){
    uint8_t *ram=som_live_wram();
    if(!ram||!som_gar_piloted())return 0;
    if((gar.pilot==2u||som_lab_healed(gar.pilot))&&gar.phase==GAR_FIGHT)som_pilot_heal(ram);
    if(gar.phase==GAR_HUB||gar.phase==GAR_HUB_ANSWER)return som_hub_pilot(ram);
    if(gar.phase==GAR_MENU_ANSWER||gar.phase==GAR_AFTER_ANSWER){
        const unsigned long at=frame_number-gar.asked;                      /* the box writes its text first */
        const unsigned right=gar.phase==GAR_MENU_ANSWER?gar.path>>(4u*gar.menu)&3u:gar.phase==GAR_AFTER_ANSWER&&gar.played>=gar.plays?gar.m.format==SGA_DUEL?2u:1u:0u;
        if(at>=240ul&&at<240ul+30ul*right)return (at-240ul)%30ul<4ul?1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT:0u;
        return at>=360ul&&at%60ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    }
    if(ram[0xD0])return frame_number%50ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    if(gar.phase!=GAR_FIGHT||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP)return 0;
    if(gar.m.format==SGA_TAG&&frame_number%700ul==0ul)som_gar_tag_ask(ram,0);
    if(gar.pilot==3u){if((frame_number-gar.began)%200ul==150ul)(void)som_gar_command("lists_win");return 0;}   /* "wins": the way through, not the fight */
    const unsigned who=som_pad1_member_in(ram)%3u;
    const uint8_t *h=ram+0xE000u+0x200u*who,*foe=NULL;long best=-1;int gx=0,gy=0;
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.state[k]!=1u||gar.slot[k]>2u)continue;
        const uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];const long dx=(long)som_word(m+2)-(long)som_word(h+2),dy=(long)som_word(m+4)-(long)som_word(h+4),d=dx*dx+dy*dy;
        if(best<0||d<best){best=d;gx=(int)som_word(m+2);gy=(int)som_word(m+4);foe=m;}
    }
    if(!foe)return 0;
    const uint16_t basic=som_pilot_buttons(ram,gx,gy,1);
    if(!som_lab_tactical(gar.pilot))return basic;
    const int dx=gx-(int)som_word(h+2),dy=gy-(int)som_word(h+4);
    const uint16_t away=abs(dx)>abs(dy)?
        (uint16_t)(1u<<(dx>0?RETRO_DEVICE_ID_JOYPAD_LEFT:RETRO_DEVICE_ID_JOYPAD_RIGHT)):
        (uint16_t)(1u<<(dy>0?RETRO_DEVICE_ID_JOYPAD_UP:RETRO_DEVICE_ID_JOYPAD_DOWN));
    const SomLabView v={som_disc_member_class(&disciplines,who),(unsigned)(abs(dx)+abs(dy)),
        h[0x1E4],h[0x186],som_word(h+0x182),som_word(h+0x184),
        !h[0x1C]&&!h[0x60]&&!h[0x19B]&&!som_status_locked(h),foe[0x1C]==0x80u,
        (abs(dx)<10||abs(dy)<10),familiar.slot>=0,away,basic,som_super_state(who)};
    return som_lab_buttons(&gar.lab,&v,(uint32_t)(frame_number-gar.began));
}
/* Once a frame, however often the pad is read. */
static uint16_t som_gar_hands_buttons(void){
    static unsigned long at;static uint16_t b;
    if(at!=frame_number){at=frame_number;b=som_gar_pilot();}
    return b;
}
/* hub / hub_go ROLE / hub_info, lists FORMAT / lists_win / lists_lose / lists_info (tests) */
static int som_gar_command(const char *command){
    uint8_t *ram=som_live_wram();char what[24];unsigned v;
    if(!ram||!on_turbo)return 0;
    if(!strncmp(command,"lists_hub",9))return som_hub_command(ram,command);
    if(!strncmp(command,"lists_pilot",11)){
        char pilot[24]="";
        const int n=sscanf(command,"lists_pilot %23s %u",pilot,&v);
        const unsigned requested=!strcmp(pilot,"off")?0u:!strcmp(pilot,"healed")?2u:!strcmp(pilot,"wins")?3u:
            !strcmp(pilot,"hands")?LAB_BASIC_HEALED:!strcmp(pilot,"hands_live")?LAB_BASIC:
            !strcmp(pilot,"tactics")?LAB_TACTICAL:!strcmp(pilot,"tactics_healed")?LAB_TACTICAL_HEALED:1u;
        if(som_lab_hands(requested)){
            const char *tests=getenv("FLXTR_SOM_TEST_COMMANDS");
            if(!tests||strcmp(tests,"1"))return 0;
        }
        gar.pilot=requested;if(n==2)gar.plays=v;
        memset(&gar.lab,0,sizeof(gar.lab));return 1;
    }
    if(sscanf(command,"lists_path %x",&v)==1){gar.path=v;return 1;}     /* the answers in the menus, one hex digit each, the first is the lowest */
    if(!strncmp(command,"lists_rush",10)&&!som_mode_busy(&mode_state)){som_gar_book_load();som_rush_open();rush.wins=strstr(command,"wins")!=NULL;ram[0xCF00u+SOM_ARENA_FLAG]=SOM_ARENA_RUSH;return 1;}
    if(!strcmp(command,"lists_win")&&rush.on&&rush.phase==2u){for(unsigned k=0;k<3u;k++){uint8_t *m=ram+0xE600u+0x200u*k;if(m[0]==1u&&som_word(m+0x182))som_queue_damage(m,999u,som_pad1_member_in(ram),SOM_ABIL_OTHER);}return 1;}
    if(!strcmp(command,"lists_tag")&&gar.phase==GAR_FIGHT){som_gar_tag_ask(ram,0);return 1;}
    if(!strcmp(command,"lists_win")&&gar.phase==GAR_FIGHT){                  /* by the game's own damage */
        for(unsigned k=0;k<gar.foes;k++)if(gar.state[k]==1u){uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
            som_put_word(m+2,(uint16_t)(som_word(h+2)+24u*k));som_put_word(m+4,(uint16_t)(som_word(h+4)-16u));som_queue_damage(m,999u,som_pad1_member_in(ram),SOM_ABIL_OTHER);}
        return 1;
    }
    if(!strcmp(command,"lists_lose")&&gar.phase>=GAR_GO&&gar.phase<=GAR_FIGHT){gar.lose=1;return 1;}      /* between two fighters: as soon as the next stands there */
    if(!strcmp(command,"lists_stray")&&gar.phase==GAR_FIGHT){               /* behind the walls, where nobody gets */
        for(unsigned k=0;k<gar.foes;k++)if(gar.state[k]==1u){uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);som_put_word(m+2,(uint16_t)(som_word(h+2)-16u));som_put_word(m+4,24u);}
        return 1;
    }
    if(!strcmp(command,"lists_time")&&gar.phase==GAR_FIGHT){gar.began=frame_number-SOM_GAR_ROUND_FRAMES;return 1;}
    if(!strncmp(command,"lists_reload",12)&&!gar.phase){          /* as after a new start: the book from the disk; N: gold a visit cut short still owes */
        if(sscanf(command,"lists_reload %u",&v)==1){gar_book.owed=v;(void)som_gar_book_save();}
        memset(&gar_book,0,sizeof(gar_book));gar_book_ready=0;return 1;
    }
    if(!strcmp(command,"lists_info")){
        unsigned stand=0,foreign=0;for(unsigned i=0;i<general_count;i++){stand+=generals[i].id&&generals[i].home_map==SOM_GEN_LISTS_MAP;foreign+=generals[i].id&&generals[i].home_map!=SOM_GEN_LISTS_MAP;}
        som_gar_book_load();
        fprintf(stderr,"[som-ai] LISTS info: phase %u, next %lu, settled %lu, owed %lu, medals %lu, rating %d %d %d team %d, survival %u, gauntlet %u, stand-ins %u, benched %u, generals %u, ring %02X %02X %02X, rush %u, wars %u\n",
                gar.phase,(unsigned long)gar_book.next,(unsigned long)gar_book.settled,(unsigned long)gar_book.owed,(unsigned long)gar_book.medals,gar_book.hero[0].rating,
                gar_book.hero[1].rating,gar_book.hero[2].rating,gar_book.team.rating,gar_book.survival,gar_book.gauntlet,stand,gar.benched,foreign,ram[0xCC48],ram[0xCC49],ram[0xCC4A],gar_book.rush,gar_book.wars);
        return 1;
    }
    if(sscanf(command,"lists %23s",what)==1){
        if(!strcmp(what,"open"))return som_gar_open(ram);
        for(unsigned f=0;f<SGA_FORMATS;f++)if(!strncmp(what,sga_format_names[f],4)||((what[0]|32)==(sga_format_names[f][0]|32)&&!strncmp(what+1,sga_format_names[f]+1,2))){
            const unsigned pilot=gar.pilot,plays=gar.plays;
            if(!som_gar_open(ram))return 0;
            gar.pilot=pilot;gar.plays=plays;
            unsigned foe=SGA_NOBODY,land=SBIO_NONE;char l[24]="";
            if(sscanf(command,"lists %*s %u %23s",&foe,l)>=1&&foe<SGA_FIGHTERS)som_gar_draw(ram,f,1u<<foe);else som_gar_draw(ram,f,sga_all());
            if((land=sbio_find(l))<SBIO_COUNT)gar.m.land=(uint8_t)land;
            return 1;
        }
    }
    return 0;
}
