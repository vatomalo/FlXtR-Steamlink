#ifndef FLXTR_SOM_WORLD_OBJECTS_H
#define FLXTR_SOM_WORLD_OBJECTS_H
/* World objects (Ultima VII-style interaction, phase 1): things that stand
 * on a map, take hits from the game's own weapon boxes, block the way, break
 * and remember it. Core-managed: no enemy or party slot is used, no map tile
 * is written. Pure functions over a WRAM image; the proxy owns one registry,
 * draws (som_destruction_fx.h) and saves it.
 *
 * Lifecycle: INTACT -> DAMAGED (durability lost) -> DESTROYED (collision
 * gone, contents released once, debris effect started; remains kept as a
 * record so the map stays as the player left it).
 *
 * Positions are world pixels of the object's foot centre on its map layer,
 * the same convention as hero +0x002/+0x004. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "som_env_interact.h"
#include "som_materials.h"
#include "som_object_catalogue.h"

#define SOM_OBJ_MAX 192u               /* registry slots (all maps; generated objects included) */
#define SOM_OBJ_ACTORS 12u             /* heroes E000-E400, objects E600-F600 */
#define SOM_OBJ_SHAKE 8u               /* frames a hit object shakes */
#define SOM_OBJ_NONE 0xFFu             /* no contents */
#define SOM_OBJ_FORMAT 3u              /* persistence version (1 and 2 still load) */
#define SOM_POP_KEYS 1024u             /* generated placements remembered (som_population.h) */

enum {SOM_OBJ_FREE,SOM_OBJ_INTACT,SOM_OBJ_DAMAGED,SOM_OBJ_DESTROYED};
/* Where an object is: exactly one of these at any time. */
enum {
    SOM_AT_GROUND,                   /* on its map at (x, y) */
    SOM_AT_HELD,                     /* in the hands of party member `holder` */
    SOM_AT_INSIDE,                   /* in container `parent` (an object id) */
    SOM_AT_FLYING,                   /* thrown, moving over its map */
    SOM_AT_PLACES
};
enum {SOM_OBJF_OPEN=1u,SOM_OBJF_LOCKED=2u,
      SOM_OBJF_LIT=4u,                 /* a light source that is burning */
      SOM_OBJF_SURFACE=8u};            /* resting on furniture: drawn over the native tiles */
#define SOM_OBJF_ALL 15u
typedef SomObjDef SomObjKind;        /* phase-1 name */

typedef struct {
    uint32_t id;                     /* stable, never reused */
    uint16_t map;
    uint8_t layer,kind,material,state;
    uint8_t durability,max_durability;
    uint8_t contents,released;       /* phase 1: consumable id (SOM_OBJ_NONE) given once on breaking */
    int32_t x,y;                     /* foot centre, world px (last place when held or inside) */
    uint8_t where,holder;            /* SOM_AT_*, party member when held */
    uint8_t item;                    /* native consumable id of a KIND_ITEM, else SOM_OBJ_NONE */
    uint8_t flags;                   /* SOM_OBJF_* */
    uint32_t parent;                 /* container id when inside */
    uint32_t owner;                  /* 0 unowned; who it belongs to, not who has it */
    uint32_t origin;                 /* 0 placed by hand; else the generated placement key */
    /* runtime only (not saved) */
    uint32_t last_attack[3];         /* per attacker: one hit per swing */
    unsigned long shake_until,broke_at;
    uint8_t hit_by;                  /* last attacker slot */
    int32_t fx,fy,fz,vx,vy,vz;       /* flight, 1/16 px; z is height above the ground */
    uint8_t thrower;                 /* party member who threw it */
} SomWorldObject;

typedef struct {
    SomWorldObject obj[SOM_OBJ_MAX];
    uint32_t next_id;
    int dirty;                       /* persistence needs a save */
    int32_t px[SOM_OBJ_ACTORS],py[SOM_OBJ_ACTORS];   /* actor positions before the frame */
    uint8_t pvalid[SOM_OBJ_ACTORS];
    /* Generated placements already made, whatever became of the object since
     * (eaten, broken, carried off): a key here is never generated again. */
    uint32_t placed[SOM_POP_KEYS];
    unsigned placed_count;
} SomWorld;
static inline int som_world_was_placed(const SomWorld *w,uint32_t key){
    for(unsigned i=0;i<w->placed_count;i++)if(w->placed[i]==key)return 1;
    return 0;
}
static inline int som_world_mark_placed(SomWorld *w,uint32_t key){
    if(!key||som_world_was_placed(w,key))return 1;
    if(w->placed_count>=SOM_POP_KEYS)return 0;
    w->placed[w->placed_count++]=key;w->dirty=1;return 1;
}

