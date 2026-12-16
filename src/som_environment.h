#ifndef FLXTR_SOM_ENVIRONMENT_H
#define FLXTR_SOM_ENVIRONMENT_H

#include <stdint.h>
#include <string.h>
#include "som_aoe_cache.h"
#include "som_move_trigger.h"

enum SomEnvElement { SOM_ENV_FIRE, SOM_ENV_WATER, SOM_ENV_ICE, SOM_ENV_LIGHTNING, SOM_ENV_ELEMENTS };
enum SomEnvSurface { SOM_ENV_CLEAR, SOM_ENV_BURNING, SOM_ENV_SCORCHED,
                    SOM_ENV_WET, SOM_ENV_FROZEN, SOM_ENV_CHARGED, SOM_ENV_SURFACES };
enum SomEnvTerrain { SOM_ENV_UNKNOWN, SOM_ENV_VEGETATION, SOM_ENV_STILL_WATER };
enum { SOM_ENV_LIMIT=96, SOM_ENV_CONDUCT_LIMIT=24, SOM_ENV_TICK_BUDGET=8,
       SOM_ENV_MAX_LIFETIME=900, SOM_ENV_SAVE_HEADER=20, SOM_ENV_SAVE_RECORD=10,
       SOM_ENV_SAVE_SIZE=SOM_ENV_SAVE_HEADER+SOM_ENV_LIMIT*SOM_ENV_SAVE_RECORD };

typedef struct {
    uint32_t deadline;
    uint32_t attrs;
    uint16_t key;                         /* layer bit, tile Y, tile X */
    uint8_t tile,surface;
} SomEnvCell;
typedef struct {
    SomEnvCell cells[SOM_ENV_LIMIT];
    uint32_t generation;
    uint16_t map;
    uint8_t count,cursor;
} SomEnvironment;

typedef struct {
    uint8_t element,terrain,surfaces,result;
    uint16_t lifetime;
} SomEnvReaction;

#define SOM_ENV_BIT(s) (1u<<(s))
static const SomEnvReaction som_env_reactions[]={
    {SOM_ENV_FIRE,SOM_ENV_STILL_WATER,SOM_ENV_BIT(SOM_ENV_FROZEN),SOM_ENV_WET,180},
    {SOM_ENV_FIRE,SOM_ENV_VEGETATION,SOM_ENV_BIT(SOM_ENV_CLEAR)|SOM_ENV_BIT(SOM_ENV_SCORCHED),
        SOM_ENV_BURNING,180},
    {SOM_ENV_WATER,SOM_ENV_VEGETATION,SOM_ENV_BIT(SOM_ENV_BURNING)|SOM_ENV_BIT(SOM_ENV_CLEAR)|
        SOM_ENV_BIT(SOM_ENV_SCORCHED)|SOM_ENV_BIT(SOM_ENV_WET)|SOM_ENV_BIT(SOM_ENV_CHARGED),
        SOM_ENV_WET,240},
    {SOM_ENV_ICE,SOM_ENV_STILL_WATER,SOM_ENV_BIT(SOM_ENV_CLEAR)|SOM_ENV_BIT(SOM_ENV_WET)|
        SOM_ENV_BIT(SOM_ENV_CHARGED),SOM_ENV_FROZEN,420},
    {SOM_ENV_LIGHTNING,SOM_ENV_STILL_WATER,SOM_ENV_BIT(SOM_ENV_CLEAR)|SOM_ENV_BIT(SOM_ENV_WET)|
        SOM_ENV_BIT(SOM_ENV_CHARGED),SOM_ENV_CHARGED,110},
    {SOM_ENV_LIGHTNING,SOM_ENV_VEGETATION,SOM_ENV_BIT(SOM_ENV_WET)|SOM_ENV_BIT(SOM_ENV_CHARGED),
        SOM_ENV_CHARGED,110}
};
#undef SOM_ENV_BIT

