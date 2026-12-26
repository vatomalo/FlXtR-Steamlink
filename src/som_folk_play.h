/* The people of the world in the game (docs/SOM-FOLK.md). Included by
 * src/som_ai_proxy.c after the society; the thinking is in src/som_folk.h.
 *
 * Residents: the game keeps a map's people in a list at 7E:C800 (16 bytes
 * each, copied from the map's records) and makes an actor of every one whose
 * flag fits, in the slots that are free. We add entries behind the map's own
 * and raise the count ($BC); the game's spawner does the rest, so placing,
 * floor, talking and leaving are its own. Never more than the slots its own
 * people leave free, and never over them.
 *
 * Talks: a resident's talk event is the game's closing event, so without us
 * they say nothing; we put the first box there. One of the game's own
 * villagers says their own words first, always; talked to again right after,
 * they have time for a longer talk. Boxes are the game's: scripts for its
 * event machine, one box at a time, in the same window. */
static size_t som_scene_write(char *out,size_t cap,int with_map);
static void som_scene_read(const char *text);
#include "som_folk.h"
#include "som_world_base.h"
#define SOM_FOLK_PACK SOM_LOOK_DIR "/world.pack"
#define SOM_FOLK_LIST 0xC800u
#define SOM_FOLK_AGAIN 600ul              /* frames in which a second talk is a longer one */
static FkWorld folk;static int folk_tried,folk_on=-1;
enum {FOLK_IDLE,FOLK_NATIVE,FOLK_AFTER,FOLK_BOX,FOLK_LEAVING};
static struct {
    unsigned stage,who,map,slot;unsigned long until,ended,look;unsigned last;uint8_t d0_was,story[256],options;
    FkBox box;MpInvite script;uint16_t stop[FK_OPTIONS];unsigned pending,tries;unsigned long since;
    unsigned hail,hail_slot,hailed;unsigned long hail_until;char hail_text[96];
} folk_talk;

