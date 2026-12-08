#ifndef FLXTR_SERIES_LABEL_H
#define FLXTR_SERIES_LABEL_H
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* The banner shows the series name above the episode. Episode rows only
 * carry the episode name, so the series name is kept beside the cached
 * synopsis: media-info-cache/tv-<series id>.name, anime-episode-<id>.name. */
static inline void series_name_save(const char *kind,int id,const char *name){
    if(id<1||!name||!*name)return;
    char path[96],next[112];
    snprintf(path,sizeof(path),"media-info-cache/%s-%d.name",kind,id);
    snprintf(next,sizeof(next),"%s.next",path);
    char old[80]="";
    FILE *f=fopen(path,"r");
    if(f){if(!fgets(old,sizeof(old),f))old[0]=0;fclose(f);old[strcspn(old,"\r\n")]=0;}
    if(!strcmp(old,name))return;
    mkdir("media-info-cache",0700);
    f=fopen(next,"w");if(!f)return;
    fprintf(f,"%.79s\n",name);
    if(fclose(f)||rename(next,path))unlink(next);
}
static inline int series_name_read(const char *kind,int id,char *out,size_t cap){
    out[0]=0;
    if(id<1)return 0;
    char path[96];
    snprintf(path,sizeof(path),"media-info-cache/%s-%d.name",kind,id);
    FILE *f=fopen(path,"r");if(!f)return 0;
    if(!fgets(out,(int)cap,f))out[0]=0;
    fclose(f);out[strcspn(out,"\r\n")]=0;
    return out[0]!=0;
}

static inline void episode_label(char *out,size_t cap,int season,int episode,const char *name){
    int n=snprintf(out,cap,"S%d E%d",season,episode);
    if(n>0&&(size_t)n<cap&&name&&*name)snprintf(out+n,cap-(size_t)n," - %s",name);
}
/* series: the show, or "" when the title stands alone (movies, songs).
 * label: what goes under it, the episode with its season and number. */
static inline void playback_labels(const char *kind,const char *title,const char *meta,
                                   int season,int episode,const char *known_series,
                                   char *series,size_t series_cap,char *label,size_t label_cap){
    series[0]=0;
    snprintf(label,label_cap,"%s",title);
    if(!strcmp(kind,"episode")){
        int s=0,e=0,used=0;
        const char *slot=strstr(meta,"/ S");
        /* TV mode rows name the show; the episode is in the meta. */
        if(!strncmp(meta,"TV MODE /",9)){
            snprintf(series,series_cap,"%s",title);
            if(slot&&sscanf(slot,"/ S%d E%d / %n",&s,&e,&used)==2&&used&&slot[used])
                episode_label(label,label_cap,s,e,slot+used);
            else if(season>0&&episode>0)episode_label(label,label_cap,season,episode,"");
            else label[0]=0;
            return;
        }
        if(known_series&&*known_series)snprintf(series,series_cap,"%s",known_series);
        if(season>0&&episode>0)episode_label(label,label_cap,season,episode,title);
        return;
    }
    if(!strcmp(kind,"kiss-episode")&&known_series&&*known_series)
        snprintf(series,series_cap,"%s",known_series);
}
#endif
