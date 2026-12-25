/* Pictures that are no checked pose as they stand. Part of som_ai_proxy.c.
 *
 * The game drops the pieces of a hero that lie off the screen, and for one
 * frame now and then shows pieces of two pictures at once (new places, old
 * tiles). Neither can be found by its pixels. The first is told by the game's
 * own frame number (+0x26, halved). That number runs ahead of the screen, so
 * the last few are kept; the whole picture comes from the ROM, and counts only
 * if every pixel on the screen is in it. At the edge the game may keep an old
 * picture while the number runs on: so the last whole picture is asked first. In the second the sprite table is already half a picture
 * on while the screen still shows the whole one before (seen 2026-12-25 on
 * every such frame of the rig_watch scenarios): that picture, at its place, is
 * what gets dressed. */
static struct { int have;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];SomFrameRig rig;int x,y;unsigned long at; } rig_last[3];
#define SOM_RIG_NUMBERS 16u
static uint8_t rig_number[3][SOM_RIG_NUMBERS];                /* newest first */
static void som_rig_number(unsigned who,const uint8_t *o){
    const unsigned n=som_word(o+0x26u)>>1;
    if(who>2u||n>255u||rig_number[who][0]==n)return;
    memmove(rig_number[who]+1,rig_number[who],SOM_RIG_NUMBERS-1u);rig_number[who][0]=(uint8_t)n;
}
static struct { int have;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];SomFrameRig rig; } rig_full[3];      /* the last whole picture */
static struct { int have;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]; } rig_lost[3];                      /* the last nobody knew */
static unsigned long rig_cut,rig_held;
/* The drawn pixels of part all lie in whole, moved by dx, dy? */
static int som_rig_piece_of(const uint8_t part[SOM_RIG_BOX][SOM_RIG_BOX],const uint8_t whole[SOM_RIG_BOX][SOM_RIG_BOX],int *ox,int *oy){
    int fx=-1,fy=-1,n=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(part[y][x]){if(fy<0){fx=x;fy=y;}n++;}
    if(n<16)return 0;                                      /* too little of him to tell */
    for(int wy=0;wy<SOM_RIG_BOX;wy++)for(int wx=0;wx<SOM_RIG_BOX;wx++){
        if(whole[wy][wx]!=part[fy][fx])continue;
        const int dx=wx-fx,dy=wy-fy;int ok=1;
        for(int y=fy;ok&&y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++){
            if(!part[y][x])continue;
            const int u=x+dx,v=y+dy;
            if(u<0||v<0||u>=SOM_RIG_BOX||v>=SOM_RIG_BOX||whole[v][u]!=part[y][x]){ok=0;break;}
        }
        if(ok){*ox=dx;*oy=dy;return 1;}
    }
    return 0;
}
static int som_rig_whole(const uint8_t *o,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],SomFrameRig *rig){
    size_t size=0;const uint8_t *rom=som_art_rom(&size);
    if(!rom)return 0;
    int px,py;
    if(rig_full[who].have&&som_rig_piece_of(img,(const uint8_t(*)[SOM_RIG_BOX])rig_full[who].img,&px,&py)){
        *rig=rig_full[who].rig;som_rig_shift(rig,-px,-py);return 1;
    }
    /* the body's own table and the held weapon's: the actor does not say which one is meant */
    for(int weapon=-1;weapon<=(int)(o[0x1E4u]&7u);weapon+=1+(int)(o[0x1E4u]&7u))for(unsigned i=0;i<SOM_RIG_NUMBERS;i++)for(unsigned flags=0;flags<0x60u;flags+=0x20u){       /* as it is, mirrored, upside down */
        int again=0;for(unsigned k=0;k<i;k++)again|=rig_number[who][k]==rig_number[who][i];
        if(again)continue;
        SomArtRom g={rom,size,0};SomArtPiece p[20];static uint8_t whole[SOM_RIG_BOX][SOM_RIG_BOX];int dx,dy;
        const unsigned n=som_art_pieces(&g,who,weapon,rig_number[who][i],flags,p);
        if(g.bad||!som_rig_canvas(&g,p,n,whole,NULL,NULL)||!som_rig_piece_of(img,(const uint8_t(*)[SOM_RIG_BOX])whole,&dx,&dy))continue;
        if(!som_rig_find((const uint8_t(*)[SOM_RIG_BOX])whole,who,rig))continue;
        memcpy(rig_full[who].img,whole,sizeof(whole));rig_full[who].rig=*rig;rig_full[who].have=1;
        som_rig_shift(rig,-dx,-dy);
        return 1;
    }
    return 0;
}
/* This frame's composed picture of a hero, before anything is measured on it. */
static void som_rig_see(unsigned who,const uint8_t *ram,uint8_t shown[SOM_RIG_BOX][SOM_RIG_BOX],int *px,int *py){
    if(who>2u)return;
    const uint8_t (*img)[SOM_RIG_BOX]=(const uint8_t(*)[SOM_RIG_BOX])shown;const int x0=*px,y0=*py;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    som_rig_number(who,o);
    if(rig_last[who].have&&!memcmp(rig_last[who].img,img,sizeof(rig_last[who].img))){
        rig_last[who].x=x0;rig_last[who].y=y0;rig_last[who].at=frame_number;
        return;
    }
    SomFrameRig rig;
    const int found=som_rig_find(img,who,&rig);
    if(found==1){memcpy(rig_full[who].img,img,sizeof(rig_full[who].img));rig_full[who].rig=rig;rig_full[who].have=1;}
    if(!found){
        const int lost=rig_lost[who].have&&!memcmp(rig_lost[who].img,img,sizeof(rig_lost[who].img));
        if(!lost&&som_rig_whole(o,who,img,&rig)){som_rig_adopt(img,who,&rig);rig_cut++;}
        else if(rig_last[who].have&&frame_number-rig_last[who].at<=4ul){
            memcpy(shown,rig_last[who].img,sizeof(rig_last[who].img));*px=rig_last[who].x;*py=rig_last[who].y;
            rig_held++;return;                              /* .at stays: a few frames, not for ever */
        }else{
            memcpy(rig_lost[who].img,img,sizeof(rig_lost[who].img));rig_lost[who].have=1;
            rig_last[who].have=0;return;
        }                                                   /* measured (som_rig_measure_parts), and logged */
    }
    memcpy(rig_last[who].img,img,sizeof(rig_last[who].img));rig_last[who].rig=rig;rig_last[who].have=1;
    rig_last[who].x=x0;rig_last[who].y=y0;rig_last[who].at=frame_number;
}
