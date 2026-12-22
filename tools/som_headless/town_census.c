/* Native Shadows town census on the user's own ROM (never committed):
 * for every map with enough story-eligible residents, train the WFC on it
 * and try to build a Shadows town, as shadow_town_begin does in game.
 *
 *   cc -O2 -std=gnu99 -o town-census tools/som_headless/town_census.c -lm
 *   ./town-census turbo.smc [seeds]
 *
 * Synthetic story conditions: every event flag at one value (0, 3, 6, 9,
 * 12, 15); a map counts with its largest roster. Prints per map: residents,
 * successes/seeds, the slowest generation in ms and, for failures, the stage
 * that refused (snt_solve's SntReport). */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../../src/som_native_town.h"

static double ms_since(const struct timespec *a){
    struct timespec b;clock_gettime(CLOCK_MONOTONIC,&b);
    return (double)(b.tv_sec-a->tv_sec)*1e3+(double)(b.tv_nsec-a->tv_nsec)/1e6;
}
int main(int argc,char **argv){
    if(argc<2){fprintf(stderr,"usage: %s ROM [seeds]\n",argv[0]);return 2;}
    const unsigned seeds=argc>2?(unsigned)atoi(argv[2]):4u;
    FILE *f=fopen(argv[1],"rb");if(!f){perror(argv[1]);return 1;}
    static uint8_t rom[0x400000];
    size_t size=fread(rom,1,sizeof(rom),f);fclose(f);
    if(size!=0x400000u){fprintf(stderr,"expected a 4 MiB unheadered ROM\n");return 1;}
    static uint8_t mem[0x10000];
    unsigned maps=0,ok_maps=0,partial=0;double worst=0;
    printf("map  people  ok/seeds  worst_ms  refusals\n");
    for(unsigned map=0;map<SOMG_MAP;map++){
        unsigned w1,h1,w2,h2;
        if(!somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2)||w1<24u||h1<24u)continue;
        SntResident best[SNT_MAX];unsigned count=0;
        for(unsigned v=0;v<=15u;v+=3u){
            uint8_t flags[256];memset(flags,(int)v,sizeof(flags));
            SntResident res[SNT_MAX];
            unsigned n=snt_complete_roster(rom,size,map,flags,res,0);
            if(n>count){count=n;memcpy(best,res,sizeof(res));}
        }
        if(count<4u)continue;                    /* + the hero: Shadows needs five */
        maps++;
        unsigned ok=0,stages[4]={0};double slow=0;SntReport total;memset(&total,0,sizeof(total));
        static SntTown town;
        for(unsigned s=0;s<seeds;s++){
            struct timespec t0;clock_gettime(CLOCK_MONOTONIC,&t0);
            SntReport rep;memset(&rep,0,sizeof(rep));
            int good=snt_generate_report(rom,size,map,best,count,0x5EED0000u+s*7919u,&town,&rep);
            double ms=ms_since(&t0);if(ms>slow)slow=ms;
            ok+=good!=0;if(good&&rep.stage<4u)stages[rep.stage]++;
            total.model_failed+=rep.model_failed;total.wfc_failed+=rep.wfc_failed;
            total.trigger_cells+=rep.trigger_cells;total.small_plaza+=rep.small_plaza;
            total.no_seat+=rep.no_seat;total.encode_failed+=rep.encode_failed;total.readback_failed+=rep.readback_failed;
            total.attempts+=rep.attempts;
        }
        if(slow>worst)worst=slow;
        if(ok==seeds)ok_maps++;else if(ok)partial++;
        printf("%3u  %6u  %2u/%-5u  %8.1f  own %u peers %u relaxed %u | model %u wfc %u trigger %u plaza %u seat %u encode %u readback %u (attempts %u)\n",
               map,count,ok,seeds,slow,stages[1],stages[2],stages[3],total.model_failed,total.wfc_failed,total.trigger_cells,total.small_plaza,
               total.no_seat,total.encode_failed,total.readback_failed,total.attempts);
    }
    printf("candidate maps %u: all seeds ok %u, some seeds %u, none %u; slowest %.1f ms\n",
           maps,ok_maps,partial,maps-ok_maps-partial,worst);
    return 0;
}
