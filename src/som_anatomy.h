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

#define SOM_RIG_REVISION 5u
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
/* Where a rig comes from, worst to best (som_rig_measure_upright): nothing
 * known, measured from the pixels, that with the neck of the same animation
 * family, the checked pose (som_rig_db.h), a player's correction on top. */
typedef enum { SOM_RIG_SOURCE_TEMPLATE, SOM_RIG_SOURCE_INFERRED, SOM_RIG_SOURCE_FAMILY, SOM_RIG_SOURCE_POSE,
               SOM_RIG_SOURCE_AUTHORED } SomRigSource;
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
/* From the skull to the neck of an upright head (the checked poses' own). */
static inline SomAnatomyPoint som_rig_neck_of(unsigned who,unsigned view){
    const int back=who==2u?3:2,down=who==1u?3:4;
    return (SomAnatomyPoint){(int16_t)(view==SOM_RIG_RIGHT?-back:view==SOM_RIG_LEFT?back:0),(int16_t)down};
}
static const SomBodyTemplate som_body_templates[SOM_BODY_COUNT]={
    {"native-boy",   11,3,5,3,31,16,0},
    {"native-girl",  12,3,5,3,30,16,1},
    {"native-sprite",10,4,5,3,23,18,2},
    {"custom",       9,4,5,3, 0, 0,255},
};

typedef struct { int16_t l,t,r,b; } SomRigBox;     /* inclusive */
/* One checked pose (assets/som_rig/poses.txt -> tools/som_anatomy_tool.c rigdb
 * -> som_rig_db.h): x in half pixels, both from the first drawn column and
 * row. l and r are the screen's. */
enum { SOM_RP_SKULL,SOM_RP_NECK,SOM_RP_CHIN,SOM_RP_EYE_L,SOM_RP_EYE_R,SOM_RP_PELVIS,SOM_RP_SHOULDER_L,SOM_RP_SHOULDER_R,
       SOM_RP_HAND_L,SOM_RP_HAND_R,SOM_RP_GRIP,SOM_RP_GROUND,SOM_RP_COUNT };
