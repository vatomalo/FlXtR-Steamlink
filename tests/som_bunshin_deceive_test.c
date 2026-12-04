/* Bunshin deception (src/som_bunshin_deceive.h). Real ROM:
 * tools/som_headless/scenarios/bunshin_deceive.txt. */
#include <assert.h>
#include <stdio.h>
#include "../src/som_bunshin_deceive.h"

int main(void){
    SomDeceive d;som_deceive_clear(&d);
    SomDeceiveFigure c[2]={{1,200,168},{1,200,232}};   /* clones above and below the hero at 200,200 */
    SomDeceiveAct a;
    /* far away: undecided */
    assert(som_deceive_decide(&d,0,500,500,200,200,c)==SOM_DECEIVE_NONE);
    /* deciding close to the hero (<= 64 px), even nearer a clone: the hero */
    assert(som_deceive_decide(&d,1,200,140,200,200,c)==SOM_DECEIVE_HERO&&d.fooled==0);
    d.belief[1]=SOM_DECEIVE_NONE;
    /* a monster above, from afar, goes for the upper clone */
    assert(som_deceive_decide(&d,0,200,100,200,200,c)==0&&d.fooled==1);
    assert(som_deceive_act(&d,0,200,100,200,200,c,&a)&&a.sy==1&&a.sx==0&&a.hold==SOM_DECEIVE_HOLD);
    /* off-axis: the longer axis first, the short one once > 4 px */
    assert(som_deceive_act(&d,0,150,150,200,200,c,&a)&&a.sx==1&&a.sy==1);
    /* it keeps its belief while the clone stands, even if the hero is nearer now */
    assert(som_deceive_decide(&d,0,200,190,200,200,c)==0);
    /* but the real hero within reach: nothing held or steered */
    assert(!som_deceive_act(&d,0,200,190,200,200,c,&a)&&!a.hold);
    /* the last clone standing is never a lure, even from afar */
    {
        SomDeceive e;som_deceive_clear(&e);
        SomDeceiveFigure one[2]={{1,200,168},{0,0,0}};
        assert(som_deceive_decide(&e,0,200,80,200,200,one)==SOM_DECEIVE_HERO&&e.fooled==0);
        SomDeceiveFigure two[2]={{1,200,168},{1,200,232}};
        assert(som_deceive_decide(&e,1,200,80,200,200,two)==0);
        two[1].alive=0;                               /* the other one pops: let go */
        assert(!som_deceive_act(&e,1,200,80,200,200,two,&a));
        assert(som_deceive_decide(&e,1,200,80,200,200,two)==SOM_DECEIVE_HERO);
    }
    /* the clone pops: decides again (now the hero) */
    c[0].alive=0;
    assert(som_deceive_decide(&d,0,200,190,200,200,c)==SOM_DECEIVE_HERO);
    assert(!som_deceive_act(&d,0,200,190,200,200,c,&a));
    /* a monster level with the hero to the right: the hero is nearest, not fooled */
    assert(som_deceive_decide(&d,1,260,200,200,200,c)==SOM_DECEIVE_HERO&&d.fooled==1);
    /* ties go to the hero */
    SomDeceiveFigure t[2]={{1,240,200},{0,0,0}};
    som_deceive_clear(&d);
    assert(som_deceive_decide(&d,2,220,200,200,200,t)==SOM_DECEIVE_HERO);
    /* bad slot */
    assert(som_deceive_decide(&d,3,0,0,0,0,t)==SOM_DECEIVE_HERO);
    /* commitment: a belief is not enough; time and closing distance are */
    {
        SomDeceive c;som_deceive_clear(&c);
        SomDeceiveFigure f[SOM_DECEIVE_CLONES]={{1,0,0},{1,0,200}};
        assert(som_deceive_decide(&c,0,100,0,300,0,f)==0);
        som_deceive_note(&c,0,1000ul,100);
        assert(!som_deceive_committed(&c,0,1005ul,80));          /* too soon */
        assert(!som_deceive_committed(&c,0,1020ul,96));          /* not closing */
        assert(som_deceive_committed(&c,0,1020ul,90));
        assert(!som_deceive_committed(&c,1,1020ul,0));           /* undecided */
    }
    /* reopened: near the hero it can be fooled once, then CLOSE holds again */
    {
        SomDeceive c;som_deceive_clear(&c);
        SomDeceiveFigure f[SOM_DECEIVE_CLONES]={{1,20,0},{1,20,60}};
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==SOM_DECEIVE_HERO);   /* close: him */
        som_deceive_reopen(&c,0);
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==0);                  /* the false opening */
        c.belief[0]=SOM_DECEIVE_NONE;                   /* used once: the next decision is the usual one */
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==SOM_DECEIVE_HERO);
    }
    printf("som_bunshin_deceive_test: ok\n");
    return 0;
}
