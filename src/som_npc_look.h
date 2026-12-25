#ifndef FLXTR_SOM_NPC_LOOK_H
#define FLXTR_SOM_NPC_LOOK_H
/* Townsfolk as persons: two villagers of one kind share the game's picture
 * and its palette line, but not their hair, their clothes or what they carry.
 * A person's look follows from who they are (sc_id: map, record, kind), so it
 * is the same on every visit and needs no save; where they live, what they do,
 * their character and what they think of the party take part in it.
 *
 * The picture's colours are read as the boy's (hair 2-4, skin 5-7, clothes
 * 11-14, white 15) and dressed by the party's own compositor
 * (som_look_comp.h), so every asset, socket and rule is the same. The game's
 * pixels stay the game's: hair and cloth are repainted where they show, no
 * silhouette is cut, so there are no body shapes and no other hairstyles here. */
#include "som_look_comp.h"
#include "som_society.h"
/* What each colour of a kind's palette is: o outline, h hair, s skin, c and d
 * clothes that vary, x left as the game has it (metal, hats, eyes), w white.
 * `wear`: what suits the picture: b a bare man's face, h a bare head, n a
 * neck that shows, w a waist. Nothing where a robe,
 * a hood or a turban leaves no place for it. */
typedef struct { uint8_t kind;char role[16];const char *wear; } SomNpcKind;
static const SomNpcKind som_npc_kinds[]={
    {0xB6,"oxxxssscccxxxxw",""},    {0xB7,"oxxxssscccxxxxw",""},           /* guards: the sash */
    {0xBB,"occcsshhhdddxxw",""},    {0xBC,"ohhhsscccdddxxw","h"},        /* well-to-do */
    {0x9A,"oxxxssxxxcccxxw",""},    {0xCF,"oxxxsssxxxcccxw",""},          /* dwarf, merchant */
    {0x9F,"oxxxcccxxxsssxw",""},    {0xAA,"occcsssdddxxxxw","b"},
    {0xC2,"ohhhssscccxxxxw","bn"},  {0xC3,"ohhhsssxxxcccxw","n"},
    {0xC4,"ohhhssdddxxxccw","bhnw"},{0xC5,"odddsshhhcccxxw",""},
    {0xC6,"oxxxsshhhcccxxw","h"},   {0xC7,"ohhhssxxxcccxxw",""},
    {0xC8,"oxxxssccchhhxxw","h"},   {0xC9,"occcsshhhdddxxw",""},
    {0xCA,"occcsshhhxxxddw",""},
};
static inline const SomNpcKind *som_npc_kind(unsigned kind){
    for(unsigned i=0;i<sizeof(som_npc_kinds)/sizeof(som_npc_kinds[0]);i++)if(som_npc_kinds[i].kind==kind)return &som_npc_kinds[i];
    return NULL;
}
typedef struct {
    SomAppearance look;                   /* items, skin and eyes: the party's own format */
    SomLookColour hair,cloth[2];          /* on the kind's hair and cloth colours */
} SomNpcPerson;
static inline SomLookColour som_npc_rgb(uint32_t c){return (SomLookColour){1,(uint8_t)(c>>16),(uint8_t)(c>>8),(uint8_t)c};}
/* `confidence` 0..1 (sc_traits), `party` -4..4 (what they think of us) */
static inline void som_npc_person(uint32_t id,unsigned kind,float confidence,int party,const SomLookLibrary *lib,SomNpcPerson *p){
    static const uint32_t hair[]={0x3A2A22,0x6A4024,0x8C5A2C,0xC08A3C,0xE0C070,0xA83E22,0x50505C,0xB8B8C0};
    /* every village wears its own four dyes, whoever lives there */
    static const uint32_t dye[]={0x8E3A34,0xB4683A,0xC49A3C,0x5E7A34,0x2F6E5A,0x3A6A9C,0x4A4A8C,0x7C4684,0xA8506C,0x7A5C40,0x9A9078,0x4A5A64};
    const SomNpcKind *k=som_npc_kind(kind);
    memset(p,0,sizeof(*p));som_appearance_init(&p->look);
    if(!k||!id)return;
    const unsigned map=(id-1u)>>14;
    const uint32_t h=sc_mix(id,0x4C4Bu),g=sc_mix(id,0x5745u);
    const unsigned dyes=(unsigned)(sizeof(dye)/sizeof(dye[0]));
    const unsigned home=sc_mix(map,0x5649u)%dyes;
    if(h%4u&&strchr(k->role,'h'))p->hair=som_npc_rgb(hair[(h>>4)%(sc_calling(kind)==SC_NOBLE?8u:7u)]);    /* one in four as the game has them */
    for(unsigned i=0;i<2u;i++){
        uint32_t c=dye[(home+5u*((h>>(8u+4u*i))&3u)+i)%dyes];
        /* the shy go in quiet colours */
        if(confidence<0.4f){const unsigned y=((c>>16&255u)*77u+(c>>8&255u)*150u+(c&255u)*29u)>>8;uint32_t q=0;
            for(int s=16;s>=0;s-=8)q=q<<8|(((c>>s&255u)*2u+y)/3u);
            c=q;}
        if(sc_calling(kind)==SC_GUARD)c=dye[home];           /* the watch wears its village's colour */
        if(strchr(k->role,i?'d':'c')&&(sc_calling(kind)==SC_GUARD||(h>>(16u+2u*i)&3u)))p->cloth[i]=som_npc_rgb(c);
    }
    #define SOM_NPC_WEAR(where,name,tint) do{const int a_=som_look_find(lib,name);if(a_>=0&&lib->asset[a_].slot==(where)){\
        som_look_id_set(p->look.item[where].id,name);p->look.item[where].side=(uint8_t)(g>>28&1u);if(tint)p->look.item[where].colour=som_npc_rgb(tint);}}while(0)
    if(strchr(k->wear,'b')&&g%3u==0u)SOM_NPC_WEAR(SOM_LS_BEARD,g>>4&1u?"beard.short":"beard.moustache",0u);
    if(strchr(k->wear,'h')){
        if(party>=2)SOM_NPC_WEAR(SOM_LS_ORNAMENT,"orn.flower",0u);           /* fond of the party: dressed up */
        else if((g>>6)%4u==0u)SOM_NPC_WEAR(SOM_LS_HEAD,"head.bandana",dye[(home+(g>>8)%4u)%dyes]);
    }
    if(strchr(k->wear,'n')&&(g>>10)%3u==0u)SOM_NPC_WEAR(SOM_LS_NECK,"neck.scarf",dye[(home+5u*((g>>12)&3u))%dyes]);
    if(strchr(k->wear,'w')&&(g>>14)%3u==0u)SOM_NPC_WEAR(SOM_LS_WAIST,"waist.satchel",0u);
    #undef SOM_NPC_WEAR
}
#define SOM_NPC_PIXELS 900u
typedef struct { int8_t x,y;uint8_t r,g,b,native; } SomNpcPixel;     /* native: the game's colour under it, 0 none */
typedef struct { unsigned n;SomNpcPixel px[SOM_NPC_PIXELS]; } SomNpcFrame;
/* Dresses a picture in the kind's own colours. `pal`: its sixteen live ones. 1: something changed. */
static inline int som_npc_dress(const uint8_t raw[SOM_RIG_BOX][SOM_RIG_BOX],const uint8_t pal[32],unsigned kind,unsigned hint,unsigned sway,
                                const SomNpcPerson *p,const SomLookLibrary *lib,SomNpcFrame *f){
    static SomLookCache cache;                             /* only its working space: the caller keeps finished pictures */
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];
    f->n=0;
    const SomNpcKind *k=som_npc_kind(kind);
    if(!k)return 0;
    /* dark to light within each part */
    uint8_t rgb[16][3],as[16]={0},mine[32]={0},want[16][3];uint8_t luma[16],paint[16]={0};
    for(unsigned c=0;c<16u;c++){som_look_pal_rgb(pal,c,rgb[c]);luma[c]=(uint8_t)som_look_luma(rgb[c]);memcpy(want[c],rgb[c],3);}
    for(unsigned c=1;c<16u;c++){
        const char part=(char)tolower((unsigned char)k->role[c-1u]);
        unsigned below=0,all=0;
        for(unsigned i=1;i<16u;i++)if(tolower((unsigned char)k->role[i-1u])==part){all++;below+=luma[i]<luma[c]||(luma[i]==luma[c]&&i<c);}
        const unsigned third=all>1u?below*2u/(all-1u):1u;
        as[c]=(uint8_t)(part=='o'?1u:part=='h'?2u+third:part=='s'?(all==2u?6u+below:5u+third):part=='w'?15u:part=='d'?13u:11u+(third>1u));
        const SomLookColour *to=part=='h'?&p->hair:part=='c'?&p->cloth[0]:part=='d'?&p->cloth[1]:NULL;
        if(!to||!to->set)continue;
        uint8_t ramp[3][3];som_look_ramp(to,ramp);
        memcpy(want[c],ramp[all==1u?1u:all==2u?(below?2u:0u):third],3);paint[c]=1;
    }
    int any=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){const unsigned c=raw[y][x]&15u;img[y][x]=as[c];any|=c!=0;}
    if(!any)return 0;
    for(unsigned c=1;c<16u;c++){                            /* the boy's sixteen as this person's (repainted ones included) */
        const unsigned v=(want[c][0]>>3)|(unsigned)(want[c][1]>>3)<<5|(unsigned)(want[c][2]>>3)<<10;
        mine[2u*as[c]]=(uint8_t)v;mine[2u*as[c]+1u]=(uint8_t)(v>>8);
    }
    static uint8_t seen[SOM_EDIT_BOX][SOM_EDIT_BOX];memset(seen,0,sizeof(seen));
    if(som_look_active(lib,&p->look)){
        SomLookInput in={(const uint8_t(*)[SOM_RIG_BOX])img,NULL,mine,&p->look,lib,0u,hint,0u,sway,255u,NULL};
        memset(cache.known,0,sizeof(cache.known));
        const SomLookFrame *d=som_look_dress(&cache,&in,0);
        for(unsigned i=0;d&&i<d->n&&f->n<SOM_NPC_PIXELS;i++){
            const SomLookPixel *q=&d->px[i];
            const int in_box=q->x>=0&&q->y>=0&&q->x<SOM_RIG_BOX&&q->y<SOM_RIG_BOX;
            f->px[f->n++]=(SomNpcPixel){q->x,q->y,q->r,q->g,q->b,(uint8_t)(in_box?raw[q->y][q->x]&15u:0u)};
            seen[q->y+SOM_EDIT_MARGIN][q->x+SOM_EDIT_MARGIN]=1;
        }
    }
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
        const unsigned c=raw[y][x]&15u;
        if(!c||!paint[c]||seen[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]||f->n>=SOM_NPC_PIXELS)continue;
        f->px[f->n++]=(SomNpcPixel){(int8_t)x,(int8_t)y,want[c][0],want[c][1],want[c][2],(uint8_t)c};
    }
    return f->n!=0;
}
#endif
