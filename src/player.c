/* Direct H.264 player. Video stays compressed until Valve SLVideo decodes it.
 * Hardware playback with bounded RAM prefill, cached forward seeking and controller overlay.
 */
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <SDL.h>
#include "global_audio_output.h"
#include "karaoke_audio.h"
#include <SLVideo.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavcodec/bsf.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libavutil/time.h>
#include <libswresample/swresample.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <ctype.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>
#include <pthread.h>
#include "hardware_layout.h"
#include "font.h"
#include "steamlink_av_sync.h"
#include "steamlink_video_stats.h"
#include "provider_http.h"
#ifndef FLXTR_VERSION
#define FLXTR_VERSION "development"
#endif

static volatile sig_atomic_t stopped;
static volatile sig_atomic_t change_view;
static int viewing=VIEW_FIT,screen_w,screen_h,source_w,source_h,sar_n=1,sar_d=1;
static CSLVideoContext *view_context;
static CSLVideoOverlay *view_overlay;
static Uint32 overlay_until;
static int64_t deadline;
static const char *ca_file;
static int megaplay;
static uint64_t audio_samples;
static int64_t origin=AV_NOPTS_VALUE,clock_start,media_offset;
static uint8_t *audio_pcm;static unsigned audio_pcm_capacity;
static int timing_actual,timing_target,timing_available,subtitle_fine_delay_ms;
static void timing_poll(void);
static double timing_position(void){return av_sync.initialized?fmax(0,sync_position()/1000000.0):0;}
#define PLAYBACK_POSITION() timing_position()
#define PLAYBACK_AUDIO_PAUSE(value) sync_pause(value)
#define SUBTITLE_PRESENTATION_TIME_US(external) (sync_position()+((external)?0:media_offset))
#define SUBTITLE_TIME_US(external) (SUBTITLE_PRESENTATION_TIME_US(external)-(int64_t)subtitle_fine_delay_ms*1000)
/* RAM prefill and rebuffering must not advance subtitle presentation. */
static int subtitle_buffering,disk_read_wait_count;
static void playback_controls(void);
static void playback_buffer_wait(int64_t waited);
static int playback_seek(double position);
static int64_t ram_seek=-1,adaptive_resume_at;
static int adaptive_on,adaptive_started,adaptive_slow,adaptive_audio;
static int64_t adaptive_decoding_since;
#define PLAYBACK_ADAPTIVE adaptive_on
#define PLAYBACK_SEEK(position) playback_seek(position)
#define DISK_POLL() playback_controls()
#define DISK_WAITED(waited) playback_buffer_wait(waited)
#include "subtitles.h"
static void stop(int sig) { (void)sig;stopped=1; }
static void next_view(int sig) { (void)sig;change_view=1; }
static uint32_t *guest_view_pixels(void);
static void guest_overlay_present(void);
static uint32_t *guest_menu_pixels(void);
static int guest_menu_show(float width);
static void guest_menu_clear(void);
static void show_view(const char *label) {
    uint32_t *pixels=guest_view_pixels();
    int guest=pixels!=NULL,pitch=480*(int)sizeof(*pixels);
    if(!guest){
        if(!view_overlay)view_overlay=SLVideo_CreateOverlay(view_context,480,64);
        if(!view_overlay)return;
        SLVideo_HideOverlay(view_overlay);
        SLVideo_GetOverlayPixels(view_overlay,&pixels,&pitch);
        if(!pixels||pitch<480*(int)sizeof(*pixels))return;
    }
    for(int y=0;y<64;y++){
        uint32_t *row=(uint32_t*)((char*)pixels+y*pitch);
        for(int x=0;x<480;x++)row[x]=0xe8000000;
    }
    for(int n=0;label[n]&&n<38;n++){
        size_t i;
        for(i=0;i<sizeof(glyphs)/sizeof(glyphs[0]);i++)if(glyphs[i].c==label[n])break;
        if(i==sizeof(glyphs)/sizeof(glyphs[0]))continue;
        for(int y=0;y<7;y++)for(int x=0;x<5;x++)if(glyphs[i].row[y]&(16>>x))
            for(int dy=0;dy<2;dy++)for(int dx=0;dx<2;dx++)
                ((uint32_t*)((char*)pixels+(24+y*2+dy)*pitch))[12+n*12+x*2+dx]=0xff74ff84;
    }
    overlay_until=SDL_GetTicks()+2500;
    if(guest)guest_overlay_present();
    else{
        SLVideo_SetOverlayDisplayArea(view_overlay,0.05f,0.83f,0.5f,0.12f);
        SLVideo_ShowOverlay(view_overlay);
    }
}
static int apply_view(int notify) {
    if(view_context)SLVideo_GetDisplayResolution(view_context,&screen_w,&screen_h);
    VideoRect rect;
    int rc=video_rect(viewing,source_w,source_h,sar_n,sar_d,screen_w,screen_h,&rect);
    if(!rc)rc=getenv("FLXTR_YOUTUBE_PLAYBACK")?hardware_youtube_viewport(&rect,screen_w,screen_h,source_w,source_h):
        hardware_viewport(&rect,screen_w,screen_h,source_w,source_h);
    if(rc){if(notify){fprintf(stderr,"Viewing mode unavailable: %s\n",view_names[viewing]);show_view("VIEW MODE UNAVAILABLE");}}
    else if(notify){
        fprintf(stderr,"Viewport %s: %d,%d %dx%d (readback verified)\n",view_names[viewing],rect.x,rect.y,rect.w,rect.h);
        show_view(view_names[viewing]);
    }
    return rc;
}
#include "subtitle_tracks.h"
#define PLAYBACK_SUBTITLE_COUNT() subtitle_choice_count()
#define PLAYBACK_SUBTITLE_CURRENT() subtitle_wanted
#define PLAYBACK_SUBTITLE_NAME(choice,out,size) subtitle_choice_name(choice,out,size)
#define PLAYBACK_SUBTITLE_APPLY(choice) do{subtitle_choose(choice);menu_subtitles=subtitle_choice_language(subtitle_wanted);}while(0)
#define MENU_KEEP_SUBTITLES() do{if(menu_subtitle_choice>=0){subtitle_choose(menu_subtitle_choice);menu_subtitle_choice=-1;menu_subtitles=subtitle_choice_language(subtitle_wanted);}}while(0)
#define PLAYBACK_MENU_PIXELS() guest_menu_pixels()
#define PLAYBACK_MENU_COMPOSITE(width) guest_menu_show(width)
#define PLAYBACK_MENU_CLEAR() guest_menu_clear()
#include "karaoke_guide.h"
#include "karaoke_lyrics.h"
static KaraokeLyrics karaoke_lyrics;
#define PLAYBACK_TITLE_DRAW(pixels,pitch,x,y,width,title) karaoke_lyrics_title(&karaoke_lyrics,pixels,pitch,x,y,width,title)
#include "playback_menu.h"
#include "playback_started.h"
#include "tv_runtime.h"
#include "guest_karaoke_qr.h"
static Uint32 banner_until,banner_next;
static int banner_lines;
static void playback_banner_poll(Uint32 now){
    const char *title=banner_title;
    if(!banner_until||(Sint32)(now-banner_until)>=0||menu_open||overlay_until){
        if(banner_visible){SLVideo_HideOverlay(banner_overlay);banner_visible=0;}
        return;
    }
    if(banner_visible&&(Sint32)(now-banner_next)<0)return;
    /* With a series the banner grows a line: series, episode, end time. */
    const int lines=*banner_series?3:2,height=lines==3?86:62;
    if(banner_overlay&&banner_lines!=lines){SLVideo_HideOverlay(banner_overlay);SLVideo_FreeOverlay(banner_overlay);banner_overlay=NULL;banner_visible=0;}
    if(!banner_overlay){banner_overlay=SLVideo_CreateOverlay(view_context,496,height);banner_lines=lines;}
    if(!banner_overlay)return;
    uint32_t *pixels=NULL;int pitch=0;
    SLVideo_GetOverlayPixels(banner_overlay,&pixels,&pitch);
    if(!pixels||pitch<496*4)return;
    char detail[64];playback_banner_detail(detail,time(NULL),media_duration,timing_position(),paused);
    for(int y=0;y<height;y++){
        uint32_t *row=(uint32_t*)((char*)pixels+y*pitch);
        for(int x=0;x<496;x++)row[x]=playback_panel_pixel(x,y,496,height,0);
    }
    char display[40];
    int y=10;
    if(lines==3){
        playback_banner_fit(display,banner_series);
        panel_text(pixels,pitch,y,display,39,0xffffffff);y+=24;
    }
    playback_banner_fit(display,title);
    if(!PLAYBACK_TITLE_DRAW(pixels,pitch,16,y,464,title))panel_text(pixels,pitch,y,display,39,lines==3?0xffd5eaff:0xffffffff);
    panel_text(pixels,pitch,y+27,detail,39,0xffd5eaff);
    const float area=0.1f*height/62.0f;
    SLVideo_SetOverlayDisplayArea(banner_overlay,0.03f,(subtitle_visible>=0?0.74f:0.95f)-area,0.46f,area);
    SLVideo_ShowOverlay(banner_overlay);banner_visible=1;banner_next=now+1000;
}
/* Keep the QR on the same hardware overlay as the menu and notices. The
 * menu can animate in software without moving or shrinking the QR. */
