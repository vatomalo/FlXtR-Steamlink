#ifndef FLXTR_SOM_CREATOR_H
#define FLXTR_SOM_CREATOR_H
/* The character creator: a panel that edits one SomAppearance. It draws no
 * character itself: the preview is a picture from the game's renderer
 * (som_look_play.h), so what it shows is what plays. Every choice works with
 * a pad (or keys mapped to one), the mouse and a touch screen.
 * docs/SOM-APPEARANCE.md lists the controls. */
#include <stdint.h>
#include <stdio.h>
#include "som_overlay.h"
#include "vendor/libretro.h"
#include "som_hair.h"
#include "som_look_heads.h"
#include "som_hair_styles.h"
#include "som_look_asset.h"
#include "som_wardrobe.h"
#include "som_disciplines.h"

enum { SOM_CREATOR_PASS, SOM_CREATOR_CAPTURE, SOM_CREATOR_CONFIRM };
enum { SOM_CREATOR_SKINS=5, SOM_CREATOR_HAIR_OFF=1, SOM_CREATOR_CLOTHES_OFF=2 };
#define SOM_RGB5(r,g,b) ((r)|((g)<<5)|((b)<<10))
static const uint16_t som_creator_skins[SOM_CREATOR_SKINS][3]={
    {0xffff,0xffff,0xffff},
    {SOM_RGB5(22,12,9),SOM_RGB5(27,17,13),SOM_RGB5(31,25,19)},
    {SOM_RGB5(18,10,6),SOM_RGB5(23,15,9),SOM_RGB5(30,22,13)},
    {SOM_RGB5(14,7,4),SOM_RGB5(18,10,6),SOM_RGB5(25,15,9)},
    {SOM_RGB5(8,5,4),SOM_RGB5(12,7,5),SOM_RGB5(18,11,8)}
};
#undef SOM_RGB5
static const char *const som_creator_skin_names[]={"NATIVE","IVORY","GOLDEN","COPPER","UMBER"};
static inline void som_creator_tint(uint8_t palette[32],unsigned slot,unsigned skin){
    if(!skin||skin>=SOM_CREATOR_SKINS)return;
    for(unsigned shade=slot?1u:0u;shade<3u;shade++){
        const unsigned colour=som_creator_skins[skin][shade],offset=2u*(5u+shade);
        palette[offset]=(uint8_t)colour;palette[offset+1u]=(uint8_t)(colour>>8);
    }
}
static inline int som_creator_slot(const uint8_t *ram){
    if(!ram||ram[0xA20F]!=3u||ram[0xA156]!=3u||ram[0xA22B]>=3u)return -1;
    if(ram[0xE4]==1u&&ram[0xE6]==0x0Fu)return -1;      /* field play is never the naming page */
    return ram[0xA22B];
}

/* ---- pages and rows ------------------------------------------------------ */
enum { SOM_CP_BODY,SOM_CP_FACE,SOM_CP_HAIR,SOM_CP_EYES,SOM_CP_DETAILS,SOM_CP_CLOTHES,SOM_CP_GEAR,SOM_CP_COLOURS,
       SOM_CP_IDENTITY,SOM_CP_PRESETS,SOM_CP_VIEW,SOM_CP_COUNT };
static const char *const som_creator_pages[SOM_CP_COUNT]={
    "BODY","FACE","HAIR","EYES","DETAILS","CLOTHES","GEAR","COLOURS","IDENTITY","PRESETS","PREVIEW"};
enum {                                            /* row kinds; arg: slot or channel */
    SOM_CR_SKIN,SOM_CR_BUILD,SOM_CR_HAIR,SOM_CR_HAIRCOL,SOM_CR_ITEM,SOM_CR_SIDE,SOM_CR_ITEMCOL,SOM_CR_CHANNEL,
    SOM_CR_OUTFIT,SOM_CR_CLASS,SOM_CR_PRESET,SOM_CR_SAVE,SOM_CR_LOAD,SOM_CR_EXPORT,SOM_CR_IMPORT,SOM_CR_UNDO,SOM_CR_REDO,
    SOM_CR_RANDOM,SOM_CR_RESET,SOM_CR_RANDOM_ALL,SOM_CR_RESET_ALL,
    SOM_CR_SHAPE,SOM_CR_OCCASION,SOM_CR_SAME,
    SOM_CR_ANIM,SOM_CR_WEAPON,SOM_CR_FACING,SOM_CR_ZOOM,SOM_CR_PLAY,SOM_CR_FRAME,SOM_CR_ADJUST };
enum { SOM_ADJUST_VIEW,SOM_ADJUST_MOVE,SOM_ADJUST_PICTURE };
typedef struct { uint8_t kind,arg; } SomCreatorRow;
#define SOM_CREATOR_ROWS 32u
#define SOM_CREATOR_SHOWN 9u
#define SOM_CREATOR_PRESETS 8u
enum { SOM_CREATOR_ASK_NONE,SOM_CREATOR_ASK_SAVE,SOM_CREATOR_ASK_LOAD,SOM_CREATOR_ASK_EXPORT,SOM_CREATOR_ASK_IMPORT };
typedef struct {
    uint16_t previous;
    uint8_t slot,active,seen,release;
    uint8_t cls;                           /* first class: 0 none, n: class n-1 */
    uint8_t page,row,top,preset,ask;
    uint8_t heads;                         /* game heads on offer (som_heads.h) */
    uint8_t anim,weapon,facing,zoom,paused;/* preview; facing 0-3, 4: turning, 5: all four */
    uint8_t editing;                       /* 1: the colour sliders, 2: moving an item */
    uint8_t slider,touch;
    unsigned step;                         /* preview frame while paused */
    unsigned held;                         /* frames the direction is held (repeat) */
    unsigned anims;                        /* how many the renderer offers */
    int hsv[3];
    uint32_t seed;
    SomAppearance look;                    /* being edited, as worn on `occasion` */
    uint8_t occasion;SomDress always;SomWardrobe wardrobe;    /* always: the usual clothes while an outfit is edited */
    SomLookHistory history;
    char message[40];unsigned message_frames;
    char adjust_id[SOM_LOOK_ID];int8_t adjust_dx,adjust_dy;uint8_t adjust_scope,adjust_done;   /* asks the renderer to move an asset */
} SomCreator;
typedef struct { int x,y,down; } SomCreatorPointer;    /* base pixels; down: pressed */
static inline void som_creator_say(SomCreator *m,const char *text){snprintf(m->message,sizeof(m->message),"%s",text);m->message_frames=150u;}

