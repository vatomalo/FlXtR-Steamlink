#ifndef FLXTR_SOM_APPEARANCE_H
#define FLXTR_SOM_APPEARANCE_H
/* SomAppearance: how one character looks. The only representation: the
 * creator edits one, gameplay and every preview draw one, saves, presets and
 * exports write one (docs/SOM-APPEARANCE.md). Cosmetic only: nothing here
 * touches classes, stats or equipment.
 *
 * Items are named by their asset's text id, never by a number, so a removed
 * or reordered asset pack cannot turn one item into another: an unknown id is
 * kept, drawn as nothing and written back unchanged. Sides are anatomical
 * (the character's own left and right), never the screen's. */
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SOM_APPEARANCE_VERSION 1u
#define SOM_LOOK_ID 24u
#define SOM_LOOK_TEXT 2048u        /* one character's text, more than the longest */
enum {                            /* item slots, one asset each */
    SOM_LS_FRINGE, SOM_LS_REAR, SOM_LS_ORNAMENT, SOM_LS_HEAD, SOM_LS_FACE, SOM_LS_BROWS, SOM_LS_BEARD,
    SOM_LS_MARK, SOM_LS_SCAR, SOM_LS_EAR, SOM_LS_NECK, SOM_LS_SHOULDER, SOM_LS_CLOAK, SOM_LS_WAIST,
    SOM_LS_TOP, SOM_LS_LEGWEAR, SOM_LS_GLOVES, SOM_LS_BOOTS, SOM_LS_LOCK, SOM_LS_EYES, SOM_LS_MOUTH, SOM_LS_COUNT
};
static const char *const som_look_slot_names[SOM_LS_COUNT]={
    "fringe","rear","ornament","head","face","brows","beard","mark","scar","ear","neck","shoulder","cloak","waist",
    "top","legwear","gloves","boots","lock","eyes","mouth"};
enum { SOM_SIDE_LEFT, SOM_SIDE_RIGHT, SOM_SIDE_BOTH, SOM_SIDES };
static const char *const som_look_side_names[SOM_SIDES]={"left","right","both"};
enum {                            /* colour channels; unset keeps the game's (or the class's) colours */
    SOM_LC_SKIN, SOM_LC_HAIR, SOM_LC_HIGHLIGHT, SOM_LC_EYES, SOM_LC_HEADWEAR, SOM_LC_UPPER, SOM_LC_LOWER,
    SOM_LC_FEET, SOM_LC_GLOVES, SOM_LC_SLEEVES, SOM_LC_WEAPON, SOM_LC_EYE_RIGHT, SOM_LC_TIPS, SOM_LC_COUNT
};
static const char *const som_look_channel_names[SOM_LC_COUNT]={
    "skin","hair","highlight","eyes","headwear","upper","lower","feet","gloves","sleeves","weapon","eyeright","tips"};
enum { SOM_OUTFIT_FULL, SOM_OUTFIT_NO_HEADGEAR, SOM_OUTFIT_HIDDEN, SOM_OUTFIT_MODES };   /* the class outfit */
static const char *const som_look_outfit_names[SOM_OUTFIT_MODES]={"full","no headgear","hidden"};
/* The body's proportions, in whole pixels and rows added or taken away
 * (som_body_shape.h): never scaled, never a change to where he stands or what
 * he can hit. A build is a named set; the shape is what the player adds. */
enum { SOM_SH_SHOULDERS, SOM_SH_WAIST, SOM_SH_HIPS, SOM_SH_LEGS, SOM_SH_NECK, SOM_SH_TORSO, SOM_SH_LEG_LENGTH, SOM_SH_COUNT };
static const char *const som_look_shape_names[SOM_SH_COUNT]={"shoulders","waist","hips","legs","neck","torso","leg length"};
static const int8_t som_look_shape_range[SOM_SH_COUNT][2]={{-1,2},{-1,2},{-1,2},{-1,1},{-1,1},{-2,2},{-2,2}};
enum { SOM_BUILD_NATIVE, SOM_BUILD_BROAD, SOM_BUILD_SLIM, SOM_BUILD_SLENDER, SOM_BUILD_ATHLETIC, SOM_BUILD_MUSCULAR, SOM_BUILD_HEAVY,
       SOM_BUILD_COMPACT, SOM_BUILD_TALL, SOM_BUILD_STOCKY, SOM_BUILD_GIANT, SOM_BUILDS };
