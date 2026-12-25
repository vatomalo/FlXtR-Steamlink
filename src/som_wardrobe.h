#ifndef FLXTR_SOM_WARDROBE_H
#define FLXTR_SOM_WARDROBE_H
/* Outfits. A look has clothes that are always worn; for some occasions a
 * character may own others. Body, hair and face are the character's and never
 * part of an outfit. Cosmetic only. Text: "outfits WHO OCCASION", then the
 * clothes as in a look, "end"; it follows the party's looks in the same file,
 * where builds without a wardrobe pass over it. */
#include "som_appearance.h"
enum { SOM_WD_ALWAYS, SOM_WD_TOWN, SOM_WD_COMBAT, SOM_WD_ARENA, SOM_WD_NIGHT, SOM_WD_COURT, SOM_WD_WILDS, SOM_WD_COUNT };
static const char *const som_wardrobe_names[SOM_WD_COUNT]={"always","town","combat","arena","night","court","wilds"};
static const uint8_t som_dress_slots[]={SOM_LS_HEAD,SOM_LS_NECK,SOM_LS_SHOULDER,SOM_LS_CLOAK,SOM_LS_WAIST,SOM_LS_TOP,SOM_LS_LEGWEAR,SOM_LS_GLOVES,SOM_LS_BOOTS};
static const uint8_t som_dress_channels[]={SOM_LC_HEADWEAR,SOM_LC_UPPER,SOM_LC_LOWER,SOM_LC_FEET,SOM_LC_GLOVES,SOM_LC_SLEEVES};
#define SOM_DRESS_SLOTS (sizeof(som_dress_slots))
#define SOM_DRESS_CHANNELS (sizeof(som_dress_channels))
typedef struct { uint8_t set,outfit;SomLookColour colour[SOM_DRESS_CHANNELS];SomLookItem item[SOM_DRESS_SLOTS]; } SomDress;
typedef struct { SomDress d[SOM_WD_COUNT]; } SomWardrobe;            /* d[0] is not used: the look itself */
static inline void som_dress_take(const SomAppearance *a,SomDress *d){
    memset(d,0,sizeof(*d));d->set=1;d->outfit=a->outfit;
    for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)d->colour[i]=a->colour[som_dress_channels[i]];
    for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)d->item[i]=a->item[som_dress_slots[i]];
}
static inline void som_dress_put(const SomDress *d,SomAppearance *a){
    a->outfit=d->outfit;
    for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)a->colour[som_dress_channels[i]]=d->colour[i];
    for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)a->item[som_dress_slots[i]]=d->item[i];
}
/* What to wear: `first` if there is such an outfit, else `second`, else the usual clothes. */
static inline unsigned som_wardrobe_pick(const SomWardrobe *w,unsigned first,unsigned second){
    if(first&&first<SOM_WD_COUNT&&w->d[first].set)return first;
    return second&&second<SOM_WD_COUNT&&w->d[second].set?second:SOM_WD_ALWAYS;
}
/* The outfits after the looks in out (at n). The new length; n when none, 0 when it does not fit. */
static inline size_t som_wardrobe_format(const SomWardrobe w[3],char *out,size_t cap,size_t n){
#define SOM_WD_PUT(...) do{const int m_=snprintf(out+n,cap-n,__VA_ARGS__);if(m_<0||(size_t)m_>=cap-n)return 0;n+=(size_t)m_;}while(0)
    if(n>=cap)return 0;
    for(unsigned who=0;who<3u;who++)for(unsigned o=1;o<SOM_WD_COUNT;o++){
        const SomDress *d=&w[who].d[o];
        if(!d->set)continue;
        SOM_WD_PUT("outfits %u %s\noutfit %u\n",who,som_wardrobe_names[o],(unsigned)d->outfit);
        for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)if(d->colour[i].set)
            SOM_WD_PUT("colour %s %02x%02x%02x\n",som_look_channel_names[som_dress_channels[i]],d->colour[i].r,d->colour[i].g,d->colour[i].b);
        for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(d->item[i].id[0]){
            SOM_WD_PUT("item %s %s %s",som_look_slot_names[som_dress_slots[i]],d->item[i].id,som_look_side_names[d->item[i].side<SOM_SIDES?d->item[i].side:0]);
            if(d->item[i].colour.set)SOM_WD_PUT(" %02x%02x%02x",d->item[i].colour.r,d->item[i].colour.g,d->item[i].colour.b);
            SOM_WD_PUT("\n");
        }
        SOM_WD_PUT("end\n");
    }
#undef SOM_WD_PUT
    return n;
}
/* Reads what is there; anything cut, unknown or damaged is left out. How many. */
static inline unsigned som_wardrobe_parse(const char *text,SomWardrobe w[3]){
    unsigned got=0;
    memset(w,0,3u*sizeof(*w));
    for(const char *p=text;p&&(p=strstr(p,"\noutfits "))!=NULL;){
        unsigned who=0;char name[16]="";
        const char *body=strchr(p+1,'\n'),*end=body?strstr(body,"\nend"):NULL;
        const int ok=sscanf(p,"\noutfits %u %15s",&who,name)==2;
        const int o=ok?som_look_name_index(som_wardrobe_names,SOM_WD_COUNT,name):-1;
        if(!body||!end)break;
        /* the clothes' lines are a look's lines: the same reader, the same limits */
        static char look[4096];
        const size_t n=(size_t)(end-body);
        SomAppearance a;
        const char *later=strstr(body,"\noutfits ");             /* the next one before this one's end: this one was cut */
        if(later&&later<end){p=later;continue;}
        if(ok&&who<3u&&o>0&&n+16u<sizeof(look)){
            memcpy(look,"look 1",6);memcpy(look+6,body,n);memcpy(look+6+n,"\nend\n",6);
            if(som_appearance_parse(look,&a,NULL)){som_dress_take(&a,&w[who].d[o]);got++;}
        }
        p=end;
    }
    return got;
}
#endif
