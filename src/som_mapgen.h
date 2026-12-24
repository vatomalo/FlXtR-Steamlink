#ifndef FLXTR_SOM_MAPGEN_H
#define FLXTR_SOM_MAPGEN_H
/* Seeded room generation on the game's own room engine (docs/SOM-MAPGEN.md).
 *
 * One generated field room, native map MAPGEN_MAP, is written into the ROM
 * image at load, like the ecology compiler: the same ROM and the same seed
 * always give the same bytes. Nothing here runs on the SNES CPU; the game
 * loads the room with its own loader, piece decoder, collision, monster
 * spawner and exit triggers.
 *
 *   model    the (layer 1, layer 2) tile pairs of the native sample maps of
 *            one tile set, with every horizontal and vertical neighbour pair
 *            seen there (som-decomp docs/maps.md, section 3 for the pieces);
 *   plan     entrance (a real arrival transition), exit (the template's own
 *            exit marker tiles), a seeded two-tile route between them, a camp
 *            clearing, an item pocket and wildlife spots: reserved cells may
 *            only hold walkable pairs, the border only blocking ones;
 *   WFC      simple tiled model over those pairs, solved in 8x8 regions
 *            with full propagation; a failed region retries with a new
 *            stream, then re-opens its previous region with it, then the
 *            whole room restarts on the next sub-seed; all bounded. When
 *            every attempt fails no room is installed (never random tiles);
 *   validate breadth-first walk with the native collision rules (docs/maps.md
 *            section 7) from the entrance to the exit, camp and item;
 *   encode   native piece opcodes (literal, run, row copy, LZ), checked by
 *            decoding with the same decoder that reads the samples;
 *   install  pieces, piece list, header, object records and event list into
 *            space verified blank; the map tables only for ids verified free.
 *
 * Offsets are unheadered file offsets of the 4 MB Turbo ROM (HiROM: bank
 * $Cx is file 0x0x0000). */
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    SOMG_W=32,SOMG_H=40,SOMG_CELLS=SOMG_W*SOMG_H,
    SOMG_TOKMAX=512,SOMG_WORDS=SOMG_TOKMAX/64,SOMG_ADJMAX=16384,
    SOMG_REGION=8,
    SOMG_ROOM_TRIES=6,SOMG_REGION_TRIES=6,SOMG_WIDEN_TRIES=4,
    SOMG_MAP=500,SOMG_TEMPLATE=129,
    SOMG_SLOTS=3,                       /* a region: maps SOMG_MAP .. SOMG_MAP+2 */
    SOMG_ARRIVAL=71,            /* 128 -> 129 tile (21,37), walks right */
    SOMG_EXIT_TRANSITION=70,    /* 129 -> 128 tile (41,51): map 129's own exit */
    SOMG_PID_L1=1020,SOMG_PID_L2=1021,  /* slot 0; slot k uses 1020-2k, 1021-2k */
    SOMG_PIECES_AT=0x2DF000,SOMG_PIECES_LEN=4096,   /* ED:F000-FFFF for slot 0, ED:E000 slot 1, ED:D000 slot 2:
                                                       the 0x00 tail of Turbo's own piece bank (pieces end near ED:3000) */
    SOMG_HEADER_AT=0x8903,SOMG_HEADER_LEN=253,      /* bank C8, slot k at +56k (header + 6 records) */
    SOMG_EVENTS_AT=0x8FA8,SOMG_EVENTS_LEN=88,       /* slot k at +16k */
    SOMG_PLIST_AT=0x4F82,SOMG_PLIST_LEN=126,        /* slot k at +12k */
    SOMG_EVENTS=8,
    SOMG_HEADER_SLOT=8+8*6,SOMG_EVENTS_SLOT=2*8,SOMG_PLIST_SLOT=12,
    SOMG_COPY_BIAS=16,                 /* weight x16 for the pair two back, x8 one back */
    SOMG_RECORDS=6,                    /* 4 camp + 2 wildlife: fixed, so the slots pack */
    SOMG_ROUTE_MAX=SOMG_CELLS
};
enum {SOMG_CLS_BLOCK,SOMG_CLS_WALK,SOMG_CLS_TRIGGER};
enum {SOMG_ANY,SOMG_MASK_WALK,SOMG_MASK_BLOCK,SOMG_MASK_FIXED,SOMG_MASK_OPEN};
static const uint16_t somg_samples[]={128,129,130};
#define SOMG_SAMPLES (sizeof(somg_samples)/sizeof(somg_samples[0]))

static inline size_t somg_at(unsigned bank,unsigned off){return ((size_t)(bank&0x3Fu)<<16)+off;}
static inline unsigned somg_w(const uint8_t *rom,size_t at){return (unsigned)(rom[at]|rom[at+1]<<8);}
static inline void somg_put(uint8_t *rom,size_t at,unsigned v){rom[at]=(uint8_t)v;rom[at+1]=(uint8_t)(v>>8);}

/* ---- the native piece decoder ($C0:CD93; som-decomp tools/map_native.py) */
typedef struct {const uint8_t *src;size_t len,pos;int bad;} SomgStream;
static inline unsigned somg_next(SomgStream *s){if(s->pos>=s->len){s->bad=1;return 0;}return s->src[s->pos++];}
/* Decodes one piece body into `mem` (128 cells per row, 0x10000 bytes) at
 * `dest`. Returns 0 on a malformed body. Bodies with sub-patterns (d0 or d1
 * odd) are supported: the generator never writes them, the samples have them. */
static int somg_run_body(SomgStream *s,uint8_t *mem,unsigned base,unsigned w,unsigned h,
                         const size_t *subs,const uint8_t *dims,unsigned nsub,unsigned *pend,unsigned *pend_at,unsigned *npend){
    unsigned row=0,col=0;
#define SOMG_CELL(r,c) ((base+(unsigned)(r)*128u+(unsigned)(c))&0xFFFFu)
#define SOMG_ADV() do{col++;while(col>=w){col-=w;row++;}}while(0)
#define SOMG_PUT(v) do{mem[SOMG_CELL(row,col)]=(uint8_t)(v);SOMG_ADV();}while(0)
    while(row<h){
        const unsigned a=somg_next(s);
        if(s->bad)return 0;
        if(a<0xC0u){SOMG_PUT(a);continue;}
        if(a<0xE0u){
            const unsigned n=((a>>3)&3u)+1u;int r=(int)row,c=(int)col-(int)n;
            while(c<0){c+=(int)w;r--;}
            const uint8_t v=mem[SOMG_CELL(r,c)];
            for(unsigned k=0;k<(a&7u)+1u&&row<h;k++)SOMG_PUT(v);
            continue;
        }
        if(a>=0xE8u&&a<0xF0u){
            const unsigned b=somg_next(s),kk=((a&7u)*2u+(b>>7))+1u,cnt=(b&0x7Fu)+1u;
            for(unsigned k=0;k<cnt&&row<h;k++){
                int r=(int)row,c=(int)col-(int)kk;while(c<0){c+=(int)w;r--;}
                SOMG_PUT(mem[SOMG_CELL(r,c)]);
            }
            continue;
        }
        if(a<0xF0u){
            unsigned up=1,cnt;
            if(a==0xE0u){const unsigned b=somg_next(s);up=b&0x80u?2u:1u;cnt=(b&0x7Fu)+1u;}
            else cnt=(a&7u)+1u;
            for(unsigned k=0;k<cnt&&row<h;k++)SOMG_PUT(mem[SOMG_CELL(row-up,col)]);
            continue;
        }
        if(a<0xF8u){
            unsigned cnt;int step=1;
            if(a==0xF0u){const unsigned b=somg_next(s);cnt=(b&0x7Fu)+1u;step=b&0x80u?-1:1;}
            else cnt=(a&7u)+1u;
            int r=(int)row,c=(int)col-1;while(c<0){c+=(int)w;r--;}
            uint8_t v=mem[SOMG_CELL(r,c)];
            for(unsigned k=0;k<cnt&&row<h;k++){v=(uint8_t)(v+step);SOMG_PUT(v);}
            continue;
        }
        if(!pend||(a&7u)>=nsub||*npend>=64u)return 0;
        pend[*npend]=a&7u;pend_at[*npend]=SOMG_CELL(row,col);(*npend)++;
        SOMG_ADV();
    }
    (void)subs;(void)dims;
#undef SOMG_PUT
#undef SOMG_ADV
#undef SOMG_CELL
    return !s->bad;
}
static int somg_draw(const uint8_t *body,size_t len,uint8_t *mem,unsigned dest,unsigned *w_out,unsigned *h_out){
    SomgStream s={body,len,2,0};
    if(len<2)return 0;
    const unsigned d0=body[0],d1=body[1],w=(d0>>1)+1u,h=(d1>>1)+1u;
    size_t subs[8];uint8_t dims[8];unsigned nsub=0;
    if((d0&1u)||(d1&1u)){
        for(;;){
            const unsigned dm=somg_next(&s);if(s.bad||nsub>=8u)return 0;
            dims[nsub]=(uint8_t)dm;subs[nsub++]=s.pos;
            unsigned v;do v=somg_next(&s);while(!s.bad&&v<0xF8u);
            if(s.bad)return 0;
            if(v==0xFFu)break;
        }
    }
    unsigned pend[64],pend_at[64],np=0;
    if(!somg_run_body(&s,mem,dest,w,h,subs,dims,nsub,pend,pend_at,&np))return 0;
    for(unsigned i=0;i<np;i++){
        SomgStream t={body,len,subs[pend[i]],0};
        if(!somg_run_body(&t,mem,pend_at[i],(dims[pend[i]]&15u)+1u,(dims[pend[i]]>>4)+1u,NULL,NULL,0,NULL,NULL,NULL))return 0;
    }
    if(w_out)*w_out=w;
    if(h_out)*h_out=h;
    return 1;
}
/* Turbo's piece bank rule ($C0:CC75, compared with the original
 * 2026-12-14): ids >= 0x388 are read from bank $ED (its upper 2 MB), 0x300-
 * 0x387 from $CC, the rest as in the original. The original reads its three
 * thresholds from $CD:0000/0002/0004 and has no $ED. The piece position
 * ($13:$12 = (p4 >> 1) * 128 + (p3 >> 1)) is the same in both. */
