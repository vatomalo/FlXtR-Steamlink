/* Semantic recognition and population (src/som_tile_semantics.h,
 * src/som_population.h) on a synthetic map: no ROM data. The real-ROM half
 * is tools/som_headless/scenarios/semantic_inn.txt. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_population.h"
#include "../src/som_object_actions.h"

#define SOM_POP_SEED_TEST 0x5EED0001u

#define W 16u
#define H 12u
enum {FLOOR=0x00,WALL=0x01,UNDER=0x02,DOOR=0xC0};   /* layer-1 ids */
static uint8_t ids1[128u*128u],ids2[128u*128u];
static uint8_t attr1[256u*4u],attr2[256u*4u];

static void piece(unsigned x,unsigned y,unsigned w,unsigned h,const uint8_t *rows){
    for(unsigned r=0;r<h;r++)for(unsigned c=0;c<w;c++){
        ids2[(y+r)*128u+x+c]=rows[r*w+c];
        ids1[(y+r)*128u+x+c]=UNDER;             /* solid where the furniture stands */
    }
}
/* A 16 x 12 Dwarf room (tile set 10): walls round it, one door (a trigger)
 * at the bottom, a table, a 4-wide counter, a bed and two chairs. */
static void room(SomSemMap *m,unsigned map){
    memset(ids1,0,sizeof(ids1));memset(ids2,0,sizeof(ids2));
    memset(attr1,0,sizeof(attr1));memset(attr2,0,sizeof(attr2));
    attr1[4u*WALL]=3;attr1[4u*UNDER]=3;
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)
        ids1[y*128u+x]=(y==0||y==H-1u||x==0||x==W-1u)?WALL:FLOOR;
    ids1[(H-2u)*128u+8u]=DOOR;                  /* entry, open */
    static const uint8_t table[9]={0x86,0x87,0x88,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F};
    static const uint8_t counter[8]={0x8A,0x8B,0x8B,0x8C,0x9D,0x9E,0x9E,0x9F};
    static const uint8_t bed[6]={0xB0,0xB1,0xB2,0xB3,0xB4,0xB5};
    piece(2,4,3,3,table);
    piece(7,3,4,2,counter);
    piece(13,3,2,3,bed);
    ids2[5u*128u+1u]=0xA3;ids2[5u*128u+5u]=0xA5;   /* chairs (walkable) */
    memset(m,0,sizeof(*m));
    m->map=map;m->tileset=10;m->walk_layer=1;m->w=W;m->h=H;
    m->ids[0]=ids1;m->ids[1]=ids2;m->attr[0]=attr1;m->attr[1]=attr2;
}
static unsigned on_map(const SomWorld *w,unsigned map){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)n+=w->obj[i].state!=SOM_OBJ_FREE&&w->obj[i].map==map;
    return n;
}
/* Cells still reachable from the entries with every solid object standing. */
static unsigned reach_with_objects(const SomSemMap *m,const SomSemIndex *ix,const SomWorld *w){
    static uint8_t blocked[128u*128u/8u];
    memset(blocked,0,sizeof(blocked));
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        if(o->state==SOM_OBJ_FREE||o->map!=m->map||!(som_obj_caps(o)&SOM_OBJ_SOLID))continue;
        const unsigned bit=((unsigned)o->y>>4)*128u+((unsigned)o->x>>4);
        blocked[bit>>3]|=(uint8_t)(1u<<(bit&7u));
    }
    return som_sem_reach(m,ix,blocked);
}
static unsigned solids(const SomWorld *w,unsigned map){
    unsigned n=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w->obj[i];
        n+=o->state!=SOM_OBJ_FREE&&o->map==map&&(som_obj_caps(o)&SOM_OBJ_SOLID);
    }
    return n;
}

