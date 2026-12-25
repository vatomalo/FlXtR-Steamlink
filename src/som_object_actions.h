#ifndef FLXTR_SOM_OBJECT_ACTIONS_H
#define FLXTR_SOM_OBJECT_ACTIONS_H
/* What anyone can do with a world object (Phase E, wave 1).
 *
 * One dispatcher for the pad-1 player, pad 2, the AI companions and, later,
 * villagers: som_object_interact(world, actor, object, action, target,
 * bridge). Every rule asks the object's capabilities (som_object_catalogue.h),
 * never its kind by name, so a new object needs a catalogue row, not code.
 *
 * Location is single and authoritative (SOM_AT_*): an object is on the
 * ground, in one member's hands, inside one container or in flight, never
 * two at once. Native consumables (KIND_ITEM) leave the world when picked
 * up: they become one count in the game's own item ring through the bridge
 * (and a ring item put down becomes a world object again), so the same
 * Candy is never in both places. A refused transfer changes nothing.
 *
 * Pure: no WRAM. The proxy supplies the bridge (item ring) and the
 * environment (walls, monsters) and turns the returned events into damage,
 * effects and messages. Thrown objects are tested at every pixel of their
 * path, so nothing passes through a wall or a monster between frames. */
#include <stdint.h>
#include <stdlib.h>
#include "som_world_objects.h"

typedef enum {
    SOM_OBJACT_NONE,SOM_OBJACT_PICKUP,SOM_OBJACT_DROP,SOM_OBJACT_PUT_IN,SOM_OBJACT_TAKE_OUT,
    SOM_OBJACT_OPEN,SOM_OBJACT_CLOSE,SOM_OBJACT_THROW,SOM_OBJACT_LOCK,SOM_OBJACT_UNLOCK,SOM_OBJACT_INSPECT,
    SOM_OBJACT_IGNITE,SOM_OBJACT_EXTINGUISH,
    SOM_OBJACTIONS
} SomObjAction;
static const char *const som_obj_action_names[SOM_OBJACTIONS]={"nothing","pick up","put down","put in",
    "take out","open","close","throw","lock","unlock","inspect","light","put out"};

typedef enum {
    SOM_OBJ_OK,SOM_OBJ_NO_OBJECT,SOM_OBJ_CANNOT,SOM_OBJ_TOO_HEAVY,SOM_OBJ_HANDS_FULL,
    SOM_OBJ_NOT_HELD,SOM_OBJ_CLOSED,SOM_OBJ_FULL,SOM_OBJ_LOOP,SOM_OBJ_LOCKED,SOM_OBJ_FAR,
    SOM_OBJ_RING_FULL,SOM_OBJ_EMPTY,SOM_OBJ_RESULTS
} SomObjResult;
static const char *const som_obj_result_names[SOM_OBJ_RESULTS]={"done","nothing there","cannot",
    "too heavy","hands full","not holding it","closed","full","would hold itself","locked",
    "out of reach","item ring full","empty"};

/* Who acts: a party member standing at (x, y) on map/layer, facing (dx, dy)
 * (one of the four unit steps), able to lift objects up to `strength`. */
typedef struct {
    unsigned who;
    unsigned map,layer;
    int32_t x,y;
    int dx,dy;
    unsigned strength;
} SomObjActor;

/* The game's item ring. give: one more of `item`, 1 on success. */
typedef struct {
    void *ctx;
    int (*give_item)(void *ctx,unsigned item);
} SomObjBridge;

#define SOM_OBJ_REACH 22            /* px from the point just ahead of the feet */
#define SOM_OBJ_AHEAD 12            /* that point: 12 px ahead of the feet */
#define SOM_OBJ_HOLD_Z 22           /* height a carried object is held at, px */
#define SOM_OBJ_THROW_Z 12          /* height a throw leaves the hands at, px */