static int som_folk_load(void){
    if(folk_tried)return folk.p.folks!=0;
    folk_tried=1;static char text[FK_TEXT];
    const size_t n=som_look_file(SOM_FOLK_PACK,text,sizeof(text));
    if(n&&fk_parse(&folk.p,text)&&!folk.p.errors)fprintf(stderr,"[som-ai] FOLK from %s\n",SOM_FOLK_PACK);
    else{
        if(n)fprintf(stderr,"[som-ai] FOLK %s left out: %s\n",SOM_FOLK_PACK,folk.p.note);
        (void)fk_parse(&folk.p,som_world_base);
    }
    fk_reset(&folk.s);
    fprintf(stderr,"[som-ai] FOLK %u people, %u places, %u occupations, %u things to say%s%s\n",folk.p.folks,folk.p.places,folk.p.jobs,folk.p.nodes,folk.p.errors?", bad: ":"",folk.p.note);
    return folk.p.folks!=0;
}
/* FLXTR_SOM_FOLK_MOST: residents on one map at most (0: none, the talks stay). */
static unsigned som_folk_most(void){
    static int most=-1;if(most<0){const char *e=getenv("FLXTR_SOM_FOLK_MOST");most=e&&*e?atoi(e):(int)FK_LIVE;if(most<0)most=0;}
    return (unsigned)most;
}
static int som_folk_enabled(void){
    if(folk_on<0){const char *e=getenv("FLXTR_SOM_FOLK");folk_on=!e||strcmp(e,"0");}
    return folk_on&&som_folk_load();
}
static unsigned som_folk_records(unsigned map,const uint8_t **first){
    const uint8_t *p=som_rom_at(0xC87000u+2u*(map&0x1FFu),4u);if(!p)return 0;
    const unsigned a=p[0]|(unsigned)p[1]<<8,b=p[2]|(unsigned)p[3]<<8;if(b<a+8u||(b-a-8u)%8u)return 0;
    const unsigned n=(b-a-8u)/8u;if(!n||n>40u)return 0;
    *first=som_rom_at(0xC80000u+a+8u,8u*n);return *first?n:0u;
}
/* Who a record of the map is: a resident we brought, one of the game's own we know, or nobody. */
static unsigned som_folk_at(unsigned map,unsigned record,unsigned kind){
    if(!som_folk_enabled())return FK_NONE;
    if(folk.s.map==map&&record<64u&&folk.s.here[record]<folk.p.folks)return folk.s.here[record];
    return fk_native(&folk.p,map,record,kind);
}
/* The identity every system uses: society, looks, the town games. */
static uint32_t som_who(unsigned map,unsigned record,unsigned kind){
    if(native_town.stage&&map==SNT_MAP&&record<native_town.count&&native_town.kind[record]==kind&&native_town.who[record])return native_town.who[record];   /* the same people, at night, elsewhere */
    const unsigned f=som_folk_at(map,record,kind);return f!=FK_NONE?folk.p.folk[f].key:sc_id(map,record,kind);
}
/* The same people in the other games: Town of Shadows asks its own villagers, by these names. */
static uint32_t som_who_slot(const uint8_t *ram,unsigned slot){
    const uint8_t *o=ram+0xE000u+0x200u*(slot&15u);return som_who(som_word(ram+0xDCu)&0x1FFu,som_word(o+0x34u)>>4&63u,o[0x3Du]);
}
static int som_cast_load(void);
static const char *som_who_name(const uint8_t *ram,unsigned slot){(void)som_cast_load();return sc_name(som_who_slot(ram,slot));}
static int som_who_known(const uint8_t *ram,unsigned slot){
    const uint8_t *o=ram+0xE000u+0x200u*(slot&15u);return som_folk_at(som_word(ram+0xDCu)&0x1FFu,som_word(o+0x34u)>>4&63u,o[0x3Du])!=FK_NONE;
}
static int som_who_person(unsigned slot,const char **name,MpTraits *nature){
    const uint8_t *ram=som_live_wram();if(!ram)return 0;
    *name=som_who_name(ram,slot);sc_traits(som_who_slot(ram,slot),nature);return 1;
}
static void som_who_roster(SaTownRoster *r,const uint8_t *ram){
    mpw_person=som_who_person;
    for(unsigned i=0;i<r->count;i++)r->person[i].key=som_who_slot(ram,r->person[i].slot);
}
/* Who sits where in the night town: the people seen first, then the others of the map's own list. */
static void som_who_seats(unsigned map,const SaTownRoster *here,const SaTownRoster *before,const uint8_t *ram,const SntResident *res,unsigned count,uint32_t *who){
    memset(who,0,SNT_MAX*sizeof(*who));
    for(unsigned i=0;i<count;i++){
        uint32_t key=0;
        for(unsigned b=0;b<2u&&!key;b++){const SaTownRoster *r=b?before:here;
            for(unsigned k=0;r&&k<r->count&&!key;k++)if(r->person[k].kind==res[i].kind&&r->person[k].key){
                key=r->person[k].key;for(unsigned q=0;q<i;q++)if(who[q]==key){key=0;break;}}}
        const uint8_t *rec=NULL;const unsigned n=key?0u:som_folk_records(map,&rec);
        for(unsigned k=0;k<n&&!key;k++){const uint8_t *e=rec+8u*k;const unsigned v=ram[0xCF00u+e[0]]&15u;
            if(e[5]!=res[i].kind||v<(unsigned)(e[1]>>4)||v>(unsigned)(e[1]&15u))continue;
            key=som_who(map,k,e[5]);for(unsigned q=0;q<i;q++)if(who[q]==key){key=0;break;}}
        who[i]=key;
    }
}
/* What they wear by where they are: 1 work, 2 their own clothes, 3 asleep; 0: not ours. */
static unsigned som_folk_dress(uint32_t key){
    if(!som_folk_enabled())return 0;
    const unsigned i=fk_by_key(&folk.p,key);if(i==FK_NONE||folk.p.folk[i].native_n)return 0;
    if(native_town.stage)return 2;
    const FkFolk *f=&folk.p.folk[i];const unsigned h=fk_hour(world_clock),at=fk_whereabouts(&folk.p,f,h);
    if(at==f->work)return 1;
    return at==f->home&&(h>=22u||h<6u)?3u:2u;
}
/* ---- residents on the map ------------------------------------------------- */
static int som_folk_quiet(const uint8_t *ram){          /* the campaign's own places, nothing special on */
    return !(som_mode_busy(&mode_state)||town.active||native_town.stage||raid.active||som_clone_pending||som_gar_active()||(ram[0xEDu]&0x80u));
}
/* The game makes people within 12 x 10 tiles of the hero and lets them go
 * further off, except those marked to stay. Two of them need a slot at the
 * same time when one place of the hero reaches both. */
