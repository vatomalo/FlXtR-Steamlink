#ifndef FLXTR_SOM_NATIVE_TOWN_H
#define FLXTR_SOM_NATIVE_TOWN_H
/* A generated native town, adjacent to (but not part of) Luka's region.
 * Learn native tile adjacency from the actual residents' town. Never carry
 * over campaign events. The live native object loader creates the residents. */
#include "som_mapgen.h"
#include "som_map_clone.h"

enum {
    SNT_SLOT=SOMG_SLOTS, SNT_MAP=SOMG_MAP+SNT_SLOT,
    SNT_HEADER=SOMG_HEADER_AT+SOMG_HEADER_SLOT*SNT_SLOT,
    SNT_PLIST=SOMG_PLIST_AT+SOMG_PLIST_SLOT*SNT_SLOT,
    SNT_EVENTS=SOMG_EVENTS_AT+SOMG_EVENTS_SLOT*SNT_SLOT,
    SNT_MAX=(SOMG_HEADER_LEN-SOMG_HEADER_SLOT*SNT_SLOT-8)/8,
    SNT_EVENT_LEN=16
};
#define SNT_ROOMS_MAX 6u
#define SNT_OWN_AGAIN 2u          /* rounds of tries more on a map's own tiles */
#define SNT_TRIES 8u              /* each asks for less than the one before */
typedef struct {
    uint8_t kind;
} SntResident;
typedef struct {
    uint8_t hdr[8],records[SNT_MAX][8],layer[2][SOMG_CELLS];
    uint8_t body[SOMG_PIECES_LEN];
    unsigned count;
    unsigned rooms;uint8_t mid[SNT_ROOMS_MAX][2];   /* planned rooms beyond the arrival hall, all reachable; the last is the farthest */
    uint8_t floor[SOMG_CELLS/8];                    /* ground reachable from the arrival */
    uint8_t plain[SOMG_CELLS/8];                    /* of it, where nothing is drawn over who stands there */
    size_t len1,len2;
} SntTown;

/* Only one reserved native slot. Accept either the packed boundary of an
 * installed Luka region or the original verified empty map-table tail. */
static inline int snt_space(const uint8_t *rom,size_t size,int owned){
    if(!rom||size<0x400000u||!somg_turbo_banks(rom,size))return 0;
    const unsigned tab[3]={0x7000u,0x5000u,0x4000u};
    const unsigned start[3]={SNT_HEADER,SNT_PLIST,SNT_EVENTS};
    const unsigned lim[3]={SOMG_HEADER_AT+SOMG_HEADER_LEN,SOMG_PLIST_AT+SOMG_PLIST_LEN,SOMG_EVENTS_AT+SOMG_EVENTS_LEN};
    for(unsigned i=0;i<3;i++){
        const unsigned here=somg_w(rom,somg_at(0xC8,tab[i]+2u*SNT_MAP));
        const unsigned next=somg_w(rom,somg_at(0xC8,tab[i]+2u*(SNT_MAP+1u)));
        if(!owned){
            if((here!=start[i]&&(here!=next||here!=somg_w(rom,somg_at(0xC8,tab[i]+2u*(SNT_MAP-1u)))))||
               next!=somg_w(rom,somg_at(0xC8,tab[i]+2u*(SNT_MAP+2u)))||
               !somg_blank(rom+somg_at(0xC8,start[i]),lim[i]-start[i]))return 0;
        }else if(here!=start[i]||next<=start[i]||next>lim[i]||
                 (i==0u&&((next-start[i]-8u)%8u||next-start[i]<16u))||
                 (i==1u&&next-start[i]!=12u)||(i==2u&&next-start[i]!=SNT_EVENT_LEN))return 0;
    }
    const size_t at=somg_slot_pieces(SNT_SLOT);
    const unsigned p0=somg_slot_pid(SNT_SLOT,0),p1=somg_slot_pid(SNT_SLOT,1);
    if(!owned){
        if(!somg_zero(rom+at,SOMG_PIECES_LEN)||
           somg_w(rom,0x0D0004u+2u*p0)!=0xFFFFu||somg_w(rom,0x0D0004u+2u*p1)!=0xFFFFu)return 0;
        for(unsigned pid=0x388u;pid<1024u;pid++){
            unsigned ptr=somg_w(rom,0x0D0004u+2u*pid);
            if(ptr!=0xFFFFu&&ptr>=(at&0xffffu)&&ptr<((at&0xffffu)+SOMG_PIECES_LEN))return 0;
        }
        for(unsigned map=0;map<511u;map++){
            unsigned p=somg_w(rom,somg_at(0xC8,0x5000u+2u*map));
            const unsigned end=somg_w(rom,somg_at(0xC8,0x5000u+2u*(map+1u)));
            if(map==SNT_MAP)continue;
            while(p+5u<=end){
                if(rom[somg_at(0xC8,p)]>=0xfeu)p++;
                if(p+5u>end)break;
                const uint8_t *r=rom+somg_at(0xC8,p);
                const unsigned pid=r[2]|(r[3]&1u)<<8|(r[4]&1u)<<9;
                if(pid==p0||pid==p1)return 0;
                p+=5;
            }
        }
    }else if(somg_w(rom,0x0D0004u+2u*p0)!=(at&0xffffu)||
             somg_w(rom,0x0D0004u+2u*p1)<=(at&0xffffu)||
             somg_w(rom,0x0D0004u+2u*p1)>=(at&0xffffu)+SOMG_PIECES_LEN)return 0;
    for(unsigned n=0;n<0x400u;n++)
        if((somg_w(rom,somg_at(0xC8,0x3000u+4u*n))&0x1ffu)>=SNT_MAP-1u&&
           (somg_w(rom,somg_at(0xC8,0x3000u+4u*n))&0x1ffu)<=SNT_MAP+1u)return 0;
    const unsigned noop=somg_w(rom,SOM_CLONE_NOOP_PTR)|((unsigned)rom[SOM_CLONE_NOOP_PTR+2u]<<16);
    const size_t tr=somg_at(0xC8,0x3000u+4u*SOMG_ARRIVAL);
    return noop==0xe37640u&&!rom[noop-0xc00000u]&&
           somg_w(rom,tr)==(SOMG_TEMPLATE|(21u<<9))&&rom[tr+2u]==74u&&(rom[tr+3u]&31u)==3u;
}

/* Complete the roster from real map object records, not just the native
 * loader's camera-local active actors. A record must be active under the
 * current event flags and have an actual NPC event. Count repeated kinds
 * (different actors legitimately share sprites), but not alternate records
 * on the same tile. Existing live seats and the invited host come first.
 * Returns at most the reserved native object capacity, never a fake actor. */
