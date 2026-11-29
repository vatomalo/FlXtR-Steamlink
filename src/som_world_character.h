#ifndef SOM_WORLD_CHARACTER_H
#define SOM_WORLD_CHARACTER_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { SOM_WORLD_GOBLIN, SOM_WORLD_EMPIRE, SOM_WORLD_WOLF, SOM_WORLD_NINJA, SOM_WORLD_UNDEAD, SOM_WORLD_FREE, SOM_WORLD_FACTIONS };
enum { SOM_WORLD_WARRIOR, SOM_WORLD_ARCHER, SOM_WORLD_ROGUE, SOM_WORLD_SHAMAN, SOM_WORLD_BERSERKER, SOM_WORLD_CAPTAIN, SOM_WORLD_MERCHANT, SOM_WORLD_ROLES };
#define SOM_WORLD_MAX 128
typedef struct {
    uint32_t id;
    uint16_t home, map, x, y;
    uint8_t species, faction, role, hair, face, outfit, weapon, spell, friendly;
    char name[24];
} SomWorldCharacter;
typedef struct {
    SomWorldCharacter people[SOM_WORLD_MAX];
    int8_t relations[SOM_WORLD_FACTIONS][SOM_WORLD_FACTIONS];
    unsigned count;
} SomWorld;
static inline uint32_t som_world_hash(uint32_t x){
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);
}
static inline SomWorldCharacter *som_world_make(SomWorld *w,uint32_t id,unsigned species,unsigned faction,unsigned role,unsigned home){
    if(!id||species>255||faction>=SOM_WORLD_FACTIONS||role>=SOM_WORLD_ROLES||home>511)return NULL;
    for(unsigned i=0;i<w->count;i++)if(w->people[i].id==id)return &w->people[i];
    if(w->count>=SOM_WORLD_MAX)return NULL;
    SomWorldCharacter *c=&w->people[w->count++];memset(c,0,sizeof(*c));
    uint32_t h=som_world_hash(id);
    c->id=id;c->species=species;c->faction=faction;c->role=role;c->home=c->map=home;
    c->hair=h%8;c->face=(h>>4)%4;c->outfit=role;
    static const uint8_t weapons[]={1,5,2,7,3,1,0};
    c->weapon=weapons[role];c->spell=role==SOM_WORLD_SHAMAN?1:0;c->friendly=role==SOM_WORLD_MERCHANT;
    snprintf(c->name,sizeof(c->name),"%s-%08X",faction==SOM_WORLD_GOBLIN?"Goblin":"Citizen",(unsigned)id);
    return c;
}
static inline void som_world_relation(SomWorld *w,unsigned a,unsigned b,int delta){
    if(a>=SOM_WORLD_FACTIONS||b>=SOM_WORLD_FACTIONS)return;
    int v=w->relations[a][b]+delta;if(v>100)v=100;if(v< -100)v=-100;
    w->relations[a][b]=w->relations[b][a]=(int8_t)v;
}
/* Portable text serialization; caller owns atomic replacement. */
static inline int som_world_write(const SomWorld *w,FILE *f){
    if(fprintf(f,"SOMWORLD1 %u\n",w->count)<0)return 0;
    for(unsigned a=0;a<SOM_WORLD_FACTIONS;a++)for(unsigned b=0;b<SOM_WORLD_FACTIONS;b++)
        if(fprintf(f,"%d ",w->relations[a][b])<0)return 0;
    if(fputc('\n',f)==EOF)return 0;
    for(unsigned i=0;i<w->count;i++){
        const SomWorldCharacter *c=&w->people[i];
        if(fprintf(f,"%u %u %u %u %u %u %u %u %u %u %u %u %u %u %s\n",(unsigned)c->id,c->home,c->map,c->x,c->y,c->species,c->faction,c->role,c->hair,c->face,c->outfit,c->weapon,c->spell,c->friendly,c->name)<0)return 0;
    }return !ferror(f);
}
static inline int som_world_read(SomWorld *w,FILE *f){
    SomWorld tmp={0};unsigned n;char magic[16];
    if(fscanf(f,"%15s %u",magic,&n)!=2||strcmp(magic,"SOMWORLD1")||n>SOM_WORLD_MAX)return 0;
    for(unsigned a=0;a<SOM_WORLD_FACTIONS;a++)for(unsigned b=0;b<SOM_WORLD_FACTIONS;b++){
        int v;if(fscanf(f,"%d",&v)!=1||v< -100||v>100)return 0;tmp.relations[a][b]=v;
    }
    for(unsigned i=0;i<n;i++){
        unsigned v[14];char name[24];
        for(unsigned j=0;j<14;j++)if(fscanf(f,"%u",&v[j])!=1)return 0;
        if(fscanf(f,"%23s",name)!=1||!v[0]||v[1]>511||v[2]>511||v[3]>65535||v[4]>65535||v[5]>255||v[6]>=SOM_WORLD_FACTIONS||v[7]>=SOM_WORLD_ROLES)return 0;
        for(unsigned j=8;j<14;j++)if(v[j]>255)return 0;
        for(unsigned j=0;j<tmp.count;j++)if(tmp.people[j].id==v[0])return 0;
        SomWorldCharacter *c=som_world_make(&tmp,v[0],v[5],v[6],v[7],v[1]);if(!c)return 0;
        c->map=v[2];c->x=v[3];c->y=v[4];c->hair=v[8];c->face=v[9];c->outfit=v[10];c->weapon=v[11];c->spell=v[12];c->friendly=v[13];strcpy(c->name,name);
    }*w=tmp;return 1;
}
#endif
