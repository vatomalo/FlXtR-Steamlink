/* The ways of a generated place in play (som_ways.h finds them). Included by
 * som_ai_proxy.c after the modes that use such places.
 *
 * Into a door, up a stair, into a cave mouth: the game's own light goes out,
 * the party walks unseen to the other end (the map is the same one, so the
 * people, the guards and the clock stay what they are) and the light comes
 * back. The way home asks the mode's own Stay / Leave question. */
#define SOM_WAYS_STEP 8                  /* px a frame in the dark: the game draws the picture a row or a column at a time */
#define SOM_WAYS_STAND 24u               /* frames on the spot before it asks */
enum {SWP_IDLE,SWP_DARK,SWP_WALK,SWP_REST,SWP_LIGHT};
static struct {
    SwyMap map;int on;unsigned phase,to,left,still,armed;int tx,ty;
    SomQuit quit;unsigned used;
} ways;
static void som_ways_off(void){ways.on=0;ways.phase=SWP_IDLE;ways.armed=0;ways.still=0;som_quit_ask=0;memset(&ways.quit,0,sizeof(ways.quit));}
/* A place was put into the map: its entrances, once. */
static void som_ways_set(const SntTown *t,unsigned biome){
    static int off=-1;if(off<0){const char *e=getenv("FLXTR_SOM_WAYS");off=e&&!strcmp(e,"0");}
    som_ways_off();if(off)return;
    const double from=snt_now_ms();
    ways.on=swy_find(patched_rom,som_rom_size,t,biome,&ways.map);
    char line[200];size_t l=0;line[0]=0;
    for(unsigned i=0;i<ways.map.n&&l<sizeof(line)-24u;i++){
        const SwyWay *w=&ways.map.way[i];
        l+=(size_t)(w->to==SWY_HOME?snprintf(line+l,sizeof(line)-l," %u,%u>home",w->x,w->y):snprintf(line+l,sizeof(line)-l," %u,%u>%u,%u",w->x,w->y,ways.map.way[w->to].x,ways.map.way[w->to].y));
    }
    fprintf(stderr,"[som-ai] WAYS %u entrance(s), %u out of reach, way home at %u,%u:%s (%.1f ms)\n",ways.map.n,ways.map.shut,ways.map.hx,ways.map.hy,line,snt_now_ms()-from);
}
/* The visit is one where people walk about freely; a match in the arena is not. */
static int som_ways_open(const uint8_t *ram){
    if(!ways.on||!ram||(som_word(ram+0xDC)&0x1FFu)!=SNT_MAP)return 0;
    return town.active||gar.phase==GAR_HUB||spy.phase==SPV_PLAY||itv.phase==ITV_PLAY||expedition.phase==EXP_PLAY||expedition.phase==EXP_GATE;
}
static int som_ways_busy(void){return ways.phase!=SWP_IDLE;}
static void som_ways_light(uint8_t *ram,unsigned to){ram[0xE5]=1;ram[0xE4]=1;ram[0xE7]=(uint8_t)to;ram[0xE2]|=1u;}
static void som_ways_put(uint8_t *ram,int x,int y){
    for(unsigned i=0;i<3u;i++){
        uint8_t *h=ram+0xE000u+0x200u*i;if(h[0]!=1u)continue;
        som_put_word(h+2,(uint16_t)x);som_put_word(h+4,(uint16_t)y);
    }
}
/* The game scrolls with a hero's own steps, and nobody steps here: the picture
 * is moved for them. 1: the party is in the middle, or as near to it as the map allows. */