static inline unsigned snt_complete_roster(const uint8_t *rom,size_t size,unsigned map,
                                           const uint8_t flags[256],SntResident res[SNT_MAX],unsigned count){
    if(!rom||!flags||size<0x400000u||map>=SOMG_MAP||count>SNT_MAX)return count;
    unsigned p=somg_w(rom,somg_at(0xc8,0x7000u+2u*map));
    unsigned end=somg_w(rom,somg_at(0xc8,0x7000u+2u*(map+1u)));
    if(end<p+8u||(end-p-8u)%8u)return count;
    const unsigned start=p+8u;
    unsigned loaded[256]={0},eligible[256]={0};
    for(unsigned i=0;i<count;i++)loaded[res[i].kind]++;
    for(p=start;p+8u<=end&&count<SNT_MAX;p+=8u){
        const uint8_t *r=rom+somg_at(0xc8,p);unsigned kind=r[5],value=flags[r[0]]&15u;
        unsigned event=somg_w(r,6u)&0x7ffu;
        if(kind<0x80u||!event||event==SOM_CLONE_NOOP||value<(r[1]>>4)||value>(r[1]&15u))continue;
        int duplicate=0;
        for(unsigned j=start;j<p;j+=8u){
            const uint8_t *q=rom+somg_at(0xc8,j);unsigned v=flags[q[0]]&15u,e=somg_w(q,6u)&0x7ffu;
            if(q[5]==kind&&(q[2]&0x7fu)==(r[2]&0x7fu)&&(q[3]&0x7fu)==(r[3]&0x7fu)&&
               e&&e!=SOM_CLONE_NOOP&&v>=(q[1]>>4)&&v<=(q[1]&15u)){duplicate=1;break;}
        }
        if(!duplicate&&++eligible[kind]>loaded[kind])res[count++].kind=(uint8_t)kind;
    }
    return count;
}

/* A native connected plaza with space beside each NPC; approach the actors
 * using ordinary field movement. No doors or story triggers in this venue. */
static inline unsigned snt_component(const SomgModel *m,const uint16_t *tok,unsigned start,uint8_t *seen){
    uint16_t q[SOMG_CELLS];unsigned head=0,n=0;
    memset(seen,0,SOMG_CELLS);
    if(start>=SOMG_CELLS||m->cls[tok[start]]!=SOMG_CLS_WALK)return 0;
    seen[start]=1;q[n++]=(uint16_t)start;
    while(head<n){
        unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){
            int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
            if(!somg_inside(x,y,1))continue;
            unsigned k=(unsigned)(y*SOMG_W+x);
            if(!seen[k]&&m->cls[tok[k]]==SOMG_CLS_WALK){seen[k]=1;q[n++]=(uint16_t)k;}
        }
    }
    return n;
}
/* Indoor places are planned before the tiles are chosen: the arrival hall,
 * `want` more rooms further in, and corridors that tie each room to one that
 * is already joined. Without a plan WFC turns an indoor sample into a single
 * bare rectangle. Cells away from the plan stay solid, from one tile on when
 * `tight` (rooms stay rooms), else from where a wall face ends. Returns the rooms
 * placed; their centres go to `mid`. */
static inline unsigned snt_plan_rooms(SomgPlan *p,uint64_t *rng,unsigned want,int tight,uint8_t mid[SNT_ROOMS_MAX][2]){
    int box[SNT_ROOMS_MAX+1u][4]={{14,28,26,37}};      /* x0 y0 x1 y1, the hall first */
    unsigned n=1;uint8_t plan[SOMG_CELLS];memset(plan,0,sizeof(plan));
    if(want>SNT_ROOMS_MAX)want=SNT_ROOMS_MAX;
    for(unsigned t=0;t<160u&&n<=want;t++){
        const int w=5+(int)somg_below(rng,6),h=4+(int)somg_below(rng,4);
        const int x=2+(int)somg_below(rng,(unsigned)(SOMG_W-3-w)),y=5+(int)somg_below(rng,(unsigned)(SOMG_H-8-h));
        int clear=1;                                /* walls are three or four tiles tall above a room */
        for(unsigned k=0;k<n&&clear;k++)
            clear=x>box[k][2]+3||x+w-1<box[k][0]-3||y>box[k][3]+5||y+h-1<box[k][1]-5;
        if(!clear)continue;
        box[n][0]=x;box[n][1]=y;box[n][2]=x+w-1;box[n][3]=y+h-1;n++;
    }
#define SNT_FLOOR(X,Y,WHAT) do{const int fx_=(X),fy_=(Y);if(somg_inside(fx_,fy_,1)){const unsigned i_=(unsigned)(fy_*SOMG_W+fx_);\
        plan[i_]=1;if(p->mask[i_]!=SOMG_MASK_OPEN)p->mask[i_]=(WHAT);}}while(0)
    for(unsigned k=1;k<n;k++){
        for(int y=box[k][1];y<=box[k][3];y++)for(int x=box[k][0];x<=box[k][2];x++)SNT_FLOOR(x,y,SOMG_MASK_WALK);
        const int cx=(box[k][0]+box[k][2])/2,cy=(box[k][1]+box[k][3])/2;
        mid[k-1u][0]=(uint8_t)cx;mid[k-1u][1]=(uint8_t)cy;
        unsigned to=0;int best=1000;                /* the nearest room already joined */
        for(unsigned j=0;j<k;j++){
            const int d=abs(cx-(box[j][0]+box[j][2])/2)+abs(cy-(box[j][1]+box[j][3])/2);
            if(d<best){best=d;to=j;}
        }
        int x=cx,y=cy;const int gx=(box[to][0]+box[to][2])/2,gy=(box[to][1]+box[to][3])/2;
        const int across=(int)somg_below(rng,2);     /* the elbow on one side or the other */
        for(int leg=0;leg<2;leg++){
            if((leg^across)!=0)while(x!=gx){for(int o=0;o<3;o++)SNT_FLOOR(x,y+o-1,SOMG_MASK_WALK);x+=gx>x?1:-1;}
            else while(y!=gy){for(int o=0;o<3;o++)SNT_FLOOR(x+o-1,y,SOMG_MASK_WALK);y+=gy>y?1:-1;}
            for(int oy=-1;oy<=1;oy++)for(int ox=-1;ox<=1;ox++)SNT_FLOOR(x+ox,y+oy,SOMG_MASK_WALK);
        }
    }
#undef SNT_FLOOR
    for(int y=28;y<=37;y++)for(int x=14;x<=26;x++)plan[y*SOMG_W+x]=1;
    for(int y=0;y<SOMG_H;y++)for(int x=0;x<SOMG_W;x++){
        const int i=y*SOMG_W+x;int near=0;
        const int up=tight?1:2,down=tight?1:5,side=tight?1:3;
        for(int oy=-up;oy<=down&&!near;oy++)for(int ox=-side;ox<=side&&!near;ox++)
            near=somg_inside(x+ox,y+oy,0)&&plan[(y+oy)*SOMG_W+x+ox];
        if(!near&&p->mask[i]==SOMG_ANY)p->mask[i]=SOMG_MASK_BLOCK;
    }
    return n-1u;
}
/* ---- landmarks: the places of a sample map worth seeing ----
 * A window of the sample is worth as much as its tiles are rare there: a
 * house, a pond, a bridge or a statue beats a wood and a meadow. Nothing is
 * listed by hand, so every land has them. */
