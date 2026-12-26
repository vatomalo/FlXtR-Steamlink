/* Neko's night work (src/som_spy.h). With a ROM: a contract in every land. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/som_spy.h"
static uint8_t rom[0x600000];
static uint16_t scratch[SOMG_CELLS];
static void open_ground(SntTown *t){
    memset(t,0,sizeof(*t));
    for(unsigned y=2;y<SOMG_H-1u;y++)for(unsigned x=2;x<SOMG_W-2u;x++)t->floor[(y*SOMG_W+x)>>3]|=(uint8_t)(1u<<((y*SOMG_W+x)&7u));
}
static void wall(SntTown *t,unsigned x,unsigned y){t->floor[(y*SOMG_W+x)>>3]&=(uint8_t)~(1u<<((y*SOMG_W+x)&7u));}
/* The rounds of a drawn contract: always on the floor, always in motion. */
static void rounds(SpyJob *j,const SntTown *t){
    for(unsigned k=0;k<j->n;k++){
        SpyGuard *g=&j->g[k];unsigned ends=0,leg=g->leg;
        assert(j->far[g->post[0][1]*SOMG_W+g->post[0][0]]>=12u&&j->far[g->post[1][1]*SOMG_W+g->post[1][0]]>=9u);
        for(uint32_t f=0;f<4000u;f++){
            const int x=g->x,y=g->y;spy_walk(g,t,f,scratch);
            assert(abs(g->x-x)+abs(g->y-y)<=1&&snt_floor(t,g->x/16,g->y/16));
            ends+=leg!=g->leg;leg=g->leg;
        }
        assert(ends>=2u);
    }
}
int main(int argc,char **argv){
    /* what he wears is heard: plate further than cloth */
    {const int plain=spy_loud(SPY_RUNS);spy_ears=147;assert(spy_loud(SPY_RUNS)>plain);spy_ears=75;assert(spy_loud(SPY_RUNS)<plain&&!spy_loud(SPY_STILL));spy_ears=100;assert(spy_loud(SPY_RUNS)==plain);}
    static SntTown t;open_ground(&t);
    /* eyes: ahead, not behind; farther in the light; never through a wall */
    SpyGuard g;memset(&g,0,sizeof(g));g.x=16*15+8;g.y=16*20+8;g.dir=SPY_RIGHT;
    assert(spy_sees(&g,&t,g.x+48,g.y,64u)&&!spy_sees(&g,&t,g.x-30,g.y,256u)&&!spy_sees(&g,&t,g.x+10,g.y+60,256u));
    assert(!spy_sees(&g,&t,g.x+80,g.y,40u)&&spy_sees(&g,&t,g.x+80,g.y,256u));
    {SntTown w=t;wall(&w,17,20);assert(!spy_sees(&g,&w,g.x+48,g.y,256u));}
    for(unsigned l=0;l<256u;l++)assert(spy_sight(l)<=spy_sight(l+1u));
    /* someone in plain view is known soon, not at once: a glance is forgiven */
    unsigned frames=0,wondered=0;
    for(;;frames++){const unsigned s=spy_sense(&g,&t,g.x+44,g.y,90u,SPY_WALKS,NULL);wondered|=s==SPY_WONDER;if(s==SPY_ALERT)break;assert(frames<600u);}
    assert(wondered&&frames>30u&&frames<120u);
    /* out of sight it gives up, searches, goes back to its round */
    unsigned searched=0,calm=0;
    for(unsigned i=0;i<3000u&&!calm;i++){
        const unsigned s=spy_sense(&g,&t,g.x-200,g.y,90u,SPY_STILL,NULL);searched|=s==SPY_SEARCH;calm=s==SPY_CALM;
        spy_walk(&g,&t,i,scratch);
    }
    assert(searched&&calm&&!g.left);
    /* ears: a walker behind can get there, a runner is noticed, and hearing alone never raises an alarm */
    for(unsigned pace=SPY_WALKS;pace<=SPY_RUNS;pace++){
        memset(&g,0,sizeof(g));g.x=16*15+8;g.y=16*20+8;g.dir=SPY_RIGHT;unsigned at=0;
        for(unsigned i=1;i<=60u&&!at;i++)if(spy_sense(&g,&t,g.x-80+(int)i,g.y,90u,pace,NULL)==SPY_WONDER)at=i;
        assert(pace==SPY_RUNS?at>0u:!at);
        for(unsigned i=0;i<900u;i++){g.dir=SPY_RIGHT;assert(spy_sense(&g,&t,g.x-20,g.y,90u,pace,NULL)!=SPY_ALERT);}
    }
    /* the blow: from behind, close, on one who does not know */
    memset(&g,0,sizeof(g));g.x=200;g.y=200;g.dir=SPY_UP;
    assert(spy_silent(&g,200,224,90u)&&!spy_silent(&g,200,176,90u)&&!spy_silent(&g,200,290,90u));
    g.state=SPY_ALERT;assert(!spy_silent(&g,200,224,90u));
    /* a cry brings who is near, not the fallen */
    memset(&g,0,sizeof(g));g.x=200;g.y=200;assert(spy_hears_cry(&g,260,200,SPY_CRY_HEARD)&&g.state==SPY_SEARCH);
    g.state=SPY_CALM;assert(!spy_hears_cry(&g,900,200,SPY_CRY_HEARD));g.state=SPY_DOWN;assert(!spy_hears_cry(&g,210,200,SPY_CRY_HEARD));
    for(uint32_t n=0;n<200u;n++){
        SpyJob j,same;
        assert(spy_draw(&j,&t,n*77u,n,3u)&&spy_draw(&same,&t,n*77u,n,3u)&&!memcmp(&j,&same,sizeof(j)));
        assert(j.n>=3u&&j.n<=SPY_GUARDS&&j.n<=spy_guards(n)&&(j.kind==SPY_CAPTAIN)==(j.captain!=SPY_NOBODY));
        for(unsigned k=0;k<j.n;k++)for(unsigned o=0;o<k;o++)assert(abs(j.g[k].post[0][0]-j.g[o].post[0][0])+abs(j.g[k].post[0][1]-j.g[o].post[0][1])>=5);
        unsigned archers=0;for(unsigned k=0;k<j.n;k++){archers+=j.g[k].species==0x03u;assert(j.g[k].species!=0x0Bu);}
        assert(3u*archers<=j.n+2u);
        if(n<20u)rounds(&j,&t);
        const SpyJob was=j;const unsigned sent=spy_stir(&j,&t);unsigned moved=0;
        for(unsigned k=0;k<j.n;k++){const int m=memcmp(was.g[k].post,j.g[k].post,sizeof(j.g[k].post))!=0;moved+=(unsigned)m;assert(j.g[k].x==was.g[k].x&&j.g[k].y==was.g[k].y&&!(m&&k==j.captain));}
        assert(sent&&sent<=(n>=3u?2u:1u)&&moved<=sent);
        if(n<20u)rounds(&j,&t);
    }
    /* the mark: silence pays, noise costs; paid once */
    SpyJob j;memset(&j,0,sizeof(j));j.ready=1;assert(spy_rank(&j)==SPY_MASTER);j.silent=1;assert(spy_rank(&j)==SPY_GRAND);j.number=5;assert(spy_rank(&j)==SPY_MASTER);j.silent=2;assert(spy_rank(&j)==SPY_GRAND);j.number=0;const unsigned best=spy_pay(&j);
    j.alarms=1;assert(spy_rank(&j)<SPY_GRAND&&spy_pay(&j)<best);j.alarms=5;assert(spy_rank(&j)==SPY_THUG&&spy_pay(&j));
    SpyRecord r,b;memset(&r,0,sizeof(r));char text[400];
    j.ready=0;assert(!spy_settle(&r,&j)&&!r.done);j.ready=1;assert(spy_settle(&r,&j)&&!spy_settle(&r,&j)&&r.done==1u&&r.next==1u);
    assert(spy_write(&r,text,sizeof(text))&&spy_read(&b,text)&&!memcmp(&r,&b,sizeof(r)));
    for(size_t cut=0;cut+2u<strlen(text);cut++){char u[400];memcpy(u,text,cut);u[cut]=0;assert(!spy_read(&b,u));}
    if(argc>1){
        FILE *f=fopen(argv[1],"rb");assert(f);const size_t n=fread(rom,1,sizeof(rom),f)-0x400000u;fclose(f);assert(n==0||n==512u);
        const uint8_t *gm=rom+n;unsigned bad=0;
        for(unsigned i=0;i<SBIO_COUNT;i++){
            fflush(stdout);if(fork())continue;
            unsigned made=0,least=99,cross=0,stirred=0;const SntResident res[1]={{0}};
            for(uint32_t s=0;s<8u;s++){
                SntReport rep={0};static SntTown p;
                if(!sbio_make(gm,0x400000u,i,som_biomes[i].sample[0],SEX_ROOMS,res,1u,spy_seed(5u,s),&p,&rep))continue;
                if(!spy_draw(&j,&p,5u,s,i))continue;
                made++;if(j.n<least)least=j.n;
                rounds(&j,&p);
                for(unsigned k=1;k<3u;k++){unsigned on=0;for(unsigned e=0;e<2u;e++)on+=j.far[j.g[k].post[e][1]*SOMG_W+j.g[k].post[e][0]]<j.far[j.scroll[1]*SOMG_W+j.scroll[0]];cross+=on==2u;}
                stirred+=spy_stir(&j,&p)>0u;rounds(&j,&p);
            }
            printf("%-9s: %u of 8 contracts, %u guards or more, %u changed the watch, %u ends before the prize\n",som_biomes[i].name,made,least,stirred,cross);fflush(stdout);_exit(made<5u);
        }
        for(int st;wait(&st)>0;)bad+=st!=0;
        printf("%u of %u lands hold too few contracts\n",bad,(unsigned)SBIO_COUNT);
    }
    puts("PASS spy: eyes, ears, the blow, rounds, marks, record");
    return 0;
}
