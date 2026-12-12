#ifndef FLXTR_SOM_SHADOW_AGENTS_H
#define FLXTR_SOM_SHADOW_AGENTS_H

/* Classic Rivalry owns its entire playable state. Coordinates are venue
 * cells, and no operation in this module accesses the RPG or its memory. */
#include <stdint.h>
#include <string.h>

enum { SA_W=20, SA_H=13, SA_BOXES=12, SA_ITEMS=3, SA_AGENTS=2,
       SA_CARRIED=SA_BOXES, SA_GROUND=SA_BOXES+1, SA_EVENTS=256 };
enum { SA_SEARCH, SA_INSPECT, SA_HIDE, SA_TRAP, SA_DISARM, SA_DECOY, SA_STEAL };
enum { SA_GLOVE, SA_SLIME, SA_CONFETTI, SA_TRAPS };
enum { SA_FOUND=8, SA_TRIGGERED, SA_EVENT_END=255 };
typedef struct {uint8_t x,y;} SaPoint;
typedef struct {uint8_t place,owner;SaPoint ground;} SaItem;
typedef struct {uint8_t kind,owner,armed,decoy;} SaFixture;
typedef struct {
    SaPoint pos;
    uint16_t stun,cooldown,extract;
    uint8_t kits,selected,target,style;
    uint16_t searched,suspicious;
} SaAgent;
typedef struct {uint32_t tick;uint8_t who,action,box;} SaEvent;
typedef struct {
    uint32_t ticks,limit,seed,rng;
    SaItem item[SA_ITEMS];
    SaFixture fixture[SA_BOXES];
    SaAgent agent[SA_AGENTS];
    uint8_t original[SA_ITEMS],active,result;
    uint16_t event_count;
    SaEvent events[SA_EVENTS];
} SaSession;

