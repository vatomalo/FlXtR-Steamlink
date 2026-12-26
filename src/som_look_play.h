/* Looks in play. Part of som_ai_proxy.c, before som_armour_hero: what one
 * drawing of a hero needs (SomLookDraw), clones, the moves the proxy draws
 * itself, and the developer overlay. */
typedef struct {
    const SomAppearance *look;
    unsigned cls,facing;                  /* class worn (its outfit), facing byte +0x10 */
    unsigned family;
    const SomHairEdit *edit;              /* the hairstyle on this picture, or NULL */
    const uint8_t *pal;                   /* the sixteen colours drawn with */
    SomLookCache *cache;
    int play;                             /* 1: the game's own sprite this frame; 0: a preview or drawn art */
    unsigned sway;
    const SomFrameRig *rig;               /* a shaped body's rig, moved with it; NULL: the picture's own */
} SomLookDraw;
static int look_debug=-1;
/* A picture nobody checked: said once, and with FLXTR_SOM_RIG_LOG=FILE kept
 * for `scripts/som-rig.py logged FILE`, from where it gets its line in poses.txt. */
static void som_look_unknown(unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],const SomLookDraw *d,const SomFrameRig *r){
    static uint64_t seen[256];static unsigned n;
    const uint64_t key=som_rig_fingerprint(&img[0][0],SOM_RIG_BOX*SOM_RIG_BOX,who);
    for(unsigned i=0;i<n;i++)if(seen[i]==key)return;
    if(n>=256u)return;
    seen[n++]=key;
    fprintf(stderr,"[som-ai] ANATOMY unknown picture %016llx: %s family %u facing %02X, rig %s\n",(unsigned long long)key,som_party_names[who],
            d->family,d->facing,r->source==SOM_RIG_SOURCE_FAMILY?"from its animation":"from its pixels");
    const char *to=getenv("FLXTR_SOM_RIG_LOG");FILE *f=to&&*to?fopen(to,"a"):NULL;
    if(!f)return;
    fprintf(f,"picture %016llx %u %u %02X\n",(unsigned long long)key,who,d->family,d->facing);
    for(int y=0;y<SOM_RIG_BOX;y++){for(int x=0;x<SOM_RIG_BOX;x++)fputc("0123456789ABCDEF"[img[y][x]&15u],f);fputc('\n',f);}
    fclose(f);
}
/* A hero's picture with its rig, twice: the head upright (up, at, head) and the
 * body upright (stands, on, body). Class outfits, headgear and the overlay use it. */
