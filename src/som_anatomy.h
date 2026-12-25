#ifndef FLXTR_SOM_ANATOMY_H
#define FLXTR_SOM_ANATOMY_H
/* ManaRig: one anatomical rig for every hero picture, shared by gameplay,
 * the character creator preview and the offline calibration tool
 * (tools/som_anatomy_tool.c). docs/SOM-ANATOMY-RIG.md has the evidence
 * that led here and how to add assets.
 *
 * A "picture" is the hero's composed frame: the palette indices of all of
 * the hero's OAM pieces, painted into a 48 x 48 canvas whose (0, 0) is the
 * top-left corner of the pieces' bounding box (som_armour_compose at run
 * time; the same pieces rendered from the ROM offline). The canvas content
 * identifies the picture exactly (som_rig_fingerprint), so a picture is
 * measured once and the result is cached and never re-derived per frame:
 * no landmark can jitter while the picture stays the same.
 *
 * Landmarks are semantic, not rectangles: hair (palette 2-4), skin, eye
 * whites (15) and outline (1), per hero (som_rig_class). The head socket
 * used to wear another head's hair is the skull socket: the eye line and
 * the face's centre (front), the eye (profile) or the crown's centre plus
 * the hero's measured crown-to-eye distance (back, closed eyes). The neck
 * socket (chin + 1) is the attachment of a complete head asset. Both come
 * with the body's ground, pelvis, shoulders and hands for the debug overlay
 * and the exported metadata. Coordinates are native pixels in the canvas,
 * resolved before any camera or viewport scaling; all are integers. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SOM_RIG_REVISION 4u
#define SOM_RIG_BOX 48

typedef struct { int16_t x,y; } SomAnatomyPoint;
typedef struct { int x,y; } SomAnatomyOrigin;

typedef enum {
    SOM_BODY_BOY, SOM_BODY_GIRL, SOM_BODY_SPRITE, SOM_BODY_CUSTOM,
    SOM_BODY_COUNT
} SomBodyId;
/* Picture views, the same numbering as som_hair_styles.h SOM_VIEW_*. */
enum { SOM_RIG_BACK, SOM_RIG_FRONT, SOM_RIG_RIGHT, SOM_RIG_LEFT, SOM_RIG_NONE };
typedef enum {
    SOM_FACE_UP, SOM_FACE_DOWN, SOM_FACE_RIGHT, SOM_FACE_LEFT,
    SOM_FACE_COUNT
} SomFacing;
typedef enum {
    SOM_ANIM_IDLE, SOM_ANIM_WALK, SOM_ANIM_RUN, SOM_ANIM_ATTACK_PREP,
    SOM_ANIM_ATTACK, SOM_ANIM_RECOVERY, SOM_ANIM_GUARD, SOM_ANIM_PARRY,
    SOM_ANIM_DODGE, SOM_ANIM_HIT, SOM_ANIM_KNOCKDOWN, SOM_ANIM_CAST,
    SOM_ANIM_JUMP, SOM_ANIM_TECHNIQUE, SOM_ANIM_VICTORY, SOM_ANIM_SCENE,
    SOM_ANIM_FAMILY_COUNT
} SomAnimationFamily;
typedef enum { SOM_RIG_SOURCE_TEMPLATE, SOM_RIG_SOURCE_INFERRED, SOM_RIG_SOURCE_AUTHORED } SomRigSource;
/* How a head asset attaches: a hairstyle worn over the body's own face
 * (every ROM head today) meets the skull socket; a complete head (face
 * included) meets the neck socket. */
typedef enum { SOM_ATTACH_SKULL, SOM_ATTACH_NECK } SomAttachMode;

/* Pixel classes, per hero palette (read from the ROM's standing pictures,
 * docs/SOM-ANATOMY-RIG.md): the boy 1 outline, 2-4 hair, 5-7 skin, 8-A
 * headband; the girl 2-4 hair (7 doubles as its highlight), 8-9 her bow,
 * 6-7 skin, 5 her irises and clothes; the sprite 3, 4, 8, 9 hair with 2 its
 * outline, C-F the puffs, 5-7 skin. 15 is an eye white only beside skin
 * (som_rig_eye): the sprite's puffs are white too. SOM_RIG_DONOR is the
 * head pack's role image (1 outline, 2-4 hair, 5-7 skin, 15 white). */
