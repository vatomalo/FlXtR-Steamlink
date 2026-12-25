#ifndef FLXTR_SOM_ANIM_ID_H
#define FLXTR_SOM_ANIM_ID_H
/* Which animation a hero is in, from the game's own record (som-decomp
 * docs/graphics.md 5 and hero-poses.md): +0x11 the animation's number, +0x1C
 * the state (0 ordinary, 0x20 swing, 0x80 charged attack, 0x30/0x40 a pose
 * played by an event or a hit), +0x10 the facing, +0x65 and +0x75 the script
 * tables in bank D1, +0x16 the script's address after the step now shown.
 *
 * The number alone is a tick ahead of the picture, and the frame number does
 * not say either: some steps (the cast) run a program with frames of its own.
 * So the address decides: in the numbered animation's script, that one; still
 * in the previous one's, that; in any other script of this hero, the one it
 * belongs to. Otherwise the family is unknown, and corrections for a family
 * do not apply: never to a guess. */
#include "som_anatomy.h"
#include "som_art_gen.h"
#define SOM_ANIM_UNKNOWN 255u
#define SOM_ANIM_POSES 0x36u
static const char *const som_anim_names[SOM_ANIM_FAMILY_COUNT]={"idle","walk","run","prepare","attack","recover","guard","parry",
    "dodge","hit","knockdown","cast","jump","technique","victory","scene"};
/* The 54 ordinary poses, by the pictures and movement measured for each. */
static const uint8_t som_anim_pose_family[SOM_ANIM_POSES]={
    /* 00 */ SOM_ANIM_IDLE,SOM_ANIM_WALK,SOM_ANIM_RUN,SOM_ANIM_IDLE,SOM_ANIM_IDLE,SOM_ANIM_VICTORY,SOM_ANIM_KNOCKDOWN,SOM_ANIM_KNOCKDOWN,
    /* 08 */ SOM_ANIM_IDLE,SOM_ANIM_WALK,SOM_ANIM_RUN,SOM_ANIM_WALK,SOM_ANIM_WALK,SOM_ANIM_KNOCKDOWN,SOM_ANIM_KNOCKDOWN,SOM_ANIM_KNOCKDOWN,
    /* 10 */ SOM_ANIM_KNOCKDOWN,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_HIT,SOM_ANIM_CAST,SOM_ANIM_JUMP,SOM_ANIM_IDLE,SOM_ANIM_SCENE,
    /* 18 */ SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_CAST,SOM_ANIM_SCENE,SOM_ANIM_JUMP,SOM_ANIM_SCENE,
    /* 20 */ SOM_ANIM_SCENE,SOM_ANIM_JUMP,SOM_ANIM_KNOCKDOWN,SOM_ANIM_SCENE,SOM_ANIM_CAST,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_SCENE,
    /* 28 */ SOM_ANIM_IDLE,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_KNOCKDOWN,SOM_ANIM_SCENE,SOM_ANIM_SCENE,SOM_ANIM_IDLE,
    /* 30 */ SOM_ANIM_SCENE,SOM_ANIM_IDLE,SOM_ANIM_IDLE,SOM_ANIM_IDLE,SOM_ANIM_WALK,SOM_ANIM_WALK};
