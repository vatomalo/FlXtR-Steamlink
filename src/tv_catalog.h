#include "tv_schedule.h"
#include "tv_fantasy.h"
#include "tv_progress.h"
#include "tv_history.h"
#include "tv_play_history.h"
#include "tv_airing.h"
#include "tv_runtime.h"
static int tv_resolve_episode(int id,const char *title,const char *art,int genre,int requested_season,int requested_episode,int allow_recent,int resume_live,double budget){
    char path[512];json_object *root;
    TvProgress progress[256];int n=tv_progress_read(progress);int season=1,episode=1;
    for(int i=0;i<n;i++)if(progress[i].id==id){season=progress[i].season;episode=progress[i].episode+1;}
    int played_season=0,played_episode=0;
    if(tv_play_cursor(id,&played_season,&played_episode)&&
       (played_season>season||(played_season==season&&played_episode>=episode))){
        season=played_season;episode=played_episode+1;
    }
    if(requested_season>0&&(resume_live||requested_season>season||
       (requested_season==season&&requested_episode>=episode))){season=requested_season;episode=requested_episode;}
    for(int attempt=0;attempt<2;attempt++){
        snprintf(path,sizeof(path),"/tv/%d/season/%d",id,season);root=get_json(path);if(!root)return -1;
        json_object *episodes=field(root,"episodes");n=episodes&&json_object_is_type(episodes,json_type_array)?(int)json_object_array_length(episodes):0;
        for(int i=0;i<n;i++){
            json_object *ep=json_object_array_get_idx(episodes,i);if(number(ep,"episode_number")!=episode)continue;
            if(!allow_recent&&tv_recent_has(id,season,episode,0)){json_object_put(root);return -1;}
            int runtime=number(ep,"runtime"),estimated=runtime<1;
            if(estimated)runtime=genre==11||genre==4||genre==TV_ANIME?24:genre==8?50:44;
            if(runtime>240||!tv_runtime_fits(runtime*60,budget)){json_object_put(root);return -1;}
            Entry *e=&entries[used++];clean(e->title,sizeof(e->title),title);strcpy(e->poster,art);strcpy(e->kind,"episode");
            e->id=id;e->season=season;e->episode=episode;
            snprintf(e->meta,sizeof(e->meta),"TV MODE / %s%d MIN / S%02d E%02d / %.35s",estimated?"~":"",runtime,season,episode,string(ep,"name"));
            total=used;json_object_put(root);return 0;
        }json_object_put(root);season++;episode=1;
    }return -1;
}