typedef struct {uint8_t x,y,stay;} FolkSpot;
static int som_folk_together(const FolkSpot *a,const FolkSpot *b){return b->stay||(abs((int)a->x-b->x)<=26&&abs((int)a->y-b->y)<=22);}
static int som_folk_room(const FolkSpot *spot,unsigned n,const FolkSpot *more){
    unsigned here=1;for(unsigned i=0;i<n;i++)here+=som_folk_together(more,&spot[i]);
    if(here>FK_LIVE)return 0;
    for(unsigned i=0;i<n;i++)if(!spot[i].stay&&som_folk_together(more,&spot[i])){      /* nor take the slot of anybody near by */
        unsigned with=2;for(unsigned k=0;k<n;k++)with+=k!=i&&som_folk_together(&spot[i],&spot[k]);
        if(with>FK_LIVE)return 0;
    }
    return 1;
}
static void som_folk_place(uint8_t *ram,unsigned map){
    const uint8_t *rec=NULL;const unsigned n=som_folk_records(map,&rec);
    if(!n||ram[0xBCu]!=n)return;                          /* not loaded yet, or not a list we know */
    FolkSpot spot[48];unsigned spots=0;
    for(unsigned i=0;i<n;i++){
        const uint8_t *e=ram+SOM_FOLK_LIST+16u*i;if(e[13]!=rec[8u*i+5u]||e[10]!=rec[8u*i+2u])return;
        const unsigned v=ram[0xCF00u+rec[8u*i]];if(v>=(unsigned)(rec[8u*i+1u]>>4)&&v<=(unsigned)(rec[8u*i+1u]&15u))spot[spots++]=(FolkSpot){rec[8u*i+2u]&127u,rec[8u*i+3u]&127u,rec[8u*i+2u]>>7};
    }
    folk_talk.pending=0;
    uint16_t who[FK_ONMAP];const unsigned k=fk_cast(&folk.p,ram+0xCF00u,map,world_clock,who,FK_ONMAP);unsigned r=n,most=som_folk_most();
    folk.s.map=(uint16_t)map;memset(folk.s.here,0xFF,sizeof(folk.s.here));
    for(unsigned i=0;i<k&&r<48u&&r<n+most;i++){
        const FkFolk *f=&folk.p.folk[who[i]];const FkPlace *q=&folk.p.place[fk_whereabouts(&folk.p,f,fk_hour(world_clock))];uint8_t *e=ram+SOM_FOLK_LIST+16u*r;
        const FolkSpot here={(uint8_t)q->x,(uint8_t)q->y,0};if(!som_folk_room(spot,spots,&here))continue;
        spot[spots++]=here;
        static const uint8_t face[4]={0x00,0x40,0x80,0xC0};
        memset(e,0,16u);e[7]=0xC0;e[9]=0x0F;e[10]=(uint8_t)q->x;e[11]=(uint8_t)(q->y|0x80u);
        e[12]=(uint8_t)(face[q->face&3u]|(rec[4]&8u));e[13]=f->kind;e[14]=(uint8_t)MP_CLOSE_EVENT;e[15]=(uint8_t)(0x40u|MP_CLOSE_EVENT>>8);e[0]=1;
        ram[0xBCu]=(uint8_t)(r+1u);folk.s.here[r]=who[i];
        fprintf(stderr,"[som-ai] FOLK %s is here, %s (record %u, %02u o'clock)\n",fk_s(&folk.p,f->id),fk_s(&folk.p,q->name),r,fk_hour(world_clock));
        r++;
    }
    folk_talk.look=frame_number+20ul;folk_talk.tries=0;
}
/* On the screen, and the game has not made an actor of them: have it look once more. */
static void som_folk_call(uint8_t *ram){
    if(!folk_talk.look||frame_number<folk_talk.look)return;
    {   /* it holds the hero for a moment: only when they stand still anyway */
        static uint32_t was;static unsigned long since;const uint8_t *o=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        const uint32_t at=(uint32_t)som_word(o+2)<<16|som_word(o+4);
        if(at!=was||since>frame_number){was=at;since=frame_number;}
        if(frame_number-since<30ul||!som_parley_window(ram))return;
    }
    unsigned missing=0,live=0;const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const int hx=som_word(h+2)/16,hy=som_word(h+4)/16;
    for(unsigned s=3;s<12u;s++)live+=ram[0xE000u+0x200u*s]!=0;
    for(unsigned r=0;r<48u;r++){const uint8_t *e=ram+SOM_FOLK_LIST+16u*r;missing+=folk.s.here[r]<folk.p.folks&&!(e[0]&0x80u)&&abs((int)(e[10]&127u)-hx)<=8&&abs((int)(e[11]&127u)-hy)<=7;}
    folk_talk.look=0;
    if(!missing||live>=FK_LIVE||folk_talk.tries++>=2u)return;
    static const uint8_t refresh[2]={0x09,0x00};
    if(som_arena_script(ram,refresh,2u)){fprintf(stderr,"[som-ai] FOLK %u still to come: the game looks again\n",missing);folk_talk.d0_was=1;}
    folk_talk.look=frame_number+60ul;
}
static void som_folk_map(uint8_t *ram){
    const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    if(map!=folk.s.map){
        if(folk.s.map!=FK_NONE||!folk_talk.pending){memset(folk.s.here,0xFF,sizeof(folk.s.here));folk_talk.hailed=0;}
        folk.s.map=(uint16_t)map;folk_talk.pending=1;folk_talk.look=0;
    }else if(!folk_talk.pending)for(unsigned r=0;r<48u;r++)                 /* the same map, loaded anew */
        if(folk.s.here[r]<folk.p.folks&&ram[SOM_FOLK_LIST+16u*r+13u]!=folk.p.folk[folk.s.here[r]].kind){folk_talk.pending=1;break;}
    if(folk_talk.pending&&som_folk_quiet(ram))som_folk_place(ram,map);
    else if(folk_talk.look)som_folk_call(ram);
}
/* ---- talks ------------------------------------------------------------------ */
static int som_folk_present(const FkFolk *f){
    const uint8_t *ram=som_live_wram(),*rec=NULL;
    for(unsigned k=0;ram&&k<f->native_n;k++){
        const unsigned n=som_folk_records(f->native[k].map,&rec),i=f->native[k].record;if(i>=n)continue;
        const unsigned v=ram[0xCF00u+rec[8u*i]];if(v>=(unsigned)(rec[8u*i+1u]>>4)&&v<=(unsigned)(rec[8u*i+1u]&15u))return 1;
    }
    return 0;
}
static void som_folk_now(FkNow *now,const uint8_t *ram){
    memset(now,0,sizeof(*now));now->present=som_folk_present;now->clock=world_clock;now->gold=ram[0xCC6Au]|(uint32_t)ram[0xCC6Bu]<<8|(uint32_t)ram[0xCC6Cu]<<16;
    now->hero=(uint8_t)(som_pad1_member_in(ram)%3u);now->flags=ram+0xCF00u;
    if(folk_talk.who<folk.p.folks){
        const uint32_t key=folk.p.folk[folk_talk.who].key;const ScPerson *p=sc_find(&society,key);if(p)now->party=p->party;
        for(unsigned i=0,e=(unsigned)society.serial;i<SC_EVENTS;i++){const unsigned k=(e+SC_EVENTS-i)%SC_EVENTS;
            if(society.event[k].kind&&sc_knows(&society,key,k,world_clock)&&sc_headline(&society.event[k],now->news,sizeof(now->news)))break;}
    }
}
static int som_folk_text(uint8_t *b,unsigned *n,const char *s){
    for(;*s;s++){
        if(*s==1){const uint8_t name[2]={0x57,0x00};if(!som_arena_bytes(b,n,MP_INVITE_CAP,name,2u))return 0;}     /* the hero's name, by the game */
        else{const char one[2]={*s,0};if(!som_arena_text(b,n,MP_INVITE_CAP,one))return 0;}
    }
    return 1;
}
/* One box as a script. `first` 1 opens the window, 2 opens it again (an
 * answer closes it, as in the game's own talks), 0 turns the page; every end waits in a marker
 * for the next box and falls through to the closing event without one. */
