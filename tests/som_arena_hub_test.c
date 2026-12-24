/* The arena village: goods bought once and kept, texts that fit, rivals. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/som_arena_hub.h"
static SgaBook b,c;
static void fits(const char *t){
    assert(*t&&strlen(t)<=90u);
    for(;*t;t++)assert((*t>='a'&&*t<='z')||(*t>='A'&&*t<='Z')||strchr(" .,:!?'",*t));      /* no digits in the game's box */
}
int main(void){
    char t[100],w[24];static char text[SGA_TEXT];
    sga_book_new(&b);
    assert(!strcmp(hub_word(0,w),"no")&&!strcmp(hub_word(42,w),"forty two")&&!strcmp(hub_word(70,w),"seventy")&&!strcmp(hub_word(1234,w),"countless"));
    /* goods: no credit, medals in all untouched, waiting goods survive the file */
    assert(!hub_buy(&b,0));b.medals=6;
    assert(hub_buy(&b,1)&&hub_purse(&b)==3u&&b.medals==6u&&b.goods[1]==1u);
    assert(hub_buy(&b,2)&&!hub_purse(&b)&&!hub_buy(&b,3)&&hub_waiting(&b)==2u&&!hub_buy(&b,9));
    const size_t n=sga_write(&b,text,sizeof(text));assert(n);
    assert(sga_read(&c,text)&&!memcmp(&b,&c,sizeof(b)));
    {   /* a book from before the village has no such line: nothing spent */
        char *g=strstr(text,"goods "),*e=strstr(text,"\nend ")+1,*after=strchr(g,'\n')+1;
        memmove(g,after,strlen(after)+1u);e=strstr(text,"\nend ")+1;
        sprintf(e,"end %08lX\n",(unsigned long)sga_sum(text,(size_t)(e-text)));
        assert(sga_read(&c,text)&&c.medals==6u&&!c.spent&&!hub_waiting(&c));
    }
    /* places */
    unsigned seen=0;
    for(unsigned p=0;p<SGA_FIGHTERS;p++){const unsigned f=hub_ranked(&b,p);assert(!(seen>>f&1u));seen|=1u<<f;if(p)assert(b.f[hub_ranked(&b,p-1u)].c.rating>=b.f[f].c.rating);}
    assert(hub_place(&b,9999)==1u&&hub_place(&b,-9999)==SGA_FIGHTERS+1u);
    /* every text fits, in every state of an event */
    for(unsigned kind=0;kind<3u;kind++)for(uint32_t s=1;s<40u;s++){
        sga_book_new(&b);b.medals=s*7u;b.hero[0].wins=(uint16_t)(s*3u);b.hero[0].losses=(uint16_t)(s&1u);b.survival=(uint16_t)s;b.cups=(uint16_t)(s/9u);b.last_champion=(uint8_t)(s&1u?SGA_PLAYER:s%SGA_FIGHTERS);
        if(kind){sga_event_begin(&b,kind,700+(int)s*20);for(uint32_t r=0;r<s%3u&&sga_event_open(&b);r++)sga_event_advance(&b,1);}
        for(unsigned p=0;p<HUB_PAGES;p++){hub_record(&b,0,p,t,sizeof(t));fits(t);}
        hub_event(&b,t,sizeof(t));fits(t);fits(hub_crowd(&b,s));
        uint8_t r[2];hub_rivals(&b,b.hero[0].rating,s,r);assert(r[0]<SGA_FIGHTERS&&r[1]<SGA_FIGHTERS&&r[0]!=r[1]);
        b.f[5].met=1;b.f[5].grudge=4;hub_rivals(&b,b.hero[0].rating,s,r);assert(r[0]==5u&&r[1]!=5u);
    }
    puts("PASS arena village: goods once, records, rivals, texts fit");
    return 0;
}
