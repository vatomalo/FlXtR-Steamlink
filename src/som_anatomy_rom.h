#ifndef FLXTR_SOM_ANATOMY_ROM_H
#define FLXTR_SOM_ANATOMY_ROM_H
/* A hero picture from the running ROM in the same 48 x 48 canvas the game
 * shows in play (som_armour_compose): the pieces' bounding box at (0, 0),
 * the first piece on top. Used by the creator preview and by
 * tools/som_anatomy_tool.c, so preview, tool and play rig the same pixels. */
#include <string.h>
#include "som_art_gen.h"
#include "som_anatomy.h"

static inline int som_rig_canvas(SomArtRom *g,const SomArtPiece *p,unsigned n,
                                 uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *left,int *top){
    if(!n||n>8u)return 0;
    int l=512,t=512,r=-512,b=-512;
    for(unsigned i=0;i<n;i++){
        if(p[i].x<l)l=p[i].x;
        if(p[i].x+16>r)r=p[i].x+16;
        if(p[i].y<t)t=p[i].y;
        if(p[i].y+16>b)b=p[i].y+16;
    }
    if(r-l>SOM_RIG_BOX||b-t>SOM_RIG_BOX)return 0;
    memset(img,0,SOM_RIG_BOX*SOM_RIG_BOX);
    for(int i=(int)n-1;i>=0;i--){                  /* later pieces first: the first ends on top */
        uint8_t cell[SOM_RIG_BOX*SOM_RIG_BOX];memset(cell,0,sizeof(cell));
        som_art_render(g,&p[i],1,cell,SOM_RIG_BOX,-l,-t,NULL,0);
        for(int k=0;k<SOM_RIG_BOX*SOM_RIG_BOX;k++)if(cell[k])(&img[0][0])[k]=cell[k];
    }
    if(left)*left=l;
    if(top)*top=t;
    return !g->bad;
}
/* The standing picture of hero who (0-2) for a view (SOM_RIG_*). */
static inline int som_rig_standing(const uint8_t *rom,size_t size,unsigned who,unsigned view,
                                   uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]){
    if(!rom||who>2u||view>SOM_RIG_LEFT)return 0;
    SomArtRom g={rom,size,0};
    SomArtStep st[256];
    const unsigned dir=view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u;
    if(!som_art_script(&g,SOM_ART_POSES,0u,dir,st)||g.bad)return 0;
    SomArtPiece p[20];
    const unsigned n=som_art_pieces(&g,who,0,st[0].frame,st[0].flags^(view==SOM_RIG_LEFT?0x20u:0u),p);
    return !g.bad&&som_rig_canvas(&g,p,n,img,NULL,NULL);
}
#endif
