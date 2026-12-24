#ifndef FLXTR_SOM_LIGHT_H
#define FLXTR_SOM_LIGHT_H
/* Dynamic lighting (player, 2026-12-01: "we should add lighting at this
 * point"; chosen: dynamic light sources). A dark map is dimmed to its
 * ambient level and lit back up around light sources: each hero carries a
 * lantern, mage bolts glow in their element's colour, Kage Bunshin blasts
 * and the Reaper's strike flash. On ordinary maps only the effects glow.
 *
 * Cost on the Steam Link's single A9 core: gains are computed only at the
 * corners of SOM_LIGHT_CELL px cells (33 x 29 for 256 x 224) and blended
 * across each cell, and a cell whose four corners are all unlit (gain 1.0)
 * is skipped, so a bright map with one bolt touches only the bolt's cells.
 * Runs on the world picture before the camera scales it; the party HUD and
 * native text are composed on top afterwards, so they are never dimmed. */
#include <stddef.h>
#include <stdint.h>
#if defined(__ARM_NEON) && !defined(SOM_LIGHT_NO_NEON)
#include <arm_neon.h>
#define SOM_LIGHT_NEON 1
#endif

#define SOM_LIGHT_ONE 256u          /* gain 1.0 */
#define SOM_LIGHT_MAX_GAIN 448u     /* 1.75: a hot core, not a white-out */
#define SOM_LIGHT_CELL 8u           /* base px per light-map cell */
#define SOM_LIGHT_GW 33u            /* corners across 256 px */
#define SOM_LIGHT_GH 29u            /* corners down 224 px */
#define SOM_LIGHT_MAX 16u
#define SOM_LIGHT_FADE 8u           /* ambient change per frame on map change */

typedef struct {
    int x, y, radius;               /* base screen px */
    unsigned r, g, b;               /* added gain at the centre, SOM_LIGHT_ONE = +1.0 */
} SomLight;

/* A lantern's beam: from (x, y) along one of the four ways, `range` px long,
 * 8 px wide at the lamp and 2/3 px wider on each side with every px. reach[]
 * is how far it gets in each part of the fan before a wall, left to right. */
#define SOM_LIGHT_BEAMS 4u
#define SOM_LIGHT_RAYS 9u
typedef struct {int x,y,dx,dy,range;unsigned r,g,b;int16_t reach[SOM_LIGHT_RAYS];} SomBeam;
static inline int som_beam_wide(int ahead){return 8+ahead*2/3;}

#define SOM_LIGHT_SHADES 4u
typedef struct {
    SomLight light[SOM_LIGHT_MAX];
    unsigned count;
    SomLight shade[SOM_LIGHT_SHADES];   /* r = 0-256: light swallowed at the centre */
    unsigned shades;
    unsigned ambient;               /* gain of unlit pixels now (fades) */
    unsigned target;                /* the map's ambient */
    uint16_t gain[3][SOM_LIGHT_GH][SOM_LIGHT_GW];
    SomBeam beam[SOM_LIGHT_BEAMS];unsigned beams;
} SomLightScene;

static inline void som_light_begin(SomLightScene *s){s->count=0;s->shades=0;s->beams=0;}

/* A pool of darkness (cast darkness, som_stealth.h): multiplies the light
 * down after every light is added, so lanterns inside it are swallowed too. */
static inline void som_light_shade(SomLightScene *s,int x,int y,int radius,unsigned depth){
    if(s->shades>=SOM_LIGHT_SHADES||radius<=0||!depth)return;
    if(x<-radius||y<-radius||x>256+radius||y>224+radius)return;
    SomLight *l=&s->shade[s->shades++];
    l->x=x;l->y=y;l->radius=radius;l->r=depth>256u?256u:depth;l->g=l->b=0;
}

