#ifndef SOM_BANTER_H
#define SOM_BANTER_H
#include <stdint.h>
#include <string.h>
#include "som_banter_lines.h"

enum { BANTER_TRAVEL, BANTER_ARRIVAL, BANTER_INTERCEPT, BANTER_WOUNDED, BANTER_RECOVERED, BANTER_MEMORY, BANTER_TOPICS };
typedef struct {uint8_t topic,actor;uint16_t map;unsigned long at;} SomBanterEvent;
typedef struct {
    SomBanterEvent pending,memories[8];
    unsigned long ready,next_turn,until,topic_ready[BANTER_TOPICS];
    uint16_t active_map;
    uint8_t active,turn,length,branch,speaker[3],humour[3],frequency,autonomous_human;
    uint8_t memory_at,trust[3][3],used[BANTER_TOPICS];
} SomBanter;
static inline void som_banter_init(SomBanter *b){
    memset(b,0,sizeof(*b));b->frequency=2;b->autonomous_human=1;
    b->humour[0]=35;b->humour[1]=75;b->humour[2]=55;
}
static inline unsigned som_banter_priority(unsigned topic){
    return topic==BANTER_WOUNDED?3u:topic==BANTER_INTERCEPT?2u:1u;
}
static inline void som_banter_event(SomBanter *b,unsigned topic,unsigned actor,unsigned map,unsigned long now){
    if(!b->frequency||topic>=BANTER_TOPICS||actor>=3||now<b->topic_ready[topic])return;
    if(b->pending.at&&som_banter_priority(topic)<=som_banter_priority(b->pending.topic))return;
    b->pending=(SomBanterEvent){topic,actor,map,now?now:1};
    if(topic==BANTER_WOUNDED||topic==BANTER_INTERCEPT){
        b->memories[b->memory_at++%8u]=b->pending;
    }
}
static inline const char *som_banter_tick(SomBanter *b,unsigned long now,unsigned map,unsigned eligible,int allowed){
    if(!allowed||!b->frequency){
        b->active=0;b->pending.at=0;return 0;
    }
    if(b->pending.at&&(b->pending.map!=map||now-b->pending.at>480u))b->pending.at=0;
    if(b->active&&(b->active_map!=map||now>=b->until))b->active=0;
    if(b->active&&b->pending.at&&b->pending.topic==BANTER_WOUNDED)b->active=0;
    if(!b->active&&b->pending.at&&(now>=b->ready||b->pending.topic==BANTER_WOUNDED)){
        SomBanterEvent e=b->pending;b->pending.at=0;
        if(!(eligible&(1u<<e.actor))){
            if(e.topic==BANTER_INTERCEPT||e.topic==BANTER_WOUNDED||e.topic==BANTER_RECOVERED)return 0;
            for(unsigned i=0;i<3;i++)if(eligible&(1u<<i)){e.actor=i;break;}
        }
        if(!(eligible&(1u<<e.actor)))return 0;
        b->speaker[0]=e.actor;b->length=1;
        for(unsigned i=1;i<3;i++){
            unsigned who=(e.actor+i)%3u;
            if(eligible&(1u<<who))b->speaker[b->length++]=who;
        }
        if(b->length<2)return 0;
        if(b->length==3&&((now/60u+map)&1u)==0)b->length=2;
        b->branch=b->humour[b->speaker[1]]+b->trust[b->speaker[1]][e.actor]/4u>=60u;
        if(b->used[e.topic]&&e.topic!=BANTER_WOUNDED)b->branch^=b->used[e.topic]&1u;
        b->used[e.topic]++;
        b->active_map=e.map;b->active=(uint8_t)(e.topic+1u);b->turn=0;
        b->next_turn=now+115u;b->until=now+115u*b->length;
        b->ready=now+(b->frequency==1?6000u:b->frequency==3?1650u:3000u);
        b->topic_ready[e.topic]=now+4200u;
        if(e.topic==BANTER_INTERCEPT&&b->trust[b->speaker[1]][e.actor]<100)b->trust[b->speaker[1]][e.actor]++;
    }
    if(!b->active)return 0;
    if(now>=b->next_turn&&b->turn+1u<b->length){b->turn++;b->next_turn+=115u;}
    if(!(eligible&(1u<<b->speaker[b->turn]))){b->active=0;return 0;}
    return som_banter_lines[b->active-1u][b->branch][b->turn];
}
#endif
