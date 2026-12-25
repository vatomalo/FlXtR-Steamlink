/* ManaRig calibration and regression tool (docs/SOM-ANATOMY-RIG.md).
 *
 *   som_anatomy_tool ROM som_heads.bin OUTDIR [--overrides FILE] [--old]
 *
 *   som_anatomy_tool ROM rigdb assets/som_rig/poses.txt src/som_rig_db.h
 *
 * Every picture the three heroes can show is rendered from the ROM (every
 * animation script of the ordinary table and of the eight weapon tables,
 * every direction, left mirrored), into the same 48 x 48 canvas the game
 * shows in play (som_armour_compose: the pieces' bounding box, the first
 * piece on top). Each distinct picture is rigged by som_rig_measure_hero and
 * dressed with every ROM head by som_head_dress: the very functions the
 * proxy runs in play and in the creator preview. Output in OUTDIR:
 *
 *   rig.json            every picture's fingerprint, sources (weapon table,
 *                       frame, flags, animation family, direction) and its
 *                       landmarks; the measured body templates
 *   evidence.txt        root-cause numbers: the previous rule (main 2547906,
 *                       replayed here with --old's sheets) against ManaRig
 *   overrides.txt       a template for authored per-picture corrections
 *   rig-HERO.ppm        calibration sheet: every picture with its markers
 *   heads-HERO-KK.ppm   every picture of HERO wearing head KK (hex id)
 *   standing.ppm        every head on every hero, four facings
 *   old-new-HERO.ppm    (--old) previous rule | ManaRig, eight heads
 *
 * tools/som_anatomy_sheets.py runs it and turns the PPMs into PNGs. Nothing
 * from the ROM is written anywhere else; exit 1 when a check fails. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <time.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <sys/stat.h>
#include "../src/som_art_gen.h"
#include "../src/som_heads.h"
#include "../src/som_anatomy_rom.h"

#define MAX_PICS 1024
#define CELL 64
static const char *const hero_names[3]={"boy","girl","sprite"};
static const char *const view_names[5]={"back","front","right","left","none"};
static const char *const family_names[SOM_ANIM_FAMILY_COUNT]={"idle","walk","run","attack_prep","attack",
    "recovery","guard","parry","dodge","hit","knockdown","cast","jump","technique","victory","scene"};

typedef struct {
    uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
    uint8_t covered[SOM_RIG_BOX][SOM_RIG_BOX];   /* under a non-blank tile */
    uint8_t shared[SOM_RIG_BOX][SOM_RIG_BOX];    /* under a tile drawn twice */
    uint64_t fp;
    int hint,weapon,frame,flags,dir;
    uint32_t families;                           /* bit per SomAnimationFamily */
    unsigned sources;
    int ground_y;                                /* the foot point, canvas row */
    SomFrameRig rig;
    /* previous rule */
    int head_l,head_r,head_y;
} Pic;
static Pic pics[3][MAX_PICS];
static unsigned npics[3];

/* The animation family of a script: ordinary codes (docs/hero-poses.md),
 * weapon-table code 0 the swing, the other weapon codes techniques. */
static unsigned family_of(int attack,unsigned code){
    if(attack)return code==0u?SOM_ANIM_ATTACK:SOM_ANIM_TECHNIQUE;
    switch(code&0x7Fu){
    case 0x00:case 0x03:case 0x04:case 0x08:case 0x28:case 0x2F:case 0x32:case 0x33:case 0x34:case 0x35:
        return SOM_ANIM_IDLE;
    case 0x01:case 0x09:case 0x0B:case 0x0C:return SOM_ANIM_WALK;
    case 0x02:case 0x0A:case 0x1F:case 0x20:case 0x2E:return SOM_ANIM_RUN;
    case 0x06:case 0x0D:case 0x07:case 0x0F:case 0x10:return SOM_ANIM_KNOCKDOWN;
    case 0x0E:case 0x2C:case 0x22:case 0x13:return SOM_ANIM_HIT;
    case 0x15:case 0x1E:case 0x21:return SOM_ANIM_JUMP;
    case 0x1C:case 0x24:case 0x14:return SOM_ANIM_CAST;
    case 0x05:case 0x2D:case 0x29:return SOM_ANIM_VICTORY;
    case 0x1B:case 0x1D:case 0x23:case 0x25:case 0x27:case 0x2A:return SOM_ANIM_RECOVERY;
    default:return SOM_ANIM_TECHNIQUE;
    }
}

