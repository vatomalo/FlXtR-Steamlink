#ifndef FLXTR_SOM_COMBAT_EVENTS_H
#define FLXTR_SOM_COMBAT_EVENTS_H
/* Shared combat events and actor generations (Phase F-I, sections 3 and 4).
 *
 * Who hit whom, from the game's own records (som-decomp rom-combat.md 4.1,
 * hit dispatch C04F7B; glove-attacks.md; measured on the Turbo ROM
 * 2026-12-05, docs/SOM-PHASE-F-COMBAT-CONVERGENCE.md A1). The six combat
 * actors are the game's: heroes 0-2 (7E:E000 + 0x200 i), monsters 3-5
 * (7E:E600...). Per actor:
 *   +0x059  hit mask: bit i = attacker i of the other side overlapped it and
 *           the hit is not resolved yet (the defender's combat tick resolves
 *           it, then clears the byte)
 *   +0x05A  the attacker's touched mask: bit j = it touched defender j of the
 *           other side in this attack (cleared when its attack state ends).
 *           Not written by every attack path (a member's hit set the
 *           Ninja's +0x059 with the boy's +0x05A still 0): evidence only.
 *   +0x1F0  the last attacker whose WEAPON hit landed (hero 0-2 on a monster,
 *           monster 3-5 on a hero); a spell hit writes 0xFF
 *   +0x1F1  pending damage, a WORD (+0x1F1/+0x1F2, the game caps it at 999;
 *           applied by the combat tick; a hurt target keeps collecting it),
 *           +0x182 HP. Measured: a 264-point hit showed 8 in the low byte.
 * Measured: the boy's sword at frame 102 sets his +0x05A bit 0 and the
 * rabite's +0x059 bit 0; frame 103: mask clear, +0x1F0 = 0, HP 69 -> 47
 * (applied at once: the pending byte never showed it).
 *
 * Damage the proxy queues itself (techniques, clones, bolts, bonuses) goes
 * through som_cev_proxy(), which records its owner and credits the amount so
 * the observer does not count it a second time or give it to whoever's
 * weapon hit last. What the observer cannot attribute is UNKNOWN: never
 * given to a hero (section 3.3: unknown is preferable to incorrect).
 *
 * Generations: a monster slot is reused by the game; every new occupant
 * (active again, another species, alive again, another map, another record
 * link +0x034) gets a new generation. The game can put a new monster of
 * the same species into a live slot within one frame, never empty: on map
 * 23 (2026-12-07) slot 0 went from record 0x110 at (596,862) to record
 * 0x120 at (408,996) with fresh HP; without the record check that was one
 * occupant and its HP reset a 111-point hit of nobody's. A SomActorRef names one occupant; som_cev_ref_live() refuses
 * it once the slot holds another.
 *
 * Pure, bounded: a ring of SOM_CEV_CAP events, overwritten oldest first
 * (counted in `overflow`); consumers read by sequence number. */
#include <stdint.h>
#include <string.h>

#define SOM_CEV_ACTORS 6u
#define SOM_CEV_CAP 64u