static const uint8_t somg_turbo_bank_code[]={0xA2,0xED,0xC9,0x88,0x03,0xB0,0x15,0xA2,0xCC,0xC9,0x00,0x03,
                                             0xB0,0x0E,0xE8,0xC9,0xA3,0x00,0x90,0x08,0xE8,0xC9,0x06,0x02};
static inline int somg_turbo_banks(const uint8_t *rom,size_t size){
    return size>=0x400000u&&!memcmp(rom+0x00CC75u,somg_turbo_bank_code,sizeof(somg_turbo_bank_code));
}
/* File offset of piece `pid` (pointer table $CD:0004), 0 when it has none. */
static inline size_t somg_piece(const uint8_t *rom,size_t size,unsigned pid){
    if(size<0x100000u||pid>=1024u)return 0;
    unsigned bank;
    if(somg_turbo_banks(rom,size))bank=pid>=0x388u?0xEDu:pid>=0x300u?0xCCu:pid<0xA3u?0xCDu:pid<0x206u?0xCEu:0xCFu;
    else{
        const unsigned t0=somg_w(rom,0x0D0000),t1=somg_w(rom,0x0D0002),t2=somg_w(rom,0x0D0004);
        bank=pid<t0?0xCDu:pid<t1?0xCEu:pid<t2?0xCFu:0xCCu;
    }
    const unsigned ptr=somg_w(rom,0x0D0004u+2u*pid);
    return ptr==0xFFFFu?0:somg_at(bank,ptr);
}
/* Native layers of `map` (all event flags 0): mem 0x10000 (layer 2 at
 * 0x4000), sizes from the first piece of each layer. 0 on failure. */
static int somg_decode_map(const uint8_t *rom,size_t size,unsigned map,uint8_t *mem,
                           unsigned *w1,unsigned *h1,unsigned *w2,unsigned *h2){
    if(size<0x100000u||map>=511u)return 0;
    unsigned p=somg_w(rom,somg_at(0xC8,0x5000u+2u*map));
    const unsigned end=somg_w(rom,somg_at(0xC8,0x5000u+2u*map+2u));
    int layer2=0;unsigned origin[2]={0,0x4000u};
    *w1=*h1=*w2=*h2=0;
    memset(mem,0,0x10000);
    while(p+5u<=end){
        const unsigned b=rom[somg_at(0xC8,p)];
        if(b>=0xFEu){
            p++;layer2=b==0xFFu;
            origin[layer2]=(layer2?0x4000u:0u)+((unsigned)(rom[somg_at(0xC8,p+4)]>>1)<<7)+(rom[somg_at(0xC8,p+3)]>>1);
        }
        const uint8_t *r=rom+somg_at(0xC8,p);
        if((r[1]>>4)==0){                       /* flag value 0 within min..max */
            const unsigned pid=r[2]|(r[3]&1u)<<8|(r[4]&1u)<<9;
            const unsigned dest=((unsigned)(r[4]>>1)<<7)+(r[3]>>1)+(layer2?0x4000u:0u);
            const size_t at=somg_piece(rom,size,pid);
            unsigned w,h;
            if(!at||!somg_draw(rom+at,size-at,mem,dest,&w,&h))return 0;
            if(layer2){if(!*w2){*w2=w;*h2=h;}}else if(!*w1){*w1=w;*h1=h;}
        }
        p+=5;
    }
    (void)origin;
    return *w1&&*h1;
}
/* Tile attribute entries of the two layers (docs/maps.md section 4). */
static inline void somg_attributes(const uint8_t *rom,const uint8_t *hdr,uint8_t *a1,uint8_t *a2){
    const size_t base=somg_at(0xCB,0x0400)+0x180u*(hdr[2]&0x3Fu);
    for(unsigned k=0;k<192u;k++){
        memcpy(a1+4u*k,rom+somg_at(0xCB,0)+4u*rom[base+(hdr[2]&0x40u?0xC0u:0u)+k],4);
        memcpy(a2+4u*k,rom+somg_at(0xCB,0)+4u*rom[base+(hdr[2]&0x80u?0xC0u:0u)+k],4);
    }
}
static inline const uint8_t *somg_header(const uint8_t *rom,unsigned map){
    const unsigned p=somg_w(rom,somg_at(0xC8,0x7000u+2u*map)),q=somg_w(rom,somg_at(0xC8,0x7000u+2u*map+2u));
    return q<p+8u?NULL:rom+somg_at(0xC8,p);
}
/* The four SNES tilemap words of each 16x16 tile of both layers, from the
 * packed stream of the tile set ($CB:4000, decoder $C2:A069; som-decomp
 * docs/maps.md 4, tools/map_tile_words.py). Checked against the running game
 * on two maps, 768 of 768 words per layer (2026-12-22). 0: malformed. */
static inline int somg_tile_words(const uint8_t *rom,size_t size,unsigned hdr2,uint16_t l1[768],uint16_t l2[768]){
    const size_t table=0xB4000u+3u*(hdr2&0x3Fu);
    if(size<table+3u)return 0;
    size_t bit=8u*((size_t)(rom[table]|rom[table+1]<<8|(rom[table+2]&0x3F)<<16));
    const unsigned both=(hdr2&0xC0u)!=0;
    unsigned v=0;
#define SOMG_BITS(n) ({unsigned r_=0;for(unsigned b_=0;b_<(n);b_++,bit++){if((bit>>3)>=size)return 0;r_=r_<<1|(rom[bit>>3]>>(7u-(bit&7u))&1u);}r_;})
    for(unsigned i=0;i<768u<<both;i++){
        const unsigned op=SOMG_BITS(2u);
        if(op==1u)v=(v&0xFF00u)|((v+1u)&0xFFu);
        else if(op==2u)v=(v&0xFF00u)|((v-1u)&0xFFu);
        else if(op==3u){
            const unsigned kind=SOMG_BITS(2u);
            if(kind==0u)v+=SOMG_BITS(6u);
            else if(kind==1u)v-=64u-SOMG_BITS(6u);
            else if(kind==2u){
                const unsigned f=SOMG_BITS(4u);unsigned hi=v>>8&0xFFu;
                hi=f<8u?(hi&0xE3u)|f<<2:(hi&31u)|(f*32u&0xFFu);
                v=(v&0xFFu)|hi<<8;
                const unsigned step=SOMG_BITS(6u);
                v=step>=32u?v-(64u-step):v+step;
            }else v=SOMG_BITS(16u);
        }
        v&=0xFFFFu;
        const unsigned alt=i>=768u,k=i%768u;          /* the second half is the alternative set */
        if(!both||((hdr2&0x40u)!=0)==alt)l1[k]=(uint16_t)v;
        if(!both||((hdr2&0x80u)!=0)==alt)l2[k]=(uint16_t)v;
    }
#undef SOMG_BITS
    return 1;
}
/* Opaque pixels (0..64) of each background character of a graphics set, from
 * its record list ($CC:E27E, loader $C1:F413; docs/maps.md 4). Many priority
 * tiles are blank: the priority bit alone does not say that a tile hides
 * anyone. Returns the characters read, 0 when malformed. */
#define SOMG_CHARS 1024u
#define SOMG_OVER_MAX 40u               /* of 256 pixels: grass tips are fine, a crown is not */
static inline unsigned somg_char_ink(const uint8_t *rom,size_t size,unsigned hdr0,uint8_t ink[SOMG_CHARS]){
    const unsigned set=hdr0&0x3Fu,from=somg_w(rom,0xCE27Eu+2u*set),to=somg_w(rom,0xCE280u+2u*set);
    unsigned n=0;
    memset(ink,0,SOMG_CHARS);
    if(to<from||(to-from)%3u||0xC0000u+to>size)return 0;
    for(unsigned at=from;at<to;at+=3u){
        const uint8_t *r=rom+0xC0000u+at;
        const unsigned word=(unsigned)(r[0]|r[1]<<8),mode=word>>13,tile=word&0x1FFFu;
        const unsigned pool=mode<4u?0u:mode<6u?1u:mode==6u?2u:3u,unit=pool==0u?16u:pool==1u?24u:pool==2u?32u:64u;
        const uint8_t *q=rom+0xCE270u+3u*pool;
        const size_t base=((size_t)(q[0]|q[1]<<8|(q[2]&0x3F)<<16)+(size_t)tile*unit);
        const unsigned chars=(r[2]+1u)*(pool==3u?2u:1u),step=pool==3u?32u:unit;
        if(base+(size_t)chars*step>size)return 0;
        /* missing planes are filled by the mode's bits */
        const uint8_t fill=(pool==0u&&(mode&3u))||(pool==1u&&(mode&1u))?0xFFu:0u;
        for(unsigned c=0;c<chars&&n<SOMG_CHARS;c++,n++){
            const uint8_t *g=rom+base+(size_t)c*step;
            for(unsigned y=0;y<8u;y++){
                uint8_t on=(uint8_t)(g[2u*y]|g[2u*y+1u]|fill);
                if(pool==1u)on|=g[16u+y];
                else if(pool>1u)on|=(uint8_t)(g[16u+2u*y]|g[17u+2u*y]);
                ink[n]=(uint8_t)(ink[n]+__builtin_popcount(on));
            }
        }
    }
    return n;
}
/* Pixels of a 16x16 tile that are drawn over a sprite of priority 2. */
static inline unsigned somg_over(const uint16_t w[4],const uint8_t ink[SOMG_CHARS]){
    unsigned n=0;for(unsigned q=0;q<4u;q++)if(w[q]&0x2000u)n+=ink[w[q]&0x3FFu];
    return n;
}
/* Native collision of a layer-1 tile for the generator: walkable = floor
 * height type 0 or 2 (they connect), not solid, no layer switch, no slope,
 * no cut tile (closed until cut), no current, no trigger or return door. */
static inline unsigned somg_class(const uint8_t *a1,const uint8_t *a2,unsigned l1,unsigned l2){
    const uint8_t *e=a1+4u*l1,*f=a2+4u*l2;
    if((e[1]&0x90u)||(f[1]&0x90u))return SOMG_CLS_TRIGGER;
    const unsigned h=e[0]&7u;
    if(h!=0u&&h!=2u)return SOMG_CLS_BLOCK;
    if(e[0]&8u)return SOMG_CLS_BLOCK;
    if((e[2]>>4)==1u&&(e[2]&7u)>=4u)return SOMG_CLS_BLOCK;
    if(e[2]==0xC1u||e[2]==0xC2u||e[2]==0xC8u)return SOMG_CLS_BLOCK;
    if(e[2]>=0x30u&&e[2]<=0x3Fu)return SOMG_CLS_BLOCK;
    return SOMG_CLS_WALK;
}