static const char *const som_look_build_names[SOM_BUILDS]={
    "native","broad","slim","slender","athletic","muscular","heavy","compact","tall","stocky","giant"};
static const int8_t som_look_builds[SOM_BUILDS][SOM_SH_COUNT]={
    {0,0,0,0,0,0,0},{1,0,0,0,0,0,0},{0,-1,0,0,0,0,0},{-1,-1,-1,0,0,0,1},{1,0,0,0,0,0,1},{2,1,0,0,0,0,0},{1,2,2,1,-1,0,0},
    {0,0,0,0,0,-1,-1},{0,0,0,0,0,1,1},{1,1,1,1,-1,-1,-1},{2,1,1,1,0,1,2}};

typedef struct { uint8_t set,r,g,b; } SomLookColour;
typedef struct { char id[SOM_LOOK_ID]; uint8_t side; SomLookColour colour; } SomLookItem;   /* id "" = none */
typedef struct {
    uint8_t skin,hair_colour;          /* the named skins and hair colours (som_creator.h, som_hair.h) */
    uint8_t build,outfit;
    int8_t shape[SOM_SH_COUNT];        /* on top of the build */
    char hair[SOM_LOOK_ID];            /* "native", "own.bald".. or "head.81": the hairstyle */
    SomLookColour colour[SOM_LC_COUNT];
    SomLookItem item[SOM_LS_COUNT];
} SomAppearance;

static inline void som_appearance_init(SomAppearance *a){memset(a,0,sizeof(*a));strcpy(a->hair,"native");}
static inline int som_look_id_ok(const char *s){
    if(!s||!*s||strlen(s)>=SOM_LOOK_ID)return 0;
    for(;*s;s++)if(!islower((unsigned char)*s)&&!isdigit((unsigned char)*s)&&!strchr("._-",*s))return 0;
    return 1;
}
static inline void som_look_id_set(char out[SOM_LOOK_ID],const char *s){
    memset(out,0,SOM_LOOK_ID);
    if(som_look_id_ok(s))memcpy(out,s,strlen(s));
}
/* build and shape together, within what the pictures can take. 1: not the game's own body */
static inline int som_appearance_shape(const SomAppearance *a,int8_t out[SOM_SH_COUNT]){
    int any=0;
    for(unsigned i=0;i<SOM_SH_COUNT;i++){
        const int v=som_look_builds[a->build<SOM_BUILDS?a->build:0u][i]+a->shape[i];
        out[i]=(int8_t)(v<som_look_shape_range[i][0]?som_look_shape_range[i][0]:v>som_look_shape_range[i][1]?som_look_shape_range[i][1]:v);
        any|=out[i]!=0;
    }
    return any;
}
/* anything beyond the game's own look and its named skins and hair? */
static inline int som_appearance_layered(const SomAppearance *a){
    int8_t shape[SOM_SH_COUNT];
    if(som_appearance_shape(a,shape)||a->outfit)return 1;
    for(unsigned i=SOM_LC_EYES;i<SOM_LC_COUNT;i++)if(a->colour[i].set&&i!=SOM_LC_WEAPON)return 1;
    for(unsigned i=0;i<SOM_LS_COUNT;i++)if(a->item[i].id[0])return 1;
    return 0;
}
static inline int som_appearance_native(const SomAppearance *a){
    if(a->skin||a->hair_colour||strcmp(a->hair,"native")||som_appearance_layered(a))return 0;
    for(unsigned i=0;i<SOM_LC_COUNT;i++)if(a->colour[i].set)return 0;
    return 1;
}
/* Identity for caches. */
static inline uint64_t som_appearance_hash(const SomAppearance *a){
    const uint8_t *p=(const uint8_t*)a;uint64_t h=1469598103934665603ull;
    for(size_t i=0;i<sizeof(*a);i++){h^=p[i];h*=1099511628211ull;}
    return h;
}

