/* Night work in the game: included once by som_ai_proxy.c, after the
 * Expedition and the Grand Arena, whose helpers for a generated place
 * (worker, travel, menus, bench, fitting, pilot) it shares. The rules are in
 * som_spy.h. The guards are the game's own monsters: while they do not know
 * of the hero their steps are ours (the rounds), once they do they fight as
 * the game has them. The kill from behind is damage through the game's own.
 *
 * A visit: Neko's menu -> the place is made -> travel -> the job -> out at
 * the gate -> pay -> another, or home. */
enum {SPV_OFF,SPV_WANTED,SPV_MAKE,SPV_GO,SPV_BRIEF,SPV_PLAY,SPV_PAY,SPV_ASK,SPV_ASK_ANSWER,SPV_HOME,SPV_OUT};
#define SOM_SPY_FILE "/home/apps/retroarch/cores/experimental/som_spy.txt"
#define SOM_SPY_TORCH_KEY 0x53505901u
#define SOM_SPY_BLOW 40ul                /* frames: a swing and what it hits belong together */
static struct {
    unsigned phase,origin,land,first;unsigned long until;double deadline;uint32_t seed;
    uint8_t rec[SPY_LIVE];                          /* which guard stands in each slot */
    uint8_t met[SPY_GUARDS],marked[SPY_GUARDS],gone[SPY_GUARDS],fell_open[SPY_GUARDS];
    uint16_t hp[SPY_GUARDS],max[SPY_GUARDS];unsigned long off[SPY_GUARDS],shown[SPY_GUARDS];
    int px,py;unsigned pace,moved;int glow;unsigned long noise;int noise_x,noise_y;uint8_t swinging,struck,armed,lit,left;
    unsigned long swing_at,call;uint32_t cursor;SomQuit quit;
    unsigned pilot;
} spy;
static SpyJob spy_job;
static SntTown spy_place;
static SpyRecord spy_record;static int spy_record_ready;
static uint16_t spy_scratch[SOMG_CELLS];
static int som_spy_active(void){return spy.phase>=SPV_MAKE;}
static int som_spy_playing(void){return spy.phase==SPV_PLAY&&som_mode_is(&mode_state,SOM_MODE_SPY);}

/* ---- the record ---- */
static void som_spy_record_load(void){
    char text[512];size_t n=0;
    if(spy_record_ready)return;
    spy_record_ready=1;
    FILE *f=fopen(SOM_SPY_FILE,"r");
    if(f){n=fread(text,1,sizeof(text)-1u,f);fclose(f);}
    text[n]=0;
    if(!spy_read(&spy_record,text)&&n){              /* never overwrite what could not be read */
        rename(SOM_SPY_FILE,SOM_SPY_FILE ".bad");fprintf(stderr,"[som-ai] SPY record unreadable, kept as .bad\n");
    }
}
static void som_spy_record_save(void){
    char text[512];const size_t n=spy_write(&spy_record,text,sizeof(text));
    FILE *f=n?fopen(SOM_SPY_FILE ".tmp","w"):NULL;int ok=f!=NULL;
    if(f){ok=fwrite(text,1,n,f)==n;if(fflush(f)||fsync(fileno(f)))ok=0;if(fclose(f))ok=0;}
    if(!ok||rename(SOM_SPY_FILE ".tmp",SOM_SPY_FILE))fprintf(stderr,"[som-ai] SPY record could not be saved\n");
}

