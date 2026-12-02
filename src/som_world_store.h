#ifndef FLXTR_SOM_WORLD_STORE_H
#define FLXTR_SOM_WORLD_STORE_H
/* World persistence (Phase E0): one text format for the world file, the
 * per-save snapshots and the save-state section.
 *
 *   SOMWORLD 4 <next_id> <rom:16 hex> <owner:16 hex> <seed:8 hex>
 *   <id> <map> <layer> <kind> <material> <state> <durability> <max> <contents>
 *        <released> <x> <y> <where> <holder> <item> <flags> <parent> <owner> <origin>
 *   ...                                   (active and archived objects alike)
 *   P <key> <key> ...                     (placement keys, 16 a line)
 *   END <objects> <keys> <fnv32 of every byte before this line, 8 hex>
 *
 * Loading is transactional: the text is parsed and checked into a scratch
 * world, and only a world that passes every check replaces the caller's.
 * A format-4 file must end with a matching END line, and every row must be
 * valid (unique ids, known kinds and materials, durability <= max,
 * coordinates 0..SOM_OBJ_COORD_MAX, parents that exist); one bad row
 * refuses the whole file, because a checksummed file with a bad row is a
 * bug, not wear. A file of another ROM is refused.
 *
 * Migration: formats 1-3 (no header identity, no END) still load. A bad
 * row there is dropped as before, and the world is stamped with the
 * caller's ROM on the next save. Format 3's placement keys and its
 * counter-numbered generated objects keep their ids.
 *
 * Pure: no files. The proxy does the atomic writes (temp, fsync, rename,
 * .prev generation). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {SOM_WL_OK,SOM_WL_EMPTY,SOM_WL_FORMAT,SOM_WL_CORRUPT,SOM_WL_ROM,SOM_WL_FULL};
static const char *const som_wl_names[]={"ok","empty","unknown later format","damaged","another ROM","too many objects"};

static inline uint32_t som_world_fnv(const char *p,size_t n){
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;i++){h^=(uint8_t)p[i];h*=16777619u;}
    return h;
}
/* Bytes the text of this world needs (an upper bound). */
static inline size_t som_world_text_bound(const SomWorld *w){
    return 96u+(size_t)(som_world_active_count(w)+w->archived)*128u+(size_t)w->placed_count*12u+(w->placed_count/16u+1u)*4u+64u;
}
static inline int som_world_put_row(char *out,size_t cap,size_t *n,const SomWorldObject *o){
    const unsigned where=o->where==SOM_AT_FLYING?SOM_AT_GROUND:o->where;
    const int k=snprintf(out+*n,cap-*n,"%lu %u %u %u %u %u %u %u %u %u %ld %ld %u %u %u %u %lu %lu %lu\n",
                         (unsigned long)o->id,(unsigned)o->map,(unsigned)o->layer,(unsigned)o->kind,
                         (unsigned)o->material,(unsigned)o->state,(unsigned)o->durability,
                         (unsigned)o->max_durability,(unsigned)o->contents,(unsigned)o->released,
                         (long)o->x,(long)o->y,where,(unsigned)o->holder,(unsigned)o->item,(unsigned)o->flags,
                         (unsigned long)o->parent,(unsigned long)o->owner,(unsigned long)o->origin);
    if(k<0||(size_t)k>=cap-*n)return 0;
    *n+=(size_t)k;
    return 1;
}
static inline size_t som_world_save_text(const SomWorld *w,char *out,size_t cap){
    size_t n=0;
    int k=snprintf(out,cap,"SOMWORLD %u %lu %016llx %016llx %08lx\n",SOM_OBJ_FORMAT,(unsigned long)w->next_id,
                   (unsigned long long)w->rom,(unsigned long long)w->owner,(unsigned long)w->seed);
    if(k<0||(size_t)k>=cap)return 0;
    n=(size_t)k;
    unsigned objects=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        if(!som_world_put_row(out,cap,&n,o))return 0;
        objects++;
    }
    for(unsigned i=0;i<w->archived;i++){
        SomWorldObject o;som_world_unpack(&w->archive[i],&o);
        if(!som_world_put_row(out,cap,&n,&o))return 0;
        objects++;
    }
    unsigned on_line=0;
    for(unsigned i=0;i<SOM_POP_KEYS;i++){
        if(!w->placed[i])continue;
        k=snprintf(out+n,cap-n,on_line?" %lu":"P %lu",(unsigned long)w->placed[i]);
        if(k<0||(size_t)k>=cap-n)return 0;
        n+=(size_t)k;
        if(++on_line==16u){if(cap-n<2u)return 0;out[n++]='\n';out[n]=0;on_line=0;}
    }
    if(on_line){if(cap-n<2u)return 0;out[n++]='\n';out[n]=0;}
    k=snprintf(out+n,cap-n,"END %u %u %08lx\n",objects,w->placed_count,(unsigned long)som_world_fnv(out,n));
    if(k<0||(size_t)k>=cap-n)return 0;
    return n+(size_t)k;
}

