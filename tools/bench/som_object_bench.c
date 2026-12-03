/* Microbenchmark of the Phase E object layer per frame (som_world_objects.h,
 * som_object_actions.h, som_destruction_fx.h): N objects drawn on screen
 * with depth occlusion (a mix of 24 x 32 barrels and 16 x 16 items), the
 * L2 + A context choice, collision for 12 actors, three swings tested,
 * M objects in flight with a 1-px wall/monster sweep, S shatters at once.
 * Synthetic pictures, frame and map; no game data.
 * Usage: som-object-bench [frames]; prints us per frame for each case at
 * 256x224 and 512x448 (XRGB8888). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../src/som_destruction_fx.h"
#include "../../src/som_object_actions.h"
#include "../../src/som_object_art.h"
static double now_us(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e6+t.tv_nsec/1e3;}
static uint8_t ram[0x20000];
static int open_at(void *c,int x,int y,unsigned l){(void)c;(void)y;(void)l;return x>8&&x<250;}
static int monster_at(void *c,int x,int y,unsigned l){(void)c;(void)l;return (x>=200&&x<=212&&y>=170&&y<=200)?0:-1;}

static double run(unsigned frames,unsigned objects,unsigned flying,unsigned shatters,int hd){
    uint8_t chars[SOM_BARREL_BYTES];for(unsigned i=0;i<sizeof(chars);i++)chars[i]=(uint8_t)(i*37u+11u);
    SomObjArt big;som_obj_art_barrel(&big,chars,0);
    static uint8_t icons[96u*SOM_NATIVE_ITEMS],colours[10u*SOM_NATIVE_ITEMS];
    for(unsigned i=0;i<sizeof(icons);i++)icons[i]=(uint8_t)(i*13u+5u);
    SomObjArt small;som_obj_art_icon(&small,icons,colours,0);
    SomWorld w;som_world_init(&w);
    for(unsigned i=0;i<objects;i++)
        som_world_spawn(&w,(i&1u)?SOM_OBJ_KIND_STONE:SOM_OBJ_KIND_BARREL,52,0,
                        (int32_t)(16+(i%10u)*24u),(int32_t)(40+(i/10u)*26u),SOM_OBJ_NONE);
    SomWorldObject gone=w.obj[0];gone.state=SOM_OBJ_DESTROYED;
    for(unsigned k=0;k<12u;k++){uint8_t *a=ram+0xE000u+0x200u*k;a[0]=1;a[2]=(uint8_t)(60+10*k);a[4]=130;}
    const unsigned W=hd?512u:256u,H=hd?448u:224u;
    uint32_t *frame=calloc(W*H,4);uint8_t *depth=calloc(256u*224u,1);
    for(unsigned i=0;i<256u*224u;i++)depth[i]=(uint8_t)(i%7u?42:46);
    SomFxBox front[2]={{90,100,120,140},{150,100,170,140}};
    SomFxTarget t={(uint8_t*)frame,W,H,W*4u,1,hd?2u:1u,hd?2u:1u,depth,256,front,2,0};
    SomFxPool pool;som_fx_clear(&pool);SomEnvSwings sw={0};
    const SomObjEnv env={NULL,open_at,monster_at};
    SomObjActor actor;memset(&actor,0,sizeof(actor));actor.map=52;actor.x=100;actor.y=130;actor.dx=1;actor.strength=220;
    SomFlightEvent ev[8];
    const double t0=now_us();
    for(unsigned f=0;f<frames;f++){
        /* keep `flying` objects in the air: relaunch the ones that landed */
        unsigned air=0;
        for(unsigned i=0;i<SOM_OBJ_MAX&&air<flying;i++){
            SomWorldObject *o=&w.obj[i];
            if(o->state==SOM_OBJ_FREE)continue;
            if(o->where!=SOM_AT_FLYING){
                o->state=SOM_OBJ_INTACT;o->durability=o->max_durability;
                o->where=SOM_AT_FLYING;o->fx=(40+(int32_t)i)*16;o->fy=(150+(int32_t)(i%4u)*10)*16;o->fz=12*16;
                o->vx=48;o->vy=0;o->vz=14;o->thrower=0;
            }
            air++;
        }
        while(som_fx_active(&pool)<shatters)som_fx_shatter(&pool,&gone,&big,f);
        som_world_before(&w,ram);
        for(unsigned k=0;k<12u;k++)ram[0xE002u+0x200u*k]^=1u;
        som_world_collide(&w,ram,52);
        for(unsigned who=0;who<3u;who++){SomEnvAttack a;if(som_env_attack_of(ram,who,1,&sw,&a))som_world_attack(&w,52,&a,f,NULL,NULL,0);}
        uint32_t oid,tid;(void)som_object_context(&w,&actor,&oid,&tid);
        if(som_world_flying(&w,52))som_world_flight_step(&w,52,&env,f,ev,8);
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&w.obj[i];
            if(o->state==SOM_OBJ_FREE||!som_obj_live(o))continue;
            const int lift=o->where==SOM_AT_FLYING?(int)(o->fz>>4):0;
            som_fx_draw_object(&t,(i&1u)?&small:&big,o,(int)o->x,(int)o->y-lift,f);
        }
        som_fx_step(&pool,f);
        for(unsigned i=0;i<SOM_FX_MAX;i++)som_fx_draw_shatter(&t,&big,&pool.fx[i],0,0,f);
    }
    const double us=(now_us()-t0)/frames;
    free(frame);free(depth);
    return us;
}
/* Wave C per-frame additions with 64 objects on the map: the companion
 * gather scan (2 companions; the proxy does it once every 30 frames) and
 * one telekinesis pull step (every frame while pulling). */
