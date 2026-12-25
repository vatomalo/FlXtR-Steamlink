/* The people of the world with looks of their own. Part of som_ai_proxy.c,
 * before som_heads_prepare. Model: som_character.h; drawing: som_char_render.h.
 *
 * Before a frame runs, everybody on the screen is found in the sprite list the
 * core is about to draw and gets the picture of what they are doing. The core
 * then asks for each of their sprites' tiles (retro_flxtr_set_obj_own), so
 * order, windows, fades and what stands in front stay the game's; after the
 * frame the exact colours, and what reaches past the sprites, are painted on.
 * Nothing is written to the game. FLXTR_SOM_NPC_LOOKS=0 turns it all off. */
#include "som_char_render.h"
#include "som_character_base.h"
#include "som_char_json.h"
#define SOM_PP_SLOTS 9u                    /* actors 3-11 */
#define SOM_PP_PIECES 10u
#define SOM_PP_KEPT 24u                    /* people made ready */
#define SOM_PP_PICTURES 72u                /* pictures drawn and kept */
typedef const uint8_t *(*SomObjOwn)(unsigned entry,unsigned tile);
static uint8_t *(*backend_set_obj_own)(SomObjOwn);
static SomCast cast;static int cast_tried;
static SomPeople people;
static int npc_looks_on=-1;
/* somebody ready to draw */
typedef struct { uint32_t key;uint8_t cls,kind,rank,scars,context,used;unsigned revision;unsigned long seen;SomCharacter who;SomAppearance look;uint32_t mark; } SomPerson;
static SomPerson people_kept[SOM_PP_KEPT];static uint32_t people_mark;
typedef struct {
    uint32_t mark,serial;uint8_t move,view,step;unsigned long seen;uint8_t pal[32];
    SomCharPicture p;uint8_t index[SOM_CHAR_BOX][SOM_CHAR_BOX];       /* the nearest of the actor's own colours */
} SomPersonPicture;
static SomPersonPicture people_pictures[SOM_PP_PICTURES];
/* who is on the screen in the frame being drawn */
typedef struct {
    uint8_t slot,kind,pal,view,pieces,piece[SOM_PP_PIECES],beast;int x,y;     /* x, y: the feet, as the game places them */
    SomPerson *who;const SomPersonPicture *picture;int left,top;               /* the picture's corner on the screen */
} SomSeen;
static SomSeen people_seen[SOM_PP_SLOTS];static unsigned people_count;
static uint8_t people_entry[128];          /* 1 + whose sprite an entry is */
static uint8_t people_tiles[128][4][64],people_tiled[128];
static const uint8_t *people_oam;
static struct { unsigned long hits,made,late,unmatched,frames,drawn;int lift;unsigned lifts; } people_stat;
static unsigned people_evening,people_map=0xFFFFu;static uint8_t people_wear;       /* people_wear: a scene's own occasion + 1 */

