#ifndef FLXTR_SOM_LOOK_ASSET_H
#define FLXTR_SOM_LOOK_ASSET_H
/* Look assets: hair pieces, clothing, accessories and markings as data
 * (docs/SOM-APPEARANCE.md has the format). The core carries one pack
 * (assets/som_looks/base.look, all original art); more are read from files, no
 * recompiling. A pack is checked line by line when it loads: what is wrong is
 * reported and left out, never guessed, and can never stop the game.
 *
 * Directions. A sprite that looks right and one that looks left show opposite
 * sides of the body, so the left view is not the right view flipped unless the
 * asset says so ("mirror safe": both sides are the same). An asset worn on one
 * side ("sided") is authored for the character's own LEFT side, with each view
 * it needs: front, back, left (the worn side is near) and right (the far side:
 * what still shows). Worn on the right it is the same thing seen in a mirror:
 * front and back flipped, near and far views exchanged. That is exact, not an
 * invented view. Any view nobody drew is reported as missing. */
#include <stdarg.h>
#include "som_appearance.h"
#include "som_anatomy.h"
#include "som_anim_id.h"

#define SOM_LOOK_PACK_VERSION 1u
#define SOM_LOOK_ASSETS 320u
#define SOM_LOOK_ART (96u*1024u)
#define SOM_LOOK_FIXES 256u
#define SOM_LOOK_NOTES 24u
enum { SOM_LK_FACE, SOM_LK_EYE, SOM_LK_EAR, SOM_LK_CROWN, SOM_LK_HAIR, SOM_LK_NECK, SOM_LK_SHOULDER, SOM_LK_CHEST,
       SOM_LK_BACK, SOM_LK_WAIST, SOM_LK_HIP, SOM_LK_HAND, SOM_LK_FOOT, SOM_LK_WEAPON, SOM_LK_COUNT };
static const char *const som_look_socket_names[SOM_LK_COUNT]={
    "face","eye","ear","crown","hair","neck","shoulder","chest","back","waist","hip","hand","foot","weapon"};
static const char *const som_look_view_names[4]={"back","front","right","left"};      /* SOM_RIG_BACK.. */
static const char *const som_look_body_names[3]={"boy","girl","sprite"};
/* back to front; a view's "z" replaces its slot's; "behind" views only fill
 * what the body leaves empty */
static const uint8_t som_look_slot_z[SOM_LS_COUNT]={
    /* fringe */ 70,/* rear */ 66,/* ornament */ 76,/* head */ 80,/* face */ 60,/* brows */ 56,/* beard */ 58,
    /* mark */ 50,/* scar */ 52,/* ear */ 64,/* neck */ 46,/* shoulder */ 40,/* cloak */ 44,/* waist */ 30,
    /* top */ 18,/* legwear */ 14,/* gloves */ 24,/* boots */ 16,/* lock */ 68,/* eyes */ 13,/* mouth */ 48};
enum { SOM_TUCK_ALL=255 };
enum { SOM_LF_BEHIND=1,SOM_LF_SPARE_SKIN=2,SOM_LF_SPARE_HAIR=4,SOM_LF_SWAY=8,SOM_LF_HIDE=16,SOM_LF_ON=32 };
typedef struct { uint32_t art; uint8_t has,w,h,socket,z,flags; int8_t dx,dy; } SomLookView;
typedef struct {
    char id[SOM_LOOK_ID],name[SOM_LOOK_ID];
    uint8_t slot,sided,mirror_safe,mirror_missing,bodies,hat,covers,pack;       /* covers: the eye on its side is never seen */
    uint8_t pair;                   /* worn on both sides at once (eyes) */
    /* a garment: the parts of the body it clothes, a bit per SOM_LC_* region, in its colour and
     * its accent; how far boots and gloves rise, how far trousers reach; the hem below the waist */
    char made[12];                  /* what it is made of (som_gear_load.h) */
    uint8_t rank;                   /* how rare it is where gear is found (som_found_gear.h): 1 common .. 4 legendary */
    char about[33];                 /* the equip menu's line about it */
    uint16_t cloth,trim;uint8_t rise,drop,skirt,flare,open;
    uint8_t tuck;                   /* a hat: no hair from this many rows over the eyes upward (som_hat_fit.h) */
    uint8_t missing;                /* views nobody drew, a bit each (SOM_RIG_*) */
    SomLookColour colour,accent;
    SomLookView view[4][4][3];      /* [any, boy, girl, sprite][SOM_RIG_*][0 over, 1 behind the body, 2 only on the cloth] */
} SomLookAsset;
/* Calibration: the most exact matching line wins (picture, then animation
 * family, then view), per asset. */
