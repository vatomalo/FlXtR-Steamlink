#ifndef FLXTR_SOM_CHAR_RENDER_H
#define FLXTR_SOM_CHAR_RENDER_H
/* A person drawn: the one renderer for the game, the creator and the sheets.
 *
 * People with a human body are pictures of the hero whose body it is, read
 * from the running ROM and dressed by the heroes' own steps: palette, build,
 * hairstyle, look. People in the game's own picture go through som_npc_look.h.
 * Monsters get what their rank and faction give them, at the crown.
 * No I/O, no WRAM, no allocation. */
#include "som_anatomy_rom.h"
#include "som_heads.h"
#include "som_look_heads.h"
#include "som_body_shape.h"
#include "som_hair_styles.h"
#include "som_creator.h"
#include "som_character.h"
#include "som_npc_look.h"
typedef struct { const SomLookLibrary *lib;const SomHeadPack *heads;const SomHeadRig *rigs;const SomRigOverride *fix;size_t fixes; } SomCharArt;
#define SOM_CHAR_BOX SOM_EDIT_BOX
typedef struct {
    int left,top;                          /* the canvas's corner from the person's feet (the actor's origin) */
    uint8_t on[SOM_CHAR_BOX][SOM_CHAR_BOX],rgb[SOM_CHAR_BOX][SOM_CHAR_BOX][3];
} SomCharPicture;