/* The town speaks of the blacksmith by the name his profile gives him. */
static const char *som_people_named(uint32_t id){
    const SomCPerson *p=som_cast_person(&cast,id,SOM_PC_VILLAGER);return p&&p->name[0]?p->name:NULL;
}
static const char *som_people_named(uint32_t id);
static int som_cast_load(void){
    if(!cast_tried){
        cast_tried=1;{static char own[SOM_CC_LINES];const size_t n=som_look_file(SOM_LOOK_DIR "/characters.cast",own,sizeof(own));
            if(!n||(som_cast_parse(&cast,own),cast.errors||!cast.bodies))som_cast_parse(&cast,som_character_base);}sc_named=som_people_named;
        fprintf(stderr,"[som-ai] PEOPLE %u bodies, %u occupations, %u factions, %u regions, %u written people%s%s\n",cast.bodies,cast.jobs,cast.factions,cast.regions,cast.people,cast.errors?", bad: ":"",cast.note);
    }
    return cast.bodies&&cast.jobs&&cast.regions;
}
static int som_people_on(void){
    if(npc_looks_on<0){const char *e=getenv("FLXTR_SOM_NPC_LOOKS");npc_looks_on=!e||strcmp(e,"0");}
    return npc_looks_on;
}
static SomCharSpec som_people_villager(unsigned map,unsigned record,unsigned kind){
    const uint32_t id=som_who(map,record,kind);MpTraits t;sc_traits(id,&t);
    SomCharSpec s={id,0,SOM_PC_VILLAGER,(uint8_t)kind,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,0,0,(uint16_t)map,(uint16_t)record,mp_tr(&t,MP_T_CONFIDENCE),NULL};
    return s;
}
static SomCharSpec som_people_general(const SomGeneral *g){
    const int fighter=(g->id&0xFFFF0000u)==SOM_GEN_LISTS_ID&&g->home_map==SOM_GEN_LISTS_MAP;
    uint32_t key=fighter?1u+(g->id&0xFFu):g->id;
    if(!key){key=2166136261u;for(const char *c=g->name;*c;c++)key=(key^(uint8_t)*c)*16777619u;key=som_cc_mix(key,g->species<<16|g->home_map);if(!key)key=1u;}
    const unsigned scars=g->defeats+g->spared;
    SomCharSpec s={key,0,(uint8_t)(fighter?SOM_PC_FIGHTER:SOM_PC_GENERAL),(uint8_t)g->species,SOM_CC_NONE,(uint8_t)som_cast_job(&cast,fighter?"fighter":"soldier"),
        (uint8_t)som_cast_faction(&cast,som_fac_names[g->faction%SOM_FAC_COUNT]),SOM_CC_NONE,(uint8_t)(fighter?3u+(key%2u):g->rank),(uint8_t)(scars>9u?9u:scars),(uint16_t)g->home_map,0,.7f,g->name};
    return s;
}
/* Somebody made, with what this save changed. */
static void som_people_make(const SomCharSpec *s,SomCharacter *p){
    const SomCPerson *w=som_cast_person(&cast,s->key,s->cls);
    som_char_resolve(&cast,&look_lib,*s,som_people_lines(&people,w?w->key[0]:s->key,s->cls),p);
    if(!p->name[0]&&s->cls==SOM_PC_VILLAGER)snprintf(p->name,sizeof(p->name),"%s",sc_name(s->key));
}
static SomPerson *som_people_get(const SomCharSpec *s,unsigned context){
    SomPerson *old=&people_kept[0];
    const unsigned revision=people.revision*31u+look_lib.revision;
    for(unsigned i=0;i<SOM_PP_KEPT;i++){
        SomPerson *p=&people_kept[i];
        if(p->used&&p->key==s->key&&p->cls==s->cls&&p->kind==s->kind&&p->rank==s->rank&&p->scars==s->scars&&p->revision==revision&&p->context==context){p->seen=frame_number;return p;}
        if(!p->used||p->seen<old->seen)old=p;
        if(!old->used)break;
    }
    SomCharSpec spec=*s;
    memset(old,0,sizeof(*old));som_people_make(&spec,&old->who);
    if(!backend_set_obj_own&&cast.body[old->who.body].who<3u&&som_cast_own_body(&cast,s->kind)!=SOM_CC_NONE){       /* an older emulator core: their own picture, dyed */
        const SomAppearance was=old->who.look;old->who.body=(uint8_t)som_cast_own_body(&cast,s->kind);
        const SomCBody *b=&cast.body[old->who.body];
        for(unsigned i=0;i<SOM_LS_COUNT;i++)if(was.item[i].id[0]&&!(b->slots>>i&1u))memset(&old->who.look.item[i],0,sizeof(was.item[i]));
        for(unsigned x=0;x<SOM_CT_COUNT;x++)for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(!(b->slots>>som_dress_slots[i]&1u))memset(&old->who.dress[x].item[i],0,sizeof(SomLookItem));
    }
    som_char_look(&old->who,context,&old->look);
    old->key=s->key;old->cls=s->cls;old->kind=s->kind;old->rank=s->rank;old->scars=s->scars;old->context=(uint8_t)context;old->revision=revision;old->seen=frame_number;old->used=1;old->mark=++people_mark;
    return old;
}
/* What the place and the hour ask for; it changes when a map is entered, never before one's eyes. */
static unsigned som_people_context(const SomCharSpec *s){
    if(people_wear)return people_wear-1u;
    if(s->cls!=SOM_PC_VILLAGER)return SOM_CT_COMBAT;
    const SomCKind *k=som_cast_kind(&cast,s->kind);
    const int guard=k&&k->job<cast.jobs&&cast.job[k->job].uniform;
    if(mode_state.phase!=SOM_MODE_IDLE&&mode_state.mode==SOM_MODE_INTRIGUE)return guard?SOM_CT_WORK:SOM_CT_FORMAL;
    if(!people_wear){const unsigned d=som_folk_dress(s->key);if(d)return d==1u?SOM_CT_WORK:d==3u?SOM_CT_SLEEP:SOM_CT_CASUAL;}
    return people_evening&&!guard?SOM_CT_CASUAL:SOM_CT_WORK;
}
static int som_people_actor(const uint8_t *ram,unsigned slot,SomCharSpec *s,uint8_t *beast){
    const uint8_t *o=ram+0xE000u+0x200u*slot;
    if(o[0]!=1u)return 0;
    if(slot<6u)for(unsigned i=0;i<general_count;i++)if(generals_live[i].slot==(int)slot-3&&som_gen_alive(o)&&o[0x180]==generals[i].species){*beast=1;*s=som_people_general(&generals[i]);return 1;}
    if(mode_state.mode==SOM_MODE_ARENA&&mode_state.phase!=SOM_MODE_IDLE)return 0;     /* the tag game: a uniform tells who is who */
    const unsigned kind=o[0x3Du];
    if(!som_cast_kind(&cast,kind))return 0;
    *beast=0;*s=som_people_villager(som_word(ram+0xDCu)&0x1FFu,som_word(o+0x34u)>>4&63u,kind);return 1;
}
static int som_people_entry_x(const uint8_t *oam,unsigned j){int x=oam[4u*j]+256*(int)((oam[512u+j/4u]>>(2u*(j%4u)))&1u);return x>=256?x-512:x;}
/* Everybody on the screen and their sprites. */
static void som_people_find_seen(const uint8_t *ram,const uint8_t *oam){
    people_count=0;memset(people_entry,0,sizeof(people_entry));
    for(unsigned slot=3;slot<12u;slot++){
        SomCharSpec s;uint8_t beast=0;
        if(!som_people_actor(ram,slot,&s,&beast))continue;
        const uint8_t *o=ram+0xE000u+0x200u*slot;const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        const int x=(int16_t)(som_word(o+2)-som_word(ram+cam)),y=(int16_t)(som_word(o+4)-som_word(ram+cam+2u));
        if(x<-32||x>288||y<-16||y>272)continue;
        SomSeen *q=&people_seen[people_count++];memset(q,0,sizeof(*q));
        q->slot=(uint8_t)slot;q->kind=s.kind;q->beast=beast;q->pal=(o[0x8B]>>1)&7u;q->x=x;q->y=y;q->view=(uint8_t)som_rig_hint(o[0x10]);
        q->who=som_people_get(&s,som_people_context(&s));
    }
    for(unsigned j=0;people_count&&j<128u;j++){               /* whose sprite: the nearest actor wearing that palette */
        const uint8_t *e=oam+4u*j;
        if(((oam[512u+j/4u]>>(2u*(j%4u)))&2u)||e[1]>=0xE0u)continue;
        const int x=som_people_entry_x(oam,j);int best=-1,far=0;
        for(unsigned i=0;i<people_count;i++)if(people_seen[i].pal==((e[3]>>1)&7u)){
            const int ax=abs(x+8-people_seen[i].x),dy=(int)e[1]+16-people_seen[i].y,d=ax*2+abs(dy);
            if(ax>20||dy>10||dy<-34)continue;
            if(best<0||d<far){best=(int)i;far=d;}
        }
        if(best>=0&&people_seen[best].pieces<SOM_PP_PIECES){people_seen[best].piece[people_seen[best].pieces++]=(uint8_t)j;people_entry[j]=(uint8_t)(best+1);}
    }
}
static const uint8_t *som_people_rom(SomArtRom *g){size_t size=0;const uint8_t *rom=som_art_rom(&size);*g=(SomArtRom){rom,size,0};return rom;}
static void som_people_body_palette(SomArtRom *g,unsigned kind,uint8_t pal[32]){
    static uint8_t kept[3][32];static uint8_t have;
    if(kind<3u&&(have>>kind&1u)){memcpy(pal,kept[kind],32);return;}
    uint16_t c[15];g->bad=0;som_art_colours(g,kind,c);memset(pal,0,32);
    for(unsigned i=0;i<15u;i++){pal[2u*i+2u]=(uint8_t)c[i];pal[2u*i+3u]=(uint8_t)(c[i]>>8);}
    if(kind<3u&&!g->bad){memcpy(kept[kind],pal,32);have|=(uint8_t)(1u<<kind);}
}
static SomCharArt som_people_art(void){return (SomCharArt){&look_lib,&head_pack,head_rigs,rig_overrides,rig_override_count};}
static uint32_t people_serial;                       /* a number of its own for every list of pixels made */
static void som_people_index(SomPersonPicture *k,const uint8_t pal[32]){
    k->serial=++people_serial;
    uint8_t rgb[16][3];uint32_t last=0xFFFFFFFFu;uint8_t at=1;
    memcpy(k->pal,pal,32);
    for(unsigned c=0;c<16u;c++)som_look_pal_rgb(pal,c,rgb[c]);
    for(unsigned y=0;y<SOM_CHAR_BOX;y++)for(unsigned x=0;x<SOM_CHAR_BOX;x++){
        if(!k->p.on[y][x]){k->index[y][x]=0;continue;}
        const uint8_t *q=k->p.rgb[y][x];const uint32_t v=(uint32_t)q[0]<<16|(uint32_t)q[1]<<8|q[2];
        if(v!=last){
            int best=1<<30;last=v;
            for(unsigned c=1;c<16u;c++){const int r=q[0]-rgb[c][0],g=q[1]-rgb[c][1],b=q[2]-rgb[c][2],d=r*r*3+g*g*6+b*b;if(d<best){best=d;at=(uint8_t)c;}}
        }
        k->index[y][x]=at;
    }
}
/* The picture of somebody with a human body doing what the actor does. One new picture a frame: the rest wait a
 * frame in the picture they had, somebody without any does not. */
