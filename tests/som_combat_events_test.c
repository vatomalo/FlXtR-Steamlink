#include <assert.h>
#include <stdio.h>
#include "../src/som_combat_events.h"

static SomCevActorView V[SOM_CEV_ACTORS];
static int A[SOM_CEV_ACTORS];
static void reset(void){
    memset(V,0,sizeof(V));memset(A,0,sizeof(A));
    for(unsigned i=0;i<SOM_CEV_ACTORS;i++){V[i].active=V[i].alive=1;V[i].hp=100;V[i].last=0xFF;V[i].species=i<3u?0:0x10;}
}
static const SomCombatEvent *find(SomCombat *c,uint32_t *cur,unsigned kind){
    const SomCombatEvent *e;
    while((e=som_cev_next(c,cur)))if(e->kind==kind)return e;
    return 0;
}
int main(void){
    SomCombat c;const SomCombatEvent *e;
    {   /* a reader before the first observation (all zero): no runaway cursor */
        static SomCombat z;uint32_t zc=0;assert(!som_cev_next(&z,&zc)&&zc==0u);
    }
    som_cev_clear(&c);uint32_t cur=0;
    reset();som_cev_observe(&c,V,A,130,1);
    const SomActorRef rab=som_cev_ref(&c,3);
    assert(som_cev_ref_live(&c,&rab)&&rab.gen==1u&&rab.kind==1u);
    /* the traced sword hit: touch + mask, then resolved: HP 69 -> 47, last = 0 */
    A[0]=1;som_cev_observe(&c,V,A,130,2);
    V[0].touched=1;V[3].mask=1;som_cev_observe(&c,V,A,130,3);
    e=find(&c,&cur,SOM_CEV_CONNECTED);assert(e&&e->owner==0&&e->target==3&&e->attack_id==((0u<<24)|1u));
    assert(som_cev_resolving(V,0,3));
    V[3].mask=0;V[3].last=0;V[3].hp=78;som_cev_observe(&c,V,A,130,4);
    e=find(&c,&cur,SOM_CEV_DAMAGE);
    assert(e&&e->owner==0&&e->src==SOM_CSRC_WEAPON&&e->damage==22&&(e->flags&SOM_CEVF_CONFIRMED)&&e->target_gen==1u);
    /* pending collected while hurt, then applied: counted once */
    V[3].pending=10;V[3].mask=0;som_cev_observe(&c,V,A,130,5);    /* no touch, last unchanged: unknown */
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->owner==SOM_CEV_NOBODY&&e->src==SOM_CSRC_UNKNOWN&&e->damage==10);
    V[3].pending=0;V[3].hp=68;som_cev_observe(&c,V,A,130,6);
    assert(!find(&c,&cur,SOM_CEV_DAMAGE));
    /* proxy damage: credited to its owner, not seen again by the observer */
    som_cev_proxy(&c,3,15,2,7,7);
    V[3].pending=15;som_cev_observe(&c,V,A,130,8);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->src==SOM_CSRC_PROXY&&e->owner==2&&e->ability==7&&e->damage==15);
    assert(!find(&c,&cur,SOM_CEV_DAMAGE));
    V[3].pending=0;V[3].hp=53;som_cev_observe(&c,V,A,130,9);assert(!find(&c,&cur,SOM_CEV_DAMAGE));
    /* a refund (guard): the baseline moves; a hit in the same frame is still seen */
    V[3].hp=50;V[3].last=0;V[0].touched=0;som_cev_observe(&c,V,A,130,90);while(som_cev_next(&c,&cur)){}
    som_cev_restore(&c,3,0,6,3,1,91);V[3].hp=56;          /* refund 6 HP */
    e=find(&c,&cur,SOM_CEV_BLOCKED);assert(e&&e->damage==6);
    V[3].hp=53;som_cev_observe(&c,V,A,130,92);             /* and a 3-point hit */
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->damage==3);
    /* a spell: +0x1F0 written 0xFF */
    V[3].last=0xFF;V[3].hp=40;som_cev_observe(&c,V,A,130,10);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->src==SOM_CSRC_SPELL&&e->owner==SOM_CEV_NOBODY);
    /* a touch that resolves without damage: a miss for the girl */
    A[1]=1;som_cev_observe(&c,V,A,130,11);
    V[1].touched=1;V[3].mask=2;som_cev_observe(&c,V,A,130,12);
    V[3].mask=0;som_cev_observe(&c,V,A,130,13);
    e=find(&c,&cur,SOM_CEV_MISSED);assert(e&&e->owner==1&&e->target==3);
    /* touched and resolved between two observations: still hers */
    A[1]=0;V[1].touched=0;som_cev_observe(&c,V,A,130,14);
    A[1]=1;V[1].touched=1;V[3].last=1;V[3].hp=30;som_cev_observe(&c,V,A,130,15);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->owner==1&&e->attack_id==((1u<<24)|2u));
    /* her touch still set, the boy's +0x1F0 left over: a later unknown hit is nobody's */
    V[3].last=1;V[3].hp=20;som_cev_observe(&c,V,A,130,16);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->owner==SOM_CEV_NOBODY);
    /* lethal + defeated */
    V[0].touched=0;som_cev_observe(&c,V,A,130,17);V[0].touched=1;
    V[3].last=0;V[3].hp=0;V[3].alive=0;som_cev_observe(&c,V,A,130,18);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->owner==0&&(e->flags&SOM_CEVF_LETHAL));
    e=find(&c,&cur,SOM_CEV_DEFEATED);assert(e&&e->owner==0&&e->target==3);
    assert(!som_cev_ref_live(&c,&rab));
    /* a proxy blow last: the kill is its owner's, though +0x1F0 still names the boy */
    {
        SomCombat k;som_cev_clear(&k);uint32_t kc=0;
        reset();som_cev_observe(&k,V,A,130,1);
        V[3].last=0;V[3].hp=60;som_cev_observe(&k,V,A,130,2);          /* boy's sword */
        som_cev_proxy(&k,3,60,2,SOM_CEV_KINDS,3);V[3].pending=60;     /* the sprite's bolt */
        som_cev_observe(&k,V,A,130,4);
        V[3].pending=0;V[3].hp=0;V[3].alive=0;som_cev_observe(&k,V,A,130,5);
        e=find(&k,&kc,SOM_CEV_DEFEATED);assert(e&&e->owner==2&&(e->flags&SOM_CEVF_CONFIRMED));
        reset();
    }
    /* killed by a big queued blow: the slot empties in the tick the HP runs
     * out, never observed at HP 0; still defeated, the killer credited */
    {
        SomCombat k;som_cev_clear(&k);uint32_t kc=0;
        reset();som_cev_observe(&k,V,A,130,1);
        som_cev_proxy(&k,3,196,0,SOM_CEV_KINDS,2);V[3].pending=196;
        som_cev_observe(&k,V,A,130,2);
        V[3].active=0;V[3].alive=0;V[3].species=0xF9;som_cev_observe(&k,V,A,130,3);
        e=find(&k,&kc,SOM_CEV_DEFEATED);assert(e&&e->owner==0&&e->target==3&&(e->flags&SOM_CEVF_CONFIRMED));
        /* walking off alive (no damage owed) is no defeat */
        reset();SomCombat w;som_cev_clear(&w);uint32_t wc=0;som_cev_observe(&w,V,A,130,1);
        V[3].active=0;som_cev_observe(&w,V,A,130,2);
        assert(!find(&w,&wc,SOM_CEV_DEFEATED));
        reset();
    }
    /* the slot is reused: a new generation; the old ref stays dead */
    V[3].active=0;som_cev_observe(&c,V,A,130,19);
    V[3].active=1;V[3].alive=1;V[3].hp=100;V[3].species=0x11;V[3].last=0xFF;som_cev_observe(&c,V,A,130,20);
    assert(!som_cev_ref_live(&c,&rab));
    const SomActorRef nu=som_cev_ref(&c,3);assert(som_cev_ref_live(&c,&nu)&&nu.gen>rab.gen);
    /* same species back to life in place (no inactive frame): also new */
    V[3].hp=0;V[3].alive=0;som_cev_observe(&c,V,A,130,21);
    V[3].hp=100;V[3].alive=1;som_cev_observe(&c,V,A,130,22);
    assert(!som_cev_ref_live(&c,&nu));
    /* another map: every monster is new */
    const SomActorRef r4=som_cev_ref(&c,4);
    som_cev_observe(&c,V,A,131,23);assert(!som_cev_ref_live(&c,&r4));
    /* the hero side: a monster's native hit on the boy */
    while(som_cev_next(&c,&cur)){}
    A[4]=1;som_cev_observe(&c,V,A,131,24);
    V[4].touched=1;V[0].mask=2;som_cev_observe(&c,V,A,131,25);
    V[0].mask=0;V[0].last=4;V[0].hp=90;som_cev_observe(&c,V,A,131,26);
    e=find(&c,&cur,SOM_CEV_DAMAGE);assert(e&&e->target==0&&e->owner==4&&e->src==SOM_CSRC_MONSTER);
    /* overflow: a reader that falls behind skips, counted */
    uint32_t slow=0;
    for(unsigned k=0;k<SOM_CEV_CAP*2u;k++)som_cev_proxy(&c,3,1,0,1,30+k);
    unsigned n=0;while(som_cev_next(&c,&slow))n++;
    assert(n==SOM_CEV_CAP&&c.overflow>0u);
    {   /* the audit: totals by owner for one occupant, duplicates, other generations left out */
        SomCombat k;som_cev_clear(&k);SomCevAudit a;
        som_cev_audit_begin(&a,&k,3u,7u);
        som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_WEAPON,0u,3u,10u,0u,SOM_CEVF_CONFIRMED,1u,100u);
        k.ring[0].target_gen=7u;
        SomCombatEvent *e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_WEAPON,1u,3u,12u,0u,SOM_CEVF_CONFIRMED,2u,100u);e->target_gen=7u;
        e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_WEAPON,1u,3u,12u,0u,SOM_CEVF_CONFIRMED,2u,100u);e->target_gen=7u;  /* duplicate */
        e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_PROXY,2u,3u,5u,3u,SOM_CEVF_CONFIRMED,3u,101u);e->target_gen=7u;
        e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_WEAPON,0u,3u,99u,0u,SOM_CEVF_CONFIRMED,4u,102u);e->target_gen=8u;   /* another occupant */
        e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_UNKNOWN,SOM_CEV_NOBODY,3u,4u,0u,0u,0u,103u);e->target_gen=7u;
        e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DEFEATED,SOM_CSRC_UNKNOWN,0u,3u,0u,0u,SOM_CEVF_CONFIRMED,0u,104u);e->target_gen=7u;
        som_cev_audit_feed(&a,&k);
        assert(a.damage[0]==10u&&a.damage[1]==12u&&a.damage[2]==5u&&a.damage[SOM_CEV_ACTORS]==4u&&a.proxy==5u);
        assert(a.duplicates==1u&&a.defeated==1u&&som_cev_audit_total(&a)==31u&&!a.lost_events);
        som_cev_audit_observe(&a,31);assert(!a.mismatches&&a.frames==1u);
        som_cev_audit_observe(&a,40);assert(a.mismatches==1u&&a.first_bad_seen==40&&a.first_bad_total==31u);
        /* fed each frame, a long fight loses nothing although the ring is short */
        som_cev_audit_begin(&a,&k,4u,1u);
        for(unsigned f=0;f<3u*SOM_CEV_CAP;f++){
            e=(SomCombatEvent*)som_cev_emit(&k,SOM_CEV_DAMAGE,SOM_CSRC_WEAPON,f%3u,4u,1u,0u,SOM_CEVF_CONFIRMED,f+10u,200u+f);e->target_gen=1u;
            som_cev_audit_feed(&a,&k);
        }
        assert(som_cev_audit_total(&a)==3u*SOM_CEV_CAP&&!a.lost_events&&!a.duplicates);
    }
    {   /* the game replaces a live monster with one of the same species in one
         * frame (another record): a new generation, and its fresh HP is no hit */
        SomCombat k;som_cev_clear(&k);
        SomCevActorView v[SOM_CEV_ACTORS];int att[SOM_CEV_ACTORS];memset(v,0,sizeof(v));memset(att,0,sizeof(att));
        v[3].active=1;v[3].alive=1;v[3].species=1;v[3].hp=241;v[3].record=0x110;
        som_cev_observe(&k,v,att,23,1);
        const uint32_t g0=k.a[3].gen;const uint32_t before=k.next_seq;
        v[3].hp=130;v[3].record=0x120;
        som_cev_observe(&k,v,att,23,2);
        assert(k.a[3].gen==g0+1u&&k.next_seq==before);     /* new occupant, no damage event */
        v[3].hp=241;som_cev_observe(&k,v,att,23,3);       /* raised by the level hold: no event either */
        v[3].hp=200;som_cev_observe(&k,v,att,23,4);
        assert(k.next_seq==before+1u&&k.ring[(before-1u)%SOM_CEV_CAP].damage==41u&&k.a[3].gen==g0+1u);
    }
    puts("som_combat_events_test: ok");
    return 0;
}