static inline const SomLookAsset *som_creator_asset(const SomLookLibrary *lib,const char *id){
    const int i=lib?som_look_find(lib,id):-1;
    return i<0?NULL:&lib->asset[i];
}
static inline unsigned som_creator_rows(const SomCreator *m,const SomLookLibrary *lib,SomCreatorRow out[SOM_CREATOR_ROWS]){
    unsigned n=0;
#define SOM_CR_ADD(k,a) do{if(n<SOM_CREATOR_ROWS){out[n].kind=(uint8_t)(k);out[n++].arg=(uint8_t)(a);}}while(0)
#define SOM_CR_WEAR(s) do{const SomLookAsset *t=som_creator_asset(lib,m->look.item[s].id);SOM_CR_ADD(SOM_CR_ITEM,s);\
        if(t&&t->sided&&!t->pair)SOM_CR_ADD(SOM_CR_SIDE,s);\
        if(t&&(t->colour.set||(s)==SOM_LS_FRINGE||(s)==SOM_LS_REAR||(s)==SOM_LS_LOCK))SOM_CR_ADD(SOM_CR_ITEMCOL,s);}while(0)
    switch(m->page){
    case SOM_CP_BODY:SOM_CR_ADD(SOM_CR_SKIN,0);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_SKIN);SOM_CR_ADD(SOM_CR_BUILD,0);
        for(unsigned i=0;i<SOM_SH_COUNT;i++)SOM_CR_ADD(SOM_CR_SHAPE,i);
        break;
    case SOM_CP_FACE:SOM_CR_WEAR(SOM_LS_FACE);SOM_CR_WEAR(SOM_LS_BROWS);SOM_CR_WEAR(SOM_LS_BEARD);SOM_CR_WEAR(SOM_LS_MOUTH);break;
    case SOM_CP_HAIR:SOM_CR_ADD(SOM_CR_HAIR,0);SOM_CR_ADD(SOM_CR_HAIRCOL,0);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_HAIR);
        SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_HIGHLIGHT);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_TIPS);SOM_CR_WEAR(SOM_LS_FRINGE);SOM_CR_WEAR(SOM_LS_LOCK);SOM_CR_WEAR(SOM_LS_REAR);SOM_CR_WEAR(SOM_LS_ORNAMENT);break;
    case SOM_CP_EYES:SOM_CR_WEAR(SOM_LS_EYES);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_EYES);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_EYE_RIGHT);SOM_CR_WEAR(SOM_LS_BROWS);break;
    case SOM_CP_DETAILS:SOM_CR_WEAR(SOM_LS_MARK);SOM_CR_WEAR(SOM_LS_SCAR);SOM_CR_WEAR(SOM_LS_EAR);SOM_CR_WEAR(SOM_LS_NECK);break;
    case SOM_CP_CLOTHES:
        SOM_CR_ADD(SOM_CR_OCCASION,0);if(m->occasion)SOM_CR_ADD(SOM_CR_SAME,0);
        SOM_CR_WEAR(SOM_LS_TOP);SOM_CR_WEAR(SOM_LS_LEGWEAR);SOM_CR_WEAR(SOM_LS_GLOVES);SOM_CR_WEAR(SOM_LS_BOOTS);
        SOM_CR_WEAR(SOM_LS_CLOAK);SOM_CR_WEAR(SOM_LS_WAIST);
        for(unsigned c=SOM_LC_HEADWEAR;c<=SOM_LC_SLEEVES;c++)SOM_CR_ADD(SOM_CR_CHANNEL,c);
        break;
    case SOM_CP_GEAR:SOM_CR_ADD(SOM_CR_OUTFIT,0);SOM_CR_WEAR(SOM_LS_HEAD);SOM_CR_WEAR(SOM_LS_SHOULDER);SOM_CR_ADD(SOM_CR_CHANNEL,SOM_LC_WEAPON);break;
    case SOM_CP_COLOURS:for(unsigned c=0;c<SOM_LC_COUNT;c++)SOM_CR_ADD(SOM_CR_CHANNEL,c);break;
    case SOM_CP_IDENTITY:SOM_CR_ADD(SOM_CR_CLASS,0);break;
    case SOM_CP_PRESETS:SOM_CR_ADD(SOM_CR_PRESET,0);SOM_CR_ADD(SOM_CR_LOAD,0);SOM_CR_ADD(SOM_CR_SAVE,0);SOM_CR_ADD(SOM_CR_EXPORT,0);
        SOM_CR_ADD(SOM_CR_IMPORT,0);SOM_CR_ADD(SOM_CR_UNDO,0);SOM_CR_ADD(SOM_CR_REDO,0);SOM_CR_ADD(SOM_CR_RANDOM_ALL,0);SOM_CR_ADD(SOM_CR_RESET_ALL,0);return n;
    case SOM_CP_VIEW:SOM_CR_ADD(SOM_CR_ANIM,0);SOM_CR_ADD(SOM_CR_WEAPON,0);SOM_CR_ADD(SOM_CR_FACING,0);SOM_CR_ADD(SOM_CR_ZOOM,0);
        SOM_CR_ADD(SOM_CR_PLAY,0);SOM_CR_ADD(SOM_CR_FRAME,0);
        for(unsigned s=0;s<SOM_LS_COUNT;s++)if(m->look.item[s].id[0])SOM_CR_ADD(SOM_CR_ADJUST,s);
        return n;
    default:break;
    }
    if(m->page!=SOM_CP_IDENTITY)SOM_CR_ADD(SOM_CR_RANDOM,0);
    SOM_CR_ADD(SOM_CR_RESET,0);
#undef SOM_CR_WEAR
#undef SOM_CR_ADD
    return n;
}
static inline int som_creator_action_row(unsigned kind){
    return (kind>=SOM_CR_SAVE&&kind<=SOM_CR_RESET_ALL)||kind==SOM_CR_ADJUST||kind==SOM_CR_SAME;
}
/* The clothes shown go back where they belong: the usual ones, or the
 * occasion's outfit when it differs from them. */
