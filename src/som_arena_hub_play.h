/* The arena castle in the game: included by som_grand_arena_play.h, before
 * its frame. Watts sends the party here. It is a generated place like the
 * others (map 503): castle halls, the same ones on every visit, with residents of the
 * game's own towns; who they are and what they say is in som_arena_hub.h.
 * A talk is seen by the button and the neighbour, then the game's own box
 * asks. A match is fought elsewhere; afterwards the party is back here. The
 * whole visit is one mode ("lists"): the way home restores HP, MP and bag. */
#define SOM_HUB_LAND SBIO_CASTLE
#define SOM_HUB_SEED 1197u               /* chosen by eye: carpet steps, two halls, the great wall at the back */
#define SOM_HUB_DARK 12u                 /* brighter than other castles: faces are to be found here */
#define SOM_HUB_TOWN 261u                /* its people and their colours */
#define SOM_HUB_REACH 30
static struct {
    uint8_t kind[HUB_ROLES],x[HUB_ROLES],y[HUB_ROLES],slot[HUB_ROLES],rival[2];
    unsigned visits,page,want,ware,b_was,ready,goal,talks,sim;unsigned long deadline,asked;uint32_t crowd;
    int talk;SomQuit quit;MpInvite note;char say[100];
} hub;
static unsigned som_hub_rival(unsigned i){return hub.rival[i&1u];}
static int som_hub_active(void){return gar.phase==GAR_HUB||gar.phase==GAR_HUB_ANSWER;}
/* residents of SOM_HUB_TOWN, one look for each part */
static const uint8_t som_hub_kinds[HUB_ROLES]={0xC7,0xCF,0xC9,0xCA,0xC5,0xC4,0xA6,0xC8};
static int som_hub_open(const uint8_t *ram){
    if(!som_gar_open(ram))return 0;
    gar.hub=1;gar.phase=GAR_HUB_MAKE;gar.deadline=snt_now_ms()+SOM_EXP_WAIT_MS;
    memset(&hub,0,sizeof(hub));
    som_arena_say("To the arena castle|wait here a moment");
    return 1;
}
/* On every way in: the first from Watts, later from a match. */
static void som_hub_make(uint8_t *ram){
    static SntTown place;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    snt_worker_hurry(1);
    if((gar.first&&map!=gar.origin)||snt_now_ms()>gar.deadline+(gar.first?0:SOM_EXP_WAIT_MS*4.0)){
        snt_worker_cancel();snt_worker_hurry(0);
        fprintf(stderr,"[som-ai] HUB not made: %s\n",gar.first&&map!=gar.origin?"the party walked off":"too slow");
        som_arena_say("The way to the arena is closed");
        if(gar.first)memset(&gar,0,sizeof(gar));else{gar.hub=0;gar.phase=GAR_HOME;}
        return;
    }
    const int r=snt_worker_request(SOM_HUB_LAND,som_biomes[SOM_HUB_LAND].sample[0],0u,HUB_ROLES,SOM_HUB_SEED,&place);
    if(!r)return;
    if(r<0){gar.deadline=0;if(!gar.first)gar.deadline=-1e12;return;}
    if(!som_overlay_field()||ram[0xD0]||ram[0xFF]||ram[0xF1]||ram[0x52]||som_clone_pending)return;
    if(gar.boy_down||(!gar.first&&som_gar_all_down(ram))){                     /* everybody stands before they travel */
        if(som_arena_carry_home(ram,SOM_ARENA_STAY)){gar.boy_down=0;gar.benched&=6u;}
        return;
    }
    som_gar_unbench(ram);if(!gar.first)som_gar_dismiss();
    som_gar_purse(0);
    for(unsigned i=0;i<HUB_ROLES&&i<place.count;i++){
        uint8_t *e=place.records[i];e[5]=som_hub_kinds[i];hub.kind[i]=e[5];hub.x[i]=e[2];hub.y[i]=e[3]&0x7Fu;
        if(i<HUB_RIVAL||i==HUB_RIVAL)e[3]|=0x80u;                              /* officials keep their place; the others stroll */
    }
    snt_people(&place,patched_rom,SOM_HUB_TOWN,gar.origin);
    const int gone=som_place_travel(ram,&place,SOM_HUB_LAND,SOM_MODE_LISTS,gar.first,map);
    if(gone<0)gar.deadline=0;
    if(gone<=0)return;
    snt_worker_hurry(0);
    gar_place=exp_place=place;gar.first=0;gar.menu=0;gar.until=0;gar.m.format=SGA_FORMATS;gar.benched=0;
    memset(expedition.mark,0,sizeof(expedition.mark));expedition.danger=0;expedition.cleared=0;
    memset(hub.slot,0,sizeof(hub.slot));memset(&hub.quit,0,sizeof(hub.quit));hub.talk=-1;hub.ready=0;hub.b_was=1;
    hub.crowd=sga_mix(gar_book.next,0x48u,++hub.visits);
    hub_rivals(&gar_book,gar_book.hero[gar.hero].rating,gar_book.next,hub.rival);
    gar.phase=GAR_HUB_GO;
}
/* Which object plays which part: by its look and the nearest place. */
static unsigned som_hub_match(const uint8_t *ram){
    unsigned n=0,used=0;
    for(unsigned i=0;i<HUB_ROLES;i++){
        int best=0,near_=1<<20;
        for(unsigned s=3;s<16u;s++){
            const uint8_t *o=ram+0xE000u+0x200u*s;
            if(o[0]!=1u||o[0x3D]!=hub.kind[i]||(used>>s&1u))continue;
            const int d=spy_dist((int)som_word(o+2)-16*hub.x[i],(int)som_word(o+4)-16*hub.y[i]);
            if(d<near_){near_=d;best=(int)s;}
        }
        hub.slot[i]=(uint8_t)best;if(best){used|=1u<<best;n++;}
    }
    return n;
}
static const uint8_t *som_hub_actor(const uint8_t *ram,unsigned role){
    const uint8_t *o=role<HUB_ROLES&&hub.slot[role]?ram+0xE000u+0x200u*hub.slot[role]:NULL;
    return o&&o[0]==1u&&o[0x3D]==hub.kind[role]?o:NULL;
}
static int som_hub_beside(const uint8_t *ram){                                 /* who the hero stands before, or -1 */
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const unsigned f=h[0x10];
    const int fx=f==2u?1:f==0x82u?-1:0,fy=fx?0:f==1u?1:-1;int best=-1,near_=1<<20;
    for(unsigned i=0;i<HUB_ROLES;i++){
        const uint8_t *o=som_hub_actor(ram,i);
        if(!o)continue;
        const int dx=(int)som_word(o+2)-(int)som_word(h+2),dy=(int)som_word(o+4)-(int)som_word(h+4),along=dx*fx+dy*fy,across=abs(fx?dy:dx),d=abs(dx)+abs(dy);
        if(along>=-2&&along<=SOM_HUB_REACH&&across<=18&&d<near_){near_=d;best=(int)i;}
    }
    return best;
}
static int som_hub_note(uint8_t *ram,const char *who,const char *text){
    char line[100];snprintf(line,sizeof(line),"%s:%s",who,text);
    return mp_note_build(&hub.note,line,0u)&&mp_invite_run(ram,&hub.note,0);
}
/* The talk itself. 1: a box is open (or the menu follows). */
static int som_hub_speak(uint8_t *ram,unsigned role){
    static const char *const yesno[2]={"Yes","No"},*const cup[4]={"Cup","League","Standing","Leave"},*const ware[4]={"Jam","Walnut","Cup","Herb"},*const fight[2]={"Fight","Leave"};
    char text[100],n[24];const unsigned f=hub.rival[role==HUB_RIVAL2];int open=0;
    switch(role){
        case HUB_REGISTRAR:gar.menu=0;gar.until=0;gar.phase=GAR_MENU;return 1;
        case HUB_TRAINER:gar.menu=2;gar.until=0;gar.phase=GAR_MENU;return 1;
        case HUB_MASTER:
            if(hub.want==1u){hub.want=0;hub_event(&gar_book,text,sizeof(text));open=som_hub_note(ram,"Master",text);if(!open)hub.want=1;return open;}
            snprintf(text,sizeof(text),"%s",sga_event_open(&gar_book)?"Your next match is ready. Shall we?":"The brackets are open. What will it be?");
            open=som_exp_ask(ram,text,cup,4u);break;
        case HUB_CLERK:hub_record(&gar_book,gar.hero,hub.page,text,sizeof(text));
            if(!som_hub_note(ram,"Clerk",text))return 0;
            hub.page++;return 1;
        case HUB_MERCHANT:
            if(hub.want==2u){snprintf(text,sizeof(text),"%s for %s medal%s. Deal?",hub_goods[hub.ware].name,hub_word(hub_goods[hub.ware].price,n),hub_goods[hub.ware].price==1u?"":"s");
                open=som_exp_ask(ram,text,yesno,2u);break;}
            if(!hub_purse(&gar_book))return som_hub_note(ram,"Trader","No medals, no goods. Win some matches first!");
            snprintf(text,sizeof(text),"You hold %s medal%s. What will it be?",hub_word(hub_purse(&gar_book),n),hub_purse(&gar_book)==1u?"":"s");
            open=som_exp_ask(ram,text,ware,4u);break;
        case HUB_RIVAL:case HUB_RIVAL2:
            snprintf(text,sizeof(text),"%s:%s",hub_name(f),sga_greeting(&gar_book,f,gar.hero,gar_book.next+role));
            open=som_exp_ask(ram,text,fight,2u);break;
        default:return som_hub_note(ram,"Fan",hub_crowd(&gar_book,hub.crowd++));
    }
    if(open){gar.phase=GAR_HUB_ANSWER;hub.asked=gar.asked=frame_number;}
    return open;
}
static void som_hub_answer(uint8_t *ram){
    if(!som_exp_answered(ram))return;
    const int k=expedition.chosen;const unsigned role=(unsigned)hub.talk;
    gar.phase=GAR_HUB;hub.b_was=1;
    fprintf(stderr,"[som-ai] HUB %s: answer %d\n",hub_role_names[role%HUB_ROLES],k+1);
    if(role==HUB_MASTER&&(k==0||k==1)){
        const unsigned kind=k?SGA_EV_LEAGUE:SGA_EV_CUP;
        if(sga_event_open(&gar_book)&&gar_book.ev.kind!=kind){hub.want=1;return;}          /* one at a time: tell where the other stands */
        som_gar_draw(ram,k?SGA_LEAGUE:SGA_CUP,sga_all());som_arena_say("Your ground is being made ready");
    }else if(role==HUB_MASTER&&k==2)hub.want=1;
    else if(role==HUB_MERCHANT&&hub.want==2u){
        hub.want=0;hub.talk=-1;
        if(k)return;
        if(!hub_buy(&gar_book,hub.ware)){som_arena_say("Not enough medals");return;}
        som_gar_book_save();som_arena_say("Bought!|It waits for you at home");
        fprintf(stderr,"[som-ai] HUB bought %s: %u medals left, %u goods wait\n",hub_goods[hub.ware].name,hub_purse(&gar_book),hub_waiting(&gar_book));
    }else if(role==HUB_MERCHANT&&k>=0&&k<(int)SGA_GOODS){hub.ware=(unsigned)k;hub.want=2;}
    else if((role==HUB_RIVAL||role==HUB_RIVAL2)&&k==0){
        som_gar_draw(ram,SGA_DUEL,1u<<hub.rival[role==HUB_RIVAL2]);som_arena_say("A challenge!|The ground is being made ready");
    }else hub.talk=-1;
}
static void som_hub_frame(uint8_t *ram){
    const uint16_t way_out=(1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
    if(gar.phase==GAR_HUB&&(som_quit_frame(&hub.quit,ram,"Leave the arena castle and go home?")||
                            (!ram[0xD0]&&ram[0xE4]==1u&&(som_intro_physical_buttons()&way_out)==way_out))){
        fprintf(stderr,"[som-ai] HUB the party goes home\n");gar.phase=GAR_HOME;return;}
    if(hub.quit.stage==2u||!som_overlay_field()||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0xD0]||ram[0x7D]==1u||som_manual_disciplines)return;
    if(gar.phase==GAR_HUB_GO){
        if(mode_state.phase!=SOM_MODE_ACTIVE||som_clone_pending)return;
        if(!hub.ready){hub.ready=1;hub.deadline=frame_number+300ul;}
        const unsigned n=som_hub_match(ram);
        if(n<HUB_ROLES&&frame_number<hub.deadline)return;
        som_gar_refresh(ram);
        fprintf(stderr,"[som-ai] HUB the arena castle: %u of %u here, rivals %s and %s, %u medals\n",n,HUB_ROLES,hub_name(hub.rival[0]),hub_name(hub.rival[1]),hub_purse(&gar_book));
        if(!n){gar.hub=0;gar.phase=GAR_MENU;gar.origin=SNT_MAP;return;}                    /* nobody to talk to: the plain menu */
        som_overlay_say(&overlay,hub.visits>1u?"The arena castle":"The arena castle|Talk to people. START leaves",200u);
        gar.phase=GAR_HUB;
    }
    if(gar_book.owed&&!som_gar_pay(ram))return;
    const unsigned b=(som_intro_physical_buttons()|hub.sim)&(1u<<RETRO_DEVICE_ID_JOYPAD_B),pressed=b&&!hub.b_was;hub.b_was=b;
    if(hub.want&&hub.talk>=0){(void)som_hub_speak(ram,(unsigned)hub.talk);return;}
    if(frame_number%30ul==0ul)for(unsigned i=0;i<HUB_ROLES;i++)if(!som_hub_actor(ram,i)){(void)som_hub_match(ram);break;}      /* the game loads them as the party walks */
    if(!pressed)return;
    const int who=som_hub_beside(ram);
    if(who<0)return;
    hub.talk=who;hub.want=0;hub.talks++;
    fprintf(stderr,"[som-ai] HUB talk: %s\n",hub_role_names[who]);
    (void)som_hub_speak(ram,(unsigned)who);
}
/* What was bought is handed over at home: the visit gave the bag back as it
 * was, so nothing put in there would last. */
