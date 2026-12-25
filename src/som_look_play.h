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
} SomLookDraw;
static int look_debug=-1;
static SomAnimTrack look_anim[SOM_PARTY_MEMBERS];
static SomClassLook som_look_class(const SomAppearance *a,unsigned cls){
    SomClassLook l=som_class_look(cls);
    if(a->outfit==SOM_OUTFIT_HIDDEN)l=som_class_look(SOM_DISCIPLINE_NONE);
    else if(a->outfit==SOM_OUTFIT_NO_HEADGEAR){l.head=-1;l.band=SOM_BAND_NONE;}
    return l;
}
static SomLookDraw som_look_draw_of(unsigned who,const uint8_t *ram){
    static unsigned last_x[3],last_y[3];static unsigned long moved[3];
    const uint8_t *o=ram+0xE000u+0x200u*who;
    const unsigned x=som_word(o+2),y=som_word(o+4);
    if(x!=last_x[who]||y!=last_y[who]){last_x[who]=x;last_y[who]=y;moved[who]=frame_number;}
    SomLookDraw d;memset(&d,0,sizeof(d));
    d.look=&party_look[who];d.cls=som_disc_member_class(&disciplines,who);d.facing=o[0x10];
    {size_t size=0;const uint8_t *rom=som_art_rom(&size);d.family=som_anim_track(&look_anim[who],o,rom,size);}
    d.edit=own_on[who]?&own_edit[who]:NULL;
    d.pal=ram+0xDE00u+(128u+((o[0x8B]>>1)&7u)*16u)*2u;
    d.cache=&look_cache;d.play=1;
    d.sway=frame_number-moved[who]<8ul?(unsigned)(frame_number>>3)&1u:0u;   /* loose cloth moves while he does */
    return d;
}
static const SomLookFrame *som_look_frame_of(const SomLookDraw *d,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX]){
    const SomClassLook c=som_look_class(d->look,d->cls);
    SomLookInput in={img,d->edit,d->pal,d->look,&look_lib,who,som_rig_hint(d->facing),0u,d->sway,d->family};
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
    unsigned want[3]={0,0,0},have[3]={0,0,0},plain=0;
    for(unsigned c=1;c<16u;c++)if(known[c]){
        uint8_t p[3];unsigned s[3];som_look_pal_rgb(pal,c,p);som_look_unpack(format,screen[c],s);
        for(unsigned i=0;i<3u;i++){want[i]+=p[i];have[i]+=s[i];}
        plain+=p[0]+p[1]+p[2]>=96&&abs((int)s[0]-p[0])<=8&&abs((int)s[1]-p[1])<=8&&abs((int)s[2]-p[2])<=8;
    }
    if(plain>=2u){lit[0]=lit[1]=lit[2]=256u;return;}   /* unlit colours show: the others are somebody standing over him */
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
    const SomLookDraw d=som_look_draw_of(who,ram);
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
    const unsigned at=som_creator_hair_at(a,&head_pack);
    if(fit)*fit=0;
    if(!at)return NULL;
    if(at<SOM_OWN_STYLES)return som_hair_style_edit(at,who,(const uint8_t(*)[48])img,0,0,facing,&own)?&own:NULL;
    const uint8_t *e=som_head_entry(&head_pack,at-SOM_OWN_STYLES);
    const SomHeadRig *rig=som_head_rig_of(e);
    const SomHeadCacheEntry *c=e&&rig?som_head_dress(&cache,img,who,som_rig_hint(facing),e,rig,pal,rig_overrides,rig_override_count):NULL;
    if(c&&fit)*fit=som_head_fit_grade(&c->stats);
    return c?&c->edit:NULL;
}
/* A look's body on a picture: its proportions with the hairstyle already on, or NULL (the body as it is). */
static const SomBodyShaped *som_look_body(SomBodyCache *cache,const SomAppearance *a,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],
                                          unsigned facing,const uint8_t *pal,unsigned *fit){
    int8_t shape[SOM_SH_COUNT];
    if(fit)*fit=0;
    if(!som_appearance_shape(a,shape))return NULL;
    const SomHairEdit *hair=som_look_hair_edit(a,who,img,facing,pal,fit);
    uint64_t salt=1469598103934665603ull;
    for(const char *c=a->hair;*c;c++){salt^=(uint8_t)*c;salt*=1099511628211ull;}
    for(unsigned i=0;hair&&i<32u;i++){salt^=pal[i];salt*=1099511628211ull;}
    return som_body_shape(cache,shape,who,som_rig_hint(facing),img,hair,salt);
}
/* Moves the proxy draws itself (Ukemi) hide the game's sprite and its hair
 * tiles: keep the ground under the drawing, then put the hairstyle on it. */
static struct { int on,x,y;uint32_t px[SOM_EDIT_BOX*2][SOM_EDIT_BOX*2]; } look_ground;
static void som_look_drawn_before(const SomNpcWorkState *s,const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
    look_ground.on=0;
    if(!s->active||s->slot>=SOM_PARTY_MEMBERS||(!look_hair[s->slot]&&!som_look_shaped(s->slot))||
       !som_npc_work_compose(s,ram,frame_number,&img[0][0],SOM_ARMOUR_BOX,&look_ground.x,&look_ground.y))return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    look_ground.x-=SOM_EDIT_MARGIN;look_ground.y-=SOM_EDIT_MARGIN;look_ground.on=1;
    for(int y=0;y<SOM_EDIT_BOX*(int)sy;y++)for(int x=0;x<SOM_EDIT_BOX*(int)sx;x++){
        const int ox=look_ground.x*(int)sx+x,oy=look_ground.y*(int)sy+y;
        if(ox>=0&&oy>=0&&ox<(int)width&&oy<(int)height)memcpy(&look_ground.px[y][x],overlay_frame+(size_t)oy*pitch+(size_t)ox*bpp,bpp);
    }
}
static const SomHairEdit *som_look_drawn_after(unsigned who,const uint8_t *ram,uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],int *x0,int *y0,
                                               unsigned width,unsigned height,size_t pitch){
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
    if(b){memcpy(img,b->img,sizeof(b->img));*x0-=mx;*y0-=my;}
    return e;
}