static inline unsigned som_world_spill(SomWorld *w,SomWorldObject *box);
static inline void som_world_init(SomWorld *w){memset(w,0,sizeof(*w));w->next_id=1u;}
static inline const SomObjKind *som_obj_kind(unsigned k){return som_obj_def(k);}
static inline int som_obj_live(const SomWorldObject *o){
    return o->state==SOM_OBJ_INTACT||o->state==SOM_OBJ_DAMAGED;
}
/* Live and standing on its map (the only place it can be hit or block). */
static inline int som_obj_on_ground(const SomWorldObject *o){
    return som_obj_live(o)&&o->where==SOM_AT_GROUND;
}
static inline uint32_t som_obj_caps(const SomWorldObject *o){return som_obj_def(o->kind)->caps;}

static inline SomWorldObject *som_world_find(SomWorld *w,uint32_t id){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)if(w->obj[i].state!=SOM_OBJ_FREE&&w->obj[i].id==id)return &w->obj[i];
    return NULL;
}

/* A new object; NULL when the registry is full or the kind is only planned. */
static inline SomWorldObject *som_world_spawn(SomWorld *w,unsigned kind,unsigned map,unsigned layer,
                                              int32_t x,int32_t y,unsigned contents){
    if(!som_obj_kind_playable(kind))return NULL;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state!=SOM_OBJ_FREE)continue;
        memset(o,0,sizeof(*o));
        const SomObjKind *k=som_obj_kind(kind);
        o->id=w->next_id++;o->map=(uint16_t)map;o->layer=(uint8_t)(layer?1u:0u);o->kind=(uint8_t)kind;
        o->material=k->material;o->state=SOM_OBJ_INTACT;
        o->durability=o->max_durability=k->durability?k->durability:som_material(k->material)->durability;
        if(!o->durability)o->durability=o->max_durability=1u;
        o->contents=(uint8_t)contents;o->x=x;o->y=y;
        o->where=SOM_AT_GROUND;o->item=SOM_OBJ_NONE;
        w->dirty=1;
        return o;
    }
    return NULL;
}
static inline int som_world_remove(SomWorld *w,uint32_t id){
    SomWorldObject *o=som_world_find(w,id);
    if(!o)return 0;
    memset(o,0,sizeof(*o));w->dirty=1;
    return 1;
}
/* Every object of one map back to new (debug: object_reset_map). */
static inline unsigned som_world_reset_map(SomWorld *w,unsigned map){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||o->map!=map)continue;
        if(o->where==SOM_AT_HELD||o->where==SOM_AT_FLYING)o->where=SOM_AT_GROUND;
        o->state=SOM_OBJ_INTACT;o->durability=o->max_durability;o->released=0;
        memset(o->last_attack,0,sizeof(o->last_attack));o->shake_until=o->broke_at=0;
        n++;
    }
    if(n)w->dirty=1;
    return n;
}

/* ---- hits ---- */
static inline int som_obj_hurt_overlap(const SomWorldObject *o,const SomEnvAttack *a){
    const SomObjKind *k=som_obj_kind(o->kind);
    if(a->layer!=o->layer)return 0;
    const int32_t ax0=a->x-(int32_t)a->w/2,ax1=a->x+(int32_t)(a->w+1u)/2;
    const int32_t ay0=a->y-(int32_t)a->h/2,ay1=a->y+(int32_t)(a->h+1u)/2;
    return ax0<o->x+k->body_w&&ax1>o->x-k->body_w&&ay0<o->y&&ay1>o->y-k->body_h;
}
enum {SOM_HIT_NONE,SOM_HIT_DAMAGED,SOM_HIT_DESTROYED,SOM_HIT_RESISTED};
/* Apply one attack to every live object of the map it overlaps (one hit
 * per attack id per object). `hits`: optional list of the objects hit,
 * `result` per hit; returns the count. */
