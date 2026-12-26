/* The little scenes on the road in the game (docs/SOM-FOLK.md, "On the
 * road"). Included by src/som_ai_proxy.c after the residents; which scene and
 * where is decided in src/som_scene.h.
 *
 * The people are entries behind the map's own list, as the residents are, and
 * the game's spawner does the rest. They are put where the hero cannot see it
 * yet. Their things are world objects with keys of our own and leave with
 * them, except what the party carried off. Nothing here holds the hero, calls
 * after them or asks anything: the lines pass by in bubbles once, and whoever
 * talks to somebody gets one box. */
#include "som_scene.h"
#define SN_SLOTS 3u                 /* the actors a field map has at a time (C0DD8B) */
#define SOM_SCENE_KEY 0x7C5E0100u
typedef struct {uint32_t hash;unsigned scene,block,nth,given,line,said,warned,near_by,waited;uint8_t rec[SN_PEOPLE];int x,y;unsigned long next;} SomSceneHere;
static struct {
    unsigned map,n,count;SomSceneHere here[SN_HERE];uint64_t held;
    unsigned speaker;const char *say;unsigned long until;          /* the bubble: actor slot */
    unsigned long since;uint8_t d0_was;const char *box;MpInvite note;MpMenuScript menu;SomSceneHere *asks;int chosen;unsigned long box_until;
} scene_live={.map=SN_NONE};
/* Seen a moment ago: gone out and in again, the same people are still at it. */
static struct {unsigned map,block,nth,scene,given;} scene_kept[8];static unsigned scene_kept_at;
/* How far their talk was heard, for ten minutes of play and also over a loaded
 * save: whoever comes back finds them, but not the same words from the start. */
