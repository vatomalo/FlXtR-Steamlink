#define _POSIX_C_SOURCE 199309L
/* Phase E0: scalable world infrastructure (src/som_world_objects.h,
 * som_world_space.h, som_world_store.h). Acceptance items 1, 2, 3, 8, 9,
 * 14 and 22 of docs/SOM-PHASE-E-MANA-VIVA.md; items that need the native
 * engine have real-ROM scenarios (tools/som_headless/scenarios/world_*.txt). */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../src/som_object_actions.h"

static uint8_t ram[0x20000];
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint8_t *actor(unsigned k){return ram+0xE000u+0x200u*k;}
static void stand(unsigned k,unsigned x,unsigned y){uint8_t *a=actor(k);memset(a,0,0x200);a[0]=1;put16(a+2,x);put16(a+4,y);}
static unsigned ax(unsigned k){return actor(k)[2]|actor(k)[3]<<8;}
static unsigned ay(unsigned k){return actor(k)[4]|actor(k)[5]<<8;}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}

static SomWorld w,r,big;
static char text[1u<<20];

/* brute force: what the index must agree with */
static int blocks_slow(SomWorld *v,unsigned map,unsigned layer,int32_t x,int32_t y){
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&v->obj[i];
        if(som_obj_on_ground(o)&&(som_obj_caps(o)&SOM_OBJ_SOLID)&&o->map==map&&o->layer==layer&&
           som_obj_foot_inside(o,x,y))return 1;
    }
    return 0;
}
/* one frame of the per-frame object work on `map` */
static void frame(SomWorld *v,unsigned map,unsigned long f){
    som_world_before(v,ram);
    put16(actor(0)+2,ax(0)+1u);
    som_world_collide(v,ram,map);
    SomEnvAttack a;memset(&a,0,sizeof(a));a.x=(int32_t)ax(0)+12;a.y=(int32_t)ay(0)-8;a.w=24;a.h=16;a.attack_id=(uint32_t)(f/30u+1u);
    som_world_attack(v,map,&a,f,NULL,NULL,0);
}

