/* som_saga.h: seeded picks, placeholders, word wrap, and every written part
 * fitting the overlay with the longest values the game fills in. */
#include <stdio.h>
#include "../src/som_saga.h"

static int fails;
#define CHECK(c,...) do{if(!(c)){fails++;fprintf(stderr,"FAIL %s:%d: ",__FILE__,__LINE__);fprintf(stderr,__VA_ARGS__);fputc('\n',stderr);}}while(0)

/* every page a line pair of at most SOM_SAGA_COLS */
static int fits(const char pages[][SOM_SAGA_PAGE],unsigned n){
    for(unsigned i=0;i<n;i++){
        const char *bar=strchr(pages[i],'|');
        const size_t a=bar?(size_t)(bar-pages[i]):strlen(pages[i]),b=bar?strlen(bar+1):0;
        if(a>SOM_SAGA_COLS||b>SOM_SAGA_COLS||strchr(bar?bar+1:pages[i],'|'))return 0;
    }
    return 1;
}

int main(void){
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++)CHECK(som_saga_count(a)>0,"act %u has parts",a+1u);
    /* the same seed, the same story; seeds reach every part */
    SomSaga s,t;
    som_saga_pick(&s,42);som_saga_pick(&t,42);
    CHECK(!memcmp(&s,&t,sizeof(s)),"deterministic");
    unsigned hit[SOM_SAGA_ACTS][64]={{0}};
    for(uint32_t seed=0;seed<4000u;seed++){
        som_saga_pick(&s,seed);
        for(unsigned a=0;a<SOM_SAGA_ACTS;a++)if(s.part[a]<64u)hit[a][s.part[a]]=1;
        CHECK(s.place[0]>='A'&&s.place[0]<='Z'&&strlen(s.place)<=13u,"place %s",s.place);
    }
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++)for(unsigned i=0;i<som_saga_count(a)&&i<64u;i++)
        CHECK(hit[a][i],"act %u part %u never picked",a+1u,i);
    /* placeholders and capitals */
    som_saga_pick(&s,7);
    som_saga_set_foe(&s,0,"goblin camp");som_saga_set_chief(&s,2,"the Grey Hunter");
    char out[SOM_SAGA_TEXT];
    som_saga_expand(&s,0,"{foe} waits in {place}.",out,sizeof(out));
    CHECK(!strncmp(out,"The goblin camp waits in ",25),"capital at the start: %s",out);
    som_saga_expand(&s,2,"Done. {chief} fled.",out,sizeof(out));
    CHECK(!strcmp(out,"Done. The Grey Hunter fled."),"capital after a full stop: %s",out);
    som_saga_expand(&s,2,"Beware {chief}!",out,sizeof(out));
    CHECK(!strcmp(out,"Beware the Grey Hunter!"),"no capital mid-sentence: %s",out);
    som_saga_expand(&s,0,"{nope} {foe",out,sizeof(out));
    CHECK(!strcmp(out,"{nope} {foe"),"unknown placeholders stay: %s",out);
    /* word wrap */
    char pages[SOM_SAGA_PAGES][SOM_SAGA_PAGE];
    unsigned n=som_saga_pages("one two three four five six seven eight nine ten eleven twelve thirteen",pages,SOM_SAGA_PAGES);
    CHECK(n==2&&fits((const char(*)[SOM_SAGA_PAGE])pages,n)&&!strcmp(pages[0],"one two three four five six|seven eight nine ten eleven"),
          "wrap: %u pages, '%s'",n,pages[0]);
    /* every part with the longest values: intro and done fit two pages, the
     * goal one line (src/som_saga.h placeholders, tools/som_saga_writer.py) */
    SomSaga big;memset(&big,0,sizeof(big));
    strcpy(big.place,"Glimmerhollow");strcpy(big.giver,"a travelling monk");
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++){strcpy(big.foe[a],"the goblin hunting party");strcpy(big.chief[a],"Keeper of the Hollow");}
    for(unsigned a=0;a<SOM_SAGA_ACTS;a++)for(unsigned i=0;i<som_saga_count(a);i++){
        big.part[0]=big.part[1]=big.part[2]=0;big.part[a]=(uint16_t)i;
        const SomSagaPart *p=som_saga_part(&big,a);
        const char *texts[2]={p->intro,p->done};
        for(unsigned f=0;f<2u;f++){
            som_saga_expand(&big,a,texts[f],out,sizeof(out));
            CHECK(!strchr(out,'{'),"act %u part %u: placeholder left in '%s'",a+1u,i,out);
            char more[SOM_SAGA_PAGES+1][SOM_SAGA_PAGE];
            n=som_saga_pages(out,more,SOM_SAGA_PAGES+1u);
            CHECK(n>=1u&&n<=2u&&fits((const char(*)[SOM_SAGA_PAGE])more,n),"act %u part %u: '%s' takes %u pages",a+1u,i,out,n);
        }
        char goal[64];snprintf(goal,sizeof(goal),"Goal: %s",p->goal);
        som_saga_expand(&big,a,goal,out,sizeof(out));
        CHECK(strlen(out)<=2u*SOM_SAGA_COLS,"act %u goal '%s'",a+1u,out);
        if(a==1)CHECK(p->relic&&strlen(p->relic)<=22u&&!strncmp(p->relic,"the ",4),"act 2 part %u relic",i);
    }
    printf("som_saga_test: %u/%u/%u parts, %s\n",som_saga_count(0),som_saga_count(1),som_saga_count(2),fails?"FAILED":"passed");
    return fails!=0;
}
