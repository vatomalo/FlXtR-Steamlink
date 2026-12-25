#ifndef FLXTR_SOM_STATE_SECTIONS_H
#define FLXTR_SOM_STATE_SECTIONS_H
/* The proxy's sections of a save state (roadmap A4.3, architecture §4-5).
 *
 * A save state is the core's own bytes, unchanged, then the proxy's
 * sections. Two layouts are read; the first is written.
 *
 * Layout 2 (container, written since A4.3):
 *   header  16 bytes  "SOMSTAT2", u16 layout version (2), u16 frame count,
 *                     u32 bytes of all frames that follow
 *   frame   16 bytes  tag (4 ASCII), u16 section version, u16 0,
 *                     u32 payload length, u32 CRC-32 of the payload
 *           payload
 *   ...               then zero padding up to the state's size
 * Every frame is checked before anything is applied: known tag, a version
 * the reader knows, a length within the section's bound and inside the
 * buffer, the CRC. A frame that fails is skipped (the runtime keeps that
 * section) and named once; an unknown tag is skipped; a frame cut short
 * (an interrupted write) ends the walk, the frames before it stand.
 *
 * Layout 1 (legacy, the main build before A4.3; still read, and written by
 * the tests' FLXTR_SOM_STATE_LAYOUT=1): the progression trailer (fixed
 * size), [environment (fixed size)], [world "SOMWRLD4" + u32 length + text,
 * padded to 256], [generals "SOMGENS3" + u32 length + text on a 256-byte
 * step from the world], [region: the last 256 bytes, "SOMMAPG1", FNV-1a].
 * som_ss_parse_legacy finds them exactly as the proxy always did.
 *
 * Pure: no proxy state. The proxy owns the table of sections and what each
 * one means; this file only frames, finds and checks bytes. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define SOM_SS_MAGIC "SOMSTAT2"
enum {SOM_SS_HEADER=16,SOM_SS_FRAME=16,SOM_SS_LAYOUT_VERSION=2,SOM_SS_MAX_SECTIONS=12};

/* One kind of section: its tag, the versions this build reads, its bound. */
typedef struct {
    char tag[5];
    const char *name;
    uint16_t version_min,version_max;
    uint32_t max_len;
} SomStateSectionDef;

enum SomStateStatus {
    SOM_SS_ABSENT=0,      /* not in the state */
    SOM_SS_OK,
    SOM_SS_CHECKSUM,      /* the payload's CRC (or the legacy FNV) does not match */
    SOM_SS_BAD_SIZE,      /* longer than the section's bound, or than its own frame */
    SOM_SS_VERSION,       /* a version this build does not read */
    SOM_SS_TRUNCATED      /* the frame runs past the end (interrupted write) */
};
static const char *const som_ss_status_names[]={"absent","ok","damaged (checksum)","damaged (size)",
                                                "of an unknown version","cut short"};

typedef struct {
    uint8_t status;
    uint16_t version;
    size_t at,len;        /* payload offset in the whole state, and length */
} SomStateSlot;

enum SomStateLayoutKind {SOM_SS_NONE=0,SOM_SS_LEGACY=1,SOM_SS_CONTAINER=2};
typedef struct {
    int kind;
    unsigned frames,declared;      /* frames walked, frames the header declared */
    unsigned unknown;              /* frames with a tag no section has */
    char unknown_tag[5];           /* the first of them */
    int truncated;                 /* the container ends before its declared frames */
    SomStateSlot s[SOM_SS_MAX_SECTIONS];
} SomStateLayout;

static inline void som_ss_put16(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static inline void som_ss_put32(uint8_t *p,uint32_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);p[2]=(uint8_t)(v>>16);p[3]=(uint8_t)(v>>24);}
static inline uint32_t som_ss_get16(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8;}
static inline uint32_t som_ss_get32(const uint8_t *p){return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}

/* CRC-32 (IEEE, reflected 0xEDB88320), as zlib's crc32. */
static inline uint32_t som_ss_crc32(const uint8_t *p,size_t n){
    static uint32_t table[256];
    static int ready;
    if(!ready){
        for(uint32_t i=0;i<256u;i++){
            uint32_t c=i;
            for(unsigned k=0;k<8u;k++)c=c&1u?0xEDB88320u^(c>>1):c>>1;
            table[i]=c;
        }
        ready=1;
    }
    uint32_t c=0xFFFFFFFFu;
    for(size_t i=0;i<n;i++)c=table[(c^p[i])&0xFFu]^(c>>8);
    return c^0xFFFFFFFFu;
}
/* FNV-1a 32, the legacy region section's checksum (som_world_fnv). */
static inline uint32_t som_ss_fnv(const uint8_t *p,size_t n){
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;i++){h^=p[i];h*=16777619u;}
    return h;
}

