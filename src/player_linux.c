/* Desktop backend. libmpv owns video/audio; the shell retains controller input. */
#define _POSIX_C_SOURCE 200809L
#include <mpv/client.h>
#include "windows_runtime.h"
#include "platform_pipe.h"
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef FLXTR_VERSION
#define FLXTR_VERSION "development"
#endif
#include "youtube_cache.h"
#include "playback_started.h"
#include "tv_runtime.h"
#include "playback_banner.h"
#include "guest_karaoke_qr.h"
static mpv_handle *mpv;
static volatile sig_atomic_t stop;
static FlxtrPipeHandle fd=FLXTR_INVALID_PIPE;
static int menu,row=1,view,subs,scale=2,delay,height=720,episodes,servers,music_video,result=1;
static double start;
static const char *languages[]={"off","auto","eng","nor"};
static void signal_stop(int sig){(void)sig;stop=1;}
static void command(const char *a,const char *b,const char *c){const char *v[]={a,b,c,NULL};mpv_command(mpv,v);}
static void property(const char *name,const char *value){mpv_set_property_string(mpv,name,value);}
static double position(void){double p=start;mpv_get_property(mpv,"time-pos",MPV_FORMAT_DOUBLE,&p);return p;}
static time_t banner_until,banner_update;
static int banner_visible;
static void ass_safe(char *out,size_t size,const char *source){
    size_t used=0;
    while(source[used]&&used<size-4){
        unsigned char c=(unsigned char)source[used];
        out[used++]=(c<32||c==127||c=='{'||c=='}'||c=='\\')?' ':(char)c;
    }
    if(source[used]){
        while(used&&((unsigned char)source[used]&0xc0)==0x80)used--;
        memcpy(out+used,"...",4);
    }else out[used]=0;
}
static void playback_title(char out[160]){
    char *metadata=NULL;
    const char *title=getenv("FLXTR_VIDEO_TITLE");
    if(!title||!*title)title=metadata=mpv_get_property_string(mpv,"media-title");
    ass_safe(out,160,title&&*title?title:"Unknown title");
    mpv_free(metadata);
}
static void panel_overlay(const char *data){
    const char *args[]={"osd-overlay","1","ass-events",data,"1280","720",NULL};
    if(mpv_command(mpv,args)>=0)banner_visible=1;
}
static void show_guest_qr(void){
    uint8_t code[GUEST_QR_BUFFER];
    int modules=guest_qr_encode(code);
    if(!modules)return;
    const int unit=3,side=(modules+2*GUEST_QR_BORDER)*unit;
    char data[35000];
    int x=1252-side;
    size_t used=(size_t)snprintf(data,sizeof(data),
        "{\\an7\\pos(%d,22)\\bord0\\shad0\\1c&HFFFFFF&\\p1}m 0 0 l %d 0 %d %d 0 %d{\\p0}\n"
        "{\\an7\\pos(%d,%d)\\bord0\\shad0\\1c&H000000&\\p1}",
        x,side,side,side,side,x+GUEST_QR_BORDER*unit,22+GUEST_QR_BORDER*unit);
    for(int y=0;y<modules;y++)for(int col=0;col<modules;){
        if(!qrcodegen_getModule(code,col,y)){col++;continue;}
        int first=col++;
        while(col<modules&&qrcodegen_getModule(code,col,y))col++;
        int n=snprintf(data+used,sizeof(data)-used,"m %d %d l %d %d %d %d %d %d ",
            first*unit,y*unit,col*unit,y*unit,col*unit,(y+1)*unit,first*unit,(y+1)*unit);
        if(n<0||(size_t)n>=sizeof(data)-used)return;
        used+=(size_t)n;
    }
    if(used+5>=sizeof(data))return;
    memcpy(data+used,"{\\p0}",6);
    const char *args[]={"osd-overlay","2","ass-events",data,"1280","720",NULL};
    mpv_command(mpv,args);
}
static void banner_poll(time_t now){
    if(menu)return;
    if(now>=banner_until){
        if(banner_visible){command("osd-overlay","1","none");banner_visible=0;}
        return;
    }
    if(banner_visible&&now==banner_update)return;
    char safe[160],series[160];
    playback_title(safe);
    const char *show=getenv("FLXTR_VIDEO_SERIES");
    ass_safe(series,sizeof(series),show?show:"");
    double duration=0,speed=1;int paused=0;
    double pos=position();
    mpv_get_property(mpv,"duration",MPV_FORMAT_DOUBLE,&duration);
    mpv_get_property(mpv,"speed",MPV_FORMAT_DOUBLE,&speed);
    mpv_get_property(mpv,"pause",MPV_FORMAT_FLAG,&paused);
    char detail[64],data[1024];
    playback_banner_detail(detail,now,speed>0?(duration-pos)/speed:0,0,paused);
    char *caption=mpv_get_property_string(mpv,"sub-text");
    const int y=(caption&&*caption?615:650)-(*series?24:0);
    mpv_free(caption);
    /* A series gets its own line above the episode. */
    if(*series)snprintf(data,sizeof(data),
        "{\\an7\\pos(28,%d)\\bord2\\3c&HEFFFE2&\\shad0\\1c&H60220D&\\p1}m 0 0 l 560 0 560 76 0 76{\\p0}\n"
        "{\\an7\\pos(42,%d)\\clip(42,%d,574,%d)\\bord0\\shad0\\fs23\\b1\\q2}%s\n"
        "{\\an7\\pos(42,%d)\\clip(42,%d,574,%d)\\bord0\\shad0\\fs20\\1c&HFFEAD5&\\q2}%s\n"
        "{\\an7\\pos(42,%d)\\bord0\\shad0\\fs17\\1c&HFFEAD5&}%s",
        y,y+3,y,y+27,series,y+28,y+27,y+51,safe,y+53,detail);
    else snprintf(data,sizeof(data),
        "{\\an7\\pos(28,%d)\\bord2\\3c&HEFFFE2&\\shad0\\1c&H60220D&\\p1}m 0 0 l 560 0 560 52 0 52{\\p0}\n"
        "{\\an7\\pos(42,%d)\\clip(42,%d,574,%d)\\bord0\\shad0\\fs23\\b1\\q2}%s\n"
        "{\\an7\\pos(42,%d)\\bord0\\shad0\\fs17\\1c&HFFEAD5&}%s",
        y,y+3,y,y+27,safe,y+29,detail);
    panel_overlay(data);
    banner_update=now;
}
static void request(int action,double p){
    if(p<0)p=0;
    FILE *f=fopen("playback-request.next","w");if(!f)return;
    fprintf(f,"%d %.3f %d %d %d %d\n",action,p,view,subs,scale,delay);
    if(fclose(f)||flxtr_replace_file("playback-request.next","playback-request"))return;
    result=40;stop=1;
}
static void sizing(void){
    property("keepaspect",view==1?"no":"yes");
    property("video-unscaled",view==2?"yes":"no");
}
static const int menu_order[]={1,9,8,12,2,6,0,3,4,5,7,11,10};
#define MENU_ROW_COUNT (sizeof(menu_order)/sizeof(menu_order[0]))
static int menu_info;
static int64_t flip_started,menu_next_refresh;
static void draw(void){
    int64_t now=mpv_get_time_us(mpv);
    double elapsed=flip_started?(now-flip_started)/1000.0:PLAYBACK_FLIP_MS;
    menu_next_refresh=now+1000000;
    if(elapsed>=PLAYBACK_FLIP_MS)flip_started=0;
    double width=playback_flip_width(elapsed);
    int info=menu_info!=(elapsed<PLAYBACK_FLIP_MS/2);
    int half=(int)(420*width);
    int left=640-half;
    int inset=(int)(24*width);
    char data[4096];
    size_t used=(size_t)snprintf(data,sizeof(data),
        "{\\an7\\pos(%d,83)\\bord2\\3c&HEFFFE2&\\shad0\\1c&H6E2A14&\\p1}m 0 0 l %d 0 %d 554 0 554{\\p0}\n"
        "{\\an7\\pos(%d,101)\\bord0\\shad0\\fs30\\b1\\fscx%.2f}%s\n",
        left,2*half,2*half,left+inset,width*100,info?"Now Playing":"Playback");
    if(info){
        char title[160],series[160],synopsis[960];
        playback_title(title);
        const char *show=getenv("FLXTR_VIDEO_SERIES");
        ass_safe(series,sizeof(series),show?show:"");
        /* Series on the title line, the episode under it. */
        char heading[360];
        if(*series)snprintf(heading,sizeof(heading),"%s\\N{\\fs22\\b0}%s",series,title);
        else snprintf(heading,sizeof(heading),"%s",title);
        const int below=*series?26:0;
        const char *description=getenv("FLXTR_VIDEO_SYNOPSIS");
        ass_safe(synopsis,sizeof(synopsis),description&&*description?description:"Description not cached");
        char wrapped[1024];
        const char *source=synopsis;
        size_t length=0;
        while(*source&&length<sizeof(wrapped)-76){
            size_t count=strlen(source);
            if(count>62){
                size_t split=62;
                while(split&&source[split]!=' ')split--;
                if(split)count=split;
                else{
                    count=62;
                    while(((unsigned char)source[count]&0xc0)==0x80)count--;
                }
            }
            memcpy(wrapped+length,source,count);
            length+=count;
            source+=count;
            while(*source==' ')source++;
            if(*source){wrapped[length++]='\\';wrapped[length++]='N';}
        }
        wrapped[length]=0;
        snprintf(data+used,sizeof(data)-used,
            "{\\an7\\pos(%d,160)\\clip(%d,152,%d,%d)\\bord0\\shad0\\fs26\\fscx%.2f\\q2}%s\n"
            "{\\an7\\pos(%d,%d)\\clip(%d,%d,%d,575)\\bord0\\shad0\\fs22\\fscx%.2f}%s\n"
            "{\\an7\\pos(%d,599)\\bord0\\shad0\\fs20\\fscx%.2f}A / Back / Tab   Playback controls",
            left+inset,left,640+half,200+below,100*width,heading,
            left+inset,220+below,left,218+below,640+half,100*width,wrapped,left+inset,100*width);
        panel_overlay(data);
        return;
    }

    char lines[MENU_ROW_COUNT][96];int paused=0;mpv_get_property(mpv,"pause",MPV_FORMAT_FLAG,&paused);
    snprintf(lines[0],96,"%s",paused?"Resume":"Pause");
    snprintf(lines[1],96,"Playback bar / Left -10s / Right +10s");
    snprintf(lines[2],96,"Subtitle language: %s",languages[subs]);
    snprintf(lines[3],96,"Subtitle size: %d",scale);
    snprintf(lines[4],96,"Subtitle delay: %+d sec",delay);
    snprintf(lines[5],96,"Video size: %s",(const char*[]){"Fit","Stretch","1:1"}[view]);
    snprintf(lines[6],96,"Resolution limit: %dp",height);
    snprintf(lines[7],96,"Next server%s",servers?"":" (unavailable)");
    snprintf(lines[8],96,"%s",music_video?"Previous video (unavailable)":episodes?"Previous episode":"Previous episode (unavailable)");
    snprintf(lines[9],96,"%s%s",music_video?"Next music video":"Next episode",episodes?"":" (unavailable)");
    snprintf(lines[10],96,"Stop playback");
    snprintf(lines[11],96,"Now Playing / Synopsis");
    snprintf(lines[12],96,"Open season / Episodes%s",episodes&&!music_video?"":" (unavailable)");

    double current=position(),duration=0;
    mpv_get_property(mpv,"duration",MPV_FORMAT_DOUBLE,&duration);
    double fraction=duration>0&&isfinite(current)?current/duration:0;
    int bar_width=2*(half-inset);
    if(fraction<0)fraction=0;
    if(fraction>1)fraction=1;
    int filled=(int)(bar_width*fraction);
    used+=(size_t)snprintf(data+used,sizeof(data)-used,
        "{\\an7\\pos(%d,151)\\bord0\\shad0\\1c&H%s&\\p1}m 0 0 l %d 0 %d 8 0 8{\\p0}\n"
        "{\\an7\\pos(%d,151)\\bord0\\shad0\\1c&HFFEAD5&\\p1}m 0 0 l %d 0 %d 8 0 8{\\p0}\n",
        left+inset,row==1?"B67855":"744631",bar_width,bar_width,
        left+inset,filled,filled);

    for(size_t index=0;index<MENU_ROW_COUNT;index++){
        int i=menu_order[index];
        int y=173+(int)index*32;
        if(i==row)used+=(size_t)snprintf(data+used,sizeof(data)-used,
            "{\\an7\\pos(%d,%d)\\bord0\\shad0\\1c&H944D30&\\p1}m 0 0 l %d 0 %d 33 0 33{\\p0}\n",
            left+inset/2,y,2*half-inset,2*half-inset);
        used+=(size_t)snprintf(data+used,sizeof(data)-used,
            "{\\an7\\pos(%d,%d)\\bord0\\shad0\\fs24\\fscx%.2f}%s %s\n",
            left+inset,y,width*100,i==row?">":" ",lines[i]);
    }
    char clock[64];
    if(duration>0)snprintf(clock,sizeof(clock),"%.0f / %.0f sec",current,duration);
    else snprintf(clock,sizeof(clock),"%.0f sec",current);
    snprintf(data+used,sizeof(data)-used,
        "{\\an7\\pos(%d,604)\\bord0\\shad0\\fs20\\fscx%.2f}%s   /   Back or Tab to close",
        left+inset,width*100,clock);
    panel_overlay(data);
}
static void flip(void){
    menu_info=!menu_info;
    flip_started=mpv_get_time_us(mpv);
    draw();
}
static void key(char c){
    if(c=='q'){request(10,position());return;}
    if(c=='t'){command("cycle","fullscreen",NULL);return;}
    if(c=='o'){command("cycle","mute",NULL);return;}
    if(c=='n'){if(episodes)request(6,0);return;}
    if(c=='P'){command("cycle","pause",NULL);return;}
    if(c=='F'||c=='R'){command("seek",c=='F'?"10":"-10","relative");return;}
    if(c=='S'){request(7,position());return;}
    if(flip_started)return;
    if(menu_info){if(c=='a'||c=='b'||c=='m')flip();return;}
    if(c=='m'||(c=='b'&&menu)){
        menu=!menu;
        if(menu)draw();
        else{
            command("osd-overlay","1","none");
            banner_visible=0;
            banner_until=0;
        }
        return;
    }
    if(c=='b'){request(7,position());return;}
    if(c=='v'){view=(view+1)%3;sizing();}
    if(!menu){if(c=='l'||c=='r')command("seek",c=='l'?"-10":"10","relative");return;}
    if(c=='u'||c=='d'){
        size_t index=0;
        while(index+1<MENU_ROW_COUNT&&menu_order[index]!=row)index++;
        row=menu_order[(index+(c=='u'?MENU_ROW_COUNT-1:1))%MENU_ROW_COUNT];
    }
    if(c=='a'||c=='l'||c=='r'){
        int d=c=='l'?-1:1;char value[32];
        switch(row){
        case 0:command("cycle","pause",NULL);break;
        case 1:request(1,position()+d*10);break;
        case 2:subs=(subs+d+4)%4;request(1,position());break;
        case 3:scale=scale==2?3:2;property("sub-scale",scale==2?"1":"1.5");break;
        case 4:delay+=d;if(delay>5)delay=5;if(delay< -5)delay=-5;snprintf(value,sizeof(value),"%d",delay);property("sub-delay",value);break;
        case 5:view=(view+d+3)%3;sizing();break;
        case 6:request(d>0?2:3,position());break;
        case 7:if(servers)request(4,position());break;
        case 8:if(episodes&&!music_video)request(5,0);break;
        case 9:if(episodes)request(6,0);break;
        case 10:request(7,position());break;
        case 11:flip();return;
        case 12:if(episodes&&!music_video)request(8,position());break;
        }
    }
    if(menu&&!stop)draw();
}
#ifdef _WIN32
#define main flxtr_player_main
#endif
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--version")){puts(FLXTR_VERSION);return 0;}
    if(argc<2)return 2;
    int buffer=15,mb=128,headless=0;FlxtrPipeHandle preload_fd=FLXTR_INVALID_PIPE;double duration=0;
    for(int i=2;i<argc;i++){
        const char *a=argv[i];
        if(!strcmp(a,"--episodes")){episodes=1;continue;}
        if(!strcmp(a,"--servers")){servers=1;continue;}
        if(!strcmp(a,"--headless")){headless=1;continue;}
        if(a[0]>='0'&&a[0]<='9'){char *end;duration=strtod(a,&end);if(*end||duration<=0||duration>86400)return 2;continue;}
        if(i+1==argc)return 2;
        const char *v=argv[++i];
        if(!strcmp(a,"--height"))height=atoi(v);
        else if(!strcmp(a,"--start"))start=strtod(v,NULL);
        else if(!strcmp(a,"--duration"))duration=strtod(v,NULL);
        else if(!strcmp(a,"--control-fd")||!strcmp(a,"--control-handle")){
            if(flxtr_pipe_parse(v,&fd))return 2;
        }else if(!strcmp(a,"--preload-fd")||!strcmp(a,"--preload-handle")){
            if(flxtr_pipe_parse(v,&preload_fd))return 2;
        }
        else if(!strcmp(a,"--buffer-seconds"))buffer=atoi(v);
        else if(!strcmp(a,"--buffer-mb"))mb=atoi(v);
        else if(!strcmp(a,"--subtitle-size"))scale=atoi(v);
        else if(!strcmp(a,"--subtitle-delay"))delay=atoi(v);
        else if(!strcmp(a,"--view")){if(!strcmp(v,"stretch"))view=1;else if(!strcmp(v,"pixel"))view=2;}
        else if(!strcmp(a,"--subtitles")){for(int n=0;n<4;n++)if(!strcmp(v,languages[n]))subs=n;}
        else return 2;
    }
    if((height!=480&&height!=720&&height!=1080)||mb<16||mb>256||buffer<1||buffer>30||start<0||start>86400)return 2;
    signal(SIGTERM,signal_stop);signal(SIGINT,signal_stop);
    if(preload_fd!=FLXTR_INVALID_PIPE){
        if(flxtr_pipe_nonblocking(preload_fd))return 1;
        char go=0;ptrdiff_t n;
        for(;;){
            n=flxtr_pipe_read(preload_fd,&go,1);
            if(n>=0||errno!=EAGAIN||stop)break;
#ifdef _WIN32
            Sleep(10);
#else
            struct timespec pause_time={0,10000000};nanosleep(&pause_time,NULL);
#endif
        }
        flxtr_pipe_close(preload_fd);if(n!=1||go!='G'||stop)return 1;
    }
    music_video=getenv("FLXTR_VIDEO_KIND")&&!strcmp(getenv("FLXTR_VIDEO_KIND"),"youtube");
    mpv=mpv_create();if(!mpv)return 1;
    const char *title=getenv("FLXTR_VIDEO_TITLE");if(title&&*title)mpv_set_option_string(mpv,"force-media-title",title);
    mpv_set_option_string(mpv,"config","no");mpv_set_option_string(mpv,"terminal","yes");
    mpv_set_option_string(mpv,"term-status-msg","");
    mpv_set_option_string(mpv,"ytdl","no");mpv_set_option_string(mpv,"input-default-bindings","yes");
    mpv_set_option_string(mpv,"input-vo-keyboard","yes");mpv_set_option_string(mpv,"osc","no");
    mpv_set_option_string(mpv,"scripts",
#ifdef _WIN32
        flxtr_win_resource("linux-controls.lua")
#else
        "./linux-controls.lua"
#endif
    );
    /* Match the fullscreen menu instead of sizing a new window to the video. */
    mpv_set_option_string(mpv,"fullscreen","yes");
    mpv_set_option_string(mpv,"title","FlXtR");
    mpv_set_option_string(mpv,"force-window","yes");mpv_set_option_string(mpv,"hwdec","auto-safe");