typedef struct {
    char id[SOM_LOOK_ID];uint64_t picture;
    uint8_t who,view,family,z,hide;  /* 255: any; z 0: the asset's */
    int8_t dx,dy;
} SomLookFix;
/* What is known about a game head's sides (each looked at by eye):
 *   head KIND both                      the same on both sides, the flipped profile is right
 *   head KIND both eyes ROW            and its eyes are in that row from the front, not where the measurement put them
 *   head KIND onesided [covers SIDE] [FRINGE SIDE]
 * onesided: the ROM's one profile is wrong for one side. covers: the front
 * view hides that eye of the character; the fringe worn on that side hides it
 * from every direction.
 *   headview KIND VIEW [from VIEW [flip]] [at X Y]
 *   |rows                               letters as in assets, digits: the head's extra colours,
 *                                       '.' keeps what is there, '_' clears it
 * gives a view its own picture: completed (a few rows over the picture it is
 * made from) or whole. Such a view counts as drawn. */
typedef struct { uint8_t kind,onesided,covers,side,eyes;char fringe[SOM_LOOK_ID]; } SomLookHead;   /* covers: 0, 1 left, 2 right */
typedef struct { uint32_t art;uint8_t kind,view,from,flip,x,y,w,h; } SomLookHeadView;
#define SOM_LOOK_HEADS 64u
#define SOM_LOOK_HEAD_VIEWS 96u
typedef struct {
    SomLookHeadView headview[SOM_LOOK_HEAD_VIEWS];unsigned headviews;
    unsigned family_fixes;               /* corrections for an animation family: only then does the family matter */
    SomLookHead head[SOM_LOOK_HEADS];unsigned heads;
    SomLookAsset asset[SOM_LOOK_ASSETS];unsigned count;
    SomLookFix fix[SOM_LOOK_FIXES];unsigned fixes;
    char art[SOM_LOOK_ART];unsigned art_used;
    unsigned packs,errors,revision;
    char note[SOM_LOOK_NOTES][96];unsigned notes;
} SomLookLibrary;

static inline void som_look_note(SomLookLibrary *l,const char *fmt,...){
    if(l->notes>=SOM_LOOK_NOTES)return;
    va_list a;va_start(a,fmt);vsnprintf(l->note[l->notes++],sizeof(l->note[0]),fmt,a);va_end(a);
}
static inline int som_look_find(const SomLookLibrary *l,const char *id){
    if(id&&id[0])for(unsigned i=0;i<l->count;i++)if(!strcmp(l->asset[i].id,id))return (int)i;
    return -1;
}
/* letters: o x outline; d m l the item's dark, mid, light; D M L its accent;
 * a A the item, the accent, shaded as the body under it (views "on" the cloth);
 * h H g hair dark, mid, light; k K S skin dark, mid, light; w white; r red; . nothing */
#define SOM_LOOK_LETTERS "odmlDMLhHgkKSxwraA"
#define SOM_LOOK_HEAD_LETTERS "ohHgkKSw01234567_"
/* The far side of a profile has no eye, ear, shoulder, hip, hand or foot to
 * hang on. An item for one side that asks for one from there would jump to the
 * near side, so it is hidden, and the pack is told. */