enum { GUEST_OVERLAY_WIDTH=960,GUEST_OVERLAY_HEIGHT=540,GUEST_QR_HEIGHT=108 };
static CSLVideoOverlay *guest_overlay[2];
static unsigned guest_overlay_front;
static int guest_code_checked,guest_code_size;
static uint8_t guest_code[GUEST_QR_BUFFER];
static uint32_t guest_menu_frame[MENU_OVERLAY_HEIGHT][MENU_OVERLAY_WIDTH];
static uint32_t guest_view_frame[64][480];
static float guest_menu_width;
static Uint32 guest_next_refresh,guest_overlay_retry;
static KaraokeGuide karaoke_guide;
static uint64_t guest_overlay_hash;
static int guest_overlay_presented;
/* A YouTube karaoke video's guide is made on SkyLoft while it plays; the
 * shell names the file and the player picks it up once it lands. */
static char karaoke_pending[160],karaoke_failure[sizeof(karaoke_pending)+8];
static int karaoke_pending_features,karaoke_failed,karaoke_mandarin;
static Uint32 karaoke_next_check,karaoke_give_up,karaoke_failed_until;
static struct stat karaoke_file;
static int karaoke_waiting_for_pinyin(void){
    return karaoke_guide.count&&karaoke_mandarin&&!karaoke_guide.pinyin;
}
static const char *karaoke_status(Uint32 now){
    if(karaoke_failed&&((Sint32)(karaoke_failed_until-now)>0))
        return karaoke_waiting_for_pinyin()?"PINYIN UNAVAILABLE":"GUIDE UNAVAILABLE";
    if(!karaoke_failed&&karaoke_pending[0])
        return karaoke_waiting_for_pinyin()?"PREPARING PINYIN":"PREPARING GUIDE";
    return NULL;
}
static int karaoke_refresh_guide(void){
    struct stat info;
    if(stat(karaoke_pending,&info))return 0;
    if(!karaoke_guide.count){
        if(!karaoke_guide_load(&karaoke_guide,karaoke_pending,karaoke_pending_features))return 0;
        karaoke_file=info;
        return 1;
    }
    /* Downloads replace the guide atomically. Keep singing with the current
     * guide while waiting for the replacement to include pinyin. */
    if(info.st_dev==karaoke_file.st_dev&&info.st_ino==karaoke_file.st_ino&&
       info.st_size==karaoke_file.st_size&&info.st_mtime==karaoke_file.st_mtime)return 0;
    KaraokeGuide *updated=malloc(sizeof(*updated));
    if(!updated)return 0;
    karaoke_file=info;
    int ready=karaoke_guide_load(updated,karaoke_pending,karaoke_pending_features)&&updated->pinyin;
    if(ready)karaoke_guide=*updated;
    free(updated);
    return ready;
}
static void karaoke_guide_poll(Uint32 now){
    if(!karaoke_pending[0]||(Sint32)(now-karaoke_next_check)<0)return;
    karaoke_next_check=now+2000;
    if(karaoke_refresh_guide()){
        fprintf(stderr,"Karaoke guide loaded: %d cues%s\n",karaoke_guide.count,karaoke_guide.pinyin?" with pinyin":"");
        karaoke_failed=0;guest_next_refresh=0;
        if(karaoke_guide_has(&karaoke_guide,KARAOKE_LYRICS)&&subtitle_overlay){
            SLVideo_HideOverlay(subtitle_overlay);
            subtitle_visible=-1;
        }
        if(!karaoke_waiting_for_pinyin()){karaoke_pending[0]=0;return;}
    }
    int expired=(Sint32)(now-karaoke_give_up)>=0;
    int failed=expired||!access(karaoke_failure,R_OK);
    if(failed!=karaoke_failed){
        karaoke_failed=failed;guest_next_refresh=0;
        if(failed)karaoke_failed_until=now+8000;
    }
    if(expired)karaoke_pending[0]=0;
}

static void karaoke_block(uint32_t *pixels,int pitch,int x,int y,int width,int height,uint32_t color){
    for(int row=0;row<height;row++){
        uint32_t *line=(uint32_t*)((char*)pixels+(y+row)*pitch)+x;
        for(int col=0;col<width;col++)line[col]=color;
    }
}
static void karaoke_draw_lyrics(uint32_t *pixels,int pitch,const KaraokeCue *lyrics,const KaraokeCue *pinyin){
    /* Karaoke videos have their own words in the lower half: keep the panel in
     * the upper half, below the guest QR code and the status label. */
    enum { LYRIC_Y=136, LYRIC_HEIGHT=72, HANZI_HEIGHT=42, PINYIN_HEIGHT=30 };
    int stride=pitch/(int)sizeof(*pixels);
    uint32_t *top=pixels+LYRIC_Y*stride;
    if(pinyin||(lyrics&&karaoke_lyrics_unicode(lyrics->text))){
        const int width=GUEST_OVERLAY_WIDTH-32;
        SDL_Surface *upper=lyrics?karaoke_lyrics_line(&karaoke_lyrics,0,lyrics->text,width,HANZI_HEIGHT):NULL;
        SDL_Surface *lower=pinyin?karaoke_lyrics_line(&karaoke_lyrics,1,pinyin->text,width,PINYIN_HEIGHT):NULL;
        if(upper&&lower){
            karaoke_block(pixels,pitch,0,LYRIC_Y,GUEST_OVERLAY_WIDTH,HANZI_HEIGHT+PINYIN_HEIGHT,KARAOKE_LYRIC_PANEL_COLOR);
            karaoke_lyrics_draw(upper,top,stride,GUEST_OVERLAY_WIDTH,HANZI_HEIGHT);
            karaoke_lyrics_draw(lower,top+HANZI_HEIGHT*stride,stride,GUEST_OVERLAY_WIDTH,PINYIN_HEIGHT);
            return;
        }
        if(upper||lower){
            karaoke_block(pixels,pitch,0,LYRIC_Y,GUEST_OVERLAY_WIDTH,LYRIC_HEIGHT,KARAOKE_LYRIC_PANEL_COLOR);
            karaoke_lyrics_draw(upper?upper:lower,top,stride,GUEST_OVERLAY_WIDTH,LYRIC_HEIGHT);
            return;
        }
    }
    if(lyrics&&!karaoke_lyrics_unicode(lyrics->text)){
        karaoke_block(pixels,pitch,0,LYRIC_Y,GUEST_OVERLAY_WIDTH,LYRIC_HEIGHT,KARAOKE_LYRIC_PANEL_COLOR);
        panel_text(pixels,pitch,LYRIC_Y+12,lyrics->text,76,0xffffffff);
    }
}
static void karaoke_draw(uint32_t *pixels,int pitch,int time_ms){
    const KaraokeCue *lyrics=NULL,*pinyin=NULL,*chord=NULL;
    const int features=karaoke_guide_has(&karaoke_guide,KARAOKE_ALL);
    for(int i=0;i<karaoke_guide.count;i++){
        const KaraokeCue *cue=&karaoke_guide.cues[i];
        if(cue->start>time_ms)break;
        if(cue->end<=time_ms)continue;
        if(cue->kind=='L'&&(features&KARAOKE_LYRICS))lyrics=cue;
        if(cue->kind=='R'&&(features&KARAOKE_LYRICS))pinyin=cue;
        if(cue->kind=='C'&&(features&KARAOKE_CHORDS))chord=cue;
    }
    if(features&KARAOKE_PITCH){
        const int lookahead=4000;
        int showing=0,reference=0;
        for(int i=0;i<karaoke_guide.count;i++){
            const KaraokeCue *cue=&karaoke_guide.cues[i];
            if(cue->start>=time_ms+lookahead)break;
            if(cue->kind!='N'||cue->end<=time_ms)continue;
            if(!showing){
                reference=cue->pitch;
                karaoke_block(pixels,pitch,80,300,800,68,0xc0142852);
                showing=1;
            }
            int x=80+(cue->start>time_ms?cue->start-time_ms:0)/5;
            int right=80+(cue->end<time_ms+lookahead?cue->end-time_ms:lookahead)/5;
            int note=cue->pitch-reference;
            if(note<-8)note=-8;
            if(note>8)note=8;
            if(right>x)karaoke_block(pixels,pitch,x,329-note*3,right-x,6,
                                      cue->start<=time_ms?0xfff9d277:0xff8ab8ff);
        }
    }
    if(lyrics&&pinyin&&(lyrics->start!=pinyin->start||lyrics->end!=pinyin->end))pinyin=NULL;
    if(lyrics||pinyin)karaoke_draw_lyrics(pixels,pitch,lyrics,pinyin);
    if(chord){
        char label[32];snprintf(label,sizeof(label),"CHORD %.24s",chord->text);
        karaoke_block(pixels,pitch,0,375,200,25,0xe0142852);
        panel_text(pixels,pitch,380,label,15,0xfff9d277);
    }
}