#define SNT_MARKS 24u
typedef struct {uint16_t at;uint8_t w,h;uint32_t worth;} SntMark;
static inline int snt_common(const SomgModel *m,unsigned t){return m->weight[t]*100u>m->src_len;}   /* over 1 % of the maps */
static inline unsigned snt_marks(const SomgModel *m,unsigned mw,unsigned mh,SntMark out[SNT_MARKS]){
    unsigned n=0;uint8_t rare[SOMG_TOKMAX];
    for(unsigned t=0;t<m->ntok;t++){               /* half bits of surprise, at most 16 */
        unsigned v=0;for(uint64_t k=m->weight[t]?m->weight[t]:1u;k*k<(uint64_t)m->src_len*m->src_len/(1u<<v)&&v<16u;)v++;
        rare[t]=(uint8_t)(v>8u?v-8u:0u);
    }
    for(unsigned s=0;s<m->nsrc;s++)for(unsigned y=1;y+mh<m->src_h[s];y++)for(unsigned x=1;x+mw<m->src_w[s];x++){
        uint32_t worth=0;unsigned doors=0,walk=0,bad=0;
        const unsigned at=m->src_at[s]+y*m->src_w[s]+x;
        for(unsigned j=0;j<mh&&!bad;j++)for(unsigned i=0;i<mw;i++){
            const unsigned t=(unsigned)m->src[at+j*m->src_w[s]+i];
            const int inner=i&&j&&i+1u<mw&&j+1u<mh;
            worth+=inner?rare[t]:0u;walk+=m->cls[t]==SOMG_CLS_WALK;
            if(m->cls[t]==SOMG_CLS_TRIGGER){if(somg_door(m,t))doors++;else bad=1;}
        }
        /* whole things only: what sticks out over the edge counts against it */
        for(unsigned k=0;k<2u*(mw+mh)&&!bad;k++){
            const unsigned i=k<mw?k:k<2u*mw?k-mw:k<2u*mw+mh?0u:mw-1u,j=k<mw?0u:k<2u*mw?mh-1u:(k-2u*mw)%mh;
            const unsigned v=rare[(unsigned)m->src[at+j*m->src_w[s]+i]];worth-=worth>v?v:worth;
        }
        if(bad||doors>3u||walk*8u<mw*mh||worth<mw*mh/2u)continue;
        /* one mark per spot: the best of those that overlap by more than half */
        unsigned k=0;int beaten=0;
        while(k<n){
            const int d=(int)out[k].at-(int)m->src_at[s];int over=0;
            if(d>=0&&(unsigned)d<m->src_w[s]*m->src_h[s]){
                const int ox=abs(d%(int)m->src_w[s]-(int)x),oy=abs(d/(int)m->src_w[s]-(int)y);
                over=ox*2<(int)mw&&oy*2<(int)mh;
            }
            if(over&&out[k].worth>=worth){beaten=1;break;}
            if(over){n--;memmove(out+k,out+k+1,(n-k)*sizeof(*out));}else k++;
        }
        if(beaten||(n==SNT_MARKS&&out[n-1u].worth>=worth))continue;
        k=n<SNT_MARKS?n++:n-1u;
        while(k>0u&&out[k-1u].worth<worth){out[k]=out[k-1u];k--;}
        out[k]=(SntMark){(uint16_t)at,(uint8_t)mw,(uint8_t)mh,worth};
    }
    return n;
}
/* Narrows cells that were changed directly and tells the rest; when that
 * leaves some cell without a tile everything is put back. */
static inline int snt_settle(SomgWfc *w,const uint8_t *touched){
    unsigned qn=0;memset(w->queued,0,SOMG_CELLS);
    for(unsigned i=0;i<SOMG_CELLS;i++)if(touched[i]){
        if(!somg_count(&w->dom[i])){somg_restore(w,w->snap);memset(w->queued,0,SOMG_CELLS);return 0;}
        w->queue[qn++]=(uint16_t)i;w->queued[i]=1;
    }
    if(somg_propagate(w,&qn))return 1;
    somg_restore(w,w->snap);memset(w->queued,0,SOMG_CELLS);return 0;
}
static inline int snt_put_mark(SomgWfc *w,const SntMark *k,unsigned x0,unsigned y0,uint8_t *taken){
    const SomgModel *m=w->m;uint8_t touched[SOMG_CELLS];
    if(x0<1u||y0<1u||x0+k->w>=SOMG_W||y0+k->h>=SOMG_H)return 0;
    for(unsigned y=0;y<k->h;y++)for(unsigned x=0;x<k->w;x++){
        const unsigned i=(y0+y)*SOMG_W+x0+x;const int t=somg_src_at(m,k->at,(int)x,(int)y,NULL);
        if(taken[i]||t<0||!somg_has(&w->dom[i],(unsigned)t))return 0;
    }
    memcpy(w->snap,w->dom,sizeof(SomgSet)*SOMG_CELLS);memset(touched,0,sizeof(touched));
    for(unsigned y=0;y<k->h;y++)for(unsigned x=0;x<k->w;x++){
        const unsigned i=(y0+y)*SOMG_W+x0+x;unsigned at=0;const unsigned t=(unsigned)somg_src_at(m,k->at,(int)x,(int)y,&at);
        /* the common ground and wood round a thing may grow together with what comes next to it */
        if((x<2u||y<2u||x+2u>=k->w||y+2u>=k->h)&&snt_common(m,t))continue;
        memset(&w->dom[i],0,sizeof(SomgSet));somg_set(&w->dom[i],t);w->org[i]=(uint16_t)(at+1u);touched[i]=1;
    }
    if(!snt_settle(w,touched))return 0;
    for(unsigned y=0;y<k->h;y++)for(unsigned x=0;x<k->w;x++)taken[(y0+y)*SOMG_W+x0+x]=1;
    return 1;
}
/* A winding way, two tiles wide, from (x,y) to the ground in `way`: the
 * cheapest walk over random costs that the tiles still allow. */
static inline int snt_wind(SomgWfc *w,uint8_t *way,unsigned from){
    const SomgModel *m=w->m;uint16_t cost[SOMG_CELLS],back[SOMG_CELLS];uint8_t price[SOMG_CELLS],done[SOMG_CELLS],touched[SOMG_CELLS];
    for(unsigned i=0;i<SOMG_CELLS;i++){
        int walk=0;for(unsigned j=0;j<SOMG_WORDS;j++)walk|=(w->dom[i].w[j]&m->walk.w[j])!=0;
        price[i]=walk&&somg_inside((int)(i%SOMG_W),(int)(i/SOMG_W),2)?(uint8_t)(1u+somg_below(&w->rng,8u)):0u;
        cost[i]=0xFFFF;done[i]=0;
    }
    cost[from]=0;back[from]=(uint16_t)from;
    unsigned at;
    for(;;){
        at=SOMG_CELLS;
        for(unsigned i=0;i<SOMG_CELLS;i++)if(!done[i]&&cost[i]!=0xFFFFu&&(at==SOMG_CELLS||cost[i]<cost[at]))at=i;
        if(at==SOMG_CELLS)return 0;
        if(way[at])break;
        done[at]=1;
        for(unsigned d=0;d<4u;d++){
            const unsigned k=(unsigned)((int)at+somg_dx[d]+somg_dy[d]*SOMG_W);
            if(k<SOMG_CELLS&&price[k]&&cost[at]+price[k]<cost[k]){cost[k]=(uint16_t)(cost[at]+price[k]);back[k]=(uint16_t)at;}
        }
    }
    memcpy(w->snap,w->dom,sizeof(SomgSet)*SOMG_CELLS);memset(touched,0,sizeof(touched));
    for(unsigned c=at;;c=back[c]){
        for(unsigned k=0;k<4u;k++){
            const unsigned i=c+(k&1u)+(k>>1)*SOMG_W;
            if(k&&!price[i])continue;
            if(k&&somg_only(&w->dom[i])>=0)continue;
            for(unsigned j=0;j<SOMG_WORDS;j++)w->dom[i].w[j]&=m->walk.w[j];
            touched[i]=1;
        }
        if(c==from)break;
    }
    if(!snt_settle(w,touched))return 0;
    for(unsigned i=0;i<SOMG_CELLS;i++)way[i]|=touched[i];
    return 1;
}
/* Sets landmarks into a place and, outdoors, ties them to the arrival.
 * Returns how many stand. */
