/* ManaRig (src/som_anatomy.h, the head compositor in som_heads.h). */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/som_heads.h"

/* A boy picture drawn like the ROM's: hair rows 2-11 (2-4), outline,
 * eyes (15) at row 12, skin 5-7 face rows 11-15, a torso and legs. */
static void draw_boy(uint8_t img[48][48],int ox,int oy,unsigned view){
    memset(img,0,48*48);
    for(int y=0;y<11;y++)for(int x=3;x<13;x++)img[oy+y][ox+x]=(uint8_t)(y<2?2:3);
    for(int x=2;x<14;x++)img[oy][ox+x]=1;
    for(int y=11;y<16;y++)for(int x=4;x<12;x++)img[oy+y][ox+x]=y==15?5:7;
    if(view==SOM_RIG_FRONT){img[oy+12][ox+5]=img[oy+12][ox+6]=15;img[oy+12][ox+9]=img[oy+12][ox+10]=15;}
    if(view==SOM_RIG_RIGHT)img[oy+12][ox+10]=15;
    if(view==SOM_RIG_LEFT)img[oy+12][ox+5]=15;
    if(view==SOM_RIG_BACK)for(int y=10;y<15;y++)for(int x=4;x<12;x++)img[oy+y][ox+x]=3;
    for(int y=16;y<26;y++)for(int x=1;x<15;x++)img[oy+y][ox+x]=11;     /* torso */
    for(int y=19;y<22;y++)for(int x=0;x<2;x++)img[oy+y][ox+x]=img[oy+y][ox+15-x]=6;     /* hands */
    for(int y=26;y<30;y++)for(int x=4;x<12;x++)img[oy+y][ox+x]=13;      /* legs */
}
/* A ROM head entry: front, back and side views with a two-row fringe. */
static void make_head(uint8_t *e,uint8_t kind){
    memset(e,0,SOM_HEAD_ENTRY);
    e[0]=kind;e[1]=e[2]=e[3]=40;e[4]=e[5]=e[6]=80;e[7]=e[8]=e[9]=120;
    for(unsigned v=0;v<4u;v++){
        uint8_t *px=e+SOM_HEAD_PIXELS+v*256u;
        for(int y=1;y<8;y++)for(int x=3;x<13;x++)px[y*16+x]=(uint8_t)(0x80|(y<3?4:3));  /* hair: rows 1-7 */
        for(int y=8;y<15;y++)for(int x=4;x<12;x++)px[y*16+x]=7;                         /* face 8-14 */
    }
    e[SOM_HEAD_EYES+0]=e[SOM_HEAD_EYES+1]=0xFF;                  /* back: none */
    e[SOM_HEAD_EYES+2]=8;e[SOM_HEAD_EYES+3]=10;                  /* front eyes 8, 10 */
    e[SOM_HEAD_EYES+4]=10;e[SOM_HEAD_EYES+5]=10;                 /* right profile: its eye 10, 10 */
    e[SOM_HEAD_LEFT_EYE]=5;e[SOM_HEAD_LEFT_EYE+1]=10;            /* left: the mirror */
}

