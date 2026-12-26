#ifndef FLXTR_SOM_GEAR_LOAD_H
#define FLXTR_SOM_GEAR_LOAD_H
/* What worn gear does. A piece's numbers are not written by hand: its material
 * (assets/characters/materials.json) times how much of the body its slot
 * covers, then the quality of the work (its rank). Better work protects a
 * little more and weighs a little less; it never makes linen into steel.
 *   armour  takes a share off blows, 25 in 100 at most
 *   ward    the same against spells
 *   weight  against what the class can carry: over it the arm is slower (to
 *           -20 in 100), light clothes make it faster (+6)
 *   noise   how far guards hear steps in Night Work (60 to 150 in 100)
 * Nothing worn changes nothing. Pure. Tested by tests/som_found_gear_test.c. */
#include "som_found_gear.h"
#include "som_disciplines.h"
typedef struct { const char *id,*name;uint8_t armour,ward,weight,noise; } SomMaterialKind;
#include "som_gear_base.h"
#define SOM_MATERIAL_KINDS (sizeof(som_material_kinds)/sizeof(som_material_kinds[0]))
typedef struct { unsigned pieces;int armour,ward,weight,noise; } SomLoad;
typedef struct { int blow,spell,pace,ears; } SomLoadEffect;    /* % off blows, % off spells, +-% attack speed, % hearing range */
/* of the body, in the order of som_gear_slots: head face neck shoulder back body waist hands legs feet */
static const uint8_t som_load_cover[SOM_GEAR_SLOTS]={3,1,1,2,3,5,1,2,3,2};

static inline const SomMaterialKind *som_material_kind(const char *id){
    for(unsigned i=0;i<SOM_MATERIAL_KINDS;i++)if(!strcmp(som_material_kinds[i].id,id))return &som_material_kinds[i];
    return NULL;
}
static inline SomLoad som_load_piece(const SomLookAsset *a){
    SomLoad l={0,0,0,0,0};
    const SomMaterialKind *m=som_material_kind(a->made);
    unsigned c=0;
    for(unsigned i=0;i<SOM_GEAR_SLOTS;i++)if(som_gear_slots[i]==a->slot)c=som_load_cover[i];
    if(!m||!c)return l;
    const int up=(int)(a->rank?a->rank-1u:0u),cover=(int)c;
    l.pieces=1;
    l.armour=(m->armour*cover*(10+up)+5)/10;l.ward=(m->ward*cover*(10+up)+5)/10;
    l.weight=(m->weight*cover*(20-up)+10)/20;l.noise=m->noise*cover;
    return l;
}
static inline SomLoad som_load_of(const SomLookLibrary *lib,const SomAppearance *a){
    SomLoad all={0,0,0,0,0};
    for(unsigned i=0;i<SOM_GEAR_SLOTS;i++){
        const SomLookItem *t=&a->item[som_gear_slots[i]];
        const int at=t->id[0]?som_look_find(lib,t->id):-1;
        if(at<0)continue;
        const SomLoad p=som_load_piece(&lib->asset[at]);
        all.pieces+=p.pieces;all.armour+=p.armour;all.ward+=p.ward;all.weight+=p.weight;all.noise+=p.noise;
    }
    return all;
}
/* What a class carries without feeling it. */
static inline int som_load_carry(unsigned cls){
    static const uint8_t carry[SOM_DISCIPLINE_COUNT]={110,60,40,50,80,50,50,40,120,45,100,60,80,50,90,45};
    return cls<SOM_DISCIPLINE_COUNT?carry[cls]:70;
}
static inline int som_load_clip(int v,int low,int high){return v<low?low:v>high?high:v;}
static inline SomLoadEffect som_load_effect(const SomLoad *l,unsigned cls){
    SomLoadEffect e={0,0,0,100};
    if(!l->pieces)return e;
    const int carry=som_load_carry(cls);
    e.blow=som_load_clip(l->armour/4,0,25);e.spell=som_load_clip(l->ward/4,0,25);
    if(l->weight>carry)e.pace=-som_load_clip((l->weight-carry+2)/3,1,20);
    else if(l->pieces>=3u&&l->weight*2<=carry)e.pace=6;            /* dressed, and lightly */
    e.ears=som_load_clip((l->pieces>=3u?75:95)+l->noise,60,150);
    return e;
}
/* The equip menu's lines: a piece (what it is, its numbers), and everything together. */
static inline void som_load_piece_lines(const SomLookAsset *a,unsigned side,unsigned at,unsigned of,char what[33],char numbers[33]){
    const SomLoad p=som_load_piece(a);const SomMaterialKind *m=som_material_kind(a->made);char wide[96];
    snprintf(wide,sizeof(wide),"  %s %s %u/%u%s%s%s",som_gear_ranks[a->rank%5u],m?m->name:"?",at,of,
             a->sided&&!a->pair?" ":"",a->sided&&!a->pair?som_look_side_names[side%SOM_SIDES]:"",a->sided&&!a->pair?":Y":"");
    memcpy(what,wide,32);what[32]=0;
    snprintf(wide,sizeof(wide)," Guard %d Ward %d Load %d Din %d",p.armour,p.ward,p.weight,p.noise);
    memcpy(numbers,wide,32);numbers[32]=0;
}
static inline void som_load_line(const SomLoad *l,unsigned cls,char out[33]){
    const SomLoadEffect e=som_load_effect(l,cls);
    if(!l->pieces)snprintf(out,33,"  Plain clothes");
    else{char wide[64];snprintf(wide,sizeof(wide),"  Blow-%d%% Spell-%d%% Speed%+d%%",e.blow,e.spell,e.pace);memcpy(out,wide,32);out[32]=0;}
}
#endif