typedef struct {
    uint8_t valid,none,img[SOM_RIG_BOX][SOM_RIG_BOX],up[SOM_RIG_BOX][SOM_RIG_BOX],stands[SOM_RIG_BOX][SOM_RIG_BOX],on[SOM_RIG_BOX][SOM_RIG_BOX];
    SomRigParts at;SomFrameRig head,body;
} SomRigged;
static const SomRigged *som_look_rigged(const SomLookDraw *d,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]){
    static SomRigged cache[3][8];static unsigned next[3];
    if(who>2u)return NULL;
    for(unsigned i=0;i<8u;i++){SomRigged *g=&cache[who][i];if(g->valid&&!memcmp(g->img,img,sizeof(g->img)))return g->none?NULL:g;}
    SomRigged *g=&cache[who][next[who]++%8u];
    memcpy(g->img,img,sizeof(g->img));g->valid=1;g->none=0;
    if(d->rig){
        g->head=*d->rig;static uint8_t up[SOM_RIG_BOX][SOM_RIG_BOX];
        som_rig_turn_image(&img[0][0],&up[0][0],SOM_RIG_BOX,g->head.orient);som_rig_turn_rig(&g->head,g->head.orient);
        som_rig_parts((const uint8_t(*)[SOM_RIG_BOX])up,who,&g->head,&g->at);memcpy(g->up,up,sizeof(g->up));
    }else if(!som_rig_measure_parts(img,who,SOM_RIG_HINT(som_rig_hint(d->facing),d->family),&g->head,g->up,&g->at)){g->none=1;return NULL;}
    else if(g->head.source<SOM_RIG_SOURCE_POSE)som_look_unknown(who,img,d,&g->head);
    const unsigned k=(g->head.torso-g->head.orient)&3u;
    g->body=g->head;som_rig_turn_rig(&g->body,k);
    som_rig_turn_image(&g->up[0][0],&g->stands[0][0],SOM_RIG_BOX,k);som_rig_turn_image(&g->at.at[0][0],&g->on[0][0],SOM_RIG_BOX,k);
    return g;
}
static SomClassLook som_look_class(const SomAppearance *a,unsigned cls){
    SomClassLook l=som_class_look(cls);
    if(a->outfit==SOM_OUTFIT_HIDDEN)l=som_class_look(SOM_DISCIPLINE_NONE);
    else if(a->outfit==SOM_OUTFIT_NO_HEADGEAR){l.head=-1;l.band=SOM_BAND_NONE;}
    /* what the player put on goes over what the class wears */
    if(a->item[SOM_LS_HEAD].id[0]){l.head=-1;l.band=SOM_BAND_NONE;}
    if(a->item[SOM_LS_TOP].id[0]){l.torso=0;l.sash=0;l.robe=0;}
    return l;
}
static SomLookDraw som_look_draw_of(unsigned who){
    static unsigned last_x[3],last_y[3];static unsigned long moved[3];
    const SomFrameActor *o=&frame.actor[who];
    if(o->x!=last_x[who]||o->y!=last_y[who]){last_x[who]=o->x;last_y[who]=o->y;moved[who]=frame_number;}
    SomLookDraw d;memset(&d,0,sizeof(d));
    d.look=&party_look[who];d.cls=som_disc_member_class(&disciplines,who);d.facing=o->facing;d.family=o->family;
    d.edit=own_on[who]?&own_edit[who]:NULL;d.rig=own_on[who]&&body_on[who]?&body_on[who]->rig:NULL;
    d.pal=o->colours;
    d.cache=&look_cache;d.play=1;
    d.sway=frame_number-moved[who]<8ul?(unsigned)(frame_number>>3)&1u:0u;   /* loose cloth moves while he does */
    return d;
}
static const SomLookFrame *som_look_frame_of(const SomLookDraw *d,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]){
    const SomClassLook c=som_look_class(d->look,d->cls);
    SomLookInput in={img,d->edit,d->pal,d->look,&look_lib,who,SOM_RIG_HINT(som_rig_hint(d->facing),d->family),0u,d->sway,d->family,d->rig};
    in.worn=(c.head>=0?SOM_WORN_HEADGEAR:0u)|(c.torso||(who==0u&&c.sash)?SOM_WORN_TORSO:0u)|(who==0u&&c.band?SOM_WORN_BAND:0u);
    return som_look_dress(d->cache,&in,0);
}
static void som_look_unpack(int format,uint32_t v,unsigned rgb[3]){
    if(format==1){rgb[0]=v>>16&255u;rgb[1]=v>>8&255u;rgb[2]=v&255u;}
    else if(format==2){rgb[0]=(v>>11&31u)<<3;rgb[1]=(v>>5&63u)<<2;rgb[2]=(v&31u)<<3;}
    else{rgb[0]=(v>>10&31u)<<3;rgb[1]=(v>>5&31u)<<3;rgb[2]=(v&31u)<<3;}
}
/* How the screen shows this hero's palette now (256: as it is): the drawn
 * parts fade and darken with him. */