static inline SomWorldObject *som_world_held(SomWorld *w,unsigned who){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state!=SOM_OBJ_FREE&&o->where==SOM_AT_HELD&&o->holder==who)return o;
    }
    return NULL;
}
/* Squared distance from the spot just ahead of the actor to an object's middle. */
static inline long som_obj_reach2(const SomObjActor *a,const SomWorldObject *o){
    const SomObjDef *d=som_obj_def(o->kind);
    const long px=a->x+a->dx*SOM_OBJ_AHEAD,py=a->y+a->dy*SOM_OBJ_AHEAD;
    const long dx=(long)o->x-px,dy=(long)(o->y-d->body_h/3)-py;
    return dx*dx+dy*dy;
}
static inline int som_obj_in_reach(const SomObjActor *a,const SomWorldObject *o){
    const SomObjDef *d=som_obj_def(o->kind);
    /* across a table or counter: the furniture keeps the actor a tile off */
    const long r=SOM_OBJ_REACH+d->body_w+((o->flags&SOM_OBJF_SURFACE)?10:0);
    return o->where==SOM_AT_GROUND&&som_obj_live(o)&&o->map==a->map&&o->layer==a->layer&&
           som_obj_reach2(a,o)<=r*r;
}
/* The nearest object in reach with all of `caps` (0: any), or NULL. */
static inline SomWorldObject *som_world_reachable(SomWorld *w,const SomObjActor *a,uint32_t caps){
    SomWorldObject *best=NULL;long bd=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_in_reach(a,o)||(som_obj_caps(o)&caps)!=caps)continue;
        const long d=som_obj_reach2(a,o);
        if(!best||d<bd){best=o;bd=d;}
    }
    return best;
}
/* Query for planners (companions, villagers): up to `max` ids of live
 * objects on the ground of map/layer within `radius` px of (x, y) that have
 * all of `caps`, nearest first. */
static inline unsigned som_world_query(SomWorld *w,unsigned map,unsigned layer,int32_t x,int32_t y,
                                       unsigned radius,uint32_t caps,uint32_t *ids,unsigned max){
    unsigned n=0;long dist[16];
    if(max>16u)max=16u;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(!som_obj_on_ground(o)||o->map!=map||o->layer!=layer||(som_obj_caps(o)&caps)!=caps)continue;
        const long dx=o->x-x,dy=o->y-y,d=dx*dx+dy*dy;
        if(d>(long)radius*(long)radius)continue;
        unsigned at=n<max?n:max;
        while(at>0&&dist[at-1]>d){if(at<max){dist[at]=dist[at-1];ids[at]=ids[at-1];}at--;}
        if(at<max){dist[at]=d;ids[at]=o->id;if(n<max)n++;}
    }
    return n;
}

/* The first object inside `container` (lowest slot), or NULL. */
static inline SomWorldObject *som_world_first_inside(SomWorld *w,uint32_t container){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state!=SOM_OBJ_FREE&&o->where==SOM_AT_INSIDE&&o->parent==container)return o;
    }
    return NULL;
}
static inline int som_obj_shut(const SomWorldObject *o){
    return (som_obj_caps(o)&SOM_OBJ_LIDDED)&&!(o->flags&SOM_OBJF_OPEN);
}

/* Do `action` with object `id` (for PUT_IN, `target` is the container).
 * Returns SOM_OBJ_OK or why not; on anything but OK nothing changed. */
