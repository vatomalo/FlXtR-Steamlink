/* The Expedition in the game: included once by som_ai_proxy.c, whose state
 * and helpers it uses. The rules are in som_expedition.h; places come from
 * the same worker, cache and shared map 503 as the Town of Shadows, travel
 * and defeat from the mode policy. */
enum {EXP_OFF,EXP_MAKE,EXP_GO,EXP_PLAY,EXP_PAY,EXP_GATE,EXP_RELIC,EXP_RELIC_ANSWER,EXP_ROAD,EXP_ROAD_ANSWER,EXP_HOME,EXP_OUT};
#define SOM_EXP_RECORD_FILE "/home/apps/retroarch/cores/experimental/som_expedition.txt"
#define SOM_EXP_MARKS 3u
#define SOM_EXP_WAIT_MS 45000.0      /* a slow land on the Steam Link takes 15 s of its processor */
static struct {
    unsigned phase,origin,foes,spawned,gone,earned,earned_land;unsigned long until,cleared;double deadline;
    uint8_t state[SEX_FOES],record[3],feather;uint16_t hp[SEX_FOES];      /* 0 not met, 1 met, 2 beaten; its HP when last seen */
    struct {int x,y;unsigned long at;uint8_t ticks;} mark[SOM_EXP_MARKS];unsigned long danger;
    MpMenuScript menu;uint8_t live;int chosen;uint8_t ended,champion_seen;unsigned long call;unsigned calls,sum,ahead;unsigned long moved;
    int gate_x,gate_y;uint8_t gate_armed,relic_done;unsigned long pilot;
} expedition;
static SntTown exp_place;                /* the place the party stands in */
static SexRun exp_run;
static SexRecord exp_record;static int exp_record_ready;
static void som_exp_record_load(void){
    char text[512];size_t n=0;
    if(exp_record_ready)return;
    exp_record_ready=1;
    FILE *f=fopen(SOM_EXP_RECORD_FILE,"r");
    if(f){n=fread(text,1,sizeof(text)-1u,f);fclose(f);}
    text[n]=0;
    if(!sex_read(&exp_record,text)&&n){           /* never overwrite what could not be read */
        rename(SOM_EXP_RECORD_FILE,SOM_EXP_RECORD_FILE ".bad");
        fprintf(stderr,"[som-ai] EXPEDITION record unreadable, kept as .bad\n");
    }
}
static void som_exp_record_save(void){
    char text[512];const size_t n=sex_write(&exp_record,text,sizeof(text));
    FILE *f=n?fopen(SOM_EXP_RECORD_FILE ".tmp","w"):NULL;int ok=f!=NULL;
    if(f){ok=fwrite(text,1,n,f)==n;if(fclose(f))ok=0;}
    if(!ok||rename(SOM_EXP_RECORD_FILE ".tmp",SOM_EXP_RECORD_FILE))fprintf(stderr,"[som-ai] EXPEDITION record could not be saved\n");
}
static void som_exp_reset(void){
    if(expedition.phase)snt_worker_cancel();
    memset(&expedition,0,sizeof(expedition));
}
static int som_gar_seen(const uint8_t *ram);
static int som_gar_banner_on(void);
static void som_gar_banner_draw(const uint8_t *ram,const SomPsiDraw *d);
/* The party is on a trek, in the lists or at night work: all live in the shared map 503. */
static int som_exp_active(void){return expedition.phase!=EXP_OFF||som_gar_active()||som_spy_active()||som_it_active();}
static const uint8_t *som_exp_records(void){return som_rom_at(0xD01C00u,29u*0x57u);}
static const char *som_exp_land(unsigned biome,char out[40]){
    const char *t=som_biomes[biome%SBIO_COUNT].title;unsigned i=0;
    for(;t[i]&&i<39u;i++)out[i]=t[i]>='A'&&t[i]<='Z'?(char)(t[i]+32):t[i];
    out[i]=0;return out;
}
/* May a visit to a generated place begin here and now? -1: not now, nothing
 * said; 0: no road leads out from this map; 1: yes, `*map` is where the party stands. */
static int som_road_open(const uint8_t *ram,unsigned *map){
    const uint8_t *table=som_rom_at(0xC83000u,0x1000u);
    if(!ram||!som_exp_records()||!table||som_exp_active()||!som_overlay_field()||som_mode_busy(&mode_state)||shadow_agents.active||
       native_town.stage||snt_pending.active||shadow_request.choice||town.active||som_clone_pending)return -1;
    size_t size=0;uint8_t *live=backend_rom?backend_rom(&size):NULL;
    *map=som_word(ram+0xDC)&0x1FFu;
    return snt_space(live,size,native_town_installed)&&snt_space(patched_rom,som_rom_size,native_town_installed)&&
        *map<SOMG_MAP&&som_arena_transition_to(table,*map,som_word(ram+0x10E))>=0;
}
/* Watts' yes, or the test command. The party waits where it is until the
 * worker has the first place. */
static int som_exp_start(const uint8_t *ram,uint32_t seed,unsigned biome){
    const uint8_t *records=som_exp_records();unsigned map=0;const int road=som_road_open(ram,&map);
    if(road<0)return 0;
    if(!road){
        fprintf(stderr,"[som-ai] EXPEDITION cannot start from map %u\n",map);
        som_arena_say("No road leads out from here");return 0;
    }
    memset(&expedition,0,sizeof(expedition));
    sex_begin(&exp_run,seed,ram[0xE181u]+1u,records,biome);
    expedition.phase=EXP_MAKE;expedition.origin=map;expedition.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
    som_arena_say("Watts readies the road|wait here a moment");
    fprintf(stderr,"[som-ai] EXPEDITION begins from map %u: seed %08lX, party level %u\n",map,(unsigned long)seed,exp_run.level);
    return 1;
}
static void som_exp_finish(const char *how){
    exp_record.runs++;exp_record.finished+=expedition.ended==1u;exp_record.kills+=exp_run.kills;exp_record.gold+=exp_run.gold;
    exp_record.lands|=exp_run.seen;
    som_exp_record_save();
    if(expedition.ended==1u||mode_state.ended==SOM_MODE_END_DEFEAT||exp_run.depth>1u)       /* turned back at the first gate: no story */
        som_soc_news(mode_state.ended==SOM_MODE_END_DEFEAT?SC_CARRIED:SC_TRAVEL,0,som_land_said(exp_run.here.biome),"",expedition.origin);
    if(expedition.earned&&mode_state.ended!=SOM_MODE_END_DEFEAT)            /* the last land made safe, also when the party turned back after it */
        som_goods_brought(som_biomes[expedition.earned_land].name,expedition.earned,expedition.origin);
    fprintf(stderr,"[som-ai] EXPEDITION over (%s): depth %u, %u monsters, %u GP; runs %lu, finished %lu\n",how,exp_run.depth,
            exp_run.kills,exp_run.gold,(unsigned long)exp_record.runs,(unsigned long)exp_record.finished);
    memset(&expedition,0,sizeof(expedition));
}
/* Off to a generated place in the shared map; from the campaign (`first`) with
 * the mode's entry check and the way back. 0: not now, nothing was changed. */
