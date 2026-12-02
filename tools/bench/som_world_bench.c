/* Microbenchmark of the world-object frame work (som_world_objects.h,
 * som_destruction_fx.h): per frame, 3 barrels drawn with depth occlusion,
 * one shatter in flight, three swings tested, collision for 12 actors.
 * Synthetic picture and frame; no game data. Usage: som-world-bench [frames]
 * (prints microseconds per frame for 256x224 and 512x448 HD XRGB8888). */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../src/som_destruction_fx.h"
static double now_us(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e6+t.tv_nsec/1e3;}
static uint8_t ram[0x20000];
int main(int argc,char **argv){
    const unsigned frames=argc>1?(unsigned)atoi(argv[1]):2000u;
    uint8_t chars[SOM_BARREL_BYTES];
    for(unsigned i=0;i<sizeof(chars);i++)chars[i]=(uint8_t)(i*37u+11u);
    SomObjArt art;som_obj_art_barrel(&art,chars,0);
    SomWorld w;som_world_init(&w);
    for(int i=0;i<3;i++)som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,100+40*i,120,SOM_OBJ_NONE);
    SomWorldObject gone=w.obj[0];gone.state=SOM_OBJ_DESTROYED;
    for(unsigned k=0;k<12u;k++){uint8_t *a=ram+0xE000u+0x200u*k;a[0]=1;a[2]=(uint8_t)(60+10*k);a[4]=130;}
    for(int hd=0;hd<2;hd++){
        const unsigned W=hd?512u:256u,H=hd?448u:224u;
        uint32_t *frame=calloc(W*H,4);uint8_t *depth=calloc(256u*224u,1);
        for(unsigned i=0;i<256u*224u;i++)depth[i]=(uint8_t)(i%7u?42:46);
        SomFxBox front[2]={{90,100,120,140},{150,100,170,140}};
        SomFxTarget t={(uint8_t*)frame,W,H,W*4u,1,hd?2u:1u,hd?2u:1u,depth,256,front,2,0};
        SomFxPool pool;som_fx_clear(&pool);SomEnvSwings sw={0};
        const double t0=now_us();
        for(unsigned f=0;f<frames;f++){
            if(!som_fx_active(&pool))som_fx_shatter(&pool,&gone,&art,f);
            som_world_before(&w,ram);
            for(unsigned k=0;k<12u;k++)ram[0xE002u+0x200u*k]^=1u;
            som_world_collide(&w,ram,52);
            for(unsigned who=0;who<3u;who++){SomEnvAttack a;if(som_env_attack_of(ram,who,1,&sw,&a))som_world_attack(&w,52,&a,f,NULL,NULL,0);}
            for(unsigned i=0;i<3u;i++)som_fx_draw_object(&t,&art,&w.obj[i],100+40*(int)i,120,f);
            som_fx_step(&pool,f);
            for(unsigned i=0;i<SOM_FX_MAX;i++)som_fx_draw_shatter(&t,&art,&pool.fx[i],0,0,f);
        }
        printf("%s: %.1f us/frame (3 barrels + 1 shatter + 12-actor collision)\n",hd?"512x448 HD":"256x224",(now_us()-t0)/frames);
        free(frame);free(depth);
    }
    return 0;
}