static inline unsigned snt_furnish(SomgWfc *w,const SntMark *mark,unsigned nmark,unsigned want,int outdoors){
    uint8_t taken[SOMG_CELLS]={0},way[SOMG_CELLS]={0},used[SNT_MARKS]={0};unsigned n=0;
    if(!nmark)return 0;
    for(unsigned t=0;t<(outdoors?400u:3000u)&&n<want;t++){
        /* the better ones more often, each once while there are others */
        const unsigned a=somg_below(&w->rng,nmark),b=somg_below(&w->rng,nmark),k=a<b?a:b;
        if(used[k]&&t<(outdoors?200u:2000u))continue;
        const unsigned x=1u+somg_below(&w->rng,SOMG_W-1u-mark[k].w),y=1u+somg_below(&w->rng,SOMG_H-1u-mark[k].h);
        if(!snt_put_mark(w,&mark[k],x,y,taken))continue;
        used[k]=1;n++;
    }
    if(!outdoors)return n;
    for(unsigned y=33;y<=37;y++)for(unsigned x=16;x<=24;x++)way[y*SOMG_W+x]=1;
    for(unsigned i=0;i<SOMG_CELLS;i++){             /* one way from each, from the first free tile of it */
        const int t=somg_only(&w->dom[i]);
        if(!taken[i]||t<0||w->m->cls[t]!=SOMG_CLS_WALK)continue;
        if(!way[i])snt_wind(w,way,i);
        uint16_t q[SOMG_CELLS];unsigned head=0,qn=0;q[qn++]=(uint16_t)i;taken[i]=0;      /* this landmark is done */
        while(head<qn){const unsigned c=q[head++];for(unsigned d=0;d<4u;d++){
            const unsigned k=(unsigned)((int)c+somg_dx[d]+somg_dy[d]*SOMG_W);
            if(k<SOMG_CELLS&&taken[k]){taken[k]=0;q[qn++]=(uint16_t)k;}}}
    }
    return n;
}
/* ---- set pieces: indoor places made of the game's own rooms ----
 * A plan of bare boxes gives bare floors. Here each room is a large window of
 * a sample map (an altar, a pool, a throne, a gallery) set down whole; only a
 * room no piece fits is a plain box. Then a way is dug from each to the
 * nearest ground that is already joined, and what is left becomes solid. */
#define SNT_PIECE_SIZES 4u
typedef struct {SntMark mark[SNT_PIECE_SIZES][SNT_MARKS];unsigned n[SNT_PIECE_SIZES];} SntPieces;
static const uint8_t snt_piece_size[SNT_PIECE_SIZES][2]={{16,13},{13,11},{11,9},{8,8}};
static inline void snt_pieces(const SomgModel *m,SntPieces *p){
    for(unsigned k=0;k<SNT_PIECE_SIZES;k++)p->n[k]=snt_marks(m,snt_piece_size[k][0],snt_piece_size[k][1],p->mark[k]);
}
/* The largest ground inside a box: its cells go to `comp`, the one nearest
 * the middle of the box is returned (SOMG_CELLS: less than `least` cells). */