#define SOM_RIG_DONOR 3u
enum { SOM_PX_NONE, SOM_PX_OUTLINE, SOM_PX_HAIR, SOM_PX_HAIR_EXTRA, SOM_PX_SKIN, SOM_PX_EYE, SOM_PX_OTHER };
static inline unsigned som_rig_class(unsigned who,unsigned c){
    if(!c)return SOM_PX_NONE;
    if(c==15u)return SOM_PX_EYE;
    if(c==1u)return SOM_PX_OUTLINE;
    switch(who){
    case 1u:
        if(c>=2u&&c<=4u)return SOM_PX_HAIR;
        if(c==8u||c==9u)return SOM_PX_HAIR_EXTRA;
        return c==6u||c==7u?SOM_PX_SKIN:SOM_PX_OTHER;
    case 2u:
        if(c==3u||c==4u||c==8u||c==9u)return SOM_PX_HAIR;
        if(c==2u||(c>=12u&&c<=14u))return SOM_PX_HAIR_EXTRA;
        return c>=5u&&c<=7u?SOM_PX_SKIN:SOM_PX_OTHER;
    default:
        if(c>=2u&&c<=4u)return SOM_PX_HAIR;
        return c>=5u&&c<=7u?SOM_PX_SKIN:SOM_PX_OTHER;
    }
}
/* Class with context: a white that touches no skin is not an eye (the
 * sprite's puffs: hair extra). */
static inline unsigned som_rig_class_at(const uint8_t *img,unsigned pitch,int w,int h,unsigned who,int x,int y){
    const unsigned k=som_rig_class(who,img[(size_t)y*pitch+(unsigned)x]);
    if(k!=SOM_PX_EYE)return k;
    for(int dy=-1;dy<=1;dy++)for(int dx=-1;dx<=1;dx++){
        const int nx=x+dx,ny=y+dy;
        if(nx<0||ny<0||nx>=w||ny>=h)continue;
        if(som_rig_class(who,img[(size_t)ny*pitch+(unsigned)nx])==SOM_PX_SKIN)return SOM_PX_EYE;
    }
    return who==2u?SOM_PX_HAIR_EXTRA:SOM_PX_OTHER;
}

/* Native-body templates: used only for what a picture cannot show (the
 * eye line of a back view or of closed eyes, a chin hidden by the hands).
 * Measured from the ROM's standing pictures by tools/som_anatomy_tool.c
 * (`templates`), boy / girl / sprite; the tool fails if they drift. */
typedef struct {
    const char *asset_id;
    uint8_t eye_from_crown,chin_from_eye,skull_half,side_eye_inset;
    uint8_t height,shoulder_width,head_profile;
} SomBodyTemplate;
static const SomBodyTemplate som_body_templates[SOM_BODY_COUNT]={
    {"native-boy",   11,3,5,3,31,16,0},
    {"native-girl",  12,3,5,3,30,16,1},
    {"native-sprite",10,4,5,3,23,18,2},
    {"custom",       9,4,5,3, 0, 0,255},
};

typedef struct { int16_t l,t,r,b; } SomRigBox;     /* inclusive */
typedef struct {
    uint8_t valid,view,eyes,source;    /* view SOM_RIG_*; eyes: eye-white clusters seen */
    uint8_t orient;                    /* quarter turns clockwise that stand the head upright */
    SomAnatomyPoint crown,eye,skull,chin,neck,ground,pelvis;
    SomAnatomyPoint shoulder_l,shoulder_r,hand_l,hand_r;
    uint8_t skull_half,head_w,head_h,body_h,shoulder_w,neck_w,torso_len;
    SomRigBox opaque,hair;
} SomFrameRig;

/* FNV-1a 64 of a picture: identical offline and in play. */
static inline uint64_t som_rig_fingerprint(const uint8_t *img,size_t bytes,unsigned who){
    uint64_t h=1469598103934665603ull^(uint64_t)(who+1u);
    h*=1099511628211ull;
    for(size_t i=0;i<bytes;i++){h^=img[i];h*=1099511628211ull;}
    return h?h:1u;
}

/* Transform an authored point from source-local pixels into target pixels.
 * Mirroring moves the point with the geometry (x -> width-1-x), it never
 * negates an offset; scaling rounds to the nearest native pixel. */