static inline unsigned som_world_attack(SomWorld *w,unsigned map,const SomEnvAttack *a,unsigned long frame,
                                        SomWorldObject **hits,uint8_t *result,unsigned max){
    unsigned n=0;
    if(!a||a->attacker>2u)return 0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(!som_obj_on_ground(o)||o->map!=map||!(som_obj_caps(o)&SOM_OBJ_DESTRUCTIBLE)||
           !som_obj_hurt_overlap(o,a))continue;
        if(o->last_attack[a->attacker]==a->attack_id)continue;
        o->last_attack[a->attacker]=a->attack_id;
        o->hit_by=a->attacker;
        const unsigned dmg=som_material_damage(o->material,a->weapon_type,a->capabilities);
        uint8_t r;
        if(!dmg)r=SOM_HIT_RESISTED;
        else{
            o->shake_until=frame+SOM_OBJ_SHAKE;
            if(dmg>=o->durability){
                o->durability=0;o->state=SOM_OBJ_DESTROYED;o->broke_at=frame;r=SOM_HIT_DESTROYED;
                som_world_spill(w,o);
            }else{o->durability=(uint8_t)(o->durability-dmg);o->state=SOM_OBJ_DAMAGED;r=SOM_HIT_DAMAGED;}
            w->dirty=1;
        }
        if(n<max){if(hits)hits[n]=o;if(result)result[n]=r;}
        n++;
    }
    return n;
}

/* ---- collision: live objects push actors back out ---- */
static inline uint8_t *som_obj_actor(uint8_t *ram,unsigned k){
    return ram+0xE000u+0x200u*k;   /* k 0-2 heroes, 3-11 the objects at E600.. */
}
static inline int som_obj_foot_inside(const SomWorldObject *o,int32_t x,int32_t y){
    const SomObjKind *k=som_obj_kind(o->kind);
    return x>o->x-k->foot_w&&x<o->x+k->foot_w&&y>o->y-k->foot_up&&y<o->y+k->foot_down;
}
/* Before the frame: remember where every actor stands. */
static inline void som_world_before(SomWorld *w,const uint8_t *ram){
    for(unsigned k=0;k<SOM_OBJ_ACTORS;k++){
        const uint8_t *o=ram+0xE000u+0x200u*k;
        w->pvalid[k]=o[0]==1u;
        w->px[k]=(int32_t)som_env_u16(o+2u);w->py[k]=(int32_t)som_env_u16(o+4u);
    }
}
static inline int som_world_blocks(const SomWorld *w,unsigned map,unsigned layer,int32_t x,int32_t y){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(som_obj_on_ground(o)&&(som_obj_caps(o)&SOM_OBJ_SOLID)&&o->map==map&&o->layer==layer&&
           som_obj_foot_inside(o,x,y))return 1;
    }
    return 0;
}
/* After the frame: an actor whose feet moved into a live object goes back
 * along the blocked axis only, so it slides along the object like a wall.
 * Returns the number of actors held. */
static inline unsigned som_world_collide(SomWorld *w,uint8_t *ram,unsigned map){
    unsigned held=0;
    int any=0;
    for(unsigned i=0;i<SOM_OBJ_MAX&&!any;i++)
        any=som_obj_on_ground(&w->obj[i])&&(som_obj_caps(&w->obj[i])&SOM_OBJ_SOLID)&&w->obj[i].map==map;
    if(!any)return 0;
    for(unsigned k=0;k<SOM_OBJ_ACTORS;k++){
        uint8_t *o=som_obj_actor(ram,k);
        if(o[0]!=1u||!w->pvalid[k])continue;
        const unsigned layer=(o[0x00Bu]&0x80u)?1u:0u;
        const int32_t x=(int32_t)som_env_u16(o+2u),y=(int32_t)som_env_u16(o+4u);
        if(!som_world_blocks(w,map,layer,x,y))continue;
        const int32_t ox=w->px[k],oy=w->py[k];
        if(som_world_blocks(w,map,layer,ox,oy))continue;     /* was inside already: let it walk out */
        int32_t nx=ox,ny=oy;
        if(!som_world_blocks(w,map,layer,x,oy))nx=x;          /* keep the free axis */
        else if(!som_world_blocks(w,map,layer,ox,y))ny=y;
        o[2]=(uint8_t)nx;o[3]=(uint8_t)(nx>>8);o[4]=(uint8_t)ny;o[5]=(uint8_t)(ny>>8);
        held++;
    }
    return held;
}

