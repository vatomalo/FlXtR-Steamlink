/* ROM-free native city pipeline: native source piece -> model -> WFC ->
 * native pieces/records -> read back, without shipping game assets. */
#include <stdio.h>
#include "../src/som_native_town.h"
static unsigned fails;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);fails++;}}while(0)
static uint8_t rom[0x400000],before[0x400000],mem[0x10000],source[SOMG_CELLS];
static SntTown a,b,c;
static void fixture(void){
    memcpy(rom+0x00cc75u,somg_turbo_bank_code,sizeof(somg_turbo_bank_code));
    memset(rom+0x0d0004u,0xff,2048u);
    memset(rom+somg_at(0xc8,SNT_HEADER),0xff,SOMG_HEADER_LEN-SOMG_HEADER_SLOT*SNT_SLOT);
    memset(rom+somg_at(0xc8,SNT_PLIST),0xff,SOMG_PLIST_LEN-SOMG_PLIST_SLOT*SNT_SLOT);
    memset(rom+somg_at(0xc8,SNT_EVENTS),0xff,SOMG_EVENTS_LEN-SOMG_EVENTS_SLOT*SNT_SLOT);
    /* A synthetic map, with repeated open street pairs and solid squares. */
    for(unsigned k=0;k<192u;k++)rom[somg_at(0xcb,0x0400u+k)]=(uint8_t)k;
    rom[somg_at(0xcb,4u)]=8u;
    for(unsigned y=0;y<SOMG_H;y++)for(unsigned x=0;x<SOMG_W;x++)
        source[y*SOMG_W+x]=(uint8_t)((!x||!y||x==SOMG_W-1u||y==SOMG_H-1u||(x%9u==0u&&y%8u==0u))?1u:((x+y)%3u?0u:2u));
    const unsigned p0=0x388u,p1=0x389u;
    somg_put(rom,0x0d0004u+2u*p0,0x1000u);somg_put(rom,0x0d0004u+2u*p1,0x2000u);
    CHECK(somg_encode(source,SOMG_W,SOMG_H,rom+0x2d1000u,4096u)>0);
    memset(source,0,sizeof(source));
    CHECK(somg_encode(source,SOMG_W,SOMG_H,rom+0x2d2000u,4096u)>0);
    const unsigned tab[3]={0x7000u,0x5000u,0x4000u},starts[3]={SNT_HEADER,SNT_PLIST,SNT_EVENTS};
    for(unsigned t=0;t<3u;t++){
        for(unsigned map=0;map<=511u;map++)somg_put(rom,somg_at(0xc8,tab[t]+2u*map),0x6000u);
        for(unsigned map=500u;map<=SNT_MAP;map++)somg_put(rom,somg_at(0xc8,tab[t]+2u*map),starts[t]);
    }
    somg_put(rom,somg_at(0xc8,0x7000u+20u),0x9000u);
    somg_put(rom,somg_at(0xc8,0x7000u+22u),0x9008u);
    somg_put(rom,somg_at(0xc8,0x5000u+20u),0x6000u);
    somg_put(rom,somg_at(0xc8,0x5000u+22u),0x600cu);
    for(unsigned i=0;i<2u;i++){
        uint8_t *p=rom+somg_at(0xc8,0x6000u+6u*i);unsigned pid=p0+i;
        p[0]=i?0xffu:0xfeu;p[1]=0;p[2]=0x0fu;p[3]=(uint8_t)pid;p[4]=(uint8_t)((pid>>8)&1u);p[5]=(uint8_t)((pid>>9)&1u);
    }
    rom[SOM_CLONE_NOOP_PTR]=0x40u;rom[SOM_CLONE_NOOP_PTR+1]=0x76u;rom[SOM_CLONE_NOOP_PTR+2]=0xe3u;
    somg_put(rom,somg_at(0xc8,0x3000u+4u*SOMG_ARRIVAL),SOMG_TEMPLATE|(21u<<9));
    rom[somg_at(0xc8,0x3000u+4u*SOMG_ARRIVAL+2u)]=74u;
    rom[somg_at(0xc8,0x3000u+4u*SOMG_ARRIVAL+3u)]=3u;
}
int main(void){
    fixture();
    /* A real map census: same-sprite residents on separate tiles count,
     * inactive flag variants, no-event scenery and duplicate records do not. */
    {
        const uint8_t records[][8]={
            {0x10,0x05,0x81,0x82,0,0x80,0x11,0x41},
            {0x10,0x05,0x83,0x84,0,0x80,0x12,0x41},
            {0x10,0x05,0x83,0x84,0,0x80,0x12,0x41},
            {0x10,0x46,5,6,0,0x91,0x12,0x41},
            {0x10,0x05,7,8,0,0xec,0,0},
            {0x10,0x05,9,10,0,0x99,0x14,0x41}
        };
        uint8_t flags[256]={0};flags[0x10]=3;
        SntResident roster[SNT_MAX]={{0x80}};
        memcpy(rom+somg_at(0xc8,0x9008u),records,sizeof(records));
        somg_put(rom,somg_at(0xc8,0x7000u+22u),0x9008u+sizeof(records));
        CHECK(snt_complete_roster(rom,sizeof(rom),10u,flags,roster,1u)==3u);
        CHECK(roster[0].kind==0x80&&roster[1].kind==0x80&&roster[2].kind==0x99);
        flags[0x10]=5;CHECK(snt_complete_roster(rom,sizeof(rom),10u,flags,roster,0u)==4u);
    }
    const SntResident r[SNT_MAX]={{0x80},{0x86},{0x90},{0x99},{0xa0},{0xb0},{0xb1},{0xc1},{0xd1}};
    CHECK(SNT_MAX==9u);
    CHECK(snt_space(rom,sizeof(rom),0));
    CHECK(snt_generate(rom,sizeof(rom),10u,r,5u,123u,&a));
    CHECK(snt_generate(rom,sizeof(rom),10u,r,5u,123u,&b));
    CHECK(snt_generate(rom,sizeof(rom),10u,r,SNT_MAX,456u,&c));
    CHECK(a.count==5u&&c.count==SNT_MAX&&a.len1&&a.len2);
    CHECK(!memcmp(&a,&b,sizeof(a)));
    CHECK(!snt_generate(rom,sizeof(rom),10u,r,SNT_MAX+1u,123u,&b));
    if(fails)return 1;
    memcpy(before,rom,sizeof(rom));
    snt_install(rom,&a);
    CHECK(snt_space(rom,sizeof(rom),1));
    CHECK(!snt_space(rom,sizeof(rom),0));
    unsigned w1,h1,w2,h2;
    CHECK(somg_decode_map(rom,sizeof(rom),SNT_MAP,mem,&w1,&h1,&w2,&h2));
    CHECK(w1==SOMG_W&&h1==SOMG_H&&w2==SOMG_W&&h2==SOMG_H);
    for(unsigned i=0;i<SOMG_CELLS;i++){
        CHECK(mem[(i/SOMG_W)*128u+i%SOMG_W]==a.layer[0][i]);
        CHECK(mem[0x4000u+(i/SOMG_W)*128u+i%SOMG_W]==a.layer[1][i]);
    }
    const uint8_t *h=somg_header(rom,SNT_MAP);CHECK(h!=NULL);
    if(h)for(unsigned i=0;i<a.count;i++){
        CHECK(h[8u+i*8u+5u]==r[i].kind);
        CHECK(somg_w(h,8u+i*8u+6u)==SOM_CLONE_NOOP);
        CHECK(!memcmp(h+8u+i*8u,a.records[i],8u));
    }
    CHECK(!memcmp(rom+somg_at(0xc8,SOMG_HEADER_AT),before+somg_at(0xc8,SOMG_HEADER_AT),SOMG_HEADER_SLOT*SOMG_SLOTS));
    CHECK(!memcmp(rom+somg_at(0xc8,SOMG_EVENTS_AT),before+somg_at(0xc8,SOMG_EVENTS_AT),SOMG_EVENTS_SLOT*SOMG_SLOTS));
    CHECK(!memcmp(rom+somg_at(0xc8,SOMG_PLIST_AT),before+somg_at(0xc8,SOMG_PLIST_AT),SOMG_PLIST_SLOT*SOMG_SLOTS));
    CHECK(!memcmp(rom+somg_slot_pieces(2u),before+somg_slot_pieces(2u),3u*SOMG_PIECES_LEN));
    CHECK(!memcmp(rom+somg_at(0xc8,0x7000u),before+somg_at(0xc8,0x7000u),2u*(SNT_MAP+1u)));
    snt_install(rom,&c);
    CHECK(snt_space(rom,sizeof(rom),1));
    CHECK(somg_w(rom,somg_at(0xc8,0x7000u+2u*(SNT_MAP+1u)))==SNT_HEADER+8u+8u*SNT_MAX);
    /* The city can also reserve its own slot when Luka's region is off. */
    memcpy(rom,before,sizeof(rom));
    const unsigned tabs[3]={0x7000u,0x5000u,0x4000u};
    for(unsigned t=0;t<3u;t++)for(unsigned map=500u;map<=SNT_MAP;map++)
        somg_put(rom,somg_at(0xc8,tabs[t]+2u*map),0x6000u);
    CHECK(snt_space(rom,sizeof(rom),0));
    snt_install(rom,&a);
    CHECK(snt_space(rom,sizeof(rom),1));
    CHECK(somg_decode_map(rom,sizeof(rom),SNT_MAP,mem,&w1,&h1,&w2,&h2));
    memcpy(rom,before,sizeof(rom));rom[somg_slot_pieces(SNT_SLOT)]=1;
    CHECK(!snt_space(rom,sizeof(rom),0));
    const char *path=getenv("SOM_ROM");
    if(path){
        FILE *f=fopen(path,"rb");size_t len=f?fread(rom,1,sizeof(rom),f):0;if(f)fclose(f);
        CHECK(len==sizeof(rom)&&snt_space(rom,len,0));
        if(len==sizeof(rom)){
            uint8_t flags[256]={0};flags[0x10]=3u;
            SntResident roster[SNT_MAX];
            unsigned n=snt_complete_roster(rom,len,131u,flags,roster,0u);
            CHECK(n>=4u&&n<=SNT_MAX);
            if(n>=4u&&n<=SNT_MAX){
                for(unsigned seed=1u;seed<=8u;seed++)
                    CHECK(snt_generate(rom,len,131u,roster,n,seed,&a));
                if(a.count==n){
                    snt_install(rom,&a);
                    CHECK(snt_space(rom,len,1));
                    CHECK(somg_decode_map(rom,len,SNT_MAP,mem,&w1,&h1,&w2,&h2));
                    CHECK(w1==SOMG_W&&h1==SOMG_H&&w2==SOMG_W&&h2==SOMG_H);
                }
            }
            printf("real-ROM Potos resident census: %u; checked 8 native WFC seeds\n",n);
        }
    }
    printf("native town checks: %s\n",fails?"FAILED":"passed");
    return fails!=0;
}
