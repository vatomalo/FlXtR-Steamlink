#include <assert.h>
#include <stdio.h>
#include "../src/som_environment.h"

static uint8_t ram[0x20000];
static uint8_t native[0x20000];

static void tile(unsigned x,unsigned y,unsigned id){
    ram[0x10000+y*128+x]=(uint8_t)id;
}
static unsigned surface(const SomEnvironment *env,unsigned x,unsigned y,uint32_t now){
    const int index=som_env_find(env,som_env_key(x,y,0));
    return index<0?SOM_ENV_CLEAR:som_env_surface(&env->cells[index],now);
}

int main(void){
    SomEnvironment env={0},restored={0};
    SomAoeCache cache={0};
    uint8_t save[SOM_ENV_SAVE_SIZE];
    const uint64_t rom=UINT64_C(0xcc00d32443fbf85a);
    const SomAoeMask *circle=som_aoe_get(&cache,SOM_AOE_CIRCLE,1);
    assert(circle&&circle->count==5);
    assert(som_aoe_get(&cache,SOM_AOE_CIRCLE,1)==circle);
    assert(som_aoe_get(&cache,SOM_AOE_RING,2)->count==8);
    assert(som_aoe_get(&cache,SOM_AOE_LINE,4)->count==5);
    assert(som_aoe_get(&cache,SOM_AOE_CONE,4)->count<som_aoe_get(&cache,SOM_AOE_CIRCLE,4)->count);
    assert(cache.hits==1&&cache.misses==5);
    assert(!som_aoe_get(&cache,SOM_AOE_CIRCLE,SOM_AOE_MAX_RADIUS+1));

    ram[0xC1]=ram[0xC3]=2;                 /* 32 x 32 tiles */
    ram[0x4D]=0xC0;ram[0xDC]=128;
    som_env_put(ram+0x1B800+5*4,0x5FC80013u,4);
    som_env_put(ram+0x1B800+0x5C*4,0x00000212u,4);
    som_env_put(ram+0x1B800+0xC0*4,0x5FC80013u,4);
    tile(2,2,5);tile(2,3,0xC0);
    tile(5,8,0x5C);tile(6,8,0x5C);tile(7,8,0x5C);tile(9,8,0x5C);
    memcpy(native,ram,sizeof(ram));

    assert(som_env_impact(&env,&cache,ram,SOM_ENV_FIRE,2,2,0,100)==1);
    assert(surface(&env,2,2,100)==SOM_ENV_BURNING);
    assert(surface(&env,2,3,100)==SOM_ENV_CLEAR);  /* matching attributes, native trigger */
    assert(som_env_hazard(&env,ram,40,40,0,100)==2);
    assert(som_env_hazard(&env,ram,40,40,0x80,100)==0);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_WATER,2,2,0,110)==1);
    assert(surface(&env,2,2,110)==SOM_ENV_WET);
    assert(som_env_hazard(&env,ram,40,40,0,110)==0);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_ICE,7,8,0,120)==2);
    assert(surface(&env,6,8,120)==SOM_ENV_FROZEN);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_LIGHTNING,5,8,0,121)==1);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_FIRE,7,8,0,122)==2);
    assert(surface(&env,6,8,122)==SOM_ENV_WET);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_LIGHTNING,5,8,0,123)==3);
    assert(surface(&env,7,8,123)==SOM_ENV_CHARGED);
    assert(surface(&env,9,8,123)==SOM_ENV_CLEAR);   /* dry gap */
    assert(!memcmp(native,ram,sizeof(ram)));

    som_env_save(&env,rom,130,save);
    assert(som_env_load(&restored,ram,rom,10,save)>0);
    assert(surface(&restored,7,8,10)==SOM_ENV_CHARGED);
    assert(surface(&restored,7,8,112)==SOM_ENV_CHARGED);
    assert(surface(&restored,7,8,113)==SOM_ENV_CLEAR);
    assert(som_env_load(&restored,ram,rom+1,10,save)==-1);
    assert(restored.count==0);
    tile(7,8,0);
    som_env_tick(&env,ram,131);
    assert(surface(&env,7,8,131)==SOM_ENV_CLEAR);
    ram[0xDC]=129;
    som_env_tick(&env,ram,132);
    assert(env.count==0&&env.map==129);

    ram[0xDC]=128;
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_FIRE,2,2,0,UINT32_MAX-100u)==1);
    assert(surface(&env,2,2,78)==SOM_ENV_BURNING);
    som_env_tick(&env,ram,79);
    assert(surface(&env,2,2,79)==SOM_ENV_SCORCHED);
    som_env_tick(&env,ram,319);
    assert(!env.count);
    for(unsigned y=10;y<20;y++)for(unsigned x=10;x<20;x++)tile(x,y,0x5C);
    assert(som_env_impact(&env,&cache,ram,SOM_ENV_LIGHTNING,10,10,0,400)==SOM_ENV_CONDUCT_LIMIT);
    assert(env.count==SOM_ENV_CONDUCT_LIMIT);
    som_env_tick(&env,ram,520);
    assert(env.count==SOM_ENV_CONDUCT_LIMIT-SOM_ENV_TICK_BUDGET);
    printf("environment: %zu-byte overlay, %zu-byte geometry cache\n",sizeof(env),sizeof(cache));
    return 0;
}