static inline SomObjResult som_object_interact(SomWorld *w,const SomObjActor *a,uint32_t id,
                                               SomObjAction action,uint32_t target,
                                               const SomObjBridge *bridge){
    SomWorldObject *o=som_world_find(w,id);
    if(!o||!som_obj_live(o))return SOM_OBJ_NO_OBJECT;
    const SomObjDef *d=som_obj_def(o->kind);
    SomWorldObject *held=som_world_held(w,a->who);
    switch(action){
    case SOM_OBJACT_INSPECT:return SOM_OBJ_OK;
    case SOM_OBJACT_PICKUP:
        if(!(d->caps&SOM_OBJ_MOVABLE))return SOM_OBJ_CANNOT;
        if(o->where==SOM_AT_INSIDE){
            SomWorldObject *box=som_world_find(w,o->parent);
            if(!box||!som_obj_in_reach(a,box))return SOM_OBJ_FAR;
            if(som_obj_shut(box))return SOM_OBJ_CLOSED;
        }else if(!som_obj_in_reach(a,o))return SOM_OBJ_FAR;
        if(d->caps&SOM_OBJ_NATIVE_ITEM){               /* into the game's ring, out of the world */
            if(o->item>=SOM_NATIVE_ITEMS)return SOM_OBJ_CANNOT;
            if(!bridge||!bridge->give_item||!bridge->give_item(bridge->ctx,o->item))return SOM_OBJ_RING_FULL;
            memset(o,0,sizeof(*o));                    /* its identity ends in the ring */
            som_world_touch(w);
            return SOM_OBJ_OK;
        }
        if(held)return SOM_OBJ_HANDS_FULL;
        if(d->weight>a->strength)return SOM_OBJ_TOO_HEAVY;
        if(som_world_children(w,o->id)&&d->weight+10u>a->strength)return SOM_OBJ_TOO_HEAVY;
        o->where=SOM_AT_HELD;o->holder=(uint8_t)a->who;o->parent=0;
        o->flags&=(uint8_t)~SOM_OBJF_SURFACE;          /* off the table */
        o->map=(uint16_t)a->map;o->layer=(uint8_t)a->layer;o->x=a->x;o->y=a->y;
        som_world_touch(w);
        return SOM_OBJ_OK;
    case SOM_OBJACT_TAKE_OUT:
        if(o->where!=SOM_AT_INSIDE)return SOM_OBJ_CANNOT;
        return som_object_interact(w,a,id,SOM_OBJACT_PICKUP,0,bridge);
    case SOM_OBJACT_DROP:{
        if(o!=held)return SOM_OBJ_NOT_HELD;
        o->where=SOM_AT_GROUND;
        o->map=(uint16_t)a->map;o->layer=(uint8_t)a->layer;
        o->x=a->x+a->dx*(10+d->body_w);o->y=a->y+a->dy*(6+d->foot_up)+(a->dy?0:2);
        som_world_touch(w);
        return SOM_OBJ_OK;
    }
    case SOM_OBJACT_PUT_IN:{
        if(o!=held)return SOM_OBJ_NOT_HELD;
        SomWorldObject *box=som_world_find(w,target);
        if(!box||!som_obj_live(box)||!(som_obj_caps(box)&SOM_OBJ_CONTAINER))return SOM_OBJ_CANNOT;
        if(som_world_within(w,box->id,o->id))return SOM_OBJ_LOOP;
        if(box->where!=SOM_AT_GROUND||!som_obj_in_reach(a,box))return SOM_OBJ_FAR;
        if(som_obj_shut(box))return SOM_OBJ_CLOSED;
        const SomObjDef *bd=som_obj_def(box->kind);
        if(som_world_children(w,box->id)>=bd->capacity)return SOM_OBJ_FULL;
        if(d->weight>=bd->weight)return SOM_OBJ_TOO_HEAVY;           /* a barrel does not go in a crate */
        o->where=SOM_AT_INSIDE;o->parent=box->id;o->map=box->map;o->layer=box->layer;o->x=box->x;o->y=box->y;
        som_world_touch(w);
        return SOM_OBJ_OK;
    }
    case SOM_OBJACT_OPEN:case SOM_OBJACT_CLOSE:
        if(!(d->caps&SOM_OBJ_LIDDED))return SOM_OBJ_CANNOT;
        if(o->where!=SOM_AT_GROUND||!som_obj_in_reach(a,o))return SOM_OBJ_FAR;
        if(action==SOM_OBJACT_OPEN){
            if(o->flags&SOM_OBJF_LOCKED)return SOM_OBJ_LOCKED;
            o->flags|=SOM_OBJF_OPEN;
        }else o->flags&=(uint8_t)~SOM_OBJF_OPEN;
        som_world_touch(w);
        return SOM_OBJ_OK;
    case SOM_OBJACT_LOCK:case SOM_OBJACT_UNLOCK:
        if(!(d->caps&SOM_OBJ_LOCKABLE))return SOM_OBJ_CANNOT;
        if(action==SOM_OBJACT_LOCK){
            if(o->flags&SOM_OBJF_OPEN)return SOM_OBJ_CANNOT;
            o->flags|=SOM_OBJF_LOCKED;
        }else o->flags&=(uint8_t)~SOM_OBJF_LOCKED;
        som_world_touch(w);
        return SOM_OBJ_OK;
    case SOM_OBJACT_THROW:{
        if(o!=held)return SOM_OBJ_NOT_HELD;
        if(!(d->caps&SOM_OBJ_THROWABLE))return SOM_OBJ_CANNOT;
        /* lighter flies faster; 4 px a frame at most (one sweep step) */
        const int32_t speed=d->weight<=60u?64:d->weight<=140u?48:36;
        o->where=SOM_AT_FLYING;o->thrower=(uint8_t)a->who;o->lifted=o->foe=0;
        o->map=(uint16_t)a->map;o->layer=(uint8_t)a->layer;
        o->fx=a->x*16;o->fy=a->y*16;o->fz=SOM_OBJ_THROW_Z*16;   /* let go at chest height */
        o->vx=a->dx*speed;o->vy=a->dy*speed;o->vz=d->weight<=60u?20:12;
        o->x=a->x;o->y=a->y;
        som_world_touch(w);
        return SOM_OBJ_OK;
    }
    case SOM_OBJACT_IGNITE:case SOM_OBJACT_EXTINGUISH:{
        const uint32_t need=action==SOM_OBJACT_IGNITE?SOM_OBJ_IGNITABLE:SOM_OBJ_EXTINGUISHABLE;
        if(!(d->caps&need))return SOM_OBJ_CANNOT;
        if(o!=held&&(o->where!=SOM_AT_GROUND||!som_obj_in_reach(a,o)))return SOM_OBJ_FAR;
        if(action==SOM_OBJACT_IGNITE){
            if(o->flags&SOM_OBJF_LIT)return SOM_OBJ_CANNOT;
            o->flags|=SOM_OBJF_LIT;
        }else{
            if(!(o->flags&SOM_OBJF_LIT))return SOM_OBJ_CANNOT;
            o->flags&=(uint8_t)~SOM_OBJF_LIT;
        }
        som_world_touch(w);
        return SOM_OBJ_OK;
    }
    default:return SOM_OBJ_CANNOT;
    }
}
/* Put out every burning light within `radius` px of (x, y) on a map (a
 * darkness class snuffing the lights, som_stealth.h). Returns how many. */