static int som_place_travel(uint8_t *ram,SntTown *place,unsigned biome,unsigned mode,int first,unsigned map){
    size_t size=0;uint8_t *live=backend_rom?backend_rom(&size):NULL;int back=-1;
    if(!snt_space(live,size,native_town_installed)||!snt_space(patched_rom,som_rom_size,native_town_installed))return 0;
    if(!som_spell_over())return 0;
    if(first){
        const SomModeEntry entry={1,1,0,0,0,0};
        back=som_arena_transition_to(som_rom_at(0xC83000u,0x1000u),map,som_word(ram+0x10E));
        if(back<0||!som_mode_open(mode,&entry))return -1;
    }
    if(!som_arena_go(ram,SOMG_ARRIVAL,0))return 0;
    if(first)som_mode_begun(mode,ram,(unsigned)back);
    snt_put_lit_place(live,place,biome,1);
    som_clone_pending=&native_town_clone;som_clone_origin=map;som_clone_deadline=frame_number+180u;
    return 1;
}
/* The next place is ready: put it in the shared map and go there. */
static void som_exp_make(uint8_t *ram){
    static SntTown place;                /* the worker writes here: never the one in play */
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    const int first=!som_mode_is(&mode_state,SOM_MODE_EXPEDITION);
    const SomBiome *b=&som_biomes[exp_run.here.biome];
    snt_worker_hurry(1);
    if((first&&map!=expedition.origin)||snt_now_ms()>expedition.deadline){
        snt_worker_cancel();snt_worker_hurry(0);
        fprintf(stderr,"[som-ai] EXPEDITION place not made: %s\n",snt_now_ms()>expedition.deadline?"too slow":"the party walked off");
        if(first){som_arena_say("The expedition is called off");memset(&expedition,0,sizeof(expedition));}
        else{som_arena_say("The road ahead is closed");expedition.phase=EXP_HOME;}
        return;
    }
    const int r=snt_worker_request(exp_run.here.biome,b->sample[0],SEX_ROOMS,1u,sex_place_seed(&exp_run),&place);
    if(!r){
        if(!snt_worker_slow())return;
        exp_run.seen|=1u<<exp_run.here.biome;
        const unsigned quick=sbio_quick(exp_run.seed+exp_run.depth,exp_run.seen);
        fprintf(stderr,"[som-ai] EXPEDITION %s takes too long, the road leads to %s\n",b->name,som_biomes[quick].name);
        exp_run.here.biome=(uint8_t)quick;expedition.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;return;
    }
    if(r<0){                                         /* another land of the same trip */
        exp_run.seen|=1u<<exp_run.here.biome;
        const unsigned other=sex_land(&exp_run,som_exp_records(),exp_run.seed+exp_run.here.biome,0);
        fprintf(stderr,"[som-ai] EXPEDITION no place in %s, trying %s\n",b->name,som_biomes[other].name);
        if(exp_run.seen>>other&1u){expedition.deadline=0;return;}
        exp_run.here.biome=(uint8_t)other;return;
    }
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||som_clone_pending)return;
    expedition.foes=sex_place_foes(&exp_run,&place,som_exp_records());
    const int gone=som_place_travel(ram,&place,exp_run.here.biome,SOM_MODE_EXPEDITION,first,map);
    if(gone<0)expedition.deadline=0;
    if(gone<=0)return;
    snt_worker_hurry(0);
    memset(expedition.state,0,sizeof(expedition.state));memset(expedition.mark,0,sizeof(expedition.mark));
    memset(expedition.record,0xFF,sizeof(expedition.record));
    expedition.spawned=expedition.gone=0;expedition.champion_seen=0;expedition.call=frame_number+300ul;expedition.calls=expedition.ahead=0;expedition.moved=frame_number+600ul;
    exp_place=place;expedition.gate_armed=expedition.relic_done=0;
    {   /* the way on opens where the champion stood: the far end, on ground the party can reach */
        const uint8_t *e=place.records[expedition.foes?expedition.foes-1u:0u];
        expedition.gate_x=expedition.foes?16*e[2]+8:16*21+8;expedition.gate_y=expedition.foes?16*e[3]+8:16*30+8;
    }
    expedition.phase=EXP_GO;expedition.until=frame_number+600ul;
    fprintf(stderr,"[som-ai] EXPEDITION depth %u: %s%s, level %u, %u monsters, %u rooms\n",exp_run.depth,b->name,
            exp_run.here.risky?" (risky)":"",sex_level(&exp_run),expedition.foes,place.rooms);
}
/* While the party fights, both lands behind the gate are made in the
 * background, one after the other: the road then opens without a wait. */
static void som_exp_look_ahead(void){
    if(expedition.ahead>1u||exp_run.depth>=SEX_DEPTHS||frame_number%30ul)return;
    SexRun next=exp_run;sex_roads(&next,som_exp_records());sex_take_road(&next,expedition.ahead);
    const int r=snt_worker_request(next.here.biome,som_biomes[next.here.biome].sample[0],SEX_ROOMS,1u,sex_place_seed(&next),NULL);
    if(!r)return;
    fprintf(stderr,"[som-ai] EXPEDITION road %u ahead: %s %s\n",expedition.ahead+1u,som_biomes[next.here.biome].name,r>0?"ready":"failed");
    expedition.ahead++;
}
static int som_exp_alive(const uint8_t *m){return m[0]==1u&&m[0x180]<0x57u&&som_word(m+0x182)!=0u;}
/* Follows every monster of the place by the map record it was made from. */
/* Tiles to walk from (x,y), over the floor of the place in play. */
static void som_exp_steps(int x,int y,uint16_t far[SOMG_CELLS]){
    static uint16_t q[SOMG_CELLS];unsigned head=0,n=0;
    memset(far,0xFF,SOMG_CELLS*sizeof(far[0]));
    if(!snt_floor(&exp_place,x,y)){              /* beside a wall: the floor next to it */
        for(unsigned d=0;d<4u;d++)if(snt_floor(&exp_place,x+somg_dx[d],y+somg_dy[d])){x+=somg_dx[d];y+=somg_dy[d];break;}
        if(!snt_floor(&exp_place,x,y))return;
    }
    far[(unsigned)y*SOMG_W+(unsigned)x]=0;q[n++]=(uint16_t)((unsigned)y*SOMG_W+(unsigned)x);
    while(head<n){
        const unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){
            const int nx=(int)(c%SOMG_W)+somg_dx[d],ny=(int)(c/SOMG_W)+somg_dy[d];
            if(!snt_floor(&exp_place,nx,ny))continue;
            const unsigned k=(unsigned)ny*SOMG_W+(unsigned)nx;
            if(far[k]==0xFFFFu){far[k]=(uint16_t)(far[c]+1u);q[n++]=(uint16_t)k;}
        }
    }
}
static int som_exp_in_play(unsigned r);
/* Floor with room on all eight sides: no niche, no doorway, no corner. */
static int som_exp_open(unsigned at){
    for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++)if(!snt_floor(&exp_place,(int)(at%SOMG_W)+x,(int)(at/SOMG_W)+y))return 0;
    return 1;
}
/* Around some places the game's own tiles can be walked on, south of the
 * gate most of all: a hero thrown or strayed out there was seen no more by
 * gate or foe (Night Work, coast, 2026-12-24). Whoever is two seconds with no
 * floor of the place within two tiles stands on its nearest open floor again.
 * Expedition, arena and Night Work, once a frame while they are in play. */
