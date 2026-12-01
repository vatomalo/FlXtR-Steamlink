#ifndef SOM_RENDER_BUDGET_H
#define SOM_RENDER_BUDGET_H
#include <stdint.h>
/* Measure work inside retro_run, not wall-clock gaps between frontend
 * callbacks (those include intentional vsync sleep). No simulation changes. */
typedef struct {
    unsigned tier,slow,fast;
    uint32_t ema_us;
} SomRenderBudget;
static inline void som_render_budget_sample(SomRenderBudget *b,uint64_t us){
    if(!us||us>250000u)return; /* pause, suspend, debugger */
    const uint32_t n=(uint32_t)us;
    b->ema_us=b->ema_us?(b->ema_us*7u+n+4u)/8u:n;
    if(b->ema_us>15800u){
        b->fast=0;
        if(++b->slow>=20u){if(b->tier<2u)b->tier++;b->slow=0;}
    }else if(b->ema_us<13500u){
        b->slow=0;
        if(++b->fast>=180u){if(b->tier)b->tier--;b->fast=0;}
    }else b->slow=b->fast=0;
}
#endif
