/* Tandem techniques (src/som_tandem.h). */
#include <assert.h>
#include <stdio.h>
#include "../src/som_tandem.h"
int main(void){
    SomTandem t;unsigned mate=9;std_reset(&t);unsigned long f=1000;
    /* one hero alone, however long: never */
    for(unsigned i=0;i<200u;i++)assert(std_hit(&t,0,1,0,1,f+=20u,&mate)==STD_NOTHING);
    assert(!std_open(&t,0,f));
    /* in turn: the third change of hand opens; a companion cannot take it, the player can, once */
    assert(!std_hit(&t,1,7,0,1,f+=20u,&mate)&&!std_hit(&t,1,7,1,0,f+=20u,&mate)&&!std_hit(&t,1,7,0,1,f+=20u,&mate));
    assert(std_hit(&t,1,7,1,0,f+=20u,&mate)==STD_OPENED&&std_open(&t,1,f));
    assert(!std_hit(&t,1,7,1,0,f+=20u,&mate)&&!std_hit(&t,1,7,2,0,f+=5u,&mate));
    assert(std_hit(&t,1,7,0,1,f+=20u,&mate)==STD_STRUCK&&mate==2u&&!std_open(&t,1,f));
    std_rest(&t,STD_REST,f);
    /* the rest: chains go on, nothing opens; then it does again */
    const unsigned long until=f+STD_REST;
    unsigned opened=0;for(unsigned i=0;f+20u<until;i++)opened+=std_hit(&t,1,7,i&1u,!(i&1u),f+=20u,&mate)!=0;
    assert(!opened);for(unsigned i=0;i<4u&&!opened;i++)opened+=std_hit(&t,1,7,i&1u,!(i&1u),f+=20u,&mate)==STD_OPENED;
    assert(opened);
    /* the opening passes; too long a pause, or another monster in the place, breaks a chain */
    f+=STD_OPEN+STD_CHAIN+1u;assert(!std_open(&t,1,f)&&!std_hit(&t,1,7,0,1,f,&mate));
    std_reset(&t);
    for(unsigned i=0;i<12u;i++)assert(!std_hit(&t,0,1,i&1u,1,f+=STD_CHAIN+1u,&mate));
    for(unsigned i=0;i<12u;i++)assert(!std_hit(&t,0,100u+i,i&1u,1,f+=9u,&mate));
    /* a state from before is loaded: nothing hangs over */
    t.ready=f+9999u;f=50;assert(!std_hit(&t,0,1,0,1,f,&mate)&&!t.ready);
    /* every pair has a name that fits and does something of its own, the same either way round */
    for(unsigned a=0;a<STD_ROLES;a++)for(unsigned b=0;b<STD_ROLES;b++){
        const char *n=std_name(a,b);assert(n&&n==std_name(b,a)&&strlen(n)>4u&&strlen(n)<=20u);
        const StdBlow s=std_blow(a,b,20u),r=std_blow(b,a,20u),one=std_blow(a,b,1u);
        assert(!memcmp(&s,&r,sizeof(s))&&s.damage>one.damage&&s.damage<200u&&s.rest>=300u&&s.heal<=12u&&s.slow<=120u);
        for(unsigned c=0;c<STD_ROLES;c++)for(unsigned d=0;d<STD_ROLES;d++)
            if(n!=std_name(c,d)){const StdBlow o=std_blow(c,d,20u);assert(memcmp(&s,&o,sizeof(s)));}
    }
    for(unsigned c=0;c<16u;c++)assert(std_role(c)<STD_ROLES);
    puts("PASS tandem");return 0;
}