static const SomPersonPicture *som_people_picture(const SomSeen *q,const uint8_t *ram,unsigned *made){
    const uint8_t *o=ram+0xE000u+0x200u*q->slot;SomArtRom g;
    if(!som_people_rom(&g))return NULL;
    unsigned move=o[0x11],steps=0;const unsigned body=cast.body[q->who->who.body].who;
    if(move>=0x36u)move=0;
    const unsigned step=som_char_step(&g,q->kind,move,q->view,som_word(o+0x26u)>>1,&steps);
    const uint8_t *pal=ram+0xDE00u+(128u+q->pal*16u)*2u;
    SomPersonPicture *old=NULL,*was=NULL;
    for(unsigned i=0;i<SOM_PP_PICTURES;i++){
        SomPersonPicture *k=&people_pictures[i];
        if(k->mark==q->who->mark){
            if(k->move==move&&k->view==q->view&&k->step==step){k->seen=frame_number;people_stat.hits++;if(memcmp(k->pal,pal,32))som_people_index(k,pal);return k;}
            if(!was||k->seen>was->seen)was=k;
        }
        if(!old||k->seen<old->seen)old=k;
    }
    if(*made&&was&&was->view==q->view){people_stat.late++;was->seen=frame_number;return was;}
    if(*made>=3u){people_stat.late++;return was;}
    uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],orig[32];int l=0,t=0;const SomCharArt art=som_people_art();
    if(!som_char_pose(&g,body,move,q->view,step,steps,img,&l,&t))return NULL;
    som_people_body_palette(&g,body,orig);
    old->mark=0;
    if(!som_char_human(&art,&q->who->look,body,(const uint8_t(*)[SOM_RIG_BOX])img,l,t,q->view,orig,0u,&old->p))return NULL;
    old->mark=q->who->mark;old->move=(uint8_t)move;old->view=q->view;old->step=(uint8_t)step;old->seen=frame_number;som_people_index(old,pal);
    ++*made;people_stat.made++;return old;
}
/* Where the actor's origin is on the screen: its shown sprites against the ROM's list of them. */
static void som_people_origin(const SomSeen *q,const uint8_t *ram,const uint8_t *oam,int *x,int *y){
    const uint8_t *o=ram+0xE000u+0x200u*q->slot;SomArtRom g;SomArtPiece p[20];
    *x=q->x;*y=q->y+people_stat.lift;
    if(!som_people_rom(&g))return;
    const unsigned dir=q->view==SOM_RIG_BACK?0u:q->view==SOM_RIG_FRONT?1u:2u,frame=som_word(o+0x26u)>>1;
    SomArtStep st[256];const unsigned n=som_art_script(&g,som_art_actor(&g,q->kind).ordinary,o[0x11]<0x36u?o[0x11]:0u,dir,st);
    unsigned flags=0;for(unsigned i=0;i<n;i++)if(st[i].frame==frame){flags=st[i].flags;break;}
    const unsigned m=som_art_pieces(&g,q->kind,-1,frame,flags^(q->view==SOM_RIG_LEFT?0x20u:0u),p);
    if(g.bad||m!=q->pieces||!m){people_stat.unmatched++;return;}
    int l=512,t=512,r=-512,b=-512,sl=512,st_=512,sr=-512,sb=-512;
    for(unsigned i=0;i<m;i++){
        const int px=som_people_entry_x(oam,q->piece[i]),py=oam[4u*q->piece[i]+1u];
        l=p[i].x<l?p[i].x:l;t=p[i].y<t?p[i].y:t;r=p[i].x>r?p[i].x:r;b=p[i].y>b?p[i].y:b;
        sl=px<sl?px:sl;st_=py<st_?py:st_;sr=px>sr?px:sr;sb=py>sb?py:sb;
    }
    if(r-l!=sr-sl||b-t!=sb-st_){people_stat.unmatched++;return;}
    *x=sl-l;*y=st_-t;
    if(abs(*x-q->x)<=2){people_stat.lift=*y-q->y;people_stat.lifts++;}
}
/* One tile of one marked sprite: its 64 colour numbers, or NULL for the game's own. */
static const uint8_t *som_people_tile(unsigned j,unsigned tile){
    j&=127u;
    const unsigned who=people_entry[j];
    if(!who||!people_oam||!people_seen[who-1u].picture)return NULL;
    const uint8_t *e=people_oam+4u*j;const unsigned base=e[2]|((unsigned)(e[3]&1u)<<8);
    unsigned q=0;for(;q<4u;q++)if(((base&256u)|((base+(q&1u)+16u*(q>>1))&255u))==tile)break;
    if(q>3u)return NULL;
    uint8_t *to=people_tiles[j][q];
    if(!(people_tiled[j]>>q&1u)){
        const SomSeen *s=&people_seen[who-1u];
        const int x0=som_people_entry_x(people_oam,j)-s->left,y0=(int)e[1]-s->top;
        for(unsigned y=0;y<8u;y++)for(unsigned x=0;x<8u;x++){
            const unsigned ux=(q&1u)*8u+x,uy=(q>>1)*8u+y;
            const int cx=x0+(int)(e[3]&0x40u?15u-ux:ux),cy=y0+(int)(e[3]&0x80u?15u-uy:uy);
            to[8u*y+x]=cx<0||cy<0||cx>=(int)SOM_CHAR_BOX||cy>=(int)SOM_CHAR_BOX?0u:s->picture->index[cy][cx];
        }
        people_tiled[j]|=(uint8_t)(1u<<q);
    }
    return to;
}
static uint8_t *people_marks;
/* Before the frame runs. oam: the list this run shows. */
static void som_people_prepare(void){
    if(people_marks){memset(people_marks,0,128);people_marks=NULL;}
    people_count=0;people_oam=NULL;
    const uint8_t *ram=on_turbo&&test_enabled&&som_people_on()?som_live_wram():NULL;
    if(!ram||!frame.valid||!oam_shown_valid)return;
    if(mode_state.mode==SOM_MODE_SPY&&mode_state.phase!=SOM_MODE_IDLE)return;      /* there a uniform tells who is who */
    const unsigned map=som_word(ram+0xDCu)&0x1FFu;
    if(map!=people_map){people_map=map;people_evening=fk_hour(world_clock)>=19u||fk_hour(world_clock)<6u;people_wear=0;}      /* the same clock as the people's day */
    int anybody=0;
    for(unsigned slot=3;slot<12u&&!anybody;slot++){const uint8_t *o=ram+0xE000u+0x200u*slot;anybody=o[0]==1u&&(o[0x3Du]>=0x80u||slot<6u);}
    if(!anybody||!som_cast_load())return;
    som_heads_load();som_look_load(0);
    som_people_find_seen(ram,oam_shown);
    if(!backend_set_obj_own)return;
    uint8_t *marks=NULL;unsigned made=0;
    memset(people_tiled,0,sizeof(people_tiled));people_oam=oam_shown;
    for(unsigned i=0;i<people_count;i++){
        SomSeen *q=&people_seen[i];
        if(q->beast||!q->pieces||cast.body[q->who->who.body].who>2u)continue;
        q->picture=som_people_picture(q,ram,&made);
        if(!q->picture)continue;
        int x,y;som_people_origin(q,ram,oam_shown,&x,&y);
        q->left=x+q->picture->p.left;q->top=y+q->picture->p.top;
        if(!marks)marks=backend_set_obj_own(som_people_tile);
        for(unsigned k=0;marks&&k<q->pieces;k++)marks[q->piece[k]]=1;
    }
    people_marks=marks;
}
/* the game's picture of somebody, put together from the shown sprites */
static int som_people_compose(const SomSeen *s,const uint8_t *oam,const uint8_t *vram,uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *x0,int *y0){
    int l=512,t=512,r=-512,b=-512;
    for(unsigned k=0;k<s->pieces;k++){const int x=som_people_entry_x(oam,s->piece[k]),y=oam[4u*s->piece[k]+1u];l=x<l?x:l;t=y<t?y:t;r=x+16>r?x+16:r;b=y+16>b?y+16:b;}
    if(!s->pieces||r-l>SOM_RIG_BOX||b-t>SOM_RIG_BOX)return 0;
    memset(img,0,SOM_RIG_BOX*SOM_RIG_BOX);
    for(unsigned k=s->pieces;k-->0u;){                        /* lower entries on top */
        const uint8_t *e=oam+4u*s->piece[k];const int x=som_people_entry_x(oam,s->piece[k])-l,y=e[1]-t;
        const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
        for(unsigned py=0;py<16u;py++)for(unsigned px=0;px<16u;px++){
            const unsigned u=e[3]&0x40u?15u-px:px,v=e[3]&0x80u?15u-py:py;
            const uint8_t *d=som_armour_row(vram,tile,u>>3,v);const unsigned h=7u-(u&7u);
            const unsigned c=(d[0]>>h&1u)|(d[1]>>h&1u)<<1|(d[16]>>h&1u)<<2|(d[17]>>h&1u)<<3;
            if(c)img[y+(int)py][x+(int)px]=(uint8_t)c;
        }
    }
    *x0=l;*y0=t;return 1;
}
#define SOM_PP_WAYS 6u
static struct { struct { uint32_t mark,serial;uint8_t view;uint64_t picture;uint8_t pal[32];SomNpcFrame frame; } way[SOM_PP_WAYS];unsigned next; } people_own[SOM_PP_SLOTS];
/* Kept until the pose, the palette or the light changes: which pixels somebody with a human body
 * has under and beside their sprites, and everybody's colours as the screen wants them. */
