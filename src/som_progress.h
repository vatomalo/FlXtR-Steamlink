/* Discipline progression owned by a save, not by the device (format v2).
 *
 * Secret of Mana Turbo keeps four save slots of 0x400 bytes at SRAM 0x0000
 * (with a mirror at 0x1000). A slot holds a copy of WRAM: slot + 0x004..
 * = 7E:CC01.. (party/inventory state), slot + 0x104.. = the hero records
 * (measured on the player's SRAM and the loaded game, 2026-11-15). So right
 * after a load, or right after a save, 7E:CC01..CC40 equals one slot.
 *
 * Identity: the FNV-1a 64 fingerprint of the whole slot block. A save the
 * game writes gets a new fingerprint; the progression is then stored under
 * it. Loading a slot restores the record of that exact block, so an
 * overwritten or foreign slot never inherits another playthrough's XP.
 * Records are small text files with a checksum; this header only builds and
 * parses them (pure, no I/O). The save-state trailer carries the same text
 * so resuming a state resumes its progression. */
#ifndef FLXTR_SOM_PROGRESS_H
#define FLXTR_SOM_PROGRESS_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "som_disciplines.h"

#define SOM_PROG_VERSION 2u
#define SOM_PROG_SLOTS 4u
#define SOM_PROG_SLOT_SIZE 0x400u
#define SOM_PROG_MATCH_BYTES 0x40u       /* SRAM slot+4 vs WRAM 7E:CC01 */
#define SOM_PROG_TEXT_MAX 1024u
#define SOM_PROG_TRAILER_MAGIC "SOMPROG2"
#define SOM_PROG_V1_CLASSES 12u     /* classes a record had before 2026-11-20 */
#define SOM_PROG_LOADOUT_MAX 12u    /* = SOM_PERK_MAX_EQUIPPED */

typedef struct {
    uint64_t owner;          /* fingerprint of the save block, 0 = none yet */
    unsigned slot;           /* 0..3, SOM_PROG_SLOTS = unknown */
    uint64_t rom;            /* fingerprint of the ROM it was made with */
    uint8_t selected;
    /* Each hero's class levels and experience (directive 5, 2026-12-22),
     * lines "dh1 <hero> <16 x 5 hex digits: level 2, experience 3>". The
     * shared "d <class> <level> <xp>" lines are still written (each class's
     * best hero) so an older core reads the record; a record without dh1
     * lines (all before 2026-12-22) gives every hero the shared levels:
     * nobody loses a level. */
    uint16_t level[3][SOM_DISCIPLINE_COUNT];
    uint32_t experience[3][SOM_DISCIPLINE_COUNT];
    uint32_t perks[4];       /* reserved for unlocks (bit sets) */
    uint8_t classless,party[2];   /* 0 in records from before classless games */
    uint16_t held[3];
    /* Equipped inherited perks per hero (src/som_perk_runtime.h), stable perk
     * ids as lines "pl1 <hero> <id>,<id>". Records without them (all before
     * 2026-11-27) load with nothing equipped; older builds skip the lines.
     * Ids are not checked here: the runtime drops unknown or locked ones. */
    uint8_t loadout_set;
    uint8_t loadout_n[3];
    uint16_t loadout[3][SOM_PROG_LOADOUT_MAX];
    /* The character creator's look per hero (player, 2026-11-27: "the
     * created character should passover to the game"), lines
     * "look1 <hero> <skin> <head kind> <hair colour>": skin 0-4, the game
     * head's kind byte (0 the hero's own hair, som_heads.h), hair colour
     * 0-9. Older builds skip the lines; records without them look native. */
    uint8_t look_set;
    uint8_t look[3][3];
    uint8_t banter_set,banter_profile[14];
    /* Class commitments per hero (2026-12-17), one line
     * "commit1 <committed boy> <girl> <sprite> <sealed b g s> <respecs b g s>"
     * (hex masks, decimal counts). The line has its own version: older
     * builds skip it, and records without it (all before 2026-12-17) load
     * with commit_set 0, which the loader migrates (som_commit_migrate). */
    uint8_t commit_set;
    uint16_t committed[3];
    uint8_t sealed[3];
    uint16_t respecs[3];
    uint8_t per_hero;        /* parsed: the record had all three dh1 lines (0 = migrated from shared) */
} SomProgress;