enum {
    SOM_CEV_NONE,
    SOM_CEV_CONNECTED,       /* an attack touched a defender (+0x05A / +0x059), not resolved yet */
    SOM_CEV_DAMAGE,          /* damage queued or applied (native or proxy) */
    SOM_CEV_MISSED,          /* a touch resolved with no damage (accuracy, guard) */
    SOM_CEV_DEFEATED,        /* HP reached 0 */
    SOM_CEV_BLOCKED,         /* a proxy guard absorbed it (caller) */
    SOM_CEV_PARRY,           /* caller */
    SOM_CEV_INTERCEPT,       /* caller */
    SOM_CEV_GUARD_BROKEN,    /* caller */
    SOM_CEV_OBJECT_HIT,      /* caller: target = object index (no generation) */
    SOM_CEV_HEALED,          /* caller: HP given back by a support effect (owner = its giver) */
    SOM_CEV_KINDS
};
enum {
    SOM_CSRC_UNKNOWN,
    SOM_CSRC_WEAPON,         /* a hero's native weapon (+0x1F0 0-2) */
    SOM_CSRC_MONSTER,        /* a monster's native attack on a hero (+0x1F0 3-5) */
    SOM_CSRC_SPELL,          /* native spell (+0x1F0 written 0xFF); caster unknown */
    SOM_CSRC_PROXY,          /* the proxy's own damage: owner explicit */
    SOM_CSRC_KINDS
};
#define SOM_CEVF_CONFIRMED 0x01u   /* from a native record or the proxy's own write */
#define SOM_CEVF_SHARED    0x02u   /* several attackers resolved in the one tick: the sum, owner = last */
#define SOM_CEVF_LETHAL    0x04u
#define SOM_CEV_NOBODY 0xFFu

typedef struct {
    uint32_t seq;            /* 1, 2, ...: the consumer's cursor */
    uint32_t frame;
    uint32_t attack_id;      /* (owner << 24) | that attacker's attack number; 0 unknown */
    uint32_t target_gen;
    uint16_t damage;
    uint8_t kind,src,owner,target;   /* owner/target: actor 0-5 (SOM_CEV_NOBODY: unknown) */
    uint8_t ability;         /* proxy: the caller's ability id; 0 native */
    uint8_t flags;
} SomCombatEvent;

typedef struct {
    uint8_t kind;            /* 0 hero, 1 monster */
    uint8_t actor;           /* 0-5 */
    uint8_t species;
    uint16_t map;
    uint32_t gen;
} SomActorRef;

/* What the caller reads from WRAM per actor, once a frame. */
typedef struct {
    int active,alive;
    unsigned species,hp,pending,last,mask,touched,map;   /* pending: the +0x1F1 word */
    unsigned record;         /* monsters: the record link +0x034 (0 heroes) */
} SomCevActorView;

typedef struct {
    uint32_t gen,attacks;
    unsigned last_owner;     /* owner of the last attributed blow on this occupant (kill credit) */
    unsigned hp,pending,last,mask,touched,species,record;
    int present,alive,attacking;
    unsigned credit;         /* proxy damage queued since the last observation */
} SomCevActor;
typedef struct {
    SomCombatEvent ring[SOM_CEV_CAP];
    uint32_t next_seq,overflow;
    unsigned map;
    SomCevActor a[SOM_CEV_ACTORS];
    uint32_t emitted[SOM_CEV_KINDS],by_src[SOM_CSRC_KINDS];
} SomCombat;

static inline void som_cev_clear(SomCombat *c){memset(c,0,sizeof(*c));c->next_seq=1u;c->map=0xFFFFu;}

static inline const SomCombatEvent *som_cev_emit(SomCombat *c,unsigned kind,unsigned src,unsigned owner,
                                                 unsigned target,unsigned damage,unsigned ability,
                                                 unsigned flags,uint32_t attack_id,unsigned long frame){
    SomCombatEvent *e=&c->ring[(c->next_seq-1u)%SOM_CEV_CAP];
    memset(e,0,sizeof(*e));
    e->seq=c->next_seq++;e->frame=(uint32_t)frame;e->kind=(uint8_t)kind;e->src=(uint8_t)src;
    e->owner=(uint8_t)owner;e->target=(uint8_t)target;e->damage=(uint16_t)(damage>0xFFFFu?0xFFFFu:damage);
    e->ability=(uint8_t)ability;e->flags=(uint8_t)flags;e->attack_id=attack_id;
    e->target_gen=target<SOM_CEV_ACTORS?c->a[target].gen:0u;
    if(kind==SOM_CEV_DAMAGE&&target<SOM_CEV_ACTORS)c->a[target].last_owner=owner;
    if(kind<SOM_CEV_KINDS)c->emitted[kind]++;
    if(src<SOM_CSRC_KINDS)c->by_src[src]++;
    return e;
}
/* A consumer's next event after *cursor (0 = from the oldest kept). Events
 * already overwritten are skipped and counted in c->overflow. */