/* ---- text: one key per line; unknown keys are skipped --------------------- */
static inline size_t som_appearance_format(const SomAppearance *a,char *out,size_t cap){
    size_t n=0;int w;
#define SOM_LOOK_PUT(...) do{w=snprintf(out+n,cap-n,__VA_ARGS__);if(w<0||(size_t)w>=cap-n)return 0;n+=(size_t)w;}while(0)
    SOM_LOOK_PUT("look %u\nhair %s\nskin %u\nhair_colour %u\nbuild %u\noutfit %u\n",SOM_APPEARANCE_VERSION,
                 a->hair[0]?a->hair:"native",(unsigned)a->skin,(unsigned)a->hair_colour,(unsigned)a->build,(unsigned)a->outfit);
    int shaped=0;for(unsigned i=0;i<SOM_SH_COUNT;i++)shaped|=a->shape[i]!=0;
    if(shaped)SOM_LOOK_PUT("shape %d %d %d %d %d %d %d\n",a->shape[0],a->shape[1],a->shape[2],a->shape[3],a->shape[4],a->shape[5],a->shape[6]);
    for(unsigned i=0;i<SOM_LC_COUNT;i++)if(a->colour[i].set)
        SOM_LOOK_PUT("colour %s %02x%02x%02x\n",som_look_channel_names[i],a->colour[i].r,a->colour[i].g,a->colour[i].b);
    for(unsigned i=0;i<SOM_LS_COUNT;i++){
        const SomLookItem *t=&a->item[i];
        if(!t->id[0])continue;
        SOM_LOOK_PUT("item %s %s %s",som_look_slot_names[i],t->id,som_look_side_names[t->side<SOM_SIDES?t->side:0]);
        if(t->colour.set)SOM_LOOK_PUT(" %02x%02x%02x",t->colour.r,t->colour.g,t->colour.b);
        SOM_LOOK_PUT("\n");
    }
    SOM_LOOK_PUT("end\n");
#undef SOM_LOOK_PUT
    return n;
}
static inline int som_look_name_index(const char *const *names,unsigned n,const char *s){
    for(unsigned i=0;i<n;i++)if(!strcmp(names[i],s))return (int)i;
    return -1;
}
static inline int som_look_rgb_parse(const char *s,SomLookColour *c){
    unsigned v=0;
    if(strlen(s)!=6u)return 0;
    for(;*s;s++){
        if(!isxdigit((unsigned char)*s))return 0;
        v=v*16u+(unsigned)(isdigit((unsigned char)*s)?*s-'0':tolower((unsigned char)*s)-'a'+10);
    }
    c->set=1;c->r=(uint8_t)(v>>16);c->g=(uint8_t)(v>>8);c->b=(uint8_t)v;
    return 1;
}
/* From "look N" to "end". 1 read; 0 not a look, or cut short (out untouched).
 * A newer version is read for the keys this build knows. *next: after it. */
