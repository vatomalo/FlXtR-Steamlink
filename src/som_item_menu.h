#ifndef FLXTR_SOM_ITEM_MENU_H
#define FLXTR_SOM_ITEM_MENU_H
/* The pause menu's ITEMS page: the game's own bag at 7E:CC48, eleven places,
 * 0xFF empty, else the item in the low five bits and twice the count in the
 * high nibble. What cures is used here, on the hero chosen; the others (cup,
 * rope, drum, belt, mallet, barrel) are used by the game itself, through its
 * ring, unseen (som_pause_play.h). Pure. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define SOM_ITEM_PLACES 11u
#define SOM_ITEM_LINES 18u
enum { SOM_ITEM_NONE, SOM_ITEM_CLOSED, SOM_ITEM_USE };
enum { SOM_IT_CUP=5, SOM_IT_ROPE=6, SOM_IT_DRUM=7, SOM_IT_KINDS=11 };
typedef struct { int open;uint8_t row,who;char note[33]; } SomItemMenu;
typedef struct { uint8_t here;uint16_t hp,max_hp;uint8_t mp,max_mp; } SomItemHero;
static const char *const som_item_about[SOM_IT_KINDS]={"Gives 100 HP","Gives 250 HP","Gives all HP","Gives 50 MP","Cures poison",
    "Wakes a fallen hero","Out of a cave, to its mouth","Calls the dragon","A moogle, or no longer","Small, or big again","To hide in"};
static inline unsigned som_item_kind(uint8_t entry){return entry&0x1Fu;}
static inline unsigned som_item_many(uint8_t entry){return entry==0xFFu?0u:entry>>5;}
static inline unsigned som_item_rows(const uint8_t *bag){
    unsigned n=0;
    while(n<SOM_ITEM_PLACES&&bag[n]!=0xFFu)n++;                 /* the game closes the bag up: no gaps */
    return n;
}
/* May the rope or the drum be used where the party is? here: 7E:011F. */
static inline int som_item_allowed(unsigned kind,uint8_t here){
    return kind==SOM_IT_ROPE?(here&0x40u)!=0:kind==SOM_IT_DRUM?(here&0x80u)!=0:1;
}
static inline int som_item_press(SomItemMenu *m,uint16_t pressed,unsigned rows){
#define SOM_ITEM_BTN(n) (pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_##n))
    if(m->row>=rows)m->row=(uint8_t)(rows?rows-1u:0u);
    if(SOM_ITEM_BTN(A)){m->open=0;return SOM_ITEM_CLOSED;}
    if(pressed)m->note[0]=0;
    if(SOM_ITEM_BTN(X)||SOM_ITEM_BTN(RIGHT))m->who=(uint8_t)((m->who+1u)%3u);
    else if(SOM_ITEM_BTN(LEFT))m->who=(uint8_t)((m->who+2u)%3u);
    if(!rows)return SOM_ITEM_NONE;
    if(SOM_ITEM_BTN(UP))m->row=(uint8_t)((m->row+rows-1u)%rows);
    else if(SOM_ITEM_BTN(DOWN))m->row=(uint8_t)((m->row+1u)%rows);
    return SOM_ITEM_BTN(B)?SOM_ITEM_USE:SOM_ITEM_NONE;
#undef SOM_ITEM_BTN
}
static inline int som_item_line(const SomItemMenu *m,const uint8_t *bag,uint8_t here,const SomItemHero hero[3],const char *(*name)(unsigned),
                                unsigned line,char out[33]){
    static const char *const who[3]={"BOY","GIRL","SPRITE"};
    const unsigned rows=som_item_rows(bag);char wide[96];
    out[0]=0;
    if(line>=SOM_ITEM_LINES)return 0;
    if(!line)snprintf(wide,sizeof(wide),"B:use  X:who  A:close");
    else if(line==1u)snprintf(wide,sizeof(wide),rows?"":"  The bag is empty.");
    else if(line<2u+SOM_ITEM_PLACES){
        const unsigned r=line-2u;
        if(r>=rows)return 1;
        snprintf(wide,sizeof(wide),"%c%-20.20s x%u",r==m->row?'>':' ',name(som_item_kind(bag[r])),som_item_many(bag[r]));
    }else if(line==13u){
        const unsigned kind=m->row<rows?som_item_kind(bag[m->row]):SOM_IT_KINDS;
        if(m->note[0])snprintf(wide,sizeof(wide),"  %s",m->note);
        else snprintf(wide,sizeof(wide),"  %s%s",kind<SOM_IT_KINDS?som_item_about[kind]:"",som_item_allowed(kind,here)?"":". Not here");
    }else if(line>=15u){
        const unsigned w=line-15u;const SomItemHero *h=&hero[w];
        if(!h->here)return 1;
        snprintf(wide,sizeof(wide),"%c%-6s HP %3u/%-3u  MP %2u/%-2u",w==m->who?'>':' ',who[w],(unsigned)h->hp,(unsigned)h->max_hp,(unsigned)h->mp,(unsigned)h->max_mp);
    }else return 1;
    memcpy(out,wide,32);out[32]=0;
    return 1;
}
#endif