static void som_look_light(int format,const uint8_t *pal,const uint32_t screen[16],const uint8_t known[16],unsigned lit[3]){
    unsigned want[3]={0,0,0},have[3]={0,0,0},plain=0,bright=0,near=0,all=0;
    for(unsigned c=1;c<16u;c++)if(known[c]){
        uint8_t p[3];unsigned s[3];som_look_pal_rgb(pal,c,p);som_look_unpack(format,screen[c],s);
        for(unsigned i=0;i<3u;i++){want[i]+=p[i];have[i]+=s[i];}
        const unsigned same=abs((int)s[0]-p[0])<=8&&abs((int)s[1]-p[1])<=8&&abs((int)s[2]-p[2])<=8;
        const unsigned light=p[0]+p[1]+p[2]>=96;
        plain+=same&&light;bright+=light;near+=same;all++;
    }
    if(plain>=2u||(plain&&2u*plain>=bright)||near==all){lit[0]=lit[1]=lit[2]=256u;return;}   /* unlit colours show: the others are somebody standing over him */
    for(unsigned i=0;i<3u;i++){
        lit[i]=want[i]>=16u?have[i]*256u/want[i]:256u;
        if(lit[i]>=228u&&lit[i]<=284u)lit[i]=256u;      /* the same colour, only expanded differently */
        if(lit[i]>330u)lit[i]=330u;
    }
}
/* FLXTR_SOM_LOOK_DEBUG=1 (or the command look_debug): sockets of the
 * character's left (magenta) and right (cyan), its box, view, turn, item
 * trouble and the picture's id for the calibration file. */
static void som_look_debug(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format,const SomLookFrame *f,
                           unsigned who,int x0,int y0,unsigned long frame){
    if(look_debug<0){const char *e=getenv("FLXTR_SOM_LOOK_DEBUG");look_debug=e&&!strcmp(e,"1");}
    if(!look_debug||!f)return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
#define SOM_LOOK_DOT(x,y,r,g,b) do{const int dx_=(x),dy_=(y);if(dx_>=0&&dy_>=0&&dx_<(int)(width/sx)&&dy_<(int)(height/sy))\
    som_overlay_fill(pixels,pitch,format,(unsigned)dx_*sx,(unsigned)dy_*sy,sx,sy,som_overlay_color(format,r,g,b));}while(0)
    const SomRigBox b=f->rig.opaque;
    if(!f->rig.orient)for(int x=b.l;x<=b.r;x+=2){SOM_LOOK_DOT(x0+x,y0+b.t-1,255,255,255);SOM_LOOK_DOT(x0+x,y0+b.b+1,255,255,255);}
    if(!f->rig.orient)for(int y=b.t;y<=b.b;y+=2){SOM_LOOK_DOT(x0+b.l-1,y0+y,255,255,255);SOM_LOOK_DOT(x0+b.r+1,y0+y,255,255,255);}
    for(unsigned k=0;k<SOM_LK_COUNT&&!f->rig.orient;k++)for(unsigned s=0;s<2u;s++)if(f->socket.ok[k][s])
        SOM_LOOK_DOT(x0+(f->socket.x2[k][s]>>1),y0+f->socket.y[k][s],s?40:255,s?255:60,s?255:220);
