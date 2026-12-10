#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "../src/som_graphics_map.h"

static uint8_t ram[0x20000];

static void put_word(unsigned address,unsigned value){
    ram[address]=(uint8_t)value;
    ram[address+1]=(uint8_t)(value>>8);
}

static void tile(unsigned row,unsigned column,uint8_t id,uint8_t terrain,
                 uint8_t priority,uint8_t detail){
    ram[0x10000u+row*128u+column]=id;
    uint8_t *attrs=ram+0x1B800u+id*4u;
    attrs[0]=terrain;
    attrs[1]=priority;
    attrs[2]=detail;
}

static void expect_clear(const SomGraphicsMap *map){
    assert(!map->x&&!map->y);
    for(unsigned row=0;row<SOM_GRAPHICS_MAP_ROWS;row++)
        for(unsigned column=0;column<SOM_GRAPHICS_MAP_COLUMNS;column++)
            assert(!map->height[row][column]);
}

int main(void){
    SomGraphicsMap map;
    ram[0x29]=9;
    ram[0xE4]=1;
    ram[0xE6]=15;
    ram[0xE200]=1;
    ram[0x4D]=0xBE;
    put_word(0xC0,1024);
    put_word(0xC2,1024);
    put_word(0xE202,523);
    put_word(0xE204,560);
    put_word(0xE220,(uint16_t)-8);
    put_word(0xE222,15);
    put_word(0xA8,19);
    put_word(0xAA,33);

    tile(34,33,1,3,6,0);       /* solid scenery without a height cue */
    tile(34,34,2,5,0,0);       /* deck */
    tile(34,35,3,0,7,0x23);    /* ramp */
    tile(34,36,4,1,7,0);       /* floor class 1 */
    tile(34,37,5,2,7,0);       /* floor class 2 */
    tile(34,38,6,0x0B,6,0);    /* layer switch */
    tile(34,39,0xBE,3,6,0);    /* event */
    tile(34,40,7,3,0x16,0);    /* return door */
    tile(34,41,8,3,0,0);       /* solid tile without verified foreground priority */
    tile(48,49,9,6,0,0);       /* far edge of the viewport */

    assert(som_graphics_map_read(&map,ram,1));
    assert(map.x==-19&&map.y==-17);
    assert(map.x+SOM_GRAPHICS_MAP_COLUMNS*16>=256&&map.y+SOM_GRAPHICS_MAP_ROWS*16>=239);
    assert(!map.height[1][1]&&map.height[1][2]==6&&map.height[1][3]==3);
    for(unsigned column=4;column<=9;column++)assert(!map.height[1][column]);
    assert(map.height[15][17]==6);

    ram[0xAA]++;
    assert(!som_graphics_map_read(&map,ram,1));
    expect_clear(&map);
    ram[0xAA]--;
    ram[0xE20B]=0x80;
    assert(!som_graphics_map_read(&map,ram,1));
    expect_clear(&map);
    ram[0xE20B]=0;
    ram[0x29]=7;
    assert(!som_graphics_map_read(&map,ram,1));
    expect_clear(&map);
    ram[0x29]=9;
    put_word(0xE222,1);
    put_word(0xAA,47);
    assert(som_graphics_map_read(&map,ram,1));
    assert(map.y==-31&&map.y+SOM_GRAPHICS_MAP_ROWS*16>=239);
    put_word(0xE222,15);
    put_word(0xAA,33);
    memset(ram+0x10000u,0,0x4000u);
    assert(!som_graphics_map_read(&map,ram,1));
    expect_clear(&map);

    puts("SOM graphics map tests passed");
    return 0;
}
