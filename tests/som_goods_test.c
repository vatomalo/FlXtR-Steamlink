/* Goods between the towns (src/som_goods.h) with the real pack: a world that
 * keeps going, raids that hurt, roads that heal, trades that end. */
#include <assert.h>
#include "../src/som_folk.h"
#include "../src/som_world_base.h"
static FkWorld w,back;
static void show(const char *what){
    printf("%s\n%-11s",what,"");for(unsigned g=0;g<w.p.goods.goods;g++)printf("%9s",fk_s(&w.p,w.p.goods.good[g].name));
    for(unsigned t=0;t<w.p.towns;t++){printf("\n%-11s",fk_s(&w.p,w.p.town[t].id));for(unsigned g=0;g<w.p.goods.goods;g++)printf("%5u(%2d)",w.s.goods.stock[t][g],w.p.goods.want[t][g]);}
    printf("\n");
}
int main(int argc,char **argv){
    (void)argv;setvbuf(stdout,NULL,_IONBF,0);assert(fk_parse(&w.p,som_world_base)&&!w.p.errors);
    const SgRules *r=&w.p.goods;SgState *s=&w.s.goods;const unsigned towns=w.p.towns;
    assert(r->goods>=4u&&r->roads>=towns-1u&&r->towns==towns);
    sg_run(r,s,10u);if(argc>1)show("settled");
    unsigned low=0,high=0,most=0;
    for(unsigned t=0;t<towns;t++){unsigned bad=0;for(unsigned g=0;g<r->goods;g++){low+=s->stock[t][g]<=SG_LOW;high+=s->stock[t][g]>=SG_HIGH;bad+=s->stock[t][g]<=6u;}if(bad>most)most=bad;}
    assert(low>=3u&&high>=3u&&low+high<towns*r->goods*3u/4u&&most<=3u);         /* something to trade, nobody starves */
    const SgState calm=*s;sg_run(r,s,200u);assert(!memcmp(calm.stock,s->stock,sizeof(s->stock)));       /* and it stays that way */
    /* every town: raids make it poorer, peace makes it richer, both wear off */
    for(unsigned t=0;t<towns;t++){
        *s=calm;unsigned was=0,raided=0,safe=0,again=0;for(unsigned g=0;g<r->goods;g++)was+=s->stock[t][g];
        s->raid[t]=2;sg_run(r,s,10u+12u);for(unsigned g=0;g<r->goods;g++)raided+=s->stock[t][g];
        s->raid[t]=0;sg_run(r,s,10u+38u);sg_run(r,s,10u+66u);for(unsigned g=0;g<r->goods;g++)again+=s->stock[t][g];
        *s=calm;s->safe[t]=3;sg_run(r,s,10u+12u);for(unsigned g=0;g<r->goods;g++)safe+=s->stock[t][g];
        if(argc>1)printf("%s %u raided %u safe %u again %u\n",fk_s(&w.p,w.p.town[t].id),was,raided,safe,again);
        assert(raided+10u<was&&safe>was+5u&&again+2u*r->goods>=was);}
    /* the days pass the same, one by one or all at once; a week away is the most that counts */
    {*s=calm;s->raid[1]=1;for(unsigned k=11;k<=30u;k++)sg_run(r,s,k);const SgState one=*s;*s=calm;s->raid[1]=1;sg_run(r,s,30u);assert(!memcmp(&one,s,sizeof(one)));
     *s=calm;assert(sg_run(r,s,100000u)==28u&&s->tick==100001u&&!sg_run(r,s,100000u));sg_run(r,s,50u);assert(s->tick==51u);}
    /* prices only fall as there is more, and wages */
    for(unsigned k=1;k<=SG_FULL;k++)assert(sg_percent(k)<=sg_percent(k-1u));
    /* a trade pays between two towns, never in one, and never for ever */
    *s=calm;unsigned pays=0;
    for(unsigned t=0;t<towns;t++){const unsigned g=sg_offer(r,s,t);if(g==SG_NONE)continue;
        const unsigned m=sg_market(r,s,g,t),cost=sg_buy_price(r,s,t,g);sg_bought(s,t,g,cost);
        assert(sg_sell_price(r,s,t)<cost);const unsigned got=sg_sell_price(r,s,m);sg_sold(s,m);pays+=got>cost;assert(got<cost*2u+10u&&!s->load);*s=calm;}
    assert(pays>=towns/2u);
    {long gold=0;unsigned trips=0;for(;trips<200u;trips++){int best=0;unsigned from=0,good=0,to=0;       /* all in one hour: the towns run out of reasons */
        for(unsigned t=0;t<towns;t++){const unsigned g=sg_offer(r,s,t);if(g==SG_NONE)continue;const unsigned m=sg_market(r,s,g,t);
            const int win=(int)(sg_price(s,m,g,r->good[g].price)*4u/5u)-(int)sg_buy_price(r,s,t,g);if(win>best){best=win;from=t;good=g;to=m;}}
        if(best<=0)break;
        if(argc>1)printf("trip %u: %s from %s %u to %s %u wins %d\n",trips,fk_s(&w.p,r->good[good].name),fk_s(&w.p,w.p.town[from].id),s->stock[from][good],fk_s(&w.p,w.p.town[to].id),s->stock[to][good],best);
        const unsigned cost=sg_buy_price(r,s,from,good);sg_bought(s,from,good,cost);gold+=(long)sg_sell_price(r,s,to)-(long)cost;sg_sold(s,to);}
     assert(trips<200u);printf("goods: %u of %u towns have a load worth carrying, %u trips and %ld gold until the prices meet\n",pays,towns,trips,gold);}
    /* what other modes bring: every land has a good, more from further out, never past the full shelf, nothing before the towns exist */
    {*s=calm;assert(r->lands==23u);unsigned by=0,first=0,kinds=0;const unsigned hub=sg_town_of(r,511u);
     assert(hub<towns&&!strcmp(fk_s(&w.p,w.p.town[hub].id),"pandora")&&!strcmp(fk_s(&w.p,w.p.town[sg_town_of(r,23u)].id),"kippo")&&sg_town_of(r,9999u)==hub);
     for(unsigned i=0;i<r->lands;i++){*s=calm;const unsigned g=sg_bring(r,s,hub,r->brings[i].land,2u,&by);assert(g<r->goods&&by<=6u&&s->stock[hub][g]==calm.stock[hub][g]+by);kinds|=1u<<g;}
     assert(kinds==(1u<<r->goods)-1u);                                       /* there is a road to everything */
     *s=calm;s->stock[hub][3]=10;assert(sg_bring(r,s,hub,fk_hash("forest"),1u,&first)==3u&&first==4u);s->stock[hub][3]=10;sg_bring(r,s,hub,fk_hash("forest"),3u,&by);assert(by==8u);
     s->stock[hub][3]=SG_FULL;sg_bring(r,s,hub,fk_hash("forest"),9u,&by);assert(!by&&s->stock[hub][3]==SG_FULL);
     const SgState same=*s;assert(sg_bring(r,s,hub,fk_hash("nowhere"),2u,&by)==SG_NONE&&!memcmp(&same,s,sizeof(same)));
     s->tick=0;assert(sg_bring(r,s,hub,fk_hash("forest"),2u,&by)==SG_NONE);*s=calm;
     for(unsigned c=0;c<=200u;c++)for(s->fame=0;s->fame<5u;s->fame++){const unsigned v=sg_known(s,c);assert(v<=c&&(!c||v)&&v>=c*7u/10u);if(!s->fame)assert(v==c);}
     *s=calm;}
    /* with the save, and an older save without */
    {static char text[FK_SAVE];*s=calm;sg_bought(s,2,1,77);fk_reset(&back.s);const SgState kept=*s;assert(fk_write(&w,text,sizeof(text)));back.p=w.p;
     assert(fk_read(&back,text)&&!memcmp(back.s.goods.stock,kept.stock,sizeof(kept.stock))&&back.s.goods.tick==kept.tick&&back.s.goods.load==2u&&back.s.goods.from==2u&&back.s.goods.paid==77u);
     assert(fk_read(&back,"folk 1\nl zz 9\ng 1 2 3\nl 5 99 1 1\ng ")&&!back.s.goods.load);assert(fk_read(&back,"folk 1\n")&&!back.s.goods.tick);}
    if(argc>1){*s=calm;for(unsigned t=0;t<towns;t++)s->safe[t]=2;sg_run(r,s,40u);show("all roads safe");*s=calm;s->raid[1]=2;sg_run(r,s,26u);show("Pandora raided");}
    return 0;
}
