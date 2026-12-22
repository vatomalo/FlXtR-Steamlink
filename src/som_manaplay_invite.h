#ifndef FLXTR_SOM_MANAPLAY_INVITE_H
#define FLXTR_SOM_MANAPLAY_INVITE_H
/* Town of Shadows invitations in the game's own dialogue box: small event
 * scripts written to free WRAM and run
 * by the game's event VM (som-decomp docs/cutscene-engine.md 6, 14).
 *
 *   Neko / a merchant: their talk starts with "Shop / Shadows Town / Leave";
 *     Shop continues with their own event (GOTO), so buying, selling and
 *     Neko's save are untouched.
 *   A villager, now and then, after their own talk: "Join us? No / Yes"
 *     (No first: the cursor starts on it).
 *
 * A menu is followed by one 2-byte command per answer (cancel first). The
 * Shadows answer is a single durable WAIT marker: the proxy sees the script pointer stop right
 * after it and opens the table once the talk is over. No event flag, no ROM
 * byte and no save byte changes. */
#include <stdint.h>
#include "som_arena.h"
#include "som_manaplay_ui.h"
#include "som_map_clone.h"   /* SOM_CLONE_NOOP: the game's empty event */

#define MP_INVITE_SCRIPT 0xFF30u        /* free WRAM (arena trips use 0xFFA0 at other times) */
#define MP_INVITE_CAP 0x70u

typedef struct {uint8_t bytes[MP_INVITE_CAP];unsigned len;uint16_t yes_at,rivalry_at;} MpInvite;

/* host: MP_HOST_*; event: the NPC's own talk event (hosts) or 0xFFFF (after a talk). */
static inline int mp_invite_build(MpInvite *v,unsigned host,const char *name,unsigned event){
    uint8_t *b=v->bytes;unsigned n=0;int ok=1;
    const unsigned cap=MP_INVITE_CAP;v->yes_at=v->rivalry_at=0;
#define MPB(...) do{const uint8_t x[]={__VA_ARGS__};ok&=som_arena_bytes(b,&n,cap,x,sizeof(x));}while(0)
#define MPT(s) (ok&=som_arena_text(b,&n,cap,s))
    char line[64];
    MPB(0x06,0x50);                                  /* FREEZE, text */
    if(event<0x800u){
        snprintf(line,sizeof(line),host==MP_HOST_NEKO?"Neko:Meow! Shop, or a game of Shadows?|":
                 "Welcome! Shop, or a game of Shadows?|");
        MPT(line);
        MPB(0x58,0x5A,0x01);MPT("Shop");
        MPB(0x5A,0x07);MPT("Shadows Town");
        MPB(0x5A,0x16);MPT("Leave");
        MPB(0x5B,0x51,0x00,                          /* cancel: close, end */
            (uint8_t)(0x10u|event>>8),(uint8_t)event,/* Shop: their own event */
            0x28,0x08);                              /* native Shadows only, durable marker */
        v->yes_at=(uint16_t)(MP_INVITE_SCRIPT+n);
        MPB(0x51,0x00);                              /* Leave */
        /* Rivalry is deliberately not a fall-through choice in this script.
         * A missed VM sample must never route Shadows to an overlay game. */
    }else{
        snprintf(line,sizeof(line),"%.7s:We play Shadows tonight. Join us?|",name&&name[0]?name:"Villager");
        MPT(line);
        /* "No" comes first so the cursor starts on it: pressing B through
         * a villager's talk must never leave the campaign by accident
         * (two A3 campaign checkpoints did, 2026-12-21). */
        /* Each answer runs its 2-byte command and then the bytes after it,
         * so No must not fall into Yes's marker: it jumps to the game's
         * empty event (SOM_CLONE_NOOP, a lone end opcode), as Shop jumps to
         * the trader's own event. Cancel (close) then falls into No. */
        MPB(0x58,0x5A,0x01);MPT("No");
        MPB(0x5A,0x06);MPT("Yes");
        MPB(0x5B,0x51,0x00,                          /* cancel: close, then No */
            (uint8_t)(0x10u|SOM_CLONE_NOOP>>8),(uint8_t)SOM_CLONE_NOOP,   /* No: end */
            0x28,0x08);                              /* Yes: durable marker */
        v->yes_at=(uint16_t)(MP_INVITE_SCRIPT+n);
        MPB(0x51,0x00);                              /* ... then close */
    }
#undef MPB
#undef MPT
    v->len=n;
    return ok;
}
/* Text the game's font can show: letters, digits, space and ./,'!?:- ;
 * anything else becomes a space (som_arena_text refuses it). */