static inline void som_creator_stash(SomCreator *m){
    SomDress d;som_dress_take(&m->look,&d);
    if(!m->occasion){m->always=d;return;}
    SomDress *o=&m->wardrobe.d[m->occasion%SOM_WD_COUNT];
    if(o->set||memcmp(&d,&m->always,sizeof(d)))*o=d;
}
static inline void som_creator_occasion(SomCreator *m,unsigned to){
    som_creator_stash(m);
    m->occasion=(uint8_t)(to%SOM_WD_COUNT);
    const SomDress *o=&m->wardrobe.d[m->occasion];
    som_dress_put(m->occasion&&o->set?o:&m->always,&m->look);
    som_look_history_start(&m->history,&m->look);          /* steps back stay within one outfit */
}
/* What was accepted: the look with its usual clothes, and the outfits. */
static inline void som_creator_result(SomCreator *m,SomAppearance *look,SomWardrobe *wardrobe){
    som_creator_occasion(m,SOM_WD_ALWAYS);
    *look=m->look;*wardrobe=m->wardrobe;
}
/* the hairstyle as a list position: the own styles, then the ROM heads */
static inline unsigned som_creator_hair_at(const SomAppearance *a,const SomHeadPack *heads){
    for(unsigned i=0;i<SOM_LOOK_OWN_IDS;i++)if(!strcmp(a->hair,som_look_own_ids[i]))return i;
    unsigned kind=0;
    if(sscanf(a->hair,"head.%x",&kind)==1)for(unsigned i=0;heads&&i<heads->count;i++)
        if(som_head_entry(heads,i)[0]==kind)return SOM_OWN_STYLES+i;
    return 0;
}
static inline void som_creator_hair_set(SomAppearance *a,unsigned at,const SomHeadPack *heads){
    char id[SOM_LOOK_ID];
    if(at<SOM_LOOK_OWN_IDS)som_look_id_set(a->hair,som_look_own_ids[at]);
    else if(heads&&at-SOM_OWN_STYLES<heads->count){
        snprintf(id,sizeof(id),"head.%02x",(unsigned)som_head_entry(heads,at-SOM_OWN_STYLES)[0]);som_look_id_set(a->hair,id);
    }
}
static inline void som_creator_item_step(SomLookItem *t,unsigned slot,int d,unsigned who,const SomLookLibrary *lib){
    int list[SOM_LOOK_ASSETS+1],n=0,at=0;
    list[n++]=-1;
    for(unsigned i=0;lib&&i<lib->count;i++)if(lib->asset[i].slot==slot&&(lib->asset[i].bodies>>who&1u)){
        if(!strcmp(lib->asset[i].id,t->id))at=n;
        list[n++]=(int)i;
    }
    at=(at+(d>0?1:n-1))%n;
    if(list[at]<0){memset(t,0,sizeof(*t));return;}
    som_look_id_set(t->id,lib->asset[list[at]].id);t->colour.set=0;
}
static inline void som_creator_colour_step(SomLookColour *c,int d){
    int at=0;
    for(unsigned i=0;c->set&&i<SOM_LOOK_SWATCHES;i++)
        if(c->r==som_look_swatches[i][0]&&c->g==som_look_swatches[i][1]&&c->b==som_look_swatches[i][2])at=(int)i+1;
    at=(at+(d>0?1:(int)SOM_LOOK_SWATCHES))%((int)SOM_LOOK_SWATCHES+1);
    memset(c,0,sizeof(*c));
    if(at){c->set=1;c->r=som_look_swatches[at-1][0];c->g=som_look_swatches[at-1][1];c->b=som_look_swatches[at-1][2];}
}
/* A page's own random choices: each slot is empty half of the time, colours
 * come from the swatches; at most three colours over the clothing. */