static int guest_overlay_ready(void){
    if(!guest_code_checked){
        guest_code_checked=1;
        guest_code_size=guest_qr_encode(guest_code);
    }
    Uint32 now=SDL_GetTicks();
    if(guest_code_size||karaoke_guide_has(&karaoke_guide,KARAOKE_ALL)||karaoke_status(now)){
        if(view_context&&!guest_overlay[0]&&(!guest_overlay_retry||(Sint32)(now-guest_overlay_retry)>=0)){
            guest_overlay[0]=SLVideo_CreateOverlay(view_context,GUEST_OVERLAY_WIDTH,GUEST_OVERLAY_HEIGHT);
            guest_overlay[1]=guest_overlay[0]?SLVideo_CreateOverlay(view_context,GUEST_OVERLAY_WIDTH,GUEST_OVERLAY_HEIGHT):NULL;
            if(guest_overlay[0]&&guest_overlay[1]){
                guest_overlay_front=0;
                guest_overlay_presented=0;
            }else{
                if(guest_overlay[0])SLVideo_FreeOverlay(guest_overlay[0]);
                if(guest_overlay[1])SLVideo_FreeOverlay(guest_overlay[1]);
                guest_overlay[0]=guest_overlay[1]=NULL;
                if(!guest_overlay_retry)fprintf(stderr,"Karaoke/guest overlay unavailable; retrying\n");
                guest_overlay_retry=now+2000;
            }
        }
    }else if(guest_overlay[0]&&!guest_menu_width&&!overlay_until){
        SLVideo_HideOverlay(guest_overlay[guest_overlay_front]);
        SLVideo_FreeOverlay(guest_overlay[0]);SLVideo_FreeOverlay(guest_overlay[1]);
        guest_overlay[0]=guest_overlay[1]=NULL;
        guest_overlay_presented=0;
    }
    return guest_overlay[0]!=NULL&&guest_overlay[1]!=NULL;
}
static void guest_overlay_present(void){
    if(!guest_overlay_ready())return;
    const unsigned back=guest_overlay_front^1u;
    uint32_t *pixels=NULL;
    int pitch=0;
    SLVideo_GetOverlayPixels(guest_overlay[back],&pixels,&pitch);
    if(!pixels||pitch<GUEST_OVERLAY_WIDTH*(int)sizeof(*pixels))return;
    int qr_width=GUEST_QR_HEIGHT;
    if(screen_w>0&&screen_h>0)
        qr_width=(int)((int64_t)GUEST_QR_HEIGHT*screen_h*GUEST_OVERLAY_WIDTH/(screen_w*(int64_t)GUEST_OVERLAY_HEIGHT));
    if(qr_width<1||qr_width>GUEST_OVERLAY_WIDTH/3)qr_width=GUEST_QR_HEIGHT;
    const int qr_x=GUEST_OVERLAY_WIDTH-19-qr_width,qr_y=16;
    int menu_area=guest_code_size?qr_x-16:GUEST_OVERLAY_WIDTH;
    int menu_width=(int)(guest_menu_width*GUEST_OVERLAY_WIDTH);
    if(menu_width>menu_area)menu_width=menu_area;
    GuestOverlayPanel panel={
        &guest_menu_frame[0][0],MENU_OVERLAY_WIDTH,MENU_OVERLAY_HEIGHT,
        (menu_area-menu_width)/2,32,menu_width,475,
    };
    GuestOverlayPanel notice={&guest_view_frame[0][0],480,64,48,448,480,64};
    guest_overlay_compose(pixels,pitch/(int)sizeof(*pixels),GUEST_OVERLAY_WIDTH,GUEST_OVERLAY_HEIGHT,
                          menu_width?&panel:NULL,NULL,
                          guest_code,guest_code_size,qr_x,qr_y,qr_width,GUEST_QR_HEIGHT);
    if(!menu_width){
        if(karaoke_guide_has(&karaoke_guide,KARAOKE_ALL))karaoke_draw(pixels,pitch,(int)(playback_position()*1000));
        const char *status=karaoke_status(SDL_GetTicks());
        if(status){
            karaoke_block(pixels,pitch,0,16,242,33,KARAOKE_LYRIC_PANEL_COLOR);
            panel_text(pixels,pitch,25,status,19,0xffffffff);
        }
    }
    if(overlay_until)guest_overlay_blit(pixels,pitch/(int)sizeof(*pixels),&notice);
    /* The SDK warns that changing one visible overlay tears. Draw into the
     * hidden surface, then flip to it once the full frame is ready. */
    uint64_t hash=1469598103934665603ull;
    for(int y=0;y<GUEST_OVERLAY_HEIGHT;y++){
        const uint8_t *row=(const uint8_t*)pixels+(size_t)y*pitch;
        for(int x=0;x<GUEST_OVERLAY_WIDTH*(int)sizeof(*pixels);x++){
            hash^=row[x];hash*=1099511628211ull;
        }
    }
    if(!guest_overlay_presented||hash!=guest_overlay_hash){
        SLVideo_SetOverlayDisplayArea(guest_overlay[back],0,0,1,1);
        SLVideo_ShowOverlay(guest_overlay[back]);
        guest_overlay_front=back;
        guest_overlay_hash=hash;
        guest_overlay_presented=1;
    }
    int refresh=1000;
    if(!menu_width&&karaoke_guide_has(&karaoke_guide,KARAOKE_ALL))
        refresh=karaoke_guide_has(&karaoke_guide,KARAOKE_PITCH)?160:200;
    guest_next_refresh=SDL_GetTicks()+refresh;
}
static uint32_t *guest_view_pixels(void){
    return guest_overlay_ready()?&guest_view_frame[0][0]:NULL;
}
static uint32_t *guest_menu_pixels(void){
    return guest_overlay_ready()?&guest_menu_frame[0][0]:NULL;
}
static int guest_menu_show(float width){
    if(!guest_overlay[0])return 0;
    guest_menu_width=width;
    guest_overlay_present();
    return 1;
}
static void guest_menu_clear(void){
    if(!guest_overlay[0])return;
    guest_menu_width=0;
    guest_overlay_present();
}
static void view_notice_expire(void){
    if(view_overlay&&!menu_open)SLVideo_HideOverlay(view_overlay);
    overlay_until=0;subtitle_visible=-2;
    if(guest_overlay[0])guest_overlay_present();
}
static void playback_controls(void) {
    int64_t controls_began=av_gettime_relative();
    timing_poll();
    menu_poll();
    if(!stopped&&!menu_open)subtitle_switch_poll();
    if(av_gettime_relative()-controls_began>250000)adaptive_resume_at=av_gettime_relative();
    /* Atomic, rate-limited position checkpoint for TV resume. */
    static Uint32 last_checkpoint;
    Uint32 tick=SDL_GetTicks();
    if(!stopped&&origin!=AV_NOPTS_VALUE&&clock_start&&
       (Uint32)(tick-last_checkpoint)>=10000){
        last_checkpoint=tick;
        double position=playback_position();
        if(position>=0&&position<86400){
            FILE *f=fopen("playback-position.next","w");
            if(f){
                fprintf(f,"%.3f\n",position);
                if(!fclose(f))rename("playback-position.next","playback-position");
                else unlink("playback-position.next");
            }
        }
    }
    /* Refresh the playback timeline once per second while the menu is open. */
    static Uint32 menu_next_refresh;
    Uint32 menu_now=SDL_GetTicks();
    if(menu_open&&menu_overlay)SLVideo_ShowOverlay(menu_overlay);
    if(menu_open&&(Sint32)(menu_now-menu_next_refresh)>=0){
        menu_next_refresh=menu_now+1000;
        menu_draw();
    }
    if(!menu_open&&!overlay_until&&!guest_code_size&&!karaoke_guide_has(&karaoke_guide,KARAOKE_LYRICS))subtitle_draw();
    if(change_view&&view_context){change_view=0;viewing=(viewing+1)%VIEW_COUNT;apply_view(1);}
    if(overlay_until&&(Sint32)(menu_now-overlay_until)>=0)view_notice_expire();
    karaoke_guide_poll(menu_now);
    if(guest_overlay_ready()){
        if(!guest_next_refresh||(Sint32)(menu_now-guest_next_refresh)>=0)guest_overlay_present();
    }else playback_banner_poll(menu_now);
}
static int interrupt_io(void *opaque) { (void)opaque;return stopped||(deadline&&av_gettime_relative()>deadline); }
/* Apply TLS verification to every HLS playlist, key and segment, not only the
 * top-level URL. Never permit a remote playlist to read local files. */
static const char *local_media;
#include "phone_media.h"
#include "youtube_cache.h"
static int open_io(AVFormatContext *fmt,AVIOContext **pb,const char *url,int flags,AVDictionary **opts) {
    provider_http_options(opts);
    if(megaplay){av_dict_set(opts,"referer","https://megaplay.buzz/",0);av_dict_set(opts,"user_agent","FlXtR-Steamlink/0.2",0);}
    const char *agent=getenv("FLXTR_VIDEO_USER_AGENT");if(agent&&strlen(agent)<=500&&!strpbrk(agent,"\r\n"))av_dict_set(opts,"user_agent",agent,0);
    av_dict_set(opts,"tls_verify","1",0);
    av_dict_set(opts,"ca_file",ca_file,0);
    av_dict_set(opts,"rw_timeout","15000000",0);
    av_dict_set(opts,"protocol_whitelist",local_media&&!strcmp(local_media,url)?"file":"http,https,tcp,tls,crypto",0);
    return avio_open2(pb,url,flags,&fmt->interrupt_callback,opts);
}
/* Decode/feed audio on the UI thread. Video submission is independent, so
 * hardware waits no longer starve the output queue. PCM reserve permits the
 * configured video decode lead. Audio is held until the video decoder has
 * received its first frames. The compressed FIFO retains the network reserve. */