static struct { uint32_t of,serial;uint8_t pieces;int16_t at[SOM_PP_PIECES][2];SomNpcFrame frame; } people_list[SOM_PP_SLOTS];
static struct { uint32_t serial;unsigned lit[3];int format;uint32_t ink[SOM_NPC_PIXELS]; } people_ink[SOM_PP_SLOTS];
static const SomNpcFrame *som_people_pixels(const SomSeen *s,const uint8_t *oam,uint32_t *serial){
    int16_t at[SOM_PP_PIECES][2];memset(at,0,sizeof(at));
    for(unsigned k=0;k<s->pieces;k++){at[k][0]=(int16_t)(som_people_entry_x(oam,s->piece[k])-s->left);at[k][1]=(int16_t)(oam[4u*s->piece[k]+1u]-s->top);}
    SomNpcFrame *f=&people_list[s->slot-3u].frame;
#define PL people_list[s->slot-3u]
    if(!PL.serial||PL.of!=s->picture->serial||PL.pieces!=s->pieces||memcmp(PL.at,at,sizeof(at))){
        static uint8_t boxed[SOM_CHAR_BOX][SOM_CHAR_BOX];memset(boxed,0,sizeof(boxed));
        for(unsigned k=0;k<s->pieces;k++)
            for(int y=at[k][1]<0?0:at[k][1];y<at[k][1]+16&&y<(int)SOM_CHAR_BOX;y++)for(int x=at[k][0]<0?0:at[k][0];x<at[k][0]+16&&x<(int)SOM_CHAR_BOX;x++)boxed[y][x]=1;
        f->n=0;
        for(unsigned y=0;y<SOM_CHAR_BOX;y++)for(unsigned x=0;x<SOM_CHAR_BOX;x++)if(s->picture->p.on[y][x]&&f->n<SOM_NPC_PIXELS){
            const uint8_t *c=s->picture->p.rgb[y][x];f->px[f->n++]=(SomNpcPixel){(int8_t)x,(int8_t)y,c[0],c[1],c[2],boxed[y][x]?s->picture->index[y][x]:0u};}
        PL.of=s->picture->serial;PL.pieces=s->pieces;memcpy(PL.at,at,sizeof(at));PL.serial=++people_serial;
    }
    *serial=PL.serial;return f;
#undef PL
}
static const uint32_t *som_people_inks(unsigned slot,const SomNpcFrame *f,uint32_t serial,const unsigned lit[3]){
    if(people_ink[slot].serial!=serial||people_ink[slot].format!=(int)pixel_format||memcmp(people_ink[slot].lit,lit,sizeof(people_ink[slot].lit))){
        for(unsigned k=0;k<f->n;k++){
            const SomNpcPixel *p=&f->px[k];unsigned c[3]={p->r*lit[0]>>8,p->g*lit[1]>>8,p->b*lit[2]>>8};
            for(unsigned q=0;q<3u;q++)if(c[q]>255u)c[q]=255u;
            people_ink[slot].ink[k]=som_overlay_color(pixel_format,c[0],c[1],c[2]);
        }
        people_ink[slot].serial=serial;people_ink[slot].format=(int)pixel_format;memcpy(people_ink[slot].lit,lit,sizeof(people_ink[slot].lit));
    }
    return people_ink[slot].ink;
}
/* After the frame: colours and what reaches past the sprites. */
static void som_people_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,const uint8_t *ram,
                            const uint8_t *oam,const uint8_t *vram,const uint8_t *depth,unsigned depth_pitch){
    if(!people_count||!pixels||!ram||!oam||!vram||!som_frame_lit())return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    const int W=(int)(width/sx),H=(int)(height/sy);
    people_stat.frames++;
    for(unsigned i=0;i<people_count;i++){
        const SomSeen *s=&people_seen[i];
        if(!s->pieces||!s->who->used)continue;
        const uint8_t *pal=ram+0xDE00u+(128u+s->pal*16u)*2u,*front=oam+4u*s->piece[0];
        const SomNpcFrame *f=NULL;uint32_t serial=0;static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];int x0=0,y0=0;
        if(s->picture){                                       /* a human body: every pixel, and which went through a sprite */
            x0=s->left;y0=s->top;f=som_people_pixels(s,oam,&serial);
        }else{
            if(!s->beast&&cast.body[s->who->who.body].who<3u)continue;               /* its picture is not ready: the game's stands in */
            if(!som_people_compose(s,oam,vram,img,&x0,&y0))continue;
            const uint64_t picture=som_rig_fingerprint(&img[0][0],sizeof(img),3u);
            for(unsigned w=0;w<SOM_PP_WAYS&&!f;w++)if(people_own[s->slot-3u].way[w].mark==s->who->mark&&people_own[s->slot-3u].way[w].view==s->view&&people_own[s->slot-3u].way[w].picture==picture&&
                                                     !memcmp(people_own[s->slot-3u].way[w].pal,pal,32)){f=&people_own[s->slot-3u].way[w].frame;serial=people_own[s->slot-3u].way[w].serial;people_stat.hits++;}
            if(!f){
                const unsigned w=people_own[s->slot-3u].next++%SOM_PP_WAYS;SomNpcFrame *to=&people_own[s->slot-3u].way[w].frame;
                serial=people_own[s->slot-3u].way[w].serial=++people_serial;people_own[s->slot-3u].way[w].mark=s->who->mark;people_own[s->slot-3u].way[w].view=s->view;people_own[s->slot-3u].way[w].picture=picture;memcpy(people_own[s->slot-3u].way[w].pal,pal,32);
                if(s->beast){const SomCharArt art=som_people_art();som_char_crest(&art,&s->who->look,s->view,&img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,to);}
                else{SomNpcPerson p;som_char_folk(&s->who->look,&p);som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,cast.body[s->who->who.body].role,s->view,0u,&p,&look_lib,to);}
                people_stat.made++;f=to;
            }
        }
        if(!f->n)continue;
        /* what the game's colours look like on the screen now: the most common one of each */
        uint32_t cand[16][3];uint16_t votes[16][3];memset(votes,0,sizeof(votes));
        for(unsigned k=0;k<f->n;k++){
            const SomNpcPixel *p=&f->px[k];const int ox=x0+p->x,oy=y0+p->y;
            if(!p->native||ox<0||oy<0||ox>=W||oy>=H)continue;
            const uint32_t v=som_overlay_read(pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
            unsigned q=0;while(q<3u&&votes[p->native][q]&&cand[p->native][q]!=v)q++;
            if(q<3u){cand[p->native][q]=v;votes[p->native][q]++;}
        }
        uint32_t screen[16]={0};uint8_t known[16]={0};
        for(unsigned c=1;c<16u;c++){
            unsigned q=votes[c][1]>votes[c][0]?1u:0u;if(votes[c][2]>votes[c][q])q=2u;
            if(votes[c][q]){screen[c]=cand[c][q];known[c]=votes[c][q]>=2u;}
        }
        unsigned lit[3];som_look_light(pixel_format,pal,screen,known,lit);som_frame_undim(lit);
        const uint32_t *ink=som_people_inks(s->slot-3u,f,serial,lit);
        const int cx=x0-8,cy=y0-8;
        static uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER];
        const unsigned covered=som_armour_cover_front(oam,vram,s->piece[0],cx,cy,cover);
        const unsigned layer=(32u+(((front[3]>>4)&3u)+1u)*4u)&31u;
        for(unsigned k=0;k<f->n;k++){
            const SomNpcPixel *p=&f->px[k];const int ox=x0+p->x,oy=y0+p->y;
            if(ox<0||oy<0||ox>=W||oy>=H)continue;
            if(p->native){
                const uint32_t v=som_overlay_read(pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
                if(!known[p->native]||v!=screen[p->native])continue;
            }else if(depth&&(depth[(size_t)oy*depth_pitch+(size_t)ox]&31u)>layer)continue;
            if(covered&&ox-cx>=0&&oy-cy>=0&&ox-cx<SOM_ARMOUR_COVER&&oy-cy<SOM_ARMOUR_COVER&&cover[oy-cy][ox-cx])continue;
            uint8_t *d=pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp;
            for(unsigned q=0;q<sy;q++,d+=pitch){
                if(bpp==4u){memcpy(d,&ink[k],4u);if(sx==2u)memcpy(d+4,&ink[k],4u);}
                else{const uint16_t v=(uint16_t)ink[k];memcpy(d,&v,2u);if(sx==2u)memcpy(d+2,&v,2u);}
            }
            people_stat.drawn++;
        }
    }
}
/* What the party is about to do decides which outfit it wears
 * (som_wardrobe.h). A fight's clothes stay on for five seconds after it. */
