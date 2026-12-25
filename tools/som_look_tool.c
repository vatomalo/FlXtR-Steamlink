/* Contact sheets and checks of the look compositor over every hero picture of
 * your own ROM (docs/SOM-APPEARANCE.md). Pictures hold ROM art: keep them in
 * build/, never commit them.
 *
 *   som_look_tool ROM sheet OUT.ppm [PACK]        every asset on every body, four views
 *   som_look_tool ROM look LOOK.txt OUT.ppm [HEADS]   one look over every animation picture
 *   som_look_tool ROM check [HEADS]               the checks; exit 1 on a failure
 *   som_look_tool ROM heads HEADS OUT.ppm [all]   the game heads whose sides differ (or all), four views, three heroes
 *   som_look_tool ROM bodies OUT.ppm               every build on every body, four views, standing and walking
 *   som_look_tool ROM template boy|girl|sprite PREFIX   pictures to draw over and their sockets (tools/som_look_import.py)
 *   som_look_tool ROM headpack OUT.bin             the head pack as the core makes it (compare with som_head_pack.py)
 *   som_look_tool ROM bench                       cost of a dressed picture, cached and not */
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include "../src/som_anatomy_rom.h"
#include "../src/som_heads.h"
#include "../src/som_look_comp.h"
#include "../src/som_look_heads.h"
#include "../src/som_head_gen.h"
#include "../src/som_body_shape.h"
#include "../src/som_look_base.h"
#define BOX SOM_EDIT_BOX
static uint8_t rom_data[8u<<20];static SomArtRom rom;static uint8_t pal[3][32];
static SomLookLibrary lib;static SomLookCache cache;
typedef struct { uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];uint64_t fp;unsigned view; } Pic;
static Pic pics[3][2400];static unsigned npics[3];
static uint8_t *canvas;static int cw,ch;
static void rect(int x,int y,int w,int h,const uint8_t c[3]){
    for(int j=y;j<y+h;j++)for(int i=x;i<x+w;i++)if(i>=0&&j>=0&&i<cw&&j<ch)memcpy(canvas+3*((size_t)j*(size_t)cw+(size_t)i),c,3);
}
static void sheet(int w,int h){
    cw=w;ch=h;canvas=malloc((size_t)w*(size_t)h*3u);const uint8_t bg[3]={84,122,88};rect(0,0,w,h,bg);
}
static int sheet_write(const char *path){
    FILE *f=fopen(path,"wb");if(!f)return 0;
    fprintf(f,"P6 %d %d 255\n",cw,ch);fwrite(canvas,3,(size_t)cw*(size_t)ch,f);fclose(f);printf("%s %dx%d\n",path,cw,ch);return 1;
}
/* A picture dressed exactly as play does it: index edit, then the look's pixels. */
static const SomLookFrame *dress(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,const SomAppearance *a,
                                 const SomHairEdit *edit,uint8_t out[BOX][BOX][3],uint8_t on[BOX][BOX]){
    SomLookInput in={img,edit,pal[who],a,&lib,who,hint,0u,0u,255u};
    const SomLookFrame *f=som_look_dress(&cache,&in,0);
    memset(on,0,BOX*BOX);
    for(int y=0;y<BOX;y++)for(int x=0;x<BOX;x++){
        const int px=x-SOM_EDIT_MARGIN,py=y-SOM_EDIT_MARGIN;
        unsigned c=px>=0&&py>=0&&px<SOM_RIG_BOX&&py<SOM_RIG_BOX?img[py][px]:0u;
        if(edit&&edit->px[y][x]!=0xFFu)c=edit->px[y][x];
        if(c){on[y][x]=1;som_look_pal_rgb(pal[who],c,out[y][x]);}
    }
    if(f)for(unsigned i=0;i<f->n;i++){
        const int x=f->px[i].x+SOM_EDIT_MARGIN,y=f->px[i].y+SOM_EDIT_MARGIN;
        on[y][x]=2;out[y][x][0]=f->px[i].r;out[y][x][1]=f->px[i].g;out[y][x][2]=f->px[i].b;
    }
    return f;
}
static void blit(int ox,int oy,int s,uint8_t out[BOX][BOX][3],uint8_t on[BOX][BOX]){
    for(int y=0;y<BOX;y++)for(int x=0;x<BOX;x++)if(on[y][x])rect(ox+s*x,oy+s*y,s,s,out[y][x]);
}
static void add_picture(unsigned who,int weapon,unsigned frame,unsigned flags,unsigned view){
    SomArtPiece p[20];SomArtRom g=rom;
    const unsigned n=som_art_pieces(&g,who,weapon,frame,flags,p);
    static Pic q;
    if(g.bad||!som_rig_canvas(&g,p,n,q.img,NULL,NULL))return;
    q.fp=som_rig_fingerprint(&q.img[0][0],sizeof(q.img),who);q.view=view;
    for(unsigned i=0;i<npics[who];i++)if(pics[who][i].fp==q.fp)return;
    if(npics[who]<sizeof(pics[0])/sizeof(pics[0][0]))pics[who][npics[who]++]=q;
}
static void collect(void){
    for(unsigned who=0;who<3u;who++)for(int weapon=0;weapon<8;weapon++)for(unsigned attack=0;attack<2u;attack++)
        for(unsigned code=0;code<(attack?40u:0x36u);code++)for(unsigned dir=0;dir<3u;dir++){
            SomArtRom g=rom;SomArtStep st[256];
            const unsigned n=som_art_script(&g,attack?som_art_attacks(weapon):SOM_ART_POSES,code,dir,st);
            if(g.bad)continue;
            for(unsigned s=0;s<n;s++)for(unsigned m=0;m<(dir==2u?2u:1u);m++)
                add_picture(who,weapon,st[s].frame,st[s].flags^(m?0x20u:0u),dir==2u?(m?SOM_RIG_LEFT:SOM_RIG_RIGHT):dir);
        }
}
static int load(const char *path){
    FILE *f=fopen(path,"rb");if(!f)return 0;
    size_t n=fread(rom_data,1,sizeof(rom_data),f);fclose(f);
    const size_t off=n%1024u==512u?512u:0u;
    rom=(SomArtRom){rom_data+off,n-off,0};
    for(unsigned who=0;who<3u;who++){uint16_t c[15];som_art_colours(&rom,who,c);for(unsigned i=0;i<15u;i++){pal[who][2u*i+2u]=(uint8_t)c[i];pal[who][2u*i+3u]=(uint8_t)(c[i]>>8);}}
    return !rom.bad;
}
static SomHeadPack heads;static SomHeadRig hrigs[SOM_HEADS_MAX];static SomHeadCache hcache;
static void load_heads(const char *path){
    static uint8_t b[10u+SOM_HEADS_MAX*SOM_HEAD_ENTRY];FILE *f=path?fopen(path,"rb"):NULL;if(!f)return;
    const size_t n=fread(b,1,sizeof(b),f);fclose(f);
    if(som_heads_parse(&heads,b,n))som_look_heads_apply(&heads,&lib,hrigs);
}
static const SomHairEdit *head_edit(const SomAppearance *a,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint){
    unsigned kind=0;
    if(sscanf(a->hair,"head.%x",&kind)!=1)return NULL;
    for(unsigned i=0;i<heads.count;i++)if(som_head_entry(&heads,i)[0]==kind){
        const SomHeadCacheEntry *c=som_head_dress(&hcache,img,who,hint,som_head_entry(&heads,i),&hrigs[i],pal[who],NULL,0);
        return c?&c->edit:NULL;
    }
    return NULL;
}
static int failures;
#define CHECK(ok,...) do{if(!(ok)){failures++;if(failures<400){printf("FAIL ");printf(__VA_ARGS__);printf("\n");}}}while(0)
static int upright(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who){return som_rig_orientation(img,who)==0u;}
static void check(void){
    static uint8_t out[BOX][BOX][3],on[BOX][BOX],out2[BOX][BOX][3],on2[BOX][BOX];
    unsigned long rigs=0,dressed=0,lack=0,hidden=0,empty=0;
    for(unsigned who=0;who<3u;who++){
        printf("%s: %u pictures\n",som_body_templates[who].asset_id,npics[who]);
        SomAppearance plain;som_appearance_init(&plain);
        for(unsigned i=0;i<npics[who];i++){
            const Pic *p=&pics[who][i];
            const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])p->img;
            /* a plain look changes nothing */
            const SomLookFrame *f=dress(img,who,p->view,&plain,NULL,out,on);
            if(!f)continue;
            {   /* the places of the body in their order, inside the picture: a skull at the feet is a wrong eye */
                const SomFrameRig *r=&f->rig;
                const int h=r->opaque.b-r->opaque.t+1;
                rigs++;
                if(!r->orient&&h>=18){
                    int low=r->eyes&&r->eye.y-r->opaque.t>h*(who==2u?68:60)/100;
                    for(int y=r->eye.y-1;low&&y<=r->eye.y+1;y++)for(int x=r->eye.x-4;x<=r->eye.x+4;x++)   /* crouched or upside down: a face down there */
                        if(som_rig_class_at(&img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y)==SOM_PX_SKIN){low=0;break;}
                    CHECK(!low,"%s rig: crown %d eye %d chin %d neck %d pelvis %d in %d..%d, view %s, picture %u (%016llx)",som_body_templates[who].asset_id,
                          r->crown.y,r->eye.y,r->chin.y,r->neck.y,r->pelvis.y,r->opaque.t,r->opaque.b,som_look_view_names[r->view&3u],i,(unsigned long long)p->fp);
                }
            }
            CHECK(f->n==0,"plain look drew %u pixels on %016llx",f->n,(unsigned long long)p->fp);
            for(unsigned a=0;a<lib.count;a++){
                const SomLookAsset *as=&lib.asset[a];
                for(unsigned side=0;side<(as->sided?2u:1u);side++){
                    SomAppearance l=plain;som_look_id_set(l.item[as->slot].id,as->id);l.item[as->slot].side=(uint8_t)side;
                    f=dress(img,who,p->view,&l,NULL,out,on);
                    if(!f)continue;
                    dressed++;lack+=f->lack!=0;hidden+=f->hidden!=0;
                    CHECK(f->n<SOM_LOOK_PIXELS,"%s overflows",as->id);
                    /* seen in a mirror: the picture flipped, worn on the other side, is this drawing flipped */
                    if((as->sided||as->mirror_safe)&&(f->rig.view==SOM_RIG_LEFT||f->rig.view==SOM_RIG_RIGHT)&&upright(img,who)&&f->rig.eyes){
                        static uint8_t flip[SOM_RIG_BOX][SOM_RIG_BOX];
                        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)flip[y][x]=img[y][SOM_RIG_BOX-1-x];
                        SomAppearance m=l;m.item[as->slot].side=(uint8_t)(side^1u);if(!as->sided)m.item[as->slot].side=0;
                        const unsigned hint=f->rig.view^1u;const unsigned n1=f->n;
                        const SomLookFrame *g=dress((const uint8_t(*)[SOM_RIG_BOX])flip,who,hint,&m,NULL,out2,on2);
                        if(g&&g->rig.view==hint&&g->rig.eyes)CHECK(g->n+n1/3u+4u>=n1&&n1+g->n/3u+4u>=g->n,"%s side %u: %u px here, %u in the mirror (%016llx)",as->id,side,n1,g->n,(unsigned long long)p->fp);
                    }
                    /* an eye item faces the viewer only on its own side */
                    if(as->slot==SOM_LS_SCAR&&f->rig.eyes&&upright(img,who)){
                        const unsigned v=som_rig_measure_hero(img,who,p->view,&(SomFrameRig){0})?f->rig.view:9u;
                        if(v==SOM_RIG_RIGHT)CHECK((f->n>0)==(side==1u),"%s side %u shows on the wrong profile",as->id,side);
                        if(v==SOM_RIG_LEFT)CHECK((f->n>0)==(side==0u),"%s side %u shows on the wrong profile",as->id,side);
                        if(v==SOM_RIG_FRONT){
                            int sum=0;for(unsigned k=0;k<f->n;k++)sum+=2*f->px[k].x;
                            const int mid=f->socket.x2[SOM_LK_FACE][0]*(int)f->n;
                            CHECK(side?sum<mid:sum>mid,"%s side %u on the wrong eye from the front (%016llx)",as->id,side,(unsigned long long)p->fp);
                        }
                    }
                    if(!f->n&&!f->lack&&!f->hidden)empty++;
                }
            }
        }
    }
    printf("%lu pictures measured\n",rigs);
    printf("%lu dressed pictures: %lu with a view nobody drew, %lu with a hidden socket, %lu with nothing to show\n",dressed,lack,hidden,empty);
}
/* Every build on every picture: the feet stay, the face keeps its pixels, nothing is torn off. */
static void check_bodies(void){
    static SomBodyCache bodies;unsigned long shaped=0,refused=0;
    for(unsigned who=0;who<3u;who++)for(unsigned i=0;i<npics[who];i++){
        const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img;
        SomFrameRig r,q;
        if(!som_rig_measure_hero(img,who,pics[who][i].view,&r))continue;
        unsigned face=0;for(int y=0;y<r.neck.y&&y<SOM_RIG_BOX;y++)for(int x=r.eye.x-7<0?0:r.eye.x-7;x<=r.eye.x+7&&x<SOM_RIG_BOX;x++)face+=som_rig_class_at(&img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y)==SOM_PX_EYE;
        for(unsigned b=1;b<SOM_BUILDS;b++){
            const SomBodyShaped *s=som_body_shape(&bodies,som_look_builds[b],who,pics[who][i].view,img,NULL,b);
            if(!s){refused++;continue;}
            shaped++;
            const uint8_t (*o)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])s->img;
            unsigned now=0;int cut=0,low=-1,low0=-1;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                if(y<=r.neck.y+s->sy+3||r.orient)now+=som_rig_class_at(&o[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y)==SOM_PX_EYE;
                if(o[y][x]&&y>low)low=y;
                if(img[y][x]&&y>low0)low0=y;
                const unsigned e=s->edit.px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];cut|=(e==0xFFu?0u:e)!=o[y][x];
            }
            CHECK(!cut,"%s %s: the edit is not the picture (%016llx)",som_look_body_names[who],som_look_build_names[b],(unsigned long long)pics[who][i].fp);
            if(r.orient)continue;
            CHECK(low-s->sy==low0,"%s %s: feet moved %d (%016llx)",som_look_body_names[who],som_look_build_names[b],low-s->sy-low0,(unsigned long long)pics[who][i].fp);
            if(r.eyes&&r.eye.y<r.neck.y)CHECK(now>=face,"%s %s: %u of %u eye pixels left (%016llx)",som_look_body_names[who],som_look_build_names[b],now,face,(unsigned long long)pics[who][i].fp);
            if(r.eyes&&som_rig_measure_hero(o,who,pics[who][i].view,&q))
                CHECK(q.view==r.view,"%s %s: seen from another side (%016llx)",som_look_body_names[who],som_look_build_names[b],(unsigned long long)pics[who][i].fp);
        }
    }
    printf("bodies: %lu shaped pictures, %lu refused\n",shaped,refused);
}
/* A head whose front hides an eye hides that eye in every picture that shows
 * it, and never the other one from the front. Each head's profile is its own. */