static inline unsigned som_world_snuff(SomWorld *w,unsigned map,int32_t x,int32_t y,int radius){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_live(o)||o->map!=map||!(o->flags&SOM_OBJF_LIT))continue;
        if(o->where==SOM_AT_INSIDE||!(som_obj_caps(o)&SOM_OBJ_EXTINGUISHABLE))continue;
        const int32_t dx=o->x-x,dy=o->y-y;
        if(dx*dx+dy*dy>radius*radius)continue;
        o->flags&=(uint8_t)~SOM_OBJF_LIT;n++;
    }
    if(n)som_world_touch(w);
    return n;
}
/* Is a light source burning where it can light the map: lit, live, and not
 * shut away inside a container (an object in a box gives no light). */
static inline int som_obj_shining(const SomWorld *w,const SomWorldObject *o){
    (void)w;
    if(o->state==SOM_OBJ_FREE||!som_obj_live(o)||!(o->flags&SOM_OBJF_LIT))return 0;
    if(!som_obj_def(o->kind)->light)return 0;
    return o->where!=SOM_AT_INSIDE;
}

/* What the one "interact" button does for this actor now (L2 + A):
 *   holding something: put it into an open container in reach, else down;
 *   empty hands: the nearest object in reach - a native item goes to the
 *   ring; a shut container opens; an open one gives its first content, or
 *   closes when empty; a movable object is lifted.
 * Sets *object (and *target for PUT_IN); SOM_OBJACT_NONE when nothing fits. */
static inline SomObjAction som_object_context(SomWorld *w,const SomObjActor *a,uint32_t *object,uint32_t *target){
    *object=*target=0;
    SomWorldObject *held=som_world_held(w,a->who);
    if(held){
        *object=held->id;
        SomWorldObject *box=NULL;long bd=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            SomWorldObject *c=&w->obj[i];
            if(c==held||c->state==SOM_OBJ_FREE||!som_obj_in_reach(a,c)||!(som_obj_caps(c)&SOM_OBJ_CONTAINER)||
               som_obj_shut(c))continue;
            const long d=som_obj_reach2(a,c);
            if(!box||d<bd){box=c;bd=d;}
        }
        if(box&&som_world_children(w,box->id)<som_obj_def(box->kind)->capacity&&
           som_obj_def(held->kind)->weight<som_obj_def(box->kind)->weight){*target=box->id;return SOM_OBJACT_PUT_IN;}
        return SOM_OBJACT_DROP;
    }
    SomWorldObject *o=som_world_reachable(w,a,0);
    if(!o)return SOM_OBJACT_NONE;
    *object=o->id;
    const uint32_t caps=som_obj_caps(o);
    if(caps&SOM_OBJ_NATIVE_ITEM)return SOM_OBJACT_PICKUP;
    if(caps&SOM_OBJ_CONTAINER){
        if(som_obj_shut(o))return SOM_OBJACT_OPEN;
        SomWorldObject *in=som_world_first_inside(w,o->id);
        if(in){*object=in->id;return SOM_OBJACT_TAKE_OUT;}
        if(caps&SOM_OBJ_LIDDED)return SOM_OBJACT_CLOSE;
    }
    if((caps&SOM_OBJ_MOVABLE)&&som_obj_def(o->kind)->weight<=a->strength)return SOM_OBJACT_PICKUP;
    return SOM_OBJACT_NONE;
}

