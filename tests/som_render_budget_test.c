#include <assert.h>
#include "../src/som_render_budget.h"
int main(void){
    SomRenderBudget b={0};
    for(unsigned i=0;i<19;i++)som_render_budget_sample(&b,18000);
    assert(b.tier==0);
    som_render_budget_sample(&b,18000);assert(b.tier==1);
    for(unsigned i=0;i<20;i++)som_render_budget_sample(&b,18000);
    assert(b.tier==2);
    som_render_budget_sample(&b,500000);assert(b.tier==2);
    for(unsigned i=0;i<100;i++)som_render_budget_sample(&b,12000);
    assert(b.tier==2);
    for(unsigned i=0;i<320;i++)som_render_budget_sample(&b,12000);
    assert(b.tier==0);
    return 0;
}