/* ---- in and out ---- */
static void som_spy_torches(uint8_t *ram,int light){
    if(!world_loaded)return;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&world.obj[i];
        if(o->id&&o->map==SNT_MAP&&o->origin>=SOM_SPY_TORCH_KEY&&o->origin<SOM_SPY_TORCH_KEY+2u*SPY_TORCHES)som_world_remove(&world,o->id);
    }
    for(unsigned i=0;i<SPY_TORCHES;i++)som_world_forget_key(&world,SOM_SPY_TORCH_KEY+2u*i);
    if(!light)return;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);unsigned n=0;
    for(unsigned i=0;i<spy_job.torches;i++){
        const uint32_t key=SOM_SPY_TORCH_KEY+2u*i;
        SomWorldObject *o=som_world_spawn_keyed(&world,SOM_OBJ_KIND_TORCH,SNT_MAP,h[0x0B]&0x80u?1u:0u,
                                                16*(int)spy_job.torch[i][0]+8,16*(int)spy_job.torch[i][1]+8,SOM_OBJ_NONE,key);
        if(o){o->flags|=SOM_OBJF_LIT;o->origin=key;n++;}
    }
    fprintf(stderr,"[som-ai] SPY %u of %u torches lit\n",n,spy_job.torches);
}
/* The end of a visit, however it came. */
static void som_spy_close(uint8_t *ram){
    if(som_spy_active()){
        snt_worker_cancel();snt_worker_hurry(0);if(ram)som_spy_torches(ram,0);
        gar.benched=0;gar.boy_down=0;
    }
    const unsigned pilot=spy.pilot;memset(&spy,0,sizeof(spy));spy.pilot=pilot;
}
static void som_spy_reset(void){som_spy_close(NULL);}
static int som_spy_start(const uint8_t *ram,uint32_t seed,unsigned land){
    unsigned map=0;const int road=som_road_open(ram,&map);
    if(road<0)return 0;
    if(!road){fprintf(stderr,"[som-ai] SPY cannot start from map %u\n",map);som_arena_say("No road leads out from here");som_spy_reset();return 0;}
    som_spy_reset();som_spy_record_load();
    spy.phase=SPV_MAKE;spy.origin=map;spy.first=1;spy.seed=seed;spy.land=land<SBIO_COUNT?land:SBIO_NONE;spy.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
    som_arena_say("Neko counts the coins|wait here a moment");
    fprintf(stderr,"[som-ai] SPY contract %lu taken at map %u, seed %08lX\n",(unsigned long)spy_record.next+1ul,map,(unsigned long)seed);
    return 1;
}
/* Neko's yes: the talk still closes, the job begins once the field is idle. */
static void som_spy_ask(const uint8_t *ram,uint32_t seed){
    if(!ram||som_exp_active()||spy.phase)return;
    spy.phase=SPV_WANTED;spy.seed=seed;spy.origin=som_word(ram+0xDC)&0x1FFu;spy.until=frame_number+300ul;
}
/* The next place: an even land for the number, never the slow one first. */
static void som_spy_make(uint8_t *ram){
    static SntTown place;                            /* the worker writes here: never the one in play */
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    snt_worker_hurry(1);
    if((spy.first&&map!=spy.origin)||snt_now_ms()>spy.deadline){
        fprintf(stderr,"[som-ai] SPY place not made: %s\n",snt_now_ms()>spy.deadline?"too slow":"the hero walked off");
        som_arena_say("The job is off");
        if(spy.first)som_spy_reset();else{snt_worker_cancel();snt_worker_hurry(0);spy.phase=SPV_HOME;}
        return;
    }
    if(spy.land>=SBIO_COUNT)do spy.land=sex_mix(spy.seed,spy_record.next,spy.land)%SBIO_COUNT;while(spy.land==SBIO_SHIP||spy.land==SBIO_DESERT);      /* slow to make; palms hide hero and guards */
    const int r=snt_worker_request(spy.land,som_biomes[spy.land].sample[0],SEX_ROOMS,1u,spy_seed(spy.seed,spy_record.next),&place);
    if(!r){
        if(!snt_worker_slow())return;
        const unsigned quick=sbio_quick(spy.seed,1u<<spy.land);
        fprintf(stderr,"[som-ai] SPY %s takes too long, the job is in %s\n",som_biomes[spy.land].name,som_biomes[quick].name);
        spy.land=quick;spy.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;return;
    }
    if(r<0||!spy_draw(&spy_job,&place,spy.seed,spy_record.next,spy.land)){
        fprintf(stderr,"[som-ai] SPY no job in %s, trying another land\n",som_biomes[spy.land].name);
        do spy.land=(spy.land+7u)%SBIO_COUNT;while(spy.land==SBIO_SHIP||spy.land==SBIO_DESERT);
        spy.seed=sex_mix(spy.seed,1u,2u);return;
    }
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||som_clone_pending)return;
    memset(place.records,0,sizeof(place.records));place.count=spy_job.n;place.hdr[7]=0xFF;       /* the three monster slots */
    for(unsigned k=0;k<spy_job.n;k++){
        uint8_t *e=place.records[k];const SpyGuard *g=&spy_job.g[k];
        e[1]=0xFF;e[2]=g->post[0][0];e[3]=g->post[0][1];e[4]=0x40;e[5]=g->species;e[6]=0x01;e[7]=0xC0;
    }
    som_gar_unbench(ram);
    const int gone=som_place_travel(ram,&place,spy.land,SOM_MODE_SPY,spy.first,map);
    if(gone<0)spy.deadline=0;
    if(gone<=0)return;
    snt_worker_hurry(0);
    spy_place=exp_place=place;spy.first=0;spy.phase=SPV_GO;
    memset(spy.rec,SPY_NOBODY,sizeof(spy.rec));memset(spy.met,0,sizeof(spy.met));memset(spy.marked,0,sizeof(spy.marked));
    memset(spy.gone,0,sizeof(spy.gone));memset(spy.fell_open,0,sizeof(spy.fell_open));memset(spy.off,0,sizeof(spy.off));
    memset(spy.shown,0,sizeof(spy.shown));memset(spy.hp,0,sizeof(spy.hp));
    spy.armed=spy.swinging=spy.struck=0;spy.noise=0;memset(&spy.quit,0,sizeof(spy.quit));
    fprintf(stderr,"[som-ai] SPY contract %lu: %s in %s, %u guards, %u torches\n",(unsigned long)spy_job.number+1ul,
            spy_job.kind==SPY_CAPTAIN?"the captain":"the scroll",som_biomes[spy.land].name,spy_job.n,spy_job.torches);
}
/* The job is lost: carried home by the mode's own defeat, or given up. */
static void som_spy_failed(uint8_t *ram,const char *why){
    spy_record.failed++;som_spy_record_save();
    gar.benched=0;gar.boy_down=0;(void)ram;          /* the way home stands everybody up */
    for(unsigned who=1;who<3u;who++){uint8_t *o=ram+0xE000u+0x200u*who;if(!o[0]&&som_word(o+0x184))o[0]=1;}
    som_soc_news(SC_PROWLER,0,som_land_said(spy_job.land),"",spy.origin);
    som_arena_say("The job is lost|Neko drags you out by the collar");
    spy.phase=SPV_OUT;
    fprintf(stderr,"[som-ai] SPY contract %lu lost (%s)\n",(unsigned long)spy_job.number+1ul,why);
}

