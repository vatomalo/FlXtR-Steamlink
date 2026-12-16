/* The QR session owns the guest requests. Only the local host starts playback. */
#include <limits.h>
#include "platform_process.h"

#define GUEST_RESULTS 8
#define GUEST_QUEUE 24
#define GUEST_SEARCH_SLOTS 8

typedef struct {char id[12],title[160];int mandarin;} GuestSong;
static struct {
    unsigned ticket;
    int ready,count;
    GuestSong songs[GUEST_RESULTS];
} guest_results[GUEST_SEARCH_SLOTS];
static GuestSong guest_queue[GUEST_QUEUE];
static unsigned guest_ticket;
static int guest_count;
static FlxtrProcess guest_worker;
static Uint32 guest_started;
static const char guest_result_file[]="music-cache/guest-search.tsv";

static void guest_reset(void){
    if(guest_worker.id){
        flxtr_process_stop(&guest_worker,1);
        flxtr_process_wait(&guest_worker,1000,NULL);
        memset(&guest_worker,0,sizeof(guest_worker));
    }
    memset(guest_results,0,sizeof(guest_results));
    guest_count=0;
    unlink(guest_result_file);
}
static int guest_id(const char *id){
    return strlen(id)==11&&strspn(id,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")==11;
}
static int guest_read_songs(FILE *file,GuestSong *songs,int capacity,int setlist){
    int count=0;char line[512];
    while(count<capacity&&fgets(line,sizeof(line),file)){
        if(!strchr(line,'\n')){
            int c;while((c=fgetc(file))!='\n'&&c!=EOF){}
            continue;
        }
        line[strcspn(line,"\r\n")]=0;
        char *title=strchr(line,'\t');
        if(!title)continue;
        *title++=0;
        char *language=strchr(title,'\t');
        if(language){
            *language++=0;
            if(!setlist||strcmp(language,"zh"))continue;
        }
        if(!guest_id(line)||!*title||strlen(title)>=sizeof(songs[0].title))continue;
        GuestSong *song=&songs[count++];
        memcpy(song->id,line,sizeof(song->id));
        snprintf(song->title,sizeof(song->title),"%.159s",title);
        song->mandarin=language!=NULL;
    }
    return count;
}
static int guest_load_setlist(GuestSong songs[GUEST_QUEUE]){
    FILE *file=fopen("karaoke-setlist.tsv","r");
    if(!file)return 0;
    int count=guest_read_songs(file,songs,GUEST_QUEUE,1);
    fclose(file);return count;
}
static void guest_poll(void){
    if(!guest_worker.id)return;
    int code=1;
    if(!flxtr_process_poll(&guest_worker,&code)){
        if(SDL_GetTicks()-guest_started<25000)return;
        flxtr_process_stop(&guest_worker,1);
        return;
    }
    memset(&guest_worker,0,sizeof(guest_worker));
    unsigned slot=guest_ticket%GUEST_SEARCH_SLOTS;
    guest_results[slot].ready=code==0?1:-1;
    FILE *f=code==0?fopen(guest_result_file,"r"):NULL;
    if(f){
        guest_results[slot].count=guest_read_songs(f,guest_results[slot].songs,GUEST_RESULTS,0);
        fclose(f);
    }
    unlink(guest_result_file);
}
static int guest_find(const char *query,char *out,size_t size){
    guest_poll();
    if(!*query||strlen(query)>120||!query[strspn(query," ")]){snprintf(out,size,"Enter a song or artist.");return 400;}
    if(guest_worker.id){snprintf(out,size,"Another search is running. Try again in a moment.");return 409;}
    if(mkdir("music-cache",0700)&&errno!=EEXIST)return 503;
    FlxtrSpawnOptions options={.stdout_path=guest_result_file,.stderr_path="music-cache/guest-search.log",.process_tree=1};
#ifdef _WIN32
    char runtime[PATH_MAX],python[PATH_MAX],script[PATH_MAX],cert[PATH_MAX];
    snprintf(runtime,sizeof(runtime),"%s/music-runtime",flxtr_win_binary_dir());
    snprintf(python,sizeof(python),"%s/bin/python.exe",runtime);
    snprintf(script,sizeof(script),"%s/tools/music.py",flxtr_win_binary_dir());
    snprintf(cert,sizeof(cert),"%s/certs/cacert.pem",flxtr_win_binary_dir());
    setenv("PYTHONHOME",runtime,1);setenv("SSL_CERT_FILE",cert,1);
    const char *args[]={"python","-I",script,"guest-karaoke",query,NULL};
    int rc=flxtr_process_start(&guest_worker,python,args,&options);
    unsetenv("PYTHONHOME");
#else
    const char *args[]={"sh","scripts/music-runtime.sh","tools/music.py","guest-karaoke",query,NULL};
    int rc=flxtr_process_start(&guest_worker,"/bin/sh",args,&options);
#endif
    if(rc){snprintf(out,size,"Could not start video search.");return 503;}
    if(!++guest_ticket)guest_ticket++;
    unsigned slot=guest_ticket%GUEST_SEARCH_SLOTS;
    memset(&guest_results[slot],0,sizeof(guest_results[slot]));
    guest_results[slot].ticket=guest_ticket;
    guest_started=SDL_GetTicks();
    snprintf(out,size,"%u",guest_ticket);return 200;
}
static int guest_list(const GuestSong *songs,int count,char *out,size_t size){
    size_t used=0;
    for(int i=0;i<count;i++){
        int n=snprintf(out+used,size-used,"%s\t%s\n",songs[i].id,songs[i].title);
        if(n<0||(size_t)n>=size-used)return 500;
        used+=(size_t)n;
    }
    return 200;
}
static unsigned guest_parse_ticket(const char *text,const char *suffix){
    size_t digits=strspn(text,"0123456789");
    if(!digits||digits>10)return 0;
    char *end;
    unsigned long long ticket=strtoull(text,&end,10);
    return ticket<=UINT_MAX&&!strcmp(end,suffix)?(unsigned)ticket:0;
}
static int guest_get(const char *route,char *out,size_t size){
    if(!strcmp(route,"queue"))return guest_list(guest_queue,guest_count,out,size);
    if(!strcmp(route,"setlist")){
        GuestSong songs[GUEST_QUEUE];int count=guest_load_setlist(songs);
        return guest_list(songs,count,out,size);
    }
    if(strncmp(route,"results/",8))return 404;
    unsigned ticket=guest_parse_ticket(route+8,"");
    if(!ticket)return 404;
    unsigned slot=ticket%GUEST_SEARCH_SLOTS;
    if(guest_results[slot].ticket!=ticket){snprintf(out,size,"Search expired. Search again.");return 404;}
    if(!guest_results[slot].ready)return 202;
    if(guest_results[slot].ready<0){snprintf(out,size,"Video search failed. Please try again.");return 503;}
    return guest_list(guest_results[slot].songs,guest_results[slot].count,out,size);
}
static int guest_add(const char *id,const GuestSong *songs,int count,char *out,size_t size){
    for(int i=0;i<count;i++){
        const GuestSong *song=&songs[i];
        if(strcmp(id,song->id))continue;
        for(int j=0;j<guest_count;j++)if(!strcmp(id,guest_queue[j].id)){
            if(song->mandarin&&!guest_queue[j].mandarin){
                guest_queue[j]=*song;
#ifdef GUEST_SONG_QUEUED
                GUEST_SONG_QUEUED(song->id,song->title,song->mandarin);
#endif
            }
            snprintf(out,size,"Already in the queue.");return 200;
        }
        if(guest_count==GUEST_QUEUE){snprintf(out,size,"Queue is full.");return 409;}
        guest_queue[guest_count++]=*song;
#ifdef GUEST_SONG_QUEUED
        GUEST_SONG_QUEUED(song->id,song->title,song->mandarin);
#endif
        snprintf(out,size,"Added to the queue.");return 200;
    }
    return 404;
}
static int guest_post(const char *field,const char *encoded,char *out,size_t size){
    char value[256];
    if(phone_decode(encoded,value,sizeof(value)))return 400;
    if(!strcmp(field,"search"))return guest_find(value,out,size);
    if(strcmp(field,"add"))return 403;
    const char *id=strchr(value,':');
    if(!id||!guest_id(id+1))return 400;
    if(!strncmp(value,"setlist:",8)){
        GuestSong songs[GUEST_QUEUE];int count=guest_load_setlist(songs);
        return guest_add(id+1,songs,count,out,size);
    }
    unsigned ticket=guest_parse_ticket(value,id);
    if(!ticket)return 400;
    id++;
    unsigned slot=ticket%GUEST_SEARCH_SLOTS;
    if(guest_results[slot].ticket!=ticket){snprintf(out,size,"Search again to add this song.");return 404;}
    return guest_add(id,guest_results[slot].songs,guest_results[slot].count,out,size);
}
static void guest_remove_next(void){
    if(guest_count>0)memmove(guest_queue,guest_queue+1,(size_t)(--guest_count)*sizeof(guest_queue[0]));
}
static int guest_local_song(const GuestSong *song,Title *video){
    if(!guest_id(song->id))return 0;
    snprintf(video->url,sizeof(video->url),"phone-files/karaoke-yt-%s.mp4",song->id);
    char guide[128];
    if(!karaoke_guide_path(video->url,guide,sizeof(guide)))return 0;
    snprintf(video->title,sizeof(video->title),"%.79s",song->title);
    strcpy(video->kind,"karaoke");
    return 1;
}
static void guest_play_next(void){
    if(!guest_count){snprintf(status,sizeof(status),"QUEUE IS EMPTY / SCAN TO ADD A SONG");return;}
    if(player_pid||youtube_pid||catalog_pid||update_pid){
        snprintf(status,sizeof(status),"VIDEO PLAYER IS BUSY / TRY AGAIN");return;
    }
    tv_active=auto_active=0;tv_cancel_prepared();viewing=default_viewing;
    Title local={0};
    if(guest_local_song(&guest_queue[0],&local)){
        restart_position=0;launch_player(&local);
        if(player_pid>0)guest_remove_next();
        return;
    }
    char url[64];
    snprintf(url,sizeof(url),"https://www.youtube.com/watch?v=%s",guest_queue[0].id);
    if(youtube_spawn(url,0)){
        snprintf(status,sizeof(status),"VIDEO PLAYER IS BUSY / TRY AGAIN");
        return;
    }
#ifdef GUEST_SONG_QUEUED
    GUEST_SONG_QUEUED(guest_queue[0].id,guest_queue[0].title,guest_queue[0].mandarin);
#endif
    guest_remove_next();
}
