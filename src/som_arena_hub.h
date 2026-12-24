#ifndef FLXTR_SOM_ARENA_HUB_H
#define FLXTR_SOM_ARENA_HUB_H
/* The arena village: who stands there and what they say. Pure rules and
 * words over the book of som_grand_arena.h; the live half is
 * som_arena_hub_play.h. The game's own box takes no digits, so numbers are
 * written out, and every text here fits its 96 characters. */
#include "som_grand_arena.h"

enum {HUB_REGISTRAR,HUB_MASTER,HUB_TRAINER,HUB_CLERK,HUB_MERCHANT,HUB_RIVAL,HUB_RIVAL2,HUB_FAN,HUB_ROLES};
static const char *const hub_role_names[HUB_ROLES]={"Matches","Tournaments","Practice","Records","Medal goods","Rival","Rival","Crowd"};

static inline const char *hub_word(unsigned n,char out[24]){
    static const char *const low[20]={"no","one","two","three","four","five","six","seven","eight","nine","ten","eleven","twelve","thirteen",
        "fourteen","fifteen","sixteen","seventeen","eighteen","nineteen"};
    static const char *const ten[10]={"","","twenty","thirty","forty","fifty","sixty","seventy","eighty","ninety"};
    if(n<20u)snprintf(out,24u,"%s",low[n]);
    else if(n<100u)snprintf(out,24u,"%s%s%s",ten[n/10u],n%10u?" ":"",n%10u?low[n%10u]:"");
    else snprintf(out,24u,"countless");
    return out;
}

/* ---- the medal goods ---- */
static const struct {const char *label,*name;uint8_t item,price;} hub_goods[SGA_GOODS]={
    {"Jam","Royal Jam",2,2},{"Walnut","A Faerie Walnut",3,3},{"Cup","A Cup of Wishes",5,3},{"Herb","A Medical Herb",4,1}};
static inline unsigned hub_purse(const SgaBook *b){return b->medals>b->spent?(unsigned)(b->medals-b->spent):0u;}
static inline unsigned hub_waiting(const SgaBook *b){unsigned n=0;for(unsigned k=0;k<SGA_GOODS;k++)n+=b->goods[k];return n;}
/* Medals are never lost from the record, only marked as spent; the goods
 * wait in the book until the party is home, where its own bag is back. */
static inline int hub_buy(SgaBook *b,unsigned k){
    if(k>=SGA_GOODS||hub_purse(b)<hub_goods[k].price||b->goods[k]>=99u)return 0;
    b->spent+=hub_goods[k].price;b->goods[k]++;return 1;
}

/* ---- the table of the best ---- */
/* Place 1 is the best: the number of fighters rated higher, plus one. */
static inline unsigned hub_place(const SgaBook *b,int rating){
    unsigned n=1;for(unsigned f=0;f<SGA_FIGHTERS;f++)n+=b->f[f].c.rating>rating;
    return n;
}
static inline unsigned hub_ranked(const SgaBook *b,unsigned place){      /* who holds place 0.. */
    for(unsigned f=0;f<SGA_FIGHTERS;f++){
        unsigned above=0;
        for(unsigned o=0;o<SGA_FIGHTERS;o++)above+=b->f[o].c.rating>b->f[f].c.rating||(b->f[o].c.rating==b->f[f].c.rating&&o<f);
        if(above==place)return f;
    }
    return 0;
}
static inline const char *hub_name(unsigned who){return who==SGA_PLAYER?"you":who<SGA_FIGHTERS?sga_fighters[who].name:"nobody";}
#define HUB_PAGES 5u
static inline void hub_record(const SgaBook *b,unsigned hero,unsigned page,char *out,size_t cap){
    char a[24],c[24],d[24];const SgaCareer *me=&b->hero[hero%SGA_HEROES];
    switch(page%HUB_PAGES){
        case 0:snprintf(out,cap,"The best now: %s, then %s, then %s.",hub_name(hub_ranked(b,0)),hub_name(hub_ranked(b,1)),hub_name(hub_ranked(b,2)));break;
        case 1:snprintf(out,cap,"You are %s, place %s. Won %s, lost %s.",sga_division[sga_div(me->rating)].name,hub_word(hub_place(b,me->rating),a),hub_word(me->wins,c),hub_word(me->losses,d));break;
        case 2:{
            if(b->cups||b->last_champion<SGA_FIGHTERS)snprintf(out,cap,"The last cup went to %s. You have won %s.",b->last_champion==SGA_PLAYER?"you":hub_name(b->last_champion),hub_word(b->cups,a));
            else snprintf(out,cap,"No cup has been fought yet. It could be yours.");
            break;}
        case 3:snprintf(out,cap,"Your longest stand is %s wave%s. Of bosses in a row, %s.",hub_word(b->survival,a),b->survival==1u?"":"s",hub_word(b->rush,c));break;
        default:snprintf(out,cap,"%s medal%s in all, %s left to spend.",hub_word((unsigned)b->medals,a),b->medals==1u?"":"s",hub_word(hub_purse(b),c));
    }
}
/* Where the running cup or league stands. */
static inline void hub_event(const SgaBook *b,char *out,size_t cap){
    static const char *const round[3]={"The first round","The semifinal","The final"};char a[24],c[24];
    const SgaEvent *e=&b->ev;
    if(!sga_event_open(b))snprintf(out,cap,"Nothing is running. Enter the cup, or a league of six?");
    else if(e->kind==SGA_EV_CUP)snprintf(out,cap,"%s of the cup is next. %s waits for you.",round[e->round<3u?e->round:2u],hub_name(sga_event_foe(e)));
    else snprintf(out,cap,"League round %s. You are in place %s. Next is %s.",hub_word(e->round+1u,a),hub_word(sga_league_place(e,sga_event_mine(e))+1u,c),hub_name(sga_event_foe(e)));
}

/* ---- who came to the village today ---- */
/* First who bears the greatest grudge, then who is nearest in rating. */
static inline void hub_rivals(const SgaBook *b,int rating,uint32_t seed,uint8_t out[2]){
    out[0]=out[1]=SGA_NOBODY;long best=0;
    for(unsigned f=0;f<SGA_FIGHTERS;f++){
        const long w=b->f[f].met?1000l*b->f[f].grudge+10l*b->f[f].beat_us+1l:0l;
        if(w>best){best=w;out[0]=(uint8_t)f;}
    }
    for(unsigned i=0;i<2u;i++)if(out[i]>=SGA_FIGHTERS)
        out[i]=(uint8_t)sga_pick(b,rating+(i?60:0),sga_mix(seed,i,7u),i?1u<<out[0]:0u,sga_all());
}
static inline const char *hub_crowd(const SgaBook *b,uint32_t roll){
    static const char *const talk[5]={"The clever ones watch what you do too often.","I saw a war lost with the banner in hand.",
        "In a tag battle, change before you fall.","They say the generals come here in disguise.","Survival! Nobody goes home before the last wave."};
    if(b->ev.kind==SGA_EV_CUP&&!b->ev.over&&(roll&1u))return "The cup is on! I have not slept.";
    if(b->hero[0].streak>=3||b->hero[1].streak>=3||b->hero[2].streak>=3)return "It is you! You cannot stop winning!";
    return talk[(roll>>1)%5u];
}
#endif
