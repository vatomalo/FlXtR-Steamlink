#ifndef FLXTR_SOM_WORN_H
#define FLXTR_SOM_WORN_H
/* The game's own helmets, armour and rings, as its ring menu keeps them.
 *
 * Three bags of eleven at 7E:CC24, CC30, CC3C: 0xFF empty, else the item's
 * number (helmets 1-20, armour 22-41, rings 43-62) with the wearer in the top
 * two bits: 0 nobody, 1 boy, 2 girl, 3 sprite. One piece has one wearer. The
 * hero carries the number at +0x1E0..1E2 (0 or 0x15 nothing). Records of ten
 * bytes at $D0:3ED0: attribute bonus, defence, evade, magic defence, magic
 * evade, who may wear it (0x80 >> hero), elements, statuses (2), unused.
 *
 * som_worn_rebuild is the game's own arithmetic after a change ($C0:4530,
 * read from som-decomp): level record, AI habits, armour, weapon, limits,
 * then attack, hit and the four defences. Pure: ROM through a function. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define SOM_WORN_SLOTS 3u
#define SOM_WORN_BAG 11u
#define SOM_WORN_NOTHING 0x15u                       /* what the game writes when it takes a piece off */
typedef const uint8_t *(*SomWornRom)(uint32_t snes,size_t length);
static const uint16_t som_worn_bags[SOM_WORN_SLOTS]={0xCC24u,0xCC30u,0xCC3Cu};
static const char *const som_worn_slot_names[SOM_WORN_SLOTS]={"HELMET","ARMOR","RING"};
static const char *const som_worn_attributes[5]={"Strength","Agility","Constitution","Intelligence","Wisdom"};

static inline uint8_t *som_worn_hero(uint8_t *ram,unsigned who){return ram+0xE000u+0x200u*(who%3u);}
static inline unsigned som_worn_id(uint8_t entry){return entry&0x3Fu;}
static inline unsigned som_worn_by(uint8_t entry){return entry>>6;}             /* 0 nobody, who + 1 */
static inline const uint8_t *som_worn_record(SomWornRom rom,unsigned id){return id<63u?rom(0xD03ED0u+10u*id,10u):NULL;}
static inline int som_worn_empty(uint8_t entry){return entry==0xFFu;}
/* Does the number belong in that bag? */
static inline int som_worn_in_slot(unsigned slot,unsigned id){return slot<SOM_WORN_SLOTS&&id>21u*slot&&id<21u*(slot+1u);}
static inline int som_worn_fits(SomWornRom rom,unsigned slot,uint8_t entry,unsigned who){
    if(som_worn_empty(entry)||!som_worn_in_slot(slot,som_worn_id(entry)))return 0;
    const uint8_t *r=som_worn_record(rom,som_worn_id(entry));
    return r&&(r[5]&(0x80u>>who));
}
/* The place in the bag of what hero who wears, or -1. */
static inline int som_worn_at(const uint8_t *ram,unsigned slot,unsigned who){
    const uint8_t *bag=ram+som_worn_bags[slot];
    for(unsigned i=0;i<SOM_WORN_BAG;i++)if(!som_worn_empty(bag[i])&&som_worn_by(bag[i])==who+1u)return (int)i;
    return -1;
}