/* ---- the model ------------------------------------------------------- */
typedef struct {uint64_t w[SOMG_WORDS];} SomgSet;
static inline void somg_set(SomgSet *s,unsigned t){s->w[t>>6]|=1ull<<(t&63u);}
static inline int somg_has(const SomgSet *s,unsigned t){return (int)((s->w[t>>6]>>(t&63u))&1u);}
static inline unsigned somg_count(const SomgSet *s){
    unsigned n=0;for(unsigned i=0;i<SOMG_WORDS;i++)n+=(unsigned)__builtin_popcountll(s->w[i]);return n;
}
#define SOMG_SRCS 4u
#define SOMG_SRCMAX 40000u
typedef struct {
    unsigned ntok;
    uint8_t l1[SOMG_TOKMAX],l2[SOMG_TOKMAX],cls[SOMG_TOKMAX];
    uint32_t weight[SOMG_TOKMAX];
    SomgSet compat[4][SOMG_TOKMAX];     /* d: 0 right, 1 down, 2 left, 3 up */
    /* the same pairs as lists: a token has only a handful of neighbours per
     * direction, so propagation walks these instead of 512-bit sets */
    uint16_t adj_at[4][SOMG_TOKMAX+1],adj[SOMG_ADJMAX];
    SomgSet walk,block,any;
    SomgSet open;                       /* walkable, and nothing of the tile is drawn over a walker */
    SomgSet reach[3][4];                /* what walk, block and any allow next door, per direction */
    int exit_tok[2];                    /* upper and lower exit marker pair */
    int16_t exit_patch[4][3];           /* the template's cells around them: rows y-1..y+2, columns x-1..x+1 */
    uint8_t a1[768],a2[768],hdr[8];
    unsigned pairs;                     /* distinct neighbour pairs */
    /* Venue models only (somg_model_build_venue): the sample maps themselves,
     * so that a place can continue what stands there (somg_continue), and the
     * closed doors a place may keep. */
    uint8_t venue;
    unsigned nsrc,src_w[SOMG_SRCS],src_h[SOMG_SRCS],src_at[SOMG_SRCS],src_len;
    int16_t src[SOMG_SRCMAX];
} SomgModel;
static const int somg_dx[4]={1,0,-1,0},somg_dy[4]={0,1,0,-1};

static inline int somg_token(SomgModel *m,unsigned l1,unsigned l2){
    for(unsigned t=0;t<m->ntok;t++)if(m->l1[t]==l1&&m->l2[t]==l2)return (int)t;
    if(m->ntok>=SOMG_TOKMAX)return -1;
    m->l1[m->ntok]=(uint8_t)l1;m->l2[m->ntok]=(uint8_t)l2;m->cls[m->ntok]=(uint8_t)somg_class(m->a1,m->a2,l1,l2);
    return (int)m->ntok++;
}
/* An event tile that is only an event (no "back to where you came from"). */
static inline int somg_door(const SomgModel *m,unsigned t){
    return m->cls[t]==SOMG_CLS_TRIGGER&&(m->a1[4u*m->l1[t]+1u]&0x90u)==0x80u&&!(m->a2[4u*m->l2[t]+1u]&0x90u);
}
/* Learns the model from the sample maps and finds the template's exit:
 * two stacked layer-1 markers whose events run the exit transition. */
static int somg_model_build_any(SomgModel *m,const uint8_t *rom,size_t size,uint8_t *mem,
                                unsigned template_map,const uint16_t *samples,unsigned nsamples,int need_exit,int venue){
    memset(m,0,sizeof(*m));m->venue=(uint8_t)venue;
    const uint8_t *th=somg_header(rom,template_map);
    if(!th)return 0;
    memcpy(m->hdr,th,8);
    somg_attributes(rom,m->hdr,m->a1,m->a2);
    m->exit_tok[0]=m->exit_tok[1]=-1;
    int16_t grid[128*128];
    /* A venue has no events, so an event tile gives way to the plain tile
     * that looks the same, where the tile set has one. The rest are doors of
     * their own look: they stay, and lead nowhere. */
    uint8_t plain[192];
    for(unsigned k=0;k<192u;k++)plain[k]=(uint8_t)k;
    if(venue){
        uint16_t t1[768],t2[768];
        if(somg_tile_words(rom,size,m->hdr[2],t1,t2))for(unsigned k=0;k<192u;k++)if(m->a1[4u*k+1u]&0x90u)
            for(unsigned q=0;q<192u&&plain[k]==k;q++)
                if(!(m->a1[4u*q+1u]&0x90u)&&!memcmp(t1+4u*q,t1+4u*k,8))plain[k]=(uint8_t)q;
    }
    for(unsigned s=0;s<nsamples;s++){
        const unsigned map=samples[s];
        const uint8_t *h=somg_header(rom,map);
        if(!h||(h[2]&0x3Fu)!=(m->hdr[2]&0x3Fu)||(h[2]&0xC0u)!=(m->hdr[2]&0xC0u))return 0;
        unsigned w1,h1,w2,h2;
        if(!somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2)||w1>128u||h1>128u||
           (need_exit&&(w2!=w1||h2!=h1)))return 0;
        for(unsigned y=0;y<h1;y++)for(unsigned x=0;x<w1;x++){
            if(mem[y*128u+x]>=192u||mem[0x4000u+y*128u+x]>=192u)return 0;
            const int t=somg_token(m,plain[mem[y*128u+x]],mem[0x4000u+y*128u+x]);
            if(t<0)return 0;
            grid[y*128u+x]=(int16_t)t;m->weight[t]++;
        }
        for(unsigned y=0;y<h1;y++)for(unsigned x=0;x<w1;x++)
            for(unsigned d=0;d<2u;d++){
                const unsigned nx=x+(unsigned)somg_dx[d],ny=y+(unsigned)somg_dy[d];
                if(nx>=w1||ny>=h1)continue;
                const unsigned a=(unsigned)grid[y*128u+x],b=(unsigned)grid[ny*128u+nx];
                if(!somg_has(&m->compat[d][a],b))m->pairs++;
                somg_set(&m->compat[d][a],b);somg_set(&m->compat[d+2u][b],a);
            }
        if(venue&&m->nsrc<SOMG_SRCS&&m->src_len+w1*h1<=SOMG_SRCMAX){
            const unsigned n=m->nsrc++;
            m->src_w[n]=w1;m->src_h[n]=h1;m->src_at[n]=m->src_len;
            for(unsigned y=0;y<h1;y++)for(unsigned x=0;x<w1;x++)m->src[m->src_len++]=grid[y*128u+x];
        }
        if(need_exit&&map==template_map){
            /* marker n -> event list word n (+1 with an entry event) */
            const unsigned ev=somg_w(rom,somg_at(0xC8,0x4000u+2u*map)),first=(m->hdr[3]&4u)?1u:0u;
            unsigned n=0;
            for(unsigned y=0;y<h1;y++)for(unsigned x=0;x<w1;x++){
                const unsigned t=mem[y*128u+x];
                if(!(m->a1[4u*t+1u]&0x80u))continue;
                const unsigned word=somg_w(rom,somg_at(0xC8,ev+2u*(n+first)));
                n++;
                if(word!=0x800u+SOMG_EXIT_TRANSITION||y+1u>=h1||m->exit_tok[0]>=0)continue;
                const unsigned below=mem[(y+1u)*128u+x];
                if(!(m->a1[4u*below+1u]&0x80u)||x<1u||y<1u||x+1u>=w1||y+2u>=h1)continue;
                m->exit_tok[0]=grid[y*128u+x];m->exit_tok[1]=grid[(y+1u)*128u+x];
                for(unsigned r=0;r<4u;r++)for(unsigned c=0;c<3u;c++)
                    m->exit_patch[r][c]=grid[(y-1u+r)*128u+x-1u+c];
            }
        }
    }
    unsigned na=0;
    for(unsigned d=0;d<4u;d++){
        for(unsigned t=0;t<m->ntok;t++){
            m->adj_at[d][t]=(uint16_t)na;
            for(unsigned b=0;b<m->ntok;b++)if(somg_has(&m->compat[d][t],b)){
                if(na>=SOMG_ADJMAX)return 0;
                m->adj[na++]=(uint16_t)b;
            }
        }
        m->adj_at[d][m->ntok]=(uint16_t)na;
    }
    for(unsigned t=0;t<m->ntok;t++){
        if(m->cls[t]==SOMG_CLS_WALK)somg_set(&m->walk,t);
        if(m->cls[t]==SOMG_CLS_BLOCK)somg_set(&m->block,t);
        if(m->cls[t]!=SOMG_CLS_TRIGGER||(venue&&somg_door(m,t)))somg_set(&m->any,t);
    }
    /* Tree crowns, arches and deep water can be walked under or in; people
     * must not be left standing there. A sprite's lower half is drawn at
     * priority 2 on ground codes 0, 2, 6 and 7 (docs/maps.md 14.4). */
    {
        uint16_t w1[768],w2[768];
        uint8_t ink[SOMG_CHARS];
        if(somg_tile_words(rom,size,m->hdr[2],w1,w2)&&somg_char_ink(rom,size,m->hdr[0],ink))for(unsigned t=0;t<m->ntok;t++){
            const unsigned code=m->a1[4u*m->l1[t]+1u]&7u;
            const unsigned over=somg_over(w1+4u*m->l1[t],ink)+somg_over(w2+4u*m->l2[t],ink);
            if(somg_has(&m->walk,t)&&over<=SOMG_OVER_MAX&&(code==0u||code==2u||code>=6u))somg_set(&m->open,t);
        }
        if(!somg_count(&m->open))m->open=m->walk;
    }
    for(unsigned k=0;k<3u;k++){
        const SomgSet *from=k==0u?&m->walk:k==1u?&m->block:&m->any;
        for(unsigned d=0;d<4u;d++)for(unsigned t=0;t<m->ntok;t++)if(somg_has(from,t))
            for(unsigned j=0;j<SOMG_WORDS;j++)m->reach[k][d].w[j]|=m->compat[d][t].w[j];
    }
    return need_exit?(m->exit_tok[0]>=0&&m->exit_tok[1]>=0):somg_count(&m->walk)>0u;
}
static int somg_model_build_samples(SomgModel *m,const uint8_t *rom,size_t size,uint8_t *mem,
                                    unsigned template_map,const uint16_t *samples,unsigned nsamples,int need_exit){
    return somg_model_build_any(m,rom,size,mem,template_map,samples,nsamples,need_exit,0);
}
static inline int somg_model_build_venue(SomgModel *m,const uint8_t *rom,size_t size,uint8_t *mem,
                                  unsigned template_map,const uint16_t *samples,unsigned nsamples){
    return somg_model_build_any(m,rom,size,mem,template_map,samples,nsamples,0,1);
}
static int somg_model_build(SomgModel *m,const uint8_t *rom,size_t size,uint8_t *mem){
    return somg_model_build_samples(m,rom,size,mem,SOMG_TEMPLATE,somg_samples,SOMG_SAMPLES,1);
}