static inline void som_light_add(SomLightScene *s,int x,int y,int radius,
                                 unsigned r,unsigned g,unsigned b){
    if(s->count>=SOM_LIGHT_MAX||radius<=0)return;
    if(x<-radius||y<-radius||x>256+radius||y>224+radius)return;
    SomLight *l=&s->light[s->count++];
    l->x=x;l->y=y;l->radius=radius;l->r=r;l->g=g;l->b=b;
}
static inline SomBeam *som_light_beam(SomLightScene *s,int x,int y,int dx,int dy,int range,unsigned r,unsigned g,unsigned b){
    if(s->beams>=SOM_LIGHT_BEAMS||range<=0)return NULL;
    SomBeam *n=&s->beam[s->beams++];
    n->x=x;n->y=y;n->dx=dx;n->dy=dy;n->range=range;n->r=r;n->g=g;n->b=b;
    for(unsigned k=0;k<SOM_LIGHT_RAYS;k++)n->reach[k]=(int16_t)range;
    return n;
}

/* Darkness 0-90 % of a map -> its ambient gain. */
static inline unsigned som_light_ambient_for(unsigned percent){
    if(percent>90u)percent=90u;
    return SOM_LIGHT_ONE-percent*SOM_LIGHT_ONE/100u;
}

/* Moves the ambient toward the target; 1 when anything would change pixels. */
static inline int som_light_step(SomLightScene *s){
    if(s->ambient<s->target)
        s->ambient=s->target-s->ambient>SOM_LIGHT_FADE?s->ambient+SOM_LIGHT_FADE:s->target;
    else if(s->ambient>s->target)
        s->ambient=s->ambient-s->target>SOM_LIGHT_FADE?s->ambient-SOM_LIGHT_FADE:s->target;
    return s->ambient!=SOM_LIGHT_ONE||s->count!=0||s->shades!=0;
}