static const SaPoint sa_boxes[SA_BOXES]={
    {2,2},{7,2},{3,4},{12,2},{17,2},{15,4},
    {2,9},{7,9},{4,11},{12,9},{17,9},{15,11}
};
static const SaPoint sa_exits[]={{1,6},{18,6}};
static const char *const sa_item_names[]={"ROYAL SEAL","SCROLL","TRAVEL PERMIT"};
static const char *const sa_actions[]={"SEARCH","INSPECT","HIDE","SET TRAP","DISARM","DECOY","SHOVE"};
static const uint16_t sa_trap_duration[]={120,85,30};
static inline unsigned sa_dist(SaPoint a,SaPoint b){
    return (a.x>b.x?a.x-b.x:b.x-a.x)+(a.y>b.y?a.y-b.y:b.y-a.y);
}
static inline int sa_floor(int x,int y){
    if(x<1||x>=SA_W-1||y<1||y>=SA_H-1)return 0;
    if(x==9&&y!=3&&y!=6&&y!=10)return 0;
    if(y==6&&x!=1&&x!=5&&x!=9&&x!=14&&x!=18)return 0;
    return 1;
}
static inline int sa_visible(SaPoint from,SaPoint to){
    unsigned distance=sa_dist(from,to);
    if(distance>4)return 0;
    if(from.x!=to.x&&from.y!=to.y)
        return (from.x<9)==(to.x<9)&&(from.x>9)==(to.x>9)&&
            (from.y<6)==(to.y<6)&&(from.y>6)==(to.y>6);
    while(sa_dist(from,to)){
        if(from.x!=to.x)from.x+=from.x<to.x?1:-1;
        else from.y+=from.y<to.y?1:-1;
        if(!sa_floor(from.x,from.y))return 0;
    }
    return 1;
}
static inline uint32_t sa_random(SaSession *s){
    uint32_t x=s->rng;x^=x<<13;x^=x>>17;x^=x<<5;return s->rng=x;
}
static inline void sa_begin(SaSession *s,uint32_t seed,unsigned minutes,unsigned style){
    memset(s,0,sizeof(*s));s->active=1;s->seed=seed;s->rng=seed?seed:1;
    s->limit=minutes*3600u;
    s->agent[0]=(SaAgent){.pos={2,3},.kits=3,.target=SA_BOXES};
    s->agent[1]=(SaAgent){.pos={17,10},.kits=3,.target=SA_BOXES,.style=(uint8_t)style};
    unsigned used=0;
    for(unsigned i=0;i<SA_ITEMS;i++){
        unsigned place=sa_random(s)%SA_BOXES;
        while(used&(1u<<place))place=(place+1)%SA_BOXES;
        used|=1u<<place;s->original[i]=s->item[i].place=(uint8_t)place;
    }
}
static inline unsigned sa_have(const SaSession *s,unsigned who){
    unsigned count=0;
    for(unsigned i=0;i<SA_ITEMS;i++)count+=s->item[i].place==SA_CARRIED&&s->item[i].owner==who;
    return count;
}
static inline void sa_log(SaSession *s,unsigned who,unsigned action,unsigned box){
    /* Reserve one terminal slot even if the bounded timeline fills. */
    if(s->event_count<SA_EVENTS-1u)
        s->events[s->event_count++]=(SaEvent){s->ticks,who,action,box};
}
static inline int sa_box_at(SaPoint p){
    for(unsigned i=0;i<SA_BOXES;i++)if(sa_dist(p,sa_boxes[i])<=1)return (int)i;
    return -1;
}
static inline int sa_move(SaAgent *a,int dx,int dy){
    int x=a->pos.x+dx,y=a->pos.y+dy;
    if(a->stun||!sa_floor(x,y))return 0;
    a->pos=(SaPoint){x,y};a->extract=0;return 1;
}
static inline int sa_action(SaSession *s,unsigned who,unsigned action,unsigned selection){
    SaAgent *a=&s->agent[who],*rival=&s->agent[1-who];
    if(s->result||a->stun)return 0;
    int box=sa_box_at(a->pos);
    if(action==SA_STEAL){
        if(a->cooldown||sa_dist(a->pos,rival->pos)>1)return 0;
        a->cooldown=rival->stun?150:25;
        if(rival->stun){
            for(unsigned i=0;i<SA_ITEMS;i++)
                if(s->item[i].place==SA_CARRIED&&s->item[i].owner==1-who){
                    s->item[i].owner=(uint8_t)who;sa_log(s,who,action,i);break;
                }
        }else{
            rival->stun=40;rival->extract=0;
        }
        return 1;
    }
    if(action==SA_SEARCH){
        for(unsigned i=0;i<SA_ITEMS;i++)if(s->item[i].place==SA_GROUND&&!sa_dist(a->pos,s->item[i].ground)){
            s->item[i].place=SA_CARRIED;s->item[i].owner=(uint8_t)who;sa_log(s,who,SA_FOUND,i);return 1;
        }
    }
    if(box<0)return 0;
    SaFixture *f=&s->fixture[box];
    switch(action){
        case SA_INSPECT:
            if(f->armed&&f->owner!=who)a->suspicious|=(uint16_t)(1u<<box);
            else a->suspicious&=(uint16_t)~(1u<<box);
            break;
        case SA_SEARCH:
            a->searched|=(uint16_t)(1u<<box);
            if(f->armed&&f->owner!=who){
                a->stun=sa_trap_duration[f->kind];a->extract=0;f->armed=0;
                if(f->kind==SA_GLOVE)for(unsigned i=0;i<SA_ITEMS;i++)
                    if(s->item[i].place==SA_CARRIED&&s->item[i].owner==who){
                        s->item[i].place=SA_GROUND;s->item[i].ground=a->pos;break;
                    }
                sa_log(s,who,SA_TRIGGERED,box);return 1;
            }
            if(f->decoy){f->decoy=0;sa_log(s,who,SA_DECOY,box);}
            for(unsigned i=0;i<SA_ITEMS;i++)if(s->item[i].place==box){
                s->item[i].place=SA_CARRIED;s->item[i].owner=(uint8_t)who;sa_log(s,who,SA_FOUND,i);
            }
            break;
        case SA_HIDE:
            if(selection>=SA_ITEMS||s->item[selection].place!=SA_CARRIED||s->item[selection].owner!=who)return 0;
            s->item[selection].place=(uint8_t)box;break;
        case SA_TRAP:
            if(!a->kits||f->armed||selection>=SA_TRAPS)return 0;
            a->kits--;f->armed=1;f->owner=(uint8_t)who;f->kind=(uint8_t)selection;break;
        case SA_DISARM:
            if(!f->armed||(f->owner!=who&&!(a->suspicious&(1u<<box))))return 0;
            f->armed=0;a->suspicious&=(uint16_t)~(1u<<box);break;
        case SA_DECOY:
            if(!a->kits||f->decoy)return 0;
            a->kits--;f->decoy=1;break;
        default:return 0;
    }
    sa_log(s,who,action,(unsigned)box);return 1;
}
static inline void sa_route(SaAgent *a,SaPoint target){
    SaPoint queue[SA_W*SA_H];
    int8_t first[SA_H][SA_W];memset(first,-1,sizeof(first));
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    unsigned head=0,tail=0;
    queue[tail++]=a->pos;first[a->pos.y][a->pos.x]=4;
    while(head<tail){
        SaPoint p=queue[head++];
        if(!sa_dist(p,target)){
            int step=first[p.y][p.x];if(step<4)sa_move(a,dx[step],dy[step]);return;
        }
        for(int d=0;d<4;d++){
            int x=p.x+dx[d],y=p.y+dy[d];
            if(!sa_floor(x,y)||first[y][x]>=0)continue;
            first[y][x]=head==1?d:first[p.y][p.x];queue[tail++]=(SaPoint){x,y};
        }
    }
}
static inline void sa_ai(SaSession *s){
    SaAgent *a=&s->agent[1];
    if(a->stun)return;
    if(sa_have(s,1)==SA_ITEMS){
        SaPoint door=sa_exits[a->pos.x>9];if(sa_dist(a->pos,door))sa_route(a,door);return;
    }
    if(a->style!=0&&sa_dist(a->pos,s->agent[0].pos)<=1&&sa_action(s,1,SA_STEAL,0))return;
    if(a->target>=SA_BOXES){
        unsigned best=255;
        for(unsigned i=0;i<SA_BOXES;i++)if(!(a->searched&(1u<<i))){
            unsigned cost=sa_dist(a->pos,sa_boxes[i]);
            if(cost<best){best=cost;a->target=(uint8_t)i;}
        }
        if(a->target>=SA_BOXES){a->searched=0;return;}
    }
    unsigned target=a->target;
    if(sa_dist(a->pos,sa_boxes[target])>1){sa_route(a,sa_boxes[target]);return;}
    if(a->style==2){
        sa_action(s,1,SA_INSPECT,0);
        if(a->suspicious&(1u<<target))sa_action(s,1,SA_DISARM,0);
    }
    sa_action(s,1,SA_SEARCH,0);
    if(a->style==1&&s->ticks%72==0)sa_action(s,1,SA_TRAP,SA_GLOVE);
    a->target=SA_BOXES;
}
static inline int sa_exit_ready(const SaSession *s,unsigned who){
    const SaAgent *a=&s->agent[who];
    return !a->stun&&sa_have(s,who)==SA_ITEMS&&
        (!sa_dist(a->pos,sa_exits[0])||!sa_dist(a->pos,sa_exits[1]));
}
static inline void sa_tick(SaSession *s,int extracting){
    if(s->result)return;
    s->ticks++;
    if(s->ticks%9==0)sa_ai(s);
    for(unsigned i=0;i<SA_AGENTS;i++){
        SaAgent *a=&s->agent[i];
        if(a->stun)a->stun--;
        if(a->cooldown)a->cooldown--;
        if((i||extracting)&&sa_exit_ready(s,i))a->extract++;else a->extract=0;
    }
    if(s->agent[0].extract>=90)s->result=1;
    else if(s->agent[1].extract>=90)s->result=2;
    else if(s->ticks>=s->limit){
        unsigned a=sa_have(s,0),b=sa_have(s,1);s->result=a==b?3:a>b?1:2;
    }
    if(s->result)s->events[s->event_count++]=(SaEvent){s->ticks,255,SA_EVENT_END,s->result};
}
#endif
