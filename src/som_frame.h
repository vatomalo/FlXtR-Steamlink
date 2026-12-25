/* The frame the emulator is drawing: one snapshot everybody dresses from.
 * Part of som_ai_proxy.c.
 *
 * The heroes' tiles are replaced while the core draws, their clothes painted
 * on the finished picture. Each stage used to read what it needed itself:
 * the sprite table from the game's shadow copy (not sent on every frame, so
 * now and then half a picture on), facing and colours from work memory (one
 * frame on by the time the picture is finished), and "may I dress" from the
 * fade register (also the next frame's). So a hero could be dressed by one
 * stage and not by the other, or in another frame's pose.
 *
 *   som_frame_begin    before the core runs: who is there, how he stands
 *   som_frame_capture  at the frame's first sprite tile (after the upload), or
 *                      when the picture is finished: the sprite table and the
 *                      light it is really drawn with
 *   som_frame_hero     a hero's composed picture, made and matched once
 * Nothing here changes until the next som_frame_begin. */
static void som_frame_begin(const uint8_t *ram){
    frame.id=frame_number;frame.captured=0;frame.valid=0;
    for(unsigned w=0;w<3u;w++){frame.hero[w].made=0;frame.actor[w].active=0;}
    if(!ram||!on_turbo||!test_enabled||!game_loaded)return;
    frame.valid=1;
    frame.map=som_word(ram+0xDCu)&0x1FFu;
    frame.light=ram[0xE6]&0x80u?0u:ram[0xE6]&15u;      /* until som_frame_capture knows better */
    frame.field=ram[0xE4]==1u&&ram[0xE6]==0x0Fu;
    size_t size=0;const uint8_t *rom=som_art_rom(&size);
    for(unsigned w=0;w<3u;w++){
        const uint8_t *o=ram+0xE000u+0x200u*w;SomFrameActor *a=&frame.actor[w];
        a->active=o[0]==1u;
        if(!a->active)continue;
        a->facing=o[0x10];a->pal=(uint8_t)som_hero_pal(w);a->x=(uint16_t)som_word(o+2);a->y=(uint16_t)som_word(o+4);
        a->pose=(uint16_t)som_word(o+0x26u);a->weapon=o[0x1E4u]&7u;
        memcpy(a->colours,ram+0xDE00u+(128u+((o[0x8B]>>1)&7u)*16u)*2u,32u);
        a->family=(uint8_t)som_anim_track(&look_anim[w],o,rom,size);look_family[w]=a->family;
        som_rig_number(w,o);
    }
}
static void som_people_prepare(void);
static void som_frame_capture(void){
    if(frame.captured||!frame.valid)return;
    frame.captured=1;
    frame.vram=backend_retro_get_memory_data&&backend_retro_get_memory_size&&backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=0x10000u?
        (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM):NULL;
    if(!backend_ppu)return;
    unsigned light=0;const uint8_t *drawn=backend_ppu(NULL,&light);
    frame.light=light&0x80u?0u:light&15u;
    if(drawn&&memcmp(oam_shown,drawn,sizeof(oam_shown))){
        frame.torn++;ledger.torn++;
        memcpy(oam_shown,drawn,sizeof(oam_shown));      /* everybody who draws later reads it here */
        som_people_prepare();                           /* and the villagers were found in the other one */
    }
    if(drawn)oam_shown_valid=1;
}
/* Heroes are on the screen and it is not black. */
static int som_frame_lit(void){return frame.valid&&frame.light&&(frame.actor[0].active||frame.actor[1].active||frame.actor[2].active);}
static const SomFrameHero *som_frame_hero(unsigned who){
    som_frame_capture();
    if(who>2u||!som_frame_lit()||!frame.actor[who].active||!frame.vram||!oam_shown_valid)return NULL;
    SomFrameHero *h=&frame.hero[who];
    if(!h->made){
        const uint64_t t0=PERF_NOW();
        h->made=-1;
        if(som_armour_compose(oam_shown,frame.vram,who,h->img,&h->x0,&h->y0)){
            h->made=1;h->known=(uint8_t)som_rig_see(who,(const uint8_t(*)[SOM_RIG_BOX])h->img);
        }
        /* a fade can belong to a screen with other pictures in his tiles (title, ending): only a pose we know */
        if(h->made==1&&!frame.field&&!h->known)h->made=-1;
        if(t0)perf_stage_us[SOM_PERF_RIG]+=(uint32_t)(som_perf_now_us()-t0);
    }
    return h->made==1?h:NULL;
}
/* Is this transition the scene in play getting darker or lighter? Going out: it
 * was composed until now. Coming in: a hero stands there in a pose we know (a
 * title or an ending has other pictures in those tiles). */
static int som_frame_fading(int transition){
    if(!transition||!som_frame_lit())return 0;
    if(frame.was_shown)return 1;
    for(unsigned w=0;w<3u;w++){const SomFrameHero *h=som_frame_hero(w);if(h&&h->known)return 1;}
    return 0;
}
/* What is painted on a faded picture fades with it: everything drawn between
 * before and after is brought down to the light on the screen. Costs nothing
 * at full light. */
static uint8_t *dim_from;static size_t dim_size,dim_used;
static void som_dim_before(unsigned height,size_t pitch){
    const size_t n=(size_t)height*pitch;
    dim_used=0;
    if(!frame.valid||frame.light>=15u||!overlay_frame)return;
    if(n>dim_size){uint8_t *g=realloc(dim_from,n);if(!g)return;dim_from=g;dim_size=n;}
    memcpy(dim_from,overlay_frame,n);dim_used=n;
}
static void som_dim_after(unsigned width,unsigned height,size_t pitch){
    if(!dim_used||dim_used!=(size_t)height*pitch)return;
    const unsigned l=frame.light;
    for(unsigned y=0;y<height;y++){
        uint8_t *to=overlay_frame+(size_t)y*pitch;const uint8_t *from=dim_from+(size_t)y*pitch;
        if(!memcmp(to,from,(size_t)width*(pixel_format==1?4u:2u)))continue;
        if(pixel_format==1){
            uint32_t *t=(uint32_t*)(void*)to;const uint32_t *f=(const uint32_t*)(const void*)from;
            for(unsigned x=0;x<width;x++)if(t[x]!=f[x])t[x]=(t[x]>>16&255u)*l/15u<<16|(t[x]>>8&255u)*l/15u<<8|(t[x]&255u)*l/15u;
        }else{
            uint16_t *t=(uint16_t*)(void*)to;const uint16_t *f=(const uint16_t*)(const void*)from;
            const unsigned rs=pixel_format==2?11u:10u,gm=pixel_format==2?63u:31u;
            for(unsigned x=0;x<width;x++)if(t[x]!=f[x])t[x]=(uint16_t)((t[x]>>rs&31u)*l/15u<<rs|(t[x]>>5&gm)*l/15u<<5|(t[x]&31u)*l/15u);
        }
    }
    dim_used=0;
}
/* The colours a hero is seen in, without the fade: that comes with som_dim_after. */
static void som_frame_undim(unsigned lit[3]){
    if(!frame.light||frame.light>=15u)return;
    for(unsigned i=0;i<3u;i++){lit[i]=lit[i]*15u/frame.light;if(lit[i]>=214u)lit[i]=256u;}
}