enum { SOM_RIG_HIDDEN=1, SOM_RIG_EYES=2, SOM_RIG_BY_HAND=4 };
typedef struct {
    uint8_t who,pose,view,turn,torso,flags,w,h;
    int8_t x2[SOM_RP_COUNT],y[SOM_RP_COUNT];
    uint8_t behind[4],arm[4];              /* l t r b, l > r: none */
    uint16_t families,by_hand;             /* bit per SomAnimationFamily; bit per SOM_RP_* set by hand */
} SomRigPose;
typedef struct { uint64_t key;uint16_t pose;uint8_t flips; } SomRigPoseKey;      /* flips: 1 mirrored, 2 upside down */
typedef struct {
    uint8_t valid,view,eyes,source;    /* view SOM_RIG_*; eyes: eye-white clusters seen */
    uint8_t orient;                    /* quarter turns clockwise that stand the head upright */
    uint8_t torso;                     /* the same for the body: a head turns without it */
    uint8_t hidden;                    /* the picture does not show the head */
    int16_t pose;                      /* the checked pose's number, -1: none */
    int16_t skull2,neck2;              /* their x in half pixels: a face's middle lies between two */
    SomRigBox behind,arm;              /* l > r: none */
    SomAnatomyPoint crown,eye,skull,chin,neck,ground,pelvis;
    SomAnatomyPoint shoulder_l,shoulder_r,hand_l,hand_r,grip,eye_l,eye_r;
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
    int neck_x=nx_n?nx_sum/nx_n:sock_x;
    /* a hand or an arm before the chin is skin too: a hero's neck keeps the
     * place under his skull it has in the checked poses */
    if(who<3u){const SomAnatomyPoint d=som_rig_neck_of(who,view);neck_x=sock_x+d.x;chin=eye_y+d.y-1;if(chin>=H)chin=H-1;}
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
    rig->pose=-1;rig->skull2=(int16_t)(2*rig->skull.x);rig->neck2=(int16_t)(2*rig->neck.x);rig->grip=rig->hand_r;
    rig->behind=rig->arm=(SomRigBox){1,0,0,0};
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
/* ---- what every pixel belongs to ----
 * Hair, bows and puffs, face, arms, clothes and the lines around them share
 * colours: a white is an eye, a puff or a shoe, the girl's lightest hair is
 * skin, the soles are hair. The rig says where the head is, so each piece is
 * told by where it hangs, for heads and looks alike. up: the picture with the
 * head upright, r: its rig in that frame. */
enum { SOM_PT_NONE, SOM_PT_HAIR, SOM_PT_HAIRLINE, SOM_PT_FACE, SOM_PT_ARM, SOM_PT_ARMLINE, SOM_PT_BAND, SOM_PT_CLOTH, SOM_PT_LINE };
typedef struct { uint8_t at[SOM_RIG_BOX][SOM_RIG_BOX]; } SomRigParts;
static inline int som_rig_in(const SomRigBox *b,int x,int y){return x>=b->l&&x<=b->r&&y>=b->t&&y<=b->b;}
/* What lies wholly in the hair is the hair's: a puff shades into the green of
 * his clothes, his forehead shows between two strands. Told by where it lies,
 * or it stays behind when the hair goes. lines: the outlines have their owner. */
static inline void som_rig_enclosed(const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],const uint8_t k[SOM_RIG_BOX][SOM_RIG_BOX],const SomFrameRig *r,SomRigParts *out,int lines){
    enum { N=SOM_RIG_BOX };
    if(r->hidden)return;
    const int most=lines?2:6;
    for(int y0=0;y0<N&&y0<=r->neck.y+(lines?0:4);y0++)for(int x0=0;x0<N;x0++){
        const unsigned was=out->at[y0][x0];
        if(!up[y0][x0]||k[y0][x0]==SOM_PX_OUTLINE||(lines?was!=SOM_PT_ARM&&was!=SOM_PT_CLOTH:was!=SOM_PT_NONE))continue;
        int16_t piece[6];int size=0,alone=1,touch=0;piece[size++]=(int16_t)(y0*N+x0);
        for(int at=0;at<size&&alone;at++){
            const int x=piece[at]%N,y=piece[at]/N;
            for(int j=-1;j<=1&&alone;j++)for(int i=-1;i<=1;i++){
                if(!(i||j)||x+i<0||y+j<0||x+i>=N||y+j>=N||!up[y+j][x+i])continue;
                const int p=(y+j)*N+x+i;const unsigned t=out->at[y+j][x+i];
                if(t==SOM_PT_HAIR||(lines&&t==SOM_PT_HAIRLINE)){touch++;continue;}
                if(t==SOM_PT_FACE&&k[y0][x0]==SOM_PX_SKIN&&y0<r->skull.y)continue;
                int in=0;for(int m=0;m<size;m++)in|=piece[m]==p;
                if(in)continue;
                if(t!=was||k[y+j][x+i]==SOM_PX_OUTLINE||size>=most){alone=0;break;}
                piece[size++]=(int16_t)p;
            }
        }
        if(alone&&touch>=4)for(int m=0;m<size;m++)out->at[piece[m]/N][piece[m]%N]=SOM_PT_HAIR;
    }
}
static inline void som_rig_parts(const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,const SomFrameRig *r,SomRigParts *out){
    enum { N=SOM_RIG_BOX };
    static uint8_t k[N][N],hair[N][N];static int16_t stack[N*N];
    memset(out,0,sizeof(*out));memset(hair,0,sizeof(hair));
    int sp=0;
    #define SOM_AT(xx,yy) ((xx)>=0&&(yy)>=0&&(xx)<N&&(yy)<N)
    for(int y=0;y<N;y++)for(int x=0;x<N;x++)k[y][x]=(uint8_t)som_rig_class_at(&up[0][0],N,N,N,who,x,y);
    const int E=r->skull.y,s2=r->skull2,chin=r->neck.y-1;
    /* the face: skin and eyes from the brows to the chin, as wide as the skull */
    if(!r->hidden&&r->view!=SOM_RIG_BACK){
        const int side=r->view==SOM_RIG_RIGHT?1:r->view==SOM_RIG_LEFT?-1:0;
        const int l2=s2-(side<0?12:side>0?7:11),r2=s2+(side>0?12:side<0?7:11);
        for(int y=E-1;y<=chin;y++)for(int x=0;x<N;x++){
            if(!SOM_AT(x,y)||2*x<l2||2*x>r2||som_rig_in(&r->arm,x,y)||(k[y][x]!=SOM_PX_SKIN&&k[y][x]!=SOM_PX_EYE))continue;
            if(who==1u&&y<E&&up[y][x]==7u)continue;                    /* her hair's light over the brows */
            if(who==2u&&k[y][x]==SOM_PX_EYE){                          /* cuffs, shoes and puffs shade into 13 and 14, his eyes never */
                int cloth=0;
                for(int i=0;i<4;i++){const int nx=x+(i==0)-(i==1),ny=y+(i==2)-(i==3);cloth|=SOM_AT(nx,ny)&&(up[ny][nx]==13u||up[ny][nx]==14u);}
                if(cloth)continue;
            }
            out->at[y][x]=SOM_PT_FACE;
        }
    }
    /* the girl's lightest hair and her skin's light are one colour: whose it is, its neighbours say */
    if(who==1u)for(int pass=0;pass<4;pass++)for(int y=0;y<N;y++)for(int x=0;x<N;x++){
        if(up[y][x]!=7u||out->at[y][x]||hair[y][x])continue;
        int h=0,s=0;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)if(SOM_AT(x+i,y+j)&&(i||j)){
            const unsigned c=up[y+j][x+i];
            h+=(c>=2u&&c<=4u)||hair[y+j][x+i]==9u;s+=c==6u||out->at[y+j][x+i]==SOM_PT_FACE;
        }
        if(h>s)hair[y][x]=9u;
    }
    /* bows and puffs: by what they lie in. A puff has the hair's line around it, a shoe the body's */
    for(int y0=0;y0<N;y0++)for(int x0=0;x0<N;x0++){
        if(k[y0][x0]!=SOM_PX_HAIR_EXTRA||(who==2u&&up[y0][x0]==2u)||hair[y0][x0])continue;
        int in=0,not_in=0;sp=0;stack[sp++]=(int16_t)(y0*N+x0);hair[y0][x0]=7u;
        for(int at=0;at<sp;at++){
            const int x=stack[at]%N,y=stack[at]/N;
            for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
                if(!SOM_AT(x+i,y+j)||!(i||j))continue;
                const unsigned c=up[y+j][x+i];
                if(k[y+j][x+i]==SOM_PX_HAIR_EXTRA&&!(who==2u&&c==2u)){if(!hair[y+j][x+i]){hair[y+j][x+i]=7u;stack[sp++]=(int16_t)((y+j)*N+x+i);}continue;}
                if(who==2u){in+=c==2u||c==3u||c==4u||c==8u||c==9u;not_in+=c==1u||(c>=5u&&c<=7u)||c==10u||c==11u;}
                else{in+=(c>=2u&&c<=4u)||hair[y+j][x+i]==9u;not_in+=c==6u||c==5u||c>=10u;}
            }
        }
        /* his shoes in a crouch, under all that hair: a puff starts higher and does not stand on the ground */
        int low=y0;for(int at=0;at<sp;at++)if(stack[at]/N>low)low=stack[at]/N;
        const int shoe=who==2u&&r->orient==r->torso&&y0>=r->neck.y-1&&low>=r->ground.y-3;
        const uint8_t v=in>not_in&&!shoe?8u:0u;
        for(int at=0;at<sp;at++)hair[stack[at]/N][stack[at]%N]=v?v:6u;          /* 6: looked at, not hair */
    }
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){
        if(hair[y][x]==6u||som_rig_in(&r->behind,x,y))hair[y][x]=0;
        else if(k[y][x]==SOM_PX_HAIR||(who==2u&&up[y][x]==2u))hair[y][x]=som_rig_in(&r->behind,x,y)?0u:8u;
    }
    /* of those, what hangs together from the skull: an arm may cross it, two pixels */
    sp=0;
    for(int y=0;y<N&&!r->hidden;y++)for(int x=0;x<N;x++){
        const int dx=2*x-s2,dy=y-(E-5);
        if(hair[y][x]&&dx*dx+4*dy*dy<=4*81){out->at[y][x]=SOM_PT_HAIR;stack[sp++]=(int16_t)(y*N+x);}
    }
    while(sp){
        const int p=stack[--sp],x=p%N,y=p/N;
        for(int j=-2;j<=2;j++)for(int i=-2;i<=2;i++)
            if(SOM_AT(x+i,y+j)&&hair[y+j][x+i]&&!out->at[y+j][x+i]){out->at[y+j][x+i]=SOM_PT_HAIR;stack[sp++]=(int16_t)((y+j)*N+x+i);}
    }
    som_rig_enclosed(up,k,r,out,0);
    /* the rest: arms, the band around the head, clothes; the body lies past the neck on the way to the pelvis */
    const int ax=2*r->pelvis.x-r->neck2,ay=2*(r->pelvis.y-r->neck.y);
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){
        if(out->at[y][x]||!up[y][x])continue;
        if(k[y][x]==SOM_PX_SKIN)out->at[y][x]=SOM_PT_ARM;
        else if(k[y][x]!=SOM_PX_OUTLINE){
            const int along=(2*x-r->neck2)*ax+2*(y-r->neck.y)*ay;
            out->at[y][x]=who==0u&&up[y][x]>=8u&&up[y][x]<=10u&&along<0&&!r->hidden?SOM_PT_BAND:SOM_PT_CLOTH;
        }
    }
    /* the sprite's trousers have the colour of his skin's shadow: a piece with no lit skin in it, thrown up beside the head, is a leg.
     * Her curls end in the colour of her skin: a few pixels at the hair and at no sleeve are no hand */
    if(who){
        static uint8_t seen[N][N];memset(seen,0,sizeof(seen));
        for(int y0=0;y0<N;y0++)for(int x0=0;x0<N;x0++){
            if(out->at[y0][x0]!=SOM_PT_ARM||seen[y0][x0])continue;
            int n=0,lit=0,by=0,sleeve=0;stack[n++]=(int16_t)(y0*N+x0);seen[y0][x0]=1;
            for(int at=0;at<n;at++){
                const int x=stack[at]%N,y=stack[at]/N;lit|=up[y][x]!=5u;
                for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)
                    if(SOM_AT(x+i,y+j)){
                        const unsigned t=out->at[y+j][x+i];
                        by|=t==SOM_PT_HAIR;sleeve|=t==SOM_PT_CLOTH;
                        if(t==SOM_PT_ARM&&!seen[y+j][x+i]){seen[y+j][x+i]=1;stack[n++]=(int16_t)((y+j)*N+x+i);}
                    }
            }
            const int leg=who==2u&&!lit&&y0<r->neck.y,curl=who==1u&&n<=4&&by&&!sleeve&&y0<r->neck.y&&!r->hidden;
            if(leg||curl)for(int at=0;at<n;at++)out->at[stack[at]/N][stack[at]%N]=leg?SOM_PT_CLOTH:SOM_PT_HAIR;
        }
    }
    /* a line belongs to the hair unless a body lies on it too */
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){
        if(out->at[y][x]||!up[y][x])continue;
        int h=0,a=0,o=0;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)if(SOM_AT(x+i,y+j)&&(i||j)){
            const unsigned t=out->at[y+j][x+i];
            h+=t==SOM_PT_HAIR;a+=t==SOM_PT_ARM;o+=(t==SOM_PT_FACE||t==SOM_PT_CLOTH||t==SOM_PT_BAND)&&!(i&&j);
        }
        out->at[y][x]=(uint8_t)(a>=2?SOM_PT_ARMLINE:h&&!o?SOM_PT_HAIRLINE:SOM_PT_LINE);
    }
    for(int pass=0;pass<2;pass++)for(int y=0;y<N;y++)for(int x=0;x<N;x++)if(out->at[y][x]==SOM_PT_LINE){       /* a line of lines inside the hair */
        int h=0,o=0;
        for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)if(SOM_AT(x+i,y+j)&&(i||j)){
            const unsigned t=out->at[y+j][x+i];h+=t==SOM_PT_HAIR||t==SOM_PT_HAIRLINE;o+=t==SOM_PT_FACE||t==SOM_PT_CLOTH||t==SOM_PT_BAND||t==SOM_PT_ARM;
        }
        if(h&&!o)out->at[y][x]=SOM_PT_HAIRLINE;
    }
    som_rig_enclosed(up,k,r,out,1);
    #undef SOM_AT
}
/* ---- the checked poses ----
 * All the hero pictures of the game come from 202 piece lists, the same
 * numbers for all three, each shown as it is, mirrored or upside down. Their
 * sockets are set by hand on contact sheets (assets/som_rig/poses.txt), not
 * guessed at in play; the drawn pixels alone say which pose is on the screen,
 * so a facing byte or an animation number that runs ahead cannot move a head. */