static inline void som_creator_random_page(SomCreator *m,unsigned page,const SomLookLibrary *lib,const SomHeadPack *heads){
    SomAppearance *a=&m->look;uint32_t *s=&m->seed;
    uint8_t slots[8];unsigned n=0;
    switch(page){
    case SOM_CP_BODY:a->build=(uint8_t)(som_look_rand(s)%SOM_BUILDS);memset(a->shape,0,sizeof(a->shape));a->skin=(uint8_t)(som_look_rand(s)%SOM_CREATOR_SKINS);a->colour[SOM_LC_SKIN].set=0;break;
    case SOM_CP_FACE:slots[n++]=SOM_LS_FACE;slots[n++]=SOM_LS_BROWS;slots[n++]=SOM_LS_BEARD;slots[n++]=SOM_LS_MOUTH;break;
    case SOM_CP_HAIR:
        som_creator_hair_set(a,som_look_rand(s)%(SOM_OWN_STYLES+(heads?heads->count:0u)),heads);
        a->hair_colour=(uint8_t)(som_look_rand(s)%SOM_HAIR_COLOURS);a->colour[SOM_LC_HAIR].set=a->colour[SOM_LC_HIGHLIGHT].set=a->colour[SOM_LC_TIPS].set=0;
        slots[n++]=SOM_LS_LOCK;slots[n++]=SOM_LS_FRINGE;slots[n++]=SOM_LS_REAR;slots[n++]=SOM_LS_ORNAMENT;break;
    case SOM_CP_EYES:{SomLookColour *c=&a->colour[SOM_LC_EYES];const uint8_t *q=som_look_swatches[som_look_rand(s)%SOM_LOOK_SWATCHES];
        *c=(SomLookColour){1,q[0],q[1],q[2]};slots[n++]=SOM_LS_EYES;break;}
    case SOM_CP_DETAILS:slots[n++]=SOM_LS_MARK;slots[n++]=SOM_LS_SCAR;slots[n++]=SOM_LS_EAR;slots[n++]=SOM_LS_NECK;break;
    case SOM_CP_CLOTHES:{
        const uint8_t *p=som_look_swatches[som_look_rand(s)%SOM_LOOK_SWATCHES],*q=som_look_swatches[som_look_rand(s)%SOM_LOOK_SWATCHES],
                      *r=som_look_swatches[10u+som_look_rand(s)%6u];
        a->colour[SOM_LC_UPPER]=(SomLookColour){1,p[0],p[1],p[2]};a->colour[SOM_LC_HEADWEAR]=a->colour[SOM_LC_UPPER];
        a->colour[SOM_LC_LOWER]=(SomLookColour){1,q[0],q[1],q[2]};a->colour[SOM_LC_FEET]=(SomLookColour){1,r[0],r[1],r[2]};
        a->colour[SOM_LC_GLOVES]=som_look_rand(s)&1u?a->colour[SOM_LC_FEET]:(SomLookColour){0,0,0,0};
        a->colour[SOM_LC_SLEEVES]=som_look_rand(s)&1u?a->colour[SOM_LC_UPPER]:(SomLookColour){0,0,0,0};
        slots[n++]=SOM_LS_TOP;slots[n++]=SOM_LS_LEGWEAR;slots[n++]=SOM_LS_GLOVES;slots[n++]=SOM_LS_BOOTS;slots[n++]=SOM_LS_CLOAK;slots[n++]=SOM_LS_WAIST;break;}
    case SOM_CP_GEAR:slots[n++]=SOM_LS_HEAD;slots[n++]=SOM_LS_SHOULDER;break;
    default:break;
    }
    for(unsigned i=0;i<n;i++){
        SomLookItem *t=&a->item[slots[i]];memset(t,0,sizeof(*t));
        if(som_look_rand(s)&1u)continue;
        for(unsigned k=som_look_rand(s)%16u+1u;k;k--)som_creator_item_step(t,slots[i],1,m->slot,lib);
        if(t->id[0])t->side=(uint8_t)(som_look_rand(s)%2u);
    }
}
static inline void som_creator_reset_page(SomCreator *m,unsigned page){
    SomAppearance *a=&m->look;
    const SomCreator now=*m;SomCreatorRow rows[SOM_CREATOR_ROWS];
    SomCreator probe=now;probe.page=(uint8_t)page;
    const unsigned n=som_creator_rows(&probe,NULL,rows);
    for(unsigned i=0;i<n;i++)switch(rows[i].kind){
    case SOM_CR_SKIN:a->skin=0;break;
    case SOM_CR_BUILD:a->build=0;break;
    case SOM_CR_SHAPE:a->shape[rows[i].arg]=0;break;
    case SOM_CR_HAIR:strcpy(a->hair,"native");memset(a->hair+7,0,sizeof(a->hair)-7u);break;
    case SOM_CR_HAIRCOL:a->hair_colour=0;break;
    case SOM_CR_OUTFIT:a->outfit=0;break;
    case SOM_CR_CLASS:m->cls=0;break;
    case SOM_CR_ITEM:memset(&a->item[rows[i].arg],0,sizeof(a->item[0]));break;
    case SOM_CR_CHANNEL:memset(&a->colour[rows[i].arg],0,sizeof(a->colour[0]));break;
    default:break;
    }
}
static inline SomLookColour *som_creator_row_colour(SomCreator *m,SomCreatorRow r){
    return r.kind==SOM_CR_CHANNEL?&m->look.colour[r.arg]:r.kind==SOM_CR_ITEMCOL?&m->look.item[r.arg].colour:NULL;
}
/* One step (or press) on a row. */
static inline void som_creator_step(SomCreator *m,SomCreatorRow r,int d,const SomLookLibrary *lib,const SomHeadPack *heads){
    SomAppearance *a=&m->look;
    const unsigned up=d>0;
#define SOM_CR_WRAP(v,count) (v)=(uint8_t)(((v)+(up?1u:(count)-1u))%(count))
    switch(r.kind){
    case SOM_CR_SKIN:SOM_CR_WRAP(a->skin,(unsigned)SOM_CREATOR_SKINS);a->colour[SOM_LC_SKIN].set=0;break;
    case SOM_CR_BUILD:SOM_CR_WRAP(a->build,(unsigned)SOM_BUILDS);break;
    case SOM_CR_SHAPE:{                                    /* what shows is stepped, inside its range */
        int8_t now[SOM_SH_COUNT];(void)som_appearance_shape(a,now);const unsigned i=r.arg;const int v=now[i]+(up?1:-1);
        if(v>=som_look_shape_range[i][0]&&v<=som_look_shape_range[i][1])a->shape[i]=(int8_t)(v-som_look_builds[a->build%SOM_BUILDS][i]);
        break;}
    case SOM_CR_HAIR:{const unsigned n=SOM_OWN_STYLES+(heads?heads->count:0u);
        som_creator_hair_set(a,(som_creator_hair_at(a,heads)+(up?1u:n-1u))%n,heads);break;}
    case SOM_CR_HAIRCOL:SOM_CR_WRAP(a->hair_colour,SOM_HAIR_COLOURS);a->colour[SOM_LC_HAIR].set=0;break;
    case SOM_CR_ITEM:som_creator_item_step(&a->item[r.arg],r.arg,d,m->slot,lib);break;
    case SOM_CR_SIDE:SOM_CR_WRAP(a->item[r.arg].side,(unsigned)SOM_SIDES);break;
    case SOM_CR_ITEMCOL:case SOM_CR_CHANNEL:som_creator_colour_step(som_creator_row_colour(m,r),d);break;
    case SOM_CR_OUTFIT:SOM_CR_WRAP(a->outfit,(unsigned)SOM_OUTFIT_MODES);break;
    case SOM_CR_CLASS:SOM_CR_WRAP(m->cls,SOM_DISCIPLINE_COUNT+1u);break;
    case SOM_CR_OCCASION:som_creator_occasion(m,(m->occasion+(up?1u:SOM_WD_COUNT-1u))%SOM_WD_COUNT);break;
    case SOM_CR_SAME:if(m->occasion){memset(&m->wardrobe.d[m->occasion],0,sizeof(SomDress));som_dress_put(&m->always,&m->look);
        som_look_history_start(&m->history,&m->look);som_creator_say(m,"THE USUAL CLOTHES AGAIN");}break;
    case SOM_CR_PRESET:SOM_CR_WRAP(m->preset,SOM_CREATOR_PRESETS);break;
    case SOM_CR_SAVE:m->ask=SOM_CREATOR_ASK_SAVE;break;
    case SOM_CR_LOAD:m->ask=SOM_CREATOR_ASK_LOAD;break;
    case SOM_CR_EXPORT:m->ask=SOM_CREATOR_ASK_EXPORT;break;
    case SOM_CR_IMPORT:m->ask=SOM_CREATOR_ASK_IMPORT;break;
    case SOM_CR_UNDO:som_creator_say(m,som_look_undo(&m->history,a)?"UNDONE":"NOTHING TO UNDO");return;
    case SOM_CR_REDO:som_creator_say(m,som_look_redo(&m->history,a)?"REDONE":"NOTHING TO REDO");return;
    case SOM_CR_RANDOM:som_creator_random_page(m,m->page==SOM_CP_COLOURS?SOM_CP_CLOTHES:m->page,lib,heads);break;
    case SOM_CR_RESET:som_creator_reset_page(m,m->page);break;
    case SOM_CR_RANDOM_ALL:for(unsigned p=0;p<=SOM_CP_GEAR;p++)som_creator_random_page(m,p,lib,heads);break;
    case SOM_CR_RESET_ALL:som_appearance_init(a);break;
    case SOM_CR_ANIM:if(m->anims){m->anim=(uint8_t)((m->anim+(up?1u:m->anims-1u))%m->anims);m->step=0;}break;
    case SOM_CR_WEAPON:SOM_CR_WRAP(m->weapon,8u);break;
    case SOM_CR_FACING:SOM_CR_WRAP(m->facing,6u);break;
    case SOM_CR_ZOOM:SOM_CR_WRAP(m->zoom,3u);break;
    case SOM_CR_PLAY:m->paused^=1u;break;
    case SOM_CR_FRAME:m->paused=1;m->step+=up?1u:m->step?~0u:0u;break;
    case SOM_CR_ADJUST:m->editing=2;m->slider=r.arg;m->paused=1;break;
    default:break;
    }
#undef SOM_CR_WRAP
}
static inline void som_creator_hsv_open(SomCreator *m,SomLookColour *c,const SomLookColour *start){
    const SomLookColour from=c->set?*c:start&&start->set?*start:(SomLookColour){1,150,120,100};
    som_look_rgb_hsv(from.r,from.g,from.b,&m->hsv[0],&m->hsv[1],&m->hsv[2]);
    *c=from;c->set=1;m->editing=1;m->slider=0;
}
static inline void som_creator_hsv_move(SomCreator *m,SomLookColour *c,int d){
    int *v=&m->hsv[m->slider];
    if(m->slider==0u)*v=((*v+d*6)%360+360)%360;
    else{*v+=d*8;*v=*v<0?0:*v>255?255:*v;}
    uint8_t rgb[3];som_look_hsv_rgb(m->hsv[0],m->hsv[1],m->hsv[2],rgb);
    *c=(SomLookColour){1,rgb[0],rgb[1],rgb[2]};
}
/* Layout (base pixels), shared by drawing and pointer. */
#define SOM_CREATOR_LIST_X 104
#define SOM_CREATOR_LIST_Y 54
#define SOM_CREATOR_ROW_H 14
#define SOM_CREATOR_LIST_W 146

