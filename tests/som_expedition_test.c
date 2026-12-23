/* The Expedition's rules (src/som_expedition.h). With a ROM: every land as a
 * place of a run, its monsters reachable and apart. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/som_expedition.h"
static uint8_t rom[0x600000];
int main(int argc,char **argv){
    static uint8_t fake[29u*0x60u];for(unsigned i=0;i<0x60u;i++)fake[29u*i]=(uint8_t)(1u+i*70u/0x60u);
    for(uint32_t s=0;s<400u;s++){
        SexRun r;sex_begin(&r,s,1u+s%60u,fake,SBIO_NONE);SexRun same;sex_begin(&same,s,1u+s%60u,fake,SBIO_NONE);
        assert(!memcmp(&r,&same,sizeof(r))&&r.depth==1u&&r.here.biome<SBIO_COUNT);
        unsigned last=0,relics=0;
        for(;;){
            assert(sex_level(&r)>=1u&&sex_level(&r)<=70u&&sex_foe_count(&r)>=4u&&sex_foe_count(&r)<=SEX_FOES);
            const unsigned gp=sex_pay(&r);assert(gp>0u&&gp<4000u);
            assert(sex_danger_damage(&r,400,0)<=60u);
            r.gold+=gp;if(r.depth==SEX_DEPTHS){assert(gp>last);break;}
            last=gp;
            if(sex_offers(&r)){assert(r.offer[0]!=r.offer[1]&&!sex_has(&r,r.offer[0])&&!sex_has(&r,r.offer[1]));r.relics|=(uint8_t)(1u<<r.offer[s&1u]);relics++;}
            sex_roads(&r,fake);assert(r.road[0].biome!=r.road[1].biome&&!r.road[0].risky&&r.road[1].risky);
            assert(!(r.seen>>r.road[0].biome&1u)&&!(r.seen>>r.road[1].biome&1u));             /* always somewhere new */
            sex_take_road(&r,s>>r.depth&1u);
        }
        assert(relics==4u&&sex_bits(r.seen)==SEX_DEPTHS);
    }
    for(unsigned i=0;i<SEX_RELICS;i++)assert(strlen(sex_relic[i].name)<10u&&strlen(sex_relic[i].what)<60u);
    SexRecord k={7,2,20,130,9000,5,0x3Fu},b;char text[512];assert(sex_write(&k,text,sizeof(text))&&sex_read(&b,text)&&!memcmp(&k,&b,sizeof(k)));
    for(size_t cut=0;cut+2u<strlen(text);cut++){char t[512];memcpy(t,text,cut);t[cut]=0;assert(!sex_read(&b,t)&&!b.runs);}
    if(argc>1){
        FILE *f=fopen(argv[1],"rb");assert(f);const size_t n=fread(rom,1,sizeof(rom),f)-0x400000u;fclose(f);assert(n==0||n==512u);
        const uint8_t *g=rom+n,*records=g+0x101C00u;unsigned bad=0;
        for(unsigned i=0;i<SBIO_COUNT;i++){
            fflush(stdout);if(fork())continue;
            unsigned least=99,worst=0;static SntTown t;const SntResident res[1]={{0}};
            for(uint32_t s=0;s<6u;s++){
                SexRun r;sex_begin(&r,s*31u+5u,5u+9u*s,records,i);r.depth=(uint8_t)(1u+s%SEX_DEPTHS);r.here.risky=s&1u;
                SntReport rep={0};if(!sbio_make(g,0x400000u,i,som_biomes[i].sample[0],SEX_ROOMS,res,1u,sex_place_seed(&r),&t,&rep)){worst++;continue;}
                const unsigned have=sex_place_foes(&r,&t,records);if(have<least)least=have;
                static uint16_t far[SOMG_CELLS];sex_distances(&t,far);
                for(unsigned j=0;j<have;j++){
                    const uint8_t *e=t.records[j];assert(far[e[3]*SOMG_W+e[2]]!=0xFFFFu&&far[e[3]*SOMG_W+e[2]]>=9u&&e[5]<0x57u);
                    assert(sex_hp_percent(&r,e[5],j+1u==have,records)<=1200u);
                    for(unsigned q=0;q<j;q++)assert(abs(e[2]-t.records[q][2])+abs(e[3]-t.records[q][3])>=3);
                }
                if(have<sex_foe_count(&r))worst++;
            }
            printf("%-9s: %u monsters or more, %u places short\n",som_biomes[i].name,least,worst);fflush(stdout);_exit(worst!=0);
        }
        for(int st;wait(&st)>0;)bad+=st!=0;
        printf("%u of %u lands short of monsters\n",bad,SBIO_COUNT);
    }
    puts("PASS expedition: runs, roads, relics, pay, record");
    return 0;
}