/* Bytes a container needs for payloads of at most `max_len` each. */
static inline size_t som_ss_size(const size_t *max_len,unsigned n){
    size_t t=SOM_SS_HEADER;
    for(unsigned i=0;i<n;i++)if(max_len[i])t+=SOM_SS_FRAME+max_len[i];
    return t;
}

/* ---- writing: begin, then per section the payload at som_ss_payload()
 * followed by som_ss_close(), then som_ss_finish. */
typedef struct {uint8_t *base;size_t cap,at;unsigned count;} SomStateWriter;
static inline int som_ss_begin(SomStateWriter *w,uint8_t *base,size_t cap){
    w->base=base;w->cap=cap;w->at=SOM_SS_HEADER;w->count=0;
    if(cap<SOM_SS_HEADER)return 0;
    memset(base,0,cap);
    return 1;
}
/* Where the next payload goes and how much room it has (0: none). */
static inline uint8_t *som_ss_payload(const SomStateWriter *w,size_t *room){
    if(w->at+SOM_SS_FRAME>w->cap){*room=0;return NULL;}
    *room=w->cap-w->at-SOM_SS_FRAME;
    return w->base+w->at+SOM_SS_FRAME;
}
/* Frames the `len` payload bytes already written at som_ss_payload(). */
static inline int som_ss_close(SomStateWriter *w,const char *tag,uint16_t version,size_t len){
    if(w->at+SOM_SS_FRAME>w->cap||len>w->cap-w->at-SOM_SS_FRAME||len>0xFFFFFFFFu)return 0;
    uint8_t *f=w->base+w->at;
    memcpy(f,tag,4);som_ss_put16(f+4,version);som_ss_put16(f+6,0);
    som_ss_put32(f+8,(uint32_t)len);som_ss_put32(f+12,som_ss_crc32(f+SOM_SS_FRAME,len));
    w->at+=SOM_SS_FRAME+len;w->count++;
    return 1;
}
/* The header; returns the bytes used (the rest of `cap` stays zero). */
static inline size_t som_ss_finish(SomStateWriter *w){
    memcpy(w->base,SOM_SS_MAGIC,8);
    som_ss_put16(w->base+8,SOM_SS_LAYOUT_VERSION);som_ss_put16(w->base+10,w->count);
    som_ss_put32(w->base+12,(uint32_t)(w->at-SOM_SS_HEADER));
    return w->at;
}

static inline int som_ss_is_container(const uint8_t *p,size_t n){
    return n>=SOM_SS_HEADER&&!memcmp(p,SOM_SS_MAGIC,8)&&som_ss_get16(p+8)==SOM_SS_LAYOUT_VERSION;
}
static inline int som_ss_find_def(const SomStateSectionDef *defs,unsigned ndefs,const uint8_t *tag){
    for(unsigned i=0;i<ndefs;i++)if(!memcmp(defs[i].tag,tag,4))return (int)i;
    return -1;
}
/* Walks the container after the core's `core` bytes. Nothing is applied:
 * the caller reads the slots. Returns SOM_SS_CONTAINER, or SOM_SS_NONE when
 * the bytes after the core are not a container. */
static inline int som_ss_parse(const uint8_t *state,size_t size,size_t core,
                               const SomStateSectionDef *defs,unsigned ndefs,SomStateLayout *out){
    memset(out,0,sizeof(*out));
    if(ndefs>SOM_SS_MAX_SECTIONS||!state||size<core||!som_ss_is_container(state+core,size-core))return SOM_SS_NONE;
    out->kind=SOM_SS_CONTAINER;
    const uint8_t *h=state+core;
    out->declared=som_ss_get16(h+10);
    const size_t avail=size-core-SOM_SS_HEADER;
    size_t bytes=som_ss_get32(h+12);
    if(bytes>avail){out->truncated=1;bytes=avail;}
    const size_t start=core+SOM_SS_HEADER,end=start+bytes;
    size_t at=start;
    while(out->frames<out->declared){
        if(end-at<SOM_SS_FRAME){out->truncated=1;break;}
        const uint8_t *f=state+at;
        const size_t len=som_ss_get32(f+8);
        const int d=som_ss_find_def(defs,ndefs,f);
        if(len>end-at-SOM_SS_FRAME){            /* runs past the end: nothing after it can be trusted */
            out->truncated=1;
            if(d>=0&&!out->s[d].status){out->s[d].status=SOM_SS_TRUNCATED;out->s[d].version=(uint16_t)som_ss_get16(f+4);}
            break;
        }
        out->frames++;
        const size_t payload=at+SOM_SS_FRAME;
        at=payload+len;
        if(d<0){
            if(!out->unknown++){memcpy(out->unknown_tag,f,4);out->unknown_tag[4]=0;}
            continue;
        }
        SomStateSlot *s=&out->s[d];
        if(s->status==SOM_SS_OK)continue;      /* a repeat: the first good frame counts */
        const uint16_t version=(uint16_t)som_ss_get16(f+4);
        uint8_t status=SOM_SS_OK;
        if(version<defs[d].version_min||version>defs[d].version_max)status=SOM_SS_VERSION;
        else if(len>defs[d].max_len)status=SOM_SS_BAD_SIZE;
        else if(som_ss_crc32(state+payload,len)!=som_ss_get32(f+12))status=SOM_SS_CHECKSUM;
        if(s->status&&status!=SOM_SS_OK)continue; /* keep the first failure's reason */
        s->status=status;s->version=version;s->at=payload;s->len=len;
    }
    if(out->frames<out->declared)out->truncated=1;
    return SOM_SS_CONTAINER;
}