#define SOM_SCENE_FRESH 36000ul
static struct {uint32_t hash;unsigned map,line;unsigned long at;} scene_heard[16];static unsigned scene_heard_at;
static void som_scene_hear(unsigned map,uint32_t hash,unsigned line){
    unsigned i=0;while(i<16u&&!(scene_heard[i].hash==hash&&scene_heard[i].map==map))i++;
    if(i==16u)i=scene_heard_at++%16u;
    scene_heard[i].hash=hash;scene_heard[i].map=map;scene_heard[i].line=line;scene_heard[i].at=frame_number;
}
static unsigned som_scene_heard(unsigned map,uint32_t hash){
    for(unsigned i=0;i<16u;i++)if(scene_heard[i].hash==hash&&scene_heard[i].map==map&&frame_number-scene_heard[i].at<SOM_SCENE_FRESH)return scene_heard[i].line;
    return 0;
}
static SnMemory scene_memory;static int scene_on=-1;static unsigned scene_force=SN_NONE;
static unsigned long scene_walk_until;static uint16_t scene_pad;static SnTile scene_to;        /* tests only: walked by the pad */
static int som_scene_piloted(void){return frame_number<scene_walk_until;}
static uint16_t som_scene_pilot(void){return scene_pad;}
static int som_scene_enabled(void){
    if(scene_on<0){const char *e=getenv("FLXTR_SOM_SCENES");scene_on=!e||strcmp(e,"0");}
    return scene_on;
}
static int som_scene_place_ok(unsigned map){          /* the campaign's own open country */
    return !(som_mode_busy(&mode_state)||town.active||native_town.stage||raid.active||som_clone_pending||som_gar_active()||
             som_mapgen_slot(map)>=0||map==SNT_MAP);
}
static void som_scene_things(unsigned map,unsigned layer){
    if(!world_loaded)return;
    /* what an earlier scene left on this map: the save kept it, the scene is over */
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&world.obj[i];
        if(o->id&&o->map==map&&o->origin-SOM_SCENE_KEY<16u&&som_obj_on_ground(o))som_world_remove(&world,o->id);
    }
    for(unsigned i=0;i<16u;i++)som_world_forget_key(&world,SOM_SCENE_KEY+i);
    if(scene_live.map!=map)return;
    for(unsigned h=0;h<scene_live.n;h++){
        const SnScene *s=&sn_scenes[scene_live.here[h].scene];
        for(unsigned i=0;i<s->things;i++){
            const uint32_t key=SOM_SCENE_KEY+4u*h+i;
            SomWorldObject *o=som_world_spawn_keyed(&world,s->thing[i].kind,map,layer,16*scene_live.here[h].x+8+s->thing[i].dx,16*scene_live.here[h].y+12+s->thing[i].dy,SOM_OBJ_NONE,key);
            if(!o)continue;
            o->origin=key;
            if(som_obj_def(o->kind)->light)o->flags|=SOM_OBJF_LIT;
        }
    }
}
/* Called once per arrival, when the map's tiles have been read. */
static void som_scene_entered(unsigned map,const SomSemMap *m,const SomSemIndex *ix){
    uint8_t *ram=som_live_wram();if(!ram||!som_scene_enabled())return;
    const unsigned layer=m->walk_layer>=2u?1u:0u;
    if(scene_live.map==map&&scene_live.n)return;                          /* a save state brought them along */
    memset(&scene_live,0,sizeof(scene_live));scene_live.map=map;scene_live.d0_was=1;
    const unsigned land=som_scene_place_ok(map)?sn_land(map,m->tileset):0u,hour=fk_hour(world_clock);
    const uint32_t block=world_clock/(SN_BLOCK*FK_HOUR);
    const uint8_t *rec=NULL;const unsigned n=som_folk_records(map,&rec);unsigned r=ram[0xBCu];
    scene_live.count=n;if(land&&n&&r>=n&&r<44u&&som_rom&&som_eco_combat_map(som_rom,som_rom_size,map)){
        SnRecord at[48];unsigned ats=0,room=SN_SLOTS;
        for(unsigned i=0;i<r;i++){
            const uint8_t *e=ram+SOM_FOLK_LIST+16u*i;
            if(i<n){const unsigned v=ram[0xCF00u+rec[8u*i]];if(v<(unsigned)(rec[8u*i+1u]>>4)||v>(unsigned)(rec[8u*i+1u]&15u))continue;}
            const SomEcoEncounter *camp=NULL;
            if((e[7]&0x40u)&&room)room--;                   /* a chest, a sign: always there, always in a slot */
            at[ats++]=(SnRecord){e[10]&127,e[11]&127,(uint8_t)(e[13]>=0x57u||(e[7]&0x40u)||i>=n||som_eco_member_of(map,(int)i,ecology_live,&camp)!=NULL)};
        }
        uint32_t news=0;
        for(unsigned i=0;i<SC_EVENTS;i++)if(society.event[i].kind&&world_clock-society.event[i].at<2u*24u*FK_HOUR)news|=1u<<society.event[i].kind;
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const SnTile hero={som_word(h+2)/16,som_word(h+4)/16};
        unsigned first=SN_NONE;
        for(unsigned k=0;k<SN_HERE;k++){
            unsigned pick=SN_NONE,given=0;
            for(unsigned i=0;i<8u;i++)if(scene_kept[i].map==map&&scene_kept[i].block==block&&scene_kept[i].nth==k&&scene_kept[i].scene<SN_SCENES){pick=scene_kept[i].scene;given=scene_kept[i].given;}
            if(k==0u&&scene_force<SN_SCENES)pick=scene_force;
            if(pick==SN_NONE)pick=sn_pick(&scene_memory,map,land,block,hour,news,k,first,room);
            if(pick==SN_NONE)continue;
            const SnScene *s=&sn_scenes[pick];SnTile to;
            if(!sn_spot(m,ix,hero,at,ats,s->people,scene_live.n?&(SnTile){scene_live.here[0].x,scene_live.here[0].y}:NULL,sc_mix(map,block+k),&to)){
                fprintf(stderr,"[som-ai] SCENE %s: no room on map %u\n",s->id,map);continue;}
            SomSceneHere *q=&scene_live.here[scene_live.n++];
            q->scene=pick;q->hash=sn_hash(s->id);q->block=block;q->x=to.x;q->y=to.y;q->given=given;q->nth=k;first=pick;
            q->line=som_scene_heard(map,q->hash);if(q->line>=s->lines){q->line=s->lines;q->said=1;}
            for(unsigned p=0;p<s->people;p++,r++){
                static const uint8_t face[4]={0x00,0x40,0x80,0xC0};
                uint8_t *e=ram+SOM_FOLK_LIST+16u*r;const SnPerson *who=&s->person[p];
                memset(e,0,16u);e[7]=0x80;e[9]=0x0F;e[10]=(uint8_t)(to.x+who->dx);e[11]=(uint8_t)((to.y+who->dy)|0x80);
                e[12]=(uint8_t)(face[who->face&3u]|(layer?8u:0u));e[13]=who->kind;e[14]=(uint8_t)MP_CLOSE_EVENT;e[15]=(uint8_t)(0x40u|MP_CLOSE_EVENT>>8);e[0]=1;
                q->rec[p]=(uint8_t)r;
            }
            fprintf(stderr,"[som-ai] SCENE %s on map %u at %d,%d (hero %d,%d; records %u to %u)%s\n",s->id,map,to.x,to.y,hero.x,hero.y,q->rec[0],r-1u,q->said?", heard already":"");
        }
    }
    som_scene_things(map,layer);
}
/* The actor of somebody in a scene, or 0. */
static unsigned som_scene_slot(const uint8_t *ram,const SomSceneHere *q,unsigned who){
    for(unsigned s=3;s<12u;s++){const uint8_t *o=ram+0xE000u+0x200u*s;
        if(o[0]==1u&&o[0x3Du]==sn_scenes[q->scene].person[who].kind&&(som_word(o+0x34u)>>4&63u)==q->rec[who])return s;}
    return 0;
}
/* Let an actor go as the game does (C0E00C, C0E2E1): where it is, on which
 * floor, and its record free again. */
