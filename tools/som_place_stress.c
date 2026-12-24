/* Many seeds of every land, as the live worker asks for them, each place checked.
 *
 *   som-place-stress ROM SEEDS JOBS [LAND] > report.jsonl
 *
 * One JSON line for every land and kind of place (explore: rooms off an
 * arrival hall; people: a village or hall with eight residents). A place that
 * was not made is a refusal, not an error: the game then takes other seeds and
 * at last a quick land, and logs why. An error is a place handed to the player
 * that breaks a rule; each names its seed. Exit 1 when there was any. */
#define _GNU_SOURCE
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../src/som_biome.h"
#include "../src/som_intrigue_rules.h"

static uint8_t file[0x400200];
enum {E_ARRIVAL,E_WALKIN,E_SMALL,E_RESIDENT,E_CROWD,E_ROOM,E_EDGE,E_ISLAND,E_AGAIN,E_KINDS};
static const char *const why[E_KINDS]={"arrival not on floor","walk-in not on floor","under 60 cells","resident off the floor",
    "residents on one cell","room out of reach","floor at the map's edge","floor in two pieces","same seed, another place"};
typedef struct {unsigned asked,made,refused,errors[E_KINDS],covered,intrigue,ground;uint32_t bad[E_KINDS];float ms[4096];unsigned nms;} Sum;