/* ---- seeded randomness ---------------------------------------------- */
static inline uint64_t somg_rand(uint64_t *s){
    uint64_t z=(*s+=0x9E3779B97F4A7C15ull);
    z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;
    return z^(z>>31);
}
static inline unsigned somg_below(uint64_t *s,unsigned n){return n?(unsigned)(somg_rand(s)%n):0u;}

/* ---- the plan --------------------------------------------------------- */
typedef struct {
    uint8_t ent_x,ent_y,ent_dir;        /* arrival tile, walk-in (exit code 1 up 2 down 3 right 4 left) */
    uint8_t exit_x,exit_y;              /* upper exit marker */
    uint8_t camp_x,camp_y,member[4][2];
    uint8_t item_x,item_y;
    uint8_t wild[2][2];
    uint8_t mask[SOMG_CELLS];
    int16_t fixed[SOMG_CELLS];
    uint16_t route_len;                 /* single-width path, entrance to exit */
    uint8_t route[SOMG_ROUTE_MAX][2];
} SomgPlan;
static inline int somg_inside(int x,int y,int margin){return x>=margin&&y>=margin&&x<SOMG_W-margin&&y<SOMG_H-margin;}
static inline void somg_mark(SomgPlan *p,int x,int y,unsigned what){
    if(!somg_inside(x,y,1))return;
    uint8_t *c=&p->mask[y*SOMG_W+x];
    if(*c!=SOMG_MASK_FIXED)*c=(uint8_t)what;
}
static inline void somg_brush(SomgPlan *p,int x,int y){
    somg_mark(p,x,y,SOMG_MASK_WALK);somg_mark(p,x+1,y,SOMG_MASK_WALK);
    somg_mark(p,x,y+1,SOMG_MASK_WALK);somg_mark(p,x+1,y+1,SOMG_MASK_WALK);
}
/* Seeded cheapest path over a noise field (Dijkstra, interior only). */
/* Route cells stay out of the exit patch and off its blocking cells: the
 * template has only trees beside those, never open ground. */
static int somg_off_patch(const SomgPlan *p,const SomgModel *m,int x,int y){
    for(int r=0;r<4;r++)for(int c=0;c<3;c++){
        const int px=p->exit_x-1+c,py=p->exit_y-1+r;
        if(x==px&&y==py)return 1;
        if(abs(x-px)+abs(y-py)==1&&m->cls[(unsigned)m->exit_patch[r][c]]==SOMG_CLS_BLOCK)return 1;
    }
    return 0;
}
static int somg_path(SomgPlan *p,const SomgModel *m,uint64_t *rng,int sx,int sy,int gx,int gy){
    static uint16_t cost[SOMG_CELLS],dist[SOMG_CELLS];static int16_t prev[SOMG_CELLS];static uint8_t done[SOMG_CELLS];
    uint8_t coarse[(SOMG_W/4+1)*(SOMG_H/4+1)];
    for(unsigned i=0;i<sizeof(coarse);i++)coarse[i]=(uint8_t)somg_below(rng,12);
    for(int y=0;y<SOMG_H;y++)for(int x=0;x<SOMG_W;x++)
        cost[y*SOMG_W+x]=(uint16_t)(1u+coarse[(y/4)*(SOMG_W/4+1)+x/4]+somg_below(rng,3));
    for(unsigned i=0;i<SOMG_CELLS;i++){dist[i]=0xFFFFu;prev[i]=-1;done[i]=0;}
    dist[sy*SOMG_W+sx]=0;
    for(;;){
        unsigned best=0xFFFFu;int bi=-1;
        for(unsigned i=0;i<SOMG_CELLS;i++)if(!done[i]&&dist[i]<best){best=dist[i];bi=(int)i;}
        if(bi<0)return 0;
        done[bi]=1;
        if(bi==gy*SOMG_W+gx)break;
        const int x=bi%SOMG_W,y=bi/SOMG_W;
        for(unsigned d=0;d<4u;d++){
            const int nx=x+somg_dx[d],ny=y+somg_dy[d];
            if(!somg_inside(nx,ny,2)||nx>=SOMG_W-3)continue;      /* the brush paints x+1, y+1 */
            if(ny>=SOMG_H-3&&!(nx==gx&&ny==gy))continue;
            if(somg_off_patch(p,m,nx,ny)||somg_off_patch(p,m,nx+1,ny)||
               somg_off_patch(p,m,nx,ny+1)||somg_off_patch(p,m,nx+1,ny+1))continue;
            const unsigned ni=(unsigned)(ny*SOMG_W+nx),nd=best+cost[ni];
            if(!done[ni]&&nd<dist[ni]){dist[ni]=(uint16_t)nd;prev[ni]=(int16_t)bi;}
        }
    }
    unsigned n=0;
    for(int i=gy*SOMG_W+gx;i>=0;i=prev[i])n++;
    if(n>SOMG_ROUTE_MAX)return 0;
    p->route_len=(uint16_t)n;
    unsigned k=n;
    for(int i=gy*SOMG_W+gx;i>=0;i=prev[i]){k--;p->route[k][0]=(uint8_t)(i%SOMG_W);p->route[k][1]=(uint8_t)(i/SOMG_W);}
    return 1;
}
/* A clearing (w x h walkable) beside route cell `at`, joined to it. */
static int somg_clearing(SomgPlan *p,uint64_t *rng,unsigned at,int w,int h,int reach,int *cx,int *cy){
    const int rx=p->route[at][0],ry=p->route[at][1];
    const unsigned first=somg_below(rng,4);
    for(unsigned k=0;k<4u;k++){
        const unsigned d=(first+k)&3u;
        int x0=rx+somg_dx[d]*reach-w/2,y0=ry+somg_dy[d]*reach-h/2;
        if(x0<2)x0=2;
        if(y0<2)y0=2;
        if(x0+w>SOMG_W-2)x0=SOMG_W-2-w;
        if(y0+h>SOMG_H-2)y0=SOMG_H-2-h;
        const int mx=x0+w/2,my=y0+h/2;
        if(abs(mx-rx)+abs(my-ry)<2)continue;       /* would sit on the route */
        int clash=0;
        for(int y=y0-1;y<y0+h+1&&!clash;y++)for(int x=x0-1;x<x0+w+1;x++){
            if(!somg_inside(x,y,0))continue;
            if(p->mask[y*SOMG_W+x]==SOMG_MASK_FIXED){clash=1;break;}
            if(abs(x-p->ent_x)<=1&&abs(y-p->ent_y)<=1){clash=1;break;}
        }
        /* solid supplies and the chest must never stand on the route: the
         * clearing keeps one tile off every route cell */
        for(unsigned i=0;i<p->route_len&&!clash;i++)
            clash=p->route[i][0]>=x0-1&&p->route[i][0]<=x0+w&&p->route[i][1]>=y0-1&&p->route[i][1]<=y0+h;
        if(clash)continue;
        for(int y=y0;y<y0+h;y++)for(int x=x0;x<x0+w;x++)somg_mark(p,x,y,SOMG_MASK_WALK);
        int x=rx,y=ry;                                  /* a two-wide connector */
        while(x!=mx||y!=my){
            somg_brush(p,x,y);
            if(x!=mx)x+=x<mx?1:-1;else y+=y<my?1:-1;
        }
        *cx=mx;*cy=my;
        return 1;
    }
    return 0;
}
static __thread const char *somg_why;     /* why the last plan was refused (per thread) */
/* Set from another thread to stop a generation early (it then fails).
 * somg_cancel stops every generator; a worker that must be stoppable on
 * its own (the Shadows town worker) points somg_thread_cancel at its flag. */
