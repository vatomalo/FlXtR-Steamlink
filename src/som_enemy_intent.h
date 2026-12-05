#ifndef FLXTR_SOM_ENEMY_INTENT_H
#define FLXTR_SOM_ENEMY_INTENT_H
/* Enemy movement and attack arbitration (Phase F-I 7).
 *
 * Several systems want to move a monster or delay its swing: the enemy
 * tactics, a general's own discipline, its cohort orders, the old general
 * orders, Bunshin deception, stealth, telegraphs. Before this, each wrote
 * the native velocity (+6/+7) or swing gauge (+0x1ED) itself, and whichever
 * ran last won. Now each PROPOSES an intent for a monster slot; this file
 * resolves them once per frame into one result, which the caller applies
 * through the verified levers (som_tac_steer, som_tac_hold_ground, the
 * gauge raise; a 1 px walk, a dash or an anchor for generals).
 *
 * Order (7.3): the caller observes and perceives first (who each monster
 * can see, which clone it believes in), then the systems propose, then:
 *  1. invalid actor (dead, gone, not a combat monster): nothing;
 *  2. under the party's control (the familiar): every enemy intent refused;
 *  3. forced movement (the game's hurt knockback, a pull, a freeze): no
 *     voluntary movement; telegraph holds still compose; during the
 *     game's own knockback only, a proposal marked through_hurt (a
 *     general's brace against it, footwork out of it) still competes;
 *  4. a committed native attack (its swing is playing): no movement;
 *  5. movement: the highest RANK wins (not a plain number per system):
 *       defensive reaction (guard, brace, a general's withdrawal)   50
 *       order to hold, retreat, protect, regroup, guard, avoid       40
 *       perception (it chases a clone it believes in)                30
 *       order to close in (press, flank, pursue, advance)            20
 *       ordinary tactics, any objective                              10
 *     equal ranks: the one proposed first (the caller's fixed order);
 *  6. constraints compose with the winner instead of replacing it: a
 *     stealth "no approach toward (x, y)" clips the axes that go there; a
 *     wall turns a blocked diagonal onto its open axis (blocked every way:
 *     reported; the hop's own terrain check and the per-axis walk decide);
 *  7. swing holds: the largest of the winner's and of every hold-only
 *     proposal (telegraphs, stealth); an outranked mover's hold is dropped.
 *
 * Every proposal keeps its status and reason for the debug view (7.4).
 * Pure; no I/O. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SOM_INTENT_SLOTS 3u
#define SOM_INTENT_MAX 8u          /* proposals per slot per frame */
#define SOM_INTENT_CONSTRAINTS 3u

enum {SOM_ISRC_TACTIC,SOM_ISRC_TELL,SOM_ISRC_DECEPTION,SOM_ISRC_STEALTH,SOM_ISRC_DISCIPLINE,
      SOM_ISRC_COHORT,SOM_ISRC_ORDER,SOM_ISRC_FORCED,SOM_ISRC_CONTROL,SOM_ISRC_COUNT};
static const char *const som_isrc_names[SOM_ISRC_COUNT]={"tactics","telegraph","deception","stealth",
    "discipline","cohort","general order","forced","control"};

enum {SOM_IL_TACTIC,SOM_IL_PERCEPTION,SOM_IL_ORDER,SOM_IL_DEFENSIVE,SOM_IL_COUNT};

enum {SOM_IOBJ_NATIVE,SOM_IOBJ_APPROACH,SOM_IOBJ_FLANK,SOM_IOBJ_PRESSURE,SOM_IOBJ_PURSUE,
      SOM_IOBJ_CHASE_CLONE,SOM_IOBJ_ADVANCE,SOM_IOBJ_RETREAT,SOM_IOBJ_WITHDRAW,SOM_IOBJ_HOLD,
      SOM_IOBJ_WAIT,SOM_IOBJ_ZONE,SOM_IOBJ_PROTECT,SOM_IOBJ_REGROUP,SOM_IOBJ_GUARD,SOM_IOBJ_AVOID,
      SOM_IOBJ_TELEGRAPH,SOM_IOBJ_COUNT};