static double cpu_ms(void){struct timespec t;clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t);return (double)t.tv_sec*1e3+(double)t.tv_nsec/1e6;}
static int at(const SntTown *t,int x,int y){const unsigned i=(unsigned)(y*SOMG_W+x);return x>=0&&y>=0&&x<SOMG_W&&y<SOMG_H&&(t->floor[i>>3]>>(i&7u)&1u);}
static void check(const SntTown *t,uint32_t seed,Sum *s){
    unsigned e=0,n=0,found=0;static uint16_t q[SOMG_CELLS];static uint8_t seen[SOMG_CELLS];
    if(!at(t,21,37))e|=1u<<E_ARRIVAL;
    for(int x=18;x<21;x++)if(!at(t,x,37))e|=1u<<E_WALKIN;
    for(int y=0;y<SOMG_H;y++)for(int x=0;x<SOMG_W;x++)if(at(t,x,y)){n++;if(!x||!y||x==SOMG_W-1||y==SOMG_H-1)e|=1u<<E_EDGE;}
    if(n<60u)e|=1u<<E_SMALL;
    memset(seen,0,sizeof(seen));unsigned h=0,k=0;
    if(at(t,21,37)){q[k++]=37u*SOMG_W+21u;seen[q[0]]=1;}
    while(h<k){const int c=q[h++],x=c%SOMG_W,y=c/SOMG_W;found++;
        static const int dx[4]={0,0,1,-1},dy[4]={1,-1,0,0};
        for(int d=0;d<4;d++)if(at(t,x+dx[d],y+dy[d])&&!seen[(y+dy[d])*SOMG_W+x+dx[d]]){seen[(y+dy[d])*SOMG_W+x+dx[d]]=1;q[k++]=(uint16_t)((y+dy[d])*SOMG_W+x+dx[d]);}}
    if(found!=n)e|=1u<<E_ISLAND;
    for(unsigned i=0;i<t->count;i++){
        const uint8_t *r=t->records[i];if(!at(t,r[2],r[3]&0x7F))e|=1u<<E_RESIDENT;
        for(unsigned j=0;j<i;j++)if(r[2]==t->records[j][2]&&(r[3]&0x7Fu)==(t->records[j][3]&0x7Fu))e|=1u<<E_CROWD;}
    for(unsigned i=0;i<t->rooms;i++)if(!at(t,t->mid[i][0],t->mid[i][1]))e|=1u<<E_ROOM;
    const unsigned c=37u*SOMG_W+18u;if(!(t->plain[c>>3]>>(c&7u)&1u))s->covered++;
    for(unsigned i=0;i<E_KINDS;i++)if(e>>i&1u){if(!s->errors[i]++)s->bad[i]=seed;}
}
static int by(const void *a,const void *b){const float x=*(const float*)a,y=*(const float*)b;return x<y?-1:x>y;}
int main(int argc,char **argv){
    if(argc<4){fprintf(stderr,"som-place-stress ROM SEEDS JOBS [LAND]\n");return 2;}
    FILE *f=fopen(argv[1],"rb");if(!f){perror(argv[1]);return 2;}
    size_t n=fread(file,1,sizeof(file),f);fclose(f);const uint8_t *rom=file;if(n%0x8000u==512u){rom=file+512;n-=512u;}
    const unsigned seeds=(unsigned)atoi(argv[2]),only=argc>4?sbio_find(argv[4]):SBIO_NONE;int jobs=atoi(argv[3]),bad=0;
    if(jobs<1||jobs>64||!seeds)return 2;
    /* many small shards, so that a slow land does not leave the others waiting */
    enum {SHARDS=16};const unsigned kinds=SBIO_COUNT*2u;int fd[2];static Sum all[SBIO_COUNT*2],one;
    if(pipe(fd))return 2;
    FILE *in=fdopen(fd[0],"rb");int running=0;(void)in;
    char dir[]="/tmp/som-stress-XXXXXX";if(!mkdtemp(dir))return 2;
    for(unsigned job=0;job<kinds*SHARDS;job++){
        const unsigned kind=job/SHARDS,shard=job%SHARDS,land=kind/2u,rooms=kind&1u?0u:5u;
        if(only<SBIO_COUNT&&land!=only)continue;
        while(running>=jobs){int st;if(wait(&st)<0)break;running--;if(st)bad=1;}
        if(fork()==0){
            static SntTown t,u;static ItGround g;SntResident res[SNT_MAX];memset(res,0,sizeof(res));memset(&one,0,sizeof(one));
            for(unsigned k=shard;k<seeds;k+=SHARDS){
                const uint32_t seed=0x9E3779B9u*(k+1u)^land<<24;SntReport rep;memset(&rep,0,sizeof(rep));memset(&t,0,sizeof(t));
                const unsigned count=rooms?1u:8u;one.asked++;const double t0=cpu_ms();
                const int ok=sbio_make(rom,n,land,som_biomes[land].sample[0],rooms,res,count,seed,&t,&rep);
                if(one.nms<4096u)one.ms[one.nms++]=(float)(cpu_ms()-t0);
                if(!ok){one.refused++;continue;}
                one.made++;check(&t,seed,&one);
                if(rooms){one.ground++;one.intrigue+=it_ground_build(&g,t.floor,t.plain,(const uint8_t (*)[2])t.mid,t.rooms,9u,som_biomes[land].kind,seed)>=6u;}
                if(k%97u==shard){memset(&u,0,sizeof(u));if(!sbio_make(rom,n,land,som_biomes[land].sample[0],rooms,res,count,seed,&u,&rep)||memcmp(&t,&u,sizeof(t))){if(!one.errors[E_AGAIN]++)one.bad[E_AGAIN]=seed;}}
            }
            char p[96];snprintf(p,sizeof(p),"%s/%u",dir,job);FILE *o=fopen(p,"wb");const int fine=o&&fwrite(&one,sizeof(one),1,o)==1&&!fclose(o);_exit(!fine);}
        running++;}
    while(running>0){int st;if(wait(&st)<0)break;running--;if(st)bad=1;}
    if(bad)fprintf(stderr,"a generator process died\n");
    for(unsigned job=0;job<kinds*SHARDS;job++){
        char p[96];snprintf(p,sizeof(p),"%s/%u",dir,job);FILE *o=fopen(p,"rb");if(!o)continue;
        if(fread(&one,sizeof(one),1,o)==1){Sum *s=&all[job/SHARDS];s->asked+=one.asked;s->made+=one.made;s->refused+=one.refused;s->covered+=one.covered;s->intrigue+=one.intrigue;s->ground+=one.ground;
            for(unsigned i=0;i<E_KINDS;i++){if(!s->errors[i])s->bad[i]=one.bad[i];s->errors[i]+=one.errors[i];}
            for(unsigned i=0;i<one.nms&&s->nms<4096u;i++)s->ms[s->nms++]=one.ms[i];}
        fclose(o);unlink(p);}
    rmdir(dir);
    for(unsigned k=0;k<kinds;k++){Sum *s=&all[k];if(!s->asked)continue;
        qsort(s->ms,s->nms,sizeof(float),by);
        printf("{\"land\":\"%s\",\"place\":\"%s\",\"asked\":%u,\"made\":%u,\"refused\":%u,\"arrival_covered\":%u,\"intrigue_ground\":%u,\"of\":%u,\"cpu_ms\":{\"median\":%.0f,\"p95\":%.0f,\"max\":%.0f},\"errors\":{",
               som_biomes[k/2u].name,k&1u?"people":"explore",s->asked,s->made,s->refused,s->covered,s->intrigue,s->ground,s->ms[s->nms/2u],s->ms[s->nms*95u/100u],s->ms[s->nms-1u]);
        int first=1;for(unsigned i=0;i<E_KINDS;i++)if(s->errors[i]){bad=1;printf("%s\"%s\":{\"count\":%u,\"seed\":\"%08X\"}",first?"":",",why[i],s->errors[i],(unsigned)s->bad[i]);first=0;}
        printf("}}\n");}
    return bad;
}