static inline int som_look_socket_paired(unsigned socket){
    return socket==SOM_LK_EYE||socket==SOM_LK_EAR||socket==SOM_LK_SHOULDER||socket==SOM_LK_HIP||socket==SOM_LK_HAND||
           socket==SOM_LK_FOOT||socket==SOM_LK_WEAPON;
}
/* The view a character's picture needs. mirror: draw it flipped. NULL: nothing to draw;
 * *lack 1: because nobody drew it. */
static inline int som_look_drawn(const SomLookView v[3]){return v[0].has||v[1].has||v[2].has;}
static inline const SomLookView *som_look_view(const SomLookAsset *a,unsigned who,unsigned view,unsigned side,
                                               int *mirror,int *lack){            /* a pair: over, behind */
    *mirror=0;*lack=0;
    if(view>3u||who>2u)return NULL;
    if(!(a->bodies>>who&1u))return NULL;
    unsigned v=view;
    if(a->sided&&side==SOM_SIDE_RIGHT){            /* the left-side asset seen in a mirror */
        *mirror=1;
        v=view==SOM_RIG_LEFT?SOM_RIG_RIGHT:view==SOM_RIG_RIGHT?SOM_RIG_LEFT:view;
    }
    for(unsigned b=who+1u;;b=0u){if(som_look_drawn(a->view[b][v]))return a->view[b][v];if(!b)break;}
    if((v==SOM_RIG_LEFT||v==SOM_RIG_RIGHT)&&(a->mirror_safe||a->mirror_missing)&&!a->sided){
        const unsigned o=v==SOM_RIG_LEFT?SOM_RIG_RIGHT:SOM_RIG_LEFT;
        for(unsigned b=who+1u;;b=0u){
            if(som_look_drawn(a->view[b][o])){*mirror^=1;*lack=!a->mirror_safe;return a->view[b][o];}
            if(!b)break;
        }
    }
    *lack=!(a->cloth|a->trim);                     /* a garment is there without a drawing */
    return NULL;
}
static inline const SomLookHead *som_look_head_of(const SomLookLibrary *l,unsigned kind){
    for(unsigned i=0;i<l->heads;i++)if(l->head[i].kind==kind)return &l->head[i];
    return NULL;
}
static inline const SomLookHead *som_look_head(const SomLookLibrary *l,const char *hair){
    unsigned kind=0;
    return sscanf(hair,"head.%x",&kind)==1?som_look_head_of(l,kind):NULL;
}
/* The item worn in a slot: the chosen one, or a one-sided head's own fringe. */
static inline SomLookItem som_look_worn(const SomLookLibrary *l,const SomAppearance *a,unsigned slot){
    SomLookItem t=a->item[slot];
    if(slot==SOM_LS_FRINGE&&!t.id[0]){
        const SomLookHead *h=som_look_head(l,a->hair);
        if(h&&h->fringe[0]){som_look_id_set(t.id,h->fringe);t.side=h->side;}
    }
    return t;
}
static inline int som_look_active(const SomLookLibrary *l,const SomAppearance *a){
    return som_appearance_layered(a)||som_look_worn(l,a,SOM_LS_FRINGE).id[0]!=0;
}
static inline void som_look_asset_finish(SomLookLibrary *l,SomLookAsset *a){
    a->missing=0;
    int any=0;
    for(unsigned v=0;v<4u;v++){
        int have=0;
        for(unsigned b=0;b<4u;b++)have|=som_look_drawn(a->view[b][v]);
        any|=have;
        if(!have&&!(a->mirror_safe&&(v==SOM_RIG_LEFT||v==SOM_RIG_RIGHT)&&
                    (som_look_drawn(a->view[0][v^1u])||som_look_drawn(a->view[1][v^1u])||
                     som_look_drawn(a->view[2][v^1u])||som_look_drawn(a->view[3][v^1u]))))
            a->missing|=(uint8_t)(1u<<v);
    }
    if(a->cloth|a->trim){any=1;a->missing=0;}
    if(!any||!a->name[0]){som_look_note(l,"%s: %s, left out",a->id,any?"no name":"no art");l->errors++;l->count--;return;}
    if(a->sided)for(unsigned b=0;b<4u;b++)for(unsigned o=0;o<3u;o++){
        const SomLookView *v=&a->view[b][SOM_RIG_RIGHT][o];          /* worn left, seen from his right */
        if(v->h&&som_look_socket_paired(v->socket))
            som_look_note(l,"%s: right view hangs on the far %s, hidden",a->id,som_look_socket_names[v->socket]);
    }
    if(a->sided&&a->mirror_safe){som_look_note(l,"%s: sided and mirror safe exclude each other",a->id);l->errors++;a->mirror_safe=0;}
    for(unsigned v=0;v<4u;v++)if(a->missing>>v&1u)som_look_note(l,"%s: no %s view",a->id,som_look_view_names[v]);
}
/* Read one pack. Returns the assets added. */
static inline unsigned som_look_pack_parse(SomLookLibrary *l,const char *text){
    const unsigned before=l->count;
    SomLookAsset *a=NULL;SomLookView *v=NULL;SomLookHeadView *hv=NULL;
    unsigned line_no=0;int headed=0,skip=0;
#define SOM_LOOK_BAD(...) do{som_look_note(l,__VA_ARGS__);l->errors++;}while(0)
    for(const char *p=text;p&&*p;){
        const char *eol=strchr(p,'\n');
        size_t len=eol?(size_t)(eol-p):strlen(p);
        char s[160];
        const char *at=p;
        p=eol?eol+1:p+len;line_no++;
        if(len&&at[len-1u]=='\r')len--;
        if(len>=sizeof(s)){SOM_LOOK_BAD("line %u is too long",line_no);continue;}
        memcpy(s,at,len);s[len]=0;
        if(!s[0]||s[0]=='#')continue;
        if(s[0]=='|'&&hv){                             /* a row of a head's view */
            const size_t w=strlen(s+1);
            if(!w||hv->x+w>16u||hv->y+hv->h>=16u||(hv->h&&w!=hv->w)||strspn(s+1,"." SOM_LOOK_HEAD_LETTERS)!=w||l->art_used+w>SOM_LOOK_ART){
                SOM_LOOK_BAD("line %u: head %02x art row refused",line_no,hv->kind);l->headviews--;hv=NULL;continue;
            }
            hv->w=(uint8_t)w;memcpy(l->art+l->art_used,s+1,w);l->art_used+=(unsigned)w;hv->h++;
            continue;
        }
        if(s[0]=='|'){                                /* a row of the view above */
            if(!v)continue;
            const size_t w=strlen(s+1);
            if(w>40u||v->h>=40u||(v->h&&w!=v->w)||strspn(s+1,"." SOM_LOOK_LETTERS)!=w||!w||l->art_used+w>SOM_LOOK_ART){
                SOM_LOOK_BAD("line %u: %s art row refused",line_no,a->id);v->has=0;v=NULL;continue;
            }
            v->w=(uint8_t)w;memcpy(l->art+l->art_used,s+1,w);l->art_used+=(unsigned)w;v->h++;v->has=1;
            continue;
        }
        v=NULL;hv=NULL;
        char k[16]="",w1[32]="",w2[32]="",w3[32]="";
        const int got=sscanf(s,"%15s %31s %31s %31s",k,w1,w2,w3);
        if(!headed){
            unsigned version=0;
            if(strcmp(k,"som-look-pack")||sscanf(w1,"%u",&version)!=1||version!=SOM_LOOK_PACK_VERSION){
                SOM_LOOK_BAD("not a look pack of version %u",SOM_LOOK_PACK_VERSION);return 0;
            }
            headed=1;l->packs++;continue;
        }
        if(!strcmp(k,"asset")){
            if(a)som_look_asset_finish(l,a);
            a=NULL;skip=1;
            if(!som_look_id_ok(w1)){SOM_LOOK_BAD("line %u: bad asset id",line_no);continue;}
            if(som_look_find(l,w1)>=0){SOM_LOOK_BAD("%s: already in another pack, kept the first",w1);continue;}
            if(l->count>=SOM_LOOK_ASSETS){SOM_LOOK_BAD("%s: too many assets",w1);continue;}
            a=&l->asset[l->count++];memset(a,0,sizeof(*a));som_look_id_set(a->id,w1);
            a->slot=SOM_LS_COUNT;a->bodies=7u;a->rank=1u;a->pack=(uint8_t)l->packs;skip=0;
            continue;
        }
        if(!strcmp(k,"head")){
            unsigned kind=0;
            char w4[32]="",w5[32]="",w6[32]="";
            const int one=!strcmp(w2,"onesided");
            if(sscanf(w1,"%x",&kind)!=1||kind>255u||(!one&&strcmp(w2,"both"))||l->heads>=SOM_LOOK_HEADS){SOM_LOOK_BAD("line %u: head line refused",line_no);continue;}
            SomLookHead *h=&l->head[l->heads++];memset(h,0,sizeof(*h));h->kind=(uint8_t)kind;h->onesided=(uint8_t)one;
            w3[0]=0;(void)sscanf(s,"%*s %*s %*s %31s %31s %31s %31s",w3,w4,w5,w6);
            if(one&&!strcmp(w3,"covers")){h->covers=!strcmp(w4,"left")?1u:!strcmp(w4,"right")?2u:0u;strcpy(w3,w5);strcpy(w4,w6);
                if(!h->covers)SOM_LOOK_BAD("line %u: covers left or covers right",line_no);}
            if(one&&w3[0]&&som_look_id_ok(w3)&&(!strcmp(w4,"left")||!strcmp(w4,"right"))){som_look_id_set(h->fringe,w3);h->side=!strcmp(w4,"right");}
            else if(!one&&!strcmp(w3,"eyes")&&atoi(w4)>3&&atoi(w4)<15)h->eyes=(uint8_t)atoi(w4);
            else if(w3[0])SOM_LOOK_BAD("line %u: head line: a fringe and its side",line_no);
            continue;
        }
        if(!strcmp(k,"headview")){
            unsigned kind=0;const int iv=som_look_name_index(som_look_view_names,4u,w2);
            if(sscanf(w1,"%x",&kind)!=1||kind>255u||iv<0||l->headviews>=SOM_LOOK_HEAD_VIEWS){SOM_LOOK_BAD("line %u: head view refused",line_no);continue;}
            hv=&l->headview[l->headviews++];memset(hv,0,sizeof(*hv));
            hv->kind=(uint8_t)kind;hv->view=hv->from=(uint8_t)iv;hv->art=l->art_used;
            const char *t=s;char word[16];int step=0,skip3=3,ok=1;
            while(ok&&sscanf(t,"%15s%n",word,&step)==1){
                t+=step;
                if(skip3){skip3--;continue;}
                int x=0,y=0;
                if(!strcmp(word,"from")&&sscanf(t,"%15s%n",word,&step)==1&&som_look_name_index(som_look_view_names,4u,word)>=0){
                    t+=step;hv->from=(uint8_t)som_look_name_index(som_look_view_names,4u,word);}
                else if(!strcmp(word,"flip"))hv->flip=1;
                else if(!strcmp(word,"at")&&sscanf(t,"%d %d%n",&x,&y,&step)==2&&x>=0&&y>=0&&x<16&&y<16){t+=step;hv->x=(uint8_t)x;hv->y=(uint8_t)y;}
                else ok=0;
            }
            if(!ok){SOM_LOOK_BAD("line %u: head view: unknown word %s",line_no,word);l->headviews--;hv=NULL;}
            continue;
        }
        if(!strcmp(k,"fix")){                          /* fix ID WHO VIEW FAMILY|PICTURE|* DX DY [Z] [hide] */
            char id[32],who[16],view[16],what[32],tail[16]="";int dx,dy,z=0;
            const int n=sscanf(s,"%*s %31s %15s %15s %31s %d %d %d %15s",id,who,view,what,&dx,&dy,&z,tail);
            const int iw=som_look_name_index(som_look_body_names,3u,who),iv=som_look_name_index(som_look_view_names,4u,view);
            if(n<6||!som_look_id_ok(id)||(iw<0&&strcmp(who,"*"))||(iv<0&&strcmp(view,"*"))||dx<-24||dx>24||dy<-24||dy>24||
               z<0||z>99||l->fixes>=SOM_LOOK_FIXES){SOM_LOOK_BAD("line %u: calibration line refused",line_no);continue;}
            SomLookFix *f=&l->fix[l->fixes++];memset(f,0,sizeof(*f));
            som_look_id_set(f->id,id);f->who=iw<0?255u:(uint8_t)iw;f->view=iv<0?255u:(uint8_t)iv;f->family=255u;
            unsigned long long fp=0;unsigned fam=0;
            if(sscanf(what,"family:%u",&fam)==1&&fam<SOM_ANIM_FAMILY_COUNT)f->family=(uint8_t)fam;
            else if(!strncmp(what,"family:",7u)&&som_look_name_index(som_anim_names,SOM_ANIM_FAMILY_COUNT,what+7)>=0)
                f->family=(uint8_t)som_look_name_index(som_anim_names,SOM_ANIM_FAMILY_COUNT,what+7);
            else if(strcmp(what,"*")&&strspn(what,"0123456789abcdefABCDEF")==strlen(what)&&sscanf(what,"%llx",&fp)==1&&fp)f->picture=fp;
            else if(strcmp(what,"*")){SOM_LOOK_BAD("line %u: family:NAME, a picture or *",line_no);l->fixes--;continue;}
            l->family_fixes+=f->family!=255u;
            f->dx=(int8_t)dx;f->dy=(int8_t)dy;f->z=(uint8_t)z;f->hide=!strcmp(tail,"hide");
            continue;
        }
        if(!a){if(!skip)SOM_LOOK_BAD("line %u: \"%s\" outside an asset",line_no,k);continue;}
        if(!strcmp(k,"name")&&got>=2)snprintf(a->name,sizeof(a->name),"%.23s",strstr(s,w1));
        else if(!strcmp(k,"about")&&got>=2)snprintf(a->about,sizeof(a->about),"%.32s",strstr(s,w1));
        else if(!strcmp(k,"made")&&got>=2)snprintf(a->made,sizeof(a->made),"%.11s",w1);
        else if(!strcmp(k,"rank")){
            const int r=atoi(w1);
            if(r<1||r>4)SOM_LOOK_BAD("%s: rank 1 to 4",a->id);else a->rank=(uint8_t)r;
        }else if(!strcmp(k,"slot")){
            const int i=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,w1);
            if(i<0)SOM_LOOK_BAD("%s: unknown slot %s",a->id,w1);else a->slot=(uint8_t)i;
        }else if(!strcmp(k,"sided"))a->sided=1;
        else if(!strcmp(k,"pair"))a->sided=a->pair=1;
        else if(!strcmp(k,"cloth")||!strcmp(k,"trim")){ /* cloth upper sleeves: the regions named like the colours */
            const char *t=s;char word[16];int step=0;unsigned bits=0;
            for(int first=1;sscanf(t,"%15s%n",word,&step)==1;t+=step,first=0){
                const int i=first?-1:som_look_name_index(som_look_channel_names,SOM_LC_COUNT,word);
                if((i>=SOM_LC_HEADWEAR&&i<=SOM_LC_SLEEVES)||i==SOM_LC_HAIR)bits|=1u<<i;
                else if(!first)SOM_LOOK_BAD("%s: no body region %s",a->id,word);
            }
            if(k[0]=='c')a->cloth=(uint16_t)bits;else a->trim=(uint16_t)bits;
        }else if(!strcmp(k,"rise")||!strcmp(k,"drop")){
            const int v0=atoi(w1);
            if(v0<1||v0>12)SOM_LOOK_BAD("%s: %s 1 to 12",a->id,k);else if(k[0]=='r')a->rise=(uint8_t)v0;else a->drop=(uint8_t)v0;
        }else if(!strcmp(k,"skirt")){                  /* skirt ROWS FLARE [open] */
            const int rows=atoi(w1),flare=atoi(w2);
            if(rows<1||rows>14||flare<0||flare>4)SOM_LOOK_BAD("%s: skirt 1 to 14 rows, flare 0 to 4",a->id);
            else{a->skirt=(uint8_t)rows;a->flare=(uint8_t)flare;a->open=!strcmp(w3,"open");}
        }
        else if(!strcmp(k,"mirror")){                  /* mirror safe | missing */
            if(!strcmp(w1,"safe"))a->mirror_safe=1;
            else if(!strcmp(w1,"missing"))a->mirror_missing=1;
            else SOM_LOOK_BAD("%s: mirror safe or mirror missing",a->id);
        }else if(!strcmp(k,"covers")&&!strcmp(w1,"eye"))a->covers=1;
        else if(!strcmp(k,"tuck")){                    /* tuck ROWS | all */
            const int rows=atoi(w1);
            if(!strcmp(w1,"all"))a->tuck=SOM_TUCK_ALL;
            else if(rows<1||rows>10)SOM_LOOK_BAD("%s: tuck 1 to 10 or all",a->id);else a->tuck=(uint8_t)rows;
        }
        else if(!strcmp(k,"hat"))a->hat=1;             /* gives way to the class's headgear */
        else if(!strcmp(k,"bodies")){
            a->bodies=0;
            for(unsigned b=0;b<3u;b++)if(strstr(s,som_look_body_names[b]))a->bodies|=(uint8_t)(1u<<b);
            if(!a->bodies){SOM_LOOK_BAD("%s: no known body",a->id);a->bodies=7u;}
        }else if(!strcmp(k,"colour")){if(!som_look_rgb_parse(w1,&a->colour))SOM_LOOK_BAD("%s: bad colour",a->id);}
        else if(!strcmp(k,"accent")){if(!som_look_rgb_parse(w1,&a->accent))SOM_LOOK_BAD("%s: bad accent",a->id);}
        else if(!strcmp(k,"view")){                    /* view NAME SOCKET DX DY [z N] [behind] [over skin..] [body B] */
            char name[16],sock[16];int dx=0,dy=0,used=0;
            const int n=sscanf(s,"%*s %15s %15s %d %d%n",name,sock,&dx,&dy,&used);
            if(n==2&&!strcmp(sock,"none")&&som_look_name_index(som_look_view_names,4u,name)>=0){   /* nothing shows from here */
                a->view[0][som_look_name_index(som_look_view_names,4u,name)][0].has=1;continue;
            }
            const int iv=n>=4?som_look_name_index(som_look_view_names,4u,name):-1;
            const int is=n>=4?som_look_name_index(som_look_socket_names,SOM_LK_COUNT,sock):-1;
            if(iv<0||is<0||a->slot>=SOM_LS_COUNT||dx<-40||dx>40||dy<-40||dy>40){
                SOM_LOOK_BAD("line %u: %s view refused",line_no,a->id);continue;
            }
            unsigned body=0;uint8_t flags=0;int z=som_look_slot_z[a->slot];
            const char *t=s+used;char word[16];int step=0;
            while(sscanf(t,"%15s%n",word,&step)==1){
                t+=step;
                if(!strcmp(word,"behind"))flags|=SOM_LF_BEHIND;
                else if(!strcmp(word,"spare-skin"))flags|=SOM_LF_SPARE_SKIN;
                else if(!strcmp(word,"spare-hair"))flags|=SOM_LF_SPARE_HAIR;
                else if(!strcmp(word,"sway"))flags|=SOM_LF_SWAY;
                else if(!strcmp(word,"on"))flags|=SOM_LF_ON;
                else if(!strcmp(word,"z")&&sscanf(t,"%d%n",&z,&step)==1)t+=step;
                else if(som_look_name_index(som_look_body_names,3u,word)>=0)
                    body=1u+(unsigned)som_look_name_index(som_look_body_names,3u,word);
                else SOM_LOOK_BAD("line %u: unknown word %s",line_no,word);
            }
            v=&a->view[body][iv][flags&SOM_LF_ON?2:flags&SOM_LF_BEHIND?1:0];memset(v,0,sizeof(*v));
            v->socket=(uint8_t)is;v->dx=(int8_t)dx;v->dy=(int8_t)dy;v->flags=flags;
            v->z=(uint8_t)(z<1?1:z>99?99:z);v->art=l->art_used;
        }else if(strcmp(k,"end"))SOM_LOOK_BAD("line %u: unknown key %s",line_no,k);
    }
    if(a)som_look_asset_finish(l,a);