/* Fills the corner gains. Falloff (1 - d^2/r^2)^2: soft, no visible rim. */
static inline void som_light_build(SomLightScene *s){
    const uint16_t a=(uint16_t)s->ambient;
    for(unsigned c=0;c<3u;c++)for(unsigned y=0;y<SOM_LIGHT_GH;y++)for(unsigned x=0;x<SOM_LIGHT_GW;x++)
        s->gain[c][y][x]=a;
    for(unsigned i=0;i<s->count;i++){
        const SomLight *l=&s->light[i];
        const int r2=l->radius*l->radius;
        int x0=(l->x-l->radius)/(int)SOM_LIGHT_CELL,x1=(l->x+l->radius)/(int)SOM_LIGHT_CELL+1;
        int y0=(l->y-l->radius)/(int)SOM_LIGHT_CELL,y1=(l->y+l->radius)/(int)SOM_LIGHT_CELL+1;
        if(x0<0)x0=0;
        if(y0<0)y0=0;
        if(x1>(int)SOM_LIGHT_GW-1)x1=(int)SOM_LIGHT_GW-1;
        if(y1>(int)SOM_LIGHT_GH-1)y1=(int)SOM_LIGHT_GH-1;
        for(int gy=y0;gy<=y1;gy++)for(int gx=x0;gx<=x1;gx++){
            const int dx=gx*(int)SOM_LIGHT_CELL-l->x,dy=gy*(int)SOM_LIGHT_CELL-l->y;
            const int d2=dx*dx+dy*dy;
            if(d2>=r2)continue;
            const unsigned f=(unsigned)(((r2-d2)*256)/r2);       /* 0..256 */
            const unsigned w=f*f>>8;
            const unsigned add[3]={l->r*w>>8,l->g*w>>8,l->b*w>>8};
            for(unsigned c=0;c<3u;c++){
                unsigned v=s->gain[c][gy][gx]+add[c];
                s->gain[c][gy][gx]=(uint16_t)(v>SOM_LIGHT_MAX_GAIN?SOM_LIGHT_MAX_GAIN:v);
            }
        }
    }
    for(unsigned i=0;i<s->beams;i++){
        const SomBeam *b=&s->beam[i];
        const int most=som_beam_wide(b->range)+(int)SOM_LIGHT_CELL,cell=(int)SOM_LIGHT_CELL;
        const int ex=b->x+b->dx*b->range,ey=b->y+b->dy*b->range,sx=b->dx?0:most,sy=b->dx?most:0;
        int x0=((b->x<ex?b->x:ex)-sx)/cell,x1=((b->x>ex?b->x:ex)+sx)/cell+1,y0=((b->y<ey?b->y:ey)-sy)/cell,y1=((b->y>ey?b->y:ey)+sy)/cell+1;
        if(b->range<=0)continue;
        if(x0<0)x0=0;
        if(y0<0)y0=0;
        if(x1>(int)SOM_LIGHT_GW-1)x1=(int)SOM_LIGHT_GW-1;
        if(y1>(int)SOM_LIGHT_GH-1)y1=(int)SOM_LIGHT_GH-1;
        for(int gy=y0;gy<=y1;gy++)for(int gx=x0;gx<=x1;gx++){
            const int px=gx*cell-b->x,py=gy*cell-b->y,ahead=px*b->dx+py*b->dy,across=px*b->dy+py*b->dx;
            if(ahead<0||ahead>=b->range+cell)continue;
            const int wide=som_beam_wide(ahead);
            if(across<=-wide||across>=wide)continue;
            /* the fan's part this corner lies in, and how far it is lit there */
            const int part=(across+wide)*(int)(SOM_LIGHT_RAYS-1u)*16/(2*wide),k=part>>4,f=part&15;
            const int reach=(b->reach[k]*(16-f)+b->reach[k+1<(int)SOM_LIGHT_RAYS?k+1:k]*f)/16+cell;
            if(ahead>=reach)continue;
            unsigned w=(unsigned)(256-across*across*256/(wide*wide));                 /* soft at the sides, */
            w=w*2u>256u?256u:w*2u;
            w=w*(unsigned)(256-ahead*112/(b->range+cell))>>8;                         /* a little weaker far off, */
            if(reach-ahead<2*cell)w=w*(unsigned)(reach-ahead)/(unsigned)(2*cell);     /* gone at the end or the wall */
            const unsigned add[3]={b->r*w>>8,b->g*w>>8,b->b*w>>8};
            for(unsigned c=0;c<3u;c++){
                const unsigned v=s->gain[c][gy][gx]+add[c];
                s->gain[c][gy][gx]=(uint16_t)(v>SOM_LIGHT_MAX_GAIN?SOM_LIGHT_MAX_GAIN:v);
            }
        }
    }
    for(unsigned i=0;i<s->shades;i++){
        const SomLight *l=&s->shade[i];
        const int r2=l->radius*l->radius;
        int x0=(l->x-l->radius)/(int)SOM_LIGHT_CELL,x1=(l->x+l->radius)/(int)SOM_LIGHT_CELL+1;
        int y0=(l->y-l->radius)/(int)SOM_LIGHT_CELL,y1=(l->y+l->radius)/(int)SOM_LIGHT_CELL+1;
        if(x0<0)x0=0;
        if(y0<0)y0=0;
        if(x1>(int)SOM_LIGHT_GW-1)x1=(int)SOM_LIGHT_GW-1;
        if(y1>(int)SOM_LIGHT_GH-1)y1=(int)SOM_LIGHT_GH-1;
        for(int gy=y0;gy<=y1;gy++)for(int gx=x0;gx<=x1;gx++){
            const int dx=gx*(int)SOM_LIGHT_CELL-l->x,dy=gy*(int)SOM_LIGHT_CELL-l->y;
            const int d2=dx*dx+dy*dy;
            if(d2>=r2)continue;
            /* flat core to half the radius, then a soft rim */
            const unsigned w=d2*4<r2?256u:(unsigned)(((r2-d2)*256)/(r2-r2/4));
            const unsigned keep=256u-(l->r*(w>256u?256u:w)>>8);
            for(unsigned c=0;c<3u;c++)s->gain[c][gy][gx]=(uint16_t)(s->gain[c][gy][gx]*keep>>8);
        }
    }
}

static inline int som_light_cell_plain(const SomLightScene *s,unsigned cx,unsigned cy){
    for(unsigned c=0;c<3u;c++)
        if(s->gain[c][cy][cx]!=SOM_LIGHT_ONE||s->gain[c][cy][cx+1]!=SOM_LIGHT_ONE||
           s->gain[c][cy+1][cx]!=SOM_LIGHT_ONE||s->gain[c][cy+1][cx+1]!=SOM_LIGHT_ONE)return 0;
    return 1;
}

#define SOM_LIGHT_SCALE(v,g,max) do{unsigned t_=((unsigned)(v)*(g))>>8;(v)=t_>(max)?(max):t_;}while(0)
#define SOM_LIGHT_FRAC 5u            /* gains stepped in 1/32 units inside a cell */

