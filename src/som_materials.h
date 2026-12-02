#ifndef FLXTR_SOM_MATERIALS_H
#define FLXTR_SOM_MATERIALS_H
/* Materials of world objects (som_world_objects.h): one data row each, so
 * the proxy never branches on a material by name.
 *
 * Only wood is complete (2026-12-02). The other rows carry their physical
 * numbers and colour ramps so objects of those materials already take
 * damage and shatter in their own colours, but no native effect is claimed
 * for them: stone's "native rock-breaking debris" does not exist (the game's
 * own rock and grass cuts swap the tile and play a sound, no sprite), and
 * no material has a reachable native sound (SoM sends SFX straight from
 * 65816 code to the SPC through $C3:0004; the proxy cannot ask for one).
 *
 * Damage a hit does: weapon[t] (by the attacker's +0x068 weapon type, 0
 * glove .. 7 javelin), doubled when the attacker's capabilities include the
 * material's `favoured` capability (som_env_interact.h). 0 = no effect. */
#include <stdint.h>
#include "som_env_interact.h"

typedef enum {
    SOM_MATERIAL_NONE,
    SOM_MATERIAL_WOOD,
    SOM_MATERIAL_STONE,
    SOM_MATERIAL_VEGETATION,
    SOM_MATERIAL_CERAMIC,
    SOM_MATERIAL_ICE,
    SOM_MATERIAL_METAL,
    SOM_MATERIAL_GLASS,
    SOM_MATERIAL_CLOTH,
    SOM_MATERIAL_COUNT
} SomMaterial;

/* Elements an attack can carry (prepared for magic; physical hits are 0). */
enum {
    SOM_ELEMENT_NONE,SOM_ELEMENT_FIRE,SOM_ELEMENT_ICE,SOM_ELEMENT_LIGHTNING,
    SOM_ELEMENT_LIGHT,SOM_ELEMENT_DARK,SOM_ELEMENT_COUNT
};
/* What an element does to a material (som_material_reaction). */
enum {
    SOM_REACT_NONE,SOM_REACT_IGNITE,SOM_REACT_FREEZE,SOM_REACT_CONDUCT,
    SOM_REACT_GLOW,SOM_REACT_SNUFF,SOM_REACT_MELT
};
/* Destruction effects; only SHATTER is drawn so far. */
enum {SOM_FX_NONE,SOM_FX_SHATTER};

typedef struct {
    const char *name;
    uint8_t hardness;          /* 0-255: resistance to blunt hits (informative) */
    uint8_t durability;        /* default hit points of an object */
    uint8_t weight;            /* 0-255: for future lifting/pushing (Mentalist) */
    uint8_t flammability;      /* 0-255 */
    uint8_t conductivity;      /* 0-255 */
    uint8_t destroy_fx,impact_fx;
    uint8_t remains;           /* fragments stay on the ground after the effect */
    uint8_t favoured;          /* SOM_ENV_* capability that doubles damage */
    uint8_t weapon[8];         /* damage per hit by weapon type */
    uint8_t resist;            /* bit per SOM_ELEMENT_* the material ignores */
    uint8_t ramp[4][3];        /* fragment colours, dark to light (RGB) */
} SomMaterialDef;

