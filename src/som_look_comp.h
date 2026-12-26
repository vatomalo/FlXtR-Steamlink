#ifndef FLXTR_SOM_LOOK_COMP_H
#define FLXTR_SOM_LOOK_COMP_H
/* The look compositor: a hero picture (palette indices, any frame of any
 * animation) and a SomAppearance in, the pixels the look adds or recolours
 * out. Play, the creator and the contact sheets all call som_look_dress, so
 * they cannot differ. Nothing is flipped as a finished picture: every layer
 * picks its own view (som_look_asset.h) and meets a socket measured on this
 * picture (som_anatomy.h), left and right being the character's own.
 *
 * Results are cached per picture and look: a standing or walking hero costs a
 * hash and a look-up. The palette is part of the key. */
#include "som_look_asset.h"
#include "som_hair_styles.h"
#include "som_hat_fit.h"

#define SOM_LOOK_PIXELS 1600u
enum { SOM_WORN_HEADGEAR=1, SOM_WORN_TORSO=2, SOM_WORN_BAND=4 };          /* the class outfit on show */
/* Sockets of one picture, in half pixels across (a face's centre lies between
 * two pixels) and pixels down; [socket][anatomical side]. ok 0: hidden. */
typedef struct { int16_t x2[SOM_LK_COUNT][2],y[SOM_LK_COUNT][2]; uint8_t ok[SOM_LK_COUNT][2]; } SomLookSockets;
typedef struct { int8_t x,y; uint8_t r,g,b; } SomLookPixel;               /* on the 48 x 48 canvas, margin 8 */
typedef struct {
    uint64_t key;
    unsigned n;
    SomFrameRig rig;SomLookSockets socket;
    uint8_t lack;                         /* worn items with no art for this view */
    uint8_t hidden;                       /* worn items whose socket this picture hides */
    SomLookPixel px[SOM_LOOK_PIXELS];
} SomLookFrame;
#define SOM_LOOK_WAYS 32u
typedef struct {
    SomLookFrame frame[3][SOM_LOOK_WAYS];unsigned next[3];unsigned long hits,misses;
    /* what the last hashes were made of: comparing is far cheaper than hashing
     * (Steam Link: 78 us a hero for hashing a picture that had not changed) */
    uint8_t img[3][SOM_RIG_BOX][SOM_RIG_BOX];uint64_t picture[3];
    SomAppearance look[3];uint64_t look_hash[3];uint8_t known[3],checked[3];
} SomLookCache;
typedef struct {
    const uint8_t (*img)[SOM_RIG_BOX];
    const SomHairEdit *edit;              /* the hairstyle's index edit, canvas-relative, or NULL */
    const uint8_t *pal;                   /* the hero's live 16 colours */
    const SomAppearance *look;
    const SomLookLibrary *lib;
    unsigned who,hint,worn,sway;
    unsigned family;                      /* SOM_ANIM_*, 255 unknown */
    const SomFrameRig *rig;               /* the rig of a picture made from a checked one (som_body_shape.h), or NULL */
} SomLookInput;

/* A socket belongs to the head or to the body, and turns with that alone. */
static inline int som_look_on_head(unsigned k){return k==SOM_LK_FACE||k==SOM_LK_EYE||k==SOM_LK_EAR||k==SOM_LK_CROWN||k==SOM_LK_HAIR;}
/* The sockets of the head (r and q in the frame its head stands in) or of the
 * body (in the frame its torso stands in). All come from the rig: the skull
 * carries face, eyes, ears, crown and hair; the neck, the shoulders, the
 * pelvis, the hands and the feet each carry their own. */