/* The picture's key: its drawn part alone, wherever it lies on the canvas. */
static inline uint64_t som_rig_pose_key(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,int *left,int *top){
    int l=SOM_RIG_BOX,t=SOM_RIG_BOX,r=-1,b=-1;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){
        if(x<l)l=x;
        if(x>r)r=x;
        if(y<t)t=y;
        b=y;
    }
    if(r<0)return 0;
    uint64_t h=1469598103934665603ull^(uint64_t)(who+1u+4u*(unsigned)(r-l+1));
    h*=1099511628211ull;
    for(int y=t;y<=b;y++)for(int x=l;x<=r;x++){h^=img[y][x];h*=1099511628211ull;}
    *left=l;*top=t;
    return h?h:1u;
}
#ifndef SOM_RIG_NO_POSES
#include "som_rig_db.h"
#else
static const SomRigPose som_rig_poses[1]={{0}};static const SomRigPoseKey som_rig_pose_keys[1]={{0,0,0}};
#define SOM_RIG_POSES 0u
#define SOM_RIG_POSE_KEYS 0u
static const int8_t som_rig_family_neck[3][SOM_ANIM_FAMILY_COUNT][4][2]={{{{0}}}};
#endif
static inline const SomRigPose *som_rig_pose_find(uint64_t key,unsigned *flips){
    unsigned lo=0,hi=SOM_RIG_POSE_KEYS;
    while(key&&lo<hi){
        const unsigned mid=(lo+hi)/2u;
        if(som_rig_pose_keys[mid].key==key){*flips=som_rig_pose_keys[mid].flips;return &som_rig_poses[som_rig_pose_keys[mid].pose];}
        if(som_rig_pose_keys[mid].key<key)lo=mid+1u;else hi=mid;
    }
    return NULL;
}
/* The checked rig of a whole picture (1), or a rig play found for a cut one (2, som_rig_play.h). */
typedef struct { uint64_t key;int left,top;SomFrameRig rig; } SomRigAdopted;
static SomRigAdopted som_rig_adopted[3][8];static unsigned som_rig_adopted_next[3];
static inline void som_rig_shift(SomFrameRig *r,int dx,int dy);
static inline void som_rig_of_pose(const SomRigPose *p,unsigned flips,int left,int top,SomFrameRig *r);
static inline int som_rig_find(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,SomFrameRig *rig){
    int l=0,t=0;unsigned flips=0;const uint64_t key=som_rig_pose_key(img,who,&l,&t);
    if(!key||who>2u)return 0;
    const SomRigPose *p=som_rig_pose_find(key,&flips);
    if(p){som_rig_of_pose(p,flips,l,t,rig);return 1;}
    for(unsigned i=0;i<8u;i++){
        const SomRigAdopted *a=&som_rig_adopted[who][i];
        if(a->key==key){*rig=a->rig;som_rig_shift(rig,l-a->left,t-a->top);return 2;}
    }
    return 0;
}
static inline void som_rig_adopt(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,const SomFrameRig *rig){
    SomRigAdopted *a=&som_rig_adopted[who][som_rig_adopted_next[who]++%8u];
    a->key=som_rig_pose_key(img,who,&a->left,&a->top);a->rig=*rig;
}
static inline int som_rig_known(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who){        /* checked: no hint can change its rig */
    SomFrameRig r;return som_rig_find(img,who,&r);
}
/* Every point of a rig a quarter turn or more clockwise, half pixels kept. */
static inline void som_rig_turn_rig(SomFrameRig *r,unsigned k){
    k&=3u;
    if(!k)return;
    const int n=SOM_RIG_BOX;
    const int s2=r->skull2,n2=r->neck2,sy=r->skull.y,ny=r->neck.y;
    SomAnatomyPoint *pts[]={&r->crown,&r->eye,&r->skull,&r->chin,&r->neck,&r->ground,&r->pelvis,
                            &r->shoulder_l,&r->shoulder_r,&r->hand_l,&r->hand_r,&r->grip,&r->eye_l,&r->eye_r};
    for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++)*pts[i]=som_rig_turn(*pts[i],k,n);
    r->skull2=(int16_t)(k==2u?2*(n-1)-s2:k==1u?2*(n-1-sy):2*sy);r->neck2=(int16_t)(k==2u?2*(n-1)-n2:k==1u?2*(n-1-ny):2*ny);
    SomRigBox *boxes[2]={&r->behind,&r->arm};
    for(unsigned i=0;i<2u;i++)if(boxes[i]->l<=boxes[i]->r){
        const SomAnatomyPoint a=som_rig_turn((SomAnatomyPoint){boxes[i]->l,boxes[i]->t},k,n),b=som_rig_turn((SomAnatomyPoint){boxes[i]->r,boxes[i]->b},k,n);
        *boxes[i]=(SomRigBox){a.x<b.x?a.x:b.x,a.y<b.y?a.y:b.y,a.x<b.x?b.x:a.x,a.y<b.y?b.y:a.y};
    }
}
/* The same rig on a canvas that starts dx, dy further up and left. */
static inline void som_rig_shift(SomFrameRig *r,int dx,int dy){
    SomAnatomyPoint *pts[]={&r->crown,&r->eye,&r->skull,&r->chin,&r->neck,&r->ground,&r->pelvis,
                            &r->shoulder_l,&r->shoulder_r,&r->hand_l,&r->hand_r,&r->grip,&r->eye_l,&r->eye_r};
    for(unsigned i=0;i<sizeof(pts)/sizeof(pts[0]);i++){pts[i]->x=(int16_t)(pts[i]->x+dx);pts[i]->y=(int16_t)(pts[i]->y+dy);}
    r->skull2=(int16_t)(r->skull2+2*dx);r->neck2=(int16_t)(r->neck2+2*dx);
    SomRigBox *boxes[2]={&r->behind,&r->arm};
    for(unsigned i=0;i<2u;i++)if(boxes[i]->l<=boxes[i]->r){boxes[i]->l=(int16_t)(boxes[i]->l+dx);boxes[i]->r=(int16_t)(boxes[i]->r+dx);boxes[i]->t=(int16_t)(boxes[i]->t+dy);boxes[i]->b=(int16_t)(boxes[i]->b+dy);}
}
/* Landmarks of an upright rig in the picture's own coordinates. */
static inline void som_rig_unturn(SomFrameRig *rig){som_rig_turn_rig(rig,4u-rig->orient);}
/* A checked pose as the rig of this picture, in the picture's own frame. */
static inline void som_rig_of_pose(const SomRigPose *p,unsigned flips,int left,int top,SomFrameRig *r){
    SomAnatomyPoint at[SOM_RP_COUNT];int two[SOM_RP_COUNT];
    memset(r,0,sizeof(*r));
    for(unsigned i=0;i<SOM_RP_COUNT;i++){
        const int x2=flips&1u?2*((int)p->w-1)-p->x2[i]:p->x2[i],y=flips&2u?(int)p->h-1-p->y[i]:p->y[i];
        two[i]=x2+2*left;at[i]=(SomAnatomyPoint){(int16_t)((two[i]+128)/2-64),(int16_t)(y+top)};
    }
    const unsigned m=flips&1u,v=p->view;                    /* l and r stay the screen's */
    const int mirrored=(flips&1u)!=0u;
    r->valid=1;r->pose=(int16_t)p->pose;r->source=SOM_RIG_SOURCE_POSE;r->hidden=p->flags&SOM_RIG_HIDDEN;
    r->view=(uint8_t)(((flips&1u)^(flips>>1&1u))&&v>=SOM_RIG_RIGHT?v^1u:v);
    r->orient=(uint8_t)((flips&2u?2u-p->turn:p->turn)&3u);r->torso=(uint8_t)((flips&2u?2u-p->torso:p->torso)&3u);
    if(m){r->orient=(uint8_t)((4u-r->orient)&3u);r->torso=(uint8_t)((4u-r->torso)&3u);}
    r->eyes=(uint8_t)(p->flags&SOM_RIG_EYES?(v==SOM_RIG_FRONT?2u:1u):0u);
    r->skull=at[SOM_RP_SKULL];r->neck=at[SOM_RP_NECK];r->chin=at[SOM_RP_CHIN];r->eye=r->skull;
    r->skull2=(int16_t)two[SOM_RP_SKULL];r->neck2=(int16_t)two[SOM_RP_NECK];
    r->pelvis=at[SOM_RP_PELVIS];r->ground=at[SOM_RP_GROUND];r->grip=at[SOM_RP_GRIP];
    r->shoulder_l=at[mirrored?SOM_RP_SHOULDER_R:SOM_RP_SHOULDER_L];r->shoulder_r=at[mirrored?SOM_RP_SHOULDER_L:SOM_RP_SHOULDER_R];
    r->eye_l=at[mirrored?SOM_RP_EYE_R:SOM_RP_EYE_L];r->eye_r=at[mirrored?SOM_RP_EYE_L:SOM_RP_EYE_R];
    r->hand_l=at[mirrored?SOM_RP_HAND_R:SOM_RP_HAND_L];r->hand_r=at[mirrored?SOM_RP_HAND_L:SOM_RP_HAND_R];
    SomRigBox *box[2]={&r->behind,&r->arm};const uint8_t *from[2]={p->behind,p->arm};
    for(unsigned i=0;i<2u;i++){
        const int l=from[i][0],t=from[i][1],rr=from[i][2],b=from[i][3],w=p->w-1,h=p->h-1;
        if(l>rr){*box[i]=(SomRigBox){1,0,0,0};continue;}
        *box[i]=(SomRigBox){(int16_t)((flips&1u?w-rr:l)+left),(int16_t)((flips&2u?h-b:t)+top),(int16_t)((flips&1u?w-l:rr)+left),(int16_t)((flips&2u?h-t:b)+top)};
    }
}
/* What only the pixels tell: the drawn box, the hair's, the crown. up: the
 * head upright, r in that frame. */
