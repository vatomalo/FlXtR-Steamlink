/* Biomes (src/som_biome.h): the table, the classifier and the choice of land.
 * With a Turbo ROM as argument also generates every sample (not in CI). */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../src/som_native_town.h"
#include "../src/som_biome.h"
#include "../src/som_ways.h"
static uint8_t rom[0x400200];
static void header(unsigned map,uint8_t gfx,uint8_t pal,uint8_t set){
    uint8_t *h=rom+somg_at(0xC8,0x9000u+8u*map);
    somg_put(rom,somg_at(0xC8,0x7000u+2u*map),0x9000u+8u*map);somg_put(rom,somg_at(0xC8,0x7000u+2u*map+2u),0x9008u+8u*map);
    memset(h,0,8);h[0]=gfx;h[1]=pal;h[2]=set;h[7]=0xFF;
}
int main(int argc,char **argv){
    for(unsigned i=0;i<SBIO_COUNT;i++){
        assert(som_biomes[i].name&&sbio_find(som_biomes[i].name)==i&&strlen(som_biomes[i].title)<=SOMG_W);
        for(unsigned k=0;k<3u;k++)assert((som_biomes[i].sample[k]||(k&&som_biomes[i].layout==SBIO_ROOMS))&&som_biomes[i].sample[k]<SOMG_MAP);
        assert(som_biomes[i].hazard<SBIO_HAZARDS&&som_biomes[i].dark<70u&&som_biomes[i].loot<6u);
        for(unsigned k=0;k<SBIO_FOES;k++)assert(som_biomes[i].foe[k]<0x54u);      /* species that draw and fight on any map */
        uint16_t from[3];assert(sbio_samples(i,from)>=1u&&from[0]==som_biomes[i].sample[0]);
        for(unsigned k=0;k<i;k++)assert(som_biomes[i].sample[0]!=som_biomes[k].sample[0]||som_biomes[i].dress!=som_biomes[k].dress);
    }
    assert(sbio_find("moon")==SBIO_NONE&&sbio_find(NULL)==SBIO_NONE);
    header(131,0xC0,0x18,0x80);header(257,0,0,0x84);header(89,0xA0,0x47,0x99);
    assert(sbio_of_map(rom,131)==SBIO_FOREST&&sbio_of_map(rom,257)==SBIO_NONE&&sbio_of_map(rom,89)==SBIO_DESERT);
    assert(sbio_of_map(rom,SOMG_MAP)==SBIO_NONE);
    SomVenue v=sbio_venue(rom,131,SBIO_NONE,0,SBIO_NONE);assert(v.biome==SBIO_FOREST&&v.sample==131);   /* outdoors: the place itself */
    v=sbio_venue(rom,257,SBIO_SNOW,0,SBIO_NONE);assert(v.biome==SBIO_SNOW&&v.sample!=257);               /* a shop: the land around */
    v=sbio_venue(rom,257,SBIO_NONE,0,SBIO_NONE);assert(v.biome==SBIO_FOREST);
    unsigned seen=0;for(unsigned r=0;r<SBIO_COUNT;r++)seen|=1u<<sbio_venue(rom,131,SBIO_NONE,r,SBIO_NONE).biome;
    assert(seen==(1u<<SBIO_COUNT)-1u);                                                                   /* a round in every land */
    assert(sbio_venue(rom,131,SBIO_NONE,0,SBIO_VOLCANIC).biome==SBIO_VOLCANIC);
    uint8_t lit[SBIO_PALETTE_LEN],h[8]={0x88,0x20,0x88};
    somg_put(rom,sbio_palette_at(0x20),20u|20u<<5|20u<<10);
    assert(sbio_light(h,rom,SBIO_MOONLIT,lit)&&h[1]==SBIO_PALETTE&&(lit[0]|lit[1]<<8)==(10|12<<5|21<<10));
    assert(!sbio_light(h,rom,SBIO_MOONLIT,lit)&&!sbio_light(h,rom,SBIO_FOREST,lit));
    static SntTown t;snt_people(&t,rom,131,257);assert(t.hdr[7]==0x00||t.hdr[7]==SNT_PEOPLE_POTOS);
    rom[somg_at(0xC8,0x9000u+8u*131u)+7u]=0x2Du;snt_people(&t,rom,131,257);assert(t.hdr[7]==0x2D);       /* never FF: three actors only */
    if(argc>1){
        FILE *f=fopen(argv[1],"rb");assert(f);const size_t n=fread(rom,1,sizeof(rom),f)-0x400000u;fclose(f);
        assert(n==0||n==512u);unsigned bad=0;
        const SntResident res[SNT_MAX]={{0}};
        const uint8_t *r=rom+n;
        assert(sbio_of_map(r,42)==SBIO_SUBWAY&&sbio_of_map(r,244)==SBIO_FORTRESS&&sbio_of_map(r,278)==SBIO_SPRINGS&&sbio_of_map(r,304)==SBIO_CASTLE);
        assert(sbio_of_map(r,348)==SBIO_VOLCANIC&&sbio_of_map(r,352)==SBIO_PALACE&&sbio_of_map(r,36)==SBIO_ROYAL&&sbio_of_map(r,49)==SBIO_FROSTWOOD);
        v=sbio_venue(r,304,SBIO_NONE,0,SBIO_NONE);assert(v.biome==SBIO_CASTLE&&v.sample==som_biomes[SBIO_CASTLE].sample[0]);
        const uint8_t *records=r+0x101C00u;
        for(unsigned i=0;i<SBIO_COUNT;i++)for(unsigned run=0;run<2u;run++){
            fflush(stdout);if(fork())continue;                      /* one process per biome and use */
            unsigned ways=0,shut=0,good=0,marks=0,tries=0,rooms=0,least=99,spread=0;struct timespec c0,c1;clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&c0);
            enum {TRIES=8};unsigned why[6]={0};unsigned sight=100;
            static SomgModel m;static uint8_t mem[0x10000];
            for(uint32_t s=0;s<TRIES;s++){
                SntReport rep={0};const unsigned sample=som_biomes[i].sample[som_biomes[i].layout==SBIO_OPEN?s%3u:0u];
                if(!sbio_make(r,0x400000u,i,sample,run?5u:0u,res,run?1u:4u+s%5u,s*7919u+1u,&t,&rep)){printf("%s seed %u: none\n",som_biomes[i].name,s);continue;}
                why[0]+=rep.dull;why[1]+=rep.wfc_failed;why[2]+=rep.small_plaza;why[3]+=rep.no_seat;why[4]+=rep.encode_failed;why[5]+=rep.trigger_cells;
                good++;rooms+=t.rooms;if(t.rooms<least)least=t.rooms;
                {   /* closed doors only, and a silent event for each; nobody is put in one */
                    static uint8_t a1[768],a2[768];unsigned doors=0;somg_attributes(r,t.hdr,a1,a2);
                    for(unsigned k=0;k<SOMG_CELLS;k++){
                        const unsigned e=a1[4u*t.layer[0][k]+1u]|a2[4u*t.layer[1][k]+1u];
                        assert(!(e&0x10u)&&(!(e&0x80u)||!snt_floor(&t,(int)(k%SOMG_W),(int)(k/SOMG_W))));doors+=(e&0x80u)!=0;
                    }
                    assert(doors<=SNT_EVENT_LEN/2u);
                }
                {   /* every place has a way home, and doors joined two by two, all on ground one can walk to */
                    static SwyMap w,w2;static uint8_t seen[SOMG_CELLS];static uint16_t q[SOMG_CELLS];
                    assert(swy_find(r,0x400000u,&t,i,&w));unsigned head=0,tail=0,homes=0;
                    memset(seen,0,sizeof(seen));q[tail++]=37u*SOMG_W+18u;seen[q[0]]=1;
                    while(head<tail){const unsigned c=q[head++];for(unsigned d=0;d<4u;d++){const int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
                        const unsigned j=(unsigned)(y*SOMG_W+x);if(swy_floor(&t,x,y)&&!seen[j]){seen[j]=1;q[tail++]=(uint16_t)j;}}}
                    assert(seen[w.hy*SOMG_W+w.hx]&&!w.cell[w.hy*SOMG_W+w.hx]&&abs(w.hx-18)+abs(w.hy-37)<=16);
                    for(unsigned k=0;k<w.n;k++){
                        const SwyWay *a=&w.way[k];assert(seen[a->y*SOMG_W+a->x]&&!w.cell[a->y*SOMG_W+a->x]&&w.cell[a->cy*SOMG_W+a->cx]==k+1u);
                        if(a->to==SWY_HOME)homes++;else assert(a->to<w.n&&a->to!=k&&w.way[a->to].to==k);
                    }
                    assert(homes==(w.n&1u));ways+=w.n;shut+=w.shut;
                    assert(swy_find(r,0x400000u,&t,i,&w2)&&!memcmp(&w,&w2,sizeof(w)));
                }
                marks+=rep.marks;tries+=rep.attempts;
                for(unsigned k=0;k<t.rooms;k++)assert(snt_floor(&t,t.mid[k][0],t.mid[k][1]));
                {   /* the floor keeps people in plain sight, never under leaves or roofs */
                    uint16_t from[3];unsigned k=sbio_samples(i,from);const int in=som_biomes[i].layout==SBIO_ROOMS;
                    if(!in&&!run)from[0]=(uint16_t)sample;
                    int built=0;for(k=in?k:1u;k&&!built;k--)built=somg_model_build_venue(&m,r,0x400000u,mem,from[0],from,k);
                    if(built&&(in||run)&&t.rooms){const unsigned p=snt_in_sight(&m,&t);if(p<sight)sight=p;}
                }
                static SntTown again;assert(sbio_make(r,0x400000u,i,sample,run?5u:0u,res,run?1u:4u+s%5u,s*7919u+1u,&again,&rep));
                assert(!memcmp(&again,&t,sizeof(t)));                 /* the same seed, the same place */
            }
            clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&c1);
            const unsigned lo=sbio_foe(i,records,5,0),hi=sbio_foe(i,records,60,0);spread=records[29u*hi]-records[29u*lo];
            printf("%-9s %s: %u of %u, in sight %u%% or more, rooms %.1f (least %u), landmarks %.1f, ways %.1f (%u out of reach), %u tries (rooms %u, solve %u, small %u, seats %u, bytes %u, doors %u), %3.0f ms each, foes level %u to %u, song event %03X\n",som_biomes[i].name,run?"run ":"town",good,TRIES,sight,
                   good?(double)rooms/good:0.0,least,good?(double)marks/good:0.0,good?(double)ways/good:0.0,shut,tries,why[0],why[1],why[2],why[3],why[4],why[5],((double)(c1.tv_sec-c0.tv_sec)*1e3+(double)(c1.tv_nsec-c0.tv_nsec)/1e6)/(2*TRIES),
                   records[29u*lo],records[29u*lo]+spread,sbio_song_event(r,0x400000u,i));
            fflush(stdout);_exit(good<TRIES||sight<50u);
        }
        for(int st;wait(&st)>0;)bad+=st!=0;
        printf("%u of %u biome uses with a failed place\n",bad,2u*SBIO_COUNT);
    }
    puts("PASS biomes: table, classifier, venues, people");
    return 0;
}