static inline uint64_t som_prog_hash(const uint8_t *data,size_t size){
    uint64_t h=1469598103934665603ull;
    for(size_t i=0;i<size;i++){h^=data[i];h*=1099511628211ull;}
    return h?h:1u;
}
static inline int som_prog_slot_used(const uint8_t *sram,unsigned slot){
    const uint8_t *b=sram+slot*SOM_PROG_SLOT_SIZE;
    for(unsigned i=4;i<SOM_PROG_SLOT_SIZE;i++)if(b[i]&&b[i]!=0xFFu)return 1;
    return 0;
}
static inline uint64_t som_prog_slot_fingerprint(const uint8_t *sram,unsigned slot){
    return som_prog_hash(sram+slot*SOM_PROG_SLOT_SIZE,SOM_PROG_SLOT_SIZE);
}
/* The used slot whose state the game holds right now, or -1. */
static inline int som_prog_slot_in_play(const uint8_t *wram,const uint8_t *sram,size_t sram_size){
    if(!wram||!sram||sram_size<SOM_PROG_SLOTS*SOM_PROG_SLOT_SIZE)return -1;
    for(unsigned k=0;k<SOM_PROG_SLOTS;k++)
        if(som_prog_slot_used(sram,k)&&
           !memcmp(sram+k*SOM_PROG_SLOT_SIZE+4u,wram+0xCC01u,SOM_PROG_MATCH_BYTES))return (int)k;
    return -1;
}
static inline void som_prog_fresh(SomProgress *p,uint64_t rom){
    memset(p,0,sizeof(*p));
    p->slot=SOM_PROG_SLOTS;p->rom=rom;p->selected=SOM_DISCIPLINE_NONE;
    for(unsigned h=0;h<3u;h++)for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++)p->level[h][i]=1u;
}
static inline void som_prog_from_disc(SomProgress *p,const SomDisciplines *d){
    p->selected=d->selected;
    p->classless=d->classless;memcpy(p->party,d->party,sizeof(p->party));
    memcpy(p->held,d->held,sizeof(p->held));
    memcpy(p->level,d->level,sizeof(p->level));
    memcpy(p->experience,d->experience,sizeof(p->experience));
    p->commit_set=d->commit_set;
    memcpy(p->committed,d->committed,sizeof(p->committed));
    memcpy(p->sealed,d->sealed,sizeof(p->sealed));
    memcpy(p->respecs,d->respecs,sizeof(p->respecs));
}
static inline void som_prog_to_disc(const SomProgress *p,SomDisciplines *d){
    d->selected=p->selected;
    d->classless=p->classless;
    memcpy(d->held,p->held,sizeof(d->held));memset(d->can,0,sizeof(d->can));
    if(p->classless)memcpy(d->party,p->party,sizeof(d->party));
    memcpy(d->level,p->level,sizeof(d->level));
    memcpy(d->experience,p->experience,sizeof(d->experience));
    memset(d->last_event,0,sizeof(d->last_event));
    /* Commitments: the record's, or (an older record) migrated from the
     * classes worn and held; d->migrated tells the caller to log it. */
    d->commit_set=p->commit_set;d->migrated=0;d->confirm=0;
    memcpy(d->committed,p->committed,sizeof(d->committed));
    memcpy(d->sealed,p->sealed,sizeof(d->sealed));
    memcpy(d->respecs,p->respecs,sizeof(d->respecs));
    memset(d->unkept,0,sizeof(d->unkept));
    if(d->commit_set)for(unsigned w=0;w<3u;w++)d->held[w]|=d->committed[w];
    else som_commit_migrate(d);
}
/* A new game in the classless rules: nobody has a class. */
static inline void som_prog_classless(SomProgress *p){
    p->classless=1;p->selected=SOM_DISCIPLINE_NONE;
    p->party[0]=p->party[1]=SOM_DISCIPLINE_NONE;
    memset(p->held,0,sizeof(p->held));
    p->commit_set=1;
    memset(p->committed,0,sizeof(p->committed));memset(p->sealed,0,sizeof(p->sealed));
    memset(p->respecs,0,sizeof(p->respecs));
}
/* Text form; the last line is "sum <fnv of everything before it>". Returns
 * the length written, 0 if it did not fit. */
