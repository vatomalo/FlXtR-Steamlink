/* Formats of the Grand Arena beyond duel and team: tag battle, free for all,
 * faction war (on the lists' ground) and the boss rush (in Watts' room, the
 * only place the bosses' own art and moves are known to hold). Included by
 * som_grand_arena_play.h in the middle of it: its state and helpers above are
 * used here, its frame function below calls these. */

/* A free place `lo`..`hi` steps from a point; each as likely. */
static int som_gar_cell(unsigned hx,unsigned hy,unsigned lo,unsigned hi,uint32_t seed,uint8_t out[2]){
    static uint16_t far[SOMG_CELLS];unsigned n=0;
    if(hx>=SOMG_W||hy>=SOMG_H)return 0;
    som_exp_steps((int)hx,(int)hy,far);
    for(unsigned y=hy>hi?hy-hi:0u;y<=hy+hi&&y<SOMG_H;y++)for(unsigned x=hx>hi?hx-hi:0u;x<=hx+hi&&x<SOMG_W;x++){
        const unsigned f=far[y*SOMG_W+x];
        if(f<lo||f>hi)continue;
        n++;
        if(sga_mix(seed,x+64u*y,n)%n)continue;
        out[0]=(uint8_t)x;out[1]=(uint8_t)y;
    }
    return n!=0u;
}
static unsigned som_gar_percent(unsigned k){return gar.max[k]?100u*gar.hp[k]/gar.max[k]:0u;}
/* The fighter goes to a point on its feet, along the floor, facing the way. 1: there. */
static int som_gar_walk(uint8_t *ram,unsigned k,int gx,int gy,int stop){
    static uint16_t far[SGA_MAX_FOES][SOMG_CELLS];static unsigned long asked[SGA_MAX_FOES];static int goal[SGA_MAX_FOES];
    uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];
    if((som_word(m+0x190)&0x8460u)||som_spell_caught(m)||som_word(m+0x1F1))return 0;       /* struck, asleep, caught in a spell */
    const int mx=(int)som_word(m+2),my=(int)som_word(m+4);int dx=gx-mx,dy=gy-my;
    m[0x06]=m[0x07]=0;                                                          /* not the way its own mind goes */
    const int there=abs(dx)+abs(dy)<=stop;
    if(!there){
        const int cell=gy/16*(int)SOMG_W+gx/16,cx=mx/16,cy=my/16;
        if(goal[k]!=cell||frame_number>=asked[k]+90ul||asked[k]>frame_number){goal[k]=cell;asked[k]=frame_number;som_exp_steps(gx/16,gy/16,far[k]);}
        if(cx<0||cy<0||cx>=(int)SOMG_W||cy>=(int)SOMG_H)return 0;
        unsigned now=far[k][(unsigned)cy*SOMG_W+(unsigned)cx];int to=-1;
        for(unsigned d=0;d<4u;d++){
            const int x=cx+somg_dx[d],y=cy+somg_dy[d];
            if(x<0||y<0||x>=(int)SOMG_W||y>=(int)SOMG_H)continue;
            const unsigned f=far[k][(unsigned)y*SOMG_W+(unsigned)x];if(f<now){now=f;to=(int)d;}
        }
        if(to>=0&&now){dx=16*(cx+somg_dx[to])+8-mx;dy=16*(cy+somg_dy[to])+8-my;}
        else if(to<0&&now)return 0;                                             /* no way there */
        const int s=1+(int)(frame_number&1ul);
        som_put_word(m+2,(uint16_t)(mx+(dx>s?s:dx<-s?-s:dx)));som_put_word(m+4,(uint16_t)(my+(dy>s?s:dy<-s?-s:dy)));
    }
    if(dx||dy)m[0x10]=dx&&abs(dy)<=2*abs(dx)?(dx>0?0x02:0x82):(dy>0?0x01:0x00);
    return there;
}

