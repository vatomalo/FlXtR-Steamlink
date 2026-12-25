/* The people of the campaign (src/som_society.h): knowledge, conversations,
 * minds that change, memory on file. */
#include <assert.h>
#include <ctype.h>
#include "../src/som_society.h"
static ScWorld w,back;
static const ScActor crowd[5]={{0,100,100,3,0},{0,130,100,4,0},{0,120,125,5,0},{0,160,110,6,0},{0,150,140,7,0}};
static unsigned width(const char *s){unsigned n=(unsigned)strlen(s);for(const char *p=s;*p;p++)assert(isprint((unsigned char)*p)&&*p!='%');return n;}
int main(void){
    unsigned acts=0,quarrels=0,swayed=0,third=0,lines=0,longest=0,kinds=0,hushed=0;
    /* names: unique on a map, the same person every time */
    for(unsigned a=0;a<40u;a++)for(unsigned b=a+1u;b<40u;b++)assert(strcmp(sc_name(sc_id(131,a,0xC4)),sc_name(sc_id(131,b,0xC5))));
    assert(!sc_calling(0xA0)&&!sc_calling(0xA1)&&!sc_calling(0x99)&&!sc_calling(0xEB)&&sc_calling(0xB7)==SC_GUARD);
    /* nothing happened: nobody tells news */
    for(unsigned town=0;town<40u;town++){
        ScActor c[5];memcpy(c,crowd,sizeof(c));for(unsigned i=0;i<5u;i++)c[i].id=sc_id(town,i,0xC4+i);
        sc_reset(&w,town+1u);
        for(uint32_t f=1;f<20000u;f++){sc_tick(&w,c,5,town,900,900,2,f,f);
            for(unsigned i=0;i<SC_TALKS;i++)assert(!w.talk[i].on||w.talk[i].topic!=SC_T_NEWS);}
    }
    for(unsigned town=0;town<300u;town++){
        ScActor c[5];memcpy(c,crowd,sizeof(c));for(unsigned i=0;i<5u;i++)c[i].id=sc_id(town,i,0xC4+i);
        sc_reset(&w,town+7u);
        const unsigned kind=1u+town%(SC_KINDS-1u),ev=sc_event(&w,kind,town%6u,kind==SC_SMASHED?town:23u,"Ashen Bone","Ashen Bone",1000u);
        assert(ev==0&&sc_event(&w,kind,town%6u,kind==SC_SMASHED?town:23u,"Ashen Bone","x",1200u)==0);      /* the same news */
        uint32_t known=0;
        sc_witness(&w,c[0].id,ev,1000u);
        for(unsigned i=1;i<5u;i++)assert(!sc_knows(&w,c[i].id,ev,1000u));                       /* not yet */
        char last[SC_LINE]="";unsigned same=0;int8_t bond0[SC_PAIRS];memset(bond0,0,sizeof(bond0));
        for(uint32_t f=1;f<30000u;f++){
            const uint32_t now=1000u+f;
            for(unsigned i=0;i<5u;i++)if(sc_knows(&w,c[i].id,ev,now))known|=1u<<i;
            const int near=f>15000u;                                          /* then the hero stands among them */
            const unsigned began=sc_tick(&w,c,5,town,near?115:900,near?105:900,2,now,f);
            unsigned on=0;
            for(unsigned i=0;i<SC_TALKS;i++){
                const ScTalk *t=&w.talk[i];if(!t->on)continue;
                on++;
                for(unsigned k=0;k<t->n;k++)for(unsigned q=k+1u;q<t->n;q++)assert(t->id[k]!=t->id[q]);
                if(!(began>>i&1u))continue;
                lines++;acts|=1u<<t->act;third|=t->n==3u&&t->speaker==2u;kinds|=1u<<kind;
                const unsigned n=width(t->line);if(n>72u)puts(t->line);assert(n&&n<SC_LINE-1u);if(n>longest)longest=n;
                assert(t->speaker<t->n&&t->until>f&&t->until<f+400u);
                /* who tells the news knows it */
                if(t->topic==SC_T_NEWS&&t->act==SC_A_HEAR)assert(sc_knows(&w,t->id[0],t->ev,now));
                hushed|=!strncmp(t->line,"Hush",4)||!strncmp(t->line,"Not now",7);
                same=!strcmp(last,t->line)?same+1u:0u;assert(same<2u);strcpy(last,t->line);
            }
            assert(on<=2u);
        }
        assert(known==31u||kind!=SC_SMASHED||known&1u);
        for(unsigned i=0;i<SC_PEOPLE;i++)swayed|=w.person[i].swayed!=0;
        for(unsigned i=0;i<SC_PAIRS;i++)quarrels|=w.pair[i].a&&w.pair[i].bond<=-2;
        /* on file and back */
        static char text[SC_TEXT],again[SC_TEXT];const size_t n=sc_format(&w,text,sizeof(text));
        assert(n&&n<sizeof(text));back.rng=5;assert(sc_parse(&back,text)==1u);
        assert(sc_format(&back,again,sizeof(again))==n&&!strcmp(text,again));
        for(unsigned i=0;i<5u;i++)assert(sc_knows(&back,c[i].id,ev,31000u)==sc_knows(&w,c[i].id,ev,31000u)&&sc_stance(&back,c[i].id,ev)==sc_stance(&w,c[i].id,ev));
        /* another map: silence at once; a person gone: that talk ends */
        sc_tick(&w,c,5,town+1u,900,900,0,31000u,30001u);
        for(unsigned i=0;i<SC_TALKS;i++)assert(!w.talk[i].on);
        /* a question: words that fit the box, three answers, asked once */
        for(unsigned i=0;i<5u;i++){
            const unsigned q=sc_question_about(&w,c[i].id,31000u);char s[100];
            if(q>=SC_EVENTS)continue;
            const unsigned k=sc_question(&w,c[i].id,q,s,sizeof(s));assert(width(s)&&(k==3u?strlen(s)<=66u:strlen(s)<=96u));
            const int8_t before=sc_person(&w,c[i].id,31000u)->party;
            sc_answer(&w,c[i].id,q,town%3u,31000u,s,sizeof(s));assert(width(s)<=96u);
            if(town%3u==0)assert(w.person[0].id&&sc_find(&w,c[i].id)->party>=before);
            assert(sc_question_about(&w,c[i].id,31000u)!=q);
        }
    }
    /* a deed nobody saw: hearing of it changes no opinion, owning up may */
    for(unsigned k=1;k<SC_KINDS;k++){
        unsigned moved=0,owned=0;
        for(unsigned i=0;i<60u;i++){
            const uint32_t id=sc_id(7,i,0xC4);char s[100];
            sc_reset(&w,k+1u);sc_event(&w,k,1,7,"Ashen Bone","Ashen Bone",100u);
            const int before=sc_person(&w,id,100u)->party;
            sc_learn(&w,id,0,200u);moved+=sc_person(&w,id,200u)->party!=before;
            const int heard=sc_person(&w,id,200u)->party;
            sc_answer(&w,id,0,0,300u,s,sizeof(s));owned+=sc_person(&w,id,300u)->party>heard;
        }
        assert((moved==0u)==(k==SC_HEIR||k==SC_THEFT||k==SC_PROWLER));assert(owned);
    }
    /* a full book: the largest text fits, the oldest news makes room */
    sc_reset(&w,3);
    for(unsigned i=0;i<SC_EVENTS;i++)sc_event(&w,SC_STORES,5,511,"Fifteen letters","Fifteen letters",0xF0000000u+i*30000u);
    for(unsigned i=0;i<SC_PEOPLE+9u;i++){ScPerson *p=sc_person(&w,sc_id(511,i%64u,0xC0u+i/64u),0xFFFFFF00u+i);p->told=p->saw=p->swayed=p->asked=0xFFFFu;p->party=-4;p->met=255;}
    for(unsigned i=0;i<SC_PAIRS+9u;i++){ScPair *p=sc_pair(&w,sc_id(511,i,0xCF),sc_id(511,i+1u,0xCF),0xFFFFFF00u+i);p->discussed=0xFFFFu;p->bond=-4;}
    for(unsigned i=SC_EVENTS;i<SC_EVENTS+3u;i++)sc_event(&w,SC_STORES,5,511,"Fifteen letters","Fifteen letters",0xF0000000u+i*30000u);
    static char big[SC_TEXT];assert(sc_format(&w,big,sizeof(big))<sizeof(big)-128u);
    assert(!(w.person[0].told&7u)&&(w.person[0].told&8u));
    assert(w.event[2].serial==SC_EVENTS+3u);
    /* damaged lines are left out */
    assert(sc_parse(&w,"NE 99 1 1 1 1 1 a|b\nNE 1 1 9 1 1 1 a|b\nNP 0\nNB 5 4 1 0 1\nNE 2 1 1 1 1 1 ok|\n")==1u&&!strcmp(w.event[2].who,"ok"));
    assert(quarrels&&swayed&&third&&hushed&&kinds==(1u<<SC_KINDS)-2u&&longest<=72u);
    printf("PASS society: %u lines, longest %u, acts %03X\n",lines,longest,acts);
    return 0;
}