/* ---- flight ----
 * The world around a flying object, from the proxy:
 *   open(x, y, layer): the ground there can be crossed (not a wall);
 *   monster(x, y, layer): a live monster's slot whose body is there, or -1. */
typedef struct {
    void *ctx;
    int (*open)(void *ctx,int x,int y,unsigned layer);
    int (*monster)(void *ctx,int x,int y,unsigned layer);
    int (*hero)(void *ctx,int x,int y,unsigned layer);   /* an enemy's throw (o->foe): the hero struck, -1 */
} SomObjEnv;
/* Pushing: a solid thing in the way slides one pixel before whoever leans on
 * it, as long as its whole foot fits: floor under every corner, no other solid
 * thing, nobody standing there. Much heavier than what one can lift still
 * slides; what is built in (no MOVABLE) does not. Returns the object moved. */
#define SOM_OBJ_PUSH_EXTRA 80u
static inline SomWorldObject *som_world_push(SomWorld *w,const SomObjActor *a,int dx,int dy,const SomObjEnv *env){
    SomWorldObject *o=NULL;
    if(!(dx!=0)==!(dy!=0)||dx<-1||dx>1||dy<-1||dy>1||!env||!env->open)return NULL;      /* straight only */
    for(unsigned i=0;i<SOM_OBJ_MAX&&!o;i++){
        SomWorldObject *t=&w->obj[i];
        if(t->state==SOM_OBJ_FREE||t->where!=SOM_AT_GROUND||t->map!=a->map||t->layer!=a->layer||!som_obj_live(t)||t->ignore)continue;
        for(int k=1;k<=2;k++)if(som_obj_foot_inside(t,a->x+k*dx,a->y+k*dy)){o=t;break;}
    }
    if(!o)return NULL;
    const SomObjDef *d=som_obj_def(o->kind);
    if((d->caps&(SOM_OBJ_SOLID|SOM_OBJ_MOVABLE))!=(SOM_OBJ_SOLID|SOM_OBJ_MOVABLE)||d->weight>a->strength+SOM_OBJ_PUSH_EXTRA)return NULL;
    const int nx=(int)o->x+dx,ny=(int)o->y+dy;
    for(int ex=-1;ex<=1;ex++)for(int ey=0;ey<=1;ey++){
        const int px=nx+ex*(int)d->foot_w,py=ey?ny+(int)d->foot_down:ny-(int)d->foot_up;
        if(!env->open(env->ctx,px,py,o->layer)||(env->monster&&env->monster(env->ctx,px,py,o->layer)>=0))return NULL;
    }
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *t=&w->obj[i];const SomObjDef *e=som_obj_def(t->kind);
        if(t==o||t->state==SOM_OBJ_FREE||t->where!=SOM_AT_GROUND||t->map!=o->map||t->layer!=o->layer||!(e->caps&SOM_OBJ_SOLID)||!som_obj_live(t))continue;
        if(abs((int)t->x-nx)<(int)(d->foot_w+e->foot_w)&&ny-(int)d->foot_up<(int)t->y+(int)e->foot_down&&(int)t->y-(int)e->foot_up<ny+(int)d->foot_down)return NULL;
    }
    o->x+=dx;o->y+=dy;som_world_touch(w);
    return o;
}
enum {SOM_FLY_LANDED=1u,SOM_FLY_WALL=2u,SOM_FLY_MONSTER=4u,SOM_FLY_OBJECT=8u,SOM_FLY_BROKE=16u,SOM_FLY_HERO=32u};
typedef struct {
    uint32_t object;        /* the thrown object */
    uint8_t what;           /* SOM_FLY_* bits */
    int8_t monster;         /* slot struck, -1 */
    uint8_t thrower;
    uint32_t struck;        /* object struck, 0 */
    uint8_t struck_result;  /* SOM_HIT_* of that object */
    int8_t hero;            /* an enemy's throw: hero struck, -1 */
    uint8_t foe;            /* it was an enemy's throw */
} SomFlightEvent;
#define SOM_FLY_GRAVITY 3   /* 1/16 px per frame per frame */
#define SOM_FLY_STEP 16     /* 1 px: every pixel of the path is tested (no 2-px wall is skipped) */