/* ---- the guards ---- */
static const uint8_t spy_facing[4]={0x00,0x02,0x01,0x82};          /* object byte 0x10, as the game has it */
static int som_spy_near(const uint8_t *ram){                       /* the hero under pad 1 */
    return (int)(som_pad1_member_in(ram)%3u);
}
static unsigned som_spy_light(unsigned who){return who<3u?stealth.exposure[who]:SOM_LIGHT_ONE;}
static void som_spy_alarm(unsigned r,int hx,int hy,const char *why){
    SpyGuard *g=&spy_job.g[r];
    g->state=SPY_ALERT;g->lost=0;spy_look_at(g,hx,hy);spy_job.alarms++;spy.shown[r]=frame_number;
    unsigned called=0;
    for(unsigned o=0;o<spy_job.n;o++)if(o!=r)called+=(unsigned)spy_hears_cry(&spy_job.g[o],g->x,g->y,SPY_CRY_HEARD);
    som_overlay_say(&overlay,"^You are seen!",90u);
    fprintf(stderr,"[som-ai] SPY guard %u gives the alarm (%s) at %d,%d, hero %d,%d; %u others come to look\n",r,why,g->x,g->y,hx,hy,called);
}
/* The prize is ours, and somebody notices: the way back is watched. */
static void som_spy_taken(const char *text,const char *log){
    spy_job.ready=spy_job.taken=1;const unsigned sent=spy_stir(&spy_job,&spy_place);char say[96];
    snprintf(say,sizeof(say),"%s|%s",text,sent?"The way back is watched now":"Get out the way you came");som_overlay_say(&overlay,say,200u);
    fprintf(stderr,"[som-ai] SPY %s: the gate is open, %u guards go to watch the way\n",log,sent);
}
static void som_spy_down(uint8_t *ram,unsigned r){
    SpyGuard *g=&spy_job.g[r];
    if(g->state==SPY_DOWN)return;
    const int silent=spy.marked[r]!=0;
    g->state=SPY_DOWN;
    if(silent)spy_job.silent++;else spy_job.open++;
    if(!silent)for(unsigned o=0;o<spy_job.n;o++)if(o!=r)(void)spy_hears_cry(&spy_job.g[o],g->x,g->y,SPY_CRY_HEARD);
    (void)ram;
    unsigned left=0;for(unsigned o=0;o<spy_job.n;o++)left+=spy_job.g[o].state!=SPY_DOWN;
    fprintf(stderr,"[som-ai] SPY guard %u down %s, %u left\n",r,silent?"without a sound":"in the open",left);
    if(r==spy_job.captain&&!spy_job.ready){
        som_spy_taken("The captain is down.","the captain is down");
    }
}
/* Fitted to the hero: a guard who knows is a real fight, the captain more so.
 * Also when the game makes a guard anew in the place it already has, or gives
 * it another shape, with the stats of its kind: it keeps the health and the
 * spot it had. */
static void som_spy_met(uint8_t *ram,unsigned r,unsigned slot){
    uint8_t *m=ram+0xE600u+0x200u*slot;const SpyGuard *g=&spy_job.g[r];const uint8_t *records=som_exp_records();
    const int captain=r==spy_job.captain;const unsigned level=som_gar_party_level(ram),want=level+(captain?3u:0u);
    if(!spy.max[r]||!spy.met[r]){unsigned hp=(24u+4u*want+want*want/30u)*(captain?2u:1u);spy.max[r]=(uint16_t)(hp>999u?999u:hp);spy.hp[r]=spy.max[r];}
    som_foe_fit(m,g->species,records[29u*g->species]?records[29u*g->species]:1u,want,spy.max[r]);
    som_put_word(m+0x182,spy.hp[r]);som_combat_rebase(m);
    if(captain)som_pal_apply(ram+SOM_GEN_PALETTE+slot*0x20u,som_gen_tint_profile(3u));
    if(g->state!=SPY_ALERT||spy.rec[slot]==r){som_put_word(m+2,(uint16_t)g->x);som_put_word(m+4,(uint16_t)g->y);}
    fprintf(stderr,"[som-ai] SPY guard %u (species %02X%s, HP %u, %s) in slot %u at %d,%d\n",r,m[0x180],m[0x180]!=g->species?" by now":"",spy.hp[r],spy_state_names[g->state],slot,g->x,g->y);
    spy.met[r]=1;spy.rec[slot]=(uint8_t)r;spy.off[r]=0;
}
/* Some call their own kind to help: a goblin writes a Ma Goblin, a copy of
 * itself, into a place whose monster is off the screen. That was a guard's:
 * it was taken for the guard, and one came back with 300 health instead of
 * 150 (live, 2026-12-24). The copy still names the caller's record. Nobody
 * was hired to help: it goes before it is drawn, and the guard whose place
 * it was walks on in the book. 1: so it was. */
static int som_spy_uninvited(uint8_t *ram,unsigned s){
    uint8_t *m=ram+0xE600u+0x200u*s;const unsigned r=som_word(m+0x34)>>4;
    for(unsigned o=0;o<SPY_LIVE;o++){
        const uint8_t *q=ram+0xE600u+0x200u*o;uint8_t *e=ram+SOM_ARENA_LIST+16u*r;
        if(o==s||r>=spy_job.n||spy.rec[o]!=r||spy.rec[s]==r||q[0]!=1u||q[0x180]>=0x57u||!som_word(q+0x182)||som_word(q+0x34)>>4!=r)continue;
        fprintf(stderr,"[som-ai] SPY species %02X came uninvited to guard %u, sent away\n",m[0x180],r);
        m[0]=0;if(e[3]==6u+2u*s)e[3]=(uint8_t)(6u+2u*o);
        return 1;
    }
    return 0;
}
/* Who is on the field: those who fight, then the nearest. The game has three
 * places for monsters; the others walk their rounds in our book alone. */
