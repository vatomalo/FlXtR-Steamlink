#define SOM_DEFAULT_SERVER "10.0.0.35:30936"
/* Playing together: the codec, the connection (direct and through the real
 * relay), the page. Two whole games: tools/som_headless/online_pair.py. */
#define _GNU_SOURCE
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <sys/wait.h>
#include <time.h>
enum { RETRO_DEVICE_ID_JOYPAD_B=0,RETRO_DEVICE_ID_JOYPAD_UP=4,RETRO_DEVICE_ID_JOYPAD_DOWN=5,RETRO_DEVICE_ID_JOYPAD_LEFT=6,RETRO_DEVICE_ID_JOYPAD_RIGHT=7,RETRO_DEVICE_ID_JOYPAD_A=8 };
#include "../src/som_online_codec.h"
#include "../src/som_online_link.h"
#include "../src/som_online_menu.h"
#define P(n) (uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_##n)
static uint64_t ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;}
static uint32_t seed=1;static uint32_t rnd(void){seed=seed*1664525u+1013904223u;return seed>>8;}
static SonPicture a,b;static uint8_t bytes[SON_VIDEO_MAX];static uint16_t world[1024*512],shot[SON_MAX_W*SON_MAX_H];
static void view(int cx,int cy,unsigned w,unsigned h){for(unsigned y=0;y<h;y++)memcpy(shot+y*w,world+(size_t)(cy+(int)y)*1024u+cx,w*2u);}
static void codec(void){
    for(unsigned y=0;y<512u;y++)for(unsigned x=0;x<1024u;x++)world[y*1024u+x]=(uint16_t)((x/16u*7919u^y/16u*104729u)+((x^y)&3u)*0x0841u);
    son_reset(&a);son_reset(&b);size_t walk=0,first=0;
    for(unsigned f=0;f<60u;f++){                                           /* a camera that walks, a panel that stays */
        view(100+(int)f*2,60+(int)f,256,224);
        for(unsigned y=200;y<224u;y++)for(unsigned x=0;x<256u;x++)shot[y*256u+x]=(uint16_t)(x*3u);
        assert(son_take(&a,shot,256,224,512,2));const size_t n=son_encode(&a,bytes,sizeof(bytes));
        assert(n&&son_decode(&b,bytes,n)&&!memcmp(a.last,b.last,256u*224u*2u));
        if(f)walk+=n;else first=n;
    }
    printf("codec: first %zu bytes, walking %zu each\n",first,walk/59u);assert(walk/59u<9000u);
    view(300,100,512,448>400?400:448);assert(son_take(&a,shot,512,400,1024,2));{const size_t n=son_encode(&a,bytes,sizeof(bytes));assert(n&&son_decode(&b,bytes,n)&&b.w==512u&&b.h==400u);}
    for(unsigned i=0;i<256u*224u;i++)shot[i]=(uint16_t)rnd();                /* noise: the largest there is */
    assert(son_take(&a,shot,256,224,512,2));{const size_t n=son_encode(&a,bytes,sizeof(bytes));assert(n&&son_decode(&b,bytes,n)&&!memcmp(shot,b.last,256u*224u*2u));}
    static uint32_t wide[1280*720];for(unsigned i=0;i<1280u*720u;i++)wide[i]=0xFF8040u;  /* the TV's own size */
    assert(son_take(&a,wide,1280,720,5120,1)&&a.w<=SON_MAX_W&&a.h<=SON_MAX_H&&a.now[0]==0xFC08u);
    {const size_t n=son_encode(&a,bytes,sizeof(bytes));assert(n&&n<8000u&&son_decode(&b,bytes,n));}
    {const size_t n=son_encode(&a,bytes,sizeof(bytes));assert(n&&n<60u&&son_decode(&b,bytes,n));}         /* a picture that stands costs nothing */
    for(unsigned k=0;k<200000u;k++){                                       /* a broken or hostile host: refused, never past an end */
        const size_t n=8u+rnd()%600u;uint8_t *exact=malloc(n);assert(exact);
        for(size_t i=0;i<n;i++)exact[i]=(uint8_t)rnd();
        exact[0]=1;exact[1]=(uint8_t)(rnd()%70u);exact[2]=(uint8_t)(rnd()%70u);(void)son_decode(&b,exact,n);free(exact);
    }
    static int16_t in[1068],out[1068];SonSound s;memset(&s,0,sizeof(s));uint8_t pack[600];double err=0,all=0;
    for(unsigned f=0;f<30u;f++){
        for(unsigned i=0;i<534u;i++){const int k=(int)((f*534u+i)%160u),v=(k<80?k:160-k)*400-16000;in[i*2u]=(int16_t)v;in[i*2u+1u]=(int16_t)-v;}
        const size_t n=son_sound_pack(&s,in,534,pack);assert(n==540u&&son_sound_unpack(pack,n,out,534)==534u);
        if(f)for(unsigned i=0;i<1068u;i++){const double d=in[i]-out[i];err+=d*d;all+=(double)in[i]*in[i];}
    }
    printf("sound: error %.4f of the power\n",err/all);assert(err<all*.05&&!son_sound_unpack(pack,540,out,533));
}
static SonLink h,g;
static void until(int want_h,int want_g,int ms_max){
    const uint64_t t=ms();
    while((h.stage!=want_h||g.stage!=want_g)&&ms()-t<(uint64_t)ms_max){son_tick(&h,ms());son_tick(&g,ms());struct timespec z={0,1000000};nanosleep(&z,NULL);}
    if(h.stage!=want_h||g.stage!=want_g){fprintf(stderr,"host %d (%s) guest %d (%s)\n",h.stage,h.why,g.stage,g.why);assert(0);}
}
static void talk(void){
    static uint8_t big[300000];for(size_t i=0;i<sizeof(big);i++)big[i]=(uint8_t)(i*7u);
    unsigned got=0;const uint8_t *p;size_t n;unsigned k;
    assert(son_say(&h,SON_M_VIDEO,big,sizeof(big),ms())&&son_say(&h,SON_M_SOUND,"abc",3,ms())&&son_say(&g,SON_M_PAD,"\1\2",2,ms()));
    for(unsigned t=0;t<4000u&&got!=7u;t++){
        son_tick(&h,ms());son_tick(&g,ms());
        while((k=son_hear(&g,&p,&n,ms()))!=0u){if(k==SON_M_VIDEO&&n==sizeof(big)&&!memcmp(p,big,n))got|=1u;if(k==SON_M_SOUND&&n==3u&&(got&1u))got|=2u;son_heard(&g,n);}
        while((k=son_hear(&h,&p,&n,ms()))!=0u){if(k==SON_M_PAD&&p[1]==2u)got|=4u;son_heard(&h,n);}
        struct timespec z={0,1000000};nanosleep(&z,NULL);
    }
    assert(got==7u);
}
static void links(void){
    uint32_t ip;uint16_t port;h.door=h.line=g.door=g.line=FLXTR_INVALID_SOCKET;
    assert(son_address("127.0.0.1",9,&ip,&port)&&ip==0x7F000001u&&port==9u&&son_address("10.0.0.1:77",9,&ip,&port)&&port==77u&&!son_address("10.0.0.1:x",9,&ip,&port)&&!son_address("",9,&ip,&port));
    assert(son_near(0x64450751u)&&son_near(0x0A030023u)&&son_near(0x7F000001u)&&!son_near(0x08080808u)&&!son_near(0x64800001u));
    const uint16_t own=(uint16_t)(20000u+(unsigned)getpid()%20000u),relay=(uint16_t)(own+1u);
    assert(son_listen(&h,own,ms()));
    for(unsigned round=0;round<2u;round++){                                /* a guest goes, the next may come */
        assert(son_call(&g,0x7F000001u,own,NULL,0,0,ms()));until(SON_ON,SON_ON,3000);talk();
        son_bye(&g);until(SON_WAITING,SON_OFF,3000);
    }
    son_close(&h);
    assert(son_call(&g,0x7F000001u,own,NULL,0,0,ms())||g.stage==SON_FAILED);until(SON_OFF,SON_FAILED,3000);
    char text[8];snprintf(text,sizeof(text),"%u",(unsigned)relay);const pid_t pid=fork();assert(pid>=0);
    if(!pid){execlp("python3","python3","tools/som_relay.py","--listen","127.0.0.1","--port",text,(char*)NULL);_exit(9);}
    int up=0;
    for(unsigned t=0;t<200u&&!up;t++){                                     /* until it listens */
        struct timespec z={0,50000000};nanosleep(&z,NULL);
        (void)son_call(&h,0x7F000001u,relay,"",1,0,ms());
        for(unsigned i=0;i<40u&&h.stage!=SON_FAILED&&!(h.stage==SON_ROOM&&h.room[0]);i++){son_tick(&h,ms());struct timespec y={0,2000000};nanosleep(&y,NULL);}
        up=h.stage==SON_ROOM&&strlen(h.room)==6u;
    }
    assert(up);
    (void)son_call(&g,0x7F000001u,relay,"AAAAAA",0,0,ms());until(SON_ROOM,SON_FAILED,3000);assert(!strcmp(g.why,"No such room"));
    (void)son_call(&g,0x7F000001u,relay,h.room,0,0,ms());until(SON_ON,SON_ON,3000);talk();
    son_bye(&g);until(SON_FAILED,SON_OFF,3000);son_close(&h);
    kill(pid,SIGTERM);assert(waitpid(pid,NULL,0)==pid);
}
static void page(void){
    SonMenu m;char out[33];son_menu_init(&m);m.open=1;
    assert(son_menu_read(&m,"address=100.64.1.2\nserver=10.0.0.35:30936\n")==2&&!strcmp(m.server,"010.000.000.035:30936")&&!son_menu_wide("300.1.1.1",m.code,7,0));
    {SonMenu d;son_menu_init(&d);assert(!strcmp(d.server,"010.000.000.035:30936"));                    /* the build's own server */
     (void)son_menu_read(&d,"address=\nserver=0.0.0.0:43936\n");assert(!strcmp(d.server,"010.000.000.035:30936"));   /* never set is not a choice */
     (void)son_menu_read(&d,"server=10.0.0.9:5\n");assert(!strcmp(d.server,"010.000.000.009:00005"));}
    assert(son_menu_press(&m,P(B),0)==SON_P_HOST&&son_menu_press(&m,P(B),1)==SON_P_STOP);
    m.row=SON_R_ADDRESS;assert(!son_menu_press(&m,P(B),0)&&m.edit&&!son_menu_press(&m,P(UP),0)&&m.address[0]=='2'&&!son_menu_press(&m,P(LEFT),0)&&m.at==14u);
    for(unsigned i=0;i<20u;i++){(void)son_menu_press(&m,P(RIGHT),0);assert(m.address[m.at]!='.');}
    assert(son_menu_press(&m,P(A),0)==SON_P_SAVE&&!m.edit&&m.open);
    m.row=SON_R_CODE;(void)son_menu_press(&m,P(B),0);(void)son_menu_press(&m,P(DOWN),0);assert(m.code[0]=='Z');(void)son_menu_press(&m,P(UP),0);assert(m.code[0]=='A');(void)son_menu_press(&m,P(A),0);
    for(unsigned r=0;r<SON_ROWS;r++)for(unsigned e=0;e<2u;e++){m.row=(uint8_t)r;m.edit=(uint8_t)e;m.at=0;
        for(unsigned l=0;l<SON_LINES;l++)assert(son_menu_line(&m,e?"":"Room ABCDEF, waiting","100.100.100.100","connected",l,out)&&strlen(out)<=32u);}
    assert(son_menu_press(&m,0,0)==SON_P_NONE);m.edit=0;assert(son_menu_press(&m,P(A),0)==SON_P_CLOSED&&!m.open);
}
int main(void){codec();page();links();puts("PASS: playing together");return 0;}