static int tv_pick_programs(int genre,int topic,int seed,int forced,int requested_season,int requested_episode,int allow_recent,int resume_live,double budget,long long elapsed){
    if(genre<0||genre>=TV_GENRES||genre==TV_MUSIC_VIDEOS)return -1;
    /* Alternate sci-fi with animated comedy from Adult Swim's network. */
    const char *filters[]={"","&with_genres=35","&with_genres=80%7C9648%7C18","&with_genres=10765","&with_genres=16","&with_genres=10759","&with_genres=9648","&with_genres=16&with_networks=80","&with_genres=99","&with_genres=10751","&with_genres=10764","&with_genres=10762","&with_genres=10766","&with_genres=10768","&with_genres=37","&with_genres=10767"};
    int effective=genre==TV_ANIME?4:genre==TV_FANTASY?3:genre==7&&seed%2==0?3:genre;
    char path[512];int n=0;json_object *root=NULL;
    if(forced&&genre!=TV_MOVIES){
        snprintf(path,sizeof(path),"/tv/%d",forced);root=get_json(path);
        if(root){
            char title[80],art[512];
            clean(title,sizeof(title),string(root,"name"));clean(art,sizeof(art),string(root,"poster_path"));
            int rc=tv_resolve_episode(forced,title,art,genre,requested_season,requested_episode,allow_recent,resume_live,budget);
            json_object_put(root);
            if(rc&&resume_live)return -1;
        }else if(resume_live)return -1;
    }
    if(used&&tv_estimated_seconds(entries[0].meta)<=elapsed)return 0;
    if(genre==TV_MOVIES){
        static const char *const topic_filters[]={
            "&with_genres=27","&with_genres=878","&with_genres=14","&with_genres=28",
            "&with_genres=80%7C9648","&with_genres=35","&with_genres=10749"
        };
        snprintf(path,sizeof(path),"/discover/movie?language=en-US&sort_by=popularity.desc&vote_count.gte=50&include_adult=false&page=%d%s",
                 seed%10+1,topic?topic_filters[(topic-1)/WATCH_SUBGENRES]:"");
    }else{
        snprintf(path,sizeof(path),"/discover/tv?language=en-US&sort_by=popularity.desc&vote_count.gte=50&include_adult=false&page=%d%s%s",effective==7?seed/2%2+1:seed%10+1,filters[effective],genre==TV_ANIME?"&with_origin_country=JP":"");
    }
    root=get_json(path);if(!root)return used?0:-1;
    json_object *shows=field(root,"results");n=shows&&json_object_is_type(shows,json_type_array)?(int)json_object_array_length(shows):0;
    if(!n){json_object_put(root);return used?0:-1;}
    /* TMDB discover returns 20 results per page. Bound local taste storage
     * and scan the history once for this entire shortlist. */
    TvTaste taste[20]={0};
    if(n>20)n=20;
    for(int i=0;i<n;i++)taste[i].id=number(json_object_array_get_idx(shows,i),"id");
    tv_taste_read(taste,n,genre==TV_MOVIES);
    /* User-adjustable TV gambits. Rating is always part of the score. */
    int wr=5,wp=2,wv=4;
    FILE *gambits=fopen("tv-gambits.cfg","r");
    if(gambits){
        char line[80],key[32];int value;
        while(fgets(line,sizeof(line),gambits))
            if(sscanf(line,"%31[^=]=%d",key,&value)==2&&value>=0&&value<=5){
                if(!strcmp(key,"rating"))wr=value;
                else if(!strcmp(key,"popularity"))wp=value;
                else if(!strcmp(key,"variety"))wv=value;
            }
        fclose(gambits);
    }
    if(wr<1)wr=1; /* Never ignore ratings entirely. */
    enum { TV_RANKED_COUNT=12 };
    struct {int index;double score;} ranked[TV_RANKED_COUNT];
    int ranked_count=0;
    for(int i=0;i<n;i++){
        json_object *candidate=json_object_array_get_idx(shows,i);
        int candidate_id=taste[i].id;
        if(candidate_id<1||candidate_id==forced)continue;
        if(genre==TV_MOVIES?tv_recent_movie_has(candidate_id):tv_recent_has(candidate_id,0,0,1))continue;
        if(!watch_topic_matches(topic,string(candidate,genre==TV_MOVIES?"title":"name"),string(candidate,"overview")))continue;
        int fantasy=genre==TV_FANTASY&&!topic?tv_fantasy_score(string(candidate,"name"),string(candidate,"overview")):0;
        if(genre==TV_FANTASY&&!topic&&fantasy<=0)continue;
        double rating=0,popularity=0;
        json_object *value=field(candidate,"vote_average");
        if(value)rating=json_object_get_double(value);
        value=field(candidate,"popularity");
        if(value)popularity=json_object_get_double(value);
        int votes=number(candidate,"vote_count");
        /* Bayesian rating avoids treating a handful of perfect votes as a hit. */
        double reliable=(rating*votes+6.5*100.0)/(votes+100.0);
        double pop=popularity/(popularity+50.0)*10.0;
        unsigned hash=(unsigned)candidate_id*2654435761u^(unsigned)seed*2246822519u;
        hash^=hash>>16;hash*=2246822519u;hash^=hash>>13;
        double novelty=(hash%10000)/1000.0;
        double score=wr*reliable+wp*pop+wv*novelty+tv_taste_score(taste[i].flags)+(genre==TV_FANTASY?fantasy*8.0:0.0);
        int at=ranked_count;
        while(at>0&&ranked[at-1].score<score)at--;
        if(at==TV_RANKED_COUNT)continue;
        if(ranked_count<TV_RANKED_COUNT)ranked_count++;
        for(int j=ranked_count-1;j>at;j--)ranked[j]=ranked[j-1];
        ranked[at].index=i;ranked[at].score=score;
    }
    for(int i=0;i<ranked_count&&used<TV_SHORTLIST;i++){
        if(used&&tv_estimated_seconds(entries[0].meta)<=elapsed)break;
        json_object *item=json_object_array_get_idx(shows,ranked[i].index);
        int id=number(item,"id");
        char title[80],art[512];
        clean(title,sizeof(title),string(item,genre==TV_MOVIES?"title":"name"));
        clean(art,sizeof(art),string(item,"poster_path"));
        if(genre!=TV_MOVIES){
            tv_resolve_episode(id,title,art,genre,0,0,0,0,budget);
            continue;
        }
        snprintf(path,sizeof(path),"/movie/%d",id);
        json_object *movie=get_json(path);
        if(!movie)continue;
        int runtime=number(movie,"runtime");
        json_object_put(movie);
        int estimated=runtime<1;
        if(estimated)runtime=120;
        if(runtime>240||!tv_runtime_fits(runtime*60,budget))continue;
        Entry *entry=&entries[used++];
        clean(entry->title,sizeof(entry->title),title);strcpy(entry->poster,art);strcpy(entry->kind,"movie");
        entry->id=id;entry->season=entry->episode=0;
        snprintf(entry->meta,sizeof(entry->meta),"TV MODE / %s%d MIN",estimated?"~":"",runtime);
    }
    total=used;json_object_put(root);return used?0:-1;
}