static inline void som_rig_extent(const SomRigParts *q,const uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,SomFrameRig *r){
    SomRigBox o={SOM_RIG_BOX,SOM_RIG_BOX,-1,-1},h=o;int sum=0,n=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(up[y][x]){
        SomRigBox *b[2]={&o,q->at[y][x]==SOM_PT_HAIR&&som_rig_class(who,up[y][x])==SOM_PX_HAIR?&h:NULL};
        for(unsigned i=0;i<2u;i++)if(b[i]){
            if(x<b[i]->l)b[i]->l=(int16_t)x;
            if(x>b[i]->r)b[i]->r=(int16_t)x;
            if(y<b[i]->t)b[i]->t=(int16_t)y;
            b[i]->b=(int16_t)y;
        }
    }
    r->opaque=o;
    if(h.r<0)h=(SomRigBox){(int16_t)(r->skull.x-5),(int16_t)(r->skull.y-10),(int16_t)(r->skull.x+5),r->skull.y};
    /* the crown: no further up than a head is high (hair blown up is hair, not skull) */
    const int least=r->skull.y-(int)som_body_templates[who].eye_from_crown-1;
    const int crown=h.t<least?least:h.t;
    int l=SOM_RIG_BOX,rr=-1;
    for(int y=crown;y<r->skull.y&&y<SOM_RIG_BOX;y++)for(int x=r->skull.x-8;x<=r->skull.x+9;x++)
        if(x>=0&&y>=0&&x<SOM_RIG_BOX&&q->at[y][x]==SOM_PT_HAIR){if(y<crown+6){sum+=x;n++;}if(x<l)l=x;if(x>rr)rr=x;}
    r->crown=(SomAnatomyPoint){(int16_t)(n?sum/n:r->skull.x),(int16_t)crown};
    r->hair=(SomRigBox){(int16_t)(rr<0?h.l:l),h.t,(int16_t)(rr<0?h.r:rr),h.b};
    static const uint8_t half[3][4]={{6,4,6,6},{5,4,6,6},{7,3,5,5}};
    r->skull_half=half[who][r->view&3u];
    r->head_w=(uint8_t)(r->hair.r-r->hair.l+1);r->head_h=(uint8_t)(r->chin.y>=crown?r->chin.y-crown+1:1);
    r->body_h=(uint8_t)(o.b-o.t+1);r->neck_w=3;
    const int sw=r->shoulder_r.x-r->shoulder_l.x,tl=r->pelvis.y-r->neck.y;
    r->shoulder_w=(uint8_t)(sw<0?1:sw+1);r->torso_len=(uint8_t)(tl<0?-tl:tl);
}
/* The body's sockets, given a head and a neck: in the frame its torso stands
 * in. Used to make the checked poses and for a picture that is not one. */
