/* som_state_sections.h: the save-state container (layout 2), the legacy
 * layout finder (layout 1), and the story progress codec of som_saga.h.
 * Malformed frames (size, checksum, version, unknown tag, cut short), a
 * repeated parse, an interrupted write, and legacy states found as the
 * proxy found them before A4.3. */
#include <stdio.h>
#include <stdlib.h>
#include "../src/som_state_sections.h"
#include "../src/som_saga.h"

static int fails;
#define CHECK(c,...) do{if(!(c)){fails++;fprintf(stderr,"FAIL %s:%d: ",__FILE__,__LINE__);fprintf(stderr,__VA_ARGS__);fputc('\n',stderr);}}while(0)

enum {A,B,C,N};
static const SomStateSectionDef defs[N]={
    {"AAAA","alpha",1,1,64},
    {"BBBB","beta",2,3,300},
    {"CCCC","gamma",1,1,32},
};
enum {CORE=40};

/* core bytes, then a container holding the given sections */
static size_t build(uint8_t *buf,size_t cap,int with_c,const char *extra_tag){
    for(unsigned i=0;i<CORE;i++)buf[i]=(uint8_t)(0xA0+i);
    SomStateWriter w;
    if(!som_ss_begin(&w,buf+CORE,cap-CORE))return 0;
    size_t room;uint8_t *p=som_ss_payload(&w,&room);
    memset(p,0x11,50);som_ss_close(&w,"AAAA",1,50);
    if(extra_tag){p=som_ss_payload(&w,&room);memset(p,0x77,9);som_ss_close(&w,extra_tag,1,9);}
    p=som_ss_payload(&w,&room);
    for(unsigned i=0;i<200;i++)p[i]=(uint8_t)i;
    som_ss_close(&w,"BBBB",3,200);
    if(with_c){p=som_ss_payload(&w,&room);memset(p,0x33,32);som_ss_close(&w,"CCCC",1,32);}
    return CORE+som_ss_finish(&w);
}
static uint8_t *frame_of(uint8_t *buf,const SomStateLayout *l,unsigned d){return buf+l->s[d].at-SOM_SS_FRAME;}

