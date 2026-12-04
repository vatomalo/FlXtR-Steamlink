#ifndef FLXTR_PLAYBACK_BANNER_H
#define FLXTR_PLAYBACK_BANNER_H
#include <math.h>
#include <stdio.h>
#include <time.h>

#define PLAYBACK_BANNER_SECONDS 8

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