static inline void som_look_sockets_of(int head,const uint8_t at[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,const SomFrameRig *r,SomLookSockets *s){
    const int front=r->view==SOM_RIG_FRONT,back=r->view==SOM_RIG_BACK,right=r->view==SOM_RIG_RIGHT;
#define SOM_LK_SET(k,side,xx,yy,good) do{s->x2[k][side]=(int16_t)(xx);s->y[k][side]=(int16_t)(yy);s->ok[k][side]=(uint8_t)(good);}while(0)
    if(head){
        const int f2=r->skull2,ey=r->skull.y,shown=!r->hidden,eye=5;
        /* the middle of the head: seen from the side it lies behind the eye */
        const int head2=front||back?f2:f2+(right?-1:1)*(who==2u?4:2);
        for(unsigned side=0;side<2u;side++){                               /* 0: the character's left */
            const int near=back||front?1:right?side==1u:side==0u;
            const int out=front?(side?-1:1):back?(side?1:-1):right?-1:1;    /* outward (front, back); backward (profile) */
            SOM_LK_SET(SOM_LK_FACE,side,f2,ey,!back&&shown);
            SOM_LK_SET(SOM_LK_EYE,side,front?f2+eye*out:f2,ey,!back&&near&&shown);
            if(front&&r->pose>=0&&r->eyes&&(r->eye_l.y>r->eye_r.y+1||r->eye_r.y>r->eye_l.y+1)){      /* a head tilted: each eye where it is */
                const SomAnatomyPoint e=(r->eye_l.x<r->eye_r.x)==(side!=0u)?r->eye_l:r->eye_r;
                SOM_LK_SET(SOM_LK_EYE,side,2*e.x,e.y,shown);
            }
            SOM_LK_SET(SOM_LK_EAR,side,front?f2+(eye+4)*out:back?f2+10*out:f2+8*out,ey+3,near&&shown);
            SOM_LK_SET(SOM_LK_CROWN,side,head2,ey-(who==0u?11:who==1u?12:10),shown);
            SOM_LK_SET(SOM_LK_HAIR,side,head2,ey,shown);
        }
        return;
    }
    /* the torso's middle: its clothing, which arms and hair do not move */
    int sum=0,n=0;
    for(int y=r->neck.y+1;y<=r->pelvis.y&&y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)
        if(y>=0&&at[y][x]==SOM_PT_CLOTH){sum+=2*x;n++;}
    int body2=n?(sum+n/2)/n:r->neck2+r->pelvis.x-(r->neck2>>1);
    const int axis2=r->neck2;
    if((front||back)&&body2>axis2-5&&body2<axis2+5)body2=axis2;            /* upright: one axis */
    const int wide=who==2u?9:11,hip2=who==2u?7:8;                          /* half pixels to a shoulder, to a hip */
    const int shoulder_y=r->neck.y+(who==1u?3:2);
    for(unsigned side=0;side<2u;side++){
        const int near=back||front?1:right?side==1u:side==0u;
        const int out=front?(side?-1:1):back?(side?1:-1):right?-1:1;
        SOM_LK_SET(SOM_LK_NECK,side,r->neck2,r->neck.y,1);
        SOM_LK_SET(SOM_LK_SHOULDER,side,front||back?body2+wide*out:body2,shoulder_y,near);
        SOM_LK_SET(SOM_LK_CHEST,side,body2,r->neck.y+3,!back);
        SOM_LK_SET(SOM_LK_BACK,side,body2,r->neck.y+1,1);
        SOM_LK_SET(SOM_LK_WAIST,side,body2,r->pelvis.y,1);
        SOM_LK_SET(SOM_LK_HIP,side,front||back?body2+hip2*out:body2,r->pelvis.y+1,near);
        const SomAnatomyPoint h=out>0?r->hand_r:r->hand_l;
        SOM_LK_SET(SOM_LK_HAND,side,2*h.x,h.y,near);
        SOM_LK_SET(SOM_LK_FOOT,side,front||back?body2+4*out:body2,r->ground.y-1,near);
        SOM_LK_SET(SOM_LK_WEAPON,side,2*r->grip.x,r->grip.y,side==1u);
    }
#undef SOM_LK_SET
}
static inline void som_look_pal_rgb(const uint8_t *pal,unsigned c,uint8_t out[3]){
    const unsigned v=pal[2u*c]|(unsigned)pal[2u*c+1u]<<8;
    out[0]=(uint8_t)((v&31u)<<3);out[1]=(uint8_t)((v>>5&31u)<<3);out[2]=(uint8_t)((v>>10&31u)<<3);
}
static inline int som_look_luma(const uint8_t c[3]){return (c[0]*77+c[1]*150+c[2]*29)>>8;}
typedef struct { uint8_t z[SOM_EDIT_BOX][SOM_EDIT_BOX],rgb[SOM_EDIT_BOX][SOM_EDIT_BOX][3]; } SomLookCanvas;
static inline void som_look_put(SomLookCanvas *c,int x,int y,unsigned z,const uint8_t rgb[3]){
    x+=SOM_EDIT_MARGIN;y+=SOM_EDIT_MARGIN;
    if(x<0||y<0||x>=SOM_EDIT_BOX||y>=SOM_EDIT_BOX||c->z[y][x]>z)return;
    c->z[y][x]=(uint8_t)z;memcpy(c->rgb[y][x],rgb,3);
}
/* Which part of the clothing or the arms every pixel is (SOM_LC_*, 255: none),
 * and how far up an arm it lies, counted from the fingertips. */
typedef struct {
    uint8_t ink[SOM_RIG_BOX][SOM_RIG_BOX],part[SOM_RIG_BOX][SOM_RIG_BOX],limb[SOM_RIG_BOX][SOM_RIG_BOX],luma[16],rgb[16][3];
    int feet;
} SomLookParts;
/* One frame of reference: the head's, or the body's when it lies otherwise. */
typedef struct {
    uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],at[SOM_RIG_BOX][SOM_RIG_BOX],base[SOM_EDIT_BOX][SOM_EDIT_BOX];
    SomFrameRig rig;SomLookParts parts;SomLookCanvas c;
} SomLookPass;
static inline void som_look_parts(const SomLookInput *in,SomLookPass *p,int arms){        /* p: the body's frame */
    SomLookParts *q=&p->parts;const SomFrameRig *r=&p->rig;
    for(unsigned i=0;i<16u;i++){som_look_pal_rgb(in->pal,i,q->rgb[i]);q->luma[i]=(uint8_t)som_look_luma(q->rgb[i]);}
    memset(q->part,255,sizeof(q->part));memset(q->limb,255,sizeof(q->limb));
    const int feet=q->feet=r->ground.y-(in->who==2u?3:4);
    /* arms: connected pieces, wherever they are raised; a piece's far end is the hand */
    static int reach[SOM_RIG_BOX][SOM_RIG_BOX];int far[SOM_RIG_BOX*2];uint8_t piece[SOM_RIG_BOX][SOM_RIG_BOX];unsigned pieces=0;
    static int16_t stack[SOM_RIG_BOX*SOM_RIG_BOX];
    memset(piece,0,sizeof(piece));
    if(arms)for(int y0=0;y0<SOM_RIG_BOX;y0++)for(int x0=0;x0<SOM_RIG_BOX;x0++){
        if(piece[y0][x0]||pieces>=90u||p->at[y0][x0]!=SOM_PT_ARM)continue;
        int sp=0;far[++pieces]=0;stack[sp++]=(int16_t)(y0*SOM_RIG_BOX+x0);piece[y0][x0]=(uint8_t)pieces;
        while(sp){
            const int at=stack[--sp],x=at%SOM_RIG_BOX,y=at/SOM_RIG_BOX;
            const int dx=x-r->neck.x,dy=y-r->neck.y;
            reach[y][x]=dx*dx+dy*dy;if(reach[y][x]>far[pieces])far[pieces]=reach[y][x];
            for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
                const int nx=x+i,ny=y+j;
                if(nx<0||ny<0||nx>=SOM_RIG_BOX||ny>=SOM_RIG_BOX||piece[ny][nx]||p->at[ny][nx]!=SOM_PT_ARM)continue;
                piece[ny][nx]=(uint8_t)pieces;stack[sp++]=(int16_t)(ny*SOM_RIG_BOX+nx);
            }
        }
    }
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        const unsigned i=p->up[y][x],worn=p->base[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN],hair=som_rig_class(in->who,worn),t=p->at[y][x];
        q->ink[y][x]=(uint8_t)worn;
        if(worn&&(worn==i?t==SOM_PT_HAIR:hair==SOM_PX_HAIR||(in->who==2u&&hair==SOM_PX_HAIR_EXTRA))){q->part[y][x]=SOM_LC_HAIR;continue;}
        if(!i||worn!=i)continue;                       /* the hairstyle changed it */
        if(t==SOM_PT_ARM){
            if(!arms)continue;
            const int f=far[piece[y][x]],d=reach[y][x];
            int rf=0,rd=0;while((rf+1)*(rf+1)<=f)rf++;while((rd+1)*(rd+1)<=d)rd++;
            q->limb[y][x]=(uint8_t)(rf-rd);
            q->part[y][x]=rf-rd<3?SOM_LC_GLOVES:SOM_LC_SLEEVES;                /* the last three pixels of the arm */
        }else if(t==SOM_PT_BAND)q->part[y][x]=SOM_LC_HEADWEAR;
        else if(t==SOM_PT_CLOTH)q->part[y][x]=y<=r->pelvis.y?SOM_LC_UPPER:y<feet?SOM_LC_LOWER:SOM_LC_FEET;
    }
}
/* Pass from as seen in the frame k quarter turns on. */
static inline void som_look_pass_turn(const SomLookPass *from,SomLookPass *to,unsigned k,int parts){
    som_rig_turn_image(&from->up[0][0],&to->up[0][0],SOM_RIG_BOX,k);som_rig_turn_image(&from->at[0][0],&to->at[0][0],SOM_RIG_BOX,k);
    som_rig_turn_image(&from->base[0][0],&to->base[0][0],SOM_EDIT_BOX,k);
    to->rig=from->rig;som_rig_turn_rig(&to->rig,k);
    if(!parts)return;
    memcpy(to->parts.luma,from->parts.luma,sizeof(to->parts.luma));memcpy(to->parts.rgb,from->parts.rgb,sizeof(to->parts.rgb));to->parts.feet=from->parts.feet;
    som_rig_turn_image(&from->parts.ink[0][0],&to->parts.ink[0][0],SOM_RIG_BOX,k);
    som_rig_turn_image(&from->parts.part[0][0],&to->parts.part[0][0],SOM_RIG_BOX,k);
    som_rig_turn_image(&from->parts.limb[0][0],&to->parts.limb[0][0],SOM_RIG_BOX,k);
}
static inline void som_look_mix(uint8_t rgb[3],const uint8_t to[3],int t){          /* t 0..256 */
    t=t<0?0:t>256?256:t;
    for(unsigned i=0;i<3u;i++)rgb[i]=(uint8_t)(rgb[i]+((int)to[i]-(int)rgb[i])*t/256);
}
/* How far a row of hair has turned into the colour of its tips. */
static inline int som_look_tip(const SomFrameRig *r,int y){
    const int top=r->crown.y+3,span=r->hair.b-top;
    return span<4?0:(y-top)*320/span-64;
}
/* The clothing under the item layers: the hero's own pixels, recoloured by
 * body region with the game's shading kept (palette mask, no drawn shapes). */