/* The family an animation number and state stand for. */
static inline unsigned som_anim_family(unsigned state,unsigned code){
    if(state&&!(code&0x80u))return state&0x80u?SOM_ANIM_TECHNIQUE:SOM_ANIM_ATTACK;
    code&=0x7Fu;
    return code<SOM_ANIM_POSES?som_anim_pose_family[code]:SOM_ANIM_UNKNOWN;
}
/* A script: where its steps lie in bank D1 (a jump starts another piece). */
#define SOM_ANIM_PIECES 4u
typedef struct { uint32_t key;uint16_t from[SOM_ANIM_PIECES],to[SOM_ANIM_PIECES];uint8_t pieces,family; } SomAnimScript;
typedef struct {
    SomAnimScript now,before,other;
    unsigned looked;                      /* the address last searched for, and what was found */
    unsigned long exact,kept,found,unknown;
} SomAnimTrack;
static inline int som_anim_owns(const SomAnimScript *s,unsigned at){
    for(unsigned i=0;i<s->pieces;i++)if(at>s->from[i]&&at<=s->to[i])return 1;
    return 0;
}
static inline void som_anim_script_read(const uint8_t *rom,size_t size,uint32_t table,unsigned code,unsigned dir,SomAnimScript *out){
    SomArtRom g={rom,size,0};
    uint32_t p=som_art_w(&g,0xD1,table+(code*3u+dir)*2u);
    out->pieces=0;out->from[0]=(uint16_t)p;
    for(unsigned k=0;k<256u&&!g.bad;k++){          /* the steps as som_art_script walks them */
        const unsigned b=som_art_8(&g,som_art_off(0xD1,p));
        if(b==0xFFu||b==0xF1u){
            out->to[out->pieces]=(uint16_t)(p+1u);
            const uint32_t to=b==0xF1u?som_art_w(&g,0xD1,p+1u):0u;
            if(b==0xF1u)out->to[out->pieces]=(uint16_t)(p+3u);
            out->pieces++;
            if(to<=p||out->pieces>=SOM_ANIM_PIECES)return;
            p=to;out->from[out->pieces]=(uint16_t)p;continue;
        }
        p+=!(b&0x80u)?2u:b==0xF8u?4u:(b==0xF9u||(b>=0xF0u&&b<=0xF7u))?3u:1u;
    }
    if(out->pieces<SOM_ANIM_PIECES){out->to[out->pieces]=(uint16_t)p;out->pieces++;}
}
/* The family of the picture hero record o shows now. rom NULL: from the numbers alone. */
static inline unsigned som_anim_track(SomAnimTrack *t,const uint8_t *o,const uint8_t *rom,size_t size){
    const unsigned state=o[0x1C],code=o[0x11],dir=(o[0x10]&3u)>2u?2u:o[0x10]&3u,at=o[0x16]|(unsigned)o[0x17]<<8;
    const int swing=state&&!(code&0x80u);
    if(!rom)return som_anim_family(state,code);
    const unsigned attacks=o[0x65]|(unsigned)o[0x66]<<8,index=swing?code:code&0x7Fu;
    const uint32_t table=swing?attacks:SOM_ART_POSES;
    const uint32_t key=1u+((table&0xFFFFu)<<10|index<<2|dir)+(state&0x80u?0x40000000u:0u);
    if(t->now.key!=key){
        t->before=t->now;memset(&t->now,0,sizeof(t->now));
        t->now.key=key;t->now.family=(uint8_t)som_anim_family(state,code);
        som_anim_script_read(rom,size,table,index,dir,&t->now);
    }
    if(som_anim_owns(&t->now,at)){t->exact++;return t->now.family;}
    if(som_anim_owns(&t->before,at)){t->kept++;return t->before.family;}
    if(!som_anim_owns(&t->other,at)){              /* a script started without its number: look for it once */
        if(t->looked==at+1u){t->unknown++;return SOM_ANIM_UNKNOWN;}
        t->looked=at+1u;
        unsigned i=0;const unsigned n=(SOM_ANIM_POSES+40u)*3u;
        for(;i<n;i++){
            const int pose=i<SOM_ANIM_POSES*3u;const unsigned k=(pose?i:i-SOM_ANIM_POSES*3u)/3u;
            som_anim_script_read(rom,size,pose?SOM_ART_POSES:attacks,k,i%3u,&t->other);
            t->other.family=(uint8_t)(pose?som_anim_pose_family[k]:k<4u?SOM_ANIM_ATTACK:SOM_ANIM_TECHNIQUE);
            if(som_anim_owns(&t->other,at))break;
        }
        if(i==n){t->other.pieces=0;t->unknown++;return SOM_ANIM_UNKNOWN;}
    }
    t->found++;
    return t->other.family;
}
#endif
