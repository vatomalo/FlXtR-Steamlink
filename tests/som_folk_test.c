/* The people of the world (src/som_folk.h): the pack, whereabouts, talks,
 * employment, errands, and what a save keeps. */
#include <assert.h>
#include "../src/som_folk.h"
#include "../src/som_world_base.h"
static FkWorld w,back;static uint8_t flags[256];static FkNow now;static char text[FK_SAVE];
static unsigned boxes,longest;
static void good(const FkBox *b){
    unsigned lines=1,col=0;boxes++;assert(b->text[0]);
    for(const char *c=b->text;*c;c++){if(*c=='|'){lines++;col=0;}else{col++;assert(*c==1||isalpha((unsigned char)*c)||strchr(" ./,'!?:-",*c));}if(b->kind==FK_B_TEXT)assert(col<=FK_COLS+1u);}
    assert(lines<=3u&&strlen(b->text)<=FK_PAGE+7u);if(strlen(b->text)>longest)longest=(unsigned)strlen(b->text);
    if(b->kind==FK_B_MENU){unsigned row=0;assert(b->options&&b->options<=FK_OPTIONS);for(unsigned i=0;i<b->options;i++){assert(b->option[i][0]);row+=(unsigned)strlen(b->option[i])+2u;}assert(row<=FK_ROW+2u&&strlen(b->text)<=64u);}
}
/* Talk to the end, by the options wanted (then goodbye). */
static void talk(const char *who,const char *want){
    char list[200];snprintf(list,sizeof(list),"%s",want);char *next=list;const unsigned f=fk_folk(&w.p,who);assert(f!=FK_NONE&&fk_open(&w,f,&now));
    for(unsigned i=0;i<200u;i++){
        FkBox b;fk_box(&w,&now,&b);if(b.kind==FK_B_END){assert(!*next);return;}
        good(&b);if(b.kind!=FK_B_MENU)continue;
        char one[40]="Bye";char *bar=strchr(next,'>');
        if(*next){snprintf(one,sizeof(one),"%.*s",(int)(bar?bar-next:(long)strlen(next)),next);}
        int k=-1;for(unsigned o=0;o<b.options;o++)if(!strcmp(b.option[o],one)||!strcmp(one,"*"))k=(int)o;
        if(k>=0&&*next)next=bar?bar+1:next+strlen(next);
        if(k<0)for(unsigned o=0;o<b.options;o++)if(!strcmp(b.option[o],"More"))k=(int)o;
        if(k<0)k=0;                                          /* a task: the safe way */
        fk_choose(&w,&now,k);
    }
    assert(!"the talk never ends");
}
static void at(unsigned day,unsigned hour){now.clock=((day*24u+hour)-8u)*FK_HOUR;assert(fk_hour(now.clock)==hour&&fk_day(now.clock)==day);}
int main(void){
    now.flags=flags;now.gold=500;
    assert(!fk_parse(&w.p,"nonsense")&&w.p.errors);
    assert(fk_parse(&w.p,som_world_base)&&!w.p.errors);assert(w.p.folks>=100u);fk_reset(&w.s);
    /* one identity each, and never two people on one spot */
    for(unsigned i=0;i<w.p.folks;i++)for(unsigned k=i+1u;k<w.p.folks;k++)assert(w.p.folk[i].key!=w.p.folk[k].key);
    unsigned most=0;
    for(unsigned h=0;h<24u;h++){at(1,h);
        for(unsigned m=0;m<512u;m++){uint16_t who[FK_ONMAP];const unsigned n=fk_cast(&w.p,flags,m,now.clock,who,FK_ONMAP);if(n>most)most=n;
            for(unsigned i=0;i<n;i++)for(unsigned k=i+1u;k<n;k++)assert(fk_whereabouts(&w.p,&w.p.folk[who[i]],h)!=fk_whereabouts(&w.p,&w.p.folk[who[k]],h));}}
    assert(most>=3u&&most<=FK_LIVE);
    /* the guard is at his post by day, at home by night, gone when the story sends the hero away */
    {const FkFolk *g=&w.p.folk[fk_folk(&w.p,"potos.guard.01")];assert(w.p.place[fk_whereabouts(&w.p,g,10)].map==131u&&w.p.place[fk_whereabouts(&w.p,g,2)].map==259u);
     flags[16]=3;assert(fk_about(g,flags));flags[16]=9;assert(!fk_about(g,flags));flags[16]=3;}
    /* everybody can be talked to at every hour, about everything they offer, and it ends */
    for(unsigned i=0;i<w.p.folks;i++)for(unsigned h=1;h<24u;h+=5u){at(2,h);fk_reset(&w.s);w.s.mem[i].rel=(int8_t)((int)h%13-4);w.s.mem[i].met=(uint8_t)(h>5u);
        snprintf(now.news,sizeof(now.news),h%2u?"Gruk is dead. Nobody misses him.":"");
        assert(fk_open(&w,i,&now));int ended=0;
        for(unsigned s=0;s<300u&&!ended;s++){FkBox b;fk_box(&w,&now,&b);if(b.kind==FK_B_END){ended=1;break;}good(&b);
            if(b.kind==FK_B_MENU)fk_choose(&w,&now,(int)(fk_mix(s*7u+i,h)%b.options));}
        assert(ended);}
    now.news[0]=0;
    /* a job: ask, take it, work a shift, once a day, be paid, be promoted */
    fk_reset(&w.s);memset(&w.wish,0,sizeof(w.wish));at(3,17);
    talk("potos.bartender.01","Work here>Pay?>The work?>I'll take it");
    FkWork *k=fk_work(&w,fk_hash("waiter"),0);assert(k&&k->on&&k->boss==w.p.folk[fk_folk(&w.p,"potos.bartender.01")].key);
    unsigned earned=0,days=0;
    for(unsigned d=3;d<14u;d++){at(d,17);memset(&w.wish,0,sizeof(w.wish));talk("potos.bartender.01","Work here>Let's start>*>*>*");
        assert(w.wish.gold>=24&&w.wish.hours==4u);earned+=(unsigned)w.wish.gold;days++;
        memset(&w.wish,0,sizeof(w.wish));talk("potos.bartender.01","Work here");assert(!w.wish.gold);}       /* nothing more today */
    assert(k->shifts==days&&k->steady&&k->rank>=1u&&fk_level(w.s.skill[0][0])>=2u&&!w.s.skill[1][0]&&earned>24u*days);
    at(20,9);memset(&w.wish,0,sizeof(w.wish));talk("potos.bartender.01","Work here");assert(!w.wish.gold);    /* the pub is shut */
    /* another hero of the party learns another trade */
    now.hero=1;at(20,10);talk("potos.blacksmith.01","Work here>I'll do it");talk("potos.blacksmith.01","Work here>Let's start>*>*>*");assert(w.s.skill[1][3]&&!w.s.skill[0][3]);now.hero=0;
    /* a letter: taken, delivered to somebody who exists, paid */
    at(21,8);talk("potos.courier.01","Work here>I'll do it");
    {const unsigned c=fk_folk(&w.p,"potos.courier.01");assert(fk_open(&w,c,&now));unsigned asked=0;
     for(unsigned i=0;i<40u;i++){FkBox b;fk_box(&w,&now,&b);if(b.kind==FK_B_END)break;good(&b);if(b.kind!=FK_B_MENU)continue;
        int pick=0;for(unsigned o=0;o<b.options;o++)if(!strcmp(b.option[o],asked?"Let's start":"Work here"))pick=(int)o;
        asked=1;fk_choose(&w,&now,pick);}
     assert(w.s.errand.stage==1u&&w.s.errand.kind==FK_Q_DELIVER&&w.s.errand.target<w.p.folks&&w.s.errand.target!=c&&w.p.folk[w.s.errand.target].town==w.p.folk[c].town);
     /* saved and loaded in the middle of it */
     assert(fk_write(&w,text,sizeof(text)));memcpy(&back.p,&w.p,sizeof(w.p));assert(fk_read(&back,text));assert(!memcmp(back.s.mem,w.s.mem,sizeof(w.s.mem))&&!memcmp(back.s.skill,w.s.skill,sizeof(w.s.skill)));
     assert(back.s.errand.target==w.s.errand.target&&back.s.errand.stage==1u&&fk_work(&back,fk_hash("waiter"),0)->rep==k->rep);
     char id[32];snprintf(id,sizeof(id),"%s",fk_s(&w.p,w.p.folk[w.s.errand.target].id));
     talk(id,"");assert(w.s.errand.stage==2u);memset(&w.wish,0,sizeof(w.wish));talk("potos.courier.01","");assert(w.wish.gold>=28&&!w.s.errand.stage);}
    /* the round */
    at(22,10);talk("potos.guard.01","Work here>I'll do it");talk("potos.guard.01","Work here>Let's start");assert(w.s.errand.kind==FK_Q_PATROL&&w.s.errand.stage==1u);
    unsigned seen=0;for(unsigned i=0;i<w.p.places;i++){const FkPlace *q=&w.p.place[i];if(q->kind!='b'||q->town!=fk_town(&w.p,"potos"))continue;seen++;assert(fk_patrol(&w,q->map,q->x*16,q->y*16));assert(!fk_patrol(&w,q->map,q->x*16,q->y*16));}
    assert(seen>=3u&&w.s.errand.stage==2u);memset(&w.wish,0,sizeof(w.wish));talk("potos.guard.01","");assert(w.wish.gold>=30);
    /* a service costs what it says, and nobody pays what they have not got */
    memset(&w.wish,0,sizeof(w.wish));talk("potos.widow.01","Services>Yes");assert(w.wish.gold==-15&&w.wish.heal==3u);
    now.gold=3;memset(&w.wish,0,sizeof(w.wish));talk("potos.widow.01","Services>Yes");assert(!w.wish.gold&&!w.wish.heal);
    /* somebody who left the pack, a torn save, an old one */
    assert(fk_read(&back,"folk 1\nm deadbeef 3 2 1 0\nw 1 2 1 9 9 9 9 9 9\ne 1 1 0 1 2 3 4 5\nh 131 10 deadbeef\nm 12"));assert(!back.s.errand.stage&&back.s.work[0].rank==3u&&back.s.here[10]==FK_NONE);
    assert(!fk_read(&back,"")&&!fk_read(&back,NULL)&&back.s.map==FK_NONE);
    /* the state always fits */
    for(unsigned i=0;i<w.p.folks;i++)w.s.mem[i]=(FkMem){255,-20,65535,65535};
    assert(fk_write(&w,text,sizeof(text)));
    printf("som_folk: %u people, %u boxes shown, longest %u letters, at most %u residents on a map, state %zu bytes\n",w.p.folks,boxes,longest,most,strlen(text));
    return 0;
}