static int queue_audio(AVCodecContext *codec,SwrContext *swr,AVPacket *pkt,AVFrame *frame,SDL_AudioDeviceID device) {
    int rc=avcodec_send_packet(codec,pkt);
    if(rc<0&&rc!=AVERROR_EOF)return rc;
    while((rc=avcodec_receive_frame(codec,frame))>=0) {
        int64_t delay=swr_get_delay(swr,codec->sample_rate);
        int out_count=av_rescale_rnd(delay+frame->nb_samples,48000,codec->sample_rate,AV_ROUND_UP);
        if(out_count<0||out_count>48000){av_frame_unref(frame);return AVERROR(EINVAL);}
        av_fast_malloc(&audio_pcm,&audio_pcm_capacity,(size_t)out_count*4);
        if(!audio_pcm){av_frame_unref(frame);return AVERROR(ENOMEM);}
        int samples=swr_convert(swr,&audio_pcm,out_count,(const uint8_t**)frame->extended_data,frame->nb_samples);
        if(samples>0) {
            while(!stopped&&karaoke_audio_queued(device)>av_sync.pcm_limit){playback_controls();SDL_Delay(2);}
            int64_t timestamp=frame->best_effort_timestamp;
            if(timestamp!=AV_NOPTS_VALUE)
                timestamp=av_rescale_q(timestamp,codec->pkt_timebase,AV_TIME_BASE_Q)-media_offset-
                    av_rescale(delay,1000000,codec->sample_rate);
            else{
                pthread_mutex_lock(&av_sync.mutex);timestamp=av_sync.clock.tail;pthread_mutex_unlock(&av_sync.mutex);
            }
            /* Preserve a short intentional audio start offset with PCM
             * silence, so video is not jumped straight to the first sound. */
            pthread_mutex_lock(&av_sync.mutex);
            int first=!av_sync.clock.ready;int64_t initial=av_sync.clock.position;
            pthread_mutex_unlock(&av_sync.mutex);
            if(first&&timestamp>initial&&timestamp-initial<=2000000){
                static const uint8_t silence[4800*4]={0};
                int64_t missing=(timestamp-initial)*48000/1000000;
                while(missing>0&&!stopped){
                    while(!stopped&&karaoke_audio_queued(device)>av_sync.pcm_limit){playback_controls();SDL_Delay(2);}
                    int n=missing>4800?4800:(int)missing;
                    if(sync_audio_queue(silence,n,initial)<0){av_frame_unref(frame);return AVERROR(EIO);}
                    audio_samples+=(unsigned)n;missing-=n;
                }
            }
            pthread_mutex_lock(&av_sync.mutex);
            int discontinuity=av_sync.clock.ready&&llabs(timestamp-av_sync.clock.tail)>250000;
            int64_t expected=av_sync.clock.tail;
            pthread_mutex_unlock(&av_sync.mutex);
            if(discontinuity){
                fprintf(stderr,"Audio timestamp discontinuity: expected=%.3f actual=%.3f; drain and reanchor\n",
                    expected/1000000.0,timestamp/1000000.0);
                sync_audio_start(1);
                while(!stopped&&karaoke_audio_queued(device)){playback_controls();SDL_Delay(2);}
                pthread_mutex_lock(&av_sync.mutex);
                audio_master_reset(&av_sync.clock,timestamp,av_sync.clock.latency);
                sync_clear_video_locked();av_sync.recover=1;
                pthread_mutex_unlock(&av_sync.mutex);
            }
            if(!stopped&&sync_audio_queue(audio_pcm,samples,timestamp)<0){av_frame_unref(frame);return AVERROR(EIO);}
            audio_samples+=(unsigned)samples;
        }
        av_frame_unref(frame);
        if(samples<0)return samples;
        if(stopped)break;
    }
    return rc==AVERROR(EAGAIN)||rc==AVERROR_EOF?0:rc;
}
/* Load a bounded HTTPS text subtitle track before playback. FFmpeg handles
 * SubRip/WebVTT timestamp parsing; compressed video remains hardware-decoded.
 * Never allow file:, http:, or nested local protocols from provider metadata. */
static void player_subtitle_log(const char *phase,const char *english,const char *norwegian,const char *selected){
    FILE *f=fopen("subtitle-debug.log","a");if(!f)return;
    fprintf(f,"%lu player phase=%s english=%s norwegian=%s selected=%s\n",
        (unsigned long)time(NULL),phase,
        english&&*english?"yes":"no",norwegian&&*norwegian?"yes":"no",
        selected&&*selected?"yes":"no");
    fclose(f);
}
#include "youtube_demux.h"
#define DISK_RAM
#include "disk_buffer.h"
#include "video_quality.h"
#include "adaptive_video.h"
static AdaptiveVideo adaptive_policy;
static DiskBuffer *active_buffer;
static void adaptive_trace(const char *line){
    fputs(line,stderr);
    struct stat st;
    if(!stat("adaptive-quality.log",&st)&&st.st_size>1048576)
        rename("adaptive-quality.log","adaptive-quality.previous.log");
    FILE *log=fopen("adaptive-quality.log","a");
    if(log){fprintf(log,"%lld %s",(long long)time(NULL),line);fclose(log);}
}
static void adaptive_begin(int actual,int target,int available){
    int blocked=0;const char *mask=getenv("FLXTR_ADAPTIVE_BLOCKED");
    if(mask&&strlen(mask)==1&&mask[0]>='0'&&mask[0]<='7')blocked=mask[0]-'0';
    adaptive_init(&adaptive_policy,actual,target,available,blocked,av_gettime_relative());
    adaptive_policy.report=av_gettime_relative();adaptive_started=1;
}
static void adaptive_evaluate(int64_t starvation){
    if(!adaptive_on||!adaptive_started||stopped)return;
    int64_t now=av_gettime_relative();
    if(adaptive_resume_at){adaptive_hold(&adaptive_policy,now);adaptive_resume_at=0;adaptive_slow=adaptive_audio=0;return;}
    if(adaptive_decoding_since&&now-adaptive_decoding_since>=10000000&&now>=adaptive_policy.armed&&access("adaptive-ready",F_OK)){
        FILE *ready=fopen("adaptive-ready","w");if(ready){fputs("1\n",ready);fclose(ready);}
    }
    pthread_mutex_lock(&active_buffer->mutex);
    int64_t newest=active_buffer->video_newest;
    pthread_mutex_unlock(&active_buffer->mutex);
    double position=playback_position();
    double ahead=newest==AV_NOPTS_VALUE?0:(newest-media_offset)/(double)AV_TIME_BASE-position;
    if(ahead<0)ahead=0;
    int reason=0;
    int target=adaptive_sample(&adaptive_policy,now,starvation,adaptive_slow,adaptive_audio,ahead,
                              media_duration<=0||media_duration-position>=30,&reason);
    adaptive_slow=adaptive_audio=0;
    if(now-adaptive_policy.report>=10000000||reason){
        adaptive_policy.report=now;
        char line[256];snprintf(line,sizeof(line),"Auto health: actual=%dp target=%dp ahead=%.1fs starvation=%.0fms decoder=%d audio=%d blocked=%d%s\n",
            adaptive_policy.actual,adaptive_policy.target,ahead,((reason>0&&reason<4)?adaptive_policy.last_starved:adaptive_policy.starved)/1000.0,
            (reason>0&&reason<4)?adaptive_policy.last_slow:adaptive_policy.slow,(reason>0&&reason<4)?adaptive_policy.last_underruns:adaptive_policy.underruns,adaptive_policy.blocked,
            reason&&!target?" / no lower usable rendition":"");
        adaptive_trace(line);
    }
    if(!target)return;
    FILE *f=fopen("adaptive-request.next","w");
    if(!f)return;
    fprintf(f,"%d %.3f %d %d %d\n",target,position,adaptive_policy.blocked,adaptive_policy.actual,reason);
    if(fclose(f)||rename("adaptive-request.next","adaptive-request"))return;
    char message[64];snprintf(message,sizeof(message),"AUTO QUALITY: %dP",target);show_view(message);
    char line[160];snprintf(line,sizeof(line),"Auto decision: %dp -> %dp reason=%d at %.3f sec\n",adaptive_policy.actual,target,reason,position);adaptive_trace(line);
    requested_action=46;stopped=1;
}
/* Sing through the TV: the helper records the microphones and ends with this
 * process. Started with the picture, so a preloading video never opens them. */
static void karaoke_mic_start(void){
    static int started;
    if(started||!karaoke_audio.on)return;
    started=1;
    int voice[2];
    if(access("./karaoke-mic",X_OK)||pipe(voice))return;
    pid_t child=fork();
    if(child==0){
        dup2(voice[1],STDOUT_FILENO);
        for(int fd=3;fd<256;fd++)close(fd);
        execl("./karaoke-mic","karaoke-mic",(char*)NULL);
        _exit(127);
    }
    close(voice[1]);
    if(child<0){perror("Microphone");close(voice[0]);return;}
    karaoke_audio_microphone(av_sync.device,voice[0]);
}
/* Rate-limited diagnostics and worker->UI handoff. Never manipulate overlays
 * or adaptive policy from the video worker. */
