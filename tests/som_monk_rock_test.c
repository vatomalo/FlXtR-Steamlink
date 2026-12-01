#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_monk_rock.h"

static uint8_t ram[0x20000];
static uint8_t *hero(unsigned who){return ram+0xE000u+0x200u*who;}
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}

int main(void){
    uint8_t *h=hero(0);
    h[0]=1;h[0x10]=2;h[0x1C]=0x20;h[0x1E4]=0;
    put16(h+2,24);put16(h+4,24);
    ram[0x10000u+1u*128u+2u]=5;
    ram[0x1B800u+5u*4u+2u]=0xC2;
    SomMonkRockAlias alias;
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==2u);                    /* native axe-only C2 rock */
    som_monk_rock_alias_end(&alias);
    assert(h[0x1E4]==0u);

    ram[0x1B800u+5u*4u+2u]=0xC8;
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==2u);                    /* native cuttable signature */
    som_monk_rock_alias_end(&alias);
    ram[0x1B800u+5u*4u+2u]=0xC1;
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==2u);
    som_monk_rock_alias_end(&alias);
    ram[0x1B800u+5u*4u+2u]=0xC2;
    h[0x10]=1;                               /* facing away from the rock */
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==0u);
    h[0x10]=2;h[0x1C]=0;
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==0u);                    /* not during an active swing */
    som_monk_rock_alias_add(ram,1u,1,&alias);
    assert(h[0x1E4]==2u);                    /* same-frame native attack start */
    som_monk_rock_alias_end(&alias);
    assert(h[0x1E4]==0u);
    h[0x1C]=0x80;                            /* power swing is supported too */
    som_monk_rock_alias_begin(ram,0u,&alias);
    assert(h[0x1E4]==0u);                    /* non-Monk slots are unchanged */

    h[0x10]=1;h[0x0B]=0x80;h[0x1C]=0x20;
    ram[0x14000u+2u*128u+1u]=7;
    ram[0x1BC00u+7u*4u+2u]=0xC2;
    som_monk_rock_alias_begin(ram,1u,&alias);
    assert(h[0x1E4]==2u);                    /* uses the actor's current map layer */
    som_monk_rock_alias_end(&alias);
    assert(h[0x1E4]==0u);
    puts("PASS: Monk glove swing aliases axe only against native axe-only rock tiles");
    return 0;
}