/* Advance a wall-clock channel using episode runtimes, including when closed.
 * Continuous viewing deliberately starts the next episode at zero. */
static int tv_pick(const char *query,int seed,int forced){
    int genre=0,joining=0,marathon=0,ads=0,preview=0,next_season=0,next_episode=0,topic=0;
    long long block=0,now=0,end=0;
    if(sscanf(query,"%d:%lld:%lld:%d:%d:%d:%d:%d:%d:%lld:%d",&genre,&block,&now,&joining,&marathon,&ads,
              &preview,&next_season,&next_episode,&end,&topic)<6)
        return tv_pick_programs(atoi(query),0,seed,0,0,0,0,0,0,0);
    if(genre<0||genre>=TV_GENRES||!tv_topic_allowed(genre,topic)||block<=0||now<block||now-block>90000||joining<0||joining>1||marathon<0||marathon>1||ads<0||ads>1)return -1;
    if(genre==TV_MOVIES){
        double budget=end?(end>now?end-now:1):0;
        used=total=0;
        if(tv_pick_programs(genre,topic,seed,0,0,0,0,0,budget,0)<0)return -1;
        printf("# tv-start=%lld\n",now);
        return 0;
    }
    TvAiring a={block,joining?block:now,0,0,0,0},saved;
    int season=preview&&forced?next_season:0,episode=preview&&forced?next_episode:0,resume_live=0;
    if(joining&&tv_airing_read(&saved)&&saved.season>0&&saved.start<=now&&
       (saved.block==block||tv_airing_current(&saved,now))){
        int ps=0,pe=0,known=tv_play_cursor(saved.id,&ps,&pe);
        int current=tv_airing_current(&saved,now);
        if((known&&(ps>saved.season||(ps==saved.season&&pe>saved.episode)))||
           tv_play_closed(saved.id,saved.season,saved.episode)||
           (!current&&known&&(ps>saved.season||(ps==saved.season&&pe>=saved.episode)))){
            /* A stopped/completed airing is not a live episode to rejoin. */
            a.start=now;joining=0;forced=marathon?saved.id:0;
        }else{
            a=saved;forced=saved.id;season=saved.season;episode=saved.episode;
            resume_live=current;
        }
    }
    for(int step=0;step<96;step++){
        used=total=0;
        const int live=step==0&&resume_live;
        double budget=!live&&end?(end>now?end-now:1):0;
        if(tv_pick_programs(genre,topic,seed+step,forced,season,episode,joining,live,budget,joining?now-a.start:0)<0){
            if(!forced)return -1;
            forced=season=episode=0;continue;
        }
        Entry *e=&entries[0];
        a.id=e->id;a.season=e->season;a.episode=e->episode;a.seconds=tv_estimated_seconds(e->meta);
        if(!joining||now<a.start+a.seconds){
            if(preview)printf("# tv-duration=%d\n",a.seconds);
            else tv_airing_save(&a);
            printf("# tv-start=%lld\n",a.start);return 0;
        }
        a.start+=a.seconds+(ads?120:0);
        /* Joining during a scheduled interlude starts the following episode. */
        if(a.start>now)a.start=now;
        forced=marathon?e->id:0;season=marathon?e->season:0;episode=marathon?e->episode+1:0;
    }
    return -1;
}