/* ---- free for all: three fighters, one hero, each for itself ---- */
static void som_gar_free(uint8_t *ram){
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.state[k]!=1u)continue;
        uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];
        unsigned j=gar.rival[k];
        if(frame_number>=gar.choose[k]||(j<SGA_HERO&&gar.state[j]!=1u)){
            unsigned d[4]={0},pc[4]={0};
            for(unsigned i=0;i<4u;i++){
                const uint8_t *o=i==SGA_HERO?h:ram+0xE600u+0x200u*(gar.slot[i]<3u?gar.slot[i]:0u);
                if(i==k||(i<SGA_HERO&&(i>=gar.foes||gar.state[i]!=1u)))continue;
                d[i]=1u+(unsigned)(abs((int)som_word(o+2)-(int)som_word(m+2))+abs((int)som_word(o+4)-(int)som_word(m+4)));
                pc[i]=i==SGA_HERO?100u*som_word(h+0x182)/(som_word(h+0x184)?som_word(h+0x184):1u):som_gar_percent(i);
            }
            const unsigned was=j;
            j=sga_free_target(k,sga_fighters[gar.who[k]%SGA_FIGHTERS].temper,d,pc,sga_mix(gar.m.seed,(uint32_t)frame_number,k));
            gar.rival[k]=(uint8_t)j;gar.choose[k]=frame_number+300ul+60ul*k;
            if(was!=j)fprintf(stderr,"[som-ai] LISTS %s goes for %s\n",som_gar_foe_name(k),j<SGA_HERO?som_gar_foe_name(j):"the hero");
        }
        if(j>=SGA_HERO)continue;                       /* the hero: its own mind and the enemy tactics have it */
        const uint8_t *t=ram+0xE600u+0x200u*gar.slot[j];
        m[0x1AC]=0xFF;m[0x1ED]=0x7F;                   /* no hero in mind, no bite in the air */
        if(!som_gar_walk(ram,k,(int)som_word(t+2),(int)som_word(t+4),22)||frame_number<gar.struck[k]+50ul||som_word(t+0x1F1))continue;
        /* a blow through the game's own damage: about twenty even ones settle it, the better fighter needs fewer */
        const unsigned odds=sga_expect(gar_book.f[gar.who[k]%SGA_FIGHTERS].c.rating,gar_book.f[gar.who[j]%SGA_FIGHTERS].c.rating);
        const unsigned hurt=1u+gar.max[j]*odds/10000u*(75u+sga_mix(gar.m.seed,(uint32_t)frame_number,k)%51u)/100u;
        gar.struck[k]=gar.blow=frame_number;gar.by_foe[j]=1;gar.brawl++;
        som_damage_queue(ram+0xE600u+0x200u*gar.slot[j],hurt,SOM_DMG_NOBODY,SOM_ABIL_OTHER);
    }
}