static int som_folk_script(const FkBox *box,int first){
    uint8_t *b=folk_talk.script.bytes;unsigned n=0;int ok=1;
#define FOLK_PUT(...) do{const uint8_t x[]={__VA_ARGS__};ok&=som_arena_bytes(b,&n,MP_INVITE_CAP,x,sizeof(x));}while(0)
    if(first==1)FOLK_PUT(0x06,0x50);else if(first)FOLK_PUT(0x50);else FOLK_PUT(0x52);
    ok&=som_folk_text(b,&n,box->text);
    folk_talk.options=box->options;
    if(box->kind==FK_B_MENU){
        unsigned col=1;FOLK_PUT(0x7F,0x58);
        for(unsigned i=0;i<box->options;i++){FOLK_PUT(0x5A,(uint8_t)col);ok&=som_folk_text(b,&n,box->option[i]);col+=(unsigned)strlen(box->option[i])+2u;}
        FOLK_PUT(0x5B,MP_GOTO_CLOSE);
        for(unsigned i=0;i<box->options;i++){FOLK_PUT(0x28,0x02);folk_talk.stop[i]=(uint16_t)(MP_INVITE_SCRIPT+n);}
    }else{FOLK_PUT(0x28,0x00,0x28,0x02);folk_talk.stop[0]=(uint16_t)(MP_INVITE_SCRIPT+n);}
    FOLK_PUT(MP_GOTO_CLOSE);
#undef FOLK_PUT
    folk_talk.script.len=n;return ok;
}
static void som_folk_wishes(uint8_t *ram){
    FkWish *w=&folk.wish;
    if(w->gold){
        const int64_t had=(int64_t)(ram[0xCC6Au]|(uint32_t)ram[0xCC6Bu]<<8|(uint32_t)ram[0xCC6Cu]<<16);int64_t v=had+w->gold;if(v<0)v=0;if(v>9999999)v=9999999;
        ram[0xCC6Au]=(uint8_t)v;ram[0xCC6Bu]=(uint8_t)(v>>8);ram[0xCC6Cu]=(uint8_t)(v>>16);
        fprintf(stderr,"[som-ai] FOLK gold %+ld: %ld\n",(long)w->gold,(long)v);
    }
    if(w->heal)for(unsigned h=0;h<3u;h++){uint8_t *o=ram+0xE000u+0x200u*h;if(o[0]!=1u||!som_word(o+0x182u))continue;
        if(w->heal&1u)som_put_word(o+0x182u,som_word(o+0x184u));
        if(w->heal&2u)o[0x186u]=o[0x187u];
        som_combat_rebase(o);}
    unsigned hours=w->hours;if(w->wake)hours=(24u+7u-fk_hour(world_clock))%24u;
    if(hours){world_clock+=hours*FK_HOUR;som_generals_save();fprintf(stderr,"[som-ai] FOLK %u hour(s) pass: day %u, %u o'clock\n",hours,fk_day(world_clock),fk_hour(world_clock));}
    memset(w,0,sizeof(*w));
}
/* The next box, into a window that is open (first 0) or not yet; 0: the talk is over. */
static int som_folk_next(uint8_t *ram,int first,uint32_t expect){
    FkNow now;som_folk_now(&now,ram);
    fk_box(&folk,&now,&folk_talk.box);som_folk_wishes(ram);
    if(folk_talk.box.kind==FK_B_END)return 0;
    if(!som_folk_script(&folk_talk.box,first)){fprintf(stderr,"[som-ai] FOLK box too long: %s\n",folk_talk.box.text);return 0;}
    if(first==1){if(!mp_invite_run(ram,&folk_talk.script,expect))return 0;}
    else{
        memcpy(ram+MP_INVITE_SCRIPT,folk_talk.script.bytes,folk_talk.script.len);
        ram[0xD1u]=(uint8_t)MP_INVITE_SCRIPT;ram[0xD2u]=(uint8_t)(MP_INVITE_SCRIPT>>8);ram[0xD3u]=0x7E;ram[0xD0u]=1;
    }
    {char line[FK_PAGE+8];unsigned k=0;for(const char *c=folk_talk.box.text;*c;c++)line[k++]=(char)(*c=='|'?' ':*c==1?'@':*c);line[k]=0;
     fprintf(stderr,"[som-ai] FOLK %s: %s",fk_s(&folk.p,folk.p.folk[folk_talk.who].id),line);
     for(unsigned i=0;i<folk_talk.box.options;i++)fprintf(stderr," [%s]",folk_talk.box.option[i]);
     fprintf(stderr,"\n");}
    folk_talk.stage=FOLK_BOX;return 1;
}
static int som_folk_start(uint8_t *ram,unsigned who,uint32_t expect){
    FkNow now;folk_talk.who=who;som_folk_now(&now,ram);folk_talk.map=som_word(ram+0xDCu)&0x1FFu;
    return fk_open(&folk,who,&now)&&som_folk_next(ram,1,expect);
}
static void som_folk_over(void){folk_talk.stage=FOLK_IDLE;folk_talk.last=folk_talk.who;folk_talk.ended=0;memset(&folk.t,0,sizeof(folk.t));}
/* Waits the marker of answer k: which one the player gave, -1 none yet. */
static int som_folk_answer(const uint8_t *ram){
    if(!mp_marker_wait(ram))return -1;
    const unsigned at=ram[0xD1u]|(unsigned)ram[0xD2u]<<8,n=folk_talk.options?folk_talk.options:1u;
    for(unsigned i=0;i<n;i++)if(at==folk_talk.stop[i])return (int)i;
    return -1;
}
/* Did the game's own talk move the story? Its conditions compare 0..15 only;
 * flags with bigger values are counters and dice that change by themselves. */