/* applied: the slot's accepted look and class, loaded when the panel opens. */
static inline int som_creator_input(SomCreator *m,int slot,uint16_t buttons,const SomCreatorPointer *pointer,
                                    const SomAppearance *applied,const SomWardrobe *wardrobe,unsigned cls,const SomLookLibrary *lib,const SomHeadPack *heads){
    const uint16_t pressed=(uint16_t)(buttons&~m->previous);
    m->previous=buttons;
#define SOM_CR_BIT(k) (1u<<RETRO_DEVICE_ID_JOYPAD_##k)
    const int tapped=pointer&&pointer->down&&!m->touch;
    m->touch=pointer&&pointer->down;
    if(m->message_frames)m->message_frames--;
    if(slot<0){
        m->active=m->seen=0;
        if(m->release&&buttons)return SOM_CREATOR_CAPTURE;
        m->release=0;
        return SOM_CREATOR_PASS;
    }
    if(m->release){
        if(!buttons&&!m->touch)m->release=0;
        return SOM_CREATOR_CAPTURE;
    }
    if(!m->seen||m->slot!=slot||(!m->active&&(pressed&SOM_CR_BIT(X)))){
        const unsigned anims=m->anims;const uint32_t seed=m->seed;
        memset(m,0,sizeof(*m));
        m->previous=buttons;m->touch=pointer&&pointer->down;m->anims=anims;m->seed=seed?seed:0x5EEDu;
        m->slot=(uint8_t)slot;m->seen=m->active=1;m->facing=4;m->zoom=1;
        m->heads=(uint8_t)(heads?heads->count:0u);
        m->look=*applied;if(wardrobe)m->wardrobe=*wardrobe;
        som_dress_take(&m->look,&m->always);m->cls=(uint8_t)(cls<=SOM_DISCIPLINE_COUNT?cls:0u);
        som_look_history_start(&m->history,&m->look);
        return SOM_CREATOR_CAPTURE;
    }
    if(!m->active)return SOM_CREATOR_PASS;
    m->seed+=buttons+1u;                                  /* the player's timing */
    SomCreatorRow rows[SOM_CREATOR_ROWS];
    unsigned n=som_creator_rows(m,lib,rows);
    if(m->row>=n)m->row=(uint8_t)(n?n-1u:0u);
    /* held directions repeat, slider moves faster */
    const uint16_t dirs=buttons&(SOM_CR_BIT(LEFT)|SOM_CR_BIT(RIGHT)|SOM_CR_BIT(UP)|SOM_CR_BIT(DOWN));
    m->held=dirs&&!(pressed&dirs)?m->held+1u:0u;
    const uint16_t dir=(uint16_t)((pressed&dirs)|(m->held>=20u&&m->held%(m->editing==1u?2u:6u)==0u?dirs:0u));
    int step=(dir&SOM_CR_BIT(RIGHT)?1:0)-(dir&SOM_CR_BIT(LEFT)?1:0);
    const int move=(dir&SOM_CR_BIT(DOWN)?1:0)-(dir&SOM_CR_BIT(UP)?1:0);
    int press=(pressed&SOM_CR_BIT(Y))!=0,accept=0,cancel=(pressed&SOM_CR_BIT(A))!=0;
    accept=(pressed&(SOM_CR_BIT(B)|SOM_CR_BIT(START)))!=0;
    if(tapped){                                            /* mouse and touch */
        const int x=pointer->x,y=pointer->y;
        if(y>=192){if(x<92)cancel=1;else if(x>=164)accept=1;else press=1;}
        else if(y<46&&y>=28){m->page=(uint8_t)((m->page+(x<SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W/2?SOM_CP_COUNT-1u:1u))%SOM_CP_COUNT);m->row=m->top=0;m->editing=0;return SOM_CREATOR_CAPTURE;}
        else if(x<100&&y>=46)m->facing=(uint8_t)((m->facing+1u)%6u);
        else if(x>=SOM_CREATOR_LIST_X&&y>=SOM_CREATOR_LIST_Y){
            const unsigned at=(unsigned)(y-SOM_CREATOR_LIST_Y)/SOM_CREATOR_ROW_H;
            if(m->editing==1u){if(at>=1u&&at<=3u)m->slider=(uint8_t)(at-1u);}
            else if(!m->editing&&at<SOM_CREATOR_SHOWN&&m->top+at<n){
                m->row=(uint8_t)(m->top+at);
                if(som_creator_action_row(rows[m->row].kind))press=1;
                else if(x>=SOM_CREATOR_LIST_X+66)step=x>=SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W-34?1:x<SOM_CREATOR_LIST_X+92?-1:0;
            }
        }
    }
    if(m->editing==1u&&pointer&&pointer->down&&pointer->x>=SOM_CREATOR_LIST_X+20&&pointer->y>=SOM_CREATOR_LIST_Y+SOM_CREATOR_ROW_H&&
       pointer->y<SOM_CREATOR_LIST_Y+4*SOM_CREATOR_ROW_H){  /* a slider follows the finger */
        const int span=pointer->x-SOM_CREATOR_LIST_X-20>120?120:pointer->x-SOM_CREATOR_LIST_X-20;
        m->hsv[m->slider]=m->slider?span*255/120:span*359/120;
        SomLookColour *c=som_creator_row_colour(m,rows[m->row]);
        if(c)som_creator_hsv_move(m,c,0);
        return SOM_CREATOR_CAPTURE;
    }
    if(m->editing==1u){
        SomLookColour *c=som_creator_row_colour(m,rows[m->row]);
        if(move)m->slider=(uint8_t)((m->slider+(move>0?1u:2u))%3u);
        if(step&&c)som_creator_hsv_move(m,c,step);
        if(press||accept||cancel||!c){m->editing=0;som_look_history_push(&m->history,&m->look);}
        return SOM_CREATOR_CAPTURE;
    }
    if(m->editing==2u){                                    /* calibration: the item follows the d-pad */
        const char *id=m->look.item[m->slider%SOM_LS_COUNT].id;
        if((step||move)&&id[0]){som_look_id_set(m->adjust_id,id);m->adjust_dx=(int8_t)step;m->adjust_dy=(int8_t)move;m->adjust_done=0;}
        if(pressed&SOM_CR_BIT(X))m->adjust_scope=(uint8_t)((m->adjust_scope+1u)%3u);   /* this direction, this move, or this one picture */
        if(pressed&SOM_CR_BIT(L)&&m->step)m->step--;
        if(pressed&SOM_CR_BIT(R))m->step++;
        if(pressed&SOM_CR_BIT(SELECT))m->facing=(uint8_t)((m->facing+1u)%4u);
        if(press||accept||cancel){m->editing=0;m->adjust_done=1;}
        return SOM_CREATOR_CAPTURE;
    }
    if(pressed&(SOM_CR_BIT(L)|SOM_CR_BIT(R))){
        m->page=(uint8_t)((m->page+(pressed&SOM_CR_BIT(R)?1u:SOM_CP_COUNT-1u))%SOM_CP_COUNT);m->row=m->top=0;
        return SOM_CREATOR_CAPTURE;
    }
    if(pressed&SOM_CR_BIT(X))m->facing=(uint8_t)((m->facing+1u)%6u);
    if(pressed&SOM_CR_BIT(L2))som_creator_step(m,(SomCreatorRow){SOM_CR_UNDO,0},1,lib,heads);
    if(pressed&SOM_CR_BIT(R2))som_creator_step(m,(SomCreatorRow){SOM_CR_REDO,0},1,lib,heads);
    if(pressed&SOM_CR_BIT(SELECT))som_creator_step(m,(SomCreatorRow){SOM_CR_RANDOM,0},1,lib,heads);
    if(move)m->row=(uint8_t)((m->row+(move>0?1u:n-1u))%n);
    const SomCreatorRow r=rows[m->row];
    if(som_creator_action_row(r.kind)){if(press||step>0)som_creator_step(m,r,1,lib,heads);}
    else if(press&&som_creator_row_colour(m,r)){
        const SomLookAsset *t=r.kind==SOM_CR_ITEMCOL?som_creator_asset(lib,m->look.item[r.arg].id):NULL;
        som_creator_hsv_open(m,som_creator_row_colour(m,r),t?&t->colour:NULL);
    }else if(step||press)som_creator_step(m,r,step?step:1,lib,heads);
    if(!(pressed&(SOM_CR_BIT(L2)|SOM_CR_BIT(R2)))&&r.kind!=SOM_CR_UNDO&&r.kind!=SOM_CR_REDO&&!m->editing)
        som_look_history_push(&m->history,&m->look);
    n=som_creator_rows(m,lib,rows);
    if(m->row>=n)m->row=(uint8_t)(n-1u);
    if(m->row<m->top)m->top=m->row;
    if(m->row>=m->top+SOM_CREATOR_SHOWN)m->top=(uint8_t)(m->row-SOM_CREATOR_SHOWN+1u);
    if(cancel||accept){m->active=0;m->release=1;return cancel?SOM_CREATOR_CAPTURE:SOM_CREATOR_CONFIRM;}
    return SOM_CREATOR_CAPTURE;
#undef SOM_CR_BIT
}

