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
#include "som_world_space.h"

#define SOM_OBJ_MAX 192u               /* active slots: the loaded map, plus what the party carries */
#define SOM_OBJ_ACTORS 12u             /* heroes E000-E400, objects E600-F600 */
#define SOM_OBJ_SHAKE 8u               /* frames a hit object shakes */
#define SOM_OBJ_NONE 0xFFu             /* no contents */
#define SOM_OBJ_FORMAT 4u              /* persistence version (1-3 still load: som_world_store.h) */
#define SOM_POP_KEYS 8192u             /* placement-key set capacity (open addressing) */
#define SOM_POP_KEYS_FULL 6144u        /* refuse new keys beyond this (75 % load) */
#define SOM_WORLD_RECORDS 4096u        /* archived objects of every other map */
#define SOM_OBJ_GEN_ID 0x80000000u     /* ids >= this: generated (derived from the placement key) */
#define SOM_OBJ_REMAINS 40ul           /* frames a destroyed object stays for its debris (>= SOM_FX_FRAMES) */
#define SOM_OBJ_COORD_MAX 0x3FFF       /* largest valid world coordinate (maps are <= 2048 px) */
#define SOM_POP_SEED_DEFAULT 0x5EED0001u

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
    uint32_t id;                     /* stable, never reused (manual < SOM_OBJ_GEN_ID <= generated) */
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
    /* An enemy's telekinesis (Wave E Mentalist). Its logical owner (the
     * general and its monster slot) is the proxy's cast record, never the
     * hero-only holder/thrower fields. */
    uint8_t lifted;                  /* held up in the air (where = FLYING): the proxy moves it, no flight step */
    uint8_t foe;                     /* in flight from an enemy: it strikes heroes, not monsters */
    uint8_t undrawn;                 /* on screen but not drawn last frame (rendering only: it still blocks;
                                      * only decorative, non-solid objects are ever left undrawn) */
    uint8_t ignore;                  /* a caller's temporary: left out of its own collision test */
} SomWorldObject;

/* An object of a map that is not loaded: only what persists, 32 bytes.
 * Archived objects cost nothing per frame; they come back to active slots
 * when their map loads (som_world_enter_map). Invariant: `map` is the map
 * of the object's outermost container, so a map's records are found by
 * `map` alone. */
typedef struct {
    uint32_t id,parent,owner,origin;
    uint16_t map;
    int16_t x,y;
    uint8_t layer,kind,material,state,durability,max_durability,contents,released;
    uint8_t where,item,flags,pad;
} SomWorldRecord;