static inline unsigned snt_box_ground(const SomgWfc *w,const int box[4],unsigned least,uint8_t comp[SOMG_CELLS]){
    uint8_t seen[SOMG_CELLS]={0};uint16_t q[SOMG_CELLS],keep[SOMG_CELLS];unsigned nkeep=0;
    for(int y=box[1];y<=box[3];y++)for(int x=box[0];x<=box[2];x++){
        unsigned head=0,n=0;const unsigned s=(unsigned)(y*SOMG_W+x);
#define SNT_GROUND(C) (!seen[C]&&somg_only(&w->dom[C])>=0&&somg_has(&w->m->walk,(unsigned)somg_only(&w->dom[C])))
        if(!SNT_GROUND(s))continue;
        seen[s]=1;q[n++]=(uint16_t)s;
        while(head<n){const unsigned c=q[head++];for(unsigned d=0;d<4u;d++){
            const int nx=(int)(c%SOMG_W)+somg_dx[d],ny=(int)(c/SOMG_W)+somg_dy[d];const unsigned k=(unsigned)(ny*SOMG_W+nx);
            if(nx<box[0]||nx>box[2]||ny<box[1]||ny>box[3]||!SNT_GROUND(k))continue;
            seen[k]=1;q[n++]=(uint16_t)k;}}
#undef SNT_GROUND
        if(n>nkeep){nkeep=n;memcpy(keep,q,n*sizeof(*q));}
    }
    memset(comp,0,SOMG_CELLS);
    if(nkeep<least||!nkeep)return SOMG_CELLS;
    unsigned best=keep[0];int far=1000;
    for(unsigned i=0;i<nkeep;i++){
        const int x=keep[i]%SOMG_W,y=keep[i]/SOMG_W,d=abs(2*x-box[0]-box[2])+abs(2*y-box[1]-box[3]);
        comp[keep[i]]=1;if(d<far){far=d;best=keep[i];}
    }
    return best;
}
static inline unsigned snt_build_rooms(SomgWfc *w,const SntPieces *p,unsigned want,uint8_t mid[SNT_ROOMS_MAX][2],unsigned *pieces){
    const SomgModel *m=w->m;uint8_t taken[SOMG_CELLS]={0},way[SOMG_CELLS]={0},comp[SOMG_CELLS],touched[SOMG_CELLS];
    int box[SNT_ROOMS_MAX+1u][4]={{14,28,26,37}};unsigned n=1;*pieces=0;
    if(want>SNT_ROOMS_MAX)want=SNT_ROOMS_MAX;
    SomgSet *before=malloc(sizeof(SomgSet)*SOMG_CELLS);uint16_t *org=malloc(SOMG_CELLS*sizeof(*org));
    if(!before||!org){free(before);free(org);return 0;}
    for(int y=28;y<=37;y++)for(int x=14;x<=26;x++)way[y*SOMG_W+x]=1;
    uint16_t used[SNT_MARKS];unsigned nused=0;
    for(unsigned t=0;t<400u&&n<=want&&!SOMG_CANCELLED();t++){
        /* large pieces while there is room for them, then smaller, then boxes */
        const unsigned size=t<60u?0u:t<140u?1u:t<220u?2u:t<300u?3u:SNT_PIECE_SIZES;const SntMark *k=NULL;
        int bw=5+(int)somg_below(&w->rng,6),bh=4+(int)somg_below(&w->rng,4);
        if(size<SNT_PIECE_SIZES){
            if(!p->n[size]||(size==0u&&*pieces>=2u))continue;
            const unsigned a=somg_below(&w->rng,p->n[size]),b=somg_below(&w->rng,p->n[size]);
            k=&p->mark[size][a<b?a:b];bw=k->w;bh=k->h;
            int had=0;for(unsigned j=0;j<nused;j++)had|=abs((int)used[j]-(int)k->at)<4;
            if(had)continue;
        }
        const int x0=1+(int)somg_below(&w->rng,(unsigned)(SOMG_W-1-bw)),y0=(k?1:5)+(int)somg_below(&w->rng,(unsigned)(SOMG_H-(k?1:7)-bh));
        const int gap=k?0:3,rise=k?1:5;int clear=1;
        for(unsigned j=0;j<n&&clear;j++)
            clear=x0>box[j][2]+gap||x0+bw-1<box[j][0]-gap||y0>box[j][3]+rise||y0+bh-1<box[j][1]-rise;
        if(!clear)continue;
        memcpy(before,w->dom,sizeof(SomgSet)*SOMG_CELLS);memcpy(org,w->org,SOMG_CELLS*sizeof(*org));
        const int here[4]={x0,y0,x0+bw-1,y0+bh-1};int ok;
        if(k)ok=snt_put_mark(w,k,(unsigned)x0,(unsigned)y0,taken);
        else{
            memcpy(w->snap,w->dom,sizeof(SomgSet)*SOMG_CELLS);memset(touched,0,sizeof(touched));
            for(int y=y0;y<=here[3];y++)for(int x=x0;x<=here[2];x++){
                const int i=y*SOMG_W+x;touched[i]=1;for(unsigned j=0;j<SOMG_WORDS;j++)w->dom[i].w[j]&=m->walk.w[j];}
            ok=snt_settle(w,touched);
        }
        unsigned from=SOMG_CELLS;
        if(ok){
            from=k?snt_box_ground(w,here,12u,comp):(unsigned)((y0+bh/2)*SOMG_W+x0+bw/2);
            ok=from<SOMG_CELLS&&(way[from]||snt_wind(w,way,from));
        }
        if(!ok){
            somg_restore(w,before);memcpy(w->org,org,SOMG_CELLS*sizeof(*org));
            if(k)for(int y=y0;y<=here[3];y++)for(int x=x0;x<=here[2];x++)taken[y*SOMG_W+x]=0;
            continue;
        }
        if(k){
            for(unsigned i=0;i<SOMG_CELLS;i++)way[i]|=comp[i];
            if(nused<SNT_MARKS)used[nused++]=k->at;
            ++*pieces;
        }else for(unsigned i=0;i<SOMG_CELLS;i++)way[i]|=touched[i];
        mid[n-1u][0]=(uint8_t)(from%SOMG_W);mid[n-1u][1]=(uint8_t)(from/SOMG_W);
        memcpy(box[n++],here,sizeof(here));
    }
    /* solid, away from the rooms and ways; where the tiles refuse that they decide */
    for(int far=1;far<=3;far+=2){
        memcpy(w->snap,w->dom,sizeof(SomgSet)*SOMG_CELLS);memset(touched,0,sizeof(touched));
        for(int i=0;i<SOMG_CELLS;i++){
            int near=taken[i];
            for(int oy=-far;oy<=far&&!near;oy++)for(int ox=-far;ox<=far&&!near;ox++){
                const int x=i%SOMG_W+ox,y=i/SOMG_W+oy;near=somg_inside(x,y,0)&&(way[y*SOMG_W+x]||taken[y*SOMG_W+x]);}
            if(near)continue;
            touched[i]=1;for(unsigned j=0;j<SOMG_WORDS;j++)w->dom[i].w[j]&=m->block.w[j];
        }
        if(snt_settle(w,touched))break;
    }
    free(before);free(org);return n-1u;
}
/* One tile all over the place that is a detail in the samples: a sea of
 * flowers where the wood should be. */
static inline int snt_dull(const SomgModel *m,const uint16_t *tok){
    uint16_t n[SOMG_TOKMAX]={0};
    for(unsigned i=0;i<SOMG_CELLS;i++)n[tok[i]]++;
    for(unsigned t=0;t<m->ntok;t++)
        if(n[t]*8u>SOMG_CELLS&&!snt_common(m,t))return 1;
    return 0;
}
/* Why attempts were refused (the census tool and the in-game log). */
typedef struct {
    unsigned attempts,model_failed,wfc_failed,trigger_cells,small_plaza,no_seat,encode_failed,readback_failed;
    unsigned stage;              /* 1 own tiles, 2 + compatible peers, 3 relaxed plaza */
    unsigned rooms;              /* rooms beyond the arrival hall (indoor plans) */
    unsigned marks;              /* landmarks set into it */
    unsigned wrap;               /* 2: no seam at any edge, 1: none at the bottom */
    unsigned dull;               /* refused for one rare tile everywhere */
} SntReport;
/* Keeps the plan for the modes that put things in the rooms: the floor, and
 * the rooms in order of the walk from the arrival, the farthest last. */
static inline void snt_note_rooms(SntTown *t,uint8_t mid[SNT_ROOMS_MAX][2],unsigned rooms,const uint8_t *seen){
    uint16_t far[SOMG_CELLS],q[SOMG_CELLS];unsigned head=0,n=0;
    memset(far,0xFF,sizeof(far));far[37u*SOMG_W+21u]=0;q[n++]=37u*SOMG_W+21u;
    while(head<n){const unsigned c=q[head++];
        for(unsigned d=0;d<4u;d++){const int x=(int)(c%SOMG_W)+somg_dx[d],y=(int)(c/SOMG_W)+somg_dy[d];
            const unsigned k=(unsigned)(y*SOMG_W+x);
            if(somg_inside(x,y,1)&&seen[k]&&far[k]==0xFFFFu){far[k]=(uint16_t)(far[c]+1u);q[n++]=(uint16_t)k;}}}
    for(unsigned i=0;i<SOMG_CELLS;i++)if(seen[i])t->floor[i>>3]|=(uint8_t)(1u<<(i&7u));
    t->rooms=rooms;
    for(unsigned k=0;k<rooms;k++){                 /* insertion by distance */
        unsigned at=k;const unsigned d=far[mid[k][1]*SOMG_W+mid[k][0]];
        while(at>0u&&far[t->mid[at-1u][1]*SOMG_W+t->mid[at-1u][0]]>d){memcpy(t->mid[at],t->mid[at-1u],2u);at--;}
        memcpy(t->mid[at],mid[k],2u);
    }
}
static inline int snt_floor(const SntTown *t,int x,int y){
    if(!somg_inside(x,y,1))return 0;
    const unsigned i=(unsigned)(y*SOMG_W+x);return t->floor[i>>3]>>(i&7u)&1u;
}
/* relaxed 1: only the arrival walk-in is forced open (not the whole meeting
 * square); 2: any walkable tile will do there, even under a tree; 3: the
 * whole square, of any walkable tile, and people stand in the open where they
 * can. The residents always stand in the NPC loader's spawn window. */