static inline void som_look_regions(const SomLookInput *in,SomLookPass *p,const SomLookSockets *so){          /* p: the head's frame */
    const uint8_t (*up)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])p->up,(*base)[SOM_EDIT_BOX]=(const uint8_t(*)[SOM_EDIT_BOX])p->base;
    const SomFrameRig *r=&p->rig;const SomLookParts *q=&p->parts;SomLookCanvas *c=&p->c;
    const SomAppearance *a=in->look;
    int lo[SOM_LC_COUNT],hi[SOM_LC_COUNT];uint8_t ramp[SOM_LC_COUNT][3][3];
    for(unsigned i=0;i<SOM_LC_COUNT;i++){lo[i]=256;hi[i]=-1;if(a->colour[i].set)som_look_ramp(&a->colour[i],ramp[i]);}
    for(unsigned pass=0;pass<2u;pass++)for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        unsigned ch=q->part[y][x];
        if(ch==255u||ch==SOM_LC_HAIR)continue;
        if(ch==SOM_LC_GLOVES&&!a->colour[ch].set)ch=SOM_LC_SLEEVES;           /* a sleeve reaches the fingers without gloves */
        if(!a->colour[ch].set||((ch==SOM_LC_UPPER||ch==SOM_LC_SLEEVES)&&(in->worn&SOM_WORN_TORSO))||
           (ch==SOM_LC_HEADWEAR&&(in->worn&SOM_WORN_BAND)))continue;
        const int l=q->luma[up[y][x]];
        if(!pass){if(l<lo[ch])lo[ch]=l;if(l>hi[ch])hi[ch]=l;continue;}
        uint8_t out[3];
        som_look_ramp_at((const uint8_t(*)[3])ramp[ch],hi[ch]>lo[ch]?(l-lo[ch])*256/(hi[ch]-lo[ch]):128,out);
        som_look_put(c,x,y,10u,out);
    }
    if(a->colour[SOM_LC_TIPS].set)for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){   /* hair, own or worn, toward its tips */
        const unsigned i=base[y][x];const int ux=x-SOM_EDIT_MARGIN,uy=y-SOM_EDIT_MARGIN;
        const unsigned k=i?som_rig_class(in->who,i):SOM_PX_NONE;
        if(k!=SOM_PX_HAIR&&!(in->who==2u&&k==SOM_PX_HAIR_EXTRA))continue;
        if(ux>=0&&uy>=0&&ux<SOM_RIG_BOX&&uy<SOM_RIG_BOX&&up[uy][ux]==i&&p->at[uy][ux]!=SOM_PT_HAIR)continue;       /* a sole, not hair */
        const int t=som_look_tip(r,uy);
        if(t<=0)continue;
        uint8_t rgb[3],to[3];memcpy(rgb,q->rgb[i],3);
        som_look_ramp_at((const uint8_t(*)[3])ramp[SOM_LC_TIPS],q->luma[i]*3/2,to);som_look_mix(rgb,to,t);
        som_look_put(c,ux,uy,11u,rgb);
    }
    if((a->colour[SOM_LC_EYES].set||a->colour[SOM_LC_EYE_RIGHT].set)&&r->view!=SOM_RIG_BACK){       /* the iris: beside each eye white, toward the nose */
        for(int y=1;y<SOM_RIG_BOX;y++)for(int x=1;x+1<SOM_RIG_BOX;x++){
            if(up[y][x]!=15u||p->at[y][x]!=SOM_PT_FACE)continue;
            /* his right eye: on the screen's left when he faces us */
            const int right=r->view==SOM_RIG_RIGHT||(r->view==SOM_RIG_FRONT&&2*x<so->x2[SOM_LK_FACE][0]);
            const unsigned ch=right&&a->colour[SOM_LC_EYE_RIGHT].set?SOM_LC_EYE_RIGHT:SOM_LC_EYES;
            if(!a->colour[ch].set)continue;
            for(int d=-1;d<=1;d+=2){
                const unsigned i=up[y][x+d];
                if(i!=1u&&!(in->who==1u&&i==5u))continue;
                if(som_rig_class(in->who,x+2*d>=0&&x+2*d<SOM_RIG_BOX?up[y][x+2*d]:0u)!=SOM_PX_SKIN)continue;
                /* a profile's outer edge is outline, not iris: skin beyond it says it is the eye */
                const int upper=up[y-1][x]!=15u;
                som_look_put(c,x+d,y,12u,ramp[ch][upper?0:1]);
            }
        }
    }
}
/* A garment: cloth in the item's colour on its parts of the body, shaded by
 * the body's own light, and a hem that hangs from the hips over the legs. It
 * follows every picture because it is made from it. on: what it clothes. */
