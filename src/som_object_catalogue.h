#ifndef FLXTR_SOM_OBJECT_CATALOGUE_H
#define FLXTR_SOM_OBJECT_CATALOGUE_H
/* What world objects are (Phase E, Ultima VII-style physical world).
 *
 * One immutable row per kind of object: material, capabilities, weight,
 * footprint, where its picture comes from and whether it is playable yet.
 * Instances (som_world_objects.h) only carry what changes. A new object
 * should need a row here, a picture and nothing else: every rule in
 * som_object_actions.h asks for capabilities, never for a kind by name.
 *
 * Art sources (measured on the Turbo ROM 2026-12-02, decoded from the
 * player's own ROM at run time, nothing stored or shipped):
 *   BARREL  the Barrel item's sprite, DC:7B00 (phase 1)
 *   CHEST   the treasure chest a defeated monster drops (object 0xEA,
 *           OAM tiles 0x68/0x6A/0x6C/0x6E palette 6): six plain 4bpp
 *           characters at D8:6540, 24 x 24 with the right column mirrored
 *   ICON    the game's own ring icon of a consumable: icon 157 + item id,
 *           3bpp at D2:8400 (96 bytes an icon, colour 7 clear), colours
 *           row 133 + item id of D2:C900 (5 BGR555 colours)
 *   PLACEHOLDER  no native picture exists: the game has no stone, crate or
 *           apple sprite (every menu icon and the plain object characters
 *           near the chest were checked). Drawn as a plain shape in the
 *           material's colours and named a placeholder wherever it shows.
 *
 * Status: PLAYABLE kinds spawn and work; PLANNED rows record the intended
 * capabilities of later waves and refuse to spawn ("not supported yet"),
 * so nothing pretends to work. */
#include <stdint.h>
#include "som_materials.h"

/* Capabilities (what can be done with it). */
enum {
    SOM_OBJ_MOVABLE        = 1u << 0,
    SOM_OBJ_DESTRUCTIBLE   = 1u << 1,
    SOM_OBJ_CONTAINER      = 1u << 2,
    SOM_OBJ_SURFACE        = 1u << 3,
    SOM_OBJ_CONSUMABLE     = 1u << 4,
    SOM_OBJ_FLAMMABLE      = 1u << 5,
    SOM_OBJ_LIGHTSOURCE    = 1u << 6,
    SOM_OBJ_EQUIPPABLE     = 1u << 7,
    SOM_OBJ_READABLE       = 1u << 8,
    SOM_OBJ_LOCKABLE       = 1u << 9,
    SOM_OBJ_SITTABLE       = 1u << 10,
    SOM_OBJ_SLEEPABLE      = 1u << 11,
    SOM_OBJ_CONDUCTIVE     = 1u << 12,
    SOM_OBJ_COOKABLE       = 1u << 13,
    SOM_OBJ_THROWABLE      = 1u << 14,
    SOM_OBJ_SOLID          = 1u << 15,
    SOM_OBJ_FILLABLE       = 1u << 16,
    SOM_OBJ_ACTIVATABLE    = 1u << 17,
    SOM_OBJ_CRAFTING       = 1u << 18,
    SOM_OBJ_OWNABLE        = 1u << 19,
    SOM_OBJ_STACKABLE      = 1u << 20,
    SOM_OBJ_EXTINGUISHABLE = 1u << 21,
    SOM_OBJ_LIDDED         = 1u << 22,   /* a container that must be opened first */
    SOM_OBJ_NATIVE_ITEM    = 1u << 23,   /* is one of the game's own consumables */
    SOM_OBJ_IGNITABLE      = 1u << 24    /* can be lit (SOM_OBJF_LIT) */
};

/* Light presets: light-giving objects and recognised features
 * (som_light.h units: radius in base px, colour 0-255 per channel). */
typedef enum {SOM_LIGHT_P_NONE,SOM_LIGHT_P_CANDLE,SOM_LIGHT_P_LANTERN,SOM_LIGHT_P_TORCH,
              SOM_LIGHT_P_FIREPLACE,SOM_LIGHT_P_FORGE,SOM_LIGHT_P_PRESETS} SomLightPreset;