static inline int snt_solve_plan(const SomgModel *m,const SntResident *res,unsigned count,uint32_t seed,SntTown *out,
                                 SntReport *rep,int relaxed,unsigned rooms,int tight){
    SntReport ignore;if(!rep)rep=&ignore;
    if(!m||!count||count>SNT_MAX)return 0;
    memset(out,0,sizeof(*out));memcpy(out->hdr,m->hdr,8);out->hdr[3]&=(uint8_t)~4u;
    SomgSet *dom=malloc(4u*sizeof(SomgSet)*SOMG_CELLS);
    uint16_t *queue=malloc(SOMG_CELLS*4u*sizeof(uint16_t)+2u);
    uint8_t *queued=malloc(SOMG_CELLS),*mem=malloc(0x10000);
    uint16_t *org=calloc(SOMG_CELLS,sizeof(*org));SntMark mark[SNT_MARKS];const unsigned nmark=m->nsrc?snt_marks(m,rooms?7u:9u,rooms?7u:9u,mark):0u;
    SntPieces *big=rooms&&tight&&m->nsrc?malloc(sizeof(*big)):NULL;if(big)snt_pieces(m,big);
    int ok=0;SomgStats st={0};SomgPlan plan={0};
    if(!dom||!queue||!queued||!mem||!org)goto done;
    SomgWfc w={m,dom,dom+SOMG_CELLS,dom+2u*SOMG_CELLS,dom+3u*SOMG_CELLS,queue,queued,0,&st,m->nsrc?org:NULL,0,0};
    for(unsigned a=0;a<SNT_TRIES&&!ok&&!SOMG_CANCELLED();a++){
        rep->attempts++;
        uint64_t rng=((uint64_t)seed<<20)^((uint64_t)a<<8)^0x534841444f57ull;
        memset(&plan,0,sizeof(plan));
        for(unsigned y=0;y<SOMG_H;y++)for(unsigned x=0;x<SOMG_W;x++)
            if(!x||!y||x==SOMG_W-1u||y==SOMG_H-1u)plan.mask[y*SOMG_W+x]=SOMG_MASK_BLOCK;
        const uint8_t ground=relaxed<2?SOMG_MASK_OPEN:SOMG_MASK_WALK;
        /* Arrival 71 is (21,37) and walks LEFT by 56 px in the native
         * engine. Preserve that walk-in and the NPC loader's spawn window.
         * Leave the rest of the native town to the sample-trained WFC. */
        for(unsigned y=33;y<=37;y++)for(unsigned x=16;x<=24;x++)plan.mask[y*SOMG_W+x]=ground;
        if(!relaxed||relaxed==3)for(unsigned y=28;y<=34;y++)for(unsigned x=14;x<=26;x++)plan.mask[y*SOMG_W+x]=ground;
        /* The party ends its walk-in at (18,37): that spot is in plain sight, not
         * under a tree, also where any walkable tile does; the last tries drop it. */
        if(a+2u<SNT_TRIES)for(unsigned y=36;y<=37;y++)plan.mask[y*SOMG_W+18u]=SOMG_MASK_OPEN;
        uint8_t mid[SNT_ROOMS_MAX][2];
        const int built=big&&a<SNT_TRIES-3u;           /* of set pieces; the last tries plan bare boxes */
        unsigned placed=rooms&&!built?snt_plan_rooms(&plan,&rng,rooms,tight,mid):0u;
        w.rng=somg_rand(&rng);
        memset(org,0,SOMG_CELLS*sizeof(*org));
        w.wrap=!m->nsrc?0:a<1u?2:a<2u?1:0;    /* no seam at the edges, as long as the tiles allow it */
        if(!somg_init_domains(&w,&plan)){rep->wfc_failed++;continue;}
        /* fewer landmarks with every failed try, none in the last ones */
        unsigned marks=0;
        if(built){placed=snt_build_rooms(&w,big,rooms,mid,&marks);if(placed+a<rooms||placed<2u){rep->wfc_failed++;continue;}}
        else marks=snt_furnish(&w,mark,nmark,a<3u?5u:a<6u?6u-a:0u,!rooms);
        if(!somg_wfc(&w)){rep->wfc_failed++;continue;}
        uint16_t tok[SOMG_CELLS];uint8_t seen[SOMG_CELLS];int valid=1;unsigned doors=0;
        for(unsigned i=0;i<SOMG_CELLS;i++){
            unsigned t=0;while(t<m->ntok&&!somg_has(&dom[i],t))t++;
            if(t==m->ntok||(m->cls[t]==SOMG_CLS_TRIGGER&&(!m->venue||++doors>SNT_EVENT_LEN/2u))){valid=0;break;}   /* one silent event per door */
            tok[i]=(uint16_t)t;out->layer[0][i]=m->l1[t];out->layer[1][i]=m->l2[t];
        }
        if(!valid){rep->trigger_cells++;continue;}
        if(rooms&&a<3u&&m->nsrc&&snt_dull(m,tok)){rep->dull++;continue;}
        if(snt_component(m,tok,37u*SOMG_W+21u,seen)<(rooms||a+2u>=SNT_TRIES?60u:140u)){rep->small_plaza++;continue;}
        for(unsigned k=0;k<placed;k++)valid=valid&&seen[mid[k][1]*SOMG_W+mid[k][0]];
        if(!valid){rep->small_plaza++;continue;}
        /* Real residents distributed throughout the reachable streets.
         * Keep the approach clear and leave two tiles between actors. */
        for(unsigned j=0;j<count;j++){
            unsigned best=SOMG_CELLS,choices=0;
            for(int hidden=0;hidden<=(relaxed>=2)&&best==SOMG_CELLS;hidden++)for(unsigned i=0;i<SOMG_CELLS;i++){
                unsigned x=i%SOMG_W,y=i/SOMG_W;
                if(!seen[i]||y<28u||y>=35u||x<12u||x>27u)continue;
                if(!hidden&&(!somg_has(&m->open,tok[i])||!somg_has(&m->open,tok[i-SOMG_W])))continue;   /* in plain sight */
                if(!seen[i-1]||!seen[i+1]||!seen[i-SOMG_W]||!seen[i+SOMG_W])continue;
                int clear=1;
                for(unsigned k=0;k<j;k++){
                    unsigned dist=(unsigned)(abs((int)x-out->records[k][2])+abs((int)y-out->records[k][3]));
                    if(dist<3u){clear=0;break;}
                }
                if(clear&&somg_below(&rng,++choices)==0u)best=i;
            }
            if(best==SOMG_CELLS){valid=0;break;}
            uint8_t *r=out->records[j];r[0]=0;r[1]=0x0f;r[2]=(uint8_t)(best%SOMG_W);r[3]=(uint8_t)(best/SOMG_W);
            r[4]=0;r[5]=res[j].kind;r[6]=(uint8_t)SOM_CLONE_NOOP;r[7]=(uint8_t)(SOM_CLONE_NOOP>>8);
        }
        if(!valid){rep->no_seat++;continue;}
        out->len1=somg_encode(out->layer[0],SOMG_W,SOMG_H,out->body,sizeof(out->body));
        out->len2=out->len1?somg_encode(out->layer[1],SOMG_W,SOMG_H,out->body+out->len1,sizeof(out->body)-out->len1):0;
        if(!out->len1||!out->len2){rep->encode_failed++;continue;}
        memset(mem,0,0x10000);unsigned pw,ph;
        if(!somg_draw(out->body,out->len1,mem,0,&pw,&ph)||pw!=SOMG_W||ph!=SOMG_H||
           !somg_draw(out->body+out->len1,out->len2,mem,0x4000u,&pw,&ph)||pw!=SOMG_W||ph!=SOMG_H)continue;
        for(unsigned i=0;i<SOMG_CELLS&&valid;i++)
            valid=mem[(i/SOMG_W)*128u+i%SOMG_W]==out->layer[0][i]&&mem[0x4000u+(i/SOMG_W)*128u+i%SOMG_W]==out->layer[1][i];
        if(valid){
            out->count=count;rep->rooms=placed;rep->marks=marks;rep->wrap=(unsigned)w.wrap;ok=1;
            snt_note_rooms(out,mid,placed,seen);
            memset(out->plain,0,sizeof(out->plain));
            for(unsigned i=SOMG_W;i<SOMG_CELLS;i++)if(seen[i]&&somg_has(&m->open,tok[i])&&somg_has(&m->open,tok[i-SOMG_W]))out->plain[i>>3]|=(uint8_t)(1u<<(i&7u));
        }else rep->readback_failed++;
    }
done:
    free(dom);free(queue);free(queued);free(mem);free(org);free(big);return ok;
}
static inline int snt_solve_mode(const SomgModel *m,const SntResident *res,unsigned count,uint32_t seed,SntTown *out,
                                 SntReport *rep,int relaxed){return snt_solve_plan(m,res,count,seed,out,rep,relaxed,0,0);}