static inline unsigned som_char_facing(unsigned view){return view==SOM_RIG_BACK?0x00u:view==SOM_RIG_FRONT?0x01u:view==SOM_RIG_RIGHT?0x02u:0x82u;}
/* skin, hair and highlight on the body's own sixteen colours */
static inline void som_char_palette(const SomAppearance *a,unsigned who,const uint8_t *head,const uint8_t orig[32],uint8_t out[32]){
    memcpy(out,orig,32);
    uint8_t r[3][3];const uint8_t *const rgb[3]={r[0],r[1],r[2]};
    if(a->colour[SOM_LC_SKIN].set){
        som_look_ramp(&a->colour[SOM_LC_SKIN],r);
        for(unsigned i=who?1u:0u;i<3u;i++){const uint16_t v=som_hair_bgr555(r[i]);out[2u*(5u+i)]=(uint8_t)v;out[2u*(5u+i)+1u]=(uint8_t)(v>>8);}
    }else som_creator_tint(out,who,a->skin);
    if(a->colour[SOM_LC_HAIR].set){som_look_ramp(&a->colour[SOM_LC_HAIR],r);som_hair_tint_rgb(out,who,rgb);}
    else if(a->hair_colour)som_hair_tint(out,who,a->hair_colour);
    else if(head){const uint8_t *const own[3]={som_head_hair(head,0),som_head_hair(head,1),som_head_hair(head,2)};som_hair_tint_rgb(out,who,own);}
    if(a->colour[SOM_LC_UPPER].set){             /* the body's own cloth is nowhere seen in its old colours: not at a neckline, not in a hat's band */
        static const uint16_t cloth[3]={0x7F00u,0x7F20u,0x7E00u};
        int lo=256,hi=-1,luma[16];uint8_t c[3];
        som_look_ramp(&a->colour[SOM_LC_UPPER],r);
        for(unsigned i=1;i<16u;i++)if(cloth[who]>>i&1u){som_look_pal_rgb(orig,i,c);luma[i]=som_look_luma(c);if(luma[i]<lo)lo=luma[i];if(luma[i]>hi)hi=luma[i];}
        for(unsigned i=1;i<16u;i++)if(cloth[who]>>i&1u){
            som_look_ramp_at((const uint8_t(*)[3])r,hi>lo?(luma[i]-lo)*256/(hi-lo):128,c);const uint16_t v=som_hair_bgr555(c);out[2u*i]=(uint8_t)v;out[2u*i+1u]=(uint8_t)(v>>8);}
    }
    if(a->colour[SOM_LC_HIGHLIGHT].set){
        const uint8_t c[3]={a->colour[SOM_LC_HIGHLIGHT].r,a->colour[SOM_LC_HIGHLIGHT].g,a->colour[SOM_LC_HIGHLIGHT].b};
        const uint16_t v=som_hair_bgr555(c);out[8]=(uint8_t)v;out[9]=(uint8_t)(v>>8);
    }
}
/* A hero body's picture (left, top: its corner from the feet) with somebody's look on it. */
static inline int som_char_human(const SomCharArt *art,const SomAppearance *a,unsigned who,const uint8_t picture[SOM_RIG_BOX][SOM_RIG_BOX],
                                 int left,int top,unsigned view,const uint8_t orig[32],unsigned sway,SomCharPicture *out){
    static SomLookCache looks;static SomHeadCache headed;static SomBodyCache bodies;static SomHairEdit own;static SomHatCache hats;
    if(who>2u)return 0;
    const unsigned at=som_creator_hair_at(a,art->heads);
    const uint8_t *head=at>=SOM_OWN_STYLES?som_head_entry(art->heads,at-SOM_OWN_STYLES):NULL;
    uint8_t pal[32];som_char_palette(a,who,head,orig,pal);
    const SomHairEdit *hair=NULL;
    if(head){
        const SomHeadRig *rig=&art->rigs[at-SOM_OWN_STYLES];
        const SomHeadCacheEntry *c=rig->valid?som_head_dress(&headed,picture,who,view,head,rig,pal,art->fix,art->fixes):NULL;
        hair=c?&c->edit:NULL;
    }else if(at)hair=som_hair_style_edit(at,who,(const uint8_t(*)[48])picture,0,0,som_char_facing(view),&own)?&own:NULL;
    const SomLookAsset *const hat=som_hat_of(art->lib,a);
    const SomHairEdit *const pressed=som_hat_press(&hats,hat,who,picture,som_char_facing(view),hair,som_hat_salt(a,pal));
    if(pressed)hair=pressed;
    int8_t shape[SOM_SH_COUNT];const SomBodyShaped *body=NULL;
    if(som_appearance_shape(a,shape)){
        uint64_t salt=som_hat_salt(a,hair?pal:NULL);
        for(const char *c=hat?hat->id:"";*c;c++){salt^=(uint8_t)*c;salt*=1099511628211ull;}
        body=som_body_shape(&bodies,shape,who,view,picture,hair,salt);
    }
    const uint8_t (*img)[SOM_RIG_BOX]=body?(const uint8_t(*)[SOM_RIG_BOX])body->img:picture;
    const SomHairEdit *edit=body?&body->edit:hair;
    out->left=left-(body?body->sx:0)-SOM_EDIT_MARGIN;out->top=top-(body?body->sy:0)-SOM_EDIT_MARGIN;
    memset(out->on,0,sizeof(out->on));
    for(int y=0;y<SOM_CHAR_BOX;y++)for(int x=0;x<SOM_CHAR_BOX;x++){
        const int px=x-SOM_EDIT_MARGIN,py=y-SOM_EDIT_MARGIN;
        unsigned c=px>=0&&py>=0&&px<SOM_RIG_BOX&&py<SOM_RIG_BOX?img[py][px]:0u;
        if(edit&&edit->px[y][x]!=0xFFu)c=edit->px[y][x];
        if(c&&c<16u){out->on[y][x]=1;som_look_pal_rgb(pal,c,out->rgb[y][x]);}
    }
    if(!som_look_active(art->lib,a))return 1;
    const SomLookInput in={img,edit,pal,a,art->lib,who,view,0u,sway,255u,body?&body->rig:NULL};
    const SomLookFrame *f=som_look_dress(&looks,&in,0);
    for(unsigned i=0;f&&i<f->n;i++){
        const int x=f->px[i].x+SOM_EDIT_MARGIN,y=f->px[i].y+SOM_EDIT_MARGIN;
        if(x<0||y<0||x>=SOM_CHAR_BOX||y>=SOM_CHAR_BOX)continue;
        out->on[y][x]=1;out->rgb[y][x][0]=f->px[i].r;out->rgb[y][x][1]=f->px[i].g;out->rgb[y][x][2]=f->px[i].b;
    }
    return 1;
}
/* The pose a body strikes for what an actor of the ROM does: the same move of its own (0 stand, 1 walk, ..), as far
 * through it; a move the body has no checked picture for is stood through. step: which picture of the actor's own move. */
