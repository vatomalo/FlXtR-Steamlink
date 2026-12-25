#ifndef FLXTR_SOM_RENDER_POLICY_H
#define FLXTR_SOM_RENDER_POLICY_H
/* One immutable-per-frame view of native game state drives every custom
 * renderer. State bytes below are the WRAM fields already consumed by the
 * runtime: E4/E6 mode, D0 event/dialogue, 7D ring state, 29 palette fade,
 * DC map, A170/1D00 choice prompts, and the native ring cursor fields. */
#include <stdint.h>
#include <string.h>

typedef enum {
    SOM_RENDER_TITLE=0, SOM_RENDER_TRANSITION, SOM_RENDER_RING,
    SOM_RENDER_NATIVE_MENU, SOM_RENDER_DIALOGUE, SOM_RENDER_CUTSCENE,
    SOM_RENDER_GAME_OVER, SOM_RENDER_EXPLORATION, SOM_RENDER_COMBAT,
    SOM_RENDER_CUSTOM_MENU, SOM_RENDER_CREATOR, SOM_RENDER_ALTERNATE
} SomRenderContext;
static const char *const som_render_context_names[]={
    "title","transition","ring","native menu","dialogue","cutscene",
    "game over","exploration","combat","custom menu","creator","alternate"};
enum {
    SOM_RV_CHARACTER=1u<<0, SOM_RV_HAIR_ARMOUR=1u<<1,
    SOM_RV_WEAPONS=1u<<2, SOM_RV_SUMMONS=1u<<3,
    SOM_RV_PROJECTILES=1u<<4, SOM_RV_ENVIRONMENT=1u<<5,
    SOM_RV_WORLD=1u<<6, SOM_RV_TARGETING=1u<<7,
    SOM_RV_COMBAT_UI=1u<<8, SOM_RV_ENEMY_LABELS=1u<<9,
    SOM_RV_CLASS_BARS=1u<<10, SOM_RV_BANTER=1u<<11,
    SOM_RV_PROMPTS=1u<<12, SOM_RV_DEBUG=1u<<13,
    SOM_RV_MENU_PREVIEW=1u<<14
};
#define SOM_RV_GAMEPLAY ((1u<<14)-1u)
typedef struct {
    SomRenderContext context;
    unsigned map, visible;
    unsigned valid:1, transition:1, native_menu:1, event:1,
             dialogue:1, cutscene:1, ring:1, combat:1, creator:1,
             custom_menu:1, party_alive:1;
} SomRenderPolicy;

static inline unsigned som_rp_u16(const uint8_t *p){return (unsigned)p[0]|((unsigned)p[1]<<8);}
static inline int som_rp_ring_open(const uint8_t *r){
    return r[0x7D]==1u&&!(r[0x1801]&0x80u)&&r[0x1812]==0u&&r[0x1809]!=0x55u;
}
static inline void som_render_policy_update(SomRenderPolicy *p,const uint8_t *r,
                                             int loaded,int turbo,int custom_menu,
                                             int creator,int alternate_mode,unsigned previous_map){
    memset(p,0,sizeof(*p));p->context=SOM_RENDER_TITLE;
    p->creator=creator!=0;p->custom_menu=custom_menu!=0;
    if(!loaded||!turbo||!r)return;
    p->valid=1;p->map=som_rp_u16(r+0xDC)&0x1FFu;
    p->transition=r[0xE4]!=1u||r[0xE6]!=0x0Fu||(r[0x29]&7u)==7u||p->map!=previous_map;
    p->event=r[0xD0]!=0;
    p->dialogue=(r[0xD0]&0x80u)!=0||r[0xA170]==0x5Au||r[0xA170]==0x5Fu||(r[0x1D00]&0x80u)!=0;
    p->cutscene=p->event&&!p->dialogue;
    p->ring=!p->transition&&som_rp_ring_open(r);
    /* 1801 and 1812 mean something only while the menu is up ($7D, which stays
     * 1 in Status, Equip and the rest). The opening uses 7E:1800 as
     * scratch and, skipped early, leaves it there: the whole session was
     * then played without a HUD (Steam Link, 2026-12-23). */
    p->native_menu=p->ring||p->event||(r[0x7D]==1u&&((r[0x1801]&0x80u)!=0||r[0x1812]!=0u));
    for(unsigned i=0;i<3u;i++)if(som_rp_u16(r+0xE182u+0x200u*i))p->party_alive=1;
    p->combat=0;
    for(unsigned i=0;i<3u&&!p->transition&&!p->native_menu;i++){
        const uint8_t *m=r+0xE600u+0x200u*i;
        if(m[0x180]<0x80u&&som_rp_u16(m+0x182)&&!(som_rp_u16(m+0x190)&0x8400u))p->combat=1;
    }
    if(p->creator)p->context=SOM_RENDER_CREATOR;
    else if(p->custom_menu)p->context=SOM_RENDER_CUSTOM_MENU;
    else if(p->transition)p->context=SOM_RENDER_TRANSITION;
    else if(!p->party_alive)p->context=SOM_RENDER_GAME_OVER;
    else if(p->dialogue)p->context=SOM_RENDER_DIALOGUE;
    else if(p->cutscene)p->context=SOM_RENDER_CUTSCENE;
    else if(p->ring)p->context=SOM_RENDER_RING;
    else if(p->native_menu)p->context=SOM_RENDER_NATIVE_MENU;
    else if(alternate_mode)p->context=SOM_RENDER_ALTERNATE;
    else p->context=p->combat?SOM_RENDER_COMBAT:SOM_RENDER_EXPLORATION;
    /* Native UI wins. During ordinary menus keep only the character layers
     * that are part of the native scene; sparse BG3/OAM masking composes them
     * safely. All other gameplay art is hidden until the menu closes. */
    if(p->context==SOM_RENDER_EXPLORATION||p->context==SOM_RENDER_COMBAT||
       p->context==SOM_RENDER_ALTERNATE)
        p->visible=SOM_RV_GAMEPLAY;
    else if(p->context==SOM_RENDER_CUSTOM_MENU||p->context==SOM_RENDER_CREATOR)
        p->visible=SOM_RV_MENU_PREVIEW|SOM_RV_DEBUG;
    else if((p->context==SOM_RENDER_RING||p->context==SOM_RENDER_NATIVE_MENU||
             p->context==SOM_RENDER_DIALOGUE)&&p->party_alive&&!p->transition)
        p->visible=SOM_RV_CHARACTER|SOM_RV_HAIR_ARMOUR|SOM_RV_CLASS_BARS;
}
/* $A170 and $1D00 tell a choice prompt, but the text engine also passes
 * through those values for a single frame when a field message opens or
 * closes, with no event running ($D0 clear). Believed at once, that hid the
 * whole HUD for one frame (2026-12-25, every few item and spell names in a
 * fight). Without an event they have to stay for SOM_RP_PROMPT_FRAMES. */
#define SOM_RP_PROMPT_FRAMES 3u
typedef struct { SomRenderPolicy last;unsigned held; } SomRenderSettle;
static inline void som_render_policy_settle(SomRenderPolicy *p,SomRenderSettle *s){
    if(p->context==SOM_RENDER_DIALOGUE&&!p->event){
        if(s->held<SOM_RP_PROMPT_FRAMES)s->held++;
        if(s->held<SOM_RP_PROMPT_FRAMES&&s->last.valid&&s->last.map==p->map&&!s->last.transition){*p=s->last;return;}
    }else s->held=0;
    s->last=*p;
}
static inline int som_render_policy_allows(const SomRenderPolicy *p,unsigned category){
    return p&&(p->visible&category)==category;
}
#endif