static double run_wave_c(unsigned frames){
    SomWorld w;som_world_init(&w);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=som_world_spawn(&w,(i%3u)?SOM_OBJ_KIND_BAG:SOM_OBJ_KIND_ITEM,52,0,
                                         (int32_t)(16+(i%10u)*24u),(int32_t)(40+(i/10u)*26u),SOM_OBJ_NONE);
        if(o&&o->kind==SOM_OBJ_KIND_ITEM)o->item=0;
    }
    const SomObjEnv env={NULL,open_at,NULL};
    SomObjActor a;memset(&a,0,sizeof(a));a.map=52;a.x=300;a.y=300;a.dy=1;a.strength=120;
    const uint32_t pull=w.obj[63].id;volatile uint32_t sink=0;
    const double t0=now_us();
    for(unsigned f=0;f<frames;f++){
        SomObjActor t;
        a.who=1;sink+=som_obj_gather_pick(&w,&a,24,&t);
        a.who=2;sink+=som_obj_gather_pick(&w,&a,24,&t);
        sink+=som_obj_tk_pick(&w,52,0,120,120,160,6);
        SomWorldObject *o=som_world_find(&w,pull);
        if(som_obj_tk_step(&w,pull,52,0,120,120,3,6,&env)!=1&&o){o->x=230;o->y=200;}
    }
    (void)sink;
    return (now_us()-t0)/frames;
}
int main(int argc,char **argv){
    const unsigned frames=argc>1?(unsigned)atoi(argv[1]):1000u;
    static const unsigned cases[][3]={{0,0,0},{20,0,0},{50,0,0},{64,0,0},{20,4,0},{20,0,4},{64,8,4}};
    for(unsigned c=0;c<sizeof(cases)/sizeof(cases[0]);c++){
        const double a=run(frames,cases[c][0],cases[c][1],cases[c][2],0);
        const double b=run(frames,cases[c][0],cases[c][1],cases[c][2],1);
        printf("%2u objects on screen, %u flying, %u shatters: %7.1f us (256x224)  %7.1f us (512x448 HD)\n",
               cases[c][0],cases[c][1],cases[c][2],a,b);
    }
    printf("Wave C, 64 objects: 2 gather scans + telekinesis pick + pull step: %7.2f us a frame\n",
           run_wave_c(frames*10u));
    return 0;
}