static void som_spy_roster(uint8_t *ram,int hx,int hy){
    unsigned order[SPY_GUARDS],n=0;const unsigned room=familiar.slot>=0?SPY_LIVE-1u:SPY_LIVE;
    for(unsigned r=0;r<spy_job.n;r++){
        if(spy_job.g[r].state==SPY_DOWN)continue;
        unsigned at=n++;
        #define SPY_ORDER(q) (spy_job.g[q].state==SPY_ALERT?0:spy_dist(spy_job.g[q].x-hx,spy_job.g[q].y-hy)-(spy.rec[0]==(q)||spy.rec[1]==(q)||spy.rec[2]==(q)?32:0))
        while(at&&SPY_ORDER(order[at-1u])>SPY_ORDER(r)){order[at]=order[at-1u];at--;}
        #undef SPY_ORDER
        order[at]=r;
    }
    int waits=0;
    for(unsigned i=0;i<n;i++){
        const unsigned r=order[i];uint8_t *e=ram+SOM_ARENA_LIST+16u*r;const SpyGuard *g=&spy_job.g[r];
        const int here=spy.rec[0]==r||spy.rec[1]==r||spy.rec[2]==r;
        if(here&&i<room)continue;
        som_arena_list(ram,r,i<room,g->species,(unsigned)g->x/16u,(unsigned)g->y/16u);
        (void)e;
        if(i<room&&spy_dist(g->x-hx,g->y-hy)<200)waits=1;
    }
    /* the game looks for new ones only while somebody walks: have it look */
    if(waits&&frame_number>=spy.call){
        static const uint8_t refresh[2]={0x09,0x00};
        if(som_arena_script(ram,refresh,2u))spy.call=frame_number+150ul;
    }
}
/* How the hero moves, from the ground covered; a swing through empty air is a noise. */
static void som_spy_noise(const uint8_t *h,int hx,int hy){
    spy_ears=som_gear_effect(0,som_disc_member_class(&disciplines,0)).ears;
    if(frame_number%8ul==0ul){
        const int ax=abs(hx-spy.px),ay=abs(hy-spy.py),d=ax>ay?ax:ay;       /* a walk is 16 px, also slantwise */
        spy.pace=d>40?SPY_STILL:d>=20?SPY_RUNS:d>=4?SPY_WALKS:SPY_STILL;spy.moved=(unsigned)d;spy.px=hx;spy.py=hy;
    }
    for(unsigned s=0;s<SPY_LIVE;s++)if(spy.rec[s]<spy_job.n&&spy_job.g[spy.rec[s]].state==SPY_ALERT)spy.struck=1;    /* in a fight nobody listens for more */
    const int swings=h[0x1C]==0x80u||h[0x1C]==0x20u;
    if(swings&&!spy.swinging){spy.swinging=1;spy.struck=0;spy.swing_at=frame_number;}
    else if(spy.swinging&&frame_number>=spy.swing_at+SOM_SPY_BLOW){
        spy.swinging=0;
        if(!spy.struck){
            unsigned heard=0;spy.noise=frame_number;spy.noise_x=hx;spy.noise_y=hy;
            for(unsigned r=0;r<spy_job.n;r++)heard+=(unsigned)spy_hears_cry(&spy_job.g[r],hx,hy,SPY_SWING_HEARD);
            fprintf(stderr,"[som-ai] SPY a noise at %d,%d: %u guards come to look\n",hx,hy,heard);
        }
    }
}
/* Every frame of the job, where the stealth of the darkness classes runs
 * elsewhere. 1: the guards are ours to steer this frame. */
static int som_spy_watch(uint8_t *ram){
    if(!som_spy_playing()||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP)return 0;
    const unsigned who=(unsigned)som_spy_near(ram);const uint8_t *h=ram+0xE000u+0x200u*who;
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);const unsigned light=som_spy_light(who);
    memset(stealth_hidden,0,sizeof(stealth_hidden));memset(stealth.unaware,0,sizeof(stealth.unaware));memset(intent_unseen,0,sizeof(intent_unseen));
    if(h[0]!=1u||!som_word(h+0x182))return 1;
    spy_job.frames++;
    /* this frame's blows on the guards, before anything else is decided */
    uint8_t blow[SPY_LIVE]={0};const SomCombatEvent *e;
    while((e=som_cev_next(&combat,&spy.cursor))){
        if(e->kind!=SOM_CEV_DAMAGE||e->target<3u||e->target>=6u||e->owner>=3u||e->target_gen!=som_cev_gen(&combat,e->target))continue;
        blow[e->target-3u]=1;spy.struck=1;
    }
    for(unsigned s=0;s<SPY_LIVE;s++){
        uint8_t *m=ram+0xE600u+0x200u*s;
        if((int)s==familiar.slot){spy.rec[s]=SPY_NOBODY;continue;}
        int up=m[0]==1u&&m[0x180]<0x57u&&som_word(m+0x182)!=0u,r=m[0]==1u?som_eco_actor_record(ram,s):-1;
        if(up&&som_spy_uninvited(ram,s)){up=0;r=-1;}
        const int whose=r>=0?r:up&&spy.rec[s]<spy_job.n?spy.rec[s]:-1;        /* a new shape has no record */
        if(up&&whose>=0&&(unsigned)whose<spy_job.n&&(spy.rec[s]!=whose||som_word(m+0x184)!=spy.max[whose])&&spy_job.g[whose].state!=SPY_DOWN)som_spy_met(ram,(unsigned)whose,s);
        const unsigned k=spy.rec[s];
        if(k>=spy_job.n)continue;
        SpyGuard *g=&spy_job.g[k];
        const int same=m[0]==1u&&(r<0||r==(int)k);
        if(!same){                                   /* out of the picture: it goes on in the book */
            if(g->state==SPY_ALERT){g->state=SPY_SEARCH;g->left=300u;g->wait=0;g->doubt=SPY_WONDERS;}
            spy.rec[s]=SPY_NOBODY;continue;
        }
        if(blow[s]&&g->state!=SPY_DOWN&&!spy.marked[k]){
            if(spy_silent(g,hx,hy,light)){
                spy.marked[k]=1;
                if(up)som_queue_damage(m,999u,who,SOM_ABIL_SNEAK);
                som_overlay_say(&overlay,"^Without a sound",70u);
                fprintf(stderr,"[som-ai] SPY a clean blow on guard %u (%s, facing %u) from %d,%d\n",k,spy_state_names[g->state],g->dir,hx-g->x,hy-g->y);
            }else if(g->state!=SPY_ALERT&&up)som_spy_alarm(k,hx,hy,"struck in the open");
        }
        if(!up||m[0x180]>=0x57u||!som_word(m+0x182)){
            som_spy_down(ram,k);ram[SOM_ARENA_LIST+16u*k+9u]=0xFF;spy.rec[s]=SPY_NOBODY;continue;
        }
        spy.hp[k]=som_word(m+0x182);
        if(spy.marked[k]){                           /* it falls. The game drops damage in some poses: until it has landed */
            if(frame_number%12ul==0ul&&!som_damage_pending(m))som_queue_damage(m,999u,who,SOM_ABIL_SNEAK);
            continue;
        }
        if(g->state==SPY_ALERT){g->x=(int)som_word(m+2);g->y=(int)som_word(m+4);g->has=0;}
        const unsigned before=g->state,now=spy_sense(g,&spy_place,hx,hy,light,spy.pace,NULL);
        if(now!=SPY_STATES&&now!=before){
            spy.shown[k]=frame_number;
            if(now==SPY_ALERT){g->state=(uint8_t)before;som_spy_alarm(k,hx,hy,"saw the hero");}
            else{if(now==SPY_WONDER)spy_job.wondered++;
                fprintf(stderr,"[som-ai] SPY guard %u %s (hero %d,%d away, light %u, pace %u)\n",k,spy_state_names[now],hx-g->x,hy-g->y,light,spy.pace);}
        }
        if(g->state==SPY_ALERT){g->dir=(uint8_t)spy_toward(hx-g->x,hy-g->y);continue;}     /* the game's own fight */
        intent_unseen[s]=7u;
        SomIntent *p=som_intent_propose(&intents,s,SOM_ISRC_STEALTH,SOM_IL_DEFENSIVE,SOM_IOBJ_HOLD,SOM_IMOVE_STOP,"on its round");
        if(p)p->hold=99;
        m[6]=m[7]=0;                                 /* the kind's own hop moves the picture, not the guard */
        spy_walk(g,&spy_place,(uint32_t)frame_number,spy_scratch);
        som_put_word(m+2,(uint16_t)g->x);som_put_word(m+4,(uint16_t)g->y);m[0x10]=spy_facing[g->dir&3u];
    }
    for(unsigned r=0;r<spy_job.n;r++){
        SpyGuard *g=&spy_job.g[r];
        if(spy.rec[0]==r||spy.rec[1]==r||spy.rec[2]==r||g->state==SPY_DOWN)continue;
        if(g->state!=SPY_CALM&&g->doubt)g->doubt--;
        if((g->state==SPY_WONDER||g->state==SPY_SEARCH)&&!g->left&&g->doubt<SPY_WONDERS)g->state=SPY_CALM;
        spy_walk(g,&spy_place,(uint32_t)frame_number,spy_scratch);
    }
    som_spy_noise(h,hx,hy);
    if(frame_number%20ul==0ul)som_spy_roster(ram,hx,hy);
    return 1;
}