typedef struct {int radius;uint8_t r,g,b,flicker;} SomLightPresetDef;
static const SomLightPresetDef som_light_presets[SOM_LIGHT_P_PRESETS]={
    {0,0,0,0,0},
    {34,240,180,100,3},          /* candle: small, warm */
    {56,230,190,120,2},          /* lantern: portable amber */
    {64,250,170,90,4},           /* torch */
    {90,255,160,80,5},           /* fireplace */
    {96,255,120,60,4}};          /* forge */

enum {SOM_ART_NONE,SOM_ART_BARREL,SOM_ART_CHEST,SOM_ART_ICON,SOM_ART_PLACEHOLDER};
enum {SOM_OBJ_PLANNED,SOM_OBJ_PLAYABLE};

/* Kinds. The first is the phase-1 barrel: saved files keep its number. */
enum {
    SOM_OBJ_KIND_BARREL,
    SOM_OBJ_KIND_CHEST,
    SOM_OBJ_KIND_ITEM,          /* a native consumable lying in the world */
    SOM_OBJ_KIND_STONE,
    SOM_OBJ_KIND_CRATE,
    SOM_OBJ_KIND_CANDLE,        /* placeholder art; gives light while lit */
    SOM_OBJ_KIND_LANTERN,       /* placeholder art; gives light while lit */
    /* World Awakens Wave C (2026-12-03): camp kinds, placeholder art */
    SOM_OBJ_KIND_TORCH,         /* gives light while lit */
    SOM_OBJ_KIND_CAMPFIRE,      /* solid, not movable; gives light while lit */
    SOM_OBJ_KIND_FIREWOOD,
    SOM_OBJ_KIND_BAG,           /* a small container */
    SOM_OBJ_PLAYABLE_KINDS,
    /* planned (later waves): definitions only. Never saved, so their
     * numbers may change; the playable numbers above never do. */
    SOM_OBJ_KIND_TABLE=SOM_OBJ_PLAYABLE_KINDS,
    SOM_OBJ_KIND_CHAIR,
    SOM_OBJ_KIND_CUP,
    SOM_OBJ_KIND_PLATE,
    SOM_OBJ_KIND_BUCKET,
    SOM_OBJ_KIND_APPLE,
    SOM_OBJ_KINDS
};

typedef struct {
    const char *name;
    uint8_t material;
    uint8_t art,status;
    uint8_t weight;                  /* 0-255; lifting needs strength >= weight */
    uint8_t capacity;                /* objects a container holds */
    int8_t foot_w,foot_up,foot_down; /* collision: x +-foot_w, y -foot_up..+foot_down */
    int8_t body_w,body_h;            /* hurt / pick box: x +-body_w, y -body_h..0 */
    uint8_t durability;              /* 0: the material's */
    uint32_t caps;
    uint8_t light;                   /* SomLightPreset while lit */
} SomObjDef;