/* A fallen monster's chest is an object the hero cannot walk through, and the
 * game leaves it lying when he cannot carry what is in it. In a made place it can
 * lie in the only way out (a Night Work contract never ended, 2026-12-25), and it
 * holds one of the three monster places. So it stays CHEST_LIES frames, time
 * enough to take it, and goes. Dialogue does not count. */
#define SOM_PLACE_CHEST_LIES 600u
static void som_place_chests(uint8_t *ram){
    static uint16_t lies[3];
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||m[0]!=1u||m[0x180]!=0xEAu){lies[k]=0;continue;}
        if(ram[0xD0]||ram[0xE4]!=1u||++lies[k]<SOM_PLACE_CHEST_LIES)continue;
        fprintf(stderr,"[som-ai] PLACE a chest left lying at %u,%u is gone\n",som_word(m+2),som_word(m+4));
        m[0]=0;lies[k]=0;
    }
}
static void som_place_keep(uint8_t *ram){
    static uint16_t out[3];
    som_place_chests(ram);
    for(unsigned who=0;who<3u;who++){
        uint8_t *h=ram+0xE000u+0x200u*who;
        const int cx=(int)som_word(h+2)/16,cy=(int)som_word(h+4)/16;int in=h[0]!=1u||!som_word(h+0x182);
        for(int y=-2;y<=2&&!in;y++)for(int x=-2;x<=2&&!in;x++)in=snt_floor(&exp_place,cx+x,cy+y);
        if(in){out[who]=0;continue;}
        if(++out[who]<120u)continue;
        out[who]=0;int best=-1;unsigned at=0;
        for(unsigned c=0;c<SOMG_CELLS;c++){
            const int d=abs((int)(c%SOMG_W)-cx)+abs((int)(c/SOMG_W)-cy);
            if((best<0||d<best)&&som_exp_open(c)){best=d;at=c;}
        }
        if(best<0)continue;
        som_put_word(h+2,(uint16_t)(at%SOMG_W*16u+8u));som_put_word(h+4,(uint16_t)(at/SOMG_W*16u+8u));
        fprintf(stderr,"[som-ai] PLACE %s stood outside at %d,%d: back at %u,%u\n",som_party_names[who],cx,cy,at%SOMG_W,at/SOMG_W);
    }
}
/* The next open place near..up to steps away, from `at` on; SOMG_CELLS: none. */
static unsigned som_exp_spot(const uint16_t far[SOMG_CELLS],unsigned at,unsigned near_,unsigned up_to){
    while(at<SOMG_CELLS&&(far[at]<near_||far[at]>up_to||!som_exp_open(at)))at++;
    return at;
}
/* Whom to go to: the nearest monster that is out, else the nearest place
 * where one waits. A waiting one near by is not there to be seen yet. */
static int som_exp_next(const uint8_t *ram,int hx,int hy,int *tx,int *ty){
    long best=-1;int seen=0;
    for(unsigned r=0;r<expedition.foes;r++){
        if(!som_exp_in_play(r))continue;
        const uint8_t *e=ram+SOM_ARENA_LIST+16u*r;
        int x=16*(e[10]&0x7F)+8,y=16*(e[11]&0x7F)+8,out=0;
        for(unsigned k=0;k<3u;k++)if(expedition.record[k]==r){const uint8_t *m=ram+0xE600u+0x200u*k;x=(int)som_word(m+2);y=(int)som_word(m+4);out=1;}
        if(out<seen)continue;
        const long dx=x-hx,dy=y-hy,d=dx*dx+dy*dy;
        if(best<0||out>seen||d<best){best=d;seen=out;*tx=x;*ty=y;}
    }
    return best>=0;
}
/* The game does not bring a waiting monster in: put them on the floor near the party. */
static void som_exp_bring(uint8_t *ram){
    static uint16_t far[SOMG_CELLS];
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    som_exp_steps((int)som_word(h+2)/16,(int)som_word(h+4)/16,far);
    unsigned at=0;
    for(unsigned r=0;r<expedition.foes;r++){
        if(!som_exp_in_play(r))continue;
        at=som_exp_spot(far,at,4u,9u);
        if(at>=SOMG_CELLS)return;
        uint8_t *e=ram+SOM_ARENA_LIST+16u*r;
        e[0]=1;e[9]=0x0F;e[10]=(uint8_t)((e[10]&0x80u)|(at%SOMG_W));e[11]=(uint8_t)((e[11]&0x80u)|(at/SOMG_W));
        fprintf(stderr,"[som-ai] EXPEDITION monster %u brought to %u,%u\n",r,at%SOMG_W,at/SOMG_W);
        at+=2u;
    }
}
/* In play now: the first three not beaten yet. More would make the game trade
 * them in and out of its three slots as the party walks. The champion is last. */
