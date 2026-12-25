/* The creator's picture and its files. Part of som_ai_proxy.c, after
 * som_armour_hero. A preview is a frame of the game's own animation read from
 * the running ROM and put through the calls play uses: som_look_palette,
 * the hairstyle's edit, som_armour_hero with the class outfit and the look. */
#define SOM_LOOK_PV 112                    /* preview square; the 48 x 48 picture sits at 32,40 */
#define SOM_LOOK_PV_X 32
#define SOM_LOOK_PV_Y 40
#define SOM_LOOK_PV_NONE 0x00FF00FEu       /* nothing drawn here */
static uint32_t look_pv[SOM_LOOK_PV][SOM_LOOK_PV];
typedef struct { uint8_t attack,code,speed;char name[14]; } SomLookAnim;
static SomLookAnim look_anims[80];static unsigned look_anim_count;
static const uint8_t *som_look_rom(SomArtRom *g){
    size_t size=0;const uint8_t *rom=som_art_rom(&size);
    if(!rom)return NULL;
    *g=(SomArtRom){rom,size,0};
    return rom;
}
static void som_look_anims_make(void){
    static const SomLookAnim named[]={{0,0x00,1,"STAND"},{0,0x01,1,"WALK"},{0,0x02,1,"RUN"},{0,0x02,2,"SPRINT"},{1,0,1,"SWING"},{0,0x0E,1,"HURT"},
        {0,0x06,1,"KNOCKED DOWN"},{0,0x15,1,"JUMP"},{0,0x1C,1,"CAST"},{0,0x05,1,"VICTORY"}};
    SomArtRom g;SomArtStep st[256];
    if(look_anim_count||!som_look_rom(&g))return;
    for(unsigned i=0;i<sizeof(named)/sizeof(named[0]);i++)look_anims[look_anim_count++]=named[i];
    for(unsigned attack=1;attack<2u;attack--)for(unsigned code=attack;code<(attack?28u:0x36u);code++){   /* every other move of the ROM */
        int listed=0;
        for(unsigned i=0;i<look_anim_count;i++)listed|=look_anims[i].attack==attack&&look_anims[i].code==code;
        g.bad=0;
        const unsigned n=som_art_script(&g,attack?som_art_attacks(1):SOM_ART_POSES,code,1u,st);
        if(listed||g.bad||!n||look_anim_count>=sizeof(look_anims)/sizeof(look_anims[0]))continue;
        SomLookAnim *a=&look_anims[look_anim_count++];
        a->attack=(uint8_t)attack;a->code=(uint8_t)code;a->speed=1;
        snprintf(a->name,sizeof(a->name),"%s %u",attack?"COMBO":"POSE",code);
    }
}
/* Frame `step` (or the one at game frame `clock`) of a move: the picture, its
 * weapon at the same origin and the step number. */