/* An impact on the thrown object itself (a wall, a monster, an object):
 * a destructible one loses one point; at 0 it breaks and spills. */
static inline int som_fly_bump(SomWorld *w,SomWorldObject *o,unsigned long frame){
    if(!(som_obj_caps(o)&SOM_OBJ_DESTRUCTIBLE))return 0;
    if(o->durability>1u){o->durability--;o->state=SOM_OBJ_DAMAGED;o->shake_until=frame+SOM_OBJ_SHAKE;return 0;}
    o->durability=0;o->state=SOM_OBJ_DESTROYED;o->broke_at=frame;o->where=SOM_AT_GROUND;
    som_world_spill(w,o);
    return 1;
}
/* Move every flying object of `map` one frame. Events (landing, hits) go
 * to `ev` (up to max); returns their count. */
static inline unsigned som_world_flight_step(SomWorld *w,unsigned map,const SomObjEnv *env,
                                             unsigned long frame,SomFlightEvent *ev,unsigned max){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||o->where!=SOM_AT_FLYING)continue;
        if(o->map!=map){o->where=SOM_AT_GROUND;o->vx=o->vy=0;o->lifted=o->foe=0;o->fz=0;continue;}   /* left behind on a map change */
        if(o->lifted)continue;                                       /* held by telekinesis: the proxy moves it */
        SomFlightEvent e={o->id,0,-1,o->thrower,0,0,-1,o->foe};
        /* horizontal, one pixel at a time */
        int32_t left_x=o->vx,left_y=o->vy;
        while((left_x||left_y)&&!(e.what&(SOM_FLY_WALL|SOM_FLY_MONSTER|SOM_FLY_OBJECT|SOM_FLY_HERO))){
            const int32_t sx=left_x>SOM_FLY_STEP?SOM_FLY_STEP:left_x<-SOM_FLY_STEP?-SOM_FLY_STEP:left_x;
            const int32_t sy=left_y>SOM_FLY_STEP?SOM_FLY_STEP:left_y<-SOM_FLY_STEP?-SOM_FLY_STEP:left_y;
            left_x-=sx;left_y-=sy;
            const int nx=(int)((o->fx+sx)>>4),ny=(int)((o->fy+sy)>>4);
            if(env&&env->open&&!env->open(env->ctx,nx,ny,o->layer)){e.what|=SOM_FLY_WALL;break;}
            o->fx+=sx;o->fy+=sy;
            if(o->foe){
                if(o->fz<28*16&&env&&env->hero){
                    const int h=env->hero(env->ctx,nx,ny,o->layer);
                    if(h>=0){e.what|=SOM_FLY_HERO;e.hero=(int8_t)h;break;}
                }
            }else if(o->fz<28*16&&env&&env->monster){
                const int m=env->monster(env->ctx,nx,ny,o->layer);
                if(m>=0){e.what|=SOM_FLY_MONSTER;e.monster=(int8_t)m;break;}
            }
            /* another object on the ground in the way (spatial index: only those near) */
            SomWorldObject *near[SOM_WORLD_NEAR_MAX];
            unsigned cand=som_world_gather(w,map,nx,ny,nx,ny,near,SOM_WORLD_NEAR_MAX);
            if(cand>SOM_WORLD_NEAR_MAX)cand=SOM_WORLD_NEAR_MAX;
            for(unsigned k=0;k<cand;k++){
                SomWorldObject *t=near[k];
                if(t==o||!som_obj_on_ground(t)||t->map!=map||t->layer!=o->layer||
                   !(som_obj_caps(t)&SOM_OBJ_SOLID))continue;
                const SomObjDef *td=som_obj_def(t->kind);
                if(nx<=t->x-td->body_w||nx>=t->x+td->body_w||ny<=t->y-8||ny>=t->y+6||
                   (o->fz>>4)>td->body_h)continue;
                e.what|=SOM_FLY_OBJECT;e.struck=t->id;
                if((som_obj_caps(t)&SOM_OBJ_DESTRUCTIBLE)&&!o->foe){
                    /* the impact as a hit of the thrower: heavy things hit like an axe
                     * (an enemy's throw has no hero thrower: only the thrown object bumps) */
                    SomEnvAttack hit;memset(&hit,0,sizeof(hit));
                    hit.attacker=o->thrower<3u?o->thrower:0u;hit.layer=o->layer;
                    hit.x=nx;hit.y=ny-4;hit.w=8;hit.h=8;
                    hit.weapon_type=som_obj_def(o->kind)->weight>=100u?2u:0u;
                    hit.attack_id=0x80000000u|o->id;
                    SomWorldObject *h[1];uint8_t r[1]={SOM_HIT_NONE};
                    if(som_world_attack(w,map,&hit,frame,h,r,1))e.struck_result=r[0];
                }
                break;
            }
        }
        if(e.what&(SOM_FLY_WALL|SOM_FLY_MONSTER|SOM_FLY_OBJECT|SOM_FLY_HERO)){
            o->vx=o->vy=0;
            if(o->vz>0)o->vz=0;
            if(som_fly_bump(w,o,frame))e.what|=SOM_FLY_BROKE;
        }
        /* vertical arc */
        o->vz-=SOM_FLY_GRAVITY;o->fz+=o->vz;
        o->x=o->fx>>4;o->y=o->fy>>4;
        if(o->state==SOM_OBJ_DESTROYED||o->fz<=0){
            o->fz=0;o->vx=o->vy=o->vz=0;
            if(o->where==SOM_AT_FLYING)o->where=SOM_AT_GROUND;
            o->foe=0;
            e.what|=SOM_FLY_LANDED;
            som_world_touch(w);
        }
        if(e.what&&n<max)ev[n++]=e;
    }
    return n;
}
/* Any flight on this map (the proxy skips the step otherwise). */
static inline int som_world_flying(const SomWorld *w,unsigned map){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)
        if(w->obj[i].state!=SOM_OBJ_FREE&&w->obj[i].where==SOM_AT_FLYING&&w->obj[i].map==map)return 1;
    return 0;
}
/* Underfoot: the nearest live object on the ground of the actor's map and
 * floor within `radius` px of its feet that it can pick up (a native item,
 * or a small movable one light enough: a pick box at most SOM_OBJ_SMALL_H
 * tall, so a stone or firewood but never a barrel), whatever way it faces;
 * 0 if none. */