typedef struct {
    SomWorldObject obj[SOM_OBJ_MAX];
    uint32_t next_id;                /* next manual id (< SOM_OBJ_GEN_ID) */
    int dirty;                       /* persistence needs a save */
    uint32_t gen;                    /* bumped on every change (som_world_touch): index, saves */
    int32_t px[SOM_OBJ_ACTORS],py[SOM_OBJ_ACTORS];   /* actor positions before the frame */
    uint8_t pvalid[SOM_OBJ_ACTORS];
    /* Generated placements already decided (made or rolled out), whatever
     * became of the object since (eaten, broken, carried off): a key here is
     * never generated again. This is also the compact record of a destroyed
     * generated object: its slot is freed, its key stays. Open addressing,
     * 0 = empty (keys are odd). */
    uint32_t placed[SOM_POP_KEYS];
    unsigned placed_count;
    /* Objects of maps that are not loaded. */
    SomWorldRecord archive[SOM_WORLD_RECORDS];
    unsigned archived;
    unsigned active_map;             /* map whose objects hold the active slots (0xFFFF none) */
    /* Identity of the world: which ROM, which population seed, which save
     * it belongs to (0 before the first save: a new game). */
    uint64_t rom,owner;
    uint32_t seed;
    unsigned long compacted;         /* destroyed objects reduced to their key (stats) */
    SomWorldSpace space;
} SomWorld;
static inline void som_world_touch(SomWorld *w){w->dirty=1;w->gen++;}
static inline unsigned som_world_key_slot(uint32_t key){
    uint32_t h=key*0x9E3779B1u;
    return (h^(h>>15))&(SOM_POP_KEYS-1u);
}
static inline int som_world_was_placed(const SomWorld *w,uint32_t key){
    if(!key)return 0;
    for(unsigned i=som_world_key_slot(key),n=0;n<SOM_POP_KEYS;n++,i=(i+1u)&(SOM_POP_KEYS-1u)){
        if(w->placed[i]==key)return 1;
        if(!w->placed[i])return 0;
    }
    return 0;
}
static inline int som_world_mark_placed(SomWorld *w,uint32_t key){
    if(!key)return 1;
    for(unsigned i=som_world_key_slot(key),n=0;n<SOM_POP_KEYS;n++,i=(i+1u)&(SOM_POP_KEYS-1u)){
        if(w->placed[i]==key)return 1;
        if(!w->placed[i]){
            if(w->placed_count>=SOM_POP_KEYS_FULL)return 0;
            w->placed[i]=key;w->placed_count++;som_world_touch(w);return 1;
        }
    }
    return 0;
}
/* Every key, in slot order (persistence, tests): calls fn for each. */
#define SOM_WORLD_EACH_KEY(w,k) for(unsigned k##_i=0;k##_i<SOM_POP_KEYS;k##_i++)if(((k)=(w)->placed[k##_i])!=0u)
static inline void som_world_forget_key(SomWorld *w,uint32_t key){
    /* remove and re-insert the rest of the probe run */
    unsigned i=som_world_key_slot(key),n=0;
    for(;n<SOM_POP_KEYS&&w->placed[i]!=key;n++,i=(i+1u)&(SOM_POP_KEYS-1u))if(!w->placed[i])return;
    if(n>=SOM_POP_KEYS)return;
    w->placed[i]=0;w->placed_count--;
    for(unsigned j=(i+1u)&(SOM_POP_KEYS-1u);w->placed[j];j=(j+1u)&(SOM_POP_KEYS-1u)){
        const uint32_t k=w->placed[j];w->placed[j]=0;w->placed_count--;
        som_world_mark_placed(w,k);
    }
    som_world_touch(w);
}

static inline unsigned som_world_spill(SomWorld *w,SomWorldObject *box);
static inline void som_world_init(SomWorld *w){
    memset(w,0,sizeof(*w));w->next_id=1u;w->active_map=0xFFFFu;w->seed=SOM_POP_SEED_DEFAULT;
    som_space_reset(&w->space);
}
static inline const SomObjKind *som_obj_kind(unsigned k){return som_obj_def(k);}
static inline int som_obj_live(const SomWorldObject *o){
    return o->state==SOM_OBJ_INTACT||o->state==SOM_OBJ_DAMAGED;
}
/* Live and standing on its map (the only place it can be hit or block). */
static inline int som_obj_on_ground(const SomWorldObject *o){
    return som_obj_live(o)&&o->where==SOM_AT_GROUND;
}
static inline uint32_t som_obj_caps(const SomWorldObject *o){return som_obj_def(o->kind)->caps;}

/* An active object by id (the loaded map and what the party carries). */
static inline SomWorldObject *som_world_find(SomWorld *w,uint32_t id){
    if(!id)return NULL;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)if(w->obj[i].state!=SOM_OBJ_FREE&&w->obj[i].id==id)return &w->obj[i];
    return NULL;
}
static inline SomWorldRecord *som_world_find_record(SomWorld *w,uint32_t id){
    if(!id)return NULL;
    for(unsigned i=0;i<w->archived;i++)if(w->archive[i].id==id)return &w->archive[i];
    return NULL;
}
static inline int som_world_id_used(SomWorld *w,uint32_t id){
    return som_world_find(w,id)||som_world_find_record(w,id);
}
static inline unsigned som_world_active_count(const SomWorld *w){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)n+=w->obj[i].state!=SOM_OBJ_FREE;
    return n;
}

/* A new object; NULL when the active slots are full or the kind is only
 * planned. `key` 0: placed by hand, id from the manual counter; else a
 * generated placement key, and the id is derived from it (the same key
 * gives the same id in every run; a clash with an existing id, about one in
 * two billion, takes the next free one). */