int main(void){
    SomSemMap m;room(&m,292);
    static SomSemIndex ix;
    memset(&ix,0,sizeof(ix));
    som_sem_build(&ix,&m);

    /* recognition */
    assert(som_sem_count(&ix,SOM_SEM_TABLE)==1&&som_sem_count(&ix,SOM_SEM_COUNTER)==1);
    assert(som_sem_count(&ix,SOM_SEM_BED)==1&&som_sem_count(&ix,SOM_SEM_CHAIR)==2);
    const SomSemAnchor *t=som_sem_at(&ix,3,5);
    assert(t&&t->type==SOM_SEM_TABLE&&t->tx==2&&t->ty==4&&t->tw==3&&t->th==3&&(t->flags&SOM_TILE_SUPPORTS_ITEMS));
    const SomSemAnchor *c=som_sem_at(&ix,9,3);
    assert(c&&c->type==SOM_SEM_COUNTER&&c->tw==4&&c->th==2);    /* the stretch closes on 0x8C */
    assert(som_sem_count(&ix,SOM_SEM_WALL_FOOT)>0);
    for(unsigned i=0;i<ix.count;i++){
        const SomSemAnchor *a=&ix.a[i];
        assert(a->id&&a->map==292);
        if(a->type!=SOM_SEM_WALL_FOOT)continue;
        assert(som_sem_open(&m,a->tx,a->ty)&&!som_sem_open(&m,a->tx,a->ty-1u));
        assert(!som_sem_protected(&ix,a->tx,a->ty));
    }
    assert(som_sem_protected(&ix,8,H-2u)&&som_sem_protected(&ix,7,H-3u)&&!som_sem_protected(&ix,3,2));
    const SomSemAnchor *near=som_sem_nearest(&ix,SOM_SEM_BED,0,0);
    assert(near&&near->tx==13);

    /* stable: the same map gives the same ids; a changed piece changes the checksum */
    static SomSemIndex again;
    memset(&again,0,sizeof(again));
    som_sem_build(&again,&m);
    assert(again.count==ix.count&&again.checksum==ix.checksum);
    for(unsigned i=0;i<ix.count;i++)assert(again.a[i].id==ix.a[i].id);
    ids2[5u*128u+1u]=0;
    assert(som_sem_checksum(&m)!=ix.checksum);
    ids2[5u*128u+1u]=0xA3;
    /* another tile set recognises no furniture */
    m.tileset=11;som_sem_build(&again,&m);m.tileset=10;
    assert(som_sem_count(&again,SOM_SEM_TABLE)==0&&som_sem_count(&again,SOM_SEM_WALL_FOOT)>0);

    const unsigned reach0=som_sem_reach(&m,&ix,NULL);
    assert(reach0>50u);

    /* population: the inn gets a lit candle on the table, on the surface, not solid */
    static SomWorld w;som_world_init(&w);
    SomPopReport rep;
    const unsigned made=som_population_run(&w,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,&rep);
    assert(made>0&&made==rep.made&&on_map(&w,292)==made);
    int candle_on_table=0;
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w.obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        assert(o->origin&&som_world_was_placed(&w,o->origin));
        if(o->kind==SOM_OBJ_KIND_CANDLE&&(o->x>>4)>=2&&(o->x>>4)<=4&&(o->y>>4)>=4&&(o->y>>4)<=6){
            candle_on_table=1;
            assert((o->flags&SOM_OBJF_LIT)&&(o->flags&SOM_OBJF_SURFACE)&&!(som_obj_caps(o)&SOM_OBJ_SOLID));
            assert(som_obj_shining(&w,o));
        }
    }
    assert(candle_on_table);
    assert(rep.made+rep.rolled_out+rep.refused_nav>=w.placed_count);

    /* deterministic: a fresh world makes the same objects in the same places */
    static SomWorld w2;som_world_init(&w2);
    assert(som_population_run(&w2,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,NULL)==made);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)
        assert(w.obj[i].kind==w2.obj[i].kind&&w.obj[i].x==w2.obj[i].x&&w.obj[i].y==w2.obj[i].y&&
               w.obj[i].origin==w2.obj[i].origin&&w.obj[i].item==w2.obj[i].item);
    assert(w.placed_count==w2.placed_count);

    /* idempotent: populating again makes nothing */
    assert(som_population_run(&w,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,&rep)==0&&rep.kept>0);

    /* runtime wins: an eaten item and a moved candle stay so */
    uint32_t eaten=0,moved=0;
    for(unsigned i=0;i<SOM_OBJ_MAX&&(!eaten||!moved);i++){
        SomWorldObject *o=&w.obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        if(!eaten&&o->kind==SOM_OBJ_KIND_ITEM){eaten=o->origin;som_world_remove(&w,o->id);}
        else if(!moved&&o->kind==SOM_OBJ_KIND_CANDLE){moved=o->id;o->x=100;o->y=150;o->flags&=(uint8_t)~SOM_OBJF_LIT;}
    }
    assert(eaten&&moved);
    assert(som_population_run(&w,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,NULL)==0);
    assert(on_map(&w,292)==made-1u);

    /* persistence (format 3): objects, origins and the placement keys survive */
    static char text[SOM_OBJ_MAX*160u+SOM_POP_KEYS*12u+64u];
    assert(som_world_save_text(&w,text,sizeof(text))&&!strncmp(text,"SOMWORLD 4 ",11));
    static SomWorld r;
    assert(som_world_load_text(&r,text));
    assert(r.placed_count==w.placed_count&&som_world_was_placed(&r,eaten));
    const SomWorldObject *mc=som_world_find(&r,moved);
    assert(mc&&mc->x==100&&mc->y==150&&!(mc->flags&SOM_OBJF_LIT)&&mc->origin);
    assert(som_population_run(&r,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,NULL)==0);
    /* format 2 (no origin, no keys) still loads */
    assert(som_world_load_text(&r,"SOMWORLD 2 5\n3 292 0 0 0 1 4 4 255 0 40 40 0 0 255 0 0 0\n")&&
           som_world_find(&r,3)&&som_world_find(&r,3)->origin==0&&r.placed_count==0);

    /* the debug clear forgets the map and makes it again, the same way */
    static SomWorld cl;som_world_init(&cl);
    som_population_run(&cl,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,NULL);
    const unsigned keys=cl.placed_count;
    assert(som_population_clear(&cl,292,&ix)==made&&cl.placed_count==0&&on_map(&cl,292)==0);
    assert(som_population_run(&cl,&m,&ix,SOM_POP_INN,SOM_POP_SEED_TEST,NULL,NULL)==made&&cl.placed_count==keys);

    /* protected maps (many villagers, a boss room) are left alone */
    SomSemMap pm=m;pm.map=290;
    static SomWorld pw;som_world_init(&pw);
    assert(som_population_run(&pw,&pm,&ix,SOM_POP_CAVE,SOM_POP_SEED_TEST,NULL,NULL)==0&&pw.placed_count==0);

    /* navigation, over many layouts: solid objects never cut the map off the
     * entry, never stand on protected cells, never near an actor */
    unsigned any_solid=0;
    SomPopActors act={{8*16+8},{6*16+8},1};
    for(uint32_t seed=1;seed<=60u;seed++){
        static SomWorld nw;som_world_init(&nw);
        for(unsigned p=0;p<2u;p++){
            const unsigned profile=p?SOM_POP_CAVE:SOM_POP_BLACKSMITH;
            som_population_run(&nw,&m,&ix,profile,seed,&act,NULL);
            som_population_run(&nw,&m,&ix,profile,seed+1000u,&act,NULL);   /* a second pass adds more */
        }
        const unsigned n=solids(&nw,292);
        any_solid+=n;
        assert(reach_with_objects(&m,&ix,&nw)+n>=reach0);
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&nw.obj[i];
            if(o->state==SOM_OBJ_FREE||!(som_obj_caps(o)&SOM_OBJ_SOLID))continue;
            assert(som_sem_open(&m,(unsigned)o->x>>4,(unsigned)o->y>>4));
            assert(!som_sem_protected(&ix,(unsigned)o->x>>4,(unsigned)o->y>>4));
            assert(!som_pop_near_actor(&act,o->x,o->y));
        }
    }
    assert(any_solid>0);

    /* a dead-end corridor: the only entry at one end, so a barrel anywhere
     * along it would cut the rest off; every solid placement is refused */
    memset(ids1,0,sizeof(ids1));memset(ids2,0,sizeof(ids2));
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)ids1[y*128u+x]=WALL;
    for(unsigned x=1;x<W-1u;x++)ids1[5u*128u+x]=FLOOR;
    ids1[5u*128u+1u]=DOOR;
    SomSemMap cm=m;cm.map=73;
    static SomSemIndex cix;memset(&cix,0,sizeof(cix));
    som_sem_build(&cix,&cm);
    const unsigned creach=som_sem_reach(&cm,&cix,NULL);
    assert(creach==W-2u&&som_sem_count(&cix,SOM_SEM_WALL_FOOT)>0);
    unsigned refused=0;
    for(uint32_t seed=1;seed<=40u;seed++){
        static SomWorld cw;som_world_init(&cw);
        som_population_run(&cw,&cm,&cix,SOM_POP_CAVE,seed,NULL,&rep);
        refused+=rep.refused_nav;
        /* only the far end may hold a solid object (cutting nothing else off) */
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&cw.obj[i];
            if(o->state!=SOM_OBJ_FREE&&(som_obj_caps(o)&SOM_OBJ_SOLID))assert(((unsigned)o->x>>4)==W-2u);
        }
        assert(reach_with_objects(&cm,&cix,&cw)+solids(&cw,73)>=creach);
    }
    assert(refused>0);

    /* outdoors: woodland/field combat maps get the forest profile unless authored; nothing solid */
    assert(som_pop_profile_auto(130,2,1)==SOM_POP_FOREST&&som_pop_profile_auto(23,1,1)==SOM_POP_FOREST);
    assert(som_pop_profile_auto(130,2,0)==SOM_POP_NONE&&som_pop_profile_auto(500,10,1)==SOM_POP_NONE);
    assert(som_pop_profile_auto(285,10,1)==SOM_POP_CAVE&&som_pop_profile_auto(292,1,1)==SOM_POP_INN);
    for(unsigned r=0;r<SOM_POP_CLUSTERS;r++){
        if(som_pop_clusters[r].profile!=SOM_POP_FOREST)continue;
        for(unsigned k=0;k<som_pop_clusters[r].slots;k++){
            const SomPopSlot *sl=&som_pop_clusters[r].slot[k];
            assert(!(sl->flags&SOM_SLOT_SOLID)&&!(som_obj_def(sl->kind)->caps&SOM_OBJ_SOLID)&&som_obj_kind_playable(sl->kind));
        }
    }
    printf("PASS: semantic recognition (table, counter, bed, chairs, wall feet, protected cells), "
           "population (deterministic, idempotent, persistent, navigation-safe)\n");
    return 0;
}
