/* The little scenes on the road: which one, when, and where there is room. */
#include "../src/som_scene.h"
#include <assert.h>
static uint8_t ids[2][128*128],attr[2][1024];static SomSemIndex ix;
static void map_of(SomSemMap *m,unsigned w,unsigned h){
    memset(ids,0,sizeof(ids));memset(attr,0,sizeof(attr));memset(&ix,0,sizeof(ix));
    attr[0][4]=3;                                             /* tile 1: a wall */
    *m=(SomSemMap){.map=52,.tileset=1,.walk_layer=1,.w=w,.h=h,.ids={ids[0],ids[1]},.attr={attr[0],attr[1]}};
}
#define WALL(x,y) ids[0][(y)*128+(x)]=1
int main(void){
    /* the catalogue */
    unsigned per[8]={0};
    for(unsigned i=0;i<SN_SCENES;i++){
        const SnScene *s=&sn_scenes[i];
        assert(sn_find(sn_hash(s->id))==i);                    /* no two with one name or one hash */
        assert(s->people&&s->people<=SN_PEOPLE&&s->lines&&s->giver<s->people&&s->needer<s->people&&!s->wants==!s->thanks&&!(s->wants&&s->gift));
        assert(!s->follows||(sn_find(sn_hash(s->follows))!=SN_NONE&&sn_scenes[sn_find(sn_hash(s->follows))].wants));
        for(unsigned p=0;p<s->people;p++)assert(sc_calling(s->person[p].kind)&&s->person[p].talk[0]);
        for(unsigned l=0;l<8;l++)per[l]+=s->lands>>l&1u;
    }
    for(unsigned l=0;l<8;l++)assert(per[l]>=6u);               /* every land has some choice */
    /* two months on one map: right land, right hour, room for all, and never the same one soon again */
    unsigned met=0,none=0;static unsigned times[SN_SCENES];SnMemory m;memset(&m,0,sizeof(m));
    for(unsigned k=0;k<16;k++){                                /* round all lands twice: those one has helped are met elsewhere */
        const unsigned l=k%8u;memset(m.seen,0,sizeof(m.seen));
        for(uint32_t b=0;b<240u;b++){
            const unsigned h=b*6u%24u+l%6u,most=1u+b%3u;const uint32_t news=b%5u?0u:1u<<SC_SLAIN|1u<<SC_FEAT;
            const unsigned i=sn_pick(&m,16u+l,1u<<l,b,h%24u,news,0,SN_NONE,most);
            assert(i==sn_pick(&m,16u+l,1u<<l,b,h%24u,news,0,SN_NONE,most));       /* the same when asked again */
            if(i==SN_NONE){none++;continue;}
            const SnScene *s=&sn_scenes[i];
            assert((s->lands>>l&1u)&&sn_hour_fits(s,h%24u)&&s->people<=most&&(!s->after||news>>s->after&1u)&&(!s->follows||sn_was_helped(&m,sn_hash(s->follows))));
            assert(sn_pick(&m,16u+l,1u<<l,b,h%24u,news,0,i,most)!=i);
            sn_see(&m,sn_hash(s->id));times[i]++;met++;if(s->wants&&b%2u)sn_help(&m,sn_hash(s->id));
        }
    }
    assert(met>2400u&&none>400u);                              /* three times in four */
    unsigned never=0;for(unsigned i=0;i<SN_SCENES;i++)never+=!times[i]&&(!sn_scenes[i].after||sn_scenes[i].after==SC_SLAIN||sn_scenes[i].after==SC_FEAT);
    assert(!never);
    memset(&m,0,sizeof(m));for(unsigned i=0;i<SN_SEEN+5u;i++)sn_see(&m,1000u+i);
    assert(!sn_was_seen(&m,1004u)&&sn_was_seen(&m,1005u)&&sn_was_seen(&m,1000u+SN_SEEN+4u));
    assert(sn_pick(&m,16,0,1,10,0,0,SN_NONE,3)==SN_NONE&&!sn_land(1,21)&&sn_land(25,2)==(SN_WATER|SN_FIELDS));
    /* the place */
    SomSemMap map;map_of(&map,64,64);const SnTile hero={10,10};SnTile to;
    for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x++)if(!x||!y||x==63||y==63||(x==40&&y!=30))WALL(x,y);   /* one gap in a wall */
    for(uint32_t s=0;s<60u;s++){
        assert(sn_spot(&map,&ix,hero,NULL,0,2,NULL,s,&to));
        assert(!SN_NEAR(to.x,to.y,hero.x,hero.y,SN_FAR_X-1,SN_FAR_Y-1));              /* not before the hero's eyes */
        for(int a=-3;a<=3;a++)for(int b=-1;b<=2;b++)assert(som_sem_open(&map,(unsigned)(to.x+a),(unsigned)(to.y+b)));
        SnTile two;if(sn_spot(&map,&ix,hero,NULL,0,2,&to,s,&two))assert(!SN_NEAR(two.x,two.y,to.x,to.y,30,26));
    }
    ids[0][30*128+40]=1;                                       /* the gap closed: nobody behind the wall */
    for(uint32_t s=0;s<60u;s++)assert(sn_spot(&map,&ix,hero,NULL,0,2,NULL,s,&to)&&to.x<40);
    const SnRecord camp={20,40,1},rabite={20,40,0};
    for(uint32_t s=0;s<60u;s++){
        assert(sn_spot(&map,&ix,hero,&camp,1,2,NULL,s,&to)&&!SN_NEAR(to.x,to.y,20,40,SN_QUIET_X,SN_QUIET_Y));
        assert(sn_spot(&map,&ix,hero,&rabite,1,2,NULL,s,&to)&&!SN_NEAR(to.x,to.y,20,40,SN_QUIET_X,SN_QUIET_Y));    /* there is a quiet place: take it */
    }
    for(unsigned i=0;i<sizeof(ix.protect);i++)ix.protect[i]=0xFF;
    assert(!sn_spot(&map,&ix,hero,NULL,0,2,NULL,1,&to));       /* only passages: nowhere */
    map_of(&map,20,16);assert(!sn_spot(&map,&ix,hero,NULL,0,1,NULL,1,&to));       /* a small room: nowhere out of sight */
    printf("scenes: %u, %u met, %u empty roads\n",(unsigned)SN_SCENES,met,none);return 0;
}
