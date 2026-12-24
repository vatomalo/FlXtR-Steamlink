/* Darkness classes (src/som_stealth.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_stealth.h"

int main(void){
    SomStealth st;memset(&st,0,sizeof(st));
    /* only Ninja, Rogue, Hunter and Necromancer hide */
    assert(som_stealth_class(2u)&&som_stealth_class(9u)&&som_stealth_class(12u)&&som_stealth_class(13u));
    assert(!som_stealth_class(0u)&&!som_stealth_class(3u));
    st.exposure[0]=100u;st.exposure[1]=100u;st.exposure[2]=200u;
    assert(som_stealth_hidden(&st,0,2u,10ul)&&!som_stealth_hidden(&st,1,0u,10ul)&&!som_stealth_hidden(&st,2,9u,10ul));
    st.reveal_until[0]=50ul;
    assert(!som_stealth_hidden(&st,0,2u,10ul)&&som_stealth_hidden(&st,0,2u,50ul));

    /* a monster ignores a hidden hero, sees a visible one */
    int hidden[3]={1,0,0},d[3]={40,-1,-1};
    assert(som_stealth_foe(&st,0,hidden,d,0,0,100ul));
    hidden[0]=0;
    assert(!som_stealth_foe(&st,0,hidden,d,0,0,101ul));
    hidden[0]=1;                                  /* seen a moment ago: still in mind */
    assert(!som_stealth_foe(&st,0,hidden,d,0,0,120ul));
    assert(som_stealth_foe(&st,0,hidden,d,0,0,101ul+SOM_STEALTH_SEEN));
    /* struck: alert for a while */
    assert(!som_stealth_foe(&st,1,hidden,d,0,1,500ul));
    assert(!som_stealth_foe(&st,1,hidden,d,0,0,500ul+SOM_STEALTH_ALERT-1ul));
    assert(som_stealth_foe(&st,1,hidden,d,0,0,500ul+SOM_STEALTH_ALERT));
    /* brushing past it too long gives the hero away */
    int close[3]={10,-1,-1};
    unsigned long f=2000ul;int held=1;
    for(unsigned i=0;i<SOM_STEALTH_TOUCH_FRAMES+1u;i++)held=som_stealth_foe(&st,2,hidden,close,0,0,f++);
    assert(!held);
    /* blind in a pool: even a visible hero goes unseen */
    int seen[3]={0,0,0},near[3]={30,60,-1};
    memset(&st,0,sizeof(st));
    assert(som_stealth_foe(&st,0,seen,near,1,0,10ul));
    /* blind, but a hero stays against it: found all the same (not a shield) */
    {
        int against[3]={10,-1,-1};unsigned long g=4000ul;int still=1;
        memset(&st,0,sizeof(st));
        for(unsigned i=0;i<SOM_STEALTH_TOUCH_FRAMES+1u;i++)still=som_stealth_foe(&st,0,hidden,against,1,0,g++);
        assert(!still);
        memset(&st,0,sizeof(st));
        /* A visible (non-stealth) party member in smoke is also detectable
         * by prolonged contact. Alternating heroes do not share contact time. */
        g=4500ul;
        for(unsigned i=0;i<SOM_STEALTH_TOUCH_FRAMES*2u;i++){
            int alternating[3]={i%2u?30:10,i%2u?10:30,-1};
            assert(som_stealth_foe(&st,0,seen,alternating,1,0,g++));
        }
        for(unsigned i=0;i<SOM_STEALTH_TOUCH_FRAMES;i++)still=som_stealth_foe(&st,0,seen,against,1,0,g++);
        assert(!still&&st.touch[0]==SOM_STEALTH_TOUCH_FRAMES);
        /* A newly spawned monster never inherits its predecessor's awareness. */
        som_stealth_foe_identity(&st,0,123u);
        assert(!st.alert_until[0]&&!st.seen_until[0]&&!st.touch[0]&&!st.unaware[0]);
        assert(som_stealth_foe(&st,0,hidden,d,0,0,g));
        som_stealth_foe_identity(&st,0,123u);
        assert(st.unaware[0]);
        /* One surprise strike reveals the attacker, even with two enemies in range. */
        st.unaware[1]=1;
        assert(!som_stealth_ambush(&st,0,0,1,65,40,g));
        assert(!som_stealth_ambush(&st,0,0,0,40,40,g));
        assert(som_stealth_ambush(&st,0,0,1,40,40,g)==40);
        assert(!som_stealth_ambush(&st,1,0,1,40,40,g));
        assert(st.alert_until[0]==g+SOM_STEALTH_ALERT&&st.reveal_until[0]==g+SOM_STEALTH_REVEAL);
        assert(som_stealth_ambush(&st,1,1,1,40,40,g)==40); /* different attacker */
        memset(&st,0,sizeof(st));
    }
    /* nobody in sight: nothing to hold */
    int far[3]={400,-1,-1};
    assert(!som_stealth_foe(&st,0,hidden,far,0,0,10ul));

    /* pools: grow, darken their middle, fade, two at most on this map */
    memset(&st,0,sizeof(st));
    som_shade_cast(&st,285u,100,100,1000ul);
    assert(som_shade_at(&st,285u,100,100,1000ul)==0u);
    assert(som_shade_at(&st,285u,100,100,1012ul)==256u);
    assert(som_shade_at(&st,285u,100+SOM_SHADE_RADIUS,100,1012ul)==0u);
    assert(som_shade_at(&st,284u,100,100,1012ul)==0u);
    assert(som_shade_at(&st,285u,100,100,1000ul+SOM_SHADE_FRAMES)==0u);
    assert(som_shade_dim(256u,256u)<SOM_STEALTH_HIDE);   /* a pool hides even by day */
    som_shade_cast(&st,285u,0,0,1100ul);som_shade_cast(&st,285u,300,0,1200ul);
    assert(som_shade_at(&st,285u,100,100,1250ul)==0u);   /* the oldest was replaced */
    assert(som_stealth_sneak_bonus(40u)==40u&&som_stealth_sneak_bonus(900u)==255u);
    puts("som_stealth_test: ok");
    return 0;
}