static inline const SomCombatEvent *som_cev_next(SomCombat *c,uint32_t *cursor){
    if(c->next_seq<=1u)return 0;                     /* nothing yet (or never cleared: all zero) */
    const uint32_t newest=c->next_seq-1u;
    if(*cursor>=newest)return 0;
    uint32_t want=*cursor+1u;
    const uint32_t oldest=newest>=SOM_CEV_CAP?newest-SOM_CEV_CAP+1u:1u;
    if(want<oldest){c->overflow+=oldest-want;want=oldest;}
    *cursor=want;
    return &c->ring[(want-1u)%SOM_CEV_CAP];
}
/* The attack number an attacker is in (its attack pose began that many times). */
static inline uint32_t som_cev_attack_id(const SomCombat *c,unsigned actor){
    return actor<SOM_CEV_ACTORS&&c->a[actor].attacks?((uint32_t)actor<<24)|(c->a[actor].attacks&0xFFFFFFu):0u;
}
/* The proxy queued `damage` on `target` (it wrote +0x1F1 itself). */
static inline const SomCombatEvent *som_cev_proxy(SomCombat *c,unsigned target,unsigned damage,unsigned owner,
                                                  unsigned ability,unsigned long frame){
    if(target>=SOM_CEV_ACTORS||!damage)return 0;
    c->a[target].credit+=damage;
    return som_cev_emit(c,SOM_CEV_DAMAGE,SOM_CSRC_PROXY,owner,target,damage,ability,SOM_CEVF_CONFIRMED,
                        owner<SOM_CEV_ACTORS?som_cev_attack_id(c,owner):0u,frame);
}

/* The proxy took damage back off `target` (a guard's refund): `pending`
 * removed from +0x1F1, `hp` added to +0x182. The baseline moves with it, so
 * a new hit in the same frame is still seen; a BLOCKED event records it. */
static inline void som_cev_restore(SomCombat *c,unsigned target,unsigned pending,unsigned hp,unsigned owner,
                                   unsigned ability,unsigned long frame){
    if(target>=SOM_CEV_ACTORS||!(pending+hp))return;
    SomCevActor *s=&c->a[target];
    s->pending=s->pending>pending?s->pending-pending:0u;
    s->hp+=hp;
    som_cev_emit(c,SOM_CEV_BLOCKED,SOM_CSRC_PROXY,owner,target,pending+hp,ability,SOM_CEVF_CONFIRMED,0u,frame);
}

/* A support effect gave `hp` back to `target` (already written): the
 * baseline follows, and the heal is recorded with its giver. */
static inline void som_cev_heal(SomCombat *c,unsigned target,unsigned hp,unsigned owner,
                                unsigned ability,unsigned long frame){
    if(target>=SOM_CEV_ACTORS||!hp)return;
    c->a[target].hp+=hp;
    som_cev_emit(c,SOM_CEV_HEALED,SOM_CSRC_PROXY,owner,target,hp,ability,SOM_CEVF_CONFIRMED,0u,frame);
}

/* The proxy set HP or pending itself for a reason that is not damage
 * (level scaling, a reset, a dismissal): no event, the baseline follows. */
static inline void som_cev_rebase(SomCombat *c,unsigned target,unsigned hp,unsigned pending){
    if(target>=SOM_CEV_ACTORS)return;
    c->a[target].hp=hp;c->a[target].pending=pending;
}