/* ---- the visit ---- */
static void som_spy_frame(void){
    uint8_t *ram=som_live_wram();
    if(!spy.phase||!ram)return;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    if(spy.phase==SPV_WANTED){
        if(map!=spy.origin||frame_number>spy.until){som_spy_reset();return;}
        if(som_overlay_field()&&!ram[0xD0]&&!ram[0xFF]&&!ram[0xF1]&&!ram[0x52]&&ram[0x7D]!=1u&&!som_manual_disciplines)
            (void)som_spy_start(ram,spy.seed,SBIO_NONE);            /* not now: again on the next frame */
        return;
    }
    if(spy.phase==SPV_MAKE){som_spy_make(ram);return;}
    if(!som_mode_is(&mode_state,SOM_MODE_SPY)){                         /* home, or never arrived */
        fprintf(stderr,"[som-ai] SPY over (%s): %lu jobs done, %lu lost\n",som_mode_end_names[mode_state.ended<=SOM_MODE_END_FAILED?mode_state.ended:0],
                (unsigned long)spy_record.done,(unsigned long)spy_record.failed);
        som_spy_close(ram);return;
    }
    if(spy.phase==SPV_ASK_ANSWER){
        if(!som_exp_answered(ram))return;
        if(expedition.chosen==0){spy.phase=SPV_MAKE;spy.land=SBIO_NONE;spy.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;}
        else spy.phase=SPV_HOME;
        return;
    }
    if(map!=SNT_MAP)return;
    if(spy.phase>=SPV_GO&&spy.phase<=SPV_PLAY&&ram[0xE4]==1u&&(gar.benched&6u))som_gar_bench(ram,gar.benched&6u);     /* the game may bring them back */
    if(spy.phase==SPV_PLAY){
        const unsigned both=(1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
        if(som_quit_frame(&spy.quit,ram,"Leave the job? Neko will tell nobody.")||(som_intro_physical_buttons()&both)==both){
            spy.left=1;spy.phase=SPV_HOME;spy_record.failed++;som_spy_record_save();
            fprintf(stderr,"[som-ai] SPY contract %lu given up\n",(unsigned long)spy_job.number+1ul);return;
        }
        if(spy.quit.stage==2u)return;
    }
    if(!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;
    const uint8_t *h=ram+0xE000u+0x200u*(unsigned)som_spy_near(ram);
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);
    if(spy.phase==SPV_GO){
        if(mode_state.phase!=SOM_MODE_ACTIVE||som_clone_pending)return;
        som_gar_bench(ram,7u&~(1u<<(som_pad1_member_in(ram)%3u)));
        som_spy_torches(ram,1);
        spy.cursor=combat.next_seq?combat.next_seq-1u:0u;spy.px=hx;spy.py=hy;spy.call=frame_number+60ul;
        spy.phase=SPV_BRIEF;spy.until=frame_number+600ul;
    }
    if(spy.phase==SPV_BRIEF){                                            /* the game's own box; the guards wait for it */
        static MpInvite note;const char *text=spy_job.kind==SPY_CAPTAIN?
            "Neko:Their captain sleeps badly. See to it, then come back here. Not a sound!":
            "Neko:A scroll lies at the far end. Take it and come back here. Not a sound!";
        if(mp_note_build(&note,text,0u)&&mp_invite_run(ram,&note,0))spy.phase=SPV_PLAY;
        else if(frame_number>=spy.until)spy.phase=SPV_PLAY;
        return;
    }
    if(spy.phase==SPV_PLAY){
        som_place_keep(ram);
        if(spy_job.frames==1u)som_overlay_say(&overlay,"Strike from behind|START to leave",240u);
        if(!spy_job.taken&&spy_job.kind==SPY_SCROLL&&spy_dist(hx-(16*(int)spy_job.scroll[0]+8),hy-(16*(int)spy_job.scroll[1]+8))<18)som_spy_taken("You have the scroll.","the scroll is taken");
        const int gx=16*21+8,gy=16*37+8,away=spy_dist(hx-gx,hy-gy);
        if(!spy.armed&&away>40)spy.armed=1;
        if(spy_job.ready&&spy.armed&&away<=18){
            const unsigned gp=spy_settle(&spy_record,&spy_job);
            som_spy_record_save();
            for(unsigned k=0;k<SPY_GUARDS;k++)som_arena_list(ram,k,0,0u,1u,1u);
            for(unsigned s=0;s<3u;s++){uint8_t *m=ram+0xE600u+0x200u*s;if((int)s!=familiar.slot&&m[0]==1u&&m[0x180]<0x57u)m[0]=0x80;}
            char text[80];snprintf(text,sizeof(text),"%s, %u GP|%u without a sound%s",spy_rank_names[spy_rank(&spy_job)],gp,spy_job.silent,
                spy_rank(&spy_job)==SPY_MASTER&&spy_job.silent<spy_need(spy_job.number)?". More, and you are a Grand Master":"");
            som_overlay_say(&overlay,text,300u);
            fprintf(stderr,"[som-ai] SPY contract %lu done: %s, score %u, %u GP; silent %u, open %u, alarms %u, wondered %u, %lu frames\n",
                    (unsigned long)spy_job.number+1ul,spy_rank_names[spy_rank(&spy_job)],spy_score(&spy_job),gp,spy_job.silent,spy_job.open,
                    spy_job.alarms,spy_job.wondered,(unsigned long)spy_job.frames);
            som_soc_news(SC_THEFT,0,som_land_said(spy_job.land),"",spy.origin);
            spy.phase=SPV_PAY;spy.until=frame_number+200ul;
        }
        return;
    }
    if(frame_number<spy.until&&spy.phase!=SPV_HOME)return;
    if(spy.phase==SPV_PAY){
        if(spy_record.owed){
            const uint8_t pay[4]={0x36,(uint8_t)spy_record.owed,(uint8_t)(spy_record.owed>>8),0x00};
            if(!som_arena_script(ram,pay,4u))return;
            fprintf(stderr,"[som-ai] SPY paid %lu GP\n",(unsigned long)spy_record.owed);
            spy_record.owed=0;som_spy_record_save();
        }
        spy.phase=SPV_ASK;
    }else if(spy.phase==SPV_ASK){
        static const char *const label[2]={"Next","Home"};
        if(som_exp_ask(ram,"Neko:Neat work! I have another. Will you?",label,2u))spy.phase=SPV_ASK_ANSWER;
    }else if(spy.phase==SPV_HOME){
        som_gar_unbench(ram);
        if(gar.boy_down?!som_arena_carry_home(ram,som_mode_way_out(&mode_state)):!som_arena_go(ram,som_mode_way_out(&mode_state),0))return;
        gar.boy_down=0;gar.benched=0;
        const unsigned act=som_mode_end(&mode_state,SOM_MODE_END_NORMAL,(uint32_t)frame_number);
        som_mode_apply(&mode_state,act,ram);som_mode_log("leaving");
        som_arena_say(spy.left?"The job stays undone":"Neko will be in touch");
        spy.phase=SPV_OUT;
    }
}

/* ---- the picture ---- */
static int som_spy_drawn(const uint8_t *ram){
    return spy.phase==SPV_PLAY&&ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&(som_word(ram+0xDC)&0x1FFu)==SNT_MAP;
}
/* What there is to know is told by light, not by marks (player, 2026-12-24).
 * A guard's lantern shines on the ground it sees, no more and no less, and
 * stops at the walls; warm while calm, amber and unsteady when it wonders,
 * red and beating when it knows. Your noise is a pale glow round your feet,
 * as wide as it is heard. Gold: the scroll. A shaft of moonlight: the way out.
 * Called after the heroes' exposure is measured: none of this betrays you
 * by itself, the guard's eyes do. */
static void som_spy_lights(const uint8_t *ram,int ox,int oy){
    if(!som_spy_drawn(ram))return;
    static const uint16_t tint[SPY_STATES][3]={{290,265,185},{350,200,40},{380,60,40},{330,150,40},{0,0,0}};
    const uint8_t *h=ram+0xE000u+0x200u*(unsigned)som_spy_near(ram);
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);
    for(unsigned s=0;s<SPY_LIVE;s++){
        const unsigned r=spy.rec[s];
        if(r>=spy_job.n||spy_job.g[r].state==SPY_DOWN||spy.marked[r])continue;
        const SpyGuard *g=&spy_job.g[r];const uint16_t *c=tint[g->state];
        unsigned k=244u+((unsigned)(((frame_number/5ul+r*7ul)*2654435761ul)>>29)&3u)*4u;             /* a flame is never still */
        if(g->state==SPY_ALERT)k=frame_number%24ul<12ul?256u:150u;
        else if(g->state!=SPY_CALM)k=170u+(unsigned)(frame_number*37ul%80ul);
        const unsigned rr=c[0]*k>>8,gg=c[1]*k>>8,bb=c[2]*k>>8;
        som_light_add(&light_scene,ox+g->x,oy+g->y-10,r==spy_job.captain?30:22,rr*3u/4u,gg*3u/4u,bb*3u/4u);
        int range=spy_sight(light_scene.target);if(g->state==SPY_ALERT||g->state==SPY_SEARCH)range+=range/3;
        SomBeam *b=som_light_beam(&light_scene,ox+g->x,oy+g->y,spy_dx[g->dir],spy_dy[g->dir],range,rr,gg,bb);
        if(!b)continue;
        for(int i=0;i<(int)SOM_LIGHT_RAYS;i++){          /* across, as the beam counts it: dy to the right, dx downward */
            const int part=i-(int)SOM_LIGHT_RAYS/2;int d=6;
            for(;d<range;d+=6){
                const int side=part*som_beam_wide(d)*2/(int)(SOM_LIGHT_RAYS-1u);
                if(!snt_floor(&spy_place,(g->x+spy_dx[g->dir]*d+spy_dy[g->dir]*side)/16,(g->y+spy_dy[g->dir]*d+spy_dx[g->dir]*side)/16))break;
            }
            b->reach[i]=(int16_t)(d<range?d:range);
        }
    }
    /* the hero: a touch of moon, wider and brighter with the noise */
    const int want=24+spy_loud(spy.pace);
    if(spy.glow<want)spy.glow+=4;else if(spy.glow>want)spy.glow-=2;
    som_light_add(&light_scene,ox+hx,oy+hy-6,spy.glow,60,84,120);
    if(spy.noise&&frame_number<spy.noise+36ul){          /* the swing at the air: a pale flash that spreads */
        const unsigned age=(unsigned)(frame_number-spy.noise),k=36u-age;
        som_light_add(&light_scene,ox+spy.noise_x,oy+spy.noise_y-6,20+(int)age*4,k*5u,k*6u,k*7u);
    }
    const unsigned beat=(unsigned)(frame_number%96ul),swell=beat<48u?beat:96u-beat;
    if(spy_job.kind==SPY_SCROLL&&!spy_job.taken)
        som_light_add(&light_scene,ox+16*(int)spy_job.scroll[0]+8,oy+16*(int)spy_job.scroll[1]+4,30+(int)swell/6,260u+swell*2u,200u+swell*2u,50u);
    if(spy_job.ready)for(int up=0;up<4;up++)
        som_light_add(&light_scene,ox+16*21+8,oy+16*37+4-up*20,up?24:44,215u+swell,260u+swell,330u+swell);
}
/* The scroll itself lies in the picture, before the light falls on it. */
static void som_spy_scroll(const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    if(!som_spy_drawn(ram)||width<256u||height<224u||spy_job.kind!=SPY_SCROLL||spy_job.taken)return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    const uint32_t paper=som_overlay_color(pixel_format,240,224,176),edge=som_overlay_color(pixel_format,120,84,40),seal=som_overlay_color(pixel_format,220,60,50);
    const SomPsiDraw d={overlay_frame,width/sx,height/sy,sx,sy,(unsigned)pixel_format,pitch,paper,paper,edge};
    int x,y;som_psi_xy(ram,ram[0xE00Bu+0x200u*(unsigned)som_spy_near(ram)],16*(int)spy_job.scroll[0]+8,16*(int)spy_job.scroll[1]+8,&x,&y);
    for(int j=-4;j<=3;j++)for(int i=-7;i<=7;i++)som_psi_px(&d,x+i,y+j,j==-4||j==3||i==-7||i==7?edge:abs(i)<=1&&j>-3&&j<2?seal:paper);
}
static const char *som_spy_way(const uint8_t *ram){
    static const char *const name[3][3]={{"NW","N","NE"},{"W","here","E"},{"SW","S","SE"}};
    const uint8_t *h=ram+0xE000u+0x200u*(unsigned)som_spy_near(ram);
    int gx=16*(int)spy_job.scroll[0]+8,gy=16*(int)spy_job.scroll[1]+8;
    if(spy_job.ready){gx=16*21+8;gy=16*37+8;}
    else if(spy_job.kind==SPY_CAPTAIN){gx=spy_job.g[spy_job.captain].x;gy=spy_job.g[spy_job.captain].y;}
    const int bx=gx-(int)som_word(h+2),by=gy-(int)som_word(h+4),ax=abs(bx),ay=abs(by);
    return name[ay<24||2*ay<ax?1:by<0?0:2][ax<24||2*ax<ay?1:bx<0?0:2];
}
/* Above the picture: the job in one line. */
static void som_spy_view(const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    if(!som_spy_drawn(ram)||ram[0xD0])return;
    char line[64];
    snprintf(line,sizeof(line),spy_job.ready?"Get out: %s":spy_job.kind==SPY_CAPTAIN?"The captain: %s":"The scroll: %s",som_spy_way(ram));
    som_overlay_label(overlay_frame,width,height,pitch,pixel_format,line,128,3,1,som_overlay_color(pixel_format,190,205,255));
}

