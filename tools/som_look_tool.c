/* Contact sheets and checks of the look compositor over every hero picture of
 * your own ROM (docs/SOM-APPEARANCE.md). Pictures hold ROM art: keep them in
 * build/, never commit them.
 *
 *   som_look_tool ROM sheet OUT.ppm [PACK]        every asset on every body, four views
 *   som_look_tool ROM look LOOK.txt OUT.ppm [HEADS]   one look over every animation picture
 *   som_look_tool ROM hats LOOK.txt OUT.ppm HEADS   every head piece on that look, three heroes, four views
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
static const SomFrameRig *body_rig;        /* set while a shaped body is dressed */
/* A picture dressed exactly as play does it: index edit, then the look's pixels. */
static const SomLookFrame *dress(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,const SomAppearance *a,
                                 const SomHairEdit *edit,uint8_t out[BOX][BOX][3],uint8_t on[BOX][BOX]){
    SomLookInput in={img,edit,pal[who],a,&lib,who,hint,0u,0u,255u,body_rig};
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
    /* the story's frames, which no animation names (som_rig_db_make.h) */
    for(unsigned who=0;who<3u;who++)for(int weapon=0;weapon<8;weapon++)for(unsigned frame=0;frame<256u;frame++)for(unsigned m=0;m<2u;m++){
        SomArtRom g=rom;SomArtPiece p[20];static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];SomFrameRig r;
        const unsigned id=som_art_w(&g,0xD1,som_art_16(&g,0x10FFD0u+2u*(unsigned)weapon)+2u*frame)>>8;
        if(id==56u||id==57u||id==203u)continue;            /* pieces, no hero */
        const unsigned n=som_art_pieces(&g,who,weapon,frame,m?0x20u:0u,p);
        if(!g.bad&&som_rig_canvas(&g,p,n,img,NULL,NULL)&&som_rig_find((const uint8_t(*)[SOM_RIG_BOX])img,who,&r))add_picture(who,weapon,frame,m?0x20u:0u,r.view);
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
static const SomHairEdit *hair_only(const SomAppearance *a,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint){
    unsigned kind=0;
    for(unsigned s=1;s<SOM_LOOK_OWN_IDS;s++)if(!strcmp(a->hair,som_look_own_ids[s])){          /* our own styles, as in play */
        static SomHairEdit own;
        const unsigned facing=hint==SOM_RIG_BACK?0u:hint==SOM_RIG_FRONT?1u:hint==SOM_RIG_LEFT?0x82u:2u;
        return som_hair_style_edit(s,who,img,0,0,facing,&own)?&own:NULL;
    }
    if(sscanf(a->hair,"head.%x",&kind)!=1)return NULL;
    for(unsigned i=0;i<heads.count;i++)if(som_head_entry(&heads,i)[0]==kind){
        const SomHeadCacheEntry *c=som_head_dress(&hcache,img,who,hint,som_head_entry(&heads,i),&hrigs[i],pal[who],NULL,0);
        return c?&c->edit:NULL;
    }
    return NULL;
}
static const SomHairEdit *head_edit(const SomAppearance *a,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint){
    static SomHatCache hats;const SomHairEdit *hair=hair_only(a,img,who,hint);
    const unsigned facing=hint==SOM_RIG_BACK?0u:hint==SOM_RIG_FRONT?1u:hint==SOM_RIG_LEFT?0x82u:2u;
    const SomHairEdit *p=som_hat_press(&hats,som_hat_of(&lib,a),who,img,facing,hair,som_hat_salt(a,pal[who]));
    return p?p:hair;
}
static int failures;
#define CHECK(ok,...) do{if(!(ok)){failures++;if(failures<400){printf("FAIL ");printf(__VA_ARGS__);printf("\n");}}}while(0)
/* The bald and the short head are heads: not a cone, not a tower, no spike before the face (2026-12-26). */
static void check_skulls(unsigned who){
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts at;SomFrameRig r;
    for(unsigned style=1;style<3u;style++)for(unsigned v=0;v<4u;v++){
        if(!som_rig_standing(rom.rom,rom.size,who,v,img)||!som_rig_measure_parts((const uint8_t(*)[SOM_RIG_BOX])img,who,v,&r,up,&at))continue;
        SomAppearance a;som_appearance_init(&a);som_look_id_set(a.hair,som_look_own_ids[style]);
        const SomHairEdit *e=head_edit(&a,(const uint8_t(*)[SOM_RIG_BOX])img,who,v);
        CHECK(e!=NULL,"%s %s view %u: nothing drawn",som_look_body_names[who],a.hair,v);
        if(!e)continue;
        int first=0,widest=0,rows=0;const int front=som_head_front(&r,&at);
        for(int y=0;y<r.skull.y-1;y++){
            int l=99,q=-1;
            for(int x=0;x<SOM_RIG_BOX;x++){const uint8_t c=e->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];if(c!=0xFFu&&c){if(x<l)l=x;if(x>q)q=x;}}
            if(q<0)continue;
            if(!first)first=q-l+1;
            if(q-l+1>widest)widest=q-l+1;
            rows++;
            if(front>=0)CHECK(v==SOM_RIG_RIGHT?q<=front+1:l>=front-1,"%s %s view %u row %d: the forehead sticks out",som_look_body_names[who],a.hair,v,y);
        }
        CHECK(first>=4&&first<widest&&widest>=8&&widest<=16&&rows>=6&&rows<=11,"%s %s view %u: a skull %d wide at the top, %d at most, %d rows",som_look_body_names[who],a.hair,v,first,widest,rows);
    }
}
static int upright(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who){SomFrameRig r;return som_rig_measure_hero(img,who,SOM_RIG_RIGHT,&r)&&!r.orient;}
/* one hero's checks can run beside the others' */
static unsigned from,to=3u;
static void check(void){
    static uint8_t out[BOX][BOX][3],on[BOX][BOX],out2[BOX][BOX][3],on2[BOX][BOX];
    unsigned long rigs=0,dressed=0,lack=0,hidden=0,empty=0;
    for(unsigned who=from;who<to;who++){
        printf("%s: %u pictures\n",som_body_templates[who].asset_id,npics[who]);
        check_skulls(who);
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
    for(unsigned who=from;who<to;who++)for(unsigned i=0;i<npics[who];i++){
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
            if(r.orient||r.torso||r.hidden)continue;
            CHECK(low-s->sy==low0,"%s %s: feet moved %d (%016llx)",som_look_body_names[who],som_look_build_names[b],low-s->sy-low0,(unsigned long long)pics[who][i].fp);
            if(r.eyes&&r.eye.y<r.neck.y)CHECK(now>=face,"%s %s: %u of %u eye pixels left (%016llx)",som_look_body_names[who],som_look_build_names[b],now,face,(unsigned long long)pics[who][i].fp);
            /* the rig went with the pixels: the same view, the skull where its eyes went, the neck between head and body */
            q=s->rig;
            CHECK(q.view==r.view&&q.pose==r.pose&&q.source==r.source,"%s %s: seen from another side (%016llx)",som_look_body_names[who],som_look_build_names[b],(unsigned long long)pics[who][i].fp);
            CHECK(abs(q.skull2-2*s->sx-r.skull2)<=2&&q.neck.y-q.skull.y>=r.neck.y-r.skull.y-2&&q.neck.y-q.skull.y<=r.neck.y-r.skull.y+3,
                  "%s %s: skull %d,%d neck %d,%d, was %d,%d %d,%d (%016llx)",som_look_body_names[who],som_look_build_names[b],q.skull2,q.skull.y,q.neck2,q.neck.y,
                  r.skull2,r.skull.y,r.neck2,r.neck.y,(unsigned long long)pics[who][i].fp);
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
        for(unsigned who=from;who<to;who++)for(unsigned i=0;i<npics[who];i++){
            const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img;
            const SomLookFrame *f=dress(img,who,pics[who][i].view,&a,head_edit(&a,img,who,pics[who][i].view),out,on);
            if(!f||f->rig.orient||!f->rig.eyes)continue;
            static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts at;SomFrameRig own;
            if(!som_rig_measure_parts(img,who,pics[who][i].view,&own,up,&at))continue;
            unsigned open=0,other=0;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                if(img[y][x]!=15u||at.at[y][x]!=SOM_PT_FACE)continue;          /* his shoes, cuffs and puffs are white too */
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
    unsigned made[5]={0};
    for(unsigned i=0;i<heads.count;i++)for(unsigned v=0;v<4u;v++)made[som_head_entry(&heads,i)[SOM_HEAD_FROM+v]%5u]++;
    printf("heads: %u, views: %u the game's, %u mirrored (same on both sides), %u completed by hand, %u stand-ins under a fringe, %u missing\n",
           heads.count,made[SOM_HEAD_ROM],made[SOM_HEAD_MIRROR],made[SOM_HEAD_AUTHORED],made[SOM_HEAD_STANDIN],made[SOM_HEAD_NONE]);
    printf("covered eyes: %lu pixels looked at, %lu show; open eyes: %lu pictures\n",eyes,shown,pairs);
}
/* The rig against the pictures themselves, not against its own numbers: his
 * drawn eyes say where the head went from one frame of an animation to the
 * next, the drawn collar where the neck is. A borrowed head has to go exactly
 * as far as the eyes; the neck has to lie between head and clothes, and what
 * is worn on it with it; none of his own hair may stay beside a new head. */
static int drawn_eyes(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *x,int *y,int *n){
    int l=99,r=-1,t=99,b=-1;*n=0;
#define PX(i,j) ((i)>=0&&(j)>=0&&(i)<SOM_RIG_BOX&&(j)<SOM_RIG_BOX?img[j][i]:0u)
    for(int j=0;j<SOM_RIG_BOX;j++)for(int i=0;i<SOM_RIG_BOX;i++){
        if(img[j][i]!=15u)continue;
        int skin=0,cloth=0;
        for(int k=0;k<4;k++){const unsigned c=PX(i+(k==0)-(k==1),j+(k==2)-(k==3));skin|=c>=5u&&c<=7u;cloth|=c==13u||c==14u||c==8u||c==9u;}
        if(!skin||cloth)continue;
        if(i<l)l=i;
        if(i>r)r=i;
        if(j<t)t=j;
        if(j>b)b=j;
        ++*n;
    }
#undef PX
    if(*n<2||r-l>9||b-t>3)return 0;                        /* closed, or something else white */
    *x=l+r;*y=(t+b)/2;return 1;                 /* a tilted head's: the middle of the two */
}
static void check_motion(void){
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],out[BOX][BOX][3],on[BOX][BOX],up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;
    unsigned long frames=0,steps=0,unknown=0,necks=0,worst=0;
    SomAppearance l;som_appearance_init(&l);som_look_id_set(l.item[SOM_LS_NECK].id,"neck.pendant");
    const uint8_t *e=NULL;const SomHeadRig *hr=NULL;
    for(unsigned i=0;i<heads.count;i++)if(som_head_entry(&heads,i)[0]==0xA4u){e=som_head_entry(&heads,i);hr=&hrigs[i];}
    if(!e)return;
    for(unsigned who=from;who<to;who++)for(int w=-1;w<8;w++)for(unsigned code=0;code<(w<0?0x36u:40u);code++)for(unsigned dir=0;dir<4u;dir++){
        SomArtRom g=rom;SomArtStep st[256];const int weapon=w<0?0:w;
        const unsigned n=som_art_script(&g,w<0?SOM_ART_POSES:som_art_attacks(weapon),code,dir>2u?2u:dir,st);
        if(g.bad)continue;
        int had=0,ex=0,ey=0,en=0,hx=0,hy=0,view=-1;
        for(unsigned s=0;s<n;s++){
            SomArtPiece p[20];SomArtRom h=rom;int x0,y0;
            const unsigned m=som_art_pieces(&h,who,weapon,st[s].frame,st[s].flags^(dir==3u?0x20u:0u),p);
            if(h.bad||!som_rig_canvas(&h,p,m,img,&x0,&y0)){had=0;continue;}
            const uint8_t (*im)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])img;
            const uint64_t fp=som_rig_fingerprint(&img[0][0],sizeof(img),who);
            SomFrameRig r;
            if(!som_rig_measure_parts(im,who,SOM_RIG_NONE,&r,up,&q))continue;
            frames++;
            if(r.pose<0){unknown++;CHECK(0,"%s: a picture nobody checked (%016llx)",som_look_body_names[who],(unsigned long long)fp);}
            const SomHeadCacheEntry *c=som_head_dress(&hcache,im,who,SOM_RIG_NONE,e,hr,pal[who],NULL,0);
            if(!c||r.hidden){had=0;continue;}
            /* the neck between what is head and what is body, in the frame of the head */
            int dh=99,db=99,hand=0;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(up[y][x]){
                const int d=abs(2*x-r.neck2)/2>abs(y-r.neck.y)?abs(2*x-r.neck2)/2:abs(y-r.neck.y),t=q.at[y][x];
                if((t==SOM_PT_FACE||t==SOM_PT_HAIR||t==SOM_PT_BAND)&&d<dh)dh=d;
                if((t==SOM_PT_CLOTH||t==SOM_PT_ARM)&&d<db)db=d;
            }
            {SomFrameRig o;som_rig_measure_hero(im,who,SOM_RIG_NONE,&o);const int gx=o.grip.x-(o.neck2>>1),gy=o.grip.y-o.neck.y;hand=(gx||gy)?0:1;}
            necks++;
            const int under=r.neck.y<SOM_RIG_BOX&&r.neck.x>=0&&r.neck.x<SOM_RIG_BOX&&q.at[r.neck.y][r.neck.x]==SOM_PT_HAIR;     /* long hair down his back */
            CHECK(dh<=4&&db<=(under?9:4)&&!hand,"%s pose %d: neck %d from the head, %d from the body%s (%016llx)",som_look_body_names[who],r.pose,dh,db,hand?", in his hand":"",(unsigned long long)fp);
            /* what hangs on it */
            const SomLookFrame *f=dress(im,who,SOM_RIG_NONE,&l,NULL,out,on);
            for(unsigned i=0;f&&i<f->n;i++){SomFrameRig o=r;som_rig_unturn(&o);
                CHECK(abs(f->px[i].x-(o.neck2>>1))<=9&&abs(f->px[i].y-o.neck.y)<=9,"%s pose %d: a pendant's pixel at %d,%d, his neck at %d,%d (%016llx)",som_look_body_names[who],r.pose,f->px[i].x,f->px[i].y,o.neck2>>1,o.neck.y,(unsigned long long)fp);}
            /* no hair of his own left */
            int left=0;SomFrameRig o=r;(void)o;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                const SomAnatomyPoint a=som_rig_turn((SomAnatomyPoint){(int16_t)x,(int16_t)y},4u-r.orient,SOM_RIG_BOX);
                left+=q.at[y][x]==SOM_PT_HAIR&&c->edit.px[a.y+SOM_EDIT_MARGIN][a.x+SOM_EDIT_MARGIN]==0xFFu;
            }
            CHECK(!left,"%s pose %d: %d pixels of his own hair beside the new (%016llx)",som_look_body_names[who],r.pose,left,(unsigned long long)fp);
            /* nor specks of it: small pieces that hung in his hair and now float beside him */
            static uint8_t now[SOM_EDIT_BOX][SOM_EDIT_BOX],done[SOM_EDIT_BOX][SOM_EDIT_BOX];memset(done,0,sizeof(done));
            for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
                const int px=x-SOM_EDIT_MARGIN,py=y-SOM_EDIT_MARGIN;
                now[y][x]=c->edit.px[y][x]!=0xFFu?c->edit.px[y][x]:px>=0&&py>=0&&px<SOM_RIG_BOX&&py<SOM_RIG_BOX?im[py][px]:0u;
            }
            int specks=0;
            for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
                if(!now[y][x]||done[y][x])continue;
                static int16_t st[SOM_EDIT_BOX*SOM_EDIT_BOX];int top=0,size=0;st[top++]=(int16_t)(y*SOM_EDIT_BOX+x);done[y][x]=1;
                while(top){const int at=st[--top],ax=at%SOM_EDIT_BOX,ay=at/SOM_EDIT_BOX;size++;
                    for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){const int nx=ax+i,ny=ay+j;
                        if(nx>=0&&ny>=0&&nx<SOM_EDIT_BOX&&ny<SOM_EDIT_BOX&&now[ny][nx]&&!done[ny][nx]){done[ny][nx]=1;st[top++]=(int16_t)(ny*SOM_EDIT_BOX+nx);}}}
                specks+=size<=4;
            }
            CHECK(!specks,"%s pose %d: %d specks of his own hair float beside the new (%016llx)",som_look_body_names[who],r.pose,specks,(unsigned long long)fp);
            /* from frame to frame as far as the eyes went */
            int x,y,k;const int seen=!r.orient&&r.view!=SOM_RIG_BACK&&drawn_eyes(im,&x,&y,&k);
            if(seen){
                x+=2*x0;y+=y0;const int ax=2*(c->placed.x+x0),ay=c->placed.y+y0;
                if(had&&view==(int)r.view&&k==en){
                    const int dx=abs((ax-hx)-(x-ex)),dy=abs((ay-hy)-(y-ey));steps++;
                    if((unsigned)(dx/2>dy?dx/2:dy)>worst)worst=(unsigned)(dx/2>dy?dx/2:dy);
                    CHECK(dx<=2&&dy<=1,"%s weapon %d animation %u.%u step %u, pose %d: the eyes moved %.1f,%d, the hair %.1f,%d (%016llx)",som_look_body_names[who],w,code,dir,s,r.pose,
                          (x-ex)/2.0,y-ey,(ax-hx)/2.0,ay-hy,(unsigned long long)fp);
                }
                ex=x;ey=y;en=k;hx=ax;hy=ay;view=(int)r.view;had=1;
            }else had=0;
        }
    }
    printf("motion: %lu frames of every animation, %lu unknown, %lu necks; %lu steps with the eyes in both: hair and eyes at most %lu px apart\n",frames,unknown,necks,steps,worst);
}
/* ---- the workbench ---- */
static void mark(int ox,int oy,int s,double x,int y,const uint8_t c[3]){rect(ox+(int)(s*(x+SOM_EDIT_MARGIN)),oy+s*(y+SOM_EDIT_MARGIN),s,s,c);}
static void mark_rig(int ox,int oy,int s,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,const SomFrameRig *r){
    static const uint8_t line[3]={255,240,60},skull[3]={255,40,200},neck[3]={40,255,255},hand[3]={255,140,0},hip[3]={160,255,80},grip[3]={255,255,255},arm[3]={60,140,255};
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){
        uint8_t c[3];som_look_pal_rgb(pal[who],img[y][x],c);for(int i=0;i<3;i++)c[i]=(uint8_t)(c[i]/2u+20u);
        rect(ox+s*(x+SOM_EDIT_MARGIN),oy+s*(y+SOM_EDIT_MARGIN),s,s,c);
    }
    if(r->hidden)return;
    const double x0=r->neck2/2.0,x1=r->skull2/2.0;
    for(int k=0;k<=24;k++)rect(ox+(int)(s*(x0+(x1-x0)*k/24+SOM_EDIT_MARGIN+.25)),oy+(int)(s*(r->neck.y+(r->skull.y-r->neck.y)*k/24.0+SOM_EDIT_MARGIN+.25)),1,1,line);
    mark(ox,oy,s,r->shoulder_l.x,r->shoulder_l.y,arm);mark(ox,oy,s,r->shoulder_r.x,r->shoulder_r.y,arm);
    mark(ox,oy,s,r->hand_l.x,r->hand_l.y,hand);mark(ox,oy,s,r->hand_r.x,r->hand_r.y,hand);mark(ox,oy,s,r->pelvis.x,r->pelvis.y,hip);
    mark(ox,oy,s,r->grip.x,r->grip.y,grip);mark(ox,oy,s,x0,r->neck.y,neck);mark(ox,oy,s,x1,r->skull.y,skull);
}
static void digits(int x,int y,unsigned v){                                   /* 3 x 5 figures, for the pose's number */
    static const uint16_t f[10]={075557,026222,071747,071717,055711,074717,074757,071111,075757,075717};
    static const uint8_t c[3]={255,255,255};char t[12];snprintf(t,sizeof(t),"%u",v);
    for(int k=0;t[k];k++)for(int j=0;j<5;j++)for(int i=0;i<3;i++)if(f[t[k]-'0']>>(14-3*j-i)&1u)rect(x+k*8+2*i,y+2*j,2,2,c);
}
static int workbench(const char *prefix,unsigned who,const SomAppearance *l,char **only,int onlys){
    static uint8_t out[BOX][BOX][3],on[BOX][BOX];static SomHairEdit own;
    collect();
    const char *big=getenv("SOM_SHEET_SCALE");const int S=big&&atoi(big)>1?atoi(big):2,C=S>3?2:3,N=S>3?8:36,P=50*S,panels=7,rows=(N+C-1)/C;int n=0,page=0;char path[512];
    static uint8_t seen[256];memset(seen,0,sizeof(seen));
    for(unsigned pose=0;pose<256u;pose++)for(unsigned i=0;i<npics[who];i++){
        const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img;
        SomFrameRig r,q;
        if(seen[pose]||!som_rig_measure_hero(img,who,pics[who][i].view,&r)||r.pose!=(int)pose)continue;
        if(only){int wanted=0;for(int k=0;k<onlys;k++)wanted|=atoi(only[k])==(int)pose;if(!wanted)continue;}
        seen[pose]=1;
        if(n%N==0){if(n){snprintf(path,sizeof(path),"%s-%d.ppm",prefix,page++);if(!sheet_write(path))return 1;free(canvas);}sheet(P*panels*C,P*rows);}
        const int x=(n%N%C)*P*panels-S*7,y=(n%N/C)*P-S*7;n++;
        SomAppearance plain;som_appearance_init(&plain);
        (void)dress(img,who,pics[who][i].view,&plain,NULL,out,on);blit(x,y,S,out,on);
        digits(x+S*8,y+S*8,pose);
        if(som_rig_measure_hero(img,who,pics[who][i].view|SOM_RIG_GUESS,&q))mark_rig(x+P,y,S,img,who,&q);
        mark_rig(x+2*P,y,S,img,who,&r);
        const unsigned facing=(const unsigned[]){0u,1u,2u,0x82u}[r.view&3u];
        for(unsigned k=0;k<2u;k++){
            const int any=som_hair_style_edit(k?SOM_OWN_PONYTAIL:SOM_OWN_LONG,who,img,0,0,facing,&own);
            (void)dress(img,who,pics[who][i].view,&plain,any?&own:NULL,out,on);blit(x+(3+(int)k)*P,y,S,out,on);
        }
        (void)dress(img,who,pics[who][i].view,l,head_edit(l,img,who,pics[who][i].view),out,on);blit(x+5*P,y,S,out,on);
        for(int b=0;b<BOX;b++)for(int a=0;a<BOX;a++){
            const int px=a-SOM_EDIT_MARGIN,py=b-SOM_EDIT_MARGIN,was=px>=0&&py>=0&&px<SOM_RIG_BOX&&py<SOM_RIG_BOX&&img[py][px];
            static const uint8_t both[3]={225,225,225},gone[3]={220,60,60},new_[3]={60,120,255};
            if(was||on[b][a])rect(x+6*P+S*a,y+S*b,S,S,was&&on[b][a]?both:was?gone:new_);
        }
    }
    if(!n)return 1;
    snprintf(path,sizeof(path),"%s-%d.ppm",prefix,page);return !sheet_write(path);
}
static int sequence(const char *prefix,unsigned who,const SomAppearance *l,char **only,int onlys){
    static uint8_t out[BOX][BOX][3],on[BOX][BOX],img[SOM_RIG_BOX][SOM_RIG_BOX];
    const int S=2,W=52*S,H=52*S,C=18,R=30;int row=0,page=0;char path[512];
    for(int w=-1;w<8;w++){
        if(only){int wanted=0;for(int k=0;k<onlys;k++)wanted|=atoi(only[k])==w;if(!wanted)continue;}
        for(unsigned code=0;code<(w<0?0x36u:40u);code++)for(unsigned dir=0;dir<3u;dir++){
            SomArtRom g=rom;SomArtStep st[256];const int weapon=w<0?0:w;
            const unsigned n=som_art_script(&g,w<0?SOM_ART_POSES:som_art_attacks(weapon),code,dir,st);
            if(g.bad||n<2u)continue;
            if(row==0)sheet(W*C,H*R);
            int k=0,last=-1;
            for(unsigned s=0;s<n&&k<C;s++){
                if((int)(st[s].frame|st[s].flags<<16)==last)continue;
                last=(int)(st[s].frame|st[s].flags<<16);
                SomArtPiece p[20];SomArtRom h=rom;int x0,y0;
                const unsigned m=som_art_pieces(&h,who,weapon,st[s].frame,st[s].flags,p);
                if(h.bad||!som_rig_canvas(&h,p,m,img,&x0,&y0))continue;
                const unsigned view=dir==2u?SOM_RIG_RIGHT:dir;
                {SomFrameRig r;if(getenv("SOM_SHEET_POSES")&&som_rig_measure_hero((const uint8_t(*)[SOM_RIG_BOX])img,who,view,&r))
                    fprintf(stderr,"%u: step %d is pose %d\n",(unsigned)(w+1)*1000u+code*10u+dir,k,r.pose);}
                (void)dress((const uint8_t(*)[SOM_RIG_BOX])img,who,view,l,head_edit(l,(const uint8_t(*)[SOM_RIG_BOX])img,who,view),out,on);
                blit(k*W+(x0-SOM_EDIT_MARGIN+26)*S,row*H+(y0-SOM_EDIT_MARGIN+44)*S,S,out,on);k++;
            }
            if(!k)continue;
            digits(2,row*H+2,(unsigned)(w+1)*1000u+code*10u+dir);
            if(++row==R){snprintf(path,sizeof(path),"%s-%d.ppm",prefix,page++);if(!sheet_write(path))return 1;free(canvas);row=0;}
        }
    }
    if(row){snprintf(path,sizeof(path),"%s-%d.ppm",prefix,page);return !sheet_write(path);}
    return 0;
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
    if(!strcmp(argv[2],"hats")&&argc>5){
        static char t[65536];FILE *f=fopen(argv[3],"rb");if(!f)return 2;
        t[fread(t,1,sizeof(t)-1u,f)]=0;fclose(f);load_heads(argv[5]);
        SomAppearance l[3];for(unsigned i=0;i<3u;i++)som_appearance_init(&l[i]);
        if(!som_party_looks_parse(t,l)){if(!som_appearance_parse(t,&l[0],NULL))return 2;l[1]=l[2]=l[0];}
        const int S=3,W=36*S,H=46*S;int n=1,row=0;
        for(unsigned a=0;a<lib.count;a++)n+=lib.asset[a].slot==SOM_LS_HEAD;
        sheet(W*12,H*n);
        for(int a=-1;a<(int)lib.count;a++){
            if(a>=0&&lib.asset[a].slot!=SOM_LS_HEAD)continue;
            for(unsigned who=0;who<3u;who++)for(unsigned v=0;v<4u;v++){
                static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];const unsigned view=(const unsigned[]){1,2,0,3}[v];
                if(!som_rig_standing(rom.rom,rom.size,who,view,img))continue;
                SomAppearance w=l[who];memset(&w.item[SOM_LS_HEAD],0,sizeof(w.item[0]));
                if(a>=0)som_look_id_set(w.item[SOM_LS_HEAD].id,lib.asset[a].id);
                const SomLookFrame *d=dress((const uint8_t(*)[SOM_RIG_BOX])img,who,view,&w,head_edit(&w,(const uint8_t(*)[SOM_RIG_BOX])img,who,view),out,on);
                if(!d)continue;
                const int cx=(d->socket.x2[SOM_LK_FACE][0]>>1)+SOM_EDIT_MARGIN,gy=d->rig.ground.y+SOM_EDIT_MARGIN;
                for(int y=0;y<BOX;y++)for(int x=0;x<BOX;x++)if(on[y][x])rect((int)(who*4u+v)*W+(x-cx+18)*S,row*H+(y-gy+43)*S,S,S,out[y][x]);
            }
            printf("row %d %s\n",row,a<0?"(none)":lib.asset[a].id);digits(2,row*H+2,(unsigned)row);row++;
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
            body_rig=s?&s->rig:NULL;
            const SomLookFrame *f=dress(s?(const uint8_t(*)[SOM_RIG_BOX])s->img:(const uint8_t(*)[SOM_RIG_BOX])img,who,view,&a,s?&s->edit:NULL,out,on);
            body_rig=NULL;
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
            if(!som_rig_canvas(&g,p,n,img,NULL,NULL))return 1;
            static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;if(!som_rig_measure_parts((const uint8_t(*)[SOM_RIG_BOX])img,(unsigned)who,view,&r,up,&q))return 1;
            memset(&s,0,sizeof(s));som_look_sockets_of(1,(const uint8_t(*)[SOM_RIG_BOX])q.at,(unsigned)who,&r,&s);som_look_sockets_of(0,(const uint8_t(*)[SOM_RIG_BOX])q.at,(unsigned)who,&r,&s);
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
    if((!strcmp(argv[2],"workbench")||!strcmp(argv[2],"sequence"))&&argc>5){
        /* workbench PREFIX HEADS HERO [LOOK [POSE ..]]: every pose: as the game draws it | what the measurement alone
         *   finds | the checked rig, neck to skull | long hair | ponytail | LOOK's head and neckwear | silhouettes
         * sequence PREFIX HEADS HERO [LOOK [WEAPON ..]]: every attack and pose animation, frame after frame */
        const int who=som_look_name_index(som_look_body_names,3u,argv[5]),bench=argv[2][0]=='w';
        if(who<0)return 2;
        load_heads(argv[4]);
        SomAppearance l;som_appearance_init(&l);
        if(argc>6&&strcmp(argv[6],"-")){
            static char t[65536];FILE *f=fopen(argv[6],"rb");SomAppearance all[3];for(unsigned i=0;i<3u;i++)som_appearance_init(&all[i]);
            if(!f)return 2;
            t[fread(t,1,sizeof(t)-1u,f)]=0;fclose(f);
            if(som_party_looks_parse(t,all))l=all[who];else if(!som_appearance_parse(t,&l,NULL))return 2;
        }else{
            snprintf(l.hair,sizeof(l.hair),"head.a4");som_look_id_set(l.item[SOM_LS_NECK].id,"neck.scarf");
        }
        return bench?workbench(argv[3],(unsigned)who,&l,argc>7?argv+7:NULL,argc>7?argc-7:0):sequence(argv[3],(unsigned)who,&l,argc>7?argv+7:NULL,argc>7?argc-7:0);
    }
    if(!strcmp(argv[2],"logged")){                    /* pictures play did not know, against the ones that are checked */
        collect();
        for(int k=3;k<argc;k++){
            FILE *f=fopen(argv[k],"r");char line[128];unsigned long long fp;unsigned who,family,facing;
            if(!f){perror(argv[k]);return 2;}
            while(fgets(line,sizeof(line),f)){
                static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;SomFrameRig r;
                if(sscanf(line,"picture %llx %u %u %x",&fp,&who,&family,&facing)!=4||who>2u)continue;
                for(int y=0;y<SOM_RIG_BOX&&fgets(line,sizeof(line),f);y++)for(int x=0;x<SOM_RIG_BOX&&line[x]>' ';x++)
                    img[y][x]=(uint8_t)(line[x]<='9'?line[x]-'0':line[x]-'A'+10);
                if(!som_rig_measure_parts((const uint8_t(*)[SOM_RIG_BOX])img,who,SOM_RIG_HINT(som_rig_hint(facing),family),&r,up,&q))continue;
                int best=9999,pose=-1;
                for(unsigned i=0;i<npics[who];i++){
                    SomFrameRig o;if(!som_rig_measure_hero((const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img,who,pics[who][i].view,&o))continue;
                    for(int dy=-3;dy<=3;dy++)for(int dx=-3;dx<=3;dx++){
                        int off=0;
                        for(int y=0;y<SOM_RIG_BOX&&off<best;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                            const int u=x+dx,v=y+dy;off+=img[y][x]!=(u>=0&&v>=0&&u<SOM_RIG_BOX&&v<SOM_RIG_BOX?pics[who][i].img[v][u]:0u);
                        }
                        if(off<best){best=off;pose=o.pose;}
                    }
                }
                printf("%016llx %s family %u facing %02X: nearest pose %d, %d pixels off; skull %.1f,%d neck %.1f,%d view %s turn %u source %u\n",fp,som_look_body_names[who],
                       family,facing,pose,best,r.skull2/2.0,r.skull.y,r.neck2/2.0,r.neck.y,som_look_view_names[r.view&3u],r.orient,r.source);
                for(int y=r.opaque.t;y<=r.opaque.b;y++){printf("  ");for(int x=r.opaque.l;x<=r.opaque.r;x++)putchar(up[y][x]?"0123456789ABCDEF"[up[y][x]&15u]:'.');putchar('\n');}
            }
            fclose(f);
        }
        return 0;
    }
    if(!strcmp(argv[2],"picture")){                   /* a picture's colours, parts and rig, by its id */
        static const char part[]=".Hh#Aa=C-";
        collect();
        for(int k=3;k<argc;k++){
            const char *colon=strchr(argv[k],':');                     /* its id, or HERO:POSE */
            uint64_t want=colon?0u:strtoull(argv[k],NULL,16);const int pose=colon?atoi(colon+1):-1;
            for(unsigned who=0;who<3u;who++)for(unsigned i=0;i<npics[who];i++)if(colon?argv[k][0]==som_look_body_names[who][0]:pics[who][i].fp==want){
                SomFrameRig r;static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];static SomRigParts q;
                if(!som_rig_measure_parts((const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img,who,pics[who][i].view,&r,up,&q)||(colon&&r.pose!=pose))continue;
                want=pics[who][i].fp;
                printf("%016llx %s pose %d source %u view %s orient %u torso %u hidden %u eyes %u skull %.1f,%d neck %.1f,%d eye %d,%d pelvis %d,%d ground %d\n",(unsigned long long)want,
                       som_look_body_names[who],r.pose,r.source,som_look_view_names[r.view&3u],r.orient,r.torso,r.hidden,r.eyes,r.skull2/2.0,r.skull.y,r.neck2/2.0,r.neck.y,r.eye.x,r.eye.y,r.pelvis.x,r.pelvis.y,r.ground.y);
                for(int y=r.opaque.t;y<=r.opaque.b;y++){
                    printf("%2d ",y);
                    for(int x=r.opaque.l;x<=r.opaque.r;x++)putchar(up[y][x]?"0123456789ABCDEF"[up[y][x]&15u]:'.');
                    printf("   ");for(int x=r.opaque.l;x<=r.opaque.r;x++)putchar(part[q.at[y][x]<sizeof(part)-1u?q.at[y][x]:0]);
                    putchar('\n');
                }
            }
        }
        return 0;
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
            SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])pics[who][i].img,NULL,pal[who],&l,&lib,who,pics[who][i].view,0,0,255u,NULL};
            n+=som_look_dress(&cache,&in,0)!=NULL;
        }
        clock_gettime(CLOCK_MONOTONIC,&t1);
        const double miss=((double)(t1.tv_sec-t0.tv_sec)*1e6+(double)(t1.tv_nsec-t0.tv_nsec)/1e3)/(double)n;
        clock_gettime(CLOCK_MONOTONIC,&t0);unsigned long px=0,m=0;
        for(unsigned r=0;r<20000u;r++)for(unsigned who=0;who<3u;who++){
            const Pic *p=&pics[who][r%8u];
            SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])p->img,NULL,pal[who],&l,&lib,who,p->view,0,0,255u,NULL};
            const SomLookFrame *f=som_look_dress(&cache,&in,0);if(f){px+=f->n;m++;}
        }
        clock_gettime(CLOCK_MONOTONIC,&t1);
        printf("bench: new picture %.1f us, cached %.2f us, %.0f pixels a hero (10 items, all colours)\n",miss,
               ((double)(t1.tv_sec-t0.tv_sec)*1e6+(double)(t1.tv_nsec-t0.tv_nsec)/1e3)/(double)m,(double)px/(double)m);
        return 0;
    }
    if(argc>3)load_heads(argv[3]);
    if(argc>4){const int who=som_look_name_index(som_look_body_names,3u,argv[4]);if(who<0){fprintf(stderr,"check HEADS boy|girl|sprite\n");return 2;}from=(unsigned)who;to=from+1u;}
    check_heads();
    check_motion();
    check_bodies();
    check();
    printf("%s: %d failures\n",failures?"FAILED":"ok",failures);
    return failures!=0||lib.errors!=0;
}