static int add_picture(SomArtRom *g,unsigned who,int weapon,unsigned frame,unsigned flags,unsigned dir,unsigned family){
    SomArtPiece p[20];
    const unsigned n=som_art_pieces(g,who,weapon,frame,flags,p);
    if(g->bad||!n||n>8u)return 0;
    int l=512,t=512,r=-512,b=-512;
    for(unsigned i=0;i<n;i++){
        if(p[i].x<l)l=p[i].x;
        if(p[i].x+16>r)r=p[i].x+16;
        if(p[i].y<t)t=p[i].y;
        if(p[i].y+16>b)b=p[i].y+16;
        if(p[i].x<-64||p[i].x>48||p[i].y<-64||p[i].y>32)return 0;     /* past a table's end */
    }
    if(r-l>SOM_RIG_BOX||b-t>SOM_RIG_BOX)return 0;
    static Pic q;
    memset(&q,0,sizeof(q));
    if(!som_rig_canvas(g,p,n,q.img,NULL,NULL))return 0;
    for(int i=(int)n-1;i>=0;i--){
        int twice=0;
        for(unsigned j=0;j<n;j++)if((int)j!=i&&!memcmp(p[j].tile,p[i].tile,sizeof(p[i].tile)))twice=1;
        for(unsigned qd=0;qd<4u;qd++){
            if(p[i].tile[qd]<0)continue;
            const int qx=qd&1u?8:0,qy=qd&2u?8:0;
            for(int y=0;y<8;y++)for(int x=0;x<8;x++){
                const int cx=p[i].x-l+(p[i].hflip?15-(qx+x):qx+x),cy=p[i].y-t+(p[i].vflip?15-(qy+y):qy+y);
                if(cx<0||cy<0||cx>=SOM_RIG_BOX||cy>=SOM_RIG_BOX)continue;
                q.covered[cy][cx]=1;
                if(twice)q.shared[cy][cx]=1;
            }
        }
    }
    q.fp=som_rig_fingerprint(&q.img[0][0],sizeof(q.img),who);
    const int mirror=(flags&0x20u)!=0;
    const int hint=dir==0u?SOM_RIG_BACK:dir==1u?SOM_RIG_FRONT:mirror?SOM_RIG_LEFT:SOM_RIG_RIGHT;
    for(unsigned i=0;i<npics[who];i++)if(pics[who][i].fp==q.fp&&pics[who][i].hint==hint){
        pics[who][i].families|=1u<<family;pics[who][i].sources++;
        return 1;
    }
    if(npics[who]>=MAX_PICS)return 0;
    /* the previous rule's head piece: most hair (2-4), same-row neighbours */
    int best=-1,best_hair=0,hair[20];
    for(unsigned i=0;i<n;i++){
        hair[i]=0;
        for(unsigned qd=0;qd<4u;qd++){
            if(p[i].tile[qd]<0)continue;
            for(unsigned k=0;k<32u;k+=2u)for(unsigned bit=0;bit<8u;bit++){
                const unsigned at=(unsigned)p[i].tile[qd];
                const unsigned c=(som_art_8(g,at+k)>>bit&1u)|(som_art_8(g,at+k+1u)>>bit&1u)<<1|
                                 (som_art_8(g,at+16u+k)>>bit&1u)<<2|(som_art_8(g,at+17u+k)>>bit&1u)<<3;
                hair[i]+=c>=2u&&c<=4u;
            }
        }
        if(hair[i]>best_hair){best_hair=hair[i];best=(int)i;}
    }
    q.head_l=q.head_r=q.head_y=-999;
    if(best>=0&&best_hair>=6){
        q.head_y=p[best].y-t;q.head_l=p[best].x-l;q.head_r=q.head_l+16;
        for(unsigned i=0;i<n;i++)if(hair[i]&&hair[i]*4>=best_hair&&p[i].y==p[best].y){
            if(p[i].x-l<q.head_l)q.head_l=p[i].x-l;
            if(p[i].x-l+16>q.head_r)q.head_r=p[i].x-l+16;
        }
    }
    q.hint=hint;q.weapon=weapon;q.frame=(int)frame;q.flags=(int)flags;q.dir=(int)dir;
    q.families=1u<<family;q.sources=1;q.ground_y=-t;     /* pieces are placed from the foot point */
    som_rig_measure_hero(q.img,who,(unsigned)hint,&q.rig);
    pics[who][npics[who]++]=q;
    return 1;
}

static void collect(SomArtRom *g,unsigned who){
    SomArtStep steps[256];
    for(int weapon=0;weapon<8;weapon++){
        for(int attack=0;attack<2;attack++){
            const unsigned codes=attack?40u:0x36u;
            for(unsigned code=0;code<codes;code++)for(unsigned dir=0;dir<3u;dir++){
                const uint32_t table=attack?som_art_attacks(weapon):SOM_ART_POSES;
                g->bad=0;
                const unsigned ns=som_art_script(g,table,code,dir,steps);
                if(g->bad)continue;
                for(unsigned s=0;s<ns;s++)for(unsigned m=0;m<(dir==2u?2u:1u);m++){
                    g->bad=0;
                    add_picture(g,who,weapon,steps[s].frame,steps[s].flags^(m?0x20u:0u),dir,family_of(attack,code));
                }
            }
        }
    }
    g->bad=0;
}

/* ---- the previous rule (main 2547906), replayed for evidence ---- */
static int old_place(const Pic *q,unsigned who,const uint8_t *e,int *ox,int *oy,int *view_out,int *mirror_out){
    if(q->head_y<-100)return 0;
    const int view=q->hint==SOM_RIG_BACK?0:q->hint==SOM_RIG_FRONT?1:2,mirror=q->hint==SOM_RIG_LEFT;
    /* body: the lowest skin row in the band under the head piece */
    const int cx=(q->head_l+q->head_r)/2,top=q->head_y;
    int by=-1,sx=0,cnt=0;
    for(int y=top+4;y<=top+20&&y<SOM_RIG_BOX;y++)for(int x=cx-6;x<=cx+6;x++){
        if(x<0||y<0||x>=SOM_RIG_BOX)continue;
        const unsigned c=q->img[y][x];
        const int skin=who==0u?c>=5u&&c<=7u:c==6u||c==7u;
        if(!skin)continue;
        if(y>by){by=y;sx=x;cnt=1;}else if(y==by){sx+=x;cnt++;}
    }
    int bx,byy;
    if(cnt){bx=sx/cnt;byy=by;}else{bx=who==2u?10:8;byy=who==2u?7:12;}   /* the old template, unscaled */
    /* head: som_head_neck of the view (eyes of the view or the front's) */
    int ex=8,ey=12;
    if(!som_head_eyes(e,(unsigned)view,&ex,&ey)&&!som_head_eyes(e,1u,&ex,&ey)){ex=8;ey=12;}
    if(view==0)ex=SOM_HEAD_SIZE-1-ex;
    int hy=-1,hx=0,hn=0;
    for(int y=ey+2;y<SOM_HEAD_SIZE;y++)for(int x=0;x<SOM_HEAD_SIZE;x++){
        const uint8_t role=som_head_role(e,(unsigned)view,x,y);
        if(role<5u||role>7u||x<ex-5||x>ex+5)continue;
        if(y>hy){hy=y;hx=x;hn=1;}else if(y==hy){hx+=x;hn++;}
    }
    int nx=hn?hx/hn:ex,ny=hn?hy:ey+4;
    if(mirror)nx=SOM_HEAD_SIZE-1-nx;
    *ox=bx-nx;*oy=byy-ny;*view_out=view;*mirror_out=mirror;
    return 1;
}