static const char *const som_iobj_names[SOM_IOBJ_COUNT]={"native","approach","flank","pressure",
    "pursue","chase clone","advance","retreat","withdraw","hold","wait","keep distance","protect",
    "regroup","guard","avoid danger","telegraph"};
/* closing in on a target: perception (a believed clone) takes these over */
static inline int som_iobj_closes(unsigned o){
    return o==SOM_IOBJ_APPROACH||o==SOM_IOBJ_FLANK||o==SOM_IOBJ_PRESSURE||o==SOM_IOBJ_PURSUE||
           o==SOM_IOBJ_CHASE_CLONE||o==SOM_IOBJ_ADVANCE;
}

enum {SOM_IMOVE_NONE,       /* no movement opinion (a hold only) */
      SOM_IMOVE_STEER,      /* sx, sy: steer the native hop; walk 1/2: 1 px when none */
      SOM_IMOVE_GROUND,     /* stop only the part of the hop toward (tx, ty) */
      SOM_IMOVE_STOP,       /* stop the hop */
      SOM_IMOVE_DASH,       /* sx, sy at `speed` px a frame, native hop stopped */
      SOM_IMOVE_ANCHOR,     /* stay at (tx, ty): undo a slide */
      SOM_IMOVE_STEP};      /* sx, sy: one 1 px step onto open ground, the hop untouched */

enum {SOM_IST_PENDING,SOM_IST_CHOSEN,SOM_IST_COMPOSED,SOM_IST_OUTRANKED,SOM_IST_INVALID,
      SOM_IST_CONTROLLED,SOM_IST_FORCED,SOM_IST_COMMITTED,SOM_IST_BLOCKED,SOM_IST_COUNT};
static const char *const som_ist_names[SOM_IST_COUNT]={"pending","chosen","composed","outranked",
    "invalid actor","under the party's control","forced movement","committed attack","blocked by a wall"};

typedef struct {
    uint8_t source,layer,objective,move,status,walk,speed,hold;
    uint8_t through_hurt;  /* also during the game's own knockback (a brace, footwork) */
    int8_t sx,sy;
    int16_t tx,ty;
    int16_t target;        /* hero 0-2, a clone id (>= 16), or -1 */
    char reason[28];
} SomIntent;

typedef struct {           /* a constraint that composes with the winner */
    uint8_t source;
    int16_t tx,ty;         /* no approach toward here */
} SomIntentNoToward;

typedef struct {
    SomIntent p[SOM_INTENT_MAX];
    uint8_t n;
    SomIntentNoToward nt[SOM_INTENT_CONSTRAINTS];
    uint8_t nnt;
    uint8_t forced_src;          /* 0xFF: none */
    unsigned long forced_until;  /* forced while frame < this */
    char forced_reason[24];
    /* the result */
    int8_t chosen;               /* index into p, or -1 */
    uint8_t move,walk,speed,hold,state;  /* state: SOM_IST_* when an actor state decided */
    int8_t sx,sy;
    int16_t tx,ty;
    uint8_t clipped;             /* axes taken off by constraints (1 x, 2 y) */
    uint8_t wall;                /* the step is blocked every way (reported, not refused) */
    uint8_t ground_all;          /* GROUND from the constraints: stop the way toward EVERY nt[] point */
    /* the last logged result (trace on change) */
    uint8_t shown_src,shown_obj,shown_state;
} SomIntentSlot;

typedef struct {
    SomIntentSlot s[SOM_INTENT_SLOTS];
    unsigned long frame;
    uint32_t resolved,rejected,writes;
} SomIntentBoard;

