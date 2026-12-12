/* Monk Iron Fist (src/som_monk_rock.h) over the native cut gate
 * (src/som_env_interact.h). The real-ROM half is
 * tools/som_headless/scenarios/monk_rock_*.txt. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_monk_rock.h"

static uint8_t ram[0x20000];
static uint8_t *hero(unsigned who){return ram+0xE000u+0x200u*who;}
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}

/* A hero at (x, y) px on layer `layer`, fists out: weapon box 24 x 16,
 * 12 px ahead (right), 15 px up, as the real glove jab measures. */
static void place(unsigned who,unsigned x,unsigned y,unsigned type,int box){
    uint8_t *h=hero(who);
    memset(h,0,0x200);
    h[0]=1;h[0x10]=2;h[0x068]=(uint8_t)type;h[0x1E3]=(uint8_t)(type*9u+3u);h[0x1E4]=(uint8_t)type;
    put16(h+2,x);put16(h+4,y);
    if(box){h[0xC0]=12;h[0xC1]=(uint8_t)-15;h[0xC2]=24;h[0xC3]=16;}
}
/* Paint tile kind `kind` with ground code `code` over the 3 x 3 cells ahead. */
static void rock(unsigned layer,unsigned tx,unsigned ty,unsigned kind,unsigned code){
    for(unsigned dy=0;dy<3u;dy++)for(unsigned dx=0;dx<3u;dx++)
        ram[0x10000u+layer*0x4000u+(ty-1u+dy)*128u+tx+dx]=(uint8_t)kind;
    uint8_t *a=ram+0x1B800u+layer*0x400u+kind*4u;
    a[0]=0x13;a[1]=0x06;a[2]=(uint8_t)code;a[3]=0x5F;    /* solid, b3: replacement */
}
static void reset(void){memset(ram,0,sizeof(ram));put16(ram+0xC0,1024);put16(ram+0xC2,1024);}

