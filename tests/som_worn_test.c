/* The game's own equipment (src/som_worn.h): one piece, one wearer, and the
 * game's arithmetic, over a made-up ROM. The real ROM: equip_*.txt. */
#include <assert.h>
#include "../src/som_worn.h"
static uint8_t armour[64][10],level[3][99][8],weapon[72][12],habit[16];
static const uint8_t *rom(uint32_t a,size_t n){
    (void)n;
    if(a>=0xD03ED0u&&a<0xD03ED0u+640u)return armour[(a-0xD03ED0u)/10u];
    if(a>=0xD04210u&&a<0xD04210u+3u*0x318u)return level[(a-0xD04210u)/0x318u][(a-0xD04210u)%0x318u/8u];
    if(a>=0xD01000u&&a<0xD01000u+864u)return weapon[(a-0xD01000u)/12u];
    if(a>=0xC0473Fu&&a<0xC0474Fu)return &habit[a-0xC0473Fu];
    return NULL;
}
static const char *name(unsigned id){static char n[24];snprintf(n,sizeof(n),"A very long item name%u",id);return n;}
static uint8_t ram[0x10000];
static void piece(unsigned id,uint8_t f,uint8_t d,uint8_t e,uint8_t m,uint8_t me,uint8_t who,uint8_t el,uint16_t st){
    const uint8_t r[10]={(uint8_t)(0x40u|f),d,e,m,me,who,el,(uint8_t)st,(uint8_t)(st>>8),0};memcpy(armour[id],r,10);
}
/* every wearer in the bag is the hero who carries it, and nobody else */
static void agree(void){
    for(unsigned s=0;s<3u;s++)for(unsigned who=0;who<3u;who++){
        unsigned n=0,id=0;
        for(unsigned i=0;i<11u;i++){const uint8_t e=ram[som_worn_bags[s]+i];if(e!=0xFFu&&e>>6==who+1u){n++;id=e&0x3Fu;}}
        const uint8_t on=ram[0xE1E0u+0x200u*who+s];
        assert(n<=1u&&(n?on==id:!on||on==SOM_WORN_NOTHING));
    }
}
int main(void){
    for(unsigned w=0;w<3u;w++)for(unsigned l=0;l<99u;l++){uint8_t *r=level[w][l];r[0]=100;for(unsigned i=0;i<5u;i++)r[3u+i]=(uint8_t)(l+10u*i+w);}
    for(unsigned i=0;i<72u;i++){weapon[i][0]=(uint8_t)(i/9u);weapon[i][7]=75;weapon[i][8]=(uint8_t)(5u+i);}
    for(unsigned i=0;i<64u;i++)piece(i,0,0,0,0,0,0xE0,0,0);
    piece(5,0,10,23,10,17,0x60,2,0);                    /* the girl and the sprite */
    piece(9,8,26,23,26,17,0xE0,0,0x40);                 /* + agility */
    piece(45,16,4,15,7,37,0xE0,1,0x2000);               /* + strength */
    for(unsigned s=0;s<3u;s++){memset(ram+som_worn_bags[s],0xFF,11);ram[som_worn_bags[s]+11u]=0xFE;}
    for(unsigned w=0;w<3u;w++){uint8_t *h=ram+0xE000u+0x200u*w;h[0]=1;h[0x181]=20;h[0x1E8]=9;SomWornStats s;assert(som_worn_stats(ram,rom,w,&s));som_worn_put(ram,w,&s);}
    const SomWornStats bare=som_worn_have(ram,0);
    assert(bare.attribute[0]==20&&bare.attribute[1]==30&&bare.attack==34&&bare.hit==82&&bare.defence==40&&bare.ward==60&&bare.evade==7&&bare.immune==0x0800);
    ram[0xCC24]=5;ram[0xCC25]=9;ram[0xCC3C]=45;
    /* the boy: the hood, not the cap that does not fit; and off again, exactly as before */
    assert(som_worn_step(ram,rom,0,0,1)&&ram[0xE1E0]==9&&ram[0xCC25]==(9|0x40)&&ram[0xCC24]==5);agree();
    SomWornStats s=som_worn_have(ram,0);
    assert(s.attribute[1]==35&&s.defence==66&&s.ward==86&&s.evade==23+8&&s.immune==0x0840&&s.hit==83&&s.attack==34);
    assert(som_worn_step(ram,rom,0,2,1)&&ram[0xE1E2]==45&&som_worn_have(ram,0).attack==39&&som_worn_have(ram,0).element_swapped==2);agree();
    /* the girl: only the cap is free, the hood stays on the boy, his ring too */
    assert(!som_worn_wear(ram,rom,1,0,1)&&!som_worn_step(ram,rom,1,2,1));
    assert(som_worn_step(ram,rom,1,0,1)&&ram[0xE3E0]==5&&ram[0xCC24]==(5|0x80));agree();
    assert(som_worn_step(ram,rom,1,0,1)&&ram[0xE3E0]==SOM_WORN_NOTHING&&ram[0xCC24]==5);agree();
    assert(som_worn_step(ram,rom,0,0,1)&&som_worn_step(ram,rom,0,2,-1));agree();
    s=som_worn_have(ram,0);assert(!memcmp(&s,&bare,sizeof(s)));
    /* thrown away: gone from the hero and the bag, the rest moves up */
    assert(!som_worn_discard(ram,rom,0,0));
    assert(som_worn_step(ram,rom,1,0,1)&&som_worn_discard(ram,rom,1,0)&&ram[0xCC24]==9&&ram[0xCC25]==0xFF&&ram[0xCC2E]==0xFF);agree();
    /* at the limit nothing is lost by taking it on and off */
    ram[0xE181]=97;SomWornStats top;assert(som_worn_stats(ram,rom,0,&top));som_worn_put(ram,0,&top);
    for(unsigned i=0;i<10u;i++)assert(som_worn_step(ram,rom,0,0,1));
    s=som_worn_have(ram,0);assert(!memcmp(&s,&top,sizeof(s))&&top.attribute[2]==99);
    /* somebody who is not there, and damaged bytes, change nothing */
    ram[0xE400]=0;assert(!som_worn_step(ram,rom,2,0,1));ram[0xE400]=1;
    uint32_t r=1;
    for(unsigned i=0;i<200000u;i++){
        r=r*1103515245u+12345u;const unsigned v=r>>8;
        if(!(v%50u)){for(unsigned k=0;k<3u;k++)for(unsigned w=0;w<3u;w++)ram[0xE1E0u+0x200u*w+k]=0;
            for(unsigned k=0;k<33u;k++)ram[som_worn_bags[k/11u]+k%11u]=(uint8_t)((r>>(k%23u))%3u?0xFFu:(r>>(k%13u))&0x3Fu);}
        som_worn_step(ram,rom,v%3u,v/3u%3u,v&64u?1:-1);agree();
        if(!(i%16u)){SomWornPage p;som_worn_page(ram,rom,name,v%3u,(int)(v/9u%4u)-1,&p);
            for(unsigned k=0;k<SOM_WORN_NOTES;k++)assert(strlen(p.note[k])<=32u);
            for(unsigned k=0;k<3u;k++)assert(strlen(p.row[k])<=32u&&*p.row[k]);}
    }
    assert(ram[0xCC2F]==0xFE&&ram[0xCC3B]==0xFE&&ram[0xCC47]==0xFE);
    puts("PASS: the game's equipment, one wearer each");return 0;
}