int main(void){
    /* --- identity: a generated object's id comes from its key --- */
    som_world_init(&w);som_world_init(&r);
    SomWorldObject *g1=som_world_spawn_keyed(&w,SOM_OBJ_KIND_BARREL,292,0,100,100,SOM_OBJ_NONE,0x1234567u);
    SomWorldObject *g2=som_world_spawn_keyed(&r,SOM_OBJ_KIND_BARREL,292,0,100,100,SOM_OBJ_NONE,0x1234567u);
    assert(g1&&g2&&g1->id==g2->id&&g1->id>=SOM_OBJ_GEN_ID&&g1->origin==0x1234567u);
    SomWorldObject *m1=som_world_spawn(&w,SOM_OBJ_KIND_STONE,292,0,120,100,SOM_OBJ_NONE);
    assert(m1->id==1u&&m1->id<SOM_OBJ_GEN_ID);                       /* hand-placed: its own namespace */
    /* the same key again (a clash) takes another id, never a duplicate */
    SomWorldObject *g3=som_world_spawn_keyed(&w,SOM_OBJ_KIND_CRATE,292,0,140,100,SOM_OBJ_NONE,0x1234567u);
    assert(g3&&g3->id!=g1->id&&g3->id>=SOM_OBJ_GEN_ID);
    assert(!som_world_spawn(&w,SOM_OBJ_KIND_STONE,292,0,-4,10,SOM_OBJ_NONE));     /* invalid coordinates */
    assert(!som_world_spawn(&w,SOM_OBJ_KIND_STONE,292,0,10,SOM_OBJ_COORD_MAX+1,SOM_OBJ_NONE));
    assert(som_world_validate(&w)==SOM_WV_OK);

    /* --- placement keys: a hash set; thousands, removal keeps it sound --- */
    som_world_init(&w);
    for(uint32_t k=1;k<12000u;k+=2u)assert(som_world_mark_placed(&w,k*2654435761u|1u));
    assert(w.placed_count==6000u&&som_world_was_placed(&w,7u*2654435761u|1u)&&!som_world_was_placed(&w,2u));
    for(uint32_t k=1;k<4000u;k+=2u)som_world_forget_key(&w,k*2654435761u|1u);
    assert(w.placed_count==4000u&&!som_world_was_placed(&w,7u*2654435761u|1u)&&
           som_world_was_placed(&w,4001u*2654435761u|1u));
    for(uint32_t k=4001;k<12000u;k+=2u)assert(som_world_was_placed(&w,k*2654435761u|1u));
    assert(som_world_validate(&w)==SOM_WV_OK);

    /* --- 1. more than 100 objects on one map, thousands elsewhere --- */
    som_world_init(&big);
    som_world_enter_map(&big,10);
    for(unsigned i=0;i<150u;i++)
        assert(som_world_spawn(&big,SOM_OBJ_KIND_STONE,10,0,(int32_t)(32+(i%15u)*40u),(int32_t)(32+(i/15u)*40u),SOM_OBJ_NONE));
    /* 3000 barrels on 60 other maps: spawned on each map in turn, archived on leaving */
    for(unsigned m=100;m<160u;m++){
        som_world_enter_map(&big,m);
        for(unsigned i=0;i<50u;i++)
        {
            const uint32_t key=(m*1000u+i)*2654435761u|1u;
            assert(som_world_spawn_keyed(&big,SOM_OBJ_KIND_BARREL,m,0,(int32_t)(40+i*24u),300,SOM_OBJ_NONE,key));
            assert(som_world_mark_placed(&big,key));
        }
    }
    SomWorldPaging pg=som_world_enter_map(&big,10);
    assert(pg.in==150u&&pg.left==0u&&big.archived==3000u);
    assert(som_world_active_count(&big)==150u&&som_world_validate(&big)==SOM_WV_OK);
    pg=som_world_enter_map(&big,123);
    assert(pg.out==150u&&pg.in==50u&&som_world_active_count(&big)==50u);
    pg=som_world_enter_map(&big,10);
    assert(som_world_active_count(&big)==150u&&big.archived==3000u);

    /* --- 2./22. per-frame work does not grow with unloaded maps' records --- */
    static SomWorld small;som_world_init(&small);som_world_enter_map(&small,10);
    for(unsigned i=0;i<150u;i++)
        som_world_spawn(&small,SOM_OBJ_KIND_STONE,10,0,(int32_t)(32+(i%15u)*40u),(int32_t)(32+(i/15u)*40u),SOM_OBJ_NONE);
    stand(0,600,700);
    double t0=now();for(unsigned long f=0;f<20000ul;f++)frame(&small,10,f);
    double t1=now();for(unsigned long f=0;f<20000ul;f++)frame(&big,10,f);
    double t2=now();
    const double us_small=(t1-t0)/20000.0*1e6,us_big=(t2-t1)/20000.0*1e6;
    printf("per-frame object work, 150 objects on the map: %.3f us with no other records, %.3f us with %u archived (x86)\n",
           us_small,us_big,big.archived);
    assert(us_big<us_small*1.5+0.2);
    assert(big.space.builds<20u);                       /* the index is not rebuilt every frame */

    /* --- 14. swept collision: a 40 px dash cannot pass through a barrel --- */
    som_world_init(&w);som_world_enter_map(&w,52);
    SomWorldObject *bar=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,220,400,SOM_OBJ_NONE);
    stand(0,190,400);som_world_before(&w,ram);put16(actor(0)+2,250);     /* from left of it to right of it */
    assert(!blocks_slow(&w,52,0,250,400));                                /* the end point alone is free */
    assert(som_world_collide(&w,ram,52)==1u&&ax(0)<220u-8u&&ay(0)==400u);
    /* a teleport (Kawarimi, a warp: > 96 px) to a free spot is left alone */
    stand(0,100,400);som_world_before(&w,ram);put16(actor(0)+2,330);
    assert(som_world_collide(&w,ram,52)==0u&&ax(0)==330u);
    /* a teleport into the barrel is held at its start */
    stand(0,100,400);som_world_before(&w,ram);put16(actor(0)+2,220);
    assert(som_world_collide(&w,ram,52)==1u&&ax(0)==100u);
    /* diagonal dash against it slides along the free axis */
    stand(0,200,380);som_world_before(&w,ram);put16(actor(0)+2,240);put16(actor(0)+4,420);
    assert(som_world_collide(&w,ram,52)==1u&&!blocks_slow(&w,52,0,(int32_t)ax(0),(int32_t)ay(0)));
    /* index and brute force agree everywhere around a crowd */
    for(unsigned i=0;i<40u;i++)som_world_spawn(&w,(i&1u)?SOM_OBJ_KIND_CRATE:SOM_OBJ_KIND_CHEST,52,i&2u?1u:0u,
                                               (int32_t)(40+(i*37u)%400u),(int32_t)(60+(i*53u)%300u),SOM_OBJ_NONE);
    for(int y=0;y<420;y+=3)for(int x=0;x<460;x+=3)for(unsigned l=0;l<2u;l++)
        assert(som_world_blocks(&w,52,l,x,y)==blocks_slow(&w,52,l,x,y));
    assert(som_world_validate(&w)==SOM_WV_OK);
    (void)bar;

    /* --- paging keeps containers with their contents, carried ones travel --- */
    som_world_init(&w);som_world_enter_map(&w,52);
    SomObjActor hero={0,52,0,200,300,1,0,255};
    SomWorldObject *chest=som_world_spawn(&w,SOM_OBJ_KIND_CHEST,52,0,212,300,SOM_OBJ_NONE);
    SomWorldObject *crate=som_world_spawn(&w,SOM_OBJ_KIND_CRATE,52,0,200,330,SOM_OBJ_NONE);
    SomWorldObject *stone=som_world_spawn(&w,SOM_OBJ_KIND_STONE,52,0,190,300,SOM_OBJ_NONE);
    SomWorldObject *candle=som_world_spawn(&w,SOM_OBJ_KIND_CANDLE,52,0,190,300,SOM_OBJ_NONE);
    const uint32_t chest_id=chest->id,crate_id=crate->id,stone_id=stone->id,candle_id=candle->id;
    chest->flags|=SOM_OBJF_OPEN;
    stone->where=SOM_AT_INSIDE;stone->parent=chest_id;
    candle->where=SOM_AT_INSIDE;candle->parent=crate_id;
    crate->where=SOM_AT_HELD;crate->holder=0;
    som_world_carry(&w,0,60,0,100,100);                 /* the hero walks into map 60 with the crate */
    som_world_enter_map(&w,60);
    assert(som_world_find(&w,crate_id)&&som_world_find(&w,candle_id));        /* travelled */
    assert(!som_world_find(&w,chest_id)&&!som_world_find(&w,stone_id));       /* archived with map 52 */
    assert(som_world_find_record(&w,stone_id)->map==52u&&som_world_validate(&w)==SOM_WV_OK);
    som_object_interact(&w,&(SomObjActor){0,60,0,100,100,0,1,255},crate_id,SOM_OBJACT_DROP,0,NULL);
    som_world_enter_map(&w,52);
    assert(som_world_find(&w,chest_id)&&som_world_find(&w,stone_id)->parent==chest_id);
    assert(!som_world_find(&w,crate_id)&&som_world_find_record(&w,candle_id)->map==60u);   /* its child went with it */
    (void)hero;

    /* --- 9. destroyed objects: debris, then only the key remains --- */
    som_world_init(&w);som_world_enter_map(&w,292);
    SomWorldObject *gb=som_world_spawn_keyed(&w,SOM_OBJ_KIND_BARREL,292,0,100,100,0,0x77777u);
    som_world_mark_placed(&w,0x77777u);
    gb->state=SOM_OBJ_DESTROYED;gb->broke_at=1000;
    assert(som_world_compact(&w,1010)==0u);           /* debris still flying */
    assert(som_world_compact(&w,1100)==0u);           /* its Candy not given yet (ring full) */
    gb->released=1;
    assert(som_world_compact(&w,1100)==1u&&som_world_active_count(&w)==0u&&som_world_was_placed(&w,0x77777u));

    /* --- persistence: format 4, checksum, ROM, transactional, migration --- */
    big.rom=0x1122334455667788ull;big.owner=0xAAull;big.seed=0x5EED0001u;
    const size_t n=som_world_save_text(&big,text,sizeof(text));
    assert(n&&n<=som_world_text_bound(&big)&&!strncmp(text,"SOMWORLD 4 ",11)&&strstr(text,"\nEND 3150 3000 "));
    int why=0;
    som_world_init(&r);
    assert(som_world_load_text_ex(&r,text,big.rom,&why)&&why==SOM_WL_OK);
    assert(r.owner==0xAAull&&r.rom==big.rom&&r.placed_count==big.placed_count);
    assert(som_world_active_count(&r)+r.archived==3150u);
    som_world_enter_map(&r,10);
    assert(som_world_active_count(&r)==150u&&som_world_validate(&r)==SOM_WV_OK);
    /* one changed byte anywhere: refused, and r is left as it was */
    const uint32_t keep_gen=r.gen;
    char *mid=text+n/2;while(*mid<'0'||*mid>'8')mid++;
    (*mid)++;
    assert(!som_world_load_text_ex(&r,text,big.rom,&why)&&why==SOM_WL_CORRUPT&&r.gen==keep_gen);
    (*mid)--;
    /* an interrupted write (a cut-off file) */
    char saved=text[n-40];text[n-40]=0;
    assert(!som_world_load_text_ex(&r,text,big.rom,&why)&&why==SOM_WL_CORRUPT);
    text[n-40]=saved;
    /* another ROM */
    assert(!som_world_load_text_ex(&r,text,0x99ull,&why)&&why==SOM_WL_ROM);
    assert(som_world_load_text_ex(&r,text,big.rom,&why));
    /* a duplicate id in a checksummed file: refused as a whole */
    {
        static char dup[4096];
        som_world_init(&w);w.rom=1;
        som_world_spawn(&w,SOM_OBJ_KIND_STONE,1,0,10,10,SOM_OBJ_NONE);
        size_t k=som_world_save_text(&w,dup,sizeof(dup));
        assert(k);
        char *row=strchr(dup,'\n')+1,*end=strstr(dup,"END ");
        const size_t rowlen=(size_t)(end-row);
        memmove(end+rowlen,end,strlen(end)+1);memcpy(end,row,rowlen);     /* the row twice */
        char *e=strstr(dup,"END ");
        snprintf(e,64,"END 2 0 %08lx\n",(unsigned long)som_world_fnv(dup,(size_t)(e-dup)));
        assert(!som_world_load_text_ex(&r,dup,1,&why)&&why==SOM_WL_CORRUPT);
    }
    /* migration: a format-3 file loads; its next save is format 4, stamped */
    assert(som_world_load_text_ex(&r,"SOMWORLD 3 3\n1 292 0 0 1 1 4 4 255 0 40 40 0 0 255 0 0 0 0\n"
                                     "2 292 0 5 4 1 1 1 255 0 60 40 0 0 255 4 0 0 4097\nP 4097\n",0xBEEFull,&why));
    assert(r.rom==0xBEEFull&&r.placed_count==1u&&som_world_find(&r,2)->origin==4097u&&r.next_id==3u);
    assert(som_world_save_text(&r,text,sizeof(text))&&!strncmp(text,"SOMWORLD 4 3 000000000000beef ",30));
    assert(som_world_validate(&r)==SOM_WV_OK);

    /* --- archive full: objects stay active, nothing is lost --- */
    som_world_init(&w);
    w.archived=SOM_WORLD_RECORDS;                          /* pretend it is full */
    for(unsigned i=0;i<SOM_WORLD_RECORDS;i++)w.archive[i].map=999,w.archive[i].id=SOM_OBJ_GEN_ID+i,w.archive[i].kind=0,
        w.archive[i].state=SOM_OBJ_INTACT,w.archive[i].durability=w.archive[i].max_durability=4;
    som_world_enter_map(&w,1);
    som_world_spawn(&w,SOM_OBJ_KIND_STONE,1,0,10,10,SOM_OBJ_NONE);
    pg=som_world_enter_map(&w,2);
    assert(pg.left==1u&&som_world_active_count(&w)==1u);

    printf("PASS: world E0: key ids, key set, 150 objects + 3000 archived, flat per-frame cost, swept collision, "
           "paging with containers, compaction, format 4 (checksum, ROM, transactional, migration)\n");
    return 0;
}
