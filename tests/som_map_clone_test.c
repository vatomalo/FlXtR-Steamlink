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
    assert(som_clone_patch(patched,(size_t)bytes,map));

    const unsigned tables[]={SOM_CLONE_HEADER_TABLE,SOM_CLONE_PIECE_TABLE,SOM_CLONE_EVENT_TABLE};
    for(unsigned t=0;t<3u;t++){
        const unsigned base=tables[t];
        for(unsigned id=0;id<512u;id++){
            if(id==map->id||id==map->id+1u)continue;
            assert(som_clone_word(original+base+id*2u)==som_clone_word(patched+base+id*2u));
        }
    }
    assert(!memcmp(original+SOM_CLONE_TRANSITIONS,patched+SOM_CLONE_TRANSITIONS,0x1000));
    for(unsigned n=0;n<2u;n++)assert(
        som_clone_word(patched+SOM_CLONE_PIECE_TABLE+(map->id+n)*2u)==
        som_clone_word(original+SOM_CLONE_PIECE_TABLE+(map->template_id+n)*2u));
    const unsigned header_end=som_clone_word(patched+SOM_CLONE_HEADER_TABLE+(map->id+1u)*2u);
    assert(header_end==map->header_start+8u);
    const unsigned end=som_clone_word(patched+SOM_CLONE_EVENT_TABLE+(map->id+1u)*2u);
    for(unsigned off=map->event_start;off<end;off+=2u)
        assert(som_clone_word(patched+SOM_CLONE_BANK+off)==SOM_CLONE_NOOP);
    for(unsigned off=0;off<(unsigned)bytes;off++){
        if(off>=(unsigned)SOM_CLONE_BANK+map->header_start&&off<SOM_CLONE_BANK+header_end)continue;
        if(off>=(unsigned)SOM_CLONE_BANK+map->event_start&&off<SOM_CLONE_BANK+end)continue;
        int pointer=0;
        for(unsigned t=0;t<3u;t++){
            const unsigned start=tables[t]+2u*map->id;
            if(off>=start&&off<start+4u)pointer=1;
        }
        if(!pointer)assert(patched[off]==original[off]);
    }
    assert(!som_clone_patch(patched,(size_t)bytes,map));  /* never replace an occupied slot */
    free(patched);free(original);
    puts("map clone: original tables, geometry and transition records preserved");
    return 0;
}