static inline SomActorRef som_cev_ref(const SomCombat *c,unsigned actor){
    SomActorRef r;memset(&r,0,sizeof(r));
    if(actor>=SOM_CEV_ACTORS){r.actor=0xFF;return r;}
    r.kind=actor>=3u;r.actor=(uint8_t)actor;r.species=(uint8_t)c->a[actor].species;
    r.map=(uint16_t)c->map;r.gen=c->a[actor].gen;
    return r;
}
/* The occupant the ref names is still there, alive, on this map. */
static inline int som_cev_ref_live(const SomCombat *c,const SomActorRef *r){
    if(r->actor>=SOM_CEV_ACTORS)return 0;
    const unsigned i=r->actor;
    return c->a[i].present&&c->a[i].alive&&c->a[i].gen==r->gen&&r->map==(uint16_t)c->map;
}
static inline uint32_t som_cev_gen(const SomCombat *c,unsigned actor){return actor<SOM_CEV_ACTORS?c->a[actor].gen:0u;}

static inline unsigned som_cev_popcount(unsigned v){unsigned n=0;while(v){n+=v&1u;v>>=1;}return n;}

/* Once a frame, before the proxy's own writes of that frame: generations,
 * touches, damage and its attribution, misses and defeats. attacking[i]:
 * actor i is in an attack pose (counts its attacks for attack ids). */
