#include "../src/som_arena.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint8_t ram[0x20000];
int main(int argc,char **argv){
    uint8_t table[0x1000]={0};
    table[4*5]=0x69;table[4*5+1]=0x01;table[4*9]=0x69;table[4*9+1]=0x01;       /* 5 and 9 -> 361 */
    assert(som_arena_transition_to(table,361u,9u)==9&&som_arena_transition_to(table,361u,7u)==5);
    assert(som_arena_transition_to(table,300u,9u)==-1);
    ram[0xE4]=1;ram[0xE6]=0x0F;
    ram[0xCF00u+SOM_ARENA_FLAG]=SOM_ARENA_CAMP;ram[0xD0]=1;
    assert(!som_arena_take_mode(ram)&&ram[0xCF00u+SOM_ARENA_FLAG]==SOM_ARENA_CAMP);
    ram[0xD0]=0;ram[0x7D]=1;assert(!som_arena_take_mode(ram));
    ram[0x7D]=0;assert(som_arena_take_mode(ram)==SOM_ARENA_CAMP&&!ram[0xCF00u+SOM_ARENA_FLAG]);
    assert(som_arena_go(ram,0x2C2u,1)&&ram[0xD0]==1&&ram[0xD3]==0x7E);
    const uint8_t want[]={0x1A,0xC2,0};
    assert(ram[0xCF56]==5&&ram[0xCFCE]==1);
    som_arena_restore(ram);assert(ram[0xCF56]==0&&ram[0xCFCE]==0);
    ram[0xCF56]=0x23;ram[0xD0]=0;assert(som_arena_go(ram,0x2C2u,1)&&ram[0xCF56]==0x25);
    som_arena_restore(ram);som_arena_restore(ram);assert(ram[0xCF56]==0x23);ram[0xD0]=1;
    assert(!memcmp(ram+SOM_ARENA_SCRIPT,want,sizeof(want)));
    assert(!som_arena_go(ram,0x2C2u,1));                  /* an event runs */
    ram[0xD0]=0;assert(som_arena_go(ram,0xF7u,0)&&ram[SOM_ARENA_SCRIPT]==0x18);
    /* Fights */
    uint8_t records[29*0x54]={0};
    for(unsigned id=0;id<0x54u;id++)records[29u*id]=(uint8_t)id;
    for(unsigned roll=0;roll<50u;roll++){
        const unsigned id=som_arena_species(records,20u,roll);
        assert(id>=17u&&id<=23u);
    }
    assert(som_arena_wave_level(21u,1u)==14u&&som_arena_wave_level(21u,10u)==27u&&som_arena_wave_level(99u,10u)==0x40u);
    memset(ram+0xCF00,0,0x100);
    assert(som_arena_boss_pick(ram,7u)==0);                 /* the Mantis Ant only */
    ram[0xCF2C]=3;assert(som_arena_boss_pick(ram,1u)==3);
    som_arena_list(ram,1u,1,0x57u,16u,13u);
    assert(ram[0xC81D]==0x57&&ram[0xC81E]==0&&ram[0xC819]==0x0F&&ram[0xC81A]==0x90);
    uint8_t *a=ram+0xE000,*b=ram+0xE200;
    memset(a,0,0x400);a[2]=100;a[4]=100;b[2]=110;b[4]=100;
    a[0xC2]=20;a[0xC3]=20;a[0xC1]=0xF2;
    assert(!som_arena_hit(ram,0u,1u));a[0x1C]=0x20;assert(som_arena_hit(ram,0u,1u)==2);
    b[2]=180;assert(!som_arena_hit(ram,0u,1u));
    ram[0xD000]=1;ram[0xD002]=180;ram[0xD004]=86;assert(som_arena_hit(ram,0u,1u)==1&&ram[0xD007]==8);
    assert(!som_arena_hit(ram,0u,1u));                      /* spent */
    a[0x198]=62;b[0x1A5]=22;assert(som_arena_damage(a,b)==25u);
    b[0x1A5]=255;assert(som_arena_damage(a,b)==6u);
    for(unsigned k=0;k<3u;k++){ram[0xE184+0x200*k]=100;ram[0xE182+0x200*k]=0;ram[0xE183+0x200*k]=0;}
    assert(som_arena_all_down(ram));
    ram[0xE584]=0;ram[0xE585]=0;ram[0xE382]=1;assert(!som_arena_all_down(ram));
    ram[0xE382]=0;assert(som_arena_all_down(ram));
    ram[0xD0]=0x82;assert(som_arena_carry_home(ram,0xFCu)&&ram[0xD0]==1&&ram[0xE182]==1&&ram[0xE582]==0);
    const uint8_t home[]={0x39,0,0x90,0,0x39,0,0x91,0};
    assert(!memcmp(ram+SOM_ARENA_SCRIPT,home,sizeof(home))&&ram[SOM_ARENA_SCRIPT+30]==0x18&&ram[SOM_ARENA_SCRIPT+31]==0xFC);
    /* Another ROM is left alone. */
    uint8_t *rom=calloc(1,0x400000u);
    assert(rom&&!som_arena_patch(rom,0x400000u));
    for(size_t i=0;i<0x400000u;i++)assert(!rom[i]);
    for(unsigned i=0;i<sizeof(som_arena_events)/sizeof(som_arena_events[0]);i++)
        memcpy(rom+SOM_ARENA_POINTERS+3u*som_arena_events[i].event,
               som_arena_events[i].pointer,3u);
    {const uint8_t smith[]={0x06,0x03,0x2D,0x08,0x42,0x14,0x11,0x11,0xB3};
     const uint8_t gate[]={0x42,0x14,0x01,0x10,0x00,0x06};
     const uint8_t met[]={0x30,0x14,0x06};
     memcpy(rom+SOM_ARENA_BLOCK,smith,sizeof(smith));
     memcpy(rom+0x21A5D6u,gate,sizeof(gate));
     memcpy(rom+0x2115D7u,met,sizeof(met));memcpy(rom+0x21162Cu,met,sizeof(met));}
    assert(!som_arena_patch(rom,0x400000u));               /* event 744 is not known: 1B3 would not return */
    {const uint8_t p744[]={0x40,0x00,0xE0};memcpy(rom+SOM_ARENA_POINTERS+3u*0x744u,p744,3u);rom[0x200040u]=0x02;}
    assert(som_arena_patch(rom,0x400000u)&&!som_arena_patch(rom,0x400000u));
    {   /* the first word with Watts begins the village's story: flag 15 = 5 */
        const uint8_t *p=rom+SOM_ARENA_POINTERS+3u*0x1A9u;const size_t to=p[0]|p[1]<<8|(size_t)(p[2]&0x3Fu)<<16;
        const uint8_t start[]={0x30,0x15,0x05,0x02},call[]={0x42,0x15,0x04,0x21,0xA9};size_t i=to;
        while(i<SOM_ARENA_BLOCK_END&&memcmp(rom+i,start,4u))i++;
        assert(to>=SOM_ARENA_BLOCK&&i<SOM_ARENA_BLOCK_END&&!memcmp(rom+SOM_ARENA_BLOCK+6u,call,5u));
    }
    for(size_t i=SOM_ARENA_BLOCK;i+1u<SOM_ARENA_BLOCK_END;i++)   /* a choice past column 24 is off the box */
        if(rom[i]==0x5Au)assert(rom[i+1u]<=0x18u);
    if(argc>1){                                           /* the player's own ROM */
        FILE *f=fopen(argv[1],"rb");
        assert(f&&fread(rom,1,0x400000u,f)==0x400000u);
        fclose(f);
        assert(som_arena_patch(rom,0x400000u)&&!som_arena_patch(rom,0x400000u));
        assert(rom[0x21A5D9]==0x21&&rom[0x2115D9]==7&&rom[0x206000+3*0x378+2]==0xE1);
        puts("PASS: arena (ROM)");
    }
    free(rom);
    puts("PASS: arena");
    return 0;
}
