#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <assert.h>
#include <json-c/json.h>
typedef struct {char title[80],meta[96],poster[512],kind[16];int id,season,episode;} Entry;
static Entry entries[6];static int used,total;
static json_object *field(json_object *o,const char *k){json_object *v=NULL;json_object_object_get_ex(o,k,&v);return v;}
static int number(json_object *o,const char *k){return json_object_get_int(field(o,k));}
static const char *string(json_object *o,const char *k){const char *s=json_object_get_string(field(o,k));return s?s:"";}
static void clean(char *out,size_t n,const char *in){snprintf(out,n,"%s",in);}
static json_object *get_json(const char *path){
    if(strstr(path,"/discover/movie")&&strstr(path,"with_genres=27"))return json_tokener_parse(
        "{\"results\":[{\"id\":201,\"title\":\"Ghost Story\",\"overview\":\"A house is haunted\"},"
        "{\"id\":202,\"title\":\"Nightfall\",\"overview\":\"A family flees zombies\"}]}");
    if(strstr(path,"/discover/movie"))return json_tokener_parse(
        "{\"results\":[{\"id\":101,\"title\":\"Too long\"},{\"id\":102,\"title\":\"Fits\"},"
        "{\"id\":103,\"title\":\"Backup one\"},{\"id\":104,\"title\":\"Backup two\"}]}");
    if(strstr(path,"/movie/101"))return json_tokener_parse("{\"runtime\":90}");
    if(strstr(path,"/movie/"))return json_tokener_parse("{\"runtime\":89}");
    if(strstr(path,"with_origin_country=JP"))return json_tokener_parse(
        "{\"results\":[{\"id\":61,\"name\":\"Long anime\"},{\"id\":62,\"name\":\"Anime one\"},"
        "{\"id\":63,\"name\":\"Anime two\"},{\"id\":64,\"name\":\"Anime three\"}]}");
    if(strstr(path,"/tv/61/season/"))return json_tokener_parse("{\"episodes\":[{\"episode_number\":1,\"runtime\":60}]}");
    if(strstr(path,"/tv/6")&&strstr(path,"/season/"))return json_tokener_parse("{\"episodes\":[{\"episode_number\":1,\"runtime\":24}]}");
    if(strstr(path,"/discover/"))return json_tokener_parse("{\"results\":[{\"id\":42,\"name\":\"Show\",\"vote_average\":8,\"vote_count\":1000}]}");
    if(strstr(path,"/season/2"))return json_tokener_parse("{\"episodes\":[{\"episode_number\":1,\"runtime\":50,\"name\":\"Season two\"}]}");
    if(strstr(path,"/season/"))return json_tokener_parse("{\"episodes\":[{\"episode_number\":1,\"runtime\":44},{\"episode_number\":2,\"runtime\":24},{\"episode_number\":3,\"runtime\":30}]}");
    return json_tokener_parse("{\"id\":42,\"name\":\"Show\"}");
}
#include "../src/tv_catalog.h"
int main(void){
    char dir[]="/tmp/flxtr-channel-XXXXXX";assert(mkdtemp(dir));assert(!chdir(dir));
    char trailer[100];
    watch_trailer_query(trailer,sizeof(trailer),2,0,1);
    assert(!strcmp(trailer,"zombie apocalypse anime official trailer"));
    assert(watch_topic_matches(1,"Day of the DEAD","An outbreak of ZOMBIES"));
    assert(!watch_topic_matches(1,"Space station","A mission to Mars"));
    TvBlock block={0,TV_MOVIES,0,0};
    tv_topic_step(&block,1);assert(block.topic==1);
    assert(!tv_topic_allowed(TV_MUSIC_VIDEOS,block.topic));
    assert(tv_play_append("skipped","movie",700,0,0,12,"movie:700","Example"));
    TvTaste taste={700,0};
    tv_taste_read(&taste,1,0);assert(!tv_taste_score(taste.flags));
    tv_taste_read(&taste,1,1);assert(tv_taste_score(taste.flags)<0);
    assert(tv_play_append("completed","movie",700,0,0,3600,"movie:700","Example"));
    assert(tv_play_append("skipped","movie",700,0,0,13,"movie:700","Example"));
    taste.flags=0;tv_taste_read(&taste,1,1);assert(tv_taste_score(taste.flags)>0);
    assert(tv_pick("18:100000:101800:0:0:0:0:0:0:105400:1",1,0)==0&&used==1&&entries[0].id==202);
    assert(tv_runtime_fits(5399,3600)&&!tv_runtime_fits(5400,3600));
    assert(tv_pick("18:100000:101800:0:0:0:0:0:0:105400",1,0)==0&&used==3);
    for(int i=0;i<used;i++)assert(entries[i].id!=101&&!strcmp(entries[i].kind,"movie"));
    tv_recent_add(102,0,0);
    assert(tv_recent_movie_has(102)&&!tv_recent_has(102,0,0,1));
    assert(tv_pick("18:100000:101800:0:0:0:0:0:0:105400",1,0)==0&&used==2);
    assert(tv_pick("19:100000:101800:0:0:0:1:0:0:103600",1,0)==0&&used==3);
    for(int i=0;i<used;i++)assert(entries[i].id!=61&&!strcmp(entries[i].kind,"episode"));
    TvAiring a;
    assert(tv_pick("2:100000:101800:1:1:1",1,0)==0); /* 15:00 -> 15:30 */
    assert(tv_airing_read(&a)&&a.start==100000&&a.episode==1);
    assert(101800-a.start==1800);
    assert(tv_pick("2:100000:101800:0:1:1:1:1:2",2,42)==0&&entries[0].episode==2);
    assert(tv_airing_read(&a)&&a.start==100000&&a.episode==1); /* Warm lookup leaves the live airing alone. */
    tv_recent_add(42,1,1);
    assert(tv_pick("2:100000:101900:1:1:1",1,0)==0&&entries[0].episode==1); /* Rejoin, not new show. */
    assert(tv_pick("2:100000:103000:1:1:1",1,0)==0);
    assert(tv_airing_read(&a)&&a.episode==2&&a.start==102760); /* 44m + 2m ad. */
    assert(tv_pick("2:100000:106400:1:1:1",1,0)==0);
    assert(tv_airing_read(&a)&&a.season==2&&a.episode==1); /* Marathon crosses seasons. */
    assert(tv_pick("3:106300:106500:1:1:1",1,0)==0&&entries[0].season==2); /* Overtime is allowed. */
    tv_progress_save(42,1,1);
    assert(tv_pick("2:100000:101800:0:1:1",2,42)==0);
    assert(tv_airing_read(&a)&&a.episode==2&&a.start==101800); /* Continuous playback starts at zero. */
    assert(tv_pick("2:100000:99999:1:1:1",1,0)<0);
    FILE *f=fopen("tv-airing.tsv","w");assert(f);fputs("broken",f);fclose(f);assert(!tv_airing_read(&a));
    unlink("tv-airing.tsv");unlink("tv-progress.tsv");unlink("tv-recent.tsv");
    assert(tv_play_append("started","episode",42,1,1,0,"episode:42:1:1","Show"));
    assert(tv_pick("2:100000:101800:0:1:1",2,42)==0&&entries[0].episode==2);
    assert(tv_play_append("started","episode",42,1,2,0,"episode:42:1:2","Show"));
    assert(tv_pick("2:100000:101900:1:1:1",2,42)==0&&entries[0].episode==2); /* Still-live rejoin. */
    assert(tv_play_append("stopped","episode",42,1,2,100,"episode:42:1:2","Show"));
    assert(tv_pick("2:100000:101950:1:1:1",2,42)==0&&entries[0].episode==3);
    assert(tv_play_append("started","episode",42,1,3,0,"episode:42:1:3","Show"));
    assert(tv_play_append("completed","episode",42,1,3,1800,"episode:42:1:3","Show"));
    assert(tv_pick("2:100000:102000:0:1:1",2,42)==0&&entries[0].season==2&&entries[0].episode==1);
    /* Thousands of other shows cannot evict the original show's cursor. */
    for(int i=100;i<500;i++)assert(tv_play_append("started","episode",i,1,1,0,"fixture","Other"));
    int season,episode;assert(tv_play_cursor(42,&season,&episode)&&season==1&&episode==3);
    f=fopen("tv-play-history.tsv","a");assert(f);fputs("torn row",f);fclose(f);
    assert(tv_play_append("started","episode",42,2,1,0,"episode:42:2:1","Show\tcleaned"));
    assert(tv_play_cursor(42,&season,&episode)&&season==2&&episode==1);
    unlink("tv-play-history.tsv");unlink("tv-airing.tsv");chdir("/tmp");rmdir(dir);
    puts("PASS: wall-clock join, stable rejoin, ad spacing, marathon season rollover, overtime, continuous playback, invalid guide, permanent playback cursor, stopped airing, unbounded show history and torn-row recovery");
}
