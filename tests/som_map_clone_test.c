#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/som_map_clone.h"
#include "../src/som_progress.h"

int main(void){
    const char *path=getenv("SOM_ROM_PATH");
    if(!path){puts("map clone ROM check skipped (set SOM_ROM_PATH)");return 0;}
    FILE *file=fopen(path,"rb");
    assert(file);
    assert(!fseek(file,0,SEEK_END));
    const long bytes=ftell(file);
    assert(bytes==4194304);
    rewind(file);
    uint8_t *original=malloc((size_t)bytes),*patched=malloc((size_t)bytes);
    assert(original&&patched&&fread(original,1,(size_t)bytes,file)==(size_t)bytes);
    fclose(file);
    assert(som_prog_hash(original,(size_t)bytes)==UINT64_C(0xcc00d32443fbf85a));
    memcpy(patched,original,(size_t)bytes);
    const SomCloneMap *map=&som_clone_maps[0];
    assert(som_clone_add_mountain_guide(patched,(size_t)bytes));
    assert(som_clone_patch(patched,(size_t)bytes,map));

    const unsigned tables[]={SOM_CLONE_HEADER_TABLE,SOM_CLONE_PIECE_TABLE,SOM_CLONE_EVENT_TABLE};
    for(unsigned t=0;t<3u;t++){
        const unsigned base=tables[t];
        for(unsigned id=0;id<512u;id++){
            if(id==map->id||id==map->id+1u)continue;
            const unsigned before=som_clone_word(original+base+id*2u);
            unsigned after=before;
            if(t==0u&&before>=SOM_GUIDE_DATA_START&&before<=SOM_GUIDE_DATA_END)after+=8u;
            assert(after==som_clone_word(patched+base+id*2u));
        }
    }
    for(unsigned n=0;n<0x400u;n++){
        const uint8_t *before=original+SOM_CLONE_TRANSITIONS+4u*n;
        const uint8_t *after=patched+SOM_CLONE_TRANSITIONS+4u*n;
        if(n==SOM_GUIDE_TRANSITION){
            assert(som_clone_word(after)==(497u|(25u<<9)));
            assert(after[2]==(63u<<1)&&after[3]==0);
        }else assert(!memcmp(before,after,4u));
    }
    assert(!memcmp(original+SOM_CLONE_BANK+0xae90,
                   patched+SOM_CLONE_BANK+0xae90,32u));
    assert(!memcmp(original+SOM_CLONE_BANK+SOM_GUIDE_DATA_START,
                   patched+SOM_CLONE_BANK+SOM_GUIDE_DATA_START+8u,
                   SOM_GUIDE_DATA_END-SOM_GUIDE_DATA_START));
    assert(!memcmp(patched+SOM_CLONE_BANK+SOM_GUIDE_DATA_START,
                   som_mountain_guide_object,8u));
    assert(som_clone_word(patched+SOM_CLONE_HEADER_TABLE+2u*129u)==0xaeb8u);
    assert(som_clone_word(patched+SOM_CLONE_BANK+SOM_GUIDE_DATA_START+6u)==SOM_GUIDE_EVENT);
    assert(patched[SOM_CLONE_BANK+SOM_GUIDE_DATA_START+5u]==0xbbu);
    assert(patched[SOM_CLONE_BANK+SOM_GUIDE_DATA_START+2u]==42u); /* reachable eastern shoreline */
    assert(patched[SOM_CLONE_BANK+SOM_GUIDE_DATA_START+3u]==40u);
    assert(som_clone_word(patched+SOM_GUIDE_EVENT_BANK+2u*(SOM_GUIDE_EVENT&0x3ffu))==SOM_GUIDE_EVENT_START);
    assert(som_clone_word(patched+SOM_GUIDE_EVENT_BANK+2u*((SOM_GUIDE_EVENT+1u)&0x3ffu))==SOM_GUIDE_EVENT_NEXT+2u);
    assert(patched[SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START]==0x1bu);
    assert(patched[SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START+1u]==(uint8_t)SOM_GUIDE_TRANSITION);
    assert(patched[SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START+2u]==0x00u);
    for(unsigned n=0;n<2u;n++)assert(
        som_clone_word(patched+SOM_CLONE_PIECE_TABLE+(map->id+n)*2u)==
        som_clone_word(original+SOM_CLONE_PIECE_TABLE+(map->template_id+n)*2u));
    const unsigned header_end=som_clone_word(patched+SOM_CLONE_HEADER_TABLE+(map->id+1u)*2u);
    assert(header_end==map->header_start+8u+8u*map->object_count);
    assert(map->object_count==2u);
    assert(!memcmp(patched+SOM_CLONE_BANK+map->header_start+8u,
                   som_monastery_objects,sizeof(som_monastery_objects)));
    for(unsigned n=0;n<map->object_count;n++){
        const uint8_t *obj=patched+SOM_CLONE_BANK+map->header_start+8u+8u*n;
        assert(obj[5]==0xecu);                 /* native stone-statue actor */
        assert((obj[6]|((unsigned)obj[7]<<8))==0x7dfu); /* inert interaction */
    }
    const unsigned end=som_clone_word(patched+SOM_CLONE_EVENT_TABLE+(map->id+1u)*2u);
    for(unsigned off=map->event_start;off<end;off+=2u)
        assert(som_clone_word(patched+SOM_CLONE_BANK+off)==SOM_CLONE_NOOP);
    for(unsigned off=0;off<(unsigned)bytes;off++){
        if(off>=(unsigned)SOM_CLONE_BANK+map->header_start&&off<SOM_CLONE_BANK+header_end)continue;
        if(off>=(unsigned)SOM_CLONE_BANK+map->event_start&&off<SOM_CLONE_BANK+end)continue;
        if(off>=SOM_CLONE_BANK+SOM_GUIDE_DATA_START&&off<SOM_CLONE_BANK+SOM_GUIDE_DATA_START+8u)continue;
        if(off>=SOM_CLONE_BANK+SOM_GUIDE_DATA_START+8u&&off<SOM_CLONE_BANK+SOM_GUIDE_DATA_END+8u){
            assert(patched[off]==original[off-8u]);continue;
        }
        if(off>=SOM_CLONE_BANK+SOM_GUIDE_DATA_START&&off<SOM_CLONE_BANK+SOM_GUIDE_DATA_END){
            assert(patched[off]==original[off]);continue;
        }
        if(off>=SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START&&
           off<SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START+3u){
            const uint8_t expected[]={0x1b,(uint8_t)SOM_GUIDE_TRANSITION,0x00};
            assert(patched[off]==expected[off-(SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START)]);continue;
        }
        if(off>=SOM_GUIDE_EVENT_BANK+SOM_GUIDE_EVENT_START+3u&&
           off<SOM_GUIDE_EVENT_BANK+0x10000u){
            assert(patched[off]==original[off-2u]);continue;
        }
        int pointer=0;
        for(unsigned t=0;t<3u;t++){
            const unsigned start=tables[t]+2u*map->id;
            if(off>=start&&off<start+4u)pointer=1;
        }
        if(off>=SOM_CLONE_HEADER_TABLE&&off<SOM_CLONE_HEADER_TABLE+1024u){
            const unsigned table_off=SOM_CLONE_HEADER_TABLE+2u*((off-SOM_CLONE_HEADER_TABLE)/2u);
            const unsigned old=som_clone_word(original+table_off);
            if(old>=SOM_GUIDE_DATA_START&&old<=SOM_GUIDE_DATA_END)pointer=1;
        }
        if(off>=SOM_CLONE_TRANSITIONS+4u*SOM_GUIDE_TRANSITION&&
           off<SOM_CLONE_TRANSITIONS+4u*(SOM_GUIDE_TRANSITION+1u))pointer=1;
        if(off>=SOM_GUIDE_EVENT_BANK+2u*((SOM_GUIDE_EVENT+1u)&0x3ffu)&&
           off<SOM_GUIDE_EVENT_BANK+0x800u)pointer=1;
        if(!pointer)assert(patched[off]==original[off]);
    }
    assert(!som_clone_patch(patched,(size_t)bytes,map));  /* never replace an occupied slot */
    free(patched);free(original);
    puts("map clone: guide transition, original map records and clone geometry verified");
    return 0;
}