static int som_look_anim_picture(unsigned who,unsigned anim,unsigned weapon,unsigned view,long step,unsigned long clock,
                                 uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],uint8_t blade[SOM_LOOK_PV][SOM_LOOK_PV],int *blade_behind,
                                 uint16_t five[5],unsigned *at){
    SomArtRom g;SomArtStep st[256];
    if(!som_look_rom(&g)||anim>=look_anim_count||view>3u||who>2u)return 0;
    const SomLookAnim *a=&look_anims[anim];
    const unsigned dir=view==SOM_RIG_BACK?0u:view==SOM_RIG_FRONT?1u:2u;
    const unsigned n=som_art_script(&g,a->attack?som_art_attacks((int)weapon):SOM_ART_POSES,a->code,dir,st);
    if(!n||g.bad)return 0;
    unsigned k=0;
    if(step>=0)k=(unsigned)step%n;
    else{
        unsigned total=0;for(unsigned i=0;i<n;i++)total+=st[i].ticks*4u;
        unsigned long t=clock*a->speed%(total+(a->attack?24u:0u));
        for(k=0;k+1u<n&&t>=st[k].ticks*4u;k++)t-=st[k].ticks*4u;
    }
    if(at)*at=k;
    const unsigned flags=st[k].flags^(view==SOM_RIG_LEFT?0x20u:0u);
    SomArtPiece p[20];int l=0,t=0;
    unsigned m=som_art_pieces(&g,who,(int)weapon,st[k].frame,flags,p);
    if(g.bad||!som_rig_canvas(&g,p,m,img,&l,&t))return 0;
    memset(blade,0,SOM_LOOK_PV*SOM_LOOK_PV);
    if(a->attack){
        static uint8_t tiles[64*32];static unsigned have=99u;
        const unsigned row=weapon*9u;
        if(have!=row){som_art_weapon_tiles(&g,row,tiles);have=row;}
        som_art_weapon_colours(&g,row,five);
        m=som_art_weapon_pieces(&g,row,st[k].frame,flags,p);
        if(!g.bad&&m)(void)som_art_render(&g,p,m,&blade[0][0],SOM_LOOK_PV,SOM_LOOK_PV_X-l,SOM_LOOK_PV_Y-t,tiles,0);
        *blade_behind=!(som_art_8(&g,som_art_off(0xD4,som_art_weapon_list(&g,row,st[k].frame)))&0x80u);
    }
    return !g.bad;
}
/* Draw a look on a picture into look_pv. pal: NULL for the game's own colours. */
static void som_look_preview(const SomAppearance *a,unsigned who,unsigned cls,const uint8_t picture[SOM_RIG_BOX][SOM_RIG_BOX],unsigned facing,
                             const uint8_t *live_pal,unsigned sway,const uint8_t (*blade)[SOM_LOOK_PV],int blade_behind,const uint16_t *five,
                             unsigned family,int *lack,unsigned *fit){
    static SomLookCache cache;static uint8_t pal[32],img[SOM_RIG_BOX][SOM_RIG_BOX];
    if(live_pal)memcpy(pal,live_pal,32);
    else{
        SomArtRom g;uint8_t orig[32]={0};uint16_t c[15];
        if(!som_look_rom(&g))return;
        som_art_colours(&g,who,c);
        for(unsigned i=0;i<15u;i++){orig[2u*i+2u]=(uint8_t)c[i];orig[2u*i+3u]=(uint8_t)(c[i]>>8);}
        som_look_palette(a,who,som_creator_hair_at(a,&head_pack),som_disc_class_profile(cls),orig,pal);
    }
    memcpy(img,picture,sizeof(img));
    static SomBodyCache bodies;
    const SomBodyShaped *body=som_look_body(&bodies,a,who,(const uint8_t(*)[SOM_RIG_BOX])img,facing,pal,fit);
    const int ax=SOM_LOOK_PV_X-(body?body->sx:0),ay=SOM_LOOK_PV_Y-(body?body->sy:0);          /* where the picture's canvas lies */
    if(body)memcpy(img,body->img,sizeof(img));
    for(unsigned y=0;y<SOM_LOOK_PV;y++)for(unsigned x=0;x<SOM_LOOK_PV;x++)look_pv[y][x]=SOM_LOOK_PV_NONE;
    uint32_t steel[5]={0};
    if(blade){                                     /* the weapon, in its chosen colour as in play */
        const SomLookColour *w=&a->colour[SOM_LC_WEAPON];
        int lo=256,hi=-1,luma[5];uint8_t rgb[5][3],ramp[3][3];
        for(unsigned i=0;i<5u;i++){
            rgb[i][0]=(uint8_t)((five[i]&31u)<<3);rgb[i][1]=(uint8_t)((five[i]>>5&31u)<<3);rgb[i][2]=(uint8_t)((five[i]>>10&31u)<<3);
            luma[i]=som_look_luma(rgb[i]);if(luma[i]<lo)lo=luma[i];if(luma[i]>hi)hi=luma[i];
        }
        if(w->set)som_look_ramp(w,ramp);
        for(unsigned i=0;i<5u;i++){
            if(w->set)som_look_ramp_at((const uint8_t(*)[3])ramp,hi>lo?(luma[i]-lo)*256/(hi-lo):128,rgb[i]);
            steel[i]=som_overlay_color(1,rgb[i][0],rgb[i][1],rgb[i][2]);
        }
        for(unsigned y=0;blade_behind&&y<SOM_LOOK_PV;y++)for(unsigned x=0;x<SOM_LOOK_PV;x++)if(blade[y][x])look_pv[y][x]=steel[(blade[y][x]-1u)%5u];
    }
    const SomHairEdit *edit=body?&body->edit:som_look_hair_edit(a,who,(const uint8_t(*)[SOM_RIG_BOX])img,facing,pal,fit);
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        const int px=x-SOM_EDIT_MARGIN,py=y-SOM_EDIT_MARGIN;
        unsigned c=px>=0&&py>=0&&px<SOM_RIG_BOX&&py<SOM_RIG_BOX?img[py][px]:0u;
        if(edit&&edit->px[y][x]!=0xFFu)c=edit->px[y][x];
        if(!c||c>15u)continue;
        uint8_t rgb[3];som_look_pal_rgb(pal,c,rgb);
        if(py+ay<0||px+ax<0||py+ay>=SOM_LOOK_PV||px+ax>=SOM_LOOK_PV)continue;
        look_pv[py+ay][px+ax]=som_overlay_color(1,rgb[0],rgb[1],rgb[2]);
    }
    SomLookDraw d;memset(&d,0,sizeof(d));
    d.look=a;d.cls=cls;d.facing=facing;d.family=family;d.edit=edit;d.rig=body?&body->rig:NULL;d.pal=pal;d.cache=&cache;d.sway=sway;
    som_armour_hero((uint8_t*)look_pv,SOM_LOOK_PV,SOM_LOOK_PV,SOM_LOOK_PV*4u,1,NULL,NULL,NULL,NULL,0u,who,img,ax,ay,&d);
    for(unsigned y=0;blade&&!blade_behind&&y<SOM_LOOK_PV;y++)for(unsigned x=0;x<SOM_LOOK_PV;x++)if(blade[y][x])look_pv[y][x]=steel[(blade[y][x]-1u)%5u];
    if(lack){const SomLookFrame *f=som_look_active(&look_lib,a)?som_look_frame_of(&d,who,(const uint8_t(*)[SOM_RIG_BOX])img):NULL;*lack=f&&f->lack;}
}
/* look_pv onto the frame: its pixel (cx, cy) at base (ox, oy), clipped to x0..x1, y0..y1. */
static void som_look_preview_blit(unsigned width,unsigned height,size_t pitch,int cx,int cy,int ox,int oy,int scale,int x0,int y0,int x1,int y1){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    for(int y=0;y<SOM_LOOK_PV;y++)for(int x=0;x<SOM_LOOK_PV;x++){
        const uint32_t v=look_pv[y][x];
        const int px=ox+(x-cx)*scale,py=oy+(y-cy)*scale;
        if(v==SOM_LOOK_PV_NONE||px<x0||py<y0||px+scale>x1||py+scale>y1)continue;
        som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)px*sx,(unsigned)py*sy,(unsigned)scale*sx,(unsigned)scale*sy,
                         som_overlay_color(pixel_format,v>>16&255u,v>>8&255u,v&255u));
    }
}
static unsigned som_look_facing_byte(unsigned view){return view==SOM_RIG_BACK?0x00u:view==SOM_RIG_FRONT?0x01u:view==SOM_RIG_RIGHT?0x02u:0x82u;}
static uint64_t look_creator_picture;static unsigned look_creator_view,look_creator_who,look_creator_family=SOM_ANIM_UNKNOWN;
/* The creator, and the naming page after it. 1: this frame is presented. */
static int som_look_creator_video(const void *data,unsigned width,unsigned height,size_t pitch){
    const int naming=on_turbo&&!sprite_creator.active?som_creator_slot(som_live_wram()):-1;
    const int named=naming>=0&&(look_hair[naming]||som_look_on((unsigned)naming)||som_look_colours_set(&party_look[naming],look_hair[naming]));
    if((!sprite_creator.active&&!named)||(width!=256u&&width!=512u)||(height!=224u&&height!=448u)||pixel_format<0||pixel_format>2)return 0;
    const size_t row=(size_t)width*(pixel_format==1?4u:2u),size=row*height;
    if(size>overlay_frame_size){
        uint8_t *grown=realloc(overlay_frame,size);
        if(!grown)return 0;
        overlay_frame=grown;overlay_frame_size=size;
    }
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],blade[SOM_LOOK_PV][SOM_LOOK_PV];
    uint16_t five[5]={0};int behind=0;
    som_look_anims_make();
    if(!sprite_creator.active){
        if(!data||data==RETRO_HW_FRAME_BUFFER_VALID||pitch<row)return 0;
        const uint8_t *matte=backend_name_matte?backend_name_matte():NULL;
        if(!matte||!som_look_anim_picture((unsigned)naming,0,1u,SOM_RIG_FRONT,0,0,img,blade,&behind,five,NULL))return 0;
        for(unsigned y=0;y<height;y++)memcpy(overlay_frame+(size_t)y*row,(const uint8_t*)data+(size_t)y*pitch,row);
        /* the naming sprite is the standing front picture: matched by its matte's box */
        int ml=18,mt=32,pl=SOM_RIG_BOX,pt=SOM_RIG_BOX;
        for(int y=0;y<32;y++)for(int x=0;x<18;x++)if(matte[y*18+x]){if(x<ml)ml=x;if(y<mt)mt=y;}
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){if(x<pl)pl=x;if(y<pt)pt=y;}
        if(ml>=18)return 0;
        som_look_preview(&party_look[naming],(unsigned)naming,creator_class[naming]?creator_class[naming]-1u:SOM_DISCIPLINE_NONE,
                         (const uint8_t(*)[SOM_RIG_BOX])img,0x01u,NULL,0u,NULL,0,five,SOM_ANIM_IDLE,NULL,NULL);
        som_look_preview_blit(width,height,row,SOM_LOOK_PV_X,SOM_LOOK_PV_Y,143+ml-pl,16+mt-pt,1,0,0,256,224);
        som_present(width,height,row);
        return 1;
    }
    SomCreator *m=&sprite_creator;
    m->anims=look_anim_count;
    static const unsigned order[4]={SOM_RIG_FRONT,SOM_RIG_RIGHT,SOM_RIG_BACK,SOM_RIG_LEFT};
    const unsigned view=order[m->facing<4u?m->facing:(frame_number/72ul)%4ul],who=m->slot%3u;
    const SomLookAnim *a=m->anim<look_anim_count?&look_anims[m->anim]:NULL;
    int lack=0;unsigned fit=0,at=0;const char *warning="NO PICTURE OF THIS MOVE";

    if(m->person){som_people_panel(m,width,height,row,a?a->name:NULL,view);return 1;}
    if(m->facing==5u){                             /* all four sides at once, for one-sided things */
        som_creator_draw(m,overlay_frame,width,height,row,pixel_format,&look_lib,&head_pack,a?a->name:NULL,NULL);
        static const char *const names[4]={"FRONT","RIGHT","BACK","LEFT"};
        const unsigned cls=m->cls?m->cls-1u:creator_debug?som_disc_member_class(&disciplines,who):SOM_DISCIPLINE_NONE;
        for(unsigned i=0;i<4u;i++){
            const int gx=8+44*(int)(i%2u),gy=48+68*(int)(i/2u);
            if(!som_look_anim_picture(who,m->anim,m->weapon,order[i],m->paused?(long)m->step:-1,frame_number,img,blade,&behind,five,&at))continue;
            if(!m->paused&&!i)m->step=at;
            som_look_preview(&m->look,who,cls,(const uint8_t(*)[SOM_RIG_BOX])img,som_look_facing_byte(order[i]),NULL,0u,
                             a&&a->attack?(const uint8_t(*)[SOM_LOOK_PV])blade:NULL,behind,five,SOM_ANIM_UNKNOWN,NULL,NULL);
            int l=SOM_RIG_BOX,r=-1,b=0;
            for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;if(y>b)b=y;}
            som_look_preview_blit(width,height,row,SOM_LOOK_PV_X+(l+r+1)/2,SOM_LOOK_PV_Y+b,gx+22,gy+50,1,gx,gy,gx+44,gy+66);
            som_tiny_label(overlay_frame,width,height,row,pixel_format,names[i],gx+12,gy+57,8u,som_overlay_color(pixel_format,132,225,181));
        }
        som_present(width,height,row);
        return 1;
    }
    const int have=som_look_anim_picture(who,m->anim,m->weapon,view,m->paused?(long)m->step:-1,frame_number,img,blade,&behind,five,&at);
    if(have){
        look_creator_picture=som_rig_fingerprint(&img[0][0],sizeof(img),who);look_creator_view=view;look_creator_who=who;
        look_creator_family=a?som_anim_family(a->attack?a->code<4u?0x20u:0x80u:0u,a->code):SOM_ANIM_UNKNOWN;
        if(!m->paused)m->step=at;
        const unsigned cls=m->cls?m->cls-1u:creator_debug?som_disc_member_class(&disciplines,who):SOM_DISCIPLINE_NONE;
        som_look_preview(&m->look,who,cls,(const uint8_t(*)[SOM_RIG_BOX])img,som_look_facing_byte(view),NULL,
                         a&&a->code&&!a->attack&&!m->paused?(unsigned)(frame_number>>3)&1u:0u,
                         a&&a->attack?(const uint8_t(*)[SOM_LOOK_PV])blade:NULL,behind,five,look_creator_family,&lack,&fit);
        warning=som_creator_warning(m,&look_lib,&head_pack,view,lack,fit);
    }
    som_creator_draw(m,overlay_frame,width,height,row,pixel_format,&look_lib,&head_pack,a?a->name:NULL,warning);
    if(have){                                      /* feet on the panel's ground, the body in its middle */
        int l=SOM_RIG_BOX,r=-1,b=0;
        for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;if(y>b)b=y;}
        som_look_preview_blit(width,height,row,SOM_LOOK_PV_X+(l+r+1)/2,SOM_LOOK_PV_Y+b,52,m->zoom==2u?172:160,(int)m->zoom+1,8,48,96,184);
    }
    som_present(width,height,row);
    return 1;
}
/* The equip menu's doll: the hero in the chosen occasion's clothes, turning. */
static void som_gear_doll(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    static const unsigned order[4]={SOM_RIG_FRONT,SOM_RIG_RIGHT,SOM_RIG_BACK,SOM_RIG_LEFT};
    static uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],blade[SOM_LOOK_PV][SOM_LOOK_PV];uint16_t five[5]={0};int behind=0;unsigned at=0;
    const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS,view=order[(frame_number/72ul)%4ul];
    som_heads_load();som_look_load(0);som_look_anims_make();
    if(!som_look_anim_picture(who,0,1u,view,-1,frame_number,img,blade,&behind,five,&at))return;
    const SomAppearance a=som_gear_look(&look_own[who],&look_wardrobe[who],gear_menu.occasion);
    som_look_preview(&a,who,som_disc_member_class(&disciplines,who),(const uint8_t(*)[SOM_RIG_BOX])img,som_look_facing_byte(view),NULL,0u,
                     NULL,0,five,SOM_ANIM_IDLE,NULL,NULL);
    int l=SOM_RIG_BOX,r=-1,b=0;
    for(int y=0;y<SOM_RIG_BOX;y++)for(int x=0;x<SOM_RIG_BOX;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;if(y>b)b=y;}
    uint8_t *const was=overlay_frame;overlay_frame=pixels;                 /* the page's own frame */
    som_look_preview_blit(width,height,pitch,SOM_LOOK_PV_X+(l+r+1)/2,SOM_LOOK_PV_Y+b,210,150,2,170,46,246,172);
    overlay_frame=was;
}
/* A mouse or a finger, in base pixels of the picture. 0: this frontend has none. */
static int som_creator_pointer(SomCreatorPointer *p){
    if(!frontend_state)return 0;
    const int x=frontend_state(0,RETRO_DEVICE_POINTER,0,RETRO_DEVICE_ID_POINTER_X),y=frontend_state(0,RETRO_DEVICE_POINTER,0,RETRO_DEVICE_ID_POINTER_Y);
    p->down=frontend_state(0,RETRO_DEVICE_POINTER,0,RETRO_DEVICE_ID_POINTER_PRESSED)!=0;
    p->x=(x+0x7FFF)*256/0xFFFF;p->y=(y+0x7FFF)*224/0xFFFF;
    return 1;
}
static void som_look_calibration_save(void){
    static char text[32768];size_t n=(size_t)snprintf(text,sizeof(text),"som-look-pack 1 calibration\n");
    for(unsigned i=0;i<look_lib.fixes&&n<sizeof(text)-128u;i++)n+=som_look_fix_format(&look_lib.fix[i],text+n,sizeof(text)-n);
    if(!som_look_file_write(SOM_LOOK_CALIBRATION,text,n))fprintf(stderr,"[som-ai] LOOKS calibration not written\n");
    else fprintf(stderr,"[som-ai] LOOKS %u corrections written\n",look_lib.fixes);
}
/* What the panel asked for: presets, files, moving an asset. */
static void som_creator_service(SomCreator *m){
    static int unsaved;
    if(m->adjust_id[0]&&(m->adjust_dx||m->adjust_dy)){
        /* starts from the correction in force, so a more exact one does not jump */
        const uint64_t picture=m->adjust_scope==SOM_ADJUST_PICTURE?look_creator_picture:0u;
        const unsigned family=m->adjust_scope==SOM_ADJUST_MOVE?look_creator_family:SOM_ANIM_UNKNOWN;
        const SomLookFix *old=som_look_fix_find(&look_lib,m->adjust_id,look_creator_who,look_creator_view,look_creator_family,look_creator_picture);
        const SomLookFix from=old?*old:(SomLookFix){.dx=0};
        SomLookFix *f=som_look_fix_put(&look_lib,m->adjust_id,look_creator_who,look_creator_view,family,picture);
        if(f){
            /* in a mirrored view the asset's own right is the screen's left */
            const int i=som_look_find(&look_lib,m->adjust_id);int mirror=0,lack=0;
            const unsigned slot=i>=0?look_lib.asset[i].slot:0u;
            if(i>=0)(void)som_look_view(&look_lib.asset[i],look_creator_who,look_creator_view,m->look.item[slot].side==SOM_SIDE_RIGHT,&mirror,&lack);
            f->dx=(int8_t)(from.dx+(mirror?-m->adjust_dx:m->adjust_dx));f->dy=(int8_t)(from.dy+m->adjust_dy);f->z=from.z;
            look_lib.revision++;unsaved=1;
            snprintf(m->message,sizeof(m->message),"MOVED %d,%d",f->dx,f->dy);m->message_frames=90u;
        }else som_creator_say(m,"TOO MANY CORRECTIONS");
        m->adjust_dx=m->adjust_dy=0;
    }
    if(m->adjust_done&&unsaved){unsaved=0;m->adjust_done=0;som_look_calibration_save();}
    if(!m->ask)return;
    char path[300],text[SOM_LOOK_TEXT];
    static const char *const names[3]={"randi","primm","popoi"};
    const unsigned ask=m->ask;m->ask=0;
    if(ask==SOM_CREATOR_ASK_SAVE||ask==SOM_CREATOR_ASK_LOAD)snprintf(path,sizeof(path),SOM_LOOK_PRESET,(unsigned)m->preset+1u);
    else if(ask==SOM_CREATOR_ASK_EXPORT)snprintf(path,sizeof(path),SOM_LOOK_EXPORT,names[m->slot%3u]);
    else snprintf(path,sizeof(path),"%s",SOM_LOOK_IMPORT);
    if(ask==SOM_CREATOR_ASK_EXPORT&&m->people){                    /* in play everybody is a JSON profile, heroes too */
        const int ok=som_people_export(m,path,sizeof(path));
        som_creator_say(m,ok?"EXPORTED TO SOM_LOOKS":"COULD NOT WRITE IT");
        fprintf(stderr,"[som-ai] CREATOR %s %s\n",ok?"wrote":"could not write",path);
        return;
    }
    if(ask==SOM_CREATOR_ASK_IMPORT&&m->people){
        const int ok=som_people_import(m);
        if(ok>=0){som_creator_say(m,ok?"LOADED":"IMPORT.JSON IS NOT RIGHT");fprintf(stderr,"[som-ai] CREATOR import.json %s\n",ok?"read":"refused");return;}
    }
    if(ask==SOM_CREATOR_ASK_SAVE||ask==SOM_CREATOR_ASK_EXPORT){
        const size_t n=som_appearance_format(&m->look,text,sizeof(text));
        const int ok=n&&som_look_file_write(path,text,n);
        som_creator_say(m,ok?ask==SOM_CREATOR_ASK_SAVE?"PRESET SAVED":"EXPORTED TO SOM_LOOKS":"COULD NOT WRITE IT");
        fprintf(stderr,"[som-ai] CREATOR %s %s\n",ok?"wrote":"could not write",path);
    }else{
        SomAppearance a;
        const int ok=som_look_file(path,text,sizeof(text))&&som_appearance_parse(text,&a,NULL);
        if(ok){if(!m->person)som_gear_keep(&m->look,&a);m->look=a;som_look_history_push(&m->history,&m->look);}
        som_creator_say(m,ok?"LOADED":ask==SOM_CREATOR_ASK_LOAD?"THIS SLOT IS EMPTY":"NO SOM_LOOKS/IMPORT.TXT");
        fprintf(stderr,"[som-ai] CREATOR %s %s\n",ok?"read":"could not read",path);
    }
}
/* Commands for tests and content work: look_debug, look_reload, look_reset_W,
 * look_outfit_W_N, look_build_W_N, look_hair_W_ID, look_colour_W_CHANNEL_RRGGBB,
 * look_item_W_SLOT_ID_SIDE, look_parity, look_print, look_keep_W_OCCASION,
 * look_drop_W_OCCASION, look_wearing. */
