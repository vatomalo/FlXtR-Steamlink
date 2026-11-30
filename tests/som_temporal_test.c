#include <assert.h>
#include "../src/som_temporal.h"
int main(void){
 SomTemporal t={0};
 assert(som_time_apply(&t,0,50,360,1,4,0));
 assert(som_time_apply(&t,0,0,90,2,4,0));
 assert(som_time_owned(&t,1)&&som_time_owned(&t,2));
 assert(som_time_speed(&t,0,4)==0);
 for(unsigned i=0;i<90;i++)som_time_tick(&t);
 assert(som_time_speed(&t,0,4)==50);
 assert(!som_time_owned(&t,2)&&som_time_owned(&t,1));
 assert(!som_time_apply(&t,0,0,90,2,4,0));
 som_time_clear_owner(&t,0,1,50);
 assert(som_time_speed(&t,0,4)==100);
 som_time_forget(&t,0);
 assert(som_time_apply(&t,0,0,90,2,5,1));
 for(unsigned i=0;i<20;i++)som_time_tick(&t);
 assert(som_time_speed(&t,0,5)==100);
 return 0;
}
