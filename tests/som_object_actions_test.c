/* Phase E wave 1: the object catalogue, the shared action dispatcher,
 * containers, native item transfer, flight and persistence
 * (src/som_object_catalogue.h, som_object_actions.h, som_world_objects.h,
 * som_object_art.h). The real-ROM half: tools/som_headless/scenarios/
 * object_*.txt. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "../src/som_object_actions.h"
#include "../src/som_object_art.h"

/* a mock item ring: counts per item, 7 at most, `room` stacks */
typedef struct {unsigned count[SOM_NATIVE_ITEMS];int refuse;} Ring;
static int ring_give(void *ctx,unsigned item){
    Ring *r=(Ring*)ctx;
    if(r->refuse||item>=SOM_NATIVE_ITEMS||r->count[item]>=7u)return 0;
    r->count[item]++;return 1;
}
/* a mock map: a wall column at x 300..301; a monster at (400, 410) */
static int open_at(void *ctx,int x,int y,unsigned layer){(void)ctx;(void)y;(void)layer;return x<300||x>301;}
static int monster_at(void *ctx,int x,int y,unsigned layer){
    (void)ctx;(void)layer;return (x>=392&&x<=408&&y>=390&&y<=416)?1:-1;
}
/* a hero standing at x 440 (index 2) */
static int hero_at(void *ctx,int x,int y,unsigned layer){
    (void)ctx;(void)layer;
    return abs(x-440)<=8&&y>=410-24&&y<=410+6?2:-1;
}
static SomObjActor actor(unsigned who,int32_t x,int32_t y,int dx,int dy,unsigned strength){
    SomObjActor a;memset(&a,0,sizeof(a));
    a.who=who;a.map=52;a.layer=0;a.x=x;a.y=y;a.dx=dx;a.dy=dy;a.strength=strength;return a;
}

