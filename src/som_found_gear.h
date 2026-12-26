#ifndef FLXTR_SOM_FOUND_GEAR_H
#define FLXTR_SOM_FOUND_GEAR_H
/* Clothes, armour and trinkets are found, not chosen: monsters, chests,
 * generals, bosses and the arena give them, the party keeps them, and the
 * equip menu (the GEAR page) puts them on, each on one hero at a time.
 * Pure: the caller shows, draws and saves. Text: "found N", "own ID ID ..",
 * "end", after the looks and the outfits in the same file; builds without it
 * pass over it. A file without it is from before: what is worn there was
 * chosen then and counts as found. */
#include "som_look_asset.h"
#include "som_wardrobe.h"
#define SOM_FOUND_MAX SOM_LOOK_ASSETS
#define SOM_FOUND_TEXT 8192u            /* more than the longest */
static const uint8_t som_gear_slots[]={SOM_LS_HEAD,SOM_LS_FACE,SOM_LS_NECK,SOM_LS_SHOULDER,SOM_LS_CLOAK,SOM_LS_TOP,SOM_LS_WAIST,SOM_LS_GLOVES,SOM_LS_LEGWEAR,SOM_LS_BOOTS};
#define SOM_GEAR_SLOTS ((unsigned)sizeof(som_gear_slots))
static const char *const som_gear_slot_names[]={"HEAD","FACE","NECK","SHOULDER","BACK","BODY","WAIST","HANDS","LEGS","FEET"};
static const char *const som_gear_ranks[5]={"","common","fine","rare","legendary"};
typedef struct { unsigned n;char id[SOM_FOUND_MAX][SOM_LOOK_ID]; } SomFoundGear;

static inline int som_gear_slot(unsigned slot){
    for(unsigned i=0;i<SOM_GEAR_SLOTS;i++)if(som_gear_slots[i]==slot)return 1;
    return 0;
}
static inline int som_found_has(const SomFoundGear *f,const char *id){
    for(unsigned i=0;i<f->n;i++)if(!strcmp(f->id[i],id))return 1;
    return 0;
}
/* 1: new */
static inline int som_found_add(SomFoundGear *f,const char *id){
    if(!som_look_id_ok(id)||f->n>=SOM_FOUND_MAX||som_found_has(f,id))return 0;
    som_look_id_set(f->id[f->n++],id);
    return 1;
}
/* Everything a look and its outfits wear. */
static inline void som_found_adopt(SomFoundGear *f,const SomAppearance a[3],const SomWardrobe w[3]){
    for(unsigned who=0;who<3u;who++){
        for(unsigned i=0;i<SOM_GEAR_SLOTS;i++)(void)som_found_add(f,a[who].item[som_gear_slots[i]].id);
        for(unsigned o=1;o<SOM_WD_COUNT;o++)if(w[who].d[o].set)
            for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)(void)som_found_add(f,w[who].d[o].item[i].id);
    }
}
/* Appended at n. The new length, 0 when it does not fit. */
static inline size_t som_found_format(const SomFoundGear *f,char *out,size_t cap,size_t n){
#define SOM_FOUND_PUT(...) do{const int m_=n<cap?snprintf(out+n,cap-n,__VA_ARGS__):-1;if(m_<0||(size_t)m_>=cap-n)return 0;n+=(size_t)m_;}while(0)
    SOM_FOUND_PUT("found %u",f->n);
    for(unsigned i=0;i<f->n;i++)SOM_FOUND_PUT("%s%s",i%8u?" ":"\nown ",f->id[i]);
    SOM_FOUND_PUT("\nend\n");
#undef SOM_FOUND_PUT
    return n;
}
/* 1: the text has such a record. What is whole in it is taken. */
static inline int som_found_parse(const char *text,SomFoundGear *f){
    memset(f,0,sizeof(*f));
    const char *p=strstr(text,"\nfound ");
    if(!p)return 0;
    for(p=strchr(p+1,'\n');p&&!strncmp(p,"\nown ",5);p=strchr(p+1,'\n')){
        const char *q=p+5;char id[32];int step=0;
        while(*q&&*q!='\n'&&sscanf(q,"%31[^ \n]%n",id,&step)==1){
            q+=step;
            if(*q!=' '&&*q!='\n')break;                         /* cut in the middle of a name */
            (void)som_found_add(f,id);
            if(*q==' ')q++;
        }
    }
    return 1;
}
/* The clothes of one look over another's body: what a preset may not bring. */
static inline void som_gear_keep(const SomAppearance *from,SomAppearance *to){
    SomDress d;som_dress_take(from,&d);som_dress_put(&d,to);
    to->item[SOM_LS_FACE]=from->item[SOM_LS_FACE];
}
static inline void som_gear_strip(SomAppearance *a){
    SomAppearance bare;som_appearance_init(&bare);som_gear_keep(&bare,a);
}