/* ---- the barrel's picture: the game's own, from the ROM ----
 * Status 0x0400 (the Barrel item) draws a hero as this barrel: four 16x16
 * pieces (OAM tiles 0x144/0x146/0x148/0x14A, the last mirrored), whose
 * characters are stored plainly at DC:7B00-7C3F, ten 4bpp characters (only
 * colours 1-5 used). Measured 2026-12-02 by drawing the barrel in the real
 * frame loop and finding each VRAM character in the ROM. Colours: CGRAM
 * sprite palette 0, colours 1-5, while the game draws its barrel (they are
 * not one table in the ROM; five measured numbers, no art). */
#define SOM_BARREL_ROM 0xDC7B00u
#define SOM_BARREL_BYTES 320u
#define SOM_BARREL_FNV 0xE9ECBC9Fu      /* FNV-1a of those 320 bytes (Turbo ROM, measured) */
#define SOM_OBJ_ART_W 24
#define SOM_OBJ_ART_H 32
typedef struct {
    uint8_t px[SOM_OBJ_ART_H][SOM_OBJ_ART_W];   /* colour numbers, 0 clear */
    uint8_t rgb[16][3];
    uint8_t shade[16];                           /* 1 outline .. 5 highlight, for the material ramp */
    int bottom;                                  /* lowest opaque row */
    int top,left,right;                          /* opaque bounds (drawing skips the rest) */
    int ready;
} SomObjArt;
/* bottom row and opaque bounding box of a picture */
static inline void som_obj_art_bounds(SomObjArt *art){
    art->bottom=0;art->top=SOM_OBJ_ART_H;art->left=SOM_OBJ_ART_W;art->right=-1;
    for(int y=0;y<SOM_OBJ_ART_H;y++)for(int x=0;x<SOM_OBJ_ART_W;x++)if(art->px[y][x]){
        art->bottom=y;if(y<art->top)art->top=y;if(x<art->left)art->left=x;if(x>art->right)art->right=x;
    }
    if(art->right<0){art->top=0;art->left=0;art->right=-1;}
}
static const uint16_t som_barrel_cgram[5]={0x0C63,0x08C8,0x0CCC,0x294E,0x2DCF};
static inline uint32_t som_obj_fnv(const uint8_t *p,unsigned n){
    uint32_t h=2166136261u;
    for(unsigned i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}
/* chars: the 320 ROM bytes. expect: their FNV-1a (0 skips the check). */
static inline int som_obj_art_barrel(SomObjArt *art,const uint8_t *chars,uint32_t expect){
    memset(art,0,sizeof(*art));
    if(!chars||(expect&&som_obj_fnv(chars,SOM_BARREL_BYTES)!=expect))return 0;
    /* 8 x 8 cells, rows of three: character number and mirror flag */
    static const uint8_t layout[4][3][2]={{{0,0},{1,0},{4,0}},{{2,0},{3,0},{5,0}},
                                          {{6,0},{7,0},{6,1}},{{8,0},{9,0},{8,1}}};
    for(int r=0;r<4;r++)for(int c=0;c<3;c++){
        const int flip=layout[r][c][1];
        const uint8_t *q=chars+32u*layout[r][c][0];
        for(int y=0;y<8;y++)for(int x=0;x<8;x++){
            const int bit=7-x;
            const unsigned v=((q[2*y]>>bit)&1u)|((q[2*y+1]>>bit)&1u)<<1|
                             ((q[16+2*y]>>bit)&1u)<<2|((q[17+2*y]>>bit)&1u)<<3;
            art->px[r*8+y][c*8+(flip?7-x:x)]=(uint8_t)v;
        }
    }
    for(unsigned i=0;i<5u;i++){
        const uint16_t v=som_barrel_cgram[i];
        const unsigned r=v&31u,g=(v>>5)&31u,b=(v>>10)&31u;
        art->rgb[i+1u][0]=(uint8_t)(r<<3|r>>2);art->rgb[i+1u][1]=(uint8_t)(g<<3|g>>2);
        art->rgb[i+1u][2]=(uint8_t)(b<<3|b>>2);
    }
    for(unsigned i=0;i<16u;i++)art->shade[i]=(uint8_t)(i<=5u?i:5u);
    som_obj_art_bounds(art);
    art->ready=1;
    return 1;
}

/* ---- containment ---- */
/* Whether `inner` is `outer` or (transitively) inside it. Bounded: a chain
 * longer than the registry is a cycle and counts as inside. */
static inline int som_world_within(SomWorld *w,uint32_t inner,uint32_t outer){
    uint32_t id=inner;
    for(unsigned depth=0;depth<=SOM_OBJ_MAX;depth++){
        if(id==outer)return 1;
        const SomWorldObject *o=som_world_find(w,id);
        if(!o||o->where!=SOM_AT_INSIDE)return 0;
        id=o->parent;
    }
    return 1;
}
static inline unsigned som_world_children(SomWorld *w,uint32_t container){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        n+=o->state!=SOM_OBJ_FREE&&o->where==SOM_AT_INSIDE&&o->parent==container;
    }
    return n;
}
/* A broken container lets everything inside fall to the ground around it,
 * on its map. Each child changes place once (it is no longer inside), so
 * nothing is released twice. Returns how many fell out. */
