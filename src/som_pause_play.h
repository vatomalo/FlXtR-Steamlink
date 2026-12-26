/* START: the pause menu (2026-12-26, player: "let start be start but we change
 * pause menu, and we give it act and equip also items. that way we are done
 * with the ring menu"). Part of som_ai_proxy.c.
 *
 * The game stands still while its own ring is open, so START opens the ring
 * and our menu lies over it from its first frame; closing the menu closes the
 * ring under the last picture of the menu. An item our page cannot use is
 * picked and used in that hidden ring: bag order is ring order. Known from
 * runs (Turbo): 7E:007D ring open, 1809 category (0 items, 2 settings, 3
 * weapons, UP turns), 180A cursor, 180B how many, 1812 moving, Y closes it,
 * word 1822 -> list of targets, bits 9..10 of the entry are the hero. */
#include "som_item_menu.h"
enum { SOM_PAUSE_OFF, SOM_PAUSE_OPENING, SOM_PAUSE_OPEN, SOM_PAUSE_CLOSING, SOM_PAUSE_USING };
static struct { uint8_t stage,kind,who,wanted,aiming,turns;uint16_t button;unsigned long since,button_until,next; } som_pause;
static SomItemMenu item_menu;
static unsigned pause_page_w,pause_page_h;static size_t pause_page_pitch;     /* the menu's last picture, still in overlay_frame */
static int som_item_use(uint8_t *ram,unsigned who,unsigned id,char said[48]);
static int som_overlay_field(void);
static int som_pause_holds(void){return som_pause.stage==SOM_PAUSE_CLOSING||som_pause.stage==SOM_PAUSE_USING;}
#define SOM_PAUSE_PATIENCE 180ul            /* a cure or a blow being played: the game opens nothing before it is over */
/* Is the hidden ring to be covered with the menu's last picture? */
static int som_pause_covers(void){
    return pause_page_w&&(som_pause.stage==SOM_PAUSE_CLOSING||som_pause.stage==SOM_PAUSE_USING||(som_pause.stage==SOM_PAUSE_OPEN&&!som_manual_disciplines));
}
static uint16_t som_pause_button(void){return frame_number<som_pause.button_until?som_pause.button:0u;}
static void som_pause_push(unsigned id,unsigned frames,unsigned wait){
    som_pause.button=(uint16_t)(1u<<id);som_pause.button_until=frame_number+frames;som_pause.next=frame_number+frames+wait;
}
static void som_pause_stage(unsigned stage){som_pause.stage=(uint8_t)stage;som_pause.since=som_pause.next=frame_number;som_pause.button_until=0;som_pause.turns=som_pause.aiming=0;}
static int som_item_place(const uint8_t *ram,unsigned kind){
    for(unsigned i=0;i<som_item_rows(ram+0xCC48u);i++)if(som_item_kind(ram[0xCC48u+i])==kind)return (int)i;
    return -1;
}
/* One step of the hidden ring towards the item. 0: it cannot be done. */
static int som_pause_use_step(const uint8_t *ram){
    const int place=som_item_place(ram,som_pause.kind);
    if(som_pause.aiming==2u)return 1;                          /* B on the target: the ring goes by itself */
    if(place<0||som_pause.turns>30u)return 0;
    if(!som_pause.aiming){
        if(ram[0x1809]){som_pause.turns++;som_pause_push(RETRO_DEVICE_ID_JOYPAD_UP,2u,14u);return 1;}
        if(ram[0x180A]!=(unsigned)place){
            const unsigned n=ram[0x180B]?ram[0x180B]:1u;
            som_pause.turns++;
            som_pause_push(((unsigned)place+n-ram[0x180A])%n<=n/2u?RETRO_DEVICE_ID_JOYPAD_LEFT:RETRO_DEVICE_ID_JOYPAD_RIGHT,2u,10u);
            return 1;
        }
        som_pause.aiming=1;som_pause.turns=0;som_pause_push(RETRO_DEVICE_ID_JOYPAD_B,2u,30u);
        return 1;
    }
    const unsigned list=som_word(ram+0x1822),at=list<0x1FFFu?(som_word(ram+list)&0x0E00u)>>9:3u;
    if(at!=som_pause.who){
        if(++som_pause.turns>3u)return 0;                      /* the game does not offer that hero for it */
        som_pause_push(RETRO_DEVICE_ID_JOYPAD_RIGHT,2u,14u);return 1;
    }
    som_pause.aiming=2;som_pause_push(RETRO_DEVICE_ID_JOYPAD_B,2u,60u);
    return 1;
}
static void som_pause_opened(const uint8_t *ram){
    som_manual_disciplines=1;item_menu.open=1;item_menu.row=0;item_menu.note[0]=0;
    disciplines.open=disciplines.grab=0;perk_menu.open=gear_menu.open=jukebox.open=0;games_open=0;class_guide_open=0;
    item_menu.who=disciplines.who=(uint8_t)(ram[0x1808]<SOM_PARTY_MEMBERS?ram[0x1808]:0u);
    {const unsigned cls=som_disc_member_class(&disciplines,disciplines.who);disciplines.cursor=som_disc_row_of(&disciplines,cls);}
    som_pause_stage(SOM_PAUSE_OPEN);
    fprintf(stderr,"[som-ai] PAUSE menu open (%s)\n",som_party_names[item_menu.who]);
}
/* Every frame, before the menus read the pad. start: START went down in play. */
static void som_pause_frame(const uint8_t *ram,int start){
    if(!ram||!on_turbo||ring_ai_enabled){if(som_pause.stage)som_pause_stage(SOM_PAUSE_OFF);return;}
    const unsigned long t=frame_number-som_pause.since;const int ring=ram[0x7D]==1u;
    switch(som_pause.stage){
    case SOM_PAUSE_OFF:
        if(!start)return;
        som_pause_stage(SOM_PAUSE_OPENING);pause_page_w=0;start_ring_until=frame_number+SOM_START_RING_FRAMES;
        return;
    case SOM_PAUSE_OPENING:
        if(ring)som_pause_opened(ram);
        else if(t<SOM_PAUSE_PATIENCE&&som_overlay_field()){if(t%8ul==0ul)start_ring_until=frame_number+SOM_START_RING_FRAMES;}
        else{fprintf(stderr,"[som-ai] PAUSE the game does not stop now\n");som_pause_stage(SOM_PAUSE_OFF);}
        return;
    case SOM_PAUSE_OPEN:
        if(som_manual_disciplines)return;
        som_pause_stage(som_pause.wanted?SOM_PAUSE_USING:SOM_PAUSE_CLOSING);som_pause.wanted=0;
        return;
    case SOM_PAUSE_USING:
        if(!ring){fprintf(stderr,"[som-ai] PAUSE %s used on %s by the game\n",som_native_item_names[som_pause.kind],som_party_names[som_pause.who]);break;}
        if(frame_number<som_pause.next||!som_ring_open_idle(ram))return;
        if(t<600ul&&som_pause_use_step(ram))return;
        fprintf(stderr,"[som-ai] PAUSE %s could not be used\n",som_native_item_names[som_pause.kind]);
        som_overlay_say(&overlay,"That does not help now",SOM_MESSAGE_FRAMES/2u);
        {const int aiming=som_pause.aiming;som_pause_stage(SOM_PAUSE_CLOSING);
         if(aiming)som_pause_push(RETRO_DEVICE_ID_JOYPAD_A,2u,20u);}         /* back from the target first */
        return;
    case SOM_PAUSE_CLOSING:
        if(!ring)break;
        if(t>600ul){fprintf(stderr,"[som-ai] PAUSE the ring stays open: yours\n");break;}
        if(frame_number>=som_pause.next&&som_ring_open_idle(ram))som_pause_push(RETRO_DEVICE_ID_JOYPAD_Y,4u,40u);
        return;
    default:break;
    }
    som_pause_stage(SOM_PAUSE_OFF);menu_hold_until_release=1;
    fprintf(stderr,"[som-ai] PAUSE over\n");
}
static const char *som_item_name(unsigned id){
    static char names[SOM_IT_KINDS][24];static uint8_t done[SOM_IT_KINDS];
    if(id>=SOM_IT_KINDS)return "?";
    if(!done[id]){som_rom_name(0xBAu+id,names[id]);if(names[id][0]>='a'&&names[id][0]<='z')names[id][0]=(char)(names[id][0]-32);done[id]=names[id][0]!=0;}
    return done[id]?names[id]:som_native_item_names[id];
}
static void som_item_heroes(const uint8_t *ram,SomItemHero h[3]){
    memset(h,0,3u*sizeof(*h));
    for(unsigned w=0;w<3u;w++){
        const uint8_t *o=ram+0xE000u+0x200u*w;
        if(o[0]!=1u)continue;
        const unsigned max=som_word(o+0x184),hp=som_word(o+0x182),full=hp?hp+som_word(o+0x1F3):0u,mp=o[0x186]+o[0x1F6];
        h[w].here=1;h[w].max_hp=(uint16_t)max;h[w].hp=(uint16_t)(full>max?max:full);        /* with what is on its way */
        h[w].max_mp=o[0x187];h[w].mp=(uint8_t)(mp>o[0x187]?o[0x187]:mp);
    }
}
/* B on the page. */
static void som_item_menu_use(uint8_t *ram){
    const unsigned rows=som_item_rows(ram+0xCC48u),who=item_menu.who%SOM_PARTY_MEMBERS;
    if(item_menu.row>=rows)return;
    const unsigned kind=som_item_kind(ram[0xCC48u+item_menu.row]);
    if(kind<SOM_IT_CUP){
        char said[48]="";
        (void)som_item_use(ram,who,kind,said);
        for(char *p=said;*p;p++)if(*p=='|')*p=' ';
        snprintf(item_menu.note,sizeof(item_menu.note),"%.32s",said[0]=='^'?said+1:said);
        return;
    }
    if(kind>=SOM_IT_KINDS)return;
    if(!som_item_allowed(kind,ram[0x11F])){snprintf(item_menu.note,sizeof(item_menu.note),"Not here");return;}
    if(som_pause.stage!=SOM_PAUSE_OPEN){snprintf(item_menu.note,sizeof(item_menu.note),"Press START for that");return;}
    som_pause.wanted=1;som_pause.kind=(uint8_t)kind;som_pause.who=(uint8_t)who;
    item_menu.open=0;som_manual_disciplines=0;
}