static void timing_poll(void){
    if(!av_sync.initialized)return;
    sync_video_hold_poll();
    static unsigned seen_frames,seen_resets;
    static int64_t fast_view_until;
    static int64_t next_view_attempt;
    static int64_t next_log;static int reported_error;static unsigned seen_epoch,seen_underflows;
    pthread_mutex_lock(&av_sync.mutex);
    if(seen_epoch!=av_sync.epoch){seen_epoch=av_sync.epoch;seen_frames=seen_resets=seen_underflows=0;reported_error=0;}
    unsigned underflows=av_sync.underflows;
    unsigned frames=av_sync.frames,drops=av_sync.dropped,resets=av_sync.resets,slow=av_sync.slow,hardware_ms=av_sync.hardware_ms;
    int error=av_sync.error,count=av_sync.count;
    int64_t screen_gap=av_sync.screen_gap;
    int64_t position=sync_position_locked(),video=av_sync.last_video,late=av_sync.maximum_late;
    av_sync.slow=0;
    pthread_mutex_unlock(&av_sync.mutex);
    int64_t now=av_gettime_relative();
    Uint32 queued=karaoke_audio_queued(av_sync.device);
    adaptive_audio+=(int)(underflows-seen_underflows);seen_underflows=underflows;
    adaptive_slow+=(int)slow;
    if(frames&&!seen_frames){
        playback_mark_started(timing_position());
        karaoke_mic_start();
        banner_until=SDL_GetTicks()+PLAYBACK_BANNER_SECONDS*1000;
        banner_next=0;
        fast_view_until=now+2000000;next_view_attempt=now;
        if(adaptive_on){adaptive_decoding_since=now;adaptive_begin(timing_actual,timing_target,timing_available);}
    }
    if(resets!=seen_resets&&frames){fast_view_until=now+2000000;next_view_attempt=now;}
    /* SLVideo can reconfigure its scaler after an initially successful
     * readback or during playback. Reconcile against the live rectangles. */
    if(frames&&now>=next_view_attempt){
        apply_view(0);
        next_view_attempt=now+(now<fast_view_until?125000:1000000);
    }
    if(now>=next_log||error){
        next_log=now+1000000;
        char line[256];
        snprintf(line,sizeof(line),"AV sync: audio=%.3f queued=%.0fms video_pts=%.3f delta=%.0fms packets=%d frames=%u dropped=%u resets=%u max_late=%.0fms underruns=%u hardware_queue=%ums screen=%+.0fms%s\n",
            position/1000000.0,queued*1000.0/(48000*4),video/1000000.0,(video-position)/1000.0,
            count,frames,drops,resets,late/1000.0,underflows,hardware_ms,screen_gap/1000.0,error?" decoder_error":"");
        fputs(line,stderr);
        struct stat st;if(!stat("timing.log",&st)&&st.st_size>1048576)rename("timing.log","timing.previous.log");
        FILE *log=fopen("timing.log","a");if(log){fputs(line,log);fclose(log);}
    }
    seen_frames=frames;seen_resets=resets;
    if(error&&!reported_error){
        reported_error=1;fprintf(stderr,"Hardware decoder rejected frame %u\n",frames);
        if(adaptive_on){
            if(!adaptive_started)adaptive_begin(timing_actual,timing_target,timing_available);
            adaptive_policy.armed=0;adaptive_resume_at=0;adaptive_slow+=3;adaptive_evaluate(0);
        }
        stopped=1;
    }
}
static void playback_buffer_wait(int64_t waited){
    /* Called with the FIFO unlocked, even while the network demux is stalled.
     * React before the socket's long timeout; exclude tiny scheduling waits. */
    if(waited>=25000&&av_sync.initialized&&karaoke_audio_queued(av_sync.device)<48000*4/50)adaptive_evaluate(waited);
}
static int playback_seek(double position){
    int64_t actual;
    if(active_buffer&&position>playback_position()&&
       disk_seek_forward(active_buffer,(int64_t)(position*AV_TIME_BASE)+media_offset,&actual)){
        ram_seek=actual-media_offset;paused=0;seek_scrubbing=0;menu_open=0;
        menu_hide();
        fprintf(stderr,"RAM seek: %.3f -> %.3f seconds; no network restart\n",position,(actual-media_offset)/(double)AV_TIME_BASE);
        return 1;
    }
    menu_restart(1,position);return 0;
}
/* A download has its own limit (the reader thread owns `deadline`) and ends
 * at once when playback does. One runs at a time. */
