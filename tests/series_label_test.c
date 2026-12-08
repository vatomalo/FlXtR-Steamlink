#define _DEFAULT_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/series_label.h"

int main(void){
    char temp[]="/tmp/flxtr-series-XXXXXX";
    assert(mkdtemp(temp)&&!chdir(temp));
    char series[80],label[96],known[80];

    /* A browsed episode: the cached series name goes above it. */
    assert(!series_name_read("tv",1396,known,sizeof(known)));
    series_name_save("tv",1396,"Breaking Bad");
    assert(series_name_read("tv",1396,known,sizeof(known))&&!strcmp(known,"Breaking Bad"));
    series_name_save("tv",1396,"Breaking Bad");
    playback_labels("episode","Pilot","S01 E01 / 2008-01-20",1,1,known,series,sizeof(series),label,sizeof(label));
    assert(!strcmp(series,"Breaking Bad")&&!strcmp(label,"S1 E1 - Pilot"));

    /* Without a cached name the episode still shows on its own. */
    playback_labels("episode","Pilot","S01 E01 / 2008-01-20",1,1,"",series,sizeof(series),label,sizeof(label));
    assert(!series[0]&&!strcmp(label,"S1 E1 - Pilot"));

    /* TV mode rows carry the show as the title and the episode in meta. */
    playback_labels("episode","The Office","TV MODE / 22 MIN / S02 E04 / The Fire",2,4,"",
                    series,sizeof(series),label,sizeof(label));
    assert(!strcmp(series,"The Office")&&!strcmp(label,"S2 E4 - The Fire"));
    playback_labels("episode","The Office","TV MODE / ~44 MIN",3,7,"",series,sizeof(series),label,sizeof(label));
    assert(!strcmp(series,"The Office")&&!strcmp(label,"S3 E7"));

    /* Anime episodes and movies. */
    playback_labels("kiss-episode","EPISODE 5","KISSANIME / AUTOMATIC SOURCE",0,5,"Frieren",
                    series,sizeof(series),label,sizeof(label));
    assert(!strcmp(series,"Frieren")&&!strcmp(label,"EPISODE 5"));
    playback_labels("movie","Heat","1995 / MOVIE",0,0,"Ignored",series,sizeof(series),label,sizeof(label));
    assert(!series[0]&&!strcmp(label,"Heat"));

    unlink("media-info-cache/tv-1396.name");rmdir("media-info-cache");
    assert(!chdir("/tmp")&&!rmdir(temp));
    puts("PASS: series names cached per show, browsed and TV mode episodes labelled under their series, movies unchanged");
    return 0;
}
