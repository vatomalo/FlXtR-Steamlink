/* Camera: crisp 2x shots, limits, and text pixels that never move. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/som_camera.h"
static uint8_t ram[SOM_CAM_WRAM],vram[0x10000],mask[256*224];
static uint16_t px[256*224],copy[256*224],before[256*224];
static int hd_ok;
static SomCamPixel text[256*224];
static void obj(unsigned base,int x,int y){
    uint8_t *o=ram+base;o[0]=1;o[2]=(uint8_t)x;o[3]=(uint8_t)(x>>8);o[4]=(uint8_t)y;o[5]=(uint8_t)(y>>8);
}
static void run(SomCamera *c,int n,int busy){while(n--)som_cam_frame(c,ram,0,busy,hd_ok);}
static void inside(const SomCamera *c){
    assert(c->cx-128/c->zoom>-.01f&&c->cx+128/c->zoom<256.01f);
    const float zoom_y=c->zoom*SOM_CAM_54_Y_SCALE;
    assert(c->cy-112/zoom_y>-.01f&&c->cy+112/zoom_y<224.01f);
}
/* settled zoom samples the expected source pixel on both camera axes */
static void crisp(const SomCamera *c){
    assert(c->zoom==2.0f);
    const int32_t sx=som_cam_start(c,c->cx,128,1);
    const int32_t zy=(int32_t)(c->zoom*SOM_CAM_54_Y_SCALE*65536.0f);
    const int32_t sy=som_cam_start_zoom(c,c->cy,112,1,c->zoom*SOM_CAM_54_Y_SCALE);
    const int32_t stepx=(int32_t)(65536.0f/c->zoom);
    const int32_t stepy=(int32_t)(65536.0f/(c->zoom*SOM_CAM_54_Y_SCALE));
    assert(zy>0);
    for(int i=0;i<256*224;i++)px[i]=(uint16_t)(i*7);
    som_cam_scale(c,(uint8_t*)px,(uint8_t*)copy,512,2);
    for(int y=0;y<224;y++)for(int x=0;x<256;x++){
        const int source_y=(sy+y*stepy)>>16,source_x=(sx+x*stepx)>>16;
        assert(px[y*256+x]==(uint16_t)((source_y*256+source_x)*7));
    }
}
/* settled 1.5x: whole 3x3 blocks in 512x448 */
static uint16_t big[512*448];
static void hd_axis_matches_reference(void){
    uint8_t cols[512];
    for(unsigned divisor=256;divisor<=512;divisor++){
        const int32_t start=-65536+512;
        som_cam_hd_axis(cols,512,start,255,divisor);
        for(unsigned x=0;x<512;x++){
            const int32_t col=(start+(int32_t)(((int64_t)x*32768*256)/divisor))>>16;
            assert(cols[x]==(col<0?0:col>255?255:col));
        }
    }
}
static void crisp_hd(const SomCamera *c){
    assert(c->hd&&c->zoom==1.5f);
    for(int i=0;i<256*224;i++)px[i]=(uint16_t)i;
    som_cam_scale_hd(c,(uint8_t*)px,512,(uint8_t*)big,2);
    int run=1,edges=0;
    for(int x=1;x<512;x++){
        if(big[x]==big[x-1])run++;
        else{assert(edges++==0?run<=4:(run==3||run==4));assert(big[x]==big[x-1]+1);run=1;}
    }
    run=1;edges=0;
    for(int y=1;y<448;y++){
        if(big[y*512]==big[(y-1)*512])run++;
        else{assert(edges++==0?run<=4:(run==3||run==4));assert(big[y*512]==big[(y-1)*512]+256);run=1;}
    }
}
static void locked_camera(void){
    SomCamera c={0};som_cam_reset(&c);
    memset(ram,0,sizeof(ram));ram[0xE4]=1;ram[0xE6]=0x0F;
    obj(0xE000,100,100);obj(0xE600,105,100);obj(0xE800,180,100);
    ram[0xE780]=14;ram[0xE782]=9;ram[0xE980]=15;ram[0xE982]=9;
    for(int i=0;i<300;i++)som_cam_frame_target(&c,ram,0,0,1,1);
    assert(c.shot==SOM_DIR_LEAD&&c.zoom==1.5f&&c.cx>130.0f);
    /* The target lunges out of the shot: a quick smooth pull-out, not a jump. */
    obj(0xE800,250,210);
    som_cam_frame_target(&c,ram,0,0,1,1);
    assert(c.zoom>1.0f&&c.zoom<1.5f&&c.fast);inside(&c);
    for(int i=0;i<30;i++){som_cam_frame_target(&c,ram,0,0,1,1);inside(&c);}
    assert(c.zoom==1.0f);
    obj(0xE800,180,100);
    for(int i=0;i<300;i++)som_cam_frame_target(&c,ram,0,0,1,1);
    assert(c.zoom==1.5f);
    for(int i=0;i<40;i++)som_cam_frame_target(&c,ram,0,1,1,1);
    assert(c.zoom==1.0f);
    memset(ram,0,sizeof(ram));
}
/* Calmer fights: the camera's own target holds, event cuts cool down. */
static void fight_cooldowns(void){
    SomCamera c={0};som_cam_reset(&c);
    memset(ram,0,sizeof(ram));ram[0xE4]=1;ram[0xE6]=0x0F;
    obj(0xE000,100,100);obj(0xE600,130,100);obj(0xE800,170,100);
    ram[0xE780]=14;ram[0xE782]=9;ram[0xE980]=15;ram[0xE982]=9;
    for(int i=0;i<200;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    assert(c.focus==1&&c.duel);
    /* the other foe comes three times nearer: kept for the hold, then taken */
    const unsigned long since=c.frames;
    obj(0xE800,90,100);obj(0xE600,130,100);
    for(int i=0;i<200;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    assert(c.focus==2&&c.target_since>=since);
    obj(0xE600,92,100);                               /* the first one almost as near: kept */
    const unsigned long hold_from=c.frames;
    for(int i=0;i<10;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    assert(c.focus==2&&c.target_since<hold_from);
    /* a lost target is replaced at once (after the foe memory's grace) */
    ram[0xE800]=0;ram[0xE980]=0x80;
    for(int i=0;i<3;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    assert(c.focus==1);
    /* event cuts: the first punches in, a second within the cooldown does not */
    obj(0xE800,170,100);ram[0xE980]=15;
    for(int i=0;i<200;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    som_cam_whack(&c,ram+0xE600);
    som_cam_frame_target(&c,ram,0,0,1,-1);assert(c.shot==SOM_SHOT_WHACK&&c.last_event==c.frames);
    for(int i=0;i<60;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    const unsigned long first=c.last_event;
    som_cam_whack(&c,ram+0xE600);
    for(int i=0;i<5;i++){som_cam_frame_target(&c,ram,0,0,1,-1);assert(c.shot!=SOM_SHOT_WHACK);}
    assert(c.last_event==first);
    for(int i=0;i<60;i++)som_cam_frame_target(&c,ram,0,0,1,-1);
    som_cam_whack(&c,ram+0xE600);
    som_cam_frame_target(&c,ram,0,0,1,-1);assert(c.shot==SOM_SHOT_WHACK&&c.last_event>first);
    memset(ram,0,sizeof(ram));
}
/* Foe memory: a blink is not a K.O., a death is; the framed foe is kept. */
static void foe_memory(void){
    SomCamera c={0};som_cam_reset(&c);
    memset(ram,0,sizeof(ram));ram[0xE4]=1;ram[0xE6]=0x0F;
    obj(0xE000,100,100);obj(0xE600,140,100);ram[0xE780]=14;ram[0xE782]=9;
    run(&c,200,0);
    assert(c.foes==1&&c.focus==1&&c.fight_hold);
    ram[0xE791]=0x04;                                /* no-hit flag for a few frames */
    for(int i=0;i<10;i++){run(&c,1,0);assert(c.foes==1&&!c.ko&&c.fight_hold==SOM_CAM_FIGHT_HOLD);}
    ram[0xE791]=0;run(&c,1,0);assert(c.foes==1&&c.foe_track[0].lost==0);
    obj(0xE800,60,100);ram[0xE980]=15;ram[0xE982]=9;  /* as near as the first */
    run(&c,50,0);assert(c.foes==2&&c.focus==1);      /* no jump to the newcomer */
    obj(0xE800,90,100);run(&c,1,0);assert(c.focus==2);   /* clearly nearer: switch */
    ram[0xE982]=0;run(&c,1,0);                       /* HP 0: gone at once */
    assert(c.foes==1&&c.focus==1&&!c.foe_track[1].live);
    ram[0xE791]=0x04;run(&c,SOM_CAM_FOE_GRACE+1,0);  /* missing too long: gone */
    assert(c.foes==0&&c.focus==0);
    memset(ram,0,sizeof(ram));
}
/* Look room: with a wall west of the hero, the hero shot leans east. */
static void open_ground(void){
    SomCamera c={0};som_cam_reset(&c);
    memset(ram,0,sizeof(ram));ram[0xE4]=1;ram[0xE6]=0x0F;
    ram[0xC1]=0x04;ram[0xC3]=0x04;                   /* a 1024 x 1024 px map */
    ram[0x1B800+4]=3;                                /* tile id 1 = solid */
    for(int ty=0;ty<64;ty++)for(int tx=0;tx<8;tx++)ram[0x10000+ty*128+tx]=1;   /* wall: x < 128 */
    obj(0xE000,140,100);                             /* screen = world here (scroll 0) */
    float lx,ly;som_cam_open_ground(ram,ram+0xE000,&lx,&ly);
    assert(lx>0.9f&&ly>-0.01f&&ly<0.01f);
    run(&c,1200,0);
    assert(c.shot==SOM_SHOT_IDLE&&c.cx>140.0f+8.0f);  /* hero left of centre, room east */
    inside(&c);
    memset(ram,0,sizeof(ram));
}
static void mask_lut_test(void){
    for(unsigned f=0;f<2;f++)for(unsigned b=0;b<256;b++){
        const uint64_t word=som_cam_mask_bits(b,f);uint8_t row[8];memcpy(row,&word,8);
        for(unsigned k=0;k<8;k++)assert(row[k]==((b>>(f?k:7u-k))&1u));
    }
}
int main(void){
    fight_cooldowns();
    assert(som_cam_hud_mask_reusable(1,52,52,0));
    assert(!som_cam_hud_mask_reusable(1,52,53,0));
    assert(!som_cam_hud_mask_reusable(1,52,52,1));
    assert(!som_cam_hud_mask_reusable(0,52,52,0));
    mask_lut_test();
    locked_camera();
    foe_memory();
    open_ground();
    assert(som_cam_hud_mask_reusable(1,52,52,0));
    assert(!som_cam_hud_mask_reusable(1,52,53,0));
    assert(!som_cam_hud_mask_reusable(1,52,52,1));
    assert(!som_cam_hud_mask_reusable(0,52,52,0));
    hd_axis_matches_reference();
    SomCamera c;memset(&c,0,sizeof(c));som_cam_reset(&c);
    ram[0xE4]=1;ram[0xE6]=0x0F;ram[0xDC]=52;
    obj(0xE000,20,200);                              /* near a corner */
    run(&c,2,0);assert(c.shot==SOM_DIR_ESTABLISH&&c.zoom>1.95f);   /* arriving: in close */
    run(&c,260,0);assert(c.shot==SOM_SHOT_WIDE&&!som_cam_active(&c));   /* pulled out */
    run(&c,700,0);assert(c.shot==SOM_SHOT_IDLE);inside(&c);crisp(&c);
    obj(0xE000,22,200);run(&c,120,0);assert(!som_cam_active(&c)&&c.zoom==1.0f);
    run(&c,800,0);crisp(&c);
    run(&c,30,1);assert(!som_cam_active(&c));        /* our menu: out fast */
    run(&c,100,0);obj(0xE600,90,150);ram[0xE600+0x180]=14;ram[0xE600+0x182]=9;
    run(&c,200,0);inside(&c);assert(!c.hd);          /* no 1.5x without hd */
    ram[0xE600]=0;run(&c,300,0);crisp(&c);
    ram[0xDC]=53;run(&c,1,0);assert(!som_cam_active(&c));   /* new map: cut */
    /* a window: BG3 rows 1..7 filled, and a hidden leftover further down */
    for(unsigned k=1;k<8;k++)for(unsigned col=1;col<31;col++)vram[0xB000+2*(k*32+col)]=1;
    vram[0xB000+2*(20*32+5)]=2;vram[0x8000+2*16]=0x80;
    for(int i=0;i<16;i++)vram[0x8000+16+i]=0xFF;
    ram[0xD0]=0x83;obj(0xE000,128,100);obj(0xEA00,160,110);ram[0x3B]=0x0A;
    {   /* masked letters take the ground beside them, nothing from elsewhere */
        static uint8_t hole[256*224];
        for(int y=0;y<224;y++)for(int x=0;x<256;x++)px[y*256+x]=(uint16_t)(y*256+x);
        hole[180*256+10]=hole[180*256+11]=hole[180*256+12]=hole[180*256+13]=1;
        hole[181*256]=hole[181*256+1]=1;hole[182*256+255]=1;
        som_cam_rub(hole,(uint8_t*)px,512,2);
        assert(px[180*256+10]==180*256+9&&px[180*256+11]==180*256+8&&
               px[180*256+12]==180*256+7&&px[180*256+13]==180*256+6);
        assert(px[181*256]==181*256+2&&px[181*256+1]==181*256+2&&px[182*256+255]==182*256+254);
    }
    float last=1.0f;
    for(int f=0;f<200;f++){
        for(int i=0;i<256*224;i++)px[i]=(uint16_t)(i*7);
        som_cam_frame(&c,ram,0,0,hd_ok);
        unsigned n=som_cam_save(&c,ram,vram,NULL,(uint8_t*)px,512,2,1,mask,text,256*224,NULL,0);
        som_cam_clamp(&c);
        assert(c.window==63u&&n>=56u*240u);
        assert(c.zoom>=last&&c.zoom-last<.06f);last=c.zoom;        /* eased */
        memcpy(before,px,sizeof(px));
        som_cam_rub(mask,(uint8_t*)px,512,2);
        som_cam_scale(&c,(uint8_t*)px,(uint8_t*)copy,512,2);
        som_cam_restore((uint8_t*)px,2,text,n);
        for(int i=0;i<256*224;i++)if(mask[i])assert(px[i]==before[i]);
        inside(&c);
        const float zoom_y=c.zoom*SOM_CAM_54_Y_SCALE;
        assert((63-(c.cy-112/zoom_y))*zoom_y<63.5f);  /* nothing of it shows below */
    }
    assert((c.shot==SOM_SHOT_TALK||c.shot==SOM_DIR_SPEAKER)&&!mask[159*256+40]);crisp(&c);
    for(int i=0;i<2;i++){                             /* both below the window */
        float x=((i?160:128)-c.cx)*2+128,y=((i?98:88)-c.cy)*2+112;
        assert(x>15&&x<241&&y>63&&y<216);
    }
    {   const float x0=c.aim_cx,y0=c.aim_cy;          /* small steps: the aim stays */
        const int shot0=c.shot;                       /* within one shot (the director may cut) */
        for(int i=0;i<90&&c.shot==shot0;i++){obj(0xE000,128+i%6,100);run(&c,1,0);
            if(c.shot==shot0)assert(c.aim_cx==x0&&c.aim_cy==y0);}
    }
    obj(0xE000,10,100);
    for(int f=0;f<200;f++){run(&c,1,0);assert(c.shot!=SOM_SHOT_TALK);}  /* no two-shot: too far apart */
    obj(0xE000,128,100);run(&c,250,0);crisp(&c);
    ram[0x1D00]=0x80;run(&c,30,0);assert(!som_cam_active(&c));            /* choice */
    ram[0x1D00]=0;ram[0x29]=7;run(&c,1,0);assert(!som_cam_active(&c));
    {   /* a HUD portrait keeps all of its 16x16 pixels */
        static uint8_t oam[0x220];
        memset(vram,0,sizeof(vram));ram[0xD0]=0;ram[0x29]=9;
        oam[0]=88;oam[1]=173;oam[2]=0xEA;oam[3]=1;
        (void)som_cam_save(&c,ram,vram,oam,(uint8_t*)px,512,2,1,mask,text,256*224,NULL,0);
        for(int y=0;y<224;y++)for(int x=0;x<256;x++)
            assert(mask[y*256+x]==(x>=88&&x<104&&y>=174&&y<190));
        static uint8_t depth[256*224];
        depth[174*256+88]=46;  /* foreground world tile */
        depth[174*256+89]=4;   /* visible HUD OBJ, without color math */
        (void)som_cam_save(&c,ram,vram,oam,(uint8_t*)px,512,2,1,mask,text,256*224,depth,256);
        assert(!mask[174*256+88]&&mask[174*256+89]&&!mask[174*256+90]);
        /* A textbox may be active at the same time: still suppress native
         * HUD OAM, while dialogue itself remains separately recoverable. */
        ram[0xD0]=0x80;
        (void)som_cam_save(&c,ram,vram,oam,(uint8_t*)px,512,2,1,mask,text,256*224,NULL,0);
        for(int y=0;y<224;y++)for(int x=0;x<256;x++)
            assert(mask[y*256+x]==(x>=88&&x<104&&y>=174&&y<190));
        ram[0xD0]=0;
    }
    /* with hd: a fight is a duel, the hero and the foe framed together and
     * the centre between them (nearer the hero), crisp once settled */
    hd_ok=1;ram[0x3B]=0;obj(0xE000,100,120);obj(0xE200,130,110);obj(0xE600,60,130);run(&c,120,0);
    {   int settled=0;
        for(int f=0;f<600&&!settled;f++){
            run(&c,1,0);inside(&c);
            settled=c.duel&&c.zoom==c.aim_zoom&&c.zoom>1.0f&&c.cx<c.aim_cx+.5f&&c.cx>c.aim_cx-.5f;
        }
        assert(settled&&c.focus==1);
        const float mid=100.0f+(60.0f-100.0f)*(1.0f-SOM_CAM_DUEL_HERO);
        assert(c.duel_x>mid-1.0f&&c.duel_x<mid+1.0f);       /* 60 % toward the hero */
    }
    if(c.zoom==1.5f)crisp_hd(&c);else crisp(&c);
    for(int i=0;i<2;i++){                                   /* the hero and the foe in the picture */
        const float zy=c.zoom*SOM_CAM_54_Y_SCALE;
        float x=((i==0?100:60)-c.cx)*c.zoom+128,y=((i==0?108:118)-c.cy)*zy+112;
        assert(x>=0&&x<256&&y>=0&&y<SOM_CAM_HUD_TOP);
    }
    {   /* 20 s of the same duel: no cutting about, the zoom holds */
        SomCamera v=c;unsigned changes=0;float z=v.aim_zoom;
        for(int f=0;f<1200;f++){som_cam_frame(&v,ram,0,0,hd_ok);inside(&v);assert(v.duel);
            if(v.aim_zoom!=z){changes++;z=v.aim_zoom;}}
        assert(changes==0u);
    }
    {   /* the foe walks along: the view glides with them, never more than the pan limit */
        SomCamera v=c;float last=v.cx;
        for(int f=0;f<120;f++){obj(0xE600,60+f/4,130);som_cam_frame(&v,ram,0,0,hd_ok);
            assert(v.cx-last<SOM_CAM_MAX_PAN+.01f&&last-v.cx<SOM_CAM_MAX_PAN+.01f);last=v.cx;}
        obj(0xE600,60,130);
    }
    obj(0xE200,250,40);
    for(int f=0;f<300;f++){run(&c,1,0);assert(c.shot!=SOM_SHOT_FIGHT);}   /* never a medium over a duel */
    obj(0xE200,130,108);hd_ok=0;
    for(int f=0;f<300;f++){run(&c,1,0);assert(c.aim_zoom!=1.5f&&c.shot!=SOM_SHOT_FIGHT&&c.shot!=SOM_DIR_PARTY);}
    run(&c,60,0);assert(!c.hd);                       /* governor: no 1.5x shots at all */
    {   /* whacked: in fast, crisp, over, and back */
        ram[0xE600]=0;obj(0xE600,120,110);run(&c,200,0);som_cam_whack(&c,ram+0xE600);ram[0xE600]=0;
        run(&c,40,0);assert(c.shot==SOM_SHOT_WHACK);crisp(&c);
        obj(0xE000,101,130);run(&c,150,0);assert(c.shot!=SOM_SHOT_WHACK&&!som_cam_active(&c));
    }
    /* text is 2x2 in hd */
    text[0].at=10*512+2*20;text[0].ink=0xABCD;memset(big,0,sizeof(big));
    som_cam_restore_hd((uint8_t*)big,2,text,1);
    for(int y=0;y<448;y++)for(int x=0;x<512;x++)
        assert(big[y*512+x]==(y/2==10&&x/2==20?0xABCD:0));
    SomCamGovern g;memset(&g,0,sizeof(g));
    for(int i=0;i<200;i++)assert(!som_cam_govern(&g,0,17));
    for(int i=0;i<200;i++)assert(!som_cam_govern(&g,1,19));
    int fired=0;
    for(int i=0;i<400;i++)fired+=som_cam_govern(&g,1,23);
    assert(fired==1&&g.off);
    {   /* a lifted field message box goes back to its place */
        memset(vram,0,sizeof(vram));ram[0xD0]=0;ram[0x40]=26;
        assert(!som_cam_box_up(ram,vram));
        for(int col=1;col<31;col++)vram[0xB000+2*(2*32+col)]=1;
        for(int i=0;i<16;i+=2)vram[0x8010+i]=0xFF;        /* ink 1 */
        ram[0x602]=0x1F;ram[0x603]=0;                     /* red */
        assert(som_cam_box_up(ram,vram));
        ram[0xD0]=0x83;assert(!som_cam_box_up(ram,vram));ram[0xD0]=0;
        {   /* only the box's own rows are replaced, not the 46 above row 72 - scroll */
            const unsigned keep=ram[0x40];ram[0x40]=26;
            memset(px,0,sizeof(px));
            for(unsigned y=0;y<224u;y++)memset((uint8_t*)px+y*512u,(int)y,512u);
            static uint8_t v2[0x10000];
            memset(v2,0,sizeof(v2));
            for(unsigned col=0;col<32u;col++){v2[0xB000u+2u*(4u*32u+col)]=1;}   /* BG row 32-39 */
            memset(v2+0x8010,0xFF,16);
            som_cam_box_erase(ram,v2,(uint8_t*)px,512,2);
            const uint8_t *b=(const uint8_t*)px;         /* screen rows 0..12 */
            assert(b[12u*512u]==13u&&b[0]==25u&&b[13u*512u]==13u&&b[45u*512u]==45u);
            ram[0x40]=(uint8_t)keep;
        }
        memset(px,0,sizeof(px));som_cam_box_draw(ram,vram,(uint8_t*)px,512,2,1);
        for(int y=0;y<224;y++)for(int x=0;x<256;x++)
            assert(px[y*256+x]==(y>=15&&y<23&&x>=8&&x<248?0xF800:0));
    }
    puts("PASS: crisp 2x shots, bounds and fixed text");
    return 0;
}
