#ifndef FLXTR_SOM_ENV_INTERACT_H
#define FLXTR_SOM_ENV_INTERACT_H
/* Environmental attack capabilities: what an attack can do to the map.
 *
 * The first step of the interactive-world system. A class (or later an item,
 * a spell or an object) holds capability bits; each capability that the game
 * already performs natively names the native weapon type that performs it,
 * and the game itself does the work. No tile is ever written by us.
 *
 * The native mechanism (som-decomp, recovered sources, checked on the real
 * Turbo ROM with tools/som_headless/scenarios/monk_rock_*.txt):
 *
 * - Every frame, for each hero whose weapon box is non-empty (width byte
 *   +0x0C2 != 0), $C1:CE14 calls $C1:D293. That probe takes the weapon box
 *   centre (+0x0C0/+0x0C1, signed offsets from +0x002/+0x004) plus one corner
 *   of a 16 x 16 square picked by the main-loop phase $56 (0: -8,-8; 1: +8,-8;
 *   2: -8,+8; 3: none, the hero-step frame; 4: +8,+8), wraps it on the map
 *   extents $C0/$C2, and reads ground byte b2 of the cell's tile kind
 *   (7F:B800 / 7F:BC00 by layer, +0x00B bit 7).
 * - b2 = 0xCn is a cuttable cell. $C1:D3AB compares n with the hero's
 *   **+0x068**, the weapon type the equip refresh $C0:EA41 stores (not the
 *   row +0x1E3 or +0x1E4): n < 8 needs type == n, 8 sword or axe, 9 spear or
 *   whip, A bow and up, B glove/sword/axe. On a match $C1:D3F4 writes b3 (the
 *   replacement tile id) into the live cell, and $C1:D285 queues the debris
 *   and sound effect D8 + n (none for C1). Collision follows the new tile. The
 *   change lasts until the map is loaded again (docs/maps.md 7).
 * - Codes seen in the ROM's maps: C1 = grass (sword), C2 = rock (axe),
 *   C8 = bushes (sword and axe). There is no weapon-level or story check in
 *   the probe; story gates are separate events and are not touched.
 *
 * Pure functions over a WRAM image (7E at 0x00000, 7F at 0x10000). */
#include <stdint.h>

enum {
    SOM_ENV_CUT_GRASS,      /* native: sword */
    SOM_ENV_BREAK_STONE,    /* native: axe */
    SOM_ENV_BREAK_WOOD,     /* not native yet */
    SOM_ENV_IGNITE,         /* not native yet */
    SOM_ENV_MOVE_HEAVY,     /* not native yet */
    SOM_ENV_ACTIONS
};
#define SOM_ENV_BIT(a) (1u<<(a))
#define SOM_ENV_NO_WEAPON 0xFFu
#define SOM_ENV_GLOVE 0u

static const char *const som_env_action_names[SOM_ENV_ACTIONS]={
    "cut grass","break stone","break wood","ignite","move heavy"
};

/* The native weapon type that performs an action, or SOM_ENV_NO_WEAPON
 * when the game has no pathway for it (those capabilities do nothing yet). */
static inline unsigned som_env_native_weapon(unsigned action){
    return action==SOM_ENV_CUT_GRASS?1u:action==SOM_ENV_BREAK_STONE?2u:SOM_ENV_NO_WEAPON;
}

/* $C1:D3AB: does weapon type `type` (+0x068) change a cell with ground code
 * `code`? */
static inline int som_env_native_cuts(unsigned code,unsigned type){
    if((code&0xF0u)!=0xC0u)return 0;
    const unsigned n=code&0x0Fu;
    if(n<8u)return n==type;
    switch(n){
    case 0x8u:return type==1u||type==2u;
    case 0x9u:return type==3u||type==4u;
    case 0xAu:return type>=5u;
    case 0xBu:return type<3u;
    default:return 0;
    }
}

/* The cells $C1:D293 can probe for this hero's current weapon box: the four
 * corners (fewer when they share a cell). Returns the count; 0 when the box
 * is empty, which is exactly when the game does not probe. */
typedef struct {
    unsigned count;
    uint32_t cell[4];       /* WRAM offset of the live cell byte (7F bank) */
    uint8_t code[4];        /* b2 of its tile kind */
    uint8_t tile[4];        /* tile id in the cell now */
} SomEnvProbe;

static inline unsigned som_env_u16(const uint8_t *p){return (unsigned)p[0]|((unsigned)p[1]<<8);}

static inline unsigned som_env_wrap(unsigned pos,int offset,unsigned extent){
    int v=(int)pos+offset;
    if(extent){
        if(v<0)v+=(int)extent;
        else if((unsigned)v>=extent)v-=(int)extent;
    }
    return (unsigned)v&0xFFFFu;
}

static inline unsigned som_env_probe(const uint8_t *ram,const uint8_t *hero,SomEnvProbe *p){
    p->count=0;
    if(!ram||!hero||hero[0x0C2u]==0u)return 0;
    static const int8_t corner[4][2]={{-8,-8},{8,-8},{-8,8},{8,8}};
    const unsigned layer=(hero[0x00Bu]&0x80u)?1u:0u;
    const uint32_t tiles=0x10000u+layer*0x4000u,attrs=0x1B800u+layer*0x400u;
    const unsigned ext_x=som_env_u16(ram+0xC0u),ext_y=som_env_u16(ram+0xC2u);
    for(unsigned c=0;c<4u;c++){
        /* the corner is added to the offset byte in 8 bits, as the game does */
        const int ox=(int8_t)(uint8_t)(hero[0x0C0u]+(uint8_t)corner[c][0]);
        const int oy=(int8_t)(uint8_t)(hero[0x0C1u]+(uint8_t)corner[c][1]);
        const unsigned x=som_env_wrap(som_env_u16(hero+2u),ox,ext_x);
        const unsigned y=som_env_wrap(som_env_u16(hero+4u),oy,ext_y);
        const uint32_t cell=tiles+((y&0x0FF0u)<<3)+(x>>4);
        if(cell>=tiles+0x4000u)continue;
        int seen=0;
        for(unsigned i=0;i<p->count;i++)if(p->cell[i]==cell)seen=1;
        if(seen)continue;
        const unsigned tile=ram[cell];
        p->cell[p->count]=cell;
        p->tile[p->count]=(uint8_t)tile;
        p->code[p->count]=ram[attrs+tile*4u+2u];
        p->count++;
    }
    return p->count;
}

/* Which native weapon type should stand in for this hero's own (`own`, its
 * +0x068) so that its capabilities reach the probed cells? Only a stand-in
 * that adds a cut and takes none away: if any probed cell would be cut by
 * the hero's own type but not by the stand-in, there is none. Returns the
 * type, or SOM_ENV_NO_WEAPON. `action_out` (optional) gets the capability. */
static inline unsigned som_env_stand_in(const SomEnvProbe *p,unsigned own,unsigned caps,
                                        unsigned *action_out){
    for(unsigned a=0;a<SOM_ENV_ACTIONS;a++){
        if(!(caps&SOM_ENV_BIT(a)))continue;
        const unsigned w=som_env_native_weapon(a);
        if(w==SOM_ENV_NO_WEAPON||w==own)continue;
        int gains=0,loses=0;
        for(unsigned i=0;i<p->count;i++){
            const int mine=som_env_native_cuts(p->code[i],own),theirs=som_env_native_cuts(p->code[i],w);
            gains|=theirs&&!mine;
            loses|=mine&&!theirs;
        }
        if(gains&&!loses){
            if(action_out)*action_out=a;
            return w;
        }
    }
    return SOM_ENV_NO_WEAPON;
}
#endif
