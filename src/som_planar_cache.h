#ifndef SOM_PLANAR_CACHE_H
#define SOM_PLANAR_CACHE_H
#include <stdint.h>
#include <string.h>
/* Content-addressed SNES 4bpp row cache. Four live plane bytes are the
 * entire key, independent of tile address, DMA, map and savestate.
 * Store palette indices, not RGB, so palette animation remains live. */
static inline const uint8_t *som_planar_row(const uint8_t *p,unsigned flip){
    typedef struct {uint32_t key;uint8_t valid;uint8_t pixels[8];} Entry;
    static Entry cache[2][512];
    const uint32_t key=(uint32_t)p[0]|(uint32_t)p[1]<<8|
                       (uint32_t)p[16]<<16|(uint32_t)p[17]<<24;
    const uint32_t hash=key^(key>>9)^(key>>18)^(key>>27);
    Entry *e=&cache[!!flip][hash&511u];
    if(!e->valid||e->key!=key){
        e->key=key;e->valid=1;
        for(unsigned x=0;x<8;x++){
            const unsigned bit=flip?x:7u-x;
            e->pixels[x]=(uint8_t)(((key>>bit)&1u)|(((key>>(8u+bit))&1u)<<1)|
                (((key>>(16u+bit))&1u)<<2)|(((key>>(24u+bit))&1u)<<3));
        }
    }
    return e->pixels;
}
#endif
