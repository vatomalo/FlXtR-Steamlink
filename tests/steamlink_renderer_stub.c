/* The Steam Link's renderer as measured on the device: it holds the first frame
 * until 45 have arrived, then shows 30 per second and cannot pause. */
#define _POSIX_C_SOURCE 200809L
#include <stdint.h>
#include <string.h>
#include <time.h>
int MV_PE_GetRendererStatistics(void *handle,unsigned submitted,void *result){
    static double started,shown=1;(void)handle;
    if(!submitted)return -1;
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    double now=(double)t.tv_sec+(double)t.tv_nsec/1e9;
    if(!started&&submitted>=45)started=now;
    if(started){
        shown+=(now-started)*30;started=now;
        if(shown>submitted)shown=submitted;         /* ran dry: waits here */
    }
    uint32_t ticks=(uint32_t)shown*3000;memcpy((char*)result+4,&ticks,4);
    return 0;
}