static void som_look_occasion_frame(void){
    static unsigned long fought;
    const uint8_t *ram=game_loaded&&on_turbo?som_live_wram():NULL;
    int any=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)for(unsigned o=1;o<SOM_WD_COUNT;o++)any|=look_wardrobe[who].d[o].set;
    if(!ram||(!any&&!look_first&&!look_second)||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu)return;
    const int town=!(ram[0xEDu]&0x80u);
    if(!town){
        const uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
        for(unsigned slot=3;slot<12u;slot++){
            const uint8_t *o=ram+0xE000u+0x200u*slot;
            if(som_monster_live(o)&&abs((int)som_word(o+2)-(int)som_word(h+2))<=112&&abs((int)som_word(o+4)-(int)som_word(h+4))<=96){fought=frame_number+300ul;break;}
        }
    }
    const int fight=!town&&frame_number<fought;
    unsigned place=town?SOM_WD_TOWN:SOM_WD_ALWAYS;
    switch(mode_state.phase!=SOM_MODE_IDLE?mode_state.mode:SOM_MODE_NONE){
    case SOM_MODE_ARENA:case SOM_MODE_LISTS:place=SOM_WD_ARENA;break;
    case SOM_MODE_SPY:case SOM_MODE_MANAPLAY:place=SOM_WD_NIGHT;break;
    case SOM_MODE_INTRIGUE:place=SOM_WD_COURT;break;
    case SOM_MODE_REGION:case SOM_MODE_EXPEDITION:place=SOM_WD_WILDS;break;
    default:break;
    }
    const unsigned first=fight&&place!=SOM_WD_ARENA&&place!=SOM_WD_NIGHT?SOM_WD_COMBAT:place,second=first==SOM_WD_COMBAT?place:SOM_WD_ALWAYS;
    if(first==look_first&&second==look_second)return;
    look_first=(uint8_t)first;look_second=(uint8_t)second;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const unsigned was=look_wearing[who];som_look_dressed(who);
        if(was!=look_wearing[who])fprintf(stderr,"[som-ai] LOOKS %s changes to the %s outfit\n",som_party_names[who],som_wardrobe_names[look_wearing[who]]);
    }
}
/* ---- with the save ------------------------------------------------------- */
static size_t som_people_text(char *out,size_t cap){if(!people.n)som_people_reset(&people);if(people.n+1u>cap)return 0;memcpy(out,people.text,people.n+1u);return people.n;}
static void som_people_saved(const char *dir,uint64_t owner){
    som_folk_saved(dir,owner);
    char path[300];snprintf(path,sizeof(path),"%s/%016llx.people",dir,(unsigned long long)owner);
    if(!people.count&&access(path,F_OK)!=0)return;            /* nobody was changed: no file */
    if(!som_data_put(path,people.text,people.n))fprintf(stderr,"[som-ai] PEOPLE write failed: %s\n",path);
}
static void som_people_loaded(const char *dir,uint64_t owner){
    som_folk_loaded(dir,owner);
    static char text[SOM_PEOPLE_TEXT];char path[300];snprintf(path,sizeof(path),"%s/%016llx.people",dir,(unsigned long long)owner);
    const size_t n=owner?som_look_file(path,text,sizeof(text)):0u;
    som_people_read(&people,n?text:NULL);
    if(n)fprintf(stderr,"[som-ai] PEOPLE %u changed people of this save\n",people.count);
}
/* ---- in the creator ------------------------------------------------------ */
#define SOM_PP_LIST 80u
typedef struct { SomCharSpec spec;uint8_t hero,here; } SomPeopleChoice;      /* hero: 1 + party member */
static struct { SomPeopleChoice list[SOM_PP_LIST];unsigned count,at,picked,context,template_;SomCharSpec spec;SomCharacter who,was;int open; } people_edit;
static void som_people_list(void){
    const uint8_t *ram=som_live_wram();unsigned n=0;
    for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++){memset(&people_edit.list[n],0,sizeof(people_edit.list[0]));people_edit.list[n++].hero=(uint8_t)(i+1u);}
    #define SOM_PP_ADD(s,is_here) do{int have_=0;for(unsigned z=3;z<n;z++)have_|=people_edit.list[z].spec.key==(s).key&&people_edit.list[z].spec.cls==(s).cls;\
        if(!have_&&n<SOM_PP_LIST){people_edit.list[n].spec=(s);people_edit.list[n].hero=0;people_edit.list[n++].here=(is_here);}}while(0)
    for(unsigned slot=3;ram&&slot<12u;slot++){SomCharSpec s;uint8_t beast;if(som_people_actor(ram,slot,&s,&beast))SOM_PP_ADD(s,1);}
    for(unsigned i=0;i<cast.people;i++)if(cast.person[i].cls==SOM_PC_VILLAGER){const uint32_t k=cast.person[i].key[0]-1u;const SomCharSpec s=som_people_villager(k>>14,k>>8&63u,k&255u);SOM_PP_ADD(s,0);}
    for(const char *p=people.text;(p=strstr(p,"\nperson "));p++){                  /* whom this save changed */
        unsigned key=0;char cls[16]="";
        if(sscanf(p,"\nperson %x %15s",&key,cls)==2&&!strcmp(cls,"villager")){const SomCharSpec s=som_people_villager((key-1u)>>14,(key-1u)>>8&63u,(key-1u)&255u);SOM_PP_ADD(s,0);}
    }
    for(unsigned i=0;i<general_count;i++)if(generals[i].status==SOM_GEN_ALIVE){const SomCharSpec s=som_people_general(&generals[i]);SOM_PP_ADD(s,0);}
    #undef SOM_PP_ADD
    people_edit.count=n;
}
static unsigned som_people_picked(const char *lines){
    unsigned bits=0;static const char *const names[]={"seed ","body ","job ","faction ","age "};
    while(lines&&*lines&&strncmp(lines,"endperson",9)){for(unsigned i=0;i<5u;i++)if(!strncmp(lines,names[i],strlen(names[i])))bits|=1u<<i;lines=strchr(lines,'\n');if(lines)lines++;}
    return bits;
}
static void som_people_panel_text(SomCreator *m){
    const SomCharacter *p=&people_edit.who;
    memset(m->person_text,0,sizeof(m->person_text));
    if(!m->person){static const char *const h[]={"RANDI","PRIMM","POPOI"};snprintf(m->person_text[SOM_PR_WHO],16,"%s",h[m->slot%3u]);return;}
    const SomCBody *b=&cast.body[p->body];
    #define SOM_PP_SAY(row,...) snprintf(m->person_text[row],16,__VA_ARGS__)
    SOM_PP_SAY(SOM_PR_WHO,"%.15s",p->name);SOM_PP_SAY(SOM_PR_BODY,"%.15s",b->id);
    SOM_PP_SAY(SOM_PR_FACTION,"%.15s",p->faction<cast.factions?cast.faction[p->faction].id:"none");
    if(!people_edit.spec.cls){SOM_PP_SAY(SOM_PR_JOB,"%.15s",cast.job[p->job].id);SOM_PP_SAY(SOM_PR_AGE,"%s",som_age_names[p->age%SOM_AGES]);
        SOM_PP_SAY(SOM_PR_ALWAYS,"%s",p->outfit?som_ct_names[(p->outfit-1u)%SOM_CT_COUNT]:"as it is due");}
    SOM_PP_SAY(SOM_PR_OUTFIT,"%s",som_ct_names[people_edit.context%SOM_CT_COUNT]);
    if(b->who<3u&&cast.presets)SOM_PP_SAY(SOM_PR_TEMPLATE,"%.15s",strchr(cast.preset[people_edit.template_%cast.presets].id,'.')+1);
    SOM_PP_SAY(SOM_PR_SEED,"%08X",(unsigned)p->seed);SOM_PP_SAY(SOM_PR_FORGET,"%s","PRESS Y");
    snprintf(m->person_name,sizeof(m->person_name),"%.15s",p->name);
    #undef SOM_PP_SAY
}
/* what the panel shows, back into the person: clothes to the occasion, the rest to themselves */
static void som_people_take(const SomCreator *m){
    SomCharacter *p=&people_edit.who;
    som_dress_take(&m->look,&p->dress[people_edit.context]);p->dress[people_edit.context].outfit=0;
    p->look=m->look;
    for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)memset(&p->look.item[som_dress_slots[i]],0,sizeof(SomLookItem));
    for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)memset(&p->look.colour[som_dress_channels[i]],0,sizeof(SomLookColour));
}
static void som_people_put(SomCreator *m){
    SomCharacter *p=&people_edit.who;const SomCBody *b=&cast.body[p->body];
    m->look=p->look;if(p->dress[people_edit.context].set)som_dress_put(&p->dress[people_edit.context],&m->look);
    m->person=1;m->slot=b->who<3u?b->who:0u;m->own_build=b->builds;m->own_hair=b->styles;m->slots=b->slots;m->channels=b->channels;
    som_look_history_start(&m->history,&m->look);som_people_panel_text(m);
}
static void som_people_open(SomCreator *m,unsigned at){
    people_edit.at=at%people_edit.count;const SomPeopleChoice *c=&people_edit.list[people_edit.at];
    if(c->hero){
        const unsigned who=c->hero-1u;people_edit.open=0;m->person=0;m->slot=(uint8_t)who;creator_debug_who=who;m->look=look_own[who];m->cls=creator_class[who];
        som_look_history_start(&m->history,&m->look);som_people_panel_text(m);return;
    }
    people_edit.spec=c->spec;people_edit.open=1;people_edit.context=c->spec.cls==SOM_PC_VILLAGER?SOM_CT_WORK:SOM_CT_COMBAT;
    const SomCPerson *w=som_cast_person(&cast,c->spec.key,c->spec.cls);
    people_edit.picked=som_people_picked(som_people_lines(&people,w?w->key[0]:c->spec.key,c->spec.cls));
    som_people_make(&c->spec,&people_edit.who);people_edit.was=people_edit.who;som_people_put(m);
}
static int som_people_accept(SomCreator *m){
    som_people_take(m);
    if(!memcmp(&people_edit.was,&people_edit.who,sizeof(people_edit.who)))return 1;
    const int ok=som_people_keep(&people,&cast,&look_lib,people_edit.spec,people_edit.picked,&people_edit.who);
    fprintf(stderr,"[som-ai] PEOPLE %s: %s (%u changed people, %zu bytes)\n",people_edit.who.name,ok?"kept":"NOT kept, no room",people.count,people.n);
    if(ok){people_edit.was=people_edit.who;if(prog.owner){mkdir(prog_dir,0755);som_people_saved(prog_dir,prog.owner);}}
    return ok;
}
/* made anew with something else chosen; what was changed by hand before is let go */
static void som_people_remake(SomCreator *m,uint32_t seed,unsigned body,unsigned job,unsigned faction,unsigned age,const char *lines){
    char made[256];size_t n=0;const unsigned b=people_edit.picked;
    if(b&1u)n+=(size_t)snprintf(made+n,sizeof(made)-n,"seed %08x\n",(unsigned)seed);
    if(b&2u)n+=(size_t)snprintf(made+n,sizeof(made)-n,"body %s\n",cast.body[body].id);
    if(b&4u)n+=(size_t)snprintf(made+n,sizeof(made)-n,"job %s\n",cast.job[job].id);
    if((b&8u)&&faction<cast.factions)n+=(size_t)snprintf(made+n,sizeof(made)-n,"faction %s\n",cast.faction[faction].id);
    if(b&16u)n+=(size_t)snprintf(made+n,sizeof(made)-n,"age %s\n",som_age_names[age%SOM_AGES]);
    made[n]=0;const char *name=people_edit.who.name;char keep[16];snprintf(keep,sizeof(keep),"%s",name);
    som_char_resolve(&cast,&look_lib,people_edit.spec,made,&people_edit.who);
    if(lines)som_char_lines(&cast,lines,NULL,&people_edit.who);
    if(!people_edit.who.name[0])snprintf(people_edit.who.name,sizeof(people_edit.who.name),"%s",keep);
    som_people_put(m);
}
/* A profile's lines (a template, an imported file) onto whoever is open. */
static void som_people_apply(SomCreator *m,const char *lines){
    SomCharSpec s;memset(&s,0xFF,sizeof(s));s.seed=0;som_char_lines(&cast,lines,&s,NULL);
    const SomCharacter *p=&people_edit.who;const int human=cast.body[p->body].who<3u;
    if(!human)s.body=SOM_CC_NONE;                             /* a monster stays one; so does a walrus */
    if(s.body!=SOM_CC_NONE&&cast.body[s.body].who>2u)s.body=SOM_CC_NONE;
    if(s.seed)people_edit.picked|=1u;
    if(s.body!=SOM_CC_NONE)people_edit.picked|=2u;
    if(s.job!=SOM_CC_NONE)people_edit.picked|=4u;
    if(s.faction!=SOM_CC_NONE)people_edit.picked|=8u;
    if(s.age!=SOM_CC_NONE)people_edit.picked|=16u;
    som_people_remake(m,s.seed?s.seed:p->seed,s.body!=SOM_CC_NONE?s.body:p->body,s.job!=SOM_CC_NONE?s.job:p->job,s.faction!=SOM_CC_NONE?s.faction:p->faction,s.age!=SOM_CC_NONE?s.age:p->age,lines);
}
static void som_people_service(SomCreator *m){
    if(!m->active||!m->people)return;
    const unsigned ask=m->person_ask;const int d=m->person_dir;m->person_ask=0;
    if(!m->person_text[SOM_PR_WHO][0]){som_people_panel_text(m);}
    if(!ask)return;
    SomCharacter *p=&people_edit.who;
    if(ask-1u==SOM_PR_WHO){
        if(m->person){if(!som_people_accept(m)){som_creator_say(m,"NO ROOM FOR MORE CHANGES");return;}}
        else{const SomAppearance a=m->look;som_look_set(m->slot,&a);creator_class[m->slot]=m->cls;}
        const SomCharSpec was=people_edit.spec;const int person=m->person;
        som_people_list();
        unsigned at=m->slot;
        for(unsigned i=3;person&&i<people_edit.count;i++)if(people_edit.list[i].spec.key==was.key&&people_edit.list[i].spec.cls==was.cls)at=i;
        som_people_open(m,(at+(d>0?1u:people_edit.count-1u))%people_edit.count);m->row=0;return;
    }
    if(!m->person)return;
    som_people_take(m);
    unsigned body=p->body,job=p->job,faction=p->faction,age=p->age;uint32_t seed=p->seed;
    const unsigned up=d>0;
    switch(ask-1u){
    case SOM_PR_BODY:                                        /* its own picture, or a human body where the game draws a person */
        if(cast.body[body].who==SOM_BODY_BEAST||!backend_set_obj_own){som_creator_say(m,"ONLY THIS BODY");return;}
        for(unsigned i=0;i<cast.bodies;i++){body=(body+(up?1u:cast.bodies-1u))%cast.bodies;if(cast.body[body].who<3u||(cast.body[body].who==SOM_BODY_OWN&&cast.body[body].kind==people_edit.spec.kind))break;}
        people_edit.picked|=2u;break;
    case SOM_PR_JOB:job=(job+(up?1u:cast.jobs-1u))%cast.jobs;people_edit.picked|=4u;break;
    case SOM_PR_FACTION:faction=faction>=cast.factions?0u:(faction+(up?1u:cast.factions-1u))%cast.factions;people_edit.picked|=8u;break;
    case SOM_PR_AGE:age=(age+(up?1u:SOM_AGES-1u))%SOM_AGES;people_edit.picked|=16u;break;
    case SOM_PR_SEED:seed=som_look_rand(&m->seed)|1u;people_edit.picked|=1u;break;
    case SOM_PR_OUTFIT:people_edit.context=(people_edit.context+(up?1u:SOM_CT_COUNT-1u))%SOM_CT_COUNT;som_people_put(m);return;
    case SOM_PR_ALWAYS:p->outfit=(uint8_t)((p->outfit+(up?1u:(unsigned)SOM_CT_COUNT))%(SOM_CT_COUNT+1u));som_people_panel_text(m);return;
    case SOM_PR_TEMPLATE:people_edit.template_=(people_edit.template_+(up?1u:cast.presets-1u))%cast.presets;
        som_people_apply(m,cast.line+cast.preset[people_edit.template_].text);return;
    case SOM_PR_FORGET:people_edit.picked=0;break;
    default:return;
    }
    som_people_remake(m,seed,body,job,faction,age,NULL);
}
/* The panel's picture of somebody who is no hero, drawn by the renderer play uses. */
static void som_people_panel(SomCreator *m,unsigned width,unsigned height,size_t row,const char *move_name,unsigned view){
    static const unsigned order[4]={SOM_RIG_FRONT,SOM_RIG_RIGHT,SOM_RIG_BACK,SOM_RIG_LEFT};
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];static SomCharPicture out;
    const SomCBody *b=&cast.body[people_edit.who.body];const int all=m->facing==5u;const char *warning=NULL;
    som_creator_draw(m,overlay_frame,width,height,row,pixel_format,&look_lib,&head_pack,move_name,NULL);
    for(unsigned i=0;i<(all?4u:1u);i++){
        const unsigned v=all?order[i]:view;SomArtRom g;int l=0,t=0;const SomCharArt art=som_people_art();
        if(!som_people_rom(&g))return;
        const SomLookAnim *a=m->anim<look_anim_count?&look_anims[m->anim]:NULL;
        const unsigned move=a&&!a->attack?a->code:0u,kind=b->who<3u?b->who:people_edit.spec.kind,dir=v==SOM_RIG_BACK?0u:v==SOM_RIG_FRONT?1u:2u;
        SomArtStep st[256];unsigned n=som_art_script(&g,som_art_actor(&g,kind).ordinary,move,dir,st);
        if(g.bad||!n){g.bad=0;n=som_art_script(&g,som_art_actor(&g,kind).ordinary,0u,dir,st);warning="NOT A MOVE OF THIS BODY";}
        if(g.bad||!n)continue;
        unsigned k=m->paused?m->step%n:0u;
        if(!m->paused){unsigned total=0;for(unsigned z=0;z<n;z++)total+=st[z].ticks*4u;unsigned long c=frame_number%(total?total:1u);while(k+1u<n&&c>=st[k].ticks*4u){c-=st[k].ticks*4u;k++;}m->step=k;}
        SomArtPiece p[20];const unsigned pn=som_art_pieces(&g,kind,b->who<3u?0:-1,st[k].frame,st[k].flags^(v==SOM_RIG_LEFT?0x20u:0u),p);
        if(g.bad||!som_rig_canvas(&g,p,pn,img,&l,&t))continue;
        uint8_t pal[32];som_people_body_palette(&g,kind,pal);
        for(unsigned y=0;y<SOM_LOOK_PV;y++)for(unsigned x=0;x<SOM_LOOK_PV;x++)look_pv[y][x]=SOM_LOOK_PV_NONE;
        #define SOM_PP_DOT(px,py,q) do{const int x_=SOM_LOOK_PV_X+(px),y_=SOM_LOOK_PV_Y+(py);if(x_>=0&&y_>=0&&x_<SOM_LOOK_PV&&y_<SOM_LOOK_PV)look_pv[y_][x_]=som_overlay_color(1,(q)[0],(q)[1],(q)[2]);}while(0)
        if(b->who<3u){
            if(!som_char_human(&art,&m->look,b->who,(const uint8_t(*)[SOM_RIG_BOX])img,l,t,v,pal,0u,&out))continue;
            for(int y=0;y<(int)SOM_CHAR_BOX;y++)for(int x=0;x<(int)SOM_CHAR_BOX;x++)if(out.on[y][x])SOM_PP_DOT(x+out.left-l,y+out.top-t,out.rgb[y][x]);
        }else{
            static SomNpcFrame f;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){uint8_t q[3];som_look_pal_rgb(pal,img[y][x]&15u,q);SOM_PP_DOT(x,y,q);}
            if(b->who==SOM_BODY_BEAST)som_char_crest(&art,&m->look,v,&img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,&f);
            else{SomNpcPerson np;som_char_folk(&m->look,&np);som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,b->role,v,0u,&np,&look_lib,&f);}
            for(unsigned z=0;z<f.n;z++){const uint8_t q[3]={f.px[z].r,f.px[z].g,f.px[z].b};SOM_PP_DOT(f.px[z].x,f.px[z].y,q);}
        }
        #undef SOM_PP_DOT
        int x0=SOM_RIG_BOX,x1=-1,y1=0;
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){if(x<x0)x0=x;if(x>x1)x1=x;if(y>y1)y1=y;}
        if(all){const int gx=8+44*(int)(i%2u),gy=48+68*(int)(i/2u);som_look_preview_blit(width,height,row,SOM_LOOK_PV_X+(x0+x1+1)/2,SOM_LOOK_PV_Y+y1,gx+22,gy+50,1,gx,gy,gx+44,gy+66);}
        else som_look_preview_blit(width,height,row,SOM_LOOK_PV_X+(x0+x1+1)/2,SOM_LOOK_PV_Y+y1,52,m->zoom==2u?172:160,(int)m->zoom+1,8,48,96,184);
    }
    if(warning&&!m->message_frames)som_overlay_label(overlay_frame,width,height,row,pixel_format,warning,128,188,1,som_overlay_color(pixel_format,255,160,110));
    som_present(width,height,row);
}
/* EXPORT and IMPORT as JSON: som_looks/character-NAME.json, som_looks/import.json. 1: done, 0: failed, -1: nothing to import. */
static int som_people_export(SomCreator *m,char *path,size_t cap){
    static char text[16384];static SomCharacter p;
    if(m->person){som_people_take(m);p=people_edit.who;}
    else{                                                      /* a hero: the person, without the found clothes */
        static const char *const names[3]={"Randi","Primm","Popoi"};static const char *const body[3]={"human.man","human.woman","human.small"};
        memset(&p,0,sizeof(p));p.look=m->look;p.cls=SOM_PC_TEMPLATE;p.body=(uint8_t)som_cast_body(&cast,body[m->slot%3u]);p.job=p.faction=SOM_CC_NONE;p.age=SOM_AGE_YOUNG;
        snprintf(p.name,sizeof(p.name),"%s",names[m->slot%3u]);snprintf(p.id,sizeof(p.id),"hero.%u",m->slot%3u+1u);
    }
    char file[40];unsigned n=0;for(const char *c=p.id;*c&&n+1u<sizeof(file);c++)file[n++]=(char)(*c=='/'?'_':*c);file[n]=0;
    snprintf(path,cap,SOM_LOOK_DIR "/character-%s.json",file);
    const size_t size=som_cj_write(&cast,&p,text,sizeof(text));
    return size&&som_look_file_write(path,text,size);
}
static int som_people_import(SomCreator *m){
    static char text[16384],lines[8192];static SomCJ j;unsigned left=0;
    const size_t n=som_look_file(SOM_LOOK_DIR "/import.json",text,sizeof(text));
    if(!n)return -1;
    if(!som_cj_read(&j,text)||!som_cj_lines(&j,&look_lib,lines,sizeof(lines),&left)){fprintf(stderr,"[som-ai] CREATOR import.json: %s\n",j.error?j.error:"nothing in it");return 0;}
    if(left)fprintf(stderr,"[som-ai] CREATOR import.json: %u things this game does not have were left out\n",left);
    if(m->person)som_people_apply(m,lines);
    else{
        static SomCharacter p;memset(&p,0,sizeof(p));p.look=m->look;som_char_lines(&cast,lines,NULL,&p);
        som_gear_keep(&m->look,&p.look);m->look=p.look;
    }
    som_look_history_push(&m->history,&m->look);return 1;
}
/* Tests and scenes: people_* commands. */
static int som_people_command(const char *c){
    unsigned n=0;char a[24]="";const uint8_t *ram=som_live_wram();
    if(!som_cast_load())return 0;
    som_heads_load();som_look_load(0);
    if(!strcmp(c,"show")){
        for(unsigned slot=3;ram&&slot<12u;slot++){
            SomCharSpec s;uint8_t beast;if(!som_people_actor(ram,slot,&s,&beast))continue;
            const SomPerson *q=som_people_get(&s,som_people_context(&s));const SomCharacter *p=&q->who;uint32_t h=2166136261u;
            const uint8_t *b=(const uint8_t*)&q->look;for(size_t i=0;i<sizeof(q->look);i++)h=(h^b[i])*16777619u;
            fprintf(stderr,"[som-ai] PERSON slot %u %s id %s kind %02X body %s job %s side %s wears %s hair %s seed %08X look %08X%s\n",slot,p->name,p->id,s.kind,cast.body[p->body].id,
                    cast.job[p->job].id,p->faction<cast.factions?cast.faction[p->faction].id:"-",som_ct_names[som_char_wearing(p,q->context)],p->look.hair,(unsigned)p->seed,(unsigned)h,beast?" beast":"");
        }
        fprintf(stderr,"[som-ai] PEOPLE map %u: %u seen, %lu pictures kept, %lu made, %lu late, %lu not matched, lift %d, %lu pixels in %lu frames\n",people_map,people_count,
                people_stat.hits,people_stat.made,people_stat.late,people_stat.unmatched,people_stat.lift,people_stat.drawn,people_stat.frames);
        return 1;
    }
    if(sscanf(c,"wear_%23s",a)==1){const int i=som_look_name_index(som_ct_names,SOM_CT_COUNT,a);people_wear=(uint8_t)(i+1);return i>=0||!strcmp(a,"due");}
    if(sscanf(c,"open_%u",&n)==1){                             /* the creator, on the n-th of the list */
        if(!sprite_creator.active)return 0;
        som_people_list();if(n>=people_edit.count)return 0;
        som_people_open(&sprite_creator,n);return 1;
    }
    if(!strcmp(c,"on")||!strcmp(c,"off")){npc_looks_on=c[1]=='n';return 1;}
    if(!strcmp(c,"forget")){som_people_reset(&people);return 1;}
    if(!strcmp(c,"roundtrip")&&sprite_creator.active){         /* EXPORT, and the file back through IMPORT: nobody may look different */
        char path[300];static char text[16384];
        if(!som_people_export(&sprite_creator,path,sizeof(path)))return 0;
        SomAppearance was=sprite_creator.look;const size_t k=som_look_file(path,text,sizeof(text));
        if(!k||!som_look_file_write(SOM_LOOK_DIR "/import.json",text,k)||som_people_import(&sprite_creator)!=1)return 0;
        SomAppearance *const both[2]={&was,&sprite_creator.look};      /* a colour that is not set is no difference */
        for(unsigned w=0;w<2u;w++){
            for(unsigned i=0;i<SOM_LS_COUNT;i++)if(!both[w]->item[i].colour.set)memset(&both[w]->item[i].colour,0,sizeof(SomLookColour));
            for(unsigned i=0;i<SOM_LC_COUNT;i++)if(!both[w]->colour[i].set)memset(&both[w]->colour[i],0,sizeof(SomLookColour));
        }
        const int same=som_appearance_hash(&was)==som_appearance_hash(&sprite_creator.look);
        fprintf(stderr,"[som-ai] PEOPLE %s written and read back: %s\n",path,same?"the same":"DIFFERENT");
        for(unsigned i=0;!same&&i<SOM_LS_COUNT;i++)if(strcmp(was.item[i].id,sprite_creator.look.item[i].id)||was.item[i].side!=sprite_creator.look.item[i].side||memcmp(&was.item[i].colour,&sprite_creator.look.item[i].colour,sizeof(SomLookColour)))
            fprintf(stderr,"[som-ai] PEOPLE %s: %s side %u, read back %s side %u\n",som_look_slot_names[i],was.item[i].id,was.item[i].side,sprite_creator.look.item[i].id,sprite_creator.look.item[i].side);
        for(unsigned i=0;!same&&i<SOM_LC_COUNT;i++)if(memcmp(&was.colour[i],&sprite_creator.look.colour[i],sizeof(SomLookColour)))fprintf(stderr,"[som-ai] PEOPLE colour %s differs\n",som_look_channel_names[i]);
        return same;
    }
    if(sscanf(c,"rank_%u",&n)==1){for(unsigned i=0;i<general_count;i++)if(generals_live[i].slot>=0)generals[i].rank=n<1u?1u:n>SOM_GEN_MAX_RANK?SOM_GEN_MAX_RANK:n;return 1;}
    if(!strcmp(c,"print")){for(const char *p=people.text;*p;){const size_t k=strcspn(p,"\n");fprintf(stderr,"[som-ai] KEPT %.*s\n",(int)k,p);p+=k;if(*p)p++;}return 1;}
    return 0;
}
