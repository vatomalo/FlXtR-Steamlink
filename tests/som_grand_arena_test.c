/* The Grand Arena's rules (src/som_grand_arena.h). With "bench": the balance
 * report. With a ROM: fair ground for a match in every land. */
#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/som_grand_arena.h"

static void bench(void){
    static const char *const c[SOM_GCLASS_COUNT]={"Warlord","Shaman","Hunter","Knight","Shadow","Monk","Mentalist"};
    unsigned bad=0;printf("win rate in %% of the row against the column (equal rating, 4000 bouts), then blows a bout\n%-10s","");
    for(unsigned b=0;b<SOM_GCLASS_COUNT;b++)printf("%10s",c[b]);
    printf("%8s%8s\n","all","blows");
    for(unsigned a=0;a<SOM_GCLASS_COUNT;a++){
        unsigned all=0,turns=0;printf("%-10s",c[a]);
        for(unsigned b=0;b<SOM_GCLASS_COUNT;b++){
            unsigned w=0;SgaSim s;
            for(unsigned k=0;k<4000u;k++){w+=(unsigned)sga_sim(a,k%SGA_TEMPERS,1200,b,k/SGA_TEMPERS%SGA_TEMPERS,1200,k*7919u+a*31u+b,&s);turns+=s.turns;}
            printf("%10u",w/40u);all+=w;if(a!=b&&(w<1200u||w>2800u))bad++;
        }
        printf("%8u%8u\n",all/(40u*SOM_GCLASS_COUNT),turns/(4000u*SOM_GCLASS_COUNT));
    }
    for(unsigned t=0;t<SGA_TEMPERS;t++){unsigned w=0;SgaSim s;
        for(unsigned k=0;k<12000u;k++)w+=(unsigned)sga_sim(k%SOM_GCLASS_COUNT,t,1200,k/7u%SOM_GCLASS_COUNT,k/49u%SGA_TEMPERS,1200,k*104729u+t,&s);
        printf("temper %-8s %u%%\n",sga_temper_names[t],w/120u);if(w<4800u||w>7200u)bad++;}
    printf("rating gap: ");
    for(int d=0;d<=400;d+=100){unsigned w=0;for(unsigned k=0;k<6000u;k++)w+=(unsigned)sga_sim(k%7u,k%6u,1200+d,k/7u%7u,k/5u%6u,1200,k*31337u,NULL);
        printf("+%d %u%% (expected %u%%)  ",d,w/60u,sga_expect(1200+d,1200)/10u);assert(abs((int)(w/60u)-(int)(sga_expect(1200+d,1200)/10u))<=9);}
    printf("\n%u matchups outside 30-70%%\n",bad);assert(!bad);
}
static void round_trip(const SgaBook *b){
    static char text[SGA_TEXT];SgaBook r;const size_t n=sga_write(b,text,sizeof(text));assert(n&&n<SGA_TEXT*3u/4u);
    assert(sga_read(&r,text)&&!memcmp(&r,b,sizeof(r)));
    const size_t body=(size_t)(strstr(text,"\nend ")-text);
    for(size_t k=0;k<=body;k+=97u){char was=text[k];text[k]^=1;assert(!sga_read(&r,text)&&r.next==1u);text[k]=was;}
    text[n/2u]=0;assert(!sga_read(&r,text));assert(!sga_read(&r,NULL)&&!sga_read(&r,""));
}
static uint8_t rom[0x600000];
int main(int argc,char **argv){
    if(argc>1&&!strcmp(argv[1],"bench")){bench();return 0;}
    SgaBook b;sga_book_new(&b);round_trip(&b);
    /* fighters: known species that swing, homes, names that fit */
    for(unsigned i=0;i<SGA_FIGHTERS;i++){
        const SgaFighterDef *f=&sga_fighters[i];
        assert(f->species<0x54u&&f->gclass<SOM_GCLASS_COUNT&&f->temper<SGA_TEMPERS&&f->home<SBIO_COUNT&&f->faction<SOM_FAC_COUNT);
        assert(strlen(f->name)<=8u&&strlen(f->title)<=24u&&(!i||f->rating>=sga_fighters[i-1].rating));
        for(unsigned j=0;j<i;j++)assert(strcmp(f->name,sga_fighters[j].name)&&f->species!=sga_fighters[j].species);
    }
    /* ratings */
    for(int d=0;d<1200;d+=7){const unsigned p=sga_expect(1000+d,1000),q=sga_expect(1000,1000+d);assert(p+q==1000u&&p>=500u&&(d<7||p>=sga_expect(993+d,1000)));}
    assert(sga_div(0)==0u&&sga_div(899)==0u&&sga_div(900)==1u&&sga_div(3000)==7u);
    for(int r=0;r<3000;r+=50)assert(sga_skill(r)>=1u&&sga_skill(r)<=5u&&sga_hp_percent(r,3)<=260u);
    /* matches */
    for(unsigned format=0;format<SGA_FORMATS;format++)for(int rating=600;rating<2200;rating+=90)for(unsigned party=1;party<=3u;party++){
        SgaMatch m,same;b.next++;b.settled=b.next-1u;
        sga_arrange(&b,&m,format,rating,party,sga_all());sga_arrange(&b,&same,format,rating,party,sga_all());assert(!memcmp(&m,&same,sizeof(m)));
        assert(m.land<SBIO_COUNT&&m.layout<SGA_TEMPLATES&&m.wins_needed>=1u&&m.heroes>=1u&&m.heroes<=3u);
        for(unsigned k=0;k<m.foes;k++){assert(m.foe[k]<SGA_FIGHTERS);for(unsigned j=0;j<k;j++)assert(m.foe[j]!=m.foe[k]);
            if(rating<1950)assert(abs(b.f[m.foe[k]].c.rating-rating)<420);
            const unsigned lv=sga_level(b.f[m.foe[k]].c.rating,rating,40);assert(lv>=34u&&lv<=48u);}
        if(format==SGA_TEAM)assert(m.foes==(party<2u?2u:party));
    }
    /* tag, war, free for all, the new records */
    {const uint8_t st[3]={1,3,3};const unsigned pc[3]={30,60,90},ok[3]={80,60,90},low[3]={30,40,45};
     assert(sga_tag_next(st,pc,3,0,0)==2&&sga_tag_next(st,ok,3,0,0)==-1&&sga_tag_next(st,low,3,0,0)==-1&&sga_tag_next(st,ok,3,0,1)==2);
     const uint8_t none[3]={1,2,2};assert(sga_tag_next(none,pc,3,0,1)==-1);}
    {SgaWar w;unsigned long n=0;int r;sga_war_begin(&w);while((r=sga_war_step(&w,1,0,++n))==SGA_WAR_ON)assert(n<2000);assert(r==SGA_WAR_WON&&w.commander==1&&n>=600);
     sga_war_begin(&w);n=0;while((r=sga_war_step(&w,0,1,++n))==SGA_WAR_ON)assert(n<2000);assert(r==SGA_WAR_LOST);
     sga_war_begin(&w);n=0;while((r=sga_war_step(&w,1,1,++n))==SGA_WAR_ON);assert(n==SGA_WAR_FRAMES&&r==SGA_WAR_LOST);     /* nobody has it: not ours */
     sga_war_begin(&w);w.troops=6;assert(sga_war_step(&w,0,0,1)==SGA_WAR_ON&&w.commander==1);w.commander=2;assert(sga_war_step(&w,0,0,2)==SGA_WAR_WON);}
    {const unsigned d[4]={0,400,40,300},pc[4]={100,10,100,100};unsigned near_=0,weak=0;
     for(unsigned k=0;k<300u;k++){near_+=sga_free_target(0,SGA_T_AGGRESSIVE,d,pc,k)==2u;weak+=sga_free_target(0,SGA_T_OPPORTUNIST,d,pc,k)!=3u;}
     assert(near_>250u&&weak>200u);const unsigned alone[4]={0,0,0,50};assert(sga_free_target(0,0,alone,pc,1)==SGA_HERO);}
    {SgaBook r;SgaMatch m;sga_book_new(&r);sga_arrange(&r,&m,SGA_RUSH,800,3,sga_all());assert(!m.foes);
     SgaOutcome o={.stage=4,.frames=9000};SgaSettled s=sga_settle(&r,&m,&o);assert(s.gold==800u&&s.medals==4u&&!s.delta&&r.rush==4u);
     sga_arrange(&r,&m,SGA_RUSH,800,3,sga_all());o.frames=8000;sga_settle(&r,&m,&o);assert(r.rush_frames==8000u);
     sga_arrange(&r,&m,SGA_WAR,800,3,sga_all());assert(m.foes==1u);o.won=1;s=sga_settle(&r,&m,&o);assert(s.delta>0&&r.wars==1u);
     sga_arrange(&r,&m,SGA_FREE,800,3,sga_all());assert(m.foes==3u&&m.heroes==1u);round_trip(&r);}
    /* settled once, whatever is asked again */
    sga_book_new(&b);uint32_t gold=0;
    for(unsigned k=0;k<400u;k++){
        SgaMatch m;const unsigned format=k%5u,hero=k%3u;
        sga_arrange(&b,&m,format,sga_career(&b,format,hero)->rating,3,sga_all());
        SgaOutcome o={.won=(int)(k%3u!=0u),.stage=1u+k%9u,.hero=hero,.cls=k%16u,.frames=3000u+k,.dealt=100u,.taken=50u,.beaten=1u};
        const SgaBook before=b;
        const SgaSettled s=sga_settle(&b,&m,&o);assert(s.done&&b.owed>=before.owed);gold+=s.gold;b.owed=0;
        const SgaBook after=b;const SgaSettled twice=sga_settle(&b,&m,&o);assert(!twice.done&&!twice.gold&&!memcmp(&after,&b,sizeof(b)));
        for(unsigned i=0;i<SGA_HEROES;i++)assert(b.hero[i].rating>=100&&b.hero[i].rating<=3000);
        round_trip(&b);
    }
    assert(b.next==401u&&gold>0u&&b.survival==9u&&b.gauntlet==9u);
    /* no farming: the weakest pays a master nearly nothing, practice nothing */
    {SgaMatch m;memset(&m,0,sizeof(m));m.wins_needed=2;m.foes=1;m.foe[0]=0;assert(sga_gold(&m,1800,700,0)<=20u&&!sga_medals(&m,1800,700,0)&&sga_gold(&m,1200,1250,0)>200u);
     m.format=SGA_PRACTICE;assert(!sga_gold(&m,800,1900,0)&&!sga_medals(&m,800,1900,0));}
    /* a league: everyone meets everyone once */
    for(unsigned r=0;r+1u<SGA_LEAGUE_SEATS;r++)for(unsigned s=0;s<SGA_LEAGUE_SEATS;s++){
        const unsigned o=sga_league_pair(r,s);assert(o<SGA_LEAGUE_SEATS&&o!=s&&sga_league_pair(r,o)==s);
        for(unsigned q=0;q<r;q++)assert(sga_league_pair(q,s)!=o);}
    /* cups and leagues end, with a champion, from every kind of luck */
    unsigned champions=0;
    for(uint32_t s=0;s<600u;s++){
        sga_book_new(&b);b.next=1u+s*3u;b.settled=b.next-1u;
        const unsigned kind=s&1u?SGA_EV_LEAGUE:SGA_EV_CUP;sga_event_begin(&b,kind,850);
        for(unsigned k=0;k<b.ev.seats;k++){assert(b.ev.seat[k]!=SGA_NOBODY);for(unsigned j=0;j<k;j++)assert(b.ev.seat[j]!=b.ev.seat[k]);}
        unsigned played=0;
        while(sga_event_open(&b)){
            const unsigned foe=sga_event_foe(&b.ev);assert(foe<SGA_FIGHTERS&&played<6u);
            SgaMatch m;sga_arrange(&b,&m,kind==SGA_EV_CUP?SGA_CUP:SGA_LEAGUE,800,1,1u<<foe);assert(m.foe[0]==foe);
            const SgaBook keep=b;static char text[SGA_TEXT];SgaBook r;assert(sga_write(&b,text,sizeof(text))&&sga_read(&r,text)&&!memcmp(&r,&keep,sizeof(r)));
            SgaOutcome o={.won=(int)(sga_mix(s,played,1u)%5u<4u),.stage=1u};sga_settle(&b,&m,&o);played++;
        }
        assert(b.ev.champion!=SGA_NOBODY&&b.ev.runner_up!=SGA_NOBODY&&b.ev.champion!=b.ev.runner_up);
        assert(played>=1u&&(kind==SGA_EV_LEAGUE?played==5u:played<=3u));
        champions+=b.ev.champion==SGA_PLAYER;
    }
    assert(champions>100u&&champions<500u);
    /* words: they fit the box and hold no digit */
    for(unsigned i=0;i<SGA_FIGHTERS;i++)for(uint32_t r=0;r<12u;r++)for(unsigned k=0;k<4u;k++){
        SgaFighter *f=&b.f[i];memset(f->habit,0,sizeof(f->habit));f->met=k!=0u;f->grudge=(int8_t)(k*3u);f->beat_us=(uint16_t)(k==3u?9:0);if(k==2u)f->habit[0][r%8u]=200;
        const char *t[3]={sga_greeting(&b,i,0,r),sga_farewell(&b,i,1,r),sga_farewell(&b,i,0,r)};
        for(unsigned q=0;q<3u;q++){assert(t[q][0]&&strlen(t[q])<=60u);for(const char *c=t[q];*c;c++)assert(*c<'0'||*c>'9');}
    }
    if(argc>1){
        FILE *f=fopen(argv[1],"rb");assert(f);const size_t n=fread(rom,1,sizeof(rom),f)-0x400000u;fclose(f);assert(n==0||n==512u);
        const uint8_t *g=rom+n;unsigned bad=0;
        for(unsigned i=0;i<SBIO_COUNT;i++){
            fflush(stdout);if(fork())continue;
            unsigned ok=0,tried=0;static SntTown t;const SntResident res[1]={{0}};
            for(uint32_t s=0;s<9u;s++){
                const unsigned rooms=sga_rooms(s%SGA_TEMPLATES);SntReport rep={0};tried++;
                if(!sbio_make(g,0x400000u,i,som_biomes[i].sample[som_biomes[i].layout==SBIO_OPEN&&!rooms?s%3u:0u],rooms,res,1u,sga_mix(77u,s,i),&t,&rep))continue;
                uint8_t spot[3][2];const unsigned have=sga_spots(&t,s,3,spot);
                for(unsigned k=0;k<have;k++)assert(sga_wide(&t,spot[k][0],spot[k][1]));
                ok+=have==3u;
            }
            printf("%-9s: fair ground %u of %u\n",som_biomes[i].name,ok,tried);fflush(stdout);_exit(ok<5u);
        }
        for(int st;wait(&st)>0;)bad+=st!=0;
        printf("%u of %u lands short of fair ground\n",bad,SBIO_COUNT);
    }
    puts("PASS grand arena: fighters, ratings, matches, pay once, cups, leagues, words");
    return 0;
}
