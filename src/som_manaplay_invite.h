#ifndef FLXTR_SOM_MANAPLAY_INVITE_H
#define FLXTR_SOM_MANAPLAY_INVITE_H
/* Town of Shadows invitations in the game's own dialogue box (as Watts'
 * arena does, som_arena.h): small event scripts written to free WRAM and run
 * by the game's event VM (som-decomp docs/cutscene-engine.md 6, 14).
 *
 *   Neko / a merchant: their talk starts with "Shop / Shadows / Leave";
 *     Shop continues with their own event (GOTO), so buying, selling and
 *     Neko's save are untouched.
 *   A villager, now and then, after their own talk: "Join us? Yes / No".
 *
 * A menu is followed by one 2-byte command per answer (cancel first). The
 * Shadows answer is WAIT 1 step: the proxy sees the script pointer stop right
 * after it and opens the table once the talk is over. No event flag, no ROM
 * byte and no save byte changes. */
#include <stdint.h>
#include "som_arena.h"
#include "som_manaplay_ui.h"

#define MP_INVITE_SCRIPT 0xFF30u        /* free WRAM (arena trips use 0xFFA0 at other times) */
#define MP_INVITE_CAP 0x70u

typedef struct {uint8_t bytes[MP_INVITE_CAP];unsigned len;uint16_t yes_at;} MpInvite;

/* host: MP_HOST_*; event: the NPC's own talk event (hosts) or 0xFFFF (after a talk). */
static inline int mp_invite_build(MpInvite *v,unsigned host,const char *name,unsigned event){
    uint8_t *b=v->bytes;unsigned n=0;int ok=1;
    const unsigned cap=MP_INVITE_CAP;
#define MPB(...) do{const uint8_t x[]={__VA_ARGS__};ok&=som_arena_bytes(b,&n,cap,x,sizeof(x));}while(0)
#define MPT(s) (ok&=som_arena_text(b,&n,cap,s))
    char line[64];
    MPB(0x06,0x50);                                  /* FREEZE, text */
    if(event<0x800u){
        snprintf(line,sizeof(line),host==MP_HOST_NEKO?"Neko:Meow! Shop, or a game of Shadows?|":
                 "Welcome! Shop, or a game of Shadows?|");
        MPT(line);
        MPB(0x58,0x5A,0x01);MPT("Shop");
        MPB(0x5A,0x07);MPT("Shadows");
        MPB(0x5A,0x10);MPT("Leave");
        MPB(0x5B,0x51,0x00,                          /* cancel: close, end */
            (uint8_t)(0x10u|event>>8),(uint8_t)event,/* Shop: their own event */
            0x28,0x01);                              /* Shadows: one step, then Leave */
        v->yes_at=(uint16_t)(MP_INVITE_SCRIPT+n);
        MPB(0x51,0x00);                              /* Leave */
    }else{
        snprintf(line,sizeof(line),"%.7s:We play Shadows tonight. Join us?|",name&&name[0]?name:"Villager");
        MPT(line);
        MPB(0x58,0x5A,0x01);MPT("Yes");
        MPB(0x5A,0x06);MPT("No");
        MPB(0x5B,0x51,0x00,0x28,0x01);               /* cancel; Yes: one step, then No */
        v->yes_at=(uint16_t)(MP_INVITE_SCRIPT+n);
        MPB(0x51,0x00);
    }
#undef MPB
#undef MPT
    v->len=n;
    return ok;
}
/* Turbo's pointer of an event (3 bytes at E0:6000 + 3*id) as a 24-bit SNES address, or 0. */
static inline uint32_t mp_event_pointer(const uint8_t *rom,size_t size,unsigned event){
    const size_t p=MP_TURBO_EVENTS+3u*(event&0x7FFu);
    if(!rom||p+3u>size||rom[p+2u]<0xC0u)return 0;
    return rom[p]|(uint32_t)rom[p+1u]<<8|(uint32_t)rom[p+2u]<<16;
}
/* Put the script in WRAM and point the VM at it. `fresh`: the talk was just
 * requested (VM still at the NPC's first byte); otherwise start from idle. */
static inline int mp_invite_run(uint8_t *ram,const MpInvite *v,uint32_t expect_at){
    if(expect_at){
        const uint32_t at=ram[0xD1]|(uint32_t)ram[0xD2]<<8|(uint32_t)ram[0xD3]<<16;
        if(ram[0xD0]!=1u||at!=expect_at)return 0;     /* the NPC's script already moved on */
    }else if(ram[0xD0]!=0||ram[0xE4]!=1||ram[0xE6]!=0x0F)return 0;
    memcpy(ram+MP_INVITE_SCRIPT,v->bytes,v->len);
    ram[0xD1]=(uint8_t)MP_INVITE_SCRIPT;ram[0xD2]=(uint8_t)(MP_INVITE_SCRIPT>>8);ram[0xD3]=0x7E;
    ram[0xD0]=1;
    return 1;
}
/* The player answered Shadows / Yes. */
static inline int mp_invite_accepted(const uint8_t *ram,const MpInvite *v){
    return ram[0xD0]&&ram[0xD3]==0x7Eu&&(ram[0xD1]|(unsigned)ram[0xD2]<<8)==v->yes_at;
}
#endif