static inline int snt_solve_report(const SomgModel *m,const SntResident *res,unsigned count,uint32_t seed,SntTown *out,SntReport *rep){
    return snt_solve_mode(m,res,count,seed,out,rep,0);
}
static inline int snt_solve(const SomgModel *m,const SntResident *res,unsigned count,uint32_t seed,SntTown *out){
    return snt_solve_report(m,res,count,seed,out,NULL);
}
/* A usable WFC sample: both layers decoded at the same size, at least
 * 24x24, and the same tile set and graphics as the source town. */
static inline int snt_sample_ok(const uint8_t *rom,size_t size,unsigned map,unsigned hdr2,uint8_t *mem){
    const uint8_t *h=map<SOMG_MAP?somg_header(rom,map):NULL;
    unsigned w1,h1,w2,h2;
    return h&&h[2]==hdr2&&somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2)&&
           w1>=24u&&h1>=24u&&w1==w2&&h1==h2&&w1<=128u&&h1<=128u;
}
/* Compatible peers of `source` (same tile set), largest first, that build
 * a model on their own: alternative vocabulary when the town alone fails. */
static inline unsigned snt_peers(const uint8_t *rom,size_t size,unsigned source,uint16_t *out,unsigned cap,
                                 SomgModel *scratch,uint8_t *mem){
    const uint8_t *h=somg_header(rom,source);
    if(!h)return 0;
    const unsigned hdr2=h[2];
    unsigned n=0,area[8]={0};
    for(unsigned map=0;map<SOMG_MAP&&!SOMG_CANCELLED();map++){
        if(map==source||!snt_sample_ok(rom,size,map,hdr2,mem))continue;
        unsigned w1,h1,w2,h2;somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2);
        const uint16_t one=(uint16_t)map;
        if(!somg_model_build_venue(scratch,rom,size,mem,map,&one,1))continue;
        const unsigned a=w1*h1;unsigned at=n<cap?n++:cap;
        if(at==cap){if(a<=area[cap-1u])continue;at=cap-1u;}
        while(at>0u&&area[at-1u]<a){out[at]=out[at-1u];area[at]=area[at-1u];at--;}
        out[at]=(uint16_t)map;area[at]=a;
    }
    return n;
}
/* The town from its own tiles; else from its tiles plus compatible peers;
 * else with only the arrival walk-in forced open. Deterministic for a seed.
 * rep->stage tells which step succeeded (1..3). */
static inline int snt_generate_report(const uint8_t *rom,size_t size,unsigned source,const SntResident *res,unsigned count,
                                      uint32_t seed,SntTown *out,SntReport *rep){
    SntReport ignore;if(!rep)rep=&ignore;
    if(size<0x400000u||source>=SOMG_MAP)return 0;
    SomgModel *m=malloc(sizeof(*m)),*scratch=malloc(sizeof(*scratch));uint8_t *mem=malloc(0x10000);
    const uint8_t *h=somg_header(rom,source);
    int ok=0;
    if(m&&scratch&&mem&&h){
        uint16_t samples[5]={(uint16_t)source};unsigned n=1;
        const int own=snt_sample_ok(rom,size,source,h[2],mem)&&
                      somg_model_build_venue(m,rom,size,mem,source,samples,1);
        /* other dice on its own tiles first: learning from its peers as well
         * takes many times as long (a minute and more on the Steam Link) */
        if(own){
            ok=snt_solve_mode(m,res,count,seed,out,rep,0);
            for(uint32_t k=1;k<=SNT_OWN_AGAIN&&!ok&&!SOMG_CANCELLED();k++)ok=snt_solve_mode(m,res,count,seed^k*0x51ED270Bu,out,rep,0);
            if(ok)rep->stage=1;
        }
        else rep->model_failed++;
        if(!ok&&!SOMG_CANCELLED()){
            const unsigned peers=snt_peers(rom,size,source,samples+1,4u,scratch,mem);
            const unsigned first=own?0u:1u;          /* an unusable town is not a sample */
            int built=0;
            for(n=1u+peers;!ok&&n>first+1u;n--){
                if(somg_model_build_venue(m,rom,size,mem,samples[first],samples+first,n-first)){
                    built=1;
                    ok=snt_solve_mode(m,res,count,seed^0x9E3779B9u,out,rep,0);if(ok)rep->stage=2;
                    if(!ok&&!SOMG_CANCELLED()){ok=snt_solve_mode(m,res,count,seed^0x7F4A7C15u,out,rep,1)||
                       snt_solve_mode(m,res,count,seed^0x3C6EF372u,out,rep,3)||
                       snt_solve_mode(m,res,count,seed^0xDAA66D2Bu,out,rep,2);if(ok)rep->stage=3;}
                    break;
                }
                rep->model_failed++;                 /* too many tiles together: drop the smallest peer */
            }
            if(!ok&&!built&&own&&!SOMG_CANCELLED()&&somg_model_build_venue(m,rom,size,mem,source,samples,1)){
                ok=snt_solve_mode(m,res,count,seed^0x7F4A7C15u,out,rep,1)||
                   snt_solve_mode(m,res,count,seed^0x3C6EF372u,out,rep,3)||
                       snt_solve_mode(m,res,count,seed^0xDAA66D2Bu,out,rep,2);if(ok)rep->stage=3;
            }
        }
    }
    free(m);free(scratch);free(mem);return ok;
}
/* How much of a place's floor keeps a walker in plain sight, in percent. */
static inline unsigned snt_in_sight(const SomgModel *m,const SntTown *t){
    unsigned floor=0,open=0;
    for(unsigned i=0;i<SOMG_CELLS;i++)if(t->floor[i>>3]>>(i&7u)&1u){
        for(unsigned k=0;k<m->ntok;k++)if(m->l1[k]==t->layer[0][i]&&m->l2[k]==t->layer[1][i]){
            floor++;open+=(unsigned)somg_has(&m->open,k);break;
        }
    }
    return floor?100u*open/floor:100u;
}
#define SNT_IN_SIGHT 60u          /* percent: less, and the place is made again */
/* An indoor place: hall, rooms and corridors in the tiles of the sample maps
 * (one tile set; the first gives graphics and palette), with as many of the
 * wanted rooms as those tiles can hold. Outdoors the clearings always keep
 * room for whole trees round them; tight ones only fit beds of flowers. */