/* ---- faction war ---- */
static int som_gar_banner_on(void){return gar.phase>=GAR_INTRO&&gar.phase<=GAR_BREAK&&gar.m.format==SGA_WAR&&gar.banner[0];}
static int som_gar_by_banner(const uint8_t *o){
    return abs((int)som_word(o+2)-(16*gar.banner[0]+8))<=30&&abs((int)som_word(o+4)-(16*gar.banner[1]+8))<=22;
}
/* Which way the banner is when it is far off. */
static const char *som_gar_banner_way(const uint8_t *ram){
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int dx=16*gar.banner[0]+8-(int)som_word(h+2),dy=16*gar.banner[1]+8-(int)som_word(h+4);
    if(abs(dx)<70&&abs(dy)<60)return "";
    return abs(dx)>=abs(dy)?dx<0?", to the left":", to the right":dy<0?", up":", down";
}
static void som_gar_war_begin(const uint8_t *ram){
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    sga_war_begin(&gar.war);gar.banner[0]=gar.banner[1]=0;
    if(!som_gar_cell(som_word(h+2)/16u,som_word(h+4)/16u,5u,8u,gar.m.seed,gar.banner)){gar.banner[0]=(uint8_t)(som_word(h+2)/16u);gar.banner[1]=(uint8_t)(som_word(h+4)/16u);}
    fprintf(stderr,"[som-ai] LISTS the banner stands at %u,%u, %s leads the %s host\n",gar.banner[0],gar.banner[1],som_gar_foe_name(0),
            som_fac_names[sga_fighters[gar.who[0]%SGA_FIGHTERS].faction]);
}
/* 0 goes on, else SGA_WAR_WON / SGA_WAR_LOST. */
static int som_gar_war(uint8_t *ram){
    int ours=0,theirs=0;
    for(unsigned who=0;who<3u;who++){const uint8_t *o=ram+0xE000u+0x200u*who;ours+=o[0]==1u&&som_word(o+0x182)&&som_gar_by_banner(o);}
    for(unsigned k=0;k<gar.foes;k++)if(gar.state[k]==1u)theirs+=som_gar_by_banner(ram+0xE600u+0x200u*gar.slot[k]);
    const int had=gar.war.commander,was=gar.war.hold/25;
    const int r=sga_war_step(&gar.war,ours,theirs,frame_number-gar.began);
    if(gar.war.hold/25!=was&&!r)fprintf(stderr,"[som-ai] LISTS the banner: %d of 100, host %u\n",gar.war.hold,gar.war.troops);
    if(r)return r;
    if(!had&&gar.war.commander==1){
        char t[80];snprintf(t,sizeof(t),"%s takes the field!",som_gar_foe_name(0));som_arena_say(t);
        gar.state[0]=0;som_gar_near(ram,0);gar.calls=0;gar.phase=GAR_CALL;
        fprintf(stderr,"[som-ai] LISTS %s\n",t);
    }
    /* one soldier sees to the banner while nobody of ours is near it */
    if(!ours)for(unsigned k=1;k<gar.foes;k++)if(gar.state[k]==1u){(void)som_gar_walk(ram,k,16*gar.banner[0]+8,16*gar.banner[1]+8,14);break;}
    for(unsigned k=1;k<gar.foes;k++){                  /* the next of the host takes a fallen one's place */
        if(gar.state[k]!=2u||!gar.war.troops||frame_number<gar.fell[k]+240ul||gar.phase!=GAR_FIGHT)continue;
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        gar.war.troops--;gar.state[k]=0;gar.hp[k]=0;gar.gone--;gar.calls=0;
        (void)som_gar_cell(som_word(h+2)/16u,som_word(h+4)/16u,6u,9u,sga_mix(gar.m.seed,(uint32_t)frame_number,k),gar.spot[k]);
        gar.phase=GAR_CALL;
    }
    return SGA_WAR_ON;
}
static void som_gar_banner_draw(const uint8_t *ram,const SomPsiDraw *d){
    if(!som_gar_banner_on())return;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);int x,y;
    som_psi_xy(ram,h[0x0B],16*gar.banner[0]+8,16*gar.banner[1]+8,&x,&y);
    SomPsiDraw g=*d;const int hold=gar.war.hold;
    g.violet=hold>50?som_overlay_color(pixel_format,90,170,255):hold<50?som_overlay_color(pixel_format,255,90,70):som_overlay_color(pixel_format,230,230,230);
    g.pale=som_overlay_color(pixel_format,255,255,255);g.dark=som_overlay_color(pixel_format,60,44,30);
    som_psi_ring(&g,x,y,30,22,(unsigned)(frame_number/6ul)&15u,1u);
    for(int up=0;up<34;up++){som_psi_px(&g,x,y-up,g.dark);som_psi_px(&g,x+1,y-up,g.dark);}
    for(int i=0;i<16;i++)for(int j=0;j<10;j++){                                /* the cloth: ours blue, theirs red */
        const int wave=((unsigned)i+frame_number/5ul)%8ul<4u?0:1;
        som_psi_px(&g,x+2+i,y-33+j+wave,j==0||j==9?g.pale:g.violet);
    }
}