static inline int som_appearance_parse(const char *text,SomAppearance *out,const char **next){
    SomAppearance a;som_appearance_init(&a);
    int seen=0;
    while(text&&*text){
        const char *eol=strchr(text,'\n');
        const size_t len=eol?(size_t)(eol-text):strlen(text);
        char line[128];
        if(len<sizeof(line)){
            memcpy(line,text,len);line[len]=0;
            if(len&&line[len-1u]=='\r')line[len-1u]=0;
            char k[16],s1[32],s2[32],s3[32],s4[32];unsigned v;
            const int got=sscanf(line,"%15s %31s %31s %31s %31s",k,s1,s2,s3,s4);
            if(got>=1&&!strcmp(k,"end")&&seen){*out=a;if(next)*next=eol?eol+1:text+len;return 1;}
            if(got>=2&&k[0]!='#'){
                const int num=sscanf(s1,"%u",&v)==1;
                if(!strcmp(k,"look")){if(seen)return 0;seen=num&&v>=1u;}
                else if(!seen){}
                else if(!strcmp(k,"hair")&&som_look_id_ok(s1))som_look_id_set(a.hair,s1);
                else if(!strcmp(k,"skin")&&num&&v<8u)a.skin=(uint8_t)v;
                else if(!strcmp(k,"hair_colour")&&num&&v<32u)a.hair_colour=(uint8_t)v;
                else if(!strcmp(k,"build")&&num&&v<SOM_BUILDS)a.build=(uint8_t)v;
                else if(!strcmp(k,"shape")){
                    int s[SOM_SH_COUNT];
                    if(sscanf(line,"%*s %d %d %d %d %d %d %d",s,s+1,s+2,s+3,s+4,s+5,s+6)==(int)SOM_SH_COUNT)
                        for(unsigned i=0;i<SOM_SH_COUNT;i++)a.shape[i]=(int8_t)(s[i]<-4?-4:s[i]>4?4:s[i]);
                }
                else if(!strcmp(k,"outfit")&&num&&v<SOM_OUTFIT_MODES)a.outfit=(uint8_t)v;
                else if(!strcmp(k,"colour")&&got>=3){
                    const int c=som_look_name_index(som_look_channel_names,SOM_LC_COUNT,s1);
                    if(c>=0)(void)som_look_rgb_parse(s2,&a.colour[c]);
                }else if(!strcmp(k,"item")&&got>=4){
                    const int slot=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,s1);
                    const int side=som_look_name_index(som_look_side_names,SOM_SIDES,s3);
                    if(slot>=0&&side>=0&&som_look_id_ok(s2)){
                        som_look_id_set(a.item[slot].id,s2);a.item[slot].side=(uint8_t)side;
                        if(got>=5)(void)som_look_rgb_parse(s4,&a.item[slot].colour);
                    }
                }
            }
        }
        text=eol?eol+1:text+len;
    }
    return 0;
}
/* A party: "som-looks 1", then "hero N" and a look each. Returns a bit per hero read. */
static inline size_t som_party_looks_format(const SomAppearance a[3],char *out,size_t cap){
    int w=snprintf(out,cap,"som-looks %u\n",SOM_APPEARANCE_VERSION);
    size_t n=(size_t)w;
    if(w<0||n>=cap)return 0;
    for(unsigned who=0;who<3u;who++){
        w=snprintf(out+n,cap-n,"hero %u\n",who);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
        const size_t m=som_appearance_format(&a[who],out+n,cap-n);
        if(!m)return 0;
        n+=m;
    }
    return n;
}
static inline unsigned som_party_looks_parse(const char *text,SomAppearance a[3]){
    unsigned got=0;
    if(!text||strncmp(text,"som-looks ",10))return 0;
    const char *p=text;
    while((p=strstr(p,"\nhero "))!=NULL){
        const unsigned who=(unsigned)(p[6]-'0');
        const char *body=strchr(p+1,'\n'),*next=NULL;
        if(!body)break;
        if(who<3u&&som_appearance_parse(body+1,&a[who],&next)){got|=1u<<who;p=next-1;}
        else p=body;
    }
    return got;
}
/* Saves before 2026-12-25 ("look1": skin, own style or ROM head kind, hair colour). */
static const char *const som_look_own_ids[]={"native","own.bald","own.short","own.long","own.ponytail","own.spiky"};
#define SOM_LOOK_OWN_IDS (sizeof(som_look_own_ids)/sizeof(som_look_own_ids[0]))
static inline void som_appearance_from_look1(SomAppearance *a,const uint8_t v[3]){
    som_appearance_init(a);
    a->skin=v[0]<5u?v[0]:0u;a->hair_colour=v[2]<10u?v[2]:0u;
    if(v[1]<SOM_LOOK_OWN_IDS)som_look_id_set(a->hair,som_look_own_ids[v[1]]);
    else if(v[1]>=0x80u)snprintf(a->hair,sizeof(a->hair),"head.%02x",(unsigned)v[1]);
}

/* ---- colour: shade ramps, not tints --------------------------------------
 * dark, mid, light from one chosen colour: the dark shade turns toward blue
 * and gains saturation, the light one toward yellow, as pixel art shades do. */