static void som_hub_goods(uint8_t *ram){
    if(frame_number%60ul||!gar_book_ready||!hub_waiting(&gar_book)||gar.phase||som_mode_busy(&mode_state)||!som_overlay_field()||ram[0xD0]||
       ram[0x7D]==1u||som_manual_disciplines||(som_word(ram+0xDC)&0x1FFu)>=SOMG_MAP)return;
    for(unsigned k=0;k<SGA_GOODS;k++){
        if(!gar_book.goods[k]||!som_item_room(ram,hub_goods[k].item)||!som_item_give(ram,hub_goods[k].item))continue;
        gar_book.goods[k]--;som_gar_book_save();
        char text[64];snprintf(text,sizeof(text),"From the arena|%s",hub_goods[k].name);som_overlay_say(&overlay,text,160u);
        fprintf(stderr,"[som-ai] HUB handed over: %s, %u more wait\n",hub_goods[k].name,hub_waiting(&gar_book));
        return;
    }
}
/* A name over everybody's head. */
static int som_hub_seen(const uint8_t *ram){
    return gar.phase==GAR_HUB&&ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&!ram[0xD0]&&(som_word(ram+0xDC)&0x1FFu)==SNT_MAP;
}
static void som_hub_view(const uint8_t *ram,int look,unsigned width,unsigned height,size_t pitch){
    int hx,hy;
    if(!som_hub_seen(ram)||!som_hero_screen(&hx,&hy))return;
    const uint8_t *boy=ram+0xE000u;const int ox=hx-(int)som_word(boy+2),oy=hy-(int)som_word(boy+4),near_=som_hub_beside(ram);
    som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"START: leave",4,14,60u,som_overlay_color(pixel_format,190,205,255));
    int left[HUB_ROLES],right[HUB_ROLES],top[HUB_ROLES];unsigned shown=0;          /* names never lie on each other */
    for(unsigned i=0;i<HUB_ROLES;i++){
        const uint8_t *o=som_hub_actor(ram,i);
        if(!o)continue;
        const char *name=i==HUB_RIVAL||i==HUB_RIVAL2?hub_name(hub.rival[i==HUB_RIVAL2]):hub_role_names[i];
        int x=ox+(int)som_word(o+2),y=oy+(int)som_word(o+4)-42;
        if(y<22&&y>-26)y=22;                                                    /* head above the picture: the name stays in it */
        if(!som_look_point(look,&x,&y))continue;
        const int half=2*(int)strlen(name),step=y<40?8:-8;
        for(unsigned k=0;k<shown;k++)if(x-half<right[k]+3&&x+half>left[k]-3&&abs(y-top[k])<8){y=top[k]+step;k=(unsigned)-1;if(y<14||y>200)break;}
        left[shown]=x-half;right[shown]=x+half;top[shown++]=y;
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,name,x-half,y,60u,(int)i==near_?som_overlay_color(pixel_format,255,255,255):som_overlay_color(pixel_format,255,223,143));
    }
}