int main(void){
    SomMonkRockAlias alias;
    /* $C1:D3AB, every nibble against every weapon type */
    for(unsigned t=0;t<8u;t++){
        assert(som_env_native_cuts(0xC2,t)==(t==2u));      /* rock: axe only */
        assert(som_env_native_cuts(0xC1,t)==(t==1u));      /* grass: sword only */
        assert(som_env_native_cuts(0xC8,t)==(t==1u||t==2u));
        assert(som_env_native_cuts(0xC9,t)==(t==3u||t==4u));
        assert(som_env_native_cuts(0xCA,t)==(t>=5u));
        assert(som_env_native_cuts(0xCB,t)==(t<3u));
        assert(som_env_native_cuts(0xC0,t)==(t==0u));
        assert(!som_env_native_cuts(0xCC,t)&&!som_env_native_cuts(0x13,t)&&!som_env_native_cuts(0xF8,t));
    }
    assert(som_env_native_weapon(SOM_ENV_BREAK_STONE)==2u&&som_env_native_weapon(SOM_ENV_CUT_GRASS)==1u);
    assert(som_env_native_weapon(SOM_ENV_IGNITE)==SOM_ENV_NO_WEAPON);

    /* 2. a Monk's fists over an axe rock: +0x068 reads axe for the frame */
    reset();place(0,200,410,0,1);rock(0,13,24,0x93,0xC2);
    static uint8_t before[0x20000];
    memcpy(before,ram,sizeof(ram));
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);
    assert(hero(0)[0x068]==2u);
    hero(0)[0x068]=2u;                                   /* the game's frame runs ... */
    ram[0x10000u+24u*128u+13u]=0x5F;                     /* ... and breaks the cell */
    assert(som_monk_rock_alias_end(ram,&alias)==1u);     /* reported broken */
    assert(hero(0)[0x068]==0u);                          /* 8. restored */
    ram[0x10000u+24u*128u+13u]=0x93;
    /* 7. nothing else of the hero or the map was touched (combo, damage, row) */
    assert(!memcmp(before,ram,sizeof(ram)));

    /* no change in the frame: not broken, still restored */
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);
    assert(som_monk_rock_alias_end(ram,&alias)==0u&&hero(0)[0x068]==0u);

    /* 1./10. the axe itself needs nothing from us, and keeps its type */
    place(0,200,410,2,1);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u&&hero(0)[0x068]==2u);
    som_monk_rock_alias_end(ram,&alias);
    /* a Monk holding another weapon is not "fists" */
    place(0,200,410,1,1);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u&&hero(0)[0x068]==1u);

    /* 4. a glove hero who is not a Monk */
    place(0,200,410,0,1);
    assert(som_monk_rock_alias_begin(ram,0u,&alias)==0u&&hero(0)[0x068]==0u);

    /* no live weapon box: the game does not probe, neither do we */
    place(0,200,410,0,0);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u);
    /* the box's width, not its offsets, says it is live (the game leaves
     * the offsets behind) */
    place(0,200,410,0,1);hero(0)[0xC2]=0;
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u);

    /* 5. other ground codes: grass (sword), spear/whip, plain solid, whip post */
    const uint8_t intact[]={0xC1,0xC9,0xCA,0xCC,0x00,0x13,0xF8,0x30};
    for(unsigned i=0;i<sizeof(intact);i++){
        reset();place(0,200,410,0,1);rock(0,13,24,0x93,intact[i]);
        assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u&&hero(0)[0x068]==0u);
    }
    /* bushes (sword and axe) are on the axe's list too */
    reset();place(0,200,410,0,1);rock(0,13,24,0x93,0xC8);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);som_monk_rock_alias_end(ram,&alias);
    /* never take a cut away: a glove-only C0 cell in the same box keeps the glove */
    ram[0x1B800u+0x94u*4u+2u]=0xC0;ram[0x10000u+25u*128u+13u]=0x94;
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u&&hero(0)[0x068]==0u);
    /* CB (glove/sword/axe) next to a rock: the axe keeps the CB cut, so on */
    ram[0x1B800u+0x94u*4u+2u]=0xCB;
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);som_monk_rock_alias_end(ram,&alias);

    /* the probe follows the hero's layer (+0x00B bit 7) */
    reset();place(0,200,410,0,1);hero(0)[0x0B]=0x80;rock(1,13,24,0x77,0xC2);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);som_monk_rock_alias_end(ram,&alias);
    hero(0)[0x0B]=0;                                     /* rock only on the other layer */
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u);

    /* facing left: the game stores the offset mirrored (box x negative) */
    reset();place(0,200,410,0,1);hero(0)[0x10]=0x82;hero(0)[0xC0]=(uint8_t)-12;rock(0,10,24,0x93,0xC2);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);som_monk_rock_alias_end(ram,&alias);
    /* a box past the map's left edge wraps to the right edge ($C0 extent) */
    reset();put16(ram+0xC0,640);place(0,4,410,0,1);hero(0)[0xC0]=(uint8_t)-12;rock(0,38,24,0x93,0xC2);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);som_monk_rock_alias_end(ram,&alias);

    /* 6. P1, P2, P3 each by their own slot and their own box */
    reset();
    place(0,200,410,0,1);place(1,600,410,0,1);place(2,200,810,0,1);
    rock(0,13,24,0x93,0xC2);                              /* only ahead of the boy and */
    rock(0,13,49,0x93,0xC2);                              /* of the sprite */
    assert(som_monk_rock_alias_begin(ram,0x6u,&alias)==1u);   /* girl + sprite Monks */
    assert(hero(0)[0x068]==0u&&hero(1)[0x068]==0u&&hero(2)[0x068]==2u);
    som_monk_rock_alias_end(ram,&alias);
    assert(hero(2)[0x068]==0u);
    assert(som_monk_rock_alias_begin(ram,0x7u,&alias)==2u);
    assert(hero(0)[0x068]==2u&&hero(1)[0x068]==0u&&hero(2)[0x068]==2u);
    som_monk_rock_alias_end(ram,&alias);
    assert(hero(0)[0x068]==0u&&hero(2)[0x068]==0u);
    hero(1)[0]=0;rock(0,38,24,0x93,0xC2);                 /* girl not in play */
    assert(som_monk_rock_alias_begin(ram,0x2u,&alias)==0u);

    /* 8. the game re-equips inside the frame: its new type stays */
    reset();place(0,200,410,0,1);rock(0,13,24,0x93,0xC2);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);
    hero(0)[0x1E3]=22;hero(0)[0x068]=2;                  /* the ring equipped the axe */
    som_monk_rock_alias_end(ram,&alias);
    assert(hero(0)[0x068]==2u);
    place(0,200,410,0,1);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);
    hero(0)[0x068]=1;                                    /* refreshed to the sword */
    som_monk_rock_alias_end(ram,&alias);
    assert(hero(0)[0x068]==1u);

    /* 9. a map load in the frame: restored, nothing carried to the next
     * frame (each frame starts from an empty record) */
    reset();place(0,200,410,0,1);rock(0,13,24,0x93,0xC2);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==1u);
    memset(ram+0x10000u,0,0x10000u);                     /* new map, box gone */
    hero(0)[0xC2]=0;
    som_monk_rock_alias_end(ram,&alias);
    assert(hero(0)[0x068]==0u);
    for(unsigned w=0;w<3u;w++)assert(!alias.hero[w]);
    assert(som_monk_rock_alias_begin(ram,1u,&alias)==0u&&hero(0)[0x068]==0u);
    som_monk_rock_alias_end(ram,&alias);
    som_monk_rock_alias_end(ram,&alias);                 /* twice is harmless */
    assert(hero(0)[0x068]==0u);
    assert(som_monk_rock_alias_end(NULL,NULL)==0u&&som_monk_rock_alias_begin(NULL,1u,&alias)==0u);

    /* The Adventurer (classless): grass (C1) cuts with whatever is in hand */
    {
        const uint32_t adv[3]={SOM_ADVENTURER_CAPS,0,0};
        static const unsigned held[]={0,2,3,4,5,6,7};          /* glove, axe, spear, whip, bow, boomerang, javelin */
        for(unsigned i=0;i<sizeof(held)/sizeof(held[0]);i++){
            reset();place(0,200,410,held[i],1);rock(0,13,24,0x40,0xC1);
            assert(som_env_alias_begin(ram,adv,&alias)==1u&&hero(0)[0x068]==1u);
            som_monk_rock_alias_end(ram,&alias);
            assert(hero(0)[0x068]==held[i]);
        }
        reset();place(0,200,410,1,1);rock(0,13,24,0x40,0xC1);   /* the sword cuts it already */
        assert(som_env_alias_begin(ram,adv,&alias)==0u&&hero(0)[0x068]==1u);
        reset();place(0,200,410,0,1);rock(0,13,24,0x93,0xC2);   /* no rock without the axe */
        assert(som_env_alias_begin(ram,adv,&alias)==0u&&hero(0)[0x068]==0u);
        reset();place(0,200,410,0,0);rock(0,13,24,0x40,0xC1);   /* no swing, no stand-in */
        assert(som_env_alias_begin(ram,adv,&alias)==0u);
        reset();place(0,200,410,3,1);rock(0,13,24,0x40,0xC1);   /* a spear cell (C9) in the box too: */
        ram[0x10000u+24u*128u+13u]=0x41;ram[0x1B800u+0x41u*4u+2u]=0xC9;   /* the sword would lose it */
        assert(som_env_alias_begin(ram,adv,&alias)==0u&&hero(0)[0x068]==3u);
        const uint32_t girl[3]={0,SOM_ADVENTURER_CAPS,0};       /* the girl's own swing, not the boy's */
        reset();place(1,200,410,0,1);rock(0,13,24,0x40,0xC1);
        assert(som_env_alias_begin(ram,girl,&alias)==1u&&hero(1)[0x068]==1u);
        som_monk_rock_alias_end(ram,&alias);assert(hero(1)[0x068]==0u);
    }

    puts("PASS: Iron Fist stands in the axe type only for a Monk's live fist box over an axe-only cell");
    puts("PASS: an Adventurer cuts grass with any weapon, nothing more");
    return 0;
}