static inline unsigned som_world_spill(SomWorld *w,SomWorldObject *box){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||o->where!=SOM_AT_INSIDE||o->parent!=box->id)continue;
        static const int8_t ox[6]={-10,10,0,-14,14,0},oy[6]={4,4,10,-2,-2,-6};
        o->where=SOM_AT_GROUND;o->parent=0;o->map=box->map;o->layer=box->layer;
        o->x=box->x+ox[n%6u];o->y=box->y+oy[n%6u];
        n++;
    }
    if(n)w->dirty=1;
    return n;
}
/* After loading: fix whatever no longer holds together (a parent gone, a
 * cycle, a flight interrupted). Never drops an object. */
static inline void som_world_repair(SomWorld *w){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        if(o->where==SOM_AT_FLYING)o->where=SOM_AT_GROUND;
        if(o->where==SOM_AT_HELD&&o->holder>2u)o->where=SOM_AT_GROUND;
        if(o->where==SOM_AT_INSIDE){
            const SomWorldObject *p=som_world_find(w,o->parent);
            if(!p||p->id==o->id||!(som_obj_caps(p)&SOM_OBJ_CONTAINER)||som_world_within(w,p->id,o->id)||
               p->state==SOM_OBJ_DESTROYED){
                o->where=SOM_AT_GROUND;o->parent=0;
                if(p){o->map=p->map;o->layer=p->layer;o->x=p->x;o->y=p->y+6;}
            }
        }
        if(o->where!=SOM_AT_INSIDE)o->parent=0;
    }
}

/* ---- persistence: text, versioned, one line per object ----
 *   SOMWORLD <format> <next_id>
 *   <id> <map> <layer> <kind> <material> <state> <durability> <max> <contents> <released> <x> <y>
 *        <where> <holder> <item> <flags> <parent> <owner>          (format 2)
 *        <origin>                                                  (format 3)
 *   then "P <key> <key> ..." lines: the generated placements already made.
 * Format 1 lines (the first twelve numbers) still load: a phase-1 barrel on
 * the ground. Runtime fields (shake, last attack, flight) are not saved. */
static inline size_t som_world_save_text(const SomWorld *w,char *out,size_t cap){
    size_t n=0;
    int k=snprintf(out,cap,"SOMWORLD %u %lu\n",SOM_OBJ_FORMAT,(unsigned long)w->next_id);
    if(k<0||(size_t)k>=cap)return 0;
    n=(size_t)k;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        const unsigned where=o->where==SOM_AT_FLYING?SOM_AT_GROUND:o->where;
        k=snprintf(out+n,cap-n,"%lu %u %u %u %u %u %u %u %u %u %ld %ld %u %u %u %u %lu %lu %lu\n",(unsigned long)o->id,
                   (unsigned)o->map,(unsigned)o->layer,(unsigned)o->kind,(unsigned)o->material,
                   (unsigned)o->state,(unsigned)o->durability,(unsigned)o->max_durability,
                   (unsigned)o->contents,(unsigned)o->released,(long)o->x,(long)o->y,
                   where,(unsigned)o->holder,(unsigned)o->item,(unsigned)o->flags,
                   (unsigned long)o->parent,(unsigned long)o->owner,(unsigned long)o->origin);
        if(k<0||(size_t)k>=cap-n)return 0;
        n+=(size_t)k;
    }
    for(unsigned i=0;i<w->placed_count;i+=16u){
        k=snprintf(out+n,cap-n,"P");
        if(k<0||(size_t)k>=cap-n)return 0;
        n+=(size_t)k;
        for(unsigned j=i;j<w->placed_count&&j<i+16u;j++){
            k=snprintf(out+n,cap-n," %lu",(unsigned long)w->placed[j]);
            if(k<0||(size_t)k>=cap-n)return 0;
            n+=(size_t)k;
        }
        if(cap-n<2u)return 0;
        out[n++]='\n';out[n]=0;
    }
    return n;
}
/* Returns 1 on a readable file (unknown later formats are refused: 0, and
 * the registry is left empty rather than half-read). */
