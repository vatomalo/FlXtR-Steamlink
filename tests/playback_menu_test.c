#define _POSIX_C_SOURCE 200809L
#include <SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <assert.h>
#include "../src/font.h"
#include "../src/video_layout.h"
#include "../src/guest_karaoke_qr.h"
#define AV_TIME_BASE 1000000
#define AV_NOPTS_VALUE INT64_MIN
typedef int CSLVideoOverlay;
static int64_t now=20000000,origin=0,clock_start=10000000;
static int64_t av_gettime_relative(void){return now;}
static int stopped,viewing,subtitle_size=2,subtitle_delay,subtitle_visible;
static int context;
static int *view_context;
static CSLVideoOverlay test_overlay;
static uint32_t frame[416][740];
static float panel_width;
static CSLVideoOverlay *view_overlay,*subtitle_overlay;
static Uint32 overlay_until;
static CSLVideoOverlay *SLVideo_CreateOverlay(int *c,int w,int h){assert(c&&w==740&&h==416);return &test_overlay;}
static void SLVideo_HideOverlay(CSLVideoOverlay *p){(void)p;}
static void SLVideo_ShowOverlay(CSLVideoOverlay *p){(void)p;}
static void SLVideo_GetOverlayPixels(CSLVideoOverlay *p,uint32_t **pixels,int *pitch){assert(p==&test_overlay);*pixels=&frame[0][0];*pitch=sizeof(frame[0]);}
static void SLVideo_SetOverlayDisplayArea(CSLVideoOverlay *p,float a,float b,float c,float d){assert(p==&test_overlay);assert(a>0&&b>0&&d<1);panel_width=c;}
static void show_view(const char *s){(void)s;}
static void apply_view(int notify){(void)notify;}
#include "../src/playback_menu.h"
static double request(int expected){
    FILE *f=fopen("playback-request","r");assert(f);int action,v,s,z,d;double pos;
    assert(fscanf(f,"%d %lf %d %d %d %d",&action,&pos,&v,&s,&z,&d)==6);fclose(f);
    assert(action==expected&&requested_action==40&&stopped);unlink("playback-request");stopped=requested_action=0;return pos;
}
static void check_guest_qr(void){
    enum { WIDTH=256,HEIGHT=144,STRIDE=260,QR_X=190,QR_Y=8,QR_SIDE=60 };
    static uint32_t idle[HEIGHT][STRIDE],shown[HEIGHT][STRIDE];
    uint8_t code[GUEST_QR_BUFFER];
    assert(!setenv("FLXTR_GUEST_KARAOKE_URL","http://192.168.1.8:1234/00112233445566778899AABBCCDDEEFF/",1));
    int modules=guest_qr_encode(code);assert(modules>0);
    unsetenv("FLXTR_GUEST_KARAOKE_URL");
    const uint32_t blue=0xff223f82,green=0xff00ff00;
    GuestOverlayPanel panel={&blue,1,1,10,8,175,126};
    GuestOverlayPanel notice={&green,1,1,10,110,95,15};
    guest_overlay_compose(&idle[0][0],STRIDE,WIDTH,HEIGHT,NULL,NULL,
                          code,modules,QR_X,QR_Y,QR_SIDE,QR_SIDE);
    int cells=modules+2*GUEST_QR_BORDER;
    int finder=(GUEST_QR_BORDER*QR_SIDE+cells-1)/cells;
    assert(idle[QR_Y][QR_X]==0xffffffff&&idle[QR_Y+finder][QR_X+finder]==0xff000000);
    for(int width=175;width>0;width-=17){
        panel.draw_width=width;
        guest_overlay_compose(&shown[0][0],STRIDE,WIDTH,HEIGHT,&panel,&notice,
                              code,modules,QR_X,QR_Y,QR_SIDE,QR_SIDE);
        assert(shown[8][10]==blue&&shown[110][10]==green);
        for(int y=QR_Y;y<QR_Y+QR_SIDE;y++)
            assert(!memcmp(shown[y]+QR_X,idle[y]+QR_X,QR_SIDE*sizeof(uint32_t)));
    }
}
int main(void){
    check_guest_qr();
    char temp[]="/tmp/flxtr-menu-XXXXXX";assert(mkdtemp(temp));assert(!chdir(temp));
    VideoRect rect;assert(!video_rect(VIEW_FIT,640,360,1,1,1920,1080,&rect));assert(view_names[0]);
    media_duration=100;assert(playback_position()==10);
    menu_command('l');assert(seek_scrubbing&&seek_target==0&&!stopped);menu_command('a');assert(request(1)==0);
    menu_command('r');assert(seek_scrubbing&&seek_target==20&&!stopped);menu_command('a');assert(request(1)==20);
    media_duration=15;menu_command('r');menu_command('a');assert(request(1)==14);media_duration=100;
    menu_open=0;menu_command('m');assert(menu_open);menu_row=0;menu_command('a');assert(paused);
    now+=5000000;assert(playback_position()==10);menu_command('a');assert(!paused&&playback_position()==10);
    menu_row=6;menu_command('r');assert(request(2)==10);menu_command('l');assert(request(3)==10);
    menu_row=7;menu_command('a');assert(!stopped);menu_servers=1;menu_command('a');assert(request(4)==10);
    menu_row=8;menu_command('a');assert(!stopped);menu_episodes=1;menu_command('a');assert(request(5)==0);
    menu_row=9;menu_command('a');assert(request(6)==0);
    menu_command('d');assert(menu_row==8);
    menu_command('d');assert(menu_row==10);
    menu_command('a');assert(request(8)==10);
    /* Subtitles: changing them in the menu does nothing to the video; the
     * choice is applied once, when the menu closes. */
    menu_row=2;menu_command('l');assert(!stopped&&menu_subtitles==0&&menu_subtitle_choice==4);
    menu_command('l');assert(!stopped&&menu_subtitle_choice==3);
    menu_command('m');assert(!menu_open&&menu_subtitles==3&&menu_subtitle_choice<0&&request(1)==10);
    menu_command('m');menu_row=2;menu_command('r');menu_command('l');
    menu_command('b');assert(!menu_open&&!stopped&&menu_subtitle_choice<0);      /* back to what it was */
    menu_command('m');menu_row=2;menu_command('r');menu_row=6;menu_command('r');
    assert(request(2)==10&&menu_subtitles==4&&menu_subtitle_choice<0);           /* a restart carries it */
    menu_subtitles=0;
    menu_row=4;for(int i=0;i<20;i++)menu_command('l');assert(subtitle_delay==-5);
    menu_command('b');assert(!menu_open&&!stopped);menu_command('b');assert(request(7)==10);
    /* Switch to Moonlight requires a last-game marker and must save the timestamp. */
    menu_open=1;menu_row=15;menu_command('a');assert(!stopped);
    FILE *game=fopen("gamez-last-request","w");assert(game);fputs("abc123\n",game);fclose(game);
    assert(!setenv("FLXTR_BOOKMARK_KEY","1234abcd",1));
    menu_command('a');assert(request(11)==10);
    FILE *saved=fopen("bookmarks/1234abcd.txt","r");assert(saved);
    double bookmarked=0;assert(fscanf(saved,"%lf",&bookmarked)==1&&bookmarked==10);fclose(saved);
    unlink("bookmarks/1234abcd.txt");rmdir("bookmarks");unlink("gamez-last-request");
    int fd[2];assert(!pipe(fd));control_fd=fd[0];assert(!fcntl(control_fd,F_SETFL,O_NONBLOCK));
    /* The previous test left the menu open after a Gamez request. Reset the
     * fixture: m opens a CLOSED menu, and d selects the next row. */
    menu_open=0;menu_row=1;
    assert(write(fd[1],"md",2)==2);menu_poll();assert(menu_open&&menu_row==9);close(fd[0]);close(fd[1]);
    /* Both faces use the same panel and meet at the edge of the flip. */
    view_context=&context;
    menu_row=11;
    menu_command('a');assert(menu_info&&menu_flipping&&panel_width>0.65f);
    menu_flip_started=SDL_GetTicks()-PLAYBACK_FLIP_MS/2;
    menu_draw();assert(panel_width<0.12f);
    menu_flip_started=SDL_GetTicks()-PLAYBACK_FLIP_MS;
    menu_draw();assert(menu_info&&!menu_flipping&&panel_width>0.65f);
    menu_command('b');assert(!menu_info&&menu_open&&menu_flipping);
    menu_flip_started=SDL_GetTicks()-PLAYBACK_FLIP_MS;
    menu_draw();assert(!menu_flipping&&menu_row==11);
    menu_command('b');assert(!menu_open&&!stopped);
    assert(!chdir("/tmp"));rmdir(temp);
    puts("PASS: playback commands, seek bounds, pause clock, disabled actions, subtitle limits, control pipe and persistent karaoke QR");return 0;
}