static inline void som_cev_observe(SomCombat *c,const SomCevActorView v[SOM_CEV_ACTORS],
                                   const int attacking[SOM_CEV_ACTORS],unsigned map,unsigned long frame){
    const int new_map=map!=c->map;
    c->map=map;
    unsigned before[SOM_CEV_ACTORS];                 /* touched masks of last frame, all actors */
    for(unsigned i=0;i<SOM_CEV_ACTORS;i++)before[i]=c->a[i].present?c->a[i].touched:0u;
    for(unsigned i=0;i<SOM_CEV_ACTORS;i++){
        if(attacking[i]&&!c->a[i].attacking)c->a[i].attacks++;
        c->a[i].attacking=attacking[i];
    }
    for(unsigned i=0;i<SOM_CEV_ACTORS;i++){
        const SomCevActorView *x=&v[i];
        SomCevActor *s=&c->a[i];
        const int hero=i<3u;
        const unsigned base=hero?3u:0u;           /* the other side's first actor */
        int fresh=0;
        /* A monster that leaves its slot dying (the game can empty the slot,
         * or turn it into its death sprite, in the very tick its HP reaches
         * 0): defeated, credited as below, before the occupant changes. */
        if(!hero&&s->present&&s->alive&&!new_map&&(!x->active||x->species!=s->species||x->record!=s->record)&&
           (x->hp==0u||s->hp==0u||x->pending>=x->hp||s->pending>=s->hp))
            som_cev_emit(c,SOM_CEV_DEFEATED,SOM_CSRC_UNKNOWN,s->last_owner,i,0,0,
                         s->last_owner!=SOM_CEV_NOBODY?SOM_CEVF_CONFIRMED:0u,0,frame);
        if(!x->active){
            if(s->present&&!hero)s->gen++;
            s->present=0;s->alive=0;s->credit=0;
            continue;
        }
        if(!s->present||(!hero&&(new_map||x->species!=s->species||x->record!=s->record))||(!s->alive&&x->alive&&x->hp>0u))fresh=1;
        if(fresh){
            if(!hero||!s->present||!s->alive)s->gen++;
            s->present=1;s->alive=x->alive;s->hp=x->hp;s->pending=x->pending;s->last=x->last;
            s->mask=x->mask;s->touched=x->touched;s->species=x->species;s->record=x->record;s->credit=0;s->last_owner=SOM_CEV_NOBODY;
            continue;
        }
        /* touches on i: its hit mask +0x059 newly set (the universal record:
         * melee and projectiles alike; +0x05A is only written by some attack
         * paths, measured 2026-12-05) */
        const unsigned newly=x->mask&~s->mask&7u;
        for(unsigned j=0;j<3u;j++)if(newly&(1u<<j))
            som_cev_emit(c,SOM_CEV_CONNECTED,hero?SOM_CSRC_MONSTER:SOM_CSRC_WEAPON,base+j,i,0,0,
                         SOM_CEVF_CONFIRMED,som_cev_attack_id(c,base+j),frame);
        /* damage on i */
        const unsigned drop=s->hp>x->hp?s->hp-x->hp:0u;
        long added=(long)x->pending+(long)drop-(long)s->pending-(long)s->credit;
        if(added<0)added=0;
        const unsigned resolved=s->mask&~x->mask&7u;
        if(added>0){
            unsigned owner=SOM_CEV_NOBODY,src=SOM_CSRC_UNKNOWN,flags=0;
            const unsigned last=x->last;
            if(last!=0xFFu&&last>=base&&last<base+3u){
                const unsigned bit=1u<<(last-base),me=1u<<(i%3u);
                /* its hit: +0x1F0 just became it, or its touch of i resolved
                 * now (the mask bit cleared, or set and resolved between two
                 * observations: its +0x05A bit for i is new) */
                if(last!=s->last||(resolved&bit)||((v[last].touched&me)&&!(before[last]&me))){
                    owner=last;src=hero?SOM_CSRC_MONSTER:SOM_CSRC_WEAPON;flags=SOM_CEVF_CONFIRMED;
                    if(som_cev_popcount(resolved)>1u)flags|=SOM_CEVF_SHARED;
                }
            }else if(last==0xFFu&&s->last!=0xFFu){src=SOM_CSRC_SPELL;flags=SOM_CEVF_CONFIRMED;}
            if(owner==SOM_CEV_NOBODY&&src==SOM_CSRC_UNKNOWN){
                /* +0x1F0 says nothing (a monster's projectile, say): one
                 * attacker of the other side whose touch of i resolved now
                 * (or is new) is the game's own record of who it was */
                const unsigned me=1u<<(i%3u);
                unsigned cand=resolved;
                for(unsigned j=0;j<3u;j++)
                    if(v[base+j].active&&(v[base+j].touched&me)&&!(before[base+j]&me))cand|=1u<<j;
                if(som_cev_popcount(cand)==1u){
                    unsigned j=0;while(!(cand&(1u<<j)))j++;
                    owner=base+j;src=hero?SOM_CSRC_MONSTER:SOM_CSRC_WEAPON;flags=SOM_CEVF_CONFIRMED;
                }
            }
            if(x->hp==0u&&s->hp>0u)flags|=SOM_CEVF_LETHAL;
            som_cev_emit(c,SOM_CEV_DAMAGE,src,owner,i,(unsigned)added,0,flags,
                         owner<SOM_CEV_ACTORS?som_cev_attack_id(c,owner):0u,frame);
        }else if(resolved){
            for(unsigned j=0;j<3u;j++)if(resolved&(1u<<j))
                som_cev_emit(c,SOM_CEV_MISSED,hero?SOM_CSRC_MONSTER:SOM_CSRC_WEAPON,base+j,i,0,0,
                             SOM_CEVF_CONFIRMED,som_cev_attack_id(c,base+j),frame);
        }
        if(s->hp>0u&&x->hp==0u)       /* credit: the last attributed blow on it (unknown stays unknown) */
            som_cev_emit(c,SOM_CEV_DEFEATED,SOM_CSRC_UNKNOWN,s->last_owner,i,0,0,
                         s->last_owner!=SOM_CEV_NOBODY?SOM_CEVF_CONFIRMED:0u,0,frame);
        s->alive=x->alive;s->hp=x->hp;s->pending=x->pending;s->last=x->last;s->mask=x->mask;
        s->touched=x->touched;s->credit=0;
    }
}

/* Unresolved hits of attacker `who` on defender `target` (the defender's
 * +0x059 bit): a verified hit is still pending, the swing is not a miss yet. */
static inline int som_cev_resolving(const SomCevActorView v[SOM_CEV_ACTORS],unsigned who,unsigned target){
    if(who>=SOM_CEV_ACTORS||target>=SOM_CEV_ACTORS||(who<3u)==(target<3u))return 0;
    return (v[target].mask&(1u<<(who%3u)))!=0;
}