static inline int som_world_load_text(SomWorld *w,const char *text){
    som_world_init(w);
    if(!text)return 0;
    unsigned format=0;unsigned long next=0;int used=0;
    if(sscanf(text,"SOMWORLD %u %lu%n",&format,&next,&used)!=2||format<1u||format>SOM_OBJ_FORMAT)return 0;
    const char *p=text+used;
    unsigned slot=0;
    while(*p){
        unsigned long id,parent=0,owner=0,origin=0;unsigned map,layer,kind,mat,state,dur,max,cont,rel;long x,y;int len=0;
        unsigned where=SOM_AT_GROUND,holder=0,item=SOM_OBJ_NONE,flags=0;
        while(*p=='\n'||*p=='\r')p++;
        if(!*p)break;
        if(*p=='P'){                                      /* generated placements made */
            p++;
            for(;;){
                while(*p==' ')p++;
                if(*p<'0'||*p>'9')break;
                const unsigned long key=strtoul(p,(char**)&p,10);
                som_world_mark_placed(w,(uint32_t)key);
            }
            while(*p&&*p!='\n')p++;
            continue;
        }
        char line[256];                                   /* one line: sscanf must not run on */
        size_t ll=0;
        while(p[ll]&&p[ll]!='\n'&&ll<sizeof(line)-1u){line[ll]=p[ll];ll++;}
        line[ll]=0;
        const int got=sscanf(line,"%lu %u %u %u %u %u %u %u %u %u %ld %ld %u %u %u %u %lu %lu %lu%n",&id,&map,&layer,&kind,
                             &mat,&state,&dur,&max,&cont,&rel,&x,&y,&where,&holder,&item,&flags,&parent,&owner,&origin,&len);
        const int whole=got==12||(format==2u&&got==18)||(format>=3u&&got==19);
        if(got==12){where=SOM_AT_GROUND;holder=0;item=SOM_OBJ_NONE;flags=0;parent=0;owner=0;}
        if(slot<SOM_OBJ_MAX&&whole&&id&&som_obj_kind_playable(kind)&&mat<SOM_MATERIAL_COUNT&&
           state>=SOM_OBJ_INTACT&&state<=SOM_OBJ_DESTROYED&&map<0x400u&&dur<=max&&max<=255u&&
           where<SOM_AT_PLACES&&holder<=2u&&(item==SOM_OBJ_NONE||item<SOM_NATIVE_ITEMS)&&flags<=SOM_OBJF_ALL&&
           (kind!=SOM_OBJ_KIND_ITEM||item<SOM_NATIVE_ITEMS)&&!som_world_find(w,(uint32_t)id)){
            SomWorldObject *o=&w->obj[slot++];
            memset(o,0,sizeof(*o));
            o->id=(uint32_t)id;o->map=(uint16_t)map;o->layer=(uint8_t)(layer?1u:0u);o->kind=(uint8_t)kind;
            o->material=(uint8_t)mat;o->state=(uint8_t)state;o->durability=(uint8_t)dur;
            o->max_durability=(uint8_t)max;o->contents=(uint8_t)cont;o->released=(uint8_t)(rel?1u:0u);
            o->x=(int32_t)x;o->y=(int32_t)y;
            o->where=(uint8_t)where;o->holder=(uint8_t)holder;o->item=(uint8_t)item;o->flags=(uint8_t)flags;
            o->parent=(uint32_t)parent;o->owner=(uint32_t)owner;o->origin=(uint32_t)origin;
            if(o->id>=next)next=o->id+1ul;
        }
        while(*p&&*p!='\n')p++;
    }
    w->next_id=(uint32_t)(next?next:1ul);
    som_world_repair(w);
    return 1;
}
#endif
