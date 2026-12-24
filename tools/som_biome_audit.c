/* Audit of the game's own maps for the biome registry (src/som_biome.h).
 *
 *   som-biome-audit ROM tsv [TRIES]   one line per map: tile set, graphics, palette, size,
 *                                     walkable share, largest connected floor, monsters,
 *                                     people, and how many of TRIES towns the generator made
 *   som-biome-audit ROM sheet OUT.png MAP...   pictures of maps, eight in a row
 *   som-biome-audit ROM towns OUT.png MAP...   what the generator makes from each
 *   som-biome-audit ROM rooms OUT.png MAP...   the same, planned as an indoor place
 *   som-biome-audit ROM lands OUT.png SEED [LAND...]   every land as the game shows it, with its own
 *                                     light, larger: a village for each open land, then explored
 *
 * Everything is read from the player's own ROM. The pictures are for looking
 * at while choosing samples: they hold the game's art and are never shipped. */
#include <stdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/som_biome.h"

static uint8_t file[0x400200],mem[0x10000];
static const uint8_t *rom;static size_t size;

/* Graphics characters as colour indexes 0..15 ($CC:E27E; see somg_char_ink). */
static unsigned chars;                   /* how many the set holds */
static void chars_of(unsigned hdr0,uint8_t px[SOMG_CHARS][64]){
    const unsigned set=hdr0&0x3Fu,from=somg_w(rom,0xCE27Eu+2u*set),to=somg_w(rom,0xCE280u+2u*set);
    unsigned n=0;memset(px,0,SOMG_CHARS*64u);chars=SOMG_CHARS;
    for(unsigned at=from;at+2u<to;at+=3u){
        const uint8_t *r=rom+0xC0000u+at;const unsigned word=(unsigned)(r[0]|r[1]<<8),mode=word>>13,tile=word&0x1FFFu;
        const unsigned pool=mode<4u?0u:mode<6u?1u:mode==6u?2u:3u,unit=pool==0u?16u:pool==1u?24u:pool==2u?32u:64u;
        const uint8_t *q=rom+0xCE270u+3u*pool;
        const size_t base=(size_t)(q[0]|q[1]<<8|(q[2]&0x3F)<<16)+(size_t)tile*unit;
        const unsigned chars=(r[2]+1u)*(pool==3u?2u:1u),step=pool==3u?32u:unit;
        for(unsigned c=0;c<chars&&n<SOMG_CHARS;c++,n++){
            const uint8_t *g=rom+base+(size_t)c*step;if(base+(size_t)(c+1u)*step>size)return;
            for(unsigned y=0;y<8u;y++){
                const uint8_t p2=pool==0u?(mode&2u?0xFF:0):pool==1u?g[16u+y]:g[16u+2u*y];
                const uint8_t p3=pool<2u?(mode&1u?0xFF:0):g[17u+2u*y];
                for(unsigned x=0;x<8u;x++){const unsigned b=7u-x;
                    px[n][y*8u+x]=(uint8_t)((g[2u*y]>>b&1)|(g[2u*y+1u]>>b&1)<<1|(p2>>b&1)<<2|(p3>>b&1)<<3);}
            }
        }
    }
    chars=n;
}
static uint32_t rgb(unsigned c){return (c&31u)*255u/31u<<16|(c>>5&31u)*255u/31u<<8|(c>>10&31u)*255u/31u;}
static unsigned CELL=180,ACROSS=8,SEED=1;
static void label(uint8_t *im,unsigned w,unsigned x,unsigned y,unsigned v){  /* digits, 3x5 doubled */
    static const uint16_t f[10]={0x7B6F,0x2C97,0x73E7,0x73CF,0x5BC9,0x79CF,0x79EF,0x7249,0x7BEF,0x7BCF};
    char s[8];snprintf(s,sizeof(s),"%u",v);
    for(unsigned i=0;s[i];i++)for(unsigned r=0;r<5u;r++)for(unsigned c=0;c<3u;c++)if(f[s[i]-'0']>>(14u-(r*3u+c))&1u)
        for(unsigned k=0;k<4u;k++){uint8_t *p=im+3u*((y+r*2u+k/2u)*w+x+i*8u+c*2u+k%2u);p[0]=255;p[1]=255;p[2]=0;}
}
static int made;                         /* draw what is generated from the map, not the map */
static uint8_t lit[SBIO_PALETTE_LEN];
static void picture(const char *arg,uint8_t *im,unsigned W,unsigned ox,unsigned oy){
    uint16_t from[8];unsigned nf=0;                /* "271+270": learn from both */
    for(const char *a=arg;a&&nf<8u;a=strchr(a,'+'),a=a?a+1:NULL)from[nf++]=(uint16_t)atoi(a);
    unsigned land=SBIO_NONE;const int run=made==3&&arg[0]=='+';     /* "+swamp": the land with rooms to explore */
    if(made==3){land=sbio_find(arg+run);if(land==SBIO_NONE)return;from[0]=som_biomes[land].sample[0];}
    const unsigned map=from[0];int own=0;
    static uint8_t px[SOMG_CHARS][64];static uint16_t w1t[768],w2t[768];
    const uint8_t *h=somg_header(rom,map);unsigned w1,h1,w2,h2;
    label(im,W,ox+2u,oy,map);
    if(!h||!somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2)||!somg_tile_words(rom,size,h[2],w1t,w2t))return;
    if(made){
        SntResident r[SNT_MAX]={{0}};static SntTown t;SntReport rep;memset(&rep,0,sizeof(rep));int ok=0;
        for(unsigned i=0;i<4u&&!ok;i++)ok=made==3?sbio_make(rom,size,land,map,run?5u:0u,r,6u,SEED+i*977u,&t,&rep):made==2?snt_generate_rooms(rom,size,from,nf,r,6u,SEED+i*977u,5u,1,&t,&rep):snt_generate_report(rom,size,map,r,6u,SEED+i*977u,&t,&rep);
        if(!ok)return;
        label(im,W,ox+60u,oy,made==2?rep.rooms:rep.stage);memset(mem,0,sizeof(mem));w1=w2=SOMG_W;h1=SOMG_H;h=t.hdr;
        if(made==3){sbio_dress(t.hdr,rom,land);own=sbio_light(t.hdr,rom,land,lit);somg_tile_words(rom,size,h[2],w1t,w2t);}
        for(unsigned i=0;i<SOMG_CELLS;i++)for(unsigned l=0;l<2u;l++)mem[l*0x4000u+i/SOMG_W*128u+i%SOMG_W]=t.layer[l][i];
    }
    chars_of(h[0],px);
    const size_t pal=0xC8000u+210u*(h[1]&0x7Fu),back=somg_at(0xC8,0x0100u+9u*(h[5]&0x3Fu)+7u);
    const unsigned pw=w1*16u,ph=h1*16u,big=pw>ph?pw:ph,room=CELL-14u;
    const unsigned tw=pw*room/big,th=ph*room/big;
    for(unsigned y=0;y<th;y++)for(unsigned x=0;x<tw;x++){
        unsigned sum[3]={0};
        for(unsigned s=0;s<9u;s++){            /* nine points of the source under each pixel */
            const unsigned sx=(x*3u+s%3u)*pw/(tw*3u),sy=(y*3u+s/3u)*ph/(th*3u);uint32_t col=rgb(somg_w(rom,back));
            for(unsigned pass=0;pass<4u;pass++){
                const unsigned layer2=!(pass&1u);if(layer2&&!w2)continue;
                const unsigned t=mem[(layer2?0x4000u:0u)+(sy/16u)*128u+sx/16u];
                const unsigned e=(layer2?w2t:w1t)[4u*t+(sy>>3&1u)*2u+(sx>>3&1u)];
                if((e>>13&1u)!=pass/2u)continue;
                const unsigned cx=e&0x4000u?7u-(sx&7u):sx&7u,cy=e&0x8000u?7u-(sy&7u):sy&7u,ci=px[e&0x3FFu][cy*8u+cx],row=e>>10&7u;
                if((e&0x3FFu)>=chars&&(e&0x3FFu)<1020u)col=((sx^sy)&4u)?0xFF60C0u:0xF0E040u;      /* moving tiles (flowers, water): not in the set */
                if(ci&&row)col=rgb(own?somg_w(lit,2u*((row-1u)*15u+ci-1u)):somg_w(rom,pal+2u*((row-1u)*15u+ci-1u)));
            }
            sum[0]+=col>>16;sum[1]+=col>>8&255u;sum[2]+=col&255u;
        }
        uint8_t *p=im+3u*((oy+12u+y)*W+ox+2u+x);for(unsigned k=0;k<3u;k++)p[k]=(uint8_t)(sum[k]/9u);
    }
}
static uint32_t crc_of(uint32_t c,const uint8_t *d,size_t n){
    c=~c;for(size_t i=0;i<n;i++){c^=d[i];for(unsigned k=0;k<8u;k++)c=c&1u?c>>1^0xEDB88320u:c>>1;}
    return ~c;
}
/* zlib stream of stored blocks: no compression, no library. */
static size_t stored(const uint8_t *d,size_t n,uint8_t *o){
    size_t k=0;uint32_t a=1,b=0;o[k++]=0x78;o[k++]=1;
    for(size_t i=0;i<n;i++){a=(a+d[i])%65521u;b=(b+a)%65521u;}
    for(size_t i=0;i<n;){const unsigned l=n-i>65535u?65535u:(unsigned)(n-i);
        o[k++]=i+l==n;o[k++]=(uint8_t)l;o[k++]=(uint8_t)(l>>8);o[k++]=(uint8_t)~l;o[k++]=(uint8_t)(~l>>8);memcpy(o+k,d+i,l);k+=l;i+=l;}
    o[k++]=(uint8_t)(b>>8);o[k++]=(uint8_t)b;o[k++]=(uint8_t)(a>>8);o[k++]=(uint8_t)a;return k;
}
static void chunk(FILE *f,const char *t,const uint8_t *d,uint32_t n){
    uint8_t b[4]={n>>24,n>>16,n>>8,n};fwrite(b,1,4,f);fwrite(t,1,4,f);if(n)fwrite(d,1,n,f);
    uint32_t c=crc_of(crc_of(0,(const uint8_t*)t,4),d,n);uint8_t e[4]={c>>24,c>>16,c>>8,c};fwrite(e,1,4,f);
}
static int sheet(const char *out,int n,char **maps){
    const unsigned W=ACROSS*CELL,H=((unsigned)n+ACROSS-1u)/ACROSS*CELL;uint8_t *im=calloc(W*H,3),*raw=malloc((W*3u+1u)*H);
    for(int i=0;i<n;i++)picture(maps[i],im,W,(unsigned)i%ACROSS*CELL,(unsigned)i/ACROSS*CELL);
    for(unsigned y=0;y<H;y++){raw[y*(W*3u+1u)]=0;memcpy(raw+y*(W*3u+1u)+1u,im+y*W*3u,W*3u);}
    const size_t len=(size_t)(W*3u+1u)*H;uint8_t *c=malloc(len+len/65535u*5u+16u);const size_t z=stored(raw,len,c);
    FILE *f=fopen(out,"wb");if(!f)return 1;
    fwrite("\x89PNG\r\n\x1a\n",1,8,f);uint8_t ih[13]={(uint8_t)(W>>24),(uint8_t)(W>>16),(uint8_t)(W>>8),(uint8_t)W,(uint8_t)(H>>24),(uint8_t)(H>>16),(uint8_t)(H>>8),(uint8_t)H,8,2,0,0,0};
    chunk(f,"IHDR",ih,13);chunk(f,"IDAT",c,(uint32_t)z);chunk(f,"IEND",NULL,0);fclose(f);return 0;
}
static void line(unsigned map,unsigned tries){
    const uint8_t *h=somg_header(rom,map);unsigned w1,h1,w2,h2;if(!h)return;
    const unsigned rec=(somg_w(rom,somg_at(0xC8,0x7000u+2u*map+2u))-somg_w(rom,somg_at(0xC8,0x7000u+2u*map))-8u)/8u;
    if(!somg_decode_map(rom,size,map,mem,&w1,&h1,&w2,&h2)){printf("%u\t%u\t%u\t%u\t-\n",map,h[2]&63u,h[0]&63u,h[1]&127u);return;}
    uint8_t a1[768],a2[768];somg_attributes(rom,h,a1,a2);
    static uint8_t walk[128*128];static uint16_t q[128*128];unsigned nw=0,best=0;
    memset(walk,0,sizeof(walk));
    for(unsigned y=0;y<h1&&y<128u;y++)for(unsigned x=0;x<w1&&x<128u;x++){
        const unsigned t1=mem[y*128u+x],t2=mem[0x4000u+y*128u+x];
        if(t1<192u&&t2<192u&&somg_class(a1,a2,t1,t2)==SOMG_CLS_WALK){walk[y*128u+x]=1;nw++;}
    }
    for(unsigned s=0;s<128u*128u;s++)if(walk[s]==1u){
        unsigned head=0,tail=0;q[tail++]=(uint16_t)s;walk[s]=2;
        while(head<tail){const unsigned c=q[head++],x=c%128u,y=c/128u;
            for(unsigned d=0;d<4u;d++){const unsigned nx=x+(unsigned)somg_dx[d],ny=y+(unsigned)somg_dy[d];
                if(nx<128u&&ny<128u&&walk[ny*128u+nx]==1u){walk[ny*128u+nx]=2;q[tail++]=(uint16_t)(ny*128u+nx);}}}
        if(tail>best)best=tail;
    }
    unsigned mon=0,npc=0;for(unsigned i=0;i<rec&&map<SOMG_MAP;i++){if(h[8u+8u*i+5u]<0x80u)mon++;else npc++;}
    unsigned good=0;const int fits=map<SOMG_MAP&&snt_sample_ok(rom,size,map,h[2],mem);
    if(fits)for(unsigned i=0;i<tries;i++){
        SntResident r[SNT_MAX]={{0}};static SntTown t;SntReport rep;memset(&rep,0,sizeof(rep));
        good+=snt_generate_quick(rom,size,map,r,5u,1u+i*977u,&t,&rep)!=0;}
    printf("%u\t%u\t%u\t%u\t%02X\t%u\t%u\t%u\t%u\t%u\t%u\t%d\t%u\n",map,h[2]&63u,h[0]&63u,h[1]&127u,h[2]&0xC0u,w1,h1,
           nw*100u/(w1*h1),best,mon,npc,fits,good);fflush(stdout);
}
int main(int c,char **v){
    FILE *f=c>2?fopen(v[1],"rb"):NULL;if(!f){fprintf(stderr,"usage: %s ROM tsv [TRIES] | ROM sheet|towns OUT.png MAP...\n",v[0]);return 2;}
    size_t n=fread(file,1,sizeof(file),f);fclose(f);if(n%0x8000u==512u){rom=file+512;n-=512u;}else rom=file;
    size=n;
    made=!strcmp(v[2],"towns")?1:!strcmp(v[2],"rooms")?2:0;
    if(made&&getenv("SEED")){SEED=(unsigned)atoi(getenv("SEED"));CELL=400;ACROSS=4;}      /* large, with other dice */
    if(c>4&&!strcmp(v[2],"lands")){
        static char name[2u*SBIO_COUNT][16];static char *all[2u*SBIO_COUNT];int k=0;
        made=3;CELL=400;ACROSS=4;SEED=(unsigned)atoi(v[4]);
        if(c>5)return sheet(v[3],c-5,v+5);
        for(unsigned run=0;run<2u;run++)for(unsigned i=0;i<SBIO_COUNT;i++)if(run||som_biomes[i].layout==SBIO_OPEN){
            snprintf(name[k],sizeof(name[k]),"%s%s",run?"+":"",som_biomes[i].name);all[k]=name[k];k++;}
        return sheet(v[3],k,all);
    }
    if(made||!strcmp(v[2],"sheet"))return c>4?sheet(v[3],c-4,v+4):2;
    if(strcmp(v[2],"tsv")){fprintf(stderr,"unknown command %s\n",v[2]);return 2;}
    const unsigned tries=c>3?(unsigned)atoi(v[3]):0u;
    printf("map\ttileset\tgraphics\tpalette\talt\tw\th\twalk%%\tconnected\tmonsters\tpeople\tfits\ttowns\n");fflush(stdout);
    int live=0;for(unsigned m=0;m<SOMG_MAP;m++){if(!somg_header(rom,m))continue;if(live>=12){wait(NULL);live--;}
        if(!fork()){alarm(20);line(m,tries);_exit(0);}live++;}
    while(wait(NULL)>0){}
    return 0;
}