typedef struct { uint8_t attribute[5],hit,attack,evade,ward_evade,element,element_swapped;uint16_t defence,ward,immune; } SomWornStats;
/* What the game would work out for this hero now. 0: a table could not be read. */
static inline int som_worn_stats(const uint8_t *ram,SomWornRom rom,unsigned who,SomWornStats *s){
    static const int8_t adjust[4]={0,1,5,-5};         /* $C0:4B79 */
    const uint8_t *h=ram+0xE000u+0x200u*who;
    memset(s,0,sizeof(*s));
    if(who>2u||h[0x181]>98u||h[0x1E8]>=72u)return 0;
    const uint8_t *level=rom(0xD04210u+0x318u*who+8u*h[0x181],8u),*weapon=rom(0xD01000u+12u*h[0x1E8],12u),*piece[3];
    for(unsigned k=0;k<3u;k++)if(!(piece[k]=som_worn_record(rom,h[0x1E0u+k])))return 0;
    if(!level||!weapon)return 0;
    uint8_t v[5];
    for(unsigned i=0;i<5u;i++)v[i]=level[3u+i];
    const unsigned pad=who==2u?4u:who+1u;
    if((ram[0xD9]&15u)!=pad&&(ram[0xDA]&15u)!=pad&&(ram[0xDB]&15u)!=pad){       /* the game plays this hero: his chosen habit */
        const uint8_t *habit=rom(0xC0473Fu+ram[0xCC7Au+who],1u);
        if(!habit)return 0;
        for(unsigned i=0;i<3u;i++){const unsigned b=habit[0]>>(2u*i)&3u;v[i]=(uint8_t)(v[i]+(b==3u?-1:(int)b));}
    }
    for(unsigned k=0;k<3u;k++)for(unsigned i=0;i<5u;i++)if(piece[k][0]&(0x10u>>i))v[i]=(uint8_t)(v[i]+5u);
    v[0]=(uint8_t)(v[0]+adjust[weapon[2]&3u]);
    for(unsigned i=1;i<5u;i++)v[i]=(uint8_t)(v[i]+adjust[weapon[1]>>(8u-2u*i)&3u]);
    if(h[0x190]&8u)v[1]=(uint8_t)(v[1]-(v[1]>>4));
    for(unsigned i=0;i<5u;i++)s->attribute[i]=v[i]=v[i]>99u?99u:v[i]<1u?1u:v[i];
    const unsigned hit=(v[1]>>2)+weapon[7];
    s->hit=(uint8_t)(hit>99u?99u:hit);
    s->attack=(uint8_t)(weapon[8]+v[0]);
    unsigned evade=v[1]>>2,ward_evade=v[4]>>2,defence=v[2],ward=v[4],element=0,immune=0x0800u;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *r=piece[k];
        defence+=r[1];evade+=r[2];ward+=r[3];ward_evade+=r[4];element|=r[6];immune|=r[7]|(unsigned)r[8]<<8;
    }
    evade&=255u;ward_evade&=255u;
    s->evade=(uint8_t)(evade>99u?99u:evade);s->ward_evade=(uint8_t)(ward_evade>99u?99u:ward_evade);
    s->defence=(uint16_t)(defence>999u?999u:defence);s->ward=(uint16_t)(ward>999u?999u:ward);
    s->element=(uint8_t)element;s->element_swapped=(uint8_t)(((element<<1&0x2Au)|(element>>1&0x15u))&0x3Fu);
    s->immune=(uint16_t)immune;
    return 1;
}
/* The same numbers as the hero has them now. */
static inline SomWornStats som_worn_have(const uint8_t *ram,unsigned who){
    const uint8_t *h=ram+0xE000u+0x200u*who;SomWornStats s;
    memset(&s,0,sizeof(s));
    memcpy(s.attribute,h+0x188,5);s.hit=h[0x197];s.attack=h[0x198];s.element_swapped=h[0x1A1];s.element=h[0x1A3];
    s.evade=h[0x1A4];s.defence=(uint16_t)(h[0x1A5]|h[0x1A6]<<8);s.ward_evade=h[0x1A7];s.ward=(uint16_t)(h[0x1A8]|h[0x1A9]<<8);
    s.immune=(uint16_t)(h[0x1AA]|h[0x1AB]<<8);
    return s;
}
static inline void som_worn_put(uint8_t *ram,unsigned who,const SomWornStats *s){
    uint8_t *h=som_worn_hero(ram,who);
    memcpy(h+0x188,s->attribute,5);h[0x197]=s->hit;h[0x198]=s->attack;
    h[0x1A0]=0;h[0x1A1]=s->element_swapped;h[0x1A2]=0;h[0x1A3]=s->element;
    h[0x1A4]=s->evade;h[0x1A5]=(uint8_t)s->defence;h[0x1A6]=(uint8_t)(s->defence>>8);
    h[0x1A7]=s->ward_evade;h[0x1A8]=(uint8_t)s->ward;h[0x1A9]=(uint8_t)(s->ward>>8);
    h[0x1AA]=(uint8_t)s->immune;h[0x1AB]=(uint8_t)(s->immune>>8);
}
/* Hero who puts on place `at` of the bag (-1: takes the piece off). A piece
 * somebody else wears stays with them. All or nothing. 1: changed. */
static inline int som_worn_wear(uint8_t *ram,SomWornRom rom,unsigned who,unsigned slot,int at){
    if(who>2u||slot>=SOM_WORN_SLOTS||at>=(int)SOM_WORN_BAG)return 0;
    uint8_t *bag=ram+som_worn_bags[slot],*h=som_worn_hero(ram,who);
    if(h[0]!=1u)return 0;
    if(at>=0&&(!som_worn_fits(rom,slot,bag[at],who)||som_worn_by(bag[at])))return 0;
    const int old=som_worn_at(ram,slot,who);
    if(at<0&&old<0)return 0;
    uint8_t *field=h+0x1E0u+slot;const uint8_t was=*field;
    *field=at<0?SOM_WORN_NOTHING:(uint8_t)som_worn_id(bag[at]);
    SomWornStats s;
    if(!som_worn_stats(ram,rom,who,&s)){*field=was;return 0;}
    for(unsigned i=0;i<SOM_WORN_BAG;i++)if(!som_worn_empty(bag[i])&&som_worn_by(bag[i])==who+1u)bag[i]&=0x3Fu;
    if(at>=0)bag[at]=(uint8_t)(bag[at]|(who+1u)<<6);
    som_worn_put(ram,who,&s);
    return 1;
}
/* The next piece nobody else wears; "nothing" is one of the steps. */
static inline int som_worn_step(uint8_t *ram,SomWornRom rom,unsigned who,unsigned slot,int dir){
    if(who>2u||slot>=SOM_WORN_SLOTS)return 0;
    const uint8_t *bag=ram+som_worn_bags[slot];
    int at=som_worn_at(ram,slot,who);
    for(unsigned n=0;n<SOM_WORN_BAG+1u;n++){
        at=dir<0?(at<0?(int)SOM_WORN_BAG-1:at-1):(at+1>=(int)SOM_WORN_BAG?-1:at+1);
        if(at<0||(!som_worn_by(bag[at])&&som_worn_fits(rom,slot,bag[at],who)))return som_worn_wear(ram,rom,who,slot,at);
    }
    return 0;
}