static inline size_t som_prog_format(const SomProgress *p,char *out,size_t cap){
    size_t n=0;int w;
    w=snprintf(out,cap,"som-progress %u\nsave %016llx\nslot %u\nrom %016llx\nselected %u\n",
               SOM_PROG_VERSION,(unsigned long long)p->owner,p->slot,
               (unsigned long long)p->rom,(unsigned)p->selected);
    if(w<0||(size_t)w>=cap)return 0;
    n=(size_t)w;
    for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++){
        /* for older cores: the best hero's level in this class */
        unsigned best=0;
        for(unsigned h=1;h<3u;h++)
            if(p->level[h][i]>p->level[best][i]||
               (p->level[h][i]==p->level[best][i]&&p->experience[h][i]>p->experience[best][i]))best=h;
        w=snprintf(out+n,cap-n,"d %u %u %lu\n",i,(unsigned)p->level[best][i],(unsigned long)p->experience[best][i]);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
    }
    for(unsigned h=0;h<3u;h++){
        w=snprintf(out+n,cap-n,"dh1 %u ",h);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
        for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++){
            const unsigned lv=p->level[h][i]>100u?100u:p->level[h][i];
            const unsigned long xp=p->experience[h][i]>0xFFFu?0xFFFul:(unsigned long)p->experience[h][i];
            w=snprintf(out+n,cap-n,"%02x%03lx",lv,xp);
            if(w<0||(size_t)w>=cap-n)return 0;
            n+=(size_t)w;
        }
        if(n+1u>=cap)return 0;
        out[n++]='\n';out[n]=0;
    }
    w=snprintf(out+n,cap-n,"perks %08lx %08lx %08lx %08lx\n",(unsigned long)p->perks[0],
               (unsigned long)p->perks[1],(unsigned long)p->perks[2],(unsigned long)p->perks[3]);
    if(w<0||(size_t)w>=cap-n)return 0;
    n+=(size_t)w;
    if(p->classless){
        w=snprintf(out+n,cap-n,"classless %04x %04x %04x %u %u\n",(unsigned)p->held[0],
                   (unsigned)p->held[1],(unsigned)p->held[2],(unsigned)p->party[0],(unsigned)p->party[1]);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
    }
    for(unsigned who=0;p->loadout_set&&who<3u;who++){
        w=snprintf(out+n,cap-n,"pl1 %u ",who);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
        const unsigned count=p->loadout_n[who]>SOM_PROG_LOADOUT_MAX?SOM_PROG_LOADOUT_MAX:p->loadout_n[who];
        if(!count){if(n+1u>=cap)return 0;out[n++]='-';}
        for(unsigned i=0;i<count;i++){
            w=snprintf(out+n,cap-n,i?",%u":"%u",(unsigned)p->loadout[who][i]);
            if(w<0||(size_t)w>=cap-n)return 0;
            n+=(size_t)w;
        }
        if(n+1u>=cap)return 0;
        out[n++]='\n';out[n]=0;
    }
    for(unsigned who=0;p->look_set&&who<3u;who++){
        w=snprintf(out+n,cap-n,"look1 %u %u %u %u\n",who,(unsigned)p->look[who][0],
                   (unsigned)p->look[who][1],(unsigned)p->look[who][2]);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
    }
    if(p->commit_set){
        w=snprintf(out+n,cap-n,"commit1 %04x %04x %04x %u %u %u %u %u %u\n",(unsigned)p->committed[0],
                   (unsigned)p->committed[1],(unsigned)p->committed[2],(unsigned)p->sealed[0],
                   (unsigned)p->sealed[1],(unsigned)p->sealed[2],(unsigned)p->respecs[0],
                   (unsigned)p->respecs[1],(unsigned)p->respecs[2]);
        if(w<0||(size_t)w>=cap-n)return 0;
        n+=(size_t)w;
    }
    if(p->banter_set){
        if(cap-n<60u)return 0;
        memcpy(out+n,"banter1 ",8);n+=8;
        for(unsigned i=0;i<14;i++){snprintf(out+n,3,"%02x",p->banter_profile[i]);n+=2;}
        out[n++]='\n';out[n]=0;
    }
    const uint64_t sum=som_prog_hash((const uint8_t*)out,n);
    w=snprintf(out+n,cap-n,"sum %016llx\n",(unsigned long long)sum);
    if(w<0||(size_t)w>=cap-n)return 0;
    return n+(size_t)w;
}
enum {SOM_PROG_OK=0,SOM_PROG_CORRUPT=1,SOM_PROG_UNKNOWN_VERSION=2};
/* Parse a record: checksum, version, ranges. On anything but SOM_PROG_OK
 * *p is left unchanged. */