#define SOM_OBJ_SMALL_H 12
static inline uint32_t som_obj_underfoot(const SomWorld *w,const SomObjActor *a,int radius){
    uint32_t best=0;long nearest=(long)radius*radius+1;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_on_ground(o)||!som_obj_live(o)||o->map!=a->map||o->layer!=a->layer)continue;
        const uint32_t caps=som_obj_caps(o);
        const SomObjDef *def=som_obj_def(o->kind);
        if(!(caps&SOM_OBJ_NATIVE_ITEM)&&!((caps&SOM_OBJ_MOVABLE)&&!(caps&SOM_OBJ_SOLID)&&def->body_h<=SOM_OBJ_SMALL_H&&
                                          def->weight<=a->strength))continue;   /* barrels (26 px tall): B breaks them */
        const long dx=(long)o->x-a->x,dy=(long)o->y-a->y,d=dx*dx+dy*dy;
        if(d<nearest){nearest=d;best=o->id;}
    }
    return best;
}
/* The B button (the game's attack/talk button) on objects, empty hands
 * only: pick up what lies underfoot (`radius` px); else, in reach ahead,
 * a native item, a shut chest to open, or a chest's first content. Lifting
 * and putting away stay on the interact button, so B still breaks barrels.
 * SOM_OBJACT_NONE: B is the game's. */
static inline SomObjAction som_object_b_action(SomWorld *w,const SomObjActor *a,int radius,uint32_t *object,uint32_t *target){
    *object=*target=0;
    if(som_world_held(w,a->who))return SOM_OBJACT_NONE;
    const uint32_t under=som_obj_underfoot(w,a,radius);
    if(under){*object=under;return SOM_OBJACT_PICKUP;}
    const SomObjAction act=som_object_context(w,a,object,target);
    const SomWorldObject *o=*object?som_world_find(w,*object):NULL;
    if(act==SOM_OBJACT_OPEN||act==SOM_OBJACT_TAKE_OUT)return act;
    if(act==SOM_OBJACT_PICKUP&&o&&(som_obj_caps(o)&SOM_OBJ_NATIVE_ITEM))return act;
    *object=*target=0;
    return SOM_OBJACT_NONE;
}
/* Companions gather (World Awakens Wave C): the nearest native item lying
 * on the ground within `radius` px of an idle AI companion's feet, same map
 * and floor. *turned is the actor facing it (so it is in reach); 0 if none. */