static int som_ways_camera(uint8_t *ram,int x,int y){
    const int layer2=som_camera_layer2(ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u));const unsigned cam=layer2?0xACu:0xA8u;
    const int want[2]={x-0x80,y-0x72},far[2]={(int)som_word(ram+0xC0)-256,(int)som_word(ram+0xC2)-224};int there=1;
    for(unsigned a=0;a<2u;a++){
        const int to=want[a]<0?0:want[a]>far[a]?far[a]:want[a],d=(to&~1)-(int)(som_word(ram+cam+2u*a)&~1u);
        const int n=abs(d)>SOM_WAYS_STEP?SOM_WAYS_STEP:abs(d);
        if(n){som_camera_shift(ram,a,d<0?-n:n,(unsigned)layer2);there=0;}
    }
    return there;
}
/* The light goes out here and comes back there. */
static void som_ways_go(uint8_t *ram,unsigned x,unsigned y){
    ways.armed=0;ways.left=0;ways.still=0;ways.tx=(int)x*16+8;ways.ty=(int)y*16+8;
    ways.phase=SWP_DARK;som_ways_light(ram,0);
}
static void som_ways_frame(uint8_t *ram){
    if(!ram||!ways.on)return;
    if(ways.phase==SWP_IDLE){
        if(expedition.phase==EXP_PLAY||expedition.phase==EXP_GATE){       /* the others ask in their own frames */
            if(som_quit_ask&&!ways.quit.stage){som_quit_ask=0;ways.quit.stage=1;}
            if(ways.quit.stage){
                ways.quit.before=0xFFFFu;
                if(som_quit_frame(&ways.quit,ram,"Leave the trek and go home?")){expedition.phase=EXP_HOME;expedition.until=0;return;}
                if(ways.quit.stage)return;
            }
        }
    }
    if(!som_ways_open(ram)){if(ways.phase>=SWP_DARK)som_ways_light(ram,15u);ways.phase=SWP_IDLE;ways.armed=0;return;}
    uint8_t *h=ram+0xE000u+0x200u*(som_pad1_member_in(ram)%3u);
    const int px=(int)som_word(h+2),py=(int)som_word(h+4);
    if(ways.phase==SWP_IDLE){
        if(!som_overlay_field()||ram[0xD0]||ram[0xFF]||ram[0xF1]||ram[0x52]||ram[0x7D]==1u||som_manual_disciplines||h[0]!=1u){ways.still=0;return;}
        const int cx=px/16,cy=py/16;if(!somg_inside(cx,cy,0)){return;}
        unsigned at=ways.map.cell[cy*(int)SOMG_W+cx];
        const int home=cx==ways.map.hx&&cy==ways.map.hy;
        if(!at){                                            /* before a shut door leaf: pushing against it opens it */
            const uint16_t pad=som_intro_physical_buttons();
            const int dx=pad&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)?-1:pad&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)?1:0,dy=dx?0:pad&(1u<<RETRO_DEVICE_ID_JOYPAD_UP)?-1:pad&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)?1:0;
            if((dx||dy)&&somg_inside(cx+dx,cy+dy,0)){
                const unsigned next=ways.map.cell[(cy+dy)*(int)SOMG_W+cx+dx];
                if(next&&ways.armed){if(++ways.left>14u)at=next;}else ways.left=0;
            }else ways.left=0;
        }
        if(!at&&!home){ways.armed=1;ways.still=0;return;}
        if(!ways.armed)return;                              /* just came out of it, or said Stay */
        if(home||ways.map.way[at-1u].to==SWY_HOME){
            if(home&&++ways.still<SOM_WAYS_STAND)return;
            ways.armed=0;ways.still=0;ways.left=0;som_quit_ask=1;
            fprintf(stderr,"[som-ai] WAYS the way home is asked for (%s)\n",home?"the spot":"a door");return;
        }
        ways.to=ways.map.way[at-1u].to;som_ways_go(ram,ways.map.way[ways.to].x,ways.map.way[ways.to].y);
        fprintf(stderr,"[som-ai] WAYS from %d,%d to %d,%d\n",cx,cy,ways.tx/16,ways.ty/16);return;
    }
    if(++ways.still>600u){som_ways_light(ram,15u);ways.phase=SWP_IDLE;return;}      /* never leave anybody in the dark */
    if(ways.phase==SWP_DARK){if(!ram[0xE6]||(ram[0xE6]&0x80u))ways.phase=SWP_WALK;return;      /* at zero the game writes 8F: display off */}
    som_ways_put(ram,ways.tx,ways.ty);
    for(unsigned i=0;i<3u;i++)if(ram[0xE000u+0x200u*i]==1u)ram[0xE010u+0x200u*i]=1;       /* facing out, towards the player */
    if(ways.phase==SWP_WALK){
        const int there=som_ways_camera(ram,ways.tx,ways.ty);
        if(there||ways.still>300u){
            if(!there)fprintf(stderr,"[som-ai] WAYS the camera did not arrive: %u,%u\n",som_word(ram+0xA8),som_word(ram+0xAA));
            ways.phase=SWP_REST;ways.left=8u;}
        return;
    }
    if(ways.phase==SWP_REST){if(!--ways.left){ways.phase=SWP_LIGHT;ways.used++;som_ways_light(ram,15u);}return;}
    if(ram[0xE6]==0x0Fu){ways.phase=SWP_IDLE;ways.still=0;ways.left=0;fprintf(stderr,"[som-ai] WAYS out at %d,%d\n",px/16,py/16);}
}
/* The way home: a ring of small lights on the ground, with its name. */
static void som_ways_view(const uint8_t *ram,unsigned width,unsigned height,size_t pitch){
    int hx,hy;
    if(ways.phase!=SWP_IDLE||!som_ways_open(ram)||ram[0xE6]!=0x0Fu||ram[0xD0]||!som_hero_screen(&hx,&hy))return;
    const uint8_t *boy=ram+0xE000u;const int ox=hx-(int)som_word(boy+2),oy=hy-(int)som_word(boy+4);
    const unsigned sx=width/256u?width/256u:1u,sy=height/224u?height/224u:1u;
    static const int8_t ring[12][2]={{10,0},{9,3},{5,5},{0,6},{-5,5},{-9,3},{-10,0},{-9,-3},{-5,-5},{0,-6},{5,-5},{9,-3}};
    const int x=ways.map.hx*16+8+ox,y=ways.map.hy*16+8+oy;
    if(x>12&&x<244&&y>20&&y<216){
        const unsigned turn=(unsigned)(frame_number/6ul)%12u;
        for(unsigned i=0;i<12u;i++){
            const unsigned d=(i+12u-turn)%12u;
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+ring[i][0])*sx,(unsigned)(y+ring[i][1])*sy,(d<4u?2u:1u)*sx,sy,
                             d<4u?som_overlay_color(pixel_format,255,250,200):som_overlay_color(pixel_format,214,178,92));
        }
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"WAY HOME",x,y+9,40u,som_overlay_color(pixel_format,255,240,190));
    }
    for(unsigned i=0;i<ways.map.n;i++){                     /* a door that leads home says so */
        const SwyWay *w=&ways.map.way[i];if(w->to!=SWY_HOME)continue;
        const int dx=w->x*16+8+ox,dy=w->y*16+8+oy;
        if(dx>12&&dx<244&&dy>30&&dy<216)som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"WAY HOME",dx,dy+9,40u,som_overlay_color(pixel_format,255,240,190));
    }
}
/* ways_go N / ways_home (tests): the same passage, to that entrance or the spot. */
static int som_ways_command(const char *command){
    uint8_t *ram=som_live_wram();unsigned n;
    if(!som_ways_open(ram))return 0;
    if(!strcmp(command,"ways_home")){som_ways_go(ram,ways.map.hx,ways.map.hy);return 1;}
    if(sscanf(command,"ways_go %u",&n)==1&&n<ways.map.n){som_ways_go(ram,ways.map.way[n].x,ways.map.way[n].y);return 1;}
    return 0;
}
