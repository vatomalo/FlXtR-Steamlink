#ifndef FLXTR_PLAYBACK_BANNER_H
#define FLXTR_PLAYBACK_BANNER_H
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define PLAYBACK_BANNER_SECONDS 8
#define PLAYBACK_FLIP_MS 240

/* Compress around the center, swap faces edge-on, then open out. */
static inline double playback_flip_width(double elapsed_ms){
    if(elapsed_ms>=PLAYBACK_FLIP_MS)return 1.0;
    double distance=1.0-2.0*elapsed_ms/PLAYBACK_FLIP_MS;
    return 0.04+0.96*(distance<0?-distance:distance);
}

static inline unsigned playback_panel_pixel(int x,int y,int width,int height,int preview){
    if(x<2||y<2)return 0xffe2efff;
    if(x>=width-2||y>=height-2)return 0xff829abe;
    unsigned shade=(unsigned)(height-1-y)*44/(unsigned)(height-1);
    return (preview?0x98000000u:0xf5000000u)|
           ((9+shade/4)<<16)|((20+shade/2)<<8)|(66+shade);
}

/* Fit a line into the 39 glyphs of the Steam Link banner. */
static inline void playback_banner_fit(char out[40],const char *text){
    snprintf(out,40,"%.39s",text);
    if(strlen(text)>=40)memcpy(out+36,"...",4);
}

static inline void playback_banner_detail(char out[64],time_t now,double duration,
                                          double position,int paused){
    out[0]=0;
    if(paused){snprintf(out,64,"Paused");return;}
    const double remaining=duration-position;
    if(!isfinite(remaining)||remaining<=0||remaining>86400)return;
    const time_t finish=now+(time_t)(remaining+30.0);
    struct tm local;
    if(!localtime_r(&finish,&local))return;
    const int minutes=(int)(remaining/60.0);
    snprintf(out,64,"Ends about %02d:%02d  /  %d min left",
             local.tm_hour,local.tm_min,minutes+(minutes*60<remaining));
}
#endif