static void legacy(void){
    /* layout 1 with small sizes: prog 24, env 20, world, generals, region tail */
    const SomStateLegacy lg={24,20,"SOMWRLD4","SOMGENS3","SOMMAPG1",64,1,1,0,1,2,3,4};
    static uint8_t buf[4096];
    SomStateLayout l;
    const size_t core=CORE,base=core+24;
    memset(buf,0,sizeof(buf));
    /* core + progression only */
    CHECK(som_ss_parse_legacy(buf,base,core,&lg,&l)==SOM_SS_LEGACY&&l.s[0].status==SOM_SS_OK&&!l.s[1].status&&!l.s[2].status,"prog only");
    /* core only: not the legacy shape (the proxy's older-state path) */
    CHECK(som_ss_parse_legacy(buf,core,core,&lg,&l)==SOM_SS_NONE,"core only");
    /* + environment */
    CHECK(som_ss_parse_legacy(buf,base+20,core,&lg,&l)==SOM_SS_LEGACY&&l.s[1].status==SOM_SS_OK&&l.s[1].at==base,"env");
    /* odd trailing bytes: not legacy */
    CHECK(som_ss_parse_legacy(buf,base+7,core,&lg,&l)==SOM_SS_NONE,"odd size");
    /* + environment + world (text 100) + generals on the next 256 step + region */
    size_t w=base+20;
    memcpy(buf+w,"SOMWRLD4",8);som_ss_put32(buf+w+8,100);memset(buf+w+12,'w',100);
    const size_t g=w+256;
    memcpy(buf+g,"SOMGENS3",8);som_ss_put32(buf+g+8,30);memset(buf+g+12,'g',30);
    size_t size=g+256;
    uint8_t *t=buf+size;memcpy(t,"SOMMAPG1",8);som_ss_put32(t+8,1);som_ss_put32(t+60,som_ss_fnv(t,60));
    size+=64;
    CHECK(som_ss_parse_legacy(buf,size,core,&lg,&l)==SOM_SS_LEGACY,"full legacy");
    CHECK(l.s[1].status==SOM_SS_OK&&l.s[2].status==SOM_SS_OK&&l.s[2].at==w+12&&l.s[2].len==100,"legacy world %u",l.s[2].status);
    CHECK(l.s[3].status==SOM_SS_OK&&l.s[3].at==g+12&&l.s[3].len==30,"legacy generals");
    CHECK(l.s[4].status==SOM_SS_OK&&l.s[4].at==size-64&&l.s[4].version==1,"legacy region");
    /* a damaged region tail is no tail: the region is absent, the rest as before */
    t[20]^=1;
    CHECK(som_ss_parse_legacy(buf,size,core,&lg,&l)==SOM_SS_LEGACY&&!l.s[4].status&&l.s[2].status==SOM_SS_OK&&
          l.s[3].status==SOM_SS_OK,"bad tail");
    t[20]^=1;
    /* a region version the reader does not know is no tail either */
    som_ss_put32(t+8,2);som_ss_put32(t+60,som_ss_fnv(t,60));
    CHECK(som_ss_parse_legacy(buf,size,core,&lg,&l)==SOM_SS_LEGACY&&!l.s[4].status,"tail version");
    som_ss_put32(t+8,1);som_ss_put32(t+60,som_ss_fnv(t,60));
    /* a world length past the end */
    som_ss_put32(buf+w+8,100000);
    CHECK(som_ss_parse_legacy(buf,size,core,&lg,&l)==SOM_SS_LEGACY&&l.s[2].status==SOM_SS_BAD_SIZE&&!l.s[3].status,"world size");
    som_ss_put32(buf+w+8,100);
    /* a generals length past the end */
    som_ss_put32(buf+g+8,5000);
    CHECK(som_ss_parse_legacy(buf,size,core,&lg,&l)==SOM_SS_LEGACY&&l.s[2].status==SOM_SS_OK&&l.s[3].status==SOM_SS_BAD_SIZE,"gens size");
    som_ss_put32(buf+g+8,30);
    /* world without environment */
    memmove(buf+base,buf+w,size-w);
    CHECK(som_ss_parse_legacy(buf,size-20,core,&lg,&l)==SOM_SS_LEGACY&&!l.s[1].status&&l.s[2].at==base+12,"no env");
    /* a legacy state is never taken for a container, nor the reverse */
    CHECK(som_ss_parse(buf,size-20,core,defs,N,&l)==SOM_SS_NONE,"legacy is not a container");
}

static void saga_progress(void){
    SomSagaProgress p={0x3,0x1,0x1,0},q;
    uint8_t b[SOM_SAGA_PROGRESS_SIZE];
    CHECK(som_saga_progress_act(&p)==1&&som_saga_progress_objective(&p)==1,"act II, objective II");
    som_saga_progress_encode(&p,0x1234u,b);
    CHECK(som_saga_progress_decode(b,0x1234u,&q)==SOM_SAGA_PROGRESS_OK&&!memcmp(&p,&q,sizeof(p)),"round trip");
    CHECK(som_saga_progress_decode(b,0x1235u,&q)==SOM_SAGA_PROGRESS_OTHER,"other trip");
    b[3]^=4;CHECK(som_saga_progress_decode(b,0x1234u,&q)==SOM_SAGA_PROGRESS_BAD,"checksum");b[3]^=4;
    uint8_t z[SOM_SAGA_PROGRESS_SIZE]={0};
    CHECK(som_saga_progress_decode(z,0x1234u,&q)==SOM_SAGA_PROGRESS_NONE,"older: none");
    /* contradicting bits, even with a good checksum: done but never shown */
    SomSagaProgress bad={0x1,0,0x3,0};
    som_saga_progress_encode(&bad,7,b);
    CHECK(som_saga_progress_decode(b,7,&q)==SOM_SAGA_PROGRESS_BAD,"done not shown");
    SomSagaProgress early={0x7,0x5,0x3,1};      /* rewarded before act III is done */
    som_saga_progress_encode(&early,7,b);
    CHECK(som_saga_progress_decode(b,7,&q)==SOM_SAGA_PROGRESS_BAD,"reward before the end");
    SomSagaProgress end={0x7,0x5,0x7,1};
    som_saga_progress_encode(&end,7,b);
    CHECK(som_saga_progress_decode(b,7,&q)==SOM_SAGA_PROGRESS_OK&&q.rewarded&&som_saga_progress_act(&q)==3&&
          som_saga_progress_objective(&q)==SOM_SAGA_NO_OBJECTIVE,"the end");
}

