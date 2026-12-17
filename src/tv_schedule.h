#include <stdlib.h>
#include <time.h>
#include "watch_discovery.h"
#define TV_BLOCKS 10
#define TV_GENRES 20
#define TV_MUSIC_VIDEOS 16
#define TV_FANTASY 17
#define TV_MOVIES 18
#define TV_ANIME 19
typedef struct {int hour,genre,marathon,topic;} TvBlock;
static const TvBlock tv_defaults[TV_BLOCKS]={{0,6,1,0},{6,11,0,0},{9,1,0,0},{11,9,0,0},{13,8,0,0},{15,2,1,0},{17,5,1,0},{19,3,1,0},{21,7,0,0},{23,4,1,0}};
static const char *const tv_genres[TV_GENRES]={"MIXED SHOWS","COMEDY","CRIME / DRAMA","SCI-FI","ANIMATION","ACTION / ADVENTURE","MYSTERY","SCI-FI / ADULT ANIMATION","DOCUMENTARY","FAMILY","REALITY","KIDS","SOAP","WAR / POLITICS","WESTERN","TALK SHOW","MTV / MUSIC VIDEOS","FANTASY","MOVIES","ANIME"};
static inline int tv_topic_allowed(int genre,int topic){
    if(!topic)return 1;
    if(topic<1||topic>WATCH_TOPICS||genre==TV_MUSIC_VIDEOS)return 0;
    if(genre==0||genre==TV_MOVIES||genre==TV_ANIME||genre==4||genre==7)return 1;
    const int group=(topic-1)/WATCH_SUBGENRES;
    return (genre==3&&group==1)||(genre==TV_FANTASY&&group==2)||
        (genre==5&&group==3)||((genre==2||genre==6)&&group==4)||
        (genre==1&&(group==5||group==6));
}
static inline void tv_topic_step(TvBlock *block,int step){
    if(block->genre==TV_MUSIC_VIDEOS)return;
    do block->topic=(block->topic+step+WATCH_TOPICS+1)%(WATCH_TOPICS+1);
    while(!tv_topic_allowed(block->genre,block->topic));
}
static inline int tv_valid(const TvBlock *blocks){
    if(blocks[0].hour)return 0;
    for(int i=0;i<TV_BLOCKS;i++)if(blocks[i].hour<0||blocks[i].hour>23||blocks[i].genre<0||blocks[i].genre>=TV_GENRES||!tv_topic_allowed(blocks[i].genre,blocks[i].topic)||blocks[i].marathon<0||blocks[i].marathon>1||(i&&blocks[i].hour<=blocks[i-1].hour))return 0;
    return 1;
}
static inline int tv_block_at(const TvBlock *blocks,int hour){
    int n=0;for(int i=1;i<TV_BLOCKS;i++)if(hour>=blocks[i].hour)n=i;return n;
}
static inline int tv_hour(void){
    /* Explicit Oslo DST rule; the device need not ship the zoneinfo database. */
    setenv("TZ","CET-1CEST,M3.5.0,M10.5.0/3",1);tzset();
    time_t now=time(NULL);struct tm local;localtime_r(&now,&local);return local.tm_hour;
}
static inline time_t tv_block_start(const TvBlock *blocks,time_t now){
    (void)tv_hour();struct tm local;localtime_r(&now,&local);
    local.tm_hour=blocks[tv_block_at(blocks,local.tm_hour)].hour;
    local.tm_min=local.tm_sec=0;local.tm_isdst=-1;return mktime(&local);
}
static inline time_t tv_block_end(const TvBlock *blocks,time_t now){
    struct tm local;localtime_r(&now,&local);
    int next=tv_block_at(blocks,local.tm_hour)+1;
    local.tm_hour=next<TV_BLOCKS?blocks[next].hour:24;
    local.tm_min=local.tm_sec=0;local.tm_isdst=-1;
    return mktime(&local);
}