/* ---- drawing ------------------------------------------------------------- */
static inline void som_creator_row_text(const SomCreator *m,SomCreatorRow r,const SomLookLibrary *lib,const SomHeadPack *heads,
                                        const char *anim_name,char name[12],char value[20]){
    static const char *const item_names[SOM_LS_COUNT]={"FRINGE","REAR HAIR","ORNAMENT","HEAD","EYEWEAR","BROWS","BEARD","MARK","SCAR","EARRING","NECK","SHOULDER","CLOAK","WAIST","TOP","LEGWEAR","GLOVES","FOOTWEAR","SIDELOCK","EYE SHAPE","MOUTH"};
    static const char *const channel_names[SOM_LC_COUNT]={"SKIN TONE","HAIR TONE","HIGHLIGHT","EYES","HEADBAND","OWN TOP","OWN LEGS","OWN BOOTS","OWN HANDS","OWN ARMS","WEAPON","RIGHT EYE","HAIR TIPS"};
    static const char *const facings[6]={"FRONT","RIGHT","BACK","LEFT","TURNING","ALL SIDES"};
    static const char *const weapons[8]={"FISTS","SWORD","AXE","SPEAR","WHIP","BOW","BOOMERANG","JAVELIN"};
    const SomAppearance *a=&m->look;
    const SomLookItem *t=&a->item[r.arg%SOM_LS_COUNT];const SomLookAsset *as=som_creator_asset(lib,t->id);
    const SomLookColour *c=r.kind==SOM_CR_CHANNEL?&a->colour[r.arg]:&t->colour;
    name[0]=value[0]=0;
#define SOM_CR_TEXT(nm,...) do{snprintf(name,12,"%s",nm);snprintf(value,20,__VA_ARGS__);}while(0)
    switch(r.kind){
    case SOM_CR_SKIN:SOM_CR_TEXT("SKIN","%s",som_creator_skin_names[a->skin%SOM_CREATOR_SKINS]);break;
    case SOM_CR_BUILD:SOM_CR_TEXT("BUILD","%s",som_look_build_names[a->build%SOM_BUILDS]);break;
    case SOM_CR_SHAPE:{int8_t now[SOM_SH_COUNT];(void)som_appearance_shape(a,now);
        SOM_CR_TEXT(som_look_shape_names[r.arg%SOM_SH_COUNT],"%+d",now[r.arg%SOM_SH_COUNT]);
        for(char *q=name;*q;q++)*q=(char)toupper((unsigned char)*q);
        break;}
    case SOM_CR_HAIR:{const unsigned at=som_creator_hair_at(a,heads);
        if(at>=SOM_OWN_STYLES){SOM_CR_TEXT("STYLE","GAME %u/%u",at-SOM_OWN_STYLES+1u,(unsigned)m->heads);}
        else{SOM_CR_TEXT("STYLE","%s",strcmp(a->hair,som_look_own_ids[at])?"MISSING":som_own_style_names[at]);}
        break;}
    case SOM_CR_HAIRCOL:SOM_CR_TEXT("COLOUR","%s",som_hair_colour_names[a->hair_colour%SOM_HAIR_COLOURS]);break;
    case SOM_CR_ITEM:SOM_CR_TEXT(item_names[r.arg],"%.13s",!t->id[0]?"NONE":as?as->name:"MISSING");break;
    case SOM_CR_SIDE:SOM_CR_TEXT("  WORN","%s",som_look_side_names[t->side%SOM_SIDES]);break;
    case SOM_CR_ITEMCOL:case SOM_CR_CHANNEL:
        if(c->set)SOM_CR_TEXT(r.kind==SOM_CR_CHANNEL?channel_names[r.arg]:"  COLOUR","  %02X%02X%02X",c->r,c->g,c->b);
        else SOM_CR_TEXT(r.kind==SOM_CR_CHANNEL?channel_names[r.arg]:"  COLOUR","%s",r.kind==SOM_CR_CHANNEL?"NATIVE":"ITS OWN");
        break;
    case SOM_CR_OUTFIT:SOM_CR_TEXT("CLASS GEAR","%s",a->outfit==SOM_OUTFIT_NO_HEADGEAR?"NO HAT":som_look_outfit_names[a->outfit%SOM_OUTFIT_MODES]);break;
    case SOM_CR_OCCASION:SOM_CR_TEXT("WORN","%s%s",m->occasion?som_wardrobe_names[m->occasion%SOM_WD_COUNT]:"always",m->wardrobe.d[m->occasion%SOM_WD_COUNT].set?" *":"");break;
    case SOM_CR_SAME:SOM_CR_TEXT("DROP IT","WEAR THE USUAL");break;
    case SOM_CR_CLASS:SOM_CR_TEXT("CLASS","%.13s",m->cls&&m->cls<=SOM_DISCIPLINE_COUNT?som_discipline_titles[m->cls-1u]:"NONE");break;
    case SOM_CR_PRESET:SOM_CR_TEXT("PRESET","SLOT %u",(unsigned)m->preset+1u);break;
    case SOM_CR_SAVE:SOM_CR_TEXT("SAVE","TO THE SLOT");break;
    case SOM_CR_LOAD:SOM_CR_TEXT("LOAD","FROM THE SLOT");break;
    case SOM_CR_EXPORT:SOM_CR_TEXT("EXPORT","TO A FILE");break;
    case SOM_CR_IMPORT:SOM_CR_TEXT("IMPORT","FROM THE FILE");break;
    case SOM_CR_UNDO:SOM_CR_TEXT("UNDO","L2");break;
    case SOM_CR_REDO:SOM_CR_TEXT("REDO","R2");break;
    case SOM_CR_RANDOM:SOM_CR_TEXT("RANDOM","THIS PAGE");break;
    case SOM_CR_RESET:SOM_CR_TEXT("RESET","THIS PAGE");break;
    case SOM_CR_RANDOM_ALL:SOM_CR_TEXT("RANDOM","EVERYTHING");break;
    case SOM_CR_RESET_ALL:SOM_CR_TEXT("RESET","EVERYTHING");break;
    case SOM_CR_ANIM:SOM_CR_TEXT("MOVE","%.13s",anim_name?anim_name:"");break;
    case SOM_CR_WEAPON:SOM_CR_TEXT("WEAPON","%s",weapons[m->weapon%8u]);break;
    case SOM_CR_FACING:SOM_CR_TEXT("FACING","%s",facings[m->facing%6u]);break;
    case SOM_CR_ZOOM:SOM_CR_TEXT("ZOOM","%uX",(unsigned)m->zoom+1u);break;
    case SOM_CR_PLAY:SOM_CR_TEXT("PLAY","%s",m->paused?"PAUSED":"RUNNING");break;
    case SOM_CR_FRAME:SOM_CR_TEXT("FRAME","%u",m->step+1u);break;
    case SOM_CR_ADJUST:SOM_CR_TEXT("ADJUST","%.13s",as?as->name:"MISSING");break;
    default:break;
    }
#undef SOM_CR_TEXT
    for(char *q=value;*q;q++)*q=(char)toupper((unsigned char)*q);
}
/* What is not right about a choice, for the line under the list. NULL: fine. */
static inline const char *som_creator_warning(const SomCreator *m,const SomLookLibrary *lib,const SomHeadPack *heads,unsigned view,int lack,unsigned fit){
    const unsigned at=som_creator_hair_at(&m->look,heads);
    if(at>=SOM_OWN_STYLES){
        const unsigned miss=som_head_standins(som_head_entry(heads,at-SOM_OWN_STYLES));
        static const char *const none[4]={"NO BACK VIEW OF THIS HEAD","NO FRONT VIEW OF THIS HEAD","NO RIGHT VIEW OF THIS HEAD","NO LEFT VIEW OF THIS HEAD"};
        for(unsigned i=0;i<4u;i++){const unsigned v=(view+i)%4u;if(miss>>v&1u&&!som_look_worn(lib,&m->look,SOM_LS_FRINGE).id[0])return none[v];}
        if(miss>>(view&3u)&1u)return "FRINGE STANDS IN HERE";
    }
    if(!strncmp(m->look.hair,"head.",5u)&&fit)return fit==1u?"ROUGH FIT":"POOR FIT, FACE KEPT";
    for(unsigned s=0;s<SOM_LS_COUNT;s++)if(m->look.item[s].id[0]&&!som_creator_asset(lib,m->look.item[s].id))return "AN ITEM'S PACK IS MISSING";
    return lack?"NO ART FROM THIS SIDE":NULL;
}
static inline void som_creator_draw(const SomCreator *m,uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format,
                                    const SomLookLibrary *lib,const SomHeadPack *heads,const char *anim_name,const char *warning){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    if(width<256u*sx||height<224u*sy)return;
    const uint32_t back=som_overlay_color(format,13,26,32),panel=som_overlay_color(format,27,48,53),
                   mint=som_overlay_color(format,132,225,181),text=som_overlay_color(format,235,239,218),
                   gold=som_overlay_color(format,255,223,143),dim=som_overlay_color(format,124,150,146),
                   bar=som_overlay_color(format,44,78,82),warn=som_overlay_color(format,255,160,110);
#define SOM_CR_FILL(x,y,w,h,c) som_overlay_fill(pixels,pitch,format,(unsigned)(x)*sx,(unsigned)(y)*sy,(unsigned)(w)*sx,(unsigned)(h)*sy,c)
#define SOM_CR_LABEL(s,x,y,centre,c) som_overlay_label(pixels,width,height,pitch,format,s,x,y,centre,c)
    static const char *const actors[]={"RANDI","PRIMM","POPOI"};
    char line[48],name[12],value[20];
    som_overlay_fill(pixels,pitch,format,0,0,width,height,back);
    SOM_CR_FILL(6,46,92,140,panel);
    SOM_CR_FILL(SOM_CREATOR_LIST_X-2,28,SOM_CREATOR_LIST_W+2,158,panel);
    SOM_CR_FILL(SOM_CREATOR_LIST_X-2,28,SOM_CREATOR_LIST_W+2,18,bar);
    snprintf(line,sizeof(line),"CHARACTER CREATOR - %s",actors[m->slot%3u]);
    SOM_CR_LABEL(line,128,14,1,mint);
    snprintf(line,sizeof(line),"< %s %u/%u >",som_creator_pages[m->page%SOM_CP_COUNT],m->page+1u,(unsigned)SOM_CP_COUNT);
    SOM_CR_LABEL(line,SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W/2,33,1,gold);
    SomCreatorRow rows[SOM_CREATOR_ROWS];
    const unsigned n=som_creator_rows(m,lib,rows);
    if(m->editing==1u&&m->row<n){
        const SomLookColour *c=som_creator_row_colour((SomCreator*)(uintptr_t)m,rows[m->row]);
        som_creator_row_text(m,rows[m->row],lib,heads,anim_name,name,value);
        SOM_CR_LABEL(name,SOM_CREATOR_LIST_X+4,SOM_CREATOR_LIST_Y+3,0,gold);
        static const char *const names[3]={"H","S","V"};
        for(unsigned i=0;i<3u;i++){
            const int y=SOM_CREATOR_LIST_Y+(int)(i+1u)*SOM_CREATOR_ROW_H;
            SOM_CR_LABEL(names[i],SOM_CREATOR_LIST_X+6,y+3,0,m->slider==i?gold:text);
            for(int k=0;k<30;k++){                         /* the bar shows what each place would give */
                int hsv[3]={m->hsv[0],m->hsv[1],m->hsv[2]};uint8_t rgb[3];
                hsv[i]=i?k*255/29:k*359/29;som_look_hsv_rgb(hsv[0],hsv[1],hsv[2],rgb);
                SOM_CR_FILL(SOM_CREATOR_LIST_X+20+4*k,y+2,4,9,som_overlay_color(format,rgb[0],rgb[1],rgb[2]));
            }
            SOM_CR_FILL(SOM_CREATOR_LIST_X+20+(i?m->hsv[i]*117/255:m->hsv[i]*117/359),y,3,13,m->slider==i?gold:text);
        }
        if(c){
            uint8_t ramp[3][3];som_look_ramp(c,ramp);
            SOM_CR_LABEL("SHADES",SOM_CREATOR_LIST_X+6,SOM_CREATOR_LIST_Y+4*SOM_CREATOR_ROW_H+8,0,text);
            for(unsigned i=0;i<3u;i++)SOM_CR_FILL(SOM_CREATOR_LIST_X+50+(int)i*22,SOM_CREATOR_LIST_Y+4*SOM_CREATOR_ROW_H+4,22,14,som_overlay_color(format,ramp[i][0],ramp[i][1],ramp[i][2]));
        }
        SOM_CR_LABEL("UP/DN SLIDER  L/R MOVE",128,193,1,dim);SOM_CR_LABEL("B DONE",128,206,1,mint);
        return;
    }
    if(m->editing==2u){
        som_creator_row_text(m,(SomCreatorRow){SOM_CR_ADJUST,m->slider},lib,heads,anim_name,name,value);
        SOM_CR_LABEL(value,SOM_CREATOR_LIST_X+4,SOM_CREATOR_LIST_Y+3,0,gold);
        static const char *const help[]={"D-PAD: MOVE IT","L/R: FRAME","SELECT: TURN","X: APPLIES TO"};
        for(unsigned i=0;i<4u;i++)SOM_CR_LABEL(help[i],SOM_CREATOR_LIST_X+4,SOM_CREATOR_LIST_Y+20+(int)i*13,0,text);
        SOM_CR_LABEL(m->adjust_scope==SOM_ADJUST_PICTURE?"  THIS ONE PICTURE":m->adjust_scope==SOM_ADJUST_MOVE?"  THIS MOVE":"  THIS DIRECTION",SOM_CREATOR_LIST_X+4,SOM_CREATOR_LIST_Y+72,0,mint);
        SOM_CR_LABEL("B DONE (SAVED)",128,206,1,mint);
        if(m->message_frames)SOM_CR_LABEL(m->message,128,193,1,gold);
        return;
    }
    for(unsigned i=0;i<SOM_CREATOR_SHOWN&&m->top+i<n;i++){
        const unsigned at=m->top+i;const int y=SOM_CREATOR_LIST_Y+(int)i*SOM_CREATOR_ROW_H,on=at==m->row;
        som_creator_row_text(m,rows[at],lib,heads,anim_name,name,value);
        if(on)SOM_CR_FILL(SOM_CREATOR_LIST_X-2,y,SOM_CREATOR_LIST_W+2,SOM_CREATOR_ROW_H-1,bar);
        SOM_CR_LABEL(name,SOM_CREATOR_LIST_X+2,y+3,0,on?gold:text);
        SOM_CR_LABEL(value,SOM_CREATOR_LIST_X+66,y+3,0,on?gold:som_creator_action_row(rows[at].kind)?dim:text);
        const SomLookColour *c=som_creator_row_colour((SomCreator*)(uintptr_t)m,rows[at]);
        if(c&&c->set)SOM_CR_FILL(SOM_CREATOR_LIST_X+66,y+3,9,8,som_overlay_color(format,c->r,c->g,c->b));
    }
    if(m->top)SOM_CR_LABEL("^",SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W-8,48,0,mint);
    if(m->top+SOM_CREATOR_SHOWN<n)SOM_CR_LABEL("MORE",SOM_CREATOR_LIST_X+SOM_CREATOR_LIST_W-26,180,0,mint);
    if(m->message_frames)SOM_CR_LABEL(m->message,128,188,1,gold);
    else if(warning)SOM_CR_LABEL(warning,128,188,1,warn);
    SOM_CR_LABEL("L/R PAGE  X TURN  Y PICK  SEL RANDOM",128,198,1,dim);
    SOM_CR_LABEL("A CANCEL",46,209,1,mint);SOM_CR_LABEL("B ACCEPT",208,209,1,mint);
#undef SOM_CR_FILL
#undef SOM_CR_LABEL
}
static const char *const som_fit_names[3]={"FITS WELL","ROUGH FIT","POOR FIT - FACE KEPT"};
#endif