/* Throws the piece the hero wears away: off, and the bag closes up as the game's does. */
static inline int som_worn_discard(uint8_t *ram,SomWornRom rom,unsigned who,unsigned slot){
    if(who>2u||slot>=SOM_WORN_SLOTS)return 0;
    const int at=som_worn_at(ram,slot,who);
    if(at<0||!som_worn_wear(ram,rom,who,slot,-1))return 0;
    uint8_t *bag=ram+som_worn_bags[slot];
    memmove(bag+at,bag+at+1,SOM_WORN_BAG-1u-(unsigned)at);bag[SOM_WORN_BAG-1u]=0xFF;
    return 1;
}

/* ---- the equip menu's lines ---------------------------------------------------- */
#define SOM_WORN_NOTES 6u
typedef struct { char row[SOM_WORN_SLOTS][33],note[SOM_WORN_NOTES][33]; } SomWornPage;
typedef const char *(*SomWornName)(unsigned id);
static inline void som_worn_page(const uint8_t *ram,SomWornRom rom,SomWornName name,unsigned who,int chosen,SomWornPage *p){
    static const char *const names[3]={"BOY","GIRL","SPRITE"};
    char wide[128];
    memset(p,0,sizeof(*p));
    if(who>2u)return;
#define SOM_WORN_SAY(to,...) do{snprintf(wide,sizeof(wide),__VA_ARGS__);memcpy(to,wide,32);(to)[32]=0;}while(0)
    const int here=ram&&ram[0xE000u+0x200u*who]==1u;
    for(unsigned s=0;s<SOM_WORN_SLOTS;s++){
        const int at=here?som_worn_at(ram,s,who):-1;
        SOM_WORN_SAY(p->row[s],"%c%-7s %s",(int)s==chosen?'>':' ',som_worn_slot_names[s],at<0?"-":name(som_worn_id(ram[som_worn_bags[s]+(unsigned)at])));
    }
    if(chosen<0||chosen>=(int)SOM_WORN_SLOTS)return;
    if(!here){SOM_WORN_SAY(p->note[0],"  Not in the party now.");return;}
    const unsigned slot=(unsigned)chosen;const uint8_t *bag=ram+som_worn_bags[slot];
    const int at=som_worn_at(ram,slot,who);
    unsigned free=0,fits=0;int other=-1;
    for(unsigned i=0;i<SOM_WORN_BAG;i++){
        if(som_worn_empty(bag[i])||!som_worn_in_slot(slot,som_worn_id(bag[i])))continue;
        if(som_worn_by(bag[i])){if((int)i!=at&&other<0&&som_worn_fits(rom,slot,bag[i],who))other=(int)i;}
        else{free++;fits+=(unsigned)som_worn_fits(rom,slot,bag[i],who);}
    }
    if(at>=0){
        const uint8_t *r=som_worn_record(rom,som_worn_id(bag[at]));
        if(r){
            SOM_WORN_SAY(p->note[0],"  Defence %u  Magic %u",(unsigned)r[1],(unsigned)r[3]);
            SOM_WORN_SAY(p->note[1],"  Evade %u%%  Magic %u%%",(unsigned)r[2],(unsigned)r[4]);
            wide[0]=0;
            for(unsigned i=0;i<5u;i++)if(r[0]&(0x10u>>i)){const size_t n=strlen(wide);snprintf(wide+n,sizeof(wide)-n,"%s%s",n?" ":"  +5 ",som_worn_attributes[i]);}
            memcpy(p->note[2],wide,32);p->note[2][32]=0;
        }
    }
    SOM_WORN_SAY(p->note[3],fits?"  In the bag for this hero: %u":free?"  None in the bag fits.":"  The bag has none.",fits);
    if(other>=0)SOM_WORN_SAY(p->note[4],"  %s wears %s",names[(som_worn_by(bag[other])-1u)%3u],name(som_worn_id(bag[other])));
    const SomWornStats h=som_worn_have(ram,who);
    SOM_WORN_SAY(p->note[5]," Def %u Magic %u Atk %u",(unsigned)h.defence,(unsigned)h.ward,(unsigned)h.attack);
#undef SOM_WORN_SAY
}
#endif