/* ---- the legacy layout (layout 1) ---- */
typedef struct {
    size_t prog_size,env_size;
    const char *world_magic,*gens_magic,*mapgen_magic;   /* 8 bytes each */
    size_t mapgen_size;
    uint32_t mapgen_version_min,mapgen_version_max;
    int sec_prog,sec_env,sec_world,sec_gens,sec_mapgen;  /* slot index of each */
} SomStateLegacy;

/* The legacy sections after `core`, found exactly as the proxy did before
 * A4.3. Slots: progression (the whole trailer), environment (the block),
 * world and generals (their text, after magic and length), region (the
 * 256-byte block). Returns SOM_SS_LEGACY, or SOM_SS_NONE when the bytes do
 * not have that shape (the caller hands the whole buffer to the core). */
static inline int som_ss_parse_legacy(const uint8_t *state,size_t size,size_t core,
                                      const SomStateLegacy *lg,SomStateLayout *out){
    memset(out,0,sizeof(*out));
    if(!state||!core||size<core)return SOM_SS_NONE;
    if(size>=core+lg->prog_size+lg->mapgen_size){
        const uint8_t *t=state+size-lg->mapgen_size;
        const uint32_t v=som_ss_get32(t+8);
        if(!memcmp(t,lg->mapgen_magic,8)&&v>=lg->mapgen_version_min&&v<=lg->mapgen_version_max&&
           som_ss_get32(t+lg->mapgen_size-4)==som_ss_fnv(t,lg->mapgen_size-4)){
            size-=lg->mapgen_size;
            SomStateSlot *s=&out->s[lg->sec_mapgen];
            s->status=SOM_SS_OK;s->version=(uint16_t)v;s->at=size;s->len=lg->mapgen_size;
        }
    }
    const size_t base=core+lg->prog_size;
    size_t world_at=0;
    if(size>base){
        if(size-base>=12u&&!memcmp(state+base,lg->world_magic,8))world_at=base;
        else if(size>base+lg->env_size&&size-base-lg->env_size>=12u&&!memcmp(state+base+lg->env_size,lg->world_magic,8))
            world_at=base+lg->env_size;
    }
    const int have_env=size==base+lg->env_size||(world_at&&world_at==base+lg->env_size);
    if(!(size==base||have_env||world_at)){memset(out,0,sizeof(*out));return SOM_SS_NONE;}
    out->kind=SOM_SS_LEGACY;
    {SomStateSlot *s=&out->s[lg->sec_prog];s->status=SOM_SS_OK;s->version=1;s->at=core;s->len=lg->prog_size;}
    if(have_env){SomStateSlot *s=&out->s[lg->sec_env];s->status=SOM_SS_OK;s->version=1;s->at=base;s->len=lg->env_size;}
    if(!world_at)return SOM_SS_LEGACY;
    const size_t n=som_ss_get32(state+world_at+8);
    SomStateSlot *w=&out->s[lg->sec_world];
    w->version=4;w->at=world_at+12u;
    if(n>size-world_at-12u){w->status=SOM_SS_BAD_SIZE;return SOM_SS_LEGACY;}
    size_t gens_at=0;
    for(size_t at=world_at+((12u+n+255u)&~(size_t)255u);at+12u<=size;at+=256u)
        if(!memcmp(state+at,lg->gens_magic,8)){gens_at=at;break;}
    const size_t world_end=gens_at?gens_at:size;
    if(n>world_end-world_at-12u){w->status=SOM_SS_BAD_SIZE;return SOM_SS_LEGACY;}
    w->status=SOM_SS_OK;w->len=n;
    if(gens_at){
        const size_t g=som_ss_get32(state+gens_at+8);
        SomStateSlot *s=&out->s[lg->sec_gens];
        s->version=3;s->at=gens_at+12u;
        if(g>size-gens_at-12u)s->status=SOM_SS_BAD_SIZE;
        else{s->status=SOM_SS_OK;s->len=g;}
    }
    return SOM_SS_LEGACY;
}
#endif