static inline int som_prog_parse(const char *text,size_t len,SomProgress *p){
    unsigned version=0;
    if(sscanf(text,"som-progress %u",&version)!=1)return SOM_PROG_CORRUPT;
    if(version!=SOM_PROG_VERSION)return SOM_PROG_UNKNOWN_VERSION;
    const char *sum_line=NULL;
    for(size_t i=0;i+4<len;i++)if(text[i]=='\n'&&!strncmp(text+i+1,"sum ",4))sum_line=text+i+1;
    unsigned long long want=0;
    if(!sum_line||sscanf(sum_line,"sum %llx",&want)!=1||
       som_prog_hash((const uint8_t*)text,(size_t)(sum_line-text))!=want)return SOM_PROG_CORRUPT;
    SomProgress q;memset(&q,0,sizeof(q));
    unsigned long long owner=0,rom=0;unsigned slot=0,selected=0;
    const char *line=text;int seen=0;unsigned per_hero=0;
    while(line&&line<sum_line){
        unsigned i=0,level=0,h[3],g=0,q2=0;unsigned long xp=0,k[4];
        if(sscanf(line,"save %llx",&owner)==1)seen|=1;
        else if(sscanf(line,"slot %u",&slot)==1)seen|=2;
        else if(sscanf(line,"rom %llx",&rom)==1)seen|=4;
        else if(sscanf(line,"classless %x %x %x %u %u",&h[0],&h[1],&h[2],&g,&q2)==5){
            if((g>=SOM_DISCIPLINE_COUNT&&g!=SOM_DISCIPLINE_NONE)||
               (q2>=SOM_DISCIPLINE_COUNT&&q2!=SOM_DISCIPLINE_NONE))return SOM_PROG_CORRUPT;
            q.classless=1;q.party[0]=(uint8_t)g;q.party[1]=(uint8_t)q2;
            for(unsigned j=0;j<3u;j++)q.held[j]=(uint16_t)h[j];
        }
        else if(!strncmp(line,"commit1 ",8)){
            unsigned c[3],sl[3],r[3];
            if(sscanf(line,"commit1 %x %x %x %u %u %u %u %u %u",&c[0],&c[1],&c[2],&sl[0],&sl[1],&sl[2],
                      &r[0],&r[1],&r[2])!=9)return SOM_PROG_CORRUPT;
            for(unsigned j=0;j<3u;j++){
                if(c[j]>0xFFFFu||som_commit_bits(c[j])>SOM_COMMIT_MAX||sl[j]>SOM_COMMIT_MAX||r[j]>0xFFFFu)
                    return SOM_PROG_CORRUPT;
                q.committed[j]=(uint16_t)c[j];q.sealed[j]=(uint8_t)sl[j];q.respecs[j]=(uint16_t)r[j];
            }
            q.commit_set=1;
        }
        else if(sscanf(line,"selected %u",&selected)==1)seen|=8;
        else if(!strncmp(line,"dh1 ",4)){
            if(line[4]<'0'||line[4]>'2'||line[5]!=' ')return SOM_PROG_CORRUPT;
            const unsigned h=(unsigned)(line[4]-'0');
            const char *c=line+6;
            for(unsigned j=0;j<SOM_DISCIPLINE_COUNT;j++,c+=5){
                unsigned lv=0,x=0;
                for(unsigned k=0;k<5u;k++){
                    const char ch=c[k];
                    const int v=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:-1;
                    if(v<0)return SOM_PROG_CORRUPT;
                    if(k<2u)lv=lv*16u+(unsigned)v;else x=x*16u+(unsigned)v;
                }
                if(lv<1u||lv>100u)return SOM_PROG_CORRUPT;
                q.level[h][j]=(uint16_t)lv;q.experience[h][j]=x;
            }
            if(*c!='\n'&&*c!=0)return SOM_PROG_CORRUPT;
            per_hero|=1u<<h;
        }
        else if(sscanf(line,"d %u %u %lu",&i,&level,&xp)==3){
            if(i>=SOM_DISCIPLINE_COUNT||level<1u||level>100u)return SOM_PROG_CORRUPT;
            for(unsigned h=0;h<3u;h++){            /* shared: each hero, unless its dh1 line came first */
                if(per_hero>>h&1u)continue;
                q.level[h][i]=(uint16_t)level;q.experience[h][i]=(uint32_t)xp;
            }
            seen|=16<<0;
        }else if(sscanf(line,"perks %lx %lx %lx %lx",&k[0],&k[1],&k[2],&k[3])==4){
            for(unsigned j=0;j<4u;j++)q.perks[j]=(uint32_t)k[j];
        }else if(sscanf(line,"look1 %u %u %u %u",&i,&h[0],&h[1],&h[2])==4){
            if(i<3u&&h[0]<8u&&h[1]<256u&&h[2]<16u){
                q.look[i][0]=(uint8_t)h[0];q.look[i][1]=(uint8_t)h[1];q.look[i][2]=(uint8_t)h[2];q.look_set=1;
            }
        }else if(!strncmp(line,"banter1 ",8)&&strcspn(line,"\n")==36){
            unsigned n=0;
            for(;n<14;n++){
                unsigned byte;
                if(sscanf(line+8+n*2u,"%2x",&byte)!=1)break;
                q.banter_profile[n]=(uint8_t)byte;
            }
            q.banter_set=n==14&&q.banter_profile[0]<=3&&q.banter_profile[1]<=1;
            for(unsigned j=2;j<14;j++)if(q.banter_profile[j]>100)q.banter_set=0;
        }else if(sscanf(line,"pl1 %u",&i)==1&&i<3u){
            /* ids up to the line's end; a bad number ends the list */
            const char *c=line+4;
            while(*c==' ')c++;
            while(*c>='0'&&*c<='9')c++;
            while(*c==' ')c++;
            unsigned count=0;
            while(*c>='0'&&*c<='9'&&count<SOM_PROG_LOADOUT_MAX){
                unsigned long v=0;unsigned digits=0;
                while(*c>='0'&&*c<='9'&&digits<6u){v=v*10u+(unsigned long)(*c-'0');c++;digits++;}
                if(v&&v<=0xFFFFu)q.loadout[i][count++]=(uint16_t)v;
                if(*c!=',')break;
                c++;
            }
            q.loadout_n[i]=(uint8_t)count;q.loadout_set=1;
        }
        line=strchr(line,'\n');if(line)line++;
    }
    if((seen&31)!=31||slot>SOM_PROG_SLOTS||
       (selected>=SOM_DISCIPLINE_COUNT&&selected!=SOM_DISCIPLINE_NONE))return SOM_PROG_CORRUPT;
    /* Records from before a class was added lack it: it starts at level 1. */
    for(unsigned h=0;h<3u;h++)for(unsigned i=0;i<SOM_DISCIPLINE_COUNT;i++)
        if(!q.level[h][i]){
            if(i<SOM_PROG_V1_CLASSES&&!(per_hero>>h&1u))return SOM_PROG_CORRUPT;
            q.level[h][i]=1u;
        }
    q.per_hero=(uint8_t)(per_hero==7u);
    q.owner=owner;q.slot=slot;q.rom=rom;q.selected=(uint8_t)selected;
    *p=q;
    return SOM_PROG_OK;
}
/* Save-state trailer: MAGIC, 4-byte little-endian text length, text. */
#define SOM_PROG_TRAILER_SIZE (8u+4u+SOM_PROG_TEXT_MAX)
static inline size_t som_prog_trailer_write(const SomProgress *p,uint8_t *out){
    memset(out,0,SOM_PROG_TRAILER_SIZE);
    memcpy(out,SOM_PROG_TRAILER_MAGIC,8);
    const size_t n=som_prog_format(p,(char*)out+12,SOM_PROG_TEXT_MAX);
    out[8]=(uint8_t)n;out[9]=(uint8_t)(n>>8);out[10]=out[11]=0;
    return n?SOM_PROG_TRAILER_SIZE:0;
}
static inline int som_prog_trailer_read(const uint8_t *in,SomProgress *p){
    if(memcmp(in,SOM_PROG_TRAILER_MAGIC,8))return SOM_PROG_CORRUPT;
    const size_t n=(size_t)(in[8]|in[9]<<8);
    if(!n||n>SOM_PROG_TEXT_MAX)return SOM_PROG_CORRUPT;
    return som_prog_parse((const char*)in+12,n,p);
}
#endif
