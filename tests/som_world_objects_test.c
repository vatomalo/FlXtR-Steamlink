/* World objects, materials, attacks and the shatter effect
 * (src/som_world_objects.h, som_materials.h, som_env_interact.h,
 * som_destruction_fx.h). The real-ROM half is
 * tools/som_headless/scenarios/barrel_*.txt. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/som_destruction_fx.h"

static uint8_t ram[0x20000];
static void put16(uint8_t *p,unsigned v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
static uint8_t *actor(unsigned k){return ram+0xE000u+0x200u*k;}
static void hero(unsigned who,unsigned x,unsigned y,unsigned type){
    uint8_t *h=actor(who);memset(h,0,0x200);h[0]=1;h[0x10]=2;h[0x068]=(uint8_t)type;put16(h+2,x);put16(h+4,y);
}
/* a fist jab's box: 24 x 16, 12 px ahead, 15 up */
static void jab(unsigned who,int on,unsigned variant){
    uint8_t *h=actor(who);
    h[0xC0]=12;h[0xC1]=(uint8_t)-15;h[0xC2]=(uint8_t)(on?24:0);h[0xC3]=(uint8_t)(on?16:0);
    h[0x11]=(uint8_t)variant;h[0x1C]=on?0x20:0;
}
/* synthetic 10-character picture: a solid 24 x 28 block in colours 1-5 */
static uint8_t chars[SOM_BARREL_BYTES];
static void make_chars(void){
    memset(chars,0,sizeof(chars));
    for(unsigned c=0;c<10u;c++)for(unsigned y=0;y<8u;y++){
        const unsigned v=1u+(c+y)%5u;
        chars[32u*c+2u*y]=(v&1u)?0xFF:0;chars[32u*c+2u*y+1u]=(v&2u)?0xFF:0;chars[32u*c+16u+2u*y]=(v&4u)?0xFF:0;
    }
}

