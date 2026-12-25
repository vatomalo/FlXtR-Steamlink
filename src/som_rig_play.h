/* Pictures that are no checked pose as they stand. Part of som_ai_proxy.c.
 *
 * The game drops the pieces of a hero that lie off the screen, so his picture
 * is not found by its pixels. It is told by the game's own frame number
 * (+0x26, halved); that number can run ahead of the screen, so the last few
 * are kept. The whole picture comes from the ROM, and counts only if every
 * pixel on the screen is in it. At the edge the game may keep an old picture
 * while the number runs on: so the last whole picture is asked first.
 *
 * Until 2026-12-25 "pictures of two poses at once" were seen here as well, and
 * the previous picture was dressed at its previous place instead. They were
 * not on the screen: the sprite table was read from the game's shadow on
 * frames the game had not sent it (som_frame.h). */
static struct { int have,known;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]; } rig_last[3];     /* the last answer */
#define SOM_RIG_NUMBERS 16u
static uint8_t rig_number[3][SOM_RIG_NUMBERS];                /* newest first */
static void som_rig_number(unsigned who,const uint8_t *o){
    const unsigned n=som_word(o+0x26u)>>1;
    if(who>2u||n>255u||rig_number[who][0]==n)return;
    memmove(rig_number[who]+1,rig_number[who],SOM_RIG_NUMBERS-1u);rig_number[who][0]=(uint8_t)n;
}
static struct { int have;uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX];SomFrameRig rig; } rig_full[3];      /* the last whole picture */
static unsigned long rig_cut;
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
static int som_rig_whole(unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],SomFrameRig *rig){
    size_t size=0;const uint8_t *rom=som_art_rom(&size);
    if(!rom)return 0;
    ledger.rig_searches++;
    const int held=frame.actor[who].weapon;
    int px,py;
    if(rig_full[who].have&&som_rig_piece_of(img,(const uint8_t(*)[SOM_RIG_BOX])rig_full[who].img,&px,&py)){
        *rig=rig_full[who].rig;som_rig_shift(rig,-px,-py);return 1;
    }
    /* the body's own table and the held weapon's: the actor does not say which one is meant */
    for(int weapon=-1;weapon<=held;weapon+=1+held)for(unsigned i=0;i<SOM_RIG_NUMBERS;i++)for(unsigned flags=0;flags<0x60u;flags+=0x20u){       /* as it is, mirrored, upside down */
        int again=0;for(unsigned k=0;k<i;k++)again|=rig_number[who][k]==rig_number[who][i];
        if(again)continue;
        SomArtRom g={rom,size,0};SomArtPiece p[20];static uint8_t whole[SOM_RIG_BOX][SOM_RIG_BOX];int dx,dy;
        const unsigned n=som_art_pieces(&g,who,weapon,rig_number[who][i],flags,p);
        ledger.rig_candidates++;
        if(g.bad||!som_rig_canvas(&g,p,n,whole,NULL,NULL)||!som_rig_piece_of(img,(const uint8_t(*)[SOM_RIG_BOX])whole,&dx,&dy))continue;
        if(!som_rig_find((const uint8_t(*)[SOM_RIG_BOX])whole,who,rig))continue;
        memcpy(rig_full[who].img,whole,sizeof(whole));rig_full[who].rig=*rig;rig_full[who].have=1;
        som_rig_shift(rig,-dx,-dy);
        return 1;
    }
    return 0;
}
/* This frame's composed picture of a hero: matched to a checked pose before
 * anything is measured on it. 1: known, 0: nobody knows it (it is measured,
 * som_rig_measure_parts, and logged). The picture is never exchanged for an
 * older one: what is dressed is what is drawn. */
static int som_rig_see(unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]){
    if(who>2u)return 0;
    if(rig_last[who].have&&!memcmp(rig_last[who].img,img,sizeof(rig_last[who].img)))return rig_last[who].known;
    SomFrameRig rig;
    int found=som_rig_find(img,who,&rig);
    ledger.rig_exact+=found==1;
    if(found==1){memcpy(rig_full[who].img,img,sizeof(rig_full[who].img));rig_full[who].rig=rig;rig_full[who].have=1;}
    if(!found&&som_rig_whole(who,img,&rig)){som_rig_adopt(img,who,&rig);found=1;rig_cut++;ledger.rig_cut++;}
    ledger.rig_lost+=!found;
    memcpy(rig_last[who].img,img,sizeof(rig_last[who].img));rig_last[who].have=1;rig_last[who].known=found!=0;
    return found!=0;
}