/* ---- finding --------------------------------------------------------------- */
enum { SOM_FIND_KILL,SOM_FIND_CHEST,SOM_FIND_GENERAL,SOM_FIND_BOSS,SOM_FIND_ARENA,SOM_FIND_COUNT };
static const char *const som_find_names[SOM_FIND_COUNT]={"kill","chest","general","boss","arena"};
#define SOM_FIND_DRY 30u                /* that many kills without a find: the next one has something */
static inline uint32_t som_find_mix(uint32_t v){v^=v>>16;v*=0x7FEB352Du;v^=v>>15;v*=0x846CA68Bu;return v^v>>16;}
/* Is there something at all? dry: kills since the last find. */
static inline int som_find_any(unsigned source,unsigned dry,uint32_t seed){
    const unsigned r=som_find_mix(seed^0xF14Du)%100u;
    return source==SOM_FIND_KILL?dry>=SOM_FIND_DRY||r<6u:source==SOM_FIND_CHEST?r<50u:source<SOM_FIND_COUNT;
}
/* What it is: the place in the library, or -1 when the party has everything. */
static inline int som_find_pick(const SomLookLibrary *l,const SomFoundGear *f,unsigned source,uint32_t seed){
    static const uint8_t weight[SOM_FIND_COUNT][4]={{76,21,3,0},{48,38,12,2},{0,48,42,10},{0,15,58,27},{30,42,22,6}};
    if(source>=SOM_FIND_COUNT)return -1;
    unsigned left[5]={0};
    for(unsigned i=0;i<l->count;i++)if(som_gear_slot(l->asset[i].slot)&&!som_found_has(f,l->asset[i].id))left[l->asset[i].rank%5u]++;
    unsigned r=som_find_mix(seed^0x5A11u)%100u,rank=1;
    while(rank<4u&&r>=weight[source][rank-1u]){r-=weight[source][rank-1u];rank++;}
    unsigned at=rank;
    while(at&&!left[at])at--;                                    /* nothing left of that rank: a plainer one, else a better one */
    if(!at)for(at=rank;at<5u&&!left[at];)at++;
    if(at<1u||at>4u)return -1;
    unsigned k=som_find_mix(seed^0xC0A7u)%left[at];
    for(unsigned i=0;i<l->count;i++)if(l->asset[i].rank==at&&som_gear_slot(l->asset[i].slot)&&!som_found_has(f,l->asset[i].id)&&!k--)return (int)i;
    return -1;
}