static inline void som_intent_board_clear(SomIntentBoard *b){
    memset(b,0,sizeof(*b));
    for(unsigned k=0;k<SOM_INTENT_SLOTS;k++){
        b->s[k].forced_src=0xFFu;b->s[k].chosen=-1;
        b->s[k].shown_src=b->s[k].shown_obj=b->s[k].shown_state=0xFFu;
    }
}
/* A new frame: proposals and constraints go; forced windows stay. */
static inline void som_intent_begin(SomIntentBoard *b,unsigned long frame){
    b->frame=frame;
    for(unsigned k=0;k<SOM_INTENT_SLOTS;k++){
        SomIntentSlot *s=&b->s[k];
        s->n=0;s->nnt=0;s->chosen=-1;s->move=SOM_IMOVE_NONE;s->walk=s->speed=s->hold=0;
        s->sx=s->sy=0;s->tx=s->ty=0;s->clipped=0;s->wall=0;s->ground_all=0;s->state=SOM_IST_PENDING;
    }
}
static inline SomIntent *som_intent_propose(SomIntentBoard *b,unsigned slot,unsigned source,unsigned layer,
                                            unsigned objective,unsigned move,const char *reason){
    if(slot>=SOM_INTENT_SLOTS)return NULL;
    SomIntentSlot *s=&b->s[slot];
    if(s->n>=SOM_INTENT_MAX)return NULL;
    SomIntent *p=&s->p[s->n++];
    memset(p,0,sizeof(*p));
    p->source=(uint8_t)source;p->layer=(uint8_t)layer;p->objective=(uint8_t)objective;p->move=(uint8_t)move;
    p->target=-1;
    if(reason){strncpy(p->reason,reason,sizeof(p->reason)-1u);}
    return p;
}
static inline void som_intent_steer(SomIntent *p,int sx,int sy,int walk){
    if(!p)return;
    p->sx=(int8_t)(sx>0?1:sx<0?-1:0);p->sy=(int8_t)(sy>0?1:sy<0?-1:0);p->walk=(uint8_t)walk;
}
static inline void som_intent_no_toward(SomIntentBoard *b,unsigned slot,unsigned source,int tx,int ty){
    if(slot>=SOM_INTENT_SLOTS)return;
    SomIntentSlot *s=&b->s[slot];
    if(s->nnt>=SOM_INTENT_CONSTRAINTS)return;
    s->nt[s->nnt++]=(SomIntentNoToward){(uint8_t)source,(int16_t)tx,(int16_t)ty};
}
/* Stealth (Phase F-I 7): no approach toward each hero the monster cannot
 * perceive (bit h of `unseen`) that stands on its layer (present[h]), at
 * (hx[h], hy[h]). A visible hero, however near, adds nothing. Returns the
 * number of constraints added. */
static inline unsigned som_intent_stealth_constraints(SomIntentBoard *b,unsigned slot,unsigned unseen,
                                                      const int present[3],const int hx[3],const int hy[3]){
    if(slot>=SOM_INTENT_SLOTS)return 0;
    unsigned n=0;
    for(unsigned h=0;h<3u;h++){
        if(!(unseen&(1u<<h))||!present[h])continue;
        const uint8_t before=b->s[slot].nnt;
        som_intent_no_toward(b,slot,SOM_ISRC_STEALTH,hx[h],hy[h]);
        if(b->s[slot].nnt>before)n++;
    }
    return n;
}
/* Forced movement for `frames` frames from now (a pull, a freeze). */
static inline void som_intent_force(SomIntentBoard *b,unsigned slot,unsigned source,unsigned long frames,
                                    const char *reason){
    if(slot>=SOM_INTENT_SLOTS)return;
    SomIntentSlot *s=&b->s[slot];
    const unsigned long until=b->frame+frames;
    if(until>s->forced_until||s->forced_src==0xFFu){
        s->forced_until=until;s->forced_src=(uint8_t)source;
        strncpy(s->forced_reason,reason?reason:"",sizeof(s->forced_reason)-1u);
        s->forced_reason[sizeof(s->forced_reason)-1u]=0;
    }
}
static inline int som_intent_forced(const SomIntentBoard *b,unsigned slot){
    return slot<SOM_INTENT_SLOTS&&b->s[slot].forced_src!=0xFFu&&b->frame<b->s[slot].forced_until;
}

