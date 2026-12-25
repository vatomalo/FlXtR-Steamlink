#ifndef FLXTR_SOM_SHADOW_AGENTS_H
#define FLXTR_SOM_SHADOW_AGENTS_H

/* Classic Rivalry owns its entire playable state. Coordinates are venue
 * cells, and no operation in this module accesses the RPG or its memory. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { SA_W=20, SA_H=13, SA_BOXES=12, SA_ITEMS=3, SA_AGENTS=2, SA_TOWN_PEOPLE=13,
       SA_CARRIED=SA_BOXES, SA_GROUND=SA_BOXES+1, SA_EVENTS=256 };
enum { SA_SEARCH, SA_INSPECT, SA_HIDE, SA_TRAP, SA_DISARM, SA_DECOY, SA_STEAL, SA_TALK };
enum { SA_GLOVE, SA_SLIME, SA_CONFETTI, SA_TRAPS };
enum { SA_CITY_STREET, SA_CITY_PLAZA, SA_CITY_PARK, SA_CITY_BUILDING, SA_CITY_TILES };
/* The other agent's pace in frames: a step (the player's is 8), and a look into
 * a box. At 9 and none it had all three things and was gone in ten seconds. */
enum { SA_AI_STEP=27, SA_AI_LOOK=90 };
enum { SA_FOUND=8, SA_TRIGGERED, SA_EVENT_END=255 };
typedef struct {uint8_t x,y;} SaPoint;
typedef struct {uint8_t place,owner;SaPoint ground;} SaItem;
typedef struct {uint8_t kind,owner,armed,decoy;} SaFixture;
typedef struct {SaPoint pos;uint8_t slot,kind,direction,talked;uint32_t key;} SaTownPerson;     /* key: who they are everywhere else, by the caller */
typedef struct {uint16_t map;uint8_t count,peaceful;SaTownPerson person[SA_TOWN_PEOPLE];} SaTownRoster;
typedef struct {
    SaPoint pos;
    uint16_t stun,cooldown,extract,busy;
    uint8_t kits,selected,target,style;
    uint16_t searched,suspicious;
} SaAgent;
typedef struct {uint32_t tick;uint8_t who,action,box;} SaEvent;
typedef struct {
    uint32_t ticks,limit,seed,rng;
    SaItem item[SA_ITEMS];
    SaFixture fixture[SA_BOXES];
    SaAgent agent[SA_AGENTS];
    uint8_t city_tiles[SA_H][SA_W],town_count,city_ready;
    uint16_t city_map;
    uint32_t city_seed;
    SaTownPerson townspeople[SA_TOWN_PEOPLE];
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
static const char *const sa_actions[]={"SEARCH","INSPECT","HIDE","SET TRAP","DISARM","DECOY","SHOVE","TALK"};
static const uint16_t sa_trap_duration[]={120,85,30};
static inline uint32_t sa_random(SaSession *s);
static inline unsigned sa_dist(SaPoint a,SaPoint b){
    return (a.x>b.x?a.x-b.x:b.x-a.x)+(a.y>b.y?a.y-b.y:b.y-a.y);
}
static inline int sa_floor(int x,int y){
    if(x<1||x>=SA_W-1||y<1||y>=SA_H-1)return 0;
    if(x==9&&y!=3&&y!=6&&y!=10)return 0;
    if(y==6&&x!=1&&x!=5&&x!=9&&x!=14&&x!=18)return 0;
    return 1;
}
/* A small weighted WFC pass makes the city copy from the live map id and
 * town snapshot. The original walkable topology stays valid for the contest;
 * collapse chooses the street, plaza, park, and building skin. */
static inline unsigned sa_city_count(uint32_t d){unsigned n=0;while(d){d&=d-1u;n++;}return n;}
static inline int sa_city_compatible(unsigned a,unsigned b){
    static const uint8_t allowed[SA_CITY_TILES]={
        (1u<<SA_CITY_STREET)|(1u<<SA_CITY_PLAZA)|(1u<<SA_CITY_PARK),
        (1u<<SA_CITY_STREET)|(1u<<SA_CITY_PLAZA)|(1u<<SA_CITY_PARK),
        (1u<<SA_CITY_STREET)|(1u<<SA_CITY_PLAZA)|(1u<<SA_CITY_PARK)|(1u<<SA_CITY_BUILDING),
        (1u<<SA_CITY_PARK)|(1u<<SA_CITY_BUILDING)
    };
    return (allowed[a]&(1u<<b))&&(allowed[b]&(1u<<a));
}
static inline int sa_city_wfc(SaSession *s,uint32_t seed){
    uint32_t domains[SA_H][SA_W];
    for(unsigned y=0;y<SA_H;y++)for(unsigned x=0;x<SA_W;x++)
        domains[y][x]=sa_floor((int)x,(int)y)?
            (1u<<SA_CITY_STREET)|(1u<<SA_CITY_PLAZA)|(1u<<SA_CITY_PARK):
            (1u<<SA_CITY_PARK)|(1u<<SA_CITY_BUILDING);
    for(unsigned i=0;i<SA_BOXES;i++)domains[sa_boxes[i].y][sa_boxes[i].x]=1u<<SA_CITY_PLAZA;
    for(unsigned i=0;i<s->town_count;i++)
        domains[s->townspeople[i].pos.y][s->townspeople[i].pos.x]=1u<<SA_CITY_PLAZA;
    s->rng=seed?seed:1u;
    for(unsigned collapsed=0;collapsed<SA_W*SA_H;){
        int changed=1;
        while(changed){
            changed=0;
            for(unsigned y=0;y<SA_H;y++)for(unsigned x=0;x<SA_W;x++){
                const int dx[4]={0,1,0,-1},dy[4]={-1,0,1,0};
                for(unsigned d=0;d<4;d++){
                    int nx=(int)x+dx[d],ny=(int)y+dy[d];
                    if(nx<0||nx>=SA_W||ny<0||ny>=SA_H)continue;
                    uint32_t keep=0;
                    for(unsigned a=0;a<SA_CITY_TILES;a++)if(domains[y][x]&(1u<<a))
                        for(unsigned b=0;b<SA_CITY_TILES;b++)if((domains[ny][nx]&(1u<<b))&&sa_city_compatible(a,b)){keep|=1u<<a;break;}
                    if(!keep)return 0;
                    if(keep!=domains[y][x]){domains[y][x]=keep;changed=1;}
                }
            }
        }
        unsigned bx=SA_W,by=SA_H,best=SA_CITY_TILES+1u;
        const unsigned offset=sa_random(s)%(SA_W*SA_H);
        for(unsigned n=0;n<SA_W*SA_H;n++){
            unsigned i=(n+offset)%(SA_W*SA_H),x=i%SA_W,y=i/SA_W;
            unsigned count=sa_city_count(domains[y][x]);
            if(count>1u&&count<best){best=count;bx=x;by=y;}
        }
        if(bx==SA_W)break;
        unsigned total=0;
        for(unsigned t=0;t<SA_CITY_TILES;t++)if(domains[by][bx]&(1u<<t))
            total+=t==SA_CITY_STREET?5u:t==SA_CITY_BUILDING?5u:t==SA_CITY_PARK?3u:2u;
        unsigned pick=sa_random(s)%total,chosen=0;
        for(unsigned t=0;t<SA_CITY_TILES;t++)if(domains[by][bx]&(1u<<t)){
            unsigned weight=t==SA_CITY_STREET?5u:t==SA_CITY_BUILDING?5u:t==SA_CITY_PARK?3u:2u;
            if(pick<weight){chosen=t;break;}pick-=weight;
        }
        domains[by][bx]=1u<<chosen;collapsed++;
    }
    for(unsigned y=0;y<SA_H;y++)for(unsigned x=0;x<SA_W;x++){
        unsigned t=0;while(t<SA_CITY_TILES&&!(domains[y][x]&(1u<<t)))t++;
        if(t>=SA_CITY_TILES)return 0;
        s->city_tiles[y][x]=(uint8_t)t;
    }
    return 1;
}
static inline void sa_city_capture(SaTownRoster *r,const uint8_t *ram){
    memset(r,0,sizeof(*r));
    const unsigned map=ram?(((unsigned)ram[0xDC]|(unsigned)ram[0xDD]<<8)&0x1FFu):0u;
    const unsigned hero_x=ram?((unsigned)ram[0xE002]|(unsigned)ram[0xE003]<<8):0u;
    const unsigned hero_y=ram?((unsigned)ram[0xE004]|(unsigned)ram[0xE005]<<8):0u;
    r->map=(uint16_t)map;r->peaceful=ram&&!(ram[0xED]&0x80u);
    if(r->peaceful)for(unsigned slot=3;slot<16&&r->count<SA_TOWN_PEOPLE;slot++){
        const unsigned o=0xE000u+slot*0x200u;
        if(ram[o]!=1u||ram[o+0x3Du]<0x80u)continue;
        const unsigned px=(unsigned)ram[o+2u]|(unsigned)ram[o+3u]<<8;
        const unsigned py=(unsigned)ram[o+4u]|(unsigned)ram[o+5u]<<8;
        int x=SA_W/2+((int)px-(int)hero_x)/32,y=SA_H/2+((int)py-(int)hero_y)/32;
        if(x<1)x=1;
        if(x>=SA_W-1)x=SA_W-2;
        if(y<1)y=1;
        if(y>=SA_H-1)y=SA_H-2;
        r->person[r->count++]=(SaTownPerson){{(uint8_t)x,(uint8_t)y},(uint8_t)slot,ram[o+0x3Du],ram[o+0x10u],0,0};
    }
    /* The captured residents are reachable and visible meeting points. */
    for(unsigned i=0;i<r->count;i++){
        SaPoint *p=&r->person[i].pos;
        if(!sa_floor(p->x,p->y)){
            for(unsigned radius=1;radius<SA_W+SA_H;radius++){
                int found=0;
                for(int dy=-(int)radius;dy<=(int)radius&&!found;dy++)for(int dx=-(int)radius;dx<=(int)radius;dx++)
                    if((unsigned)(abs(dx)+abs(dy))==radius&&sa_floor((int)p->x+dx,(int)p->y+dy)){
                        p->x=(uint8_t)((int)p->x+dx);p->y=(uint8_t)((int)p->y+dy);found=1;break;
                    }
                if(found)break;
            }
        }
    }
}
static inline int sa_city_from_roster(SaSession *s,const SaTownRoster *r){
    s->town_count=r->count>SA_TOWN_PEOPLE?SA_TOWN_PEOPLE:r->count;
    s->city_ready=0;s->city_map=r->map;s->city_seed=s->seed^(r->map*0x9E3779B9u);
    memcpy(s->townspeople,r->person,s->town_count*sizeof(s->townspeople[0]));
    if(!sa_city_wfc(s,s->city_seed))return 0;
    s->city_ready=1;return 1;
}
static inline int sa_city_clone(SaSession *s,const uint8_t *ram){
    SaTownRoster roster;sa_city_capture(&roster,ram);return sa_city_from_roster(s,&roster);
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
static inline int sa_city_walkable(const SaSession *s,int x,int y){
    if(x<1||x>=SA_W-1||y<1||y>=SA_H-1)return 0;
    return s->city_ready?s->city_tiles[y][x]!=SA_CITY_BUILDING:sa_floor(x,y);
}
/* Visibility uses the same generated terrain as movement, not the old four
 * room walls. A diagonal cannot see through a closed building corner. */
static inline int sa_city_visible(const SaSession *s,SaPoint from,SaPoint to){
    if(!s->city_ready)return sa_visible(from,to);
    if(sa_dist(from,to)>4u)return 0;
    int x=from.x,y=from.y,tx=to.x,ty=to.y;
    int dx=abs(tx-x),dy=-abs(ty-y),sx=x<tx?1:-1,sy=y<ty?1:-1,err=dx+dy;
    while(x!=tx||y!=ty){
        int nx=x,ny=y,e=2*err;
        if(e>=dy){err+=dy;nx+=sx;}
        if(e<=dx){err+=dx;ny+=sy;}
        if(nx!=x&&ny!=y&&!sa_city_walkable(s,nx,y)&&!sa_city_walkable(s,x,ny))return 0;
        if(!sa_city_walkable(s,nx,ny))return 0;
        x=nx;y=ny;
    }
    return 1;
}
static inline int sa_move(SaSession *s,SaAgent *a,int dx,int dy){
    int x=a->pos.x+dx,y=a->pos.y+dy;
    if(a->stun||!sa_city_walkable(s,x,y))return 0;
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
    if(action==SA_TALK){
        unsigned best=SA_TOWN_PEOPLE+1u,person=SA_TOWN_PEOPLE;
        for(unsigned i=0;i<s->town_count;i++){
            unsigned distance=sa_dist(a->pos,s->townspeople[i].pos);
            if(distance<=1u&&distance<best){best=distance;person=i;}
        }
        if(person>=s->town_count)return 0;
        s->townspeople[person].talked=1;sa_log(s,who,action,person);return 1;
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
static inline void sa_route(SaSession *s,SaAgent *a,SaPoint target){
    SaPoint queue[SA_W*SA_H];
    int8_t first[SA_H][SA_W];memset(first,-1,sizeof(first));
    static const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
    unsigned head=0,tail=0;
    queue[tail++]=a->pos;first[a->pos.y][a->pos.x]=4;
    while(head<tail){
        SaPoint p=queue[head++];
        if(!sa_dist(p,target)){
            int step=first[p.y][p.x];if(step<4)sa_move(s,a,dx[step],dy[step]);return;
        }
        for(int d=0;d<4;d++){
            int x=p.x+dx[d],y=p.y+dy[d];
            if(!sa_city_walkable(s,x,y)||first[y][x]>=0)continue;
            first[y][x]=head==1?d:first[p.y][p.x];queue[tail++]=(SaPoint){x,y};
        }
    }
}
static inline void sa_ai(SaSession *s){
    SaAgent *a=&s->agent[1];
    if(a->stun)return;
    if(sa_have(s,1)==SA_ITEMS){
        SaPoint door=sa_exits[a->pos.x>9];if(sa_dist(a->pos,door))sa_route(s,a,door);return;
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
    if(sa_dist(a->pos,sa_boxes[target])>1){sa_route(s,a,sa_boxes[target]);return;}
    if(a->style==2){
        sa_action(s,1,SA_INSPECT,0);
        if(a->suspicious&(1u<<target))sa_action(s,1,SA_DISARM,0);
    }
    sa_action(s,1,SA_SEARCH,0);a->busy=SA_AI_LOOK;
    if(a->style==1&&s->ticks%(8u*SA_AI_STEP)==0)sa_action(s,1,SA_TRAP,SA_GLOVE);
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
    if(s->agent[1].busy)s->agent[1].busy--;
    else if(s->ticks%SA_AI_STEP==0)sa_ai(s);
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