/* ---- tag battle ---- */
static unsigned som_gar_reserve(const uint8_t *ram,unsigned from){       /* who can step in after `from`; 3: nobody */
    for(unsigned i=1;i<3u;i++){const unsigned w=(from+i)%3u;if((gar.benched>>w&1u)&&!(gar.fallen>>w&1u)&&som_word(ram+0xE184u+0x200u*w))return w;}
    return 3u;
}
static int som_gar_tagging(void){return gar.tag!=0u;}
static void som_gar_tag_ask(uint8_t *ram,int down){
    const unsigned from=som_pad1_member_in(ram)%3u,to=som_gar_reserve(ram,from);
    if(gar.tag||to>2u||(!down&&frame_number<gar.tagged+SGA_TAG_WAIT))return;
    gar.tag=1;gar.tag_from=(uint8_t)from;gar.tag_to=(uint8_t)to;gar.tag_down=(uint8_t)down;gar.tag_at=frame_number;
    if(down)gar.fallen|=1u<<from;
    fprintf(stderr,"[som-ai] LISTS %s %s, %s steps in\n",som_party_names[from],down?"is down":"tags out",som_party_names[to]);
}
/* 1: the change goes on, nothing else may happen to the party now. */
static int som_gar_tag_frame(uint8_t *ram){
    if(!gar.tag)return 0;
    uint8_t *from=ram+0xE000u+0x200u*gar.tag_from,*to=ram+0xE000u+0x200u*gar.tag_to;
    if(gar.tag==1u){
        const int stand=gar.tag_down||(gar.tag_to==0u&&gar.boy_down);
        gar.tag_hp=som_word(from+0x182);
        if(gar.tag_to)som_gar_unbench_one(ram,gar.tag_to);
        if(stand){
            const uint16_t in=som_word(to+0x182);
            if(!som_arena_carry_home(ram,SOM_ARENA_STAY))return 1;       /* the fallen stand up by the game's own script */
            if(gar.tag_to)som_put_word(to+0x182,in);
            if(!gar.tag_down)som_put_word(from+0x182,gar.tag_hp);
        }
        gar.tag=2;return 1;
    }
    if(gar.tag==2u){
        if(ram[0xD0])return 1;
        if(gar.tag_to==0u){
            memcpy(to+2,from+2,4);to[0x0B]=from[0x0B];
            som_put_word(to+0x182,gar.bench_hp[0]?gar.bench_hp[0]:1u);som_put_word(to+0x1F1,0);som_combat_rebase(to);
            gar.boy_down=0;gar.benched&=~1u;
        }
        gar.tag=3;gar.tag_at=frame_number;
    }
    if(som_pad1_member_in(ram)%3u!=gar.tag_to){                          /* the game's own Select does it (som_gar_select) */
        if(frame_number<gar.tag_at+180ul)return 1;
        ram[0xD9]=(uint8_t)((ram[0xD9]&~7u)|1u<<gar.tag_to);
        fprintf(stderr,"[som-ai] LISTS the change was made by hand\n");
    }
    som_gar_bench(ram,1u<<gar.tag_from);
    if(gar.tag_down)gar.bench_hp[gar.tag_from]=0;
    gar.tag=0;gar.tagged=gar.blow=frame_number;gar.changes++;
    /* the one who steps in opens with a blow at whoever stands close */
    for(unsigned k=0;k<gar.foes;k++){
        if(gar.state[k]!=1u)continue;
        uint8_t *m=ram+0xE600u+0x200u*gar.slot[k];
        if(abs((int)som_word(m+2)-(int)som_word(to+2))+abs((int)som_word(m+4)-(int)som_word(to+4))>56||som_word(m+0x1F1)||som_spell_caught(m))continue;
        som_queue_damage(m,1u+gar.max[k]/20u,gar.tag_to,SOM_ABIL_OTHER);
        fprintf(stderr,"[som-ai] LISTS %s opens with a blow\n",som_party_names[gar.tag_to]);
    }
    char t[48];snprintf(t,sizeof(t),"%s steps in!",som_party_names[gar.tag_to]);som_overlay_say(&overlay,t,70u);
    return 0;
}
/* Select in the game's own frame while the change waits for it. */
static uint16_t som_gar_select(void){
    const uint8_t *ram=som_live_wram();
    if(!ram||gar.tag!=3u||som_pad1_member_in(ram)%3u==gar.tag_to)return 0;
    return (frame_number-gar.tag_at)%20ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_SELECT:0u;
}
static void som_gar_tag_rules(uint8_t *ram){
    if(frame_number%180ul==0ul&&gar.rest<SGA_TAG_REST){                  /* those who wait get their breath back, up to a point */
        gar.rest++;
        for(unsigned who=0;who<3u;who++)if((gar.benched>>who&1u)&&!(gar.fallen>>who&1u)){
            const unsigned most=som_word(ram+0xE184u+0x200u*who),hp=gar.bench_hp[who]+(most+99u)/100u;gar.bench_hp[who]=(uint16_t)(hp>most?most:hp);}
        for(unsigned k=0;k<gar.foes;k++)if(gar.state[k]==3u){const unsigned hp=gar.hp[k]+(gar.max[k]+99u)/100u;gar.hp[k]=(uint16_t)(hp>gar.max[k]?gar.max[k]:hp);}
    }
    unsigned on=SGA_MAX_FOES,pc[SGA_MAX_FOES];
    for(unsigned k=0;k<gar.foes;k++){pc[k]=gar.max[k]?som_gar_percent(k):100u;if(gar.state[k]==1u||gar.state[k]==0u)on=k;}
    const int down=on>=SGA_MAX_FOES;
    if(gar.phase!=GAR_FIGHT||(!down&&frame_number<gar.foe_tagged+SGA_TAG_WAIT))return;
    const int next=sga_tag_next(gar.state,pc,gar.foes,on,down);
    if(next<0)return;
    if(!down){
        uint8_t *m=ram+0xE600u+0x200u*gar.slot[on];
        if(som_spell_caught(m)||som_word(m+0x1F1))return;
        gar.spot[next][0]=(uint8_t)(som_word(m+2)/16u);gar.spot[next][1]=(uint8_t)(som_word(m+4)/16u);
        som_gar_let_go(on);m[0]=0;gar.state[on]=3;gar.slot[on]=SOM_GAR_NOBODY;gar.met--;ram[SOM_ARENA_LIST+16u*on]&=0x7Fu;
    }else som_gar_near(ram,(unsigned)next);
    gar.state[next]=0;gar.foe_tagged=gar.blow=frame_number;gar.calls=0;gar.phase=GAR_CALL;
    char t[64];snprintf(t,sizeof(t),"%s steps in!",som_gar_foe_name((unsigned)next));som_arena_say(t);
    fprintf(stderr,"[som-ai] LISTS %s (%u %%) for %s\n",t,pc[next],down?"the fallen":som_gar_foe_name(on));
}