static const char *const som_cev_kind_names[SOM_CEV_KINDS]={"-","connected","damage","missed","defeated",
    "blocked","parry","intercept","guard broken","object hit","healed"};
static const char *const som_cev_src_names[SOM_CSRC_KINDS]={"unknown","weapon","monster","spell","proxy"};
/* An audit of one occupant (Phase F-I acceptance scenario A): every event
 * on target `target` of generation `gen`, read as it is emitted (fed every
 * frame: the ring is short), totalled by owner. A duplicate is an event
 * equal to one before it in kind, frame, owner, damage and attack id. */
typedef struct {
    int on;
    unsigned target;
    uint32_t gen,cursor,lost_events;
    unsigned damage[SOM_CEV_ACTORS+1u];  /* by owner; [SOM_CEV_ACTORS]: nobody (unknown) */
    unsigned healed,defeated,duplicates,events,proxy;
    SomCombatEvent last[8];
    unsigned nlast;
    /* Checked every frame while the occupant lives (som_cev_audit_observe):
     * the events' total against what its HP shows (HP lost + damage the
     * game has queued, +0x1F1, + HP given back). The game queues blows and
     * applies them later, so a dying monster's queue can exceed its HP:
     * only the per-frame identity holds, not a "killing blow". */
    unsigned frames,mismatches;
    long first_bad_seen;
    unsigned first_bad_total;
} SomCevAudit;
static inline void som_cev_audit_begin(SomCevAudit *a,const SomCombat *c,unsigned target,uint32_t gen){
    memset(a,0,sizeof(*a));a->on=1;a->target=target;a->gen=gen;
    a->cursor=c->next_seq?c->next_seq-1u:0u;
}
static inline void som_cev_audit_feed(SomCevAudit *a,SomCombat *c){
    if(!a->on)return;
    const uint32_t before=c->overflow;
    const SomCombatEvent *e;
    while((e=som_cev_next(c,&a->cursor))){
        if(e->target!=a->target||e->target_gen!=a->gen)continue;
        a->events++;
        int dup=0;
        for(unsigned k=0;k<a->nlast&&!dup;k++){
            const SomCombatEvent *p=&a->last[k];
            dup=p->kind==e->kind&&p->frame==e->frame&&p->owner==e->owner&&p->damage==e->damage&&
                p->attack_id==e->attack_id&&p->ability==e->ability&&p->src==e->src;
        }
        a->last[a->nlast%8u]=*e;if(a->nlast<8u)a->nlast++;else a->nlast=8u;
        if(dup){a->duplicates++;continue;}
        if(e->kind==SOM_CEV_DAMAGE){
            a->damage[e->owner<SOM_CEV_ACTORS?e->owner:SOM_CEV_ACTORS]+=e->damage;
            if(e->src==SOM_CSRC_PROXY)a->proxy+=e->damage;
        }else if(e->kind==SOM_CEV_HEALED)a->healed+=e->damage;
        else if(e->kind==SOM_CEV_DEFEATED)a->defeated++;
    }
    a->lost_events+=c->overflow-before;
}
static inline unsigned som_cev_audit_total(const SomCevAudit *a){
    unsigned t=0;for(unsigned i=0;i<=SOM_CEV_ACTORS;i++)t+=a->damage[i];return t;
}
/* One frame of the living occupant: `seen` = HP at the start - HP now +
 * queued damage + HP given back (the caller adds a->healed). */
static inline void som_cev_audit_observe(SomCevAudit *a,long seen){
    if(!a->on)return;
    a->frames++;
    const unsigned t=som_cev_audit_total(a);
    if((long)t!=seen){if(!a->mismatches){a->first_bad_seen=seen;a->first_bad_total=t;}a->mismatches++;}
}
#endif
