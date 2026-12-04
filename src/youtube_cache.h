#ifndef FLXTR_YOUTUBE_CACHE_H
#define FLXTR_YOUTUBE_CACHE_H
#include <string.h>
#include "platform_paths.h"

/* Accept only worker-generated, complete MP4/M4A cache files. */
static inline int youtube_cache_file(const char *path,const char *extension){
    const char prefix[]="music-cache/video-media/";
    if(!path||strncmp(path,prefix,sizeof(prefix)-1))return 0;
    const char *name=path+sizeof(prefix)-1;
    return strspn(name,"0123456789abcdef")==64&&!strcmp(name+64,extension)&&
           flxtr_regular_file_nofollow(path);
}
#endif