static inline SomAnatomyPoint som_anatomy_transform(SomAnatomyPoint p,
        unsigned source_width,int mirror,int scale_num,int scale_den){
    SomAnatomyPoint out={0,0};
    const int x=mirror?(int)source_width-1-(int)p.x:(int)p.x;
    if(scale_den<=0)scale_den=1;
    if(scale_num<0)scale_num=0;
    out.x=(int16_t)((x*scale_num+scale_den/2)/scale_den);
    out.y=(int16_t)(((int)p.y*scale_num+scale_den/2)/scale_den);
    return out;
}
/* head_origin = body_origin + body_socket - head_socket, one space. */
static inline SomAnatomyOrigin som_anatomy_attach(SomAnatomyOrigin body_origin,
        SomAnatomyPoint body_socket,SomAnatomyPoint head_socket){
    SomAnatomyOrigin out={body_origin.x+(int)body_socket.x-(int)head_socket.x,
                          body_origin.y+(int)body_socket.y-(int)head_socket.y};
    return out;
}

/* Authored corrections. Per picture (fingerprint) for the native heroes;
 * per animation family and facing for asset bodies without one picture
 * per frame. Absent entries keep the measured socket. */
typedef struct { uint64_t fingerprint; uint8_t who; int8_t dx,dy; } SomRigOverride;
typedef struct {
    SomAnatomyPoint delta[SOM_ANIM_FAMILY_COUNT][SOM_FACE_COUNT];
    uint8_t present[SOM_ANIM_FAMILY_COUNT][SOM_FACE_COUNT];
} SomRigOverrides;
static inline SomAnatomyPoint som_anatomy_family_socket(SomAnatomyPoint base,
        const SomRigOverrides *o,unsigned facing,unsigned family){
    if(o&&facing<SOM_FACE_COUNT&&family<SOM_ANIM_FAMILY_COUNT&&o->present[family][facing]){
        base.x=(int16_t)(base.x+o->delta[family][facing].x);
        base.y=(int16_t)(base.y+o->delta[family][facing].y);
    }
    return base;
}
static inline const SomRigOverride *som_rig_override_find(const SomRigOverride *list,size_t n,
                                                          uint64_t fingerprint,unsigned who){
    for(size_t i=0;list&&i<n;i++)if(list[i].fingerprint==fingerprint&&list[i].who==who)return &list[i];
    return NULL;
}
/* "who fingerprint dx dy" lines (# comments), the calibration tool's
 * export format. Returns the number of entries read (at most cap). */
static inline size_t som_rig_overrides_parse(const char *text,SomRigOverride *out,size_t cap){
    size_t n=0;
    while(text&&*text&&n<cap){
        const char *eol=strchr(text,'\n');
        const size_t len=eol?(size_t)(eol-text):strlen(text);
        char line[128];
        if(len<sizeof(line)){
            memcpy(line,text,len);line[len]=0;
            unsigned who=0;unsigned long long fp=0;int dx=0,dy=0;
            if(line[0]!='#'&&sscanf(line,"%u %llx %d %d",&who,&fp,&dx,&dy)==4&&who<3u&&
               dx>=-16&&dx<=16&&dy>=-16&&dy<=16){
                out[n].who=(uint8_t)who;out[n].fingerprint=fp;out[n].dx=(int8_t)dx;out[n].dy=(int8_t)dy;n++;
            }
        }
        text=eol?eol+1:text+len;
    }
    return n;
}

/* Measure one picture. who 0-2 (or SOM_RIG_DONOR), hint the facing the
 * game reports (SOM_RIG_*, NONE if unknown). The picture's own eye whites
 * win over the hint (the facing byte lags during turns); the hint decides
 * only a picture without eyes. eye_from_crown, chin_from_eye: the template
 * distances for a picture that does not show them. */