/* Lights a width x height frame (256 x 224, or 512 x 448 at scale 2) in
 * place. format: libretro 0 = 0RGB1555, 1 = XRGB8888, 2 = RGB565.
 *
 * Inside a cell each pixel column's gain starts at the top edge and steps
 * down by a fixed amount per row (one add), the same integers on NEON and
 * in C. Measured on the Steam Link (2026-12-01): divisions per cell row
 * made a dark frame 4.3 ms; touching the frame at all costs ~0.9 ms. */
#if defined(__GNUC__) && !defined(__clang__)
__attribute__((optimize("O2")))
#endif
static inline void som_light_apply(const SomLightScene *s,uint8_t *pixels,unsigned width,
                                   unsigned height,size_t pitch,int format){
    const unsigned scale=width>=512u?2u:1u,cell=SOM_LIGHT_CELL*scale,shift=scale==2u?4u:3u;
    const int unit=(int)(1u<<SOM_LIGHT_FRAC)>>shift;      /* 4 (8 px cells) or 2 (16 px) */
    const unsigned cw=width/cell,ch=height/cell;
    if(cw>SOM_LIGHT_GW-1u||ch>SOM_LIGHT_GH-1u||!cw||!ch)return;
    for(unsigned cy=0;cy<ch;cy++)for(unsigned cx=0;cx<cw;cx++){
        if(som_light_cell_plain(s,cx,cy))continue;
        /* per channel and column: top gain and per-row step, in 1/32 */
        int16_t top[3][16],down[3][16];
        for(unsigned c=0;c<3u;c++){
            const int tl=s->gain[c][cy][cx],tr=s->gain[c][cy][cx+1];
            const int bl=s->gain[c][cy+1][cx],br=s->gain[c][cy+1][cx+1];
            for(unsigned i=0;i<cell;i++){
                const int t=(tl<<SOM_LIGHT_FRAC)+(tr-tl)*(int)i*unit;
                const int b=(bl<<SOM_LIGHT_FRAC)+(br-bl)*(int)i*unit;
                top[c][i]=(int16_t)t;down[c][i]=(int16_t)((b-t)>>shift);
            }
        }
        uint8_t *row0=pixels+(size_t)(cy*cell)*pitch;
#ifdef SOM_LIGHT_NEON
        if(format==2||format==0){
            const uint16x8_t gmask=vdupq_n_u16(format==2?63u:31u),five=vdupq_n_u16(31u);
            for(unsigned k=0;k<cell;k+=8u){
                int16x8_t gr=vld1q_s16(&top[0][k]),gg=vld1q_s16(&top[1][k]),gb=vld1q_s16(&top[2][k]);
                const int16x8_t dr=vld1q_s16(&down[0][k]),dg=vld1q_s16(&down[1][k]),db=vld1q_s16(&down[2][k]);
                for(unsigned py=0;py<cell;py++){
                    uint16_t *p=(uint16_t*)(void*)(row0+(size_t)py*pitch)+cx*cell+k;
                    const uint16x8_t v=vld1q_u16(p);
                    uint16x8_t r,g2,b=vandq_u16(v,five);
                    if(format==2){r=vshrq_n_u16(v,11);g2=vandq_u16(vshrq_n_u16(v,5),gmask);}
                    else{r=vandq_u16(vshrq_n_u16(v,10),five);g2=vandq_u16(vshrq_n_u16(v,5),gmask);}
                    r=vminq_u16(vshrq_n_u16(vmulq_u16(r,vshrq_n_u16(vreinterpretq_u16_s16(gr),SOM_LIGHT_FRAC)),8),five);
                    g2=vminq_u16(vshrq_n_u16(vmulq_u16(g2,vshrq_n_u16(vreinterpretq_u16_s16(gg),SOM_LIGHT_FRAC)),8),gmask);
                    b=vminq_u16(vshrq_n_u16(vmulq_u16(b,vshrq_n_u16(vreinterpretq_u16_s16(gb),SOM_LIGHT_FRAC)),8),five);
                    vst1q_u16(p,format==2?
                        vorrq_u16(vorrq_u16(vshlq_n_u16(r,11),vshlq_n_u16(g2,5)),b):
                        vorrq_u16(vorrq_u16(vshlq_n_u16(r,10),vshlq_n_u16(g2,5)),b));
                    gr=vaddq_s16(gr,dr);gg=vaddq_s16(gg,dg);gb=vaddq_s16(gb,db);
                }
            }
            continue;
        }
#endif
        for(unsigned py=0;py<cell;py++){
            uint8_t *line=row0+(size_t)py*pitch;
            for(unsigned i=0;i<cell;i++){
                const unsigned x=cx*cell+i;
                const unsigned g0=(uint16_t)top[0][i]>>SOM_LIGHT_FRAC,g1=(uint16_t)top[1][i]>>SOM_LIGHT_FRAC,
                               g2=(uint16_t)top[2][i]>>SOM_LIGHT_FRAC;
                if(format==2){
                    uint16_t *p=(uint16_t*)(void*)line+x;
                    unsigned v=*p,r=v>>11,gg=(v>>5)&63u,b=v&31u;
                    SOM_LIGHT_SCALE(r,g0,31u);SOM_LIGHT_SCALE(gg,g1,63u);SOM_LIGHT_SCALE(b,g2,31u);
                    *p=(uint16_t)(r<<11|gg<<5|b);
                }else if(format==0){
                    uint16_t *p=(uint16_t*)(void*)line+x;
                    unsigned v=*p,r=(v>>10)&31u,gg=(v>>5)&31u,b=v&31u;
                    SOM_LIGHT_SCALE(r,g0,31u);SOM_LIGHT_SCALE(gg,g1,31u);SOM_LIGHT_SCALE(b,g2,31u);
                    *p=(uint16_t)(r<<10|gg<<5|b);
                }else if(format==1){
                    uint32_t *p=(uint32_t*)(void*)line+x;
                    unsigned v=*p,r=(v>>16)&255u,gg=(v>>8)&255u,b=v&255u;
                    SOM_LIGHT_SCALE(r,g0,255u);SOM_LIGHT_SCALE(gg,g1,255u);SOM_LIGHT_SCALE(b,g2,255u);
                    *p=r<<16|gg<<8|b;
                }
                top[0][i]=(int16_t)(top[0][i]+down[0][i]);top[1][i]=(int16_t)(top[1][i]+down[1][i]);
                top[2][i]=(int16_t)(top[2][i]+down[2][i]);
            }
        }
    }
}