static inline SomWorldObject *som_world_spawn_keyed(SomWorld *w,unsigned kind,unsigned map,unsigned layer,
                                                    int32_t x,int32_t y,unsigned contents,uint32_t key){
    if(!som_obj_kind_playable(kind))return NULL;
    if(x<0||y<0||x>SOM_OBJ_COORD_MAX||y>SOM_OBJ_COORD_MAX)return NULL;
    if(!key&&w->next_id>=SOM_OBJ_GEN_ID)return NULL;              /* manual ids used up */
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state!=SOM_OBJ_FREE)continue;
        uint32_t id;
        if(key){
            id=SOM_OBJ_GEN_ID|(key>>1);
            for(unsigned probe=0;som_world_id_used(w,id)&&probe<64u;probe++)
                id=SOM_OBJ_GEN_ID|((id+1u)&~SOM_OBJ_GEN_ID);
            if(som_world_id_used(w,id))return NULL;
        }else id=w->next_id++;
        memset(o,0,sizeof(*o));
        const SomObjKind *k=som_obj_kind(kind);
        o->id=id;o->map=(uint16_t)map;o->layer=(uint8_t)(layer?1u:0u);o->kind=(uint8_t)kind;
        o->material=k->material;o->state=SOM_OBJ_INTACT;
        o->durability=o->max_durability=k->durability?k->durability:som_material(k->material)->durability;
        if(!o->durability)o->durability=o->max_durability=1u;
        o->contents=(uint8_t)contents;o->x=x;o->y=y;
        o->where=SOM_AT_GROUND;o->item=SOM_OBJ_NONE;o->origin=key;
        som_world_touch(w);
        return o;
    }
    return NULL;
}
static inline SomWorldObject *som_world_spawn(SomWorld *w,unsigned kind,unsigned map,unsigned layer,
                                              int32_t x,int32_t y,unsigned contents){
    return som_world_spawn_keyed(w,kind,map,layer,x,y,contents,0u);
}
static inline int som_world_remove(SomWorld *w,uint32_t id){
    SomWorldObject *o=som_world_find(w,id);
    if(o){memset(o,0,sizeof(*o));som_world_touch(w);return 1;}
    SomWorldRecord *r=som_world_find_record(w,id);
    if(!r)return 0;
    *r=w->archive[--w->archived];som_world_touch(w);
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
    if(n)som_world_touch(w);
    return n;
}

/* ---- the spatial index (som_world_space.h) ---- */
static inline void som_world_index(SomWorld *w,unsigned map){
    SomWorldSpace *s=&w->space;
    if(s->valid&&s->gen==w->gen&&s->map==map)return;
    som_space_clear(s);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||o->where!=SOM_AT_GROUND||o->map!=map)continue;
        som_space_file(s,i,o->x,o->y);
    }
    s->map=map;s->gen=w->gen;s->valid=1;s->builds++;
}
/* Visit the ground objects of `map` whose foot point lies within the box
 * (x0,y0)-(x1,y1) widened by SOM_SPACE_REACH. fn returns nonzero to stop. */