/* ---- tests ---- */
/* The test player walks to somebody and talks with real buttons. */
static uint16_t som_hub_buttons(uint8_t *ram){
    if(hub.quit.stage==2u){                                                       /* asked for more than once a frame: by the clock */
        if(!hub.asked)hub.asked=frame_number;
        const unsigned long at=frame_number-hub.asked;
        return at>=200ul&&at<204ul?1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT:at>260ul&&at%60ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    }
    if(gar.phase==GAR_HUB_ANSWER||ram[0xD0])return frame_number%60ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    if(gar.played>=gar.plays){if(!hub.quit.stage){hub.quit.stage=1;hub.asked=0;}return 0;}
    const uint8_t *o=som_hub_actor(ram,hub.goal),*h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    static int sx,sy;static unsigned long since,step;                            /* people are in the way: round them */
    if(frame_number<since||(int)som_word(h+2)!=sx||(int)som_word(h+4)!=sy){sx=(int)som_word(h+2);sy=(int)som_word(h+4);since=frame_number;}
    static unsigned way;
    if(frame_number-since>50ul&&som_hub_beside(ram)!=(int)hub.goal){way=sga_mix(hub.visits,(uint32_t)frame_number,3u)>>5&3u;step=frame_number+24ul+way*8ul;since=frame_number;}
    if(frame_number<step){static const uint8_t to[4]={RETRO_DEVICE_ID_JOYPAD_LEFT,RETRO_DEVICE_ID_JOYPAD_RIGHT,RETRO_DEVICE_ID_JOYPAD_UP,RETRO_DEVICE_ID_JOYPAD_DOWN};return (uint16_t)(1u<<to[way]);}
    if(!o)return som_pilot_buttons(ram,16*hub.x[hub.goal%HUB_ROLES]+8,16*hub.y[hub.goal%HUB_ROLES]+8,0);
    const int dx=(int)som_word(o+2)-(int)som_word(h+2),dy=(int)som_word(o+4)-(int)som_word(h+4);
    if(som_hub_beside(ram)==(int)hub.goal)return frame_number%40ul<3ul?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u;
    if(abs(dx)<=24&&abs(dy)<=24){                                               /* turn to it */
        if(frame_number%8ul>1ul)return 0;
        return abs(dx)>abs(dy)?1u<<(dx>0?RETRO_DEVICE_ID_JOYPAD_RIGHT:RETRO_DEVICE_ID_JOYPAD_LEFT):1u<<(dy>0?RETRO_DEVICE_ID_JOYPAD_DOWN:RETRO_DEVICE_ID_JOYPAD_UP);
    }
    return som_pilot_buttons(ram,(int)som_word(o+2),(int)som_word(o+4),0);
}
static uint16_t som_hub_pilot(uint8_t *ram){hub.sim=som_hub_buttons(ram);return (uint16_t)hub.sim;}
/* lists_hub / lists_hub_at ROLE / lists_hub_medals N / lists_hub_goal ROLE */
static int som_hub_command(uint8_t *ram,const char *command){
    unsigned v;
    if(!strcmp(command,"lists_hub"))return som_hub_open(ram);
    if(sscanf(command,"lists_hub_medals %u",&v)==1){som_gar_book_load();gar_book.medals=gar_book.spent+v;return som_gar_book_save()||1;}
    if(sscanf(command,"lists_hub_goal %u",&v)==1&&v<HUB_ROLES){hub.goal=v;return 1;}
    if(sscanf(command,"lists_hub_at %u",&v)==1&&v<HUB_ROLES&&gar.phase==GAR_HUB){             /* the hero put below somebody, looking up */
        const uint8_t *o=som_hub_actor(ram,v);uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        const int x=o?(int)som_word(o+2):16*hub.x[v]+8,y=o?(int)som_word(o+4):16*hub.y[v]+8;
        som_put_word(h+2,(uint16_t)x);som_put_word(h+4,(uint16_t)(y+18));h[0x10]=0;return 1;
    }
    return 0;
}