static inline uint32_t som_obj_gather_pick(const SomWorld *w,const SomObjActor *a,int radius,SomObjActor *turned){
    uint32_t best=0;long nearest=(long)radius*radius+1;int bx=0,by=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_on_ground(o)||!som_obj_live(o)||o->map!=a->map||
           o->layer!=a->layer||!(som_obj_caps(o)&SOM_OBJ_NATIVE_ITEM))continue;
        const long dx=(long)o->x-a->x,dy=(long)o->y-a->y,d=dx*dx+dy*dy;
        if(d<nearest){nearest=d;best=o->id;bx=(int)dx;by=(int)dy;}
    }
    if(best&&turned){
        *turned=*a;
        if(abs(bx)>=abs(by)){turned->dx=bx>=0?1:-1;turned->dy=0;}
        else{turned->dx=0;turned->dy=by>=0?1:-1;}
    }
    return best;
}
/* Telekinesis on world objects (Mentalist L2+X when no native chest is in
 * reach). The nearest live, movable object on the ground of this map and
 * floor, farther than `stop` and at most `range` px away (Manhattan).
 * Weight does not matter: the mind lifts what hands cannot. 0 if none. */
static inline uint32_t som_obj_tk_pick(const SomWorld *w,unsigned map,unsigned layer,int hx,int hy,
                                       int range,int stop){
    uint32_t best=0;int nearest=range+1;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||!som_obj_on_ground(o)||o->map!=map||o->layer!=layer||
           !(som_obj_caps(o)&SOM_OBJ_MOVABLE))continue;
        const int d=abs((int)o->x-hx)+abs((int)o->y-hy);
        if(d>stop&&d<nearest){nearest=d;best=o->id;}
    }
    return best;
}
/* One frame of the pull: up to `speed` px toward (hx,hy), the longer axis
 * first, every pixel tested against the tiles (env->open); a blocked path
 * never becomes a teleport. 1 moving, 2 delivered (within `stop`),
 * -1 stopped (gone, picked up, other map or floor, wall both ways). */
static inline int som_obj_tk_step(SomWorld *w,uint32_t id,unsigned map,unsigned layer,int hx,int hy,
                                  int speed,int stop,const SomObjEnv *env){
    SomWorldObject *o=som_world_find(w,id);
    if(!o||!som_obj_on_ground(o)||o->map!=map||o->layer!=layer)return -1;
    const int dx=hx-(int)o->x,dy=hy-(int)o->y;
    if(abs(dx)+abs(dy)<=stop)return 2;
    for(unsigned axis=0;axis<2u;axis++){
        const int use_x=(abs(dx)>=abs(dy))==(axis==0u);
        const int delta=use_x?dx:dy;
        const int step=delta>0?(delta<speed?delta:speed):delta<0?(delta>-speed?delta:-speed):0;
        if(!step)continue;
        const int sgn=step>0?1:-1;int ok=1;
        for(int k=1;k<=abs(step)&&ok;k++){
            const int nx=(int)o->x+(use_x?sgn*k:0),ny=(int)o->y+(use_x?0:sgn*k);
            if(env&&env->open&&!env->open(env->ctx,nx,ny,o->layer))ok=0;
        }
        if(!ok)continue;
        if(use_x)o->x+=step;else o->y+=step;
        o->fx=o->x<<4;o->fy=o->y<<4;
        som_world_touch(w);
        return 1;
    }
    return -1;
}
/* Carried objects go where their carrier goes (map changes too). */
static inline void som_world_carry(SomWorld *w,unsigned who,unsigned map,unsigned layer,int32_t x,int32_t y){
    SomWorldObject *o=som_world_held(w,who);
    if(!o)return;
    if(o->map!=map)som_world_touch(w);
    o->map=(uint16_t)map;o->layer=(uint8_t)layer;o->x=x;o->y=y;
}
/* A native item from the ring put into the world (the ring has already
 * given it up): one object on the ground ahead of the actor. NULL when the
 * registry is full (the caller gives the item back). */
static inline SomWorldObject *som_world_put_native(SomWorld *w,const SomObjActor *a,unsigned item){
    if(item>=SOM_NATIVE_ITEMS)return NULL;
    SomWorldObject *o=som_world_spawn(w,SOM_OBJ_KIND_ITEM,a->map,a->layer,
                                      a->x+a->dx*16,a->y+a->dy*12+(a->dy?0:2),SOM_OBJ_NONE);
    if(o)o->item=(uint8_t)item;
    return o;
}
#endif