/* ---- tests ---- */
/* The test player: real buttons. Goes round behind the nearest guard on its
 * way, strikes, takes the prize, walks out. */
static int som_spy_piloted(void){return spy.pilot&&spy.phase>=SPV_GO;}
static uint16_t som_spy_pilot(void){
    uint8_t *ram=som_live_wram();
    if(!ram||!som_spy_piloted())return 0;
    if(spy.pilot==2u&&spy.phase==SPV_PLAY)som_pilot_heal(ram);
    if(ram[0xD0])return spy.phase==SPV_ASK_ANSWER?(frame_number%200ul<4ul?1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT:frame_number%200ul>=60ul&&frame_number%200ul<63ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u):
        frame_number%50ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    if(spy.phase!=SPV_PLAY||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP)return 0;
    const uint8_t *h=ram+0xE000u+0x200u*(unsigned)som_spy_near(ram);const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);
    int gx=16*(int)spy_job.scroll[0]+8,gy=16*(int)spy_job.scroll[1]+8,best=130;const SpyGuard *prey=NULL;
    if(spy_job.ready){gx=16*21+8;gy=16*37+8;}
    else if(spy_job.kind==SPY_CAPTAIN&&spy_job.captain<spy_job.n){gx=spy_job.g[spy_job.captain].x;gy=spy_job.g[spy_job.captain].y;}
    for(unsigned s=0;s<SPY_LIVE;s++){
        if(spy.rec[s]>=spy_job.n||spy_job.g[spy.rec[s]].state==SPY_DOWN||spy.marked[spy.rec[s]])continue;
        const SpyGuard *g=&spy_job.g[spy.rec[s]];const int d=spy_dist(g->x-hx,g->y-hy);if(d<best){best=d;prey=g;}
    }
    if(!prey)return som_pilot_buttons(ram,gx,gy,0);
    if(prey->state==SPY_ALERT)return som_pilot_buttons(ram,prey->x,prey->y,1);
    const int bx=prey->x-22*spy_dx[prey->dir],by=prey->y-22*spy_dy[prey->dir];
    if(!spy_in_view(prey,hx,hy,256u)&&best<30)return som_pilot_buttons(ram,prey->x,prey->y,1);
    if(spy_in_view(prey,hx,hy,256u))return 0;                            /* stand still until it looks away */
    return som_pilot_buttons(ram,bx,by,0);
}
/* spy N [LAND] / spy_pilot on|healed|off / spy_at K WHERE / spy_goal / spy_gate / spy_info / spy_reload */
static int som_spy_command(const char *command){
    uint8_t *ram=som_live_wram();unsigned v,k;char what[32]="";
    if(!ram||!on_turbo)return 0;
    if(!strncmp(command,"spy_pilot",9)){spy.pilot=strstr(command,"off")?0:strstr(command,"healed")?2u:1u;return 1;}
    uint8_t *h=ram+0xE000u+0x200u*(unsigned)som_spy_near(ram);
    if(sscanf(command,"spy_at %u %31s",&k,what)==2&&spy.phase==SPV_PLAY&&k<spy_job.n){       /* the hero put behind, or before, a guard */
        const SpyGuard *g=&spy_job.g[k];const int by=!strcmp(what,"front")?26:-22;
        som_put_word(h+2,(uint16_t)(g->x+by*spy_dx[g->dir]));som_put_word(h+4,(uint16_t)(g->y+by*spy_dy[g->dir]));h[0x10]=spy_facing[by<0?g->dir:(g->dir+2u)&3u];return 1;
    }
    if(sscanf(command,"spy_still %u",&k)==1&&spy.phase==SPV_PLAY&&k<spy_job.n){spy_job.g[k].wait=2000u+24u;spy_job.g[k].dir=SPY_RIGHT;return 1;}
    if(!strcmp(command,"spy_goal")&&spy.phase==SPV_PLAY){som_put_word(h+2,(uint16_t)(16u*spy_job.scroll[0]+8u));som_put_word(h+4,(uint16_t)(16u*spy_job.scroll[1]+8u));return 1;}
    if(!strcmp(command,"spy_gate")&&spy.phase==SPV_PLAY){som_put_word(h+2,16*21+8);som_put_word(h+4,16*37+8);return 1;}
    if(sscanf(command,"spy_remake %u",&k)==1&&spy.phase==SPV_PLAY){       /* as the game does it: the stats of its kind, on the spot */
        for(unsigned s=0;s<SPY_LIVE;s++)if(spy.rec[s]==k){uint8_t *m=ram+0xE600u+0x200u*s;som_put_word(m+0x182,600u);som_put_word(m+0x184,600u);som_combat_rebase(m);}
        return 1;
    }
    if(sscanf(command,"spy_twin %u",&k)==1&&spy.phase==SPV_PLAY){         /* the guard's kind comes to help, in another's place */
        for(unsigned s=0;s<SPY_LIVE;s++)if(spy.rec[s]==k){
            const unsigned o=(s+1u)%SPY_LIVE;uint8_t *m=ram+0xE600u+0x200u*o,*e=ram+SOM_ARENA_LIST+16u*k;
            memcpy(m,ram+0xE600u+0x200u*s,0x36u);m[0x180]=0x0E;som_put_word(m+0x182,300u);som_put_word(m+0x184,300u);
            e[2]=0;e[3]=(uint8_t)(6u+2u*o);return 1;
        }
        return 1;
    }
    if(!strcmp(command,"spy_lose")&&spy.phase==SPV_PLAY){som_put_word(h+0x182,0);return 1;}
    if(!strcmp(command,"spy_reload")&&!spy.phase){spy_record_ready=0;som_spy_record_load();return 1;}
    if(sscanf(command,"spy_number %u",&v)==1&&!spy.phase){memset(&spy_record,0,sizeof(spy_record));spy_record.next=spy_record.done=spy_record.rank[0]=v;spy_record_ready=1;return 1;}
    if(!strcmp(command,"spy_info")){
        som_spy_record_load();
        fprintf(stderr,"[som-ai] SPY info: phase %u, next %lu, done %lu, lost %lu, owed %lu, silent %lu, benched %u, hero %u,%u light %u pace %u (%u px in 8 frames)\n",spy.phase,
                (unsigned long)spy_record.next,(unsigned long)spy_record.done,(unsigned long)spy_record.failed,(unsigned long)spy_record.owed,(unsigned long)spy_record.silent,
                gar.benched,som_word(h+2),som_word(h+4),som_spy_light((unsigned)som_spy_near(ram)),spy.pace,spy.moved);
        for(unsigned r=0;spy.phase==SPV_PLAY&&r<spy_job.n;r++){const SpyGuard *g=&spy_job.g[r];
            fprintf(stderr,"[som-ai] SPY info guard %u: %s at %d,%d facing %u doubt %u wait %u health %u of %u pose %02X, slot %d\n",r,spy_state_names[g->state],g->x,g->y,g->dir,g->doubt,g->wait,spy.hp[r],spy.max[r],
                    spy.rec[0]==r?ram[0xE61Cu]:spy.rec[1]==r?ram[0xE81Cu]:spy.rec[2]==r?ram[0xEA1Cu]:0u,
                    spy.rec[0]==r?0:spy.rec[1]==r?1:spy.rec[2]==r?2:-1);}
        return 1;
    }
    if(sscanf(command,"spy %u %31s",&v,what)>=1)return som_spy_start(ram,v,sbio_find(what));
    return 0;
}