static int64_t subtitle_deadline;
static int subtitle_interrupt(void *opaque){(void)opaque;return stopped||subtitle_cancel||av_gettime_relative()>subtitle_deadline;}
static int subtitle_fetch(const char *url,SubtitleCue *cues){
    subtitle_deadline=av_gettime_relative()+30000000;
    int local=phone_local_media(url);const char *ext=url?strrchr(url,'.'):NULL;
    if(!url||(!local&&strncmp(url,"https://",8))||strlen(url)>1023||strpbrk(url,"\r\n\t"))return -1;
    if(local&&(!ext||(strcasecmp(ext,".srt")&&strcasecmp(ext,".vtt"))))return -1;
    AVFormatContext *subfmt=avformat_alloc_context();
    if(!subfmt)return -1;
    subfmt->interrupt_callback.callback=subtitle_interrupt;
    AVDictionary *options=NULL;
    /* MegaPlay caption endpoints enforce the same origin headers as video. */
    if(megaplay){
        av_dict_set(&options,"referer","https://megaplay.buzz/",0);
        av_dict_set(&options,"user_agent","FlXtR-Steamlink/0.2",0);
    }
    av_dict_set(&options,"tls_verify","1",0);
    av_dict_set(&options,"ca_file",ca_file,0);
    /* FFmpeg's HLS demuxer opens WebVTT segments through nested HTTPS. */
    av_dict_set(&options,"protocol_whitelist",local?"file":"https,tls,tcp,crypto",0);
    av_dict_set(&options,"allowed_extensions","vtt,webvtt,m3u8",0);
    av_dict_set(&options,"rw_timeout","12000000",0);
    fprintf(stderr,"External subtitle: attempting %s track\n",local?"uploaded":"HTTPS");
    int rc=avformat_open_input(&subfmt,url,local?av_find_input_format(!strcasecmp(ext,".srt")?"srt":"webvtt"):NULL,&options);
    av_dict_free(&options);
    if(rc<0){char reason[128];av_strerror(rc,reason,sizeof(reason));fprintf(stderr,"External subtitle URL could not be opened: %s (%d)\n",reason,rc);avformat_free_context(subfmt);return -1;}
    rc=avformat_find_stream_info(subfmt,NULL);
    int stream=-1;
    if(rc>=0)for(unsigned i=0;i<subfmt->nb_streams;i++){
        enum AVCodecID codec=subfmt->streams[i]->codecpar->codec_id;
        if(codec==AV_CODEC_ID_SUBRIP||codec==AV_CODEC_ID_WEBVTT){stream=(int)i;break;}
    }
    if(stream<0){fprintf(stderr,"External subtitle has no SRT/WebVTT stream\n");avformat_close_input(&subfmt);return -1;}
    AVCodecParameters *parameters=subfmt->streams[stream]->codecpar;
    const AVCodec *decoder=avcodec_find_decoder(parameters->codec_id);
    AVCodecContext *context=decoder?avcodec_alloc_context3(decoder):NULL;
    if(!context||avcodec_parameters_to_context(context,parameters)<0||avcodec_open2(context,decoder,NULL)<0){
        avcodec_free_context(&context);avformat_close_input(&subfmt);return -1;
    }
    context->pkt_timebase=subfmt->streams[stream]->time_base;
    AVPacket *packet=av_packet_alloc();int packets=0;
    if(packet){
        /* Cap downloads to avoid untrusted subtitle playlists or endless streams. */
        int64_t start=av_gettime_relative();
        while(packets<4096&&av_gettime_relative()-start<12000000&&!stopped&&!subtitle_cancel){
            rc=av_read_frame(subfmt,packet);
            if(rc<0)break;
            if(packet->stream_index==stream){subtitle_decode_into(cues,context,subfmt->streams[stream],packet);packets++;}
            av_packet_unref(packet);
        }
        av_packet_free(&packet);
    }
    avcodec_free_context(&context);avformat_close_input(&subfmt);
    if(!packets)return -1;
    fprintf(stderr,"External subtitle loaded: %d packets\n",packets);
    return 0;
}
static int load_external_subtitles(const char *url){
    if(subtitle_fetch(url,subtitle_cues)<0)return -1;
    subtitle_external=1;
    return 0;
}
int main(int argc,char **argv) {
    if(argc==2&&!strcmp(argv[1],"--version")){puts(FLXTR_VERSION);return 0;}
    fprintf(stderr,"Native player build: %s\n",FLXTR_VERSION);
    DiskBuffer *buffer=NULL;
    AVFormatContext *fmt=NULL;AVCodecContext *audio=NULL;AVBSFContext *bsf=NULL;
    AVPacket *packet=NULL,*filtered=NULL;AVFrame *frame=NULL;SwrContext *swr=NULL;
    CSLVideoContext *context=NULL;CSLVideoStream *video=NULL;
    int audio_period=1024;
    SDL_AudioDeviceID device=0;AVDictionary *opts=NULL;int result=1,vi=-1,ai=-1,rc=0;
    unsigned frames=0;double limit=0;int height_limit=720,buffer_secs=15,buffer_mb=32;const char *sub_language="auto";
    if(argc<2){fprintf(stderr,"Usage: greenlink-player URL [test-seconds] [--view fit|stretch|pixel] | --probe URL\n");return 2;}
    int preload_fd=-1,playback_released=0;
    int buffer_probe=!strcmp(argv[1],"--probe-buffer");
    int probe=!strcmp(argv[1],"--probe")||buffer_probe;
    if(probe&&argc<3)return 2;
    const char *url=probe?argv[2]:argv[1];
    local_media=phone_local_media(url)||youtube_cache_file(url,".mp4")?url:NULL;
    char guide_path[256];
    const char *guide_features=getenv("FLXTR_KARAOKE_FEATURES");
    const int features=(guide_features?atoi(guide_features):KARAOKE_ALL)&KARAOKE_ALL;
    const char *mandarin=getenv("FLXTR_KARAOKE_MANDARIN");
    karaoke_mandarin=(features&KARAOKE_LYRICS)&&mandarin&&!strcmp(mandarin,"1");
    if(!probe&&features&&karaoke_guide_path(url,guide_path,sizeof(guide_path))&&
       karaoke_guide_load(&karaoke_guide,guide_path,features))
        fprintf(stderr,"Karaoke guide loaded: %d cues\n",karaoke_guide.count);
    const char *remote_guide=getenv("FLXTR_KARAOKE_GUIDE");
    if(!probe&&features&&(!karaoke_guide.count||karaoke_waiting_for_pinyin())&&
       remote_guide&&*remote_guide&&strlen(remote_guide)<sizeof(karaoke_pending)){
        strcpy(karaoke_pending,remote_guide);
        snprintf(karaoke_failure,sizeof(karaoke_failure),"%s.failed",karaoke_pending);
        karaoke_pending_features=features;
        karaoke_give_up=SDL_GetTicks()+15*60*1000;
        karaoke_guide_poll(SDL_GetTicks());
    }
    ca_file=access("certs/cacert.pem",R_OK)?"/etc/ssl/certs/ca-certificates.crt":"certs/cacert.pem";
    for(int i=probe?3:2;i<argc;i++){
        if(!strcmp(argv[i],"--adaptive")){adaptive_on=1;continue;}
        if(!strcmp(argv[i],"--view")&&i+1<argc){
            const char *v=argv[++i];
            if(!strcmp(v,"fit"))viewing=VIEW_FIT;
            else if(!strcmp(v,"stretch"))viewing=VIEW_STRETCH;
            else if(!strcmp(v,"pixel"))viewing=VIEW_PIXEL;
            else return 2;
        }else if(!strcmp(argv[i],"--height")&&i+1<argc){char *end;long h=strtol(argv[++i],&end,10);if(*end||h<0||h>1080)return 2;height_limit=h?(int)h:720;}
        else if(!strcmp(argv[i],"--control-fd")&&i+1<argc){control_fd=atoi(argv[++i]);if(control_fd<3||fcntl(control_fd,F_SETFL,O_NONBLOCK)<0)return 2;}
        else if(!strcmp(argv[i],"--preload-fd")&&i+1<argc){preload_fd=atoi(argv[++i]);if(preload_fd<3||fcntl(preload_fd,F_SETFL,O_NONBLOCK)<0)return 2;}
        else if(!strcmp(argv[i],"--episodes")){menu_episodes=1;}
        else if(!strcmp(argv[i],"--servers")){menu_servers=1;}
        else if(!strcmp(argv[i],"--start")&&i+1<argc){char *end;playback_start=strtod(argv[++i],&end);if(*end||!isfinite(playback_start)||playback_start<0||playback_start>86400)return 2;}
        else if(!strcmp(argv[i],"--buffer-seconds")&&i+1<argc){buffer_secs=atoi(argv[++i]);if(buffer_secs!=5&&buffer_secs!=15&&buffer_secs!=20&&buffer_secs!=25&&buffer_secs!=30&&buffer_secs!=45&&buffer_secs!=60&&buffer_secs!=80&&buffer_secs!=128)return 2;}
        else if(!strcmp(argv[i],"--buffer-mb")&&i+1<argc){buffer_mb=atoi(argv[++i]);if(buffer_mb!=16&&buffer_mb!=32&&buffer_mb!=64&&buffer_mb!=128&&buffer_mb!=256)return 2;}
        else if(!strcmp(argv[i],"--subtitles")&&i+1<argc){sub_language=argv[++i];int known=0;for(int n=0;n<SUBTITLE_LANGUAGES;n++)known|=!strcmp(sub_language,subtitle_language_table[n].code);if(!known)return 2;}
        else if(!strcmp(argv[i],"--subtitle-size")&&i+1<argc){subtitle_size=atoi(argv[++i]);if(subtitle_size<2||subtitle_size>3)return 2;}
        else if(!strcmp(argv[i],"--subtitle-delay")&&i+1<argc){subtitle_delay=atoi(argv[++i]);if(subtitle_delay< -5||subtitle_delay>5)return 2;}
        else {char *end;limit=strtod(argv[i],&end);if(*end||limit<=0)return 2;}
    }
    playback_released=preload_fd<0;
    if(getenv("FLXTR_YOUTUBE_PLAYBACK")){
        /* A small startup threshold still leaves the full queue available
         * for read-ahead once playback starts. */
        if(buffer_secs>5&&!local_media&&preload_fd<0)buffer_secs=5;
    }else if(buffer_secs<15)buffer_secs=15;
    if(preload_fd>=0&&buffer_mb>32)buffer_mb=32;
    if(buffer_mb>64)buffer_mb=64;
    FILE *fine=fopen("subtitle-delay-ms","r");
    if(fine){
        int requested;char extra;
        if(fscanf(fine,"%d %c",&requested,&extra)==1&&requested>=-5000&&requested<=5000)subtitle_fine_delay_ms=requested;
        fclose(fine);
    }
    fprintf(stderr,"Subtitle fine delay: %+dms (added to menu delay)\n",subtitle_fine_delay_ms);
    megaplay=getenv("FLXTR_MEDIA_PROVIDER")&&!strcmp(getenv("FLXTR_MEDIA_PROVIDER"),"megaplay");
    /* All providers use at least 15 seconds of bounded compressed RAM prefill. */
    if(megaplay)fprintf(stderr,"MegaPlay: honoring configured prebuffer of %d seconds (RAM cap %d MiB)\n",buffer_secs,buffer_mb);
    menu_height=height_limit;for(int i=0;i<SUBTITLE_LANGUAGES;i++)if(!strcmp(sub_language,subtitle_language_table[i].code))menu_subtitles=i;
    signal(SIGINT,stop);signal(SIGTERM,stop);signal(SIGUSR1,next_view);av_log_set_level(AV_LOG_ERROR);avformat_network_init();
    if(SDL_Init(SDL_INIT_TIMER)){fprintf(stderr,"SDL timer: %s\n",SDL_GetError());goto done;}
    fmt=avformat_alloc_context();if(!fmt)goto done;
    fmt->interrupt_callback.callback=interrupt_io;fmt->io_open=open_io;
    provider_http_options(&opts);
    const char *agent=getenv("FLXTR_VIDEO_USER_AGENT");if(agent&&strlen(agent)<=500&&!strpbrk(agent,"\r\n"))av_dict_set(&opts,"user_agent",agent,0);
    av_dict_set(&opts,"rw_timeout","15000000",0);
    av_dict_set(&opts,"tls_verify","1",0);
    av_dict_set(&opts,"ca_file",ca_file,0);
    av_dict_set(&opts,"protocol_whitelist",local_media?"file,http,https,tcp,tls,crypto":"http,https,tcp,tls,crypto",0);
    if(megaplay){
        av_dict_set(&opts,"referer","https://megaplay.buzz/",0);av_dict_set(&opts,"user_agent","FlXtR-Steamlink/0.2",0);
        /* This host serves MPEG-TS segments with .jpg names. Protocol restrictions
         * still apply to every playlist, key and segment. */
        av_dict_set(&opts,"allowed_extensions","m3u8,ts,m4s,mp4,aac,key,jpg",0);
    }
    av_dict_set(&opts,"probesize","2097152",0);av_dict_set(&opts,"analyzeduration","3000000",0);
    deadline=av_gettime_relative()+20000000;
    rc=avformat_open_input(&fmt,url,NULL,&opts);av_dict_free(&opts);
    if(rc<0){
        fprintf(stderr,"Could not open stream (%d)\n",rc);
        /* Tell the shell the host answered and refused, so it can say so. */
        if(rc==AVERROR_HTTP_BAD_REQUEST||rc==AVERROR_HTTP_UNAUTHORIZED||rc==AVERROR_HTTP_FORBIDDEN)result=48;
        goto done;
    }
    rc=avformat_find_stream_info(fmt,NULL);if(rc<0){fprintf(stderr,"Could not inspect stream (%d)\n",rc);goto done;}
    const char *display_title=getenv("FLXTR_VIDEO_TITLE");
    const AVDictionaryEntry *embedded_title=av_dict_get(fmt->metadata,"title",NULL,0);
    snprintf(banner_title,sizeof(banner_title),"%s",display_title&&*display_title?display_title:
             embedded_title&&*embedded_title->value?embedded_title->value:"Video");
    const char *series=getenv("FLXTR_VIDEO_SERIES");
    snprintf(banner_series,sizeof(banner_series),"%s",series?series:"");
    int best_w=0,best_h=0,available=0;
    for(unsigned i=0;i<fmt->nb_streams;i++){
        AVCodecParameters *v=fmt->streams[i]->codecpar;const AVPixFmtDescriptor *p=av_pix_fmt_desc_get(v->format);
        if(v->codec_type!=AVMEDIA_TYPE_VIDEO||v->codec_id!=AV_CODEC_ID_H264||v->width<1||v->height<1||v->width>1920||v->height>1080)continue;
        if(p&&(p->comp[0].depth>8||p->log2_chroma_w!=1||p->log2_chroma_h!=1))continue;
        available|=adaptive_bit(v->height);
        if(video_quality_better(v->width,v->height,height_limit,best_w,best_h)){best_w=v->width;best_h=v->height;vi=(int)i;}
    }
    if(vi>=0&&best_h>height_limit)fprintf(stderr,"No %dp H.264 rendition; using available %dp without transcoding\n",height_limit,best_h);
    const char *separate=getenv("FLXTR_EXTERNAL_AUDIO");
    if(separate&&*separate){
        deadline=av_gettime_relative()+20000000;
        rc=youtube_demux_open(&fmt,separate,ca_file,getenv("FLXTR_VIDEO_USER_AGENT"));deadline=0;
        if(rc<0){fprintf(stderr,"Could not open separate YouTube audio (%d)\n",rc);goto done;}
    }
    AVCodec *audio_decoder=NULL;
    ai=av_find_best_stream(fmt,AVMEDIA_TYPE_AUDIO,-1,vi,&audio_decoder,0);
    if(vi<0){fprintf(stderr,"No compatible H.264 track at selected quality (%dp); requesting higher-resolution retry\n",height_limit);result=45;goto done;}
    if(ai<0){fprintf(stderr,"No decodable audio track; try another server\n");goto done;}
    AVCodecParameters *sound=fmt->streams[ai]->codecpar;
    fprintf(stderr,"Audio: %s; %d channels; %d Hz\n",avcodec_get_name(sound->codec_id),sound->channels,sound->sample_rate);
    /* Every text track in the video and every one the resolver found. The
     * saved language starts; the menu can switch to any while it plays. */
    subtitle_tracks_find(fmt);
    const char *english=getenv("FLXTR_SUBTITLE_ENGLISH");
    const char *norwegian=getenv("FLXTR_SUBTITLE_NORWEGIAN");
    int first_track=subtitle_track_for(menu_subtitles);
    for(int tries=0;first_track>=0&&tries<2;tries++){
        SubtitleTrack *t=&subtitle_tracks[first_track];
        int ready=t->stream>=0?!subtitle_open_stream(t->stream):!load_external_subtitles(t->url);
        player_subtitle_log(ready?"loaded":t->stream>=0?"decoder-failed":"download-failed",english,norwegian,t->stream>=0?"embedded":t->url);
        if(ready)break;
        first_track=-1;
        for(int i=0;tries==0&&i<subtitle_track_count;i++)      /* another of the same language */
            if(&subtitle_tracks[i]!=t&&subtitle_tracks[i].language==t->language&&t->language>=2){first_track=i;break;}
    }
    subtitle_choice=subtitle_wanted=first_track<0?SUBTITLE_CHOICE_OFF:
        menu_subtitles==1?SUBTITLE_CHOICE_AUTO:SUBTITLE_CHOICE_FIRST+first_track;
    if(subtitle_external)subtitle_seek_us=(int64_t)(playback_start*AV_TIME_BASE);
    fprintf(stderr,"Subtitles: setting %s, %d tracks available, showing %s\n",sub_language,subtitle_track_count,
        first_track<0?"none":subtitle_tracks[first_track].name);

    for(unsigned i=0;i<fmt->nb_streams;i++)fmt->streams[i]->discard=((int)i==vi||(int)i==ai)?AVDISCARD_DEFAULT:AVDISCARD_ALL;
    subtitle_discard();
    AVStream *vs=fmt->streams[vi];AVCodecParameters *vp=vs->codecpar;
    const AVPixFmtDescriptor *pix=av_pix_fmt_desc_get(vp->format);
    if(vp->codec_id!=AV_CODEC_ID_H264||vp->width>1920||vp->height>1080||
       (pix&&(pix->comp[0].depth>8||pix->log2_chroma_w!=1||pix->log2_chroma_h!=1))){
        fprintf(stderr,"Requires 8-bit 4:2:0 H.264, at most 1920x1080\n");goto done;
    }
    fprintf(stderr,"Video: H.264 %dx%d; audio track %d\n",vp->width,vp->height,ai);
    if(adaptive_on){
        const char *can_resolve=getenv("FLXTR_ADAPTIVE_RESOLVE");
        if(can_resolve&&!strcmp(can_resolve,"1"))available=7;
        menu_height=vp->height;
        fprintf(stderr,"Auto quality enabled: actual=%dp requested=%dp renditions=%d\n",vp->height,height_limit,available);
    }
    media_offset=fmt->start_time!=AV_NOPTS_VALUE?fmt->start_time:0;
    media_duration=fmt->duration>0?fmt->duration/(double)AV_TIME_BASE:0;
    if(!probe&&!tv_runtime_fits(media_duration,tv_runtime_budget(playback_start))){
        fprintf(stderr,"TV runtime exceeds the estimate: %.0f seconds\n",media_duration);
        result=TV_RUNTIME_REJECTED;goto done;
    }
    if(playback_start>0){
        deadline=av_gettime_relative()+20000000;
        rc=youtube_demux_seek(fmt,(int64_t)(playback_start*AV_TIME_BASE)+media_offset);
        deadline=0;
        if(rc<0){fprintf(stderr,"Server does not support seeking (%d)\n",rc);result=44;goto done;}
        fprintf(stderr,"Seek accepted: %.3f seconds (keyframe)\n",playback_start);
    }
    if(probe){
        if(buffer_probe){
            deadline=0;buffer=disk_start(fmt,vi,ai,subtitle_stream,buffer_secs,buffer_mb);if(!buffer)goto done;
            packet=av_packet_alloc();if(!packet)goto done;int video_packets=0,audio_packets=0;
            for(int i=0;i<200;i++){rc=disk_packet(buffer,packet);if(rc<0)break;if(packet->stream_index==vi)video_packets++;if(packet->stream_index==ai)audio_packets++;av_packet_unref(packet);}
            fprintf(stderr,"Buffered packet test: %d video / %d audio\n",video_packets,audio_packets);
            if(!video_packets||!audio_packets)goto done;
        }
        result=0;goto done;
    }
    if(preload_fd>=0){
        deadline=0;buffer=disk_start(fmt,vi,ai,subtitle_stream,buffer_secs,buffer_mb);if(!buffer)goto done;
        fprintf(stderr,"TV preloading compressed packets; hardware decoder remains closed\n");
        int ready=0;int64_t until=av_gettime_relative()+1800000000LL;
        while(!stopped&&av_gettime_relative()<until){
            char go;ssize_t n=read(preload_fd,&go,1);
            if(n==1){ready=go=='G';break;}
            if(n==0||(n<0&&errno!=EAGAIN&&errno!=EINTR))break;
            SDL_Delay(50);
        }
        close(preload_fd);preload_fd=-1;if(!ready)goto done;
        if(!tv_runtime_fits(media_duration,tv_runtime_budget(playback_start))){
            fprintf(stderr,"TV runtime no longer fits the slot: %.0f seconds\n",media_duration);
            result=TV_RUNTIME_REJECTED;goto done;
        }
        playback_released=1;
        pthread_mutex_lock(&buffer->mutex);
        fprintf(stderr,"TV preload released: %d packets / %llu bytes; opening hardware decoder\n",buffer->count,(unsigned long long)buffer->write_bytes);
        pthread_mutex_unlock(&buffer->mutex);
    }
    context=SLVideo_CreateContext();if(!context){fprintf(stderr,"SLVideo context unavailable\n");goto done;}
    /* Normal mode supports B-frames, unlike Moonlight's low-latency mode. */
    video=SLVideo_CreateStream(context,k_ESLVideoFormatH264,0);
    if(!video){fprintf(stderr,"SLVideo stream unavailable\n");goto done;}
    view_context=context;source_w=vp->width;source_h=vp->height;
    AVRational sar=av_guess_sample_aspect_ratio(fmt,vs,NULL);sar_n=sar.num;sar_d=sar.den;
    SLVideo_GetDisplayResolution(context,&screen_w,&screen_h);
    /* The hardware viewport does not exist until the first decoded frame. */
    AVRational fps=av_guess_frame_rate(fmt,vs,NULL);
    fprintf(stderr,"Video cadence: target=%d/%d avg=%d/%d nominal=%d/%d timebase=%d/%d SAR=%d/%d display=%dx%d profile=%d level=%d\n",
        fps.num,fps.den,vs->avg_frame_rate.num,vs->avg_frame_rate.den,
        vs->r_frame_rate.num,vs->r_frame_rate.den,vs->time_base.num,vs->time_base.den,
        sar_n,sar_d,screen_w,screen_h,vp->profile,vp->level);
    if(fps.num>0&&fps.den>0)SLVideo_SetStreamTargetFramerate(video,fps.num,fps.den);
    rc=av_bsf_alloc(av_bsf_get_by_name("h264_mp4toannexb"),&bsf);if(rc<0)goto done;
    rc=avcodec_parameters_copy(bsf->par_in,vp);if(rc<0)goto done;
    bsf->time_base_in=vs->time_base;rc=av_bsf_init(bsf);if(rc<0)goto done;
    if(ai>=0) {
        if(SDL_InitSubSystem(SDL_INIT_AUDIO)){fprintf(stderr,"SDL audio: %s\n",SDL_GetError());goto done;}
        AVCodecParameters *ap=fmt->streams[ai]->codecpar;
        const AVCodec *codec=avcodec_find_decoder(ap->codec_id);
        if(!codec){fprintf(stderr,"Unsupported audio codec\n");goto done;}
        audio=avcodec_alloc_context3(codec);if(!audio)goto done;
        if(avcodec_parameters_to_context(audio,ap)<0)goto done;
        audio->pkt_timebase=fmt->streams[ai]->time_base;
        if(avcodec_open2(audio,codec,NULL)<0)goto done;
        int64_t layout=audio->channel_layout?(int64_t)audio->channel_layout:av_get_default_channel_layout(audio->channels);
        swr=swr_alloc_set_opts(NULL,AV_CH_LAYOUT_STEREO,AV_SAMPLE_FMT_S16,48000,layout,audio->sample_fmt,audio->sample_rate,0,NULL);
        if(!swr||swr_init(swr)<0)goto done;
        SDL_AudioSpec wanted;SDL_zero(wanted);wanted.freq=48000;wanted.format=AUDIO_S16SYS;wanted.channels=2;wanted.samples=1024;
        const char *mic_level=getenv("FLXTR_KARAOKE_MIC");
        karaoke_audio_prepare(&wanted,mic_level?atoi(mic_level):0);
        SDL_AudioSpec obtained;
        device=flxtr_open_audio_output(&wanted,&obtained);
        if(!device){fprintf(stderr,"Audio output unavailable: %s\n",SDL_GetError());goto done;}
        audio_period=obtained.samples;
    }
    if(sync_open(device,audio_period,context,video,fps,(int64_t)(playback_start*AV_TIME_BASE))<0)goto done;
    timing_actual=vp->height;timing_target=height_limit;timing_available=available;
    origin=media_offset;clock_start=av_gettime_relative();
    fprintf(stderr,"Audio-master timing: 48 kHz stereo; output period=%d samples; timestamp offset=%.3f\n",
        audio_period,media_offset/1000000.0);
    menu_audio=device;
    packet=av_packet_alloc();filtered=av_packet_alloc();frame=av_frame_alloc();
    if(!packet||!filtered||!frame)goto done;
    deadline=0;
    if(!buffer)buffer=disk_start(fmt,vi,ai,subtitle_stream,buffer_secs,buffer_mb);
    if(!buffer){fprintf(stderr,"RAM packet buffer allocation failed\n");goto done;}
    fprintf(stderr,"RAM buffer: %d MiB / %d seconds prefill\n",buffer_mb,buffer_secs);
    active_buffer=buffer;
    show_view("BUFFERING...");
    while(!stopped) {
        playback_controls();
        if(ram_seek>=0){
            int64_t target=ram_seek;ram_seek=-1;
            video=sync_close();SDL_PauseAudioDevice(device,1);
            karaoke_audio_clear(device);avcodec_flush_buffers(audio);
            swr_close(swr);if(swr_init(swr)<0)goto done;
            av_bsf_flush(bsf);subtitle_seek_us=target;
            if(subtitle_decoder)avcodec_flush_buffers(subtitle_decoder);
            SLVideo_FreeStream(video);video=SLVideo_CreateStream(context,k_ESLVideoFormatH264,0);
            if(!video)goto done;
            if(fps.num>0&&fps.den>0)SLVideo_SetStreamTargetFramerate(video,fps.num,fps.den);
            if(sync_open(device,audio_period,context,video,fps,target)<0)goto done;
            origin=media_offset;clock_start=av_gettime_relative();playback_start=target/(double)AV_TIME_BASE;
            frames=0;subtitle_visible=-2;adaptive_decoding_since=0;adaptive_started=0;adaptive_slow=adaptive_audio=0;
        }
        disk_read_wait_count=0;subtitle_buffering=0;
        rc=disk_packet(buffer,packet);
        if(ram_seek>=0){av_packet_unref(packet);continue;}
        if(overlay_until&&frames==0)view_notice_expire();
        if(rc<0){
            char message[AV_ERROR_MAX_STRING_SIZE];
            av_strerror(rc,message,sizeof(message));
            fprintf(stderr,"RAM packet read stopped: %d (%s), video frames=%u\n",rc,message,frames);
            break;
        }
        int track=packet->stream_index;
        if(track==subtitle_stream&&subtitle_decoder){subtitle_decode(subtitle_decoder,fmt->streams[track],packet);av_packet_unref(packet);if(!menu_open&&!guest_code_size&&!karaoke_guide_has(&karaoke_guide,KARAOKE_LYRICS))subtitle_draw();continue;}
        if(track!=vi&&track!=ai){av_packet_unref(packet);continue;}
        /* Log anomalous decode/presentation timestamp separation without
         * changing decode-order submission to the H.264 hardware. */
        if(track==vi&&packet->dts!=AV_NOPTS_VALUE&&packet->pts!=AV_NOPTS_VALUE){
            int64_t delta=av_rescale_q(packet->pts-packet->dts,
                fmt->streams[vi]->time_base,AV_TIME_BASE_Q);
            static unsigned pts_reports;
            if((delta>250000||delta< -250000)&&pts_reports++<20)
                fprintf(stderr,"Video PTS-DTS difference: %.3f s frame=%u\n",
                    delta/1000000.0,frames);
        }
        if(limit>0&&playback_position()>playback_start+limit){av_packet_unref(packet);rc=AVERROR_EOF;break;}
        if(stopped){av_packet_unref(packet);break;}
        if(ram_seek>=0){av_packet_unref(packet);continue;}
        if(track==vi){
            rc=av_bsf_send_packet(bsf,packet);if(rc<0)break;
            while((rc=av_bsf_receive_packet(bsf,filtered))>=0){
                if(sync_video_queue(filtered,bsf->time_base_out,media_offset)<0){av_packet_unref(filtered);goto done;}
                av_packet_unref(filtered);
            }
            if(rc==AVERROR(EAGAIN)||rc==AVERROR_EOF)rc=0;
        }else {
            rc=queue_audio(audio,swr,packet,frame,device);
        }
        pthread_mutex_lock(&av_sync.mutex);frames=av_sync.frames;pthread_mutex_unlock(&av_sync.mutex);
        if(frames){const char *ack=getenv("FLXTR_HANDOFF_ACK");if(ack&&strlen(ack)==48&&!strncmp(ack,"handoff/",8)&&strspn(ack+8,"0123456789abcdef")==32&&!strcmp(ack+40,"/started")){FILE *out=fopen(ack,"w");if(out){fputs("playing\n",out);fclose(out);}unsetenv("FLXTR_HANDOFF_ACK");}}
        av_packet_unref(packet);if(rc<0)break;
        adaptive_evaluate(0);
        if(frames>200&&clock_start&&av_gettime_relative()-clock_start>20000000&&!audio_samples){
            fprintf(stderr,"No audio decoded after 20 seconds; try another server\n");goto done;
        }
    }
    if(rc==AVERROR_EOF&&!stopped){
        if(audio&&queue_audio(audio,swr,NULL,frame,device)<0)goto done;
        sync_audio_start(1);
        pthread_mutex_lock(&av_sync.mutex);av_sync.eof=1;pthread_mutex_unlock(&av_sync.mutex);
        while(device&&karaoke_audio_queued(device)&&!stopped){playback_controls();SDL_Delay(5);}
        int64_t drain_until=av_gettime_relative()+2000000;
        for(;;){
            pthread_mutex_lock(&av_sync.mutex);int pending=av_sync.count+av_sync.busy;pthread_mutex_unlock(&av_sync.mutex);
            if(!pending||stopped||av_gettime_relative()>=drain_until)break;
            playback_controls();SDL_Delay(2);
        }
        SDL_Delay(150);
    }
    result=(stopped||rc==AVERROR_EOF)?0:1;
    /* FFmpeg can report EOF before the expected end of a remote stream.
     * Only flag early EOF if an actual finite duration is known. */
    if(!stopped && rc==AVERROR_EOF && getenv("FLXTR_YOUTUBE_PLAYBACK") &&
       media_duration>30.0 && playback_position()+fmax(20.0,media_duration*0.04)<media_duration){
        fprintf(stderr,"YouTube premature EOF: position=%.3f expected=%.3f\n",
                playback_position(),media_duration);
        result=47;
    }
done:
    /* Atomic per-player outcome for the shell. Read BEFORE releasing sync
     * objects so resume uses the last valid audio-master position. */
    if(playback_released&&!probe&&getenv("FLXTR_YOUTUBE_PLAYBACK")){
        double last=av_sync.initialized?playback_position():playback_start;
        if(!isfinite(last)||last<0||last>86400)last=0;
        FILE *out=fopen("youtube-playback-outcome.next","w");
        if(out){
            fprintf(out,"%.3f %.3f %d\n",last,media_duration,result);
            if(!fclose(out))rename("youtube-playback-outcome.next","youtube-playback-outcome");
            else unlink("youtube-playback-outcome.next");
        }
        fprintf(stderr,"YouTube playback outcome: position=%.3f duration=%.3f result=%d\n",
                last,media_duration,result);
    }
    if(av_sync.initialized){
        timing_poll();
        pthread_mutex_lock(&av_sync.mutex);frames=av_sync.frames;int decoder_error=av_sync.error;pthread_mutex_unlock(&av_sync.mutex);
        video=sync_close();if(decoder_error&&!requested_action)result=1;
    }
    av_freep(&audio_pcm);
    if(preload_fd>=0)close(preload_fd);
    active_buffer=NULL;disk_close(buffer);youtube_demux_close();
    if(menu_overlay){SLVideo_HideOverlay(menu_overlay);SLVideo_FreeOverlay(menu_overlay);}
    if(control_fd>=0)close(control_fd);
    if(requested_action)result=requested_action;
    if(!frames){const char *ack=getenv("FLXTR_HANDOFF_ACK");if(ack&&strlen(ack)==48&&!strncmp(ack,"handoff/",8)&&strspn(ack+8,"0123456789abcdef")==32&&!strcmp(ack+40,"/started")){char failed[64];snprintf(failed,sizeof(failed),"%.40s/failed",ack);FILE *out=fopen(failed,"w");if(out){fputs(rc==AVERROR_HTTP_FORBIDDEN?"TV source returned HTTP 403. Retry the anime source.":"TV player could not start this stream. See player.log.",out);fclose(out);}}}
    fprintf(stderr,"Hardware frames submitted: %u; result: %d\n",frames,result);
    if(subtitle_overlay){SLVideo_HideOverlay(subtitle_overlay);SLVideo_FreeOverlay(subtitle_overlay);subtitle_overlay=NULL;}
    subtitle_switch_close();
    fprintf(stderr,"Audio samples queued: %llu\n",(unsigned long long)audio_samples);
    if(view_overlay){SLVideo_HideOverlay(view_overlay);SLVideo_FreeOverlay(view_overlay);view_overlay=NULL;}
    if(banner_overlay){SLVideo_HideOverlay(banner_overlay);SLVideo_FreeOverlay(banner_overlay);}
    if(guest_overlay[0])SLVideo_HideOverlay(guest_overlay[guest_overlay_front]);
    if(guest_overlay[0])SLVideo_FreeOverlay(guest_overlay[0]);
    if(guest_overlay[1])SLVideo_FreeOverlay(guest_overlay[1]);
    karaoke_lyrics_free(&karaoke_lyrics);
    restore_viewport();view_context=NULL;
    if(device)SDL_CloseAudioDevice(device);
    if(video)SLVideo_FreeStream(video);
    if(context)SLVideo_FreeContext(context);
    av_packet_free(&packet);av_packet_free(&filtered);av_frame_free(&frame);av_bsf_free(&bsf);
    swr_free(&swr);avcodec_free_context(&audio);avformat_close_input(&fmt);av_dict_free(&opts);
    avformat_network_deinit();SDL_Quit();return result;
}