static const SomObjDef som_obj_defs[SOM_OBJ_KINDS]={
    [SOM_OBJ_KIND_BARREL]={"barrel",SOM_MATERIAL_WOOD,SOM_ART_BARREL,SOM_OBJ_PLAYABLE,140,4,
        10,8,2,11,26,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_DESTRUCTIBLE|SOM_OBJ_CONTAINER|SOM_OBJ_FLAMMABLE|SOM_OBJ_SOLID|
        SOM_OBJ_THROWABLE|SOM_OBJ_OWNABLE,
        0},
    [SOM_OBJ_KIND_CHEST]={"chest",SOM_MATERIAL_WOOD,SOM_ART_CHEST,SOM_OBJ_PLAYABLE,180,6,
        11,8,2,12,20,6,
        SOM_OBJ_MOVABLE|SOM_OBJ_DESTRUCTIBLE|SOM_OBJ_CONTAINER|SOM_OBJ_LIDDED|SOM_OBJ_LOCKABLE|
        SOM_OBJ_FLAMMABLE|SOM_OBJ_SOLID|SOM_OBJ_OWNABLE,
        0},
    [SOM_OBJ_KIND_ITEM]={"item",SOM_MATERIAL_NONE,SOM_ART_ICON,SOM_OBJ_PLAYABLE,10,0,
        0,0,0,8,14,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_CONSUMABLE|SOM_OBJ_THROWABLE|SOM_OBJ_STACKABLE|SOM_OBJ_OWNABLE|
        SOM_OBJ_NATIVE_ITEM,
        0},
    [SOM_OBJ_KIND_STONE]={"stone",SOM_MATERIAL_STONE,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,60,0,
        5,4,2,6,10,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_THROWABLE|SOM_OBJ_DESTRUCTIBLE,
        0},
    [SOM_OBJ_KIND_CRATE]={"crate",SOM_MATERIAL_WOOD,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,120,4,
        10,8,2,11,20,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_DESTRUCTIBLE|SOM_OBJ_CONTAINER|SOM_OBJ_FLAMMABLE|SOM_OBJ_SOLID|
        SOM_OBJ_THROWABLE|SOM_OBJ_STACKABLE|SOM_OBJ_OWNABLE,
        0},
    /* planned: intended capabilities only (status PLANNED: they do not spawn) */
    [SOM_OBJ_KIND_TABLE]={"table",SOM_MATERIAL_WOOD,SOM_ART_NONE,SOM_OBJ_PLANNED,200,0,16,8,2,16,16,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_DESTRUCTIBLE|SOM_OBJ_SURFACE|SOM_OBJ_FLAMMABLE|SOM_OBJ_SOLID|SOM_OBJ_OWNABLE,
        0},
    [SOM_OBJ_KIND_CHAIR]={"chair",SOM_MATERIAL_WOOD,SOM_ART_NONE,SOM_OBJ_PLANNED,60,0,6,6,2,7,18,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_DESTRUCTIBLE|SOM_OBJ_SITTABLE|SOM_OBJ_THROWABLE|SOM_OBJ_FLAMMABLE|SOM_OBJ_SOLID,
        0},
    [SOM_OBJ_KIND_BAG]={"bag",SOM_MATERIAL_CLOTH,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,10,6,0,0,0,6,10,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_CONTAINER|SOM_OBJ_THROWABLE|SOM_OBJ_FLAMMABLE|SOM_OBJ_OWNABLE,
        0},
    [SOM_OBJ_KIND_CUP]={"cup",SOM_MATERIAL_CERAMIC,SOM_ART_NONE,SOM_OBJ_PLANNED,5,0,0,0,0,4,6,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_FILLABLE|SOM_OBJ_THROWABLE|SOM_OBJ_DESTRUCTIBLE,
        0},
    [SOM_OBJ_KIND_PLATE]={"plate",SOM_MATERIAL_CERAMIC,SOM_ART_NONE,SOM_OBJ_PLANNED,8,0,0,0,0,6,4,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_SURFACE|SOM_OBJ_THROWABLE|SOM_OBJ_DESTRUCTIBLE,
        0},
    [SOM_OBJ_KIND_TORCH]={"torch",SOM_MATERIAL_WOOD,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,15,0,0,0,0,4,16,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_LIGHTSOURCE|SOM_OBJ_FLAMMABLE|SOM_OBJ_EXTINGUISHABLE|SOM_OBJ_IGNITABLE|
        SOM_OBJ_THROWABLE,
        SOM_LIGHT_P_TORCH},
    [SOM_OBJ_KIND_LANTERN]={"lantern",SOM_MATERIAL_METAL,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,20,0,0,0,0,5,12,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_LIGHTSOURCE|SOM_OBJ_EXTINGUISHABLE|SOM_OBJ_IGNITABLE|SOM_OBJ_THROWABLE,
        SOM_LIGHT_P_LANTERN},
    [SOM_OBJ_KIND_CANDLE]={"candle",SOM_MATERIAL_CLOTH,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,3,0,0,0,0,3,8,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_LIGHTSOURCE|SOM_OBJ_IGNITABLE|SOM_OBJ_EXTINGUISHABLE|SOM_OBJ_THROWABLE,
        SOM_LIGHT_P_CANDLE},
    [SOM_OBJ_KIND_BUCKET]={"water bucket",SOM_MATERIAL_WOOD,SOM_ART_NONE,SOM_OBJ_PLANNED,40,0,0,0,0,6,10,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_FILLABLE|SOM_OBJ_THROWABLE,
        0},
    [SOM_OBJ_KIND_FIREWOOD]={"firewood",SOM_MATERIAL_WOOD,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,30,0,0,0,0,7,6,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_FLAMMABLE|SOM_OBJ_STACKABLE|SOM_OBJ_THROWABLE,
        0},
    [SOM_OBJ_KIND_CAMPFIRE]={"campfire",SOM_MATERIAL_WOOD,SOM_ART_PLACEHOLDER,SOM_OBJ_PLAYABLE,255,0,8,6,2,8,10,0,
        SOM_OBJ_LIGHTSOURCE|SOM_OBJ_EXTINGUISHABLE|SOM_OBJ_IGNITABLE|SOM_OBJ_CRAFTING|SOM_OBJ_SOLID,
        SOM_LIGHT_P_FIREPLACE},
    /* SoM has no apple: its food is the native consumables (KIND_ITEM). Kept
     * only so the catalogue says so instead of drawing a fake one. */
    [SOM_OBJ_KIND_APPLE]={"apple",SOM_MATERIAL_NONE,SOM_ART_NONE,SOM_OBJ_PLANNED,4,0,0,0,0,4,6,0,
        SOM_OBJ_MOVABLE|SOM_OBJ_CONSUMABLE|SOM_OBJ_THROWABLE,
        0},
};