static inline unsigned som_intent_rank(const SomIntent *p){
    switch(p->layer){
    case SOM_IL_DEFENSIVE:return 50u;
    case SOM_IL_ORDER:return som_iobj_closes(p->objective)?20u:40u;
    case SOM_IL_PERCEPTION:return 30u;
    default:return 10u;
    }
}

/* The actor's state as the caller read it from the native record. */
typedef struct {
    int valid;            /* a live combat monster */
    int controlled;       /* the party's familiar */
    int hurt;             /* +0x1C == 0x40: the game's own knockback */
    int attacking;        /* +0x1C == 0x20/0x80: its swing is playing */
    int x,y;
} SomIntentActor;

/* Wall test for a 1 px step from (x, y) by (sx, sy); NULL: no walls. */
typedef int (*SomIntentOpen)(void *ctx,int x,int y,int sx,int sy);

static inline void som_intent_resolve(SomIntentBoard *b,unsigned slot,const SomIntentActor *a,
                                      SomIntentOpen open,void *ctx){
    if(slot>=SOM_INTENT_SLOTS)return;
    SomIntentSlot *s=&b->s[slot];
    b->resolved++;
    unsigned state=SOM_IST_PENDING;
    const int pulled=som_intent_forced(b,slot);
    if(!a->valid)state=SOM_IST_INVALID;
    else if(a->controlled)state=SOM_IST_CONTROLLED;
    else if(a->hurt||pulled)state=SOM_IST_FORCED;
    else if(a->attacking)state=SOM_IST_COMMITTED;
    s->state=(uint8_t)state;
    const int hurt_only=state==SOM_IST_FORCED&&!pulled;
    /* the mover: highest rank among the proposals that move */
    int best=-1;unsigned best_rank=0;
    for(unsigned i=0;i<s->n;i++){
        SomIntent *p=&s->p[i];
        if(p->move==SOM_IMOVE_NONE)continue;
        if(state!=SOM_IST_PENDING&&!(hurt_only&&p->through_hurt)){p->status=(uint8_t)state;b->rejected++;continue;}
        const unsigned r=som_intent_rank(p);
        if(best<0||r>best_rank){best=(int)i;best_rank=r;}
    }
    for(unsigned i=0;i<s->n&&best>=0;i++){
        SomIntent *p=&s->p[i];
        if(p->move==SOM_IMOVE_NONE||(int)i==best)continue;
        p->status=SOM_IST_OUTRANKED;b->rejected++;
    }
    if(best>=0){
        SomIntent *p=&s->p[best];
        p->status=SOM_IST_CHOSEN;s->chosen=(int8_t)best;
        s->move=p->move;s->walk=p->walk;s->speed=p->speed;s->sx=p->sx;s->sy=p->sy;s->tx=p->tx;s->ty=p->ty;
        s->hold=p->hold;
        /* constraints: never toward a hidden figure; never into a wall */
        if(s->move==SOM_IMOVE_STEER||s->move==SOM_IMOVE_DASH||s->move==SOM_IMOVE_STEP){
            for(unsigned c=0;c<s->nnt;c++){
                const int dx=s->nt[c].tx-a->x,dy=s->nt[c].ty-a->y;
                if(s->sx&&((s->sx>0)==(dx>0))&&dx){s->sx=0;s->clipped|=1u;}
                if(s->sy&&((s->sy>0)==(dy>0))&&dy){s->sy=0;s->clipped|=2u;}
            }
            /* a blocked diagonal goes along its open axis (a wall is not a
             * goal); blocked every way, the request stands: the game's own
             * terrain check stops a hop, and a 1 px walk is tested per axis
             * where it is applied (s->wall reports it) */
            if(open&&(s->sx||s->sy)&&!open(ctx,a->x,a->y,s->sx,s->sy)){
                if(s->sx&&s->sy&&open(ctx,a->x,a->y,s->sx,0)){s->sy=0;s->clipped|=2u;}
                else if(s->sx&&s->sy&&open(ctx,a->x,a->y,0,s->sy)){s->sx=0;s->clipped|=1u;}
                else s->wall=1;
            }
            if(!s->sx&&!s->sy&&s->nnt){
                /* nothing left to steer (stealth took it): stop the way toward */
                s->move=SOM_IMOVE_GROUND;s->tx=s->nt[0].tx;s->ty=s->nt[0].ty;s->ground_all=1;
            }
        }
    }else if(state==SOM_IST_PENDING&&s->nnt){       /* no mover: stealth still stops the way toward */
        s->move=SOM_IMOVE_GROUND;s->tx=s->nt[0].tx;s->ty=s->nt[0].ty;s->ground_all=1;
    }
    /* swing holds: hold-only proposals compose (raise only); a committed
     * swing or an invalid / controlled actor takes none */
    if(state==SOM_IST_PENDING||state==SOM_IST_FORCED){
        for(unsigned i=0;i<s->n;i++){
            SomIntent *p=&s->p[i];
            if(p->move!=SOM_IMOVE_NONE)continue;
            p->status=SOM_IST_COMPOSED;
            if(p->hold>s->hold)s->hold=p->hold;
        }
    }else{
        for(unsigned i=0;i<s->n;i++)if(s->p[i].move==SOM_IMOVE_NONE){s->p[i].status=(uint8_t)state;b->rejected++;}
        s->hold=0;
    }
    if(s->hold>45u)s->hold=45u;
}