/* ---- images ---- */
typedef struct { int w,h; uint8_t *rgb; } Img;
static Img img_new(int w,int h,uint8_t r,uint8_t g,uint8_t b){
    Img m={w,h,malloc((size_t)w*h*3)};
    for(int i=0;i<w*h;i++){m.rgb[3*i]=r;m.rgb[3*i+1]=g;m.rgb[3*i+2]=b;}
    return m;
}
static void img_put(Img *m,int x,int y,const uint8_t *c){
    if(x<0||y<0||x>=m->w||y>=m->h)return;
    memcpy(m->rgb+3*((size_t)y*m->w+x),c,3);
}
static int img_save(const Img *m,const char *dir,const char *name){
    char path[1024];snprintf(path,sizeof path,"%s/%s",dir,name);
    FILE *f=fopen(path,"wb");
    if(!f)return 0;
    fprintf(f,"P6\n%d %d\n255\n",m->w,m->h);
    fwrite(m->rgb,3,(size_t)m->w*m->h,f);
    fclose(f);
    return 1;
}
static uint8_t hero_rgb[3][16][3];
static const uint8_t mark_skull[3]={255,40,200},mark_neck[3]={40,255,255},mark_ground[3]={255,255,0},
    mark_shoulder[3]={60,140,255},mark_hand[3]={255,140,0},mark_crown[3]={255,255,255},mark_pelvis[3]={160,255,80};
/* A picture, dressed by edit (NULL: native), into cell (gx, gy), feet on the
 * cell's ground row; markers on top. */
static void draw_cell(Img *m,int gx,int gy,const Pic *q,unsigned who,const SomHairEdit *ed,int markers,
                      int old_ox,int old_oy,const uint8_t *old_head,int old_view,int old_mirror){
    const int dx=gx+(CELL-SOM_RIG_BOX)/2,dy=gy+(CELL-SOM_RIG_BOX)/2;
    for(int y=-SOM_EDIT_MARGIN;y<SOM_EDIT_BOX-SOM_EDIT_MARGIN;y++)for(int x=-SOM_EDIT_MARGIN;x<SOM_EDIT_BOX-SOM_EDIT_MARGIN;x++){
        if(dx+x<gx||dx+x>=gx+CELL||dy+y<gy||dy+y>=gy+CELL)continue;
        unsigned k=x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX?q->img[y][x]:0u;
        if(ed){const uint8_t v=ed->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];if(v!=0xFFu)k=v;}
        if(old_head){
            /* the previous rule: hair pixels in the head square, only where a
             * non-blank tile is, over whatever is there (no face guard) */
            const int u=x-old_ox,v=y-old_oy;
            if(u>=0&&v>=0&&u<SOM_HEAD_SIZE&&v<SOM_HEAD_SIZE&&x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX&&q->covered[y][x]){
                const uint8_t role=som_head_hair_role(old_head,(unsigned)old_view,old_mirror?SOM_HEAD_SIZE-1-u:u,v);
                if(role)k=role<=4u||role==15u?role:role<=7u?(who&&role==5u?6u:role):1u;
            }
        }
        if(k&&k<16u)img_put(m,dx+x,dy+y,hero_rgb[who][k]);
    }
    if(!markers||!q->rig.valid)return;
    const SomFrameRig *r=&q->rig;
    /* top-left: the script's direction (upper bar) and the picture's view
     * (lower bar): back blue, front green, right red, left yellow */
    static const uint8_t vc[5][3]={{60,90,255},{40,220,90},{240,60,60},{250,220,40},{128,128,128}};
    for(int k=0;k<6;k++){img_put(m,gx+2+k,gy+2,vc[q->hint]);img_put(m,gx+2+k,gy+3,vc[q->hint]);
                         img_put(m,gx+2+k,gy+5,vc[r->view]);img_put(m,gx+2+k,gy+6,vc[r->view]);}
    for(unsigned k=0;k<r->orient;k++){img_put(m,gx+10+2*k,gy+2,mark_crown);img_put(m,gx+10+2*k,gy+3,mark_crown);}
    /* the skull and neck sockets as small crosses */
    for(int k=-1;k<=1;k++){img_put(m,dx+r->skull.x+k,dy+r->skull.y,mark_skull);img_put(m,dx+r->skull.x,dy+r->skull.y+k,mark_skull);
                           img_put(m,dx+r->neck.x+k,dy+r->neck.y,mark_neck);img_put(m,dx+r->neck.x,dy+r->neck.y+k,mark_neck);}
    const struct {SomAnatomyPoint p;const uint8_t *c;} pts[]={
        {r->crown,mark_crown},{r->skull,mark_skull},{r->neck,mark_neck},{r->ground,mark_ground},
        {r->shoulder_l,mark_shoulder},{r->shoulder_r,mark_shoulder},{r->hand_l,mark_hand},{r->hand_r,mark_hand},
        {r->pelvis,mark_pelvis}};
    for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++)img_put(m,dx+pts[i].p.x,dy+pts[i].p.y,pts[i].c);
}

static void json_point(FILE *f,const char *name,SomAnatomyPoint p){fprintf(f,"\"%s\":[%d,%d]",name,p.x,p.y);}

