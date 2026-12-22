/* Biomes (src/som_biome.h): the table, the classifier and the choice of land.
 * With a Turbo ROM as argument also generates every sample (not in CI). */
#include <assert.h>
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/som_native_town.h"
#include "../src/som_biome.h"
static uint8_t rom[0x400200];
static void header(unsigned map,uint8_t gfx,uint8_t pal,uint8_t set){
    uint8_t *h=rom+somg_at(0xC8,0x9000u+8u*map);
    somg_put(rom,somg_at(0xC8,0x7000u+2u*map),0x9000u+8u*map);somg_put(rom,somg_at(0xC8,0x7000u+2u*map+2u),0x9008u+8u*map);
    memset(h,0,8);h[0]=gfx;h[1]=pal;h[2]=set;h[7]=0xFF;
}
int main(int argc,char **argv){
    for(unsigned i=0;i<SBIO_COUNT;i++){
        assert(som_biomes[i].name&&sbio_find(som_biomes[i].name)==i&&strlen(som_biomes[i].title)<=SOMG_W);
        for(unsigned k=0;k<3u;k++)assert(som_biomes[i].sample[k]&&som_biomes[i].sample[k]<SOMG_MAP);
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
    assert(seen==(1u<<SBIO_COUNT)-1u);                                                                   /* ten rounds, ten lands */
    assert(sbio_venue(rom,131,SBIO_NONE,0,SBIO_VOLCANIC).biome==SBIO_VOLCANIC);
    uint8_t lit[SBIO_PALETTE_LEN],h[8]={0x88,0x20,0x88};
    somg_put(rom,sbio_palette_at(0x20),20u|20u<<5|20u<<10);
    assert(sbio_light(h,rom,SBIO_VOLCANIC,lit)&&h[1]==SBIO_PALETTE&&(lit[0]|lit[1]<<8)==(21|12<<5|9<<10));
    assert(!sbio_light(h,rom,SBIO_VOLCANIC,lit)&&!sbio_light(h,rom,SBIO_FOREST,lit));
    static SntTown t;snt_people(&t,rom,131,257);assert(t.hdr[7]==0x00||t.hdr[7]==SNT_PEOPLE_POTOS);
    rom[somg_at(0xC8,0x9000u+8u*131u)+7u]=0x2Du;snt_people(&t,rom,131,257);assert(t.hdr[7]==0x2D);       /* never FF: three actors only */
    if(argc>1){
        FILE *f=fopen(argv[1],"rb");assert(f);const size_t n=fread(rom,1,sizeof(rom),f)-0x400000u;fclose(f);
        assert(n==0||n==512u);unsigned bad=0;
        const SntResident res[SNT_MAX]={{0}};
        for(unsigned i=0;i<SBIO_COUNT;i++)for(unsigned k=0;k<3u;k++){
            const unsigned map=som_biomes[i].sample[k];unsigned good=0;
            if(k&&(map==som_biomes[i].sample[0]||(k==2u&&map==som_biomes[i].sample[1])))continue;
            fflush(stdout);if(fork())continue;                      /* one process per sample */
            if(sbio_of_map(rom+n,map)!=i)printf("note: map %u counts as %u\n",map,sbio_of_map(rom+n,map));
            unsigned stage[4]={0};
            for(uint32_t s=0;s<6u;s++){SntReport rep={0};good+=snt_generate_report(rom+n,0x400000u,map,res,4u+s%5u,s*7919u+k,&t,&rep)!=0;stage[rep.stage&3u]++;
                if(!rep.stage)printf("map %u: attempts %u wfc %u plaza %u seat %u model %u\n",map,rep.attempts,rep.wfc_failed,rep.small_plaza,rep.no_seat,rep.model_failed);}
            fflush(stdout);
            printf("%-9s map %3u: %u of 6 towns (own tiles %u, with peers %u, relaxed %u)\n",som_biomes[i].name,map,good,stage[1],stage[2],stage[3]);
            fflush(stdout);_exit(good<6u);
        }
        for(int st;wait(&st)>0;)bad+=st!=0;
        printf("%u samples below 6 of 6\n",bad);
    }
    puts("PASS biomes: table, classifier, venues, people");
    return 0;
}