static int som_gar_command(const char *command);
/* ---- boss rush: every boss the party has beaten in the story, in the order
 * of their strength, against the clock, in Watts' room ---- */
static struct {int on,wins;SgaMatch m;SgaOutcome out;unsigned stage,count,phase,hero;uint8_t order[SOM_ARENA_BOSS_COUNT],purse[5];unsigned long at,began;int pay;} rush;
static void som_rush_purse(int id){                   /* -1: the boss pays again as the game has it */
    size_t size=0;uint8_t *live=backend_rom?backend_rom(&size):NULL;uint8_t *p=rush.purse;
    if(!live||size<0x400000u)return;
    if(p[0]){uint8_t *r=live+0x101C00u+29u*(p[0]-1u);r[16]=p[1];r[17]=p[2];r[27]=p[3];r[28]=p[4];p[0]=0;}
    if(id>=0){uint8_t *r=live+0x101C00u+29u*(unsigned)id;p[0]=(uint8_t)(id+1);p[1]=r[16];p[2]=r[17];p[3]=r[27];p[4]=r[28];r[16]=r[17]=r[27]=r[28]=0;}
}
static void som_rush_settle(int won){
    if(!rush.on)return;
    rush.on=0;rush.out.won=won;rush.out.stage=rush.stage;rush.out.hero=rush.hero;
    {const unsigned c=som_disc_member_class(&disciplines,rush.hero);rush.out.cls=c<SGA_CLASSES?c:SGA_CLASSES;}
    som_rush_purse(-1);
    const SgaSettled s=sga_settle(&gar_book,&rush.m,&rush.out);
    if(s.done){(void)som_gar_book_save();som_soc_news(won?SC_FEAT:SC_FELL,0,"the old bosses","",SOM_ARENA_MAP);}
    rush.pay=1;
    fprintf(stderr,"[som-ai] LISTS match %lu settled: %s, %u of %u bosses in %lu frames, %u GP, %u medals\n",(unsigned long)rush.m.number,won?"won":"lost",
            rush.stage,rush.count,(unsigned long)rush.out.frames,s.gold,s.medals);
}
static void som_rush_drop(void){som_rush_purse(-1);rush.on=0;}       /* a loaded state: that rush never was */
static void som_rush_open(void){                      /* from the lists' menu: Watts' room takes over */
    memset(&rush,0,sizeof(rush));rush.on=1;
}
static void som_rush_frame(uint8_t *ram){             /* the room's frame while its mode is the rush */
    char t[80];const uint8_t *records=som_rom_at(0xD01C00u,29u*0x80u);
    if(!rush.on||!records){if(arena_phase!=3)som_arena_say("No rush is on|walk out at the gate");arena_phase=3;return;}
    const unsigned party=som_gar_party_level(ram);
    if(!rush.count){
        for(unsigned i=0;i<SOM_ARENA_BOSS_COUNT;i++)if(som_arena_boss_beaten(ram,i)){
            unsigned at=rush.count++;
            while(at&&records[29u*som_arena_bosses[rush.order[at-1u]].id]>records[29u*som_arena_bosses[i].id]){rush.order[at]=rush.order[at-1u];at--;}
            rush.order[at]=(uint8_t)i;
        }
        if(!rush.count){rush.on=0;arena_phase=3;som_arena_say("No boss beaten yet");fprintf(stderr,"[som-ai] LISTS no boss beaten in the story: no rush\n");return;}
        rush.hero=som_pad1_member_in(ram)%3u;
        sga_arrange(&gar_book,&rush.m,SGA_RUSH,gar_book.team.rating,som_gar_present(ram),sga_all());
        fprintf(stderr,"[som-ai] LISTS match %lu: Boss rush, %u bosses\n",(unsigned long)rush.m.number,rush.count);
    }
    const unsigned id=som_arena_bosses[rush.order[rush.stage<rush.count?rush.stage:0u]].id;
    if(rush.phase==0u){
        if(frame_number<arena_at)return;
        static const uint8_t refresh[2]={0x09,0x00};
        som_arena_clear_list(ram);som_arena_list(ram,0u,1,id,16u,13u);som_rush_purse((int)id);
        if(!som_arena_script(ram,refresh,2u))return;
        snprintf(t,sizeof(t),"Boss rush|%u of %u",rush.stage+1u,rush.count);som_arena_say(t);
        rush.phase=1;rush.at=frame_number+300ul;return;
    }
    if(rush.phase==1u){
        uint8_t *m=NULL;
        for(unsigned k=0;k<3u&&!m;k++){uint8_t *o=ram+0xE600u+0x200u*k;if((int)k!=familiar.slot&&o[0]==1u&&o[0x180]==id&&som_word(o+0x182))m=o;}
        if(!m){if(frame_number>=rush.at){rush.phase=0;arena_at=frame_number+60ul;}return;}
        const unsigned own=records[29u*id];
        if(own<party){                                /* an early boss is no pushover for a grown party; three times its HP at most */
            unsigned p=100u*(party+6u)/(own+6u);if(p>300u)p=300u;
            unsigned hp=som_word(m+0x184)*p/100u;if(hp>9999u)hp=9999u;
            som_put_word(m+0x184,(uint16_t)hp);som_put_word(m+0x182,(uint16_t)hp);som_combat_rebase(m);
            const unsigned str=m[0x188]+(party-own);m[0x188]=(uint8_t)(str>99u?99u:str);
        }
        ram[SOM_ARENA_LIST+9u]=0xFF;
        fprintf(stderr,"[som-ai] LISTS boss %u of %u: species %02X, level %u, HP %u\n",rush.stage+1u,rush.count,id,own,som_word(m+0x182));
        rush.phase=2;rush.began=frame_number;rush.at=0;return;
    }
    if(rush.phase==2u){
        if(som_arena_alive(ram)){rush.at=0;if(rush.wins&&(frame_number-rush.began)%150ul==149ul)(void)som_gar_command("lists_win");return;}
        if(!rush.at){rush.at=frame_number+120ul;return;}                 /* it is falling */
        if(frame_number<rush.at)return;
        rush.stage++;rush.out.frames+=(uint32_t)(frame_number-120ul-rush.began);
        fprintf(stderr,"[som-ai] LISTS boss %u beaten, %lu frames in all\n",rush.stage,(unsigned long)rush.out.frames);
        if(rush.stage>=rush.count){
            som_rush_settle(1);
            snprintf(t,sizeof(t),"The rush is run!|%u bosses in %lu:%02lu",rush.count,(unsigned long)rush.out.frames/3600ul,(unsigned long)rush.out.frames/60ul%60ul);
            som_overlay_say(&overlay,t,300u);arena_phase=3;return;
        }
        som_arena_heal(ram,35u);rush.phase=0;arena_at=frame_number+240ul;
        snprintf(t,sizeof(t),"%u down|a breath, then the next",rush.stage);som_arena_say(t);
    }
}
/* Out of the room by the gate, by defeat or by a loaded state: it is over.
 * What it earned is handed over as soon as the party may be spoken to. */
static void som_rush_watch(uint8_t *ram){
    if(rush.on&&rush.count&&!som_mode_is(&mode_state,SOM_MODE_ARENA)&&!som_mode_busy(&mode_state))som_rush_settle(0);
    if(!rush.pay||gar.phase||!som_overlay_field()||ram[0xD0]||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0x7D]==1u)return;
    if(som_gar_pay(ram))rush.pay=0;
}