/* ---- one piece, one wearer ---------------------------------------------------- */
static inline int som_gear_wears(const SomAppearance *a,const SomWardrobe *w,const char *id){
    if(!*id)return 0;
    for(unsigned i=0;i<SOM_GEAR_SLOTS;i++)if(!strcmp(a->item[som_gear_slots[i]].id,id))return 1;
    for(unsigned o=1;o<SOM_WD_COUNT;o++)if(w->d[o].set)for(unsigned i=0;i<SOM_DRESS_SLOTS;i++)if(!strcmp(w->d[o].item[i].id,id))return 1;
    return 0;
}
/* What is there for hero who: found, and on nobody else for any occasion. */
static inline void som_found_free(const SomFoundGear *f,const SomAppearance a[3],const SomWardrobe w[3],unsigned who,SomFoundGear *out){
    memset(out,0,sizeof(*out));
    for(unsigned i=0;i<f->n;i++){
        int taken=0;
        for(unsigned k=0;k<3u;k++)taken|=k!=who&&som_gear_wears(&a[k],&w[k],f->id[i]);
        if(!taken)memcpy(out->id[out->n++],f->id[i],sizeof(f->id[0]));
    }
}
/* Looks from when one find dressed everybody: the first who wears a piece keeps it. How many went. */
static inline unsigned som_gear_once(SomAppearance a[3],SomWardrobe w[3]){
    unsigned gone=0;
    for(unsigned who=1;who<3u;who++){
        for(unsigned i=0;i<SOM_GEAR_SLOTS;i++){
            SomLookItem *t=&a[who].item[som_gear_slots[i]];
            for(unsigned k=0;k<who&&t->id[0];k++)if(som_gear_wears(&a[k],&w[k],t->id)){memset(t,0,sizeof(*t));gone++;}
        }
        for(unsigned o=1;o<SOM_WD_COUNT;o++)if(w[who].d[o].set)for(unsigned i=0;i<SOM_DRESS_SLOTS;i++){
            SomLookItem *t=&w[who].d[o].item[i];
            for(unsigned k=0;k<who&&t->id[0];k++)if(som_gear_wears(&a[k],&w[k],t->id)){memset(t,0,sizeof(*t));gone++;}
        }
    }
    return gone;
}

/* ---- wearing ----------------------------------------------------------------- */
/* The found things for a slot and hero, in the packs' order. at: which one is
 * worn, 1 the first, 0 none. How many there are. */
static inline unsigned som_gear_owned(const SomLookLibrary *l,const SomFoundGear *f,unsigned slot,unsigned who,const char *worn,
                                      int list[SOM_LOOK_ASSETS],unsigned *at){
    unsigned n=0;*at=0;
    for(unsigned i=0;i<l->count;i++)if(l->asset[i].slot==slot&&(l->asset[i].bodies>>who&1u)&&som_found_has(f,l->asset[i].id)){
        list[n++]=(int)i;
        if(!strcmp(l->asset[i].id,worn))*at=n;
    }
    return n;
}
/* The look as worn on an occasion. */
static inline SomAppearance som_gear_look(const SomAppearance *own,const SomWardrobe *w,unsigned occasion){
    SomAppearance a=*own;
    if(occasion&&occasion<SOM_WD_COUNT&&w->d[occasion].set)som_dress_put(&w->d[occasion],&a);
    return a;
}
/* The changed look goes back where it belongs. An occasion that wears the
 * usual clothes has no outfit of its own; what is on the face is always worn. */
static inline void som_gear_look_back(const SomAppearance *a,unsigned occasion,SomAppearance *own,SomWardrobe *w){
    own->item[SOM_LS_FACE]=a->item[SOM_LS_FACE];
    SomDress d,usual;som_dress_take(a,&d);
    if(!occasion||occasion>=SOM_WD_COUNT){som_dress_put(&d,own);return;}
    som_dress_take(own,&usual);
    if(memcmp(&d,&usual,sizeof(d)))w->d[occasion]=d;else memset(&w->d[occasion],0,sizeof(d));
}
/* One step through the found things of a slot; the first step is "nothing". 1: changed. */
static inline int som_gear_step(const SomLookLibrary *l,const SomFoundGear *f,SomAppearance *a,unsigned slot,unsigned who,int dir){
    int list[SOM_LOOK_ASSETS];unsigned at=0;
    SomLookItem *t=&a->item[slot];
    const unsigned n=som_gear_owned(l,f,slot,who,t->id,list,&at);
    if(!n&&!t->id[0])return 0;
    at=(at+(dir<0?n:1u))%(n+1u);
    memset(t,0,sizeof(*t));
    if(at)som_look_id_set(t->id,l->asset[list[at-1u]].id);
    return 1;
}

/* Clothes dyed in the creator while it still did that: 1 if any are. */
static inline int som_gear_dyed(const SomAppearance *a){
    for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)if(a->colour[som_dress_channels[i]].set)return 1;
    return 0;
}

