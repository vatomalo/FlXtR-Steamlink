/* Nobody at the pad, the AI playing, and one of our own menus open: the game
 * waits for an answer the AI does not know how to give. Seen on the Steam
 * Link on 2026-12-26: five hours before "What shall we talk about?" in Potos.
 * After ten seconds without a button the harmless answer is chosen: goodbye,
 * no, not now, on your way. A person at the pad is never hurried, and the
 * game's own questions (shops, inns, the story) are left to the AI, who knows
 * them. Included by src/som_ai_proxy.c after the residents, the scenes and
 * the society. */
#define SOM_MIND_WAIT 600ul          /* frames without a button, with the menu open */
#define SOM_MIND_AI 900ul            /* the AI asked for something so lately: it is the one playing */
static struct {unsigned long since,human_at;uint16_t pad;uint8_t on,said;} minder;
static int som_minder_on(void){return minder.on;}
static uint16_t som_minder_pad(void){return minder.pad;}
/* The answer to look for in the residents' menu. */
static unsigned som_minder_folk(void){
    const FkBox *b=&folk_talk.box;if(b->kind!=FK_B_MENU||!b->options)return 0;
    const char *const quiet[]={fk_ui(&folk.p,"option.bye","Bye"),fk_ui(&folk.p,"option.no","No"),"Bye","No","Not now"};
    for(unsigned k=0;k<sizeof(quiet)/sizeof(*quiet);k++)for(unsigned i=0;i<b->options;i++)if(!strcmp(b->option[i],quiet[k]))return i;
    return b->options-1u;
}
/* Which answer the cursor is on (A1D4 how many, A1D7 their columns, A173 the chosen one's); -1: no question waits. */
static int som_minder_cursor(const uint8_t *ram){
    if(ram[0xA170u]!=0x5Au||!(ram[0xD0u]&0x80u))return -1;
    for(unsigned i=0;i<ram[0xA1D4u]&&i<8u;i++)if(ram[0xA1D7u+i]==ram[0xA173u])return (int)i;
    return -1;
}
/* Is it one of our menus, and which answer does no harm? */
static int som_minder_menu(const uint8_t *ram,int *at,unsigned *want){
    *want=0;*at=som_minder_cursor(ram);
    if(*at<0){*at=0;return folk_talk.stage&&ram[0xD0u];}                      /* a resident's plain box: a button and on */
    if(folk_talk.stage==FOLK_BOX&&folk_talk.box.kind==FK_B_MENU){*want=som_minder_folk();return 1;}
    if(scene_live.asks){*want=scene_live.menu.n-1u;return 1;}                 /* "Not now" */
    if(soc_ask.stage==SOC_Q_ANSWER)return 1;                                  /* "Yes": no lie */
    if(parley.stage==SOM_PV_ANSWER){for(unsigned i=0;i<parley.n;i++)if(parley.act[i]==SOM_PAR_GO)*want=i;return 1;}
    return 0;
}
static void som_minder_frame(void){
    const uint8_t *ram=game_loaded&&on_turbo?som_live_wram():NULL;int at=-1;unsigned want=0;
    minder.on=0;minder.pad=0;
    if(!ram||!ai_acted_at||frame_number-ai_acted_at>SOM_MIND_AI||!som_minder_menu(ram,&at,&want)){
        if(!ram||!ram[0xD0u]){minder.since=0;minder.said=0;}
        return;}
    if(som_intro_physical_buttons()||pad2_raw){minder.human_at=frame_number;minder.since=0;return;}
    if(want>=8u||(ram[0xA170u]==0x5Au&&ram[0xA1D4u]&&want>=ram[0xA1D4u]))want=0;
    if(!minder.since)minder.since=frame_number;
    if(frame_number-minder.since<(minder.said?40ul:SOM_MIND_WAIT))return;
    minder.on=1;                                              /* the pad is ours for one short press at a time */
    if(!minder.said){minder.said=1;fprintf(stderr,"[som-ai] MINDER nobody answers: choosing %u for the AI\n",want);}
    if((frame_number-minder.since)%24ul<4ul)minder.pad=(uint16_t)(1u<<((unsigned)at==want?RETRO_DEVICE_ID_JOYPAD_B:RETRO_DEVICE_ID_JOYPAD_RIGHT));
}