static inline void mp_invite_clean(char *t){
    for(;*t;t++){
        const char c=*t;
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||c==' '||c=='|'||strchr("./,'!?:-",c))continue;
        *t=c==';'?',':' ';
    }
}
/* A talk menu: `prompt`, then up to 4 options on one line. The answer k
 * (0-based) stops the script pointer at stop[k] (each answer is a one-step
 * WAIT that falls through to the next, the last closes the box). */
typedef struct {MpInvite v;uint16_t stop[4];unsigned n;} MpMenuScript;
static inline int mp_menu_build(MpMenuScript *m,const char *prompt,const char *const *label,unsigned n){
    uint8_t *b=m->v.bytes;unsigned len=0;int ok=1;const unsigned cap=MP_INVITE_CAP;
    char text[100];
    if(n>4u)n=4u;
    snprintf(text,sizeof(text),"%.96s|",prompt);mp_invite_clean(text);
    {const uint8_t x[]={0x06,0x50};ok&=som_arena_bytes(b,&len,cap,x,2u);}
    ok&=som_arena_text(b,&len,cap,text);
    unsigned col=1;
    {const uint8_t x[]={0x58};ok&=som_arena_bytes(b,&len,cap,x,1u);}     /* menu */
    for(unsigned i=0;i<n;i++){
        const uint8_t x[]={0x5A,(uint8_t)col};                            /* cursor stop */
        ok&=som_arena_bytes(b,&len,cap,x,2u);
        snprintf(text,sizeof(text),"%s",label[i]);mp_invite_clean(text);
        ok&=som_arena_text(b,&len,cap,text);
        col+=(unsigned)strlen(text)+2u;
    }
    {const uint8_t x[]={0x5B,0x51,0x00};ok&=som_arena_bytes(b,&len,cap,x,3u);}
    for(unsigned i=0;i<n;i++){
        const uint8_t x[]={0x28,0x01};ok&=som_arena_bytes(b,&len,cap,x,2u);
        m->stop[i]=(uint16_t)(MP_INVITE_SCRIPT+len);
    }
    {const uint8_t x[]={0x51,0x00};ok&=som_arena_bytes(b,&len,cap,x,2u);}
    m->v.len=len;m->n=n;m->v.yes_at=m->v.rivalry_at=0;
    return ok;
}
/* Which answer the pointer shows (-1: none yet). */
static inline int mp_menu_answer(const uint8_t *ram,const MpMenuScript *m){
    if(!ram[0xD0]||ram[0xD3]!=0x7Eu)return -1;
    const unsigned at=ram[0xD1]|(unsigned)ram[0xD2]<<8;
    for(unsigned i=0;i<m->n;i++)if(at==m->stop[i])return (int)i;
    return -1;
}
/* A message in the text box, closed by a button (steps 0) or after `steps`
 * event steps (12 a second). The game wraps the lines itself. Its font has
 * no digits here: write numbers as words (mp_invite_clean drops digits). */
static inline int mp_note_build(MpInvite *v,const char *text,unsigned steps){
    uint8_t *b=v->bytes;unsigned len=0;int ok=1;const unsigned cap=MP_INVITE_CAP;
    char t[100];snprintf(t,sizeof(t),"%s",text);mp_invite_clean(t);
    {const uint8_t x[]={0x06,0x50};ok&=som_arena_bytes(b,&len,cap,x,2u);}
    ok&=som_arena_text(b,&len,cap,t);
    {const uint8_t x[]={0x28,(uint8_t)(steps>255u?255u:steps),0x51,0x00};ok&=som_arena_bytes(b,&len,cap,x,4u);}
    v->len=len;v->yes_at=v->rivalry_at=0;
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
static inline unsigned mp_invite_choice(const uint8_t *ram,const MpInvite *v){
    if(!ram[0xD0]||ram[0xD3]!=0x7Eu)return 0;
    const unsigned at=ram[0xD1]|(unsigned)ram[0xD2]<<8;
    if(v->yes_at&&at==v->yes_at)return 1;
    if(v->rivalry_at&&at==v->rivalry_at)return 2;
    return 0;
}
static inline int mp_invite_accepted(const uint8_t *ram,const MpInvite *v){return mp_invite_choice(ram,v)==1;}
#endif