static inline void som_rig_body(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,SomFrameRig *r){
    enum { N=SOM_RIG_BOX };
    static uint8_t b[N][N],p[N][N],up[N][N],w[N][N];static SomRigParts q;
    /* r arrives and leaves in the picture's own frame */
    som_rig_turn_image(&img[0][0],&up[0][0],N,r->orient);
    SomFrameRig h=*r;som_rig_turn_rig(&h,r->orient);
    if(h.pelvis.y==h.neck.y&&h.pelvis.x==h.neck.x){h.pelvis.y=(int16_t)(h.neck.y+7);h.pelvis.x=h.neck.x;}
    som_rig_parts((const uint8_t(*)[N])up,who,&h,&q);
    som_rig_turn_image(&q.at[0][0],&w[0][0],N,(4u-r->orient)&3u);
    const unsigned turn=r->torso;
    som_rig_turn_image(&img[0][0],&b[0][0],N,turn);som_rig_turn_image(&w[0][0],&p[0][0],N,turn);
    som_rig_turn_rig(r,turn);
    int ob=-1,ol=N,or_=-1;
    for(int y=0;y<N;y++)for(int x=0;x<N;x++)if(b[y][x]&&p[y][x]!=SOM_PT_HAIR&&p[y][x]!=SOM_PT_HAIRLINE){if(y>ob)ob=y;if(x<ol)ol=x;if(x>or_)or_=x;}
    if(ob<r->neck.y)ob=r->neck.y+4<N?r->neck.y+4:N-1;
    int gx=0,gn=0;
    for(int y=ob-1;y<=ob;y++)for(int x=0;x<N;x++)if(y>=0&&b[y][x]&&p[y][x]!=SOM_PT_HAIR){gx+=x;gn++;}
    r->ground=(SomAnatomyPoint){(int16_t)(gn?gx/gn:r->neck.x),(int16_t)ob};
    const int py=r->neck.y+(ob-r->neck.y)*11/20;
    int cx=0,cn=0;
    for(int y=py-1;y<=py+1;y++)for(int x=0;x<N;x++)if(y>=0&&y<N&&p[y][x]==SOM_PT_CLOTH){cx+=x;cn++;}
    const int px=r->ground.x;int cloth=cn?cx/cn:px;
    if(cloth-px<=1&&px-cloth<=1)cloth=px;
    r->pelvis=(SomAnatomyPoint){(int16_t)cloth,(int16_t)py};
    /* shoulders: the body's own width under the neck, arms and hair left out; no wider than a hero's */
    const int most=who==2u?6:5,row=r->neck.y+(who==1u?3:2);
    int sl=N,sr=-1;
    for(int y=row-1;y<=row+1;y++)for(int x=r->neck.x-most-1;x<=r->neck.x+most+1;x++)
        if(x>=0&&y>=0&&x<N&&y<N&&(p[y][x]==SOM_PT_CLOTH||p[y][x]==SOM_PT_ARM)){if(x<sl)sl=x;if(x>sr)sr=x;}
    if(sr-sl<4){sl=r->neck.x-most+1;sr=r->neck.x+most-1;}
    r->shoulder_l=(SomAnatomyPoint){(int16_t)sl,(int16_t)row};r->shoulder_r=(SomAnatomyPoint){(int16_t)sr,(int16_t)row};
    /* hands: an arm's far ends, one to each side of the body. An ear is no arm: six pixels at least */
    int far[2]={-1,-1};SomAnatomyPoint hand[2]={r->shoulder_l,r->shoulder_r};
    static int16_t stack[N*N];
    for(int y0=0;y0<N;y0++)for(int x0=0;x0<N;x0++){
        if(p[y0][x0]!=SOM_PT_ARM)continue;
        int sp=0;stack[sp++]=(int16_t)(y0*N+x0);p[y0][x0]=99u;
        for(int at=0;at<sp;at++)for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++){
            const int x=stack[at]%N+i,y=stack[at]/N+j;
            if(x>=0&&y>=0&&x<N&&y<N&&p[y][x]==SOM_PT_ARM){p[y][x]=99u;stack[sp++]=(int16_t)(y*N+x);}
        }
        for(int at=0;at<sp&&sp>=6;at++){
            const int x=stack[at]%N,y=stack[at]/N,o=2*x>r->neck2,dx=x-(o?sr:sl),dy=y-row,d=dx*dx+dy*dy;
            if(d>far[o]){far[o]=d;hand[o]=(SomAnatomyPoint){(int16_t)x,(int16_t)y};}
        }
    }
    r->hand_l=hand[0];r->hand_r=hand[1];r->grip=hand[1];
    som_rig_turn_rig(r,4u-turn);
}
/* The rig of a hero picture. up receives it with the head upright, rig comes
 * in that frame (som_rig_unturn: back to the picture's own). hint: the facing
 * the game reports, SOM_RIG_HINT adds the animation family; both only matter
 * for a picture that is no checked pose. 0: no head in it, wear nothing. */