static inline int snt_generate_rooms(const uint8_t *rom,size_t size,const uint16_t *sample,unsigned nsample,const SntResident *res,unsigned count,
                                     uint32_t seed,unsigned rooms,int indoors,SntTown *out,SntReport *rep){
    SntReport ignore;if(!rep)rep=&ignore;
    if(size<0x400000u||!nsample||sample[0]>=SOMG_MAP)return 0;
    SomgModel *m=malloc(sizeof(*m));uint8_t *mem=malloc(0x10000);const uint8_t *h=somg_header(rom,sample[0]);
    int ok=0,built=0;
    for(;m&&mem&&h&&nsample&&!built;nsample--)     /* too many tiles together: drop the last map */
        built=somg_model_build_venue(m,rom,size,mem,sample[0],sample,nsample);
    if(built){
        for(int tight=indoors;tight>=0&&!ok;tight--)for(unsigned r=rooms;r>(tight?1u:0u)&&!ok&&!SOMG_CANCELLED();r--)
            ok=(snt_solve_plan(m,res,count,seed^r*0x9E3779B9u,out,rep,0,r,tight)&&snt_in_sight(m,out)>=SNT_IN_SIGHT)||
               (snt_solve_plan(m,res,count,seed^r*0x7F4A7C15u,out,rep,3,r,tight)&&snt_in_sight(m,out)>=SNT_IN_SIGHT);
    }else rep->model_failed++;
    if(ok)rep->stage=1;
    free(m);free(mem);return ok;
}
/* One round of tries on the map's own tiles, no peers and no fallbacks: for a
 * place nobody has proven, where a known village is the better second try. */
static inline int snt_generate_quick(const uint8_t *rom,size_t size,unsigned source,const SntResident *res,unsigned count,
                                     uint32_t seed,SntTown *out,SntReport *rep){
    const uint16_t one=(uint16_t)source;
    if(size<0x400000u||source>=SOMG_MAP)return 0;
    SomgModel *m=malloc(sizeof(*m));uint8_t *mem=malloc(0x10000);const uint8_t *h=somg_header(rom,source);
    int ok=0;
    if(m&&mem&&h&&snt_sample_ok(rom,size,source,h[2],mem)&&somg_model_build_venue(m,rom,size,mem,source,&one,1))
        ok=snt_solve_mode(m,res,count,seed,out,rep,0);
    else rep->model_failed++;
    if(ok)rep->stage=1;
    free(m);free(mem);return ok;
}
static inline int snt_generate(const uint8_t *rom,size_t size,unsigned source,const SntResident *res,unsigned count,uint32_t seed,SntTown *out){
    return snt_generate_report(rom,size,source,res,count,seed,out,NULL);
}
/* Header byte 7 is the set of character palettes, FF on fighting maps: with FF
 * the engine loads only three actors and the villagers' colours are missing.
 * The venue takes the byte of the town its people come from. */
#define SNT_PEOPLE_POTOS 0x10u
static inline void snt_people(SntTown *t,const uint8_t *rom,unsigned town,unsigned origin){
    const uint8_t *a=somg_header(rom,town),*b=somg_header(rom,origin);
    t->hdr[7]=a&&a[7]!=0xFFu?a[7]:b&&b[7]!=0xFFu?b[7]:SNT_PEOPLE_POTOS;
}
/* The caller validates both ROM images first. No campaign records modified. */
static inline void snt_install(uint8_t *rom,const SntTown *r){
    const size_t at=somg_slot_pieces(SNT_SLOT);
    memset(rom+at,0,SOMG_PIECES_LEN);memcpy(rom+at,r->body,r->len1+r->len2);
    somg_put(rom,0x0D0004u+2u*somg_slot_pid(SNT_SLOT,0),at&0xffffu);
    somg_put(rom,0x0D0004u+2u*somg_slot_pid(SNT_SLOT,1),(at+r->len1)&0xffffu);
    uint8_t *pl=rom+somg_at(0xC8,SNT_PLIST);
    for(unsigned l=0;l<2u;l++){
        unsigned pid=somg_slot_pid(SNT_SLOT,l);uint8_t *e=pl+6u*l;
        e[0]=l?0xffu:0xfeu;e[1]=0;e[2]=0x0f;e[3]=(uint8_t)pid;e[4]=(uint8_t)((pid>>8)&1u);e[5]=(uint8_t)((pid>>9)&1u);
    }
    uint8_t *h=rom+somg_at(0xC8,SNT_HEADER);
    memset(h,0xff,SOMG_HEADER_LEN-SOMG_HEADER_SLOT*SNT_SLOT);
    memcpy(h,r->hdr,8);memcpy(h+8,r->records,r->count*8u);
    for(unsigned j=0;j<SNT_EVENT_LEN/2u;j++)somg_put(rom,somg_at(0xC8,SNT_EVENTS+2u*j),SOM_CLONE_NOOP);
    const unsigned tab[3]={0x7000u,0x5000u,0x4000u};
    const unsigned start[3]={SNT_HEADER,SNT_PLIST,SNT_EVENTS};
    const unsigned end[3]={SNT_HEADER+8u+8u*r->count,SNT_PLIST+12u,SNT_EVENTS+SNT_EVENT_LEN};
    for(unsigned j=0;j<3u;j++){
        somg_put(rom,somg_at(0xC8,tab[j]+2u*SNT_MAP),start[j]);
        somg_put(rom,somg_at(0xC8,tab[j]+2u*(SNT_MAP+1u)),end[j]);
    }
}
#endif