#undef SOM_LOOK_DOT
    char line[64];
    snprintf(line,sizeof(line),"%s%s%s%s",f->rig.view<4u?som_look_view_names[f->rig.view]:"none",f->rig.orient?" lying":"",
             f->lack?" no art":"",f->hidden?" hidden":"");
    som_tiny_label(pixels,width,height,pitch,format,line,x0,y0-8,40u,som_overlay_color(format,255,255,255));
    static uint64_t last[3];
    if(last[who]!=f->key){
        last[who]=f->key;
        const uint8_t *ram=som_live_wram();
        fprintf(stderr,"[som-ai] LOOKS %s frame %lu view %s turn %u pose %04X pixels %u%s%s\n",som_party_names[who],frame,
                f->rig.view<4u?som_look_view_names[f->rig.view]:"none",f->rig.orient,ram?som_word(ram+0xE026u+0x200u*who):0u,f->n,
                f->lack?" (a view nobody drew)":"",f->hidden?" (a hidden socket)":"");
    }
}
/* what is dressed and outfitted is the body as shown */
static void som_look_body_worn(unsigned who,uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *x0,int *y0){
    const SomBodyShaped *b=who<SOM_PARTY_MEMBERS?body_on[who]:NULL;
    if(!b||!own_on[who])return;
    memcpy(img,b->img,sizeof(b->img));*x0-=b->sx;*y0-=b->sy;
}
/* A copy of a hero elsewhere (clones, the dodge's trail): the look goes with it. */
static void som_look_draw_copy(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,const uint8_t *ram,
                               const uint8_t *oam,const uint8_t *vram,unsigned who,int dx,int dy){
    if(who>=SOM_PARTY_MEMBERS||(!own_on[who]&&!som_look_on(who))){
        som_bun_draw_copy_oam(pixels,width,height,pitch,pixel_format,ram,oam,vram,who,dx,dy);
        return;
    }
    uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];int x0,y0;
    if(!pixels||!ram||!oam||!vram||!som_armour_compose(oam,vram,who,img,&x0,&y0))return;
    som_look_body_worn(who,img,&x0,&y0);
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    const uint8_t *pal=ram+0x0700u+32u*som_hero_pal(who);
    const SomLookDraw d=som_look_draw_of(who);
    x0+=dx;y0+=dy+1;                                     /* as som_bun_draw_copy_oam */
    for(int y=-SOM_EDIT_MARGIN;y<SOM_EDIT_BOX-SOM_EDIT_MARGIN;y++)for(int x=-SOM_EDIT_MARGIN;x<SOM_EDIT_BOX-SOM_EDIT_MARGIN;x++){
        unsigned c=x>=0&&y>=0&&x<SOM_ARMOUR_BOX&&y<SOM_ARMOUR_BOX?img[y][x]:0u;
        if(d.edit&&d.edit->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN]!=0xFFu)c=d.edit->px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];
        const int ox=x0+x,oy=y0+y;
        if(!c||c>15u||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
        uint8_t rgb[3];som_look_pal_rgb(pal,c,rgb);
        som_overlay_fill(pixels,pitch,pixel_format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,som_overlay_color(pixel_format,rgb[0],rgb[1],rgb[2]));
    }
    const SomLookFrame *f=som_look_on(who)?som_look_frame_of(&d,who,(const uint8_t(*)[SOM_RIG_BOX])img):NULL;
    for(unsigned i=0;f&&i<f->n;i++){
        const int ox=x0+f->px[i].x,oy=y0+f->px[i].y;
        if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
        som_overlay_fill(pixels,pitch,pixel_format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,som_overlay_color(pixel_format,f->px[i].r,f->px[i].g,f->px[i].b));
    }
}
/* A hairstyle on a picture that is not the game's sprite (a drawn move, the
 * creator): the same functions as in play, their own caches. */
static const SomHairEdit *som_look_hair_edit(const SomAppearance *a,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],
                                             unsigned facing,const uint8_t *pal,unsigned *fit){
    static SomHairEdit own;static SomHeadCache cache;
    static SomHatCache hats;
    const unsigned at=som_creator_hair_at(a,&head_pack);
    const SomLookAsset *const hat=som_hat_of(&look_lib,a);
    const SomHairEdit *hair=NULL;
    if(fit)*fit=0;
    if(!at&&!hat)return NULL;
    if(at<SOM_OWN_STYLES){
        if(at&&som_hair_style_edit(at,who,(const uint8_t(*)[48])img,0,0,facing,&own))hair=&own;
        const SomHairEdit *const p=som_hat_press(&hats,hat,who,img,facing,hair,som_hat_salt(a,NULL));
        return p?p:hair;
    }
    const uint8_t *e=som_head_entry(&head_pack,at-SOM_OWN_STYLES);
    const SomHeadRig *rig=som_head_rig_of(e);
    const SomHeadCacheEntry *c=e&&rig?som_head_dress(&cache,img,who,som_rig_hint(facing),e,rig,pal,rig_overrides,rig_override_count):NULL;
    if(c&&fit)*fit=som_head_fit_grade(&c->stats);
    hair=c?&c->edit:NULL;
    const SomHairEdit *const p=som_hat_press(&hats,hat,who,img,facing,hair,som_hat_salt(a,pal));
    return p?p:hair;
}
/* A look's body on a picture: its proportions with the hairstyle already on, or NULL (the body as it is). */
static const SomBodyShaped *som_look_body(SomBodyCache *cache,const SomAppearance *a,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],
                                          unsigned facing,const uint8_t *pal,unsigned *fit){
    int8_t shape[SOM_SH_COUNT];
    if(fit)*fit=0;
    if(!som_appearance_shape(a,shape))return NULL;
    const SomHairEdit *hair=som_look_hair_edit(a,who,img,facing,pal,fit);
    uint64_t salt=som_hat_salt(a,hair?pal:NULL);
    const SomLookAsset *const hat=som_hat_of(&look_lib,a);
    for(const char *c=hat?hat->id:"";*c;c++){salt^=(uint8_t)*c;salt*=1099511628211ull;}
    return som_body_shape(cache,shape,who,som_rig_hint(facing),img,hair,salt);
}
/* Moves the proxy draws itself (Ukemi) hide the game's sprite and its hair
 * tiles: keep the ground under the drawing, then put the hairstyle on it. */