static void som_scene_release(uint8_t *ram,unsigned slot){
    uint8_t *o=ram+0xE000u+0x200u*slot,*e=ram+0xC800u+(som_word(o+0x34u)&0x3F0u);
    e[10]=(uint8_t)(som_word(o+2)>>4&127u);e[11]=(uint8_t)(som_word(o+4)>>4&127u);
    e[12]=(uint8_t)((e[12]&0xF7u)|(o[0x0B]&0x80u)>>4);e[0]&=0x7Fu;o[0]=0;o[0x43]=0;
}
static void som_scene_hold(uint8_t *ram,int on){               /* monsters not yet made wait */
    for(unsigned i=0;i<scene_live.count&&i<48u;i++){uint8_t *e=ram+SOM_FOLK_LIST+16u*i;const uint64_t bit=(uint64_t)1u<<i;
        if(on&&e[13]<0x57u&&e[0]&&!(e[0]&0x80u)){e[0]|=0x80u;scene_live.held|=bit;}
        if(!on&&(scene_live.held&bit)){e[0]&=0x7Fu;scene_live.held&=~bit;}}
}
/* A field map has three actors in all, and swaps a monster left behind only by
 * and by for one on the way. So when the hero comes near, the scene still out of sight,
 * those out of sight too go back to their records and the people get the
 * places; when the hero has left, all is as before. */
static int som_scene_reach(const uint8_t *ram,int x,int y){     /* somebody of the party could be fighting there */
    for(unsigned h=0;h<3u;h++){const uint8_t *p=ram+0xE000u+0x200u*h;if(p[0]==1u&&abs((int)som_word(p+2)-x)<128&&abs((int)som_word(p+4)-y)<112)return 1;}
    return 0;
}
/* The people are in the game's list only while the hero is near: it searches
 * the list a few entries a frame, and a longer one would change when and
 * which monsters come everywhere else on the map. */
