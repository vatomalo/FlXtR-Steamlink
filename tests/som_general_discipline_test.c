#include <assert.h>
#include <stdio.h>
#include "../src/som_general_discipline.h"

static SomGdView view(int hx,int hy,int attacking,unsigned hp){
    SomGdView v;memset(&v,0,sizeof(v));
    v.mx=100;v.my=100;v.hero=0;v.hx=hx;v.hy=hy;v.d=abs(hx-100)+abs(hy-100);
    v.hero_attacking=attacking;v.hp=hp;
    v.present[0]=1;v.ax[0]=hx;v.ay[0]=hy;v.attacker[0]=attacking;
    v.reach_ok[0]=v.reach_ok[1]=v.reach_ok[2]=1;
    v.hit_by=-1;
    if(hp<300u&&attacking){v.hit_by=0;v.hit_kind=SOM_GD_HIT_WEAPON;}   /* the attacker's blow */
    else if(hp<300u)v.hit_kind=SOM_GD_HIT_UNKNOWN;
    return v;
}
int main(void){
    SomGdLive g;SomGdAct a;SomGdView v;
    /* front: the quarter it faces */
    assert(som_gd_front(1,0,100,100,130,110));
    assert(!som_gd_front(1,0,100,100,110,130));          /* more across than along: side */
    assert(!som_gd_front(1,0,100,100,70,100));           /* behind */
    assert(som_gd_absorb(20u)==15u&&som_gd_absorb(1u)==1u&&som_gd_absorb(0u)==0u);

    /* far: nothing */
    som_gd_clear(&g);g.hp=300;
    v=view(200,100,0,300);som_gd_knight(&g,&v,10ul,&a);
    assert(g.stage==SOM_GD_IDLE&&!a.event);
    /* a hero comes close: guard toward it, held */
    v=view(140,104,0,300);som_gd_knight(&g,&v,11ul,&a);
    assert(g.stage==SOM_GD_GUARD&&g.gx==1&&g.gy==0&&a.hold_ground&&a.brace&&a.hold&&a.tell==SOM_GD_TELL_GUARD);
    /* a front melee hit: mostly absorbed, the counter cue starts */
    v=view(124,100,1,280);som_gd_knight(&g,&v,20ul,&a);
    assert(a.refund==15u&&g.stage==SOM_GD_CUE&&g.hp==295u&&a.tell==SOM_GD_TELL_CUE&&a.brace);
    /* the cue runs; the hero stays: the strike lands at its end */
    v=view(124,100,0,295);
    for(unsigned long f=21ul;f<20ul+SOM_GD_COUNTER_CUE;f++){som_gd_knight(&g,&v,f,&a);assert(!a.strike);}
    som_gd_knight(&g,&v,20ul+SOM_GD_COUNTER_CUE,&a);
    assert(a.strike&&a.strike_hero==0u&&g.struck==1u&&g.stage==SOM_GD_IDLE);
    /* cooldown: no new guard at once */
    som_gd_knight(&g,&v,40ul,&a);assert(g.stage==SOM_GD_IDLE);

    /* the hero steps out of the cue: the counter misses */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,290);som_gd_knight(&g,&v,2ul,&a);assert(g.stage==SOM_GD_CUE);
    v=view(170,100,0,297);som_gd_knight(&g,&v,2ul+SOM_GD_COUNTER_CUE,&a);
    assert(!a.strike&&g.missed==1u);

    /* a hit from behind breaks the guard: no refund, an opening */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);   /* guards to the right */
    v=view(76,100,1,280);som_gd_knight(&g,&v,5ul,&a);    /* struck from the left */
    assert(!a.refund&&!a.brace&&g.stage==SOM_GD_IDLE&&g.broken==1u&&g.cool_until==5ul+SOM_GD_COOLDOWN&&!strcmp(a.event,"guard broken (side or rear)"));
    /* magic from range (nobody attacking in front): not blocked */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(130,100,0,270);som_gd_knight(&g,&v,3ul,&a);
    assert(!a.refund&&g.broken==1u&&!strcmp(a.event,"guard broken (unseen hit)"));
    /* two heroes swinging, one in front, one behind: the blow is the one
     * BEHIND (the game's record): broken, whoever stands in front */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,280);v.present[1]=v.attacker[1]=1;v.ax[1]=76;v.ay[1]=100;v.hit_by=1;
    som_gd_knight(&g,&v,4ul,&a);assert(!a.refund&&!strcmp(a.event,"guard broken (side or rear)"));
    /* ...and the same two with the blow from the one in FRONT: blocked
     * (before: broken, as soon as anyone behind swung) */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,280);v.present[1]=v.attacker[1]=1;v.ax[1]=76;v.ay[1]=100;v.hit_by=0;
    som_gd_knight(&g,&v,4ul,&a);assert(a.refund&&g.target==0u);
    /* a front hero swinging but the blow came from somebody else's spell:
     * not absorbed (before: absorbed because the front hero swung) */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,280);v.hit_by=-1;v.hit_kind=SOM_GD_HIT_MAGIC;
    som_gd_knight(&g,&v,4ul,&a);assert(!a.refund&&!strcmp(a.event,"guard broken (magic)"));
    /* the nearest hero idle, a second one striking from the front: blocked, its counter */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(90,96,0,290);v.present[1]=v.attacker[1]=1;v.ax[1]=124;v.ay[1]=100;v.hit_by=1;v.hit_kind=SOM_GD_HIT_WEAPON;
    som_gd_knight(&g,&v,4ul,&a);assert(a.refund&&g.target==1u);
    som_gd_knight(&g,&v,4ul+SOM_GD_COUNTER_CUE,&a);assert(a.strike&&a.strike_hero==1u);
    /* a wall between them when the cue ends: the counter does not pass */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    v=view(124,100,1,280);som_gd_knight(&g,&v,2ul,&a);assert(g.stage==SOM_GD_CUE);
    v=view(124,100,0,295);v.reach_ok[0]=0;som_gd_knight(&g,&v,2ul+SOM_GD_COUNTER_CUE,&a);
    assert(!a.strike&&!strcmp(a.event,"counter misses (blocked)"));
    /* the guard ends by itself */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);som_gd_knight(&g,&v,1ul,&a);
    som_gd_knight(&g,&v,1ul+SOM_GD_GUARD_FRAMES,&a);assert(g.stage==SOM_GD_IDLE&&a.event);
    /* busy (its own attack): no guard */
    som_gd_clear(&g);g.hp=300;
    v=view(130,100,0,300);v.busy=1;som_gd_knight(&g,&v,1ul,&a);assert(g.stage==SOM_GD_IDLE);

    /* protect: a hero near its ward, beyond guard reach: it moves between */
    som_gd_clear(&g);g.hp=300;
    v=view(260,100,0,300);v.ward=1;v.wx=180;v.wy=100;
    som_gd_knight(&g,&v,1ul,&a);
    assert(g.stage==SOM_GD_PROTECT&&a.sx==1&&a.sy==0&&a.event);   /* toward 200,100 */
    v.mx=200;som_gd_knight(&g,&v,2ul,&a);assert(!a.sx&&!a.sy&&!a.event);
    /* Hunter: marks the isolated hero, not the nearest */
    som_gd_clear(&g);
    v=view(130,100,0,300);                       /* hero 0 near, next to hero 1 */
    v.present[1]=1;v.ax[1]=140;v.ay[1]=100;
    v.present[2]=1;v.ax[2]=100;v.ay[2]=200;      /* hero 2 alone below */
    assert(som_gd_isolated(&v)==2);
    som_gd_hunter(&g,&v,1ul,&a);
    assert(g.mark==2u&&a.event&&a.sy==1&&a.sx==0&&a.tell==SOM_GD_TELL_HUNT&&a.hold==12u);
    som_gd_hunter(&g,&v,2ul,&a);assert(!a.event&&a.walk==1);   /* same mark: no new event */
    /* hero 1 drifts a little apart: not enough to change the mark */
    v.ax[1]=150;som_gd_hunter(&g,&v,2ul,&a);assert(g.mark==2u);
    v.ax[1]=140;
    /* its own blow ends: withdraw away from the nearest, swing held */
    v.busy=1;som_gd_hunter(&g,&v,3ul,&a);
    v.busy=0;som_gd_hunter(&g,&v,4ul,&a);
    assert(g.stage==SOM_GD_WITHDRAW&&a.sx==-1&&a.hold&&a.walk==2&&!strcmp(a.event,"strikes and withdraws"));
    som_gd_hunter(&g,&v,10ul,&a);assert(a.sx==-1&&a.hold);
    som_gd_hunter(&g,&v,4ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    /* a swing up close: withdraw, but not again within the cooldown */
    som_gd_clear(&g);v=view(120,100,1,300);
    som_gd_hunter(&g,&v,1ul,&a);assert(!strcmp(a.event,"withdraws from a swing"));
    som_gd_hunter(&g,&v,1ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    som_gd_hunter(&g,&v,2ul+SOM_GD_WITHDRAW_FRAMES,&a);assert(g.stage==SOM_GD_STALK);
    /* alone: the only hero is the mark; close enough: no steering */
    som_gd_clear(&g);v=view(110,100,0,300);som_gd_hunter(&g,&v,1ul,&a);
    assert(g.mark==0u&&!a.sx&&!a.sy);
    /* Monk: presses in on the nearest, its swing free */
    som_gd_clear(&g);g.hp=300;g.next_palm=1000ul;
    v=view(160,100,0,300);som_gd_monk(&g,&v,1ul,&a);
    assert(g.stage==SOM_GD_PRESS&&a.sx==1&&a.walk==1&&!a.hold&&!strcmp(a.event,"presses in"));
    /* a swing starts 30 px away: it reads it; the hit is caught whole */
    v=view(130,100,1,300);v.starting[0]=1;som_gd_monk(&g,&v,2ul,&a);
    assert(g.stage==SOM_GD_READ&&a.tell==SOM_GD_TELL_READ&&!strcmp(a.event,"reads the swing"));
    v.starting[0]=0;v.hp=270;som_gd_monk(&g,&v,8ul,&a);
    assert(a.refund==30u&&g.hp==300u&&g.stage==SOM_GD_CUE&&g.intercepted==1u);
    v.hp=300;som_gd_monk(&g,&v,8ul+SOM_GD_RIPOSTE_CUE,&a);
    assert(a.strike&&!a.heavy&&a.kind==SOM_GD_STRIKE_RIPOSTE&&!strcmp(a.event,"riposte lands"));
    /* no new read inside its cooldown */
    v.starting[0]=1;som_gd_monk(&g,&v,20ul,&a);assert(g.stage!=SOM_GD_READ);
    /* a read with no hit runs out */
    som_gd_clear(&g);g.hp=300;g.next_palm=1000ul;
    v=view(130,100,1,300);v.starting[0]=1;som_gd_monk(&g,&v,1ul,&a);
    v.starting[0]=0;som_gd_monk(&g,&v,1ul+SOM_GD_READ_FRAMES,&a);
    assert(g.stage==SOM_GD_IDLE&&!strcmp(a.event,"read nothing"));
    /* close: the palm winds up (long telegraph), heavy, lands if still close */
    som_gd_clear(&g);g.hp=300;
    v=view(120,100,0,300);som_gd_monk(&g,&v,5ul,&a);
    assert(g.stage==SOM_GD_CUE&&a.tell==SOM_GD_TELL_PALM&&g.next_palm==5ul+SOM_GD_PALM_EVERY);
    som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE-1ul,&a);assert(!a.strike&&a.tell==SOM_GD_TELL_PALM);
    som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE,&a);
    assert(a.strike&&a.heavy&&a.kind==SOM_GD_STRIKE_PALM&&g.palms==1u);
    /* stepped out of the palm: misses */
    som_gd_clear(&g);g.hp=300;
    v=view(120,100,0,300);som_gd_monk(&g,&v,5ul,&a);
    v=view(160,100,0,300);som_gd_monk(&g,&v,5ul+SOM_GD_PALM_CUE,&a);
    assert(!a.strike&&!strcmp(a.event,"palm strike misses"));
    /* via the class switch */
    som_gd_clear(&g);v=view(160,100,0,300);som_gd_frame(&g,5u,&v,1ul,&a);assert(g.stage==SOM_GD_PRESS);
    /* cohort: imperial line holds until pressed, then roles */
    {
        SomGdCohort c;memset(&c,0,sizeof(c));
        SomGdMember mm[2];memset(mm,0,sizeof(mm));
        SomGdOrder ord[2];
        mm[0].live=mm[1].live=1;mm[0].hp_pct=mm[1].hp_pct=100;
        mm[0].x=100;mm[0].y=140;mm[1].x=100;mm[1].y=70;
        v=view(200,100,0,300);                            /* hero 100 px right of the general */
        assert(!som_gd_cohort(&c,5u,&v,mm,1ul,ord));      /* imperial: not pressed */
        assert(!c.advancing&&ord[0].role==SOM_GD_ROLE_HOLD&&ord[0].hold&&ord[1].hold);
        /* line spots: (100,124) and (100,76): member 0 at y 140 steps up */
        assert(ord[0].sy==-1);
        /* the general is struck (HP -12%): advance */
        v.hp=260;assert(!strcmp(som_gd_cohort(&c,5u,&v,mm,2ul,ord),"orders the advance"));
        /* the nearer (member 1) presses, swing free */
        assert(c.advancing&&ord[1].role==SOM_GD_ROLE_PRESS&&!ord[1].hold&&ord[1].sx==1);
        /* the flanker goes to the far side of the target from the presser */
        const int fl=ord[0].role==SOM_GD_ROLE_FLANK?0:1;
        assert(ord[fl].sx==1);
        /* member 0 comes a little nearer than the presser: roles kept */
        mm[0].x=196;mm[0].y=112;mm[1].x=196;mm[1].y=110;   /* 16 vs 14 px */
        som_gd_cohort(&c,5u,&v,mm,3ul,ord);assert(ord[1].role==SOM_GD_ROLE_PRESS);
        mm[0].x=198;mm[0].y=100;mm[1].x=150;mm[1].y=100;   /* 2 vs 50 px: hand over */
        som_gd_cohort(&c,5u,&v,mm,3ul,ord);assert(ord[0].role==SOM_GD_ROLE_PRESS);
        /* injured: falls back; ranged: keeps its distance */
        mm[0].hp_pct=20;mm[1].ranged=1;mm[1].x=180;mm[1].y=100;
        som_gd_cohort(&c,5u,&v,mm,3ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_FALLBACK&&ord[1].role==SOM_GD_ROLE_ZONE&&ord[1].sx==-1);
        /* self-defense: a holding member near a hero never holds its swing */
        memset(&c,0,sizeof(c));mm[0].hp_pct=100;mm[1].ranged=0;mm[0].x=190;mm[0].y=100;
        v=view(200,100,0,300);som_gd_cohort(&c,5u,&v,mm,1ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_HOLD&&!ord[0].hold);
        /* wolves: the pack goes at once; goblins wait for the chief */
        memset(&c,0,sizeof(c));v=view(200,100,0,300);
        assert(som_gd_cohort(&c,2u,&v,mm,1ul,ord)&&c.advancing);
        memset(&c,0,sizeof(c));assert(!som_gd_cohort(&c,1u,&v,mm,1ul,ord)&&!c.advancing);
        v=view(150,100,0,300);assert(som_gd_cohort(&c,1u,&v,mm,2ul,ord)&&c.advancing);
        /* ninjas: nobody presses, both flank, on opposite sides */
        memset(&c,0,sizeof(c));mm[0].x=100;mm[0].y=130;mm[1].x=100;mm[1].y=70;
        v=view(200,100,0,300);som_gd_cohort(&c,4u,&v,mm,1ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_FLANK&&ord[1].role==SOM_GD_ROLE_FLANK);
        mm[0].ranged=mm[1].ranged=1;som_gd_cohort(&c,4u,&v,mm,2ul,ord);   /* throwers too */
        assert(ord[0].role==SOM_GD_ROLE_FLANK&&ord[1].role==SOM_GD_ROLE_FLANK);
        mm[0].ranged=mm[1].ranged=0;
        /* undead: native */
        memset(&c,0,sizeof(c));assert(!som_gd_cohort(&c,3u,&v,mm,1ul,ord)&&ord[0].role==SOM_GD_ROLE_NONE);
    }
    /* The general orders' target skips a hero hidden from the general: its
     * preferred hero (score 5) is hidden, so the visible one (2) is chosen */
    {
        const unsigned score[3]={5,2,1};const int eligible[3]={1,1,0};
        assert(som_gd_order_target(score,eligible,0x0u)==0);   /* all seen: the preferred */
        assert(som_gd_order_target(score,eligible,0x1u)==1);   /* preferred hidden: the visible one */
        assert(som_gd_order_target(score,eligible,0x3u)==-1);  /* every eligible hero hidden: none */
        const int none[3]={0,0,0};
        assert(som_gd_order_target(score,none,0x0u)==-1);
        const unsigned tie[3]={3,3,3};const int all[3]={1,1,1};
        assert(som_gd_order_target(tie,all,0x1u)==1);         /* ties: the lower visible index */
    }
    /* Section 19: class-aware cohort orders (som_gd_cohort_class) */
    {
        SomGdCohort c;SomGdMember mm[2];SomGdOrder ord[2];
        #define FRESH() do{memset(&c,0,sizeof(c));memset(mm,0,sizeof(mm));mm[0].live=mm[1].live=1;\
            mm[0].hp_pct=mm[1].hp_pct=100;mm[0].x=100;mm[0].y=140;mm[1].x=100;mm[1].y=70;}while(0)
        /* Knight, imperial line not yet pressed: both melee guard in front of it */
        FRESH();v=view(200,100,0,300);
        som_gd_cohort_class(&c,5u,3u,-1,&v,mm,1ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_GUARD&&ord[1].role==SOM_GD_ROLE_GUARD&&ord[0].sx==1&&ord[1].sx==1);
        /* struck: the nearer presses the approaching hero, the other guards */
        v.hp=260;assert(!strcmp(som_gd_cohort_class(&c,5u,3u,-1,&v,mm,2ul,ord),"orders the advance"));
        assert((ord[0].role==SOM_GD_ROLE_PRESS)+(ord[1].role==SOM_GD_ROLE_PRESS)==1);
        assert((ord[0].role==SOM_GD_ROLE_GUARD)+(ord[1].role==SOM_GD_ROLE_GUARD)==1);
        /* the general below 35%: the retreat; melee guard it */
        v.hp=90;assert(!strcmp(som_gd_cohort_class(&c,5u,3u,-1,&v,mm,40ul,ord),"orders the retreat"));
        assert(c.retreating&&ord[0].role==SOM_GD_ROLE_FALLBACK&&ord[1].role==SOM_GD_ROLE_FALLBACK);     /* first everybody falls back... */
        assert(ord[0].sx<=0&&ord[1].sx<=0&&ord[0].walk&&ord[1].walk);                                    /* ...away from the hero */
        som_gd_cohort_class(&c,5u,3u,-1,&v,mm,41ul+SOM_GD_BREAK_OFF,ord);
        assert(c.retreating&&ord[0].role==SOM_GD_ROLE_GUARD&&ord[1].role==SOM_GD_ROLE_GUARD);
        /* a chanting shaman is covered: hand-to-hand soldiers first, else the nearest thrower */
        FRESH();v=view(150,100,0,300);(void)som_gd_cohort_class(&c,1u,5u,-1,&v,mm,1ul,ord);
        v.chanting=1;(void)som_gd_cohort_class(&c,1u,5u,-1,&v,mm,1ul+SOM_GD_COHORT_DECIDE,ord);
        assert(ord[0].role==SOM_GD_ROLE_GUARD&&ord[1].role==SOM_GD_ROLE_GUARD);
        mm[0].ranged=mm[1].ranged=1;(void)som_gd_cohort_class(&c,1u,5u,-1,&v,mm,2ul+SOM_GD_COHORT_DECIDE,ord);
        assert((ord[0].role==SOM_GD_ROLE_GUARD)+(ord[1].role==SOM_GD_ROLE_GUARD)==1);
        v.chanting=0;(void)som_gd_cohort_class(&c,1u,5u,-1,&v,mm,3ul+2u*SOM_GD_COHORT_DECIDE,ord);
        assert(ord[0].role!=SOM_GD_ROLE_GUARD&&ord[1].role!=SOM_GD_ROLE_GUARD);
        /* a goblin warlord's thrower goes for the caster behind, not for the nearest hero */
        FRESH();mm[1].ranged=1;v=view(150,100,0,300);v.present[1]=1;v.ax[1]=100;v.ay[1]=200;v.caster[1]=1;
        assert(!strcmp(som_gd_cohort_class(&c,1u,0u,-1,&v,mm,1ul,ord),"orders the advance"));
        assert(c.focus==2u&&ord[1].hero==1&&ord[1].role==SOM_GD_ROLE_ZONE&&ord[1].sy==1&&ord[0].hero==0);
        v.present[1]=0;som_gd_cohort_class(&c,1u,0u,-1,&v,mm,1ul+SOM_GD_COHORT_DECIDE,ord);assert(!c.focus&&ord[1].hero==0);
        /* Hunter (wolves go at once): it marked hero 1, standing apart; the
         * members go for hero 0, not its mark */
        FRESH();v=view(200,100,0,300);v.present[1]=1;v.ax[1]=100;v.ay[1]=300;
        som_gd_cohort_class(&c,2u,2u,1,&v,mm,1ul,ord);
        assert(c.isolated==1&&ord[0].role==SOM_GD_ROLE_PURSUE&&ord[1].role==SOM_GD_ROLE_PURSUE);
        assert(ord[0].hero==0&&ord[1].hero==0);
        /* the decision is kept for SOM_GD_COHORT_DECIDE frames */
        som_gd_cohort_class(&c,2u,2u,0,&v,mm,10ul,ord);assert(c.isolated==1);
        som_gd_cohort_class(&c,2u,2u,0,&v,mm,1ul+SOM_GD_COHORT_DECIDE,ord);assert(c.isolated==0&&ord[0].hero==1);
        /* one hero only: nobody is apart; the pack's own roles */
        FRESH();v=view(200,100,0,300);
        som_gd_cohort_class(&c,2u,2u,0,&v,mm,1ul,ord);
        assert(c.isolated<0&&ord[0].role!=SOM_GD_ROLE_PURSUE&&ord[1].role!=SOM_GD_ROLE_PURSUE);
        /* Shaman (goblin chief engaged): melee guard it; the injured regroup beside it */
        FRESH();v=view(150,100,0,300);
        assert(som_gd_cohort_class(&c,1u,1u,-1,&v,mm,1ul,ord)&&c.advancing);
        assert(ord[0].role==SOM_GD_ROLE_GUARD&&ord[1].role==SOM_GD_ROLE_GUARD);
        mm[0].hp_pct=20;som_gd_cohort_class(&c,1u,1u,-1,&v,mm,2ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_REGROUP&&ord[0].hold);
        /* Shadow: two heroes; the members spread over both, never all on one */
        FRESH();mm[0].x=100;mm[0].y=130;v=view(200,100,0,300);v.present[1]=1;v.ax[1]=200;v.ay[1]=200;
        som_gd_cohort_class(&c,4u,4u,-1,&v,mm,1ul,ord);
        assert(ord[0].hero!=ord[1].hero&&(ord[0].role==SOM_GD_ROLE_PURSUE||ord[1].role==SOM_GD_ROLE_PURSUE));
        /* any class: a threatened ranged member gets a guard */
        FRESH();v=view(200,100,0,260);c.start_hp=300;mm[1].ranged=1;mm[1].x=190;mm[1].y=115;
        som_gd_cohort_class(&c,5u,0u,-1,&v,mm,1ul,ord);
        assert(c.protector==0&&c.ward==1&&ord[0].role==SOM_GD_ROLE_PROTECT);
        /* danger underfoot: off it at once, whatever the order */
        mm[0].hazard=1;mm[0].safe_sx=-1;som_gd_cohort_class(&c,5u,0u,-1,&v,mm,2ul,ord);
        assert(ord[0].role==SOM_GD_ROLE_AVOID&&ord[0].sx==-1&&ord[0].sy==0&&!ord[0].hold);
        /* undead (native) still steps off a burning tile */
        FRESH();mm[1].hazard=1;mm[1].safe_sy=1;som_gd_cohort_class(&c,3u,0u,-1,&v,mm,1ul,ord);
        assert(ord[1].role==SOM_GD_ROLE_AVOID&&ord[0].role==SOM_GD_ROLE_NONE);
        /* a holding member far from its general regroups */
        FRESH();mm[1].x=300;mm[1].y=300;v=view(200,100,0,300);
        som_gd_cohort_class(&c,5u,0u,-1,&v,mm,1ul,ord);
        assert(ord[1].role==SOM_GD_ROLE_REGROUP&&ord[1].sx==-1);
        #undef FRESH
    }
    /* Shadow: lurks at range; the throw only when lined up */
    som_gd_clear(&g);g.hp=300;g.next_palm=1000ul;
    v=view(180,130,0,300);v.fx[0]=-1;                 /* faces it (left): no ambush; 80 px, off lanes */
    som_gd_shadow(&g,&v,1ul,&a);
    assert(g.stage==SOM_GD_LURK&&a.hold==12u&&a.walk&&!strcmp(a.event,"lurks"));
    v=view(180,104,0,300);v.fx[0]=-1;som_gd_shadow(&g,&v,2ul,&a);
    assert(!a.hold&&!a.sx&&!a.sy);                     /* lined up at 84 px: the throw is free */
    v=view(130,100,0,300);v.fx[0]=-1;som_gd_shadow(&g,&v,3ul,&a);
    assert(a.sx==-1&&a.hold);                          /* too close: backs off, no bump */
    /* a swing starts close: it dashes aside, a hit in the dash misses */
    v=view(130,100,1,300);v.fx[0]=-1;v.starting[0]=1;som_gd_shadow(&g,&v,4ul,&a);
    assert(g.stage==SOM_GD_EVADE&&a.dash&&a.sx==0&&a.sy!=0&&!strcmp(a.event,"vanishes aside"));
    v.starting[0]=0;v.hp=270;som_gd_shadow(&g,&v,6ul,&a);
    assert(a.refund==30u&&g.evaded==1u&&a.dash);
    v.hp=300;som_gd_shadow(&g,&v,4ul+SOM_GD_EVADE_FRAMES,&a);assert(g.stage==SOM_GD_LURK);
    /* ambush: the hero turns its back */
    som_gd_clear(&g);g.hp=300;
    v=view(160,100,0,300);v.fx[0]=1;                   /* hero right of it, facing right: back turned */
    som_gd_shadow(&g,&v,10ul,&a);
    assert(g.stage==SOM_GD_AMBUSH&&a.dash&&a.sx==1&&g.bx==142&&!strcmp(a.event,"strikes at a turned back"));
    v.mx=143;v.d=17;som_gd_shadow(&g,&v,12ul,&a);
    assert(g.stage==SOM_GD_CUE&&a.tell==SOM_GD_TELL_BEHIND);
    som_gd_shadow(&g,&v,12ul+SOM_GD_AMBUSH_CUE,&a);
    assert(a.strike&&a.kind==SOM_GD_STRIKE_AMBUSH&&g.stage==SOM_GD_WITHDRAW&&g.dx==-1);
    som_gd_shadow(&g,&v,13ul+SOM_GD_AMBUSH_CUE,&a);assert(a.dash&&a.sx==-1);
    /* no second ambush inside its cooldown */
    som_gd_shadow(&g,&v,40ul+SOM_GD_AMBUSH_CUE,&a);assert(g.stage!=SOM_GD_AMBUSH);
    /* via the class switch */
    som_gd_clear(&g);v=view(180,130,0,300);v.fx[0]=-1;som_gd_frame(&g,4u,&v,1ul,&a);assert(g.stage==SOM_GD_LURK);
    /* other classes: nothing yet, HP still tracked */
    som_gd_clear(&g);v=view(130,100,0,123);som_gd_frame(&g,0u,&v,1ul,&a);
    assert(!a.event&&g.hp==123u);

    /* ---- Shaman (Wave E, spec 12) ---- */
    {
        /* hero 80 px away; a hurt member (slot 1, 30 of 100) 40 px away */
        som_gd_clear(&g);g.hp=200;
        v=view(180,100,0,200);
        v.ally_ok[1]=1;v.ally_x[1]=140;v.ally_y[1]=100;v.ally_hp[1]=30;v.ally_max[1]=100;
        som_gd_frame(&g,1u,&v,1000ul,&a);
        assert(g.stage==SOM_GD_CHANT&&g.kind==SOM_GD_CHANT_HEAL&&g.target==1u&&a.tell==SOM_GD_TELL_HEAL&&a.hold);
        assert(a.event&&!strcmp(a.event,"begins a healing chant")&&!a.heal);
        for(unsigned long f=1001ul;f<1000ul+SOM_GD_HEAL_CHANT;f++){som_gd_frame(&g,1u,&v,f,&a);assert(!a.heal&&a.tell==SOM_GD_TELL_HEAL);}
        som_gd_frame(&g,1u,&v,1000ul+SOM_GD_HEAL_CHANT,&a);
        assert(a.heal&&a.heal_slot==1u&&a.heal_amount==30u&&g.heals==1u&&g.stage==SOM_GD_IDLE);
        /* the heal never exceeds what was lost */
        som_gd_clear(&g);g.hp=200;v.ally_hp[1]=50;v.ally_max[1]=60;   /* 83 %: not hurt enough */
        som_gd_frame(&g,1u,&v,10ul,&a);assert(!(g.stage==SOM_GD_CHANT&&g.kind==SOM_GD_CHANT_HEAL));
        v.ally_hp[1]=20;v.ally_max[1]=40;som_gd_clear(&g);g.hp=200;  /* 50 %: heals 12 of 20 lost */
        som_gd_frame(&g,1u,&v,10ul,&a);som_gd_frame(&g,1u,&v,10ul+SOM_GD_HEAL_CHANT,&a);
        assert(a.heal&&a.heal_amount==12u);
        /* cooldown: no new chant at once */
        v.ally_hp[1]=10;som_gd_frame(&g,1u,&v,11ul+SOM_GD_HEAL_CHANT,&a);assert(g.stage!=SOM_GD_CHANT);
        /* a blow on it breaks the chant: nothing healed */
        som_gd_clear(&g);g.hp=200;v.ally_hp[1]=10;v.ally_max[1]=40;
        som_gd_frame(&g,1u,&v,500ul,&a);assert(g.stage==SOM_GD_CHANT);
        v.hp=180;som_gd_frame(&g,1u,&v,510ul,&a);
        assert(!a.heal&&g.stage==SOM_GD_IDLE&&g.chants_broken==1u&&!strcmp(a.event,"healing chant broken"));
        v.hp=180;som_gd_frame(&g,1u,&v,520ul,&a);assert(g.stage!=SOM_GD_CHANT);   /* broken: a pause */
        /* its patient dies during the chant: no heal on a dead actor */
        som_gd_clear(&g);g.hp=180;
        som_gd_frame(&g,1u,&v,900ul,&a);assert(g.stage==SOM_GD_CHANT);
        v.ally_hp[1]=0;som_gd_frame(&g,1u,&v,900ul+SOM_GD_HEAL_CHANT,&a);
        assert(!a.heal&&!strcmp(a.event,"healing chant fades: its patient is gone"));
        v.ally_ok[1]=0;
        /* the budget: three heals per election */
        som_gd_clear(&g);g.hp=180;v.ally_ok[2]=1;v.ally_x[2]=120;v.ally_y[2]=100;v.ally_max[2]=100;
        unsigned long f=2000ul;
        for(unsigned n=0;n<5u;n++){
            v.ally_hp[2]=10;
            som_gd_frame(&g,1u,&v,f,&a);som_gd_frame(&g,1u,&v,f+SOM_GD_HEAL_CHANT,&a);
            f+=SOM_GD_HEAL_CHANT+SOM_GD_HEAL_COOL+1ul;
        }
        assert(g.heals==SOM_GD_HEAL_BUDGET);
        v.ally_ok[2]=0;
    }
    {
        /* ward: a member 30 px from it with a hero beside that member */
        som_gd_clear(&g);g.hp=200;
        v=view(150,100,0,200);              /* hero 50 px: in support range */
        v.ally_ok[0]=1;v.ally_x[0]=130;v.ally_y[0]=100;v.ally_hp[0]=90;v.ally_max[0]=100;
        som_gd_frame(&g,1u,&v,100ul,&a);
        assert(g.stage==SOM_GD_CHANT&&g.kind==SOM_GD_CHANT_WARD&&a.tell==SOM_GD_TELL_WARD);
        som_gd_frame(&g,1u,&v,100ul+SOM_GD_WARD_CHANT,&a);
        assert(a.ward_mask==1u&&g.wards==1u);
        som_gd_frame(&g,1u,&v,200ul,&a);assert(g.stage!=SOM_GD_CHANT);   /* ward cooldown */
    }
    {
        /* distance: a hero in melee range: it steps away, no swing */
        som_gd_clear(&g);g.hp=200;
        v=view(120,100,0,200);v.ally_ok[0]=1;v.ally_x[0]=40;v.ally_y[0]=100;v.ally_hp[0]=90;v.ally_max[0]=100;
        som_gd_frame(&g,1u,&v,10ul,&a);
        assert(a.sx==-1&&a.sy==0&&a.walk==1&&a.hold&&!strcmp(a.event,"keeps its distance"));
        /* far: back into support range */
        v=view(260,100,0,200);v.ally_ok[0]=1;v.ally_x[0]=40;v.ally_y[0]=100;v.ally_hp[0]=90;v.ally_max[0]=100;
        som_gd_frame(&g,1u,&v,11ul,&a);assert(a.sx==1&&a.walk==1);
        /* alone: it falls back, even out of a hurt pose */
        som_gd_clear(&g);g.hp=200;v=view(160,100,0,200);
        som_gd_frame(&g,1u,&v,12ul,&a);
        assert(a.sx==-1&&a.walk==2&&!strcmp(a.event,"its band is gone: falls back"));
        som_gd_frame(&g,1u,&v,13ul,&a);assert(!a.event&&a.walk==2);
    }

    /* ---- Mentalist (Wave E, spec 13) ---- */
    {
        /* hero 90 px away, a stone 50 px from it */
        som_gd_clear(&g);g.hp=200;
        v=view(190,100,0,200);
        v.tk_n=1;v.tk_id[0]=77;v.tk_x[0]=60;v.tk_y[0]=110;v.tk_ok=1;v.tk_cx=60;v.tk_cy=110;
        som_gd_frame(&g,6u,&v,100ul,&a);
        assert(g.stage==SOM_GD_FOCUS&&a.tk_op==SOM_GD_TK_FOCUS_OP&&a.tk_obj==77u&&a.tell==SOM_GD_TELL_TK&&a.hold);
        for(unsigned long f=101ul;f<100ul+SOM_GD_TK_FOCUS;f++){som_gd_frame(&g,6u,&v,f,&a);assert(a.tk_op==SOM_GD_TK_FOCUS_OP);}
        som_gd_frame(&g,6u,&v,100ul+SOM_GD_TK_FOCUS,&a);
        assert(g.stage==SOM_GD_LIFT&&a.tk_op==SOM_GD_TK_LIFT_OP&&!strcmp(a.event,"lifts the object"));
        unsigned long f=101ul+SOM_GD_TK_FOCUS;
        for(;f<100ul+SOM_GD_TK_FOCUS+SOM_GD_TK_LIFT;f++){som_gd_frame(&g,6u,&v,f,&a);assert(a.tk_op==SOM_GD_TK_LIFT_OP);}
        v.hx=185;v.ax[0]=185;                           /* aimed where the hero stands at the release */
        som_gd_frame(&g,6u,&v,f,&a);
        assert(a.tk_op==SOM_GD_TK_THROW&&a.tk_obj==77u&&a.tk_tx==185&&a.tk_ty==100&&a.tk_hero==0u&&g.throws==1u);
        /* cooldown */
        som_gd_frame(&g,6u,&v,f+1,&a);assert(a.tk_op==SOM_GD_TK_NONE);
        /* a blow during the focus: the object drops, a pause */
        som_gd_clear(&g);g.hp=200;
        som_gd_frame(&g,6u,&v,500ul,&a);assert(g.stage==SOM_GD_FOCUS);
        v.hp=170;som_gd_frame(&g,6u,&v,510ul,&a);
        assert(a.tk_op==SOM_GD_TK_DROP&&a.tk_obj==77u&&g.drops==1u&&!strcmp(a.event,"focus broken: drops the object"));
        som_gd_frame(&g,6u,&v,520ul,&a);assert(a.tk_op==SOM_GD_TK_NONE);
        /* the object taken away during the lift: it lets go */
        som_gd_clear(&g);g.hp=170;
        som_gd_frame(&g,6u,&v,900ul,&a);som_gd_frame(&g,6u,&v,900ul+SOM_GD_TK_FOCUS,&a);assert(g.stage==SOM_GD_LIFT);
        v.tk_ok=0;som_gd_frame(&g,6u,&v,901ul+SOM_GD_TK_FOCUS,&a);
        assert(a.tk_op==SOM_GD_TK_DROP&&!strcmp(a.event,"loses its object"));
        v.tk_ok=1;
        /* out of reach: pulled in first, then lifted */
        som_gd_clear(&g);g.hp=170;
        v.tk_x[0]=-80;v.tk_y[0]=100;v.tk_cx=-80;v.tk_cy=100;   /* 180 px */
        som_gd_frame(&g,6u,&v,2000ul,&a);
        assert(g.stage==SOM_GD_PULL&&a.tk_op==SOM_GD_TK_PULL&&g.pulls==1u);
        som_gd_frame(&g,6u,&v,2001ul,&a);assert(a.tk_op==SOM_GD_TK_PULL);
        v.tk_x[0]=v.tk_cx=80;                           /* arrived (20 px) */
        som_gd_frame(&g,6u,&v,2002ul,&a);assert(g.stage==SOM_GD_IDLE);
        som_gd_frame(&g,6u,&v,2003ul,&a);assert(g.stage==SOM_GD_FOCUS);
        /* a pull that cannot move the object (a wall): it gives that object up */
        som_gd_clear(&g);g.hp=170;
        v.tk_x[0]=v.tk_cx=-80;v.tk_y[0]=v.tk_cy=100;
        som_gd_frame(&g,6u,&v,4000ul,&a);assert(g.stage==SOM_GD_PULL);
        som_gd_frame(&g,6u,&v,4000ul+SOM_GD_TK_PULL_FRAMES,&a);
        assert(g.stage==SOM_GD_IDLE&&g.tk_skip==77u&&!strcmp(a.event,"cannot move the object"));
        som_gd_frame(&g,6u,&v,5000ul,&a);assert(g.stage!=SOM_GD_PULL);   /* not again */
        /* a hero too close: the nearest object pushed at it */
        som_gd_clear(&g);g.hp=170;
        v=view(130,100,0,170);v.tk_n=1;v.tk_id[0]=78;v.tk_x[0]=110;v.tk_y[0]=100;v.tk_ok=1;
        som_gd_frame(&g,6u,&v,3000ul,&a);
        assert(a.tk_op==SOM_GD_TK_PUSH&&a.tk_obj==78u&&a.tk_tx==130&&g.pushes==1u);
        som_gd_frame(&g,6u,&v,3001ul,&a);assert(a.tk_op!=SOM_GD_TK_PUSH);   /* push cooldown */
        /* nothing to move: a caster keeps its distance */
        som_gd_clear(&g);g.hp=170;v=view(120,100,0,170);
        som_gd_frame(&g,6u,&v,10ul,&a);assert(a.sx==-1&&a.walk==1&&a.tk_op==SOM_GD_TK_NONE);
    }
    puts("som_general_discipline_test: ok");
    return 0;
}