static inline int som_char_pose(SomArtRom *g,unsigned who,unsigned move,unsigned view,unsigned step,unsigned steps,
                                uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *left,int *top){
    const unsigned dir=view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u;
    for(unsigned k=move<0x36u?move:0u;;k=0u){
        SomArtStep st[256];SomArtPiece p[20];g->bad=0;
        const unsigned n=som_art_script(g,SOM_ART_POSES,k,dir,st);
        if(n&&!g->bad){
            const SomArtStep *s=&st[k==move&&steps?(step*n/steps)%n:0u];
            const unsigned m=som_art_pieces(g,who,0,s->frame,s->flags^(view==SOM_RIG_LEFT?0x20u:0u),p);
            if(!g->bad&&som_rig_canvas(g,p,m,img,left,top)&&(!k||som_rig_known((const uint8_t(*)[SOM_RIG_BOX])img,who)))return 1;
        }
        if(!k)return 0;
    }
}
/* where in its own move an actor is, by the frame it shows */
static inline unsigned som_char_step(SomArtRom *g,unsigned kind,unsigned move,unsigned view,unsigned frame,unsigned *steps){
    SomArtStep st[256];const unsigned dir=view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u;g->bad=0;
    const unsigned n=som_art_script(g,som_art_actor(g,kind).ordinary,move,dir,st);
    *steps=g->bad?0u:n;
    for(unsigned i=0;i<*steps;i++)if(st[i].frame==frame)return i;
    return 0;
}
/* somebody in the game's own picture, for som_npc_dress */
static inline void som_char_folk(const SomAppearance *a,SomNpcPerson *p){
    p->look=*a;p->hair=a->colour[SOM_LC_HAIR];p->skin=a->colour[SOM_LC_SKIN];p->cloth[0]=a->colour[SOM_LC_UPPER];p->cloth[1]=a->colour[SOM_LC_LOWER];
    for(unsigned i=0;i<SOM_LC_COUNT;i++)if(i!=SOM_LC_EYES&&i!=SOM_LC_EYE_RIGHT)memset(&p->look.colour[i],0,sizeof(p->look.colour[i]));
    p->look.build=0;memset(p->look.shape,0,sizeof(p->look.shape));strcpy(p->look.hair,"native");
}
/* A monster's marks of rank: what it wears at the crown, over a picture w x h with colour 0 empty.
 * x, y of the pixels: from the picture's corner. */
static inline unsigned som_char_crest(const SomCharArt *art,const SomAppearance *a,unsigned view,const uint8_t *img,unsigned w,unsigned h,SomNpcFrame *f){
    f->n=0;
    unsigned sum=0,n=0,top=h;                                    /* the crown is over the body's middle: a raised sword is no head */
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)if(img[y*w+x]){sum+=x;n++;}
    if(!n)return 0;
    const int cx2=(int)(2u*sum/n),cx=cx2>>1;
    for(unsigned y=0;y<h&&top==h;y++)for(int x=cx-3;x<=cx+3;x++)if(x>=0&&x<(int)w&&img[y*w+(unsigned)x]){top=y;break;}
    static const uint8_t slots[]={SOM_LS_HEAD,SOM_LS_ORNAMENT};
    uint8_t pal[32]={0};const SomLookInput in={NULL,NULL,pal,a,art->lib,0u,view,0u,0u,255u,NULL};
    for(unsigned s=0;s<2u;s++){
        const SomLookItem *t=&a->item[slots[s]];const int at=som_look_find(art->lib,t->id);
        if(at<0)continue;
        const SomLookAsset *as=&art->lib->asset[at];int mirror,lack;
        const SomLookView *v=som_look_view(as,0u,view,t->side==SOM_SIDE_RIGHT,&mirror,&lack);
        if(!v||!v->h)continue;
        static const SomLookColour grey={1,150,150,156};uint8_t item[3][3],accent[3][3];
        som_look_ramp(t->colour.set?&t->colour:as->colour.set?&as->colour:&grey,item);som_look_ramp(as->accent.set?&as->accent:&grey,accent);
        const int lift=(int)top-(int)v->h/2;                     /* it sits on the crown, half above */
        for(unsigned j=0;j<v->h;j++)for(unsigned i=0;i<v->w;i++){
            const char k=art->lib->art[v->art+j*v->w+i];uint8_t c[3];
            if(k=='.'||f->n>=SOM_NPC_PIXELS)continue;
            if(k=='a'||k=='A')memcpy(c,k=='a'?item[1]:accent[1],3);
            else if(!som_look_letter(&in,0,k,(const uint8_t(*)[3])item,(const uint8_t(*)[3])accent,c))continue;
            const int x=(cx2>>1)-(int)v->w/2+(int)(mirror?v->w-1u-i:i),y=lift+(int)j;
            if(x<-64||x>127||y<-64||y>127)continue;
            f->px[f->n++]=(SomNpcPixel){(int8_t)x,(int8_t)y,c[0],c[1],c[2],(uint8_t)(x>=0&&y>=0&&x<(int)w&&y<(int)h?img[(unsigned)y*w+(unsigned)x]&15u:0u)};
        }
    }
    return f->n;
}
#endif