static volatile int somg_cancel;
static __thread volatile int *somg_thread_cancel;
#define SOMG_CANCELLED() (somg_cancel||(somg_thread_cancel&&*somg_thread_cancel))
static int somg_plan(SomgPlan *p,const SomgModel *m,const uint8_t *rom,uint64_t *rng){
    memset(p,0,sizeof(*p));
    for(unsigned i=0;i<SOMG_CELLS;i++)p->fixed[i]=-1;
    for(int y=0;y<SOMG_H;y++)for(int x=0;x<SOMG_W;x++)
        if(!somg_inside(x,y,1))p->mask[y*SOMG_W+x]=SOMG_MASK_BLOCK;
    /* entrance: the arrival transition's own tile and walk */
    const size_t tr=somg_at(0xC8,0x3000u+4u*SOMG_ARRIVAL);
    const unsigned w0=somg_w(rom,tr);
    if((w0&0x1FFu)!=SOMG_TEMPLATE||(rom[tr+2]&1u)){somg_why="arrival transition changed";return 0;}
    p->ent_x=(uint8_t)(w0>>9);p->ent_y=(uint8_t)(rom[tr+2]>>1);p->ent_dir=(uint8_t)(rom[tr+3]&0x1Fu);
    /* Exit code 3 walks the party LEFT on arrival: measured on map 500 (and
     * 129) 2026-12-14, 56 px from (21,37); docs/maps.md reads 3 as right. */
    if(!somg_inside(p->ent_x,p->ent_y,2)||p->ent_x<7||p->ent_dir!=3u){somg_why="arrival outside the room";return 0;}
    /* exit: the marker pair near the top, approached from the right */
    p->exit_x=(uint8_t)(3u+somg_below(rng,SOMG_W/2u-3u));
    p->exit_y=(uint8_t)(3u+somg_below(rng,5));
    const int ex=p->exit_x,ey=p->exit_y;
    for(int r=0;r<4;r++)for(int c=0;c<3;c++){
        const int i=(ey-1+r)*SOMG_W+ex-1+c;
        p->fixed[i]=m->exit_patch[r][c];p->mask[i]=SOMG_MASK_FIXED;
    }
    /* walk-in: the arrival tile and four to its left, two rows tall */
    const int sx=p->ent_x-4,sy=p->ent_y-1;
    for(int x=sx;x<=p->ent_x;x++)somg_brush(p,x,sy);
    if(!somg_path(p,m,rng,sx,sy,ex+2,ey)){somg_why="no route";return 0;}
    for(unsigned i=0;i<p->route_len;i++)somg_brush(p,p->route[i][0],p->route[i][1]);
    /* camp: the first route cell 6+ tiles from the arrival, a 5x4 clearing
     * beside it, inside the arrival's spawn window (|dx| <= 12, |dy| <= 10) */
    unsigned at=0;
    while(at<p->route_len&&abs(p->route[at][0]-p->ent_x)+abs(p->route[at][1]-p->ent_y)<7)at++;
    if(at+4u>=p->route_len){somg_why="route too short for a camp";return 0;}
    int cx,cy;
    int placed=0;
    for(unsigned tries=0;tries<6u&&!placed&&at+4u<p->route_len;tries++,at+=2u)placed=somg_clearing(p,rng,at,5,4,4,&cx,&cy);
    if(!placed){somg_why="no camp clearing";return 0;}
    if(abs(cx-p->ent_x)>12||abs(cy-p->ent_y)>10||abs(cx-p->ent_x)+abs(cy-p->ent_y)<5){somg_why="camp outside the spawn window";return 0;}
    p->camp_x=(uint8_t)cx;p->camp_y=(uint8_t)cy;
    static const int8_t around[4][2]={{0,0},{-2,0},{2,0},{0,1}};
    for(unsigned k=0;k<4u;k++){p->member[k][0]=(uint8_t)(cx+around[k][0]);p->member[k][1]=(uint8_t)(cy+around[k][1]);}
    /* item: a 2x2 pocket off the far part of the route */
    unsigned far=p->route_len*3u/4u+somg_below(rng,p->route_len/8u+1u);
    placed=0;
    for(unsigned tries=0;tries<8u&&!placed&&far+1u<p->route_len;tries++,far=far>4u?far-3u:0u)placed=somg_clearing(p,rng,far,2,2,3,&cx,&cy);
    if(!placed){somg_why="no item pocket";return 0;}
    p->item_x=(uint8_t)cx;p->item_y=(uint8_t)cy;
    /* wildlife: route cells from about half and 70 % of the way on, 3+ tiles
     * from the chest, the camp members and each other */
    for(unsigned k=0;k<2u;k++){
        unsigned i=p->route_len*(5u+2u*k)/10u;
        for(;i<p->route_len;i++){
            const int x=p->route[i][0],y=p->route[i][1];
            int near=abs(x-p->item_x)+abs(y-p->item_y)<3;
            for(unsigned c=0;c<4u&&!near;c++)near=abs(x-p->member[c][0])+abs(y-p->member[c][1])<3;
            if(k&&!near)near=abs(x-p->wild[0][0])+abs(y-p->wild[0][1])<3;
            if(!near)break;
        }
        if(i>=p->route_len){somg_why="no wildlife spot";return 0;}
        p->wild[k][0]=p->route[i][0];p->wild[k][1]=p->route[i][1];
    }
    return 1;
}

/* ---- WFC ---------------------------------------------------------------- */
typedef struct {
    unsigned room_tries,region_tries,widenings,plan_fails,init_fails,validate_fails,encode_fails;
    unsigned long propagations;
    int fail_cell;                      /* the last cell left without options */
    size_t memory;
} SomgStats;
typedef struct {
    const SomgModel *m;
    SomgSet *dom,*snap,*prev;
    SomgSet *last;                      /* each cell's domain when it last told its neighbours */
    uint16_t *queue;uint8_t *queued;
    uint64_t rng;
    SomgStats *st;
    uint16_t *org;                      /* venues: 1 + the sample cell each cell was taken from, 0 none; NULL elsewhere */
    int wrap;                           /* the game repeats a map past its edge, so 1: bottom and top are neighbours, 2: left and right too */
    unsigned loose;                     /* failed tries at this region: each makes it freer from the samples */
} SomgWfc;
static inline int somg_only(const SomgSet *s){          /* the one option left, or -1 */
    int t=-1;
    for(unsigned j=0;j<SOMG_WORDS;j++)if(s->w[j]){
        if(t>=0||(s->w[j]&(s->w[j]-1u)))return -1;
        t=(int)(j*64u+(unsigned)__builtin_ctzll(s->w[j]));
    }
    return t;
}
/* The token `dx`,`dy` away from cell `at` of the samples, -1 outside its map. */
static inline int somg_src_at(const SomgModel *m,unsigned at,int dx,int dy,unsigned *where){
    unsigned s=0;while(s+1u<m->nsrc&&at>=m->src_at[s+1u])s++;
    const unsigned i=at-m->src_at[s];const int x=(int)(i%m->src_w[s])+dx,y=(int)(i/m->src_w[s])+dy;
    if(x<0||y<0||x>=(int)m->src_w[s]||y>=(int)m->src_h[s])return -1;
    const unsigned k=m->src_at[s]+(unsigned)y*m->src_w[s]+(unsigned)x;
    if(where)*where=k;
    return m->src[k];
}
/* Neighbour pairs alone know no shapes: every house falls apart and every
 * wood is a wall of one tree. So a venue's cell first continues the piece of
 * the sample map its neighbours were taken from, the one that agrees best
 * with everything already placed within two cells; where none of them may
 * stand here it looks through random places of the samples. Only options the
 * solver still allows are taken. -1: no idea, pick by frequency. */
static int somg_continue(SomgWfc *w,unsigned c){
    const SomgModel *m=w->m;const int cx=(int)(c%SOMG_W),cy=(int)(c/SOMG_W);
    int near[25];unsigned cand[24],n=0,best=0,ties=0;int top=-1;
    for(int k=0;k<25;k++){
        const int x=cx+k%5-2,y=cy+k/5-2;
        const unsigned i=(unsigned)((y+SOMG_H)%SOMG_H*SOMG_W+(x+SOMG_W)%SOMG_W);
        near[k]=(somg_inside(x,y,0)||(x>=0&&x<SOMG_W?w->wrap>0:w->wrap>1))&&k!=12?somg_only(&w->dom[i]):-1;
        if(near[k]<0)continue;
        const unsigned o=w->org[i];unsigned at;
        if(!o||m->src[o-1u]!=near[k]){w->org[i]=0;continue;}
        const int t=somg_src_at(m,o-1u,cx-x,cy-y,&at);
        if(t<0||!somg_has(&w->dom[c],(unsigned)t))continue;
        int had=0;for(unsigned j=0;j<n;j++)had|=cand[j]==at;
        if(!had&&n<24u)cand[n++]=at;
    }
    const int look=!n;
    for(unsigned k=0;k<(look?96u:n);k++){
        const unsigned at=look?somg_below(&w->rng,m->src_len):cand[k];
        if(look&&!somg_has(&w->dom[c],(unsigned)m->src[at]))continue;
        int score=0;
        for(int j=0;j<25;j++)if(near[j]>=0&&somg_src_at(m,at,j%5-2,j/5-2,NULL)==near[j])
            score+=abs(j%5-2)+abs(j/5-2)==1?3:1;
        if(score>top){top=score;best=at;ties=1;}
        else if(score==top&&somg_below(&w->rng,++ties)==0)best=at;
    }
    if(top<0)return -1;
    w->org[c]=(uint16_t)(best+1u);
    for(int j=0;j<25;j++)if(near[j]>=0){             /* what the solver settled by itself belongs to the piece too */
        const unsigned at=(unsigned)((cy+j/5-2+SOMG_H)%SOMG_H*SOMG_W+(cx+j%5-2+SOMG_W)%SOMG_W);unsigned from;
        if(!w->org[at]&&somg_src_at(m,best,j%5-2,j/5-2,&from)==near[j])w->org[at]=(uint16_t)(from+1u);
    }
    return m->src[best];
}
/* Arc consistency. A cell's first pop in the initial pass (queued == 2)
 * checks every option of every neighbour; after that a popped cell only
 * re-checks the neighbour options that lost a supporter through what it
 * dropped since it last told them (AC-3 with deltas: the same unique fixed
 * point, a fraction of the work). */