/* Put a parsed object into the scratch world: carried ones (and, while
 * there is room, the rest) into active slots, everything else into the
 * archive. The first enter_map sorts them by map. */
static inline int som_world_load_put(SomWorld *w,const SomWorldObject *o){
    if(o->where==SOM_AT_HELD||w->archived>=SOM_WORLD_RECORDS){
        for(unsigned i=0;i<SOM_OBJ_MAX;i++)if(w->obj[i].state==SOM_OBJ_FREE){w->obj[i]=*o;return 1;}
        if(o->where==SOM_AT_HELD&&w->archived<SOM_WORLD_RECORDS){
            SomWorldObject g=*o;g.where=SOM_AT_GROUND;som_world_pack(&g,&w->archive[w->archived++]);return 1;
        }
        return 0;
    }
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)if(w->obj[i].state==SOM_OBJ_FREE){w->obj[i]=*o;return 1;}
    som_world_pack(o,&w->archive[w->archived++]);
    return 1;
}
/* Parse `text` and, when it is sound, replace *w with it. rom: the ROM in
 * play (0: do not check). why: optional SOM_WL_* result. Returns 1 when *w
 * was replaced, 0 when it was left exactly as it was. */
static inline int som_world_load_text_ex(SomWorld *w,const char *text,uint64_t rom,int *why){
    static SomWorld scratch;
    int dummy;if(!why)why=&dummy;
    *why=SOM_WL_EMPTY;
    if(!text)return 0;
    som_world_init(&scratch);
    unsigned format=0;unsigned long next=0;int used=0;
    *why=SOM_WL_CORRUPT;
    if(sscanf(text,"SOMWORLD %u %lu%n",&format,&next,&used)!=2||format<1u)return 0;
    if(format>SOM_OBJ_FORMAT){*why=SOM_WL_FORMAT;return 0;}
    const int strict=format>=4u;
    const char *p=text+used;
    const char *end_line=NULL;
    if(strict){
        unsigned long long from=0,fowner=0;unsigned long fseed=0;int more=0;
        if(sscanf(p," %llx %llx %lx%n",&from,&fowner,&fseed,&more)!=3)return 0;
        p+=more;
        if(rom&&from&&from!=rom){*why=SOM_WL_ROM;return 0;}
        scratch.rom=from;scratch.owner=fowner;scratch.seed=(uint32_t)fseed;
        end_line=strstr(p,"\nEND ");
        if(!end_line)return 0;
        unsigned eo=0,ek=0;unsigned long sum=0;
        if(sscanf(end_line+1,"END %u %u %lx",&eo,&ek,&sum)!=3)return 0;
        if(som_world_fnv(text,(size_t)(end_line+1-text))!=(uint32_t)sum)return 0;
        unsigned objects=0;
        for(const char *q=p;q<=end_line;){            /* count rows to check END's numbers */
            while(q<end_line&&(*q=='\n'||*q=='\r'))q++;
            if(q>=end_line)break;
            if(*q!='P')objects++;
            while(q<end_line&&*q!='\n')q++;
            q++;
        }
        if(objects!=eo)return 0;
        (void)ek;                                       /* keys are counted after parsing */
    }
    if(next>=SOM_OBJ_GEN_ID)next=SOM_OBJ_GEN_ID-1u;
    while(*p&&(!end_line||p<=end_line)){
        unsigned long id,parent=0,owner=0,origin=0;unsigned map,layer,kind,mat,state,dur,max,cont,rel;long x,y;
        unsigned where=SOM_AT_GROUND,holder=0,item=SOM_OBJ_NONE,flags=0;
        while(*p=='\n'||*p=='\r')p++;
        if(!*p||(end_line&&p>end_line))break;
        if(*p=='P'){                                      /* generated placements made */
            p++;
            for(;;){
                while(*p==' ')p++;
                if(*p<'0'||*p>'9')break;
                const unsigned long key=strtoul(p,(char**)&p,10);
                if(!key||key>0xFFFFFFFFul||!(key&1u)){if(strict)return 0;continue;}
                if(!som_world_mark_placed(&scratch,(uint32_t)key)){*why=SOM_WL_FULL;return 0;}
            }
            while(*p&&*p!='\n')p++;
            continue;
        }
        char line[256];                                   /* one line: sscanf must not run on */
        size_t ll=0;
        while(p[ll]&&p[ll]!='\n'&&ll<sizeof(line)-1u){line[ll]=p[ll];ll++;}
        line[ll]=0;
        const int got=sscanf(line,"%lu %u %u %u %u %u %u %u %u %u %ld %ld %u %u %u %u %lu %lu %lu",&id,&map,&layer,&kind,
                             &mat,&state,&dur,&max,&cont,&rel,&x,&y,&where,&holder,&item,&flags,&parent,&owner,&origin);
        const int whole=got==12||(format==2u&&got==18)||(format>=3u&&got==19);
        if(got==12){where=SOM_AT_GROUND;holder=0;item=SOM_OBJ_NONE;flags=0;parent=0;owner=0;origin=0;}
        const int ok=whole&&(!strict||got==19)&&id&&id<=0xFFFFFFFFul&&som_obj_kind_playable(kind)&&mat<SOM_MATERIAL_COUNT&&
           state>=SOM_OBJ_INTACT&&state<=SOM_OBJ_DESTROYED&&map<0x400u&&dur<=max&&max>=1u&&max<=255u&&cont<=255u&&
           where<SOM_AT_PLACES&&holder<=2u&&(item==SOM_OBJ_NONE||item<SOM_NATIVE_ITEMS)&&flags<=SOM_OBJF_ALL&&
           (kind!=SOM_OBJ_KIND_ITEM||item<SOM_NATIVE_ITEMS)&&x>=0&&y>=0&&x<=SOM_OBJ_COORD_MAX&&y<=SOM_OBJ_COORD_MAX&&
           parent<=0xFFFFFFFFul&&owner<=0xFFFFFFFFul&&origin<=0xFFFFFFFFul&&!som_world_id_used(&scratch,(uint32_t)id);
        if(ok){
            SomWorldObject o;memset(&o,0,sizeof(o));
            o.id=(uint32_t)id;o.map=(uint16_t)map;o.layer=(uint8_t)(layer?1u:0u);o.kind=(uint8_t)kind;
            o.material=(uint8_t)mat;o.state=(uint8_t)state;o.durability=(uint8_t)dur;
            o.max_durability=(uint8_t)max;o.contents=(uint8_t)cont;o.released=(uint8_t)(rel?1u:0u);
            o.x=(int32_t)x;o.y=(int32_t)y;
            o.where=(uint8_t)where;o.holder=(uint8_t)holder;o.item=(uint8_t)item;o.flags=(uint8_t)flags;
            o.parent=(uint32_t)parent;o.owner=(uint32_t)owner;o.origin=(uint32_t)origin;
            if(!som_world_load_put(&scratch,&o)){*why=SOM_WL_FULL;return 0;}
            if(o.id<SOM_OBJ_GEN_ID&&o.id>=next)next=o.id+1ul;
            if(next>=SOM_OBJ_GEN_ID)next=SOM_OBJ_GEN_ID-1u;
        }else if(strict)return 0;                         /* checksummed file, bad row: refuse it all */
        while(*p&&*p!='\n')p++;
    }
    scratch.next_id=(uint32_t)(next?next:1ul);
    if(!scratch.rom)scratch.rom=rom;
    if(strict){
        unsigned eo=0,ek=0;unsigned long sum=0;
        sscanf(end_line+1,"END %u %u %lx",&eo,&ek,&sum);
        if(ek!=scratch.placed_count)return 0;
    }
    som_world_repair(&scratch);
    scratch.dirty=0;
    /* the caller's runtime-only state that is not the world's: none */
    *w=scratch;
    *why=SOM_WL_OK;
    return 1;
}
static inline int som_world_load_text(SomWorld *w,const char *text){
    return som_world_load_text_ex(w,text,0u,NULL);
}
#endif