#ifndef _WIN32
    /* Gamescope exposes both display protocols. Keep the player on the same
     * Xwayland display as SDL; avoid zero-copy VA-API/driver interop in this
     * compatibility profile. Generic Linux and Windows retain their defaults. */
    const char *deck=getenv("FLXTR_STEAMDECK");
    if(!headless&&deck&&!strcmp(deck,"1")){
        if(mpv_set_option_string(mpv,"vo","gpu,x11")<0||
           mpv_set_option_string(mpv,"gpu-api","opengl")<0||
           mpv_set_option_string(mpv,"gpu-context","x11egl")<0||
           mpv_set_option_string(mpv,"hwdec","no")<0){
            fputs("Steam Deck video profile could not be configured\n",stderr);
            mpv_terminate_destroy(mpv);return 1;
        }
        fputs("Steam Deck video: X11/EGL, software decoding, X11 fallback\n",stderr);
    }
#endif
    mpv_set_option_string(mpv,"tls-verify","yes");
#ifdef _WIN32
    mpv_set_option_string(mpv,"tls-ca-file",FLXTR_CA_BUNDLE);
#endif
mpv_set_option_string(mpv,"cache","yes");
    /* mpv's disk cache is append-only, unlike Steam Link's bounded ring file. */
    mpv_set_option_string(mpv,"cache-on-disk","no");
    char value[160];snprintf(value,sizeof(value),"%d",buffer);mpv_set_option_string(mpv,"cache-secs",value);
    mpv_set_option_string(mpv,"cache-pause-initial","yes");mpv_set_option_string(mpv,"cache-pause-wait",value);
    snprintf(value,sizeof(value),"%d",mb*1024*1024);mpv_set_option_string(mpv,"demuxer-max-bytes",value);
    mpv_set_option_string(mpv,"demuxer-max-back-bytes","0");
    snprintf(value,sizeof(value),"%.3f",start);mpv_set_option_string(mpv,"start",value);
    snprintf(value,sizeof(value),"%d",delay);mpv_set_option_string(mpv,"sub-delay",value);
    mpv_set_option_string(mpv,"sub-scale",scale==3?"1.5":"1");
    if(!subs)mpv_set_option_string(mpv,"sid","no");else if(subs>1)mpv_set_option_string(mpv,"slang",languages[subs]);
    /* Match the source variant to the same height limit as the Steam Link. */
    mpv_set_option_string(mpv,"hls-bitrate",height<=480?"1000000":height<=720?"3000000":"6000000");
    if(getenv("FLXTR_MEDIA_PROVIDER")&&!strcmp(getenv("FLXTR_MEDIA_PROVIDER"),"megaplay")){
        mpv_set_option_string(mpv,"referrer","https://megaplay.buzz/");
        mpv_set_option_string(mpv,"user-agent","FlXtR-Steamlink/0.2");
        mpv_set_option_string(mpv,"demuxer-lavf-o","allowed_extensions=ALL,extension_picky=0");
    }
    const char *agent=getenv("FLXTR_VIDEO_USER_AGENT");
    if(agent&&strlen(agent)<=500&&!strpbrk(agent,"\r\n"))mpv_set_option_string(mpv,"user-agent",agent);
    const char *audio=getenv("FLXTR_EXTERNAL_AUDIO");
    if(audio&&*audio){
        if(!youtube_cache_file(audio,".m4a")&&(strncmp(audio,"https://",8)||strlen(audio)>16000||strpbrk(audio,"\r\n"))){mpv_terminate_destroy(mpv);return 2;}
        mpv_node item={.u.string=(char*)audio,.format=MPV_FORMAT_STRING};
        mpv_node_list list={.num=1,.values=&item,.keys=NULL};
        mpv_node node={.u.list=&list,.format=MPV_FORMAT_NODE_ARRAY};
        if(mpv_set_option(mpv,"audio-files",MPV_FORMAT_NODE,&node)<0){mpv_terminate_destroy(mpv);return 1;}
    }
    if(headless){mpv_set_option_string(mpv,"vo","null");mpv_set_option_string(mpv,"ao","null");}
    if(duration>0){snprintf(value,sizeof(value),"%.3f",duration);mpv_set_option_string(mpv,"length",value);}
    if(mpv_initialize(mpv)<0){mpv_terminate_destroy(mpv);return 1;}
    sizing();if(fd!=FLXTR_INVALID_PIPE&&flxtr_pipe_nonblocking(fd)){
        mpv_terminate_destroy(mpv);return 1;
    }
    command("loadfile",argv[1],NULL);
    const char *external=getenv("FLXTR_SUBTITLE_ENGLISH");
    if(external&&*external)command("sub-add",external,"select");
    int playback_marked=0;
    double runtime_budget=tv_runtime_budget(start);
    while(!stop){
        char keys[32];ptrdiff_t n;while(fd!=FLXTR_INVALID_PIPE&&(n=flxtr_pipe_read(fd,keys,sizeof(keys)))>0)for(ptrdiff_t i=0;i<n;i++)key(keys[i]);
        if(stop)break;
        mpv_event *e=mpv_wait_event(mpv,0.02);
        if(runtime_budget>0&&!playback_marked&&
           (e->event_id==MPV_EVENT_FILE_LOADED||e->event_id==MPV_EVENT_PLAYBACK_RESTART)){
            double actual=0;
            mpv_get_property(mpv,"duration",MPV_FORMAT_DOUBLE,&actual);
            if(!tv_runtime_fits(actual,runtime_budget)){
                fprintf(stderr,"TV runtime exceeds the estimate: %.0f seconds\n",actual);
                result=TV_RUNTIME_REJECTED;break;
            }
        }
        if(e->event_id==MPV_EVENT_FILE_LOADED)sizing();
        if(e->event_id==MPV_EVENT_PLAYBACK_RESTART){
            if(!playback_marked){playback_mark_started(position());playback_marked=1;if(!headless)show_guest_qr();}
            if(!headless)banner_until=time(NULL)+PLAYBACK_BANNER_SECONDS;
        }
        if(menu&&(flip_started||(!menu_info&&mpv_get_time_us(mpv)>=menu_next_refresh)))draw();
        if(!headless)banner_poll(time(NULL));
        if(e->event_id==MPV_EVENT_CLIENT_MESSAGE){mpv_event_client_message *m=e->data;if(m->num_args==2&&!strcmp(m->args[0],"flxtr"))key(m->args[1][0]);}
        if(e->event_id==MPV_EVENT_END_FILE){
            mpv_event_end_file *end=e->data;
            if(end->reason==MPV_END_FILE_REASON_EOF)result=0;
            else if(end->reason!=MPV_END_FILE_REASON_ERROR)request(7,position());
            break;
        }
        if(e->event_id==MPV_EVENT_SHUTDOWN){request(7,position());break;}
    }
    if(stop&&result==1)result=0;
    if(fd!=FLXTR_INVALID_PIPE)flxtr_pipe_close(fd);
    mpv_terminate_destroy(mpv);return result;
}

#ifdef _WIN32
#undef main
FLXTR_WINDOWS_CONSOLE_ENTRY(flxtr_player_main)
#endif