static inline void som_look_garment(const SomLookAsset *a,const SomFrameRig *r,
                                    const SomLookParts *q,const uint8_t item[3][3],const uint8_t accent[3][3],unsigned z,
                                    uint8_t on[SOM_RIG_BOX][SOM_RIG_BOX],SomLookCanvas *c){      /* on: 0 no, else its shade 1..255 */
    memset(on,0,SOM_RIG_BOX*SOM_RIG_BOX);
    int lo=256,hi=-1;
    for(unsigned pass=0;pass<2u;pass++)for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        unsigned p=q->part[y][x];
        if(p==255u)continue;
        /* trousers reach from under the belt to the shoes, not only over the bare middle of the legs */
        if(a->slot==SOM_LS_LEGWEAR&&((p==SOM_LC_UPPER&&y>=r->pelvis.y-1)||(p==SOM_LC_FEET&&y<=r->ground.y-3)))p=SOM_LC_LOWER;
        if(p==SOM_LC_LOWER&&a->rise&&(a->cloth>>SOM_LC_FEET&1u)&&y>=q->feet-(int)a->rise)p=SOM_LC_FEET;
        if(p==SOM_LC_SLEEVES&&a->rise&&(a->cloth>>SOM_LC_GLOVES&1u)&&q->limb[y][x]<3u+a->rise)p=SOM_LC_GLOVES;
        if(p==SOM_LC_LOWER&&a->drop&&y>r->pelvis.y+(int)a->drop)continue;
        if(p==SOM_LC_HAIR&&a->drop&&y>r->crown.y+(int)a->drop)continue;
        const int trim=a->trim>>p&1u;
        if(!trim&&!(a->cloth>>p&1u))continue;
        const int l=q->luma[q->ink[y][x]&15u];
        if(!pass){if(l<lo)lo=l;if(l>hi)hi=l;continue;}
        const int t=hi>lo?(l-lo)*255/(hi-lo):128;
        uint8_t rgb[3];som_look_ramp_at(trim?accent:item,t,rgb);
        som_look_put(c,x,y,z,rgb);on[y][x]=(uint8_t)(t<1?1:t);
    }
    if(!a->skirt)return;
    int l=SOM_RIG_BOX,rr=-1;
    for(int y=r->pelvis.y-1;y<=r->pelvis.y+1;y++)for(int x=0;x<SOM_RIG_BOX;x++)
        if(y>=0&&y<SOM_RIG_BOX&&(q->part[y][x]==SOM_LC_UPPER||q->part[y][x]==SOM_LC_LOWER)){if(x<l)l=x;if(x>rr)rr=x;}
    if(rr<l)return;
    const int mid2=l+rr,front=r->view==SOM_RIG_FRONT,last=r->pelvis.y+(int)a->skirt;
    static const uint8_t outline[3]={28,22,26};
    for(int y=r->pelvis.y+1;y<=last&&y<r->ground.y&&y<SOM_RIG_BOX;y++){
        int nl=l,nr=rr;                               /* the legs push it out, one pixel a row at the most */
        for(int x=0;x<SOM_RIG_BOX;x++)if(q->part[y][x]==SOM_LC_LOWER||q->part[y][x]==SOM_LC_FEET){if(x<l&&nl==l)nl=l-1;if(x>rr)nr=rr+1;}
        if(a->flare&&(y-r->pelvis.y)%(5-(int)a->flare)==0){if(nl==l)nl=l-1;if(nr==rr)nr=rr+1;}
        l=nl;rr=nr;
        const int gap=a->open&&front?1+(y-r->pelvis.y)/3:0;
        for(int x=l;x<=rr;x++){
            if(x<0||x>=SOM_RIG_BOX)continue;
            if(gap&&2*x>mid2-2*gap&&2*x<mid2+2*gap)continue;
            if(q->part[y][x]==SOM_LC_GLOVES||q->part[y][x]==SOM_LC_SLEEVES)continue;                /* a hand before it */
            const int from=x-l,to=rr-x,edge=x==l||x==rr,fold=from%4==3;
            const uint8_t (*ramp)[3]=y==last&&a->accent.set?accent:item;
            const uint8_t *rgb=edge?outline:y==last?ramp[ramp==accent?1:0]:fold?ramp[0]:from<to?ramp[from==1||from==2?2:1]:ramp[1];
            som_look_put(c,x,y,z+1u,rgb);
            on[y][x]=(uint8_t)(fold?40:150);
        }
    }
}
/* hair: outlined in its own darkest shade, as the game outlines hair */
static inline int som_look_letter(const SomLookInput *in,int hair,char k,const uint8_t item[3][3],const uint8_t accent[3][3],uint8_t out[3]){
    static const uint8_t outline[3]={28,22,26},white[3]={244,244,240},red[3]={206,44,52};
    switch(k){
    case 'o':
        if(hair){som_look_pal_rgb(in->pal,2u,out);for(unsigned i=0;i<3u;i++)out[i]=(uint8_t)(out[i]*2/5+4);return 1;}
        memcpy(out,outline,3);return 1;
    case 'x':memcpy(out,outline,3);return 1;
    case 'd':memcpy(out,item[0],3);return 1;
    case 'm':memcpy(out,item[1],3);return 1;
    case 'l':memcpy(out,item[2],3);return 1;
    case 'D':memcpy(out,accent[0],3);return 1;
    case 'M':memcpy(out,accent[1],3);return 1;
    case 'L':memcpy(out,accent[2],3);return 1;
    case 'h':som_look_pal_rgb(in->pal,2u,out);return 1;                    /* whatever hair colour is worn */
    case 'H':som_look_pal_rgb(in->pal,3u,out);return 1;
    case 'g':som_look_pal_rgb(in->pal,4u,out);return 1;
    case 'k':som_look_pal_rgb(in->pal,in->who?6u:5u,out);return 1;
    case 'K':som_look_pal_rgb(in->pal,6u,out);return 1;
    case 'S':som_look_pal_rgb(in->pal,7u,out);return 1;
    case 'w':memcpy(out,white,3);return 1;
    case 'r':memcpy(out,red,3);return 1;
    default:return 0;
    }
}
static inline void som_look_item(const SomLookInput *in,unsigned slot,SomLookPass *head,SomLookPass *body,uint64_t picture,SomLookFrame *f){
    const SomLookItem worn=som_look_worn(in->lib,in->look,slot),*t=&worn;
    const int at=som_look_find(in->lib,t->id);
    if(at<0)return;                                                        /* its pack is gone: nothing, and kept in the save */
    const SomLookAsset *a=&in->lib->asset[at];
    if(a->hat&&(in->worn&SOM_WORN_HEADGEAR))return;
    const SomLookAsset *const hat=slot==SOM_LS_FRINGE||slot==SOM_LS_REAR||slot==SOM_LS_LOCK||slot==SOM_LS_ORNAMENT?som_hat_of(in->lib,in->look):NULL;
    if(hat&&hat->tuck==SOM_TUCK_ALL)return;                                /* inside the hood */
    if(slot==SOM_LS_TOP&&(in->worn&SOM_WORN_TORSO))return;                 /* the class's outfit is worn over it */
    uint8_t item[3][3],accent[3][3];
    static const SomLookColour grey={1,150,150,156};
    som_look_ramp(t->colour.set?&t->colour:a->colour.set?&a->colour:&grey,item);
    som_look_ramp(a->accent.set?&a->accent:&grey,accent);
    const SomLookFix *fix=som_look_fix_find(in->lib,a->id,in->who,f->rig.view,in->family,picture);
    if(fix&&fix->hide)return;
    static uint8_t on[SOM_RIG_BOX][SOM_RIG_BOX];
    SomLookPass *const clothed=(a->cloth|a->trim)&(1u<<SOM_LC_HAIR|1u<<SOM_LC_HEADWEAR)?head:body;       /* a hood sits on the head */
    if(a->cloth|a->trim)som_look_garment(a,&clothed->rig,&clothed->parts,(const uint8_t(*)[3])item,(const uint8_t(*)[3])accent,som_look_slot_z[slot],on,&clothed->c);
    const int hairy=slot==SOM_LS_FRINGE||slot==SOM_LS_REAR||slot==SOM_LS_LOCK;
    const SomLookColour *tips=hairy&&in->look->colour[SOM_LC_TIPS].set?&in->look->colour[SOM_LC_TIPS]:NULL;
    uint8_t tip[3][3];if(tips)som_look_ramp(tips,tip);
    for(unsigned side=0;side<2u;side++){
        if(a->sided?!a->pair&&t->side!=SOM_SIDE_BOTH&&t->side!=side:side!=0u)continue;
        int mirror,lack;
        const SomLookView *pair=som_look_view(a,in->who,f->rig.view,side,&mirror,&lack);
        if(lack)f->lack|=(uint8_t)1u;
        if(!pair)continue;
        for(unsigned layer=0;layer<3u;layer++){
        const SomLookView *v=&pair[layer];
        if(!v->h)continue;
        const unsigned socket=v->socket;
        SomLookPass *const p=som_look_on_head(socket)?head:body;               /* it turns with what it hangs on */
        const uint8_t (*up)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])p->up;SomLookCanvas *const c=&p->c;
        const int dyed=(a->cloth|a->trim)&&p==clothed;
        /* An item for one side hangs on that side or not at all: the far ear's ring never shows on
         * the near ear. An item that is the same on both sides takes the near one. */
        const unsigned ss=f->socket.ok[socket][side]?side:!a->sided&&f->socket.ok[socket][side^1u]?side^1u:2u;
        if(ss==2u){f->hidden|=1u;continue;}
        const int x2=f->socket.x2[socket][ss],sy=f->socket.y[socket][ss];
        const int dx=v->dx+(fix?fix->dx:0),dy=v->dy+(fix?fix->dy:0);
        const unsigned z=fix&&fix->z?fix->z:v->z;
        const char *art=in->lib->art+v->art;
        /* Hair hangs to the hips and never past the feet: on a small hero or in a crouch it is shorter
         * by rows out of its length, the tips stay. */
        unsigned cut=0;
        if(hairy&&p==head&&!p->rig.orient&&v->h>6u){
            const int hips=p->rig.pelvis.y+2,floor=p->rig.ground.y-2,last=hips<floor?hips:floor,over=sy+dy+(int)v->h-1-last;
            cut=over<=0?0u:over>(int)v->h-6?v->h-6u:(unsigned)over;
        }
        if(slot==SOM_LS_CLOAK&&!p->rig.orient&&v->h>6u){                   /* a cloak ends at the ground */
            const int over=sy+dy+(int)v->h-1-p->rig.ground.y;
            cut=over<=0?0u:over>(int)v->h-6?v->h-6u:(unsigned)over;
        }
        for(unsigned j=0;j+cut<v->h;j++)for(unsigned i=0;i<v->w;i++){
            uint8_t rgb[3];
            char k=art[(j+4u+cut<v->h?j:j+cut)*v->w+i];
            if(k=='.')continue;
            const int plain=(x2>>1)+dx+(int)i;
            int x=mirror?x2-plain:plain;
            const int y=sy+dy+(int)j;
            if((v->flags&SOM_LF_SWAY)&&in->sway&&j*2u>=v->h-cut)x+=mirror?-1:1;  /* loose cloth and hair: the lower half moves */
            const int cx=x+SOM_EDIT_MARGIN,cy=y+SOM_EDIT_MARGIN;
            if(cx<0||cy<0||cx>=SOM_EDIT_BOX||cy>=SOM_EDIT_BOX)continue;
            const int inside=x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX;
            if(hat&&p==head&&som_hat_over(hat,&p->rig,x,y))continue;        /* worn hair goes under the hat too */
            if(layer==2u&&!(inside&&dyed&&on[y][x]))continue;       /* only on the cloth */
            if(k=='a'||k=='A')som_look_ramp_at((const uint8_t(*)[3])(k=='a'?item:accent),inside&&dyed&&on[y][x]?on[y][x]:128,rgb);
            else{
                if(hairy&&t->colour.set)k=k=='h'?'d':k=='H'?'m':k=='g'?'l':k;     /* a piece of hair in a colour of its own */
                if(!som_look_letter(in,hairy,k,(const uint8_t(*)[3])item,(const uint8_t(*)[3])accent,rgb))continue;
                if(tips&&strchr("hHgdml",k))som_look_mix(rgb,tip[k=='h'||k=='d'?0:k=='H'||k=='m'?1:2],som_look_tip(&p->rig,y));
            }
            const unsigned under=p->base[cy][cx];
            if(v->flags&SOM_LF_BEHIND){if(under)continue;som_look_put(c,x,y,1u+z/20u,rgb);continue;}
            if((v->flags&(SOM_LF_SPARE_SKIN|SOM_LF_SPARE_HAIR))&&under&&x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX){
                const unsigned k=p->at[y][x];
                if((v->flags&SOM_LF_SPARE_SKIN)&&((k==SOM_PT_FACE&&up[y][x]!=15u)||k==SOM_PT_ARM))continue;
                if((v->flags&SOM_LF_SPARE_HAIR)&&(k==SOM_PT_HAIR||under!=up[y][x]))continue;
            }
            if(a->covers&&p==head&&p->rig.view==SOM_RIG_FRONT&&x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX&&up[y][x]==15u&&
               p->at[y][x]==SOM_PT_FACE&&(2*x>f->socket.x2[SOM_LK_FACE][0])==(side!=0u))continue;       /* a strap runs around the open eye */
            if(hairy&&x>=0&&y>=0&&x<SOM_RIG_BOX&&y<SOM_RIG_BOX&&(p->at[y][x]==SOM_PT_ARM||p->at[y][x]==SOM_PT_ARMLINE)&&
               !(p->rig.view==SOM_RIG_BACK&&y>p->rig.skull.y)){
                continue;                                      /* an arm raised before the head is before its hair; down his back it falls over them */
            }
            som_look_put(c,x,y,z,rgb);
        }
        }
        /* An eye it hides stays hidden where a crouch or a tumble moves the eye from under the drawing:
         * eye whites on that side the item did not reach take its middle shade. */
        const unsigned v=head->rig.view;SomLookCanvas *const c=&head->c;
        if(a->covers&&f->rig.eyes&&(v==SOM_RIG_FRONT||v==(side?SOM_RIG_RIGHT:SOM_RIG_LEFT))){
            const unsigned z=som_look_slot_z[slot];uint8_t rgb[3];
            (void)som_look_letter(in,hairy,hairy&&!t->colour.set?'H':'m',(const uint8_t(*)[3])item,(const uint8_t(*)[3])accent,rgb);
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
                if(head->up[y][x]!=15u||head->at[y][x]!=SOM_PT_FACE)continue;
                if(v==SOM_RIG_FRONT&&(2*x>f->socket.x2[SOM_LK_FACE][0])==(side!=0u))continue;
                if(c->z[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]<z)som_look_put(c,x,y,z,rgb);
            }
        }
    }
}
static inline uint64_t som_look_key(const SomLookInput *in,uint64_t picture,uint64_t look,int checked){
    uint64_t h=picture^look*3u;
    /* a checked picture has one rig, whatever animation shows it */
    const unsigned hint=in->rig?in->rig->view:checked?0x80u:in->hint;
    const uint8_t more[8]={(uint8_t)hint,(uint8_t)in->worn,(uint8_t)in->sway,(uint8_t)(in->lib->family_fixes?in->family:255u),
                           (uint8_t)in->lib->revision,(uint8_t)(in->lib->revision>>8),(uint8_t)(in->edit!=NULL),(uint8_t)in->who};
    for(unsigned i=0;i<8u;i++){h^=more[i];h*=1099511628211ull;}
    for(unsigned i=0;i<32u;i++){h^=in->pal[i];h*=1099511628211ull;}
    return h?h:1u;
}
/* picture: som_rig_fingerprint of img (the caller may have it already), 0: hash here. */
static inline const SomLookFrame *som_look_dress(SomLookCache *cache,const SomLookInput *in,uint64_t picture){
    if(!in->img||!in->pal||!in->look||!in->lib||in->who>2u)return NULL;
    const unsigned w=in->who;
    int checked=0;
    if(!picture){
        if(!(cache->known[w]&1u)||memcmp(cache->img[w],in->img,sizeof(cache->img[w]))){
            memcpy(cache->img[w],in->img,sizeof(cache->img[w]));cache->known[w]|=1u;
            cache->picture[w]=som_rig_fingerprint(&in->img[0][0],SOM_RIG_BOX*SOM_RIG_BOX,w);
            cache->checked[w]=(uint8_t)som_rig_known(in->img,w);
        }
        picture=cache->picture[w];checked=cache->checked[w]&&!(in->hint&SOM_RIG_GUESS);
    }
    if(!(cache->known[w]&2u)||memcmp(&cache->look[w],in->look,sizeof(cache->look[w]))){
        cache->look[w]=*in->look;cache->known[w]|=2u;cache->look_hash[w]=som_appearance_hash(in->look);
    }
    const uint64_t key=som_look_key(in,picture,cache->look_hash[w],checked);
    for(unsigned i=0;i<SOM_LOOK_WAYS;i++)if(cache->frame[in->who][i].key==key){cache->hits++;return &cache->frame[in->who][i];}
    cache->misses++;
    SomLookFrame *f=&cache->frame[in->who][cache->next[in->who]++%SOM_LOOK_WAYS];
    f->key=0;f->n=0;f->lack=f->hidden=0;
    static SomLookPass pass[2];static SomRigParts parts;static uint8_t flat[SOM_EDIT_BOX][SOM_EDIT_BOX];
    SomLookPass *const head=&pass[0];
    if(in->rig){
        f->rig=*in->rig;som_rig_turn_image(&in->img[0][0],&head->up[0][0],SOM_RIG_BOX,f->rig.orient);som_rig_turn_rig(&f->rig,f->rig.orient);
        som_rig_parts((const uint8_t(*)[SOM_RIG_BOX])head->up,w,&f->rig,&parts);som_rig_extent(&parts,(const uint8_t(*)[SOM_RIG_BOX])head->up,w,&f->rig);
    }else if(!som_rig_measure_parts(in->img,w,in->hint,&f->rig,head->up,&parts))return NULL;
    memcpy(head->at,parts.at,sizeof(head->at));head->rig=f->rig;
    memset(flat,0,sizeof(flat));
    for(int y=0;y<SOM_RIG_BOX;y++)memcpy(flat[y+SOM_EDIT_MARGIN]+SOM_EDIT_MARGIN,in->img[y],SOM_RIG_BOX);
    if(in->edit)for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)
        if(in->edit->px[y][x]!=0xFFu)flat[y][x]=in->edit->px[y][x];
    som_rig_turn_image(&flat[0][0],&head->base[0][0],SOM_EDIT_BOX,f->rig.orient);
    /* the body's own frame, when the head is turned another way */
    const unsigned apart=(f->rig.torso-f->rig.orient)&3u;
    SomLookPass *const body=apart?&pass[1]:head;
    if(apart){som_look_pass_turn(head,body,apart,0);memset(body->c.z,0,sizeof(body->c.z));}
    memset(head->c.z,0,sizeof(head->c.z));memset(&f->socket,0,sizeof(f->socket));
    som_look_sockets_of(1,(const uint8_t(*)[SOM_RIG_BOX])head->at,w,&head->rig,&f->socket);
    som_look_sockets_of(0,(const uint8_t(*)[SOM_RIG_BOX])body->at,w,&body->rig,&f->socket);
    unsigned cloth=0;
    for(unsigned i=0;i<SOM_LS_COUNT;i++){const int at=som_look_find(in->lib,in->look->item[i].id);if(at>=0)cloth|=in->lib->asset[at].cloth|in->lib->asset[at].trim;}
    const int arms=in->look->colour[SOM_LC_GLOVES].set||in->look->colour[SOM_LC_SLEEVES].set||(cloth&(1u<<SOM_LC_GLOVES|1u<<SOM_LC_SLEEVES))!=0u;
    som_look_parts(in,body,arms);
    if(apart)som_look_pass_turn(body,head,4u-apart,1);
    som_look_regions(in,head,&f->socket);
    for(unsigned i=0;i<SOM_LS_COUNT;i++)
        if(in->look->item[i].id[0]||i==SOM_LS_FRINGE)som_look_item(in,i,head,body,picture,f);
    /* back to the picture's own frame, the higher layer of the two on top */
    static SomLookCanvas out;const SomLookCanvas *c=&head->c;unsigned back=(4u-f->rig.orient)&3u;
    if(apart){
        memset(out.z,0,sizeof(out.z));
        for(unsigned i=0;i<2u;i++){
            const SomLookCanvas *from=i?&head->c:&body->c;const unsigned k=4u-(i?f->rig.orient:f->rig.torso);
            for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++)if(from->z[y][x]){
                const SomAnatomyPoint t=som_rig_turn((SomAnatomyPoint){(int16_t)x,(int16_t)y},k,SOM_EDIT_BOX);
                if(out.z[t.y][t.x]>from->z[y][x])continue;
                out.z[t.y][t.x]=from->z[y][x];memcpy(out.rgb[t.y][t.x],from->rgb[y][x],3);
            }
        }
        c=&out;back=0;
    }
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        if(!c->z[y][x]||f->n>=SOM_LOOK_PIXELS)continue;
        const SomAnatomyPoint p=som_rig_turn((SomAnatomyPoint){(int16_t)x,(int16_t)y},back,SOM_EDIT_BOX);
        SomLookPixel *q=&f->px[f->n++];
        q->x=(int8_t)(p.x-SOM_EDIT_MARGIN);q->y=(int8_t)(p.y-SOM_EDIT_MARGIN);
        q->r=c->rgb[y][x][0];q->g=c->rgb[y][x][1];q->b=c->rgb[y][x][2];
    }
    f->key=key;
    return f;
}
#endif
