#ifndef PLAYBACK_SEEK
#define PLAYBACK_SEEK(position) menu_restart(1,position)
#endif
#ifndef PLAYBACK_ADAPTIVE
#define PLAYBACK_ADAPTIVE 0
#endif
#ifndef PLAYBACK_AUDIO_PAUSE
#define PLAYBACK_AUDIO_PAUSE(value) do{if(menu_audio)SDL_PauseAudioDevice(menu_audio,value);}while(0)
#endif
/* Subtitle choices. A player that can switch tracks while the video runs
 * defines these; the default restarts for the five fixed settings. Either
 * way nothing happens until the menu closes. */
#ifndef PLAYBACK_SUBTITLE_COUNT
#define PLAYBACK_SUBTITLE_COUNT() 5
#define PLAYBACK_SUBTITLE_CURRENT() menu_subtitles
#define PLAYBACK_SUBTITLE_NAME(choice,out,size) snprintf(out,size,"%s",(const char*[]){"OFF","AUTO","ENGLISH","NORWEGIAN","SPANISH"}[choice])
#define PLAYBACK_SUBTITLE_APPLY(choice) do{menu_subtitles=(choice);menu_restart(1,playback_position());}while(0)
#endif
/* Single hardware overlay plane: the menu owns it while visible. */
#include <sys/stat.h>
#include <ctype.h>
#include "playback_banner.h"
/* A restart for another reason (quality, server) carries the choice along. */
#ifndef MENU_KEEP_SUBTITLES
#define MENU_KEEP_SUBTITLES() do{if(menu_subtitle_choice>=0){menu_subtitles=menu_subtitle_choice;menu_subtitle_choice=-1;}}while(0)
#endif
/* Display and navigation order, indexed by the existing playback actions. */
static const int menu_order[]={1,9,8,10,2,6,0,3,4,5,7,11,12,13,15,14};
#define MENU_ROW_COUNT (sizeof(menu_order)/sizeof(menu_order[0]))
static int control_fd=-1,menu_open,menu_row=1,menu_info,paused,requested_action;
static Uint32 menu_flip_started;
static int menu_flipping;
static int menu_height=720,menu_subtitles,menu_subtitle_choice=-1,menu_episodes,menu_servers;
static int seek_scrubbing,seek_was_paused;
static double seek_target;
static double playback_start,media_duration;
static SDL_AudioDeviceID menu_audio;
static CSLVideoOverlay *menu_overlay,*banner_overlay;
static int banner_visible;
static char banner_title[160],banner_series[96];
static int64_t pause_started;
static double playback_position(void){
#ifdef PLAYBACK_POSITION
    return PLAYBACK_POSITION();
#else
    if(origin==AV_NOPTS_VALUE||!clock_start)return playback_start;
    double p=(origin+(paused?pause_started:av_gettime_relative())-clock_start)/(double)AV_TIME_BASE;
    return p<0?0:p;
#endif
}
static void panel_text(uint32_t *pixels,int pitch,int y,const char *label,int limit,uint32_t color){
    for(int n=0;label[n]&&n<limit;n++){
        int letter=toupper((unsigned char)label[n]);
        size_t i;for(i=0;i<sizeof(glyphs)/sizeof(glyphs[0]);i++)if(glyphs[i].c==letter)break;
        if(i==sizeof(glyphs)/sizeof(glyphs[0]))continue;
        for(int yy=0;yy<7;yy++)for(int x=0;x<5;x++)if(glyphs[i].row[yy]&(16>>x))
            for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
                ((uint32_t*)((char*)pixels+(y+yy*2+dy)*pitch))[16+n*12+x*2+dx]=color;
    }
}
static void menu_text(uint32_t *pixels,int pitch,int y,const char *label,uint32_t color){
    panel_text(pixels,pitch,y,label,58,color);
}
enum { MENU_OVERLAY_WIDTH=740,MENU_OVERLAY_HEIGHT=416 };
static void menu_show(float width){
#ifdef PLAYBACK_MENU_COMPOSITE
    if(PLAYBACK_MENU_COMPOSITE(width))return;
#endif
    SLVideo_SetOverlayDisplayArea(menu_overlay,(1-width)/2,0.06f,width,0.88f);
    SLVideo_ShowOverlay(menu_overlay);
}
static void menu_hide(void){
#ifdef PLAYBACK_MENU_CLEAR
    PLAYBACK_MENU_CLEAR();
#endif
    if(menu_overlay)SLVideo_HideOverlay(menu_overlay);
}
static void menu_draw(void){
    if(!view_context)return;
    if(banner_visible){SLVideo_HideOverlay(banner_overlay);banner_visible=0;}
    if(view_overlay)SLVideo_HideOverlay(view_overlay);
    if(subtitle_overlay)SLVideo_HideOverlay(subtitle_overlay);
    overlay_until=0;subtitle_visible=-2;
    /* Keep the overlay visible while repainting to avoid a blank-frame flash. */
    int pitch=MENU_OVERLAY_WIDTH*(int)sizeof(uint32_t);
    uint32_t *pixels=NULL;
#ifdef PLAYBACK_MENU_PIXELS
    pixels=PLAYBACK_MENU_PIXELS();
#endif
    if(!pixels){
        if(!menu_overlay)menu_overlay=SLVideo_CreateOverlay(view_context,MENU_OVERLAY_WIDTH,MENU_OVERLAY_HEIGHT);
        if(!menu_overlay)return;
        SLVideo_GetOverlayPixels(menu_overlay,&pixels,&pitch);
        if(!pixels||pitch<MENU_OVERLAY_WIDTH*(int)sizeof(*pixels))return;
    }
    Uint32 flip_elapsed=menu_flipping?SDL_GetTicks()-menu_flip_started:PLAYBACK_FLIP_MS;
    if(flip_elapsed>=PLAYBACK_FLIP_MS)menu_flipping=0;
    float width=0.74f*(float)playback_flip_width(flip_elapsed);
    int show_info=menu_info!=(flip_elapsed<PLAYBACK_FLIP_MS/2);
    for(int y=0;y<416;y++){
        uint32_t *line=(uint32_t*)((char*)pixels+y*pitch);
        for(int x=0;x<740;x++)line[x]=playback_panel_pixel(x,y,740,416,seek_scrubbing);
    }
    if(show_info){
        const char *synopsis=getenv("FLXTR_VIDEO_SYNOPSIS");
        menu_text(pixels,pitch,22,"NOW PLAYING",0xffd5eaff);
        /* A series takes the first line and moves the rest down. */
        const int below=*banner_series?22:0;
        if(below)menu_text(pixels,pitch,57,banner_series,0xffffffff);
#ifdef PLAYBACK_TITLE_DRAW
        if(!PLAYBACK_TITLE_DRAW(pixels,pitch,24,57+below,690,banner_title))
#endif
        menu_text(pixels,pitch,57+below,*banner_title?banner_title:"UNKNOWN TITLE",below?0xffd5eaff:0xffffffff);
        char detail[64];
        playback_banner_detail(detail,time(NULL),media_duration,playback_position(),paused);
        menu_text(pixels,pitch,82+below,detail,0xffd5eaff);
        menu_text(pixels,pitch,117+below,"SYNOPSIS",0xffd5eaff);
        if(!synopsis||!*synopsis)menu_text(pixels,pitch,157+below,"DESCRIPTION NOT CACHED",0xffffffff);
        else{
            int row=0;
            const char *p=synopsis;
            while(*p&&row<8){
                char line[52];int n=0;
                while(p[n]&&p[n]!='\n'&&n<49)n++;
                if(n==49&&p[n]&&p[n]!=' '){int cut=n;while(cut>0&&p[cut]!=' ')cut--;if(cut>0)n=cut;}
                memcpy(line,p,(size_t)n);line[n]=0;
                menu_text(pixels,pitch,157+below+row*26,line,0xffffffff);
                p+=n;while(*p==' '||*p=='\n')p++;
                row++;
            }
        }
        menu_text(pixels,pitch,383,"A / B / START   PLAYBACK CONTROLS",0xffd5eaff);
        menu_show(width);
        return;
    }
    char rows[MENU_ROW_COUNT][80];
    snprintf(rows[0],80,"%s",paused?"RESUME":"PAUSE");
    snprintf(rows[1],80,"%s",seek_scrubbing?"PLAYBACK BAR: LEFT/RIGHT / A PLAY / B CANCEL":"PLAYBACK BAR: LEFT/RIGHT TO SEEK");
    char language[60];
    PLAYBACK_SUBTITLE_NAME(menu_subtitle_choice>=0?menu_subtitle_choice:PLAYBACK_SUBTITLE_CURRENT(),language,sizeof(language));
    snprintf(rows[2],80,"SUBTITLE LANGUAGE: %s",language);
    snprintf(rows[3],80,"SUBTITLE SIZE: %s",subtitle_size==2?"NORMAL":"LARGE");
    snprintf(rows[4],80,"SUBTITLE DELAY: %+d SEC",subtitle_delay);
    snprintf(rows[5],80,"VIDEO SIZE: %s",view_names[viewing]);
    snprintf(rows[6],80,PLAYBACK_ADAPTIVE?"RESOLUTION: AUTO (%dP)":"RESOLUTION: %dP",menu_height);
    snprintf(rows[7],80,"%s",menu_servers?"TRY NEXT SERVER":"NEXT SERVER: NOT AVAILABLE");
    snprintf(rows[8],80,"%s",menu_episodes?"PREVIOUS EPISODE":"PREVIOUS EPISODE: NOT AVAILABLE");
    snprintf(rows[9],80,"%s",menu_episodes?"NEXT EPISODE":"NEXT EPISODE: NOT AVAILABLE");
    snprintf(rows[10],80,"%s",menu_episodes?"OPEN SEASON / EPISODES":"OPEN SEASON: NOT AVAILABLE");
    snprintf(rows[11],80,"NOW PLAYING / SYNOPSIS");
    snprintf(rows[12],80,"SAVE BOOKMARK");
    snprintf(rows[13],80,"FREEZE TO BACKGROUND");
    snprintf(rows[14],80,"STOP PLAYBACK");
    snprintf(rows[15],80,"%s",access("gamez-last-request",R_OK)?"MOONLIGHT: LAUNCH A GAME FIRST":"SWITCH TO MOONLIGHT / SAVE VIDEO");
    for(size_t index=0;index<MENU_ROW_COUNT;index++){
        int i=menu_order[index];
        int y=63+(int)index*19;
        if(i==menu_row)for(int dy=-2;dy<16;dy++){
            uint32_t *line=(uint32_t*)((char*)pixels+(y+dy)*pitch);
            for(int x=10;x<730;x++)line[x]=0xff304d94;
        }
        char line[80];
        snprintf(line,sizeof(line),"%c %.70s",i==menu_row?'>':' ',rows[i]);
        menu_text(pixels,pitch,y,line,0xffffffff);
    }
    /* Native overlay progress timeline. Clamp to the known duration;
     * unknown-length live streams show elapsed time without a false percentage. */
    double position=seek_scrubbing?seek_target:playback_position();
    if(position<0)position=0;
    double fraction=media_duration>0?position/media_duration:0;
    if(fraction<0)fraction=0;
    if(fraction>1)fraction=1;
    const int bar_left=18,bar_top=39,bar_width=704,bar_height=9;
    int filled=(int)(fraction*bar_width);
    for(int y=bar_top;y<bar_top+bar_height;y++){
        uint32_t *line=(uint32_t*)((char*)pixels+y*pitch);
        for(int x=bar_left;x<bar_left+bar_width;x++)
            line[x]=x<bar_left+filled?0xffd5eaff:menu_row==1?0xff5578b6:0xff314674;
    }
    char timeline[80];
    int elapsed=(int)position;
    if(media_duration>0){
        int length=(int)media_duration;
        snprintf(timeline,sizeof(timeline),"%02d:%02d:%02d / %02d:%02d:%02d",
            elapsed/3600,elapsed/60%60,elapsed%60,
            length/3600,length/60%60,length%60);
    }else snprintf(timeline,sizeof(timeline),"%02d:%02d:%02d / LIVE OR UNKNOWN",
        elapsed/3600,elapsed/60%60,elapsed%60);
    char heading[96];
    snprintf(heading,sizeof(heading),"PLAYBACK   %s",timeline);
    menu_text(pixels,pitch,16,heading,0xffd5eaff);
    menu_text(pixels,pitch,386,"DPAD / A CHANGE / X NEXT EP / B CLOSE",0xffd5eaff);
    menu_show(width);
}
static void menu_restart(int action,double position){
    MENU_KEEP_SUBTITLES();
    if(position<0)position=0;
    if(media_duration>1&&position>=media_duration)position=media_duration-1;
    FILE *f=fopen("playback-request.next","w");
    if(!f){show_view("CONTROL REQUEST FAILED");return;}
    fprintf(f,"%d %.3f %d %d %d %d\n",action,position,viewing,menu_subtitles,subtitle_size,subtitle_delay);
    if(fclose(f)||rename("playback-request.next","playback-request")){show_view("CONTROL REQUEST FAILED");return;}
    requested_action=40;stopped=1;
}
/* Per-title timestamp, kept separate from playback cache and ROM saves. */
static int bookmark_save(double position){
    const char *key=getenv("FLXTR_BOOKMARK_KEY");
    if(!key||strlen(key)!=8||strspn(key,"0123456789abcdef")!=8||
       !(position>=0&&position<=86400))return 0;
    mkdir("bookmarks",0700);
    char path[64],temp[72];
    snprintf(path,sizeof(path),"bookmarks/%s.txt",key);
    snprintf(temp,sizeof(temp),"%s.next",path);
    FILE *f=fopen(temp,"w");if(!f)return 0;
    fprintf(f,"%.3f\n",position);
    if(fclose(f)||rename(temp,path)){unlink(temp);return 0;}
    show_view("BOOKMARK SAVED");
    return 1;
}
static void seek_cancel(void){
    if(!seek_scrubbing)return;
    seek_scrubbing=0;
    if(!seek_was_paused){
        if(clock_start)clock_start+=av_gettime_relative()-pause_started;
        paused=0;
        PLAYBACK_AUDIO_PAUSE(0);
    }
}
/* The menu is closing: the subtitle chosen in it now takes effect. */
static void menu_apply_subtitles(void){
    const int choice=menu_subtitle_choice;
    menu_subtitle_choice=-1;
    if(choice>=0&&choice!=PLAYBACK_SUBTITLE_CURRENT())PLAYBACK_SUBTITLE_APPLY(choice);
}
static void menu_flip(void){
    menu_info=!menu_info;
    menu_flip_started=SDL_GetTicks();
    menu_flipping=1;
    menu_draw();
}
static void menu_command(char c){
    if(menu_flipping&&SDL_GetTicks()-menu_flip_started<PLAYBACK_FLIP_MS)return;
    if(menu_info){if(c=='b'||c=='m'||c=='a')menu_flip();return;}
    if(c=='n'){if(menu_episodes)menu_restart(6,0);return;}
    if(c=='P'){
        if(!paused){paused=1;pause_started=av_gettime_relative();}
        else{if(clock_start)clock_start+=av_gettime_relative()-pause_started;paused=0;}
        PLAYBACK_AUDIO_PAUSE(paused);
        return;
    }
    if(c=='F'||c=='R'){
        double target=playback_position()+(c=='F'?10:-10);
        if(target<0)target=0;
        if(media_duration>1&&target>=media_duration)target=media_duration-1;
        PLAYBACK_SEEK(target);return;
    }
    if(c=='S'){menu_restart(7,playback_position());return;}
    if(seek_scrubbing&&(c=='b'||c=='m')){seek_cancel();menu_draw();return;}
    if(c=='m'||(c=='b'&&menu_open)){
        menu_open=!menu_open;
        if(!menu_open){menu_hide();subtitle_visible=-2;menu_apply_subtitles();}else menu_draw();
        return;
    }
    if(c=='b'){menu_restart(7,playback_position());return;}
    if(c=='v'){viewing=(viewing+1)%VIEW_COUNT;apply_view(!menu_open);}
    if((c=='l'||c=='r')&&!menu_open){
        /* Left/right from playback invokes the same persistent seek preview.
         * A confirms the target; B cancels without restarting playback.
         * Inside the menu, left/right changes the selected setting. */
        menu_open=1;
        menu_row=1;
    }
    if(!menu_open)return;
    if((c=='u'||c=='d')&&!seek_scrubbing){
        size_t index=0;
        while(index+1<MENU_ROW_COUNT&&menu_order[index]!=menu_row)index++;
        menu_row=menu_order[(index+(c=='u'?MENU_ROW_COUNT-1:1))%MENU_ROW_COUNT];
    }
    if(c=='a'||c=='l'||c=='r'){
        int direction=c=='l'?-1:1;
        switch(menu_row){
        case 0:
            if(!paused){paused=1;pause_started=av_gettime_relative();}
            else {if(clock_start)clock_start+=av_gettime_relative()-pause_started;paused=0;}
            PLAYBACK_AUDIO_PAUSE(paused);
            break;
        case 1:
            if(!seek_scrubbing){
                seek_target=playback_position();
                seek_was_paused=paused;
                seek_scrubbing=1;
                if(!paused){
                    paused=1;pause_started=av_gettime_relative();
                    PLAYBACK_AUDIO_PAUSE(1);
                }
            }
            if(c=='a'){double target=seek_target;seek_cancel();PLAYBACK_SEEK(target);}
            else{
                seek_target+=direction*10;
                if(seek_target<0)seek_target=0;
                if(media_duration>1&&seek_target>=media_duration)seek_target=media_duration-1;
            }
            break;
        case 2:{
            const int count=PLAYBACK_SUBTITLE_COUNT();
            const int from=menu_subtitle_choice>=0?menu_subtitle_choice:PLAYBACK_SUBTITLE_CURRENT();
            menu_subtitle_choice=(from+direction+count)%count;break;
        }
        case 3:subtitle_size=subtitle_size==2?3:2;subtitle_visible=-2;break;
        case 4:subtitle_delay+=direction;if(subtitle_delay>5)subtitle_delay=5;if(subtitle_delay< -5)subtitle_delay=-5;subtitle_visible=-2;break;
        case 5:viewing=(viewing+direction+VIEW_COUNT)%VIEW_COUNT;apply_view(0);break;
        case 6:menu_restart(direction>0?2:3,playback_position());break;
        case 7:if(menu_servers)menu_restart(4,playback_position());break;
        case 8:if(menu_episodes)menu_restart(5,0);break;
        case 9:if(menu_episodes)menu_restart(6,0);break;
        case 10:if(menu_episodes)menu_restart(8,playback_position());break;
        case 11:menu_flip();return;
        case 12:bookmark_save(playback_position());break;
        case 13:if(bookmark_save(playback_position()))menu_restart(9,playback_position());break;
        case 14:menu_restart(7,playback_position());break;
        case 15:if(!access("gamez-last-request",R_OK)&&bookmark_save(playback_position()))menu_restart(11,playback_position());break;
        }
    }
    if(menu_open&&!stopped)menu_draw();
}
static void menu_poll(void){
    do {
        char commands[32];ssize_t n;
        while(control_fd>=0&&(n=read(control_fd,commands,sizeof(commands)))>0)
            for(ssize_t i=0;i<n&&!stopped;i++)menu_command(commands[i]);
        if(menu_open&&menu_flipping&&!stopped)menu_draw();
        if(paused&&!stopped)SDL_Delay(20);
    }while(paused&&!stopped);
}