int main(void){
    SomWorld w;som_world_init(&w);
    SomEnvSwings sw;memset(&sw,0,sizeof(sw));
    SomEnvAttack a;SomWorldObject *hit[4];uint8_t res[4];

    /* 1. spawn: own id, map, layer, material, durability */
    SomWorldObject *b=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,212,410,3);
    assert(b&&b->id==1u&&b->map==52u&&b->material==SOM_MATERIAL_WOOD&&b->durability==4u&&b->state==SOM_OBJ_INTACT);
    assert(som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,300,410,SOM_OBJ_NONE)->id==2u);
    assert(!som_world_spawn(&w,SOM_OBJ_KINDS,52,0,0,0,0));
    /* past the draw cap (undrawn): a solid barrel does not block, no invisible wall */
    assert(som_world_blocks(&w,52,0,212,410));
    /* Wave F (spec 22): rendering never changes physics: undrawn, it still blocks */
    b->undrawn=1;assert(som_world_blocks(&w,52,0,212,410));
    b->undrawn=0;
    /* a caller's own exclusion (ignore) is the only way out of the test */
    b->ignore=1;assert(!som_world_blocks(&w,52,0,212,410));
    b->ignore=0;assert(som_world_blocks(&w,52,0,212,410));

    /* materials: data, not branches */
    assert(som_material_damage(SOM_MATERIAL_WOOD,0,0)==1u);                                   /* fists */
    assert(som_material_damage(SOM_MATERIAL_WOOD,0,som_env_caps_for(1))==2u);                 /* Monk fists */
    assert(som_material_damage(SOM_MATERIAL_WOOD,1,som_env_caps_for(0))==4u);                 /* Swordmaster */
    assert(som_material_damage(SOM_MATERIAL_WOOD,2,0)==4u);                                   /* axe */
    assert(som_material_damage(SOM_MATERIAL_STONE,0,som_env_caps_for(1))==0u);                /* fists on stone */
    assert(som_material_damage(SOM_MATERIAL_CERAMIC,0,som_env_caps_for(2))==2u);              /* Ninja, fragile */
    assert(som_material_damage(SOM_MATERIAL_WOOD,9,0)==0u);
    assert(som_material_reaction(SOM_MATERIAL_WOOD,SOM_ELEMENT_FIRE)==SOM_REACT_IGNITE);
    assert(som_material_reaction(SOM_MATERIAL_STONE,SOM_ELEMENT_FIRE)==SOM_REACT_NONE);
    assert(som_material_reaction(SOM_MATERIAL_METAL,SOM_ELEMENT_LIGHTNING)==SOM_REACT_CONDUCT);
    assert(som_material_reaction(SOM_MATERIAL_ICE,SOM_ELEMENT_FIRE)==SOM_REACT_MELT);
    for(unsigned m=1;m<SOM_MATERIAL_COUNT;m++)assert(som_materials[m].name&&som_materials[m].durability);

    /* 3./4./5. a Monk jab (P1): one hit per swing however long the box overlaps */
    hero(0,188,410,0);jab(0,1,0);
    assert(som_env_attack_of(ram,0,1,&sw,&a)&&a.attacker==0u&&a.weapon_type==0u&&a.x==200&&a.y==395);
    const uint32_t first=a.attack_id;
    assert(som_world_attack(&w,52,&a,100,hit,res,4)==1u&&hit[0]==b&&res[0]==SOM_HIT_DAMAGED);
    assert(b->durability==2u&&b->state==SOM_OBJ_DAMAGED&&b->shake_until==108ul);
    for(int f=0;f<10;f++){                             /* the same box, frame after frame */
        assert(som_env_attack_of(ram,0,1,&sw,&a)&&a.attack_id==first);
        som_world_attack(&w,52,&a,101,hit,res,4);
    }
    assert(b->durability==2u);
    /* a wrong map or layer is never hit */
    jab(0,0,0);som_env_attack_of(ram,0,1,&sw,&a);jab(0,1,0);som_env_attack_of(ram,0,1,&sw,&a);
    assert(som_world_attack(&w,53,&a,120,hit,res,4)==0u);
    SomEnvAttack up=a;up.layer=1;up.attack_id++;
    assert(som_world_attack(&w,52,&up,120,hit,res,4)==0u);
    /* the next swing (box down and up again) breaks it */
    assert(a.attack_id!=first);
    assert(som_world_attack(&w,52,&a,121,hit,res,4)==1u&&res[0]==SOM_HIT_DESTROYED);
    assert(b->state==SOM_OBJ_DESTROYED&&b->durability==0u&&b->broke_at==121ul);
    /* a destroyed object takes no more hits */
    jab(0,1,4);assert(som_env_attack_of(ram,0,1,&sw,&a));
    assert(som_world_attack(&w,52,&a,130,hit,res,4)==0u);
    /* a new attack while the box stays up (combo variant change) is a new id */
    const uint32_t before=a.attack_id;jab(0,1,5);som_env_attack_of(ram,0,1,&sw,&a);assert(a.attack_id!=before);

    /* non-Monk fists: four jabs; a resisted hit (whip on stone) does nothing */
    SomWorldObject *c=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,212,410,SOM_OBJ_NONE);
    for(unsigned i=0;i<4u;i++){
        jab(0,0,0);som_env_attack_of(ram,0,SOM_ENV_CLASSES,&sw,&a);jab(0,1,0);
        assert(som_env_attack_of(ram,0,SOM_ENV_CLASSES,&sw,&a)&&a.capabilities==0u);
        som_world_attack(&w,52,&a,200+i,hit,res,4);
        assert(c->durability==3u-i||(i==3u&&c->state==SOM_OBJ_DESTROYED));
    }
    c->state=SOM_OBJ_INTACT;c->durability=4;c->material=SOM_MATERIAL_STONE;c->shake_until=0;
    jab(0,0,0);som_env_attack_of(ram,0,1,&sw,&a);jab(0,1,0);som_env_attack_of(ram,0,1,&sw,&a);
    assert(som_world_attack(&w,52,&a,300,hit,res,4)==1u&&res[0]==SOM_HIT_RESISTED&&c->durability==4u&&!c->shake_until);
    som_world_remove(&w,c->id);

    /* 13. P1, P2, P3: each box hits as its own member, ids never shared */
    SomWorldObject *d=som_world_spawn(&w,SOM_OBJ_KIND_BARREL,52,0,612,410,SOM_OBJ_NONE);
    hero(1,588,410,0);jab(1,1,0);hero(2,588,410,1);jab(2,1,0);
    SomEnvAttack g,s;
    assert(som_env_attack_of(ram,1,1,&sw,&g)&&som_env_attack_of(ram,2,0,&sw,&s));
    assert(g.attacker==1u&&s.attacker==2u&&g.attack_id!=s.attack_id);
    som_world_attack(&w,52,&g,400,hit,res,4);
    assert(d->durability==2u&&d->hit_by==1u);
    som_world_attack(&w,52,&s,400,hit,res,4);              /* sprite's sword, same frame */
    assert(d->state==SOM_OBJ_DESTROYED&&d->hit_by==2u);
    hero(1,0,0,0);actor(1)[0]=0;assert(!som_env_attack_of(ram,1,1,&sw,&g));   /* not in play */

    /* 9. collision: feet cannot enter; the free axis still moves (slide) */
    memset(ram,0,sizeof(ram));
    SomWorld cw;som_world_init(&cw);
    SomWorldObject *e=som_world_spawn(&cw,SOM_OBJ_KIND_BARREL,52,0,212,410,SOM_OBJ_NONE);
    hero(0,198,410,0);som_world_before(&cw,ram);
    put16(actor(0)+2,204);                                 /* the game walked him in */
    assert(som_world_collide(&cw,ram,52)==1u&&actor(0)[2]==198);
    hero(0,198,408,0);som_world_before(&cw,ram);
    put16(actor(0)+2,204);put16(actor(0)+4,406);           /* diagonal into it: keeps the y move */
    assert(som_world_collide(&cw,ram,52)==1u);
    assert((actor(0)[2]|actor(0)[3]<<8)==198&&(actor(0)[4]|actor(0)[5]<<8)==406);
    /* monsters too (objects at E600..) */
    uint8_t *m=actor(3);m[0]=1;put16(m+2,230);put16(m+4,410);som_world_before(&cw,ram);
    put16(m+2,220);assert(som_world_collide(&cw,ram,52)==1u&&(m[2]|m[3]<<8)==230);
    /* other map or layer: no wall */
    hero(0,198,410,0);som_world_before(&cw,ram);put16(actor(0)+2,212);
    assert(som_world_collide(&cw,ram,53)==0u);
    actor(0)[0x0B]=0x80;som_world_before(&cw,ram);put16(actor(0)+2,212);
    assert(som_world_collide(&cw,ram,52)==0u);
    /* someone already inside (spawned on him) can walk out */
    actor(0)[0x0B]=0;hero(0,212,410,0);som_world_before(&cw,ram);put16(actor(0)+2,214);
    assert(som_world_collide(&cw,ram,52)==0u);
    /* broken: the way is open */
    e->state=SOM_OBJ_DESTROYED;
    hero(0,198,410,0);som_world_before(&cw,ram);put16(actor(0)+2,212);
    assert(som_world_collide(&cw,ram,52)==0u&&(actor(0)[2]|actor(0)[3]<<8)==212);

    /* 11./12. persistence: text round trip; runtime fields not kept */
    static char text[4096];
    w.obj[0].released=1;
    const size_t n=som_world_save_text(&w,text,sizeof(text));
    assert(n&&!strncmp(text,"SOMWORLD 4 ",11));
    SomWorld r;assert(som_world_load_text(&r,text));
    assert(r.next_id==w.next_id);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&w.obj[i];
        if(o->state==SOM_OBJ_FREE)continue;
        const SomWorldObject *q=som_world_find(&r,o->id);
        assert(q&&q->map==o->map&&q->state==o->state&&q->durability==o->durability&&q->x==o->x&&
               q->y==o->y&&q->contents==o->contents&&q->released==o->released&&q->material==o->material);
        assert(!q->shake_until&&!q->last_attack[0]);
    }
    /* a later format, garbage, a damaged checksum, another ROM: refused, and
     * the world loaded before is left exactly as it was (transactional) */
    const uint32_t kept_next=r.next_id;const unsigned kept=som_world_active_count(&r);
    int why=0;
    assert(!som_world_load_text_ex(&r,"SOMWORLD 5 5\n1 52 0 0 1 1 4 4 255 0 1 1\n",0,&why)&&why==SOM_WL_FORMAT);
    assert(r.next_id==kept_next&&som_world_active_count(&r)==kept);
    assert(!som_world_load_text(&r,"garbage")&&!som_world_load_text(&r,NULL));
    assert(som_world_load_text(&r,"SOMWORLD 1 3\n7 52 0 30 1 1 4 4 255 0 1 1\n1 52 0 0 1 1 9 4 255 0 1 1\n2 52 0 0 1 3 0 4 0 1 5 6\n"));
    assert(!som_world_find(&r,7)&&!som_world_find(&r,1)&&som_world_find(&r,2)&&r.next_id==3u);  /* bad rows dropped */
    assert(som_world_load_text(&r,"SOMWORLD 1 1\n9 52 0 0 1 1 4 4 255 0 1 1\n")&&r.next_id==10u);  /* ids never reused */

    /* reset and remove; a full registry refuses */
    assert(som_world_reset_map(&w,52)==3u&&b->state==SOM_OBJ_INTACT&&b->durability==4u&&!b->released);
    assert(som_world_remove(&w,b->id)&&!som_world_find(&w,1)&&!som_world_remove(&w,1));
    SomWorld full;som_world_init(&full);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)assert(som_world_spawn(&full,0,1,0,0,0,SOM_OBJ_NONE));
    assert(!som_world_spawn(&full,0,1,0,0,0,SOM_OBJ_NONE));

    /* 2. the picture: decoded from the ten ROM characters, checked */
    make_chars();
    SomObjArt art;
    assert(!som_obj_art_barrel(&art,chars,0x12345678u));     /* another ROM: refused */
    assert(!som_obj_art_barrel(&art,NULL,0));
    assert(som_obj_art_barrel(&art,chars,som_obj_fnv(chars,SOM_BARREL_BYTES))&&art.ready);
    assert(art.px[0][0]==1u&&art.px[0][16]==1u+4u%5u);          /* char 4 at top right */
    assert(art.px[16][16]==art.px[16][7]);                       /* mirrored char 6 */
    assert(art.bottom==31&&art.rgb[1][0]==24&&art.rgb[2][0]==66&&art.rgb[2][1]==49); /* 0x0C63, 0x08C8 */

    /* 6./8./17. shatter: chips in material colours only, bounded, ends */
    SomFxPool pool;som_fx_clear(&pool);
    SomWorldObject o=*som_world_find(&w,2);o.state=SOM_OBJ_DESTROYED;
    SomFxShatter *f=som_fx_shatter(&pool,&o,&art,1000);
    assert(f->active&&f->count==SOM_FX_CHIPS&&som_fx_active(&pool)==1u);
    assert(som_fx_ramp(SOM_MATERIAL_WOOD,3)==som_materials[SOM_MATERIAL_WOOD].ramp[1]);
    assert(som_fx_ramp(SOM_MATERIAL_VEGETATION,3)==som_materials[SOM_MATERIAL_VEGETATION].ramp[1]);
    const int32_t y0=f->chip[0].y;
    for(unsigned long t=1001;t<1001+SOM_FX_FRAMES;t++)som_fx_step(&pool,t);
    assert(!som_fx_active(&pool));
    for(unsigned k=0;k<f->count;k++)assert(f->chip[k].y<=f->chip[k].floor);   /* never under the floor */
    (void)y0;
    for(unsigned long t=0;t<1000;t++)som_fx_shatter(&pool,&o,&art,2000+t);     /* no growth */
    assert(som_fx_active(&pool)==SOM_FX_MAX);
    som_fx_clear(&pool);

    /* drawing: occlusion by scenery and by actors in front; RGB565 frame */
    enum{W=256,H=224};
    static uint16_t frame[W*H];static uint8_t depth[W*H];
    for(unsigned i=0;i<W*H;i++){frame[i]=0x1234;depth[i]=42;}       /* BG1 low everywhere */
    for(unsigned y=100;y<104;y++)for(unsigned x=120;x<124;x++)depth[y*W+x]=46;   /* foreground tile */
    for(unsigned y=110;y<114;y++)for(unsigned x=120;x<124;x++)depth[y*W+x]=44;   /* sprite pixels */
    for(unsigned y=90;y<94;y++)for(unsigned x=130;x<134;x++)depth[y*W+x]=48;     /* sprite of one behind */
    SomFxBox front={110,105,130,130};
    SomFxTarget t={(uint8_t*)frame,W,H,W*2,2 /* RGB565 */,1,1,depth,W,&front,1,0};
    SomWorldObject drawn=o;drawn.state=SOM_OBJ_INTACT;drawn.durability=drawn.max_durability=4;
    som_fx_draw_object(&t,&art,&drawn,124,120,0);       /* foot at (124,120): art spans 112..135, 88..119 */
    assert(frame[100*W+121]==0x1234);                    /* scenery in front kept */
    assert(frame[111*W+121]==0x1234);                    /* the actor in front kept */
    assert(frame[91*W+131]!=0x1234);                     /* an actor behind is covered */
    assert(frame[95*W+125]!=0x1234);                     /* plain barrel */
    /* no depth (camera without a mask): drawn everywhere */
    SomFxTarget nod=t;nod.depth=NULL;
    for(unsigned i=0;i<W*H;i++)frame[i]=0x1234;
    som_fx_draw_object(&nod,&art,&drawn,124,120,0);
    assert(frame[100*W+121]!=0x1234);
    /* 7. nothing outside the object changed (nearby grass keeps its colours) */
    for(unsigned y=0;y<H;y++)for(unsigned x=0;x<W;x++)
        if(x<112||x>=136||y<88||y>119)assert(frame[y*W+x]==0x1234);
    /* 15. HD frame (512 wide): the same picture, pixel doubled, same place */
    static uint16_t hd[512*448];for(unsigned i=0;i<512u*448u;i++)hd[i]=0x1234;
    SomFxTarget ht={(uint8_t*)hd,512,448,1024,2,2,2,NULL,0,NULL,0,0};
    som_fx_draw_object(&ht,&art,&drawn,124,120,0);
    for(unsigned y=88;y<=119;y++)for(unsigned x=112;x<136;x++)
        assert(hd[(2*y)*512+2*x]==frame[y*W+x]&&hd[(2*y+1)*512+2*x+1]==frame[y*W+x]);
    /* off screen: no write past the frame */
    som_fx_draw_object(&nod,&art,&drawn,-100,-100,0);
    som_fx_draw_object(&nod,&art,&drawn,1000,1000,0);
    puts("PASS: world objects: spawn, one hit per swing, materials, P1-P3, collision, persistence, art, shatter, occlusion");
    return 0;
}