static int look_parity_wanted,look_watching;
/* look_watch_on .. look_watch_off: every frame of play, every change of picture.
 * late: the screen shows the hero's last picture, not the one that was
 * dressed. lit: frames in a flash, in the dark or behind somebody, where
 * colours cannot be compared; only counted. */
typedef struct {
    unsigned long frames,changes,unknown,late,other,left,lit;uint8_t pose[32];int last,x,y,have;
    uint8_t was[SOM_EDIT_BOX][SOM_EDIT_BOX];
} SomLookWatch;
static SomLookWatch look_watch[3];
static uint8_t *look_parity_base;static size_t look_parity_size;      /* the frame before anything is painted over it */
static int som_look_command(const char *c){
    unsigned w=0,n=0;char a1[32]="",a2[32]="",a3[32]="";
    som_heads_load();som_look_load(0);
    if(!strcmp(c,"debug")){look_debug=look_debug==1?0:1;return 1;}
    if(!strcmp(c,"reload")){som_look_load(1);for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++){const SomAppearance a=look_own[i];som_look_set(i,&a);}return 1;}
    if(!strcmp(c,"parity")){look_parity_wanted=1;return 1;}
    if(!strcmp(c,"watch_on")){memset(look_watch,0,sizeof(look_watch));look_watching=1;return 1;}
    if(!strcmp(c,"watch_off")){
        look_watching=0;
        for(unsigned i=0;i<3u;i++){
            const SomLookWatch *t=&look_watch[i];unsigned poses=0;
            for(unsigned p=0;p<256u;p++)poses+=t->pose[p>>3]>>(p&7u)&1u;
            fprintf(stderr,"[som-ai] RIG WATCH %s: %lu frames, %u poses, %lu changes, %lu unknown, %lu late, %lu different, %lu left over (%lu lit or behind; party: %lu cut by the screen, %lu held)\n",
                    som_party_names[i],t->frames,poses,t->changes,t->unknown,t->late,t->other,t->left,t->lit,rig_cut,rig_held);
        }
        return 1;
    }
    if(!strcmp(c,"family")){                       /* which animation each hero is in, and how it was told */
        const uint8_t *ram=som_live_wram();
        for(unsigned i=0;ram&&i<SOM_PARTY_MEMBERS;i++){
            const uint8_t *o=ram+0xE000u+0x200u*i;size_t size=0;const uint8_t *rom=som_art_rom(&size);
            if(o[0]!=1u)continue;
            const unsigned f=som_anim_track(&look_anim[i],o,rom,size);
            fprintf(stderr,"[som-ai] LOOKS family %s %s: state %02X number %02X facing %02X frame %u script %04X; exact %lu, kept %lu, found %lu, unknown %lu\n",
                    som_party_names[i],f<SOM_ANIM_FAMILY_COUNT?som_anim_names[f]:"unknown",o[0x1C],o[0x11],o[0x10],som_word(o+0x26)>>1,som_word(o+0x16),
                    look_anim[i].exact,look_anim[i].kept,look_anim[i].found,look_anim[i].unknown);
        }
        return 1;
    }
    if(!strcmp(c,"forget")){                       /* as a new start of the core: the save in play is read again */
        memset(look_wardrobe,0,sizeof(look_wardrobe));memset(&look_found,0,sizeof(look_found));
        for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++){SomAppearance a;som_appearance_init(&a);som_look_set(i,&a);}
        prog.owner=0;prog_was_field=0;return 1;
    }
    if(!strcmp(c,"print")){
        static char text[SOM_LOOK_PARTY_TEXT];
        if(!som_look_party_text(text,sizeof(text)))return 0;
        for(const char *p=text;*p;){
            const size_t n=strcspn(p,"\n");
            fprintf(stderr,"[som-ai] LOOK %.*s\n",(int)n,p);
            p+=n;if(*p)p++;
        }
        return 1;
    }
    if(sscanf(c,"keep_%u_%31[a-z]",&w,a1)==2&&w<3u){   /* what is worn now becomes that occasion's outfit; "drop": it is given away */
        const int o=som_look_name_index(som_wardrobe_names,SOM_WD_COUNT,a1);
        if(o<=0)return 0;
        som_dress_take(&look_own[w],&look_wardrobe[w].d[o]);som_look_dressed(w);return 1;
    }
    if(sscanf(c,"drop_%u_%31[a-z]",&w,a1)==2&&w<3u){
        const int o=som_look_name_index(som_wardrobe_names,SOM_WD_COUNT,a1);
        if(o<=0)return 0;
        memset(&look_wardrobe[w].d[o],0,sizeof(SomDress));som_look_dressed(w);return 1;
    }
    if(!strcmp(c,"wearing")){
        fprintf(stderr,"[som-ai] LOOKS occasion %s/%s:",som_wardrobe_names[look_first],som_wardrobe_names[look_second]);
        for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++)fprintf(stderr," %s %s",som_party_names[i],som_wardrobe_names[look_wearing[i]]);
        fputc('\n',stderr);return 1;
    }
    SomAppearance a;
    if(sscanf(c,"reset_%u",&w)==1&&w<3u){som_appearance_init(&a);som_look_set(w,&a);return 1;}
    if(sscanf(c,"outfit_%u_%u",&w,&n)==2&&w<3u&&n<SOM_OUTFIT_MODES){a=look_own[w];a.outfit=(uint8_t)n;som_look_set(w,&a);return 1;}
    if(sscanf(c,"build_%u_%u",&w,&n)==2&&w<3u&&n<SOM_BUILDS){a=look_own[w];a.build=(uint8_t)n;som_look_set(w,&a);return 1;}
    if(sscanf(c,"hair_%u_%31s",&w,a1)==2&&w<3u&&som_look_id_ok(a1)){a=look_own[w];som_look_id_set(a.hair,a1);som_look_set(w,&a);return 1;}
    if(sscanf(c,"colour_%u_%31[a-z]_%31s",&w,a1,a2)==3&&w<3u){
        const int ch=som_look_name_index(som_look_channel_names,SOM_LC_COUNT,a1);a=look_own[w];
        if(ch<0||!som_look_rgb_parse(a2,&a.colour[ch]))return 0;
        som_look_set(w,&a);return 1;
    }
    if(sscanf(c,"item_%u_%31[a-z]_%31[a-z0-9.-]_%31s",&w,a1,a2,a3)==4&&w<3u){
        const int slot=som_look_name_index(som_look_slot_names,SOM_LS_COUNT,a1),side=som_look_name_index(som_look_side_names,SOM_SIDES,a3);
        if(slot<0||side<0||!som_look_id_ok(a2))return 0;
        a=look_own[w];memset(&a.item[slot],0,sizeof(a.item[0]));som_look_id_set(a.item[slot].id,a2);a.item[slot].side=(uint8_t)side;
        som_look_set(w,&a);return 1;
    }
    return 0;
}
static void som_look_parity_before(unsigned height,size_t pitch){
    if(!look_parity_wanted&&!look_watching)return;
    if(look_parity_size<(size_t)height*pitch){
        uint8_t *g=realloc(look_parity_base,(size_t)height*pitch);
        if(!g)return;
        look_parity_base=g;look_parity_size=(size_t)height*pitch;
    }
    memcpy(look_parity_base,overlay_frame,(size_t)height*pitch);
}
/* The part of a hero's drawn canvas (its corner at x0, y0) the frame shows, in 1/256. */
static unsigned som_look_shown(const uint8_t canvas[SOM_EDIT_BOX][SOM_EDIT_BOX],int x0,int y0,const uint8_t *pal,unsigned width,unsigned height,size_t pitch){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;unsigned all=0,hit=0;
    for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
        const int ox=x0+x,oy=y0+y;
        if(!canvas[y][x]||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
        uint8_t p[3];uint32_t v=0;unsigned a[3];
        som_look_pal_rgb(pal,canvas[y][x],p);memcpy(&v,look_parity_base+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);som_look_unpack(pixel_format,v,a);
        all++;hit+=abs((int)a[0]-p[0])<=8&&abs((int)a[1]-p[1])<=8&&abs((int)a[2]-p[2])<=8;
    }
    return all?hit*256u/all:0u;
}
/* look_parity: this frame's heroes against the creator's drawing of the same
 * pictures, pixel for pixel, where nothing stands in front of them. */
