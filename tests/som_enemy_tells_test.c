#include <assert.h>
#include <stdio.h>
#include "../src/som_enemy_tells.h"

static SomTellView view(int attacking,unsigned gauge,int d){
    SomTellView v;memset(&v,0,sizeof(v));
    v.valid=1;v.attacking=attacking;v.free=!attacking;v.gauge=gauge;v.d=d;
    return v;
}
int main(void){
    SomTells t;som_tells_clear(&t);SomTellView v;
    /* far, or gauge not ready: nothing */
    v=view(0,0,80);assert(!som_tell_frame(&t,0,&v,1ul)&&!t.s[0].kind);
    v=view(0,5,20);assert(!som_tell_frame(&t,0,&v,2ul)&&!t.s[0].kind);
    /* ready and close: wind-up shown, swing held to its end */
    v=view(0,0,20);assert(som_tell_frame(&t,0,&v,3ul)==SOM_TELL_WINDUP);
    assert(t.s[0].kind==SOM_TELL_WINDUP_SHOWN&&t.s[0].windups==1u);
    assert(som_tell_frame(&t,0,&v,8ul)==5u);
    assert(!som_tell_frame(&t,0,&v,3ul+SOM_TELL_WINDUP)&&!t.s[0].kind);
    /* spent: no second wind-up on the same approach */
    assert(!som_tell_frame(&t,0,&v,20ul)&&!t.s[0].kind);
    /* the native swing comes, then ends: OPEN for its recovery */
    v=view(1,0,20);som_tell_frame(&t,0,&v,30ul);
    v=view(0,40,20);som_tell_frame(&t,0,&v,45ul);
    assert(t.s[0].kind==SOM_TELL_OPEN_SHOWN&&t.s[0].opens==1u);
    som_tell_frame(&t,0,&v,45ul+SOM_TELL_OPEN);assert(!t.s[0].kind);
    /* re-armed by its attack: the next ready swing gets its tell again */
    v=view(0,0,20);assert(som_tell_frame(&t,0,&v,100ul)==SOM_TELL_WINDUP);
    /* re-armed when the heroes step away */
    som_tells_clear(&t);
    v=view(0,0,20);som_tell_frame(&t,1,&v,1ul);som_tell_frame(&t,1,&v,20ul);
    v=view(0,0,70);som_tell_frame(&t,1,&v,21ul);
    v=view(0,0,20);assert(som_tell_frame(&t,1,&v,22ul)==SOM_TELL_WINDUP);
    /* ...or after SOM_TELL_REARM frames */
    som_tells_clear(&t);
    v=view(0,0,20);som_tell_frame(&t,2,&v,1ul);
    assert(!som_tell_frame(&t,2,&v,50ul));
    assert(som_tell_frame(&t,2,&v,1ul+SOM_TELL_REARM)==SOM_TELL_WINDUP);
    /* hurt (not free): no wind-up; invalid clears */
    som_tells_clear(&t);v=view(0,0,20);v.free=0;assert(!som_tell_frame(&t,0,&v,1ul));
    v.valid=0;som_tell_frame(&t,0,&v,2ul);assert(!t.s[0].kind&&!t.s[0].armed_out);
    puts("som_enemy_tells_test: ok");
    return 0;
}