/* --match DIR: the pictures the proxy rigged in play (FLXTR_SOM_ANATOMY_DUMP,
 * anatomy-WHO-FINGERPRINT.bin). Each must be one of the ROM pictures, up
 * to translation (play crops to the pieces' box too); otherwise the
 * nearest ROM picture and the differing pixels are reported. */
static int match_runtime(const char *dir){
    DIR *d=opendir(dir);
    if(!d){perror(dir);return 1;}
    struct dirent *de;unsigned total=0,exact=0;
    while((de=readdir(d))){
        unsigned who;unsigned long long fp;
        if(sscanf(de->d_name,"anatomy-%u-%16llx.bin",&who,&fp)!=2||who>2u)continue;
        char path[1024];snprintf(path,sizeof(path),"%s/%s",dir,de->d_name);
        uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
        FILE *f=fopen(path,"rb");if(!f)continue;
        const size_t got=fread(img,1,sizeof(img),f);fclose(f);
        if(got!=sizeof(img))continue;
        total++;
        unsigned best=~0u,bi=0,diff_index=0,diff_rom=0,diff_count=0;
        for(unsigned i=0;i<npics[who];i++){
            unsigned n=0;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)n+=img[y][x]!=pics[who][i].img[y][x];
            if(n<best){best=n;bi=i;}
        }
        if(!best){exact++;continue;}
        unsigned hist[3][16];memset(hist,0,sizeof(hist));
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
            const uint8_t a=img[y][x],b=pics[who][bi].img[y][x];
            if(a==b)continue;
            diff_count++;
            if(!b)hist[0][a&15]++;              /* extra in play */
            else if(!a)hist[1][b&15]++;          /* missing in play */
            else {hist[2][a&15]++;diff_index++;diff_rom+=b;}
        }
        printf("match %s %016llx: nearest ROM %016llx (weapon %d frame %d) differs in %u px; extra",
               who==0?"boy":who==1?"girl":"sprite",fp,(unsigned long long)pics[who][bi].fp,
               pics[who][bi].weapon,pics[who][bi].frame,diff_count);
        for(int k=0;k<16;k++)if(hist[0][k])printf(" %X:%u",k,hist[0][k]);
        printf("; missing");
        for(int k=0;k<16;k++)if(hist[1][k])printf(" %X:%u",k,hist[1][k]);
        printf("; recoloured %u\n",diff_index);
        (void)diff_rom;
        {   /* the pair, play left and ROM right, false colours, x6 */
            static const uint8_t col[16][3]={{0,0,0},{40,40,40},{200,120,40},{230,160,60},{250,210,110},{150,90,70},
                {220,150,120},{250,200,170},{40,90,200},{80,140,230},{140,190,250},{60,150,60},{110,200,110},
                {170,240,170},{200,60,200},{255,255,255}};
            char out[1100];snprintf(out,sizeof(out),"%s/match-%u-%016llx.ppm",dir,who,fp);
            FILE *o=fopen(out,"wb");
            if(o){
                fprintf(o,"P6 %d %d 255\n",2*SOM_RIG_BOX*6+6,SOM_RIG_BOX*6);
                for(int y=0;y<SOM_RIG_BOX*6;y++)for(int x=0;x<2*SOM_RIG_BOX*6+6;x++){
                    const int side=x>=SOM_RIG_BOX*6+6,xx=(side?x-SOM_RIG_BOX*6-6:x)/6;
                    uint8_t v=xx<SOM_RIG_BOX&&x<SOM_RIG_BOX*6+(side?1000:0)?(side?pics[who][bi].img[y/6][xx]:img[y/6][xx]):0;
                    const uint8_t *c=(x>=SOM_RIG_BOX*6&&x<SOM_RIG_BOX*6+6)?(const uint8_t*)"\xff\x00\xff":col[v&15];
                    fwrite(c,1,3,o);
                }
                fclose(o);
            }
        }
    }
    closedir(d);
    printf("runtime pictures %u, exactly a ROM picture %u\n",total,exact);
    return 0;
}
#include "som_rig_db_make.h"
int main(int argc,char **argv){
    if(argc==5&&!strcmp(argv[2],"rigdb")){
        FILE *f=fopen(argv[1],"rb");static uint8_t rom[8u<<20];
        if(!f){perror(argv[1]);return 2;}
        const size_t n=fread(rom,1,sizeof(rom),f),off=n%0x8000u==512u?512u:0u;fclose(f);
        SomArtRom g={rom+off,n-off,0};
        return make_rig_db(&g,argv[3],argv[4]);
    }
    if(argc<4){fprintf(stderr,"usage: %s ROM som_heads.bin OUTDIR [--overrides FILE] [--old]\n",argv[0]);return 2;}
    const char *outdir=argv[3];
    const char *override_path=NULL,*match_dir=NULL;int want_old=0;
    for(int i=4;i<argc;i++){
        if(!strcmp(argv[i],"--overrides")&&i+1<argc)override_path=argv[++i];
        else if(!strcmp(argv[i],"--old"))want_old=1;
        else if(!strcmp(argv[i],"--match")&&i+1<argc)match_dir=argv[++i];
    }
    FILE *f=fopen(argv[1],"rb");
    if(!f){perror(argv[1]);return 2;}
    fseek(f,0,SEEK_END);long size=ftell(f);fseek(f,0,SEEK_SET);
    uint8_t *rom=malloc((size_t)size);
    if(!rom||fread(rom,1,(size_t)size,f)!=(size_t)size){fclose(f);return 2;}
    fclose(f);
    const size_t header=(size_t)size%0x8000u==512u?512u:0u;
    SomArtRom g={rom+header,(size_t)size-header,0};
    f=fopen(argv[2],"rb");
    if(!f){perror(argv[2]);return 2;}
    fseek(f,0,SEEK_END);long hsize=ftell(f);fseek(f,0,SEEK_SET);
    uint8_t *hbytes=malloc((size_t)hsize);
    if(!hbytes||fread(hbytes,1,(size_t)hsize,f)!=(size_t)hsize){fclose(f);return 2;}
    fclose(f);
    SomHeadPack pack={0};
    if(!som_heads_parse(&pack,hbytes,(size_t)hsize)){fprintf(stderr,"bad head pack\n");return 2;}
    mkdir(outdir,0755);
    static SomRigOverride overrides[4096];size_t noverrides=0;
    if(override_path){
        f=fopen(override_path,"rb");
        if(f){static char text[1<<20];const size_t n=fread(text,1,sizeof(text)-1,f);text[n]=0;fclose(f);
              noverrides=som_rig_overrides_parse(text,overrides,4096);}
    }
    static SomHeadRig rigs[SOM_HEADS_MAX];
    unsigned failed=0;
    for(unsigned h=0;h<pack.count;h++)if(!som_head_rig_measure(som_head_entry(&pack,h),&rigs[h])){
        fprintf(stderr,"head %02X: no rig\n",som_head_entry(&pack,h)[0]);failed++;
    }
    uint8_t pal[3][32];
    for(unsigned who=0;who<3u;who++){
        uint16_t c[15];som_art_colours(&g,who,c);
        memset(pal[who],0,32);memset(hero_rgb[who],0,sizeof(hero_rgb[who]));
        for(unsigned i=1;i<16u;i++){
            pal[who][2u*i]=(uint8_t)c[i-1u];pal[who][2u*i+1u]=(uint8_t)(c[i-1u]>>8);
            hero_rgb[who][i][0]=(uint8_t)((c[i-1u]&31u)<<3);hero_rgb[who][i][1]=(uint8_t)((c[i-1u]>>5&31u)<<3);
            hero_rgb[who][i][2]=(uint8_t)((c[i-1u]>>10&31u)<<3);
        }
        collect(&g,who);
    }
    /* ---- templates: the standing pictures ---- */
    char path[1024];
    snprintf(path,sizeof path,"%s/rig.json",outdir);
    FILE *js=fopen(path,"w");
    snprintf(path,sizeof path,"%s/evidence.txt",outdir);
    FILE *ev=fopen(path,"w");
    if(!js||!ev)return 2;
    fprintf(js,"{\"rig_revision\":%u,\"heroes\":{",SOM_RIG_REVISION);
    fprintf(ev,"ManaRig evidence (som_anatomy_tool, rig revision %u)\n\n",SOM_RIG_REVISION);
    for(unsigned who=0;who<3u;who++){
        SomArtPiece p[20];
        int crown_eye[3]={0},heights[3]={0},widths[3]={0},chin_eye=0;
        for(unsigned dir=0;dir<3u;dir++){
            g.bad=0;const unsigned n=som_art_standing(&g,who,dir,p);
            SomArtStep st[256];som_art_script(&g,SOM_ART_POSES,0u,dir,st);
            for(unsigned i=0;i<npics[who];i++){
                const Pic *q=&pics[who][i];
                if(q->frame!=st[0].frame||q->dir!=(int)dir||(q->flags&0x20))continue;
                crown_eye[dir]=q->rig.skull.y-q->rig.crown.y;heights[dir]=q->rig.body_h;
                widths[dir]=q->rig.shoulder_w;
                if(dir==1u)chin_eye=q->rig.chin.y-q->rig.skull.y;
                break;
            }
            (void)n;
        }
        const SomBodyTemplate *t=&som_body_templates[who];
        fprintf(ev,"%s standing: crown-to-eye front %d (template %u), chin-from-eye %d (template %u), "
                "height back/front/side %d/%d/%d px (template %u), shoulders front %d\n",
                hero_names[who],crown_eye[1],t->eye_from_crown,chin_eye,t->chin_from_eye,
                heights[0],heights[1],heights[2],t->height,widths[1]);
        if(crown_eye[1]!=t->eye_from_crown||chin_eye!=t->chin_from_eye||heights[1]!=t->height){
            fprintf(stderr,"%s: template drift (eye %d chin %d height %d)\n",hero_names[who],crown_eye[1],chin_eye,heights[1]);
            failed++;
        }
    }
    fprintf(ev,"\n");
    /* ---- per hero: pictures, rigs, evidence ---- */
    static SomHeadCache cache;
    unsigned long total_pairs=0,total_drawn=0,total_kept=0;
    for(unsigned who=0;who<3u;who++){
        const unsigned n=npics[who];
        unsigned views[5]={0},eyes_seen=0,contradict=0,shared_head=0,invalid=0,turned[4]={0};
        unsigned fam_count[SOM_ANIM_FAMILY_COUNT]={0},fam_dirs[SOM_ANIM_FAMILY_COUNT]={0};
        int dim_seen[64][64];memset(dim_seen,0,sizeof(dim_seen));unsigned dims=0;
        for(unsigned i=0;i<n;i++){
            const Pic *q=&pics[who][i];
            if(!q->rig.valid){invalid++;continue;}
            views[q->rig.view]++;turned[q->rig.orient&3u]++;
            if(q->rig.eyes)eyes_seen++;
            if(q->rig.eyes&&q->rig.view!=(unsigned)q->hint)contradict++;
            const int w=q->rig.opaque.r-q->rig.opaque.l+1,h=q->rig.opaque.b-q->rig.opaque.t+1;
            if(w>0&&h>0&&w<64&&h<64&&!dim_seen[w][h]++)dims++;
            int sh=0;
            for(int y=q->rig.hair.t;y<=q->rig.chin.y&&y<SOM_RIG_BOX&&!sh;y++)
                for(int x=q->rig.hair.l;x<=q->rig.hair.r;x++)if(q->shared[y][x]){sh=1;break;}
            shared_head+=sh;
            for(unsigned k=0;k<SOM_ANIM_FAMILY_COUNT;k++)if(q->families>>k&1u){fam_count[k]++;fam_dirs[k]|=1u<<q->rig.view;}
        }
        fprintf(ev,"== %s: %u distinct pictures (%u with no head), %u opaque-box sizes\n",hero_names[who],n,invalid,dims);
        fprintf(ev,"   views by the picture: back %u, front %u, right %u, left %u; eyes visible in %u\n",
                views[0],views[1],views[2],views[3],eyes_seen);
        fprintf(ev,"   heads turned: upright %u, lying crown-left %u, upside down %u, lying crown-right %u\n",
                turned[0],turned[1],turned[2],turned[3]);
        fprintf(ev,"   drawn head faces another way than the script direction: %u pictures\n",contradict);
        fprintf(ev,"   head drawn with a tile the frame draws twice (mirrored halves): %u pictures\n",shared_head);
        fprintf(ev,"   families (pictures, views seen):");
        for(unsigned k=0;k<SOM_ANIM_FAMILY_COUNT;k++)if(fam_count[k])
            fprintf(ev," %s %u/%c%c%c%c",family_names[k],fam_count[k],fam_dirs[k]&1u?'B':'-',fam_dirs[k]&2u?'F':'-',
                    fam_dirs[k]&4u?'R':'-',fam_dirs[k]&8u?'L':'-');
        fprintf(ev,"\n");
        /* the previous rule against ManaRig, every picture x every head */
        long dy_hist[41]={0},dx_hist[41]={0};
        unsigned long pairs=0,old_lost=0,old_hair=0,old_face=0,new_face_kept=0,new_drawn=0;
        int old_rel_min[4]={99,99,99,99},old_rel_max[4]={-99,-99,-99,-99};
        unsigned grade[3]={0};
        for(unsigned h=0;h<pack.count;h++){
            if(!rigs[h].valid)continue;
            const uint8_t *e=som_head_entry(&pack,h);
            SomHeadStats sum={0,0,0,0};
            for(unsigned i=0;i<n;i++){
                const Pic *q=&pics[who][i];
                if(!q->rig.valid)continue;
                const SomRigOverride *fix=som_rig_override_find(overrides,noverrides,q->fp,who);
                const SomHeadCacheEntry *c=som_head_dress(&cache,q->img,who,(unsigned)q->hint,e,&rigs[h],pal[who],
                                                          overrides,noverrides);
                (void)fix;
                if(!c)continue;
                pairs++;new_drawn+=c->stats.drawn;new_face_kept+=c->stats.kept_face;
                sum.drawn+=c->stats.drawn;sum.kept_face+=c->stats.kept_face;
                int ox,oy,ov,om;
                if(c->rig.orient||!old_place(q,who,e,&ox,&oy,&ov,&om))continue;
                const int ddy=oy-c->placed.y,ddx=ox-c->placed.x;
                dy_hist[ddy<-20?0:ddy>20?40:ddy+20]++;dx_hist[ddx<-20?0:ddx>20?40:ddx+20]++;
                /* where the old rule put the head relative to the picture's eye line */
                const int rel=oy-q->rig.skull.y,vi=q->rig.view<4u?q->rig.view:0;
                if(rel<old_rel_min[vi])old_rel_min[vi]=rel;
                if(rel>old_rel_max[vi])old_rel_max[vi]=rel;
                for(int v=0;v<SOM_HEAD_SIZE;v++)for(int u=0;u<SOM_HEAD_SIZE;u++){
                    if(!som_head_hair_role(e,(unsigned)ov,om?SOM_HEAD_SIZE-1-u:u,v))continue;
                    const int x=ox+u,y=oy+v;
                    old_hair++;
                    if(x<0||y<0||x>=SOM_RIG_BOX||y>=SOM_RIG_BOX||!q->covered[y][x]){old_lost++;continue;}
                    const unsigned k=som_rig_class_at(&q->img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y);
                    if(k==SOM_PX_EYE||(k==SOM_PX_SKIN&&y>=q->rig.skull.y-1&&y<=q->rig.chin.y))old_face++;
                }
            }
            grade[som_head_fit_grade(&sum)]++;
        }
        total_pairs+=pairs;total_drawn+=new_drawn;total_kept+=new_face_kept;
        long within1=0,all=0;
        for(int k=0;k<41;k++){all+=dy_hist[k];if(k>=19&&k<=21)within1+=dy_hist[k];}
        fprintf(ev,"   %lu picture x head pairs. Previous rule vs ManaRig head origin, rows (old - new):\n     dy",pairs);
        for(int k=0;k<41;k++)if(dy_hist[k])fprintf(ev," %+d:%ld",k-20,dy_hist[k]);
        fprintf(ev,"\n     dx");
        for(int k=0;k<41;k++)if(dx_hist[k])fprintf(ev," %+d:%ld",k-20,dx_hist[k]);
        fprintf(ev,"\n   previous rule within 1 row of the eye-line socket: %.1f%%\n",all?100.0*within1/all:0.0);
        fprintf(ev,"   previous rule: head top relative to the eye line spans back %d..%d, front %d..%d, right %d..%d, left %d..%d rows"
                " (ManaRig: fixed per head)\n",old_rel_min[0],old_rel_max[0],old_rel_min[1],old_rel_max[1],
                old_rel_min[2],old_rel_max[2],old_rel_min[3],old_rel_max[3]);
        fprintf(ev,"   previous rule: %.1f%% of hair pixels fell outside the hero's non-blank tiles (lost), "
                "%.1f%% landed on the face (eyes/skin)\n",old_hair?100.0*old_lost/old_hair:0.0,old_hair?100.0*old_face/old_hair:0.0);
        fprintf(ev,"   ManaRig: %.1f%% of hair pixels kept off the face by the face guard; fit grades good/rough/poor: %u/%u/%u\n\n",
                new_drawn+new_face_kept?100.0*new_face_kept/(new_drawn+new_face_kept):0.0,grade[0],grade[1],grade[2]);
        /* rig.json */
        fprintf(js,"%s\"%s\":{\"template\":{\"eye_from_crown\":%u,\"chin_from_eye\":%u,\"height\":%u},\"pictures\":[",
                who?",":"",hero_names[who],som_body_templates[who].eye_from_crown,som_body_templates[who].chin_from_eye,
                som_body_templates[who].height);
        for(unsigned i=0;i<n;i++){
            const Pic *q=&pics[who][i];const SomFrameRig *r=&q->rig;
            fprintf(js,"%s\n {\"fingerprint\":\"%016llx\",\"weapon\":%d,\"frame\":%d,\"flags\":%d,\"direction\":\"%s\",\"sources\":%u,\"families\":[",
                    i?",":"",(unsigned long long)q->fp,q->weapon,q->frame,q->flags,view_names[q->hint],q->sources);
            int first=1;
            for(unsigned k=0;k<SOM_ANIM_FAMILY_COUNT;k++)if(q->families>>k&1u){fprintf(js,"%s\"%s\"",first?"":",",family_names[k]);first=0;}
            fprintf(js,"],\"valid\":%u",r->valid);
            if(r->valid){
                fprintf(js,",\"view\":\"%s\",\"eyes\":%u,\"source\":\"%s\",",view_names[r->view],r->eyes,
                        r->source==SOM_RIG_SOURCE_AUTHORED?"authored":"inferred");
                json_point(js,"crown",r->crown);fputc(',',js);json_point(js,"skull_socket",r->skull);fputc(',',js);
                json_point(js,"chin",r->chin);fputc(',',js);json_point(js,"neck_socket",r->neck);fputc(',',js);
                json_point(js,"ground",r->ground);fputc(',',js);
                json_point(js,"pelvis",r->pelvis);fputc(',',js);
                json_point(js,"shoulder_l",r->shoulder_l);fputc(',',js);json_point(js,"shoulder_r",r->shoulder_r);fputc(',',js);
                json_point(js,"hand_l",r->hand_l);fputc(',',js);json_point(js,"hand_r",r->hand_r);
                fprintf(js,",\"skull_half\":%u,\"head\":[%u,%u],\"body_height\":%u,\"shoulder_width\":%u,\"neck_width\":%u,"
                        "\"torso_length\":%u,\"opaque\":[%d,%d,%d,%d]",r->skull_half,r->head_w,r->head_h,r->body_h,
                        r->shoulder_w,r->neck_w,r->torso_len,r->opaque.l,r->opaque.t,r->opaque.r,r->opaque.b);
            }
            fprintf(js,"}");
        }
        fprintf(js,"]}");
        /* calibration sheet: every picture with its markers */
        const int cols=16,rows=(int)(n+cols-1)/cols;
        Img sheet=img_new(cols*CELL,rows*CELL,24,30,34);
        for(unsigned i=0;i<n;i++){
            const int gx=(int)(i%cols)*CELL,gy=(int)(i/cols)*CELL;
            for(int k=0;k<CELL;k++){img_put(&sheet,gx+k,gy,(const uint8_t[3]){48,56,60});img_put(&sheet,gx,gy+k,(const uint8_t[3]){48,56,60});}
            draw_cell(&sheet,gx,gy,&pics[who][i],who,NULL,1,0,0,NULL,0,0);
        }
        snprintf(path,sizeof path,"rig-%s.ppm",hero_names[who]);img_save(&sheet,outdir,path);free(sheet.rgb);
        /* every picture with every head */
        for(unsigned h=0;h<pack.count;h++){
            if(!rigs[h].valid)continue;
            const uint8_t *e=som_head_entry(&pack,h);
            Img m=img_new(cols*CELL,rows*CELL,24,30,34);
            for(unsigned i=0;i<n;i++){
                const Pic *q=&pics[who][i];
                const int gx=(int)(i%cols)*CELL,gy=(int)(i/cols)*CELL;
                for(int k=0;k<CELL;k++){img_put(&m,gx+k,gy,(const uint8_t[3]){48,56,60});img_put(&m,gx,gy+k,(const uint8_t[3]){48,56,60});}
                const SomHeadCacheEntry *c=q->rig.valid?som_head_dress(&cache,q->img,who,(unsigned)q->hint,e,&rigs[h],
                                                                      pal[who],overrides,noverrides):NULL;
                draw_cell(&m,gx,gy,q,who,c?&c->edit:NULL,0,0,0,NULL,0,0);
            }
            snprintf(path,sizeof path,"heads-%s-%02X.ppm",hero_names[who],e[0]);img_save(&m,outdir,path);free(m.rgb);
        }
        /* previous rule | ManaRig, side by side, eight heads over a spread of pictures */
        if(want_old){
            const unsigned picks=n<48u?n:48u,heads=pack.count<8u?pack.count:8u;
            Img m=img_new((int)(2*heads)*CELL,(int)picks*CELL,24,30,34);
            for(unsigned pi=0;pi<picks;pi++){
                const Pic *q=&pics[who][pi*n/picks];
                if(!q->rig.valid)continue;
                for(unsigned hh=0;hh<heads;hh++){
                    const unsigned h=hh*pack.count/heads;
                    const uint8_t *e=som_head_entry(&pack,h);
                    int ox,oy,ov,om;
                    const int gx=(int)(2*hh)*CELL,gy=(int)pi*CELL;
                    if(old_place(q,who,e,&ox,&oy,&ov,&om))draw_cell(&m,gx,gy,q,who,NULL,0,ox,oy,e,ov,om);
                    const SomHeadCacheEntry *c=som_head_dress(&cache,q->img,who,(unsigned)q->hint,e,&rigs[h],pal[who],
                                                              overrides,noverrides);
                    draw_cell(&m,gx+CELL,gy,q,who,c?&c->edit:NULL,0,0,0,NULL,0,0);
                    for(int k=0;k<CELL;k++)img_put(&m,gx+CELL,gy+k,(const uint8_t[3]){90,90,90});
                }
            }
            snprintf(path,sizeof path,"old-new-%s.ppm",hero_names[who]);img_save(&m,outdir,path);free(m.rgb);
        }
    }
    fprintf(js,"}}\n");fclose(js);
    fprintf(ev,"ManaRig total: %lu picture x head pairs composed, %.2f%% of hair pixels kept off faces\n",
            total_pairs,total_drawn+total_kept?100.0*total_kept/(total_drawn+total_kept):0.0);
    fprintf(ev,"cache over the run: %lu hits, %lu misses\n",cache.hits,cache.misses);
    {   /* cost of som_head_dress per call: a miss (rig + compose) and a hit
         * (fingerprint + lookup), every picture of every hero, second head */
        static SomHeadCache bench;
        double miss_sum=0,miss_worst=0,hit_sum=0;unsigned long miss_n=0,hit_n=0;
        const uint8_t *e=som_head_entry(&pack,1u);
        for(unsigned who=0;who<3u;who++)for(unsigned i=0;i<npics[who];i++){
            const Pic *q=&pics[who][i];
            struct timespec a,b,c2;
            memset(&bench,0,sizeof(bench));
            clock_gettime(CLOCK_MONOTONIC,&a);
            const SomHeadCacheEntry *r=som_head_dress(&bench,q->img,who,(unsigned)q->hint,e,&rigs[1],pal[who],NULL,0);
            clock_gettime(CLOCK_MONOTONIC,&b);
            for(int k=0;k<16;k++)r=som_head_dress(&bench,q->img,who,(unsigned)q->hint,e,&rigs[1],pal[who],NULL,0);
            clock_gettime(CLOCK_MONOTONIC,&c2);
            if(!r)continue;
            const double m=(double)(b.tv_sec-a.tv_sec)*1e6+(double)(b.tv_nsec-a.tv_nsec)/1e3;
            const double h=((double)(c2.tv_sec-b.tv_sec)*1e6+(double)(c2.tv_nsec-b.tv_nsec)/1e3)/16.0;
            miss_sum+=m;miss_n++;if(m>miss_worst)miss_worst=m;hit_sum+=h;hit_n++;
        }
        fprintf(ev,"som_head_dress on this machine: miss mean %.1f us (worst %.1f us, %lu pictures), hit mean %.2f us\n",
                miss_n?miss_sum/(double)miss_n:0.0,miss_worst,miss_n,hit_n?hit_sum/(double)hit_n:0.0);
        printf("som_head_dress: miss mean %.1f us, worst %.1f us; hit %.2f us\n",
               miss_n?miss_sum/(double)miss_n:0.0,miss_worst,hit_n?hit_sum/(double)hit_n:0.0);
    }
    fclose(ev);
    /* standing turntable: every head on every hero, back/front/right/left */
    {
        const unsigned heads=pack.count;
        Img m=img_new(12*CELL,(int)heads*CELL,24,30,34);
        for(unsigned h=0;h<heads;h++){
            const uint8_t *e=som_head_entry(&pack,h);
            if(!rigs[h].valid)continue;
            for(unsigned who=0;who<3u;who++){
                SomArtStep st[3][256];
                for(unsigned d=0;d<3u;d++){g.bad=0;som_art_script(&g,SOM_ART_POSES,0u,d,st[d]);}
                const int hints[4]={SOM_RIG_BACK,SOM_RIG_FRONT,SOM_RIG_RIGHT,SOM_RIG_LEFT};
                for(unsigned k=0;k<4u;k++){
                    const unsigned d=k<2u?k:2u;
                    const int fl=st[d][0].flags^(k==3u?0x20:0);
                    for(unsigned i=0;i<npics[who];i++){
                        const Pic *q=&pics[who][i];
                        if(q->frame!=st[d][0].frame||q->hint!=hints[k]||(q->flags&0x20)!=(fl&0x20))continue;
                        const SomHeadCacheEntry *c=som_head_dress(&cache,q->img,who,(unsigned)q->hint,e,&rigs[h],pal[who],
                                                                  overrides,noverrides);
                        draw_cell(&m,(int)(4*who+k)*CELL,(int)h*CELL,q,who,c?&c->edit:NULL,0,0,0,NULL,0,0);
                        break;
                    }
                }
            }
        }
        img_save(&m,outdir,"standing.ppm");free(m.rgb);
    }
    /* overrides template */
    snprintf(path,sizeof path,"%s/overrides.txt",outdir);
    f=fopen(path,"w");
    if(f){
        fprintf(f,"# ManaRig authored corrections: who fingerprint dx dy (native pixels, skull socket).\n"
                  "# Copy lines into som_anatomy_overrides.txt beside the packs; fingerprints are in rig.json.\n");
        for(size_t i=0;i<noverrides;i++)fprintf(f,"%u %016llx %d %d\n",overrides[i].who,
                                               (unsigned long long)overrides[i].fingerprint,overrides[i].dx,overrides[i].dy);
        fclose(f);
    }
    printf("pictures: boy %u, girl %u, sprite %u; heads %u; pairs %lu\n",npics[0],npics[1],npics[2],pack.count,total_pairs);
    if(match_dir&&match_runtime(match_dir))return 1;
    som_heads_free(&pack);free(hbytes);free(rom);
    return failed?1:0;
}