static inline uint16_t som_env_map(const uint8_t *ram){
    return (uint16_t)((ram[0xDC]|((unsigned)ram[0xDD]<<8))&0x1ffu);
}
static inline void som_env_reset(SomEnvironment *env,uint16_t map){
    env->count=env->cursor=0;
    env->map=map;
    env->generation++;
}
static inline uint32_t som_env_word(const uint8_t *b){
    return (uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
}
static inline void som_env_put(uint8_t *b,uint32_t value,unsigned size){
    for(unsigned i=0;i<size;i++)b[i]=(uint8_t)(value>>(i*8u));
}

/* Potos Falls and the Crossroads share the inspected Turbo signatures.
 * Return doors, layer switches, and native event tiles remain protected. */
static inline enum SomEnvTerrain som_env_terrain(const uint8_t *ram,uint16_t map,int x,int y,
                                                  unsigned layer,unsigned *tile,uint32_t *attrs){
    if((map!=128u&&map!=130u)||layer||x<0||y<0||x>=128||y>=128||
       ram[0x4D]<0xBDu||ram[0x4D]>0xC0u)return SOM_ENV_UNKNOWN;
    const int px=x*16+8,py=y*16+8;
    if(som_move_event_at(ram,px,py,0)!=SOM_MOVE_CLEAR)return SOM_ENV_UNKNOWN;
    const uint8_t *data=som_move_tile(ram,px,py,0,tile);
    if(!data)return SOM_ENV_UNKNOWN;
    *attrs=som_env_word(data);
    if(*tile==5u&&*attrs==0x5FC80013u)return SOM_ENV_VEGETATION;
    if(*attrs==0x00000212u){
        switch(*tile){
        case 0x18: case 0x5C: case 0x5D: case 0x70: case 0x71: case 0xAB: case 0xAC:
            return SOM_ENV_STILL_WATER;
        }
    }
    return SOM_ENV_UNKNOWN;
}

static inline unsigned som_env_key(unsigned x,unsigned y,unsigned layer){
    return (layer<<14)|(y<<7)|x;
}
static inline int som_env_find(const SomEnvironment *env,unsigned key){
    for(unsigned i=0;i<env->count;i++)if(env->cells[i].key==key)return (int)i;
    return -1;
}
static inline unsigned som_env_surface(const SomEnvCell *cell,uint32_t now){
    const uint32_t elapsed=now-cell->deadline;
    if(elapsed>=0x80000000u)return cell->surface;
    if(cell->surface==SOM_ENV_BURNING&&elapsed<240u)return SOM_ENV_SCORCHED;
    return SOM_ENV_CLEAR;
}
static inline const SomEnvReaction *som_env_rule(unsigned element,unsigned terrain,unsigned old){
    for(unsigned i=0;i<sizeof(som_env_reactions)/sizeof(som_env_reactions[0]);i++){
        const SomEnvReaction *rule=&som_env_reactions[i];
        if(rule->element==element&&rule->terrain==terrain&&(rule->surfaces&(1u<<old)))return rule;
    }
    return 0;
}
static inline int som_env_apply_tile(SomEnvironment *env,const uint8_t *ram,unsigned element,
                                     int x,int y,unsigned layer,uint32_t now){
    unsigned tile=0;
    uint32_t attrs=0;
    const unsigned terrain=som_env_terrain(ram,env->map,x,y,layer,&tile,&attrs);
    if(terrain==SOM_ENV_UNKNOWN)return 0;
    const unsigned key=som_env_key((unsigned)x,(unsigned)y,layer);
    int index=som_env_find(env,key);
    unsigned old=SOM_ENV_CLEAR;
    if(index>=0&&env->cells[index].tile==tile&&env->cells[index].attrs==attrs)
        old=som_env_surface(&env->cells[index],now);
    const SomEnvReaction *rule=som_env_rule(element,terrain,old);
    if(!rule)return 0;
    if(index<0){
        if(env->count==SOM_ENV_LIMIT)return 0;
        index=env->count++;
    }
    env->cells[index]=(SomEnvCell){now+rule->lifetime,attrs,(uint16_t)key,
                                   (uint8_t)tile,rule->result};
    env->generation++;
    return 1;
}

static inline unsigned som_env_lightning(SomEnvironment *env,const uint8_t *ram,
                                          int x,int y,unsigned layer,uint32_t now){
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    SomAoePoint queue[SOM_ENV_CONDUCT_LIMIT];
    if(!som_env_apply_tile(env,ram,SOM_ENV_LIGHTNING,x,y,layer,now))return 0;
    queue[0]=(SomAoePoint){(int8_t)x,(int8_t)y};
    unsigned end=1;
    for(unsigned head=0;head<end&&end<SOM_ENV_CONDUCT_LIMIT;head++){
        for(unsigned d=0;d<4&&end<SOM_ENV_CONDUCT_LIMIT;d++){
            const int nx=queue[head].x+dx[d],ny=queue[head].y+dy[d];
            unsigned i=0;
            while(i<end&&(queue[i].x!=nx||queue[i].y!=ny))i++;
            if(i<end||!som_env_apply_tile(env,ram,SOM_ENV_LIGHTNING,nx,ny,layer,now))continue;
            queue[end++]=(SomAoePoint){(int8_t)nx,(int8_t)ny};
        }
    }
    return end;
}

static inline unsigned som_env_impact(SomEnvironment *env,SomAoeCache *cache,const uint8_t *ram,
                                       unsigned element,int x,int y,unsigned layer,uint32_t now){
    if(element>=SOM_ENV_ELEMENTS)return 0;
    const uint16_t map=som_env_map(ram);
    if(map!=env->map)som_env_reset(env,map);
    if(element==SOM_ENV_LIGHTNING)return som_env_lightning(env,ram,x,y,layer,now);
    const SomAoeMask *mask=som_aoe_get(cache,SOM_AOE_CIRCLE,1);
    unsigned changed=0;
    for(unsigned i=0;i<mask->count;i++)
        changed+=(unsigned)som_env_apply_tile(env,ram,element,x+mask->points[i].x,
                                             y+mask->points[i].y,layer,now);
    return changed;
}

static inline void som_env_tick(SomEnvironment *env,const uint8_t *ram,uint32_t now){
    if(som_env_map(ram)!=env->map){som_env_reset(env,som_env_map(ram));return;}
    unsigned steps=env->count<SOM_ENV_TICK_BUDGET?env->count:SOM_ENV_TICK_BUDGET;
    while(steps--&&env->count){
        SomEnvCell *cell=&env->cells[env->cursor];
        const unsigned key=cell->key;
        unsigned tile=0;
        uint32_t attrs=0;
        const unsigned surface=som_env_surface(cell,now);
        if(surface==SOM_ENV_CLEAR||
           som_env_terrain(ram,env->map,(int)(key&127u),(int)(key>>7&127u),key>>14,
                           &tile,&attrs)==SOM_ENV_UNKNOWN||tile!=cell->tile||attrs!=cell->attrs){
            *cell=env->cells[--env->count];
            env->generation++;
        }else{
            if(surface!=cell->surface){
                cell->surface=(uint8_t)surface;cell->deadline+=240u;env->generation++;
            }
            env->cursor++;
        }
        if(env->cursor>=env->count)env->cursor=0;
    }
}

static inline unsigned som_env_hazard(const SomEnvironment *env,const uint8_t *ram,
                                        int px,int py,unsigned place,uint32_t now){
    if(!env->count||env->map!=som_env_map(ram)||px<0||py<0||px>=2048||py>=2048)return 0;
    const unsigned x=(unsigned)px>>4,y=(unsigned)py>>4,layer=(place&0x80u)!=0;
    const int index=som_env_find(env,som_env_key(x,y,layer));
    if(index<0)return 0;
    const SomEnvCell *cell=&env->cells[index];
    unsigned tile=0;
    uint32_t attrs=0;
    if(som_env_terrain(ram,env->map,(int)x,(int)y,layer,&tile,&attrs)==SOM_ENV_UNKNOWN||
       tile!=cell->tile||attrs!=cell->attrs)return 0;
    const unsigned surface=som_env_surface(cell,now);
    return surface==SOM_ENV_CHARGED?3u:surface==SOM_ENV_BURNING?2u:0u;
}

/* LE trailer, followed by reserved zero slots. Serialize remaining native
 * frame counts so a timeline rewind never inherits the newer deadline. */
static inline void som_env_save(const SomEnvironment *env,uint64_t rom,uint32_t now,uint8_t *out){
    memset(out,0,SOM_ENV_SAVE_SIZE);
    memcpy(out,"SENV",4);
    out[4]=1;
    som_env_put(out+8,rom,4);
    som_env_put(out+12,(uint32_t)(rom>>32),4);
    som_env_put(out+16,env->map,2);
    unsigned count=0;
    for(unsigned i=0;i<env->count;i++){
        const SomEnvCell *cell=&env->cells[i];
        const unsigned surface=som_env_surface(cell,now);
        if(surface==SOM_ENV_CLEAR)continue;
        uint8_t *record=out+SOM_ENV_SAVE_HEADER+count++*SOM_ENV_SAVE_RECORD;
        som_env_put(record,cell->key,2);
        record[2]=cell->tile;record[3]=(uint8_t)surface;
        som_env_put(record+4,cell->attrs,4);
        const uint32_t deadline=cell->deadline+(surface!=cell->surface?240u:0u);
        som_env_put(record+8,deadline-now,2);
    }
    out[18]=(uint8_t)count;
}
/* The cells restored, or -1 when the section is refused (other ROM, other
 * map, bad header): the environment is then empty. */
static inline int som_env_load(SomEnvironment *env,const uint8_t *ram,uint64_t rom,
                               uint32_t now,const uint8_t *data){
    const uint16_t map=som_env_map(ram);
    som_env_reset(env,map);
    if(memcmp(data,"SENV",4)||data[4]!=1u||som_env_word(data+8)!=(uint32_t)rom||
       som_env_word(data+12)!=(uint32_t)(rom>>32)||
       (data[16]|((unsigned)data[17]<<8))!=map||data[18]>SOM_ENV_LIMIT)return -1;
    for(unsigned i=0;i<data[18];i++){
        const uint8_t *record=data+SOM_ENV_SAVE_HEADER+i*SOM_ENV_SAVE_RECORD;
        const unsigned key=record[0]|((unsigned)record[1]<<8);
        const unsigned remaining=record[8]|((unsigned)record[9]<<8);
        unsigned tile=0;
        uint32_t attrs=0;
        const unsigned surface=record[3];
        if(!remaining||remaining>SOM_ENV_MAX_LIFETIME||!surface||surface>=SOM_ENV_SURFACES||
           som_env_find(env,key)>=0)continue;
        const unsigned terrain=som_env_terrain(ram,map,(int)(key&127u),(int)(key>>7&127u),
                                               key>>14,&tile,&attrs);
        if(terrain==SOM_ENV_UNKNOWN||tile!=record[2]||attrs!=som_env_word(record+4))continue;
        if((surface==SOM_ENV_FROZEN&&terrain!=SOM_ENV_STILL_WATER)||
           ((surface==SOM_ENV_BURNING||surface==SOM_ENV_SCORCHED)&&terrain!=SOM_ENV_VEGETATION))
            continue;
        env->cells[env->count++]=(SomEnvCell){now+remaining,attrs,(uint16_t)key,
                                            (uint8_t)tile,(uint8_t)surface};
    }
    return env->count;
}

#endif