int main(void){
    /* CRC-32 check value */
    CHECK(som_ss_crc32((const uint8_t*)"123456789",9)==0xCBF43926u,"crc32");
    static uint8_t buf[4096],copy[4096];
    SomStateLayout l,l2;
    size_t size=build(buf,sizeof(buf),1,NULL);
    CHECK(size==CORE+SOM_SS_HEADER+3*SOM_SS_FRAME+50+200+32,"size %zu",size);
    const size_t bounds[N]={64,300,32};
    CHECK(som_ss_size(bounds,N)==SOM_SS_HEADER+3*SOM_SS_FRAME+396,"bound");
    CHECK(som_ss_parse(buf,size,CORE,defs,N,&l)==SOM_SS_CONTAINER,"container");
    CHECK(l.s[A].status==SOM_SS_OK&&l.s[A].len==50&&buf[l.s[A].at]==0x11,"alpha");
    CHECK(l.s[B].status==SOM_SS_OK&&l.s[B].len==200&&l.s[B].version==3&&buf[l.s[B].at+199]==199,"beta");
    CHECK(l.s[C].status==SOM_SS_OK&&l.s[C].len==32,"gamma");
    CHECK(!l.truncated&&!l.unknown&&l.frames==3&&l.declared==3,"clean");
    /* the core's bytes are never touched by the writer */
    for(unsigned i=0;i<CORE;i++)CHECK(buf[i]==(uint8_t)(0xA0+i),"core byte %u",i);
    /* repeated parsing of the same state: the same answer, the bytes unchanged */
    memcpy(copy,buf,size);
    for(int r=0;r<3;r++){
        CHECK(som_ss_parse(buf,size,CORE,defs,N,&l2)==SOM_SS_CONTAINER&&!memcmp(&l,&l2,sizeof(l)),"repeat %d",r);
    }
    CHECK(!memcmp(copy,buf,size),"parse is read-only");
    /* zero padding after the frames (a bigger buffer than needed) */
    CHECK(som_ss_parse(buf,size+300,CORE,defs,N,&l2)==SOM_SS_CONTAINER&&!memcmp(&l,&l2,sizeof(l)),"padding");

    /* bad checksum: only that section is refused */
    buf[l.s[B].at+5]^=0x40;
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.s[B].status==SOM_SS_CHECKSUM&&l2.s[A].status==SOM_SS_OK&&l2.s[C].status==SOM_SS_OK,"checksum");
    buf[l.s[B].at+5]^=0x40;
    /* a damaged CRC field itself */
    frame_of(buf,&l,C)[12]^=1;
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.s[C].status==SOM_SS_CHECKSUM&&l2.s[B].status==SOM_SS_OK,"crc field");
    frame_of(buf,&l,C)[12]^=1;
    /* unknown version */
    som_ss_put16(frame_of(buf,&l,B)+4,9);
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.s[B].status==SOM_SS_VERSION&&l2.s[C].status==SOM_SS_OK,"version");
    som_ss_put16(frame_of(buf,&l,B)+4,1);
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.s[B].status==SOM_SS_VERSION,"version below");
    som_ss_put16(frame_of(buf,&l,B)+4,3);
    /* bad size: a payload longer than its section's bound (frame still walkable) */
    {
        static uint8_t big[4096];
        for(unsigned i=0;i<CORE;i++)big[i]=0;
        SomStateWriter w;som_ss_begin(&w,big+CORE,sizeof(big)-CORE);
        size_t room;uint8_t *p=som_ss_payload(&w,&room);memset(p,1,40);som_ss_close(&w,"CCCC",1,40);   /* bound 32 */
        p=som_ss_payload(&w,&room);memset(p,2,10);som_ss_close(&w,"AAAA",1,10);
        const size_t n=CORE+som_ss_finish(&w);
        som_ss_parse(big,n,CORE,defs,N,&l2);
        CHECK(l2.s[C].status==SOM_SS_BAD_SIZE&&l2.s[A].status==SOM_SS_OK&&l2.s[A].len==10,"bound");
        /* a length field past the end: cut short, nothing after it */
        som_ss_put32(big+CORE+SOM_SS_HEADER+8,100000);
        som_ss_parse(big,n,CORE,defs,N,&l2);
        CHECK(l2.s[C].status==SOM_SS_TRUNCATED&&l2.s[A].status==SOM_SS_ABSENT&&l2.truncated,"length past end");
    }
    /* unknown tag between known ones: skipped, the rest read */
    size=build(buf,sizeof(buf),1,"ZZZZ");
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.unknown==1&&!strcmp(l2.unknown_tag,"ZZZZ")&&l2.s[A].status==SOM_SS_OK&&l2.s[B].status==SOM_SS_OK&&
          l2.s[C].status==SOM_SS_OK&&!l2.truncated,"unknown tag");
    /* interrupted write: every cut of the buffer is safe; frames wholly before the cut stand */
    size=build(buf,sizeof(buf),1,NULL);
    som_ss_parse(buf,size,CORE,defs,N,&l);
    for(size_t cut=CORE;cut<size;cut++){
        const int k=som_ss_parse(buf,cut,CORE,defs,N,&l2);
        if(cut<CORE+SOM_SS_HEADER){CHECK(k==SOM_SS_NONE,"cut %zu: no header",cut);continue;}
        CHECK(k==SOM_SS_CONTAINER&&l2.truncated,"cut %zu: cut short",cut);
        for(unsigned d=0;d<N;d++){
            const int whole=l.s[d].at+l.s[d].len<=cut;
            CHECK(whole?l2.s[d].status==SOM_SS_OK:l2.s[d].status!=SOM_SS_OK,"cut %zu section %u: %u",cut,d,l2.s[d].status);
            if(whole)CHECK(l2.s[d].at==l.s[d].at&&l2.s[d].len==l.s[d].len,"cut %zu section %u place",cut,d);
        }
    }
    /* the trailing section cut short and then padded (a size kept, bytes lost): its CRC refuses it */
    memset(buf+l.s[C].at+10,0,22);
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.s[C].status==SOM_SS_CHECKSUM&&l2.s[A].status==SOM_SS_OK&&l2.s[B].status==SOM_SS_OK,"zeroed tail");
    /* a header declaring more frames than were written */
    size=build(buf,sizeof(buf),0,NULL);
    som_ss_put16(buf+CORE+10,3);
    som_ss_parse(buf,size,CORE,defs,N,&l2);
    CHECK(l2.truncated&&l2.frames==2&&l2.s[A].status==SOM_SS_OK&&l2.s[B].status==SOM_SS_OK&&!l2.s[C].status,"declared more");
    /* a repeated tag: the first good frame counts */
    {
        static uint8_t two[1024];
        SomStateWriter w;som_ss_begin(&w,two+CORE,sizeof(two)-CORE);
        size_t room;uint8_t *p=som_ss_payload(&w,&room);memset(p,5,8);som_ss_close(&w,"AAAA",1,8);
        p=som_ss_payload(&w,&room);memset(p,6,12);som_ss_close(&w,"AAAA",1,12);
        const size_t n=CORE+som_ss_finish(&w);
        som_ss_parse(two,n,CORE,defs,N,&l2);
        CHECK(l2.s[A].status==SOM_SS_OK&&l2.s[A].len==8,"first counts");
        two[CORE+SOM_SS_HEADER+SOM_SS_FRAME]^=1;     /* the first damaged: the second stands */
        som_ss_parse(two,n,CORE,defs,N,&l2);
        CHECK(l2.s[A].status==SOM_SS_OK&&l2.s[A].len==12,"second stands");
    }
    /* the writer refuses what does not fit, and the frames before stay valid */
    {
        static uint8_t small[CORE+SOM_SS_HEADER+SOM_SS_FRAME+20];
        SomStateWriter w;CHECK(som_ss_begin(&w,small+CORE,sizeof(small)-CORE),"begin");
        size_t room;uint8_t *p=som_ss_payload(&w,&room);
        CHECK(room==20,"room %zu",room);
        CHECK(!som_ss_close(&w,"AAAA",1,21),"too long");
        memset(p,9,20);CHECK(som_ss_close(&w,"AAAA",1,20),"fits");
        CHECK(!som_ss_payload(&w,&room)&&!room,"full");
        som_ss_finish(&w);
        som_ss_parse(small,sizeof(small),CORE,defs,N,&l2);
        CHECK(l2.s[A].status==SOM_SS_OK&&!l2.truncated,"small");
    }
    legacy();
    saga_progress();
    if(fails){fprintf(stderr,"%d failure(s)\n",fails);return 1;}
    puts("som_state_sections: ok");
    return 0;
}