static const SomMaterialDef som_materials[SOM_MATERIAL_COUNT]={
    [SOM_MATERIAL_NONE]={"none",0,0,0,0,0,SOM_FX_NONE,SOM_FX_NONE,0,SOM_ENV_ACTIONS,{0},0,{{0}}},
    /* the barrel's own browns (CGRAM when the game draws its barrel), lightest two lifted for chips */
    [SOM_MATERIAL_WOOD]={"wood",60,4,90,200,10,SOM_FX_SHATTER,SOM_FX_SHATTER,0,SOM_ENV_BREAK_WOOD,
        {1,2,4,2,1,1,1,2},1u<<SOM_ELEMENT_DARK,
        {{64,48,16},{96,48,24},{150,110,70},{214,186,140}}},
    [SOM_MATERIAL_STONE]={"stone",200,8,220,0,20,SOM_FX_SHATTER,SOM_FX_SHATTER,1,SOM_ENV_BREAK_STONE,
        {0,0,2,0,0,0,0,0},(1u<<SOM_ELEMENT_FIRE)|(1u<<SOM_ELEMENT_DARK),
        {{56,56,64},{96,96,104},{144,140,136},{196,192,184}}},
    [SOM_MATERIAL_VEGETATION]={"vegetation",10,1,10,160,30,SOM_FX_SHATTER,SOM_FX_SHATTER,0,SOM_ENV_CUT_GRASS,
        {0,1,1,1,1,0,1,1},0,
        {{24,72,24},{40,112,40},{88,160,56},{160,208,96}}},
    [SOM_MATERIAL_CERAMIC]={"ceramic",120,1,60,0,0,SOM_FX_SHATTER,SOM_FX_SHATTER,1,SOM_ENV_BREAK_FRAGILE,
        {1,1,1,1,1,1,1,1},(1u<<SOM_ELEMENT_FIRE),
        {{120,56,32},{184,96,56},{224,160,112},{248,236,220}}},
    [SOM_MATERIAL_ICE]={"ice",90,2,70,0,40,SOM_FX_SHATTER,SOM_FX_SHATTER,0,SOM_ENV_BREAK_FRAGILE,
        {1,1,2,1,0,1,1,1},(1u<<SOM_ELEMENT_ICE),
        {{96,144,200},{152,196,232},{200,228,248},{248,252,255}}},
    [SOM_MATERIAL_METAL]={"metal",240,12,200,0,240,SOM_FX_SHATTER,SOM_FX_SHATTER,1,SOM_ENV_ACTIONS,
        {0,0,1,0,0,0,0,0},(1u<<SOM_ELEMENT_FIRE)|(1u<<SOM_ELEMENT_ICE),
        {{48,52,64},{104,112,128},{168,176,192},{240,244,252}}},
    [SOM_MATERIAL_GLASS]={"glass",80,1,40,0,0,SOM_FX_SHATTER,SOM_FX_SHATTER,1,SOM_ENV_BREAK_FRAGILE,
        {1,1,1,1,1,1,1,1},(1u<<SOM_ELEMENT_FIRE),
        {{136,176,184},{184,216,224},{224,240,244},{255,255,255}}},
    [SOM_MATERIAL_CLOTH]={"cloth",5,2,20,240,0,SOM_FX_SHATTER,SOM_FX_SHATTER,0,SOM_ENV_CUT_GRASS,
        {0,2,1,1,0,0,0,1},0,
        {{96,40,40},{152,72,64},{200,128,112},{236,200,184}}},
};

static inline const SomMaterialDef *som_material(unsigned m){
    return &som_materials[m<SOM_MATERIAL_COUNT?m:SOM_MATERIAL_NONE];
}

/* Damage one physical hit does: weapon type and attacker capabilities. */
static inline unsigned som_material_damage(unsigned m,unsigned weapon_type,unsigned caps){
    const SomMaterialDef *d=som_material(m);
    if(weapon_type>7u)return 0;
    unsigned dmg=d->weapon[weapon_type];
    if(d->favoured<SOM_ENV_ACTIONS&&(caps&SOM_ENV_BIT(d->favoured)))dmg*=2u;
    return dmg;
}

/* What an element would do (magic is not wired yet; the rules are here). */
static inline unsigned som_material_reaction(unsigned m,unsigned element){
    const SomMaterialDef *d=som_material(m);
    if(element>=SOM_ELEMENT_COUNT||(d->resist&(1u<<element)))return SOM_REACT_NONE;
    switch(element){
    case SOM_ELEMENT_FIRE:return d->flammability>=128u?SOM_REACT_IGNITE:m==SOM_MATERIAL_ICE?SOM_REACT_MELT:SOM_REACT_NONE;
    case SOM_ELEMENT_ICE:return m==SOM_MATERIAL_VEGETATION||m==SOM_MATERIAL_CLOTH||m==SOM_MATERIAL_WOOD?SOM_REACT_FREEZE:SOM_REACT_NONE;
    case SOM_ELEMENT_LIGHTNING:return d->conductivity>=128u?SOM_REACT_CONDUCT:SOM_REACT_NONE;
    case SOM_ELEMENT_LIGHT:return m==SOM_MATERIAL_GLASS||m==SOM_MATERIAL_ICE?SOM_REACT_GLOW:SOM_REACT_NONE;
    case SOM_ELEMENT_DARK:return SOM_REACT_SNUFF;     /* light sources (som_light.h) */
    default:return SOM_REACT_NONE;
    }
}
#endif
