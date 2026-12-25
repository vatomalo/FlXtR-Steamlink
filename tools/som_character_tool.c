/* People made and drawn by the core's own code, for tools/som_characters.py.
 * Pictures hold ROM art: keep them in build/, never commit them.
 *   som_character_tool make                       stdin: MAP RECORD KIND lines; every look in full
 *   som_character_tool alike                      people of one map who could be taken for each other
 *   som_character_tool sheet ROM HEADS OUT.ppm OCCASION   a row per person: four views standing, then walking */
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#include "../src/som_char_render.h"
#include "../src/som_head_gen.h"
#include "../src/som_look_base.h"
#include "../src/som_character_base.h"
#include "../src/som_society.h"
static SomCast cast;static SomLookLibrary lib;
typedef struct { unsigned map,record,kind; } Who;
static Who who[1024];static unsigned whos;static SomCharacter people[1024];
static void person(const Who *w,SomCharacter *p){
    const uint32_t id=sc_id(w->map,w->record,w->kind);MpTraits t;sc_traits(id,&t);
    SomCharSpec s={id,0,SOM_PC_VILLAGER,(uint8_t)w->kind,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,SOM_CC_NONE,0,0,(uint16_t)w->map,(uint16_t)w->record,mp_tr(&t,MP_T_CONFIDENCE),NULL};
    som_char_resolve(&cast,&lib,s,NULL,p);
    if(!p->name[0])snprintf(p->name,sizeof(p->name),"%s",sc_name(id));
}
static void make(void){
    static char text[16384];static SomCharacter none;
    memset(&none,0,sizeof(none));som_appearance_init(&none.look);
    for(unsigned i=0;i<whos;i++){
        SomCharacter *p=&people[i];
        char kind[8],id[48],folk[16];snprintf(kind,sizeof(kind),"%02X",who[i].kind);
        snprintf(folk,sizeof(folk),"%s",cast.region[p->region%cast.regions].id);
        snprintf(id,sizeof(id),"%s.%s.%u.%u",folk,cast.job[p->job].id,who[i].map,who[i].record);
        const SomCPerson *a=som_cast_person(&cast,p->key,p->cls);
        printf("person %s %s %u %u %s\nseed %08x\nbody %s\njob %s\n",a?a->id:id,p->name,who[i].map,who[i].record,kind,(unsigned)p->seed,cast.body[p->body].id,cast.job[p->job].id);
        if(p->faction<cast.factions)printf("faction %s\n",cast.faction[p->faction].id);
        printf("age %s\n",som_age_names[p->age%SOM_AGES]);
        const size_t n=som_char_diff(&none,p,text,sizeof(text),1u);
        printf("%sendperson\n",n>1u?text+1:"");
    }
}
/* how many of the things one sees at a glance differ */
static unsigned apart(const SomCharacter *a,const SomCharacter *b){
    SomAppearance x,y;som_char_look(a,SOM_CT_WORK,&x);som_char_look(b,SOM_CT_WORK,&y);
    if(a->body!=b->body)return 9u;
    unsigned n=0;
    n+=2u*(strcmp(x.hair,y.hair)!=0);n+=memcmp(&x.colour[SOM_LC_HAIR],&y.colour[SOM_LC_HAIR],4)!=0;n+=memcmp(&x.colour[SOM_LC_SKIN],&y.colour[SOM_LC_SKIN],4)!=0;
    n+=memcmp(&x.colour[SOM_LC_UPPER],&y.colour[SOM_LC_UPPER],4)!=0;n+=memcmp(&x.colour[SOM_LC_LOWER],&y.colour[SOM_LC_LOWER],4)!=0;n+=x.build!=y.build;
    static const uint8_t seen[]={SOM_LS_TOP,SOM_LS_LEGWEAR,SOM_LS_HEAD,SOM_LS_BEARD,SOM_LS_CLOAK,SOM_LS_NECK,SOM_LS_WAIST,SOM_LS_ORNAMENT};
    for(unsigned i=0;i<sizeof(seen);i++)n+=strcmp(x.item[seen[i]].id,y.item[seen[i]].id)!=0;
    return n;
}
static unsigned alike(void){
    unsigned pairs=0,close=0,compared=0;
    for(unsigned i=0;i<whos;i++)for(unsigned j=i+1u;j<whos;j++)if(who[i].map==who[j].map&&people[i].key!=people[j].key){
        const unsigned d=apart(&people[i],&people[j]);compared++;
        const int own=cast.body[people[i].body].who>2u;         /* a recoloured picture has less to differ in */
        if(d<(own?1u:3u)){pairs++;printf("map %u: %s (record %u) and %s (record %u), kind %02X, %u things apart\n",who[i].map,people[i].name,who[i].record,people[j].name,who[j].record,who[i].kind,d);}
        else close+=d<4u;
    }
    printf("%u people, %u pairs compared, %u close, %u look alike\n",whos,compared,close,pairs);
    return pairs;
}
static uint8_t *px;static unsigned W,H;
static void dot(int x,int y,const uint8_t c[3]){for(int j=0;j<2;j++)for(int i=0;i<2;i++){const int a=2*x+i,b=2*y+j;if(a>=0&&b>=0&&a<(int)W&&b<(int)H)memcpy(px+3u*((unsigned)b*W+(unsigned)a),c,3);}}
static int sheet(int argc,char **argv){
    static uint8_t data[8u<<20],hb[10u+SOM_HEADS_MAX*SOM_HEAD_ENTRY];static SomHeadPack heads;static SomHeadRig rigs[SOM_HEADS_MAX];
    FILE *f=fopen(argv[2],"rb");if(!f){perror(argv[2]);return 1;}
    size_t n=fread(data,1,sizeof(data),f);fclose(f);const size_t off=n%1024u==512u?512u:0u;SomArtRom g={data+off,n-off,0};
    size_t hn=0;f=fopen(argv[3],"rb");if(f){hn=fread(hb,1,sizeof(hb),f);fclose(f);}else hn=som_head_pack_make(data+off,n-off,hb);
    if(som_heads_parse(&heads,hb,hn))som_look_heads_apply(&heads,&lib,rigs);
    const int ctx=argc>5?som_look_name_index(som_ct_names,SOM_CT_COUNT,argv[5]):0;
    const unsigned columns=whos>14u?3u:whos>6u?2u:1u,rows=(whos+columns-1u)/columns;
    enum { CELL=36,WIDE=9*CELL,TALL=48 };
    W=2u*columns*WIDE;H=2u*rows*TALL;px=malloc((size_t)W*H*3u);if(!px)return 1;
    for(size_t i=0;i<(size_t)W*H;i++){px[3u*i]=84;px[3u*i+1u]=122;px[3u*i+2u]=88;}
    const SomCharArt art={&lib,&heads,rigs,NULL,0};struct timespec a,b;double ms=0;unsigned drawn=0,failed=0;
    for(unsigned i=0;i<whos;i++){
        const SomCharacter *p=&people[i];const SomCBody *body=&cast.body[p->body];SomAppearance look;som_char_look(p,(unsigned)(ctx<0?0:ctx),&look);
        const int ox=(int)(i%columns)*WIDE,oy=(int)(i/columns)*TALL+27;
        static const uint8_t views[]={SOM_RIG_FRONT,SOM_RIG_LEFT,SOM_RIG_BACK,SOM_RIG_RIGHT};
        for(unsigned c=0;c<8u;c++){
            const unsigned view=views[c%4u],move=c/4u;const int cx=ox+20+(int)c*CELL;
            uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],pal[32]={0};int l,t;uint16_t col[15];g.bad=0;
            const unsigned kind=body->who<3u?body->who:who[i].kind;
            som_art_colours(&g,kind,col);for(unsigned k=0;k<15u;k++){pal[2u*k+2u]=(uint8_t)col[k];pal[2u*k+3u]=(uint8_t)(col[k]>>8);}
            clock_gettime(CLOCK_MONOTONIC,&a);
            if(body->who<3u){
                static SomCharPicture q;
                if(!som_char_pose(&g,body->who,move,view,2u,7u,img,&l,&t)||!som_char_human(&art,&look,body->who,(const uint8_t(*)[SOM_RIG_BOX])img,l,t,view,pal,0u,&q)){failed++;continue;}
                clock_gettime(CLOCK_MONOTONIC,&b);
                for(int y=0;y<SOM_CHAR_BOX;y++)for(int x=0;x<SOM_CHAR_BOX;x++)if(q.on[y][x])dot(cx+q.left+x,oy+q.top+y,q.rgb[y][x]);
            }else{
                SomArtStep st[256];SomArtPiece pc[20];const unsigned dir=view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u;
                const unsigned m=som_art_script(&g,som_art_actor(&g,kind).ordinary,move,dir,st);if(!m){failed++;continue;}
                const SomArtStep *s=&st[2u%m];const unsigned pn=som_art_pieces(&g,kind,-1,s->frame,s->flags^(view==SOM_RIG_LEFT?0x20u:0u),pc);
                if(g.bad||!som_rig_canvas(&g,pc,pn,img,&l,&t)){failed++;continue;}
                SomNpcPerson np;som_char_folk(&look,&np);static SomNpcFrame nf;
                som_npc_dress((const uint8_t(*)[SOM_RIG_BOX])img,pal,body->role,view,0u,&np,&lib,&nf);clock_gettime(CLOCK_MONOTONIC,&b);
                for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){uint8_t rgb[3];som_look_pal_rgb(pal,img[y][x]&15u,rgb);dot(cx+l+x,oy+t+y,rgb);}
                for(unsigned k=0;k<nf.n;k++){const uint8_t rgb[3]={nf.px[k].r,nf.px[k].g,nf.px[k].b};dot(cx+l+nf.px[k].x,oy+t+nf.px[k].y,rgb);}
            }
            ms+=(double)(b.tv_sec-a.tv_sec)*1e3+(double)(b.tv_nsec-a.tv_nsec)/1e6;drawn++;
        }
        printf("%u.%u %-10s %-12s %-12s %s %s\n",who[i].map,who[i].record,p->name,body->id,cast.job[p->job].id,look.hair,look.item[SOM_LS_TOP].id);
    }
    printf("%u pictures, %u without one, %.3f ms each\n",drawn,failed,drawn?ms/drawn:0.0);
    f=fopen(argv[4],"wb");if(!f){perror(argv[4]);return 1;}
    fprintf(f,"P6\n%u %u\n255\n",W,H);fwrite(px,3,(size_t)W*H,f);fclose(f);return failed!=0u;
}
int main(int argc,char **argv){
    if(argc<2)return 2;
    som_look_pack_parse(&lib,som_look_base);som_cast_parse(&cast,som_character_base);
    if(cast.errors||lib.errors){fprintf(stderr,"cast: %u errors (%s), wardrobe: %u\n",cast.errors,cast.note,lib.errors);return 1;}
    while(whos<1024u&&scanf("%u %u %u",&who[whos].map,&who[whos].record,&who[whos].kind)==3){person(&who[whos],&people[whos]);whos++;}
    if(!strcmp(argv[1],"make")){make();return 0;}
    if(!strcmp(argv[1],"alike")){alike();return 0;}
    if(!strcmp(argv[1],"sheet")&&argc>4)return sheet(argc,argv);
    return 2;
}
