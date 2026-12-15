/* som_mapgen.h: model, plan, WFC, validation, encoder and install on the real
 * Turbo ROM (SOM_ROM=path; skipped without it). Deterministic per seed. */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <time.h>
#include "../src/som_mapgen.h"

static int fails;
#define CHECK(c,...) do{if(!(c)){fails++;fprintf(stderr,"FAIL %s:%d: ",__FILE__,__LINE__);fprintf(stderr,__VA_ARGS__);fputc('\n',stderr);}}while(0)
static double now_ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1e3+t.tv_nsec/1e6;}

int main(void){
    /* encoder round trip on synthetic data, ROM-free */
    {
        static uint8_t v[SOMG_CELLS],body[4096],mem[0x10000];
        uint64_t s=7;
        for(unsigned i=0;i<SOMG_CELLS;i++)v[i]=(uint8_t)((i%3u==0u)?somg_below(&s,0xC0):(i>=SOMG_W?v[i-SOMG_W]:116u+(i&1u)));
        const size_t n=somg_encode(v,SOMG_W,SOMG_H,body,sizeof(body));
        unsigned w,h;
        CHECK(n&&somg_draw(body,n,mem,0,&w,&h)&&w==SOMG_W&&h==SOMG_H,"encode/draw");
        int same=1;for(unsigned i=0;i<SOMG_CELLS;i++)same&=mem[(i/SOMG_W)*128u+i%SOMG_W]==v[i];
        CHECK(same,"round trip");
        CHECK(!somg_encode(v,SOMG_W,SOMG_H,body,64),"cap honoured");
    }
    const char *path=getenv("SOM_ROM");
    if(!path){printf("som_mapgen_test: ROM-free checks %s (SOM_ROM unset: ROM checks skipped)\n",fails?"FAILED":"passed");return fails!=0;}
    FILE *f=fopen(path,"rb");
    static uint8_t rom[0x400000],copy[0x400000];
    const size_t size=f?fread(rom,1,sizeof(rom),f):0;
    if(f)fclose(f);
    CHECK(size==0x400000u,"4 MB Turbo ROM");
    if(size!=0x400000u)return 1;
    CHECK(!somg_refusal(rom,size),"refusal: %s",somg_refusal(rom,size));
    const uint8_t camp[4]={0x0B,0x0E,0x03,0x03};
    static SomgRoom a,b;
    double t0=now_ms();
    const int ga=somg_generate(rom,size,1u,camp,&a);
    double t1=now_ms();
    CHECK(ga,"seed 1 generates: %s",a.why?a.why:"?");
    const int gb=somg_generate(rom,size,1u,camp,&b);
    CHECK(gb&&a.hash==b.hash&&!memcmp(a.body,b.body,sizeof(a.body))&&!memcmp(a.records,b.records,sizeof(a.records))&&
          !memcmp(a.tok,b.tok,sizeof(a.tok)),"same seed, same room");
    char pic[SOMG_CELLS+SOMG_H+1];
    somg_ascii(&a,pic,sizeof(pic));
    printf("seed 1: hash %08X, %u tokens, %u pairs, pieces %zu+%zu bytes, %.1f ms, %zu bytes working memory\n"
           "  rooms %u (plan %u init %u validate %u encode %u), regions %u, widenings %u, propagations %lu\n%s",
           a.hash,a.ntok,a.pairs,a.len1,a.len2,t1-t0,a.st.memory,a.st.room_tries,a.st.plan_fails,a.st.init_fails,
           a.st.validate_fails,a.st.encode_fails,a.st.region_tries,a.st.widenings,a.st.propagations,pic);
    /* install, then read the room back with the native decoder */
    memcpy(copy,rom,size);
    CHECK(somg_install(copy,size,&a),"install");
    static uint8_t mem[0x10000];
    unsigned w1,h1,w2,h2;
    CHECK(somg_decode_map(copy,size,SOMG_MAP,mem,&w1,&h1,&w2,&h2)&&w1==SOMG_W&&h1==SOMG_H&&w2==SOMG_W&&h2==SOMG_H,"map %u decodes",SOMG_MAP);
    int same=1;
    for(unsigned i=0;i<SOMG_CELLS;i++)same&=mem[(i/SOMG_W)*128u+i%SOMG_W]==a.layer[0][i]&&mem[0x4000u+(i/SOMG_W)*128u+i%SOMG_W]==a.layer[1][i];
    CHECK(same,"installed layers = generated layers");
    const uint8_t *h=somg_header(copy,SOMG_MAP);
    CHECK(h&&!memcmp(h,somg_header(rom,SOMG_TEMPLATE),3)&&!(h[3]&4u),"header");
    CHECK(somg_refusal(copy,size)!=NULL,"a second install is refused");
    for(unsigned m=0;m<511u;m++)if(m<SOMG_MAP||m>SOMG_MAP+1u){
        const uint8_t *x=somg_header(rom,m),*y=somg_header(copy,m);
        if(!x&&!y)continue;
        if(!x||!y||memcmp(x,y,8)){CHECK(0,"map %u header changed",m);break;}
    }
    /* a region: one shared model, three slots, the middle one replaced later
     * (as on a new trip) without touching its neighbours */
    {
        memcpy(copy,rom,size);
        SomgModel *m=somg_model_new(rom,size);
        CHECK(m!=NULL,"model");
        static SomgRoom slot[SOMG_SLOTS],again;
        for(unsigned k=0;k<SOMG_SLOTS&&m;k++){
            CHECK(somg_generate_with(m,rom,1u+k,camp,&slot[k]),"region seed %u: %s",1u+k,slot[k].why?slot[k].why:"?");
            CHECK(somg_install_slot(copy,size,&slot[k],k,k+1u<SOMG_SLOTS?SOMG_ARRIVAL:SOMG_EXIT_TRANSITION),"slot %u installs",k);
        }
        CHECK(slot[0].hash==a.hash,"the shared model gives the same room (%08X, %08X)",slot[0].hash,a.hash);
        for(unsigned k=0;k<SOMG_SLOTS;k++)CHECK(somg_slot_holds(copy,size,k,&slot[k],mem),"slot %u decodes to its room",k);
        for(unsigned k=0;k<SOMG_SLOTS;k++){
            const size_t ev=somg_at(0xC8,SOMG_EVENTS_AT+SOMG_EVENTS_SLOT*k);
            CHECK(somg_w(copy,ev)==0x800u+(k+1u<SOMG_SLOTS?SOMG_ARRIVAL:SOMG_EXIT_TRANSITION),"slot %u exit event %04X",k,somg_w(copy,ev));
            const uint8_t *hh=somg_header(copy,SOMG_MAP+k);
            CHECK(hh&&!memcmp(hh+8,slot[k].records,8u*SOMG_RECORDS),"slot %u records",k);
        }
        CHECK(m&&somg_generate_with(m,rom,4u,camp,&again)&&somg_install_slot(copy,size,&again,1,SOMG_ARRIVAL),"slot 1 replaced");
        CHECK(somg_slot_holds(copy,size,1,&again,mem)&&somg_slot_holds(copy,size,0,&slot[0],mem)&&
              somg_slot_holds(copy,size,2,&slot[2],mem),"replacing slot 1 keeps slots 0 and 2");
        for(unsigned mm=0;mm<511u;mm++)if(mm<SOMG_MAP||mm>SOMG_MAP+SOMG_SLOTS){
            const uint8_t *x=somg_header(rom,mm),*y=somg_header(copy,mm);
            if(!x&&!y)continue;
            if(!x||!y||memcmp(x,y,8)){CHECK(0,"map %u header changed by the region",mm);break;}
        }
        free(m);
    }
    /* many seeds: success rate, time, size; different seeds differ */
    const char *ns=getenv("SOMG_SEEDS");const uint32_t seeds=ns?(uint32_t)strtoul(ns,NULL,0):60u;
    unsigned ok=0,distinct=0,worst_rooms=0;double worst=0,total=0;size_t biggest=0;uint32_t last=0;
    for(uint32_t s=1;s<=seeds;s++){
        static SomgRoom r;
        const double s0=now_ms();
        const int g=somg_generate(rom,size,s,camp,&r);
        const double dt=now_ms()-s0;
        total+=dt;if(dt>worst)worst=dt;
        if(!g){printf("  seed %u: no room, %s (rooms %u, plan %u init %u validate %u encode %u, widenings %u)\n",
                      s,r.why?r.why:"?",r.st.room_tries,r.st.plan_fails,r.st.init_fails,r.st.validate_fails,r.st.encode_fails,r.st.widenings);continue;}
        if(s<=12u)printf("  seed %u: pieces %zu+%zu, %.1f ms, rooms %u, regions %u, widenings %u\n",s,r.len1,r.len2,dt,
                         r.st.room_tries,r.st.region_tries,r.st.widenings);
        ok++;distinct+=r.hash!=last;last=r.hash;
        if(r.st.room_tries>worst_rooms)worst_rooms=r.st.room_tries;
        if(r.len1+r.len2>biggest)biggest=r.len1+r.len2;
    }
    printf("%u seeds: %u rooms, %u distinct in sequence, mean %.1f ms, worst %.1f ms, worst room attempts %u, "
           "largest pieces %zu of %u bytes\n",seeds,ok,distinct,total/seeds,worst,worst_rooms,biggest,(unsigned)SOMG_PIECES_LEN);
    CHECK(ok*12u>=seeds*11u,"success rate");
    printf("som_mapgen_test: %s\n",fails?"FAILED":"passed");
    return fails!=0;
}