static int somg_propagate(SomgWfc *w,unsigned *qn){
    const SomgModel *m=w->m;
    unsigned head=0;
    while(head<*qn){
        const unsigned c=w->queue[head++];
        const int full=w->queued[c]==2u;   /* first pop of the initial pass */
        w->queued[c]=0;
        const int x=(int)(c%SOMG_W),y=(int)(c/SOMG_W);
        const SomgSet *dc=&w->dom[c];
        SomgSet gone;
        int any_gone=0;
        for(unsigned j=0;j<SOMG_WORDS;j++){gone.w[j]=w->last[c].w[j]&~dc->w[j];any_gone|=gone.w[j]!=0;}
        w->last[c]=*dc;
        if(!full&&!any_gone)continue;
        for(unsigned d=0;d<4u;d++){
            int nx=x+somg_dx[d],ny=y+somg_dy[d];
            if(!somg_inside(nx,ny,0)){if(w->wrap<(ny==y?2:1))continue;nx=(nx+SOMG_W)%SOMG_W;ny=(ny+SOMG_H)%SOMG_H;}
            const unsigned n=(unsigned)(ny*SOMG_W+nx);
            SomgSet *dn=&w->dom[n];
            SomgSet allow;memset(&allow,0,sizeof(allow));
            if(!full){
                /* the neighbour's options that a dropped token supported */
                SomgSet cand;memset(&cand,0,sizeof(cand));
                for(unsigned i=0;i<SOMG_WORDS;i++){
                    uint64_t bits=gone.w[i];
                    while(bits){
                        const unsigned t=i*64u+(unsigned)__builtin_ctzll(bits);bits&=bits-1u;
                        for(unsigned k=m->adj_at[d][t];k<m->adj_at[d][t+1u];k++)somg_set(&cand,m->adj[k]);
                    }
                }
                const unsigned back=(d+2u)&3u;
                int any=0;
                for(unsigned i=0;i<SOMG_WORDS;i++){
                    cand.w[i]&=dn->w[i];any|=cand.w[i]!=0;
                    allow.w[i]=dn->w[i]&~cand.w[i];
                }
                if(!any)continue;
                for(unsigned i=0;i<SOMG_WORDS;i++){
                    uint64_t bits=cand.w[i];
                    while(bits){
                        const unsigned t=i*64u+(unsigned)__builtin_ctzll(bits);bits&=bits-1u;
                        for(unsigned k=m->adj_at[back][t];k<m->adj_at[back][t+1u];k++)
                            if(somg_has(dc,m->adj[k])){allow.w[i]|=1ull<<(t&63u);break;}
                    }
                }
            }else if(!memcmp(dc,&m->any,sizeof(*dc))||!memcmp(dc,&m->walk,sizeof(*dc))||!memcmp(dc,&m->block,sizeof(*dc))){
                /* an untouched reservation domain: its union is precomputed */
                allow=m->reach[!memcmp(dc,&m->walk,sizeof(*dc))?0:!memcmp(dc,&m->block,sizeof(*dc))?1:2][d];
            }else
            /* first pass, over the sparse neighbour lists, from whichever side
             * holds fewer options (compat is symmetric, so both reach the same
             * domains): this cell marks what its options allow, or the
             * neighbour keeps each option with a supporter here. */
            if(somg_count(dc)<=somg_count(dn)){
                for(unsigned i=0;i<SOMG_WORDS;i++){
                    uint64_t bits=dc->w[i];
                    while(bits){
                        const unsigned t=i*64u+(unsigned)__builtin_ctzll(bits);bits&=bits-1u;
                        for(unsigned k=m->adj_at[d][t];k<m->adj_at[d][t+1u];k++)somg_set(&allow,m->adj[k]);
                    }
                }
            }else{
                const unsigned back=(d+2u)&3u;
                for(unsigned i=0;i<SOMG_WORDS;i++){
                    uint64_t bits=dn->w[i];
                    while(bits){
                        const unsigned t=i*64u+(unsigned)__builtin_ctzll(bits);bits&=bits-1u;
                        for(unsigned k=m->adj_at[back][t];k<m->adj_at[back][t+1u];k++)
                            if(somg_has(dc,m->adj[k])){allow.w[i]|=1ull<<(t&63u);break;}
                    }
                }
            }
            {
                int changed=0,empty=1;
                for(unsigned j=0;j<SOMG_WORDS;j++){
                    const uint64_t v=dn->w[j]&allow.w[j];
                    changed|=v!=dn->w[j];dn->w[j]=v;empty&=v==0;
                }
                w->st->propagations++;
                if(empty){w->st->fail_cell=(int)n;return 0;}
                if(changed&&!w->queued[n]){
                    if(*qn>=SOMG_CELLS*4u){            /* compact the queue */
                        memmove(w->queue,w->queue+head,(*qn-head)*sizeof(*w->queue));*qn-=head;head=0;
                    }
                    w->queue[(*qn)++]=(uint16_t)n;w->queued[n]=1;
                }
            }
        }
    }
    *qn=0;
    return 1;
}
/* puts back a settled state (every cell has told its neighbours) */
static void somg_restore(SomgWfc *w,const SomgSet *from){
    memcpy(w->dom,from,sizeof(SomgSet)*SOMG_CELLS);memcpy(w->last,from,sizeof(SomgSet)*SOMG_CELLS);
}
static int somg_init_domains(SomgWfc *w,const SomgPlan *p){
    const SomgModel *m=w->m;
    unsigned qn=0;
    memset(w->queued,0,SOMG_CELLS);
    for(unsigned i=0;i<SOMG_CELLS;i++){
        SomgSet *d=&w->dom[i];
        switch(p->mask[i]){
        case SOMG_MASK_WALK:*d=m->walk;break;
        case SOMG_MASK_BLOCK:*d=m->block;break;
        case SOMG_MASK_OPEN:*d=m->open;break;
        case SOMG_MASK_FIXED:memset(d,0,sizeof(*d));somg_set(d,(unsigned)p->fixed[i]);break;
        default:*d=m->any;
        }
        w->queue[qn++]=(uint16_t)i;w->queued[i]=2;
        w->last[i]=*d;
    }
    return somg_propagate(w,&qn);
}
/* Collapses every open cell of region (rx, ry), fewest options first. */
static int somg_solve_region(SomgWfc *w,unsigned rx,unsigned ry){
    const SomgModel *m=w->m;
    const unsigned x0=rx*SOMG_REGION,y0=ry*SOMG_REGION;
    const unsigned x1=x0+SOMG_REGION<SOMG_W?x0+SOMG_REGION:SOMG_W,y1=y0+SOMG_REGION<SOMG_H?y0+SOMG_REGION:SOMG_H;
    for(;;){
        unsigned best=~0u,bc=0,ties=0;
        for(unsigned y=y0;y<y1;y++)for(unsigned x=x0;x<x1;x++){
            const unsigned c=y*SOMG_W+x,n=somg_count(&w->dom[c]);
            if(n==0)return 0;
            if(n==1)continue;
            if(n<best){best=n;bc=c;ties=1;}
            else if(n==best&&somg_below(&w->rng,++ties)==0)bc=c;
        }
        if(best==~0u)return 1;
        /* Weighted by sample frequency, and favouring the pair already one
         * or two cells left or up (the forest is drawn in 2x2 trees): native
         * maps repeat like that, and the native piece opcodes copy runs, rows
         * and two-cell periods cheaply. Only allowed pairs are ever chosen. */
        int near[4];
        {
            const int x=(int)(bc%SOMG_W),y=(int)(bc/SOMG_W);
            static const int8_t off[4][2]={{-2,0},{0,-2},{-1,0},{0,-1}};
            for(unsigned k=0;k<4u;k++){
                near[k]=-1;
                const int nx=x+off[k][0],ny=y+off[k][1];
                if(!somg_inside(nx,ny,0))continue;
                const SomgSet *d=&w->dom[ny*SOMG_W+nx];
                if(somg_count(d)!=1u)continue;
                for(unsigned j=0;j<SOMG_WORDS;j++)if(d->w[j]){near[k]=(int)(j*64u+(unsigned)__builtin_ctzll(d->w[j]));break;}
            }
        }
        unsigned chosen=0;
        /* by frequency now and then: a region that failed must not fail the same way again */
        const int next=w->org&&somg_below(&w->rng,64u)>=8u*w->loose?somg_continue(w,bc):-1;
        uint64_t total=0;
#define SOMG_WEIGHT(t) ((uint64_t)m->weight[t]*(((int)(t)==near[0]||(int)(t)==near[1])?SOMG_COPY_BIAS:1u)*\
                        (((int)(t)==near[2]||(int)(t)==near[3])?SOMG_COPY_BIAS/2u:1u))
        for(unsigned t=0;t<m->ntok;t++)if(somg_has(&w->dom[bc],t))total+=SOMG_WEIGHT(t);
        uint64_t pick=somg_rand(&w->rng)%(total?total:1u);
        for(unsigned t=0;t<m->ntok;t++)if(somg_has(&w->dom[bc],t)){
            chosen=t;
            if(pick<SOMG_WEIGHT(t))break;
            pick-=SOMG_WEIGHT(t);
        }
#undef SOMG_WEIGHT
        if(next>=0)chosen=(unsigned)next;
        memset(&w->dom[bc],0,sizeof(SomgSet));somg_set(&w->dom[bc],chosen);
        unsigned qn=0;w->queue[qn++]=(uint16_t)bc;w->queued[bc]=1;
        if(!somg_propagate(w,&qn)){memset(w->queued,0,SOMG_CELLS);return 0;}
    }
}
static int somg_wfc(SomgWfc *w){
    const unsigned rw=(SOMG_W+SOMG_REGION-1)/SOMG_REGION,rh=(SOMG_H+SOMG_REGION-1)/SOMG_REGION;
    const size_t bytes=sizeof(SomgSet)*SOMG_CELLS;
    for(unsigned r=0;r<rw*rh;r++){
        if(SOMG_CANCELLED())return 0;
        memcpy(w->snap,w->dom,bytes);
        int ok=0;
        for(unsigned a=0;a<SOMG_REGION_TRIES&&!ok;a++){
            w->st->region_tries++;
            w->loose=a;ok=somg_solve_region(w,r%rw,r/rw);
            if(!ok)somg_restore(w,w->snap);
        }
        /* bounded widening: re-open the previous region with this one */
        for(unsigned a=0;a<SOMG_WIDEN_TRIES&&!ok&&r>0;a++){
            w->st->widenings++;
            somg_restore(w,w->prev);
            ok=somg_solve_region(w,(r-1)%rw,(r-1)/rw)&&somg_solve_region(w,r%rw,r/rw);
        }
        if(!ok)return 0;
        SomgSet *t=w->prev;w->prev=w->snap;w->snap=t;
    }
    return 1;
}

/* ---- validation (native collision, docs/maps.md section 7) ---------------- */
static int somg_reachable(const SomgModel *m,const SomgPlan *p,const uint16_t *tok,uint8_t *seen){
    uint16_t q[SOMG_CELLS];unsigned qh=0,qt=0;
    memset(seen,0,SOMG_CELLS);
    const unsigned s=p->ent_y*SOMG_W+p->ent_x;
    if(m->cls[tok[s]]!=SOMG_CLS_WALK)return 0;
    seen[s]=1;q[qt++]=(uint16_t)s;
    while(qh<qt){
        const unsigned c=q[qh++];const int x=(int)(c%SOMG_W),y=(int)(c/SOMG_W);
        if(m->cls[tok[c]]!=SOMG_CLS_WALK)continue;            /* the exit is entered, not crossed */
        for(unsigned d=0;d<4u;d++){
            const int nx=x+somg_dx[d],ny=y+somg_dy[d];
            if(!somg_inside(nx,ny,0))continue;
            const unsigned n=(unsigned)(ny*SOMG_W+nx);
            if(seen[n])continue;
            const int exit=(int)tok[n]==m->exit_tok[0]||(int)tok[n]==m->exit_tok[1];
            if(m->cls[tok[n]]!=SOMG_CLS_WALK&&!exit)continue;
            seen[n]=1;q[qt++]=(uint16_t)n;
        }
    }
    const unsigned ex=p->exit_y*SOMG_W+p->exit_x;
    if(!seen[ex]&&!seen[ex+SOMG_W])return 0;
    if(!seen[p->item_y*SOMG_W+p->item_x])return 0;
    for(unsigned k=0;k<4u;k++)if(!seen[p->member[k][1]*SOMG_W+p->member[k][0]])return 0;
    for(unsigned k=0;k<2u;k++)if(!seen[p->wild[k][1]*SOMG_W+p->wild[k][0]])return 0;
    for(unsigned i=0;i<p->route_len;i++)if(!seen[p->route[i][1]*SOMG_W+p->route[i][0]])return 0;
    return 1;
}

