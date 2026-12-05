/* Enemy intent arbitration (src/som_enemy_intent.h, Phase F-I 7). */
#include "../src/som_enemy_intent.h"
#include <assert.h>
#include <stdio.h>

static int wall_x;    /* a wall on x == wall_x (0: none) */
static int open_fn(void *ctx,int x,int y,int sx,int sy){
    (void)ctx;(void)y;(void)sy;
    return !(wall_x&&x+sx==wall_x);
}
static SomIntentActor live(int x,int y){SomIntentActor a;memset(&a,0,sizeof(a));a.valid=1;a.x=x;a.y=y;return a;}

int main(void){
    SomIntentBoard b;som_intent_board_clear(&b);
    /* 1. tactics alone: its steer is the result */
    som_intent_begin(&b,100);
    SomIntent *p=som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"approach");
    som_intent_steer(p,1,0,0);p->hold=12;
    SomIntentActor a=live(100,100);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].move==SOM_IMOVE_STEER&&b.s[0].sx==1&&b.s[0].hold==12&&b.s[0].chosen==0);

    /* 2. the spec's Hunter: a withdrawal (discipline, defensive) beats the
     * clone it believes in (perception), which beats tactics */
    som_intent_begin(&b,101);
    p=som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,0);
    p=som_intent_propose(&b,0,SOM_ISRC_DECEPTION,SOM_IL_PERCEPTION,SOM_IOBJ_CHASE_CLONE,SOM_IMOVE_STEER,"clone 7");
    som_intent_steer(p,0,1,0);p->hold=20;
    p=som_intent_propose(&b,0,SOM_ISRC_DISCIPLINE,SOM_IL_DEFENSIVE,SOM_IOBJ_WITHDRAW,SOM_IMOVE_STEER,"withdraw");
    som_intent_steer(p,-1,0,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].chosen==2&&b.s[0].sx==-1&&b.s[0].sy==0&&b.s[0].walk==1);
    assert(b.s[0].p[0].status==SOM_IST_OUTRANKED&&b.s[0].p[1].status==SOM_IST_OUTRANKED);
    assert(b.s[0].hold==0);                                   /* the outranked chase's hold dropped */
    {char line[256];som_intent_describe(&b.s[0],line,sizeof(line));
     assert(strstr(line,"final: withdraw (discipline")&&strstr(line,"rejected deception chase clone: outranked"));}

    /* 3. an order to close in yields to the clone; an order to hold does not */
    som_intent_begin(&b,102);
    p=som_intent_propose(&b,1,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_PRESSURE,SOM_IMOVE_STEER,"press");som_intent_steer(p,1,0,1);
    p=som_intent_propose(&b,1,SOM_ISRC_DECEPTION,SOM_IL_PERCEPTION,SOM_IOBJ_CHASE_CLONE,SOM_IMOVE_STEER,"");som_intent_steer(p,0,-1,0);
    som_intent_resolve(&b,1,&a,open_fn,NULL);
    assert(b.s[1].chosen==1&&b.s[1].sy==-1);
    som_intent_begin(&b,103);
    p=som_intent_propose(&b,1,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_HOLD,SOM_IMOVE_STEER,"hold the line");som_intent_steer(p,1,0,1);
    p=som_intent_propose(&b,1,SOM_ISRC_DECEPTION,SOM_IL_PERCEPTION,SOM_IOBJ_CHASE_CLONE,SOM_IMOVE_STEER,"");som_intent_steer(p,0,-1,0);
    som_intent_resolve(&b,1,&a,open_fn,NULL);
    assert(b.s[1].chosen==0&&b.s[1].sx==1);

    /* 4. the Knight's guard (defensive, hold ground) is not undone by a
     * tactic's retreat steering */
    som_intent_begin(&b,104);
    p=som_intent_propose(&b,2,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_RETREAT,SOM_IMOVE_STEER,"");som_intent_steer(p,-1,-1,0);
    p=som_intent_propose(&b,2,SOM_ISRC_DISCIPLINE,SOM_IL_DEFENSIVE,SOM_IOBJ_GUARD,SOM_IMOVE_GROUND,"guard");p->tx=140;p->ty=100;
    som_intent_resolve(&b,2,&a,open_fn,NULL);
    assert(b.s[2].move==SOM_IMOVE_GROUND&&b.s[2].tx==140);

    /* 5. actor states: forced (hurt or a pull) and committed refuse movement;
     * telegraph holds compose while forced, not while committed */
    som_intent_begin(&b,105);
    p=som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,0);
    p=som_intent_propose(&b,0,SOM_ISRC_TELL,SOM_IL_TACTIC,SOM_IOBJ_TELEGRAPH,SOM_IMOVE_NONE,"wind-up");p->hold=18;
    a.hurt=1;som_intent_resolve(&b,0,&a,open_fn,NULL);a.hurt=0;
    assert(b.s[0].move==SOM_IMOVE_NONE&&b.s[0].state==SOM_IST_FORCED&&b.s[0].hold==18);
    assert(b.s[0].p[0].status==SOM_IST_FORCED&&b.s[0].p[1].status==SOM_IST_COMPOSED);
    som_intent_begin(&b,106);
    som_intent_force(&b,0,SOM_ISRC_FORCED,10,"Event Horizon");
    p=som_intent_propose(&b,0,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_RETREAT,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].move==SOM_IMOVE_NONE&&b.s[0].p[0].status==SOM_IST_FORCED);
    {char line[160];som_intent_describe(&b.s[0],line,sizeof(line));assert(strstr(line,"forced movement: Event Horizon"));}
    som_intent_begin(&b,116);                                /* the pull is over */
    p=som_intent_propose(&b,0,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_RETREAT,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].move==SOM_IMOVE_STEER);
    som_intent_begin(&b,117);
    p=som_intent_propose(&b,0,SOM_ISRC_TELL,SOM_IL_TACTIC,SOM_IOBJ_TELEGRAPH,SOM_IMOVE_NONE,"");p->hold=18;
    a.attacking=1;som_intent_resolve(&b,0,&a,open_fn,NULL);a.attacking=0;
    assert(b.s[0].hold==0&&b.s[0].state==SOM_IST_COMMITTED);

    /* 5b. a brace marked through_hurt holds during the game's knockback,
     * not during a proxy pull */
    som_intent_begin(&b,140);
    p=som_intent_propose(&b,0,SOM_ISRC_DISCIPLINE,SOM_IL_DEFENSIVE,SOM_IOBJ_GUARD,SOM_IMOVE_ANCHOR,"brace");
    p->tx=90;p->ty=100;p->through_hurt=1;
    a.hurt=1;som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].move==SOM_IMOVE_ANCHOR&&b.s[0].tx==90);
    som_intent_begin(&b,141);som_intent_force(&b,0,SOM_ISRC_FORCED,5,"Kusarigama coil");
    p=som_intent_propose(&b,0,SOM_ISRC_DISCIPLINE,SOM_IL_DEFENSIVE,SOM_IOBJ_GUARD,SOM_IMOVE_ANCHOR,"brace");p->through_hurt=1;
    som_intent_resolve(&b,0,&a,open_fn,NULL);a.hurt=0;
    assert(b.s[0].move==SOM_IMOVE_NONE&&b.s[0].p[0].status==SOM_IST_FORCED);
    b.s[0].forced_src=0xFFu;b.s[0].forced_until=0;              /* (the coil is over) */
    /* 6. the familiar: every enemy intent refused */
    som_intent_begin(&b,118);
    p=som_intent_propose(&b,1,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_PRESSURE,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,1);
    p=som_intent_propose(&b,1,SOM_ISRC_TELL,SOM_IL_TACTIC,SOM_IOBJ_TELEGRAPH,SOM_IMOVE_NONE,"");p->hold=18;
    a.controlled=1;som_intent_resolve(&b,1,&a,open_fn,NULL);a.controlled=0;
    assert(b.s[1].move==SOM_IMOVE_NONE&&b.s[1].hold==0&&b.s[1].p[0].status==SOM_IST_CONTROLLED);

    /* 7. stealth: the way toward a hidden hero is clipped, the rest kept;
     * with nothing left, it stops the way toward */
    som_intent_begin(&b,119);
    p=som_intent_propose(&b,2,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_FLANK,SOM_IMOVE_STEER,"");som_intent_steer(p,1,1,0);
    som_intent_no_toward(&b,2,SOM_ISRC_STEALTH,160,100);   /* hidden hero to the right */
    som_intent_resolve(&b,2,&a,open_fn,NULL);
    assert(b.s[2].move==SOM_IMOVE_STEER&&b.s[2].sx==0&&b.s[2].sy==1&&b.s[2].clipped==1u);
    som_intent_begin(&b,120);
    p=som_intent_propose(&b,2,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,0);
    som_intent_no_toward(&b,2,SOM_ISRC_STEALTH,160,100);
    som_intent_resolve(&b,2,&a,open_fn,NULL);
    assert(b.s[2].move==SOM_IMOVE_GROUND&&b.s[2].tx==160);
    som_intent_begin(&b,121);                              /* no mover at all: still stops toward */
    som_intent_no_toward(&b,2,SOM_ISRC_STEALTH,160,100);
    som_intent_resolve(&b,2,&a,open_fn,NULL);
    assert(b.s[2].move==SOM_IMOVE_GROUND);

    /* 7b. stealth targets the HIDDEN hero, not the nearest: a visible hero
     * 10 px to its right, a hidden one 100 px below. Only the hidden one
     * is constrained: it may still close in on the visible hero (x) but
     * not go down (y). */
    {
        const int present[3]={1,1,0},hx[3]={110,100,0},hy[3]={100,200,0};
        som_intent_begin(&b,130);
        assert(som_intent_stealth_constraints(&b,1,0x2u,present,hx,hy)==1u);
        assert(b.s[1].nnt==1&&b.s[1].nt[0].tx==100&&b.s[1].nt[0].ty==200);
        p=som_intent_propose(&b,1,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,1,1,0);
        som_intent_resolve(&b,1,&a,open_fn,NULL);
        assert(b.s[1].move==SOM_IMOVE_STEER&&b.s[1].sx==1&&b.s[1].sy==0&&b.s[1].clipped==2u);
        /* no mover: it stops only the way toward the hidden hero */
        som_intent_begin(&b,131);
        som_intent_stealth_constraints(&b,1,0x2u,present,hx,hy);
        som_intent_resolve(&b,1,&a,open_fn,NULL);
        assert(b.s[1].move==SOM_IMOVE_GROUND&&b.s[1].ground_all&&b.s[1].tx==100&&b.s[1].ty==200);
        /* nobody hidden: no constraint at all (the visible hero is free game) */
        som_intent_begin(&b,132);
        assert(som_intent_stealth_constraints(&b,1,0x0u,present,hx,hy)==0u&&b.s[1].nnt==0);
        /* two hidden heroes: one constraint each; a hidden hero off its
         * layer (present 0) adds none */
        const int present2[3]={1,1,0},hx2[3]={60,100,140},hy2[3]={100,200,100};
        som_intent_begin(&b,133);
        assert(som_intent_stealth_constraints(&b,1,0x7u,present2,hx2,hy2)==2u);
        p=som_intent_propose(&b,1,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,-1,1,0);
        som_intent_resolve(&b,1,&a,open_fn,NULL);
        assert(b.s[1].sx==0&&b.s[1].sy==0&&b.s[1].move==SOM_IMOVE_GROUND&&b.s[1].ground_all&&b.s[1].nnt==2);
    }
    /* 8. walls: a blocked diagonal keeps its open axis; blocked every way: kept, reported */
    som_intent_begin(&b,122);wall_x=101;
    p=som_intent_propose(&b,0,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_FLANK,SOM_IMOVE_STEER,"");som_intent_steer(p,1,1,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].sx==0&&b.s[0].sy==1);
    som_intent_begin(&b,123);
    p=som_intent_propose(&b,0,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_FLANK,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);wall_x=0;
    assert(b.s[0].move==SOM_IMOVE_STEER&&b.s[0].sx==1&&b.s[0].wall);   /* reported, not refused */

    /* 9. invalid actor: nothing; equal ranks: the first proposal */
    som_intent_begin(&b,124);
    p=som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,SOM_IOBJ_APPROACH,SOM_IMOVE_STEER,"");som_intent_steer(p,1,0,0);
    a.valid=0;som_intent_resolve(&b,0,&a,open_fn,NULL);a.valid=1;
    assert(b.s[0].move==SOM_IMOVE_NONE&&b.s[0].p[0].status==SOM_IST_INVALID);
    som_intent_begin(&b,125);
    p=som_intent_propose(&b,0,SOM_ISRC_COHORT,SOM_IL_ORDER,SOM_IOBJ_PRESSURE,SOM_IMOVE_STEER,"a");som_intent_steer(p,1,0,1);
    p=som_intent_propose(&b,0,SOM_ISRC_ORDER,SOM_IL_ORDER,SOM_IOBJ_FLANK,SOM_IMOVE_STEER,"b");som_intent_steer(p,-1,0,1);
    som_intent_resolve(&b,0,&a,open_fn,NULL);
    assert(b.s[0].chosen==0);
    /* bounded: a ninth proposal is refused, not written past the array */
    som_intent_begin(&b,126);
    for(unsigned i=0;i<SOM_INTENT_MAX;i++)assert(som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,0,SOM_IMOVE_NONE,""));
    assert(!som_intent_propose(&b,0,SOM_ISRC_TACTIC,SOM_IL_TACTIC,0,SOM_IMOVE_NONE,""));
    printf("som_enemy_intent_test: ok\n");
    return 0;
}
