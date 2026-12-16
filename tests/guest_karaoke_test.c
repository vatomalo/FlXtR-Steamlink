#define main shell_main
#include "../src/shell.c"
#undef main
#include <assert.h>

static void request(const char *method,const char *route,const char *body,int expected){
    int n=snprintf(api_setup.input,sizeof(api_setup.input),
        "%s %s%s HTTP/1.1\r\nHost: %s\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: %zu\r\n\r\n%s",
        method,api_setup.path,route,api_setup.host,strlen(body),body);
    assert(n>0&&(size_t)n<sizeof(api_setup.input));
    api_setup.used=(size_t)n;
    api_request();
    int code=0;
    assert(sscanf(api_setup.output,"HTTP/1.1 %d",&code)==1&&code==expected);
}
int main(void){
    char temp[]="/tmp/flxtr-guest-XXXXXX";assert(mkdtemp(temp));assert(!chdir(temp));
    assert(!SDL_Init(SDL_INIT_TIMER));
    assert(!mkdir("scripts",0700));
    FILE *script=fopen("scripts/music-runtime.sh","w");assert(script);
    fputs("test \"$1\" = tools/music.py && test \"$2\" = guest-karaoke || exit 2\n"
          "printf 'abcdefghijk\\tSong one\\nlmnopqrstuv\\tSong two\\n'\n",script);
    fclose(script);

    assert(!api_setup_start("127.0.0.1",SDL_GetTicks()));
    api_setup.guest=1;
    request("GET","phone","",404);
    request("GET","app.js","",404);
    request("POST","upload/x.mp4","payload",400);
    request("POST","","control=p",403);
    request("POST","","subdl=keep-this-private",403);
    request("GET","queue","",200);
    request("GET","setlist","",200);
    request("POST","","search=Artist+and+song",200);
    Uint32 began=SDL_GetTicks();
    while(guest_worker.id){assert(SDL_GetTicks()-began<3000);guest_poll();SDL_Delay(1);}

    request("GET","results/1","",200);
    assert(strstr(api_setup.output,"Song one")&&strstr(api_setup.output,"Song two"));
    request("POST","","add=1%3Aunknownclip",404);
    request("POST","","add=1%3Aabcdefghijk",200);
    request("POST","","add=1%3Aabcdefghijk",200);
    request("POST","","add=1%3Almnopqrstuv",200);
    assert(guest_count==2);
    request("GET","queue","",200);
    assert(strstr(api_setup.output,"Song one\nlmnopqrstuv\tSong two\n"));
    guest_remove_next();
    assert(guest_count==1&&!strcmp(guest_queue[0].title,"Song two"));
    request("POST","","search=Second",200);
    while(guest_worker.id){assert(SDL_GetTicks()-began<3000);guest_poll();SDL_Delay(1);}
    request("GET","results/2","",200);
    assert(guest_count==1);

    FILE *setlist=fopen("karaoke-setlist.tsv","w");assert(setlist);
    fputs("11111111111\t林志炫 - 單身情歌\tzh\n22222222222\tInvalid language\tzz\n",setlist);
    fclose(setlist);
    request("GET","setlist","",200);
    assert(strstr(api_setup.output,"11111111111\t林志炫 - 單身情歌"));
    assert(!strstr(api_setup.output,"22222222222"));
    request("POST","","add=setlist%3A22222222222",404);
    request("POST","","add=setlist%3A11111111111",200);
    request("POST","","add=setlist%3A11111111111",200);
    assert(guest_count==2&&guest_queue[1].mandarin);
    unlink("karaoke-setlist.tsv");

    guest_count=GUEST_QUEUE;
    for(int i=0;i<guest_count;i++){
        snprintf(guest_queue[i].id,sizeof(guest_queue[i].id),"%011u",(unsigned)i);
        memset(guest_queue[i].title,'A'+i,sizeof(guest_queue[i].title)-1);
        guest_queue[i].title[sizeof(guest_queue[i].title)-1]=0;
    }
    request("GET","queue","",200);
    assert(strstr(api_setup.output,"00000000023\tXXXX"));
    request("POST","","add=2%3Aabcdefghijk",409);
    request("GET","results/9999999999","",404);

    guest_reset();api_setup_close();

    /* The regular controller Start route and menu-key aliases reach the player. */
    int controls[2];assert(!pipe(controls));
    player_pid=123;player_menu=1;player_control=controls[1];
    action(SDLK_i);action(SDLK_TAB);action(SDLK_F5);
    char commands[3];assert(read(controls[0],commands,sizeof(commands))==3);
    assert(!memcmp(commands,"mmm",3));
    close(controls[0]);close(controls[1]);player_pid=0;player_control=-1;

    assert(!mkdir("phone-files",0700));
    const char *video="phone-files/local-song.mp4",*chart="phone-files/local-song.flxguide";
    FILE *file=fopen(video,"w");assert(file);fclose(file);
    file=fopen(chart,"w");assert(file);fclose(file);
    browse=(Browse){OFFLINE_MODE,1,1,0,0,0,"",""};
    video_download_list();assert(count==1&&!strcmp(titles[0].url,video));
    unlink(video);unlink(chart);
    const GuestSong prepared={"11111111111","林志炫 - 單身情歌",1};
    Title local={0};
    const char *saved_video="phone-files/karaoke-yt-11111111111.mp4";
    const char *saved_guide="phone-files/karaoke-yt-11111111111.flxguide";
    file=fopen(saved_video,"w");assert(file);fclose(file);
    assert(!guest_local_song(&prepared,&local));
    file=fopen(saved_guide,"w");assert(file);fclose(file);
    assert(guest_local_song(&prepared,&local));
    assert(!strcmp(local.title,prepared.title)&&!strcmp(local.url,saved_video)&&!strcmp(local.kind,"karaoke"));
    unlink(saved_video);unlink(saved_guide);rmdir("phone-files");

    SDL_Quit();
    unlink("music-cache/guest-search.log");rmdir("music-cache");
    unlink("scripts/music-runtime.sh");rmdir("scripts");
    assert(!chdir("/tmp")&&!rmdir(temp));
    puts("PASS: guest search, repeat search, shared FIFO, duplicates and remote-control isolation");
    return 0;
}