#define SOM_RIG_HINT(view,family) ((view)|((family)<SOM_ANIM_FAMILY_COUNT?(family)+1u:0u)<<3)
#define SOM_RIG_GUESS 0x100u          /* in a hint: as if nobody had checked this picture (tools) */
static inline int som_rig_measure_parts(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,
                                        SomFrameRig *rig,uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX],SomRigParts *parts){
    if(who>2u)return 0;
    static SomRigParts own;
    if(!parts)parts=&own;
    int left,top;
    if(!som_rig_pose_key(img,who,&left,&top))return 0;                /* an empty picture */
    if((hint&SOM_RIG_GUESS)||!som_rig_find(img,who,rig)){
        const SomBodyTemplate *t=&som_body_templates[who];
        const unsigned k=som_rig_orientation(img,who),family=hint>>3&31u;
        som_rig_turn_image(&img[0][0],&up[0][0],SOM_RIG_BOX,k);
        /* a lying head's facing byte says nothing about the drawn face */
        if(!som_rig_measure(&up[0][0],SOM_RIG_BOX,SOM_RIG_BOX,SOM_RIG_BOX,who,k?SOM_RIG_NONE:hint&7u,t->eye_from_crown,
                            t->chin_from_eye,t->side_eye_inset,rig))return 0;
        rig->orient=(uint8_t)k;rig->torso=(uint8_t)k;
        if(family&&family<=SOM_ANIM_FAMILY_COUNT&&!k){                    /* as this animation's checked poses hold their head */
            const int8_t *d=som_rig_family_neck[who][family-1u][rig->view&3u];
            if(d[1]){
                rig->neck2=(int16_t)(rig->skull2+d[0]);rig->neck=(SomAnatomyPoint){(int16_t)(rig->neck2>>1),(int16_t)(rig->skull.y+d[1])};
                rig->chin=(SomAnatomyPoint){rig->neck.x,(int16_t)(rig->neck.y-1)};rig->source=SOM_RIG_SOURCE_FAMILY;
            }
        }
        rig->pelvis=rig->neck;
        som_rig_unturn(rig);som_rig_body(img,who,rig);
    }
    som_rig_turn_image(&img[0][0],&up[0][0],SOM_RIG_BOX,rig->orient);
    som_rig_turn_rig(rig,rig->orient);
    som_rig_parts((const uint8_t(*)[SOM_RIG_BOX])up,who,rig,parts);
    som_rig_extent(parts,(const uint8_t(*)[SOM_RIG_BOX])up,who,rig);
    return 1;
}
static inline int som_rig_measure_upright(const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],unsigned who,unsigned hint,
                                          SomFrameRig *rig,uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX]){
    return som_rig_measure_parts(img,who,hint,rig,up,NULL);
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
