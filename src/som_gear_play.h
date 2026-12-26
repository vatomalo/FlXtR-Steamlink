/* Found gear in play: where it turns up, the equip menu's clothes page, its
 * saving. Part of som_ai_proxy.c (after the progress record); the rules are
 * in som_found_gear.h, the record itself lives with the looks
 * (som_look_state.h). */
static unsigned gear_dry;                               /* kills since the last find */
static unsigned long gear_say_at,gear_save_at;static char gear_say[80];
static uint8_t gear_shut[9];static unsigned gear_shut_map=0xFFFFu;
static uint32_t gear_opened[32];static unsigned gear_opened_at;
static void som_gear_changed(void){gear_save_at=frame_number+60ul;}
/* The party finds something, or not. 1: found. */
static int som_gear_find(unsigned source,uint32_t seed,unsigned delay){
    if(!on_turbo||(som_exp_active()&&source!=SOM_FIND_ARENA))return 0;       /* other worlds pay in their own coin */
    if(!som_find_any(source,gear_dry,seed)){gear_dry+=source==SOM_FIND_KILL;return 0;}
    som_look_load(0);
    const int i=som_find_pick(&look_lib,&look_found,source,seed);
    if(i<0)return 0;
    const SomLookAsset *a=&look_lib.asset[i];
    if(!som_found_add(&look_found,a->id))return 0;
    gear_dry=0;
    snprintf(gear_say,sizeof(gear_say),"Found: %s|Wear it: START, Equip",a->name);gear_say_at=frame_number+delay;
    fprintf(stderr,"[som-ai] GEAR found %s (%s, %s) from a %s: %u in all\n",a->id,a->name,som_gear_ranks[a->rank%5u],som_find_names[source],look_found.n);
    som_gear_changed();
    return 1;
}
static uint32_t som_gear_seed(uint32_t of){return som_find_mix((uint32_t)frame_number*0x9E3779B1u^of^(look_found.n<<20));}
static void som_gear_killed(unsigned species){
    (void)som_gear_find(species>=0x57u&&species<0x80u?SOM_FIND_BOSS:SOM_FIND_KILL,som_gear_seed(species<<8),species>=0x57u?150u:20u);
}
/* A chest or box of the world's own objects: each looks inside once. */
static void som_gear_box(uint32_t id){
    for(unsigned i=0;i<32u;i++)if(gear_opened[i]==id)return;
    gear_opened[gear_opened_at++%32u]=id;
    (void)som_gear_find(SOM_FIND_CHEST,som_find_mix(id*0x9E3779B1u),30u);          /* the same box, the same luck */
}
static void som_gear_frame(const uint8_t *ram){
    if(ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu){                 /* the game's own chests: bit 15 of the status is the open lid */
        const unsigned map=som_word(ram+0xDC);
        if(map!=gear_shut_map){memset(gear_shut,0,sizeof(gear_shut));gear_shut_map=map;}
        for(unsigned k=0;k<9u;k++){
            const uint8_t *o=ram+0xE600u+0x200u*k;
            const int chest=o[0]==1u&&o[0x180]==0x56u,open=(o[0x191]&0x80u)!=0u;
            if(chest&&open&&gear_shut[k])(void)som_gear_find(SOM_FIND_CHEST,som_gear_seed(map<<4|k),150u);
            gear_shut[k]=(uint8_t)(chest&&!open);
        }
    }
    if(gear_say_at&&frame_number>=gear_say_at){gear_say_at=0;som_overlay_say(&overlay,gear_say,SOM_MESSAGE_FRAMES);}
    if(gear_save_at&&frame_number>=gear_save_at){
        gear_save_at=0;
        if(prog.owner){mkdir(prog_dir,0755);som_look_saved(prog_dir,prog.owner);}
    }
}
/* A new game's first naming page: nobody owns or wears anything yet. */
static void som_gear_new_game(void){
    if(!look_found.n&&!som_appearance_layered(&look_own[0]))return;
    memset(&look_found,0,sizeof(look_found));memset(look_wardrobe,0,sizeof(look_wardrobe));gear_dry=0;gear_save_at=gear_say_at=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){SomAppearance a=look_own[who];som_gear_strip(&a);som_look_set(who,&a);}
    fprintf(stderr,"[som-ai] GEAR a new game: nothing found yet\n");
}
/* The equip menu's clothes rows. side: to the other side instead of the next. */
/* The game's own item names: its name block, armour from entry 0x7A. */
static const char *som_worn_name(unsigned id){
    static char names[63][24];static uint8_t done[63];
    if(id>=63u)return "?";
    if(!done[id]){som_rom_name(0x7Au+id,names[id]);if(names[id][0]>='a'&&names[id][0]<='z')names[id][0]=(char)(names[id][0]-32);done[id]=names[id][0]!=0;}
    return names[id];
}
/* The helmet, armour and ring rows: the bag of the game's ring menu. */
static void som_gear_worn(int dir,int drop){
    uint8_t *ram=som_live_wram();
    const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS,slot=(unsigned)gear_menu.row-SOM_GEAR_ARMS;
    if(!ram||!on_turbo||slot>=SOM_WORN_SLOTS)return;
    if(!who)som_style_restore_attack(ram+0xE000u);                 /* the new attack value is the game's own */
    if(!(drop?som_worn_discard(ram,som_rom_at,who,slot):som_worn_step(ram,som_rom_at,who,slot,dir)))return;
    const int at=som_worn_at(ram,slot,who);const SomWornStats s=som_worn_have(ram,who);
    fprintf(stderr,"[som-ai] EQUIP %s %s: %s%s, defence %u, magic %u\n",som_party_names[who],som_worn_slot_names[slot],drop?"thrown away, ":"",
            at<0?"nothing":som_worn_name(som_worn_id(ram[som_worn_bags[slot]+(unsigned)at])),(unsigned)s.defence,(unsigned)s.ward);
}
/* Our arithmetic beside what the game left in memory (tests: after its own ring menu equipped something). */
static int som_worn_check(void){
    const uint8_t *ram=som_live_wram();unsigned bad=0;
    if(!ram)return 0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        if(ram[0xE000u+0x200u*who]!=1u)continue;
        SomWornStats a,b=som_worn_have(ram,who);
        if(!som_worn_stats(ram,som_rom_at,who,&a)){bad++;continue;}
        const int same=!memcmp(a.attribute,b.attribute,5)&&a.hit==b.hit&&a.evade==b.evade&&a.ward_evade==b.ward_evade&&
                       a.defence==b.defence&&a.ward==b.ward&&a.immune==b.immune&&a.element==b.element&&a.element_swapped==b.element_swapped;
        bad+=!same;
        fprintf(stderr,"[som-ai] EQUIP CHECK %s %s: def %u/%u ward %u/%u evade %u/%u hit %u/%u attr %u,%u,%u,%u,%u/%u,%u,%u,%u,%u wears %02X %02X %02X\n",
                som_party_names[who],same?"same":"DIFFERS",a.defence,b.defence,a.ward,b.ward,a.evade,b.evade,a.hit,b.hit,
                a.attribute[0],a.attribute[1],a.attribute[2],a.attribute[3],a.attribute[4],b.attribute[0],b.attribute[1],b.attribute[2],b.attribute[3],b.attribute[4],
                ram[0xE1E0u+0x200u*who],ram[0xE1E1u+0x200u*who],ram[0xE1E2u+0x200u*who]);
    }
    return !bad;
}
static const SomFoundGear *som_gear_mine(unsigned who){static SomFoundGear mine;som_found_free(&look_found,look_own,look_wardrobe,who,&mine);return &mine;}
static void som_gear_wear(int dir,int side){
    const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS,row=(unsigned)gear_menu.row-SOM_GEAR_ROWS;
    som_look_load(0);
    if(!row){
        if(!side)gear_menu.occasion=(uint8_t)((gear_menu.occasion+(dir<0?SOM_WD_COUNT-1u:1u))%SOM_WD_COUNT);
        return;
    }
    const unsigned occasion=gear_menu.occasion;
    SomAppearance a=som_gear_look(&look_own[who],&look_wardrobe[who],occasion),own=look_own[who];
    if(row<=SOM_GEAR_SLOTS){
        const unsigned slot=som_gear_slots[row-1u];SomLookItem *t=&a.item[slot];
        if(side){
            const int i=t->id[0]?som_look_find(&look_lib,t->id):-1;
            if(i<0||!look_lib.asset[i].sided||look_lib.asset[i].pair)return;
            t->side=(uint8_t)((t->side+1u)%SOM_SIDES);
        }else if(!som_gear_step(&look_lib,som_gear_mine(who),&a,slot,who,dir))return;
        fprintf(stderr,"[som-ai] GEAR %s %s: %s %s (%s)\n",som_party_names[who],som_gear_slot_names[row-1u],t->id[0]?t->id:"nothing",
                t->id[0]?som_look_side_names[t->side%SOM_SIDES]:"",som_wardrobe_names[occasion%SOM_WD_COUNT]);
    }else if(side){
        if(!som_gear_dyed(&a))return;
        for(unsigned i=0;i<SOM_DRESS_CHANNELS;i++)memset(&a.colour[som_dress_channels[i]],0,sizeof(a.colour[0]));
    }else a.outfit=(uint8_t)((a.outfit+(dir<0?SOM_OUTFIT_MODES-1u:1u))%SOM_OUTFIT_MODES);
    som_gear_look_back(&a,occasion,&own,&look_wardrobe[who]);
    som_look_set(who,&own);
    som_gear_changed();
}
/* Commands (tests, content work): gear_find_SOURCE, gear_due, gear_give_ID, gear_all, gear_none, gear_list. */
static int som_gear_command(const char *c){
    som_look_load(0);
    if(!strncmp(c,"find_",5)){
        for(unsigned s=0;s<SOM_FIND_COUNT;s++)if(!strcmp(c+5,som_find_names[s])){
            if(s==SOM_FIND_KILL)gear_dry=SOM_FIND_DRY;
            for(uint32_t t=0;t<64u;t++)if(som_gear_find(s,som_gear_seed(t),1u))return 1;
        }
        return 0;
    }
    if(!strcmp(c,"ring_0")||!strcmp(c,"ring_1")){equip_ring_enabled=c[5]=='1';return 1;}      /* 0: the game's own equip screen */
    if(!strcmp(c,"pause_0")||!strcmp(c,"pause_1")){pause_menu_enabled=c[6]=='1';return 1;}   /* 0: START is the game's own pause */
    if(!strcmp(c,"check"))return som_worn_check();
    if(!strcmp(c,"due")){gear_dry=SOM_FIND_DRY;return 1;}                    /* the next kill has something */
    if(!strncmp(c,"give_",5))return som_look_find(&look_lib,c+5)>=0&&som_found_add(&look_found,c+5);
    if(!strcmp(c,"all")){for(unsigned i=0;i<look_lib.count;i++)if(som_gear_slot(look_lib.asset[i].slot))(void)som_found_add(&look_found,look_lib.asset[i].id);return 1;}
    if(!strcmp(c,"none")){memset(&look_found,0,sizeof(look_found));return 1;}
    if(!strcmp(c,"list")){
        fprintf(stderr,"[som-ai] GEAR owned %u:",look_found.n);
        for(unsigned i=0;i<look_found.n;i++)fprintf(stderr," %s",look_found.id[i]);
        fputc('\n',stderr);return 1;
    }
    return 0;
}