/* ---- the piece encoder ---------------------------------------------------- */
/* Minimal-bytes parse (dynamic programming) of a w x h raster with native
 * opcodes: literal, C0-DF run of the cell n back, E0/E1-E7 copy from the
 * row above (E0: or two above), E8-EF LZ copy from 1-16 back. Returns the
 * body length (2 size bytes first), 0 when it does not fit `cap`. */
static size_t somg_encode(const uint8_t *v,unsigned w,unsigned h,uint8_t *out,size_t cap){
    const unsigned n=w*h;
    uint32_t *cost=malloc((n+1u)*sizeof(*cost));uint16_t *len=malloc(n*sizeof(*len));uint16_t *op=malloc(n*sizeof(*op));
    if(!cost||!len||!op){free(cost);free(len);free(op);return 0;}
    cost[n]=0;
    for(int i=(int)n-1;i>=0;i--){
        uint32_t best=1u+cost[i+1];uint16_t bl=1,bo=0;            /* literal */
        /* run of the value n cells back (1-4), 1-8 times: 1 byte */
        for(unsigned k=1;k<=4u;k++){
            if((unsigned)i<k)break;
            const uint8_t val=v[i-k];
            for(unsigned c=1;c<=8u&&i+(int)c<=(int)n&&v[i+c-1u]==val;c++)
                if(1u+cost[i+c]<best){best=1u+cost[i+c];bl=(uint16_t)c;bo=(uint16_t)(0x100u|k);}
        }
        /* copy from the row above (1) or two above (2) */
        for(unsigned up=1;up<=2u;up++){
            if((unsigned)i<up*w)break;
            for(unsigned c=1;c<=128u&&i+(int)c<=(int)n&&v[i+c-1u]==v[i+c-1u-up*w];c++){
                const uint32_t b=(up==1u&&c>=2u&&c<=8u)?1u:2u;
                if(b+cost[i+c]<best){best=b+cost[i+c];bl=(uint16_t)c;bo=(uint16_t)(0x200u|up);}
            }
        }
        /* LZ: 1-16 back, 1-128 cells, overlapping */
        for(unsigned k=1;k<=16u;k++){
            if((unsigned)i<k)break;
            for(unsigned c=1;c<=128u&&i+(int)c<=(int)n&&v[i+c-1u]==v[i+c-1u-k];c++)
                if(2u+cost[i+c]<best){best=2u+cost[i+c];bl=(uint16_t)c;bo=(uint16_t)(0x300u|k);}
        }
        cost[i]=best;len[i]=bl;op[i]=bo;
    }
    size_t o=0;
    int ok=cap>=2u+cost[0];
    if(ok){
        out[o++]=(uint8_t)((w-1u)<<1);out[o++]=(uint8_t)((h-1u)<<1);
        for(unsigned i=0;i<n;){
            const unsigned c=len[i],kind=op[i]>>8,k=op[i]&0xFFu;
            if(kind==0)out[o++]=v[i];
            else if(kind==1)out[o++]=(uint8_t)(0xC0u|((k-1u)<<3)|(c-1u));
            else if(kind==2){
                if(k==1u&&c>=2u&&c<=8u)out[o++]=(uint8_t)(0xE0u|(c-1u));
                else{out[o++]=0xE0u;out[o++]=(uint8_t)((k==2u?0x80u:0u)|(c-1u));}
            }else{out[o++]=(uint8_t)(0xE8u|((k-1u)>>1));out[o++]=(uint8_t)((((k-1u)&1u)<<7)|(c-1u));}
            i+=c;
        }
    }
    free(cost);free(len);free(op);
    return ok?o:0;
}

/* ---- the generated room ----------------------------------------------- */
typedef struct {
    uint32_t seed,hash;
    SomgPlan plan;
    uint16_t tok[SOMG_CELLS];
    uint8_t cls[SOMG_CELLS];
    uint8_t layer[2][SOMG_CELLS];
    uint8_t body[SOMG_PIECES_LEN];size_t len1,len2;
    uint8_t records[SOMG_RECORDS][8];unsigned nrec;
    uint8_t camp_kind[4];
    SomgStats st;
    const char *why;                    /* the last refusal */
    unsigned ntok,pairs;
} SomgRoom;
static inline uint32_t somg_fnv(uint32_t h,const uint8_t *p,size_t n){
    for(size_t i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}
/* Generates the room of `seed` (deterministic). `camp_kind`: general and
 * three members (native monster ids). Returns 1 on success. */
/* The model of this ROM (the sample maps), built once and shared read-only
 * by every generation, also from another thread. NULL when it cannot be. */
static SomgModel *somg_model_new(const uint8_t *rom,size_t size){
    SomgModel *m=calloc(1,sizeof(*m));uint8_t *mem=malloc(0x10000);
    if(m&&mem&&somg_model_build(m,rom,size,mem)){free(mem);return m;}
    free(m);free(mem);return NULL;
}
/* Generates the room of `seed` with a model already built (deterministic;
 * reads only the model and the arrival transition of `rom`). */
static int somg_generate_with(const SomgModel *m,const uint8_t *rom,uint32_t seed,const uint8_t camp_kind[4],SomgRoom *out){
    memset(out,0,sizeof(*out));
    out->seed=seed;memcpy(out->camp_kind,camp_kind,4);
    uint8_t *mem=malloc(0x10000);
    SomgSet *dom=malloc(4u*sizeof(SomgSet)*SOMG_CELLS);
    uint16_t *queue=malloc(SOMG_CELLS*4u*sizeof(uint16_t)+2u);uint8_t *queued=malloc(SOMG_CELLS);
    int ok=0;
    out->st.memory=sizeof(*m)+0x10000u+4u*sizeof(SomgSet)*SOMG_CELLS+SOMG_CELLS*4u*sizeof(uint16_t)+SOMG_CELLS;
    if(!m||!mem||!dom||!queue||!queued)goto done;
    out->ntok=m->ntok;out->pairs=m->pairs;
    SomgWfc w={m,dom,dom+SOMG_CELLS,dom+2u*SOMG_CELLS,dom+3u*SOMG_CELLS,queue,queued,0,&out->st,NULL,0,0};
    for(unsigned attempt=0;attempt<SOMG_ROOM_TRIES&&!ok&&!SOMG_CANCELLED();attempt++){
        out->st.room_tries++;
        uint64_t rng=((uint64_t)seed<<20)^(attempt*0x51ED2701u)^0x4D41504745ull;
        somg_rand(&rng);
        if(!somg_plan(&out->plan,m,rom,&rng)){out->st.plan_fails++;out->why=somg_why;continue;}
        w.rng=somg_rand(&rng);
        if(!somg_init_domains(&w,&out->plan)){out->st.init_fails++;out->why="reservations contradict";continue;}
        if(!somg_wfc(&w)){out->why="WFC region failed after retries and widening";continue;}
        for(unsigned i=0;i<SOMG_CELLS;i++){
            unsigned t=0;
            while(t<m->ntok&&!somg_has(&dom[i],t))t++;
            out->tok[i]=(uint16_t)t;out->cls[i]=m->cls[t];out->layer[0][i]=m->l1[t];out->layer[1][i]=m->l2[t];
        }
        uint8_t seen[SOMG_CELLS];
        if(!somg_reachable(m,&out->plan,out->tok,seen)){out->st.validate_fails++;out->why="not connected";continue;}
        /* exactly the two exit markers on layer 1, none on layer 2 */
        unsigned markers=0;
        for(unsigned i=0;i<SOMG_CELLS;i++){
            markers+=(m->a1[4u*out->layer[0][i]+1u]&0x80u)!=0;
            if(m->a2[4u*out->layer[1][i]+1u]&0x80u)markers+=100u;
        }
        if(markers!=2u){out->st.validate_fails++;out->why="stray markers";continue;}
        out->len1=somg_encode(out->layer[0],SOMG_W,SOMG_H,out->body,sizeof(out->body));
        out->len2=out->len1?somg_encode(out->layer[1],SOMG_W,SOMG_H,out->body+out->len1,sizeof(out->body)-out->len1):0;
        if(!out->len1||!out->len2){out->st.encode_fails++;out->why="pieces too big";continue;}
        /* the encoded pieces must decode to the room */
        memset(mem,0,0x10000);
        unsigned pw,ph;
        if(!somg_draw(out->body,out->len1,mem,0,&pw,&ph)||pw!=SOMG_W||ph!=SOMG_H||
           !somg_draw(out->body+out->len1,out->len2,mem,0x4000u,&pw,&ph)){out->st.encode_fails++;continue;}
        int same=1;
        for(unsigned i=0;i<SOMG_CELLS&&same;i++)
            same=mem[(i/SOMG_W)*128u+i%SOMG_W]==out->layer[0][i]&&mem[0x4000u+(i/SOMG_W)*128u+i%SOMG_W]==out->layer[1][i];
        if(!same){out->st.encode_fails++;continue;}
        ok=1;
    }
    if(ok){
        const SomgPlan *p=&out->plan;
        /* records: the camp (general first: the game fills its slots in
         * record order), then the wildlife (Rabite 0x00, as map 129's) */
        for(unsigned k=0;k<4u;k++){
            uint8_t *r=out->records[out->nrec++];
            r[0]=0;r[1]=0x0F;r[2]=p->member[k][0];r[3]=p->member[k][1];r[4]=0x40;r[5]=camp_kind[k];r[6]=0x01;r[7]=0xC0;
        }
        for(unsigned k=0;k<2u;k++){
            uint8_t *r=out->records[out->nrec++];
            r[0]=0;r[1]=0x0F;r[2]=p->wild[k][0];r[3]=p->wild[k][1];r[4]=0x40;r[5]=0x00;r[6]=0x01;r[7]=0xC0;
        }
        uint32_t h=somg_fnv(2166136261u,out->body,out->len1+out->len2);
        for(unsigned k=0;k<out->nrec;k++)h=somg_fnv(h,out->records[k],8);
        out->hash=h;
    }
done:
    free(mem);free(dom);free(queue);free(queued);
    return ok;
}
static inline int somg_generate(const uint8_t *rom,size_t size,uint32_t seed,const uint8_t camp_kind[4],SomgRoom *out){
    SomgModel *m=somg_model_new(rom,size);
    if(!m){memset(out,0,sizeof(*out));out->seed=seed;out->why="no model";return 0;}
    const int ok=somg_generate_with(m,rom,seed,camp_kind,out);
    free(m);return ok;
}

/* ---- install into the ROM image ------------------------------------------ */
static inline int somg_blank(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)if(p[i]!=0xFFu)return 0;return 1;}
static inline int somg_zero(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)if(p[i])return 0;return 1;}
/* Where slot k (map SOMG_MAP+k) lives. */
static inline size_t somg_slot_pieces(unsigned k){return SOMG_PIECES_AT-0x1000u*k;}
static inline unsigned somg_slot_pid(unsigned k,unsigned layer){return SOMG_PID_L1-2u*k+layer;}
/* Why the ROM cannot take the region (NULL: it can): every slot's space must
 * be blank in the image as it comes, before any room is installed. */