static int som_folk_story_moved(const uint8_t *ram){
    for(unsigned i=0;i<256u;i++){const unsigned was=folk_talk.story[i],is=ram[0xCF00u+i];if(was!=is&&was<16u&&is<16u)return 1;}
    return 0;
}
static void som_folk_talks(uint8_t *ram){
    const uint8_t d0=ram[0xD0u];const int began=d0&&!folk_talk.d0_was;folk_talk.d0_was=d0;
    const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    if(folk_talk.stage&&map!=folk_talk.map){som_folk_over();return;}
    switch(folk_talk.stage){
    case FOLK_IDLE:{
        if(!began||!som_folk_quiet(ram)||soc_ask.stage>SOC_Q_TALK||mp_offer.live)return;
        const unsigned npc=som_word(ram+0x3Au);if(npc<0x600u||npc>=0x1800u||(npc&0x1FFu))return;
        const uint8_t *o=ram+0xE000u+npc;size_t size=0;const uint8_t *rom=som_art_rom(&size);
        if(o[0]!=1u||!mp_close_known(rom,size))return;
        const unsigned rec=som_word(o+0x34u)>>4&63u,who=som_folk_at(map,rec,o[0x3Du]);if(who==FK_NONE)return;
        folk_talk.map=map;folk_talk.slot=npc>>9;folk_talk.hail_until=0;
        if(!folk.p.folk[who].native_n){
            soc_ask.stage=SOC_Q_IDLE;
            if(!som_folk_start(ram,who,mp_event_pointer(rom,size,MP_CLOSE_EVENT))){      /* the machine was past it: right after */
                folk_talk.who=who;folk_talk.stage=FOLK_AFTER;folk_talk.until=frame_number+90ul;}
            return;
        }
        const FkErrand *e=&folk.s.errand;
        const int asked=(e->stage==1u&&e->target==who)||(e->stage==2u&&e->boss==who)||(folk_talk.last==who&&folk_talk.ended&&frame_number<folk_talk.ended+SOM_FOLK_AGAIN);
        folk_talk.who=who;folk_talk.stage=FOLK_NATIVE;folk_talk.options=(uint8_t)asked;memcpy(folk_talk.story,ram+0xCF00u,sizeof(folk_talk.story));
        return;
    }
    case FOLK_NATIVE:                                   /* their own words, untouched */
        if(mp_offer.live||mp_offer.pending){folk_talk.stage=FOLK_IDLE;return;}     /* they ask about a game: one question is enough */
        if(d0)return;
        folk_talk.last=folk_talk.who;folk_talk.ended=frame_number;
        if(!folk_talk.options||som_folk_story_moved(ram)){folk_talk.stage=FOLK_IDLE;return;}     /* the story moved: it comes first */
        folk_talk.stage=FOLK_AFTER;folk_talk.until=frame_number+90ul;return;
    case FOLK_AFTER:
        if(frame_number>folk_talk.until||d0||soc_ask.stage>SOC_Q_AFTER){folk_talk.stage=FOLK_IDLE;return;}
        if(!som_parley_window(ram))return;
        soc_ask.stage=SOC_Q_IDLE;
        if(!som_folk_start(ram,folk_talk.who,0))som_folk_over();
        folk_talk.d0_was=1;return;
    case FOLK_BOX:{
        const int k=som_folk_answer(ram);
        if(k>=0){
            if(folk_talk.box.kind==FK_B_MENU){FkNow now;som_folk_now(&now,ram);fprintf(stderr,"[som-ai] FOLK the hero: %s\n",folk_talk.box.option[k]);fk_choose(&folk,&now,k);som_folk_wishes(ram);}
            if(!som_folk_next(ram,folk_talk.box.kind==FK_B_MENU?2:0,0))folk_talk.stage=FOLK_LEAVING;
            return;
        }
        if(!d0){som_folk_wishes(ram);som_folk_over();}             /* cancelled */
        return;}
    default:
        if(!d0)som_folk_over();
        return;
    }
}
/* Somebody with work to give, or a lot to say, calls out once when the hero comes near. */
static void som_folk_hails(const uint8_t *ram){
    if(frame_number%16ul||folk_talk.stage||folk_talk.hail_until||!som_folk_quiet(ram)||!som_parley_window(ram)||som_speech_showing())return;
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    for(unsigned s=3;s<12u;s++){
        const uint8_t *o=ram+0xE000u+0x200u*s;if(o[0]!=1u||(folk_talk.hailed>>s&1u))continue;
        const int dx=(int)som_word(o+2)-(int)som_word(h+2),dy=(int)som_word(o+4)-(int)som_word(h+4);if(dx*dx+dy*dy>56*56)continue;
        const unsigned who=som_folk_at(map,som_word(o+0x34u)>>4&63u,o[0x3Du]);if(who==FK_NONE)continue;
        folk_talk.hailed|=1u<<s;FkNow now;folk_talk.who=who;som_folk_now(&now,ram);
        const unsigned n=fk_pick(&folk,who,&now,FK_T_HAIL,0);if(n==FK_NONE)continue;
        fk_fill(&folk,who,&now,fk_s(&folk.p,folk.p.page[folk.p.node[n].page]),folk_talk.hail_text,sizeof(folk_talk.hail_text));
        folk_talk.hail_slot=s;folk_talk.hail_until=frame_number+150ul;
        fprintf(stderr,"[som-ai] FOLK %s calls: %s\n",fk_s(&folk.p,folk.p.folk[who].id),folk_talk.hail_text);return;
    }
}
/* ---- goods: the towns' stocks follow the world clock and what goes on in their country (som_goods.h) ---- */
static void som_goods_country(void){
    SgState *s=&folk.s.goods;const SgRules *r=&folk.p.goods;s->fame=0;memset(s->safe,0,sizeof(s->safe));memset(s->raid,0,sizeof(s->raid));
    for(unsigned i=0;i<general_count;i++){const SomGeneral *g=&generals[i];                /* a camp without its general */
        const unsigned t=g->id&&g->status==SOM_GEN_DEAD&&g->home_map<SG_MAPS?r->country[g->home_map]:0u;if(t&&s->safe[t-1u]<9u)s->safe[t-1u]++;}
    for(unsigned i=0;i<SC_EVENTS;i++){const ScEvent *e=&society.event[i];if(!e->kind||e->map>=SG_MAPS||world_clock-e->at>=3u*24u*FK_HOUR)continue;
        const unsigned t=sg_town_of(r,e->map)+1u;if(!r->country[e->map]&&e->kind!=SC_THEFT&&e->kind!=SC_FEAT)continue;
        if(e->kind==SC_FEAT&&s->fame<SG_FAME)s->fame++;
        if(e->kind==SC_THEFT||e->kind==SC_TRUCE||e->kind==SC_COWED||e->kind==SC_MERCY||e->kind==SC_ALLY||e->kind==SC_STORES){if(s->safe[t-1u]<9u)s->safe[t-1u]++;}
        else if(e->kind==SC_LOST||e->kind==SC_BROKEN||e->kind==SC_HEIR||e->kind==SC_SMASHED){if(s->raid[t-1u]<9u)s->raid[t-1u]++;}}
}
static void som_goods_frame(void){
    if(frame_number%60ul||!folk.p.goods.goods||folk_talk.stage)return;                    /* a price asked stays the price paid */
    som_goods_country();                                          /* also right after a load: raids, roads and fame are not in the save, their causes are */
    const uint32_t tick=world_clock/(FK_HOUR*24u/SG_TICKS_DAY);if(folk.s.goods.tick==tick+1u)return;
    const unsigned n=sg_run(&folk.p.goods,&folk.s.goods,tick);
    unsigned low=0,high=0,safe=0,raid=0;for(unsigned t=0;t<folk.p.towns;t++){low+=sg_short(&folk.p.goods,&folk.s.goods,t)!=SG_NONE;high+=sg_plenty(&folk.p.goods,&folk.s.goods,t)!=SG_NONE;safe+=folk.s.goods.safe[t]!=0;raid+=folk.s.goods.raid[t]!=0;}
    fprintf(stderr,"[som-ai] GOODS day %u, %u o'clock (%u step%s): %u towns short of something, %u with plenty; %u with safer roads, %u raided\n",fk_day(world_clock),fk_hour(world_clock),n,n==1u?"":"s",low,high,safe,raid);
}
/* A mode was settled (once each: its own record sees to that). A town game won in a town: its people think better of the hero. */
static void som_folk_heard(unsigned kind,unsigned map){
    if(!som_folk_enabled()||!folk.p.goods.goods)return;
    if(kind==SC_FEAT||kind==SC_THEFT)som_goods_country();                       /* prices and roads at once, not at the next quarter day */
    if(kind!=SC_GAME)return;
    const unsigned town=sg_town_of(&folk.p.goods,map);unsigned n=0;
    for(unsigned i=0;i<folk.p.folks;i++)if(folk.p.folk[i].town==town&&folk.s.mem[i].rel<3){fk_like(&folk,i,1);n++;}
    fprintf(stderr,"[som-ai] FOLK %s: %u people trust the hero more after the game\n",fk_s(&folk.p,folk.p.town[town].id),n);
}
/* An expedition came home whole: the town it left from has something of that land. */
static void som_goods_brought(const char *land,unsigned places,unsigned map){
    if(!som_folk_enabled()||!folk.p.goods.goods)return;
    unsigned by=0;const unsigned town=sg_town_of(&folk.p.goods,map),g=sg_bring(&folk.p.goods,&folk.s.goods,town,fk_hash(land),places,&by);
    if(g==SG_NONE)return;
    fprintf(stderr,"[som-ai] GOODS expedition: %u %s from the %s to %s, now %u\n",by,fk_good(&folk,g),land,fk_s(&folk.p,folk.p.town[town].id),folk.s.goods.stock[town][g]);
    if(by){char text[80];snprintf(text,sizeof(text),"You bring home %s|for %s",fk_good(&folk,g),fk_s(&folk.p,folk.p.town[town].name));som_overlay_say(&overlay,text,240u);}
}
static void som_folk_frame(void){
    uint8_t *ram=game_loaded&&on_turbo&&som_folk_enabled()?som_live_wram():NULL;
    if(!ram)return;
    if(folk_talk.hail_until&&frame_number>folk_talk.hail_until)folk_talk.hail_until=0;
    if(!folk_talk.stage)som_folk_map(ram);
    som_goods_frame();
    som_folk_talks(ram);
    som_folk_hails(ram);
    if(frame_number%15ul==0ul&&folk.s.errand.stage==1u&&folk.s.errand.kind==FK_Q_PATROL&&som_overlay_field()){
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        const unsigned left=fk_patrol(&folk,som_word(ram+0xDCu)&0x1FFu,(int)som_word(h+2),(int)som_word(h+4));
        if(left){char text[80];
            if(left>1u){char count[24];fk_number(left-1u,count,sizeof(count));snprintf(text,sizeof(text),"%s %s",fk_ui(&folk.p,"errand.post","Post seen. Still to go:"),count);}
            else snprintf(text,sizeof(text),"%s",fk_ui(&folk.p,"errand.done","The round is done."));
            som_overlay_set(&overlay,text,180u);fprintf(stderr,"[som-ai] FOLK round: %s\n",text);}
    }
}
static void som_folk_view(const uint8_t *ram,int look,unsigned width,unsigned height,size_t pitch){
    int x,y;if(!ram||!folk_talk.hail_until||folk_talk.stage||!som_talker_at(ram,folk_talk.hail_slot,&x,&y)||!som_look_point(look,&x,&y)||x<0||x>256||y<0||y>200)return;
    (void)som_bubble(width,height,pitch,folk_talk.hail_text,x,y,24u,som_overlay_color(pixel_format,36,30,58),som_overlay_color(pixel_format,255,255,255));
}
/* ---- with the save ---------------------------------------------------------- */
static void som_folk_saved(const char *dir,uint64_t owner){
    static char text[FK_SAVE];char path[300];if(!som_folk_enabled())return;
    snprintf(path,sizeof(path),"%s/%016llx.folk",dir,(unsigned long long)owner);
    size_t n=fk_write(&folk,text,sizeof(text));if(n)n+=som_scene_write(text+n,sizeof(text)-n,0);
    if(!n||!som_data_put(path,text,n))fprintf(stderr,"[som-ai] FOLK write failed: %s\n",path);
}
static void som_folk_loaded(const char *dir,uint64_t owner){
    static char text[FK_SAVE];char path[300];if(!som_folk_enabled())return;
    snprintf(path,sizeof(path),"%s/%016llx.folk",dir,(unsigned long long)owner);
    const size_t n=owner?som_look_file(path,text,sizeof(text)):0u;
    (void)fk_read(&folk,n?text:NULL);som_scene_read(n?text:NULL);memset(&folk_talk,0,sizeof(folk_talk));
    folk.s.map=FK_NONE;memset(folk.s.here,0xFF,sizeof(folk.s.here));       /* the game loads its map anew */
}
static size_t som_folk_state(char *out,size_t cap){const size_t n=som_folk_enabled()?fk_write(&folk,out,cap):0u;return n?n+som_scene_write(out+n,cap-n,1):0u;}
/* A save state brings its actors with it, and so who they are. */
static void som_folk_restore(const char *text){
    if(!som_folk_enabled())return;
    (void)fk_read(&folk,text);som_scene_read(text);memset(&folk_talk,0,sizeof(folk_talk));folk_talk.d0_was=1;
}
/* ---- tests: "folk_show", "folk_hour <h>", "folk_like <id> <n>", "folk_goods", "folk_stock <town> <good> <n>", "folk_talk <id>" -------------- */
static int som_folk_command(const char *c){
    char id[40];int v;unsigned h;
    if(strncmp(c,"folk_",5))return -1;
    uint8_t *ram=som_live_wram();if(!test_enabled||!ram||!som_folk_enabled())return 0;
    if(!strcmp(c,"folk_show")){
        const unsigned map=som_word(ram+0xDCu)&0x1FFu;unsigned live=0,ours=0;
        for(unsigned s=3;s<12u;s++){const uint8_t *o=ram+0xE000u+0x200u*s;if(o[0]!=1u)continue;
            live++;const unsigned rec=som_word(o+0x34u)>>4&63u,who=som_folk_at(map,rec,o[0x3Du]);if(who==FK_NONE)continue;
            ours++;const FkFolk *f=&folk.p.folk[who];
            fprintf(stderr,"[som-ai] FOLK slot %u %s %s, %s%s at %u,%u: met %u, relationship %d\n",s,fk_s(&folk.p,f->id),fk_s(&folk.p,f->name),fk_s(&folk.p,folk.p.job[f->job].name),
                f->native_n?"":" (resident)",som_word(o+2)/16u,som_word(o+4)/16u,folk.s.mem[who].met,folk.s.mem[who].rel);}
        for(unsigned i=0;i<FK_WORKS;i++)if(folk.s.work[i].job&&folk.s.work[i].on)for(unsigned j=0;j<folk.p.jobs;j++)if(fk_hash(fk_s(&folk.p,folk.p.job[j].id))==folk.s.work[i].job)
            fprintf(stderr,"[som-ai] FOLK job %s: rank %u, %u shift(s), standing %u%s\n",fk_s(&folk.p,folk.p.job[j].id),folk.s.work[i].rank,folk.s.work[i].shifts,folk.s.work[i].rep,folk.s.work[i].steady?", for good":"");
        fprintf(stderr,"[som-ai] FOLK map %u, day %u, %u o'clock: %u actors, %u known by name, errand %u, gold %u\n",map,fk_day(world_clock),fk_hour(world_clock),live,ours,folk.s.errand.stage,
            (unsigned)(ram[0xCC6Au]|ram[0xCC6Bu]<<8|ram[0xCC6Cu]<<16));
        return 1;
    }
    if(sscanf(c,"folk_talk %39s",id)==1){                     /* as if they had just been spoken to, wherever they are */
        const unsigned who=fk_folk(&folk.p,id);if(who==FK_NONE||folk_talk.stage)return 0;
        folk_talk.who=who;folk_talk.map=som_word(ram+0xDCu)&0x1FFu;folk_talk.stage=FOLK_AFTER;folk_talk.until=frame_number+240ul;return 1;}
    if(!strcmp(c,"folk_goods")){
        const SgRules *r=&folk.p.goods;const SgState *s=&folk.s.goods;
        for(unsigned t=0;t<r->towns;t++){char line[200];size_t n=0;for(unsigned g=0;g<r->goods;g++)n+=(size_t)snprintf(line+n,sizeof(line)-n," %s %u",fk_s(&folk.p,r->good[g].name),s->stock[t][g]);
            fprintf(stderr,"[som-ai] GOODS %s:%s, safe %u, raid %u\n",fk_s(&folk.p,folk.p.town[t].id),line,s->safe[t],s->raid[t]);}
        fprintf(stderr,"[som-ai] GOODS fame %u, a service of 15 -> %u\n",s->fame,sg_known(s,15u));
        if(s->load)fprintf(stderr,"[som-ai] GOODS the hero carries %s from %s, paid %u\n",fk_s(&folk.p,r->good[s->load-1u].load),fk_s(&folk.p,folk.p.town[s->from].id),s->paid);
        return 1;
    }
    if(sscanf(c,"folk_stock %39s %u %d",id,&h,&v)==3){const unsigned t=fk_town(&folk.p,id);if(t==FK_NONE||h>=folk.p.goods.goods)return 0;folk.s.goods.stock[t][h]=(uint8_t)sg_clip(v);return 1;}
    if(sscanf(c,"folk_hour %u",&h)==1&&h<24u){world_clock+=((h+24u-fk_hour(world_clock))%24u)*FK_HOUR;return 1;}
    if(sscanf(c,"folk_like %39s %d",id,&v)==2){const unsigned who=fk_folk(&folk.p,id);if(who==FK_NONE)return 0;folk.s.mem[who].rel=(int8_t)v;return 1;}
    return 0;
}