static void check_heads(void){
    static uint8_t out[BOX][BOX][3],on[BOX][BOX];
    unsigned long eyes=0,shown=0,pairs=0;
    /* the heads with a covered eye, then every covering item on each side */
    for(unsigned h=0;h<lib.heads+2u*lib.count;h++){
        const SomLookHead *k=h<lib.heads?&lib.head[h]:NULL;
        const SomLookAsset *t=k?NULL:&lib.asset[(h-lib.heads)/2u];
        if(k?!k->covers||!heads.count:!t->covers)continue;
        const unsigned covered=k?k->covers-1u:(h-lib.heads)&1u;
        SomAppearance a;som_appearance_init(&a);
        if(k)snprintf(a.hair,sizeof(a.hair),"head.%02x",(unsigned)k->kind);
        else{som_look_id_set(a.item[t->slot].id,t->id);a.item[t->slot].side=(uint8_t)covered;}
        for(unsigned who=0;who<3u;who++)for(unsigned i=0;i<npics[who];i++){
            const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img;
            const SomLookFrame *f=dress(img,who,pics[who][i].view,&a,head_edit(&a,img,who,pics[who][i].view),out,on);
            if(!f||f->rig.orient||!f->rig.eyes)continue;
            unsigned open=0,other=0;
            for(int y=f->rig.skull.y-3;y<=f->rig.skull.y+3;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                if(som_rig_class_at(&img[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,x,y)!=SOM_PX_EYE)continue;
                const unsigned v=f->rig.view;
                if(v!=SOM_RIG_LEFT&&v!=SOM_RIG_RIGHT&&v!=SOM_RIG_FRONT)continue;
                const int left=v==SOM_RIG_LEFT||(v==SOM_RIG_FRONT&&2*x>f->socket.x2[SOM_LK_FACE][0]);
                const int drawn=on[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]==2;
                if((unsigned)!left!=covered){other++;open+=!drawn;continue;}
                eyes++;
                if(!drawn){shown++;
                    CHECK(0,"%s on %s: the covered %s eye shows, %s view (%016llx)",k?a.hair:t->id,som_body_templates[who].asset_id,
                          covered?"right":"left",som_look_view_names[v],(unsigned long long)pics[who][i].fp);}
            }
            if(other){pairs++;CHECK(open,"%s on %s: the open %s eye is hidden, %s view (%016llx)",k?a.hair:t->id,som_body_templates[who].asset_id,
                          covered?"left":"right",som_look_view_names[f->rig.view&3u],(unsigned long long)pics[who][i].fp);}
        }
    }
    unsigned from[5]={0};
    for(unsigned i=0;i<heads.count;i++)for(unsigned v=0;v<4u;v++)from[som_head_entry(&heads,i)[SOM_HEAD_FROM+v]%5u]++;
    printf("heads: %u, views: %u the game's, %u mirrored (same on both sides), %u completed by hand, %u stand-ins under a fringe, %u missing\n",
           heads.count,from[SOM_HEAD_ROM],from[SOM_HEAD_MIRROR],from[SOM_HEAD_AUTHORED],from[SOM_HEAD_STANDIN],from[SOM_HEAD_NONE]);
    printf("covered eyes: %lu pixels looked at, %lu show; open eyes: %lu pictures\n",eyes,shown,pairs);
}
int main(int argc,char **argv){
    if(argc<3||!load(argv[1])){fprintf(stderr,"usage: som_look_tool ROM sheet|look|check|bench ...\n");return 2;}
    som_look_pack_parse(&lib,som_look_base);
    if(!strcmp(argv[2],"sheet")&&argc>4){static char t[1u<<20];FILE *f=fopen(argv[4],"rb");if(f){t[fread(t,1,sizeof(t)-1u,f)]=0;fclose(f);som_look_pack_parse(&lib,t);}}
    for(unsigned i=0;i<lib.notes;i++)printf("pack: %s\n",lib.note[i]);
    printf("%u assets, %u errors, %u bytes of art\n",lib.count,lib.errors,lib.art_used);
    static uint8_t out[BOX][BOX][3],on[BOX][BOX];
    if(!strcmp(argv[2],"sheet")){
        const int S=3,W=36*S,H=44*S,C=2;
        const int rows=(int)(lib.count+(unsigned)C-1u)/C;
        sheet(W*12*C,H*rows);
        for(unsigned a=0;a<lib.count;a++){
            SomAppearance l;som_appearance_init(&l);som_look_id_set(l.item[lib.asset[a].slot].id,lib.asset[a].id);
            for(unsigned who=0;who<3u;who++)for(unsigned v=0;v<4u;v++){
                static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];const unsigned view=(const unsigned[]){1,2,0,3}[v];
                if(!som_rig_standing(rom.rom,rom.size,who,view,img))continue;
                (void)dress((const uint8_t(*)[SOM_RIG_BOX])img,who,view,&l,NULL,out,on);
                blit(((int)(a%(unsigned)C)*12+(int)(who*4u+v))*W-3*S+(who==1u&&(view==0||view==1)?-8*S:who==2u&&view!=SOM_RIG_RIGHT?-8*S:0),(int)(a/(unsigned)C)*H-1*S,S,out,on);
            }
            printf("%2u %-16s %s\n",a,lib.asset[a].id,lib.asset[a].name);
        }
        return !sheet_write(argv[3]);
    }
    if(!strcmp(argv[2],"look")&&argc>=5){
        static char t[65536];FILE *f=fopen(argv[3],"rb");if(!f)return 2;
        t[fread(t,1,sizeof(t)-1u,f)]=0;fclose(f);
        load_heads(argc>5?argv[5]:NULL);
        SomAppearance l[3];for(unsigned i=0;i<3u;i++)som_appearance_init(&l[i]);
        if(!som_party_looks_parse(t,l)){if(!som_appearance_parse(t,&l[0],NULL)){fprintf(stderr,"no look in %s\n",argv[3]);return 2;}l[1]=l[2]=l[0];}
        collect();
        const int S=2,W=52*S,H=50*S,C=18;
        const unsigned step=argc>6?(unsigned)atoi(argv[6]):6u;
        int row=0;for(unsigned who=0;who<3u;who++)row+=(int)((npics[who]/step+C)/C);
        sheet(W*C,H*row);row=0;
        for(unsigned who=0;who<3u;who++){
            int k=0;
            for(unsigned i=0;i<npics[who];i+=step,k++){
                const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img;
                (void)dress(img,who,pics[who][i].view,&l[who],head_edit(&l[who],img,who,pics[who][i].view),out,on);
                blit(k%C*W,(row+k/C)*H,S,out,on);
            }
            row+=(k+C-1)/C;
        }
        return !sheet_write(argv[4]);
    }
    if(!strcmp(argv[2],"bodies")&&argc>3){
        const int S=3,W=34*S,H=42*S;static SomBodyCache bodies;
        sheet(W*12,H*(int)SOM_BUILDS*2);
        for(unsigned b=0;b<SOM_BUILDS;b++)for(unsigned walk=0;walk<2u;walk++)for(unsigned who=0;who<3u;who++)for(unsigned v=0;v<4u;v++){
            static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];const unsigned view=(const unsigned[]){1,2,0,3}[v];
            SomArtRom g=rom;SomArtStep st[256];SomArtPiece p[20];
            const unsigned n=som_art_script(&g,SOM_ART_POSES,walk,view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u,st);if(!n||g.bad)continue;
            const unsigned m=som_art_pieces(&g,who,0,st[walk?1u%n:0].frame,st[walk?1u%n:0].flags^(view==SOM_RIG_LEFT?0x20u:0u),p);
            if(!som_rig_canvas(&g,p,m,img,NULL,NULL))continue;
            SomAppearance a;som_appearance_init(&a);
            const SomBodyShaped *s=b?som_body_shape(&bodies,som_look_builds[b],who,view,(const uint8_t(*)[SOM_RIG_BOX])img,NULL,b):NULL;
            const SomLookFrame *f=dress(s?(const uint8_t(*)[SOM_RIG_BOX])s->img:(const uint8_t(*)[SOM_RIG_BOX])img,who,view,&a,s?&s->edit:NULL,out,on);
            if(!f)continue;
            const int cx=(f->socket.x2[SOM_LK_WAIST][0]>>1)+SOM_EDIT_MARGIN,gy=f->rig.ground.y+SOM_EDIT_MARGIN;
            for(int y=0;y<BOX;y++)for(int x=0;x<BOX;x++)if(on[y][x])rect((int)(who*4u+v)*W+(x-cx+17)*S,(int)(2u*b+walk)*H+(y-gy+39)*S,S,S,out[y][x]);
        }
        return !sheet_write(argv[3]);
    }
    if(!strcmp(argv[2],"template")&&argc>4){          /* the standing body from four sides, and where its sockets are */
        const int who=som_look_name_index(som_look_body_names,3u,argv[3]);char path[512];
        snprintf(path,sizeof(path),"%s.txt",argv[4]);FILE *t=who>=0?fopen(path,"w"):NULL;
        if(!t){printf("template boy|girl|sprite PREFIX\n");return 2;}
        for(unsigned view=0;view<4u;view++){
            SomArtRom g=rom;SomArtStep st[256];SomArtPiece p[20];static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
            const unsigned dir=view==SOM_RIG_LEFT?2u:view;
            if(!som_art_script(&g,SOM_ART_POSES,0u,dir,st)||g.bad)return 1;
            const unsigned n=som_art_pieces(&g,(unsigned)who,0,st[0].frame,st[0].flags^(view==SOM_RIG_LEFT?0x20u:0u),p);
            SomFrameRig r;SomLookSockets s;
            if(!som_rig_canvas(&g,p,n,img,NULL,NULL)||!som_rig_measure_hero((const uint8_t(*)[SOM_RIG_BOX])img,(unsigned)who,view,&r))return 1;
            som_look_sockets((const uint8_t(*)[SOM_RIG_BOX])img,(unsigned)who,&r,&s);
            for(unsigned k=0;k<SOM_LK_COUNT;k++)if(s.ok[k][0])      /* the canvas has a margin of 8 all round */
                fprintf(t,"socket %s %s %d %d\n",som_look_view_names[view],som_look_socket_names[k],(s.x2[k][0]>>1)+SOM_EDIT_MARGIN,s.y[k][0]+SOM_EDIT_MARGIN);
            sheet(BOX,BOX);const uint8_t bg[3]={255,0,255};rect(0,0,BOX,BOX,bg);
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){uint8_t c[3];som_look_pal_rgb(pal[who],img[y][x],c);rect(x+SOM_EDIT_MARGIN,y+SOM_EDIT_MARGIN,1,1,c);}
            snprintf(path,sizeof(path),"%s-%s.ppm",argv[4],som_look_view_names[view]);
            if(!sheet_write(path))return 1;
            free(canvas);
        }
        fclose(t);return 0;
    }
    if(!strcmp(argv[2],"headpack")&&argc>3){
        static uint8_t b[SOM_HEAD_GEN_SIZE];struct timespec t0,t1;
        clock_gettime(CLOCK_MONOTONIC,&t0);const size_t n=som_head_pack_make(rom.rom,rom.size,b);clock_gettime(CLOCK_MONOTONIC,&t1);
        FILE *f=fopen(argv[3],"wb");if(!n||!f)return 1;
        fwrite(b,1,n,f);fclose(f);printf("%u heads, %.1f ms\n",b[8],(double)(t1.tv_sec-t0.tv_sec)*1e3+(double)(t1.tv_nsec-t0.tv_nsec)/1e6);
        return 0;
    }
    if(!strcmp(argv[2],"heads")&&argc>4){
        load_heads(argv[3]);
        const int all=argc>5,S=3,W=30*S,H=34*S,C=all?2:1;
        unsigned list[SOM_HEADS_MAX],n=0;
        for(unsigned i=0;i<heads.count;i++)if(all||som_look_head_of(&lib,som_head_entry(&heads,i)[0]))list[n++]=i;
        sheet(W*12*C,H*(int)((n+(unsigned)C-1u)/(unsigned)C));
        for(unsigned i=0;i<n;i++){
            SomAppearance a;som_appearance_init(&a);snprintf(a.hair,sizeof(a.hair),"head.%02x",(unsigned)som_head_entry(&heads,list[i])[0]);
            const uint8_t *e=som_head_entry(&heads,list[i]);
            printf("%2u %s back %u front %u right %u left %u\n",i,a.hair,e[SOM_HEAD_FROM],e[SOM_HEAD_FROM+1],e[SOM_HEAD_FROM+2],e[SOM_HEAD_FROM+3]);
            for(unsigned who=0;who<3u;who++)for(unsigned v=0;v<4u;v++){          /* front, his right, back, his left */
                static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];const unsigned view=(const unsigned[]){1,2,0,3}[v];
                if(!som_rig_standing(rom.rom,rom.size,who,view,img))continue;
                const SomLookFrame *f=dress((const uint8_t(*)[SOM_RIG_BOX])img,who,view,&a,head_edit(&a,(const uint8_t(*)[SOM_RIG_BOX])img,who,view),out,on);
                if(!f)continue;
                const int cx=f->rig.skull.x+SOM_EDIT_MARGIN,cy=f->rig.skull.y+SOM_EDIT_MARGIN;
                for(int y=cy-15;y<cy+19;y++)for(int x=cx-15;x<cx+15;x++)if(x>=0&&y>=0&&x<BOX&&y<BOX&&on[y][x])
                    rect((int)((i%(unsigned)C)*12u+who*4u+v)*W+(x-cx+15)*S,(int)(i/(unsigned)C)*H+(y-cy+15)*S,S,S,out[y][x]);
            }
        }
        return !sheet_write(argv[4]);
    }
    collect();
    if(!strcmp(argv[2],"rig")&&argc>4){              /* rig LIST OUT: pictures by "fingerprint who" lines, eye and crown marked */
        FILE *f=fopen(argv[3],"r");if(!f)return 2;
        sheet(10*150,6*150);unsigned long long fp;unsigned who,k=0;
        static uint8_t o[BOX][BOX][3],on[BOX][BOX];SomAppearance plain;som_appearance_init(&plain);
        while(fscanf(f,"%llx %u",&fp,&who)==2&&k<60u)for(unsigned i=0;who<3u&&i<npics[who];i++)if(pics[who][i].fp==fp){
            const SomLookFrame *q=dress((const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img,who,pics[who][i].view,&plain,NULL,o,on);
            const int ox=(int)(k%10u)*150-22,oy=(int)(k/10u)*150-20;k++;
            blit(ox,oy,3,o,on);
            if(q&&!q->rig.orient)for(int e=-6;e<=6;e+=12){
                rect(ox+3*(q->rig.eye.x+SOM_EDIT_MARGIN+e),oy+3*(q->rig.eye.y+SOM_EDIT_MARGIN),6,3,(const uint8_t[3]){255,0,255});
                rect(ox+3*(q->rig.neck.x+SOM_EDIT_MARGIN+e),oy+3*(q->rig.neck.y+SOM_EDIT_MARGIN),6,3,(const uint8_t[3]){0,255,255});}
        }
        fclose(f);return !sheet_write(argv[4]);
    }
    if(!strcmp(argv[2],"bench")){
        SomAppearance l;som_appearance_init(&l);
        static const char *const wear[]={"fringe.veil","rear.long","head.feather","face.patch","beard.short","ear.hoop","neck.scarf","shoulder.plate","cloak.long","waist.satchel"};
        for(unsigned i=0;i<sizeof(wear)/sizeof(wear[0]);i++){const int a=som_look_find(&lib,wear[i]);if(a>=0)som_look_id_set(l.item[lib.asset[a].slot].id,wear[i]);}
        for(unsigned i=SOM_LC_EYES;i<SOM_LC_COUNT;i++)l.colour[i]=(SomLookColour){1,(uint8_t)(40u*i),120,90};
        struct timespec t0,t1;unsigned long n=0;
        clock_gettime(CLOCK_MONOTONIC,&t0);
        for(unsigned r=0;r<4u;r++)for(unsigned who=0;who<3u;who++)for(unsigned i=0;i<npics[who];i++){
            SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img,NULL,pal[who],&l,&lib,who,pics[who][i].view,0,0,255u};
            n+=som_look_dress(&cache,&in,0)!=NULL;
        }
        clock_gettime(CLOCK_MONOTONIC,&t1);
        const double miss=((double)(t1.tv_sec-t0.tv_sec)*1e6+(double)(t1.tv_nsec-t0.tv_nsec)/1e3)/(double)n;
        clock_gettime(CLOCK_MONOTONIC,&t0);unsigned long px=0,m=0;
        for(unsigned r=0;r<20000u;r++)for(unsigned who=0;who<3u;who++){
            const Pic *p=&pics[who][r%8u];
            SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])p->img,NULL,pal[who],&l,&lib,who,p->view,0,0,255u};
            const SomLookFrame *f=som_look_dress(&cache,&in,0);if(f){px+=f->n;m++;}
        }
        clock_gettime(CLOCK_MONOTONIC,&t1);
        printf("bench: new picture %.1f us, cached %.2f us, %.0f pixels a hero (10 items, all colours)\n",miss,
               ((double)(t1.tv_sec-t0.tv_sec)*1e6+(double)(t1.tv_nsec-t0.tv_nsec)/1e3)/(double)m,(double)px/(double)m);
        return 0;
    }
    if(argc>3)load_heads(argv[3]);
    check_heads();
    check_bodies();
    check();
    printf("%s: %d failures\n",failures?"FAILED":"ok",failures);
    return failures!=0||lib.errors!=0;
}