static int som_exp_in_play(unsigned r){
    unsigned before=0;
    if(r>=expedition.foes||expedition.state[r]==2u)return 0;
    for(unsigned i=0;i<r;i++)before+=expedition.state[i]!=2u;
    return before<SEX_OUT;
}
static void som_exp_foes(uint8_t *ram){
    const uint8_t *records=som_exp_records();
    for(unsigned r=0;r<expedition.foes;r++)ram[SOM_ARENA_LIST+16u*r+9u]=som_exp_in_play(r)?0x0F:0xFF;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        const int r=(int)k==familiar.slot?-1:som_eco_actor_record(ram,k);
        const int here=r>=0&&(unsigned)r<expedition.foes&&m[0]==1u&&m[0x180]<0x57u;
        if(here&&expedition.state[r]<2u&&expedition.record[k]!=r&&som_word(m+0x182)){
            const unsigned species=m[0x180],percent=sex_hp_percent(&exp_run,species,(unsigned)r+1u==expedition.foes,records);
            const unsigned own=records[29u*species]+6u,want=sex_level(&exp_run)+6u;
            unsigned max=som_word(m+0x184)*percent/100u;if(max>999u)max=999u;if(!max)max=1u;
            unsigned hp=expedition.state[r]&&expedition.hp[r]&&expedition.hp[r]<max?expedition.hp[r]:max;     /* met before: it did not heal */
            som_put_word(m+0x184,(uint16_t)max);som_put_word(m+0x182,(uint16_t)hp);som_combat_rebase(m);
            if(want<own){                                /* a land above the party's level hits softer */
                m[0x198]=(uint8_t)(m[0x198]*want/own);
                som_put_word(m+0x1A5,(uint16_t)(som_word(m+0x1A5)*want/own));
            }
            if((unsigned)r+1u==expedition.foes){
                uint8_t *pal=ram+SOM_GEN_PALETTE+k*0x20u;som_pal_apply(pal,som_gen_tint_profile(exp_run.here.risky?3u:1u));
            }
            fprintf(stderr,"[som-ai] EXPEDITION monster %d (species %02X, HP %u of %u) %s in slot %u\n",r,species,hp,max,
                    expedition.state[r]?"is back":"met",k);
            if(!expedition.state[r])expedition.spawned++;
            expedition.state[r]=1;expedition.record[k]=(uint8_t)r;expedition.hp[r]=(uint16_t)hp;
        }
        if(here&&(unsigned)r+1u==expedition.foes&&!expedition.champion_seen){
            const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
            if(abs((int)som_word(m+2)-(int)som_word(h+2))<112&&abs((int)som_word(m+4)-(int)som_word(h+4))<96){
                expedition.champion_seen=1;som_arena_say("The champion of this land!");}
        }
        const unsigned was=expedition.record[k];
        if(was<SEX_FOES&&expedition.state[was]==1u){
            /* a falling monster is no species any more (id FA), but still the record's */
            const int same=m[0]==1u&&r==(int)was;
            if(same)expedition.hp[was]=som_word(m+0x182);
            if(same&&(!expedition.hp[was]||m[0x180]>=0x57u)){   /* struck again while falling, HP can read 255 */
                expedition.state[was]=2;expedition.gone++;exp_run.kills++;expedition.record[k]=0xFFu;
                ram[SOM_ARENA_LIST+16u*was+9u]=0xFF;         /* it does not come back */
                fprintf(stderr,"[som-ai] EXPEDITION monster %u beaten, %u left\n",was,expedition.foes-expedition.gone);
            }else if(!same)expedition.record[k]=0xFFu;   /* out of the picture: it waits where it was */
        }else if(!here)expedition.record[k]=0xFFu;
    }
    /* The game looks for the next ones only while the party walks. With none
     * out and some still waiting, have it look again (as the arena's waves do);
     * it finds those within about 24 tiles, the pointer leads to the others. */
    /* Nothing hurt, met or beaten for 40 seconds: a monster is caught behind
     * something or cannot be found. Whoever is out comes to the party. */
    unsigned sum=expedition.gone*7919u+expedition.spawned*977u;
    for(unsigned k=0;k<3u;k++)if(expedition.record[k]<SEX_FOES)sum+=som_word(ram+0xE782u+0x200u*k)*(k+1u)+expedition.record[k]*131u;
    if(sum!=expedition.sum){expedition.sum=sum;if(expedition.moved<=frame_number)expedition.moved=frame_number;}
    else if(frame_number>expedition.moved+2400ul&&som_overlay_field()){
        static uint16_t far[SOMG_CELLS];unsigned at=0;
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        som_exp_steps((int)som_word(h+2)/16,(int)som_word(h+4)/16,far);
        expedition.moved=frame_number-1200ul;            /* no help? again in 20 s */
        for(unsigned k=0;k<3u;k++){
            uint8_t *m=ram+0xE600u+0x200u*k;
            if(expedition.record[k]>=SEX_FOES||!som_exp_alive(m))continue;
            at=som_exp_spot(far,at,3u,8u);
            if(at>=SOMG_CELLS)break;
            fprintf(stderr,"[som-ai] EXPEDITION nothing happens: monster %u comes from %u,%u to %u,%u (party at %u,%u)\n",expedition.record[k],
                    som_word(m+2)/16u,som_word(m+4)/16u,at%SOMG_W,at/SOMG_W,som_word(h+2)/16u,som_word(h+4)/16u);
            som_put_word(m+2,(uint16_t)(16u*(at%SOMG_W)+8u));som_put_word(m+4,(uint16_t)(16u*(at/SOMG_W)+8u));
            at+=3u;
        }
    }
    int out=0;
    for(unsigned k=0;k<3u;k++)if((int)k!=familiar.slot&&ram[0xE600u+0x200u*k]==1u&&ram[0xE780u+0x200u*k]<0x57u)out=1;   /* a body is no monster */
    if(out||expedition.gone>=expedition.foes){expedition.call=frame_number+120ul;expedition.calls=0;}
    else if(frame_number>=expedition.call){
        static const uint8_t refresh[2]={0x09,0x00};
        if(expedition.calls>=5u){                    /* they will not come: never leave the party with nothing to do */
            for(unsigned r=0;r<expedition.foes;r++)if(expedition.state[r]!=2u){
                expedition.state[r]=2;expedition.gone++;ram[SOM_ARENA_LIST+16u*r+9u]=0xFF;
                fprintf(stderr,"[som-ai] EXPEDITION monster %u is gone: counted\n",r);
            }
            return;
        }
        if(expedition.calls>=2u)som_exp_bring(ram);
        if(som_arena_script(ram,refresh,2u)){
            expedition.call=frame_number+180ul;expedition.calls++;
            fprintf(stderr,"[som-ai] EXPEDITION calls the next monsters (%u)\n",expedition.calls);
        }
    }
}
/* The nearest monster still to be beaten, or the open gate, as a direction. */
static const char *som_exp_way(const uint8_t *ram){
    static const char *const name[3][3]={{"NW","N","NE"},{"W","close by","E"},{"SW","S","SE"}};
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    int bx=0,by=0;long best=-1;
    if(expedition.phase!=EXP_PLAY){bx=expedition.gate_x-(int)som_word(h+2);by=expedition.gate_y-(int)som_word(h+4);best=0;}
    else{const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);if(som_exp_next(ram,hx,hy,&bx,&by)){bx-=hx;by-=hy;best=0;}}
    if(best<0)return "";
    const int ax=abs(bx),ay=abs(by);
    return name[ay<40||2*ay<ax?1:by<0?0:2][ax<40||2*ax<ay?1:bx<0?0:2];
}
static int som_exp_artificer(const uint8_t *ram){
    for(unsigned who=0;who<3u;who++)
        if(ram[0xE000u+0x200u*who]==1u&&som_word(ram+0xE182u+0x200u*who)&&som_disc_member_class(&disciplines,who)==SOM_DISC_ARTIFICER)return 1;
    return 0;
}
/* The land strikes: marks on the ground first, a blow after SEX_WARN frames
 * on whoever still stands there, monsters too. It never takes the last HP
 * of a hero. An Artificer turns the sparks of machines on the monsters. */