static inline int som_rig_measure(const uint8_t *img,unsigned pitch,unsigned width,unsigned height,
                                  unsigned who,unsigned hint,int eye_from_crown,int chin_from_eye,
                                  int side_eye_inset,SomFrameRig *rig){
    memset(rig,0,sizeof(*rig));
    if(!img||pitch<width||!width||!height||width>64u||height>64u)return 0;
    #define SOM_RIG_PX(x,y) img[(size_t)(y)*pitch+(unsigned)(x)]
    #define SOM_RIG_CLS(x,y) som_rig_class_at(img,pitch,W,H,who,(x),(y))
    const int W=(int)width,H=(int)height;
    int ol=W,ot=H,or_=-1,ob=-1,crown=-1,hl=W,hr=-1,hb=-1;
    for(int y=0;y<H;y++)for(int x=0;x<W;x++){
        const unsigned k=SOM_RIG_CLS(x,y);
        if(!k)continue;
        if(x<ol)ol=x;
        if(x>or_)or_=x;
        if(y<ot)ot=y;
        if(y>ob)ob=y;
        if(k==SOM_PX_HAIR){if(crown<0)crown=y;hb=y;}
    }
    if(or_<0||crown<0)return 0;                     /* nothing drawn, or no head */
    /* the crown band: the hair's centre and span in its first six rows */
    int sum=0,count=0;
    for(int y=crown;y<crown+6&&y<H;y++)for(int x=0;x<W;x++)if(SOM_RIG_CLS(x,y)==SOM_PX_HAIR){
        sum+=x;count++;
        if(x<hl)hl=x;
        if(x>hr)hr=x;
    }
    const int hcx=count?sum/count:(hl+hr)/2;
    /* eye whites under the crown, beside the hair: column clusters */
    int ex=0,ey=0,en=0,clusters=0,prev=-9;
    uint8_t cols[64];memset(cols,0,sizeof(cols));
    /* Shoes, cuffs and blades share the eyes' white: of the rows with white,
     * the group nearest to where this body's eyes are is the eyes. One more
     * than six rows off (hair swept up) must have skin beside it (revision 4). */
    int eye_t=0,eye_b=-1,eye_far=99;
    for(int y=crown+2,start=-1,face_by=0;y<=crown+21&&y<=H;y++){
        int white=0;
        for(int x=hl-5;y<H&&y<=crown+20&&x<=hr+5;x++)if(x>=0&&x<W&&SOM_RIG_CLS(x,y)==SOM_PX_EYE){
            white=1;
            for(int d=-2;d<=2;d++)if(x+d>=0&&x+d<W)face_by|=SOM_RIG_CLS(x+d,y)==SOM_PX_SKIN;
        }
        if(white){if(start<0)start=y;continue;}
        if(start<0)continue;
        const int off=start+(y-start)/2-(crown+eye_from_crown),far=off<0?-off:off;
        if(far<eye_far&&(far<=6||face_by)){eye_far=far;eye_t=start;eye_b=y-1;}
        start=-1;face_by=0;
    }
    for(int y=eye_t;y<=eye_b;y++)for(int x=hl-5;x<=hr+5;x++){
        if(x<0||x>=W||SOM_RIG_CLS(x,y)!=SOM_PX_EYE)continue;
        ex+=x;ey+=y;en++;cols[x]=1;
    }
    for(int x=0;x<W;x++)if(cols[x]){if(x-prev>2)clusters++;prev=x;}
    unsigned view;
    /* a profile looks where its iris is: iris ahead of the white, skin ahead
     * of the iris. Without a clear iris, the side of the hair's centre the eye
     * is on, unrounded (rounding both read the boy's left profile as his right
     * one: 82 of his 262 upright pictures; revision 3). */
    int ahead=0;
    for(int y=eye_t;clusters==1&&y<=eye_b;y++)for(int x=hl-5;x<=hr+5;x++){
        if(x<2||x+2>=W||SOM_RIG_CLS(x,y)!=SOM_PX_EYE)continue;
        for(int d=-1;d<=1;d+=2){
            const unsigned iris=SOM_RIG_PX(x+d,y);
            if((iris==1u||(who==1u&&iris==5u))&&som_rig_class(who,SOM_RIG_PX(x+2*d,y))==SOM_PX_SKIN)ahead+=d;
        }
    }
    if(!ahead)ahead=ex*count-sum*en;
    if(en){ex/=en;ey/=en;}
    if(clusters>=2)view=SOM_RIG_FRONT;
    else if(clusters==1)view=ahead>0||(!ahead&&hint!=SOM_RIG_LEFT)?SOM_RIG_RIGHT:SOM_RIG_LEFT;
    else view=hint<SOM_RIG_NONE?hint:SOM_RIG_BACK;
    rig->eyes=(uint8_t)(clusters>3?3:clusters);
    int eye_y=en?ey:crown+eye_from_crown,sock_x;
    if(view==SOM_RIG_FRONT)sock_x=en?ex:hcx;
    else if(view==SOM_RIG_BACK)sock_x=hcx;
    else if(en)sock_x=ex;
    else{
        /* a profile without an eye: the face's leading edge on the eye line */
        int edge=view==SOM_RIG_RIGHT?-1:W;
        for(int y=eye_y-1;y<=eye_y+1;y++)for(int x=0;x<W;x++){
            if(y<0||y>=H)continue;
            const unsigned k=SOM_RIG_CLS(x,y);
            if(k!=SOM_PX_SKIN&&k!=SOM_PX_OUTLINE)continue;
            if(view==SOM_RIG_RIGHT?x>edge:x<edge)edge=x;
        }
        if(edge<0||edge>=W)sock_x=hcx;
        else sock_x=view==SOM_RIG_RIGHT?edge-side_eye_inset:edge+side_eye_inset;
    }
    /* the face: skin connected to the eye line around the socket */
    uint8_t face[64][64];memset(face,0,sizeof(face));
    int stack[64*64],sp=0,chin=-1,fl=W,fr=-1;
    for(int y=eye_y;y<=eye_y+2&&y<H;y++)for(int x=sock_x-4;x<=sock_x+4;x++){
        if(x<0||x>=W||y<0)continue;
        const unsigned k=SOM_RIG_CLS(x,y);
        if((k==SOM_PX_SKIN||k==SOM_PX_EYE)&&!face[y][x]){face[y][x]=1;stack[sp++]=y*64+x;}
    }
    while(sp){
        const int p=stack[--sp],x=p%64,y=p/64;
        if(y>chin)chin=y;
        if(y>=eye_y-1&&y<=eye_y+1){if(x<fl)fl=x;if(x>fr)fr=x;}
        static const int dx4[4]={1,-1,0,0},dy4[4]={0,0,1,-1};
        for(int d=0;d<4;d++){
            const int nx=x+dx4[d],ny=y+dy4[d];
            if(nx<hl-3||nx>hr+3||nx<0||nx>=W||ny<eye_y-3||ny>eye_y+9||ny<0||ny>=H||face[ny][nx])continue;
            const unsigned k=SOM_RIG_CLS(nx,ny);
            if(k!=SOM_PX_SKIN&&k!=SOM_PX_EYE)continue;
            face[ny][nx]=1;stack[sp++]=ny*64+nx;
        }
    }
    if(chin<eye_y)chin=eye_y+chin_from_eye;
    if(chin>=H)chin=H-1;
    int skull_half=(hr-hl+1)/2;
    if(view==SOM_RIG_FRONT&&fr>fl)skull_half=(fr-fl)/2+1;
    else if(view!=SOM_RIG_BACK)skull_half=(hr-hl+1)/2;
    if(skull_half<3)skull_half=3;
    if(skull_half>9)skull_half=9;
    /* the neck: the middle of the face's lowest row */
    int nx_sum=0,nx_n=0;
    for(int x=0;x<W;x++)if(face[chin][x]){nx_sum+=x;nx_n++;}
    const int neck_x=nx_n?nx_sum/nx_n:sock_x;
    /* shoulders: the widest row in the three under the chin */
    int sl=neck_x,sr=neck_x,srow=chin+2<=ob?chin+2:ob;
    for(int y=srow;y<srow+3&&y<=ob;y++){
        int l=W,r=-1;
        for(int x=0;x<W;x++)if(SOM_RIG_PX(x,y)){if(x<l)l=x;if(x>r)r=x;}
        if(r>=l&&r-l>sr-sl){sl=l;sr=r;srow=y;}
    }
    /* hands: skin that is not the face, below the chin; the outermost */
    int hdl=-1,hdly=0,hdr=-1,hdry=0;
    for(int y=chin+1;y<=ob;y++)for(int x=0;x<W;x++){
        if(SOM_RIG_CLS(x,y)!=SOM_PX_SKIN||face[y][x])continue;
        if(hdl<0||x<hdl){hdl=x;hdly=y;}
        if(hdr<0||x>hdr){hdr=x;hdry=y;}
    }
    int gx=0,gn=0;
    for(int y=ob-1;y<=ob;y++)for(int x=0;x<W;x++)if(y>=0&&SOM_RIG_PX(x,y)){gx+=x;gn++;}
    rig->valid=1;rig->view=(uint8_t)view;rig->source=SOM_RIG_SOURCE_INFERRED;
    rig->crown=(SomAnatomyPoint){(int16_t)hcx,(int16_t)crown};
    rig->eye=(SomAnatomyPoint){(int16_t)(en?ex:sock_x),(int16_t)eye_y};
    rig->skull=(SomAnatomyPoint){(int16_t)sock_x,(int16_t)eye_y};
    rig->chin=(SomAnatomyPoint){(int16_t)neck_x,(int16_t)chin};
    rig->neck=(SomAnatomyPoint){(int16_t)neck_x,(int16_t)(chin+1)};
    rig->ground=(SomAnatomyPoint){(int16_t)(gn?gx/gn:(ol+or_)/2),(int16_t)ob};
    rig->pelvis=(SomAnatomyPoint){rig->ground.x,(int16_t)(chin+1+(ob-chin-1)*11/20)};
    rig->shoulder_l=(SomAnatomyPoint){(int16_t)sl,(int16_t)srow};
    rig->shoulder_r=(SomAnatomyPoint){(int16_t)sr,(int16_t)srow};
    rig->hand_l=hdl<0?rig->shoulder_l:(SomAnatomyPoint){(int16_t)hdl,(int16_t)hdly};
    rig->hand_r=hdr<0?rig->shoulder_r:(SomAnatomyPoint){(int16_t)hdr,(int16_t)hdry};
    rig->skull_half=(uint8_t)skull_half;
    rig->head_w=(uint8_t)(hr-hl+1);rig->head_h=(uint8_t)(chin-crown+1);
    rig->body_h=(uint8_t)(ob-crown+1);rig->shoulder_w=(uint8_t)(sr-sl+1);
    rig->neck_w=(uint8_t)(nx_n?nx_n:1);rig->torso_len=(uint8_t)(rig->pelvis.y-rig->neck.y);
    rig->opaque=(SomRigBox){(int16_t)ol,(int16_t)ot,(int16_t)or_,(int16_t)ob};
    rig->hair=(SomRigBox){(int16_t)hl,(int16_t)crown,(int16_t)hr,(int16_t)hb};
    #undef SOM_RIG_CLS
    #undef SOM_RIG_PX
    return 1;
}
/* ---- head orientation: knocked down, rolling, upside down ----
 * A lying head is the same pixel art turned a quarter: the picture is turned
 * upright (exact, integer), rigged and dressed there, and the result turned
 * back. The turn comes from the eye whites (a pair side by side: upright or
 * upside down; stacked: lying) and else from where the hair sits around the
 * face (hair two times further sideways than up: lying). */