static inline void som_look_rgb_hsv(int r,int g,int b,int *h,int *s,int *v){      /* 0-359, 0-255, 0-255 */
    const int mx=r>g?(r>b?r:b):(g>b?g:b),mn=r<g?(r<b?r:b):(g<b?g:b),d=mx-mn;
    *v=mx;*s=mx?d*255/mx:0;
    if(!d){*h=0;return;}
    int k=mx==r?60*(g-b)/d:mx==g?120+60*(b-r)/d:240+60*(r-g)/d;
    *h=(k+360)%360;
}
static inline void som_look_hsv_rgb(int h,int s,int v,uint8_t rgb[3]){
    h=((h%360)+360)%360;s=s<0?0:s>255?255:s;v=v<0?0:v>255?255:v;
    const int f=h%60,p=v*(255-s)/255,q=v*(255*60-s*f)/(255*60),t=v*(255*60-s*(60-f))/(255*60);
    const int c[6][3]={{v,t,p},{q,v,p},{p,v,t},{p,q,v},{t,p,v},{v,p,q}};
    for(unsigned i=0;i<3u;i++)rgb[i]=(uint8_t)c[h/60][i];
}
static inline int som_look_hue_toward(int h,int to,int by){
    int d=((to-h)%360+540)%360-180;
    if(d>by)d=by;
    if(d<-by)d=-by;
    return h+d;
}
static inline void som_look_ramp(const SomLookColour *c,uint8_t out[3][3]){
    int h,s,v;som_look_rgb_hsv(c->r,c->g,c->b,&h,&s,&v);
    som_look_hsv_rgb(som_look_hue_toward(h,250,s?14:0),s?s+(255-s)/5:0,v*62/100,out[0]);
    out[1][0]=c->r;out[1][1]=c->g;out[1][2]=c->b;
    som_look_hsv_rgb(som_look_hue_toward(h,55,s?12:0),s*70/100,v+(255-v)*55/100,out[2]);
}
/* Position t 0..256 on a ramp (0 dark, 128 mid, 256 light). */
static inline void som_look_ramp_at(const uint8_t ramp[3][3],int t,uint8_t out[3]){
    t=t<0?0:t>256?256:t;
    const uint8_t *a=ramp[t<128?0:1],*b=ramp[t<128?1:2];
    const int f=t<128?t:t-128;
    for(unsigned i=0;i<3u;i++)out[i]=(uint8_t)(a[i]+((int)b[i]-(int)a[i])*f/128);
}
/* Colours on offer in the creator (HSV can make any other). */
static const uint8_t som_look_swatches[][3]={
    {206,58,58},{224,122,48},{232,190,70},{122,178,72},{52,140,92},{64,176,176},{70,128,208},{70,76,168},
    {140,86,186},{212,110,170},{146,98,62},{196,164,120},{236,232,220},{148,152,164},{78,82,96},{38,36,46}};
#define SOM_LOOK_SWATCHES (sizeof(som_look_swatches)/sizeof(som_look_swatches[0]))

/* ---- undo ---------------------------------------------------------------- */
#define SOM_LOOK_UNDO 32u
typedef struct { SomAppearance at[SOM_LOOK_UNDO]; unsigned pos,top,base; } SomLookHistory;   /* at[pos]: now */
static inline void som_look_history_start(SomLookHistory *h,const SomAppearance *a){h->pos=h->top=h->base=0;h->at[0]=*a;}
static inline void som_look_history_push(SomLookHistory *h,const SomAppearance *a){
    if(!memcmp(&h->at[h->pos%SOM_LOOK_UNDO],a,sizeof(*a)))return;
    h->at[++h->pos%SOM_LOOK_UNDO]=*a;h->top=h->pos;
    if(h->top-h->base>=SOM_LOOK_UNDO)h->base=h->top-SOM_LOOK_UNDO+1u;
}
static inline int som_look_undo(SomLookHistory *h,SomAppearance *a){
    if(h->pos==h->base)return 0;
    *a=h->at[--h->pos%SOM_LOOK_UNDO];return 1;
}
static inline int som_look_redo(SomLookHistory *h,SomAppearance *a){
    if(h->pos==h->top)return 0;
    *a=h->at[++h->pos%SOM_LOOK_UNDO];return 1;
}
static inline uint32_t som_look_rand(uint32_t *s){*s=*s*1664525u+1013904223u;return *s>>12;}
#endif