static void som_exp_dangers(uint8_t *ram){
    const unsigned every=sex_danger_every(&exp_run),hazard=som_biomes[exp_run.here.biome].hazard;
    if(!every)return;
    if(!expedition.danger)expedition.danger=frame_number+every;
    if(frame_number>=expedition.danger){
        expedition.danger=frame_number+every;
        const uint32_t roll=sex_mix(exp_run.seed,(uint32_t)frame_number,9u);
        const unsigned who=som_pad1_member_in(ram)%3u;                 /* under the player: who sees it and can walk */
        const uint8_t *h=ram+0xE000u+0x200u*who;
        const unsigned n=hazard==SBIO_ROCKFALL||hazard==SBIO_SPARK?SOM_EXP_MARKS:1u;
        for(unsigned i=0;i<n;i++){
            const int side=i==0?0:i==1u?1:-1;
            expedition.mark[i].x=(int)som_word(h+2)+side*(hazard==SBIO_SPARK?((roll>>8)&1u?56:0):24+(int)((roll>>(8u+4u*i))%30u));
            expedition.mark[i].y=(int)som_word(h+4)+side*(hazard==SBIO_SPARK?((roll>>8)&1u?0:56):(int)((roll>>(12u+4u*i))%50u)-25);
            expedition.mark[i].at=frame_number+SEX_WARN+(hazard==SBIO_ROCKFALL?20ul*i:0ul);
            expedition.mark[i].ticks=hazard==SBIO_SPORES?3u:1u;          /* spores hang about */
        }
        if(expedition.cleared==0){expedition.cleared=1;               /* said once a trip */
            char text[64];snprintf(text,sizeof(text),"Beware the %s!|Leave the marked ground",sex_danger_name(hazard));som_arena_say(text);}
    }
    const int turned=hazard==SBIO_SPARK&&som_exp_artificer(ram);
    for(unsigned i=0;i<SOM_EXP_MARKS;i++){
        if(!expedition.mark[i].ticks||frame_number<expedition.mark[i].at)continue;
        if(--expedition.mark[i].ticks)expedition.mark[i].at=frame_number+45ul;
        for(unsigned k=0;k<6u;k++){
            uint8_t *o=ram+0xE000u+0x200u*k;const int monster=k>=3u;
            if(o[0]!=1u||!som_word(o+0x182)||(monster&&(o[0x180]>=0x57u||(int)k-3==familiar.slot)))continue;
            if(abs((int)som_word(o+2)-expedition.mark[i].x)>SEX_REACH||abs((int)som_word(o+4)-expedition.mark[i].y)>SEX_REACH-6)continue;
            if(!monster&&(turned||(evade_active&&k==som_actor)))continue;
            unsigned d=sex_danger_damage(&exp_run,som_word(o+0x184),monster);
            if(monster&&turned)d*=3u;
            if(!monster&&k!=som_pad1_member_in(ram)%3u&&k!=som_pad2_member(ram))d=(d+1u)/2u;   /* the computer's heroes do not read marks */
            const unsigned hp=som_word(o+0x182);
            if(!monster&&d>=hp)d=hp-1u;
            if(!d)continue;
            som_queue_damage(o,d,turned?som_pad1_member_in(ram):SOM_CEV_NOBODY,SOM_ABIL_OTHER);
            fprintf(stderr,"[som-ai] EXPEDITION %s strike %s %u for %u%s\n",sex_danger_name(hazard),monster?"monster":"hero",monster?k-3u:k,d,
                    turned?" (turned by the Artificer)":"");
        }
    }
}
/* A menu of the game: 0 not open yet, 1 open or closing, 2 answered (chosen set, -1 cancelled). */
static int som_exp_ask(uint8_t *ram,const char *prompt,const char *const *label,unsigned n){
    size_t size=0;const uint8_t *rom=som_art_rom(&size);
    if(ram[0xD0]||!som_overlay_field()||!mp_close_known(rom,size)||!mp_menu_build(&expedition.menu,prompt,label,n)||
       !mp_invite_run(ram,&expedition.menu.v,0))return 0;
    expedition.live=0;expedition.chosen=-1;return 1;
}
static int som_exp_answered(const uint8_t *ram){
    const int k=mp_menu_answer(ram,&expedition.menu);
    if(k>=0&&expedition.chosen<0)expedition.chosen=k;                    /* the first reading counts: the pointer runs on */
    if(ram[0xD0]){expedition.live=1;return 0;}
    return expedition.live||expedition.chosen>=0;
}
/* All down with the feather: once, the party stands up where it fell. */
static int som_exp_feather(uint8_t *ram){
    if(!som_mode_is(&mode_state,SOM_MODE_EXPEDITION)||!sex_has(&exp_run,SEX_R_FEATHER)||exp_run.feather_spent||
       !som_arena_carry_home(ram,SOM_ARENA_STAY))return 0;
    exp_run.feather_spent=1;expedition.feather=1;
    som_arena_say("The feather burns|the party stands up");
    fprintf(stderr,"[som-ai] EXPEDITION feather spent: the party stands up\n");
    return 1;
}
static void som_exp_frame(void){
    uint8_t *ram=som_live_wram();
    if(!expedition.phase||!ram)return;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    if(expedition.phase==EXP_MAKE){som_exp_make(ram);return;}
    if(!som_mode_is(&mode_state,SOM_MODE_EXPEDITION)){                   /* beaten, home, or never arrived */
        som_exp_finish(som_mode_end_names[mode_state.ended<=SOM_MODE_END_FAILED?mode_state.ended:0]);return;
    }
    /* answers show for a moment while the game's event still runs */
    if(expedition.phase==EXP_RELIC_ANSWER||expedition.phase==EXP_ROAD_ANSWER){
        if(!som_exp_answered(ram))return;
        const int k=expedition.chosen;
        if(expedition.phase==EXP_RELIC_ANSWER){
            if(k<0||k>1){expedition.phase=EXP_GATE;expedition.gate_armed=0;return;}     /* closed: step in again */
            exp_run.relics|=(uint8_t)(1u<<exp_run.offer[k]);
            char text[80];snprintf(text,sizeof(text),"%s|%s",sex_relic[exp_run.offer[k]].name,sex_relic[exp_run.offer[k]].what);
            som_arena_say(text);
            fprintf(stderr,"[som-ai] EXPEDITION relic: %s\n",sex_relic[exp_run.offer[k]].name);
            expedition.relic_done=1;expedition.phase=EXP_ROAD;expedition.until=frame_number+90ul;
        }else{
            if(k<0){expedition.phase=EXP_GATE;expedition.gate_armed=0;return;}
            if(k>1){expedition.phase=EXP_HOME;return;}
            sex_take_road(&exp_run,(unsigned)k);
            fprintf(stderr,"[som-ai] EXPEDITION road %d: %s\n",k+1,som_biomes[exp_run.here.biome].name);
            expedition.phase=EXP_MAKE;expedition.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
        }
        return;
    }
    /* The monsters are watched on every frame: they also fall while a message
     * box of the fight is open. */
    if(expedition.phase==EXP_PLAY&&map==SNT_MAP&&ram[0xE4]==1u&&ram[0xE000]==1u)som_exp_foes(ram);
    const unsigned leave=(1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
    if((expedition.phase==EXP_PLAY||expedition.phase==EXP_GATE)&&map==SNT_MAP&&!ram[0xD0]&&(som_intro_physical_buttons()&leave)==leave){
        expedition.phase=EXP_HOME;expedition.until=0;}
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;
    if(expedition.phase==EXP_OUT)return;                                 /* the mode's end finishes the run */
    if(map!=SNT_MAP)return;
    if(expedition.phase==EXP_GO){
        if(mode_state.phase!=SOM_MODE_ACTIVE||som_clone_pending)return;
        char land[40],text[80];som_exp_land(exp_run.here.biome,land);land[0]=(char)(land[0]-32);
        snprintf(text,sizeof(text),"%s|Place %u of %u%s",land,exp_run.depth,SEX_DEPTHS,exp_run.here.risky?", the risky road":"");
        som_overlay_say(&overlay,text,240u);
        expedition.phase=expedition.foes?EXP_PLAY:EXP_PAY;expedition.danger=0;
    }
    if(expedition.phase==EXP_PLAY){
        som_place_keep(ram);
        som_exp_dangers(ram);som_exp_look_ahead();
        if(expedition.gone>=expedition.foes){
            memset(expedition.mark,0,sizeof(expedition.mark));
            expedition.phase=EXP_PAY;expedition.until=frame_number+90ul;
        }
        return;
    }
    if(frame_number<expedition.until)return;
    if(expedition.phase==EXP_PAY){
        const unsigned gp=sex_pay(&exp_run);
        const uint8_t pay[4]={0x36,(uint8_t)gp,(uint8_t)(gp>>8),0x00};
        if(!som_arena_script(ram,pay,4u))return;
        exp_run.gold+=gp;exp_record.places++;
        if(exp_run.depth>exp_record.deepest)exp_record.deepest=exp_run.depth;
        const unsigned item=som_biomes[exp_run.here.biome].loot;unsigned gifts=0;
        for(unsigned i=0;i<(sex_has(&exp_run,SEX_R_CLOVER)?2u:1u);i++)gifts+=(unsigned)som_item_give(ram,item);
        som_arena_heal(ram,sex_heal_percent(&exp_run));
        char text[80];
        if(gifts)snprintf(text,sizeof(text),"All clear!|%u GP and %s%s",gp,som_native_item_names[item],gifts>1u?", twice":"");
        else snprintf(text,sizeof(text),"All clear!|%u GP",gp);
        som_overlay_say(&overlay,text,240u);som_exp_record_save();
        fprintf(stderr,"[som-ai] EXPEDITION place %u clear: %u GP, item %u x%u\n",exp_run.depth,gp,item,gifts);
        expedition.phase=EXP_GATE;expedition.gate_armed=0;expedition.until=frame_number+150ul;
        expedition.earned++;expedition.earned_land=exp_run.here.biome;
        expedition.ended=exp_run.depth>=SEX_DEPTHS;
        fprintf(stderr,"[som-ai] EXPEDITION gate open at %d,%d\n",expedition.gate_x,expedition.gate_y);
    }else if(expedition.phase==EXP_GATE){            /* the way on: walk into the light */
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        const int dx=abs((int)som_word(h+2)-expedition.gate_x),dy=abs((int)som_word(h+4)-expedition.gate_y);
        if(!expedition.gate_armed){
            if(expedition.gate_armed==0&&(dx>=26||dy>=26))expedition.gate_armed=1;
            else if(frame_number>=expedition.until+600ul)expedition.gate_armed=1;     /* they never stepped off it */
        }else if(dx<=14&&dy<=14){
            fprintf(stderr,"[som-ai] EXPEDITION gate taken after place %u\n",exp_run.depth);
            expedition.phase=expedition.ended?EXP_HOME:expedition.relic_done?EXP_ROAD:EXP_RELIC;expedition.until=0;
        }
    }else if(expedition.phase==EXP_RELIC){
        if(!sex_offers(&exp_run)){expedition.phase=EXP_ROAD;return;}
        const char *const label[2]={sex_relic[exp_run.offer[0]].name,sex_relic[exp_run.offer[1]].name};
        char prompt[100];snprintf(prompt,sizeof(prompt),"%s: %s. %s: %s.",sex_relic[exp_run.offer[0]].name,sex_relic[exp_run.offer[0]].what,
                                  sex_relic[exp_run.offer[1]].name,sex_relic[exp_run.offer[1]].what);
        if(som_exp_ask(ram,prompt,label,2u))expedition.phase=EXP_RELIC_ANSWER;
    }else if(expedition.phase==EXP_ROAD){
        static const char *const label[3]={"Plain","Risky","Home"};
        char a[40],b[40],prompt[100];sex_roads(&exp_run,som_exp_records());
        snprintf(prompt,sizeof(prompt),"Plain: %s. Risky: %s, for double gold.",som_exp_land(exp_run.road[0].biome,a),som_exp_land(exp_run.road[1].biome,b));
        if(som_exp_ask(ram,prompt,label,3u))expedition.phase=EXP_ROAD_ANSWER;
    }else if(expedition.phase==EXP_HOME){
        const unsigned way=som_mode_way_out(&mode_state);
        if(!som_arena_go(ram,way,0))return;
        const unsigned act=som_mode_end(&mode_state,SOM_MODE_END_NORMAL,(uint32_t)frame_number);
        som_mode_apply(&mode_state,act,ram);som_mode_log("leaving");
        char text[64];snprintf(text,sizeof(text),"%s|%u GP in all",expedition.ended?"The expedition is complete!":"Homeward",exp_run.gold);
        som_overlay_say(&overlay,text,300u);
        expedition.phase=EXP_OUT;
    }
}
/* The line at the top. */
static int som_exp_seen(const uint8_t *ram){
    return expedition.phase>=EXP_PLAY&&expedition.phase<=EXP_ROAD_ANSWER&&ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&!ram[0xD0]&&
        (som_word(ram+0xDC)&0x1FFu)==SNT_MAP;
}
static void som_exp_view(const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    if(!som_exp_seen(ram))return;
    char line[64];
    if(expedition.phase==EXP_PLAY)snprintf(line,sizeof(line),"%u of %u: %u left, %s",exp_run.depth,SEX_DEPTHS,expedition.foes-expedition.gone,som_exp_way(ram));
    else if(expedition.phase==EXP_GATE)snprintf(line,sizeof(line),"Clear! %s: %s",expedition.ended?"The gate home":"Step into the gate",som_exp_way(ram));
    else snprintf(line,sizeof(line),"%u of %u: clear",exp_run.depth,SEX_DEPTHS);
    som_overlay_label(overlay_frame,width,height,pitch,pixel_format,line,128,3,1,
                      exp_run.here.risky?som_overlay_color(pixel_format,255,190,120):som_overlay_color(pixel_format,200,230,255));
}
static int som_exp_marked(void){
    return expedition.phase==EXP_GATE||som_gar_banner_on()||(som_exp_active()&&(expedition.mark[0].ticks||expedition.mark[1].ticks||expedition.mark[2].ticks));
}
/* A way out: two pillars of light and an arch, read as a doorway from afar. */
static void som_gate_draw(const uint8_t *ram,const SomPsiDraw *d,int wx,int wy){
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    int x,y;som_psi_xy(ram,h[0x0B],wx,wy,&x,&y);
    SomPsiDraw g=*d;g.violet=som_overlay_color(pixel_format,120,220,255);g.pale=som_overlay_color(pixel_format,255,255,255);
    g.dark=som_overlay_color(pixel_format,40,90,150);
    for(int up=0;up<40;up++){
        const uint32_t ink=((unsigned)up+frame_number/2ul)%8ul<2u?g.pale:g.violet;
        for(int w=0;w<3;w++){som_psi_px(&g,x-17+w,y-up,w==1?g.pale:ink);som_psi_px(&g,x+15+w,y-up,w==1?g.pale:ink);}
        if(((unsigned)up*7u+frame_number/3ul)%5ul==0u)for(int w=-13;w<=13;w+=2)som_psi_px(&g,x+w+(up&1),y-up,g.dark);
    }
    for(int w=-17;w<=17;w++){
        const int rise=40+(17*17-w*w)/36;
        som_psi_px(&g,x+w,y-rise,g.pale);som_psi_px(&g,x+w,y-rise-1,g.violet);som_psi_px(&g,x+w,y-rise-2,g.violet);
    }
    som_psi_ring(&g,x,y,22,11,(unsigned)(frame_number/4ul)&15u,1u);
}
/* The marks of the land's dangers, on the ground of the picture before the camera frames it. */
static void som_exp_marks_draw(const uint8_t *ram,void *pixels,unsigned width,unsigned height,size_t pitch){
    if(!som_exp_seen(ram)&&!som_gar_seen(ram))return;
    static const uint8_t ink[SBIO_HAZARDS][3]={{0,0,0},{255,120,40},{150,220,255},{170,230,90},{255,240,110},{200,170,130}};
    const unsigned hazard=som_biomes[exp_run.here.biome].hazard,sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    const uint8_t *c=ink[hazard%SBIO_HAZARDS];
    SomPsiDraw d={pixels,width/sx,height/sy,sx,sy,(unsigned)pixel_format,pitch,som_overlay_color(pixel_format,c[0],c[1],c[2]),
        som_overlay_color(pixel_format,(c[0]+255u)/2u,(c[1]+255u)/2u,(c[2]+255u)/2u),som_overlay_color(pixel_format,c[0]/3u,c[1]/3u,c[2]/3u)};
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    som_gar_banner_draw(ram,&d);
    if(expedition.phase==EXP_GATE){som_gate_draw(ram,&d,expedition.gate_x,expedition.gate_y);return;}
    for(unsigned i=0;i<SOM_EXP_MARKS;i++){
        if(!expedition.mark[i].ticks)continue;
        int x,y;som_psi_xy(ram,h[0x0B],expedition.mark[i].x,expedition.mark[i].y,&x,&y);
        const unsigned long left=expedition.mark[i].at>frame_number?expedition.mark[i].at-frame_number:0ul;
        const int r=SEX_REACH-(int)(left*18ul/SEX_WARN);                 /* the inner ring closes on the outer: then it strikes */
        som_psi_ring(&d,x,y,SEX_REACH,SEX_REACH-8,(unsigned)(frame_number/4ul)&15u,1u);
        som_psi_ring(&d,x,y,r<4?4:r,r<8?3:r-7,(unsigned)(frame_number/2ul)&15u,1u);
    }
}
/* A player for the tests: walks to the nearest monster and strikes, walks into
 * the gate, answers the menus with B. Real buttons, real blows. */
static int som_exp_piloted(void){return expedition.pilot&&expedition.phase!=EXP_OFF;}
static void som_pilot_heal(uint8_t *ram){
    for(unsigned k=0;k<3u;k++)          /* "expedition_pilot healed": the way through is tested, not the fight */
        if(som_word(ram+0xE182u+0x200u*k)&&som_word(ram+0xE182u+0x200u*k)<som_word(ram+0xE184u+0x200u*k))som_put_word(ram+0xE182u+0x200u*k,som_word(ram+0xE184u+0x200u*k));
}
/* Buttons toward a point of the place; at a monster (`fight`) also the blows. */
static uint16_t som_pilot_buttons(const uint8_t *ram,int gx,int gy,int fight){
    static uint16_t far[SOMG_CELLS];static unsigned long asked;static int tx=-1,ty=-1;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4),dx=gx-hx,dy=gy-hy;uint16_t b=0;
    const uint16_t R=1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT,L=1u<<RETRO_DEVICE_ID_JOYPAD_LEFT,U=1u<<RETRO_DEVICE_ID_JOYPAD_UP,D=1u<<RETRO_DEVICE_ID_JOYPAD_DOWN;
    /* a bow, a boomerang or a javelin reaches further, along a line: without
     * this an archer and a guard who knocks it back dance round for ever */
    const unsigned weapon=h[0x1E4];const int line=weapon>=5u&&weapon<=7u&&((abs(dy)<10&&abs(dx)<80)||(abs(dx)<10&&abs(dy)<80));
    if(fight&&(line||(abs(dx)<30&&abs(dy)<30))){  /* face it and strike when the gauge is full */
        const unsigned beat=(unsigned)(frame_number%(som_gar_hands()?20ul:64ul));      /* hands press like a player */
        if(abs(dx)<8&&abs(dy)<8)return beat<16u?((frame_number/64ul)&1ul?L:R):0;    /* on top of it: step aside */
        b=beat<5u?(abs(dx)>abs(dy)?dx>0?R:L:dy>0?D:U):beat>=8u&&beat<11u?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
        return b;
    }
    if(tx!=gx/16||ty!=gy/16||frame_number>=asked){tx=gx/16;ty=gy/16;asked=frame_number+60ul;som_exp_steps(tx,ty,far);}
    const int cx=hx/16,cy=hy/16;unsigned now=0xFFFFu;int to=-1;
    if(cx>=0&&cy>=0&&cx<(int)SOMG_W&&cy<(int)SOMG_H)now=far[(unsigned)cy*SOMG_W+(unsigned)cx];
    for(unsigned d=0;d<4u;d++){
        const int x=cx+somg_dx[d],y=cy+somg_dy[d];
        if(x<0||y<0||x>=(int)SOMG_W||y>=(int)SOMG_H)continue;
        const unsigned f=far[(unsigned)y*SOMG_W+(unsigned)x];if(f<now){now=f;to=(int)d;}
    }
    if(to<0||now==0xFFFFu){if(dx>2)b|=R;else if(dx<-2)b|=L;if(dy>2)b|=D;else if(dy<-2)b|=U;return b;}
    const int wx=16*(cx+somg_dx[to])+8-hx,wy=16*(cy+somg_dy[to])+8-hy;
    if(wx>2)b|=R;else if(wx<-2)b|=L;
    if(wy>2)b|=D;else if(wy<-2)b|=U;
    if(frame_number%240ul>220ul)b=(frame_number/240ul)&1ul?U|L:D|R;    /* free itself from a corner */
    return b;
}
static uint16_t som_exp_pilot(void){
    uint8_t *ram=som_live_wram();
    if(!ram||!expedition.pilot||!expedition.phase)return 0;
    if(expedition.pilot==2ul)som_pilot_heal(ram);
    if(ram[0xD0]||expedition.phase==EXP_RELIC_ANSWER||expedition.phase==EXP_ROAD_ANSWER)return expedition.pilot!=3ul&&frame_number%50ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    if((expedition.phase!=EXP_PLAY&&expedition.phase!=EXP_GATE)||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP)return 0;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);int gx=expedition.gate_x,gy=expedition.gate_y;
    if(expedition.phase==EXP_PLAY)(void)som_exp_next(ram,hx,hy,&gx,&gy);
    if(expedition.phase==EXP_GATE&&!expedition.gate_armed)return (frame_number/60ul)&1ul?1u<<RETRO_DEVICE_ID_JOYPAD_LEFT|1u<<RETRO_DEVICE_ID_JOYPAD_DOWN:1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT|1u<<RETRO_DEVICE_ID_JOYPAD_UP;
    return som_pilot_buttons(ram,gx,gy,expedition.phase==EXP_PLAY);
}
/* expedition SEED [LAND] / expedition_road K / expedition_clear / expedition_home (tests) */
static int som_exp_command(const char *command){
    uint8_t *ram=som_live_wram();unsigned seed;char land[32]="";
    if(!ram||!on_turbo)return 0;
    if(!strncmp(command,"expedition_pilot",16)){expedition.pilot=strstr(command,"off")?0:strstr(command,"walk")?3:strstr(command,"healed")?2:1;return expedition.phase!=EXP_OFF;}
    if(!strcmp(command,"expedition_look")&&(som_word(ram+0xDC)&0x1FFu)==SNT_MAP){      /* the plan around the party, and who stands where */
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        const int cx=(int)som_word(h+2)/16,cy=(int)som_word(h+4)/16;
        for(int y=cy-7;y<=cy+7;y++){
            char row[32];unsigned n=0;
            for(int x=cx-10;x<=cx+10;x++){
                char c=snt_floor(&exp_place,x,y)?'.':'#';
                for(unsigned k=0;k<6u;k++){const uint8_t *o=ram+0xE000u+0x200u*k;if(o[0]==1u&&(int)som_word(o+2)/16==x&&(int)som_word(o+4)/16==y)c=(char)('0'+k);}
                row[n++]=c;
            }
            row[n]=0;fprintf(stderr,"[som-ai] EXPEDITION look %2d %s\n",y,row);
        }
        for(unsigned k=0;k<6u;k++){const uint8_t *o=ram+0xE000u+0x200u*k;
            fprintf(stderr,"[som-ai] EXPEDITION look slot %u: %02X id %02X at %u,%u level %02X HP %u\n",k,o[0],o[0x180],som_word(o+2),som_word(o+4),o[0x10],som_word(o+0x182));}
        for(unsigned k=3;k<6u;k++){const uint8_t *o=ram+0xE000u+0x200u*k;if(!o[0])continue;
            for(unsigned b=0;b<0x200u;b+=32u){char hex[100];unsigned n=0;for(unsigned i=0;i<32u;i++)n+=(unsigned)snprintf(hex+n,sizeof(hex)-n,"%02X ",o[b+i]);
                fprintf(stderr,"[som-ai] EXPEDITION look slot %u +%03X %s\n",k,b,hex);}}
        return 1;
    }
    if(!strcmp(command,"expedition_home")&&expedition.phase>=EXP_PLAY){expedition.phase=EXP_HOME;expedition.until=0;return 1;}
    const int clear=!strcmp(command,"expedition_clear");
    if((clear||!strcmp(command,"expedition_strike"))&&expedition.phase==EXP_PLAY){   /* the monsters that are out struck down; clear: the others gone */
        for(unsigned k=0;k<3u;k++){uint8_t *m=ram+0xE600u+0x200u*k;if(som_exp_alive(m)&&expedition.record[k]<SEX_FOES){
            const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);     /* off the picture the game counts no damage */
            som_put_word(m+2,(uint16_t)(som_word(h+2)+24u*k));som_put_word(m+4,(uint16_t)(som_word(h+4)-16u));
            som_queue_damage(m,999u,som_pad1_member_in(ram),SOM_ABIL_OTHER);}}
        if(clear)for(unsigned r=0;r<expedition.foes;r++)if(!expedition.state[r]){expedition.state[r]=2;expedition.gone++;ram[SOM_ARENA_LIST+16u*r+9u]=0xFF;}
        return 1;
    }
    {unsigned relic;if(sscanf(command,"expedition_relic %u",&relic)==1&&relic<SEX_RELICS&&expedition.phase){exp_run.relics|=(uint8_t)(1u<<relic);return 1;}}
    if(sscanf(command,"expedition %u %31s",&seed,land)>=1)return som_exp_start(ram,seed,sbio_find(land));
    return 0;
}