static void som_look_parity(unsigned width,unsigned height,size_t pitch,const uint8_t *ram,const uint8_t *oam,const uint8_t *vram,
                            const uint8_t *depth,unsigned depth_pitch){
    const int asked=look_parity_wanted;
    if((!asked&&!look_watching)||look_parity_size<(size_t)height*pitch||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu)return;
    look_parity_wanted=0;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=pixel_format==1?4u:2u;
    static uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER],held[224][256];
    memset(held,0,sizeof(held));
    for(unsigned pass=0;pass<2u;pass++)for(unsigned who=0;who<3u;who++){   /* first: who draws where */
        uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];int x0,y0;
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1u||!som_armour_compose(oam,vram,who,img,&x0,&y0))continue;
        som_rig_see(who,ram,img,&x0,&y0);
        const SomLookDraw d=som_look_draw_of(who,ram);
        som_look_preview(&party_look[who],who,d.cls,(const uint8_t(*)[SOM_RIG_BOX])img,d.facing,d.pal,d.sway,NULL,0,NULL,d.family,NULL,NULL);
        const unsigned layer=som_owner_sprite_depth(oam,who)&31u;
        const unsigned covered=som_armour_cover(oam,vram,who,x0-8,y0-8,cover);
        unsigned same=0,other=0,hidden=0,left=0;
        const SomBodyShaped *b=own_on[who]?body_on[who]:NULL;
        const int mx=SOM_EDIT_MARGIN+(b?b->sx:0),my=SOM_EDIT_MARGIN+(b?b->sy:0);
        for(int y=0;y<SOM_LOOK_PV;y++)for(int x=0;x<SOM_LOOK_PV;x++){
            const int cx=x-SOM_LOOK_PV_X,cy=y-SOM_LOOK_PV_Y,ox=x0+cx,oy=y0+cy;
            const unsigned e=d.edit&&cx>=-mx&&cy>=-my&&cx<SOM_EDIT_BOX-mx&&cy<SOM_EDIT_BOX-my?d.edit->px[cy+my][cx+mx]:0xFFu;
            if(pass&&!e&&look_pv[y][x]==SOM_LOOK_PV_NONE&&ox>=0&&oy>=0&&ox<256&&oy<224&&cx>=0&&cy>=0&&cx<SOM_RIG_BOX&&cy<SOM_RIG_BOX&&img[cy][cx]&&!held[oy][ox]){
                uint8_t p[3];uint32_t v=0;unsigned a[3];                /* taken away: is the game's own pixel still there? */
                som_look_pal_rgb(d.pal,img[cy][cx],p);memcpy(&v,look_parity_base+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);som_look_unpack(pixel_format,v,a);
                left+=abs((int)a[0]-p[0])<=8&&abs((int)a[1]-p[1])<=8&&abs((int)a[2]-p[2])<=8;
            }
            if(look_pv[y][x]==SOM_LOOK_PV_NONE||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy)||ox>=256||oy>=224)continue;
            if(!pass){held[oy][ox]|=(uint8_t)(1u<<who);continue;}
            if(held[oy][ox]!=1u<<who)continue;                  /* party members standing in each other */
            if(depth&&(depth[(size_t)oy*depth_pitch+(size_t)ox]&31u)>layer)continue;
            if(covered&&cx+8>=0&&cy+8>=0&&cx+8<SOM_ARMOUR_COVER&&cy+8<SOM_ARMOUR_COVER&&cover[cy+8][cx+8])continue;
            uint32_t v=0;unsigned a[3],b[3];
            unsigned c=cx>=0&&cy>=0&&cx<SOM_RIG_BOX&&cy<SOM_RIG_BOX?img[cy][cx]:0u;
            if(e!=0xFFu)c=e;
            const int later=e!=0xFFu&&e&&!own_done[who][cy+my][cx+mx];      /* off the game's own sprites: painted after the snapshot */
            if(c&&c<16u&&!later){                                       /* does the game show his sprite here at all? */
                uint8_t p[3];som_look_pal_rgb(d.pal,c,p);
                memcpy(&v,look_parity_base+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);som_look_unpack(pixel_format,v,a);
                if(abs((int)a[0]-p[0])>8||abs((int)a[1]-p[1])>8||abs((int)a[2]-p[2])>8){hidden++;continue;}
                v=0;
            }
            memcpy(&v,overlay_frame+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
            som_look_unpack(pixel_format,v,a);som_look_unpack(1,look_pv[y][x],b);
            if(abs((int)a[0]-(int)b[0])<=8&&abs((int)a[1]-(int)b[1])<=8&&abs((int)a[2]-(int)b[2])<=8)same++;
            else if(other++<6u&&(asked||(look_watch[who].other<12u&&hidden<=same/16u)))fprintf(stderr,"[som-ai] LOOKS parity %s at %d,%d: play %02X%02X%02X, creator %02X%02X%02X\n",som_party_names[who],cx,cy,a[0],a[1],a[2],b[0],b[1],b[2]);
        }
        if(pass&&look_watching){
            SomLookWatch *t=&look_watch[who];
            const SomRigged *g=som_look_rigged(&(SomLookDraw){.facing=d.facing,.family=d.family},who,(const uint8_t(*)[SOM_RIG_BOX])img);
            const int pose=g?g->head.pose:-1;
            t->frames++;t->changes+=pose!=t->last;t->last=pose;t->unknown+=!g||g->head.source<SOM_RIG_SOURCE_POSE;
            static uint8_t now[SOM_EDIT_BOX][SOM_EDIT_BOX];
            for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
                const int ix=x-mx,iy=y-my;const unsigned e=d.edit?d.edit->px[y][x]:0xFFu;
                now[y][x]=(uint8_t)(e!=0xFFu?(own_done[who][y][x]||!e?e:0u):ix>=0&&iy>=0&&ix<SOM_RIG_BOX&&iy<SOM_RIG_BOX?img[iy][ix]:0u);
            }
            if(t->have&&memcmp(t->was,now,sizeof(now))){
                const unsigned is=som_look_shown((const uint8_t(*)[SOM_EDIT_BOX])now,x0-mx,y0-my,d.pal,width,height,pitch),
                               before=som_look_shown((const uint8_t(*)[SOM_EDIT_BOX])t->was,t->x,t->y,d.pal,width,height,pitch);
                t->late+=before>is+16u;
            }
            memcpy(t->was,now,sizeof(now));t->x=x0-mx;t->y=y0-my;t->have=1;
            if(hidden>same/16u)t->lit++;else{t->other+=other>1u?other:0u;    /* one: a spark of ours over him */
                t->left+=left>2u?left:0u;       /* one or two: ground of the same colour */}
            if(pose>=0)t->pose[pose>>3]|=(uint8_t)(1u<<(pose&7));
        }
        if(pass&&asked)fprintf(stderr,"[som-ai] LOOKS parity %s: %u pixels the same, %u different, %u behind something, %u left over\n",som_party_names[who],same,other,hidden,left);
    }
}