typedef int (*SomWorldVisit)(void *ctx,SomWorldObject *o);
static inline int som_world_near(SomWorld *w,unsigned map,int32_t x0,int32_t y0,int32_t x1,int32_t y1,
                                 SomWorldVisit fn,void *ctx){
    som_world_index(w,map);
    w->space.queries++;
    const SomSpaceRange r=som_space_range(x0,y0,x1,y1);
    for(unsigned cy=r.y0;cy<=r.y1;cy++)for(unsigned cx=r.x0;cx<=r.x1;cx++)
        for(int16_t k=w->space.head[cy*SOM_SPACE_DIM+cx];k!=SOM_SPACE_NIL;k=w->space.next[k])
            if(fn(ctx,&w->obj[k]))return 1;
    return 0;
}
/* Collect into ids (nearest first is up to the caller): up to max slots. */
typedef struct {SomWorldObject **out;unsigned n,max;} SomWorldList;
static inline int som_world_list_add(void *ctx,SomWorldObject *o){
    SomWorldList *l=(SomWorldList*)ctx;
    if(l->n<l->max)l->out[l->n]=o;
    l->n++;
    return 0;
}
/* Ground objects of `map` near a box: fills `out` (up to max), returns how many there are. */
static inline unsigned som_world_gather(SomWorld *w,unsigned map,int32_t x0,int32_t y0,int32_t x1,int32_t y1,
                                        SomWorldObject **out,unsigned max){
    SomWorldList l={out,0,max};
    som_world_near(w,map,x0,y0,x1,y1,som_world_list_add,&l);
    return l.n;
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
#define SOM_WORLD_NEAR_MAX 64u
/* Apply one attack to every live object of the map it overlaps (one hit
 * per attack id per object). `hits`: optional list of the objects hit,
 * `result` per hit; returns the count. Only objects near the box are
 * tested (spatial index). */
static inline unsigned som_world_attack(SomWorld *w,unsigned map,const SomEnvAttack *a,unsigned long frame,
                                        SomWorldObject **hits,uint8_t *result,unsigned max){
    unsigned n=0;
    if(!a||a->attacker>2u)return 0;
    SomWorldObject *near[SOM_WORLD_NEAR_MAX];
    const int32_t hw=(int32_t)a->w/2+1,hh=(int32_t)a->h/2+1;
    unsigned cand=som_world_gather(w,map,a->x-hw,a->y-hh,a->x+hw,a->y+hh,near,SOM_WORLD_NEAR_MAX);
    if(cand>SOM_WORLD_NEAR_MAX)cand=SOM_WORLD_NEAR_MAX;
    int changed=0;
    for(unsigned i=0;i<cand;i++){
        SomWorldObject *o=near[i];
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
            changed=1;
        }
        if(n<max){if(hits)hits[n]=o;if(result)result[n]=r;}
        n++;
    }
    if(changed)som_world_touch(w);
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
typedef struct {unsigned layer;int32_t x,y;} SomWorldPoint;
static inline int som_world_blocks_visit(void *ctx,SomWorldObject *o){
    const SomWorldPoint *p=(const SomWorldPoint*)ctx;
    /* physics never depends on what was drawn (Wave F, spec 22) */
    return som_obj_live(o)&&!o->ignore&&(som_obj_caps(o)&SOM_OBJ_SOLID)&&o->layer==p->layer&&
           som_obj_foot_inside(o,p->x,p->y);
}
static inline int som_world_blocks(SomWorld *w,unsigned map,unsigned layer,int32_t x,int32_t y){
    SomWorldPoint p={layer,x,y};
    return som_world_near(w,map,x,y,x,y,som_world_blocks_visit,&p);
}
/* Any solid object across the segment (x0,y0)-(x1,y1), tested at every
 * pixel (swept: a fast actor cannot pass through an object between frames).
 * *bx,*by: the last free point before it (the start when the start is
 * already blocked). */
static inline int som_world_sweep(SomWorld *w,unsigned map,unsigned layer,int32_t x0,int32_t y0,
                                  int32_t x1,int32_t y1,int32_t *bx,int32_t *by){
    const int32_t dx=x1-x0,dy=y1-y0;
    const int32_t steps=(dx<0?-dx:dx)>(dy<0?-dy:dy)?(dx<0?-dx:dx):(dy<0?-dy:dy);
    int32_t lx=x0,ly=y0;
    for(int32_t i=1;i<=steps;i++){
        const int32_t x=x0+dx*i/steps,y=y0+dy*i/steps;
        if(som_world_blocks(w,map,layer,x,y)){if(bx)*bx=lx;if(by)*by=ly;return 1;}
        lx=x;ly=y;
    }
    if(bx)*bx=x1;
    if(by)*by=y1;
    return 0;
}
/* After the frame: an actor whose feet moved into (or through) a live
 * object goes back along the blocked axis only, so it slides along the
 * object like a wall. The path is swept, so a dash, a knockback or a
 * Kawarimi that jumps across an object is caught too. Returns the number
 * of actors held. */
#define SOM_WORLD_SWEEP_MAX 96      /* longer moves are teleports (map changes, warps): not swept */
static inline unsigned som_world_collide(SomWorld *w,uint8_t *ram,unsigned map){
    unsigned held=0;
    som_world_index(w,map);
    if(!w->space.filed)return 0;
    for(unsigned k=0;k<SOM_OBJ_ACTORS;k++){
        uint8_t *o=som_obj_actor(ram,k);
        if(o[0]!=1u||!w->pvalid[k])continue;
        const unsigned layer=(o[0x00Bu]&0x80u)?1u:0u;
        const int32_t x=(int32_t)som_env_u16(o+2u),y=(int32_t)som_env_u16(o+4u);
        const int32_t ox=w->px[k],oy=w->py[k];
        const int32_t mdx=x-ox,mdy=y-oy;
        const int far=(mdx<0?-mdx:mdx)+(mdy<0?-mdy:mdy)>SOM_WORLD_SWEEP_MAX;
        {   /* nothing solid anywhere near the move: nothing to test */
            const int32_t bx0=ox<x?ox:x,bx1=ox<x?x:ox,by0=oy<y?oy:y,by1=oy<y?y:oy;
            SomWorldObject *any[1];
            if(!som_world_gather(w,map,bx0,by0,bx1,by1,any,1))continue;
        }
        if(som_world_blocks(w,map,layer,ox,oy))continue;     /* was inside already: let it walk out */
        /* far: a warp, only the end point counts; near: every pixel of the path */
#define SOM_WORLD_PATH_BLOCKED(x1,y1) (far?som_world_blocks(w,map,layer,(x1),(y1)):\
                                       som_world_sweep(w,map,layer,ox,oy,(x1),(y1),NULL,NULL))
        if(!SOM_WORLD_PATH_BLOCKED(x,y))continue;
        int32_t nx=ox,ny=oy;
        if(!SOM_WORLD_PATH_BLOCKED(x,oy))nx=x;               /* keep the free axis */
        else if(!SOM_WORLD_PATH_BLOCKED(ox,y))ny=y;
#undef SOM_WORLD_PATH_BLOCKED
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

static inline void som_world_pack(const SomWorldObject *o,SomWorldRecord *r){
    memset(r,0,sizeof(*r));
    r->id=o->id;r->parent=o->parent;r->owner=o->owner;r->origin=o->origin;
    r->map=o->map;r->x=(int16_t)o->x;r->y=(int16_t)o->y;
    r->layer=o->layer;r->kind=o->kind;r->material=o->material;r->state=o->state;
    r->durability=o->durability;r->max_durability=o->max_durability;r->contents=o->contents;r->released=o->released;
    r->where=(uint8_t)(o->where==SOM_AT_FLYING?SOM_AT_GROUND:o->where);r->item=o->item;r->flags=o->flags;
}
static inline void som_world_unpack(const SomWorldRecord *r,SomWorldObject *o){
    memset(o,0,sizeof(*o));
    o->id=r->id;o->parent=r->parent;o->owner=r->owner;o->origin=r->origin;
    o->map=r->map;o->x=r->x;o->y=r->y;
    o->layer=r->layer;o->kind=r->kind;o->material=r->material;o->state=r->state;
    o->durability=r->durability;o->max_durability=r->max_durability;o->contents=r->contents;o->released=r->released;
    o->where=r->where;o->item=r->item;o->flags=r->flags;
}
static inline int som_world_lookup(SomWorld *w,uint32_t id,SomWorldObject *out){
    const SomWorldObject *o=som_world_find(w,id);
    if(o){*out=*o;return 1;}
    const SomWorldRecord *r=som_world_find_record(w,id);
    if(r){som_world_unpack(r,out);return 1;}
    return 0;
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
    if(n)som_world_touch(w);
    return n;
}
/* Any object, active or archived, by id: a copy in *out. */
static inline int som_world_lookup(SomWorld *w,uint32_t id,SomWorldObject *out);
/* After loading: fix whatever no longer holds together (a parent gone, a
 * cycle, a flight interrupted), in the active slots and the archive alike.
 * Never drops an object. */
static inline void som_world_repair_one(SomWorld *w,SomWorldObject *o){
    if(o->where==SOM_AT_FLYING)o->where=SOM_AT_GROUND;
    if(o->where==SOM_AT_HELD&&o->holder>2u)o->where=SOM_AT_GROUND;
    if(o->where==SOM_AT_INSIDE){
        SomWorldObject p;
        const int have=som_world_lookup(w,o->parent,&p);
        int cycle=0;
        if(have){                                   /* walk up: meeting o again is a cycle */
            SomWorldObject q=p;unsigned depth=0;
            while(q.where==SOM_AT_INSIDE){
                if(q.parent==o->id||++depth>SOM_OBJ_MAX+SOM_WORLD_RECORDS){cycle=1;break;}
                if(!som_world_lookup(w,q.parent,&q))break;
            }
        }
        if(!have||p.id==o->id||!(som_obj_caps(&p)&SOM_OBJ_CONTAINER)||cycle||p.state==SOM_OBJ_DESTROYED){
            o->where=SOM_AT_GROUND;o->parent=0;
            if(have){o->map=p.map;o->layer=p.layer;o->x=p.x;o->y=p.y+6;}
        }
    }
    if(o->where!=SOM_AT_INSIDE)o->parent=0;
}
static inline void som_world_repair(SomWorld *w){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)
        if(w->obj[i].state!=SOM_OBJ_FREE)som_world_repair_one(w,&w->obj[i]);
    for(unsigned i=0;i<w->archived;i++){
        SomWorldObject o;som_world_unpack(&w->archive[i],&o);
        som_world_repair_one(w,&o);
        som_world_pack(&o,&w->archive[i]);
    }
    w->gen++;
}

/* ---- active slots and the archive (Phase E0) ----
 * Active slots hold the loaded map's objects and whatever the party
 * carries (with everything inside it). Every other object is a compact
 * record in the archive. Entering a map swaps them: nothing of an unloaded
 * map is ever looked at per frame. */
/* The outermost container of an active object (itself when not inside). */
static inline SomWorldObject *som_world_root(SomWorld *w,SomWorldObject *o){
    for(unsigned depth=0;o&&o->where==SOM_AT_INSIDE&&depth<SOM_OBJ_MAX;depth++){
        SomWorldObject *p=som_world_find(w,o->parent);
        if(!p)break;
        o=p;
    }
    return o;
}
/* Keeps its slot when the party leaves the map: carried, or inside something carried. */
static inline int som_world_travels(SomWorld *w,SomWorldObject *o){
    const SomWorldObject *r=som_world_root(w,o);
    return r&&r->where==SOM_AT_HELD;
}
typedef struct {unsigned out,in,left;} SomWorldPaging;
/* The party is now on `map`: archive the objects of other maps and bring
 * this map's back. When the active slots cannot take them all, the rest
 * stay archived (counted in `left`) and nothing is lost. */
static inline SomWorldPaging som_world_enter_map(SomWorld *w,unsigned map){
    SomWorldPaging pg={0,0,0};
    /* out: every object not on this map and not travelling with the party;
     * its map becomes its root's, so the archive invariant holds. The
     * destinations are decided first: archiving a container must not
     * strand what is inside it. */
    uint16_t dest[SOM_OBJ_MAX];
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        dest[i]=0xFFFFu;
        if(o->state==SOM_OBJ_FREE||som_world_travels(w,o))continue;
        const SomWorldObject *root=som_world_root(w,o);
        dest[i]=(uint16_t)(root?root->map:o->map);
    }
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(dest[i]==0xFFFFu||dest[i]==map)continue;
        if(w->archived>=SOM_WORLD_RECORDS){pg.left++;continue;}   /* archive full: stays active */
        o->map=dest[i];
        som_world_pack(o,&w->archive[w->archived++]);
        memset(o,0,sizeof(*o));pg.out++;
    }
    /* in: records of this map */
    for(unsigned i=0;i<w->archived;){
        if(w->archive[i].map!=map){i++;continue;}
        unsigned slot=SOM_OBJ_MAX;
        for(unsigned k=0;k<SOM_OBJ_MAX;k++)if(w->obj[k].state==SOM_OBJ_FREE){slot=k;break;}
        if(slot==SOM_OBJ_MAX){pg.left++;i++;continue;}
        som_world_unpack(&w->archive[i],&w->obj[slot]);
        w->archive[i]=w->archive[--w->archived];pg.in++;
    }
    w->active_map=map;
    if(pg.out||pg.in)w->gen++;                       /* positions changed: index stale (not a save) */
    return pg;
}
/* Destroyed objects whose debris has settled and whose contents are given
 * (or that had none) leave the active slots. A generated one keeps only its
 * placement key (already in `placed`, so it never comes back); a hand-placed
 * one keeps nothing (its id is never reused). Returns how many went. */