static inline const SomObjDef *som_obj_def(unsigned kind){
    return &som_obj_defs[kind<SOM_OBJ_KINDS?kind:SOM_OBJ_KIND_BARREL];
}
static inline int som_obj_kind_playable(unsigned kind){
    return kind<SOM_OBJ_KINDS&&som_obj_defs[kind].status==SOM_OBJ_PLAYABLE;
}
/* Kind number of a name ("barrel", "chest", ...), or SOM_OBJ_KINDS. */
static inline unsigned som_obj_kind_named(const char *name){
    if(!name)return SOM_OBJ_KINDS;
    for(unsigned k=0;k<SOM_OBJ_KINDS;k++){
        const char *a=som_obj_defs[k].name,*b=name;
        while(*a&&*b&&(*a==*b||(*a==' '&&*b=='_'))){a++;b++;}
        if(!*a&&!*b)return k;
    }
    return SOM_OBJ_KINDS;
}

/* The game's consumables (Turbo's order: ring ids 0..10). */
#define SOM_NATIVE_ITEMS 11u
static const char *const som_native_item_names[SOM_NATIVE_ITEMS]={"Candy","Chocolate","Royal Jam",
    "Faerie Walnut","Medical Herb","Cup of Wishes","Magic Rope","Flammie Drum","Moogle Belt",
    "Midge Mallet","Barrel"};
static inline unsigned som_native_item_named(const char *name){
    if(!name)return SOM_NATIVE_ITEMS;
    for(unsigned i=0;i<SOM_NATIVE_ITEMS;i++){
        const char *a=som_native_item_names[i],*b=name;
        while(*a&&*b){
            char x=*a,y=*b;
            if(x>='A'&&x<='Z')x=(char)(x-'A'+'a');
            if(y>='A'&&y<='Z')y=(char)(y-'A'+'a');
            if(x==' ')x='_';
            if(y==' ')y='_';
            if(x!=y)break;
            a++;b++;
        }
        if(!*a&&!*b)return i;
    }
    return SOM_NATIVE_ITEMS;
}
#endif