/* One line for the debug view: the final intent and what was turned down. */
static inline size_t som_intent_describe(const SomIntentSlot *s,char *out,size_t cap){
    if(!out||!cap)return 0;
    size_t n=0;
    int w;
    if(s->state!=SOM_IST_PENDING&&s->chosen<0)
        w=snprintf(out,cap,"final: none (%s%s%s)",som_ist_names[s->state<SOM_IST_COUNT?s->state:0],
                   s->state==SOM_IST_FORCED&&s->forced_reason[0]?": ":"",
                   s->state==SOM_IST_FORCED?s->forced_reason:"");
    else if(s->chosen>=0){
        const SomIntent *p=&s->p[s->chosen];
        w=snprintf(out,cap,"final: %s (%s%s%s)%s",som_iobj_names[p->objective<SOM_IOBJ_COUNT?p->objective:0],
                   som_isrc_names[p->source<SOM_ISRC_COUNT?p->source:0],p->reason[0]?", ":"",p->reason,
                   s->clipped?(s->clipped==3u?" clipped to a stop":" clipped"):s->wall?" (wall ahead)":"");
    }else w=snprintf(out,cap,"final: native");
    if(w<0)return 0;
    n=(size_t)w<cap?(size_t)w:cap-1u;
    if(s->hold&&n<cap){w=snprintf(out+n,cap-n,", swing held %u",s->hold);if(w>0)n+=(size_t)w<cap-n?(size_t)w:cap-n-1u;}
    for(unsigned i=0;i<s->n&&n+8u<cap;i++){
        const SomIntent *p=&s->p[i];
        if(p->status==SOM_IST_CHOSEN||p->status==SOM_IST_COMPOSED)continue;
        w=snprintf(out+n,cap-n,"; rejected %s %s: %s",som_isrc_names[p->source<SOM_ISRC_COUNT?p->source:0],
                   som_iobj_names[p->objective<SOM_IOBJ_COUNT?p->objective:0],
                   som_ist_names[p->status<SOM_IST_COUNT?p->status:0]);
        if(w<0)break;
        n+=(size_t)w<cap-n?(size_t)w:cap-n-1u;
    }
    return n;
}
#endif