int main(void){
    /* attachment arithmetic, mirroring and scaling */
    SomAnatomyOrigin o=som_anatomy_attach((SomAnatomyOrigin){100,200},(SomAnatomyPoint){9,13},(SomAnatomyPoint){4,11});
    assert(o.x==105&&o.y==202);
    SomAnatomyPoint m=som_anatomy_transform((SomAnatomyPoint){2,7},16,1,1,1);
    assert(m.x==13&&m.y==7);
    m=som_anatomy_transform((SomAnatomyPoint){3,5},16,0,3,2);
    assert(m.x==5&&m.y==8);
    /* family overrides keep absent entries */
    SomRigOverrides fam;memset(&fam,0,sizeof(fam));
    fam.present[SOM_ANIM_WALK][SOM_FACE_LEFT]=1;fam.delta[SOM_ANIM_WALK][SOM_FACE_LEFT]=(SomAnatomyPoint){-1,2};
    m=som_anatomy_family_socket((SomAnatomyPoint){8,12},&fam,SOM_FACE_LEFT,SOM_ANIM_WALK);
    assert(m.x==7&&m.y==14);
    m=som_anatomy_family_socket((SomAnatomyPoint){8,12},&fam,SOM_FACE_LEFT,SOM_ANIM_IDLE);
    assert(m.x==8&&m.y==12);
    /* heroes have distinct native templates */
    assert(som_body_templates[SOM_BODY_BOY].height!=som_body_templates[SOM_BODY_SPRITE].height);
    assert(som_body_templates[SOM_BODY_SPRITE].eye_from_crown<som_body_templates[SOM_BODY_GIRL].eye_from_crown);

    static uint8_t img[48][48];
    SomFrameRig r;
    /* front: two eye clusters; socket on the eye line between them */
    draw_boy(img,10,5,SOM_RIG_FRONT);
    assert(som_rig_measure_hero(img,0,SOM_RIG_BACK,&r));        /* the eyes win over a stale hint */
    assert(r.view==SOM_RIG_FRONT&&r.eyes==2);
    assert(r.skull.y==5+12&&r.skull.x==10+7);
    assert(r.crown.y==6&&r.chin.y==5+15&&r.neck.y==5+16);
    assert(r.ground.y==5+29&&r.shoulder_l.x<r.shoulder_r.x);
    assert(r.hand_l.x<=11&&r.hand_r.x>=24);                     /* skin off the face: hands */
    /* translation does not move landmarks relative to the picture */
    SomFrameRig r2;draw_boy(img,12,8,SOM_RIG_FRONT);
    assert(som_rig_measure_hero(img,0,SOM_RIG_FRONT,&r2));
    assert(r2.skull.x-r.skull.x==2&&r2.skull.y-r.skull.y==3&&r2.neck.y-r.neck.y==3);
    /* profiles: one eye, side from where it is */
    draw_boy(img,10,5,SOM_RIG_RIGHT);
    assert(som_rig_measure_hero(img,0,SOM_RIG_LEFT,&r)&&r.view==SOM_RIG_RIGHT&&r.skull.x==20);
    draw_boy(img,10,5,SOM_RIG_LEFT);
    assert(som_rig_measure_hero(img,0,SOM_RIG_RIGHT,&r)&&r.view==SOM_RIG_LEFT&&r.skull.x==15);
    /* back: no eyes; the hint decides, the eye line comes from the template */
    draw_boy(img,10,5,SOM_RIG_BACK);
    assert(som_rig_measure_hero(img,0,SOM_RIG_BACK,&r)&&r.view==SOM_RIG_BACK&&r.eyes==0);
    assert(r.skull.y==r.crown.y+som_body_templates[0].eye_from_crown);
    /* the fingerprint is the picture */
    draw_boy(img,10,5,SOM_RIG_FRONT);
    const uint64_t f1=som_rig_fingerprint(&img[0][0],sizeof(img),0);
    assert(f1==som_rig_fingerprint(&img[0][0],sizeof(img),0)&&f1!=som_rig_fingerprint(&img[0][0],sizeof(img),1));
    img[40][40]=3;assert(f1!=som_rig_fingerprint(&img[0][0],sizeof(img),0));
    /* overrides text */
    SomRigOverride ov[4];
    assert(som_rig_overrides_parse("# c\n0 1f 1 -2\n1 2a 0 3\n9 1 0 0\n2 x\n",ov,4)==2);
    assert(ov[0].fingerprint==0x1f&&ov[0].dx==1&&ov[0].dy==-2&&ov[1].who==1);
    assert(som_rig_override_find(ov,2,0x2a,1)==&ov[1]&&!som_rig_override_find(ov,2,0x2a,0));

    /* a ROM head, rigged from its own views */
    static uint8_t e[SOM_HEAD_ENTRY];make_head(e,0xA7);
    SomHeadRig hr;assert(som_head_rig_measure(e,&hr)&&hr.valid);
    assert(hr.view[1].skull.x==8&&hr.view[1].skull.y==10);      /* front: the pack's eyes */
    assert(hr.view[2].skull.x==10&&hr.view[3].skull.x==5&&hr.view[3].skull.y==10);   /* each profile its own eye */
    assert(hr.view[0].skull.y==hr.view[0].crown.y+(10-1));        /* back: crown + its front distance */
    /* placement: socket to socket, the side mirrored with the pixels */
    draw_boy(img,10,5,SOM_RIG_FRONT);assert(som_rig_measure_hero(img,0,SOM_RIG_FRONT,&r));
    SomAnatomyOrigin at=som_head_origin(&r,r.skull,&hr,SOM_ATTACH_SKULL);
    assert(at.x==17-8&&at.y==17-10);
    draw_boy(img,10,5,SOM_RIG_LEFT);assert(som_rig_measure_hero(img,0,SOM_RIG_RIGHT,&r));
    at=som_head_origin(&r,r.skull,&hr,SOM_ATTACH_SKULL);
    assert(at.x==15-(15-10)&&at.y==17-10);
    /* compose: new hair in place, the old hair gone, the face untouched */
    static SomHairEdit ed;SomHeadStats st;static uint8_t up[48][48];static SomRigParts parts;
    draw_boy(img,10,5,SOM_RIG_FRONT);assert(som_rig_measure_parts(img,0,SOM_RIG_FRONT,&r,up,&parts));
    uint8_t pal[32];memset(pal,0,sizeof(pal));
    assert(som_head_compose(&ed,(const uint8_t(*)[48])up,0,&r,&parts,r.skull2,r.skull.y,e,&hr,pal,&at,&st));
    assert(st.drawn>0&&st.removed>0);
    const int M=SOM_EDIT_MARGIN;
    assert(ed.px[M+at.y+1][M+at.x+3]==4&&ed.asym[M+at.y+1][M+at.x+3]==1);    /* the new crown */
    assert(ed.px[M+5+12][M+10+5]==0xFF&&ed.px[M+5+13][M+10+6]==0xFF);        /* eyes and face kept */
    assert(ed.px[M+5][M+10+2]!=0xFF);                                          /* old outline removed */
    assert(som_head_fit_grade(&st)==SOM_FIT_GOOD);
    /* the cache: same picture, same answer, no second measurement */
    static SomHeadCache cache;memset(&cache,0,sizeof(cache));
    const SomHeadCacheEntry *c1=som_head_dress(&cache,img,0,SOM_RIG_FRONT,e,&hr,pal,NULL,0);
    const SomHeadCacheEntry *c2=som_head_dress(&cache,img,0,SOM_RIG_FRONT,e,&hr,pal,NULL,0);
    assert(c1&&c1==c2&&cache.hits==1&&cache.misses==1&&!memcmp(&c1->edit.px,&ed.px,sizeof(ed.px)));
    /* an authored correction moves the socket and is part of the key */
    SomRigOverride fix={som_rig_fingerprint(&img[0][0],sizeof(img),0),0,1,-1};
    const SomHeadCacheEntry *c3=som_head_dress(&cache,img,0,SOM_RIG_FRONT,e,&hr,pal,&fix,1);
    assert(c3&&c3!=c1&&c3->placed.x==at.x+1&&c3->placed.y==at.y-1&&c3->rig.source==SOM_RIG_SOURCE_AUTHORED);
    /* a head built for a longer face: its fringe gives way to the eyes */
    make_head(e,0xB0);e[SOM_HEAD_EYES+3]=12;
    for(int x=3;x<13;x++)e[SOM_HEAD_PIXELS+256+11*16+x]=0x83;              /* hair over its eye row */
    assert(som_head_rig_measure(e,&hr));
    assert(som_head_compose(&ed,(const uint8_t(*)[48])up,0,&r,&parts,r.skull2,r.skull.y,e,&hr,pal,&at,&st)&&st.kept_face>0);
    assert(ed.px[M+5+12][M+10+5]==0xFF);
    /* a lying or upside-down picture (knockdown): measured upright, the
     * landmarks turned back onto the picture, the hair laid along him */
    draw_boy(img,10,5,SOM_RIG_FRONT);
    SomFrameRig up0;assert(som_rig_measure_hero(img,0,SOM_RIG_FRONT,&up0)&&up0.orient==0);
    make_head(e,0xA7);assert(som_head_rig_measure(e,&hr));
    for(unsigned k=1;k<4u;k++){
        uint8_t turned[48][48];
        som_rig_turn_image(&img[0][0],&turned[0][0],48,k);
        SomFrameRig rt;
        assert(som_rig_measure_hero(turned,0,SOM_RIG_NONE,&rt));
        assert(rt.orient==((4u-k)&3u));                                    /* the turn that stands him up */
        const SomAnatomyPoint want=som_rig_turn(up0.skull,k,48),neck=som_rig_turn(up0.neck,k,48);
        assert(rt.skull.x==want.x&&rt.skull.y==want.y&&rt.neck.x==neck.x&&rt.neck.y==neck.y);
        memset(&cache,0,sizeof(cache));
        const SomHeadCacheEntry *ct=som_head_dress(&cache,turned,0,SOM_RIG_NONE,e,&hr,pal,NULL,0);
        assert(ct&&ct->rig.orient==rt.orient);
        /* the new crown pixel of the upright case, turned with him */
        memset(&cache,0,sizeof(cache));
        const SomHeadCacheEntry *cu=som_head_dress(&cache,img,0,SOM_RIG_FRONT,e,&hr,pal,NULL,0);
        assert(cu);
        const SomAnatomyPoint upright_crown={(int16_t)(cu->placed.x+3),(int16_t)(cu->placed.y+1)};
        const SomAnatomyPoint tc=som_rig_turn(upright_crown,k,48);
        memset(&cache,0,sizeof(cache));
        ct=som_head_dress(&cache,turned,0,SOM_RIG_NONE,e,&hr,pal,NULL,0);
        assert(ct->edit.px[M+tc.y][M+tc.x]==4);
    }
    /* the checked poses (som_rig_db.h, no ROM needed): each whole, and the same
     * body however the game flips it */
    assert(SOM_RIG_POSES==636u&&SOM_RIG_POSE_KEYS>2000u);
    for(unsigned i=1;i<SOM_RIG_POSE_KEYS;i++)assert(som_rig_pose_keys[i-1].key<som_rig_pose_keys[i].key);
    for(unsigned i=0;i<SOM_RIG_POSES;i++){
        const SomRigPose *p=&som_rig_poses[i];SomFrameRig a;som_rig_of_pose(p,0,3,2,&a);
        assert(p->who<3u&&p->view<4u&&p->turn<4u&&p->torso<4u&&(p->by_hand&3u)==3u);
        SomFrameRig u=a;som_rig_turn_rig(&u,a.orient);                       /* the head upright: its neck is under it, not at a hand */
        const int nx=u.neck2-u.skull2,ny=u.neck.y-u.skull.y;
        assert(a.hidden||(nx>=-16&&nx<=16&&ny>=-4&&ny<=9&&nx*nx+4*ny*ny>=16));
        for(unsigned f=1;f<4u;f++){
            SomFrameRig b,v;som_rig_of_pose(p,f,3,2,&b);v=b;som_rig_turn_rig(&v,b.orient);
            const int s=(f==1u||f==2u)?-1:1;                                /* one flip: the mirrored head; two: the same, half round */
            assert(v.neck2-v.skull2==s*nx&&v.neck.y-v.skull.y==ny);
            assert(b.view==(p->view>=2u&&s<0?p->view^1u:p->view));
            assert(((b.torso-b.orient)&3u)==((s*((int)a.torso-(int)a.orient))&3));   /* the body stays where it was to the head */
        }
    }
    /* half round and back loses nothing, a quarter at most the half pixel its rows do not have */
    {SomFrameRig a;som_rig_of_pose(&som_rig_poses[0],0,0,0,&a);SomFrameRig b=a;som_rig_turn_rig(&b,2);som_rig_turn_rig(&b,2);
     assert(b.skull2==a.skull2&&b.neck2==a.neck2&&b.skull.y==a.skull.y&&b.eye_l.x==a.eye_l.x);
     som_rig_turn_rig(&b,1);som_rig_turn_rig(&b,3);assert(b.skull2-a.skull2<=1&&a.skull2-b.skull2<=1&&b.skull.y==a.skull.y);}
    puts("som_anatomy_test ok");
    return 0;
}
