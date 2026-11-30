#include <assert.h>
#include "../src/som_combat_perception.h"
static uint8_t ram[0x20000];
static void put(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
int main(void){
    SomCombatPerception c={0};
    put(ram+0xE002,100);put(ram+0xE004,100);
    put(ram+0xE602,125);put(ram+0xE604,124);
    SomCombatPair p=som_combat_pair(&c,ram,0,0);
    assert(p.dx==25&&p.dy==24&&p.manhattan==49&&p.range_class==2);
    p=som_combat_pair(&c,ram,0,0);assert(c.hits==1&&c.misses==1);
    put(ram+0xE602,80);p=som_combat_pair(&c,ram,0,0);
    assert(p.dx==-20&&p.manhattan==44&&c.misses==2);
    put(ram+0xE004,124);p=som_combat_pair(&c,ram,0,0);
    assert(p.dy==0&&p.range_class==1&&c.misses==3);
    p=som_combat_pair(&c,ram,1,0);assert(p.dx==80&&p.dy==124&&c.misses==4);
    return 0;
}