static void som_scene_list(uint8_t *ram){
    unsigned n=scene_live.count;
    for(unsigned k=0;k<scene_live.n;k++){const SomSceneHere *q=&scene_live.here[k];if(q->near_by)n=(unsigned)q->rec[0]+sn_scenes[q->scene].people;}
    ram[0xBCu]=(uint8_t)n;if(ram[0xBDu]>=n)ram[0xBDu]=0;
}
static void som_scene_room(uint8_t *ram,SomSceneHere *q){
    const SnScene *s=&sn_scenes[q->scene];const int cx=(int)som_word(ram+0xA8u),cy=(int)som_word(ram+0xAAu),x=16*q->x+8,y=16*q->y+8;
    const int ox=x<cx?cx-x:x>cx+256?x-cx-256:0,oy=y<cy?cy-y:y>cy+224?y-cy-224:0,off=ox>oy?ox:oy;      /* out of the picture by so much */
    unsigned missing=0;for(unsigned p=0;p<s->people;p++)missing+=!som_scene_slot(ram,q,p);
    if(off>152){
        if(!q->near_by)return;
        q->near_by=0;som_scene_hold(ram,0);
        for(unsigned p=0;p<s->people;p++){const unsigned slot=som_scene_slot(ram,q,p);if(slot)som_scene_release(ram,slot);ram[SOM_FOLK_LIST+16u*q->rec[p]+7u]&=0xBFu;}
        som_scene_list(ram);
        return;
    }
    if(off<56||off>128||!missing){if(q->near_by&&!missing&&scene_live.held)som_scene_hold(ram,0);return;}
    if(!q->near_by){q->near_by=1;for(unsigned p=0;p<s->people;p++)ram[SOM_FOLK_LIST+16u*q->rec[p]+7u]|=0x40u;som_scene_list(ram);}      /* made wherever they are */
    som_scene_hold(ram,1);
    for(unsigned k=3;k<3u+SN_SLOTS&&missing;k++){
        const uint8_t *o=ram+0xE000u+0x200u*k;if(!o[0]){missing--;continue;}
        const unsigned v=som_word(o+0x34u),rec=v>>4;const SomEcoEncounter *camp=NULL;
        if(o[0]!=1u||o[0x3Du]>=0x57u||(v&15u)||rec>=scene_live.count||!som_word(o+0x182u)||som_word(o+0x182u)<som_word(o+0x184u))continue;      /* nor one that is hurt */
        const uint8_t *e=ram+SOM_FOLK_LIST+16u*rec;const int ax=(int)som_word(o+2),ay=(int)som_word(o+4);
        if((unsigned)som_word(e+2)!=0x200u*k||(e[7]&0x40u)||som_eco_member_of(scene_live.map,(int)rec,ecology_live,&camp))continue;
        if((ax>cx-32&&ax<cx+288&&ay>cy-24&&ay<cy+272)||som_scene_reach(ram,ax,ay))continue;
        fprintf(stderr,"[som-ai] SCENE %s: monster %u at %d,%d steps aside (picture %d,%d, %d off)\n",s->id,k-3u,ax,ay,cx,cy,off);
        som_scene_release(ram,k);missing--;
    }
    som_scene_hold(ram,1);
}
/* Monsters close by: nobody chats then. */
static int som_scene_danger(const uint8_t *ram,const SomSceneHere *q){
    for(unsigned s=3;s<12u;s++){const uint8_t *o=ram+0xE000u+0x200u*s;
        if(o[0]==1u&&o[0x3Du]<0x80u&&som_word(o+0x182u)&&abs((int)som_word(o+2)-(16*q->x+8))<72&&abs((int)som_word(o+4)-(16*q->y+8))<60)return 1;}
    return 0;
}
static const uint8_t scene_item[5]={0,0,1,4,3};static const char *const scene_item_name[5]={"","CANDY","CHOCOLATE","MEDICAL HERB","FAERIE WALNUT"};
static void som_scene_gift(uint8_t *ram,SomSceneHere *q,unsigned gift){
    const SnScene *s=&sn_scenes[q->scene];if(q->given||!gift)return;
    char text[60];text[0]=0;
    if(gift<=SN_WALNUT){
        if(!som_item_give(ram,scene_item[gift]))snprintf(text,sizeof(text),"NO ROOM FOR ANOTHER %s",scene_item_name[gift]);
        else{q->given=1;snprintf(text,sizeof(text),"RECEIVED: %s",scene_item_name[gift]);}
    }else if(gift==SN_GOLD){q->given=1;folk.wish.gold+=60;som_folk_wishes(ram);snprintf(text,sizeof(text),"RECEIVED: 60 GOLD");}
    else{                                                    /* a rest at the fire: a third of everybody's health */
        q->given=1;
        for(unsigned h=0;h<3u;h++){uint8_t *o=ram+0xE000u+0x200u*h;const unsigned hp=som_word(o+0x182u),most=som_word(o+0x184u);
            if(o[0]!=1u||!hp)continue;
            const unsigned to=hp+most/3u+1u;som_put_word(o+0x182u,to>most?most:to);som_combat_rebase(o);}
        snprintf(text,sizeof(text),"THE REST DOES YOU GOOD");
    }
    som_overlay_set(&overlay,text,150u);fprintf(stderr,"[som-ai] SCENE %s gift: %s\n",s->id,text);
}
/* They have been met: others come next, and these stay for the hour. */
static void som_scene_met(const SomSceneHere *q){
    sn_see(&scene_memory,q->hash);unsigned i=0;
    while(i<8u&&!(scene_kept[i].map==scene_live.map&&scene_kept[i].nth==q->nth))i++;
    if(i==8u)i=scene_kept_at++%8u;
    scene_kept[i].map=scene_live.map;scene_kept[i].block=q->block;scene_kept[i].nth=q->nth;scene_kept[i].scene=q->scene;scene_kept[i].given=q->given;
}
static void som_scene_talk(uint8_t *ram){
    const uint8_t d0=ram[0xD0u];const int began=d0&&!scene_live.d0_was;scene_live.d0_was=d0;
    if(scene_live.box&&!d0){                                 /* the machine was past our box: right after */
        if(frame_number>scene_live.box_until)scene_live.box=NULL;
        else if(som_parley_window(ram)&&mp_note_build(&scene_live.note,scene_live.box,0u)&&mp_invite_run(ram,&scene_live.note,0)){fprintf(stderr,"[som-ai] SCENE box: %s\n",scene_live.box);scene_live.box=NULL;scene_live.d0_was=1;}
        return;
    }
    if(scene_live.asks){                                     /* "Have you got one?" */
        SomSceneHere *q=scene_live.asks;const SnScene *s=&sn_scenes[q->scene];
        if(scene_live.chosen<0)scene_live.chosen=mp_menu_answer(ram,&scene_live.menu);
        if(d0)return;
        scene_live.asks=NULL;
        if(scene_live.chosen==0&&som_item_take(ram,scene_item[s->wants])>=0){
            fprintf(stderr,"[som-ai] SCENE %s: the hero gives %s\n",s->id,scene_item_name[s->wants]);
            scene_live.box=s->thanks;scene_live.box_until=frame_number+90ul;
            if(s->reward)som_scene_gift(ram,q,s->reward);
            q->given=1;sn_help(&scene_memory,q->hash);som_scene_met(q);
        }
        return;
    }
    if(!began)return;
    const unsigned npc=som_word(ram+0x3Au);if(npc<0x600u||npc>=0x1800u||(npc&0x1FFu))return;
    for(unsigned k=0;k<scene_live.n;k++)for(unsigned p=0;p<sn_scenes[scene_live.here[k].scene].people;p++){
        SomSceneHere *q=&scene_live.here[k];const SnScene *s=&sn_scenes[q->scene];
        if(som_scene_slot(ram,q,p)!=npc>>9)continue;
        size_t size=0;const uint8_t *rom=som_art_rom(&size);
        scene_live.until=0;
        const char *say=s->person[p].talk;
        if(p==s->needer&&s->wants&&q->given)say=s->thanks;
        if(p==s->giver&&s->gift&&q->given)for(unsigned i=s->lines;i-->0u;)if(s->line[i].who==p)say=s->line[i].text;      /* given already: not offered again */
        fprintf(stderr,"[som-ai] SCENE %s, asked: %s\n",s->id,say);
        if(p==s->needer&&s->wants&&!q->given&&som_item_count(ram,scene_item[s->wants])){
            static const char *const give[4]={"","Give Candy","Give Chocolate","Give the Herb"};const char *const label[2]={give[s->wants&3u],"Not now"};
            if(mp_close_known(rom,size)&&mp_menu_build(&scene_live.menu,say,label,2u)&&mp_invite_run(ram,&scene_live.menu.v,mp_event_pointer(rom,size,MP_CLOSE_EVENT))){
                scene_live.asks=q;scene_live.chosen=-1;return;}
        }
        if(!mp_note_build(&scene_live.note,say,0u)||!mp_invite_run(ram,&scene_live.note,mp_event_pointer(rom,size,MP_CLOSE_EVENT))){
            scene_live.box=say;scene_live.box_until=frame_number+90ul;}
        if(p==s->giver)som_scene_gift(ram,q,s->gift);
        som_scene_met(q);
        return;
    }
}
static void som_scene_walk(uint8_t *ram);
static void som_scene_frame(void){
    uint8_t *ram=game_loaded&&on_turbo&&som_scene_enabled()?som_live_wram():NULL;if(!ram||!scene_live.n)return;
    if((som_word(ram+0xDCu)&0x1FFu)!=scene_live.map||!som_scene_place_ok(scene_live.map))return;
    for(unsigned k=0;k<scene_live.n;k++)if(ram[SOM_FOLK_LIST+16u*scene_live.here[k].rec[0]+13u]!=sn_scenes[scene_live.here[k].scene].person[0].kind){
        memset(&scene_live,0,sizeof(scene_live));scene_live.map=SN_NONE;sem_pop_map=0x10000u;return;}      /* the same map, loaded anew */
    if(!scene_live.count){                                   /* a save state: what the map has of its own, and is the hero near */
        const uint8_t *rec=NULL;scene_live.count=som_folk_records(scene_live.map,&rec);
        for(unsigned k=0;k<scene_live.n;k++)scene_live.here[k].near_by=ram[0xBCu]>scene_live.count&&(ram[SOM_FOLK_LIST+16u*scene_live.here[k].rec[0]+7u]&0x40u);}
    if(som_scene_piloted())som_scene_walk(ram);
    som_scene_talk(ram);
    if(ram[0xD0u]||!som_overlay_field()||ram[0xFFu]){scene_live.until=0;return;}
    const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);
    for(unsigned k=0;k<scene_live.n;k++){
        SomSceneHere *q=&scene_live.here[k];const SnScene *s=&sn_scenes[q->scene];
        if(!(frame_number%4ul))som_scene_room(ram,q);
        for(unsigned p=0;p<s->people;p++){                   /* nobody's target: no health, as the game's own bystanders on a field have */
            const unsigned slot=som_scene_slot(ram,q,p);uint8_t *o=ram+0xE000u+0x200u*slot;
            if(slot&&(som_word(o+0x182u)||som_word(o+0x184u))){som_put_word(o+0x182u,0);som_put_word(o+0x184u,0);}}
        const int near_by=abs(hx-(16*q->x+8))<=100&&abs(hy-(16*q->y+8))<=84;
        if(!near_by){continue;}
        if(q->line>=s->lines||frame_number<q->next||som_speech_showing()||banter.active)continue;
        if(som_scene_danger(ram,q)){
            if(!q->warned)for(unsigned p=0;p<s->people;p++){const unsigned slot=som_scene_slot(ram,q,p);if(!slot)continue;
                static const char *const cry[4]={"Look out, behind you!","Oh no. Not here!","They are coming this way!","Get down, all of you!"};
                q->warned=1;scene_live.say=cry[q->hash&3u];scene_live.speaker=slot;scene_live.until=frame_number+110ul;q->next=scene_live.until;break;}
            continue;
        }
        const unsigned slot=som_scene_slot(ram,q,s->line[q->line].who);
        if(!slot){                                           /* no actor was free for them: the others go on */
            if(++q->waited>120u&&(som_scene_slot(ram,q,0)||(s->people>1u&&som_scene_slot(ram,q,1))))q->line++;
            continue;}
        const char *t=s->line[q->line].text;const unsigned long len=80ul+3ul*(unsigned long)strlen(t);
        scene_live.say=t;scene_live.speaker=slot;scene_live.until=frame_number+len;q->next=frame_number+len+24ul;
        fprintf(stderr,"[som-ai] SCENE %s: %s\n",s->id,t);
        som_scene_hear(scene_live.map,q->hash,++q->line);
        if(q->line==s->lines){q->said=1;som_scene_met(q);}
    }
}
static void som_scene_view(const uint8_t *ram,int look,unsigned width,unsigned height,size_t pitch){
    int x,y;if(!ram||frame_number>=scene_live.until||!som_talker_at(ram,scene_live.speaker,&x,&y)||!som_look_point(look,&x,&y)||x<0||x>256||y<0||y>200)return;
    (void)som_bubble(width,height,pitch,scene_live.say,x,y,24u,som_overlay_color(pixel_format,36,30,58),som_overlay_color(pixel_format,255,255,255));
}
/* ---- with the save: lines in the residents' text, which older cores skip ---- */
static size_t som_scene_write(char *out,size_t cap,int with_map){
    size_t n=0;int k=snprintf(out,cap,"c");if(k<0||(size_t)k>=cap)return 0;n=(size_t)k;
    for(unsigned i=0;i<SN_SEEN;i++){const uint32_t v=scene_memory.seen[(scene_memory.at+i)%SN_SEEN];if(!v)continue;
        k=snprintf(out+n,cap-n," %x",(unsigned)v);if(k<0||(size_t)k>=cap-n)return 0;n+=(size_t)k;}
    k=snprintf(out+n,cap-n,"\nd");if(k<0||(size_t)k>=cap-n)return 0;n+=(size_t)k;
    for(unsigned i=0;i<SN_HELPED;i++){const uint32_t v=scene_memory.helped[(scene_memory.helps+i)%SN_HELPED];if(!v)continue;
        k=snprintf(out+n,cap-n," %x",(unsigned)v);if(k<0||(size_t)k>=cap-n)return 0;n+=(size_t)k;}
    for(unsigned i=0;with_map&&i<scene_live.n;i++){const SomSceneHere *q=&scene_live.here[i];
        k=snprintf(out+n,cap-n,"\nq %u %x %u %d %d %u %u %u %u",scene_live.map,(unsigned)q->hash,q->block,q->x,q->y,q->rec[0],q->given,q->line,q->said);
        if(k<0||(size_t)k>=cap-n)return 0;
        n+=(size_t)k;}
    if(n+2u>cap)return 0;
    out[n++]='\n';out[n]=0;return n;
}
static void som_scene_read(const char *text){
    memset(scene_kept,0,sizeof(scene_kept));memset(&scene_memory,0,sizeof(scene_memory));memset(&scene_live,0,sizeof(scene_live));scene_live.map=SN_NONE;scene_live.d0_was=1;
    for(const char *l=text;l&&*l;){
        unsigned map,hash,block,rec,given,line,said;int x,y;
        if((l[0]=='c'||l[0]=='d')&&(l[1]==' '||l[1]=='\n')){const char *p=l+1;while(*p==' '){char *e;const uint32_t v=(uint32_t)strtoul(p,&e,16);if(e==p)break;if(v&&l[0]=='c')sn_see(&scene_memory,v);else if(v)sn_help(&scene_memory,v);p=e;}}
        else if(sscanf(l,"q %u %x %u %d %d %u %u %u %u",&map,&hash,&block,&x,&y,&rec,&given,&line,&said)==9&&scene_live.n<SN_HERE&&rec<45u&&x>=0&&y>=0&&x<128&&y<128){
            const unsigned s=sn_find(hash);
            if(s!=SN_NONE&&(!scene_live.n||scene_live.map==map)){SomSceneHere *q=&scene_live.here[scene_live.n++];scene_live.map=map;
                q->scene=s;q->hash=hash;q->block=block;q->x=x;q->y=y;q->given=given;q->line=line;q->said=said;for(unsigned i=0;i<SN_PEOPLE;i++)q->rec[i]=(uint8_t)(rec+i);}
        }
        l=strchr(l,'\n');if(l)l++;
    }
}
/* ---- tests: "scene_force <id>|off", "scene_show", "scene_walk [x y]" (the hero goes there on foot) ---- */
static void som_scene_walk(uint8_t *ram){
    SomSemMap m;scene_pad=0;
    if(!scene_live.n||!som_sem_view(ram,&m))return;
    if(ram[0xD0u]){if(frame_number%40ul<4ul)scene_pad=1u<<RETRO_DEVICE_ID_JOYPAD_B;return;}
    static uint16_t queue[128u*128u];const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int hx=(int)som_word(h+2),hy=(int)som_word(h+4),x=hx/16,y=hy/16;
    (void)sn_walk(&m,scene_to,250u,queue);
    for(unsigned k=0;k<3u;k++){uint8_t *o=ram+0xE000u+0x200u*k;if(o[0]!=1u)continue;som_put_word(o+0x182u,som_word(o+0x184u));      /* nobody falls on the way, nobody stays behind */
        if(o!=h&&(abs((int)som_word(o+2)-hx)>40||abs((int)som_word(o+4)-hy)>40)){som_put_word(o+2,(unsigned)hx);som_put_word(o+4,(unsigned)hy);}}
    const unsigned now=sn_step[y*128+x];if(now==1u){scene_walk_until=0;return;}
    static const int8_t d[4][2]={{1,0},{-1,0},{0,1},{0,-1}};static const uint8_t key[4]={RETRO_DEVICE_ID_JOYPAD_RIGHT,RETRO_DEVICE_ID_JOYPAD_LEFT,RETRO_DEVICE_ID_JOYPAD_DOWN,RETRO_DEVICE_ID_JOYPAD_UP};
    for(unsigned k=0;k<4u;k++){
        const int nx=x+d[k][0],ny=y+d[k][1];if(nx<0||ny<0||nx>127||ny>127)continue;
        const unsigned v=sn_step[ny*128+nx];if(!v||(now&&v>=now))continue;
        scene_pad=1u<<key[k];                                    /* and to the middle of the lane */
        if(k<2u&&abs(hy-(16*y+8))>3)scene_pad|=1u<<(hy>16*y+8?RETRO_DEVICE_ID_JOYPAD_UP:RETRO_DEVICE_ID_JOYPAD_DOWN);
        if(k>=2u&&abs(hx-(16*x+8))>3)scene_pad|=1u<<(hx>16*x+8?RETRO_DEVICE_ID_JOYPAD_LEFT:RETRO_DEVICE_ID_JOYPAD_RIGHT);
        break;
    }
    if(now>8u&&frame_number%50ul<4ul)scene_pad|=1u<<RETRO_DEVICE_ID_JOYPAD_B;      /* what stands in the way */
}
static int som_scene_command(const char *c){
    char id[40];if(strncmp(c,"scene_",6))return -1;
    const uint8_t *ram=som_live_wram();if(!test_enabled||!ram)return 0;
    if(sscanf(c,"scene_force %39s",id)==1){scene_force=sn_find(sn_hash(id));return 1;}
    if(!strncmp(c,"scene_walk",10)){                         /* below the first person, or to a tile */
        if(sscanf(c+10,"%d %d",&scene_to.x,&scene_to.y)!=2){if(!scene_live.n)return 0;
            const SnPerson *p=&sn_scenes[scene_live.here[0].scene].person[0];scene_to=(SnTile){scene_live.here[0].x+p->dx,scene_live.here[0].y+p->dy+1};}
        scene_walk_until=frame_number+1500ul;return 1;}
    if(strcmp(c,"scene_show"))return 0;
    unsigned there=0,all=0;
    for(unsigned k=0;k<scene_live.n;k++){const SomSceneHere *q=&scene_live.here[k];
        for(unsigned p=0;p<sn_scenes[q->scene].people;p++){const unsigned s=som_scene_slot(ram,q,p);all++;there+=s!=0;
            fprintf(stderr,"[som-ai] SCENE %s person %u: slot %u\n",sn_scenes[q->scene].id,p,s);}
        fprintf(stderr,"[som-ai] SCENE camera %u,%u, scene at %d,%d%s\n",som_word(ram+0xA8u),som_word(ram+0xAAu),16*q->x+8,16*q->y+8,q->near_by?", hero near":"");}
    for(unsigned s=0;s<12u;s++){const uint8_t *o=ram+0xE000u+0x200u*s;if(o[0])fprintf(stderr,"[som-ai] SCENE slot %u kind %02X at %u,%u state %u hp %u\n",s,o[0x3Du],som_word(o+2)/16u,som_word(o+4)/16u,o[0],som_word(o+0x182u));}
    for(unsigned i=0;i<48u&&ram[SOM_FOLK_LIST+16u*i];i++){const uint8_t *e=ram+SOM_FOLK_LIST+16u*i;fprintf(stderr,"[som-ai] SCENE list %2u at %u,%u kind %02X state %02X look %02X\n",i,e[10]&127u,e[11]&127u,e[13],e[0],e[12]);}
    unsigned things=0;for(unsigned i=0;i<SOM_OBJ_MAX;i++)things+=world.obj[i].id&&world.obj[i].origin-SOM_SCENE_KEY<16u;
    fprintf(stderr,"[som-ai] SCENE map %u: %u scene(s), %u of %u people there, %u thing(s)\n",som_word(ram+0xDCu)&0x1FFu,scene_live.n,there,all,things);
    return 1;
}