static const char *somg_refusal(const uint8_t *rom,size_t size){
    if(size<0x400000u||!somg_turbo_banks(rom,size))return "not Turbo's piece banks";
    const size_t low=somg_slot_pieces(SOMG_SLOTS-1u);
    if(!somg_zero(rom+low,SOMG_PIECES_AT+SOMG_PIECES_LEN-low))return "piece space ED:D000-FFFF not blank";
    for(unsigned pid=0x388u;pid<1024u;pid++){         /* nothing of bank ED reaches it */
        const unsigned ptr=somg_w(rom,0x0D0004u+2u*pid);
        if(ptr!=0xFFFFu&&ptr>=(low&0xFFFFu))return "a piece of bank ED lies in the space";
    }
    if(!somg_blank(rom+somg_at(0xC8,SOMG_HEADER_AT),SOMG_HEADER_LEN)||
       !somg_blank(rom+somg_at(0xC8,SOMG_EVENTS_AT),SOMG_EVENTS_LEN)||
       !somg_blank(rom+somg_at(0xC8,SOMG_PLIST_AT),SOMG_PLIST_LEN))return "bank C8 space not blank";
    for(unsigned k=0;k<SOMG_SLOTS;k++)
        if(somg_w(rom,0x0D0004u+2u*somg_slot_pid(k,0))!=0xFFFFu||somg_w(rom,0x0D0004u+2u*somg_slot_pid(k,1))!=0xFFFFu)
            return "piece ids taken";
    for(unsigned map=0;map<511u;map++){           /* no piece list names them */
        unsigned p=somg_w(rom,somg_at(0xC8,0x5000u+2u*map));
        const unsigned end=somg_w(rom,somg_at(0xC8,0x5000u+2u*map+2u));
        while(p+5u<=end){
            if(rom[somg_at(0xC8,p)]>=0xFEu)p++;
            const uint8_t *r=rom+somg_at(0xC8,p);
            const unsigned pid=r[2]|(r[3]&1u)<<8|(r[4]&1u)<<9;
            if(pid>=somg_slot_pid(SOMG_SLOTS-1u,0)&&pid<=SOMG_PID_L2)return "piece ids referenced";
            p+=5;
        }
    }
    const unsigned tables[3]={0x7000u,0x5000u,0x4000u};
    for(unsigned t=0;t<3u;t++){
        const unsigned empty=somg_w(rom,somg_at(0xC8,tables[t]+2u*(SOMG_MAP-1u)));
        for(unsigned n=SOMG_MAP;n<=SOMG_MAP+SOMG_SLOTS+1u;n++)
            if(somg_w(rom,somg_at(0xC8,tables[t]+2u*n))!=empty)return "map id not free";
    }
    for(unsigned n=0;n<0x400u;n++){
        const unsigned target=somg_w(rom,somg_at(0xC8,0x3000u+4u*n))&0x1FFu;
        if(target>=SOMG_MAP&&target<=SOMG_MAP+SOMG_SLOTS)return "a transition targets the map id";
    }
    const size_t ex=somg_at(0xC8,0x3000u+4u*SOMG_EXIT_TRANSITION);
    if((somg_w(rom,ex)&0x1FFu)!=128u)return "exit transition changed";
    const size_t ar=somg_at(0xC8,0x3000u+4u*SOMG_ARRIVAL);
    if((somg_w(rom,ar)&0x1FFu)!=SOMG_TEMPLATE)return "arrival transition changed";
    return NULL;
}
/* Writes room `r` into slot k (map SOMG_MAP+k). Its exit markers run
 * transition `exit_tr`: SOMG_EXIT_TRANSITION (back to map 128) for the last
 * room, SOMG_ARRIVAL (the arrival into map 129, which the proxy turns to the
 * next slot) for the others. The caller checked somg_refusal on the image as
 * it came; later installs overwrite only this slot's own space. */
static int somg_install_slot(uint8_t *rom,size_t size,const SomgRoom *r,unsigned k,unsigned exit_tr){
    if(k>=SOMG_SLOTS||size<0x400000u||r->len1+r->len2>SOMG_PIECES_LEN||r->nrec!=SOMG_RECORDS)return 0;
    const uint8_t *th=somg_header(rom,SOMG_TEMPLATE);
    if(!th)return 0;
    /* pieces and their ids */
    const size_t at=somg_slot_pieces(k);
    memset(rom+at,0,SOMG_PIECES_LEN);
    memcpy(rom+at,r->body,r->len1+r->len2);
    somg_put(rom,0x0D0004u+2u*somg_slot_pid(k,0),at&0xFFFFu);
    somg_put(rom,0x0D0004u+2u*somg_slot_pid(k,1),(at+r->len1)&0xFFFFu);
    /* piece list: one piece per layer at (0,0), flag 0 range 0-15 */
    uint8_t *pl=rom+somg_at(0xC8,SOMG_PLIST_AT+SOMG_PLIST_SLOT*k);
    for(unsigned l=0;l<2u;l++){
        const unsigned pid=somg_slot_pid(k,l);
        uint8_t *e=pl+6u*l;
        e[0]=l?0xFFu:0xFEu;e[1]=0;e[2]=0x0F;e[3]=(uint8_t)pid;
        e[4]=(uint8_t)((pid>>8)&1u);e[5]=(uint8_t)((pid>>9)&1u);
    }
    /* header: the template's look, no entry event; then the records */
    uint8_t *h=rom+somg_at(0xC8,SOMG_HEADER_AT+SOMG_HEADER_SLOT*k);
    memcpy(h,th,8);h[3]&=(uint8_t)~4u;
    for(unsigned j=0;j<r->nrec;j++)memcpy(h+8u+8u*j,r->records[j],8);
    /* events: both exit markers run the exit transition; the rest of the
     * list (never indexed: there are two markers) the same */
    uint8_t *ev=rom+somg_at(0xC8,SOMG_EVENTS_AT+SOMG_EVENTS_SLOT*k);
    for(unsigned j=0;j<SOMG_EVENTS;j++)somg_put(ev,2u*j,0x800u+exit_tr);
    /* map tables: entry m starts the slot, entry m+1 ends it (and starts the
     * next slot, which is packed right after) */
    const unsigned start[3]={SOMG_HEADER_AT+SOMG_HEADER_SLOT*k,SOMG_PLIST_AT+SOMG_PLIST_SLOT*k,SOMG_EVENTS_AT+SOMG_EVENTS_SLOT*k},
                   len[3]={SOMG_HEADER_SLOT,SOMG_PLIST_SLOT,SOMG_EVENTS_SLOT};
    const unsigned tables[3]={0x7000u,0x5000u,0x4000u};
    for(unsigned t=0;t<3u;t++){
        somg_put(rom,somg_at(0xC8,tables[t]+2u*(SOMG_MAP+k)),start[t]);
        somg_put(rom,somg_at(0xC8,tables[t]+2u*(SOMG_MAP+k+1u)),start[t]+len[t]);
    }
    return 1;
}
/* The single room of the first version: slot 0, back to map 128. */
static inline int somg_install(uint8_t *rom,size_t size,const SomgRoom *r){
    if(somg_refusal(rom,size))return 0;
    return somg_install_slot(rom,size,r,0,SOMG_EXIT_TRANSITION);
}
/* 1 when map SOMG_MAP+k of `rom` decodes to room r exactly. */
static inline int somg_slot_holds(const uint8_t *rom,size_t size,unsigned k,const SomgRoom *r,uint8_t *mem){
    unsigned w1,h1,w2,h2;
    int same=somg_decode_map(rom,size,SOMG_MAP+k,mem,&w1,&h1,&w2,&h2)&&w1==SOMG_W&&h1==SOMG_H&&w2==SOMG_W&&h2==SOMG_H;
    for(unsigned i=0;i<SOMG_CELLS&&same;i++)
        same=mem[(i/SOMG_W)*128u+i%SOMG_W]==r->layer[0][i]&&mem[0x4000u+(i/SOMG_W)*128u+i%SOMG_W]==r->layer[1][i];
    return same;
}
/* An ASCII picture of the room ('#' blocking, '.' walkable, 'X' exit,
 * 'E' entrance, 'C' camp, 'I' item, 'w' wildlife, '*' route). */
static inline void somg_ascii(const SomgRoom *r,char *out,size_t cap){
    const uint8_t *cls=r->cls;
    size_t o=0;
    for(unsigned y=0;y<SOMG_H&&o+SOMG_W+2u<=cap;y++){
        for(unsigned x=0;x<SOMG_W;x++){
            const unsigned i=y*SOMG_W+x;
            char c=cls[i]==SOMG_CLS_WALK?'.':cls[i]==SOMG_CLS_TRIGGER?'X':'#';
            for(unsigned k=0;k<r->plan.route_len;k++)if(r->plan.route[k][0]==x&&r->plan.route[k][1]==y)c='*';
            for(unsigned k=0;k<2u;k++)if(r->plan.wild[k][0]==x&&r->plan.wild[k][1]==y)c='w';
            for(unsigned k=0;k<4u;k++)if(r->plan.member[k][0]==x&&r->plan.member[k][1]==y)c=k?'c':'C';
            if(r->plan.item_x==x&&r->plan.item_y==y)c='I';
            if(r->plan.ent_x==x&&r->plan.ent_y==y)c='E';
            out[o++]=c;
        }
        out[o++]='\n';
    }
    out[o]=0;
}
#endif