static int test_open_tk(void *ctx,int x,int y,unsigned layer){(void)ctx;(void)y;(void)layer;return x<300||x>302;}
static int push_wall=400;
static int push_open(void *c,int x,int y,unsigned l){(void)c;(void)y;(void)l;return x<push_wall;}
static int push_nobody(void *c,int x,int y,unsigned l){(void)c;(void)l;return x>=350&&x<360&&y>90&&y<110?1:-1;}
static void test_push(void){
    static SomWorld w;memset(&w,0,sizeof(w));const SomObjEnv env={NULL,push_open,NULL,NULL},crowd={NULL,push_open,push_nobody,NULL};
    SomWorldObject *b=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,5,0,300,100,0);assert(b);
    SomObjActor a;memset(&a,0,sizeof(a));a.map=5;a.x=289;a.y=100;a.dx=1;a.strength=120;
    assert(som_world_push(&w,&a,1,0,&env)==b&&b->x==301&&b->y==100);
    assert(!som_world_push(&w,&a,0,1,&env)&&!som_world_push(&w,&a,1,1,&env)&&!som_world_push(&w,&a,0,0,&env)&&b->x==301);
    for(int i=0;i<300;i++){a.x=b->x-11;(void)som_world_push(&w,&a,1,0,&env);}
    assert(b->x+10==push_wall-1);                                    /* up to the wall, not into it */
    b->x=300;for(int i=0;i<300;i++){a.x=b->x-11;(void)som_world_push(&w,&a,1,0,&crowd);}
    assert(b->x+10<350);                                             /* not onto a monster */
    b->x=300;SomWorldObject *c=som_world_spawn(&w,SOM_OBJ_KIND_CHEST,5,0,340,100,0);assert(c);
    for(int i=0;i<300;i++){a.x=b->x-11;(void)som_world_push(&w,&a,1,0,&env);}
    assert(b->x+10<=340-11&&c->x==340);                              /* not into another thing */
    a.map=6;a.x=289;b->x=300;assert(!som_world_push(&w,&a,1,0,&env));
    a.map=5;a.strength=20;assert(!som_world_push(&w,&a,1,0,&env));   /* too weak */
    SomWorldObject *f=som_world_spawn(&w,SOM_OBJ_KIND_CAMPFIRE,5,0,200,100,0);assert(f);
    a.strength=255;a.x=191;assert(!som_world_push(&w,&a,1,0,&env)&&f->x==200);     /* built in */
}
int main(void){
    test_push();
    Ring ring;memset(&ring,0,sizeof(ring));
    const SomObjBridge bridge={&ring,ring_give};
    SomWorld w;som_world_init(&w);

    /* catalogue: data rows; planned kinds never spawn */
    for(unsigned k=0;k<SOM_OBJ_PLAYABLE_KINDS;k++){
        assert(som_obj_kind_playable(k)&&som_obj_def(k)->art!=SOM_ART_NONE&&som_obj_def(k)->name);
        assert(som_obj_kind_named(som_obj_def(k)->name)==k);
    }
    for(unsigned k=SOM_OBJ_PLAYABLE_KINDS;k<SOM_OBJ_KINDS;k++){
        assert(!som_obj_kind_playable(k)&&!som_world_spawn(&w,k,52,0,10,10,SOM_OBJ_NONE));
    }
    assert(som_obj_kind_named("water_bucket")==SOM_OBJ_KIND_BUCKET&&som_obj_kind_named("dragon")==SOM_OBJ_KINDS);
    assert(som_native_item_named("faerie_walnut")==3u&&som_native_item_named("CANDY")==0u&&
           som_native_item_named("apple")==SOM_NATIVE_ITEMS);
    assert(som_obj_def(SOM_OBJ_KIND_APPLE)->status==SOM_OBJ_PLANNED);      /* SoM has none: not faked */

    /* identity: ids stable and never reused */
    SomWorldObject *stone=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,212,410,SOM_OBJ_NONE);
    const uint32_t stone_id=stone->id;
    SomWorldObject *tmp=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,0,0,SOM_OBJ_NONE);
    const uint32_t gone=tmp->id;som_world_remove(&w,gone);
    assert(!som_world_find(&w,gone));
    SomWorldObject *next=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,0,0,SOM_OBJ_NONE);
    assert(next->id!=gone&&next->id>gone);som_world_remove(&w,next->id);

    /* pick up / carry / put down: one place at a time */
    SomObjActor boy=actor(0,200,410,1,0,120);
    assert(som_world_reachable(&w,&boy,0)==stone);
    assert(som_object_interact(&w,&boy,stone_id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(stone->where==SOM_AT_HELD&&stone->holder==0u&&som_world_held(&w,0)==stone);
    assert(som_object_interact(&w,&boy,stone_id,SOM_OBJACT_PICKUP,0,&bridge)!=SOM_OBJ_OK);   /* already held */
    assert(!som_world_reachable(&w,&boy,0));                    /* a held object is not on the ground */
    som_world_carry(&w,0,53,1,40,50);                           /* he walks to another map */
    assert(stone->map==53u&&stone->layer==1u&&stone->x==40);
    boy=actor(0,40,50,0,1,120);boy.map=53;boy.layer=1;
    assert(som_object_interact(&w,&boy,stone_id,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_OK);
    assert(stone->where==SOM_AT_GROUND&&stone->map==53u&&stone->y>50&&!som_world_held(&w,0));
    assert(som_object_interact(&w,&boy,stone_id,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_NOT_HELD);

    /* weight: the boy (120) cannot lift a barrel (140); the Monk (220) can */
    SomWorldObject *barrel=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,212,410,SOM_OBJ_NONE);
    SomObjActor girl=actor(1,200,410,1,0,120),monk=actor(1,200,410,1,0,220);
    assert(som_object_interact(&w,&girl,barrel->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_TOO_HEAVY);
    assert(barrel->where==SOM_AT_GROUND);
    assert(som_object_interact(&w,&monk,barrel->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    /* hands full: one thing at a time */
    SomWorldObject *s2=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,212,412,SOM_OBJ_NONE);
    assert(som_object_interact(&w,&monk,s2->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_HANDS_FULL);
    /* out of reach */
    SomObjActor far=actor(2,600,410,1,0,220);
    assert(som_object_interact(&w,&far,s2->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_FAR);
    assert(som_object_interact(&w,&monk,barrel->id,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_OK);
    som_world_remove(&w,s2->id);

    /* P1, P2, P3 each hold their own */
    SomWorldObject *a1=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,812,410,SOM_OBJ_NONE);
    SomWorldObject *a2=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,812,510,SOM_OBJ_NONE);
    SomWorldObject *a3=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,812,610,SOM_OBJ_NONE);
    SomObjActor p1=actor(0,800,410,1,0,120),p2=actor(1,800,510,1,0,120),p3=actor(2,800,610,1,0,120);
    assert(som_object_interact(&w,&p1,a1->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&p2,a2->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&p3,a3->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_world_held(&w,0)==a1&&som_world_held(&w,1)==a2&&som_world_held(&w,2)==a3);
    som_world_remove(&w,a1->id);som_world_remove(&w,a2->id);som_world_remove(&w,a3->id);

    /* native items: to the ring exactly once; a full ring changes nothing */
    SomObjActor hero=actor(0,1000,410,1,0,120);
    SomWorldObject *candy=som_world_put_native(&w,&hero,0);
    assert(candy&&candy->kind==SOM_OBJ_KIND_ITEM&&candy->item==0u);
    const uint32_t candy_id=candy->id;
    ring.refuse=1;
    assert(som_object_interact(&w,&hero,candy_id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_RING_FULL);
    assert(som_world_find(&w,candy_id)&&ring.count[0]==0u);    /* rolled back: still in the world */
    ring.refuse=0;
    assert(som_object_interact(&w,&hero,candy_id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(!som_world_find(&w,candy_id)&&ring.count[0]==1u);   /* now only in the ring */
    assert(som_object_interact(&w,&hero,candy_id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_NO_OBJECT&&ring.count[0]==1u);
    /* capacity: a stack of 7 is full */
    ring.count[3]=7;
    SomWorldObject *walnut=som_world_put_native(&w,&hero,3);
    assert(som_object_interact(&w,&hero,walnut->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_RING_FULL&&ring.count[3]==7u);
    som_world_remove(&w,walnut->id);
    assert(!som_world_put_native(&w,&hero,SOM_NATIVE_ITEMS));

    /* containers: a chest must be opened; capacity; no loops; locks */
    SomWorldObject *chest=som_world_spawn(&w,SOM_OBJ_KIND_CHEST,52,0,1212,410,SOM_OBJ_NONE);
    SomWorldObject *crate=som_world_spawn(&w,SOM_OBJ_KIND_CRATE,52,0,1212,480,SOM_OBJ_NONE);
    SomWorldObject *rock=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,1190,410,SOM_OBJ_NONE);
    SomObjActor c=actor(0,1200,410,1,0,220);
    assert(som_object_interact(&w,&c,rock->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&c,rock->id,SOM_OBJACT_PUT_IN,chest->id,&bridge)==SOM_OBJ_CLOSED);
    uint32_t obj,tgt;
    assert(som_object_context(&w,&c,&obj,&tgt)==SOM_OBJACT_DROP);          /* shut chest: not offered */
    chest->flags|=SOM_OBJF_LOCKED;
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_OPEN,0,&bridge)==SOM_OBJ_LOCKED);
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_UNLOCK,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_OPEN,0,&bridge)==SOM_OBJ_OK&&(chest->flags&SOM_OBJF_OPEN));
    assert(som_object_context(&w,&c,&obj,&tgt)==SOM_OBJACT_PUT_IN&&obj==rock->id&&tgt==chest->id);
    assert(som_object_interact(&w,&c,rock->id,SOM_OBJACT_PUT_IN,chest->id,&bridge)==SOM_OBJ_OK);
    assert(rock->where==SOM_AT_INSIDE&&rock->parent==chest->id&&!som_world_held(&w,0));
    assert(som_world_children(&w,chest->id)==1u);
    /* the container itself cannot go inside what it holds */
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_PUT_IN,chest->id,&bridge)==SOM_OBJ_LOOP);
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_PUT_IN,crate->id,&bridge)!=SOM_OBJ_OK);
    assert(som_object_interact(&w,&c,chest->id,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_OK);
    chest->x=1212;chest->y=410;
    /* a crate can be put in a chest only if lighter: it is (120 < 180); then no loop the other way */
    c=actor(0,1200,480,1,0,220);
    assert(som_object_interact(&w,&c,crate->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    c=actor(0,1200,410,1,0,220);
    assert(som_object_interact(&w,&c,crate->id,SOM_OBJACT_PUT_IN,chest->id,&bridge)==SOM_OBJ_OK);
    assert(som_world_within(&w,crate->id,chest->id)&&!som_world_within(&w,chest->id,crate->id));
    /* nested: a stone in the crate in the chest; capacity reached refuses */
    SomWorldObject *pebble=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,0,0,SOM_OBJ_NONE);
    pebble->where=SOM_AT_INSIDE;pebble->parent=crate->id;
    assert(som_world_within(&w,pebble->id,chest->id));
    for(unsigned i=som_world_children(&w,chest->id);i<som_obj_def(SOM_OBJ_KIND_CHEST)->capacity;i++){
        SomWorldObject *f=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,0,0,SOM_OBJ_NONE);
        f->where=SOM_AT_INSIDE;f->parent=chest->id;
    }
    SomWorldObject *extra=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,1190,412,SOM_OBJ_NONE);
    assert(som_object_interact(&w,&c,extra->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&w,&c,extra->id,SOM_OBJACT_PUT_IN,chest->id,&bridge)==SOM_OBJ_FULL);
    assert(som_object_interact(&w,&c,extra->id,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_OK);
    /* take out: the first thing inside comes into the hands */
    som_world_remove(&w,extra->id);
    assert(som_object_context(&w,&c,&obj,&tgt)==SOM_OBJACT_TAKE_OUT&&som_world_find(&w,obj)->parent==chest->id);
    SomWorldObject *out=som_world_find(&w,obj);
    assert(som_object_interact(&w,&c,obj,SOM_OBJACT_TAKE_OUT,0,&bridge)==SOM_OBJ_OK&&out->where==SOM_AT_HELD);
    assert(som_object_interact(&w,&c,obj,SOM_OBJACT_DROP,0,&bridge)==SOM_OBJ_OK&&out->where==SOM_AT_GROUND);
    out->x=5000;                                                 /* set aside, out of the swing below */
    /* a native item inside goes straight to the ring */
    SomWorldObject *herb=som_world_put_native(&w,&c,4);herb->where=SOM_AT_INSIDE;herb->parent=chest->id;herb->x=0;
    const unsigned herbs=ring.count[4];
    assert(som_object_interact(&w,&c,herb->id,SOM_OBJACT_TAKE_OUT,0,&bridge)==SOM_OBJ_OK&&ring.count[4]==herbs+1u);

    /* destruction: the chest breaks, everything inside falls out once */
    const unsigned inside=som_world_children(&w,chest->id);
    assert(inside>=2u);
    SomEnvAttack axe;memset(&axe,0,sizeof(axe));
    axe.attacker=0;axe.layer=0;axe.x=1212;axe.y=400;axe.w=16;axe.h=16;axe.weapon_type=2;
    SomWorldObject *hit[2];uint8_t res[2];
    for(uint32_t id=1;chest->state!=SOM_OBJ_DESTROYED&&id<10;id++){axe.attack_id=id;som_world_attack(&w,52,&axe,100+id,hit,res,2);}
    assert(chest->state==SOM_OBJ_DESTROYED&&som_world_children(&w,chest->id)==0u);
    assert(crate->where==SOM_AT_GROUND&&crate->map==52u);
    assert(pebble->where==SOM_AT_INSIDE&&pebble->parent==crate->id);  /* still in the crate */
    assert(som_world_spill(&w,chest)==0u);                              /* nothing a second time */

    /* persistence v2: places, parents, flags, owner, item; v1 still loads */
    crate->owner=77;crate->flags=0;
    SomWorldObject *walnut2=som_world_put_native(&w,&c,3);
    static char text[16384];
    assert(som_world_save_text(&w,text,sizeof(text))&&!strncmp(text,"SOMWORLD 4 ",11));
    SomWorld r;assert(som_world_load_text(&r,text));
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w.obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        const SomWorldObject *q=som_world_find(&r,o->id);
        assert(q&&q->kind==o->kind&&q->where==o->where&&q->parent==o->parent&&q->holder==o->holder&&
               q->item==o->item&&q->flags==o->flags&&q->owner==o->owner&&q->x==o->x&&q->state==o->state);
    }
    assert(som_world_find(&r,walnut2->id)->item==3u);
    assert(som_world_load_text(&r,"SOMWORLD 1 2\n1 52 0 0 1 1 4 4 3 0 212 410\n"));
    assert(som_world_find(&r,1)->where==SOM_AT_GROUND&&som_world_find(&r,1)->item==SOM_OBJ_NONE&&
           som_world_find(&r,1)->contents==3u);
    /* repair: parent gone, a cycle, an interrupted flight -> on the ground; nothing lost */
    assert(som_world_load_text(&r,"SOMWORLD 2 9\n"
        "1 52 0 3 2 1 8 8 255 0 10 10 2 0 255 0 99 0\n"          /* inside 99: gone */
        "2 52 0 4 1 1 4 4 255 0 20 20 2 0 255 0 3 0\n"           /* 2 in 3 ... */
        "3 52 0 4 1 1 4 4 255 0 30 30 2 0 255 0 2 0\n"           /* ... 3 in 2: a loop */
        "4 52 0 3 2 1 8 8 255 0 40 40 3 0 255 0 0 0\n"           /* flying */
        "5 52 0 2 0 1 1 1 255 0 50 50 0 0 99 0 0 0\n"));         /* an item with a bad id: dropped */
    assert(som_world_find(&r,1)->where==SOM_AT_GROUND&&som_world_find(&r,4)->where==SOM_AT_GROUND);
    assert(som_world_find(&r,2)->where==SOM_AT_GROUND||som_world_find(&r,3)->where==SOM_AT_GROUND);
    assert(!som_world_within(&r,2,3)||!som_world_within(&r,3,2));
    assert(!som_world_find(&r,5));

    /* flight: a stone flies, lands, takes its place on the ground */
    SomWorld f;som_world_init(&f);
    const SomObjEnv env={NULL,open_at,monster_at,NULL};
    SomFlightEvent ev[8];
    SomWorldObject *st=som_world_spawn(&f,SOM_OBJ_KIND_STONE,52,0,112,410,SOM_OBJ_NONE);
    SomObjActor t=actor(0,100,410,1,0,120);
    assert(som_object_interact(&f,&t,st->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&f,&t,st->id,SOM_OBJACT_THROW,0,&bridge)==SOM_OBJ_OK&&st->where==SOM_AT_FLYING);
    assert(som_world_flying(&f,52)&&!som_world_held(&f,0));
    unsigned frames=0;int landed=0;
    while(!landed&&frames<200){
        const unsigned n=som_world_flight_step(&f,52,&env,frames++,ev,8);
        for(unsigned i=0;i<n;i++)landed|=(ev[i].what&SOM_FLY_LANDED)!=0;
    }
    assert(landed&&st->where==SOM_AT_GROUND&&st->x>150&&st->x<300&&frames>10);
    /* an enemy's telekinesis (Wave E): a lifted object stays where the proxy
     * holds it; thrown (foe) it passes monsters and strikes a hero; it lands
     * as an ordinary object again */
    {
        SomWorld g;som_world_init(&g);
        const SomObjEnv fenv={NULL,open_at,monster_at,hero_at};
        SomWorldObject *b=som_world_spawn(&g,SOM_OBJ_KIND_STONE,52,0,330,410,SOM_OBJ_NONE);
        b->where=SOM_AT_FLYING;b->lifted=1;b->fx=330*16;b->fy=410*16;b->fz=20*16;
        for(unsigned k=0;k<30;k++)assert(!som_world_flight_step(&g,52,&fenv,k,ev,8));
        assert(b->x==330&&b->fz==20*16&&b->where==SOM_AT_FLYING);
        b->lifted=0;b->foe=1;b->thrower=0xFF;b->vx=48;b->vy=0;b->vz=50;
        int hero=-1,mon=0;landed=0;
        for(unsigned k=0;k<200&&!landed;k++){
            const unsigned n=som_world_flight_step(&g,52,&fenv,100+k,ev,8);
            for(unsigned i=0;i<n;i++){
                if(ev[i].what&SOM_FLY_HERO){hero=ev[i].hero;assert(ev[i].foe);}
                mon|=(ev[i].what&SOM_FLY_MONSTER)!=0;
                landed|=(ev[i].what&SOM_FLY_LANDED)!=0;
            }
        }
        assert(hero==2&&!mon&&landed&&b->where==SOM_AT_GROUND&&!b->foe&&b->x>=430&&b->x<=450);
    }
    /* no tunnelling: thrown at the 2-px wall at x 300 it stops before it */
    st->x=262;st->y=410;
    t=actor(0,250,410,1,0,120);
    assert(som_object_interact(&f,&t,st->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&f,&t,st->id,SOM_OBJACT_THROW,0,&bridge)==SOM_OBJ_OK);
    int wall=0;landed=0;
    for(unsigned k=0;k<200&&!landed;k++){
        const unsigned n=som_world_flight_step(&f,52,&env,1000+k,ev,8);
        for(unsigned i=0;i<n;i++){wall|=(ev[i].what&SOM_FLY_WALL)!=0;landed|=(ev[i].what&SOM_FLY_LANDED)!=0;}
    }
    assert(wall&&landed&&st->x<300);
    /* a monster in the way is struck once; the stone drops there */
    SomWorldObject *s3=som_world_spawn(&f,SOM_OBJ_KIND_STONE,52,0,372,410,SOM_OBJ_NONE);
    t=actor(1,360,410,1,0,120);
    assert(som_object_interact(&f,&t,s3->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&f,&t,s3->id,SOM_OBJACT_THROW,0,&bridge)==SOM_OBJ_OK&&s3->thrower==1u);
    int struck=0;landed=0;
    for(unsigned k=0;k<200&&!landed;k++){
        const unsigned n=som_world_flight_step(&f,52,&env,2000+k,ev,8);
        for(unsigned i=0;i<n;i++){
            if(ev[i].object!=s3->id)continue;
            if(ev[i].what&SOM_FLY_MONSTER){struck++;assert(ev[i].monster==1&&ev[i].thrower==1u);}
            landed|=(ev[i].what&SOM_FLY_LANDED)!=0;
        }
    }
    assert(struck==1&&landed&&s3->x>=388&&s3->x<=410);
    /* a thrown barrel (heavy: hits like an axe) breaks a crate in its path */
    SomWorldObject *bar=som_world_spawn(&f,SOM_OBJ_KIND_BARREL,52,0,512,600,SOM_OBJ_NONE);
    SomWorldObject *box=som_world_spawn(&f,SOM_OBJ_KIND_CRATE,52,0,536,600,SOM_OBJ_NONE);
    SomWorldObject *loot=som_world_spawn(&f,SOM_OBJ_KIND_STONE,52,0,0,0,SOM_OBJ_NONE);
    loot->where=SOM_AT_INSIDE;loot->parent=box->id;
    t=actor(0,500,600,1,0,220);
    assert(som_object_interact(&f,&t,bar->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
    assert(som_object_interact(&f,&t,bar->id,SOM_OBJACT_THROW,0,&bridge)==SOM_OBJ_OK);
    int broke=0;landed=0;
    for(unsigned k=0;k<200&&!landed;k++){
        const unsigned n=som_world_flight_step(&f,52,&env,3000+k,ev,8);
        for(unsigned i=0;i<n;i++){
            if(ev[i].what&SOM_FLY_OBJECT){assert(ev[i].struck==box->id);broke|=ev[i].struck_result==SOM_HIT_DESTROYED;}
            landed|=(ev[i].what&SOM_FLY_LANDED)!=0;
        }
    }
    assert(broke&&box->state==SOM_OBJ_DESTROYED&&loot->where==SOM_AT_GROUND&&bar->durability<bar->max_durability);
    /* a map change ends a flight on the ground */
    SomWorldObject *s4=som_world_spawn(&f,SOM_OBJ_KIND_STONE,52,0,112,700,SOM_OBJ_NONE);
    t=actor(0,100,700,1,0,120);
    som_object_interact(&f,&t,s4->id,SOM_OBJACT_PICKUP,0,&bridge);som_object_interact(&f,&t,s4->id,SOM_OBJACT_THROW,0,&bridge);
    som_world_flight_step(&f,53,&env,4000,ev,8);
    assert(s4->where==SOM_AT_GROUND);

    /* queries for companions and villagers: nearest first, by capability */
    SomWorld q;som_world_init(&q);
    som_world_spawn(&q,SOM_OBJ_KIND_STONE,52,0,300,300,SOM_OBJ_NONE);
    som_world_spawn(&q,SOM_OBJ_KIND_BARREL,52,0,120,100,SOM_OBJ_NONE);
    som_world_spawn(&q,SOM_OBJ_KIND_STONE,52,0,110,100,SOM_OBJ_NONE);
    som_world_spawn(&q,SOM_OBJ_KIND_STONE,52,1,105,100,SOM_OBJ_NONE);   /* other layer */
    uint32_t ids[8];
    assert(som_world_query(&q,52,0,100,100,64,SOM_OBJ_THROWABLE,ids,8)==2u&&ids[0]==3u&&ids[1]==2u);
    assert(som_world_query(&q,52,0,100,100,64,SOM_OBJ_CONTAINER,ids,8)==1u&&ids[0]==2u);
    assert(som_world_query(&q,52,0,100,100,500,SOM_OBJ_THROWABLE,ids,1)==1u&&ids[0]==3u);

    /* art: chest and icons from synthetic ROM bytes; checksum refusal */
    static uint8_t chars[SOM_CHEST_BYTES];
    for(unsigned i=0;i<SOM_CHEST_BYTES;i++)chars[i]=(uint8_t)(i*37u+11u);
    SomObjArt art;
    assert(!som_obj_art_chest(&art,chars,0x1234u));
    assert(som_obj_art_chest(&art,chars,som_obj_fnv(chars,SOM_CHEST_BYTES))&&art.ready&&art.bottom==SOM_OBJ_ART_H-1);
    for(int y=0;y<SOM_OBJ_ART_H-24;y++)for(int x=0;x<SOM_OBJ_ART_W;x++)assert(!art.px[y][x]);   /* 24 high */
    for(int y=SOM_OBJ_ART_H-24;y<SOM_OBJ_ART_H;y++)for(int x=0;x<8;x++)assert(art.px[y][x]==art.px[y][23-x]); /* mirrored */
    static uint8_t icons[96u*SOM_NATIVE_ITEMS],colours[10u*SOM_NATIVE_ITEMS];
    memset(icons,0xFF,sizeof(icons));                           /* all 7: clear */
    for(unsigned i=0;i<sizeof(colours);i++)colours[i]=(uint8_t)i;
    icons[96u*2u+0u]=0x80;icons[96u*2u+1u]=0x00;icons[96u*2u+16u]=0x00;   /* item 2: top-left pixel value 1 */
    assert(som_obj_art_icon(&art,icons,colours,2)&&art.px[SOM_OBJ_ART_H-16][(SOM_OBJ_ART_W-16)/2]==1u);
    unsigned opaque=0;for(int y=0;y<SOM_OBJ_ART_H;y++)for(int x=0;x<SOM_OBJ_ART_W;x++)opaque+=art.px[y][x]!=0;
    assert(opaque==1u&&!som_obj_art_icon(&art,icons,colours,SOM_NATIVE_ITEMS));
    som_obj_art_placeholder(&art,SOM_OBJ_KIND_STONE);assert(art.ready&&art.bottom==SOM_OBJ_ART_H-1);
    som_obj_art_placeholder(&art,SOM_OBJ_KIND_CRATE);assert(art.ready);

    /* cost: the context choice and a flight step with the registry full */
    SomWorld big;som_world_init(&big);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)som_world_spawn(&big,SOM_OBJ_KIND_STONE,52,0,(int32_t)(40+i*9),300,SOM_OBJ_NONE);
    SomObjActor b=actor(0,100,300,1,0,120);
    /* companions gather: nearest native item within the radius, turned toward it, then in reach */
    {   SomWorld gw;som_world_init(&gw);
        SomWorldObject *it=som_world_spawn(&gw,SOM_OBJ_KIND_ITEM,52,0,100,118,SOM_OBJ_NONE);
        it->item=0;
        som_world_spawn(&gw,SOM_OBJ_KIND_STONE,52,0,104,100,SOM_OBJ_NONE);     /* not a native item */
        som_world_spawn(&gw,SOM_OBJ_KIND_ITEM,52,1,100,104,SOM_OBJ_NONE);      /* other floor */
        SomObjActor ga;memset(&ga,0,sizeof(ga));ga.who=1;ga.map=52;ga.x=100;ga.y=100;ga.dx=-1;ga.strength=120;
        SomObjActor gt;
        assert(som_obj_gather_pick(&gw,&ga,24,&gt)==it->id&&gt.dx==0&&gt.dy==1&&som_obj_in_reach(&gt,it));
        assert(!som_obj_gather_pick(&gw,&ga,10,&gt));
        ga.map=53;assert(!som_obj_gather_pick(&gw,&ga,24,&gt));
    }
    /* telekinesis on world objects: nearest movable, not too near; pulled pixel by pixel, a wall stops it */
    {   SomWorld tw;som_world_init(&tw);
        SomWorldObject *near=som_world_spawn(&tw,SOM_OBJ_KIND_BAG,52,0,110,100,SOM_OBJ_NONE);
        SomWorldObject *bag=som_world_spawn(&tw,SOM_OBJ_KIND_BAG,52,0,200,100,SOM_OBJ_NONE);
        som_world_spawn(&tw,SOM_OBJ_KIND_CAMPFIRE,52,0,150,100,SOM_OBJ_NONE);   /* not movable */
        som_world_spawn(&tw,SOM_OBJ_KIND_BAG,52,1,140,100,SOM_OBJ_NONE);        /* other floor */
        assert(som_obj_tk_pick(&tw,52,0,100,100,160,28)==bag->id&&near);          /* 10 px: already in reach */
        assert(!som_obj_tk_pick(&tw,52,0,100,100,60,28)&&!som_obj_tk_pick(&tw,53,0,100,100,160,28));
        const SomObjEnv env={NULL,test_open_tk,NULL,NULL};
        int r=0,frames=0;
        while((r=som_obj_tk_step(&tw,bag->id,52,0,100,100,3,28,&env))==1)frames++;
        assert(r==2&&bag->x<=128&&bag->x>=126&&bag->y==100&&frames<30);
        bag->x=200;assert(som_obj_tk_step(&tw,bag->id,52,0,100,100,3,28,&env)==1);
        bag->x=304;assert(som_obj_tk_step(&tw,bag->id,52,0,100,100,3,28,&env)==-1);  /* x 302 is a wall, y already lined up: blocked */
        assert(som_obj_tk_step(&tw,bag->id,53,0,100,100,3,28,&env)==-1);          /* other map */
    }
    const clock_t c0=clock();
    for(unsigned i=0;i<20000u;i++){uint32_t o2,t2;(void)som_object_context(&big,&b,&o2,&t2);
                                   (void)som_world_flight_step(&big,52,&env,i,ev,8);}
    const double us=(double)(clock()-c0)*1e6/CLOCKS_PER_SEC/20000.0;
    printf("object layer, %u objects on the map: %.2f us per frame (context + flight scan, x86)\n",SOM_OBJ_MAX,us);
    {   /* B on items (2026-12-16): underfoot picks up whatever way the hero faces;
         * a barrel ahead is left to the game's swing; held hands: none */
        SomWorld b;som_world_init(&b);
        SomWorldObject *herb=som_world_spawn(&b,SOM_OBJ_KIND_ITEM,52,0,100,100,4);
        SomWorldObject *barrel=som_world_spawn(&b,SOM_OBJ_KIND_BARREL,52,0,300,100,SOM_OBJ_NONE);
        assert(herb&&barrel);
        uint32_t id=0,target=0;
        SomObjActor on=actor(0,106,104,0,-1,120);                  /* on the herb, facing away */
        assert(som_object_b_action(&b,&on,16,&id,&target)==SOM_OBJACT_PICKUP&&id==herb->id);
        SomObjActor off=actor(0,140,100,1,0,120);                  /* 40 px off, facing it */
        assert(som_obj_underfoot(&b,&off,16)==0);
        SomObjActor at_barrel=actor(0,288,100,1,0,220);            /* a barrel ahead: the swing's */
        assert(som_object_b_action(&b,&at_barrel,16,&id,&target)==SOM_OBJACT_NONE&&id==0);
        SomObjActor other_floor=on;other_floor.layer=1;
        assert(som_object_b_action(&b,&other_floor,16,&id,&target)==SOM_OBJACT_NONE);
        SomWorldObject *stone=som_world_spawn(&b,SOM_OBJ_KIND_STONE,52,0,500,100,SOM_OBJ_NONE);
        SomObjActor on_stone=actor(0,500,108,1,0,120);
        assert(stone&&som_object_b_action(&b,&on_stone,16,&id,&target)==SOM_OBJACT_PICKUP&&id==stone->id);
        assert(som_object_interact(&b,&on_stone,stone->id,SOM_OBJACT_PICKUP,0,&bridge)==SOM_OBJ_OK);
        assert(som_object_b_action(&b,&on_stone,16,&id,&target)==SOM_OBJACT_NONE);   /* carrying: B throws */
    }
    puts("PASS: object catalogue, actions, containers, native items, persistence, flight, queries, art, B on items");
    return 0;
}