static inline SomAnatomyPoint som_rig_turn(SomAnatomyPoint p,unsigned k,int n){
    switch(k&3u){
    case 1u:return (SomAnatomyPoint){(int16_t)(n-1-p.y),p.x};
    case 2u:return (SomAnatomyPoint){(int16_t)(n-1-p.x),(int16_t)(n-1-p.y)};
    case 3u:return (SomAnatomyPoint){p.y,(int16_t)(n-1-p.x)};
    default:return p;
    }
}
static inline void som_rig_turn_image(const uint8_t *src,uint8_t *dst,int n,unsigned k){
    for(int y=0;y<n;y++)for(int x=0;x<n;x++){
        const SomAnatomyPoint t=som_rig_turn((SomAnatomyPoint){(int16_t)x,(int16_t)y},k,n);
        dst[t.y*n+t.x]=src[y*n+x];
    }
}
static inline unsigned som_rig_orientation(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who){
    const int N=SOM_RIG_BOX;
    int hx=0,hy=0,hn=0,l=N,t=N,r=-1,b=-1;
    for(int y=0;y<N;y++)for(int x=0;x<N;x++)if(som_rig_class(who,img[y][x])==SOM_PX_HAIR){
        hx+=x;hy+=y;hn++;
        if(x<l)l=x;
        if(x>r)r=x;
        if(y<t)t=y;
        if(y>b)b=y;
    }
    if(!hn)return 0;
    int sx=0,sy=0,sn=0;
    uint8_t ecol[SOM_RIG_BOX],erow[SOM_RIG_BOX];memset(ecol,0,sizeof(ecol));memset(erow,0,sizeof(erow));
    for(int y=t-6;y<=b+6;y++)for(int x=l-6;x<=r+6;x++){
        if(x<0||y<0||x>=N||y>=N)continue;
        const unsigned k=som_rig_class_at(&img[0][0],SOM_RIG_BOX,N,N,who,x,y);
        if(k==SOM_PX_SKIN||k==SOM_PX_EYE){sx+=x;sy+=y;sn++;}
        if(k==SOM_PX_EYE){ecol[x]=1;erow[y]=1;}
    }
    if(!sn)return 0;
    const int dx=(hx*sn-sx*hn),dy=(hy*sn-sy*hn);          /* hair minus face, times hn*sn */
    int cc=0,rc=0,pc=-9,pr=-9;
    for(int i=0;i<N;i++){if(ecol[i]){if(i-pc>2)cc++;pc=i;}if(erow[i]){if(i-pr>2)rc++;pr=i;}}
    const int adx=dx<0?-dx:dx,ady=dy<0?-dy:dy,unit=hn*sn;
    if(cc>=2&&rc<=1)return dy>0&&ady>3*unit?2u:0u;          /* eyes side by side */
    if(rc>=2&&cc<=1)return dx<0?1u:3u;                       /* eyes stacked: lying */
    if(adx>=2*ady&&adx>=4*unit)return dx<0?1u:3u;
    if(dy>=3*unit&&adx<dy)return 2u;
    return 0u;
}
/* A hero picture with the template distances, turned upright first; the
 * landmarks come back in the picture's own coordinates. */