/* Per-map darkness, "map percent" per line (# comments). Returns the count. */
#define SOM_LIGHT_MAPS 64u
typedef struct {
    unsigned map[SOM_LIGHT_MAPS],percent[SOM_LIGHT_MAPS],count;
} SomLightMaps;

static inline unsigned som_light_map_percent(const SomLightMaps *m,unsigned map){
    for(unsigned i=0;i<m->count;i++)if(m->map[i]==map)return m->percent[i];
    return 0u;
}

/* 0 is kept as an entry: it overrides a built-in dark map. */
static inline void som_light_map_set(SomLightMaps *m,unsigned map,unsigned percent){
    if(percent>90u)percent=90u;
    for(unsigned i=0;i<m->count;i++)if(m->map[i]==map){m->percent[i]=percent;return;}
    if(m->count<SOM_LIGHT_MAPS){m->map[m->count]=map;m->percent[m->count++]=percent;}
}

/* Built-in dark maps, from the ROM's door table (Turbo, 2026-12-01; the
 * decomp names no maps). Gaia's Navel: entrance cave 73, caves 284-286,
 * 288, 289, 291; the dwarf village 287 and its houses 292-297 (Watts'
 * forge 294); Tropicallo's room 290, reached from the elder's house. A
 * line in the maps file overrides any of these. */
static const uint16_t som_light_builtin[][2]={
    {73,65},{284,65},{285,65},{286,65},{288,65},{289,65},{291,65},
    {287,45},{290,55},{292,35},{293,35},{294,35},{295,35},{296,35},{297,35},
};
static inline void som_light_maps_builtin(SomLightMaps *m){
    for(unsigned i=0;i<sizeof(som_light_builtin)/sizeof(som_light_builtin[0]);i++)
        som_light_map_set(m,som_light_builtin[i][0],som_light_builtin[i][1]);
}
#endif