#undef SOM_LOOK_BAD
    l->revision++;
    return l->count-before;
}
static inline const SomLookFix *som_look_fix_find(const SomLookLibrary *l,const char *id,unsigned who,unsigned view,
                                                  unsigned family,uint64_t picture){
    const SomLookFix *best=NULL;unsigned score=0;
    for(unsigned i=0;i<l->fixes;i++){
        const SomLookFix *f=&l->fix[i];
        if((f->who!=255u&&f->who!=who)||(f->view!=255u&&f->view!=view)||(f->picture&&f->picture!=picture)||
           (f->family!=255u&&f->family!=family)||strcmp(f->id,id))continue;
        const unsigned s=1u+(f->picture?16u:0u)+(f->family!=255u?8u:0u)+(f->view!=255u?4u:0u)+(f->who!=255u?2u:0u);
        if(s>=score){score=s;best=f;}                  /* the later of equals: the player's file over a pack */
    }
    return best;
}
/* Exactly one line per (asset, who, view, family, picture): replace or add. */
static inline SomLookFix *som_look_fix_put(SomLookLibrary *l,const char *id,unsigned who,unsigned view,unsigned family,uint64_t picture){
    for(unsigned i=0;i<l->fixes;i++){
        SomLookFix *f=&l->fix[i];
        if(f->who==who&&f->view==view&&f->picture==picture&&f->family==family&&!strcmp(f->id,id))return f;
    }
    if(l->fixes>=SOM_LOOK_FIXES)return NULL;
    SomLookFix *f=&l->fix[l->fixes++];memset(f,0,sizeof(*f));
    som_look_id_set(f->id,id);f->who=(uint8_t)who;f->view=(uint8_t)view;f->family=(uint8_t)family;f->picture=picture;
    l->family_fixes+=family!=255u;
    return f;
}
static inline size_t som_look_fix_format(const SomLookFix *f,char *out,size_t cap){
    char what[32];
    if(f->picture)snprintf(what,sizeof(what),"%016llx",(unsigned long long)f->picture);
    else if(f->family!=255u)snprintf(what,sizeof(what),"family:%s",f->family<SOM_ANIM_FAMILY_COUNT?som_anim_names[f->family]:"?");
    else strcpy(what,"*");
    const int n=snprintf(out,cap,"fix %s %s %s %s %d %d %u%s\n",f->id,f->who<3u?som_look_body_names[f->who]:"*",
                         f->view<4u?som_look_view_names[f->view]:"*",what,f->dx,f->dy,(unsigned)f->z,f->hide?" hide":"");
    return n>0&&(size_t)n<cap?(size_t)n:0u;
}
#endif