static inline unsigned som_world_compact(SomWorld *w,unsigned long frame){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state!=SOM_OBJ_DESTROYED||o->where==SOM_AT_FLYING)continue;
        if(!o->released&&o->contents!=SOM_OBJ_NONE)continue;          /* contents still owed */
        if(frame<o->broke_at+SOM_OBJ_REMAINS&&frame>=o->broke_at)continue;   /* debris still flying */
        if(som_world_children(w,o->id))continue;                     /* spill first */
        if(o->origin)som_world_mark_placed(w,o->origin);
        memset(o,0,sizeof(*o));n++;
    }
    for(unsigned i=0;i<w->archived;){
        SomWorldRecord *r=&w->archive[i];
        if(r->state==SOM_OBJ_DESTROYED&&(r->released||r->contents==SOM_OBJ_NONE)){
            if(r->origin)som_world_mark_placed(w,r->origin);
            *r=w->archive[--w->archived];n++;
            continue;
        }
        i++;
    }
    if(n){w->compacted+=n;som_world_touch(w);}
    return n;
}
/* Consistency check (world_validate, tests): 0 when sound, else a code
 * naming the first problem. Checks: unique non-zero ids, coordinates in
 * range, known kinds/materials/states, durability <= max, the archive
 * invariant (no archived object of the active map), parents that exist,
 * manual ids below next_id, and that the spatial index (when valid) files
 * exactly the active ground objects of its map. */