/* ---- the equip menu's list ---------------------------------------------------- */
#define SOM_WEAR_ROWS (SOM_GEAR_SLOTS+2u)       /* the occasion, the slots, the class's own gear */
#define SOM_WEAR_LINES 18u
/* row: 0 occasion, 1.. slots, last: class gear. line 0 is the page's own header.
 * f: everything found; mine: what is there for this hero (som_found_free). */
static inline int som_wear_line(const SomLookLibrary *l,const SomFoundGear *f,const SomFoundGear *mine,const SomAppearance *a,unsigned who,unsigned occasion,
                                unsigned row,unsigned line,char out[33]){
    static const char *const class_gear[SOM_OUTFIT_MODES]={"shown","no headgear","hidden"};
    int list[SOM_LOOK_ASSETS];unsigned at=0;
    out[0]=0;
    if(line<1u||line>=SOM_WEAR_LINES)return 0;
    if(line==1u){
        unsigned all=0,have=0;
        for(unsigned i=0;i<l->count;i++)if(som_gear_slot(l->asset[i].slot)){all++;have+=(unsigned)som_found_has(f,l->asset[i].id);}
        snprintf(out,33,"  FOUND %u OF %u",have%1000u,all%1000u);
        return 1;
    }
    if(line<2u+SOM_WEAR_ROWS){
        const unsigned r=line-2u;const char cur=r==row?'>':' ';
        if(!r)snprintf(out,33,"%cFOR      %s",cur,som_wardrobe_names[occasion%SOM_WD_COUNT]);
        else if(r<=SOM_GEAR_SLOTS){
            const SomLookItem *t=&a->item[som_gear_slots[r-1u]];const int i=t->id[0]?som_look_find(l,t->id):-1;
            snprintf(out,33,"%c%-8s %.15s",cur,som_gear_slot_names[r-1u],!t->id[0]?"-":i<0?"(missing)":l->asset[i].name);
        }else snprintf(out,33,"%cCLASS    %s",cur,class_gear[a->outfit%SOM_OUTFIT_MODES]);
        return 1;
    }
    const unsigned note=line-(2u+SOM_WEAR_ROWS);                 /* 0 blank, 1 to 3 about the chosen row */
    if(!row){
        if(note==1u)snprintf(out,33,"  Clothes for an occasion of");
        if(note==2u)snprintf(out,33,"  their own, or always.");
    }else if(row<=SOM_GEAR_SLOTS){
        const SomLookItem *t=&a->item[som_gear_slots[row-1u]];
        const unsigned n=som_gear_owned(l,mine,som_gear_slots[row-1u],who,t->id,list,&at);
        unsigned none;
        const unsigned others=som_gear_owned(l,f,som_gear_slots[row-1u],who,"",list,&none)-n;
        const int i=t->id[0]?som_look_find(l,t->id):-1;
        if(i<0){
            if(note==1u){if(n)snprintf(out,33,"  %u found: Left, Right",n%1000u);else snprintf(out,33,others?"  All of it is on the others.":"  Nothing found for it yet.");}
            if(note==2u&&others)snprintf(out,33,"  %u on the others",others%1000u);
            else if(note==2u&&!n)snprintf(out,33,"  Monsters, chests, generals.");
        }else{
            const SomLookAsset *s=&l->asset[i];
            if(note==1u)snprintf(out,33,"  %.21s %u/%u",s->name,at%1000u,n%1000u);
            if(note==2u)snprintf(out,33,"%.32s",s->about[0]?s->about:"");
            if(note==3u){
                if(s->sided&&!s->pair)snprintf(out,33,"  %s, on the %s (Y)",som_gear_ranks[s->rank%5u],som_look_side_names[t->side%SOM_SIDES]);
                else snprintf(out,33,"  %s",som_gear_ranks[s->rank%5u]);
            }
        }
    }else{
        if(note==1u)snprintf(out,33,"  What the class itself wears;");
        if(note==2u)snprintf(out,33,"  found gear goes over it.");
        if(note==3u&&som_gear_dyed(a))snprintf(out,33,"  Y: undye your own clothes");
    }
    return 1;
}
#endif
