#include <assert.h>
#include <stdint.h>
#include "../src/hardware_layout.h"
static VideoRect input={12,8,1280,720},output={0,0,1920,1080};
static int fail_set,bad_read,calls;
static int set(void *h,unsigned p,VideoRect *i,VideoRect *o){
    assert(h==(void*)1&&p==1);calls++;
    if(fail_set)return -1;
    input=*i;output=*o;return 0;
}
static int get(void *h,unsigned p,VideoRect *i,VideoRect *o){
    assert(h==(void*)1&&p==1);*i=input;*o=output;
    if(bad_read&&calls)o->w--;
    return 0;
}
int main(void){
    VideoRect r;
    viewport_handle=(void*)1;viewport_plane=1;scaling_set=set;scaling_get=get;
    assert(!video_rect(VIEW_FIT,1280,534,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720));
    assert(input.x==0&&input.y==0&&input.w==1280&&input.h==720); /* full decoded frame */
    assert(output.y==139&&output.w==1920&&output.h==801);
    assert(!video_rect(VIEW_STRETCH,1280,534,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720)&&output.h==1080);
    assert(!video_rect(VIEW_PIXEL,1280,534,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720)&&output.x==320&&output.y==273&&output.w==1280);
    int writes=calls;
    assert(!hardware_viewport(&r,1920,1080,1280,720)&&calls==writes);
    /* The decoder can restore the default output after a successful apply. */
    output=(VideoRect){0,0,1920,1080};
    assert(!hardware_viewport(&r,1920,1080,1280,720)&&calls==writes+1);
    assert(output.x==320&&output.w==1280);
    output=(VideoRect){0,0,1920,1080};
    fail_set=1;assert(hardware_viewport(&r,1920,1080,1280,720)<0);fail_set=0;
    restore_viewport();assert(!viewport_handle&&input.w==1280&&input.x==12&&output.w==1920&&output.h==1080);
    assert(hardware_viewport(&r,1920,1080,1280,720)<0);
    viewport_handle=(void*)1;calls=0;bad_read=1;
    assert(hardware_viewport(&r,1920,1080,1280,720)<0&&calls==2);
    assert(output.w==1920&&output.h==1080);
    /* Internal 1280x720 plane on a 1920x1080 HDMI display. */
    viewport_handle=(void*)1;viewport_plane=1;calls=0;bad_read=0;
    scaling_saved=0;
    input=(VideoRect){4,6,1280,720};output=(VideoRect){12,8,1280,720};
    assert(!video_rect(VIEW_FIT,1280,720,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720));
    assert(output.x==12&&output.y==8&&output.w==1280&&output.h==720);
    assert(!video_rect(VIEW_PIXEL,1280,720,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720));
    assert(output.x==225&&output.y==128&&output.w==854&&output.h==480);
    assert(input.x==0&&input.y==0);
    restore_viewport();
    /* Actual 640x480 decode under 1920x1080 output. */
    viewport_handle=(void*)1;viewport_plane=1;calls=0;bad_read=0;scaling_saved=0;
    input=(VideoRect){0,0,1920,1080};output=(VideoRect){0,0,1920,1080};
    assert(!video_rect(VIEW_FIT,640,480,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,640,480));
    assert(input.x==0&&input.y==0&&input.w==640&&input.h==480);
    assert(output.x==240&&output.w==1440&&output.h==1080);
    restore_viewport();
    /* A stale 720x480 crop must not cut down a newly decoded HD stream. */
    viewport_handle=(void*)1;viewport_plane=1;calls=0;scaling_saved=0;
    input=(VideoRect){0,0,720,480};output=(VideoRect){38,21,1844,1037};
    assert(!video_rect(VIEW_FIT,1280,720,1,1,1920,1080,&r));
    assert(!hardware_viewport(&r,1920,1080,1280,720));
    assert(input.x==0&&input.y==0&&input.w==1280&&input.h==720);
    assert(output.x==38&&output.y==21&&output.w==1844&&output.h==1037);
    restore_viewport();assert(input.w==720&&input.h==480);
    /* PR #21: the YouTube plane uses display coordinates even for a 720p clip.
     * Mapping Stretch back into the firmware underscan frame leaves borders. */
    viewport_handle=(void*)1;viewport_plane=1;calls=0;scaling_saved=0;
    input=(VideoRect){0,0,720,480};output=(VideoRect){38,21,1844,1037};
    assert(!video_rect(VIEW_STRETCH,1280,720,1,1,1920,1080,&r));
    assert(!hardware_youtube_viewport(&r,1920,1080,1280,720));
    assert(input.x==0&&input.y==0&&input.w==1920&&input.h==1080);
    assert(output.x==0&&output.y==0&&output.w==1920&&output.h==1080);
    assert(!video_rect(VIEW_FIT,640,480,1,1,1920,1080,&r));
    assert(!hardware_youtube_viewport(&r,1920,1080,640,480));
    assert(input.w==1920&&input.h==1080&&output.x==240&&output.w==1440);
    assert(!video_rect(VIEW_PIXEL,640,480,1,1,1920,1080,&r));
    assert(!hardware_youtube_viewport(&r,1920,1080,640,480));
    assert(input.w==1920&&input.h==1080&&output.x==640&&output.y==300&&output.w==640&&output.h==480);
    restore_viewport();assert(input.w==720&&input.h==480&&output.x==38&&output.w==1844);
    viewport_handle=(void*)1;calls=0;bad_read=1;
    assert(hardware_youtube_viewport(&r,1920,1080,640,480)<0&&calls==2);
    assert(input.w==720&&input.h==480&&output.x==38&&output.w==1844);
    bad_read=0;restore_viewport();
    assert(!video_rect(VIEW_FIT,608,1080,1,1,1920,1080,&r));
    assert(r.x==656&&r.y==0&&r.w==608&&r.h==1080);
    viewport_handle=(void*)1;calls=0;
    input=(VideoRect){0,0,640,480};output=(VideoRect){0,0,640,480};
    assert(!video_rect(VIEW_FIT,640,480,1,1,1920,1080,&r));
    assert(!hardware_youtube_viewport(&r,1920,1080,640,480));
    assert(input.w==640&&input.h==480&&output.x==80&&output.w==480);
    restore_viewport();
    puts("Hardware scaling tests passed");
}