enum {SOM_WV_OK,SOM_WV_ID,SOM_WV_DUP,SOM_WV_COORD,SOM_WV_KIND,SOM_WV_DUR,SOM_WV_ARCHIVE,
      SOM_WV_PARENT,SOM_WV_NEXT,SOM_WV_INDEX,SOM_WV_KEYS};
static const char *const som_wv_names[]={"ok","zero id","duplicate id","coordinate out of range",
    "unknown kind/material/state","durability above max","archived object of the loaded map",
    "missing parent","manual id not below next_id","spatial index out of step","placement keys miscounted"};
static inline int som_world_validate(SomWorld *w){
    for(unsigned i=0;i<SOM_OBJ_MAX+w->archived;i++){
        SomWorldObject tmp;const SomWorldObject *o;
        if(i<SOM_OBJ_MAX){o=&w->obj[i];if(o->state==SOM_OBJ_FREE)continue;}
        else{som_world_unpack(&w->archive[i-SOM_OBJ_MAX],&tmp);o=&tmp;
             if(w->active_map!=0xFFFFu&&tmp.map==w->active_map)return SOM_WV_ARCHIVE;}
        if(!o->id)return SOM_WV_ID;
        if(o->id<SOM_OBJ_GEN_ID&&o->id>=w->next_id)return SOM_WV_NEXT;
        if(o->x<0||o->y<0||o->x>SOM_OBJ_COORD_MAX||o->y>SOM_OBJ_COORD_MAX)return SOM_WV_COORD;
        if(!som_obj_kind_playable(o->kind)||o->material>=SOM_MATERIAL_COUNT||o->state<SOM_OBJ_INTACT||
           o->state>SOM_OBJ_DESTROYED||o->where>=SOM_AT_PLACES)return SOM_WV_KIND;
        if(o->durability>o->max_durability)return SOM_WV_DUR;
        for(unsigned j=i+1u;j<SOM_OBJ_MAX+w->archived;j++){
            const uint32_t id=j<SOM_OBJ_MAX?(w->obj[j].state!=SOM_OBJ_FREE?w->obj[j].id:0u):w->archive[j-SOM_OBJ_MAX].id;
            if(id==o->id)return SOM_WV_DUP;
        }
        if(o->where==SOM_AT_INSIDE&&!som_world_id_used(w,o->parent))return SOM_WV_PARENT;
    }
    unsigned keys=0;
    for(unsigned i=0;i<SOM_POP_KEYS;i++)keys+=w->placed[i]!=0u;
    if(keys!=w->placed_count)return SOM_WV_KEYS;
    if(w->space.valid&&w->space.gen==w->gen){
        unsigned filed=0;
        for(unsigned c=0;c<SOM_SPACE_CELLS;c++)
            for(int16_t k=w->space.head[c];k!=SOM_SPACE_NIL;k=w->space.next[k]){
                const SomWorldObject *o=&w->obj[k];
                if(o->state==SOM_OBJ_FREE||o->where!=SOM_AT_GROUND||o->map!=w->space.map||
                   som_space_cell(o->x,o->y)!=c)return SOM_WV_INDEX;
                filed++;
            }
        unsigned want=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++)
            want+=w->obj[i].state!=SOM_OBJ_FREE&&w->obj[i].where==SOM_AT_GROUND&&w->obj[i].map==w->space.map;
        if(filed!=want)return SOM_WV_INDEX;
    }
    return SOM_WV_OK;
}
#include "som_world_store.h"
#endif