static struct { int on,x,y;uint32_t px[SOM_EDIT_BOX*2][SOM_EDIT_BOX*2]; } look_ground;
static void som_look_drawn_before(const SomNpcWorkState *s,const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
    look_ground.on=0;
    if(!s->active||s->slot>=SOM_PARTY_MEMBERS||(!look_hair[s->slot]&&!som_look_shaped(s->slot)&&!som_hat_of(&look_lib,&party_look[s->slot]))||
       !som_npc_work_compose(s,ram,frame_number,&img[0][0],SOM_ARMOUR_BOX,&look_ground.x,&look_ground.y))return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    look_ground.x-=SOM_EDIT_MARGIN;look_ground.y-=SOM_EDIT_MARGIN;look_ground.on=1;
    for(int y=0;y<SOM_EDIT_BOX*(int)sy;y++)for(int x=0;x<SOM_EDIT_BOX*(int)sx;x++){
        const int ox=look_ground.x*(int)sx+x,oy=look_ground.y*(int)sy+y;
        if(ox>=0&&oy>=0&&ox<(int)width&&oy<(int)height)memcpy(&look_ground.px[y][x],overlay_frame+(size_t)oy*pitch+(size_t)ox*bpp,bpp);
    }
}
static const SomHairEdit *som_look_drawn_after(unsigned who,const uint8_t *ram,uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *x0,int *y0,const SomFrameRig **rig,
                                               unsigned width,unsigned height,size_t pitch){
    *rig=NULL;
    if(!look_ground.on||*x0-SOM_EDIT_MARGIN!=look_ground.x||*y0-SOM_EDIT_MARGIN!=look_ground.y)return NULL;
    look_ground.on=0;
    const uint8_t *o=ram+0xE000u+0x200u*who,*pal=ram+0xDE00u+(128u+((o[0x8B]>>1)&7u)*16u)*2u;
    static SomBodyCache bodies;
    const SomBodyShaped *b=som_look_body(&bodies,&party_look[who],who,(const uint8_t(*)[SOM_RIG_BOX])img,o[0x10],pal,NULL);
    const SomHairEdit *e=b?&b->edit:som_look_hair_edit(&party_look[who],who,(const uint8_t(*)[SOM_RIG_BOX])img,o[0x10],pal,NULL);
    const int mx=b?b->sx:0,my=b?b->sy:0;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    for(int y=0;e&&y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        const uint8_t c=e->px[y][x];
        const int ox=look_ground.x+x-mx,oy=look_ground.y+y-my;
        if(c==0xFFu||c>15u||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
        if(c){
            uint8_t rgb[3];som_look_pal_rgb(pal,c,rgb);
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,som_overlay_color(pixel_format,rgb[0],rgb[1],rgb[2]));
        }else if(x>=mx&&y>=my)for(unsigned j=0;j<sy;j++)for(unsigned i=0;i<sx;i++)
            memcpy(overlay_frame+((size_t)oy*sy+j)*pitch+((size_t)ox*sx+i)*bpp,&look_ground.px[(unsigned)(y-my)*sy+j][(unsigned)(x-mx)*sx+i],bpp);
    }
    if(b){memcpy(img,b->img,sizeof(b->img));*x0-=mx;*y0-=my;*rig=&b->rig;}
    return e;
}