static inline int som_rig_measure_upright(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,
                                          SomFrameRig *rig,uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX]){
    if(who>2u)return 0;
    const SomBodyTemplate *t=&som_body_templates[who];
    const unsigned k=som_rig_orientation(img,who);
    if(k)som_rig_turn_image(&img[0][0],&up[0][0],SOM_RIG_BOX,k);
    else memcpy(up,img,SOM_RIG_BOX*SOM_RIG_BOX);
    /* a lying head's facing byte says nothing about the drawn face */
    if(!som_rig_measure(&up[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,k?SOM_RIG_NONE:hint,t->eye_from_crown,
                        t->chin_from_eye,t->side_eye_inset,rig))return 0;
    rig->orient=(uint8_t)k;
    return 1;
}
/* Landmarks of an upright rig in the picture's own coordinates. */
static inline void som_rig_unturn(SomFrameRig *rig){
    const unsigned back=(4u-rig->orient)&3u;
    if(!back)return;
    SomAnatomyPoint *pts[]={&rig->crown,&rig->eye,&rig->skull,&rig->chin,&rig->neck,&rig->ground,&rig->pelvis,
                            &rig->shoulder_l,&rig->shoulder_r,&rig->hand_l,&rig->hand_r};
    for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++)*pts[i]=som_rig_turn(*pts[i],back,SOM_RIG_BOX);
}
static inline int som_rig_measure_hero(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,
                                       SomFrameRig *rig){
    uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];
    if(!som_rig_measure_upright(img,who,hint,rig,up))return 0;
    som_rig_unturn(rig);
    return 1;
}
/* The socket a head of this mode meets on a measured picture, with an
 * authored correction (NULL: none). */
static inline SomAnatomyPoint som_rig_socket(const SomFrameRig *rig,SomAttachMode mode,const SomRigOverride *fix){
    SomAnatomyPoint p=mode==SOM_ATTACH_NECK?rig->neck:rig->skull;
    if(fix){p.x=(int16_t)(p.x+fix->dx);p.y=(int16_t)(p.y+fix->dy);}
    return p;
}
/* The facing byte (+0x10) as a rig hint. */
static inline unsigned som_rig_hint(unsigned facing){
    return facing==0x00u?SOM_RIG_BACK:facing==0x01u?SOM_RIG_FRONT:facing==0x02u?SOM_RIG_RIGHT:
           facing==0x82u?SOM_RIG_LEFT:SOM_RIG_NONE;
}
#endif
