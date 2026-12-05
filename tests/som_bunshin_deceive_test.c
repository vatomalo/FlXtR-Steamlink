/* Bunshin deception (src/som_bunshin_deceive.h). Real ROM:
 * tools/som_headless/scenarios/bunshin_deceive.txt. */
#include <assert.h>
#include <stdio.h>
#include "../src/som_bunshin_deceive.h"

int main(void){
    SomDeceive d;som_deceive_clear(&d);
    SomDeceiveFigure c[SOM_DECEIVE_CLONES]={{1,200,168,0,0},{1,200,232,0,0}};   /* clones above and below the hero at 200,200 */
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
        SomDeceiveFigure one[SOM_DECEIVE_CLONES]={{1,200,168,0,0},{0,0,0,0,0}};
        assert(som_deceive_decide(&e,0,200,80,200,200,one)==SOM_DECEIVE_HERO&&e.fooled==0);
        SomDeceiveFigure two[SOM_DECEIVE_CLONES]={{1,200,168,0,0},{1,200,232,0,0}};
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
    SomDeceiveFigure t[SOM_DECEIVE_CLONES]={{1,240,200,0,0},{0,0,0,0,0}};
    som_deceive_clear(&d);
    assert(som_deceive_decide(&d,2,220,200,200,200,t)==SOM_DECEIVE_HERO);
    /* bad slot */
    assert(som_deceive_decide(&d,3,0,0,0,0,t)==SOM_DECEIVE_HERO);
    /* commitment: a belief is not enough; time and closing distance are */
    {
        SomDeceive c;som_deceive_clear(&c);
        SomDeceiveFigure f[SOM_DECEIVE_CLONES]={{1,0,0,0,0},{1,0,200,0,0}};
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
        SomDeceiveFigure f[SOM_DECEIVE_CLONES]={{1,20,0,0,0},{1,20,60,0,0}};
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==SOM_DECEIVE_HERO);   /* close: him */
        som_deceive_reopen(&c,0);
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==0);                  /* the false opening */
        c.belief[0]=SOM_DECEIVE_NONE;                   /* used once: the next decision is the usual one */
        assert(som_deceive_decide(&c,0,0,0,50,0,f)==SOM_DECEIVE_HERO);
    }
    {   /* Several Ninjas (6.4): P1 has two clones, P2 one. P2's last
         * clone is never a lure, though P1 has two out; P1's are. */
        SomDeceive c;som_deceive_clear(&c);
        SomDeceiveFigure f[SOM_DECEIVE_CLONES]={
            {1,400,100,0,11},{1,400,300,0,12},     /* P1 (owner 0) */
            {0,0,0,1,0},{0,0,0,1,0},
            {1,100,200,2,31},{0,0,0,2,0}};         /* P3's last clone */
        /* nearest figure to a monster at 90,120 is P3's clone: not a lure, so
         * the real hero at 200,200 or P1's clones decide; P1's are farther */
        assert(som_deceive_decide(&c,0,90,120,600,600,f)==SOM_DECEIVE_NONE);   /* nothing in sight */
        assert(som_deceive_decide(&c,1,400,60,600,600,f)==0&&c.belief_id[1]==11u);
        /* a recast puts a new clone (id 13) in the same place in the layout:
         * not the one it chased, it decides again */
        f[0].id=13;
        assert(som_deceive_decide(&c,1,400,60,600,600,f)==0&&c.belief_id[1]==13u&&c.prev_id[1]==11u);
        SomDeceiveAct a;
        assert(som_deceive_act(&c,1,400,60,600,600,f,&a)&&a.sy==1);
        /* P1 down to one clone: his last is protected, whatever P3 has */
        f[1].alive=0;f[5]=(SomDeceiveFigure){1,120,200,2,32};
        assert(!som_deceive_act(&c,1,400,60,600,600,f,&a));
        assert(som_deceive_decide(&c,1,400,60,600,600,f)==SOM_DECEIVE_NONE);   /* P3's two too far */
        assert(som_deceive_decide(&c,2,110,150,600,600,f)==4&&c.belief_id[2]==31u);   /* P3 now has two */
        /* maximum deception: after SOM_DECEIVE_MAX_FRAMES it sees through
         * clone 31 and goes for the hero while 31 stands, then may decide again */
        som_deceive_note(&c,2,1000ul,50);
        assert(!som_deceive_expire(&c,2,1000ul+SOM_DECEIVE_MAX_FRAMES-1u));
        assert(som_deceive_expire(&c,2,1000ul+SOM_DECEIVE_MAX_FRAMES)&&c.belief[2]==SOM_DECEIVE_HERO);
        assert(som_deceive_decide(&c,2,110,150,600,600,f)==SOM_DECEIVE_HERO);
        f[4].alive=0;f[3]=(SomDeceiveFigure){1,110,170,1,21};f[2]=(SomDeceiveFigure){1,110,600,1,22};
        assert(som_deceive_decide(&c,2,110,150,600,600,f)==3);                 /* 31 gone: P2's clone */
        /* a new pool lets a monster that went for the hero decide again */
        c.belief[0]=SOM_DECEIVE_HERO;som_deceive_new_figures(&c);
        assert(c.belief[0]==SOM_DECEIVE_NONE);
    }
    printf("som_bunshin_deceive_test: ok\n");
    return 0;
}
