/*
 * FlXtR Secret of Mana Turbo opt-in input proxy.
 * A Libretro core wrapper; loads the installed Snes9x 2005 Plus as a library.
 * It does NOT patch emulator code, ROM, or save data. Game-RAM writes are
 * limited to the explicit experimental clone_enemy command (undoable) and
 * the opt-in living-world npc_walk command (src/som_npc_walk.h), which is
 * off unless its enable marker exists and the ROM fingerprints match.
 *
 * Exact usage and safety caveats: docs/secret-of-mana-ai-input-bridge.md
 */
#define _POSIX_C_SOURCE 200809L
#include "som_paths.h"
#include "vendor/libretro.h"
#include "som_ai_actions.h"
#include "som_overlay.h"
#include "som_camera.h"
#include "som_light.h"
#include "som_stealth.h"
#include "som_throw_skin.h"
#include "som_ai_player2.h"
#include "som_gambit.h"
#include "som_disciplines.h"
#include "som_class_guide.h"
#include "som_magic.h"
#include "som_energy.h"
#include "som_ally_moves.h"
#include "som_familiar.h"
#include "som_npc_walk.h"
#include "som_npc_work.h"
#include "som_general.h"
#include "som_raid.h"
#include "som_net_pad.h"
#include "som_pads.h"
#include "som_songs.h"
#include "som_combo.h"
#include "som_bunshin.h"
#include "som_environment.h"
#include "som_map_clone.h"
#include "som_combat_perception.h"
static SomCombatPerception combat_perception;
#include "som_telekinesis.h"
#include "som_bunshin_draw.h"
#include "som_depth_mask.h"
#include "som_mage_bolt.h"
#include "som_jukebox.h"
#include "som_xp.h"
#include "som_progress.h"
#include "som_perks.h"
#include "som_weapon_styles.h"
#include "som_weapon_mask.h"
#include "som_art_gen.h"
#include "som_arena.h"
#include "som_enemy_tactics.h"
#include "som_armour.h"
#include "som_sprite_atlas.h"
#include "som_creator.h"
#include "som_heads.h"
#include "som_reaper.h"
#include "som_lock_reach.h"
#include "som_flight.h"
static int som_nimbus_controls(uint8_t *ram,unsigned who,uint16_t current,uint16_t previous);
static void som_nimbus_party_frame(uint8_t *ram);
#include "som_music_mix.h"
#include "som_perf.h"
#include "som_render_budget.h"
static SomRenderBudget render_budget;
static int render_budget_enabled=-1;
#include "som_mentalist.h"
#include "som_intercept.h"
#include "som_monk_rock.h"
#include "som_world_objects.h"
#include "som_substitution.h"
#include "som_bunshin_deceive.h"
#include "som_destruction_fx.h"
#include "som_object_actions.h"
#include "som_population.h"
#include "som_object_art.h"
#include "som_temporal.h"
#include "som_perk_runtime.h"
#include "som_perk_menu.h"
#include "som_gear_menu.h"
#include "som_twin_arsenal.h"
static void som_fight_configure(void);
static void som_fight_set_level(unsigned level);
static void som_fight_general_elected(unsigned i);
static void som_fight_general_concluded(unsigned i);
static void som_fight_overlay(uint8_t *pixels,unsigned width,unsigned height,size_t pitch);
#include <time.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <dirent.h>
#include <errno.h>

/* Our own build of the same pinned snes9x2005_plus (scripts/build-cores.sh
 * with patches/snes9x2005-flxtr-music-voices.patch) when installed: it adds
 * the music-free mixing switch. Otherwise the stock core. */
#ifndef SOM_PROXY_FLXTR_CORE
#define SOM_PROXY_FLXTR_CORE "/home/apps/retroarch/cores/experimental/snes9x2005_plus_flxtr_libretro.so"
#endif
#ifndef SOM_PROXY_BASE_CORE
#define SOM_PROXY_BASE_CORE "/home/apps/retroarch/cores/snes9x2005_plus_libretro.so"
#endif
#define SOM_TRIGGER_POLL_FRAMES 2u
#define SOM_TRIGGER_DEFAULT "/tmp/flxtr-som-ai-go"
#define SOM_HOLD_FRAMES 30u
#define SOM_WRAM_SIZE 0x20000u
/* Ten snapshots per second keep the SkyLoft planner on fresh positions. */
#define SOM_WRAM_EXPORT_FRAMES 6u        /* while the AI plays */
#define SOM_WRAM_IDLE_EXPORT_FRAMES 30u  /* otherwise: living world reads every 2 s */
/* Modern cores (including the pinned snes9x2005) read the whole pad with one
 * bitmask query when the frontend reports RETRO_ENVIRONMENT_GET_INPUT_BITMASKS.
 * The vendored libretro.h predates these constants. */
#ifndef RETRO_DEVICE_ID_JOYPAD_MASK
#define RETRO_DEVICE_ID_JOYPAD_MASK 256
#endif

static void *backend;
static retro_input_state_t physical_state;
static retro_input_poll_t physical_poll;
static unsigned long frame_number;
static int armed, cancelled, completed, game_loaded, on_turbo, test_enabled;
static int direct_transport;
static unsigned long start_frame, injected_queries;
static SomAction active_action;
static unsigned action_frames;
static int autonomous_mode;
static unsigned auto_step;
static unsigned long auto_deadline;
static uint16_t last_physical_buttons;
static SomMonkRockAlias monk_rock_frame_alias;
static unsigned long last_attack_frame;
/* Combo ladder (src/som_combo.h): confirmed hits climb the level, holding
 * B or Y unleashes it. combo_hp/ids/live watch the monsters' HP. */
static SomCombo combo;
/* Perks (src/som_perks.h): on unless FLXTR_SOM_PERKS=0 at game load. */
static int perks_enabled=1;
static int som_perk(unsigned effect);
/* Passive skills (src/som_perks.h ids 5-12). A "fight" ends after
 * SOM_FIGHT_QUIET_FRAMES with no live monster within SOM_FIGHT_NEAR_PX. A
 * monster hit within SOM_REEL_FRAMES of the previous hit is still reeling. */
#define SOM_FIGHT_NEAR_PX 160
#define SOM_FIGHT_QUIET_FRAMES 180ul
#define SOM_REEL_FRAMES 90ul
#define SOM_TIGER_COOLDOWN 60ul
static unsigned long perk_quiet,monster_hit_frame[3],tiger_ready;
static uint8_t perk_monster_live[3];
static uint8_t perk_monster_species[3];   /* what lived in each slot (Raise Dead) */
static int last_kill_species=-1;
#define SOM_KILL_CREDIT_FRAMES 120ul    /* a death this soon after our hit is our kill */
static int perk_first_hit_used[3],perk_swing_done[3];
static unsigned perk_hero_hp_prev[3],perk_last_hit_damage=8u;
static unsigned monster_hit_who[3];       /* whose hit it was: his kill heal */
static uint16_t perk_enemy_hp[3];
static uint8_t perk_enemy_id[3];
static int som_perk_of(unsigned who,unsigned effect);
static unsigned som_perk_bonus(unsigned who,unsigned slot,unsigned damage,const char *what);
static void som_perk_hit(uint8_t *ram,unsigned who,unsigned slot,unsigned drop,unsigned hp_after);
static void som_monster_hit(unsigned slot);
static void som_judged_hit(uint8_t *ram,unsigned who,unsigned slot);
static void som_whack_frame(const uint8_t *ram);
static const char *som_class_attack_name(unsigned cls);
static unsigned som_pad2_member(const uint8_t *ram);
static void som_perks_frame(uint8_t *ram);
/* Inherited perks (src/som_perk_runtime.h): the runtime, per-hero watch
 * state, and the glue (before som_bullet_world). Time effects on monsters
 * (src/som_temporal.h) include the Monk's bullet time. */
static SomPerkRuntime perk_rt;
static SomTemporal temporal;
static uint8_t perk_rt_weapon[3]={0xFFu,0xFFu,0xFFu},perk_rt_mon_state[3],perk_rt_mon_id[3];
static uint16_t perk_rt_still[3],perk_rt_x[3],perk_rt_y[3];
static unsigned long perk_rt_attack_end[3],perk_gen_frame[3],perk_say_at,perk_rt_guard_rise[3];
static unsigned perk_owed[3],perk_slot_drop[3],perk_rt_last_drop=8u;
static unsigned long perk_owed_at[3];
static int perk_rt_revalidate,perk_feedback_off,perk_in_intercept;
/* the runtime's own hit and kill credit: the lead's B-string hits reach the
 * runtime without going through the class passives (som_perk_hit), so those
 * classes feel exactly as before when no inherited perk is equipped */
static unsigned long perk_rt_hit_frame[3];
static unsigned perk_rt_hit_who[3];
static uint8_t perk_rt_live[3],perk_rt_species[3];
static void som_perk_rt_credit(uint8_t *ram,unsigned who,unsigned slot,unsigned drop);
static unsigned super_meter[3],super_mask[3],super_last_weapon[3],super_class[3];
static unsigned super_echo[3][3];
static unsigned long super_pulse[3];
static unsigned super_origin_x[3],super_origin_y[3],super_map[3];
static void som_super_support_frame(uint8_t *ram);
static uint8_t super_mark_id[3][3],super_mark[3][3];
static unsigned long super_until[3],super_seen[3];
static int som_super_x(uint8_t *ram,unsigned who);
static int som_super_valid(unsigned cls);
static uint8_t super_x_latch;
static void som_super_hit(const uint8_t *ram,unsigned who,int slot,unsigned amount);
static unsigned som_super_pct(unsigned who,unsigned cls,unsigned pct);
static uint8_t perk_rt_guarding[3];
static void som_perk_rt_emit(const uint8_t *ram,unsigned who,int slot,unsigned type,unsigned amount,unsigned depth);
static unsigned som_perk_owe(uint8_t *m,unsigned slot,unsigned amount);
static void som_perk_rt_frame(uint8_t *ram);
static int som_perk_rt_command(const char *command);
static SomPerkUnlockView som_perk_rt_view(const uint8_t *ram,unsigned who);
static uint16_t som_word(const uint8_t *p);
static void som_put_word(uint8_t *p,uint16_t v);
/* The chain level with the Finisher Mastery and Weapon Flow perks. */
static unsigned som_combo_effective_level(void);
static SomFamiliar familiar={-1,-1,0,0};
static uint16_t combo_hp[3];
static uint8_t combo_ids[3],combo_live[3];
static int combo_input_held;
static unsigned long combo_hold_start;
static int combo_hold_tried;
/* L2+B: native level-1 charged primary attack.
 * L2+Y: native level-2 charged secondary attack.
 * These are existing weapon animations, not new ROM routines. */
static unsigned special_stage,special_weapon;
static unsigned long special_started;
static uint16_t special_chord;
static int special_suppress;
static int special_release_with_button; /* ordinary held combo, not a one-tap special */
#define SOM_SPECIAL_TIMEOUT 360ul
static int som_special_start(unsigned which,unsigned stage);
static int som_special_start_weapon(unsigned weapon,unsigned stage,int quiet);
static void som_monk_glove(uint8_t *ram);
static int som_iai_start(unsigned level);
static int som_iai_start_raw(unsigned level);
static void som_special_tick(void);
static int som_monk_chain_press(uint8_t *ram,unsigned who,uint16_t held_dirs);
static void som_monk_chain_dirs(const uint8_t *ram,unsigned who,uint16_t pressed_dirs);
static int som_monk_in_string(unsigned who);
static int som_finisher_now(void);
static int som_undead(unsigned id);
static unsigned som_string_weapon(unsigned cls);
static int som_blade_string(unsigned cls);
static int som_string_off(unsigned cls);
static void som_monk_chain_frame(uint8_t *ram);
static int som_arsenal_press(uint8_t *ram,unsigned who,unsigned input,uint16_t dirs,uint16_t bit,uint16_t held);
static void som_arsenal_guard(unsigned who);
static void som_attack_request(unsigned who,uint16_t dirs);
typedef enum {SOM_DIRECTION_ABSOLUTE,SOM_DIRECTION_TARGET_RELATIVE,SOM_DIRECTION_AUTONOMOUS} SomDirectionMode;
static SomDirectionMode som_direction_mode(const uint8_t *ram,unsigned who);
static const char *som_facing_name(uint8_t f){return f==0x02u?"right":f==0x82u?"left":f==0x01u?"down":"up";}
static void som_direction_apply(const uint8_t *ram,unsigned who,uint8_t *o);
static void som_combo_clear(void){som_combo_reset(&combo);}
/* which: 0 = B (primary weapon), 1 = Y (secondary). */
static void som_combo_swing(unsigned which){
    som_combo_on_swing(&combo,which,frame_number);last_attack_frame=frame_number;
}

static const char *trigger_file;
static const char *action_file="/tmp/flxtr-som-ai-action";
static const char *wram_file="/tmp/flxtr-som-wram.bin";
static const char *wram_temp_file="/tmp/flxtr-som-wram.bin.tmp";
/* Remove snapshots left by the previous proxy on load/unload. */
static const char *hot_file="/tmp/flxtr-som-hot.bin";
static const char *ring_ai_file="/tmp/flxtr-som-ai-enabled";
static int wram_export_error_logged;
static int ring_ai_selector_open,ring_ai_pending,ring_ai_enabled;
/* Idle auto-start: after SOM_IDLE_AUTOSTART_FRAMES (one minute at 60 fps)
 * without any physical button, raise the same AI signal as "ai_on". Once
 * per idle period: a new period starts only with a real button press, so a
 * bridge that stops itself is never restarted in a loop, and "ai_off" stays
 * off until the player has touched the controller again. The marker file
 * SOM_IDLE_DISABLE_FILE turns the feature off. Pausing RetroArch stops
 * retro_run, so time in the RetroArch menu does not count as idle. */
#define SOM_IDLE_AUTOSTART_FRAMES 3600ul
#define SOM_IDLE_DISABLE_FILE "/home/apps/retroarch/cores/experimental/som_ai_idle_autostart_disable"
static const char *idle_disable_file=SOM_IDLE_DISABLE_FILE;
static unsigned long last_input_frame;
static int idle_started;
static uint8_t ring_ai_initial_cell;
static unsigned long ring_ai_grace_until;
/* In-game switch that works with a solo hero (the Action Grid only exists
 * once companions have joined): hold L3 ALONE for one second and
 * release to raise the same AI signal as "ai_on". The SNES has neither, so
 * the game never reacts to them. (Select cannot be used: on the Steam Link
 * it is RetroArch's hotkey-enable button, which RetroArch withholds from
 * the core while held.) Any button still stops the AI. A hold that starts
 * while the AI runs only stops it, so the release cannot switch it back on. */
#define SOM_SWITCH_HOLD_FRAMES 60ul
static int switch_holding,switch_spoiled;
static unsigned long switch_hold_start;
static int som_write_ring_ai_marker(void);
/* Gambits (src/som_gambit.h): while the AI plays, buttons drive this menu
 * instead of taking control. The enabled mask persists for the bridge. */
#define SOM_GAMBIT_FILE "/home/apps/retroarch/cores/experimental/som_ai_gambits"
static const char *gambit_file=SOM_GAMBIT_FILE;
#define SOM_COMBAT_FILE "/home/apps/retroarch/cores/experimental/som_ai_combat"
static const char *combat_file=SOM_COMBAT_FILE;
#define SOM_QUEST_FILE "/home/apps/retroarch/cores/experimental/som_ai_quest"
static const char *quest_file=SOM_QUEST_FILE;
#define SOM_BRAIN_FILE "/home/apps/retroarch/cores/experimental/som_ai_brain"
static const char *brain_file=SOM_BRAIN_FILE;
#define SOM_DEBUG_MESSAGES_FILE "/home/apps/retroarch/cores/experimental/som_ai_debug_messages"
#define SOM_PERKS_PENDING_FILE "/home/apps/retroarch/cores/experimental/som_perks_pending"
#define SOM_PERK_FEEDBACK_OFF_FILE "/home/apps/retroarch/cores/experimental/som_perk_feedback_off"
static const char *debug_messages_file=SOM_DEBUG_MESSAGES_FILE;
#define SOM_P2_AI_FILE "/home/apps/retroarch/cores/experimental/som_ai_player2"
static const char *p2_ai_file=SOM_P2_AI_FILE;
#define SOM_WHACK_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_whack_off"
static const char *whack_off_file=SOM_WHACK_OFF_FILE;
/* Enemy fighting AI level (menu); FLXTR_SOM_FIGHT_DIFFICULTY wins over it. */
#define SOM_FIGHT_FILE "/home/apps/retroarch/cores/experimental/som_ai_fight_difficulty"
static const char *fight_file=SOM_FIGHT_FILE;
/* Independent from the six Gambit priority digits, shared with the
 * external song-id -> yt-dlp playback bridge. */
#define SOM_MUSIC_GENRE_FILE "/home/apps/retroarch/cores/experimental/som_music_genre"
static const char *music_genre_file=SOM_MUSIC_GENRE_FILE;
static void som_music_genre_load(void);
static void som_music_genre_save(void);
static SomGambits gambits={0,0,{4,3,3,3,4,1},0,SOM_PAGE_ACTIONS,
    {3,2,2,2,3,3,3,3},{3,3},0,0,1,0,0,0,SOM_FIGHT_NORMAL,0};
static SomDisciplines disciplines;
/* The acting hero (2026-11-22, "write them with companions in mind"): the
 * player's moves (X class moves, L2 specials, throw, bash, Blink, portals,
 * lock-on...) run on whoever holds pad 1 (0 boy, 1 girl, 2 sprite), in her
 * class, from her own energy. It changes only while the hero who has it is
 * idle (som_actor_update), so a move never jumps body halfway. */
/* Experimental environment uses the audited headerless Turbo ROM profile. */
#define SOM_TURBO_PROFILE_ROM UINT64_C(0xcc00d32443fbf85a)
static int environment_enabled;
static SomEnvironment environment;
static SomAoeCache environment_masks;
static void (*backend_environment_tiles)(const uint8_t *,const uint16_t *,unsigned,unsigned);
static uint8_t environment_tile_surfaces[32u*32u];
static uint16_t environment_tile_words[32u*32u*4u];
typedef struct {
    unsigned long deadline;
    unsigned map;
    uint8_t spell,element,cost,mp,paid,x,y,layer;
} SomEnvCast;
static SomEnvCast environment_casts[3];

static void som_environment_clear(void){
    som_env_reset(&environment,0xffffu);
    memset(environment_casts,0,sizeof(environment_casts));
}

static int som_clones_enabled;
static const SomCloneMap *som_clone_pending;
static unsigned long som_clone_deadline;
static unsigned som_clone_origin;
static unsigned som_clone_shown=0xffffu;
static unsigned som_actor;
static struct {
    unsigned frames,map,actor,place;
    int x,y;
    uint16_t buttons;
} native_move_handoff;
#define SOM_ACT(ram) ((ram)+0xE000u+0x200u*som_actor)
/* Statuses that take the pad away (+0x190: frozen 0x0020, petrified 0x0040,
 * balloon 0x0100, engulfed 0x4000, dead 0x8000): the game zeroes the pad
 * under this mask, so no FlXtR move may start or go on either (player,
 * 2026-11-26: "combo moves try to run ... like while in balloon"). */
#define SOM_STATUS_LOCKED 0xC160u
static int som_status_locked(const uint8_t *o){
    return o&&(((unsigned)o[0x190]|(unsigned)o[0x191]<<8)&SOM_STATUS_LOCKED);
}
static int som_actor_locked(const uint8_t *ram){return ram&&som_status_locked(SOM_ACT(ram));}
static uint8_t *som_live_wram(void);
static unsigned som_actor_class(void){
    return som_disc_member_class(&disciplines,som_actor);
}
static void som_actor_update(void);
/* The hero's sprite palette (its +0x8B attribute: palette 1 = 7E:DF20 for
 * the boy, live 2026-11-14) follows the chosen discipline's colour ramp.
 * The original colours are kept and re-read whenever the game rewrites
 * the palette (map change, events), so the tint never stacks. */
#define SOM_HERO_CLOTHES 0x7F00u     /* palette colours 8-14 */
/* The companions' clothes, judged from their live palettes (2026-11-20,
 * palette 2 at 7E:DF40, 3 at 7E:DF60): hair 2-4 and skin 6-7 match the
 * boy's; the girl's greens 5/8/9/13/14 and red ramp 10-12, the sprite's
 * red ramp 9/13/14 and greens 10-12 (yellow 8, near his skin, kept). */
#define SOM_GIRL_CLOTHES 0x7F20u
#define SOM_SPRITE_CLOTHES 0x7E00u
static const uint16_t som_member_clothes[SOM_PARTY_MEMBERS]={
    SOM_HERO_CLOTHES,SOM_GIRL_CLOTHES,SOM_SPRITE_CLOTHES};
/* The girl's hair (player, 2026-11-25): black, over her colours 2-4 (darkest to lightest; live WRAM 2026-11-22
 * shows her orange hair there: 176,56,24 / 216,56,0 / 240,104,16). SNES
 * BGR555, each a little lighter so the strands still read. */
#define SOM_GIRL_HAIR_FIRST 2u
static const uint16_t som_girl_hair[3]={
    (3u<<10)|(2u<<5)|2u,(6u<<10)|(4u<<5)|4u,(10u<<10)|(7u<<5)|7u};
static void som_member_hair(uint8_t *pal,unsigned who){
    if(who!=1u)return;
    for(unsigned i=0;i<3u;i++){
        pal[2u*(SOM_GIRL_HAIR_FIRST+i)]=(uint8_t)(som_girl_hair[i]&0xFFu);
        pal[2u*(SOM_GIRL_HAIR_FIRST+i)+1u]=(uint8_t)(som_girl_hair[i]>>8);
    }
}
static uint8_t member_pal_orig[SOM_PARTY_MEMBERS][32],member_pal_written[SOM_PARTY_MEMBERS][32];
static int member_pal_have[SOM_PARTY_MEMBERS];
static unsigned member_pal_addr[SOM_PARTY_MEMBERS];
static uint8_t creator_skin[SOM_PARTY_MEMBERS];
/* The creator's hair per hero (som_hair.h): style and colour, 0 native. */
static uint8_t creator_hair[SOM_PARTY_MEMBERS],creator_hair_colour[SOM_PARTY_MEMBERS];
/* The creator's first class per hero: 0 none, n: class n-1 (player,
 * 2026-11-27: "we also get to chose our first class in the character menu"). */
static uint8_t creator_class[SOM_PARTY_MEMBERS];
/* The game's heads as hair (som_heads.h), from the ROM at build time
 * (tools/som_head_pack.py): creator_hair[w] 0 native, n the n-th head. */
#define SOM_HEADS_FILE "/home/apps/retroarch/cores/experimental/som_heads.bin"
static SomHeadPack head_pack;
static int head_pack_tried;
static SomHeadTiles head_tiles;
static unsigned head_tiles_used;
/* Prepared bald and ROM-head hair variants (tools/som_hair_frames.py). */
#define SOM_HAIR_BALD_FILE "/home/apps/retroarch/cores/experimental/som_hair_bald.bin"
static SomFramePack bald_frames;
unsigned long som_frames_seen,som_frames_hit,som_frames_miss;
static void som_heads_load(void){
    if(head_pack_tried)return;
    head_pack_tried=1;
    {
        FILE *b=fopen(SOM_HAIR_BALD_FILE,"rb");
        if(b){
            if(fseek(b,0,SEEK_END)==0){
                const long length=ftell(b);
                if(length>0&&length<=8L*1024L*1024L&&fseek(b,0,SEEK_SET)==0){
                    uint8_t *buf=(uint8_t*)malloc((size_t)length);
                    if(buf){
                        const size_t n=fread(buf,1,(size_t)length,b);
                        if(n==(size_t)length&&som_frames_parse(&bald_frames,buf,n))
                            fprintf(stderr,"[som-ai] HAIR prepared variants: %u pieces\n",bald_frames.count);
                        free(buf);
                    }
                }
            }
            fclose(b);
        }
    }
    FILE *f=fopen(SOM_HEADS_FILE,"rb");
    if(!f){fprintf(stderr,"[som-ai] HEADS pack missing (%s): hair stays native\n",SOM_HEADS_FILE);return;}
    static uint8_t buf[10u+SOM_HEADS_MAX*SOM_HEAD_ENTRY];
    const size_t n=fread(buf,1,sizeof(buf),f);fclose(f);
    if(som_heads_parse(&head_pack,buf,n))fprintf(stderr,"[som-ai] HEADS %u game heads loaded\n",head_pack.count);
    else fprintf(stderr,"[som-ai] HEADS pack unreadable\n");
}
/* creator_hair[w]: 0 native, 1-5 own-hair styles (som_hair_styles.h),
 * 6+ ROM heads; the leader has precompiled variants, other slots use the
 * existing live head compositor. */
static const uint8_t *som_hero_head(unsigned who){
    return who<SOM_PARTY_MEMBERS&&creator_hair[who]>=SOM_OWN_STYLES?
        som_head_entry(&head_pack,creator_hair[who]-SOM_OWN_STYLES):NULL;
}
static unsigned som_hero_own_style(unsigned who){
    return who<SOM_PARTY_MEMBERS&&creator_hair[who]<SOM_OWN_STYLES?creator_hair[who]:0u;
}
/* the own-hair style's edits this frame, and which went through tiles */
static SomHairEdit own_edit[SOM_PARTY_MEMBERS];
static uint8_t own_done[SOM_PARTY_MEMBERS][SOM_EDIT_BOX][SOM_EDIT_BOX];
static int own_eye[SOM_PARTY_MEMBERS]={12,12,12},own_on[SOM_PARTY_MEMBERS];
/* The chosen discipline, levels and experience survive game restarts. */
#define SOM_DISC_FILE "/home/apps/retroarch/cores/experimental/som_ai_disciplines"
#define SOM_DISCIPLINES_V1 9u          /* disciplines before rogue/samurai/archer */
static const char *disc_file=SOM_DISC_FILE;
static void som_disc_save(void){
    /* The device file belongs to the older saves: a classless game keeps its
     * classes in its own progression record. */
    if(disciplines.classless)return;
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",disc_file);
    FILE *out=fopen(temp,"w");
    if(!out)return;
    int ok=fprintf(out,"v1 %u",(unsigned)disciplines.selected)>0;
    for(unsigned i=0;i<SOM_DISCIPLINE_COUNT&&ok;i++)
        ok=fprintf(out," %u %lu",(unsigned)disciplines.level[i],
                   (unsigned long)disciplines.experience[i])>0;
    ok=ok&&fprintf(out," p %u %u",(unsigned)disciplines.party[0],
                   (unsigned)disciplines.party[1])>0;
    ok=ok&&fprintf(out," o")>0;           /* the player's class order */
    for(unsigned i=0;i<SOM_DISCIPLINE_COUNT&&ok;i++)
        ok=fprintf(out," %u",(unsigned)disciplines.order[i])>0;
    ok=ok&&fprintf(out,"\n")>0;
    if(fclose(out)!=0)ok=0;
    if(ok)rename(temp,disc_file);else unlink(temp);
}
static void som_disc_load(void){
    FILE *in=fopen(disc_file,"r");
    if(!in)return;
    SomDisciplines loaded;som_disc_init(&loaded);
    unsigned selected=0;
    int ok=fscanf(in,"v1 %u",&selected)==1&&
        (selected<SOM_DISCIPLINE_COUNT||selected==SOM_DISCIPLINE_NONE);
    for(unsigned i=0;i<SOM_DISCIPLINE_COUNT&&ok;i++){
        unsigned level=0;unsigned long xp=0;
        int got=fscanf(in," %u %lu",&level,&xp);
        /* Older files have fewer disciplines; the rest start fresh. */
        if(got==EOF&&i>=SOM_DISCIPLINES_V1)break;
        ok=got==2&&level>=1u&&level<=100u;
        if(ok){loaded.level[i]=(uint16_t)level;loaded.experience[i]=(uint32_t)xp;}
    }
    /* The companions' classes (files before 2026-11-20 have none: defaults). */
    unsigned girl=0,sprite=0;
    if(ok&&fscanf(in," p %u %u",&girl,&sprite)==2){
        if(girl<SOM_DISCIPLINE_COUNT||girl==SOM_DISCIPLINE_NONE)loaded.party[0]=(uint8_t)girl;
        if(sprite<SOM_DISCIPLINE_COUNT||sprite==SOM_DISCIPLINE_NONE)loaded.party[1]=(uint8_t)sprite;
        /* The class order (files before 2026-11-22 have none: 0..15). */
        uint8_t order[SOM_DISCIPLINE_COUNT];unsigned got=0;
        char tag=0;
        if(fscanf(in," %c",&tag)==1&&tag=='o'){
            for(;got<SOM_DISCIPLINE_COUNT;got++){
                unsigned v=0;
                if(fscanf(in," %u",&v)!=1||v>=SOM_DISCIPLINE_COUNT)break;
                order[got]=(uint8_t)v;
            }
        }
        if(got==SOM_DISCIPLINE_COUNT&&som_disc_order_valid(order))
            memcpy(loaded.order,order,sizeof(order));
    }
    fclose(in);
    if(!ok){fprintf(stderr,"[som-ai] DISCIPLINES file unreadable; starting fresh\n");return;}
    loaded.selected=(uint8_t)selected;
    disciplines=loaded;
}
/* One party member's tint: the boy (slot 0) and, since 2026-11-20, the
 * girl (1) and the sprite (2), each in their own class colours. */
static unsigned som_pad1_member_in(const uint8_t *ram);
static void som_member_palette_frame(uint8_t *ram,unsigned who){
    uint8_t *o=ram+0xE000u+0x200u*who;
    /* Not in the party (no object, no HP yet): leave that palette alone. */
    if(o[0]!=1||(who&&!(o[0x184]|o[0x185])))return;
    const unsigned pal=(o[0x8B]>>1)&7u;
    const unsigned addr=0xDE00u+(128u+pal*16u)*2u;
    uint8_t *current=ram+addr;
    const unsigned profile=som_disc_class_profile(som_disc_member_class(&disciplines,who));
    uint8_t *orig=member_pal_orig[who],*written=member_pal_written[who];
    if(member_pal_have[who]&&addr!=member_pal_addr[who])member_pal_have[who]=0;
    uint8_t *working=ram+0x0700u+pal*32u;
    /* The heroes the two pads play (and the boy) never glow. */
    const int held=ram[0xE4]==1&&ram[0xE6]==0x0F&&
        (who==0u||who==som_pad1_member_in(ram)||who==som_pad2_member(ram));
    if(profile==SOM_PAL_ORIGINAL&&who!=1u&&!creator_skin[who]&&!creator_hair_colour[who]&&!creator_hair[who]){     /* the girl still gets her hair */
        if(member_pal_have[who]&&!memcmp(current,written,32)){
            memcpy(current,orig,32);
            if(!memcmp(working,written,32))memcpy(working,orig,32);
        }
        member_pal_have[who]=0;
        /* No discipline: still no block/dash glow on a player's hero. The shadow
         * keeps the plain colours (the glow only touches the shown buffer). */
        if(held)memcpy(working,current,32);
        return;
    }
    if(!member_pal_have[who]||memcmp(current,written,32)){
        memcpy(orig,current,32);              /* the game wrote fresh colours */
        member_pal_have[who]=1;member_pal_addr[who]=addr;
    }
    uint8_t tinted[32];
    memcpy(tinted,orig,32);
    if(profile!=SOM_PAL_ORIGINAL)som_pal_apply(tinted,profile);
    /* Clothes only: outline, hair and skin keep their colours (the girl's
     * hair is black). */
    uint8_t dressed[32];
    memcpy(dressed,orig,32);
    for(unsigned i=0;i<16u;i++)
        if(som_member_clothes[who]&(1u<<i)){dressed[2u*i]=tinted[2u*i];dressed[2u*i+1u]=tinted[2u*i+1u];}
    som_member_hair(dressed,who);
    if(profile==SOM_PAL_NECRO_BONE)som_pal_necro_body(dressed,who);
    som_creator_tint(dressed,who,creator_skin[who]);
    if(creator_hair_colour[who])som_hair_tint(dressed,who,creator_hair_colour[who]);
    else if(som_hero_head(who)){                   /* a game head brings its own hair colour */
        const uint8_t *e=som_hero_head(who);
        const uint8_t *const rgb[3]={som_head_hair(e,0),som_head_hair(e,1),som_head_hair(e,2)};
        som_hair_tint_rgb(dressed,who,rgb);
    }
    memcpy(current,dressed,32);
    /* The game works on (and sends to the screen) a second buffer,
     * 7E:0700 + palette*32 (live trace 2026-11-14: hero palette 1 at 7E:0720
     * equals 7E:DF20, and only it changes during dash/block flashes).
     * For the boy and the players' heroes it is held at the tint every frame of field play: the
     * dash/block glow is the attack-palette routine $C1:CA04 (cidwel/som-decomp
     * actor-attack-palette.md), which reloads the 15 ROM colours (the
     * "old palette" coming back) and then flashes them. retro_run ends at
     * vblank, so this write is what the NMI sends to CGRAM: no glow, no
     * relapse. The AI's companions keep their flashes (hit, cast): only plain
     * or tinted colours are replaced, which also undoes the ROM reload. */
    if(held||!memcmp(working,orig,32)||!memcmp(working,written,32))
        memcpy(working,dressed,32);
    memcpy(written,dressed,32);
}
static void som_hero_palette_frame(uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_member_palette_frame(ram,who);
}
static int som_manual_disciplines;
static int class_guide_open;
static uint16_t pad2_raw,pad2_wanted,pad2_pressed;
static int pad2_start_block;
static unsigned pad2_seals;
static int pad2_string_waits,p2_context;
static void som_lock_swap(int reset);      /* player 2's own lock-on ... */
static void som_string_context(unsigned slot,int reset);
static void som_string_swap(int reset);    /* ... and B string */
static int som_class_x(uint8_t *ram);
static int som_pad2_borrow(unsigned who);
static int som_hundred_start(uint8_t *ram);
static int som_issen_start(uint8_t *ram);
static int som_telekinesis_cast(uint8_t *ram);
static int som_shunshin_start(uint8_t *ram);
static void som_p2ai_switched(void);
static int act_ai;                     /* the ring menu's AI page is open */
static void som_gambit_result(int result);
static int som_handle_command(const char *command);
static void som_eco_scan_log(void);
static int som_actor_busy(void);
static unsigned pad2_actor=SOM_PARTY_MEMBERS,pad2_combo_actor=SOM_PARTY_MEMBERS;
static unsigned pad2_spell_cursor,pad2_spell_class=SOM_DISCIPLINE_NONE;
static unsigned long pad2_x_start;
static int pad2_x_tapped;
static unsigned pad2_guard_hp,pad2_guard_map;
static uint16_t auto_target_enemy_hp[3],auto_target_party_hp[3];
static uint8_t auto_target_enemy_id[3],auto_target_enemy_live[3],auto_target_ready;
static unsigned auto_target_map;
/* After the menu closes, the game sees no button until all are let go (the
 * closing A must not also close the ring under it). */
static int menu_hold_until_release,menu_was_open;
/* Start in the field: the game sees Y (open_ring) for this many frames and
 * no Start while it is held. */
#define SOM_START_RING_FRAMES 3ul
static int start_ring_held;
static unsigned long start_ring_until;
#define SOM_RING_CONFIG_ENTRIES 7u
#define SOM_RING_CLASSES_DESCRIPTOR 0x9276u
static int som_ring_open_idle(const uint8_t *ram){
    /* Bit 7 is set in native submenus such as Status and Equipment. */
    return ram&&ram[0xE000]==1&&ram[0x7D]==1&&ram[0xD0]==0&&
        !(ram[0x1801]&0x80u)&&ram[0x1812]==0&&ram[0x1809]!=0x55u;
}
static int classes_ring_enabled;
static uint16_t ring_hidden;
static SomStatusTexture classes_background;
static int som_ring_on_classes(const uint8_t *ram){
    if(!classes_ring_enabled||!som_ring_open_idle(ram)||ram[0x1809]!=2u||
       ram[0x180B]!=SOM_RING_CONFIG_ENTRIES||ram[0x180A]>=SOM_RING_CONFIG_ENTRIES)return 0;
    /* Native Status remembers its descriptor and can rotate the list when
     * reopened. Read the live descriptor under the cursor, not its index. */
    const uint8_t *entry=ram+0x1880u+2u*ram[0x180A];
    return (entry[0]|((unsigned)entry[1]<<8))==SOM_RING_CLASSES_DESCRIPTOR;
}
/* The Start menu's MUSIC page (src/som_jukebox.h): requests go to the Steam
 * Link's music bridge, its answer is read while the page is open. */
#define SOM_JUKE_REQUEST "/tmp/flxtr-som-jukebox.req"
#define SOM_JUKE_LIST "/tmp/flxtr-som-jukebox.list"
static const char *juke_request_file=SOM_JUKE_REQUEST,*juke_list_file=SOM_JUKE_LIST;
static SomJukebox jukebox;
static int jukebox_ready;
/* The class menu's PERKS page (src/som_perk_menu.h). */
static SomPerkMenu perk_menu;
/* The GEAR page (src/som_gear_menu.h); the thrown look per class, saved in
 * SOM_GEAR_FILE as "gear1 <16 digits>". */
static SomGearMenu gear_menu;
static uint8_t gear_throw[SOM_DISCIPLINE_COUNT];
/* The quick item per hero (player, 2026-12-04): the recovery item the left
 * stick uses (Up) and switches (Left/Right); shown with its count above the
 * AP pips. Ring item ids 0 Candy .. 4 Medical Herb. Saved with the gear as
 * "quick1 <3 digits>". */
#define SOM_QUICK_ITEMS 5u
static uint8_t quick_item[3];
/* The Ninja's shuriken pouch per hero (player, 2026-11-27: "Ninja does not
 * have unlimited shurikens"): SOM_POUCH; the thrown ones are gathered back
 * when a fight ends, and a save (an inn) fills it. The Fuma comes back. */
#define SOM_POUCH 15u
static uint8_t shuriken_pouch[3]={SOM_POUCH,SOM_POUCH,SOM_POUCH},shuriken_thrown[3];
static unsigned long shuriken_said;
/* More ammunition (player, 2026-11-27): the Archer's javelins (picked up
 * after a fight like the shuriken), the Artificer's bombs and mines and the
 * Hunter's Holy Water (only a save or an inn fills those). Per hero. */
#define SOM_AMMO_JAVELINS 6u
#define SOM_AMMO_BOMBS 8u
#define SOM_AMMO_MINES 3u
#define SOM_AMMO_HOLY 6u
static uint8_t ammo_javelins[3]={SOM_AMMO_JAVELINS,SOM_AMMO_JAVELINS,SOM_AMMO_JAVELINS},javelins_thrown[3];
static uint8_t ammo_bombs[3]={SOM_AMMO_BOMBS,SOM_AMMO_BOMBS,SOM_AMMO_BOMBS};
static uint8_t ammo_mines[3]={SOM_AMMO_MINES,SOM_AMMO_MINES,SOM_AMMO_MINES};
static uint8_t ammo_holy[3]={SOM_AMMO_HOLY,SOM_AMMO_HOLY,SOM_AMMO_HOLY};
static void som_ammo_fill(void){
    memset(shuriken_pouch,SOM_POUCH,sizeof(shuriken_pouch));memset(shuriken_thrown,0,sizeof(shuriken_thrown));
    memset(ammo_javelins,SOM_AMMO_JAVELINS,sizeof(ammo_javelins));memset(javelins_thrown,0,sizeof(javelins_thrown));
    memset(ammo_bombs,SOM_AMMO_BOMBS,sizeof(ammo_bombs));memset(ammo_mines,SOM_AMMO_MINES,sizeof(ammo_mines));
    memset(ammo_holy,SOM_AMMO_HOLY,sizeof(ammo_holy));
}
#define SOM_GEAR_FILE "/home/apps/retroarch/cores/experimental/som_ai_gear"
static void som_gear_save(void){
    char line[64];int n=snprintf(line,sizeof(line),"gear1 ");
    for(unsigned c=0;c<SOM_DISCIPLINE_COUNT;c++)n+=snprintf(line+n,sizeof(line)-(size_t)n,"%u",(unsigned)gear_throw[c]%10u);
    FILE *out=fopen(SOM_GEAR_FILE ".tmp","w");
    if(!out)return;
    const int ok=fprintf(out,"%s\nquick1 %u%u%u\n",line,(unsigned)quick_item[0]%SOM_QUICK_ITEMS,
                         (unsigned)quick_item[1]%SOM_QUICK_ITEMS,(unsigned)quick_item[2]%SOM_QUICK_ITEMS)>0;
    if(fclose(out)!=0||!ok){unlink(SOM_GEAR_FILE ".tmp");return;}
    rename(SOM_GEAR_FILE ".tmp",SOM_GEAR_FILE);
}
static void som_gear_load(void){
    memset(gear_throw,0,sizeof(gear_throw));memset(quick_item,0,sizeof(quick_item));
    FILE *in=fopen(SOM_GEAR_FILE,"r");
    if(!in)return;
    char line[64]={0};
    while(fgets(line,sizeof(line),in)){
        if(!strncmp(line,"gear1 ",6))
            for(unsigned c=0;c<SOM_DISCIPLINE_COUNT&&line[6+c]>='0'&&line[6+c]<='9';c++){
                const unsigned v=(unsigned)(line[6+c]-'0');
                gear_throw[c]=(uint8_t)(v<som_gear_throw_count(c)?v:0u);
            }
        else if(!strncmp(line,"quick1 ",7))
            for(unsigned w=0;w<3u&&line[7+w]>='0'&&line[7+w]<='9';w++){
                const unsigned v=(unsigned)(line[7+w]-'0');
                quick_item[w]=(uint8_t)(v<SOM_QUICK_ITEMS?v:0u);
            }
    }
    fclose(in);
}
static void som_juke_send(const char *line){
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",juke_request_file);
    FILE *out=fopen(temp,"w");
    if(!out)return;
    const int ok=fprintf(out,"%s\n",line)>0;
    if(fclose(out)!=0||!ok){unlink(temp);return;}
    rename(temp,juke_request_file);
    fprintf(stderr,"[som-ai] MUSIC request: %s\n",line);
}
static void som_juke_refresh(void){
    FILE *in=fopen(juke_list_file,"r");
    if(!in)return;
    static char text[SOM_JUKE_ROWS*SOM_JUKE_TEXT+256];
    const size_t n=fread(text,1,sizeof(text)-1u,in);
    fclose(in);
    text[n]=0;
    som_juke_load(&jukebox,text);
}
static void som_music_genre_load(void){
    FILE *in=fopen(music_genre_file,"r");
    unsigned genre=0;
    if(in){
        if(fscanf(in,"%u",&genre)!=1)genre=0;
        fclose(in);
    }
    gambits.music_genre=genre<SOM_MUSIC_GENRE_COUNT?genre:0;
}
static void som_music_genre_save(void){
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",music_genre_file);
    FILE *out=fopen(temp,"w");if(!out)return;
    int ok=fprintf(out,"%u\n",gambits.music_genre)>0;
    if(fclose(out)!=0)ok=0;
    if(ok)rename(temp,music_genre_file);else unlink(temp);
}
static void som_gambit_load(void){
    char text[16]={0};
    FILE *in=fopen(gambit_file,"r");
    if(in){if(!fgets(text,sizeof(text),in))text[0]=0;fclose(in);}
    som_gambit_parse(&gambits,text[0]?text:NULL);gambits.open=0;gambits.cursor=0;
    gambits.infinite_mp=0;                 /* test switch never carries over */
    gambits.page=SOM_PAGE_ACTIONS;
    char combat[16]={0};
    in=fopen(combat_file,"r");
    if(in){if(!fgets(combat,sizeof(combat),in))combat[0]=0;fclose(in);}
    som_combat_parse(&gambits,combat[0]?combat:NULL);
    char quest[16]={0};
    in=fopen(quest_file,"r");
    if(in){if(!fgets(quest,sizeof(quest),in))quest[0]=0;fclose(in);}
    som_quest_parse(&gambits,quest[0]?quest:NULL);
    char brain[16]={0};
    in=fopen(brain_file,"r");
    if(in){if(!fgets(brain,sizeof(brain),in))brain[0]=0;fclose(in);}
    som_brain_parse(&gambits,brain[0]?brain:NULL);
    char debug[8]={0};
    in=fopen(debug_messages_file,"r");
    if(in){if(!fgets(debug,sizeof(debug),in))debug[0]=0;fclose(in);}
    gambits.debug_messages=debug[0]=='1';
    char second[8]={0};
    in=fopen(p2_ai_file,"r");
    if(in){if(!fgets(second,sizeof(second),in))second[0]=0;fclose(in);}
    gambits.player2=second[0]=='1';
    gambits.no_whack=access(whack_off_file,F_OK)==0;
}
static void som_gambit_write(const char *path,const char *text){
    char temp[256];
    snprintf(temp,sizeof(temp),"%s.tmp",path);
    FILE *out=fopen(temp,"w");
    if(!out)return;
    int ok=fprintf(out,"%s\n",text)>0;
    if(fclose(out)!=0)ok=0;
    if(ok)rename(temp,path);else unlink(temp);
}
static void som_gambit_save(void){
    char text[SOM_GAMBIT_COUNT+1],combat[SOM_COMBAT_COUNT+1];
    som_gambit_format(&gambits,text);som_combat_format(&gambits,combat);
    som_gambit_write(gambit_file,text);
    som_gambit_write(combat_file,combat);
    char quest[SOM_QUEST_COUNT+1];
    som_quest_format(&gambits,quest);
    som_gambit_write(quest_file,quest);
    char brain[16];
    som_brain_format(&gambits,brain);
    som_gambit_write(brain_file,brain);
    som_gambit_write(debug_messages_file,gambits.debug_messages?"1":"0");
}
#define SOM_MENU_SCAN_START 0x1800u
#define SOM_MENU_SCAN_LENGTH 0x0200u
static uint8_t som_previous_menu[SOM_MENU_SCAN_LENGTH];
static int som_have_previous_menu;
static retro_environment_t environment_callback;
/* Optional AI message box, drawn on a private copy of each frame. */
#define SOM_MESSAGE_POLL_FRAMES 15u
#define SOM_MESSAGE_FRAMES 240u
static const char *message_file="/tmp/flxtr-som-ai-message";
static retro_video_refresh_t frontend_video;
static int pixel_format; /* RETRO_PIXEL_FORMAT_0RGB1555 until the core says otherwise */
static SomOverlay overlay;
static int som_overlay_say(SomOverlay *o,const char *text,unsigned frames){
    /* Caret-prefixed combat bark/debug strings are not character thoughts.
     * Keep them out of the speech channel; bridge AI state uses the dedicated
     * helper below. */
    if(text&&text[0]=='^')return 0;
    return som_overlay_set(o,text,frames);
}
static int som_overlay_thought(SomOverlay *o,const char *text,unsigned frames){
    if(!o||!text||!*text)return 0;
    char bubble[96];
    snprintf(bubble,sizeof(bubble),"^%s",text);
    return som_overlay_set(o,bubble,frames);
}
/* Teaching: while the marker exists, physical presses are appended to a log
 * as the action names the bridge can replay. Nothing is injected. */
static const char *record_marker="/tmp/flxtr-som-ai-record";
static const char *record_file="/tmp/flxtr-som-ai-recorded";
static int recording;
static uint8_t *overlay_frame;
static size_t overlay_frame_size;
static uint8_t *effect_base;
static size_t effect_base_size;
static const uint8_t *(*backend_main_depth)(unsigned *pitch);
typedef const uint8_t *(*SomObjLookup)(unsigned name,unsigned palette,unsigned tile);
static void (*backend_set_obj_lookup)(SomObjLookup);
static void (*backend_set_name_skin)(const uint16_t *,unsigned,unsigned);
static void (*backend_set_name_hair)(const uint16_t *);
static const uint8_t *(*backend_name_matte)(void);
static SomSpriteAtlas sprite_atlas[3];
static unsigned sprite_atlas_loaded,sprite_atlas_available,sprite_atlas_visible,sprite_atlas_seen;
static SomCreator sprite_creator;
static int sprite_creator_enabled,sprite_creator_captures;
/* The creator opened in play from the ACT menu's AI page (player,
 * 2026-11-27: "character creator should exist in ACT menu as a debug
 * option"): for this hero, with the naming page's core hooks left off. */
static int creator_debug;
static unsigned creator_debug_who;

static const uint8_t *som_sprite_lookup(unsigned name,unsigned palette,unsigned tile){
    if(head_tiles_used&&palette>=1u&&palette<=3u&&tile<512u&&head_tiles.has[tile])return head_tiles.pixels[tile];
    if(palette<1u||palette>3u||tile>=SOM_ATLAS_TILES)return NULL;
    const unsigned slot=palette-1u,bit=1u<<slot;
    if(!(sprite_atlas_loaded&bit))return NULL;
    const unsigned row=name&~0x10u;
    if(!((row>=0x1C0u&&row<0x1D0u&&(slot||row<0x1C8u))||
         (row>=0x1E0u&&row<0x1E8u)))return NULL;
    const uint8_t *pixels=sprite_atlas[slot].tiles[tile];
    if(pixels){
        sprite_atlas_visible|=bit;
        if(!(sprite_atlas_seen&bit)){
            sprite_atlas_seen|=bit;
            fprintf(stderr,"[som-ai] SPRITE ATLAS rendered party slot %u pose %04X tile %03X\n",
                    slot+1u,sprite_atlas[slot].pose,tile);
        }
    }
    return pixels;
}

static void som_sprite_close(void){
    if(backend_set_obj_lookup)backend_set_obj_lookup(NULL);
    if(backend_set_name_skin)backend_set_name_skin(NULL,0u,0u);
    if(backend_set_name_hair)backend_set_name_hair(NULL);
    for(unsigned slot=0;slot<3u;slot++)som_atlas_clear(&sprite_atlas[slot]);
    sprite_atlas_loaded=sprite_atlas_available=sprite_atlas_visible=sprite_atlas_seen=0;
}

static void som_sprite_open(void){
    static const char *const envs[]={
        "FLXTR_SOM_ATLAS_P1","FLXTR_SOM_ATLAS_P2","FLXTR_SOM_ATLAS_P3"
    };
    som_sprite_close();
    for(unsigned slot=0;slot<3u;slot++){
        const char *path=getenv(envs[slot]);
        if(!path||!*path)continue;
        if(!backend_set_obj_lookup||!som_atlas_load(&sprite_atlas[slot],path,slot)){
            fprintf(stderr,"[som-ai] SPRITE ATLAS unavailable for party slot %u\n",slot+1u);
            continue;
        }
        sprite_atlas_loaded|=1u<<slot;
        sprite_atlas_available|=1u<<slot;
    }
}

static void som_sprite_prepare(const uint8_t *ram){
    sprite_atlas_visible=0;
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0x7D]==1u){
        backend_set_obj_lookup(NULL);
        return;
    }
    for(unsigned slot=0;slot<3u;slot++){
        const uint8_t *actor=ram+0xE000u+0x200u*slot;
        som_atlas_select(&sprite_atlas[slot],actor[0]==1u
                         ?som_atlas_u16(actor+0x26u):UINT32_MAX);
    }
    backend_set_obj_lookup(som_sprite_lookup);
}

/* Automatic camera (som_camera.h); this marker file turns it off. */
#define SOM_CAMERA_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_camera_off"
static const char *camera_off_file=SOM_CAMERA_OFF_FILE;
static SomCamera camera;
static int camera_off=-1,camera_shot;
static int camera_native;
static SomCamGovern camera_govern;
/* Dynamic lighting (som_light.h). The marker turns it off; the maps file
 * lists dark maps as "map percent", written by the light_here command. */
#define SOM_LIGHT_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_light_off"
#define SOM_LIGHT_MAPS_FILE "/home/apps/retroarch/cores/experimental/som_light_maps.txt"
static const char *light_off_file=SOM_LIGHT_OFF_FILE,*light_maps_file=SOM_LIGHT_MAPS_FILE;
static SomLightScene light_scene={.ambient=SOM_LIGHT_ONE,.target=SOM_LIGHT_ONE};
static SomLightMaps light_maps;
static int light_off=-1,light_maps_loaded;
static SomStealth stealth;
static uint8_t stealth_hidden[3];      /* with hysteresis (som_stealth_frame) */
static unsigned long uux_up_prev,uux_up_last;
static uint8_t dark_x_latch;
static void som_light_maps_load(void){
    light_maps_loaded=1;light_maps.count=0;
    som_light_maps_builtin(&light_maps);
    FILE *f=fopen(light_maps_file,"r");
    if(!f)return;
    char line[64];
    while(fgets(line,sizeof(line),f)){
        unsigned map,percent;
        if(line[0]!='#'&&sscanf(line,"%u %u",&map,&percent)==2)som_light_map_set(&light_maps,map,percent);
    }
    fclose(f);
}
static int som_light_maps_save(void){
    FILE *f=fopen(light_maps_file,"w");
    if(!f)return 0;
    fputs("# map darkness-percent (som_light.h); light_here <percent> in game\n",f);
    for(unsigned i=0;i<light_maps.count;i++)fprintf(f,"%u %u\n",light_maps.map[i],light_maps.percent[i]);
    return fclose(f)==0;
}
/* World objects (som_world_objects.h): barrels and later other things
 * that stand on maps, take the game's own weapon hits, block the way and
 * remember being broken.
 *
 * Which world is in play (Phase E0, docs/SOM-PHASE-E-MANA-VIVA.md):
 *   - every save has its own world: when the game writes a save slot, the
 *     world is snapshot as <dir>/<save fingerprint>.world; when a save is
 *     loaded (title Continue, or the reload after a game over), its snapshot
 *     replaces the world, so the inventory and the world always come from the
 *     same moment. A save with no snapshot starts a fresh world; a new game
 *     starts a fresh world;
 *   - a save state carries the world in its trailer, so loading it restores
 *     both together; an older state without one leaves the world as it is
 *     (logged);
 *   - <dir>/live.txt is the world in play, written at most every 5 s while
 *     it changes, on map changes and on exit (temp, fsync, rename, .prev);
 *   - the old device-wide file (formats 1-3) is migrated once: it becomes the
 *     live world marked as unclaimed, and the first save loaded or written
 *     claims it. The old file is kept as .migrated.
 * World files of another ROM are refused. */
#define SOM_WORLD_FILE "/home/apps/retroarch/cores/experimental/som_world_objects.txt"
#ifndef SOM_WORLD_DIR
#define SOM_WORLD_DIR "/home/apps/retroarch/cores/experimental/som_world"
#endif
#define SOM_WORLD_UNCLAIMED 0xFFFFFFFFFFFFFFFFull       /* owner of the migrated device-wide world */
#define SOM_WORLD_SAVE_FRAMES 300ul                     /* live file at most every 5 s */
static const char *world_file=SOM_WORLD_FILE,*world_dir=SOM_WORLD_DIR;
static uint64_t prog_rom;
static SomWorld world;
static const char *som_world_name(const SomWorldObject *o,char *buf,size_t cap);
static SomFxPool world_fx;
static SomObjArt barrel_art;
static SomObjArt obj_art[SOM_OBJ_PLAYABLE_KINDS];     /* chest, placeholders (barrel: barrel_art) */
static SomObjArt chest_open_art;                       /* the chest with its lid up */
static SomObjArt candle_dark_art,lantern_dark_art,torch_dark_art,campfire_dark_art;   /* light sources put out */
static SomObjArt item_art[SOM_NATIVE_ITEMS];           /* the game's ring icons */
static SomEnvSwings world_swings;
static int world_loaded,world_debug,barrel_art_tried;
static unsigned world_map=0x10000u;
static unsigned long world_saved_frame,world_writes,world_write_us;
static uint16_t world_hidden_buttons,world_raw_last;   /* pad-1 buttons the object layer took */
static uint16_t som_world_pad(uint16_t raw);
static char *world_text;                               /* one buffer for every write */
static size_t world_text_cap;
static char *som_world_text_buf(size_t need){
    if(need>world_text_cap){
        char *n=(char*)realloc(world_text,need);
        if(!n)return NULL;
        world_text=n;world_text_cap=need;
    }
    return world_text;
}
static void som_world_path(const char *name,const char *suffix,char *out,size_t cap){
    snprintf(out,cap,"%s/%s%s",world_dir,name,suffix);
}
/* Read and check a world file into `world` (left untouched on failure). */
static int som_world_read(const char *path,int *why){
    FILE *f=fopen(path,"r");
    if(!f){if(why)*why=SOM_WL_EMPTY;return 0;}
    fseek(f,0,SEEK_END);const long size=ftell(f);fseek(f,0,SEEK_SET);
    char *text=size>=0&&size<(64l<<20)?som_world_text_buf((size_t)size+1u):NULL;
    const size_t n=text?fread(text,1,(size_t)size,f):0;
    fclose(f);
    if(!text){if(why)*why=SOM_WL_CORRUPT;return 0;}
    text[n]=0;
    return som_world_load_text_ex(&world,text,prog_rom,why);
}
/* A file and its previous generation: the first that is sound. */
static int som_world_read_gen(const char *name){
    char path[400];int why=0;
    for(int gen=0;gen<2;gen++){
        som_world_path(name,gen?".prev":"",path,sizeof(path));
        if(som_world_read(path,&why))return 1;
        if(why!=SOM_WL_EMPTY)fprintf(stderr,"[som-ai] WORLD %s: %s, not loaded\n",path,som_wl_names[why]);
    }
    return 0;
}
/* Atomic write: temp, fsync, keep the old one as .prev, rename. */
static int som_world_write(const char *name){
    struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);
    world.rom=prog_rom?prog_rom:world.rom;
    char *text=som_world_text_buf(som_world_text_bound(&world));
    const size_t n=text?som_world_save_text(&world,text,world_text_cap):0;
    if(!n){fprintf(stderr,"[som-ai] WORLD %s: could not be written (no memory)\n",name);return 0;}
    char path[400],prev[400],tmp[400];
    som_world_path(name,"",path,sizeof(path));som_world_path(name,".prev",prev,sizeof(prev));
    som_world_path(name,".tmp",tmp,sizeof(tmp));
    mkdir(world_dir,0755);
    FILE *f=fopen(tmp,"w");
    int ok=f&&fwrite(text,1,n,f)==n;
    if(f){ok=fflush(f)==0&&ok;if(ok)fsync(fileno(f));ok=fclose(f)==0&&ok;}
    if(!ok){unlink(tmp);fprintf(stderr,"[som-ai] WORLD write failed: %s\n",path);return 0;}
    if(access(path,F_OK)==0)rename(path,prev);
    rename(tmp,path);
    clock_gettime(CLOCK_MONOTONIC,&t1);
    world_write_us=(unsigned long)((t1.tv_sec-t0.tv_sec)*1000000L+(t1.tv_nsec-t0.tv_nsec)/1000L);
    world_writes++;
    return 1;
}
static int world_repopulate,world_seen_load_screen;
static void som_world_reset_runtime(void){
    world_map=0x10000u;world_repopulate=1;
    som_fx_clear(&world_fx);
    memset(world_swings.live,0,sizeof(world_swings.live));
}
static void som_world_file_load(void){
    world_loaded=1;
    som_world_init(&world);world.rom=prog_rom;
    if(som_world_read_gen("live.txt")){
        fprintf(stderr,"[som-ai] WORLD live world loaded: %u objects, %u placements (owner %016llx)\n",
                som_world_active_count(&world)+world.archived,world.placed_count,(unsigned long long)world.owner);
    }else{
        int why=0;
        if(som_world_read(world_file,&why)){            /* migration of the device-wide file */
            world.owner=SOM_WORLD_UNCLAIMED;
            char done[400];snprintf(done,sizeof(done),"%s.migrated",world_file);
            if(som_world_write("live.txt")&&rename(world_file,done)==0)
                fprintf(stderr,"[som-ai] WORLD migrated %s (%u objects): the first save loaded claims it\n",
                        world_file,som_world_active_count(&world)+world.archived);
        }else if(why!=SOM_WL_EMPTY)fprintf(stderr,"[som-ai] WORLD %s: %s, not migrated\n",world_file,som_wl_names[why]);
    }
    world.dirty=0;
    som_world_reset_runtime();
}
/* Write the live world when it changed and the last write is old enough
 * (or now, `force`). Never from inside a frame more than every 5 s. */
static void som_world_file_save_due(int force){
    if(!world_loaded||!world.dirty)return;
    if(!force&&frame_number-world_saved_frame<SOM_WORLD_SAVE_FRAMES&&frame_number>=world_saved_frame)return;
    world.dirty=0;world_saved_frame=frame_number;
    som_world_write("live.txt");
}
static void som_world_file_save(void){som_world_file_save_due(1);}
/* The game wrote save slot `fp`: the world belongs to that save now. */
static void som_generals_on_save(const char *path);
static void som_generals_on_load(const char *path);
static void som_world_on_save(uint64_t fp){
    if(!world_loaded)som_world_file_load();
    world.owner=fp;
    char name[40];snprintf(name,sizeof(name),"%016llx.world",(unsigned long long)fp);
    const int ok=som_world_write(name);
    {char gp[512];snprintf(gp,sizeof(gp),"%s/%016llx.generals",world_dir,(unsigned long long)fp);som_generals_on_save(gp);}
    som_world_touch(&world);som_world_file_save();
    fprintf(stderr,"[som-ai] WORLD saved with the game (%016llx)%s\n",(unsigned long long)fp,ok?"":": write failed");
}
/* The game loaded a save (`fp`, 0: a new game): its world replaces this one. */
static void som_world_on_load(uint64_t fp){
    if(!world_loaded)som_world_file_load();
    char name[40];snprintf(name,sizeof(name),"%016llx.world",(unsigned long long)fp);
    if(fp&&som_world_read_gen(name)){
        fprintf(stderr,"[som-ai] WORLD save %016llx loaded: its world restored (%u objects)\n",
                (unsigned long long)fp,som_world_active_count(&world)+world.archived);
    }else if(fp&&world.owner==SOM_WORLD_UNCLAIMED){
        world.owner=fp;som_world_write(name);
        fprintf(stderr,"[som-ai] WORLD save %016llx loaded: claims the migrated world\n",(unsigned long long)fp);
    }else{
        const uint32_t seed=world.seed;
        som_world_init(&world);world.rom=prog_rom;world.owner=fp;world.seed=seed?seed:SOM_POP_SEED_DEFAULT;
        fprintf(stderr,"[som-ai] WORLD %s: a fresh world\n",fp?"save with no world":"new game");
    }
    {char gp[512];snprintf(gp,sizeof(gp),"%s/%016llx.generals",world_dir,(unsigned long long)fp);
     som_generals_on_load(fp?gp:NULL);}
    som_world_touch(&world);som_world_file_save();
    som_world_reset_runtime();
}
static void load_backend(void); /* RetroArch may query core info before init. */
static void som_auto_state_path_set(const char *rom);
/* Every gameplay feature is gated on this: only the Turbo ROM by its file
 * name (any other game, or no path, gets a pass-through core). */
static int som_rom_is_turbo(const char *path){
    return path&&strstr(path,"Secret of Mana, Turbo.smc")!=NULL;
}

#define FORWARD(ret, name, args, callargs) \
    static ret (*backend_##name) args; \
    RETRO_API ret name args { \
        load_backend(); \
        return backend_##name callargs; \
    }
#define FORWARD_VOID(name, args, callargs) \
    static void (*backend_##name) args; \
    RETRO_API void name args { \
        load_backend(); \
        backend_##name callargs; \
    }

FORWARD_VOID(retro_set_audio_sample,(retro_audio_sample_t cb),(cb))
/* Audio batches pass through som_audio_batch, which mixes the soundtrack in
 * (src/som_music_mix.h); retro_set_audio_sample_batch is defined below. */
static void (*backend_retro_set_audio_sample_batch)(retro_audio_sample_batch_t cb);
FORWARD_VOID(retro_set_controller_port_device,(unsigned port,unsigned device),(port,device))
static void (*backend_retro_reset)(void);
/* After a console reset WRAM keeps the old field values through the
 * publisher logo, intro and title (7E:00E4/00E6/00DC/E000 unchanged; bare
 * core, 2026-12-03), so the proxy took the intro for the field and acted on
 * it: the game froze on the logo. Until the game is back in the field the
 * proxy now only passes frames, picture, sound and pads through. The sign:
 * the IRQ jump the game keeps at 7E:0104 is JML $80:C1CF in the field and
 * JML $7E:A266 from 150 frames after the reset through the intro and title
 * (7E:0100 holds RTI there). Awake when it has changed and then come back. */
static const uint8_t som_field_irq[4]={0x5C,0xCF,0xC1,0x80};
static int reset_sleep,reset_left_field;static unsigned long reset_sleep_frames;
/* The IRQ jump never left the field value for this long: the core did not
 * really reset (the game kept running). Even then, waking needs the field. */
#define SOM_RESET_NO_RESET 3600ul
static void som_reset_sleep_check(void){
    const uint8_t *ram=som_live_wram();
    reset_sleep_frames++;
    if(!ram)return;
    const int irq_field=!memcmp(ram+0x104,som_field_irq,4);
    if(!irq_field)reset_left_field=1;
    /* the game's own field state, read only when the IRQ jump says field:
     * the mode bytes are stale through the intro, so never alone */
    const int field=irq_field&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&ram[0xD0]==0u&&ram[0xE000]==1u;
    if(field&&(reset_left_field||reset_sleep_frames>=SOM_RESET_NO_RESET)){
        reset_sleep=0;
        fprintf(stderr,"[som-ai] RESET over after %lu frames: %s\n",reset_sleep_frames,
                reset_left_field?"the game is in the field again":"the game never left the field (no real reset)");
    }
}
RETRO_API void retro_reset(void){
    if(on_turbo){reset_sleep=1;reset_left_field=0;reset_sleep_frames=0;
                 fprintf(stderr,"[som-ai] RESET: passing through until the game is in the field again\n");}
    som_clone_pending=NULL;som_clone_shown=0xffffu;
    native_move_handoff.frames=0;
    som_environment_clear();
    if(som_flight.active)som_flight_end(som_live_wram());
    if(som_nimbus_any())som_nimbus_land_all(som_live_wram());
    load_backend();backend_retro_reset();
}
/* Save states carry the save-owned progression (src/som_progress.h) in a
 * trailer after the core's own state: retro_serialize* are defined below. */
static size_t (*backend_retro_serialize_size)(void);
static bool (*backend_retro_serialize)(void *data,size_t size);
static bool (*backend_retro_unserialize)(const void *data,size_t size);
FORWARD_VOID(retro_cheat_reset,(void),())
FORWARD_VOID(retro_cheat_set,(unsigned index,bool enabled,const char *code),(index,enabled,code))
FORWARD(bool,retro_load_game_special,(unsigned type,const struct retro_game_info *info,size_t count),(type,info,count))
FORWARD(unsigned,retro_get_region,(void),())
FORWARD(void *,retro_get_memory_data,(unsigned id),(id))
FORWARD(size_t,retro_get_memory_size,(unsigned id),(id))
/* Save-owned progression (src/som_progress.h). One record per save-block
 * fingerprint in SOM_PROG_DIR; writes are atomic (temp + fsync + rename) and
 * keep the previous generation as .prev; a record of an unknown version is
 * never overwritten. The device-wide v1 file keeps only the session's class
 * choice as before; its old levels are preserved once as legacy-v1.txt and
 * are applied only by the explicit `progress_claim_legacy` command. */
#ifndef SOM_PROG_DIR
#define SOM_PROG_DIR "/home/apps/retroarch/cores/experimental/som_progress"
#endif
static const char *prog_dir=SOM_PROG_DIR;
static SomProgress prog;
/* Equipped perks travel in the progress record ("pl1" lines). On a load the
 * ids are put back as they are; the rules (unlocks, capacity) are applied
 * on the next field frame, when the heroes' levels are in WRAM. Nothing in
 * flight (cooldowns, stored damage, shields) survives a load. */
static void som_perk_prog_store(SomProgress *p){
    p->loadout_set=1;
    for(unsigned who=0;who<3u;who++)p->loadout_n[who]=(uint8_t)som_prt_ids(&perk_rt,who,p->loadout[who]);
}
static void som_perk_prog_restore(const SomProgress *p){
    for(unsigned who=0;who<3u;who++)
        (void)som_prt_set_raw(&perk_rt,who,p->loadout[who],p->loadout_set?p->loadout_n[who]:0u);
    som_prt_flush(&perk_rt);
    perk_rt_revalidate=1;
    som_ammo_fill();
}
static void som_party_class_saved(void);
static void som_class_selected(void);
/* The creator's look travels in the progress record too ("look1" lines):
 * the game head by its kind byte, so a rebuilt pack keeps the same heads. */
static void som_look_store(SomProgress *p){
    p->look_set=1;
    for(unsigned who=0;who<3u;who++){
        const uint8_t *e=som_hero_head(who);
        p->look[who][0]=creator_skin[who];p->look[who][1]=e?e[0]:(uint8_t)som_hero_own_style(who);
        p->look[who][2]=creator_hair_colour[who];
    }
}
/* keep: a new game keeps what the naming page just made */
static void som_look_restore(const SomProgress *p,int keep){
    if(keep)return;
    som_heads_load();
    for(unsigned who=0;who<3u;who++){
        creator_skin[who]=creator_hair[who]=creator_hair_colour[who]=0;
        if(!p->look_set)continue;
        creator_skin[who]=p->look[who][0]<SOM_CREATOR_SKINS?p->look[who][0]:0u;
        creator_hair_colour[who]=p->look[who][2]<SOM_HAIR_COLOURS?p->look[who][2]:0u;
        if(p->look[who][1]<SOM_OWN_STYLES)creator_hair[who]=p->look[who][1];   /* an own-hair style */
        for(unsigned i=0;p->look[who][1]>=0x80u&&i<head_pack.count;i++)
            if(som_head_entry(&head_pack,i)[0]==p->look[who][1]){creator_hair[who]=(uint8_t)(i+SOM_OWN_STYLES);break;}
    }
}
/* The creator's first class: held (so a classless game allows it) and worn. */
static void som_creator_class_apply(unsigned who){
    if(who>=SOM_PARTY_MEMBERS||!creator_class[who]||creator_class[who]>SOM_DISCIPLINE_COUNT)return;
    const unsigned cls=creator_class[who]-1u;
    disciplines.held[who]|=(uint16_t)(1u<<cls);
    if(who==0u){disciplines.selected=(uint8_t)cls;som_disc_save();som_class_selected();}
    else{
        const uint8_t was=disciplines.who;
        disciplines.party[who-1u]=(uint8_t)cls;disciplines.who=(uint8_t)who;
        som_party_class_saved();disciplines.who=was;
    }
    fprintf(stderr,"[som-ai] CREATOR first class %s: %s\n",som_party_names[who],som_discipline_names[cls]);
}
static uint64_t prog_rom,prog_seen[SOM_PROG_SLOTS];
static int prog_baseline,prog_was_field,prog_session_first=1;
static void som_prog_path(uint64_t owner,const char *suffix,char *out,size_t cap){
    snprintf(out,cap,"%s/%016llx.prog%s",prog_dir,(unsigned long long)owner,suffix);
}
static int som_prog_read(uint64_t owner,SomProgress *p){
    char path[300];
    for(int gen=0;gen<2;gen++){
        som_prog_path(owner,gen?".prev":"",path,sizeof(path));
        FILE *in=fopen(path,"r");
        if(!in)continue;
        char text[SOM_PROG_TEXT_MAX+1];
        const size_t n=fread(text,1,SOM_PROG_TEXT_MAX,in);fclose(in);text[n]=0;
        const int got=som_prog_parse(text,n,p);
        if(got==SOM_PROG_OK&&p->owner==owner)return SOM_PROG_OK;
        fprintf(stderr,"[som-ai] PROGRESS %s %s\n",path,
                got==SOM_PROG_UNKNOWN_VERSION?"has an unknown version: left alone":"is damaged");
        if(got==SOM_PROG_UNKNOWN_VERSION)return got;
    }
    return SOM_PROG_CORRUPT;
}
static int som_prog_write(void){
    if(!prog.owner)return 0;                 /* a new game before its first save */
    som_prog_from_disc(&prog,&disciplines);som_perk_prog_store(&prog);som_look_store(&prog);
    prog.perks[0]=som_perk_bits(&disciplines);
    char text[SOM_PROG_TEXT_MAX];
    const size_t n=som_prog_format(&prog,text,sizeof(text));
    char path[300],prev[300],temp[300];
    som_prog_path(prog.owner,"",path,sizeof(path));
    som_prog_path(prog.owner,".prev",prev,sizeof(prev));
    som_prog_path(prog.owner,".tmp",temp,sizeof(temp));
    SomProgress existing;
    FILE *old=fopen(path,"r");
    if(old){
        char buf[SOM_PROG_TEXT_MAX+1];const size_t m=fread(buf,1,SOM_PROG_TEXT_MAX,old);fclose(old);
        buf[m]=0;
        if(som_prog_parse(buf,m,&existing)==SOM_PROG_UNKNOWN_VERSION){
            fprintf(stderr,"[som-ai] PROGRESS %s has an unknown version: not overwritten\n",path);
            return 0;
        }
    }
    mkdir(prog_dir,0755);
    FILE *out=n?fopen(temp,"w"):NULL;
    int ok=out&&fwrite(text,1,n,out)==n;
    if(out){ok=fflush(out)==0&&ok;if(ok)fsync(fileno(out));ok=fclose(out)==0&&ok;}
    if(!ok){unlink(temp);fprintf(stderr,"[som-ai] PROGRESS write failed: %s\n",path);return 0;}
    if(old)rename(path,prev);
    rename(temp,path);
    return 1;
}
/* Back from a classless game: the device's classes again. */
static void som_disc_init_keep(void){
    som_disc_init(&disciplines);som_disc_load();
}
/* Called every 30 frames: notice a save the game just wrote (a slot block
 * changed and matches the game in play) and the moment a save is loaded or
 * a new game starts (field play entered). */
static void som_prog_frame(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    const uint8_t *sram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
    const size_t sram_size=backend_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
    if(!ram||!sram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE||
       sram_size<SOM_PROG_SLOTS*SOM_PROG_SLOT_SIZE)return;
    const int in_play=som_prog_slot_in_play(ram,sram,sram_size);
    for(unsigned k=0;k<SOM_PROG_SLOTS;k++){
        const uint64_t fp=som_prog_slot_fingerprint(sram,k);
        if(prog_baseline&&fp!=prog_seen[k]&&in_play==(int)k){
            prog.owner=fp;prog.slot=k;prog.rom=prog_rom;
            const int ok=som_prog_write();
            fprintf(stderr,"[som-ai] PROGRESS saved with slot %u (%016llx)%s\n",k+1u,
                    (unsigned long long)fp,ok?"":": write failed");
            som_ammo_fill();                       /* a save (an inn): every pouch full */
            som_world_on_save(fp);                 /* the world belongs to this save now */
        }
        prog_seen[k]=fp;
    }
    prog_baseline=1;
    const int field=ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    if(field&&!prog_was_field){
        if(in_play>=0&&prog_seen[in_play]!=prog.owner){
            const uint64_t fp=prog_seen[in_play];
            SomProgress loaded;
            const int got=som_prog_read(fp,&loaded);
            const int was_classless=disciplines.classless;
            if(was_classless)som_disc_init_keep();
            if(got==SOM_PROG_OK){prog=loaded;som_prog_to_disc(&prog,&disciplines);som_perk_prog_restore(&prog);som_look_restore(&prog,0);}
            else{
                som_prog_fresh(&prog,prog_rom);
                const uint8_t keep=disciplines.selected;
                som_prog_to_disc(&prog,&disciplines);som_perk_prog_restore(&prog);disciplines.selected=keep;
                som_look_restore(&prog,0);
            }
            prog.owner=fp;prog.slot=(unsigned)in_play;
            fprintf(stderr,"[som-ai] PROGRESS slot %d loaded (%016llx): %s\n",in_play+1,
                    (unsigned long long)fp,got==SOM_PROG_OK?"its progression restored":
                    "no record, fresh progression");
        }else if(in_play<0&&ram[0xE181]==0&&(prog_session_first||prog.owner||!disciplines.classless)){
            /* Level 1 and no save: a new game, and new games are classless. */
            som_prog_fresh(&prog,prog_rom);som_prog_classless(&prog);
            som_prog_to_disc(&prog,&disciplines);som_perk_prog_restore(&prog);
            fprintf(stderr,"[som-ai] PROGRESS new game: classless\n");
            for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_creator_class_apply(who);   /* the look is kept */
        }else if(in_play<0&&prog_session_first){
            const uint8_t keep=disciplines.selected;
            som_prog_fresh(&prog,prog_rom);som_prog_to_disc(&prog,&disciplines);som_perk_prog_restore(&prog);
            disciplines.selected=keep;
            fprintf(stderr,"[som-ai] PROGRESS new game (no matching save): fresh progression\n");
        }
        prog_session_first=0;
    }
    prog_was_field=field;
}
/* Classless games, every 30 frames: what each hero may become (level and
 * stats), what they have been, and a note when the first choice opens. */
static void som_unlock_frame(const uint8_t *ram){
    if(!disciplines.classless||!ram||ram[0xE4]!=1||ram[0xE6]!=0x0F)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1||!(o[0x184]|o[0x185]))continue;
        const uint16_t had=disciplines.can[who];
        disciplines.can[who]=som_unlock_mask(o[0x181]+1u,o+0x188,disciplines.held[who]);
        const unsigned cls=som_disc_member_class(&disciplines,who);
        if(cls<SOM_DISCIPLINE_COUNT&&!(disciplines.held[who]>>cls&1u)){
            disciplines.held[who]|=(uint16_t)(1u<<cls);
            fprintf(stderr,"[som-ai] CLASS %s becomes %s\n",som_party_names[who],som_discipline_titles[cls]);
            if(prog.owner)som_prog_write();
        }
        if(!had&&disciplines.can[who]&&!disciplines.held[who]){
            char text[64];
            snprintf(text,sizeof(text),"%s can choose a class|R3 ring: Classes, or L2+R1",som_party_names[who]);
            som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
            fprintf(stderr,"[som-ai] CLASS %s may choose: %04x\n",som_party_names[who],
                    (unsigned)disciplines.can[who]);
        }
    }
}
/* Explicit migration: apply the preserved device-wide v1 levels to the save
 * in play (never automatic). */
static int som_prog_claim_legacy(void){
    char path[300],done[300];
    snprintf(path,sizeof(path),"%s/legacy-v1.txt",prog_dir);
    snprintf(done,sizeof(done),"%s/legacy-v1.claimed.txt",prog_dir);
    if(!prog.owner){fprintf(stderr,"[som-ai] PROGRESS claim refused: no save in play\n");return 0;}
    FILE *in=fopen(path,"r");
    if(!in){fprintf(stderr,"[som-ai] PROGRESS claim refused: no legacy file\n");return 0;}
    unsigned selected=0;int ok=fscanf(in,"v1 %u",&selected)==1;
    for(unsigned i=0;i<SOM_DISCIPLINE_COUNT&&ok;i++){
        unsigned level=0;unsigned long xp=0;
        if(fscanf(in," %u %lu",&level,&xp)!=2)break;
        if(level<1u||level>100u){ok=0;break;}
        if(level>disciplines.level[i]||(level==disciplines.level[i]&&xp>disciplines.experience[i])){
            disciplines.level[i]=(uint16_t)level;disciplines.experience[i]=(uint32_t)xp;
        }
    }
    fclose(in);
    if(!ok){fprintf(stderr,"[som-ai] PROGRESS claim refused: legacy file damaged\n");return 0;}
    som_prog_write();rename(path,done);
    fprintf(stderr,"[som-ai] PROGRESS legacy v1 levels applied to slot %u\n",prog.slot+1u);
    return 1;
}
/* Preserve the device-wide v1 levels once, before anything rewrites them. */
static void som_prog_preserve_legacy(void){
    char path[300],done[300];
    snprintf(path,sizeof(path),"%s/legacy-v1.txt",prog_dir);
    snprintf(done,sizeof(done),"%s/legacy-v1.claimed.txt",prog_dir);
    if(access(path,F_OK)==0||access(done,F_OK)==0)return;
    FILE *in=fopen(disc_file,"r");
    if(!in)return;
    char text[512];const size_t n=fread(text,1,sizeof(text),in);fclose(in);
    mkdir(prog_dir,0755);
    FILE *out=fopen(path,"w");
    if(out){fwrite(text,1,n,out);fclose(out);
        fprintf(stderr,"[som-ai] PROGRESS kept the old device-wide levels as %s\n",path);}
}
FORWARD(unsigned,retro_api_version,(void),())
FORWARD_VOID(retro_get_system_info,(struct retro_system_info *info),(info))
FORWARD_VOID(retro_get_system_av_info,(struct retro_system_av_info *info),(info))

static void (*backend_set_environment)(retro_environment_t);
static void (*backend_set_video_refresh)(retro_video_refresh_t);
static void (*backend_set_input_poll)(retro_input_poll_t);
static void (*backend_set_input_state)(retro_input_state_t);
static void (*backend_init)(void);
static void (*backend_deinit)(void);
static bool (*backend_load_game)(const struct retro_game_info *);
static void (*backend_unload_game)(void);
static void (*backend_run)(void);
/* Gambit test switch: keep the boy's MP full so spells can be tried before
 * he has any (he has 0/0 MP early on). Only current MP +0x186 is written,
 * every frame in field play; the game still pays each cast and this
 * refills it. Turning it off clamps MP back to the real maximum. */
#define SOM_TEST_MP 99u
static uint8_t *som_live_wram(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return NULL;
    return (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
}
static void som_infinite_mp_frame(void){
    uint8_t *ram=gambits.infinite_mp?som_live_wram():NULL;
    if(!ram||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F)return;
    ram[0xE186]=SOM_TEST_MP;
}
static void som_infinite_mp_changed(void){
    uint8_t *ram=som_live_wram();
    if(!gambits.infinite_mp&&ram&&ram[0xE000]==1&&ram[0xE186]>ram[0xE187])
        ram[0xE186]=ram[0xE187];
    som_overlay_say(&overlay,gambits.infinite_mp?"^Infinite MP ON|test only":
                    "^Infinite MP off",SOM_MESSAGE_FRAMES);
    fprintf(stderr,"[som-ai] TEST infinite MP %s\n",gambits.infinite_mp?"on":"off");
}

/* Keep all Libretro callbacks on the same thread as the original frontend.
 * Never try to emulate frames from a timer/network worker. */
/* Each discipline fights with two weapons: B attacks with the first, Y with
 * the second (player's design, 2026-11-14). Weapon types: 0 glove, 1 sword,
 * 2 axe, 3 spear, 4 whip, 5 bow, 6 boomerang, 7 javelin. */
static const uint8_t som_disc_weapons[SOM_DISCIPLINE_COUNT][2]={
    {1,2},   /* Swordsmanship: sword, axe */
    {0,3},   /* Martial Arts: glove, spear */
    {1,6},   /* Ninjutsu: sword, shuriken (boomerang engine slot) */
    /* Casters hold no weapon: bare hands (the glove); B and Y cast. */
    {0,0},   /* Magic */
    {0,0},   /* Divine Arts */
    {0,0},   /* Dark Arts */
    {0,0},   /* Summoning */
    {0,0},   /* Support & Dance */
    {1,3},   /* Weapon Flow: sword, spear */
    {1,5},   /* Roguecraft: sword, bow */
    {1,5},   /* Bushido: katana (sword), yumi (bow) */
    {5,7},   /* Archery: bow, javelin */
    {4,6},   /* Vampire Hunting: whip, boomerang (the thrown cross) */
    {0,0},   /* Necromancy: bare hands */
    {2,5},   /* Artifice: hammer (axe), crossbow (bow) */
    {0,0},   /* Psionics: bare hands */
};
/* Each class's weapons are real game weapons at a fixed forge grade (their
 * art and name), with stats set by the class, not by the grade (player's
 * design, 2026-11-20): the B weapon keeps its styles (som_weapon_styles.h,
 * e.g. the samurai's Masamune as Tanto, Katana or Dai Katana); the Y weapon
 * (and Weapon Flow's X bow) hits like the type's tier-0 row at class level 1
 * rising to its top plain row at class level 8, times power_pct. Grades are
 * rows the direct equip can apply (no stat-bonus rows). Names: the ROM's
 * name block (Turbo: sword 5 = Masamune). Slots: B, Y, X (0xFF = none). */
typedef struct { uint8_t grade, power_pct; } SomClassArm;
static const SomClassArm som_class_arms[SOM_DISCIPLINE_COUNT][3]={
    {{4,100},{4,100},{0xFF,0}},   /* Swordsman: Excalibur, Gold Axe */
    {{5,100},{5, 90},{0xFF,0}},   /* Monk: Hyper Fist, Coral Spear */
    {{2,100},{7,100},{0xFF,0}},   /* Ninja: Kusanagi, Shuriken */
    {{4, 70},{4, 70},{0xFF,0}},   /* Mage: bare hands (Metal Glove) */
    {{4, 70},{4, 70},{0xFF,0}},   /* Cleric: bare hands */
    {{4, 70},{4, 70},{0xFF,0}},   /* Warlock: bare hands */
    {{4, 70},{4, 70},{0xFF,0}},   /* Summoner: bare hands */
    {{4, 70},{4, 70},{0xFF,0}},   /* Dancer: bare hands */
    {{3,100},{4,100},{6,100}},    /* Weaponmaster: Orchicalcum, Halberd, Wingbow */
    {{2,100},{2, 95},{0xFF,0}},   /* Rogue: Kusanagi, Longbow */
    {{5,110},{6, 85},{0xFF,0}},   /* Samurai: Masamune, Wingbow */
    {{8,115},{8,110},{0xFF,0}},   /* Archer: Garuda Buster, Valkyrian */
    {{5,110},{2,100},{0xFF,0}},   /* Hunter: Morning Star, Silver Boomerang */
    {{4, 70},{4, 70},{0xFF,0}},   /* Necromancer: bare hands */
    {{5,100},{3, 95},{0xFF,0}},   /* Artificer: Werebuster, Great Bow */
    {{4, 70},{4, 70},{0xFF,0}},   /* Mentalist: bare hands */
};
/* The class's grade for weapon `type` (B, then Y, then X), else 0xFF. */
static unsigned som_class_arm_slot(unsigned cls,unsigned type){
    if(cls>=SOM_DISCIPLINE_COUNT)return 3u;
    for(unsigned slot=0;slot<2u;slot++)if(som_disc_weapons[cls][slot]==type)return slot;
    if(cls==SOM_DISC_FLOW&&type==5u)return 2u;
    return 3u;
}
/* Display-only name; the Ninja's glove remains the unarmed Taijutsu chain. */
static const char *som_class_weapon_display_name(const SomStyles *s,unsigned cls,unsigned type){
    if(cls==SOM_DISC_NINJUTSU&&type==0u)return "Taijutsu";
    return som_custom_weapon_name(s,cls,som_class_arm_slot(cls,type));
}
/* Discipline experience (src/som_xp.h): only verified events reach here.
 * The file is written on every level-up and at most once a minute. */
static SomXpDecay xp_decay;
static int xp_dirty;
static unsigned long xp_saved_frame;
enum {SOM_XPK_HIT=1,SOM_XPK_FLOW,SOM_XPK_DODGE,SOM_XPK_SPELL,SOM_XPK_CLONE,SOM_XPK_FAMILIAR};
static void som_xp_give(unsigned discipline,unsigned base,unsigned species,unsigned kind,
                        const char *why){
    if(discipline>=SOM_DISCIPLINE_COUNT)return;
    const unsigned amount=som_xp_scaled(&xp_decay,species,base,frame_number);
    const unsigned before=disciplines.level[discipline];
    const uint32_t perks_before=som_perk_bits(&disciplines);
    if(!amount||!som_disc_award(&disciplines,discipline,amount,
                                som_xp_event(frame_number,kind),1))return;
    xp_dirty=1;
    const uint32_t gained=som_perk_bits(&disciplines)&~perks_before;
    for(size_t i=0;i<SOM_PERK_COUNT&&perks_enabled;i++)
        if(som_perks[i].id<32u&&(gained&(1u<<som_perks[i].id)))
            fprintf(stderr,"[som-ai] PERK unlocked: %s\n",som_perks[i].name);
    if(disciplines.level[discipline]!=before){
        char text[64];
        snprintf(text,sizeof(text),"^%s|level %u",som_discipline_names[discipline],
                 (unsigned)disciplines.level[discipline]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        som_disc_save();som_prog_write();xp_dirty=0;xp_saved_frame=frame_number;
    }
    fprintf(stderr,"[som-ai] XP %s +%u (%s) -> Lv%u %lu/%u\n",som_discipline_names[discipline],
            amount,why,(unsigned)disciplines.level[discipline],
            (unsigned long)disciplines.experience[discipline],
            som_disc_next_xp(disciplines.level[discipline]));
}
static void som_xp_flush(int now){
    if(xp_dirty&&(now||frame_number-xp_saved_frame>=3600ul)){
        som_disc_save();som_prog_write();xp_dirty=0;xp_saved_frame=frame_number;
    }
}
/* A spell cast at a monster waits for that monster's HP to drop. */
static int xp_spell_slot=-1;
static uint16_t xp_spell_hp;
static uint8_t xp_spell_species;
static unsigned long xp_spell_frame;
static int som_equip_weapon(uint8_t *ram,unsigned type);
static int som_equip_weapon_direct(uint8_t *ram,unsigned type);
static int som_equip_ally_weapon(uint8_t *ram,unsigned who,unsigned type);
#define SOM_EQUIP_OK 1
#define SOM_EQUIP_BUSY 0                /* hero mid-action: retry later */
#define SOM_EQUIP_REFUSED (-1)          /* will not work: use the ring */
static int som_cast_spell(uint8_t *ram,unsigned spell);
static int som_cast_spell_by(uint8_t *ram,unsigned who,unsigned spell);
static const uint8_t *som_rom_at(uint32_t snes,size_t length);
#define SOM_QUICK_CAST_FRAMES 240ul      /* quick cast: how long the skip may wait */
static unsigned long quick_cast_until[3];   /* per hero: 0 none */
typedef struct {
    unsigned long deadline;
    unsigned target,map,mp,cost;
    int paid;
} SomRevival;
static SomRevival revivals[SOM_PARTY_MEMBERS];
#define SOM_SPELL_FIRE_BALL 0x0Cu
/* X casts the current spell of the chosen discipline (som_magic.h); holding
 * X steps to the next one. One cursor per discipline (+1: no discipline). */
static unsigned spell_cursor[SOM_DISCIPLINE_COUNT+1u];
static unsigned long x_press_frame;
static int x_cycled;
/* Artificer portals (player, 2026-11-20): hold X (SOM_PORTAL_HOLD_FRAMES)
 * to place portal A where he stands, again for portal B; stepping into one
 * takes him to the other (Blink's hidden travel, in smoke). A third hold
 * starts a new pair; a map change closes them. Tap X stays the bomb. */
#define SOM_PORTAL_HOLD_FRAMES 30ul
#define SOM_PORTAL_ENTER_PX 10
#define SOM_PORTAL_REARM_PX 24
typedef struct { int count,x[2],y[2],armed; unsigned map,layer; } SomPortals;
static SomPortals portals;
static int portal_x_used;
static int som_portal_place(uint8_t *ram);
static int som_portal_place_raw(uint8_t *ram);
/* An NPC to talk to or a chest to open right in front of the hero (both
 * are the game's attack press in Turbo): casters' B goes to the game then,
 * so they talk and open chests with no spell and no swing. NPCs: objects
 * from 7E:E600 with identity >= 0x80 and an event (tools/som_dialogue.py);
 * chests: identity 0x56. */
/* who: the hero looking (0 boy, 1 girl, 2 sprite). */
static int som_interact_ahead_by(const uint8_t *ram,unsigned who){
    if(!ram||who>2u)return 0;
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    const int hx=(int)(hero[2]|hero[3]<<8),hy=(int)(hero[4]|hero[5]<<8);
    const unsigned facing=hero[0x010];
    int fx=0,fy=0;
    if(facing==0x02u)fx=1;else if(facing==0x82u)fx=-1;else if(facing==0x01u)fy=1;else fy=-1;
    for(unsigned slot=3u;slot<12u;slot++){
        const uint8_t *o=ram+0xE000u+0x200u*slot;
        if(o[0]!=1u||((o[0x0B]^hero[0x0B])&0x80u))continue;
        const unsigned event=(unsigned)(o[0x3E]|o[0x3F]<<8)&0xFFFu;
        const unsigned status=(unsigned)o[0x190]|(unsigned)o[0x191]<<8;
        const int npc=o[0x180]>=0x80u&&event>0u&&event<0x800u;
        const int chest=o[0x180]==0x56u&&!(status&0x8000u);
        if(!npc&&!chest)continue;
        const int dx=(int)(o[2]|o[3]<<8)-hx,dy=(int)(o[4]|o[5]<<8)-hy;
        const int along=dx*fx+dy*fy,across=fx?dy:dx;
        if(along>=0&&along<=28&&across>=-14&&across<=14)return 1;
    }
    return 0;
}
/* FlXtR's own MP (each class's energy: Chakra, Chi, Ki...) and AP (the
 * evade pips), src/som_energy.h. energy_free: tests and no-cost runs. */
static SomEnergy energy;
static int energy_free;
static unsigned long energy_refused_at;
static int som_clone_jutsu(uint8_t *ram,const char *jutsu);
static int som_ninja_jutsu(uint8_t *ram,unsigned who,unsigned pick);
static int som_energy_pay(unsigned e,unsigned ap,const char *what);
static void som_shade_start(uint8_t *ram);
static void som_snuff_toggle(uint8_t *ram);
static void som_stealth_frame(void);
static void som_energy_spend(unsigned e,unsigned ap);
static int som_clone_jutsu_raw(uint8_t *ram,const char *jutsu);
/* Ninjutsu, Ninja Storm style (player's design, 2026-11-20): a tapped X
 * waits SOM_X_A_WINDOW frames before the jutsu goes off; A inside that wait
 * is Blink instead, the higher evade, toward the held direction. */
#define SOM_X_A_WINDOW 15ul
#define SOM_BLINK_DASH_PX 96
static unsigned long x_cast_at;     /* frame the waiting jutsu goes off, 0 none */
static unsigned x_cast_spell;
static int som_blink_dash(uint8_t *ram,int dx,int dy);
static int som_blink_dash_raw(uint8_t *ram,int dx,int dy);
/* X was pressed with L2 (an L2+X move): its release is not a cast or an
 * Iaijutsu, even when L2 lets go in the same frame (swordsman cast a saber
 * after Whirlwind, 2026-11-20). */
static int x_l2_chord,x_tap_armed;
#define SOM_X_HOLD_FRAMES 30ul
/* Where X's list starts: a caster's first two spells are on B and Y. */
/* Casters' spell sets (player's design, 2026-11-20): a caster holds no
 * weapon, so its three styles (R1) are spell sets: set k puts the class's
 * spells 2k+1 and 2k+2 on B and Y (wrapping), X cycles the others. The
 * default style (1) is set I, the list's own first two. */
static unsigned som_caster_set(unsigned cls);
static unsigned som_caster_spell(unsigned cls,unsigned which){
    const unsigned n=som_class_spell_count(cls);
    return som_class_spell(cls,n?(2u*som_caster_set(cls)+which)%n:0u);
}
static unsigned som_x_spell_base(void){
    const unsigned n=som_class_spell_count(som_actor_class());
    return som_actor_class()<SOM_DISCIPLINE_COUNT&&som_disc_caster(som_actor_class())&&
           n>SOM_CASTER_BUTTON_SPELLS?SOM_CASTER_BUTTON_SPELLS:0u;
}
static unsigned som_current_spell(void){
    const unsigned d=som_actor_class()<SOM_DISCIPLINE_COUNT?som_actor_class():SOM_DISCIPLINE_COUNT;
    const unsigned base=som_x_spell_base(),n=som_class_spell_count(som_actor_class());
    if(base&&n>base)                         /* a caster: after its set's B and Y */
        return som_class_spell(som_actor_class(),
            (2u*som_caster_set(som_actor_class())+base+spell_cursor[d]%(n-base))%n);
    return som_class_spell(som_actor_class(),
                           n>base?base+spell_cursor[d]%(n-base):spell_cursor[d]);
}
static void som_next_spell(void){
    const unsigned d=som_actor_class()<SOM_DISCIPLINE_COUNT?som_actor_class():SOM_DISCIPLINE_COUNT;
    const unsigned n=som_class_spell_count(som_actor_class()),base=som_x_spell_base();
    if(n<=base)return;                    /* Bushido / Weapon Flow: no spells */
    spell_cursor[d]=(spell_cursor[d]+1u)%(n-base);
}
/* Seals: D-pad presses counted while L2 is held (som_magic.h). */
static unsigned seal_count;
static int seal_mode;
static int special_from_ai;           /* special_<n> command while the AI plays */
/* A evade: the hero plays the game's own back-roll pose 0x8D (rolls
 * 55 px away from the facing, 65 frames; som-decomp hero-poses.md 1-3:
 * pose = +0x1C 0x40, +0x11 code, +0x42 busy, as ACTOR_ANIM does) and is
 * untouchable meanwhile: status 0x0400 (+0x191 bit 2), "no hit is
 * resolved on the actor" ($C0:4F7B, rom-combat.md 12). Only the
 * disciplines with a dodge (som_disc_has_dodge). */
static int evade_active,evade_a_hidden,evade_xp_given;
/* The mage's evade is a Blink step: the same carried dodge, the hero hidden
 * in smoke while he moves (evade_blink_hid: the evade hid him). */
static int evade_blink,evade_blink_hid;
static void som_evade_blink_end(uint8_t *ram);
static unsigned evade_hp;
static unsigned evade_frames;
static unsigned long evade_started;
#define SOM_TRAIL_LENGTH 16u
static int trail_x[SOM_TRAIL_LENGTH],trail_y[SOM_TRAIL_LENGTH];
static unsigned long trail_frame[SOM_TRAIL_LENGTH],trail_until;
static unsigned trail_owner;
static int som_evade_start(uint8_t *ram);
static int som_evade_start_raw(uint8_t *ram);
/* Kage Bunshin (src/som_bunshin.h): clones the proxy keeps and draws over
 * the frame (src/som_bunshin_draw.h); touch makes them explode, the hero
 * can swap into them. */
static SomBunshin bunshin;
/* The clones out are Shunshin's: explosive, never a substitution (no swap);
 * a monster reaching the hero or the clones' time running out detonates
 * them. 0: Kage Bunshin clones (swap on A, substitution on touch). */
static int bunshin_shunshin;
static unsigned bunshin_owner;
static int evade_dir_x,evade_dir_y;    /* D-pad aim: clone swap or hop */
static int hop_dx,hop_dy;              /* hop dodge step per frame */
static unsigned hop_frames_left;
static void som_hop_step(void);
static void som_evade_shield(uint8_t *ram);
static SomBoom bunshin_booms[SOM_BUN_BOOMS];
/* Mage bolts (src/som_mage_bolt.h): every caster's B is a glove punch that
 * throws a painted ball of its B spell's element. */
static SomBolt mage_bolts[SOM_BOLTS];
/* Bullet time (see som_bullet_world). */
#define SOM_BULLET_FRAMES 150u            /* 2.5 s */
#define SOM_BULLET_COOLDOWN 1200ul         /* frames between two */
/* bullet time is temporal.world (src/som_temporal.h) */
#define bullet_frames (temporal.world)
static unsigned long bullet_ready;
static unsigned class_roll(void);
/* The Mentalist's string: state here, the moves after the string helpers. */
static SomMind mind_state;
static uint16_t psi_press_dirs[3];
static unsigned psi_press_cmd[3];
static unsigned long psi_press_at[3],psi_mirror_until[3];
typedef struct {unsigned long until,ready;unsigned map,place;int x,y;} SomPsiAnchor;
typedef struct {unsigned long at;unsigned map,slot,id,damage;} SomPsiEcho;
static SomPsiAnchor psi_anchor[3];
static SomPsiEcho psi_echo[3];
static int som_psi_anchor_use(uint8_t *ram,unsigned who);
static int som_psi_horizon(uint8_t *ram,unsigned who);
typedef struct {unsigned long until,ready;unsigned map,mask,id[3],place;int x,y;} SomPsiHorizon;
static SomPsiHorizon psi_horizon[3];
static unsigned long psi_domino_ready[3];
static unsigned long psi_fracture_ready[3],psi_precog_ready[3],psi_borrow_until[3],psi_borrow_ready[3];
typedef struct {unsigned long at;unsigned map,place;int x,y;} SomPsiTrace;
static SomPsiTrace psi_fracture_fx[3][3],psi_traces[3][4];
static int som_psi_fracture(uint8_t *ram,unsigned who);
static int som_psi_borrow(uint8_t *ram,unsigned who);
static unsigned som_psi_move(uint8_t *ram,unsigned who);
static void som_psi_land(uint8_t *ram,const SomBolt *b,unsigned slot);
static void som_psi_frame(uint8_t *ram);
static int som_psi_mirror_hero(uint8_t *ram,unsigned who);
static unsigned som_monk_command(void);
static int som_psi_marks(int x[3],int y[3]);
static int som_psi_fx_active(void);
static void som_psi_fx_draw(const uint8_t *ram,void *pixels,unsigned width,unsigned height,size_t pitch,unsigned format);
/* Y (player, 2026-11-22): the class's second spell, the game's own cast
 * with its original effect, damage and MP; heals go to the most hurt hero. */
static int som_most_hurt_hero(const uint8_t *ram,unsigned spell);
static uint8_t mage_swing_prev[3];
static unsigned long mage_ally_next[3];
/* Kawarimi: the log left standing where the hero was (world px). */
#define SOM_KAWARIMI_LOG_FRAMES 48ul
typedef struct {
    unsigned long armed,guard,log;
    unsigned map,hp;
    int x,y;
} SomKawarimi;
static SomKawarimi kawarimi[3];
static int som_kawarimi_visible(void){
    return kawarimi[0].log||kawarimi[1].log||kawarimi[2].log;
}
static unsigned long pad2_down_last,pad2_down_prev;
/* The AI's "kawarimi" arms it for SOM_KAWARIMI_ARM_FRAMES; it fires only
 * when a monster touches (or hits) the hero meanwhile. */
#define SOM_KAWARIMI_ARM_FRAMES 180ul
static int som_kawarimi_check(uint8_t *ram);
static int som_kawarimi_arm(uint8_t *ram);
static int som_kawarimi_arm_raw(uint8_t *ram);
static int som_shunshin_start(uint8_t *ram);
static int som_shunshin_start_raw(uint8_t *ram);
/* Bushido kit (2026-11-20). Issen (L2+X): a straight dash-cut along the
 * facing, SOM_ISSEN_SPEED px x SOM_ISSEN_FRAMES (~84 px), untouchable like
 * the dodge; each monster passed is cut once. Iai counter: a hit landing
 * on the samurai's guard (R2) is cancelled and answered with a cut, on the
 * Iaijutsu cooldown. Zanshin: a kill readies Iaijutsu at once. */
#define SOM_ISSEN_SPEED 6
#define SOM_ISSEN_FRAMES 14u
#define SOM_ISSEN_COOLDOWN 240ul
#define SOM_ISSEN_REACH 20
static int issen_active;
static unsigned issen_hit;
static unsigned long issen_ready;
static int som_issen_start(uint8_t *ram);
static int som_issen_start_raw(uint8_t *ram);
/* Martial Arts kit (2026-11-20). Hundred Fists (L2+X): for
 * SOM_HUNDRED_FRAMES the game sees B every 4 frames (his own punches) and
 * every SOM_HUNDRED_TICK frames each monster in front takes a little more;
 * the D-pad is held still. Counter palm: like the samurai's Iai counter on
 * its own cooldown. Rising Dragon: every third combo hit adds a strike. */
#define SOM_HUNDRED_FRAMES 60ul
#define SOM_HUNDRED_TICK 8ul
#define SOM_HUNDRED_COOLDOWN 300ul
#define SOM_HUNDRED_AHEAD 18
#define SOM_HUNDRED_REACH 22
#define SOM_PALM_COOLDOWN 120ul
static unsigned long hundred_until,hundred_ready,palm_ready;
static int som_hundred_start(uint8_t *ram);
static int som_hundred_start_raw(uint8_t *ram);
/* L2+X for the swordsman, rogue and archer (2026-11-20):
 * Whirlwind (swordsman): a spin cutting every monster within the blast box
 * around him. Shadowstep (rogue): Blink's hidden travel to just behind the
 * nearest monster (seen from the hero); the next hit within
 * SOM_BACKSTAB_FRAMES is a backstab. Volley (archer): three arrows in a
 * cone, every monster up to SOM_VOLLEY_RANGE px ahead and within
 * 16 + distance/3 px of the line. */
#define SOM_DISC_ROGUE 9u
#define SOM_DISC_ARCHER 11u
#define SOM_WHIRL_COOLDOWN 240ul
#define SOM_SHADOW_COOLDOWN 300ul
#define SOM_SHADOW_RANGE 128
#define SOM_SHADOW_BEHIND 24
#define SOM_BACKSTAB_FRAMES 150ul
#define SOM_VOLLEY_COOLDOWN 180ul
#define SOM_VOLLEY_RANGE 128
static unsigned long class_move_ready,backstab_until;
/* The Necromancer's Grim Reaper (som_reaper.h): L2+X from Necromancy
 * SOM_REAPER_LEVEL; it rises over him, and at SOM_REAPER_STRIKE frames it
 * reaps every monster on screen (the weak fall, the rest take a heavy hit). */
#define SOM_REAPER_LEVEL 30u
#define SOM_REAPER_COOLDOWN 1800ul
#define SOM_REAPER_FRAMES 480ul
#define SOM_REAPER_STRIKE 36ul
static SomReaperArt reaper_art;
static int reaper_on,reaper_struck;
static unsigned reaper_who;
static unsigned long reaper_start,reaper_end,reaper_next,reaper_flash;
static unsigned reaper_souls,reaper_map;
static int reaper_x,reaper_y,reaper_final;
static uint8_t reaper_pending[3],reaper_species[3];
static int som_class_move(uint8_t *ram);
static int som_class_move_raw(uint8_t *ram);
/* New classes' X (2026-11-20). Hunter: holy water, a flask that lands
 * SOM_HOLY_AHEAD px ahead and burns for SOM_HOLY_FRAMES, hurting every
 * monster on the fire each SOM_HOLY_TICK; L2+X Grand Cross hits every
 * monster within SOM_CROSS_RANGE. Necromancer: raise the dead, a familiar
 * cloned from a monster (the game's own clone_enemy) right after a kill.
 * Artificer: a bomb set SOM_BOMB_AHEAD px ahead that goes off after
 * SOM_BOMB_FUSE; L2+X lays a mine (up to SOM_MINES) that a monster sets
 * off. Mentalist: the nearest monster fights for him for
 * SOM_MIND_FRAMES (its slot becomes the familiar; then it is let go). */
#define SOM_HOLY_AHEAD 40
#define SOM_HOLY_FRAMES 90ul
#define SOM_HOLY_TICK 15ul
#define SOM_HOLY_REACH 24
#define SOM_HOLY_COOLDOWN 240ul
#define SOM_CROSS_RANGE 128
#define SOM_CROSS_COOLDOWN 1200ul
#define SOM_RAISE_WINDOW 600ul
#define SOM_RAISE_COOLDOWN 900ul
#define SOM_BOMB_AHEAD 24
#define SOM_BOMB_FUSE 60ul
#define SOM_BOMB_COOLDOWN 180ul
#define SOM_MINES 3u
#define SOM_MINE_TRIGGER 16
#define SOM_MINE_COOLDOWN 120ul
#define SOM_MIND_FRAMES 1200ul
#define SOM_MIND_RANGE 96
#define SOM_MIND_COOLDOWN 1800ul
static int holy_x,holy_y;
static unsigned long holy_until,x_move_ready,last_kill_frame,mind_until;
static int bomb_x,bomb_y;static unsigned long bomb_at;
static int mine_x[SOM_MINES],mine_y[SOM_MINES];static unsigned mine_map[SOM_MINES];
static uint8_t mine_live[SOM_MINES];
static uint8_t mind_palette[32];static int mind_slot=-1;
static SomTelekinesis telekinesis={.slot=-1};
#define SOM_TK_OBJ_AHEAD 14   /* a world object is pulled to this point ahead of the caster */
#define SOM_TK_OBJ_STOP 6
static void som_ahead(const uint8_t *hero,int distance,int *x,int *y);
static uint32_t tk_object;static unsigned long tk_object_start;static unsigned tk_object_source;  /* world object pulled */
static unsigned long telekinesis_ready,rescue_ready[SOM_PARTY_MEMBERS];
static int som_telekinesis_cast(uint8_t *ram);
static int som_telekinesis_cast_raw(uint8_t *ram);
static int som_class_x(uint8_t *ram);
static int som_class_x_raw(uint8_t *ram);
/* Opt-in imported dagger / masked Bushido blades. Katana keeps native art.
 * Mask pack is generated from user's ROM and optional SD3 dagger PNG, with
 * separate opaque blade and quarter-opacity slash-effect pixels. */
#define SOM_WEAPON_MASK_FILE "/home/apps/retroarch/cores/experimental/som_weapon_masks.bin"
#define SOM_WEAPON_MASK_ON_FILE "/home/apps/retroarch/cores/experimental/som_ai_weapon_masks_on"
static const char *weapon_mask_file=SOM_WEAPON_MASK_FILE;
static const char *weapon_mask_on_file=SOM_WEAPON_MASK_ON_FILE;
/* A pack with the player's own dagger picture wins over the generated one;
 * the marker turns the sword looks off. */
#define SOM_WEAPON_MASK_CUSTOM_FILE "/home/apps/retroarch/cores/experimental/som_weapon_masks_custom.bin"
#define SOM_WEAPON_MASK_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_weapon_masks_off"
static int weapon_mask_generated;
static int som_duel_foe(const uint8_t *ram,unsigned who);
static int som_duel_hit(uint8_t *ram,unsigned who,unsigned damage);
static int som_duel_cast(uint8_t *ram,unsigned who,unsigned spell,const uint8_t *row);
static int arena_enabled,arena_back=-1,arena_pending;
static unsigned arena_door,arena_rope;
static unsigned long arena_since,arena_at;
static unsigned arena_mode,arena_wave,arena_phase,arena_seen,arena_wins[2],arena_struck[2];
static unsigned long arena_hurt[2];
static unsigned long weapon_mask_on_checked;
static int weapon_mask_on,weapon_mask_tried;
static uint8_t *weapon_mask_pack;
static size_t weapon_mask_pack_size;
/* Blade looks, in pack order (kind 0xD4 + look; tools/som_weapon_mask.py). */
enum {SOM_LOOK_TANTO,SOM_LOOK_DAI,SOM_LOOK_KUSARIGAMA,SOM_LOOK_KATANA,SOM_LOOK_RAPIER,
      SOM_LOOK_LONGSWORD,SOM_LOOK_CLAYMORE,SOM_LOOK_ZWEIHANDER,SOM_LOOK_GREATSWORD,SOM_LOOK_COLOSSUS,
      SOM_LOOK_DAGGER,SOM_LOOK_CUTLASS,SOM_LOOK_ESTOC,SOM_LOOK_KUNAI,SOM_LOOK_NINJATO,
      SOM_LOOK_STAKE,SOM_LOOK_SILVER,SOM_LOOK_KUKRI,SOM_LOOK_RUSTY,SOM_LOOK_BROAD,SOM_LOOK_HERALD,
      SOM_LOOK_EXCALIBUR,SOM_LOOK_GIGAS,SOM_LOOK_DRAGON,SOM_LOOK_MANA,SOM_LOOK_GIANT_AXE,SOM_LOOK_GIANT_SPEAR,SOM_LOOK_BO,SOM_LOOKS};
#define SOM_MASK_ROWS 9u               /* sword rows 9..17 */
#define SOM_MASK_AT(look,row,pose) (((look)*SOM_MASK_ROWS+(row)-9u)*256u+(pose))
static uint32_t *weapon_mask_index;    /* SOM_MASK_AT; row 9 stands for every row */
static uint8_t weapon_native_tiles[SOM_PARTY_MEMBERS][0x800];
static int weapon_tiles_hidden[SOM_PARTY_MEMBERS];
typedef struct {SomNpcWorkState draw;int dx,dy;} SomMaskDraw;
static SomMaskDraw weapon_masked[SOM_PARTY_MEMBERS];
static int kusarigama_attack_active,kusarigama_attack_released,kusarigama_swing_seen;
static int kusarigama_release_requested;
static unsigned long kusarigama_release_at;
static unsigned kusarigama_attack_who;
static unsigned long kusarigama_attack_started;
static void som_weapon_mask_frame(uint8_t *ram);
static void som_weapon_mask_load(void);
static void som_weapon_mask_pick(const uint8_t *ram);
static int som_kusarigama_art_ready(void);
/* Lock-on targeting (player's request, 2026-11-20, Ocarina of Time
 * style): tap L1 to lock onto the nearest monster inside the targeting
 * circle, tap again to let go. While locked the hero keeps facing it,
 * before and after the game's frame, so walking strafes around it and every
 * attack goes its way; a marker floats over it. The lock drops when the
 * monster dies, changes, or leaves the circle, and on a map change. The
 * circle is the weapon's (player, 2026-11-28: src/som_lock_reach.h; it was
 * 64 px melee / 160 ranged with a 48 px slack). Player only (not the AI). */
/* The targeting circle's radius (src/som_lock_reach.h): the weapon's, the
 * ranged ones growing with the hero's level (+0x181: level - 1). */
static int som_lock_reach(const uint8_t *hero){
    return som_lock_radius(hero[0x1E4],(unsigned)hero[0x181]+1u);
}
static int lock_slot=-1;
static unsigned long lock_visual_start;
static uint8_t lock_identity;
static unsigned lock_who;
/* Locked on, the D-pad circles the target (player, 2026-11-23: "when
 * targeting player will walk in a circle around the radius of targetted
 * enemy"): som_lock_steer, som_lock_orbit_after. */
static int lock_orbiting,lock_radius;
static uint16_t lock_dpad_out;
/* Strafing (player, 2026-12-04: "make player strafe like ocarina of time"):
 * locked on and walking, the game is given the direction TOWARD the target
 * (its walk animation faces the target) and after its frame the hero is
 * put where the player's direction takes him instead (round the target,
 * backing away, sideways), with the game's own step length and swept
 * collision. face: the D-pad the game gets; pre_x/y: where he stood before
 * the game's frame; step: his last walking step (px). */
typedef struct {uint16_t face;int pre_x,pre_y,step,armed;} SomLockStrafe;
static SomLockStrafe lock_sf;
static int som_lock_evasion_direction(int *dx,int *dy);
static void som_lock_steer(uint8_t *ram,uint16_t dirs);
static unsigned lock_map;
static void som_lock_toggle(uint8_t *ram);
static void som_lock_release(const char *why);
static void som_lock_hold(uint8_t *ram,unsigned who,int held,int *slot,uint8_t *id);
static void som_lock_frame(uint8_t *ram);
static void som_lock_frame2(uint8_t *ram);
static const uint8_t *som_combo_locked_enemy(const uint8_t *ram,unsigned who);
static void som_cam_finisher_near(uint8_t *ram,unsigned who);
#define SOM_ORBS 3u
static unsigned mage_orbs[SOM_PARTY_MEMBERS]={SOM_ORBS,SOM_ORBS,SOM_ORBS};
static int som_lock_marker(int *x,int *y);
static int som_orbs_shown(void){
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
        if(mage_orbs[who]&&som_disc_member_class(&disciplines,who)==3u)return 1;
    return 0;
}
static void som_lock_toggle_for(uint8_t *ram,unsigned who);
static void som_auto_target_frame(uint8_t *ram);
static void som_class_x_frame(uint8_t *ram);
static void som_hundred_frame(uint8_t *ram);
static void som_reaper_frame(uint8_t *ram);
static void som_issen_cut(uint8_t *ram,int x,int y);
/* Hold A (Circle) SOM_A_HOLD_FRAMES after an evade: the game's own run. The
 * evade fires on the press; once it is over and A is still held, the game
 * sees A again (A held is its run) until A is let go (player, 2026-11-26:
 * "on all evade types make hold evade to run"). */
#define SOM_A_HOLD_FRAMES 20ul
static unsigned long a_press_frame;
static int a_hold_done=1,a_running;
/* Down, Down + A (ninja): Kawarimi no Jutsu. Each step within
 * SOM_DDA_FRAMES of the one before. */
#define SOM_DDA_FRAMES 15ul
static unsigned long dda_down_prev,dda_down_last;
static void som_bunshin_frame(uint8_t *ram);
static int som_bunshin_swap(uint8_t *ram,int flee,int fx,int fy,int dir_x,int dir_y);
/* R2+A bash (swordsman): the game's own run for up to SOM_BASH_LUNGE_FRAMES
 * (A held: 3 px per frame, stopped by walls, hero-movement.md 4.1), then one
 * frame with nothing pressed (A released), then the game's own sword swing
 * (B) at a full gauge. Only the pad the game sees is changed; R2 (block),
 * the D-pad, Y and X are hidden while it plays. */
#define SOM_BASH_LUNGE_FRAMES 14ul      /* ~42 px */
#define SOM_BASH_STRIKE_FRAMES 3ul
#define SOM_BASH_REACH 22               /* px: stop the lunge when this close */
enum {SOM_BASH_NONE,SOM_BASH_LUNGE,SOM_BASH_RELEASE,SOM_BASH_STRIKE};
static int bash_stage;
static unsigned long bash_started;
/* Flying kick (Martial Arts, X): the same run, then the glove; while it
 * plays the hero is hidden and drawn as the glove's kick in a jump arc
 * (frames: tools/som_cartwheel.py, kinds 0x90-0x92). With a combo level
 * ready the landing kick is the combo finisher at that level. */
/* Hero move frames for the flying kick (the pack also holds the old drawn
 * cartwheel, unused since the game's own plays): see tools/som_cartwheel.py. */
#define SOM_CARTWHEEL_PACK_FILE "/home/apps/retroarch/cores/experimental/som_cartwheel_frames.bin"
static void som_load_pack_file(const char *path,const char *what,uint8_t **pack,size_t *size);
static const uint8_t *som_art_rom(size_t *size);
static void som_cartwheel_load(void);
static uint8_t *cartwheel_pack;
static size_t cartwheel_pack_size;
static int cartwheel_pack_tried;
/* Ukemi is the hero's own six SNES cannon-flight somersault poses
 * (pose script 34, kinds 0xC0..0xC2). Ninja/Samurai use collision-aware
 * movement; monks and rogues retain the native 0x93 cartwheel. */
#define SOM_UKEMI_DRAW_KIND 0xCCu
#define SOM_FORWARD_CART_KIND 0xC8u   /* the game's cartwheel, drawn facing forward */
#define SOM_SIDE_CART_SPEED 2u        /* side cartwheels: 2 px x 13 frames = 26 px */
#define SOM_SIDE_CART_FRAMES 13u
/* Ukemi's up/down tumble is the cannon-flight ball: drawn this size, about
 * the feet, so it rolls on the ground rather than flying (player, 2026-11-20). */
static SomNpcWorkState ukemi_draw;
static int ukemi_hid;
static unsigned ukemi_map;
#define SOM_FLYKICK_LIFT 12             /* px at the top of the jump */
#define SOM_FLYKICK_KIND 0x90u
static int bash_kick,flykick_from_ai;
static SomNpcWorkState flykick;
static int flykick_hid;
static int som_flykick_start(uint8_t *ram);
/* Monk's X: Intercept (src/som_intercept.h). */
static SomIntercept icpt_party[3];
static unsigned long companion_cast_ready[3],companion_mp_ready[3];
static int som_item_take(uint8_t *ram,unsigned id);
static int som_intercept_by(uint8_t *ram,unsigned who);
static int som_intercept_x(uint8_t *ram);
static int som_icpt_marks(int x[3],int y[3]);
static int som_flykick_start_raw(uint8_t *ram);
/* Fuma (Ninjutsu, boomerang): when the hero's boomerang hits a monster, a
 * shadow clone appears in smoke beside it, on the hero's side, swings the
 * sword at it once and vanishes in smoke. The strike lands through the
 * monster's pending damage +0x1F1 (like the clone explosion), worth the
 * boomerang's hit times (2 + level) / 2, level = the Ninjutsu level capped
 * at the sword's learned charge level (hero +0x1C0 low nibble) and 8.
 * Frames: tools/som_cartwheel.py, kinds 0xA0-0xA2, drawn in the hero's
 * live (class) colours at a fixed world spot. Headless check 2026-11-18:
 * a thrown boomerang hit is the combo HP drop (rabite 40 -> 15). */
#define SOM_FUMA_KIND 0xA0u
#define SOM_FUMA_APPEAR 16ul            /* smoke first (mostly cleared), then the swing */
#define SOM_FUMA_LINGER 12ul            /* last pose held before the smoke */
#define SOM_FUMA_COOLDOWN 30ul
#define SOM_FUMA_OFFSET 20              /* px from the monster */
static SomNpcWorkState fuma;
static int fuma_target=-1,fuma_struck;
static unsigned fuma_target_id,fuma_damage,fuma_level;
static unsigned long fuma_strike_at,fuma_end_at,fuma_ready;
static void som_fuma_start(const uint8_t *ram,unsigned slot,unsigned base,unsigned who);
static void som_fuma_frame(uint8_t *ram);
/* Blink (AI "blink_<tx>_<ty>", any class): the hero vanishes in smoke,
 * travels unseen in a straight line to the centre of tile (tx, ty) on this
 * map, over walls, and reappears in smoke. The landing spot must be open
 * ground (som_bun_spot_open) within SOM_BLINK_RANGE tiles; the AI picks a
 * tile the hero has walked on. For a hero boxed in where walking cannot get
 * out (behind slide tiles above map 130's cliffs, 2026-11-18). The camera
 * follows at SOM_BLINK_SPEED px per frame, the rate checked to stream new
 * tile rows (som_camera_follow_axis). No MP: the boy often has none. */
#define SOM_BLINK_RANGE 12
#define SOM_BLINK_SPEED 4
#define SOM_BLINK_COOLDOWN 600ul
static int blink_active,blink_hid,blink_tx,blink_ty,blink_is_swap;
static unsigned long blink_ready;
static int som_blink_start(uint8_t *ram,int tx,int ty);
static int som_blink_start_raw(uint8_t *ram,int tx,int ty);
static int som_blink_go(uint8_t *ram,int x,int y);
/* Fuma swap (ninja: A while the clone shows, or AI "fuma_swap"): the hero
 * takes the clone's place by the same hidden travel as Blink (no Blink
 * cooldown or range: the clone is never far); a strike not yet made lands
 * at once and the clone is gone. Refused where the hero cannot stand. */
static int som_fuma_swap(uint8_t *ram);
/* Companion (test team-mate, AI/tool command companion_<class>): a familiar
 * (a cloned monster the proxy fights with, src/som_familiar.h) whose own
 * sprite is hidden and which is drawn as the girl with custom parts: her
 * body and walk, a villager's head and colours, her class's primary weapon
 * swing (tools/som_cartwheel.py kinds 0xB0-0xB8), recoloured with her
 * class palette (src/som_class_palette.h). No summoner class needed; the
 * party and save are untouched. */
#define SOM_COMPANION_WALK 0xB0u
#define SOM_COMPANION_SWING 0xB1u
#define SOM_COMPANION_MOVING 8ul       /* frames a step keeps the walk going */
/* She is a Shinobi: the player's sister classes (Martial Arts, Ninjutsu,
 * Roguecraft, Bushido), switched by her situation at most every
 * SOM_COMPANION_SWITCH_FRAMES, never into the hero's class of the moment
 * (the pair covers two styles); the next pick down the list instead. */
#define SOM_COMPANION_SWITCH_FRAMES 480ul
#define SOM_COMPANION_LOOK_FRAMES 60ul     /* she reads the situation every second */
#define SOM_COMPANION_TOUGH_HP 200u
static const uint8_t som_shinobi[4]={9u,10u,2u,1u};     /* priority order below */
static struct {
    int active,px,py;
    unsigned cls,facing,dir;
    unsigned long moved_at,swing_at,strike_seen,walk_start,switched_at;
    SomNpcWorkState draw;
} companion;
/* Her Shinobi class for this moment: hurt -> Roguecraft, tough monster or a
 * crowd -> Bushido, target far -> Ninjutsu, one close -> Martial Arts; the
 * hero's class is skipped for the next in that order. */
static unsigned som_companion_pick(const uint8_t *ram,unsigned slot,const char **why){
    const uint8_t *o=ram+SOM_NPC_OBJECT(slot);
    /* The familiar's own HP is refilled every frame (som_familiar_tick):
     * "hurt" is the hero's. */
    const unsigned hp=som_bun_u16(ram+0xE182),max=som_bun_u16(ram+0xE184);
    const int x=(int)som_bun_u16(o+2),y=(int)som_bun_u16(o+4);
    unsigned near=0,tough=0;int far=1;
    for(unsigned m=0;m<3u;m++){
        if((int)m==familiar.slot)continue;
        const uint8_t *e=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*m;
        if(!som_bun_monster_alive(e))continue;
        const int dx=abs((int)som_bun_u16(e+2)-x),dy=abs((int)som_bun_u16(e+4)-y);
        if(dx>160||dy>160)continue;
        near++;
        if(som_bun_u16(e+0x184)>=SOM_COMPANION_TOUGH_HP)tough=1;
        if(dx+dy<=64)far=0;
    }
    int want;                                   /* index into som_shinobi */
    if(max&&hp*2u<max){want=0;*why="hero hurt: Roguecraft";}
    else if(tough||near>=2u){want=1;*why=tough?"tough monster: Bushido":"crowd: Bushido";}
    else if(near&&far){want=2;*why="target far: Ninjutsu";}
    else{want=3;*why=near?"one monster close: Martial Arts":"calm: Martial Arts";}
    if(som_shinobi[want]==disciplines.selected){
        want=(want+1)%4;*why="the hero has that one: next Shinobi class";
    }
    return som_shinobi[want];
}
static void som_companion_frame(uint8_t *ram);
static void som_blink_frame(uint8_t *ram);
static void som_camera_shift(uint8_t *ram,unsigned axis,int d,unsigned layer2);
static void som_camera_follow_axis(uint8_t *ram,const uint8_t *hero,unsigned axis,int d,int leash);
static int som_camera_step_ok(const uint8_t *ram,const uint8_t *hero,unsigned axis,int d);
static void som_camera_catch_frame(uint8_t *ram);
static unsigned long camera_catch_until;
static int som_blink_spot_ok(const uint8_t *ram,int x,int y);
static void som_blink_bring_party(uint8_t *ram);
static void som_flykick_frame(uint8_t *ram);
static int som_bash_start(uint8_t *ram);
static int som_bash_start_raw(uint8_t *ram);
static void som_bash_tick(void);
static void som_class_supply_frame(void);
static int class_supply_pending, class_equip_pending;
static unsigned long class_last_equip_attempt;
/* Temporary class-move guidance for the native AI companions. */
static struct {
    unsigned long until;
    unsigned map, slot, identity;
} ally_order;
#define SOM_ALLY_ORDER_FRAMES 480ul
#define SOM_ALLY_SUPPORT_SLOT 3u
/* Towns (player, 2026-11-26): on every map that is not a combat map ($ED
 * bit 7 clear: towns, houses, shops, inns) the heroes are the game's plain
 * heroes, with no class controls, and bare hands (the glove); the class
 * palette stays. The weapon each hero held comes back on the next combat
 * map. town_weapon: 0xFF nothing put away, else the weapon type. */
static int town_plain_enabled=1;
static uint8_t town_weapon[3]={0xFFu,0xFFu,0xFFu};
static int som_town_plain(const uint8_t *ram){
    return town_plain_enabled&&ram&&!(ram[0xED]&0x80u);
}
static void som_town_frame(uint8_t *ram);
/* Companions still to be handed their class weapon (bit who). */
static unsigned ally_equip_pending=6u;
static unsigned long ally_equip_tried;
static void som_party_class_saved(void){
    som_disc_save();
    ally_equip_pending|=1u<<(disciplines.who%SOM_PARTY_MEMBERS);
    ally_equip_tried=0;
    const unsigned who=disciplines.who,cls=som_disc_member_class(&disciplines,who);
    fprintf(stderr,"[som-ai] PARTY %s class=%s (saved)\n",som_party_names[who%SOM_PARTY_MEMBERS],
            cls<SOM_DISCIPLINE_COUNT?som_discipline_names[cls]:"none");
}
static void som_class_selected(void);
/* $D9 is pad 1's binding. Its low three bits select Boy, Girl or
 * Sprite. $DA/$DB belong to pads 2 and 3. */
static unsigned som_pad1_member_in(const uint8_t *ram){
    if(!ram)return 0;
    /* Pad 1 gone (its hero died, or Start): pad 2's hero leads (som_lead_update). */
    const unsigned binding=(ram[0xD9u]&7u)?ram[0xD9u]&7u:ram[0xDAu]&7u;
    for(unsigned who=SOM_PARTY_MEMBERS;who-->0u;)
        if(binding&(1u<<who))return who;
    return 0;
}
static unsigned som_pad1_member(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return 0;
    return som_pad1_member_in(ram);
}
static void som_class_cycle_member(unsigned who,int dir){
    if(who>=SOM_PARTY_MEMBERS||dir==0)return;
    /* Through the player's class order (the menu's Y moves a class). */
    const unsigned cur=som_disc_member_class(&disciplines,who);
    const unsigned next=som_disc_order_step_for(&disciplines,who,cur,dir);
    if(next>=SOM_DISCIPLINE_COUNT||next==cur){
        if(next>=SOM_DISCIPLINE_COUNT)som_overlay_say(&overlay,"No class yet|Level 5 opens the first",SOM_MESSAGE_FRAMES/2u);
        return;
    }
    if(who){                        /* the girl or the sprite: her own class */
        disciplines.party[who-1u]=(uint8_t)next;disciplines.who=(uint8_t)who;
        som_party_class_saved();
        char text[64];
        snprintf(text,sizeof(text),"^%s %s|Lv%u  L2+R1 next  L2+L1 back",
                 som_party_names[who],som_discipline_titles[next],(unsigned)disciplines.level[next]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] PARTY %s class=%u by L2+%s\n",som_party_names[who],next,
                dir>0?"R1":"L1");
        return;
    }
    disciplines.selected=(uint8_t)next;
    som_disc_save();
    som_class_selected();
    char text[64];
    snprintf(text,sizeof(text),"^%s|Lv%u  L2+R1 next  L2+L1 back",som_discipline_titles[next],
             (unsigned)disciplines.level[next]);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] DISCIPLINE selected=%u by L2+%s (saved)\n",next,dir>0?"R1":"L1");
}
static void som_class_cycle(int dir){som_class_cycle_member(som_pad1_member(),dir);}
static void som_class_selected(void){
    class_supply_pending=disciplines.selected<SOM_DISCIPLINE_COUNT;
    class_equip_pending=class_supply_pending;
    class_last_equip_attempt=0;
}
/* Set each poll: the player is in field play with a discipline and Y (not
 * L2+Y) held. */
static int y_weapon_swap, y_weapon_blocked, b_weapon_blocked, x_spell_blocked;
static int x_weapon_swap;                 /* Weapon Flow: X attacks as B (third weapon) */
static int string_b_waits;                /* B pressed, its string weapon not in hand yet */
static unsigned long iai_ready;           /* Bushido: next frame Iaijutsu may start */
/* Taijutsu (Ninjutsu's B, player's design 2026-11-19): B, B are glove
 * punches, the third B is the sword; SOM_TAIJUTSU_RESET frames without a B
 * start the chain over. Ninjutsu keeps its colours throughout (the glove
 * does not make the hero a monk). */
#define SOM_TAIJUTSU_RESET 90ul
#define SOM_TAIJUTSU_PUNCHES 2u
static unsigned taijutsu_step,taijutsu_want=SOM_NO_WEAPON;
static int taijutsu_counted;
static unsigned long taijutsu_last;
/* The B chains, by class: Ninjutsu's Taijutsu; Weapon Flow's flow through
 * weapons beyond its own three; Martial Arts' glove power attacks (player,
 * 2026-11-20). Each step is a weapon, and a power level (0: a plain swing;
 * N: that weapon's power attack N, charged by the proxy). The spear (Y for
 * the monk and Weapon Flow) only ever comes as the finisher. Weapon types:
 * 0 glove 1 sword 2 axe 3 spear 4 whip 5 bow 6 boomerang 7 javelin. */
#define SOM_CHAIN_TOP 8u        /* a finisher at the highest level learned */
static const uint8_t som_chain_ninjutsu[]={0,0,1};
static const uint8_t som_chain_ninjutsu_levels[]={0,0,0};
static const uint8_t som_chain_flow[]={1,2,4,7,3};
static const uint8_t som_chain_flow_levels[]={0,0,0,0,SOM_CHAIN_TOP};
static unsigned som_b_chain_levels(unsigned cls,const uint8_t **steps,const uint8_t **levels){
    if(cls==SOM_DISC_NINJUTSU){*steps=som_chain_ninjutsu;*levels=som_chain_ninjutsu_levels;
                               return sizeof(som_chain_ninjutsu);}
    if(cls==SOM_DISC_WEAPON_FLOW){*steps=som_chain_flow;*levels=som_chain_flow_levels;
                                  return sizeof(som_chain_flow);}
    *steps=*levels=NULL;return 0;
}
static unsigned som_b_chain(unsigned cls,const uint8_t **steps){
    const uint8_t *levels;return som_b_chain_levels(cls,steps,&levels);
}
static unsigned som_taijutsu_peek(void){
    const uint8_t *steps;const unsigned n=som_b_chain(disciplines.selected,&steps);
    if(!n)return SOM_NO_WEAPON;
    if(frame_number-taijutsu_last>SOM_TAIJUTSU_RESET||taijutsu_step>=n)taijutsu_step=0;
    return steps[taijutsu_step];
}
/* The power level of the step som_taijutsu_peek() names (0: plain). */
static unsigned som_taijutsu_peek_level(void){
    const uint8_t *steps,*levels;const unsigned n=som_b_chain_levels(disciplines.selected,&steps,&levels);
    if(!n)return 0;
    (void)som_taijutsu_peek();
    return levels[taijutsu_step];
}
static void som_taijutsu_advance(void){
    const uint8_t *steps;const unsigned n=som_b_chain(disciplines.selected,&steps);
    taijutsu_step=n?(taijutsu_step+1u)%n:0u;
    taijutsu_last=frame_number;
}
static SomStyles styles;
static unsigned som_caster_set(unsigned cls){
    return cls<SOM_DISCIPLINE_COUNT?(styles.selected[cls]+2u)%SOM_STYLES_PER_CLASS:0u;
}
static int style_b_hidden,throw_active;
static void som_style_cycle(int to,unsigned who);
static void som_style_give(unsigned species);
static const char *const som_weapon_types[8];
static int som_throw_back_pressed(const uint8_t *ram,uint16_t pressed);
static int som_throw_start(uint8_t *ram);
static int som_throw_start_raw(uint8_t *ram);
static int som_cycle_weapon(uint8_t *ram);
/* Verified field play: hero object active, field mode (7E:00E4 = 1,
 * 7E:00E6 = 0x0F), no event running (7E:00D0 = 0) and the ring closed
 * (7E:007D != 1). Overlays the player opens (Start, L2+R2) need it; on the
 * title screen, in menus, events and transitions, or with unreadable
 * memory, the press goes to the game unchanged. */
static int som_overlay_field(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    return ram&&ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&ram[0x7D]!=1;
}
static uint8_t *som_field_ram(void){
    uint8_t *ram=som_live_wram();
    return ram&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&ram[0x7D]!=1?ram:NULL;
}
/* Observe HP changes following swings, not button-tap counts. */
/* Observe confirmed HP loss on both sides, independently of combo input.
 * Rebaseline across maps, field exits and frame counter rewinds. */
static void som_hit_puffs_frame(void){
    static uint16_t hp[6];
    static uint8_t id[6],live[6];
    static unsigned map=0x10000u;
    static unsigned long last;
    const uint8_t *ram=som_field_ram();
    if(!ram||map!=som_word(ram+0xDC)||frame_number<=last||frame_number-last>2u){
        memset(live,0,sizeof(live));
        map=ram?som_word(ram+0xDC):0x10000u;
        for(unsigned i=0;i<SOM_BUN_BOOMS;i++)if(bunshin_booms[i].smoke==2)bunshin_booms[i].start=0;
    }
    last=frame_number;
    if(!ram)return;
    for(unsigned i=0;i<6;i++){
        const uint8_t *o=ram+0xE000u+0x200u*i;
        unsigned h=som_word(o+0x182);
        int active=o[0]==1u&&(i<3u||o[0x180]<0x80u);
        if(active&&live[i]&&id[i]==o[0x180]&&hp[i]>h){
            som_bun_boom(bunshin_booms,(int)som_word(o+2),(int)som_word(o+4),2,frame_number);
            som_cam_impact(&camera,hp[i]-h,som_word(o+0x184));    /* the camera feels the hit */
        }
        hp[i]=(uint16_t)h;id[i]=o[0x180];live[i]=(uint8_t)(active&&h>0);
    }
}
static unsigned combo_cam_level;      /* the combo level the camera last pushed in for */
static void som_combo_frame(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    const uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return;
    const int field=ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    if(!field||som_manual_disciplines||disciplines.open){
        som_combo_clear();return;
    }
    for(unsigned i=0;i<3;i++){
        const uint8_t *e=ram+0xE600u+0x200u*i;
        const unsigned hp=(unsigned)e[0x182]|((unsigned)e[0x183]<<8);
        const int live=e[0]==1&&e[0x180]<0x80;
        const unsigned mixes_before=combo.mixes;
        if(combo.pending&&live&&combo_live[i]&&(int)i!=familiar.slot&&
           combo_ids[i]==e[0x180]&&hp<combo_hp[i]&&som_combo_on_hit(&combo,frame_number)){
            last_attack_frame=frame_number;
            const unsigned weapon=ram[0xE1E4],sel=disciplines.selected;
            som_xp_give(sel==SOM_DISC_NINJUTSU&&weapon==0u?SOM_DISC_NINJUTSU:   /* Taijutsu */
                        som_xp_weapon_discipline(weapon,sel,
                            sel<SOM_DISCIPLINE_COUNT?som_disc_weapons[sel]:NULL),
                        SOM_XP_HIT,e[0x180],SOM_XPK_HIT,"weapon hit");
            som_style_give(e[0x180]);
            som_perk_hit((uint8_t*)ram,pad2_combo_actor<SOM_PARTY_MEMBERS?pad2_combo_actor:
                         som_pad1_member_in(ram),i,combo_hp[i]-hp,hp);
            if(sel==SOM_DISC_ROGUE&&frame_number<backstab_until){          /* Backstab */
                uint8_t *m=(uint8_t*)ram+0xE600u+0x200u*i;
                const unsigned bonus=12u+2u*disciplines.level[SOM_DISC_ROGUE];
                const unsigned pending=m[0x1F1]+bonus;
                m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
                backstab_until=0;
                som_overlay_say(&overlay,"^Backstab!",SOM_MESSAGE_FRAMES/3u);
                fprintf(stderr,"[som-ai] BACKSTAB: +%u on monster %u\n",bonus,i);
            }
            if(sel==SOM_DISC_MARTIAL&&combo.hits&&combo.hits%3u==0u){   /* Rising Dragon */
                uint8_t *m=(uint8_t*)ram+0xE600u+0x200u*i;
                const unsigned bonus=8u+disciplines.level[SOM_DISC_MARTIAL];
                const unsigned pending=m[0x1F1]+bonus;
                m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
                som_overlay_say(&overlay,"^Rising Dragon!",SOM_MESSAGE_FRAMES/3u);
                fprintf(stderr,"[som-ai] RISING DRAGON: hit %u, +%u on monster %u\n",
                        combo.hits,bonus,i);
            }
            if(combo.mixes!=mixes_before)
                som_xp_give(SOM_DISC_FLOW,SOM_XP_FLOW,e[0x180],SOM_XPK_FLOW,"weapon switch hit");
            if(som_combo_effective_level()){
                if(som_combo_effective_level()>combo_cam_level)som_cam_combo(&camera,e);   /* push in */
                combo_cam_level=som_combo_effective_level();
                fprintf(stderr,"[som-ai] COMBO %u hits, %u mixes: level %u ready\n",
                        combo.hits,combo.mixes,som_combo_effective_level());
            }
        }
        if(!som_combo_effective_level())combo_cam_level=0;
        if(xp_spell_slot==(int)i&&live&&e[0x180]==xp_spell_species&&hp<xp_spell_hp){
            som_xp_give(som_xp_spell_discipline(disciplines.selected),SOM_XP_SPELL,
                        e[0x180],SOM_XPK_SPELL,"spell hit");
            xp_spell_slot=-1;
        }
        combo_hp[i]=(uint16_t)hp;combo_ids[i]=e[0x180];combo_live[i]=(uint8_t)live;
    }
    if(xp_spell_slot>=0&&frame_number-xp_spell_frame>SOM_XP_SPELL_WINDOW)xp_spell_slot=-1;
    som_combo_tick(&combo,frame_number,combo_input_held);
}
static int som_perk_of(unsigned who,unsigned effect){
    return som_perk_value_for(effect,&disciplines,who,perks_enabled);
}
/* The acting hero's passive (his or her own moves). */
static int som_perk(unsigned effect){return som_perk_of(som_actor,effect);}
static void som_monster_hit(unsigned slot){
    if(slot>2u)return;
    monster_hit_frame[slot]=frame_number;monster_hit_who[slot]=som_actor;
}
/* Extra damage from Coup de Grace (the monster still reels from a hit) and
 * Last Resort (hero below a quarter of max HP), as a share of `damage`. */
static unsigned som_perk_bonus(unsigned who,unsigned slot,unsigned damage,const char *what){
    if(slot>2u||who>=SOM_PARTY_MEMBERS||!damage||!backend_retro_get_memory_data)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return 0;
    int pct=0;
    const char *names="";
    if(monster_hit_frame[slot]&&frame_number-monster_hit_frame[slot]<=SOM_REEL_FRAMES){
        const int coup=som_perk_of(who,SOM_EFFECT_REELING_BONUS);
        if(coup){pct+=coup;names="Coup de Grace";}
    }
    const unsigned hp=som_word(ram+0xE182u+0x200u*who),max=som_word(ram+0xE184u+0x200u*who);
    if(max&&hp*4u<max){
        const int last=som_perk_of(who,SOM_EFFECT_LOW_HP_BONUS);
        if(last){pct+=last;names=*names?"Coup de Grace + Last Resort":"Last Resort";}
    }
    const unsigned bonus=damage*(unsigned)pct/100u;
    if(bonus)fprintf(stderr,"[som-ai] PERK %s %s: +%u on the %s (monster %u)\n",som_party_names[who],names,bonus,what,slot);
    return bonus;
}
/* Balance, measured 2026-11-25 (B only, level 10): the share of a weapon
 * hit's damage these classes deal on top. */
static unsigned som_class_boost(unsigned cls){
    switch(cls){
    case SOM_DISC_MARTIAL:return 130u;
    case SOM_DISC_ARCHERY:return 35u;
    case SOM_DISC_ARTIFICER:return 60u;
    default:return 0u;
    }
}
/* After a hero hit lowered monster `slot` by `drop` to `hp_after`. */
static void som_perk_hit(uint8_t *ram,unsigned who,unsigned slot,unsigned drop,unsigned hp_after){
    if(!ram||slot>2u)return;
    /* Bonus damage we added earlier lands as a drop too: it is not a new hit
     * to earn a bonus on (it snowballed, 2026-11-25). */
    if(frame_number-perk_owed_at[slot]>90ul)perk_owed[slot]=0;
    const unsigned ours=perk_owed[slot]<drop?perk_owed[slot]:drop;
    perk_owed[slot]-=ours;drop-=ours;
    if(drop){perk_last_hit_damage=drop;perk_slot_drop[slot]=drop;perk_gen_frame[slot]=0;
             perk_rt_hit_frame[slot]=frame_number;perk_rt_hit_who[slot]=who;perk_rt_last_drop=drop;}
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    if(hp_after){
        const unsigned hit_cls=som_disc_member_class(&disciplines,who);
        unsigned bonus=som_perk_bonus(who,slot,drop,"hit")+drop*som_class_boost(hit_cls)/100u;
        if(hit_cls==SOM_DISC_HUNTER){
            const uint8_t *o=ram+0xE000u+0x200u*who;
            if(drop&&o[0x1E4]==6u&&som_undead(m[0x180])){          /* the holy cross */
                bonus+=drop/2u;
                fprintf(stderr,"[som-ai] CROSS burns the undead: +%u\n",drop/2u);
            }
            /* Execution: a finisher on a monster under a fifth of its HP. */
            if(o[0x01C]==0x80u&&som_monk_in_string(who)&&som_finisher_now()&&m[0x180]<0x57u&&
               hp_after*5u<som_word(m+0x184)){
                bonus=hp_after;
                fprintf(stderr,"[som-ai] EXECUTION monster %u\n",slot);
                if(!gambits.no_whack)som_cam_whack(&camera,m);
            }
        }
        /* The game's pending damage is one byte: only what fits is owed. */
        if(bonus)(void)som_perk_owe(m,slot,bonus);
    }
    monster_hit_frame[slot]=frame_number;monster_hit_who[slot]=who;
    som_judged_hit(ram,who,slot);
    /* Fuma: a Ninja's Fuma Shuriken hit calls the shadow clone. The small
     * Shuriken and the Volley never do (player, 2026-11-27: "regular
     * shuriken has no fuma shuriken bunshin attack"); their bolt damage
     * also lands as an HP drop here, so the GEAR choice decides. */
    if(drop&&who<SOM_PARTY_MEMBERS&&!fuma.active&&ram[0xE000u+0x200u*who+0x1E4u]==6u&&
       gear_throw[SOM_DISC_NINJUTSU]==1u&&
       som_disc_member_class(&disciplines,who)==SOM_DISC_NINJUTSU)
        som_fuma_start(ram,slot,drop,who);
    if(drop)som_perk_rt_emit(ram,who,(int)slot,SOM_PEV_ATTACK_HIT,drop,0u);
}
/* The guard is up: the AI's block action, or physical R2. */
static int som_guarding(void){
    return (armed&&!cancelled&&!completed&&active_action==SOM_ACT_BLOCK&&
            frame_number>=start_frame&&frame_number-start_frame<action_frames)||
           (!ring_ai_enabled&&(last_physical_buttons&(1u<<RETRO_DEVICE_ID_JOYPAD_R2)));
}
/* R2 also holds the game's own R on the player's pad: its block pose, and
 * its block. What still gets through is halved here. Guard stays on the
 * controller's actor; the native shoulder input can
 * change poses on other party members, so guard is handled without it. */
static unsigned guard_who,guard_hp,guard_map;
/* A guarded hit is logged (a bubble in debug). */
static void som_guard_note(unsigned player,unsigned lost,unsigned back){
    som_arsenal_guard(player==1u?guard_who:pad2_actor);
    if(!overlay.frames_left)som_overlay_say(&overlay,"^Block!",SOM_MESSAGE_FRAMES/6u);
    fprintf(stderr,"[som-ai] GUARD player %u: hit %u -> %u\n",player,lost,lost-back);
}
static void som_guard_begin(void){
    guard_hp=0;
    if(!som_guarding()||som_manual_disciplines||menu_hold_until_release)return;
    const uint8_t *ram=som_field_ram();
    if(!ram)return;
    guard_who=som_pad1_member_in(ram);
    const uint8_t *hero=ram+0xE000u+0x200u*guard_who;
    if(hero[0]!=1)return;
    guard_map=som_word(ram+0xDC);
    guard_hp=som_word(hero+0x182);
}
static void som_guard_finish(void){
    if(!guard_hp||!som_guarding())return;
    uint8_t *ram=som_field_ram();
    if(!ram||som_word(ram+0xDC)!=guard_map||som_pad1_member_in(ram)!=guard_who)return;
    uint8_t *hero=ram+0xE000u+0x200u*guard_who;
    const unsigned hp=som_word(hero+0x182);
    if(hero[0]==1&&hp&&hp<guard_hp){
        som_put_word(hero+0x182,(uint16_t)(hp+(guard_hp-hp+1u)/2u));
        som_guard_note(1u,guard_hp-hp,(guard_hp-hp+1u)/2u);
    }
}
static int som_guard_up(const uint8_t *ram,unsigned who){
    if(som_pad1_member_in(ram)==who&&som_guarding())return 1;
    return pad2_actor==who&&som_pad2_member(ram)==who&&pad2_guard_hp!=0;
}
/* After each frame, per hero: Uncanny Dodge (the first hit of a fight is
 * cut), the class parries and Tiger Drop (a hit landing on the guard is
 * countered). */
static void som_perks_hero(uint8_t *ram,unsigned who){
    uint8_t *hero=ram+0xE000u+0x200u*who;
    const unsigned hp=som_word(hero+0x182),max=som_word(hero+0x184),prev=perk_hero_hp_prev[who];
    if(hero[0]!=1||!max){perk_hero_hp_prev[who]=0;return;}
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    const int hurt=prev&&hp&&hp<prev&&!(evade_active&&som_actor==who);
    unsigned now_hp=hp;
    if(hurt&&!perk_first_hit_used[who]){
        perk_first_hit_used[who]=1;
        const int pct=som_perk_of(who,SOM_EFFECT_FIRST_HIT_CUT);
        const unsigned back=(prev-hp)*(unsigned)pct/100u;
        if(back){
            now_hp=hp+back>max?max:hp+back;
            som_put_word(hero+0x182,(uint16_t)now_hp);
            fprintf(stderr,"[som-ai] PERK %s Uncanny Dodge: first hit of the fight %u -> %u\n",
                    som_party_names[who],prev-hp,prev-hp-back);
        }
    }
    if(som_psi_mirror_hero(ram,who)&&hurt){som_put_word(hero+0x182,(uint16_t)prev);now_hp=prev;}
    const int guarding=som_guard_up(ram,who);
    if(guarding&&!perk_rt_guarding[who])perk_rt_guard_rise[who]=frame_number;
    perk_rt_guarding[who]=(uint8_t)guarding;
    if(hurt&&now_hp<prev){
        const int foe=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X*2,SOM_BUN_HERO_TOUCH_Y*2,familiar.slot);
        if(guarding){
            som_perk_rt_emit(ram,who,foe,SOM_PEV_BLOCK,prev-now_hp,0u);
            /* a just guard: raised at most 12 frames before the blow */
            if(frame_number-perk_rt_guard_rise[who]<=12ul)
                som_perk_rt_emit(ram,who,foe,SOM_PEV_PERFECT_BLOCK,prev-now_hp,0u);
        }
        som_perk_rt_emit(ram,who,foe,SOM_PEV_DAMAGE_POST,prev-now_hp,0u);
        now_hp=som_word(hero+0x182);      /* a shield may have given some back */
    }
    const unsigned cls=som_disc_member_class(&disciplines,who);
    const int samurai=cls==SOM_DISC_BUSHIDO,monk=cls==SOM_DISC_MARTIAL;
    /* Bullet time: a blow landing on the guard of a Monk, Samurai or Ninja,
     * by luck: 6 %, 20 % under half HP, 40 % under a quarter. */
    if((samurai||monk||cls==SOM_DISC_NINJUTSU)&&guarding&&!bullet_frames&&frame_number>=bullet_ready&&
       (hero[0x059]||hero[0x1F1]||hero[0x1F2])){
        const unsigned chance=hp*4u<max?40u:hp*2u<max?20u:6u;
        if(class_roll()<chance){
            bullet_frames=SOM_BULLET_FRAMES;bullet_ready=frame_number+SOM_BULLET_COOLDOWN;
            som_cam_bullet(&camera,SOM_BULLET_FRAMES/2u);
            som_overlay_say(&overlay,"^Bullet Time",SOM_MESSAGE_FRAMES/2u);
            fprintf(stderr,"[som-ai] BULLET TIME: %s blocked at %u/%u HP (chance %u%%)\n",
                    som_party_names[who],hp,max,chance);
        }
    }
    if((samurai||monk)&&guarding&&frame_number>=(samurai?iai_ready:palm_ready)&&
       (hero[0x059]||hero[0x1F1]||hero[0x1F2])){
        const int foe=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X*2,SOM_BUN_HERO_TOUCH_Y*2,
                                      familiar.slot);
        if(foe>=0){
            uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)foe;
            const unsigned damage=samurai?20u+2u*disciplines.level[SOM_DISC_BUSHIDO]:
                                          14u+2u*disciplines.level[SOM_DISC_MARTIAL];
            const unsigned pending=m[0x1F1]+damage;
            m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
            hero[0x059]=0;hero[0x1F1]=hero[0x1F2]=0;     /* the hit is parried */
            if(hurt){som_put_word(hero+0x182,(uint16_t)prev);now_hp=prev;}
            monster_hit_frame[foe]=frame_number;monster_hit_who[foe]=who;
            if(samurai)iai_ready=frame_number+SOM_IAI_COOLDOWN_FRAMES;
            else palm_ready=frame_number+SOM_PALM_COOLDOWN;
            som_bun_boom(bunshin_booms,(int)som_bun_u16(m+2),(int)som_bun_u16(m+4),1,frame_number);
            som_overlay_say(&overlay,samurai?"^Iai counter!":"^Counter palm!",SOM_MESSAGE_FRAMES/3u);
            fprintf(stderr,"[som-ai] %s %s: parried, hit monster %d for %u\n",som_party_names[who],
                    samurai?"IAI COUNTER":"COUNTER PALM",foe,damage);
            som_perk_rt_emit(ram,who,foe,SOM_PEV_COUNTER,damage,0u);
            som_cam_counter(&camera,m);                       /* crash zoom */
        }
    }
    const int counter=som_perk_of(who,SOM_EFFECT_GUARD_COUNTER);
    if(counter&&guarding&&frame_number>=tiger_ready&&
       (hurt||hero[0x059]||hero[0x1F1]||hero[0x1F2])){
        const int foe=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X*2,SOM_BUN_HERO_TOUCH_Y*2,
                                      familiar.slot);
        if(foe>=0){
            uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)foe;
            unsigned damage=perk_last_hit_damage*(2u+2u*(unsigned)counter)/2u;
            damage+=som_perk_bonus(who,(unsigned)foe,damage,"Tiger Drop");
            const unsigned pending=m[0x1F1]+damage;
            m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
            monster_hit_frame[foe]=frame_number;monster_hit_who[foe]=who;
            tiger_ready=frame_number+SOM_TIGER_COOLDOWN;
            som_overlay_say(&overlay,"^Tiger Drop!",SOM_MESSAGE_FRAMES/3u);
            fprintf(stderr,"[som-ai] PERK %s Tiger Drop: guarded hit countered for %u on monster %d\n",
                    som_party_names[who],damage,foe);
            som_perk_rt_emit(ram,who,foe,SOM_PEV_COUNTER,damage,0u);
        }
    }
    perk_hero_hp_prev[who]=now_hp;
}
/* Hits the combo watcher does not see: a hero swinging near a monster that
 * lost HP. One credit per swing, so a bonus cannot feed itself. */
static void som_perks_swings(uint8_t *ram){
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
        if(!(ram[0xE01Cu+0x200u*who]&0xA0u))perk_swing_done[who]=0;
    for(unsigned slot=0;slot<3u;slot++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        const unsigned hp=som_word(m+0x182),before=perk_enemy_hp[slot];
        const int same=m[0x180]==perk_enemy_id[slot];
        perk_enemy_hp[slot]=(uint16_t)hp;perk_enemy_id[slot]=m[0x180];
        if(!same||hp>=before||(int)slot==familiar.slot||m[0]!=1||m[0x180]>=0x80u||
           monster_hit_frame[slot]==frame_number)continue;
        int best=-1;long best_d=0;
        for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
            const uint8_t *o=ram+0xE000u+0x200u*who;
            if(o[0]!=1||!(o[0x1C]&0xA0u)||perk_swing_done[who])continue;
            const long d=labs((long)som_bun_u16(m+2)-(long)som_bun_u16(o+2))+
                         labs((long)som_bun_u16(m+4)-(long)som_bun_u16(o+4));
            if(d>(som_weapon_long_range(o[0x1E4])?160:64))continue;
            if(best<0||d<best_d){best=(int)who;best_d=d;}
        }
        if(best<=0||som_pad1_member_in(ram)==(unsigned)best){   /* the lead: combo watcher */
            /* ... unless it was a string move the watcher does not see: the
             * nearest swinging hero, every HP drop (owed damage aside), goes
             * to the perk runtime only; the class passives stay as they were */
            int lead=-1;long lead_d=0;
            for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
                const uint8_t *o=ram+0xE000u+0x200u*who;
                if(o[0]!=1||!(o[0x1C]&0xA0u))continue;
                const long d=labs((long)som_bun_u16(m+2)-(long)som_bun_u16(o+2))+
                             labs((long)som_bun_u16(m+4)-(long)som_bun_u16(o+4));
                if(d>(som_weapon_long_range(o[0x1E4])?160:64))continue;
                if(lead<0||d<lead_d){lead=(int)who;lead_d=d;}
            }
            if(lead>=0&&(lead==0||som_pad1_member_in(ram)==(unsigned)lead))
                som_perk_rt_credit(ram,(unsigned)lead,slot,before-hp);
            continue;
        }
        perk_swing_done[best]=1;
        som_perk_hit(ram,(unsigned)best,slot,before-hp,hp);
    }
}
static void som_perks_frame(uint8_t *ram){
    if(!ram||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){
        memset(perk_hero_hp_prev,0,sizeof(perk_hero_hp_prev));return;
    }
    int near=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]==1&&som_bun_toucher(ram,(int)som_bun_u16(o+2),(int)som_bun_u16(o+4),
                                    SOM_FIGHT_NEAR_PX,SOM_FIGHT_NEAR_PX,familiar.slot)>=0)near=1;
    }
    if(near)perk_quiet=0;
    else if(perk_quiet<SOM_FIGHT_QUIET_FRAMES)perk_quiet++;
    som_energy_fight=perk_quiet<SOM_FIGHT_QUIET_FRAMES;
    if(perk_quiet>=SOM_FIGHT_QUIET_FRAMES)                 /* the fight is over: pick them up */
        for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++)if(javelins_thrown[w]){
            const unsigned back=javelins_thrown[w];
            const unsigned now=ammo_javelins[w]+back>SOM_AMMO_JAVELINS?SOM_AMMO_JAVELINS:ammo_javelins[w]+back;
            fprintf(stderr,"[som-ai] JAVELIN %s: %u gathered, %u carried\n",som_party_names[w],back,now);
            if(w==som_pad1_member_in(ram)){
                char text[32];snprintf(text,sizeof(text),"^%u javelins gathered",back);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/4u);
            }
            ammo_javelins[w]=(uint8_t)now;javelins_thrown[w]=0;
        }
    if(perk_quiet>=SOM_FIGHT_QUIET_FRAMES)
        for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++)if(shuriken_thrown[w]){
            const unsigned back=shuriken_thrown[w];
            const unsigned now=shuriken_pouch[w]+back>SOM_POUCH?SOM_POUCH:shuriken_pouch[w]+back;
            fprintf(stderr,"[som-ai] SHURIKEN %s: %u gathered, %u in the pouch\n",som_party_names[w],back,now);
            if(w==som_pad1_member_in(ram)&&som_disc_member_class(&disciplines,w)==SOM_DISC_NINJUTSU){
                char text[32];snprintf(text,sizeof(text),"^%u shuriken gathered",back);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/4u);
            }
            shuriken_pouch[w]=(uint8_t)now;shuriken_thrown[w]=0;
        }
    if(perk_quiet>=SOM_FIGHT_QUIET_FRAMES){                         /* a new fight */
        if(perk_first_hit_used[0]|perk_first_hit_used[1]|perk_first_hit_used[2]|
           perk_rt.hero[0].hit_this_fight|perk_rt.hero[1].hit_this_fight|perk_rt.hero[2].hit_this_fight|
           perk_rt.hero[0].hurt_this_fight|perk_rt.hero[1].hurt_this_fight|perk_rt.hero[2].hurt_this_fight)
            for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++){
                SomPerkEv ev;memset(&ev,0,sizeof(ev));
                ev.type=SOM_PEV_COMBAT_END;ev.who=(uint8_t)w;ev.slot=-1;ev.frame=(uint32_t)frame_number;
                som_prt_emit(&perk_rt,&ev);
            }
        memset(perk_first_hit_used,0,sizeof(perk_first_hit_used));
    }
    som_perks_swings(ram);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_perks_hero(ram,who);
    som_perk_rt_frame(ram);
    /* Battle Rhythm: a monster a hero hit that dies within
     * SOM_KILL_CREDIT_FRAMES heals that hero. */
    for(unsigned slot=0;slot<3u;slot++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        const int live=som_bun_monster_alive(m)&&som_word(m+0x182)>0;
        if(perk_monster_live[slot]&&!live&&(int)slot!=familiar.slot&&monster_hit_frame[slot]&&
           frame_number-monster_hit_frame[slot]<=SOM_KILL_CREDIT_FRAMES){
            const unsigned who=monster_hit_who[slot]%SOM_PARTY_MEMBERS;
            uint8_t *hero=ram+0xE000u+0x200u*who;
            const unsigned heal=hero[0]==1&&som_word(hero+0x182)?
                som_word(hero+0x184)*(unsigned)som_perk_of(who,SOM_EFFECT_KILL_HEAL)/100u:0u;
            if(heal){
                som_put_word(hero+0x1F3,(uint16_t)(som_word(hero+0x1F3)+heal));
                fprintf(stderr,"[som-ai] PERK %s Battle Rhythm: kill heals %u HP\n",som_party_names[who],heal);
            }
            if(som_disc_member_class(&disciplines,who)==SOM_DISC_BUSHIDO&&frame_number<iai_ready){
                iai_ready=frame_number;                    /* Zanshin */
                som_overlay_say(&overlay,"^Zanshin|Iaijutsu ready",SOM_MESSAGE_FRAMES/3u);
                fprintf(stderr,"[som-ai] ZANSHIN: kill readies Iaijutsu\n");
            }
            monster_hit_frame[slot]=0;
        }
        if(perk_monster_live[slot]&&!live&&(int)slot!=familiar.slot){
            last_kill_frame=frame_number;last_kill_species=perk_monster_species[slot];
        }
        if(live)perk_monster_species[slot]=m[0x180];
        perk_monster_live[slot]=(uint8_t)live;
    }
}
static unsigned som_combo_effective_level(void){
    const unsigned base=som_combo_level(&combo);
    if(!base)return 0;                          /* perks never start a chain */
    return som_combo_level_with(&combo,SOM_COMBO_MIX_MAX+(unsigned)som_perk(SOM_EFFECT_FLOW_MIX),
                                (unsigned)som_perk(SOM_EFFECT_FINISHER_LEVEL));
}
/* Network player 2 (src/som_net_pad.h): pad 2 from a Tailscale device. */
static SomNetPad net_pad={-1,0,0,0,0,0,0};
static int net_pad_was_active;
static uint64_t som_now_ms(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000u+(uint64_t)t.tv_nsec/1000000u;
}
static void som_net_pad_frame(void){
    if(net_pad.fd<0)return;
    const uint64_t now=som_now_ms();
    som_net_pad_poll(&net_pad,now);
    const int active=som_net_pad_active(&net_pad,now);
    if(net_pad.joined){
        net_pad.joined=0;
        struct in_addr a;a.s_addr=htonl(net_pad.owner_ip);
        char text[64];snprintf(text,sizeof(text),"Player 2 joined|%s",inet_ntoa(a));
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] NETPAD player 2 joined from %s\n",inet_ntoa(a));
    }else if(net_pad_was_active&&!active){
        som_overlay_say(&overlay,"Player 2 left",SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] NETPAD player 2 left\n");
    }
    net_pad_was_active=active;
}
/* Field combat translates X/Y before the game sees the pad. Reserve
 * native ring input for the synthetic Y pulse generated by Start. */
static inline uint16_t som_manual_pad_hidden(uint16_t raw){
    const uint16_t hidden=(1u<<RETRO_DEVICE_ID_JOYPAD_R)|(1u<<RETRO_DEVICE_ID_JOYPAD_R2)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_L3)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_X)|(1u<<RETRO_DEVICE_ID_JOYPAD_Y);
    const uint16_t l2_chord=(1u<<RETRO_DEVICE_ID_JOYPAD_B)|(1u<<RETRO_DEVICE_ID_JOYPAD_Y)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R);
    return (uint16_t)(hidden|((raw&l2_chord)?1u<<RETRO_DEVICE_ID_JOYPAD_L2:0u));
}
/* The game unbinds pad 1 when its hero dies or it presses Start. While only
 * pad 2 is bound, the two ports swap roles on both sides of the proxy: pad 2
 * drives everything pad 1 does (moves, evades, menus, AI) and the result goes
 * to the game's port 2. Pad 1's Start still joins, which swaps back. */
static int lead_swapped;
static retro_input_state_t frontend_state;
static SomPads pads;
static int pads_on=-1;                 /* -1 unknown; only inside the real RetroArch */
static unsigned long pads_frames;
static int16_t som_pad_port(unsigned port,unsigned device,unsigned index,unsigned id){
    if(pads_on>0&&pads.seen&&port<2u&&index==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD){
        const uint16_t b=som_pads_buttons(&pads,port);
        return id==RETRO_DEVICE_ID_JOYPAD_MASK?(int16_t)b:(id<16u&&(b&(1u<<id))?1:0);
    }
    return frontend_state(port,device,index,id);
}
static void som_quick_frame(uint8_t *ram);
/* Left analogue stick directions (SOM_STICK_*) of player port 0 or 1: the
 * kernel pads on the Link (som_pads.h), else the frontend's analogue axes. */
#define SOM_STICK_AXIS 16384
static uint8_t som_left_stick(unsigned port){
    if(lead_swapped&&port<2u)port=1u-port;
    if(pads_on>0&&pads.seen&&port<2u)return som_pads_stick(&pads,port);
    if(!frontend_state)return 0;
    const int x=frontend_state(port,RETRO_DEVICE_ANALOG,RETRO_DEVICE_INDEX_ANALOG_LEFT,RETRO_DEVICE_ID_ANALOG_X);
    const int y=frontend_state(port,RETRO_DEVICE_ANALOG,RETRO_DEVICE_INDEX_ANALOG_LEFT,RETRO_DEVICE_ID_ANALOG_Y);
    return (uint8_t)((y<=-SOM_STICK_AXIS?SOM_STICK_UP:y>=SOM_STICK_AXIS?SOM_STICK_DOWN:0u)|
                     (x<=-SOM_STICK_AXIS?SOM_STICK_LEFT:x>=SOM_STICK_AXIS?SOM_STICK_RIGHT:0u));
}
static void som_pads_frame(void){
    if(pads_on<0){
        char exe[256];
        const ssize_t n=readlink("/proc/self/exe",exe,sizeof(exe)-1u);
        exe[n>0?n:0]=0;
        const char *base=strrchr(exe,'/');
        pads_on=base&&!strncmp(base+1,"retroarch",9u);
        som_pads_init(&pads);
    }
    if(!pads_on)return;
    if(som_pads_poll(&pads,pads_frames++)){
        fprintf(stderr,"[som-ai] PADS Select+Start held: quitting\n");
        raise(SIGTERM);                /* RetroArch's clean exit, with auto-save */
    }
}
static int16_t som_lead_state(unsigned port,unsigned device,unsigned index,unsigned id){
    if(!frontend_state)return 0;
    if(lead_swapped&&port<2u){
        port=1u-port;
        if(port==1u&&index==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&
           net_pad.fd>=0&&som_net_pad_active(&net_pad,som_now_ms())){
            const uint16_t remote=som_net_pad_buttons(&net_pad,som_now_ms());
            return id==RETRO_DEVICE_ID_JOYPAD_MASK?(int16_t)remote:
                (id<16u&&(remote&(1u<<id))?1:0);
        }
    }
    return som_pad_port(port,device,index,id);
}
static uint16_t som_pad2_buttons(void){
    if(!lead_swapped&&net_pad.fd>=0&&som_net_pad_active(&net_pad,som_now_ms()))
        return som_net_pad_buttons(&net_pad,som_now_ms());
    uint16_t buttons=0;
    for(unsigned key=0;physical_state&&key<16u;key++)
        if(physical_state(1,RETRO_DEVICE_JOYPAD,0,key))buttons|=(uint16_t)(1u<<key);
    return buttons;
}

static unsigned som_pad2_member(const uint8_t *ram){
    if(!ram)return SOM_PARTY_MEMBERS;
    if(!(ram[0xD9]&7u))return SOM_PARTY_MEMBERS;   /* pad 2 leads instead */
    const unsigned binding=(ram[0xDA]&7u)&~(ram[0xD9]&7u);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
        if(binding==(1u<<who)&&ram[0xE000u+0x200u*who]==1u)return who;
    return SOM_PARTY_MEMBERS;
}

/* Keep Player 2's X cycle within spells the direct cast path can target. */
static int som_cast_target_kind(const uint8_t *row){
    if(!row)return -1;
    const unsigned kind=row[8]&~0x50u;
    return kind==0x81u||kind==0x01u||row[8]==0u?(int)kind:-1;
}

static unsigned som_pad2_spell_index(unsigned cls,unsigned start){
    const unsigned count=som_class_spell_count(cls);
    for(unsigned i=0;i<count;i++){
        const unsigned index=(start+i)%count,spell=som_class_spell(cls,index);
        if(som_cast_target_kind(som_rom_at(0xD02AD0u+64u*spell,16u))>=0)return index;
    }
    return start;
}

/* Player 2's string runs as her: the acting hero is hers for the call, so
 * a move's hop or jutsu is hers too, and stays hers while that plays. */
static void som_pad2_string(uint8_t *ram,unsigned who,uint16_t dirs,int press){
    const unsigned keep=som_actor;
    const int lent=!som_actor_busy();
    if(lent)som_actor=who;
    p2_context=1;
    if(press)som_monk_chain_press(ram,who,dirs);
    else som_monk_chain_frame(ram);
    p2_context=0;
    if(lent&&!som_actor_busy())som_actor=keep;
}
/* The AI plays player 2 (AI menu, "Player 2 AI"): pad 2's buttons come from
 * som_ai_player2.h. It joins with Start like a player, follows the lead,
 * fights what is close with the class's own B, and steps out when it is
 * stuck far away, so the game walks the hero back. A press on the real
 * pad 2 while the player plays takes over for good (the switch goes off). */
#define SOM_P2AI_REACH 170
static unsigned long p2ai_next_start,p2ai_next_b;
static unsigned p2ai_start_left,p2ai_stuck;
static int p2ai_leaving,p2ai_x,p2ai_y;
static void som_p2ai_switched(void){
    som_gambit_write(p2_ai_file,gambits.player2?"1":"0");
    p2ai_leaving=!gambits.player2;p2ai_start_left=0;p2ai_next_start=frame_number+30ul;
    som_overlay_say(&overlay,gambits.player2?"Player 2 AI on":"Player 2 AI off",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] PLAYER 2 AI %s\n",gambits.player2?"on":"off");
}
static void som_p2ai_press_start(unsigned long wait){
    p2ai_start_left=4u;p2ai_next_start=frame_number+wait;
}
static uint16_t som_p2ai_buttons(const uint8_t *ram){
    const uint16_t start=1u<<RETRO_DEVICE_ID_JOYPAD_START;
    if((!gambits.player2&&!p2ai_leaving&&!p2ai_start_left)||!ram||lead_swapped||som_manual_disciplines||
       menu_hold_until_release||!(ram[0xD9]&7u)||(net_pad.fd>=0&&som_net_pad_active(&net_pad,som_now_ms()))){
        p2ai_start_left=0;return 0;
    }
    if(p2ai_start_left){p2ai_start_left--;return start;}
    const unsigned who=som_pad2_member(ram);
    if(p2ai_leaving){
        p2ai_leaving=0;
        if(who<SOM_PARTY_MEMBERS)som_p2ai_press_start(60ul);
        return 0;
    }
    if(who>=SOM_PARTY_MEMBERS){
        unsigned others=0;
        const unsigned lead=som_pad1_member_in(ram);
        for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++)
            others+=i!=lead&&ram[0xE000u+0x200u*i]==1u&&som_word(ram+0xE182u+0x200u*i);
        if(others&&frame_number>=p2ai_next_start)som_p2ai_press_start(240ul);
        p2ai_stuck=0;
        return 0;
    }
    const uint8_t *me=ram+0xE000u+0x200u*who,*lead=ram+0xE000u+0x200u*som_pad1_member_in(ram);
    SomAiObservation o;memset(&o,0,sizeof(o));
    o.verified_state=o.in_game=o.partner_controllable=1;
    o.partner_alive=som_word(me+0x182)!=0;
    o.partner_x=som_word(me+2);o.partner_y=som_word(me+4);
    o.leader_x=som_word(lead+2);o.leader_y=som_word(lead+4);
    long best=SOM_P2AI_REACH;
    for(unsigned i=0;i<3u;i++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
        if((int)i==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182))continue;
        const long d=labs((long)som_word(m+2)-o.leader_x)+labs((long)som_word(m+4)-o.leader_y);
        if(d<best){best=d;o.enemy_valid=1;o.enemy_x=som_word(m+2);o.enemy_y=som_word(m+4);}
    }
    o.can_attack=!me[0x1ED]&&!me[0x01C];
    SomAiStrategy plan=som_ai_default_strategy();
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(cls<SOM_DISCIPLINE_COUNT&&(som_disc_caster(cls)||cls==SOM_DISC_ARCHERY))plan.attack_radius=80;
    uint16_t out=som_ai_decide(o,plan).buttons;
    if(out&SOM_PAD_B){                   /* separate presses, not a hold */
        if(frame_number>=p2ai_next_b)p2ai_next_b=frame_number+30ul;
        if(p2ai_next_b-frame_number<=27ul)out&=(uint16_t)~SOM_PAD_B;
    }
    const long far=labs((long)(o.leader_x-o.partner_x))+labs((long)(o.leader_y-o.partner_y));
    const int moved=o.partner_x!=p2ai_x||o.partner_y!=p2ai_y;
    p2ai_x=o.partner_x;p2ai_y=o.partner_y;
    p2ai_stuck=far>90&&!moved?p2ai_stuck+1u:0u;
    if(p2ai_stuck>=120u){
        p2ai_stuck=0;som_p2ai_press_start(360ul);
        fprintf(stderr,"[som-ai] PLAYER 2 AI stuck: stepping out\n");
        return 0;
    }
    return out;
}
/* What a press in the AI menu did, from the AI's own menu or the ring's page. */
static void som_gambit_result(int result){
    switch(result){
    case SOM_GAMBIT_CREATOR:{
        const unsigned who=som_pad1_member()%SOM_PARTY_MEMBERS;
        act_ai=0;gambits.open=0;gambits.resting=0;som_manual_disciplines=0;disciplines.open=0;
        menu_hold_until_release=1;
        memset(&sprite_creator,0,sizeof(sprite_creator));
        creator_debug=1;creator_debug_who=who;
        fprintf(stderr,"[som-ai] CREATOR debug for %s\n",som_party_names[who]);
        break;
    }
    case SOM_GAMBIT_GENRE_CHANGED:
        som_music_genre_save();
        fprintf(stderr,"[som-ai] MUSIC genre %s (%u)\n",
                som_music_genre_names[gambits.music_genre],gambits.music_genre);
        break;
    case SOM_GAMBIT_CHANGED:
        som_gambit_save();
        {char text[SOM_GAMBIT_COUNT+1],combat[SOM_COMBAT_COUNT+1],
              quest[SOM_QUEST_COUNT+1];
         som_gambit_format(&gambits,text);som_combat_format(&gambits,combat);
         som_quest_format(&gambits,quest);
         fprintf(stderr,"[som-ai] GAMBITS %s COMBAT %s QUEST %s\n",text,combat,quest);}
        break;
    case SOM_GAMBIT_BRAIN_CHANGED:
        som_gambit_save();
        fprintf(stderr,"[som-ai] BRAIN model %s, critic %s\n",
                som_ai_model_names[gambits.ai_model],gambits.critic?"on":"off");
        break;
    case SOM_GAMBIT_TEST_SWITCH:
        som_infinite_mp_changed();
        break;
    case SOM_GAMBIT_DEBUG_CHANGED:
        som_gambit_write(debug_messages_file,gambits.debug_messages?"1":"0");
        som_overlay_say(&overlay,gambits.debug_messages?"AI debug on|bubbles shown":
                        "AI debug off|bubbles hidden",SOM_MESSAGE_FRAMES);
        break;
    case SOM_GAMBIT_P2_CHANGED:som_p2ai_switched();break;
    case SOM_GAMBIT_WHACK_CHANGED:
        if(gambits.no_whack){FILE *off=fopen(whack_off_file,"w");if(off)fclose(off);}
        else unlink(whack_off_file);
        break;
    case SOM_GAMBIT_FIGHT_CHANGED:
        som_gambit_write(fight_file,som_fight_names[gambits.fight_level%SOM_FIGHT_LEVELS]);
        som_fight_set_level(gambits.fight_level);
        {char say[40];snprintf(say,sizeof(say),"Enemy AI|%s",som_fight_level_labels[gambits.fight_level%SOM_FIGHT_LEVELS]);
         som_overlay_say(&overlay,say,SOM_MESSAGE_FRAMES);}
        break;
    case SOM_GAMBIT_EXIT:
        if(act_ai){                        /* from the ring menu: the AI starts */
            act_ai=0;gambits.open=0;gambits.resting=0;
            som_manual_disciplines=0;disciplines.open=0;menu_hold_until_release=1;
            som_handle_command("ai_on");
            break;
        }
        ally_order.until=0;
        ring_ai_enabled=0;unlink(ring_ai_file);
        som_overlay_say(&overlay,"You play|hold L3 1s: AI plays",
                        SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] GAMBIT EXIT: controls back to the player\n");
        break;
    default:break;
    }
}
static void som_pad2_poll(void){
    const uint16_t previous=pad2_raw,human=som_pad2_buttons();
    if(human&&gambits.player2&&!ring_ai_enabled&&!som_manual_disciplines&&!menu_hold_until_release){
        gambits.player2=0;p2ai_start_left=0;
        som_gambit_write(p2_ai_file,"0");
        som_overlay_say(&overlay,"Player 2 takes over",SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] PLAYER 2 AI off: the pad took over\n");
    }
    const uint16_t robot=som_p2ai_buttons(som_field_ram());
    const uint16_t raw=ring_ai_enabled||human?human:robot;
    pad2_raw=raw;pad2_wanted=raw;pad2_pressed=(uint16_t)(raw&~previous);
    pad2_guard_hp=0;pad2_combo_actor=SOM_PARTY_MEMBERS;
    uint8_t *ram=som_field_ram();
    const unsigned who=som_pad2_member(ram);
    if(who!=pad2_actor){pad2_x_tapped=0;pad2_spell_class=SOM_DISCIPLINE_NONE;pad2_actor=who;}
    /* While the AI owns play, Player 2's separate controller can still open
     * and operate the AI menu; never leak those menu presses to the game. */
    /* A Start held while the AI stops must not reach the game afterwards. */
    const uint16_t start=1u<<RETRO_DEVICE_ID_JOYPAD_START;
    if(!(raw&start))pad2_start_block=0;
    if(ring_ai_enabled){pad2_start_block=(raw&start)!=0;pad2_wanted=robot;return;}
    if(pad2_start_block)pad2_wanted&=(uint16_t)~start;
    if(!ram||som_manual_disciplines||menu_hold_until_release)return;
    if(som_town_plain(ram))return;                 /* towns: the game's own pad */
    if(who<SOM_PARTY_MEMBERS&&som_status_locked(ram+0xE000u+0x200u*who))return;

    const uint16_t b=1u<<RETRO_DEVICE_ID_JOYPAD_B,y=1u<<RETRO_DEVICE_ID_JOYPAD_Y;
    const uint16_t x=1u<<RETRO_DEVICE_ID_JOYPAD_X,l2=1u<<RETRO_DEVICE_ID_JOYPAD_L2;
    const uint16_t l1=1u<<RETRO_DEVICE_ID_JOYPAD_L,r1=1u<<RETRO_DEVICE_ID_JOYPAD_R;
    const uint16_t r2=1u<<RETRO_DEVICE_ID_JOYPAD_R2;
    const uint16_t l3=1u<<RETRO_DEVICE_ID_JOYPAD_L3;
    pad2_wanted&=(uint16_t)~(x|y|l2|r1|r2);
    /* Start remains the native join button when no actor is bound. */
    if(who>=SOM_PARTY_MEMBERS)return;
    if(som_nimbus_controls(ram,who,raw,previous)){pad2_wanted=0;return;}
    /* Player 2 has no ring-menu shortcut after joining. The game's own Start
     * (C0BDC5) joins and leaves: it passes through. */
    if((pad2_pressed&start)&&!pad2_start_block)
        fprintf(stderr,"[som-ai] PLAYER 2 START: leaving the party\n");

    const uint8_t *hero=ram+0xE000u+0x200u*who;
    if(raw&r2){
        pad2_guard_hp=som_word(hero+0x182);pad2_guard_map=som_word(ram+0xDC);
        if(!(raw&l2))pad2_wanted|=r1;      /* the game's block pose */
    }
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(cls>=SOM_DISCIPLINE_COUNT&&(!(raw&l2)||(raw&r2)||!(raw&(l1|r1)))){
        /* classless: the game's weapon, block, target and evade */
        const uint16_t a0=1u<<RETRO_DEVICE_ID_JOYPAD_A;
        pad2_wanted&=(uint16_t)~(a0|l1);
        if((pad2_pressed&l1)&&!(raw&(l2|r2))){som_lock_swap(0);som_lock_toggle_for(ram,who);som_lock_swap(0);}
        som_lock_swap(0);
        if(lock_slot>=0&&lock_who==who&&!(raw&l1))som_lock_release("L1 let go");
        som_lock_swap(0);
        if((pad2_pressed&a0)&&!(raw&(l2|r2|l3))&&som_pad2_borrow(who)){
            evade_dir_x=(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
            evade_dir_y=(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
            som_lock_swap(0);som_evade_start(ram);som_lock_swap(0);
            evade_dir_x=evade_dir_y=0;
        }
        return;
    }
    if((raw&l2)&&!(raw&r2)&&(raw&(l1|r1))){
        if(pad2_pressed&(l2|l1|r1))
            som_class_cycle_member(who,(raw&r1)?1:-1);
        pad2_wanted&=(uint16_t)~(l2|l1|r1);
        pad2_x_tapped=0;return;
    }
    const uint16_t p2dirs=(uint16_t)(raw&((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)));
    if(pad2_pressed&(b|y))som_attack_request(who,p2dirs);                 /* P2's own direction */
    if(cls==SOM_DISC_SWORD&&!(raw&(l2|r2|l3))&&!special_suppress){        /* Twin Arsenal, P2's tracker */
        int took=0;
        if(som_arsenal_press(ram,who,SOM_AIN_Y,p2dirs,(uint16_t)(pad2_pressed&y),(uint16_t)(raw&y))){
            pad2_wanted&=(uint16_t)~y;took=1;
        }
        if(som_arsenal_press(ram,who,SOM_AIN_B,p2dirs,(uint16_t)(pad2_pressed&b),(uint16_t)(raw&b))){
            pad2_wanted&=(uint16_t)~b;took=1;
        }
        if(took)return;
    }
    if((raw&(l3|b))==(l3|b)){
        if(pad2_pressed&b)som_style_cycle(-1,who);
        pad2_wanted&=(uint16_t)~b;
        return;
    }
    const uint16_t dpad=(1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT);
    /* A: the class's evade, as on pad 1 (its dash is hidden the same way). */
    const uint16_t a=1u<<RETRO_DEVICE_ID_JOYPAD_A;
    if(pad2_pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)){pad2_down_prev=pad2_down_last;pad2_down_last=frame_number?frame_number:1u;}
    if(som_disc_has_dodge(cls)){
        pad2_wanted&=(uint16_t)~a;
        if((pad2_pressed&a)&&!(raw&(l2|r2|l3))&&som_pad2_borrow(who)){
            if(cls==SOM_DISC_NINJUTSU&&pad2_down_prev&&pad2_down_last-pad2_down_prev<=SOM_DDA_FRAMES&&
               frame_number-pad2_down_last<=SOM_DDA_FRAMES&&som_kawarimi_arm(ram)){
                pad2_down_last=pad2_down_prev=0;return;
            }
            evade_dir_x=(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:
                        (raw&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
            evade_dir_y=(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:
                        (raw&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
            som_lock_swap(0);
            som_evade_start(ram);
            som_lock_swap(0);
            evade_dir_x=evade_dir_y=0;
        }
    }
    /* L2 + D-pad signs, then B / Y: the charge specials. */
    if((raw&l2)&&!(raw&(r2|l3))){
        if((pad2_pressed&dpad)&&pad2_seals<SOM_SEALS_MAX)pad2_seals++;
        if(pad2_pressed&(b|y)){
            const unsigned which=(pad2_pressed&y)!=0,stage=som_seal_level(pad2_seals,which);
            pad2_seals=0;
            if(!special_stage&&!special_suppress&&som_pad2_borrow(who)&&
               som_special_start(which,stage)){
                special_chord=(uint16_t)(l2|(which?y:b));
                special_suppress=1;
            }
        }
        pad2_wanted&=(uint16_t)~(dpad|b);
    }else pad2_seals=0;
    if((pad2_pressed&dpad)&&!(raw&(l2|r2))&&((!som_string_off(cls)&&
       som_string_weapon(cls)!=SOM_NO_WEAPON)||cls==SOM_DISC_PSIONICS)){
        som_string_swap(0);
        som_monk_chain_dirs(ram,who,(uint16_t)(pad2_pressed&dpad));
        som_string_swap(0);
    }
    if(cls==SOM_DISC_PSIONICS&&(pad2_pressed&b)&&!(raw&(l2|r2|y))){
        som_string_swap(0);
        psi_press_dirs[who]=(uint16_t)(raw&dpad);psi_press_cmd[who]=som_monk_command();
        psi_press_at[who]=frame_number?frame_number:1u;
        som_string_swap(0);
    }
    if((pad2_pressed&l1)&&!(raw&(l2|r2))){
        som_lock_swap(0);som_lock_toggle_for(ram,who);som_lock_swap(0);
    }
    pad2_wanted&=(uint16_t)~l1;
    som_lock_swap(0);
    if(lock_slot>=0&&lock_who==who&&!(raw&l1))som_lock_release("L1 let go");
    {static int p2_relock_slot=-1;static uint8_t p2_relock_id;
     som_lock_hold(ram,who,(raw&l1)&&!(raw&(l2|r2)),&p2_relock_slot,&p2_relock_id);}
    if(lock_slot>=0&&lock_who==who){
        som_lock_steer(ram,(uint16_t)((raw&l2)?0:raw&dpad));
        if(lock_orbiting)
            pad2_wanted=(uint16_t)((pad2_wanted&~dpad)|lock_sf.face);
    }
    som_lock_swap(0);
    if((pad2_pressed&r1)&&!(raw&(l2|r2)))som_style_cycle(-1,who);
    if((raw&l2)&&(raw&x)&&(pad2_pressed&(l2|x))){
        pad2_x_tapped=0;
        if(som_pad2_borrow(who)){
            if(cls==SOM_DISC_MARTIAL) (void)som_hundred_start(ram);
            else if(cls==SOM_DISC_BUSHIDO) (void)som_issen_start(ram);
            else if(cls==SOM_DISC_PSIONICS){if(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))(void)som_psi_anchor_use(ram,who);else if(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))(void)som_psi_horizon(ram,who);else if(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))(void)som_psi_fracture(ram,who);else if(raw&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))(void)som_psi_borrow(ram,who);else (void)som_telekinesis_cast(ram);}
            else if(cls==SOM_DISC_NINJUTSU) (void)som_shunshin_start(ram);
            else if(who>0u)pad2_combo_actor=who;
        }
        return;
    }
    const unsigned role=som_disc_x_role(cls);
    if((pad2_pressed&x)&&!(raw&(l2|r2))&&som_super_x(ram,who)){
        pad2_x_tapped=0;return;
    }
    if(cls==SOM_DISC_NINJUTSU&&gear_throw[SOM_DISC_NINJUTSU]>=3u&&
       (raw&y)&&!(raw&(l2|r2))){
        pad2_wanted&=(uint16_t)~b;
        if((pad2_pressed&y)&&som_pad2_borrow(who))
            (void)som_ninja_jutsu(ram,who,gear_throw[SOM_DISC_NINJUTSU]);
        return;
    }
    const int caster=som_disc_caster(cls);
    if((raw&(b|y))&&!(raw&l2)){
        const unsigned slot=(raw&y)!=0;
        if(caster){
            /* The native B jab launches the caster's bolt on either pad. */
            if(slot){
                pad2_wanted&=(uint16_t)~b;
                if(pad2_pressed&y)som_cast_spell_by(ram,who,som_caster_spell(cls,1u));
            }
        }else{
            const SomWeaponStyle *style=som_style_of(&styles,cls,NULL);
            const unsigned type=slot||!style?som_disc_weapons[cls][slot]:style->weapon;
            som_string_swap(0);
            const int stringing=!slot&&som_blade_string(cls)&&som_monk_in_string(who);
            som_string_swap(0);
            const int equip=stringing?SOM_EQUIP_OK:who?som_equip_ally_weapon(ram,who,type):
                som_equip_weapon_direct(ram,type);
            if(equip==SOM_EQUIP_OK)pad2_wanted|=b;
            else if(slot||equip==SOM_EQUIP_BUSY)pad2_wanted&=(uint16_t)~b;
            /* B: the class's string, with player 2's own place in it. */
            const unsigned sw=som_string_off(cls)?SOM_NO_WEAPON:som_string_weapon(cls);
            const int spear_string=slot&&cls==SOM_DISC_MARTIAL_ARTS;
            if((!slot||spear_string)&&sw!=SOM_NO_WEAPON&&!special_suppress&&!(raw&(r2|l3))){
                som_string_swap(0);
                const int mid=som_monk_in_string(who);
                if((hero[0x1E4]==(spear_string?3u:sw)||(som_blade_string(cls)&&mid))&&
                   (mid||!som_interact_ahead_by(ram,who))){
                    pad2_wanted&=(uint16_t)~b;
                    if((pad2_pressed&(spear_string?y:b))||pad2_string_waits)
                        som_pad2_string(ram,who,(uint16_t)(raw&dpad),1);
                    pad2_string_waits=0;
                }else if((pad2_pressed&b)&&!(pad2_wanted&b))pad2_string_waits=1;
                som_string_swap(0);
            }
        }
    }
    if(!(raw&(b|y)))pad2_string_waits=0;
    if(raw&(l2|r2)){
        if(raw&l2)pad2_wanted&=(uint16_t)~b;
        pad2_x_tapped=0;return;
    }
    if(role==SOM_X_THIRD_WEAPON&&(raw&x)){
        const unsigned type=som_disc_third_weapon(cls);
        const int equip=who?som_equip_ally_weapon(ram,who,type):som_equip_weapon_direct(ram,type);
        if(equip==SOM_EQUIP_OK)pad2_wanted|=b;
    }else if(role==SOM_X_FLYING_KICK){
        if(pad2_pressed&x)som_intercept_by(ram,who);
    }else if(role==SOM_X_IAI){
        if(pad2_pressed&x){pad2_x_tapped=1;pad2_x_start=frame_number;}
        if(!(raw&x)&&(previous&x)&&pad2_x_tapped){
            if(som_pad2_borrow(who))
                (void)som_iai_start(frame_number-pad2_x_start>=SOM_X_HOLD_FRAMES?SOM_IAI_HELD_LEVEL:SOM_IAI_LEVEL);
            pad2_x_tapped=0;
        }
    }else if(role==SOM_X_SPELLS){
        const unsigned count=som_class_spell_count(cls);
        if(!count)return;
        if(pad2_spell_class!=cls){
            pad2_spell_class=cls;
            pad2_spell_cursor=som_pad2_spell_index(cls,caster?2u%count:0u);
            pad2_x_tapped=0;
        }
        if(pad2_pressed&x){pad2_x_tapped=1;pad2_x_start=frame_number;}
        if((raw&x)&&pad2_x_tapped==1&&frame_number-pad2_x_start>=SOM_X_HOLD_FRAMES){
            pad2_x_tapped=2;
            pad2_spell_cursor=som_pad2_spell_index(cls,(pad2_spell_cursor+1u)%count);
            char message[64];
            snprintf(message,sizeof(message),"^%s|tap X: cast",
                     som_class_spell_label(cls,som_class_spell(cls,pad2_spell_cursor)));
            som_overlay_say(&overlay,message,SOM_MESSAGE_FRAMES/2u);
        }
        if(!(raw&x)&&(previous&x)){
            if(pad2_x_tapped==1)som_cast_spell_by(ram,who,som_class_spell(cls,pad2_spell_cursor));
            pad2_x_tapped=0;
        }
    }else if((pad2_pressed&x)&&!(som_pad2_borrow(who)&&som_class_x(ram))&&who>0u)
        pad2_combo_actor=who;
}

static void som_pad2_guard_finish(void){
    if(!pad2_guard_hp)return;
    uint8_t *ram=som_field_ram();
    if(!ram||som_word(ram+0xDC)!=pad2_guard_map||som_pad2_member(ram)!=pad2_actor)return;
    uint8_t *hero=ram+0xE000u+0x200u*pad2_actor;
    const unsigned hp=som_word(hero+0x182);
    if(hp&&hp<pad2_guard_hp){
        som_put_word(hero+0x182,(uint16_t)(hp+(pad2_guard_hp-hp+1u)/2u));
        som_guard_note(2u,pad2_guard_hp-hp,(pad2_guard_hp-hp+1u)/2u);
    }
}

/* After the swap, buttons already held are not new presses. */
static void som_lead_update(void){
    const uint8_t *ram=on_turbo?som_live_wram():NULL;
    const int want=ram&&!(ram[0xD9]&7u)&&(ram[0xDA]&7u);
    if(want==lead_swapped)return;
    lead_swapped=want;
    last_physical_buttons=0;
    for(unsigned key=0;physical_state&&key<16u;key++)
        if(physical_state(0,RETRO_DEVICE_JOYPAD,0,key))
            last_physical_buttons|=(uint16_t)(1u<<key);
    pad2_raw=som_pad2_buttons();
    start_ring_held=0;switch_holding=0;
    fprintf(stderr,"[som-ai] LEAD pad %d\n",want?2:1);
}
static int16_t som_input_state(unsigned port,unsigned device,unsigned index,unsigned id){
    if(reset_sleep)return physical_state?physical_state(port,device,index,id):0;
    if(sprite_creator_captures&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD)return 0;
    if(lead_swapped&&port<2u)port=1u-port;
    int16_t actual=physical_state?physical_state(port,device,index,id):0;
    actual=som_flight_filter(port,device,index,id,actual);
    if(port==0&&index==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&som_flight.consume_firecracker){
        if(id==RETRO_DEVICE_ID_JOYPAD_B)actual=0;
        if(id==RETRO_DEVICE_ID_JOYPAD_MASK)actual=(int16_t)((uint16_t)actual&~(1u<<RETRO_DEVICE_ID_JOYPAD_B));
    }
    int bitmask=id==RETRO_DEVICE_ID_JOYPAD_MASK;
    if(native_move_handoff.frames&&port==0&&index==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD){
        const uint16_t buttons=native_move_handoff.buttons;
        return bitmask?(int16_t)buttons:(id<16u&&(buttons&(1u<<id))?1:0);
    }
    if(port==1&&index==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD){
        if(on_turbo){
            uint16_t buttons=som_manual_disciplines||menu_hold_until_release?0u:pad2_wanted;
            if(pad2_actor<SOM_PARTY_MEMBERS&&som_actor==pad2_actor){
                if(hundred_until)buttons=(uint16_t)(((frame_number/4ul)&1ul)?
                    1u<<RETRO_DEVICE_ID_JOYPAD_B:0u);
                else if(bash_stage)buttons=(uint16_t)(bash_stage==SOM_BASH_LUNGE?
                    1u<<RETRO_DEVICE_ID_JOYPAD_A:bash_stage==SOM_BASH_STRIKE?
                    1u<<RETRO_DEVICE_ID_JOYPAD_B:0u);
                else if(special_stage)buttons=1u<<RETRO_DEVICE_ID_JOYPAD_B;
                else if(special_suppress)buttons=0;
                else if(evade_active)buttons=0;
            }
            return bitmask?(int16_t)buttons:(id<16u&&(buttons&(1u<<id))?1:0);
        }
        if(net_pad.fd>=0&&som_net_pad_active(&net_pad,som_now_ms())){
            const uint16_t remote=som_net_pad_buttons(&net_pad,som_now_ms());
            return bitmask?(int16_t)remote:(id<16u&&(remote&(1u<<id))?1:0);
        }
    }
    if((ring_ai_enabled||som_manual_disciplines||menu_hold_until_release)&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0)
        actual=0;                    /* the player's buttons drive the gambit menu */
    /* Bash: the game sees only A (the run), then nothing, then B (swing). */
    const int p2_acts=pad2_actor<SOM_PARTY_MEMBERS&&som_actor==pad2_actor;
    if(hundred_until&&!p2_acts&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t want=(uint16_t)(((frame_number/4ul)&1ul)?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u);
        if(bitmask)return (int16_t)want;
        return id<16u&&(want&(1u<<id))?1:0;
    }
    if(bash_stage&&!p2_acts&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t want=(uint16_t)(bash_stage==SOM_BASH_LUNGE?1u<<RETRO_DEVICE_ID_JOYPAD_A:
                                       bash_stage==SOM_BASH_STRIKE?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u);
        if(bitmask)return (int16_t)want;
        return id<16u&&(want&(1u<<id))?1:0;
    }
    /* With a discipline, Y attacks with its second weapon: the game sees B
     * (so holding Y charges) and never the physical Y. */
    if((special_stage||special_suppress)&&!(pad2_actor<SOM_PARTY_MEMBERS&&som_actor==pad2_actor)&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        if(special_stage){
            if(bitmask)return (int16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_B);
            return id==RETRO_DEVICE_ID_JOYPAD_B?1:0;
        }
        return 0; /* consume held combo after automatic release */
    }
    if(world_hidden_buttons&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        if(bitmask)actual=(int16_t)(actual&~world_hidden_buttons);
        else if(id<16u&&(world_hidden_buttons&(1u<<id)))actual=0;
    }
    if((evade_a_hidden||evade_active)&&!(pad2_actor<SOM_PARTY_MEMBERS&&som_actor==pad2_actor)&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        /* While it plays the D-pad is hidden too: a held direction made the
         * game replace the pose with walking (live, 2026-11-14). */
        const uint16_t a=(uint16_t)((a_running&&!evade_active?0u:1u<<RETRO_DEVICE_ID_JOYPAD_A)|(evade_active?
            (1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_B)|(1u<<RETRO_DEVICE_ID_JOYPAD_Y)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_X):0u));
        if(bitmask)actual=(int16_t)(actual&~a);
        else if(id<16u&&(a&(1u<<id)))actual=0;
    }
    if(lock_orbiting&&lock_who==som_pad1_member()&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t dpad=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT));
        if(bitmask)actual=(int16_t)(((uint16_t)actual&~dpad)|lock_sf.face);
        else if(id<16u&&(dpad&(1u<<id)))actual=(lock_sf.face>>id)&1u;
    }
    if((seal_mode||throw_active)&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t dpad=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT));
        if(bitmask)actual=(int16_t)(actual&~dpad);
        else if(id<16u&&(dpad&(1u<<id)))actual=0;
    }
    if((y_weapon_blocked||b_weapon_blocked||x_spell_blocked)&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t hidden=(uint16_t)(
            (y_weapon_blocked?1u<<RETRO_DEVICE_ID_JOYPAD_Y:0u)|
            (b_weapon_blocked?1u<<RETRO_DEVICE_ID_JOYPAD_B:0u)|
            (x_spell_blocked?1u<<RETRO_DEVICE_ID_JOYPAD_X:0u));
        if(bitmask)actual=(int16_t)(actual&~hidden);
        else if(id<16u&&(hidden&(1u<<id)))actual=0;
    }
    if(x_weapon_swap&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        if(bitmask)actual=(int16_t)((actual&~(1<<RETRO_DEVICE_ID_JOYPAD_X))|
                                     (1<<RETRO_DEVICE_ID_JOYPAD_B));
        else if(id==RETRO_DEVICE_ID_JOYPAD_X)actual=0;
        else if(id==RETRO_DEVICE_ID_JOYPAD_B)actual=1;
    }
    if(y_weapon_swap&&port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        if(bitmask)actual=(int16_t)((actual&~(1<<RETRO_DEVICE_ID_JOYPAD_Y))|
                                     (1<<RETRO_DEVICE_ID_JOYPAD_B));
        else if(id==RETRO_DEVICE_ID_JOYPAD_Y)actual=0;
        else if(id==RETRO_DEVICE_ID_JOYPAD_B)actual=1;
    }
    if(port==0&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0&&on_turbo){
        uint16_t hidden=ring_hidden;
        if(!ring_ai_enabled&&!som_manual_disciplines&&som_overlay_field())
            hidden|=som_manual_pad_hidden(last_physical_buttons);
        if(bitmask)actual=(int16_t)((uint16_t)actual&~hidden);
        else if(id<16u&&(hidden&(1u<<id)))actual=0;
        if(!ring_ai_enabled&&!som_manual_disciplines&&som_overlay_field()&&
           (last_physical_buttons&(1u<<RETRO_DEVICE_ID_JOYPAD_R2))&&
           !(last_physical_buttons&(1u<<RETRO_DEVICE_ID_JOYPAD_L2))){   /* the block pose */
            if(bitmask)actual=(int16_t)(actual|(1<<RETRO_DEVICE_ID_JOYPAD_R));
            else if(id==RETRO_DEVICE_ID_JOYPAD_R)actual=1;
        }
    }
    if((start_ring_held||frame_number<start_ring_until)&&port==0&&
       (device&RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD&&index==0){
        const uint16_t start=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_R3);
        const uint16_t y=frame_number<start_ring_until?(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_Y):0u;
        if(bitmask)actual=(int16_t)(((uint16_t)actual&~start)|y);
        else if(id==RETRO_DEVICE_ID_JOYPAD_R3)actual=0;
        else if(id==RETRO_DEVICE_ID_JOYPAD_Y&&y)actual=1;
    }
    if(port==0 && (device & RETRO_DEVICE_MASK)==RETRO_DEVICE_JOYPAD &&
       index==0 && (id<16||bitmask) && armed && !cancelled && !completed && on_turbo){
        if(actual){cancelled=1;armed=0;autonomous_mode=0;fprintf(stderr,"[som-ai] cancelled: physical input at frame %lu\n",frame_number);return actual;}
        uint16_t wanted=active_action==SOM_ACT_BLOCK?0u:som_action_mask(active_action);
        if(frame_number>=start_frame &&
           frame_number<start_frame+action_frames && wanted &&
           (bitmask||(id<16 && (wanted & (uint16_t)(1u<<id))))){
            injected_queries++;
            return bitmask?(int16_t)wanted:1;
        }
    }
    return actual;
}
static void som_record_presses(uint16_t pressed){
    static const char *const names[16]={"confirm","open_ring","select","start",
        "step_up","step_down","step_left","step_right","cancel","menu_x",
        "prev_ring","next_ring","l2","r2","l3","r3"};
    if(!pressed)return;
    FILE *log=fopen(record_file,"a");
    if(!log)return;
    for(unsigned key=0;key<16;key++)
        if(pressed&(1u<<key))fprintf(log,"%s\n",names[key]);
    fclose(log);
}
static void som_input_poll(void){
    if(physical_poll)physical_poll();
    if(sprite_creator_enabled&&(backend_set_name_skin||creator_debug)&&on_turbo&&test_enabled){
        const int naming=som_creator_slot(som_live_wram());
        if(creator_debug&&naming<0&&sprite_creator.seen&&!sprite_creator.active&&!sprite_creator.release)
            creator_debug=0;                             /* the debug panel closed and let go */
        const int slot=naming>=0?naming:creator_debug?(int)creator_debug_who:-1;
        if(slot>=0||sprite_creator.seen||sprite_creator.release){
            uint16_t buttons=0;
            for(unsigned key=0;frontend_state&&key<16u;key++)
                if(frontend_state(0,RETRO_DEVICE_JOYPAD,0,key))buttons|=(uint16_t)(1u<<key);
            const int was_active=sprite_creator.active;
            som_heads_load();
            sprite_creator.heads=(uint8_t)head_pack.count;
            const int action=som_creator_input_full(&sprite_creator,slot,buttons,slot>=0?creator_skin[slot]:0u,
                slot>=0?creator_hair[slot]:0u,slot>=0?creator_hair_colour[slot]:0u,slot>=0?creator_class[slot]:0u);
            /* The creator while it is open; after it, the naming page keeps the
             * accepted look (player: "already on naming screen it should be our
             * created character"). With a game head the sprite's own hair goes. */
            const int open=sprite_creator.active;
            const unsigned who=sprite_creator.slot%SOM_PARTY_MEMBERS;
            const unsigned skin=open?sprite_creator.skin:creator_skin[who];
            const unsigned head=open?sprite_creator.hair:creator_hair[who];
            const unsigned c=open?sprite_creator.hair_colour:creator_hair_colour[who];
            const int shown=(open||slot>=0)&&naming>=0;      /* the core's naming hooks: the naming page only */
            if(backend_set_name_skin)backend_set_name_skin(shown?som_creator_skins[skin%SOM_CREATOR_SKINS]:NULL,sprite_creator.slot,
                                  (open?sprite_creator.layers:0u)|(head>=SOM_OWN_STYLES||head==SOM_OWN_BALD?SOM_CREATOR_HAIR_OFF:0u));
            if(backend_set_name_hair){
                static uint16_t hair[3];
                const uint8_t *e=head>=SOM_OWN_STYLES?som_head_entry(&head_pack,head-SOM_OWN_STYLES):NULL;
                for(unsigned i=0;i<3u;i++)
                    hair[i]=c&&c<SOM_HAIR_COLOURS?som_hair_bgr555(som_hair_ramps[c][i]):e?som_hair_bgr555(som_head_hair(e,i)):0u;
                backend_set_name_hair(shown&&((c&&c<SOM_HAIR_COLOURS)||e)?hair:NULL);
            }
            sprite_creator_captures=action!=SOM_CREATOR_PASS;
            if(!was_active&&sprite_creator.active)
                fprintf(stderr,"[som-ai] CREATOR opened for party slot %u\n",sprite_creator.slot+1u);
            if(action==SOM_CREATOR_CONFIRM){
                creator_skin[sprite_creator.slot]=sprite_creator.skin;
                creator_hair[sprite_creator.slot]=sprite_creator.hair;
                creator_hair_colour[sprite_creator.slot]=sprite_creator.hair_colour;
                creator_class[sprite_creator.slot]=sprite_creator.cls;
                /* the boy's at naming: when the new game starts; in play: now */
                if(sprite_creator.slot>0u||naming<0)som_creator_class_apply(sprite_creator.slot);
                {const uint8_t *e=sprite_creator.hair>=SOM_OWN_STYLES?som_head_entry(&head_pack,sprite_creator.hair-SOM_OWN_STYLES):NULL;
                 fprintf(stderr,"[som-ai] CREATOR hair %s%02X %s\n",e?"head ":som_own_style_names[sprite_creator.hair%SOM_OWN_STYLES],e?e[0]:0u,
                         som_hair_colour_names[sprite_creator.hair_colour%SOM_HAIR_COLOURS]);}
                fprintf(stderr,"[som-ai] CREATOR appearance accepted; native name entry resumed (%s)\n",
                        som_creator_skin_names[sprite_creator.skin]);
            }
            if(sprite_creator_captures)return;
        }
    }
    sprite_creator_captures=0;
    som_pads_frame();
    som_lead_update();
    som_actor_update();
    som_net_pad_frame();
    if(on_turbo)som_pad2_poll();
    if(on_turbo)som_quick_frame(som_live_wram());
    /* Observe physical attack edges without mutating the game's inputs. */
    if(physical_state && on_turbo){
        uint16_t current=0;
        for(unsigned key=0;key<16;key++)
            if(physical_state(0,RETRO_DEVICE_JOYPAD,0,key))current|=(uint16_t)(1u<<key);
        /* World objects first: L2 + A interacts, B throws what is carried.
         * What they take, no move below sees (and the game neither). */
        if(test_enabled)current=som_world_pad(current);
        uint8_t *flight_ram=som_live_wram();
        const unsigned flight_who=som_pad1_member();
        const int flight_monk=flight_who<3u&&som_disc_member_class(&disciplines,flight_who)==SOM_DISC_MARTIAL_ARTS;
        const uint16_t attack=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_B);
        const uint16_t secondary=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_Y);
        const uint16_t l2=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L2);
        const uint16_t r2=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_R2);
        const int nimbus_consumed=som_nimbus_controls(flight_ram,flight_who,current,last_physical_buttons);
        som_flight.consume_firecracker=nimbus_consumed&&!!(current&attack);
        if(!flight_monk&&!som_nimbus_any())
            (void)som_flight_input(current,last_physical_buttons,flight_ram,flight_who);
        else if(nimbus_consumed){
            som_flight.consume_chord=!!(current&(1u<<RETRO_DEVICE_ID_JOYPAD_START));
            last_physical_buttons=current;return;
        }else som_flight.consume_chord=0;
        const int borrowed=pad2_actor<SOM_PARTY_MEMBERS&&som_actor==pad2_actor;
        if(special_stage&&special_release_with_button&&
           !(current&special_chord)){
            if(kusarigama_attack_active){
                /* Finish the sword charge on its first safe frame after B
                 * release. Cancelling here loses the spinning attack whenever
                 * the preceding whip swing has not recovered yet. */
                if(!kusarigama_release_requested)kusarigama_release_at=frame_number;
                kusarigama_release_requested=1;
            }else{
                special_stage=0;special_release_with_button=0;
                fprintf(stderr,"[som-ai] SPECIAL released with attack button\n");
            }
        }
        if(special_stage&&!borrowed&&current&&(current&~special_chord)){
            fprintf(stderr,"[som-ai] SPECIAL cancelled by manual input\n");
            special_stage=0;special_suppress=0;
            special_release_with_button=0;
            kusarigama_attack_active=kusarigama_attack_released=kusarigama_swing_seen=0;
            kusarigama_release_requested=0;
        }
        if(special_suppress&&!((borrowed?pad2_raw:current)&special_chord))special_suppress=0;
        combo_input_held=(current&(attack|secondary))!=0;
        if(((current&attack)&&!(last_physical_buttons&attack))||
           ((current&secondary)&&!(last_physical_buttons&secondary)&&!(current&l2))){
            /* Modifier specials have their own charge, not basic hits. */
            if(!(current&(r2|l2|(1u<<RETRO_DEVICE_ID_JOYPAD_L3)))&&
               !som_manual_disciplines&&!ring_ai_enabled&&!bash_stage&&!som_disc_caster(som_actor_class()))
                som_combo_swing((current&secondary)&&!(last_physical_buttons&secondary)?1u:0u);
            combo_hold_start=frame_number;combo_hold_tried=0;
        }
        const uint16_t pressed=(uint16_t)(current&~last_physical_buttons);
        const uint16_t y_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_Y);
        const uint16_t l2_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L2);
        const uint16_t b_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_B);
        uint8_t *attack_ram=ring_ai_enabled||som_manual_disciplines?NULL:som_field_ram();
        if(som_town_plain(attack_ram))attack_ram=NULL;   /* towns: the game's own pad */
        if(som_actor_locked(attack_ram))attack_ram=NULL; /* balloon, frozen...: the game's */
        const int field=attack_ram&&!borrowed&&som_actor_class()<SOM_DISCIPLINE_COUNT;
        /* Seals: with L2 held, D-pad signs become seals; B/Y charges.
         * R2 remains the independent physical guard. */
        const uint16_t dpad=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT));
        if(field&&(current&l2_bit)&&!(current&r2)&&!ring_ai_enabled&&
           !som_manual_disciplines&&!special_stage&&
           som_actor_class()<SOM_DISCIPLINE_COUNT){
            seal_mode=1;
            if((pressed&dpad)&&seal_count<SOM_SEALS_MAX){
                static const unsigned dir_ids[4]={RETRO_DEVICE_ID_JOYPAD_UP,
                    RETRO_DEVICE_ID_JOYPAD_DOWN,RETRO_DEVICE_ID_JOYPAD_LEFT,
                    RETRO_DEVICE_ID_JOYPAD_RIGHT};
                unsigned sign=0;
                for(unsigned d=0;d<4u;d++)if(pressed&(1u<<dir_ids[d])){sign=d;break;}
                seal_count++;
                char text[64];
                snprintf(text,sizeof(text),"^%s seal|level %u: B or Y",
                         som_seal_names[sign],seal_count);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
            }
        }else{seal_mode=0;seal_count=0;}
        /* L2+attack is handled before ordinary B/Y weapon switching. */
        if(field&&!special_stage&&!special_suppress&&!ring_ai_enabled&&
           (current&l2_bit)&&(pressed&(y_bit|b_bit))&&!(current&r2)){
            unsigned which=(pressed&y_bit)?1u:0u;
            unsigned stage=som_seal_level(seal_count,which);
            seal_count=0;
            if(som_special_start(which,stage)){
                special_chord=(uint16_t)(l2_bit|(which?y_bit:b_bit));
                special_suppress=1;
            }
        }
        y_weapon_swap=0;y_weapon_blocked=0;b_weapon_blocked=0;x_spell_blocked=0;x_weapon_swap=0;
        uint8_t *wram=field?attack_ram:NULL;
        /* what everybody can do, class or not: target and evade */
        uint8_t *basic=attack_ram&&!borrowed?attack_ram:NULL;
        /* L1 is lock-on only. R1 tap cycles next style. L3+B retains the
         * previous L1+B modifier. The former L3 ring chords are consumed. */
        const uint16_t l1_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L);
        const uint16_t l3_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L3);
        const uint16_t r1_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_R);
        const uint16_t x_chord_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_X);
        const int retired_ring_chord=(current&l3_bit)&&(current&(x_chord_bit|y_bit));
        style_b_hidden=field&&(current&(l3_bit|b_bit))==(l3_bit|b_bit)&&
            !ring_ai_enabled&&!som_manual_disciplines&&
            som_actor_class()<SOM_DISCIPLINE_COUNT;
        /* L2 + R1 / L2 + L1: the next / previous class (player, 2026-11-20). */
        const uint16_t class_shoulders=(uint16_t)(current&(l1_bit|r1_bit));
        if(!ring_ai_enabled&&!som_manual_disciplines&&som_overlay_field()&&
           (current&l2_bit)&&!(current&r2)&&class_shoulders&&
           (pressed&(l2_bit|class_shoulders))&&!special_stage&&!bash_stage)
            som_class_cycle((class_shoulders&r1_bit)?1:-1);
        else if(basic&&!ring_ai_enabled&&!som_manual_disciplines&&(pressed&l1_bit)&&!(current&l2_bit))
            som_lock_toggle(basic); /* L1 down: lock on (held: stays locked) */
        /* Hold to lock (player, 2026-12-04): letting go of L1 lets go. */
        if(lock_slot>=0&&lock_who==som_pad1_member()&&!(current&l1_bit))som_lock_release("L1 let go");
        {static int p1_relock_slot=-1;static uint8_t p1_relock_id;
         if(basic&&!ring_ai_enabled)som_lock_hold(basic,som_pad1_member(),(current&l1_bit)&&!(current&l2_bit),&p1_relock_slot,&p1_relock_id);}
        if(wram&&!ring_ai_enabled&&!som_manual_disciplines&&
           (pressed&r1_bit)&&!(current&(l2_bit|r2)))
            som_style_cycle(-1,som_pad1_member());
        if(style_b_hidden&&(pressed&b_bit))som_style_cycle(-1,som_pad1_member());
        if(style_b_hidden)b_weapon_blocked=1;
        /* Samurai's throw: R2 (block) + D-pad away from the facing. */
        if(wram&&som_actor_class()==SOM_DISC_BUSHIDO&&!ring_ai_enabled&&
           (current&r2)&&(pressed&dpad)&&
           som_throw_back_pressed(wram,pressed))
            som_throw_start(wram);
        /* Locked on: the D-pad strafes round the target (not with L2's seals). */
        if(lock_slot<0||lock_who==som_pad1_member())
            som_lock_steer(!(current&l2_bit)?basic:NULL,(uint16_t)(current&dpad));
        /* Ordinary attacks follow the controller binding. The proxy move
         * owner can still be finishing a move on a different party member. */
        const unsigned driver=som_pad1_member_in(attack_ram);
        const unsigned driver_cls=som_disc_member_class(&disciplines,driver);
        const int caster=attack_ram&&som_disc_caster(driver_cls)&&!retired_ring_chord;
        if(wram)som_monk_glove(wram);
        /* A Ninja whose GEAR Y is a jutsu: Y is that jutsu, never the
         * boomerang (the game does not see it). */
        const int ninja_jutsu_y=attack_ram&&driver_cls==SOM_DISC_NINJUTSU&&gear_throw[SOM_DISC_NINJUTSU]>=3u&&
            (current&y_bit)&&!(current&(l2_bit|r2))&&!special_suppress&&!retired_ring_chord;
        if(ninja_jutsu_y){
            y_weapon_blocked=1;
            if(pressed&y_bit)(void)som_ninja_jutsu(attack_ram,driver,gear_throw[SOM_DISC_NINJUTSU]);
        }
        /* B passes through for the mage bolt. Y starts the native spell. */
        const int caster_talk=caster&&(current&b_bit)&&!(current&y_bit)&&
            som_interact_ahead_by(attack_ram,driver);
        if(caster&&!caster_talk&&(current&y_bit)&&!(current&(l2_bit|r2))&&!special_suppress){
            const unsigned spell=som_caster_spell(driver_cls,1u);
            y_weapon_blocked=1;
            if((pressed&y_bit)&&som_cast_spell_by(attack_ram,driver,spell))
                fprintf(stderr,"[som-ai] CASTER %s Y: %s\n",som_party_names[driver],
                        som_class_spell_label(driver_cls,spell));
        }
        /* Twin Arsenal (som_twin_arsenal.h): inside a transition window a
         * press plays the technique; after a missed axe it is held back. */
        int arsenal_claimed=0;
        if(attack_ram&&(pressed&(b_bit|y_bit)))som_attack_request(driver,(uint16_t)(current&dpad));
        if(attack_ram&&driver_cls==SOM_DISC_SWORD&&!ring_ai_enabled&&!som_manual_disciplines&&
           !retired_ring_chord&&!style_b_hidden&&!special_suppress&&!(current&(l2_bit|r2))){
            if(som_arsenal_press(attack_ram,driver,SOM_AIN_Y,(uint16_t)(current&dpad),
                                 (uint16_t)(pressed&y_bit),(uint16_t)(current&y_bit))){
                y_weapon_blocked=1;y_weapon_swap=0;arsenal_claimed=1;
            }
            if(som_arsenal_press(attack_ram,driver,SOM_AIN_B,(uint16_t)(current&dpad),
                                 (uint16_t)(pressed&b_bit),(uint16_t)(current&b_bit))){
                b_weapon_blocked=1;arsenal_claimed=1;
            }
        }
        if(attack_ram&&driver&&driver_cls<SOM_DISCIPLINE_COUNT&&!caster&&!(ninja_jutsu_y&&!(current&b_bit))&&
           !arsenal_claimed&&!retired_ring_chord&&!style_b_hidden&&(current&(y_bit|b_bit))&&
           !(current&(l2_bit|r2))&&!special_suppress){
            const unsigned which=(current&y_bit)?1u:0u;
            unsigned want=som_disc_weapons[driver_cls][which];
            const SomWeaponStyle *st=which?NULL:som_style_of(&styles,driver_cls,NULL);
            if(st)want=st->weapon;
            const int result=!which&&som_blade_string(driver_cls)&&som_monk_in_string(driver)?SOM_EQUIP_OK:
                som_equip_ally_weapon(attack_ram,driver,want);
            if(result==SOM_EQUIP_OK)y_weapon_swap=which;
            else if(which)y_weapon_blocked=1;
            else if(result==SOM_EQUIP_BUSY)b_weapon_blocked=1;
        }
        if(attack_ram&&!driver&&driver_cls<SOM_DISCIPLINE_COUNT&&!caster&&!(ninja_jutsu_y&&!(current&b_bit))&&
           !arsenal_claimed&&!style_b_hidden&&!retired_ring_chord&&(current&(y_bit|b_bit))&&
           !(current&(l2_bit|r2))&&!special_suppress){
            const unsigned which=(current&y_bit)?1u:0u;
            unsigned want=som_disc_weapons[driver_cls][which];
            /* A style on another weapon (the ninja's Kusarigama is a flail):
             * B takes the style's weapon, and the Taijutsu chain waits. */
            const SomWeaponStyle *b_style=som_style_of(&styles,disciplines.selected,NULL);
            const int style_weapon=!which&&b_style&&b_style->weapon!=want;
            if(style_weapon)want=b_style->weapon;
            const uint8_t *chain_steps;
            /* By hand these classes' B is the string; the AI keeps the chain. */
            const int by_string=som_blade_string(disciplines.selected)&&(!style_weapon||
                (disciplines.selected==SOM_DISC_NINJUTSU&&styles.selected[SOM_DISC_NINJUTSU]==SOM_STYLE_HEAVY))&&
                !ring_ai_enabled&&!som_manual_disciplines;
            const int chained=!by_string&&som_b_chain(disciplines.selected,&chain_steps)>0;
            if(!which&&!style_weapon&&chained){
                /* Taijutsu: the chain's weapon is chosen on the press and
                 * kept while B stays held (a held B may be charging). */
                if((pressed&b_bit)||taijutsu_want==SOM_NO_WEAPON){
                    taijutsu_want=som_taijutsu_peek();taijutsu_counted=0;
                    /* A power step (the monk's glove levels, a spear
                     * finisher): the proxy charges it and holds B itself. */
                    const unsigned level=(pressed&b_bit)?som_taijutsu_peek_level():0u;
                    if(level&&som_special_start_weapon(taijutsu_want,level,1)){
                        special_chord=b_bit;special_suppress=1;
                        som_taijutsu_advance();taijutsu_counted=1;
                        char text[48];
                        snprintf(text,sizeof(text),"^%s|power %u",som_weapon_types[taijutsu_want],
                                 special_stage);
                        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
                        fprintf(stderr,"[som-ai] CHAIN power %s level %u\n",
                                som_weapon_types[taijutsu_want],special_stage);
                    }
                }
                want=taijutsu_want;
            }
            /* Switch on the press, or as soon as the hero is free while the
             * button stays held; the game then sees a fresh press. */
            int result=attack_ram[0xE1E4]==want||(by_string&&!which&&som_monk_in_string(driver))?SOM_EQUIP_OK:
                (pressed&(y_bit|b_bit))?som_equip_weapon(attack_ram,want):
                som_equip_weapon_direct(attack_ram,want);
            if(result==SOM_EQUIP_OK)y_weapon_swap=which;
            else if(which)y_weapon_blocked=1;  /* never the wrong weapon on Y */
            else if(result==SOM_EQUIP_BUSY)b_weapon_blocked=1;
            /* B with a weapon that cannot be switched directly keeps the
             * held weapon rather than leaving the hero unable to attack. */
            /* The swing this press lets through is the chain's: next step. */
            if(!which&&chained&&!style_weapon&&result==SOM_EQUIP_OK&&
               taijutsu_want!=SOM_NO_WEAPON&&!taijutsu_counted){
                som_taijutsu_advance();taijutsu_counted=1;
                fprintf(stderr,"[som-ai] %s %s\n",disciplines.selected==SOM_DISC_NINJUTSU?
                        "TAIJUTSU":"WEAPON FLOW",som_weapon_types[taijutsu_want]);
            }
        }
        /* Martial Arts' and Bushido's B: the Storm string and the Tekken commands
         * (som_monk_chain_press). B to a villager or a chest stays the game's
         * when the monk stands; mid-string (a lunge that ends beside one) B
         * keeps the string. */
        const unsigned string_weapon=som_string_off(driver_cls)?SOM_NO_WEAPON:som_string_weapon(driver_cls);
        if(attack_ram&&(string_weapon!=SOM_NO_WEAPON||driver_cls==SOM_DISC_PSIONICS)&&!ring_ai_enabled&&
           !som_manual_disciplines&&!(current&(l2_bit|r2)))
            som_monk_chain_dirs(attack_ram,driver,(uint16_t)(pressed&dpad));
        /* The Mentalist's B is the game's swing; its petal reads this press. */
        if(attack_ram&&driver_cls==SOM_DISC_PSIONICS&&(pressed&b_bit)&&!(current&(l2_bit|r2|y_bit))){
            psi_press_dirs[driver]=(uint16_t)(current&dpad);psi_press_cmd[driver]=som_monk_command();
            psi_press_at[driver]=frame_number?frame_number:1u;
        }
        if(attack_ram&&string_weapon!=SOM_NO_WEAPON&&!ring_ai_enabled&&!arsenal_claimed&&
           !som_manual_disciplines&&!retired_ring_chord&&!style_b_hidden&&!special_suppress&&
           !(current&(l2_bit|r2|y_bit))&&(current&b_bit)&&
           (attack_ram[0xE000u+0x200u*driver+0x1E4u]==string_weapon||
            (som_blade_string(driver_cls)&&som_monk_in_string(driver)))&&
           (som_monk_in_string(driver)||                     /* mid-string: never talk */
            !som_interact_ahead_by(attack_ram,driver))){
            b_weapon_blocked=1;
            /* A press that waited for the weapon (Y's swing still played)
             * starts the string as the hero takes it, B still held. */
            if((pressed&b_bit)||string_b_waits)
                som_monk_chain_press(attack_ram,driver,(uint16_t)(current&dpad));
            string_b_waits=0;
        }
        else if((pressed&b_bit)&&string_weapon!=SOM_NO_WEAPON&&b_weapon_blocked)string_b_waits=1;
        if(!(current&b_bit))string_b_waits=0;
        if(!(current&b_bit))taijutsu_want=SOM_NO_WEAPON;
        /* Monk Y uses the same directional string with native spear poses. */
        if(attack_ram&&driver_cls==SOM_DISC_MARTIAL_ARTS&&!ring_ai_enabled&&
           !som_manual_disciplines&&!retired_ring_chord&&!style_b_hidden&&!special_suppress&&
           !(current&(l2_bit|r2|b_bit))&&(current&y_bit)&&
           attack_ram[0xE000u+0x200u*driver+0x1E4u]==3u&&
           (som_monk_in_string(driver)||!som_interact_ahead_by(attack_ram,driver))){
            y_weapon_blocked=1;y_weapon_swap=0;
            if(pressed&y_bit)som_monk_chain_press(attack_ram,driver,(uint16_t)(current&dpad));
        }
        /* X/Triangle casts the selected spell; L2+X keeps the game's X. */
        const uint16_t x_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_X);
        if(!wram||som_pad1_member_in(wram)!=som_actor||
           (current&(l2_bit|l3_bit|r2))||special_suppress)x_tap_armed=0;
        if((current&x_bit)&&(current&(l2_bit|l3_bit)))x_l2_chord=1;
        /* A: evade / jutsu for the disciplines with a dodge; the game's A
         * dash is gone for them until dash is re-added. Other classes keep
         * the native A. Field play only (menus keep A as cancel). */
        const uint16_t a_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_A);
        evade_a_hidden=basic&&!ring_ai_enabled&&!som_manual_disciplines&&
            som_disc_has_dodge(som_actor_class());
        const uint16_t down_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN);
        if(pressed&down_bit){dda_down_prev=dda_down_last;dda_down_last=frame_number?frame_number:1u;}
        {const uint16_t up_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_UP);
         if(pressed&up_bit){uux_up_prev=uux_up_last;uux_up_last=frame_number?frame_number:1u;}}
        if(!(current&a_bit))a_running=0;
        if(evade_a_hidden&&(pressed&a_bit)){
            a_press_frame=frame_number;a_hold_done=0;a_running=0;
            const int dda=dda_down_prev&&dda_down_last-dda_down_prev<=SOM_DDA_FRAMES&&
                frame_number-dda_down_last<=SOM_DDA_FRAMES;
            if(dda&&som_actor_class()==SOM_DISC_NINJUTSU&&!x_cast_at&&som_kawarimi_arm(wram)){
                a_hold_done=1;dda_down_prev=dda_down_last=0;
                fprintf(stderr,"[som-ai] KAWARIMI from Down, Down + A\n");
            }
            else if(x_cast_at&&som_actor_class()==SOM_DISC_NINJUTSU){
                const int bx=(current&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:
                             (current&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
                const int by=(current&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:
                             (current&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
                x_cast_at=0;a_hold_done=1;           /* the jutsu becomes the Blink */
                som_blink_dash(wram,bx,by);
            }
            else if(som_actor_class()==0u&&(current&r2)){som_bash_start(wram);a_hold_done=1;}
            /* Samurai: A with a monster in grab reach grabs and throws it
             * (no Kawarimi: a ninja skill); otherwise A is the evade. */
            else if(som_actor_class()==SOM_DISC_BUSHIDO&&
                    som_bun_toucher(wram,(int)som_bun_u16(SOM_ACT(wram)+0x002),(int)som_bun_u16(SOM_ACT(wram)+0x004),
                                    SOM_BUN_HERO_TOUCH_X+8,SOM_BUN_HERO_TOUCH_Y+8,familiar.slot)>=0&&
                    som_throw_start(wram)){
                a_hold_done=1;
                fprintf(stderr,"[som-ai] THROW from A\n");
            }
            else{
                evade_dir_x=(current&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:
                            (current&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
                evade_dir_y=(current&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:
                            (current&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
                som_evade_start(basic);
                evade_dir_x=evade_dir_y=0;
            }
        }
        /* Hold A: once the evade is over the game gets A back, its run. */
        if(!(current&a_bit))a_hold_done=1;
        if(evade_a_hidden&&(current&a_bit)&&!a_hold_done&&!evade_active&&
           frame_number-a_press_frame>=SOM_A_HOLD_FRAMES){
            a_hold_done=1;a_running=1;
            fprintf(stderr,"[som-ai] RUN from held A\n");
        }
        if(!evade_a_hidden)a_running=0;
        /* The Ninja's heavy Kusarigama keeps the whip for normal B taps.
         * Hold B to charge the sword's native level-2 move, then mask only
         * its weapon art with the matched whip frames from the local ROM. */
        if(wram&&(current&b_bit)&&!(current&y_bit)&&!special_stage&&!special_suppress&&
           !ring_ai_enabled&&!som_manual_disciplines&&!bash_stage&&!combo_hold_tried&&
           !(current&(l2_bit|r2|l3_bit))&&som_actor_class()==SOM_DISC_NINJUTSU&&
           styles.selected[SOM_DISC_NINJUTSU]==SOM_STYLE_HEAVY&&
           (SOM_ACT(wram)[0x1C0]&0x0Fu)>=2u&&som_kusarigama_art_ready()&&
           frame_number-combo_hold_start>=SOM_COMBO_HOLD_FRAMES&&
           !SOM_ACT(wram)[0x1ED]&&!SOM_ACT(wram)[0x19B]&&!SOM_ACT(wram)[0x01C]){
            combo_hold_tried=1;
            if(som_special_start_weapon(1u,2u,0)){
                kusarigama_attack_active=1;kusarigama_attack_released=0;
                kusarigama_release_requested=0;
                kusarigama_swing_seen=0;kusarigama_attack_who=som_actor;
                kusarigama_attack_started=frame_number;
                special_chord=b_bit;special_suppress=1;
                special_release_with_button=1;
                som_overlay_say(&overlay,"^Kusarigama|release B to strike",SOM_MESSAGE_FRAMES/2u);
                fprintf(stderr,"[som-ai] KUSARIGAMA level 2 sword attack with whip art\n");
            }
        }
        /* Combo finisher: hold B or Y with a chain level ready. That button's
         * weapon charges straight to the level (capped at what it learned)
         * once the gauge is back, then fires as the game's own power attack. */
        if(wram&&combo_input_held&&!(current&(l2_bit|r2|l3_bit))&&
           !special_stage&&!special_suppress&&
           !ring_ai_enabled&&!som_manual_disciplines&&!bash_stage&&!combo_hold_tried&&
           som_actor_class()<SOM_DISCIPLINE_COUNT&&!som_disc_caster(som_actor_class())&&
           som_combo_effective_level()&&
           frame_number-combo_hold_start>=SOM_COMBO_HOLD_FRAMES&&
           !SOM_ACT(wram)[0x1ED]&&!SOM_ACT(wram)[0x19B]&&!SOM_ACT(wram)[0x01C]){
            const unsigned which=(current&y_bit)?1u:0u;
            const unsigned level=som_combo_effective_level(),hits=combo.hits;
            combo_hold_tried=1;
            if(som_special_start(which,level)){
                special_chord=which?y_bit:b_bit;special_suppress=1;
                special_release_with_button=1;
                char text[64];
                snprintf(text,sizeof(text),"^%u-hit combo|level %u finisher",hits,level);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
                fprintf(stderr,"[som-ai] COMBO finisher: %u hits, level %u, %s\n",
                        hits,level,which?"Y":"B");
                som_cam_finisher_near(wram,som_actor);
            }
        }
        const unsigned x_role=som_actor_class()<SOM_DISCIPLINE_COUNT?
            som_disc_x_role(som_actor_class()):SOM_X_SPELLS;
        uint8_t *xram=wram&&som_pad1_member_in(wram)==som_actor?wram:NULL;
        if(!(current&x_bit))super_x_latch=0;
        /* Darkness classes: Down, Down + X casts darkness, Up, Up + X snuffs
         * the lanterns (som_stealth.h); X stays theirs until let go. */
        if(!(current&x_bit))dark_x_latch=0;
        if(xram&&(pressed&x_bit)&&!ring_ai_enabled&&!som_manual_disciplines&&
           !(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress&&
           som_stealth_class(som_actor_class())){
            const int dd=dda_down_prev&&dda_down_last-dda_down_prev<=SOM_DDA_FRAMES&&
                frame_number-dda_down_last<=SOM_DDA_FRAMES;
            const int uu=uux_up_prev&&uux_up_last-uux_up_prev<=SOM_DDA_FRAMES&&
                frame_number-uux_up_last<=SOM_DDA_FRAMES;
            if(dd){dark_x_latch=1;dda_down_prev=dda_down_last=0;som_shade_start(xram);}
            else if(uu){dark_x_latch=1;uux_up_prev=uux_up_last=0;som_snuff_toggle(xram);}
        }
        if(dark_x_latch){x_spell_blocked=1;x_tap_armed=0;}
        else if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           som_super_valid(som_actor_class())&&
           (current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress&&
           ((pressed&x_bit)?som_super_x(xram,som_actor):super_x_latch)){
            super_x_latch=1;x_spell_blocked=1;x_tap_armed=0;
        }else if(x_role==SOM_X_THIRD_WEAPON){
            /* Weapon Flow: X equips the third weapon and attacks with it
             * (the game sees B, so holding X charges it). */
            if(xram&&(current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress){
                const unsigned want=som_disc_third_weapon(som_actor_class());
                const int result=SOM_ACT(xram)[0x1E4]==want?SOM_EQUIP_OK:
                    som_actor?som_equip_ally_weapon(xram,som_actor,want):
                    (pressed&x_bit)?som_equip_weapon(xram,want):som_equip_weapon_direct(xram,want);
                if(result==SOM_EQUIP_OK)x_weapon_swap=1;else x_spell_blocked=1;
            }
        }else if(x_role==SOM_X_FLYING_KICK){
            /* Martial Arts: X is Intercept (the game never sees X); the
             * flying kick was X until 2026-11-27. */
            if(xram&&(current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress){
                x_spell_blocked=1;
                if(pressed&x_bit)som_intercept_x(xram);
            }
        }else if(x_role>=SOM_X_HOLY_WATER){
            /* Hunter, Necromancer, Artificer, Mentalist: X is the class move.
             * Artificer: a tap (on release) is the bomb, a hold a portal. */
            const int artificer=som_actor_class()==SOM_DISC_ARTIFICER;
            if(xram&&(current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress){
                x_spell_blocked=1;
                if(!artificer){if(pressed&x_bit)som_class_x(xram);}
                else if(pressed&x_bit){x_press_frame=frame_number;portal_x_used=0;x_tap_armed=1;}
                else if(x_tap_armed&&!portal_x_used&&frame_number-x_press_frame>=SOM_PORTAL_HOLD_FRAMES){
                    portal_x_used=1;som_portal_place(xram);
                }
            }else if(artificer&&x_tap_armed&&xram&&(last_physical_buttons&x_bit)&&!(current&x_bit)&&
                     !(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress&&!x_l2_chord){
                if(!portal_x_used)som_class_x(xram);
                portal_x_used=0;
            }
        }else if(x_role==SOM_X_IAI){
            /* Bushido: release X for Iaijutsu, katana charge level 3; held
             * SOM_X_HOLD_FRAMES or longer, level 4. No spells. */
            if(xram&&(current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress){
                x_spell_blocked=1;
                if(pressed&x_bit){x_press_frame=frame_number;x_cycled=0;x_tap_armed=1;}
                else if(x_tap_armed&&!x_cycled&&frame_number-x_press_frame>=SOM_X_HOLD_FRAMES){
                    x_cycled=1;
                    som_overlay_say(&overlay,"^Iaijutsu|level 4: release X",SOM_MESSAGE_FRAMES/2u);
                }
            }else if(x_tap_armed&&xram&&(last_physical_buttons&x_bit)&&!(current&x_bit)&&
                     !(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress&&!x_l2_chord){
                som_iai_start(x_cycled?SOM_IAI_HELD_LEVEL:SOM_IAI_LEVEL);
                x_cycled=0;
            }
        }else
        /* Tap X: cast on release. Hold X: next spell every 0.5 s. */
        if(xram&&(current&x_bit)&&!(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress){
            x_spell_blocked=1;
            if(pressed&x_bit){x_press_frame=frame_number;x_cycled=0;x_tap_armed=1;}
            else if(x_tap_armed&&frame_number-x_press_frame>=SOM_X_HOLD_FRAMES){
                som_next_spell();x_cycled=1;x_press_frame=frame_number;
                char text[64];
                snprintf(text,sizeof(text),"^%s|tap X: cast",
                         som_class_spell_label(som_actor_class(),som_current_spell()));
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
            }
        }else if(x_tap_armed&&xram&&(last_physical_buttons&x_bit)&&!(current&x_bit)&&
                 !(current&(l2_bit|r2))&&!retired_ring_chord&&!special_suppress&&!x_l2_chord){
            if(!x_cycled){
                if(som_actor_class()==SOM_DISC_NINJUTSU&&evade_a_hidden){
                    x_cast_at=frame_number+SOM_X_A_WINDOW;x_cast_spell=som_current_spell();
                }else som_cast_spell_by(xram,som_actor,som_current_spell());
            }
            x_cycled=0;
        }
        if(x_cast_at&&frame_number>=x_cast_at){
            x_cast_at=0;
            if(xram&&som_actor_class()==SOM_DISC_NINJUTSU)som_cast_spell_by(xram,som_actor,x_cast_spell);
        }
        /* L2+X: Whirlwind, Shadowstep or Volley. */
        if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           (som_actor_class()==SOM_DISC_SWORD||som_actor_class()==SOM_DISC_ROGUE||
            som_actor_class()==SOM_DISC_ARCHER||som_actor_class()==SOM_DISC_HUNTER||
            som_actor_class()==SOM_DISC_ARTIFICER||som_actor_class()==SOM_DISC_NECRO)&&
           (current&l2_bit)&&(current&x_bit)&&!(current&r2)&&!special_suppress){
            x_spell_blocked=1;
            if(pressed&x_bit){som_attack_request(som_actor%SOM_PARTY_MEMBERS,(uint16_t)(current&dpad));som_class_move(xram);}
        }
        /* Mentalist: L2+X pulls a native unopened chest toward the hero.
         * X without L2 remains Mind Control. */
        if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           som_actor_class()==SOM_DISC_PSIONICS&&
           (current&l2_bit)&&(current&x_bit)&&!(current&r2)&&!special_suppress){
            x_spell_blocked=1;
            if(pressed&x_bit){if(current&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))som_psi_anchor_use(xram,som_actor);else if(current&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))som_psi_horizon(xram,som_actor);else if(current&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))som_psi_fracture(xram,som_actor);else if(current&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))som_psi_borrow(xram,som_actor);else som_telekinesis_cast(xram);}
        }
        /* L2+X: Hundred Fists for the monk. */
        if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           som_actor_class()==SOM_DISC_MARTIAL&&
           (current&l2_bit)&&(current&x_bit)&&!(current&r2)&&!special_suppress){
            x_spell_blocked=1;
            if(pressed&x_bit)som_hundred_start(xram);
        }
        /* L2+X: Issen for the samurai (the game never sees that X). */
        if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           som_actor_class()==SOM_DISC_BUSHIDO&&
           (current&l2_bit)&&(current&x_bit)&&!(current&r2)&&!special_suppress){
            x_spell_blocked=1;
            if(pressed&x_bit)som_issen_start(xram);
        }
        /* L2+X: Shunshin no Jutsu (a clone on each side) for a ninja with a
         * short-range weapon in hand; the game never sees that X. Every
         * other case keeps L2+X reaching the game. */
        if(xram&&!ring_ai_enabled&&!som_manual_disciplines&&
           som_actor_class()==SOM_DISC_NINJUTSU&&som_weapon_short_range(SOM_ACT(xram)[0x1E4])&&
           (current&l2_bit)&&(current&x_bit)&&!(current&r2)&&!special_suppress){
            x_spell_blocked=1;
            if((pressed&x_bit)&&som_shunshin_start(xram))
                fprintf(stderr,"[som-ai] SHUNSHIN from L2+X\n");
        }
        if(!(current&x_bit))x_l2_chord=x_tap_armed=0;
        uint8_t *ring_ram=som_live_wram();
        const uint16_t menu_pressed=pressed;
        ring_hidden=som_ring_open_idle(ring_ram)?1u<<RETRO_DEVICE_ID_JOYPAD_START:0u;
        /* The settings ring (the ACT icon) keeps the player (2026-11-27:
         * "make it so you cannot press up or down"): Up/Down would turn to
         * the item and weapon rings. Submenus (Equip, Status) still get them. */
        if(ring_hidden&&ring_ram[0x1809]==2u)
            ring_hidden|=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN));
        const int ring_party=!ring_ai_enabled&&!som_manual_disciplines&&!menu_hold_until_release&&
            (pressed&b_bit)&&som_ring_on_classes(ring_ram);
        if(ring_party){
            som_manual_disciplines=1;
            disciplines.open=1;
            disciplines.who=(uint8_t)(ring_ram[0x1808]<SOM_PARTY_MEMBERS?ring_ram[0x1808]:0u);
            {const unsigned cls=som_disc_member_class(&disciplines,disciplines.who);
             disciplines.cursor=som_disc_row_of(&disciplines,cls);disciplines.grab=0;}
            switch_spoiled=1;menu_hold_until_release=1;
            fprintf(stderr,"[som-ai] PARTY menu opened from the ring (%s)\n",
                    som_party_names[disciplines.who]);
        }
        /* The field's R3 press becomes the native ring's Y pulse. */
        const uint16_t class_start=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_R3);
        if(!(current&class_start))start_ring_held=0;
        if(ring_party){
            /* Opened from the ring this frame: that press is not a menu choice. */
        }else if(!ring_ai_enabled && !som_manual_disciplines && som_overlay_field() &&
           (pressed&class_start)){
            start_ring_held=1;start_ring_until=frame_number+SOM_START_RING_FRAMES;
            fprintf(stderr,"[som-ai] R3 opens the ring\n");
        }else if(som_manual_disciplines&&class_guide_open&&menu_pressed){
            const unsigned select=1u<<RETRO_DEVICE_ID_JOYPAD_SELECT;
            const unsigned back=1u<<RETRO_DEVICE_ID_JOYPAD_A;
            const unsigned up=(1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT);
            const unsigned down=(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT);
            if(menu_pressed&(select|back))class_guide_open=0;
            else if(menu_pressed&up)
                disciplines.cursor=(disciplines.cursor+SOM_DISCIPLINE_COUNT-1u)%SOM_DISCIPLINE_COUNT;
            else if(menu_pressed&down)
                disciplines.cursor=(disciplines.cursor+1u)%SOM_DISCIPLINE_COUNT;
        }else if(som_manual_disciplines&&!jukebox.open&&!perk_menu.open&&!gear_menu.open&&!disciplines.grab&&
                 !act_ai&&(menu_pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_SELECT))){
            class_guide_open=1;
        }else if(som_manual_disciplines && menu_pressed &&
                 (menu_pressed&((1u<<RETRO_DEVICE_ID_JOYPAD_L)|(1u<<RETRO_DEVICE_ID_JOYPAD_R)))&&
                 !jukebox.typing){
            /* L1/R1: CLASSES, PERKS, GEAR, MUSIC, AI ACTIONS, COMBAT, QUEST. */
            if(!jukebox_ready){som_juke_init(&jukebox);jukebox_ready=1;}
            const unsigned pages=4u+SOM_GAMBIT_PAGES;
            unsigned page=act_ai?4u+gambits.page:jukebox.open?3u:gear_menu.open?2u:perk_menu.open?1u:0u;
            page=(page+((menu_pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_R))?1u:pages-1u))%pages;
            if(page==1u&&!perk_menu.open){perk_menu.who=disciplines.who%SOM_PARTY_MEMBERS;perk_menu.note[0]=0;}
            if(page==2u&&!gear_menu.open){gear_menu.who=disciplines.who%SOM_PARTY_MEMBERS;gear_menu.row=0;}
            disciplines.open=page==0u;perk_menu.open=page==1u;gear_menu.open=page==2u;
            jukebox.open=page==3u;act_ai=page>=4u;
            gambits.open=gambits.resting=act_ai;
            if(act_ai){gambits.page=page-4u;gambits.cursor=0;}
            if(jukebox.open)som_juke_refresh();
        }else if(som_manual_disciplines&&menu_pressed&&act_ai){
            const int result=som_gambit_press(&gambits,menu_pressed);
            if(result==SOM_GAMBIT_CLOSED){
                act_ai=0;gambits.resting=0;som_manual_disciplines=0;disciplines.open=0;
            }else som_gambit_result(result);
        }else if(som_manual_disciplines && menu_pressed && gear_menu.open){
            const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS;
            const unsigned cls=som_disc_member_class(&disciplines,who);
            int dir=0;
            const int r=som_gear_press(&gear_menu,menu_pressed,cls,&dir);
            if(r==SOM_GEAR_CLOSED){
                gear_menu.open=0;disciplines.open=0;som_manual_disciplines=0;
                fprintf(stderr,"[som-ai] MANUAL DISCIPLINES closed\n");
            }else if(r==SOM_GEAR_STYLE){
                som_style_cycle((int)((styles.selected[cls]+(dir<0?SOM_STYLES_PER_CLASS-1u:1u))%SOM_STYLES_PER_CLASS),who);
            }else if(r==SOM_GEAR_THROW){
                const unsigned n=som_gear_throw_count(cls);
                gear_throw[cls]=(uint8_t)((gear_throw[cls]+(dir<0?n-1u:1u))%n);
                som_gear_save();
                fprintf(stderr,"[som-ai] GEAR %s %s throws: %s\n",som_party_names[who],som_discipline_names[cls],
                        som_gear_throws[cls][gear_throw[cls]]);
            }
        }else if(som_manual_disciplines && menu_pressed && perk_menu.open){
            uint16_t id=0;
            const int r=som_pmenu_press(&perk_rt,&perk_menu,menu_pressed,&id);
            const unsigned who=perk_menu.who%SOM_PARTY_MEMBERS;
            if(r==SOM_PMENU_CLOSED){
                perk_menu.open=0;disciplines.open=0;som_manual_disciplines=0;
                fprintf(stderr,"[som-ai] MANUAL DISCIPLINES closed\n");
            }else if(r==SOM_PMENU_EQUIP||r==SOM_PMENU_UNEQUIP){
                const SomPerkDef *d=som_perk_def_by_id(id);
                if(r==SOM_PMENU_UNEQUIP){
                    som_prt_unequip(&perk_rt,who,id);
                    snprintf(perk_menu.note,sizeof(perk_menu.note),"%.24s off",d?d->name:"?");
                }else{
                    const SomPerkUnlockView v=som_perk_rt_view(som_live_wram(),who);
                    const int e=som_prt_equip(&perk_rt,who,id,&v);
                    snprintf(perk_menu.note,sizeof(perk_menu.note),"%s",e==SOM_PEQ_OK?"Equipped":som_peq_names[e]);
                }
                fprintf(stderr,"[som-ai] PERKS %s %u %s: %s\n",som_party_names[who],(unsigned)id,
                        d?d->name:"?",perk_menu.note);
            }
        }else if(som_manual_disciplines && menu_pressed && jukebox.open){
            char request[160];
            if(!jukebox.typing&&(menu_pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_A))){
                jukebox.open=0;disciplines.open=0;som_manual_disciplines=0;
                fprintf(stderr,"[som-ai] MANUAL DISCIPLINES closed\n");
            }else if(som_juke_press(&jukebox,menu_pressed,request,sizeof(request)))
                som_juke_send(request);
        }else if(som_manual_disciplines && menu_pressed){
            int result=som_disc_press(&disciplines,menu_pressed);
            if(result==SOM_DISC_CLOSED){
                som_manual_disciplines=0;
                fprintf(stderr,"[som-ai] MANUAL DISCIPLINES closed\n");
            }else if(result==SOM_DISC_SELECTED){
                som_disc_save();
                som_class_selected();
                fprintf(stderr,"[som-ai] DISCIPLINE selected=%u (saved)\n",
                        (unsigned)som_actor_class());
            }else if(result==SOM_DISC_PARTY_SELECTED)som_party_class_saved();
            else if(result==SOM_DISC_LOCKED)fprintf(stderr,"[som-ai] CLASS locked\n");
            else if(result==SOM_DISC_ORDERED){
                som_disc_save();
                fprintf(stderr,"[som-ai] CLASS ORDER saved\n");
            }
        }
        if(act_ai&&!som_manual_disciplines){act_ai=0;gambits.open=0;gambits.resting=0;}
        if(perk_menu.open&&!som_manual_disciplines)perk_menu.open=0;
        if(gear_menu.open&&!som_manual_disciplines)gear_menu.open=0;
        if(jukebox.open&&frame_number%30u==0u)som_juke_refresh();
        {   /* A closed menu: hold the pad back from the game until let go. */
            if(menu_was_open&&!som_manual_disciplines)menu_hold_until_release=1;
            menu_was_open=som_manual_disciplines;
            if(menu_hold_until_release&&!som_manual_disciplines&&!current&&!pad2_raw)menu_hold_until_release=0;
        }
        if(recording)som_record_presses(pressed);
        if((pressed&(1u<<RETRO_DEVICE_ID_JOYPAD_R2))&&!ring_ai_enabled)
            fprintf(stderr,"[som-ai] GUARD R2 held\n");
        last_physical_buttons=current;
        if(test_enabled)som_guard_begin();
        if(current||pad2_raw){last_input_frame=frame_number;idle_started=0;}
        const uint16_t ai_switch=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L3);
        if(current&&!(current&~ai_switch)){
            if(!switch_holding){
                switch_holding=1;switch_hold_start=frame_number;
                switch_spoiled=ring_ai_enabled||armed;
            }
        }else if(current){
            switch_spoiled=1;                 /* another button joined in */
        }else if(switch_holding){
            switch_holding=0;
            if(!switch_spoiled&&frame_number-switch_hold_start>=SOM_SWITCH_HOLD_FRAMES){
                if(som_write_ring_ai_marker()){
                    ring_ai_enabled=1;ring_ai_grace_until=frame_number+30;
                    idle_started=1;
                    som_overlay_say(&overlay,"AI ON|any button: gambits",SOM_MESSAGE_FRAMES);
                    fprintf(stderr,"[som-ai] SWITCH-HOLD AI START signal ready at %s\n",
                        ring_ai_file);
                }else fprintf(stderr,"[som-ai] SWITCH-HOLD AI start signal failed\n");
            }
        }
        /* The bridge removes the marker when it stops (safety stop, game
         * exit): never keep swallowing the player's buttons after that. */
        if(!direct_transport&&ring_ai_enabled&&frame_number%30u==0&&access(ring_ai_file,F_OK)!=0){
            ally_order.until=0;
            ring_ai_enabled=0;gambits.open=0;disciplines.open=0;
            som_overlay_say(&overlay,"AI stopped|you play",SOM_MESSAGE_FRAMES);
            fprintf(stderr,"[som-ai] AI marker gone: controls back to the player\n");
        }
        const uint16_t gambit_buttons=(uint16_t)(pressed|pad2_pressed);
        /* Either pad: the pad order shifts, so "player 2's" pad can be slot 1. */
        const uint16_t quit_chord=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_START)|
                                             (1u<<RETRO_DEVICE_ID_JOYPAD_L2));
        const int p1_quit=(current&quit_chord)==quit_chord&&(pressed&quit_chord);
        const int p2_quit=(pad2_raw&quit_chord)==quit_chord&&(pad2_pressed&quit_chord);
        if(ring_ai_enabled&&(p1_quit||p2_quit)&&frame_number>=ring_ai_grace_until){
            /* A player deliberately holds L2 and presses Start to exit AI;
             * Start alone stays swallowed and cannot interrupt a session. */
            ally_order.until=0;
            ring_ai_enabled=0;gambits.open=0;disciplines.open=0;
            som_manual_disciplines=0;jukebox.open=0;perk_menu.open=0;gear_menu.open=0;
            unlink(ring_ai_file);
            som_overlay_say(&overlay,"You play|L2 + Start stopped AI",SOM_MESSAGE_FRAMES);
            fprintf(stderr,"[som-ai] PLAYER %d L2+START: controls back to the player\n",p1_quit?1:2);
        }else if(ring_ai_enabled&&gambit_buttons&&frame_number>=ring_ai_grace_until){
            /* Shoulder tabs switch the overlay page, never reach the game. */
            const uint16_t tabs=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_L)|
                                           (1u<<RETRO_DEVICE_ID_JOYPAD_R));
            if(gambit_buttons&tabs){
                som_gambit_turn_page(&gambits,(gambit_buttons&(1u<<RETRO_DEVICE_ID_JOYPAD_R))!=0);
                gambits.open=1;
            }else som_gambit_result(som_gambit_press(&gambits,gambit_buttons));
        }
        if(autonomous_mode && current && !som_manual_disciplines){
            autonomous_mode=0;armed=0;cancelled=1;
            fprintf(stderr,"[som-ai] AUTO STOP physical controller takeover\n");
        }
    }
    /* Check all physical buttons before injecting input, regardless of which
     * individual IDs the emulator requests in this frame. */
    if(armed&&!cancelled&&!completed&&on_turbo&&physical_state&&!ring_ai_enabled)
        for(unsigned id=0;id<16;id++)
            if(physical_state(0,RETRO_DEVICE_JOYPAD,0,id)){
                cancelled=1;armed=0;autonomous_mode=0;ally_order.until=0;
                fprintf(stderr,"[som-ai] physical controller override on frame %lu\n",frame_number);
                break;
            }
}

/* Candidate RAM offsets are for original SoM, UNVERIFIED on Turbo.
 * Read only and print raw bytes, never treat as validated state. */
static void som_snapshot(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    size_t size=backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||size<SOM_MENU_SCAN_START+SOM_MENU_SCAN_LENGTH){
        fprintf(stderr,"[som-ai] RAM unavailable or too small (size=%lu)\n",(unsigned long)size);
        return;
    }
    fprintf(stderr,"[som-ai] CANDIDATE frame=%lu size=%lu 7E180B=%02x 7E1846=%02x 7E1847=%02x (unverified Turbo)\n",
        frame_number,(unsigned long)size,ram[0x180b],ram[0x1846],ram[0x1847]);
    if(!som_have_previous_menu){
        memcpy(som_previous_menu,ram+SOM_MENU_SCAN_START,SOM_MENU_SCAN_LENGTH);
        som_have_previous_menu=1;
        fprintf(stderr,"[som-ai] MENU BASELINE frame=%lu range=7E1800..7E19FF; snapshot again after one controlled change\n",frame_number);
        return;
    }
    unsigned changed=0,printed=0;
    for(unsigned i=0;i<SOM_MENU_SCAN_LENGTH;i++){
        uint8_t now=ram[SOM_MENU_SCAN_START+i],before=som_previous_menu[i];
        if(now==before)continue;
        changed++;
        if(printed<48){
            fprintf(stderr,"[som-ai] MENU DIFF 7E%04X %02X->%02X\n",
                SOM_MENU_SCAN_START+i,(unsigned)before,(unsigned)now);
            printed++;
        }
    }
    fprintf(stderr,"[som-ai] MENU DIFF SUMMARY frame=%lu changed=%u printed=%u range=7E1800..7E19FF\n",
        frame_number,changed,printed);
    memcpy(som_previous_menu,ram+SOM_MENU_SCAN_START,SOM_MENU_SCAN_LENGTH);
}

/* Publish one complete raw WRAM image for the read-only SkyLoft observer.
 * Writing a temporary file and renaming it prevents SSH readers from seeing
 * a partially written frame. This never writes to emulator or game memory. */
static int som_export_wram(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    size_t size=backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||size!=SOM_WRAM_SIZE)return 0;
    int output_fd=open(wram_temp_file,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(output_fd<0)return 0;
    FILE *output=fdopen(output_fd,"wb");
    if(!output){close(output_fd);unlink(wram_temp_file);return 0;}
    int ok=fwrite(ram,1,SOM_WRAM_SIZE,output)==SOM_WRAM_SIZE;
    /* Readers only need the atomic rename; no fsync, so ten snapshots per
     * second never force flash writes if /tmp is not a RAM disk. */
    if(ok)ok=fflush(output)==0;
    if(fclose(output)!=0)ok=0;
    if(ok)ok=rename(wram_temp_file,wram_file)==0;
    if(!ok)unlink(wram_temp_file);
    return ok;
}

static int som_write_ring_ai_marker(void){
    if(direct_transport)return 1;
    int fd=open(ring_ai_file,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
    if(fd<0)return 0;
    static const char enabled[]="enabled\n";
    int ok=write(fd,enabled,sizeof(enabled)-1)==(ssize_t)(sizeof(enabled)-1);
    if(ok)ok=fsync(fd)==0;
    if(close(fd)!=0)ok=0;
    if(!ok)unlink(ring_ai_file);
    return ok;
}

/* The existing Action Grid remains unmodified. Confirming its currently
 * selected 4x4 cell is an otherwise harmless gesture that requests external
 * AI control. Changing cells continues to configure the game's native AI. */
static void som_ring_ai_tick(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    int ring_open=ram[0x007D]==1;
    int action_grid=ring_open&&ram[0xA20F]==4;
    int selector=action_grid&&(ram[0xA212]&0x20)!=0;
    uint8_t cell=ram[0xA136]&0x0F;
    if(selector&&!ring_ai_selector_open)ring_ai_initial_cell=cell;
    if(!selector&&ring_ai_selector_open&&action_grid&&cell==ring_ai_initial_cell){
        ring_ai_pending=1;
        fprintf(stderr,"[som-ai] RING AI requested from unchanged Action Grid cell %u\n",
            (unsigned)cell);
    }
    ring_ai_selector_open=selector;
    if(ring_ai_pending&&!ring_open){
        ring_ai_pending=0;
        if(som_write_ring_ai_marker()){
            ring_ai_enabled=1;ring_ai_grace_until=frame_number+30;
            fprintf(stderr,"[som-ai] RING AI START signal ready at %s\n",ring_ai_file);
        }else fprintf(stderr,"[som-ai] RING AI start signal failed\n");
    }
}
static void som_idle_tick(void){
    if(!test_enabled||!game_loaded||!on_turbo||idle_started||ring_ai_enabled||armed)return;
    if(frame_number-last_input_frame<SOM_IDLE_AUTOSTART_FRAMES)return;
    if(frame_number%SOM_MESSAGE_POLL_FRAMES)return;
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    if(ram[0x007D]==1)return;            /* ring menu open: retry when closed */
    idle_started=1;
    if(access(idle_disable_file,F_OK)==0)return;
    if(som_write_ring_ai_marker()){
        ring_ai_enabled=1;ring_ai_grace_until=frame_number+30;
        fprintf(stderr,"[som-ai] IDLE AI START after %lu frames without input\n",
            frame_number-last_input_frame);
    }else fprintf(stderr,"[som-ai] IDLE AI start signal failed\n");
}
/* EXPERIMENTAL, the proxy's only game-memory write: copy one live monster
 * object (0x200 bytes, slots 7EE600/E800/EA00 per cidwel/som-decomp) into an
 * empty monster slot, 32 px to the right. A full emulator snapshot is taken
 * first; "undo_spawn" restores it exactly. The game's own spawner ($C0:DE3B)
 * is not called, so engine bookkeeping outside the slot is not updated. */
#define SOM_MONSTER_BASE 0xE600u
#define SOM_OBJECT_SIZE 0x200u
/* What the game's spawner sets up per monster slot, measured live on Turbo
 * 2026-11-14 (native spawns into slots 1 and 3, map 130): a sprite tile
 * buffer at 7E:5000 + slot*0x1000, a 16-colour sprite palette in the CGRAM
 * shadow at 7E:DFA0 + slot*0x20 (sprite palettes 5..7), and object fields
 * that point at them (VRAM tile numbers/addresses, OAM palette attribute
 * +0x8B = 0x2A/0x2C/0x2E, palette address +0xF8). A copy must keep the
 * target slot's own fields and get the source's tiles and colours, or it
 * draws from the wrong slot or not at all. */
#define SOM_MONSTER_GFX 0x5000u
#define SOM_MONSTER_GFX_SIZE 0x1000u
#define SOM_MONSTER_PALETTE 0xDFA0u
#define SOM_MONSTER_PALETTE_SIZE 0x20u
#define SOM_MIND_WORKING_ROW(slot) (0x0700u+32u*(5u+(unsigned)(slot)))  /* CGRAM working copy */
static const uint8_t som_slot_fields[]={0x6C,0x6E,0x86,0x8A,0x92,0x96,0x9A,0x9E,0xA2,0xA6,
    0xAA,0xAE,0xB2,0xB6,0xD2,0xD6,0xDA,0xF8,0xFA};   /* 16-bit fields */
#define SOM_CLONE_WAIT_FRAMES 600ul           /* slots refill ~3 s after a kill */
static unsigned long clone_pending_until;
static int clone_no_slot,last_clone_target=-1;
/* The OAM shadow 7E:0800-0A1F as it was when this frame started: the game
 * builds the next frame's sprites during the frame, so at video time the
 * live shadow is a frame ahead of the picture (and of the hero tiles the
 * NMI uploaded). Clones and trails draw from this copy (headless trace
 * 2026-11-23: the live shadow matched the following frame's picture). */
static uint8_t oam_shown[0x220];
static int oam_shown_valid;
/* Familiar (src/som_familiar.h): a clone bound to fight for the hero. Its
 * monster slot (1..3) is published for the SkyLoft bridge, which must not
 * attack it. */
#define SOM_FAMILIAR_FILE "/tmp/flxtr-som-familiar"
static const char *familiar_file=SOM_FAMILIAR_FILE;
static int familiar_pending;
/* Carried between maps: saved every second while it is with the hero and
 * restored into an empty slot once the new map has settled. */
static SomFamiliarCarry familiar_carry;
static SomFamiliarCarry clone_source_art; /* captured before mutating destination */
static int familiar_is_native_control; /* Mind Control never repaints native art */
/* Necromancy's Raise Dead (player, 2026-11-23: "copy the zombies as thats
 * what Necromancers undead should look like ... depending on what type of
 * creature he revives"): the raised familiar becomes one of the game's own
 * undead. The game re-skins a live monster itself: a new id in +0x180 /
 * +0x1E7 and bit 0 of the request byte +0x1FA make $C1:939C load that id's
 * program, palette ($C8:1000 + id * 30) and art (descriptor $D0:0000 +
 * id * 16, frames streamed from ROM), on any map (som-decomp
 * refresh_actor_graphics_status_and_controller.s, load_actor_map_*.s; the
 * game's own form change, status 0x0800, uses it). Headless 2026-11-23:
 * Zombie 0x12, Beast Zombie 0x35, Ghoul 0x36, Ghost 0x30, Specter 0x09
 * all drew cleanly in a rabite slot (som-decomp numbers monsters in hex). */
#define SOM_UNDEAD_ZOMBIE 0x12u
#define SOM_UNDEAD_BEAST 0x35u
#define SOM_UNDEAD_GHOUL 0x36u
#define SOM_UNDEAD_GHOST 0x30u
#define SOM_UNDEAD_SPECTER 0x09u
static unsigned familiar_undead;          /* 0, or the undead id it wears */
static unsigned som_undead_for(int species){
    switch(species){
    case 0x09:case 0x12:case 0x30:case 0x35:case 0x36:return (unsigned)species;
    /* animals and crawlers: the rotting hound */
    case 0x00:case 0x10:case 0x14:case 0x16:case 0x18:case 0x24:case 0x28:case 0x31:
    case 0x32:case 0x34:case 0x43:case 0x45:case 0x47:case 0x49:case 0x50:
        return SOM_UNDEAD_BEAST;
    /* mushrooms, flowers, drops, pumpkins, vegetables: the ghoul */
    case 0x02:case 0x04:case 0x08:case 0x17:case 0x22:case 0x27:case 0x38:case 0x39:
    case 0x40:case 0x42:
        return SOM_UNDEAD_GHOUL;
    /* flyers: a ghost */
    case 0x01:case 0x13:case 0x15:case 0x29:return SOM_UNDEAD_GHOST;
    /* magic things (books, swords, eyes, imps): a specter */
    case 0x07:case 0x21:case 0x23:case 0x33:case 0x37:case 0x46:case 0x51:
        return SOM_UNDEAD_SPECTER;
    default:return SOM_UNDEAD_ZOMBIE;           /* goblins, thugs, knights, ninjas */
    }
}
static const char *som_undead_name(unsigned id){
    return id==SOM_UNDEAD_BEAST?"Beast Zombie":id==SOM_UNDEAD_GHOUL?"Ghoul":
           id==SOM_UNDEAD_GHOST?"Ghost":id==SOM_UNDEAD_SPECTER?"Specter":"Zombie";
}
/* Turns the familiar in `slot` into its undead form through the game's
 * own refresh (next combat tick). */
static void som_familiar_raise_undead(uint8_t *ram,int slot){
    if(!ram||slot<0||slot>2||!familiar_undead)return;
    uint8_t *o=ram+0xE600u+0x200u*(unsigned)slot;
    o[0x180]=o[0x1E7]=(uint8_t)familiar_undead;
    o[0x011]=0;o[0x01C]=0;o[0x030]=0xFF;
    o[0x1FA]|=0x01u;
    char text[40];snprintf(text,sizeof(text),"^Rise, %s!",som_undead_name(familiar_undead));
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] UNDEAD familiar in slot %d rises as %s (id 0x%02X)\n",
            slot+1,som_undead_name(familiar_undead),familiar_undead);
}
static unsigned long familiar_arrived;
#define SOM_FAMILIAR_SETTLE_FRAMES 60ul
static void som_familiar_bind(void);
/* summon_boss: a saved monster (object, its slot's sprite tiles, palette;
 * built on SkyLoft from a BossRecorder capture) comes as a familiar. While
 * SOM_SUMMON_ANYONE_FILE exists anyone may summon (test override for the
 * summoner rule); delete it to restore the rule. */
#define SOM_SUMMON_FILE "/home/apps/retroarch/cores/experimental/som_summon.bin"
#define SOM_SUMMON_ANYONE_FILE "/home/apps/retroarch/cores/experimental/som_ai_summon_anyone"
static const char *summon_file=SOM_SUMMON_FILE;
static const char *summon_anyone_file=SOM_SUMMON_ANYONE_FILE;
static int som_summon_allowed(const uint8_t *ram){
    if(access(summon_anyone_file,F_OK)==0)return 1;
    if(disciplines.selected==SOM_DISC_SUMMONING||disciplines.selected==SOM_DISC_NECRO||
       disciplines.selected==5u)return 1;                  /* Dark Arts: a shadow pact */
    return ram&&som_familiar_summoner(ram+0xE000);
}
static int som_summon_boss(void);
/* Candy without the ring menu. A live trace of a ring Candy use (2026-11-14)
 * showed the menu requesting the heal through the hero's pending-healing
 * byte +0x1F3 (100 = Candy), which the game applies itself on the hero's
 * next update, like pending damage +0x1F1. Inventory bytes at 7E:CC48 are
 * (count*2)<<4 | item id (Candy = 0). Only with 2+ Candies: what the game
 * does with an emptied ring slot is not verified, so the last Candy is
 * left to the ring macro. */
#define SOM_CANDY_HEAL 100u
/* Give an unowned weapon, as the published Pro Action Replay codes do:
 * owned weapons are 7E:CC54 + type (0xFF = not owned; low bits tier, bit 6
 * held by the boy; e.g. 7ECC5548 = Mana Sword). Live 2026-11-14: only the
 * sword (0x40) is owned. Gives tier 0, not equipped; never changes an owned
 * weapon. A full undo snapshot is taken first (undo_spawn). */
static const char *const som_weapon_types[8]={"glove","sword","axe","spear","whip","bow",
    "boomerang","javelin"};
static int som_take_undo(void);
static uint8_t *som_vram(void);
/* Switching weapons without the ring.
 *
 * Why the earlier direct switch garbled the weapon: the game's equip refresh
 * ($C0:EA19 -> $C0:EA41, cidwel/som-decomp) does more than set the hero's
 * weapon type. It also points the hero at that weapon's frame/script tables
 * and expands the weapon's 64 effect tiles from ROM bank $D4 into the hero's
 * WRAM buffer 7E:2000 (boy). The game then streams that buffer into OBJ
 * tiles 0x144+ every frame. Switching without refilling the buffer drew the
 * new weapon's frames with the old weapon's tiles.
 *
 * Everything below is computed from the loaded ROM exactly as $C0:EA41 does
 * (unchanged in Turbo), with Turbo's own converter: Turbo re-encodes bank
 * $D4 as 16 bytes of (a,b) row pairs followed by 8 bytes of c per tile, and
 * its masked converter ($C1:C5D1) writes planes a/b/c & ~(b&c), plane 3 = 0.
 * Verified 2026-11-14 against the live trace: the computed sword buffer
 * equals 7E:2000 byte for byte. At runtime the model must reproduce the
 * game's own buffer and table pointers for the held weapon before any
 * direct switch is allowed (fail closed). */
static const uint8_t *som_rom;
static size_t som_rom_size;
static int weapon_gfx_verified;
static unsigned long weapon_gfx_last_check;
#define SOM_WEAPON_TILES 0x40u
#define SOM_WEAPON_BUF 0x2000u          /* boy's effect-tile buffer */
#define SOM_HERO_EFFECT_BYTES (SOM_WEAPON_TILES*32u)
static const uint8_t *som_rom_at(uint32_t snes,size_t length){
    if(!som_rom||snes<0xC00000u||snes>0xFFFFFFu)return NULL;
    const size_t header=som_rom_size%0x8000u==512u?512u:0u;
    const size_t offset=header+(size_t)(snes-0xC00000u);
    if(offset>som_rom_size||length>som_rom_size-offset)return NULL;
    return som_rom+offset;
}
/* The running ROM without a copier header, for som_art_gen.h. */
static const uint8_t *som_art_rom(size_t *size){
    const size_t header=som_rom_size%0x8000u==512u?512u:0u;
    if(!som_rom||som_rom_size<=header)return NULL;
    *size=som_rom_size-header;
    return som_rom+header;
}
static void som_cartwheel_load(void){
    if(cartwheel_pack_tried)return;
    cartwheel_pack_tried=1;
    size_t size=0;
    const uint8_t *rom=som_art_rom(&size);
    SomArtOut art;
    if(rom&&som_art_hero_moves(rom,size,&art)){
        cartwheel_pack=art.data;cartwheel_pack_size=art.n;
        fprintf(stderr,"[som-ai] Hero moves made from the ROM (%lu bytes)\n",(unsigned long)art.n);
        return;
    }
    som_load_pack_file(SOM_CARTWHEEL_PACK_FILE,"Hero moves",&cartwheel_pack,&cartwheel_pack_size);
}
/* Turbo's plane converters, one per hero ($C1:C599 picks by actor): the
 * boy's masked ($C1:C5D1), the girl's xor ($C1:C731), the sprite's
 * inverted ($C1:C8A9), each into its own buffer 7E:2000 + who*0x1000.
 * Read from the Turbo ROM's code and checked byte for byte against all
 * three live buffers (2026-11-20). */
static int som_expand_effect_tiles_for(uint32_t source,unsigned tiles,uint8_t *out,unsigned who){
    const uint8_t *src=som_rom_at(source,(size_t)tiles*24u);
    if(!src||who>2u||((source&0xFFFFu)+tiles*24u)>0x10000u)return 0;
    for(unsigned t=0;t<tiles;t++){
        const uint8_t *s=src+t*24u;
        uint8_t *o=out+t*32u;
        for(unsigned y=0;y<8u;y++){
            const uint8_t a=s[2u*y],b=s[2u*y+1u],c=s[16u+y];
            const uint8_t keep=(uint8_t)~(b&c);
            if(who==0u){
                o[2u*y]=(uint8_t)(a&keep);o[2u*y+1u]=(uint8_t)(b&keep);
                o[16u+2u*y]=(uint8_t)(c&keep);o[17u+2u*y]=0;
            }else if(who==1u){
                const uint8_t ab=(uint8_t)(a^b);
                o[2u*y]=(uint8_t)~a;o[2u*y+1u]=ab;
                o[16u+2u*y]=(uint8_t)(~c&ab);o[17u+2u*y]=(uint8_t)((a&b)^c);
            }else{
                o[2u*y]=(uint8_t)(a&keep);o[2u*y+1u]=(uint8_t)~b;
                o[16u+2u*y]=(uint8_t)(b^c);o[17u+2u*y]=keep;
            }
        }
    }
    return 1;
}
static int som_expand_effect_tiles(uint32_t source,unsigned tiles,uint8_t *out){
    return som_expand_effect_tiles_for(source,tiles,out,0u);
}
typedef struct {
    const uint8_t *row;                 /* 12-byte weapon row, D0:1000+12*row */
    uint8_t type,graphics;              /* +0x068, D030 (row byte 3) */
    uint16_t f065,f06a,f07e,f02a;
    uint8_t tiles[SOM_HERO_EFFECT_BYTES];
} SomWeaponModel;
/* $C0:EA41 for hero `who` (actor offset who*0x200). */
static int som_weapon_model_for(const uint8_t *hero,unsigned row,SomWeaponModel *m,unsigned who){
    if(!hero||!m||row>=72u||who>2u)return 0;
    const uint8_t *r=som_rom_at(0xD01000u+12u*row,12u);
    if(!r||r[0]>=8u||r[0]!=row/9u)return 0;
    const unsigned graphics=r[3];
    if(graphics>=0xEEu)return 0;        /* Turbo $E4:FE7C: alternate bank E4 */
    const unsigned g=graphics<4u?r[0]:graphics+0x12u;
    const uint8_t *table=som_rom_at(0xD4C000u+4u*g,4u);
    const uint8_t *frames=som_rom_at(0xD0FFD0u+2u*g,2u);
    if(!table||!frames)return 0;
    m->row=r;m->type=r[0];m->graphics=(uint8_t)graphics;
    const uint16_t e077=(uint16_t)(hero[0x077]|hero[0x078]<<8);
    m->f065=(uint16_t)(e077+240u*m->type);
    m->f06a=(uint16_t)(table[2]|table[3]<<8);
    m->f07e=(uint16_t)(0x1040u+(g<8u?g<<8:0u)+(who==2u?0x800u:0u));
    m->f02a=(uint16_t)(frames[0]|frames[1]<<8);
    const uint16_t source=(uint16_t)(24u*(unsigned)(table[0]|table[1]<<8));
    return som_expand_effect_tiles_for(0xD40000u+source,SOM_WEAPON_TILES,m->tiles,who);
}
static int som_weapon_model(const uint8_t *hero,unsigned row,SomWeaponModel *m){
    return som_weapon_model_for(hero,row,m,0u);
}
static uint16_t som_word(const uint8_t *p){return (uint16_t)(p[0]|p[1]<<8);}
static void som_put_word(uint8_t *p,uint16_t v){p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8);}
/* Does our model reproduce what the game itself loaded for the held weapon? */
static int som_weapon_gfx_matches(const uint8_t *ram){
    const uint8_t *hero=ram+0xE000u;
    static SomWeaponModel m;
    if(!som_weapon_model(hero,hero[0x1E3],&m)||hero[0x1E4]!=m.type)return 0;
    return hero[0x068]==m.type&&ram[0xD030]==m.graphics&&
        som_word(hero+0x065)==m.f065&&som_word(hero+0x06A)==m.f06a&&
        som_word(hero+0x07E)==m.f07e&&som_word(hero+0x02A)==m.f02a&&
        /* A scaled style blanks the buffer: its saved copy is the game's art. */
        memcmp(weapon_tiles_hidden[0]?weapon_native_tiles[0]:ram+SOM_WEAPON_BUF,m.tiles,
               sizeof(m.tiles))==0;
}
static int som_field_actor_idle(const uint8_t *ram,unsigned who){
    if(!ram||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]||
       ram[0x7D]==1||(ram[0xF1]&0x80))return 0;
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    return hero[0]==1&&!hero[0x1C]&&!hero[0x60]&&!hero[0x19B]&&!som_status_locked(hero);
}
static int som_field_idle(const uint8_t *ram){
    return som_field_actor_idle(ram,0u);
}
/* Once per session, while the hero stands in the field. */
static void som_weapon_gfx_verify_frame(const uint8_t *ram){
    if(weapon_gfx_verified||!som_rom||!som_field_idle(ram))return;
    if(weapon_gfx_last_check&&frame_number-weapon_gfx_last_check<30ul)return;
    weapon_gfx_last_check=frame_number;
    if(som_weapon_gfx_matches(ram)){
        weapon_gfx_verified=1;
        fprintf(stderr,"[som-ai] WEAPON art model verified against held %s\n",
                som_weapon_types[ram[0xE1E4]&7u]);
    }
}
/* $CC54+type bits 6-7: who holds that weapon, 0 nobody, 1 the boy, 2 the
 * girl, 3 the sprite (live 2026-11-20: the girl's glove 0x85, the sprite's
 * boomerang 0xC7). One holder per weapon: a class weapon another member
 * holds is shared without taking the mark from them. */
static void som_weapon_hold(uint8_t *owned,unsigned type,unsigned who){
    if(type>=8u||owned[type]==0xFF||(owned[type]&0xC0u))return;
    owned[type]=(uint8_t)(owned[type]|((who+1u)<<6));
}
static void som_weapon_release(uint8_t *owned,unsigned type,unsigned who){
    if(type>=8u||owned[type]==0xFF||((owned[type]>>6)&3u)!=who+1u)return;
    owned[type]&=0x3Fu;
}
/* A row with Str/Agi/Con/Int/Wis bonuses needs the full stat rebuild
 * ($C0:4530); refuse those rather than leave stats half-updated. */
static int som_weapon_row_plain(const uint8_t *r){return r[1]==0&&(r[2]&3u)==0;}
static void som_style_restore_attack(uint8_t *hero);
/* Why the last direct switch was refused (log and message). */
static const char *equip_refused_why="";
#define SOM_REFUSE(why) do{equip_refused_why=(why);return SOM_EQUIP_REFUSED;}while(0)
/* force: re-apply the held weapon's row (its owned tier changed). */
static int som_equip_weapon_row(uint8_t *ram,unsigned type,int force){
    if(!ram||type>=8u)return SOM_EQUIP_REFUSED;
    uint8_t *hero=ram+0xE000u;
    if(hero[0x1E4]==type&&!force)return SOM_EQUIP_OK;
    if(!som_field_idle(ram))return SOM_EQUIP_BUSY;
    uint8_t *owned=ram+0xCC54u;
    const unsigned current=hero[0x1E4];
    if(current>=8u)SOM_REFUSE("no weapon held");
    if(owned[type]==0xFF)SOM_REFUSE("not owned");
    if(!weapon_gfx_verified)SOM_REFUSE("art model not verified");
    const unsigned tier=owned[type]&0x0Fu;
    if(tier>8u)SOM_REFUSE("tier out of range");
    const unsigned row=type*9u+tier;
    const uint8_t *old_row=som_rom_at(0xD01000u+12u*hero[0x1E3],12u);
    static SomWeaponModel m;
    if(!old_row||hero[0x1E3]>=72u)SOM_REFUSE("held row unknown");
    if(!som_weapon_model(hero,row,&m))SOM_REFUSE("no art model for the row");
    if(!som_weapon_row_plain(old_row))SOM_REFUSE("held row has stat bonuses");
    if(!som_weapon_row_plain(m.row))SOM_REFUSE("new row has stat bonuses");
    const uint8_t *r=m.row;
    som_style_restore_attack(hero);     /* the row difference needs the game's value */
    /* Stats ($C0:4530 for a plain row): power and hit change by the row
     * difference; crit = 3*level + row crit, halved for bow/boomerang/javelin. */
    const uint8_t levels=hero[0x1C0u+type/2u];
    const unsigned level=type%2u?(levels&0x0Fu):(levels>>4);
    int attack=(int)hero[0x198]-(int)old_row[8]+(int)r[8];
    int hit=(int)hero[0x197]-(int)old_row[7]+(int)r[7];
    unsigned crit=3u*level+r[6];
    if(type>4u)crit/=2u;
    hero[0x1E4]=(uint8_t)type;
    hero[0x1E3]=hero[0x1E8]=(uint8_t)row;
    hero[0x198]=(uint8_t)(attack<0?0:attack>255?255:attack);
    hero[0x197]=(uint8_t)(hit<0?0:hit>99?99:hit);
    hero[0x196]=(uint8_t)crit;
    hero[0x19C]=(uint8_t)level;
    hero[0x194]=r[5];hero[0x199]=r[9];hero[0x19A]=r[10];hero[0x1F7]=r[11];
    /* $C0:EA19 / $C0:EA41 */
    hero[0x084]=0;hero[0x00C]=0;
    if(!hero[0x069])hero[0x069]=r[4];   /* weapon palette id: only if unset */
    hero[0x068]=m.type;ram[0xD030]=m.graphics;
    som_put_word(hero+0x065,m.f065);som_put_word(hero+0x06A,m.f06a);
    som_put_word(hero+0x07E,m.f07e);som_put_word(hero+0x02A,m.f02a);
    memcpy(ram+SOM_WEAPON_BUF,m.tiles,sizeof(m.tiles));
    som_weapon_release(owned,current,0u);                     /* no longer held */
    som_weapon_hold(owned,type,0u);                           /* held by the boy */
    fprintf(stderr,"[som-ai] WEAPON equipped without the ring: %s (row %u)\n",
            som_weapon_types[type],row);
    return SOM_EQUIP_OK;
}
static int som_equip_weapon_direct(uint8_t *ram,unsigned type){
    return som_equip_weapon_row(ram,type,0);
}
static int som_equip_ally_weapon(uint8_t *ram,unsigned who,unsigned type);
/* See town_weapon. Each hero once per visit: a weapon chosen in the ring
 * in town is the player's and stays. A busy hero is tried again. */
static void som_town_frame(uint8_t *ram){
    if(!town_plain_enabled||!ram||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||ram[0x7D]==1||ring_ai_enabled)return;
    const int town=som_town_plain(ram);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1||(who&&!(o[0x184]|o[0x185])))continue;    /* not in the party */
        if(!who&&!weapon_gfx_verified)continue;              /* the boy's art check first */
        const unsigned held=o[0x1E4];
        if(town&&town_weapon[who]==0xFFu&&held&&held<8u){
            const int r=who?som_equip_ally_weapon(ram,who,0u):som_equip_weapon_direct(ram,0u);
            if(r==SOM_EQUIP_OK){
                town_weapon[who]=(uint8_t)held;
                fprintf(stderr,"[som-ai] TOWN %s puts the %s away\n",som_party_names[who],
                        som_weapon_types[held]);
            }else if(r==SOM_EQUIP_REFUSED)town_weapon[who]=0xFEu;   /* keeps it */
        }else if(!town&&town_weapon[who]!=0xFFu){
            const unsigned type=town_weapon[who];
            if(type>=8u||held!=0u){town_weapon[who]=0xFFu;continue;} /* changed meanwhile */
            const int r=who?som_equip_ally_weapon(ram,who,type):som_equip_weapon_direct(ram,type);
            if(r==SOM_EQUIP_BUSY)continue;
            town_weapon[who]=0xFFu;
            if(r==SOM_EQUIP_OK)fprintf(stderr,"[som-ai] TOWN over: %s takes the %s again\n",
                                       som_party_names[who],som_weapon_types[type]);
        }
    }
}
/* The same switch for a companion (who 1 the girl, 2 the sprite): her own
 * actor fields, effect buffer 7E:2000+who*0x1000 and D030+who*0x40
 * ($C0:EA41 with X = who*0x200), at the tier the party owns. No weapon
 * styles: a companion's attack is the game's row value. */
static int som_ally_idle(const uint8_t *ram,unsigned who){
    const uint8_t *o=ram+0xE000u+0x200u*who;
    return som_field_actor_idle(ram,who)&&(o[0x184]|o[0x185])&&(o[0x182]|o[0x183]);
}
static int som_equip_ally_weapon(uint8_t *ram,unsigned who,unsigned type){
    if(!ram||who<1u||who>2u||type>=8u)return SOM_EQUIP_REFUSED;
    uint8_t *hero=ram+0xE000u+0x200u*who;
    if(hero[0x1E4]==type)return SOM_EQUIP_OK;
    if(!som_ally_idle(ram,who))return SOM_EQUIP_BUSY;
    uint8_t *owned=ram+0xCC54u;
    const unsigned current=hero[0x1E4];
    if(current>=8u||owned[type]==0xFF)return SOM_EQUIP_REFUSED;
    const unsigned tier=owned[type]&0x0Fu;
    if(tier>8u||hero[0x1E3]>=72u)return SOM_EQUIP_REFUSED;
    const unsigned row=type*9u+tier;
    const uint8_t *old_row=som_rom_at(0xD01000u+12u*hero[0x1E3],12u);
    static SomWeaponModel m;
    /* Her model must first rebuild what the game loaded for her (fail closed). */
    if(!old_row||!som_weapon_model_for(hero,hero[0x1E3],&m,who)||
       m.type!=current||hero[0x068]!=m.type||ram[0xD030u+0x40u*who]!=m.graphics||
       som_word(hero+0x07E)!=m.f07e||som_word(hero+0x06A)!=m.f06a||
       memcmp(weapon_tiles_hidden[who]?weapon_native_tiles[who]:ram+SOM_WEAPON_BUF+0x1000u*who,
              m.tiles,sizeof(m.tiles))){
        fprintf(stderr,"[som-ai] ALLY %u weapon art model does not match the game's: refused\n",who);
        return SOM_EQUIP_REFUSED;
    }
    if(!som_weapon_model_for(hero,row,&m,who)||!som_weapon_row_plain(old_row)||
       !som_weapon_row_plain(m.row))return SOM_EQUIP_REFUSED;
    const uint8_t *r=m.row;
    const uint8_t levels=hero[0x1C0u+type/2u];
    const unsigned level=type%2u?(levels&0x0Fu):(levels>>4);
    int attack=(int)hero[0x198]-(int)old_row[8]+(int)r[8];
    int hit=(int)hero[0x197]-(int)old_row[7]+(int)r[7];
    unsigned crit=3u*level+r[6];
    if(type>4u)crit/=2u;
    hero[0x1E4]=(uint8_t)type;
    hero[0x1E3]=hero[0x1E8]=(uint8_t)row;
    hero[0x198]=(uint8_t)(attack<0?0:attack>255?255:attack);
    hero[0x197]=(uint8_t)(hit<0?0:hit>99?99:hit);
    hero[0x196]=(uint8_t)crit;
    hero[0x19C]=(uint8_t)level;
    hero[0x194]=r[5];hero[0x199]=r[9];hero[0x19A]=r[10];hero[0x1F7]=r[11];
    hero[0x084]=0;hero[0x00C]=0;
    if(!hero[0x069])hero[0x069]=r[4];
    hero[0x068]=m.type;ram[0xD030u+0x40u*who]=m.graphics;
    som_put_word(hero+0x065,m.f065);som_put_word(hero+0x06A,m.f06a);
    som_put_word(hero+0x07E,m.f07e);som_put_word(hero+0x02A,m.f02a);
    memcpy(ram+SOM_WEAPON_BUF+0x1000u*who,m.tiles,sizeof(m.tiles));
    som_weapon_release(owned,current,who);
    som_weapon_hold(owned,type,who);
    fprintf(stderr,"[som-ai] ALLY %s equipped %s (row %u)\n",som_party_names[who],
            som_weapon_types[type],row);
    return SOM_EQUIP_OK;
}
static unsigned long equip_notice_frame;
static int som_equip_weapon(uint8_t *ram,unsigned type){
    equip_refused_why="";
    const int result=som_equip_weapon_direct(ram,type);
    if(result==SOM_EQUIP_REFUSED&&type<8u&&
       (!equip_notice_frame||frame_number-equip_notice_frame>=SOM_MESSAGE_FRAMES)){
        equip_notice_frame=frame_number;
        char message[96];
        snprintf(message,sizeof(message),weapon_gfx_verified?
                 "^%s: select it in the ring|direct switch unsupported":
                 "^%s: weapon art check pending|stand still a moment",som_weapon_types[type]);
        som_overlay_say(&overlay,message,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] WEAPON switch to %s refused (%s)\n",som_weapon_types[type],equip_refused_why);
    }
    return result;
}
/* Casting without the ring (EXPERIMENTAL; X/Triangle). Reproduces what the
 * ring menu does when a spell is confirmed (cidwel/som-decomp
 * docs/summon-cast.md section 2, the same steps its validated Sim.cast
 * uses): $C0:731F writes the request into the caster, $C0:001B clears the
 * hit list and stores the magic level, and $C1:88C7 (unchanged in Turbo)
 * starts the cast pose; the game's own animation and effect scripts do the
 * rest, take the MP on the first hit and restore the weapon art ($C0:E9F4)
 * when the hero is released. Not reproduced: the "<spell> Lv." banner, and
 * the spark palette for frames 0-59 (the game loads the cast palette itself
 * at frame 60). */
static unsigned cast_who;                 /* the hero casting now (spell names) */
static const char *som_spell_name(unsigned spell){
    return som_class_spell_label(som_disc_member_class(&disciplines,cast_who),spell);
}
/* 0 Gnome .. 5 Dryad: six spells each; 6 Shade, 7 Lumina: three each. */
static unsigned som_spell_element(unsigned spell){
    return spell<0x24u?spell/6u:spell<0x27u?6u:7u;
}
/* Hostile hero spells target the monster slots 3-5 that are present, on
 * screen and alive ($D0:DA60). Never the familiar (a summoned monster is
 * on our side); the locked-on monster when there is one; otherwise the
 * nearest, with a monster in front of the caster counted at half its
 * distance and one behind her at double, so the spell goes where she
 * looks when two are about as near (player, 2026-11-23). */
static int som_cast_target(const uint8_t *ram,unsigned who){
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    const int hx=(int)som_word(hero+0x20),hy=(int)som_word(hero+0x22);
    const unsigned face=hero[0x10];   /* 0x00 up, 0x01 down, 0x02 right, 0x82 left */
    int best=-1;long best_score=0;
    for(unsigned slot=3;slot<6u;slot++){
        if((int)slot-3==familiar.slot)continue;
        const uint8_t *e=ram+0xE000u+0x200u*slot;
        const int x=(int)som_word(e+0x20),y=(int)som_word(e+0x22);
        if(e[0]!=1||(e[0x191]&0x80u)||x<8||x>=0xF8||y>=0xD8)continue;
        if((int)slot-3==lock_slot)return (int)slot;
        const int dx=x-hx,dy=y-hy;
        const int ahead=face==0x02u?dx:face==0x82u?-dx:face==0x01u?dy:-dy;
        const int side=face==0x02u||face==0x82u?abs(dy):abs(dx);
        long score=(long)(abs(dx)+abs(dy))*2;
        if(ahead>0&&side<=ahead)score/=2;     /* in front, within 45 degrees */
        else if(ahead<0)score*=2;             /* behind */
        if(best<0||score<best_score){best=(int)slot;best_score=score;}
    }
    return best;
}
/* Quick cast (player, 2026-11-22: "a mage casts Fire Ball without the
 * precasting"): a class's B/Y spell skips the pose and spark (frames 0-59)
 * and the spirit's pictures (60 .. spell start), so the spell starts a few
 * frames after the press. The game still does every step itself; the
 * proxy only moves the caster's animation script pointer (+0x16, bank
 * $D1; +0x12 = ticks left of the step) past them (som-decomp
 * summon-cast.md 3, 9: the pose holds on op FD, which starts the spirit
 * with +0x60 = 0x20; the spirit script, +0xFC, ends in FF and then the
 * spell starts). A skip is made only when the ROM bytes parse as those
 * scripts; anything else leaves the ordinary cast running. */
/* Where the cast pose's closing "83 FD" is from ptr on (bank $D1; the 83,
 * restore the colour set, still runs), or 0: only the steps and operations
 * the pose is known to use (8A, A7, 82-87, F9 id p), and FD must follow 83,
 * so a stale pointer into another animation is never moved. */
static unsigned som_cast_pose_fd(unsigned ptr){
    const uint8_t *b=som_rom_at(0xD10000u|ptr,64u);
    if(!b||ptr>0xFFC0u)return 0;
    unsigned last=64u;                          /* the token before this one */
    for(unsigned i=0;i<64u;){
        const uint8_t op=b[i];
        if(op==0xFDu)return last<64u&&b[last]==0x83u?ptr+last:0u;
        last=i;
        if(op<0x80u){i+=2u;continue;}
        if(op==0xF9u){i+=3u;continue;}
        if(op==0x8Au||op==0xA7u||(op>=0x82u&&op<=0x87u)){i++;continue;}
        return 0;
    }
    return 0;
}
/* The FF that ends the spirit script at base (F9 id p, then steps), or 0. */
static unsigned som_cast_spirit_end(unsigned base){
    const uint8_t *b=som_rom_at(0xD10000u|base,64u);
    if(!b||base>0xFFC0u)return 0;
    for(unsigned i=0;i<64u;){
        const uint8_t op=b[i];
        if(op<0x80u){i+=2u;continue;}
        if(op==0xFFu)return base+i;
        if(op==0xF9u){i+=3u;continue;}
        return 0;
    }
    return 0;
}
/* Quick-cast trace (2026-11-22, the skip did not show live and RetroArch
 * keeps no log): each frame of a quick cast appends the caster's cast
 * fields to SOM_QUICK_TRACE, at most SOM_QUICK_TRACE_LINES lines a session. */
#define SOM_QUICK_TRACE "/tmp/flxtr-som-quick-cast.txt"
#define SOM_QUICK_TRACE_LINES 3000u
static unsigned quick_trace_lines;
static const char *quick_trace_file=SOM_QUICK_TRACE;
static void som_quick_trace(unsigned who,const uint8_t *hero,const char *what){
    if(quick_trace_lines>=SOM_QUICK_TRACE_LINES||!quick_trace_file)return;
    FILE *out=fopen(quick_trace_file,"a");
    if(!out)return;
    fprintf(out,"%lu %s ph=%02X 1C=%02X an=%02X p16=%04X t12=%02X pFC=%04X %s\n",frame_number,
            som_party_names[who%SOM_PARTY_MEMBERS],hero[0x60],hero[0x1C],hero[0x11],
            som_word(hero+0x16),hero[0x12],som_word(hero+0xFC),what);
    fclose(out);quick_trace_lines++;
}
static void som_quick_cast_frame(uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        if(!quick_cast_until[who])continue;
        uint8_t *hero=ram+0xE000u+0x200u*who;
        if(frame_number>quick_cast_until[who]||hero[0x1C]!=0x40u||!hero[0x60]){
            som_quick_trace(who,hero,"end");
            quick_cast_until[who]=0;continue;               /* cast over (or never began) */
        }
        const unsigned ptr=som_word(hero+0x16);
        const char *what="";
        if(hero[0x60]==0x20u&&hero[0x11]==0x94u){           /* pose and spark */
            const unsigned fd=som_cast_pose_fd(ptr);
            if(fd&&fd!=ptr){
                hero[0x16]=(uint8_t)fd;hero[0x17]=(uint8_t)(fd>>8);hero[0x12]=0;what="pose skipped";
                fprintf(stderr,"[som-ai] QUICK CAST %s: pose skipped (%04X -> %04X)\n",
                        som_party_names[who],ptr,fd);
            }
        }else if(hero[0x60]==0x80u){                        /* the spirit */
            /* Its pictures run either on the hero's own pointer (+0x16 inside
             * the spirit script) or on the spirit pointer +0xFC itself (the
             * pose waits on FD meanwhile): move whichever is in the script
             * to its FF; the game then starts the spell. */
            const unsigned fc=som_word(hero+0xFC),end=som_cast_spirit_end(fc);
            if(end&&ptr>=fc&&ptr<end){
                hero[0x16]=(uint8_t)end;hero[0x17]=(uint8_t)(end>>8);hero[0x12]=0;
                what="spirit skipped (+0x16)";
            }else if(end&&end!=fc){
                hero[0xFC]=(uint8_t)end;hero[0xFD]=(uint8_t)(end>>8);
                what="spirit skipped (+0xFC)";
            }
            if(*what){
                fprintf(stderr,"[som-ai] QUICK CAST %s: %s\n",som_party_names[who],what);
                som_quick_trace(who,hero,what);
            }
            som_quick_trace(who,hero,"spirit");
            continue;                       /* watched to the end (trace) */
        }
        som_quick_trace(who,hero,what);
    }
}
/* Mage bolt (rule, player 2026-11-22; src/som_mage_bolt.h): every caster
 * (som_disc_caster), boy, girl or sprite, player, AI or the game's ally AI,
 * attacks with one glove punch and a painted ball of her B spell's element.
 * Before the game's frame (after = 0) her glove charge +0x19B is held at 0,
 * so the punch is never a charged one (no kicks); after it (after = 1) a new
 * plain swing (+0x1C 0 -> 0x20) throws the ball, and the balls fly. Damage:
 * 6 + 3/2 hero level (+0x181) + class level, no MP. */
#define SOM_BOLT_BASE_DAMAGE 6u
#define SOM_BOLT_ALLY_GAP 50ul          /* frames between an AI mage's own throws */
#define SOM_BOLT_ALLY_REACH 110         /* px along her facing */
#define SOM_BOLT_ALLY_ACROSS 12         /* px off that line */
#define SOM_GLOVE_JAB 1u                /* glove normal attack 1, the jab (graphics.md 4) */
/* An AI companion mage stays back (keep-back), out of the game's punching
 * range, so she throws from where she stands: a monster in a straight line
 * (up, down, left or right) within the reach, and she turns to it and
 * jabs, the game's own swing (+0x1C 0x20, animation 1, script restart). */
#define SOM_RIBBON_REACH 46
/* 1 = this caster's swing would do nothing now (see its definition). */
static int som_caster_swing_idle(const uint8_t *ram,unsigned who,unsigned cls);
static int som_mage_ally_throw(uint8_t *ram,unsigned who){
    if(som_caster_swing_idle(ram,who,som_disc_member_class(&disciplines,who)))return 0;
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(o[0x2C]||som_pad1_member_in(ram)==who||!som_ally_idle(ram,who)||
       o[0x1ED]||frame_number<mage_ally_next[who])return 0;
    const int x=(int)som_word(o+2),y=(int)som_word(o+4);
    if(som_disc_member_class(&disciplines,who)==SOM_DISC_CLERIC)
        for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
            const uint8_t *a=ram+0xE000u+0x200u*k;
            const unsigned hp=som_word(a+0x182),max=som_word(a+0x184);
            if(k==who||a[0]!=1||!hp||hp*10u>=max*8u||
               abs((int)som_word(a+2)-x)+abs((int)som_word(a+4)-y)>48)continue;
            o[0x1C]=0x20;o[0x11]=SOM_GLOVE_JAB;o[0x30]=0xFF;
            o[0x06]=o[0x07]=o[0x08]=0;
            mage_ally_next[who]=frame_number+SOM_BOLT_ALLY_GAP;
            return 1;
        }
    int best=-1;unsigned facing=0;
    for(int slot=0;slot<3;slot++){
        if(slot==familiar.slot)continue;
        const uint8_t *m=ram+SOM_BOLT_MONSTER_BASE+SOM_BOLT_OBJECT*(unsigned)slot;
        if(!som_bolt_monster_alive(m))continue;
        const int dx=(int)som_word(m+2)-x,dy=(int)som_word(m+4)-y;
        int along,across;unsigned f;
        if(abs(dx)>=abs(dy)){along=abs(dx);across=dy;f=dx>=0?0x02u:0x82u;}
        else{along=abs(dy);across=dx;f=dy>=0?0x01u:0x00u;}
        if(som_disc_member_class(&disciplines,who)==7u&&along>SOM_RIBBON_REACH)continue;   /* Dancer */
        if(along>SOM_BOLT_ALLY_REACH||abs(across)>SOM_BOLT_ALLY_ACROSS)continue;
        if(best<0||along<best){best=along;facing=f;}
    }
    if(best<0)return 0;
    o[0x10]=(uint8_t)facing;o[0x1C]=0x20;o[0x11]=SOM_GLOVE_JAB;o[0x30]=0xFF;
    o[0x06]=o[0x07]=o[0x08]=0;
    mage_ally_next[who]=frame_number+SOM_BOLT_ALLY_GAP;
    return 1;
}
static unsigned som_mage_bolt_damage(const uint8_t *hero,unsigned cls){
    return SOM_BOLT_BASE_DAMAGE+hero[0x181]*3u/2u+
        (cls<SOM_DISCIPLINE_COUNT?disciplines.level[cls]:0u);
}
/* The Ninja's Shuriken and Shuriken Volley (the GEAR page's Y, player
 * 2026-11-27): the game's boomerang throw plays as ever, but each boomerang
 * entry it launches (7E:D000 + 0x40*hero + 0x10*k, kind 3/5) is taken off
 * the moment it is live (the game then frees the hero and reloads his
 * gauge, as when a boomerang is caught) and small shuriken bolts fly in its
 * place: one each, or three in a fan for the Volley. A charged throw that
 * launches two or three entries throws that many. */
/* The Archer's javelins: each javelin entry (kind 2) an Archer's throw or
 * B-string move launches takes one; with none left it is taken off at once. */
static void som_javelin_ammo(uint8_t *ram){
    static uint8_t seen[3][3];
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const int archer=ram[0xE000u+0x200u*who]==1u&&som_disc_member_class(&disciplines,who)==SOM_DISC_ARCHERY;
        for(unsigned k=0;k<3u;k++){
            uint8_t *e=ram+0xD000u+0x40u*who+0x10u*k;
            if((e[0]&7u)!=2u){seen[who][k]=0;continue;}
            if(!archer||seen[who][k]||(e[0]&0xF8u))continue;   /* still delayed: not yet */
            seen[who][k]=1;
            const int player=who==som_pad1_member_in(ram)||who==som_pad2_member(ram);
            if(!ammo_javelins[who]){
                memset(e,0,16u);
                if(player&&frame_number-shuriken_said>=60ul){
                    som_overlay_say(&overlay,"^No javelins",SOM_MESSAGE_FRAMES/4u);shuriken_said=frame_number;
                }
                fprintf(stderr,"[som-ai] JAVELIN %s: none left\n",som_party_names[who]);
                continue;
            }
            ammo_javelins[who]--;javelins_thrown[who]++;
            if(player&&ammo_javelins[who]<=2u){
                char text[32];snprintf(text,sizeof(text),"^%u javelins left",(unsigned)ammo_javelins[who]);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/5u);
            }
            fprintf(stderr,"[som-ai] JAVELIN %s thrown, %u left\n",som_party_names[who],(unsigned)ammo_javelins[who]);
        }
    }
}
/* The Ninja's jutsu on Y (GEAR pick 3-6): Katon, Suiton, Raiton balls from
 * the bolt engine in their element, or Kage Bunshin. Paid in Chakra. */
#define SOM_JUTSU_SUITON_MARK 0x51u
static int som_ninja_jutsu(uint8_t *ram,unsigned who,unsigned pick){
    if(!ram||who>=SOM_PARTY_MEMBERS)return 0;
    uint8_t *h=ram+0xE000u+0x200u*who;
    if(h[0]!=1u||h[0x1C]||som_status_locked(h)||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u){
        fprintf(stderr,"[som-ai] JUTSU %s refused: busy (state %02X)\n",som_party_names[who],(unsigned)h[0x1C]);
        return 0;
    }
    static unsigned long ready[SOM_PARTY_MEMBERS];      /* 0.75 s between two jutsu */
    if(frame_number<ready[who])return 0;
    if(pick==6u){
        if(who!=som_actor)return 0;
        if(!som_clone_jutsu(ram,"Kage Bunshin no Jutsu"))return 0;
        ready[who]=frame_number+45ul;return 1;
    }
    static const struct {const char *name;unsigned element,cost,kind,pct;} j[3]={
        {"Katon",2u,10u,SOM_BOLT_BALL,150u},{"Suiton",1u,10u,SOM_BOLT_BALL,100u},{"Raiton",3u,12u,SOM_BOLT_SPIKE,110u}};
    if(pick<3u||pick>5u)return 0;
    const unsigned k=pick-3u;
    if(who==som_actor){if(!som_energy_pay(j[k].cost,0u,j[k].name))return 0;}
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    const unsigned damage=som_mage_bolt_damage(h,SOM_DISC_NINJUTSU)*j[k].pct/100u;
    const int slot=som_bolt_fire(mage_bolts,who,j[k].element,(int)som_word(h+2),(int)som_word(h+4),
                                 h[0x10],damage,map,frame_number);
    if(slot<=0)return 0;
    SomBolt *b=&mage_bolts[slot-1];
    b->kind=(int)j[k].kind;b->big=1;b->move=pick==4u?SOM_JUTSU_SUITON_MARK:0u;
    if(who==som_actor)som_energy_spend(j[k].cost,0u);
    ready[who]=frame_number+45ul;
    char text[32];snprintf(text,sizeof(text),"^%s no Jutsu",j[k].name);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] JUTSU %s %s (%u)\n",som_party_names[who],j[k].name,damage);
    return 1;
}
static void som_shuriken_throw(uint8_t *ram){
    som_javelin_ammo(ram);
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u)return;
    const unsigned pick=gear_throw[SOM_DISC_NINJUTSU];
    if(pick==1u)return;                               /* Fuma: the game's flight */
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        uint8_t *h=ram+0xE000u+0x200u*who;
        if(h[0]!=1u||h[0x1E4]!=6u||som_disc_member_class(&disciplines,who)!=SOM_DISC_NINJUTSU)continue;
        for(unsigned k=0;k<3u;k++){
            uint8_t *e=ram+0xD000u+0x40u*who+0x10u*k;
            const unsigned kind=e[0]&7u;
            if((kind!=3u&&kind!=5u)||(e[0]&0xF8u))continue;   /* free, or still delayed */
            memset(e,0,16u);
            const int want=pick==2u?3:1;
            const int fan=shuriken_pouch[who]<(unsigned)want?(int)shuriken_pouch[who]:want;
            const int player=who==som_pad1_member_in(ram)||who==som_pad2_member(ram);
            if(!fan){
                if(player&&frame_number-shuriken_said>=60ul){
                    som_overlay_say(&overlay,"^No shuriken",SOM_MESSAGE_FRAMES/4u);shuriken_said=frame_number;
                }
                fprintf(stderr,"[som-ai] SHURIKEN %s: pouch empty\n",som_party_names[who]);
                continue;
            }
            shuriken_pouch[who]=(uint8_t)(shuriken_pouch[who]-(unsigned)fan);
            shuriken_thrown[who]=(uint8_t)(shuriken_thrown[who]+(unsigned)fan);
            if(player&&shuriken_pouch[who]<=3u&&frame_number-shuriken_said>=30ul){
                char text[32];snprintf(text,sizeof(text),"^%u shuriken left",(unsigned)shuriken_pouch[who]);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/5u);shuriken_said=frame_number;
            }
            som_direction_apply(ram,who,h);            /* the player's throw goes where pressed */
            int dx,dy;som_bolt_dir(h[0x10],&dx,&dy);
            const unsigned damage=som_mage_bolt_damage(h,SOM_DISC_NINJUTSU);
            if(test_enabled)fprintf(stderr,"[som-ai] SHURIKEN %s flies %s\n",som_party_names[who],som_facing_name(h[0x10]));
            for(int f=0;f<fan;f++){
                const int side=fan==1?0:(f-1)*3;      /* -3, 0, +3 across the throw */
                const int slot=som_bolt_fire(mage_bolts,who,7u,(int)som_word(h+2),(int)som_word(h+4)-6,
                                             h[0x10],pick==2u?damage*2u/3u:damage,map,frame_number);
                if(slot<=0)break;
                SomBolt *b=&mage_bolts[slot-1];
                b->kind=SOM_BOLT_STAR;
                b->dx=dx*SOM_STAR_SPEED+(dx?0:side);b->dy=dy*SOM_STAR_SPEED+(dy?0:side);
            }
            fprintf(stderr,"[som-ai] SHURIKEN %s: %d thrown (%u each), %u left\n",som_party_names[who],fan,
                    pick==2u?damage*2u/3u:damage,(unsigned)shuriken_pouch[who]);
        }
    }
}
/* The living hero with the lowest share of her HP (+0x182 of +0x184),
 * or -1 when nobody is hurt (no MP spent on a full party). Revivifier
 * (0x21) only targets a fallen party member. */
static int som_most_hurt_hero(const uint8_t *ram,unsigned spell){
    int best=-1;unsigned long best_share=0;
    if(spell==0x21u){
        for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
            const uint8_t *o=ram+0xE000u+0x200u*k;
            if(!som_word(o+0x184)||som_word(o+0x182))continue;
            int pending=0;
            for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++)
                pending|=revivals[i].deadline&&revivals[i].target==k;
            if(!pending)return (int)k;
        }
        return -1;
    }
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        const uint8_t *o=ram+0xE000u+0x200u*k;
        const unsigned hp=som_word(o+0x182),max=som_word(o+0x184);
        if(o[0]!=1||!max||!hp||hp>=max)continue;
        const unsigned long share=(unsigned long)hp*1000ul/max;
        if(best<0||share<best_share){best=(int)k;best_share=share;}
    }
    return best;
}
/* ---- Class B attacks (player, 2026-11-25). Mentalist: Dream Petal, a
 * critical puts the monster to sleep. Cleric: Healing Touch, no damage but
 * to the undead; a monster in reach is judged: heroes who hit it heal.
 * Dancer: Ribbon, light damage in front, slows monsters, readies allies. */
#define SOM_TOUCH_REACH 48
#define SOM_JUDGE_REACH 100
#define SOM_JUDGE_FRAMES 480ul
#define SOM_RHYTHM_REACH 110
#define SOM_RHYTHM_GAUGE 24u
#define SOM_CRIT_PCT 12u
static unsigned long judged_until[3],sleep_at[3];
static uint8_t judged_id[3],sleep_id[3];
static unsigned long no_jab_until[SOM_PARTY_MEMBERS];
static unsigned class_rng=0x1234567u;
static unsigned class_roll(void){
    class_rng^=class_rng<<13;class_rng&=0xFFFFFFFFu;class_rng^=class_rng>>17;class_rng^=class_rng<<5;
    class_rng&=0xFFFFFFFFu;
    return (class_rng>>8)%100u;
}
/* The mage's orbs: three, each back SOM_ORB_RECHARGE frames after the last. */
#define SOM_ORB_RECHARGE 54ul
static unsigned long orb_back_at[SOM_PARTY_MEMBERS];
#define SOM_CHAIN_REACH 96
static const char *som_class_attack_name(unsigned cls){
    return cls==SOM_DISC_PSIONICS?"Dream Petal":cls==SOM_DISC_CLERIC?"Healing Touch":
        cls==7u?"Ribbon":cls==3u?"Arcane Orbs":cls==5u?"Hex Chain":
        cls==6u?"Wisp":cls==SOM_DISC_NECRO?"Bone Spikes":NULL;
}
static int som_undead(unsigned id){
    return id==0x09u||id==0x12u||id==0x30u||id==0x35u||id==0x36u;
}
static void som_queue_damage(uint8_t *m,unsigned damage){
    const unsigned pending=m[0x1F1]+damage;
    m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
}
static void som_queue_heal(uint8_t *hero,unsigned amount){
    som_put_word(hero+0x1F3,(uint16_t)(som_word(hero+0x1F3)+amount));
}
/* A game status on an ordinary monster, within its immunity (+0x1AA) and
 * with the game's timer (+0x1B2); never on bosses or familiars. */
static int som_class_status(uint8_t *m,unsigned bit,unsigned ticks){
    if(m[0x180]>=0x57u||(som_word(m+0x1AA)&bit)||(som_word(m+0x190)&0x8460u))return 0;
    som_put_word(m+0x190,(uint16_t)((som_word(m+0x190)&~0x001Cu)|bit));
    m[0x1B2]=(uint8_t)(ticks>0xFFu?0xFFu:ticks);
    return 1;
}
static void som_class_show(unsigned who,int kind,int x,int y,unsigned facing,unsigned map){
    const int slot=som_bolt_fire(mage_bolts,who,7u,x,y,facing,0u,map,frame_number);
    if(slot<=0)return;
    mage_bolts[slot-1].kind=kind;mage_bolts[slot-1].x=x;mage_bolts[slot-1].y=y;
}
/* A hero's hit on a judged monster heals that hero. */
static void som_judged_hit(uint8_t *ram,unsigned who,unsigned slot){
    if(slot>2u||who>=SOM_PARTY_MEMBERS||frame_number>=judged_until[slot])return;
    uint8_t *hero=ram+0xE000u+0x200u*who;
    if(judged_id[slot]!=ram[0xE780u+0x200u*slot]||hero[0]!=1||!som_word(hero+0x182)||
       som_word(hero+0x182)>=som_word(hero+0x184))return;
    const unsigned heal=3u+disciplines.level[SOM_DISC_CLERIC]/4u;
    som_queue_heal(hero,heal);
    fprintf(stderr,"[som-ai] JUDGEMENT %s heals %u\n",som_party_names[who],heal);
}
static void som_cleric_touch(uint8_t *ram,unsigned who,unsigned map){
    uint8_t *me=ram+0xE000u+0x200u*who;
    const int x=(int)som_word(me+2),y=(int)som_word(me+4);
    const unsigned level=disciplines.level[SOM_DISC_CLERIC];
    int best=-1;unsigned long share=1000ul;
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        const uint8_t *o=ram+0xE000u+0x200u*k;
        const unsigned hp=som_word(o+0x182),max=som_word(o+0x184);
        if(k==who||o[0]!=1||!hp||hp>=max||abs((int)som_word(o+2)-x)+abs((int)som_word(o+4)-y)>SOM_TOUCH_REACH)continue;
        const unsigned long at=(unsigned long)hp*1000ul/max;
        if(best<0||at<share){best=(int)k;share=at;}
    }
    if(best>=0){
        uint8_t *o=ram+0xE000u+0x200u*(unsigned)best;
        const unsigned heal=10u+me[0x181]/2u+level/2u;
        som_queue_heal(o,heal);
        som_class_show(who,SOM_BOLT_TOUCH,(int)som_word(o+2),(int)som_word(o+4),me[0x10],map);
        som_xp_give(SOM_DISC_CLERIC,SOM_XP_SPELL,0x7Fu,SOM_XPK_SPELL,"healing touch");
        fprintf(stderr,"[som-ai] TOUCH %s heals %s %u\n",som_party_names[who],som_party_names[best],heal);
        return;
    }
    int slot=-1;long near=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m))continue;
        const long d=som_combat_pair(&combat_perception,ram,who,k).manhattan;
        if(d<=SOM_JUDGE_REACH&&(slot<0||d<near)){slot=(int)k;near=d;}
    }
    if(slot>=0){
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)slot;
        if(som_undead(m[0x180])&&near<=SOM_TOUCH_REACH){
            const unsigned damage=som_mage_bolt_damage(me,SOM_DISC_CLERIC);
            som_queue_damage(m,damage);monster_hit_frame[slot]=frame_number;monster_hit_who[slot]=who;
            fprintf(stderr,"[som-ai] TOUCH %s burns the undead for %u\n",som_party_names[who],damage);
        }else{
            judged_until[slot]=frame_number+SOM_JUDGE_FRAMES;judged_id[slot]=m[0x180];
            fprintf(stderr,"[som-ai] JUDGEMENT %s marks monster %d\n",som_party_names[who],slot);
        }
        som_class_show(who,SOM_BOLT_TOUCH,(int)som_word(m+2),(int)som_word(m+4),me[0x10],map);
        return;
    }
    if(som_word(me+0x182)<som_word(me+0x184)){
        som_queue_heal(me,4u+level/4u);
        som_class_show(who,SOM_BOLT_TOUCH,x,y,me[0x10],map);
        fprintf(stderr,"[som-ai] TOUCH %s self %u\n",som_party_names[who],4u+level/4u);
    }
}
static void som_dancer_ribbon(uint8_t *ram,unsigned who,unsigned map){
    uint8_t *me=ram+0xE000u+0x200u*who;
    const int x=(int)som_word(me+2),y=(int)som_word(me+4);
    int dx,dy;som_bolt_dir(me[0x10],&dx,&dy);
    const unsigned damage=som_mage_bolt_damage(me,7u)*3u/10u;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m))continue;
        const int mx=(int)som_word(m+2)-x,my=(int)som_word(m+4)-y;
        const int along=mx*dx+my*dy,across=dx?abs(my):abs(mx);
        if(along<-8||along>SOM_RIBBON_REACH||across>SOM_RIBBON_REACH-10)continue;
        som_queue_damage(m,damage);monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
        const int slowed=som_class_status(m,0x0004u,40u);
        som_judged_hit(ram,who,k);
        som_xp_give(7u,SOM_XP_SPELL/2u,m[0x180],SOM_XPK_SPELL,"ribbon");
        fprintf(stderr,"[som-ai] RIBBON %s hits monster %u for %u%s\n",som_party_names[who],k,damage,
                slowed?" and slows it":"");
    }
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){     /* rhythm: allies swing sooner */
        uint8_t *o=ram+0xE000u+0x200u*k;
        if(k==who||o[0]!=1||!som_word(o+0x182)||!o[0x1ED]||
           abs((int)som_word(o+2)-x)+abs((int)som_word(o+4)-y)>SOM_RHYTHM_REACH)continue;
        o[0x1ED]=(uint8_t)(o[0x1ED]>SOM_RHYTHM_GAUGE?o[0x1ED]-SOM_RHYTHM_GAUGE:0u);
    }
    som_class_show(who,SOM_BOLT_RIBBON,x,y,me[0x10],map);
}
/* Hex Chain: the nearest monster, most of a ball's damage, a share drunk. */
static void som_warlock_chain(uint8_t *ram,unsigned who,unsigned map){
    uint8_t *me=ram+0xE000u+0x200u*who;
    const int x=(int)som_word(me+2),y=(int)som_word(me+4);
    int best=-1;long near=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||(m[0x0B]&0x80u)!=(me[0x0B]&0x80u))continue;
        const long d=som_combat_pair(&combat_perception,ram,who,k).manhattan;
        if(d<=SOM_CHAIN_REACH&&(best<0||d<near)){best=(int)k;near=d;}
    }
    if(best<0)return;
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)best;
    const unsigned damage=som_mage_bolt_damage(me,5u)*11u/10u;
    som_queue_damage(m,damage);monster_hit_frame[best]=frame_number;monster_hit_who[best]=who;
    som_judged_hit(ram,who,(unsigned)best);
    if(som_word(me+0x182)<som_word(me+0x184)&&!som_undead(m[0x180]))som_queue_heal(me,damage/8u+1u);
    som_xp_give(5u,SOM_XP_SPELL,m[0x180],SOM_XPK_SPELL,"hex chain");
    const int slot=som_bolt_fire(mage_bolts,who,6u,x,y,me[0x10],0u,map,frame_number);
    if(slot>0){
        SomBolt *b=&mage_bolts[slot-1];
        b->kind=SOM_BOLT_CHAIN;b->x=x;b->y=y;b->tx=(int)som_word(m+2);b->ty=(int)som_word(m+4);
    }
    fprintf(stderr,"[som-ai] CHAIN %s monster %d for %u\n",som_party_names[who],best,damage);
}
/* An AI Cleric with nobody hurt in reach of her touch (and no undead to
 * burn), or an AI Warlock with no monster in Hex Chain reach, has nothing
 * to swing at: the player saw them punch on and on (2026-11-27, "when
 * cleric has full hp, do not keep using glove attacks, same when warlock
 * has no target"). Her swing is then not thrown at all. */
static int som_caster_swing_idle(const uint8_t *ram,unsigned who,unsigned cls){
    if(cls!=SOM_DISC_CLERIC&&cls!=5u)return 0;
    const uint8_t *me=ram+0xE000u+0x200u*who;
    const int x=(int)som_word(me+2),y=(int)som_word(me+4);
    if(cls==SOM_DISC_CLERIC)
        for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
            const uint8_t *o=ram+0xE000u+0x200u*k;
            const unsigned hp=som_word(o+0x182);
            if(k!=who&&o[0]==1&&hp&&hp<som_word(o+0x184)&&
               abs((int)som_word(o+2)-x)+abs((int)som_word(o+4)-y)<=SOM_TOUCH_REACH)return 0;
        }
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m))continue;
        const long d=som_combat_pair(&combat_perception,ram,who,k).manhattan;
        if(cls==SOM_DISC_CLERIC&&som_undead(m[0x180])&&d<=SOM_TOUCH_REACH)return 0;
        if(cls==5u&&(m[0x0B]&0x80u)==(me[0x0B]&0x80u)&&d<=SOM_CHAIN_REACH)return 0;
    }
    return 1;
}
/* The class's own B. 1 = it replaces the jab and the ball. */
static int som_class_attack(uint8_t *ram,unsigned who,unsigned cls,unsigned map){
    uint8_t *hero=ram+0xE000u+0x200u*who;
    if(!som_class_attack_name(cls))return 0;
    /* no punch: the swing ends here, its recovery stays */
    hero[0x1C]=0;hero[0x11]=0;hero[0x30]=0xFF;
    if(hero[0x1ED]<46u)hero[0x1ED]=46u;
    no_jab_until[who]=frame_number+20ul;       /* the fist's hit box outlives the swing */
    const int foe=cls==SOM_DISC_CLERIC||cls==7u||cls==5u?som_duel_foe(ram,who):-1;
    if(foe>=0){                                      /* a duel: these three reach, not throw */
        const uint8_t *o=ram+0xE000u+0x200u*(unsigned)foe;
        if(labs((long)som_word(o+2)-(long)som_word(hero+2))+
           labs((long)som_word(o+4)-(long)som_word(hero+4))<=48)
            som_duel_hit(ram,who,som_mage_bolt_damage(hero,cls)/2u);
    }
    if(cls==SOM_DISC_CLERIC)som_cleric_touch(ram,who,map);
    else if(cls==7u)som_dancer_ribbon(ram,who,map);
    else if(cls==5u)som_warlock_chain(ram,who,map);
    else if(cls==3u||cls==6u||cls==SOM_DISC_NECRO){
        unsigned damage=som_mage_bolt_damage(hero,cls);
        const int kind=cls==3u?SOM_BOLT_ORB:cls==6u?SOM_BOLT_WISP:SOM_BOLT_SPIKE;
        if(cls==6u)damage=damage/2u;
        else if(cls==SOM_DISC_NECRO)damage=damage*4u/5u;
        else if(mage_orbs[who]){
            mage_orbs[who]--;orb_back_at[who]=frame_number+SOM_ORB_RECHARGE;
        }else damage=damage*3u/10u;                       /* out of orbs: a spark */
        const unsigned element=cls==3u?som_spell_element(som_caster_spell(cls,0u)):cls==6u?4u:6u;
        som_direction_apply(ram,who,hero);                 /* a player's aim, never an enemy's place */
        const int slot=som_bolt_fire(mage_bolts,who,element,(int)som_word(hero+2),(int)som_word(hero+4),
                                     hero[0x10],damage,map,frame_number);
        if(slot>0){
            mage_bolts[slot-1].kind=kind;
            mage_bolts[slot-1].straight=som_direction_mode(ram,who)==SOM_DIRECTION_ABSOLUTE;
            fprintf(stderr,"[som-ai] %s %s (%u)\n",cls==3u?"ORB":cls==6u?"WISP":"SPIKES",som_party_names[who],damage);
        }
    }
    else{
        const unsigned damage=som_mage_bolt_damage(hero,cls)/2u;
        const int slot=som_bolt_fire(mage_bolts,who,4u,(int)som_word(hero+2),(int)som_word(hero+4),
                                     hero[0x10],damage,map,frame_number);
        if(slot>0){
            mage_bolts[slot-1].kind=SOM_BOLT_PETAL;
            if(cls==SOM_DISC_PSIONICS)mage_bolts[slot-1].move=som_psi_move(ram,who);
            fprintf(stderr,"[som-ai] PETAL %s (%u)\n",som_party_names[who],damage);
        }
    }
    return 1;
}
/* A petal landed: the critical doubles it and brings sleep. */
static void som_petal_hit(uint8_t *ram,const SomBolt *b,unsigned slot){
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const unsigned level=disciplines.level[SOM_DISC_PSIONICS];
    unsigned pct=SOM_CRIT_PCT+level/5u;if(pct>30u)pct=30u;
    const int asleep=(som_word(m+0x190)&0x0010u)!=0;
    if(asleep)som_queue_damage(m,b->damage/2u);          /* dreamers feel it more */
    if(class_roll()>=pct)return;
    som_queue_damage(m,b->damage);
    sleep_at[slot]=frame_number+8ul;sleep_id[slot]=m[0x180];   /* after the damage: it would wake it */
    fprintf(stderr,"[som-ai] PETAL critical on monster %u\n",slot);
}
static void som_class_attack_frame(uint8_t *ram){
    som_psi_frame(ram);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
        if(mage_orbs[who]<SOM_ORBS&&frame_number>=orb_back_at[who]){
            mage_orbs[who]++;orb_back_at[who]=frame_number+SOM_ORB_RECHARGE;
        }
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)      /* +0x59: hits queued, bit = hero */
            if(frame_number<no_jab_until[who])m[0x59]&=(uint8_t)~(1u<<who);
        if(judged_until[k]&&(m[0x180]!=judged_id[k]||!som_bun_monster_alive(m)))judged_until[k]=0;
        if(!sleep_at[k]||frame_number<sleep_at[k])continue;
        sleep_at[k]=0;
        if(m[0x180]==sleep_id[k]&&som_bun_monster_alive(m)&&som_word(m+0x182)&&
           som_class_status(m,0x0010u,60u+disciplines.level[SOM_DISC_PSIONICS]))
            fprintf(stderr,"[som-ai] LULL monster %u sleeps\n",k);
    }
}
/* "... gets whacked!" (the game's critical notice) and that monster dead:
 * the camera punches in on it. */
static void som_whack_frame(const uint8_t *ram){
    static const uint8_t text[]={0x80,0x87,0x85,0x94,0x93,0x80,0x97,0x88,0x81,0x83,0x8B,0x85,0x84};
    static uint8_t seen[0xC0];
    static unsigned whack_id=0xFFu;
    static unsigned long whack_at;
    static uint8_t live[3],ids[3];
    for(unsigned i=0;i+2u+sizeof(text)<0xC0u;i++){
        const uint8_t *q=ram+0xFE00u+i;
        const int here=q[0]==0x54u&&!memcmp(q+2,text,sizeof(text));
        if(here&&seen[i]!=q[1]+1u){whack_id=q[1];whack_at=frame_number;}
        seen[i]=here?(uint8_t)(q[1]+1u):0u;
    }
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        const int now=m[0]==1&&m[0x180]<0x80u&&som_word(m+0x182)!=0;
        if(live[k]&&!now&&ids[k]==whack_id&&frame_number-whack_at<30ul&&(int)k!=familiar.slot){
            whack_id=0xFFu;
            fprintf(stderr,"[som-ai] WHACKED monster %u\n",k);
            if(!gambits.no_whack)som_cam_whack(&camera,m);
        }
        live[k]=(uint8_t)now;
        if(now)ids[k]=m[0x180];
    }
}
static unsigned long mp_said;
static void som_mage_bolt_frame(uint8_t *ram,int after){
    if(!ram)return;
    const int field=ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&ram[0x7D]!=1;
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        uint8_t *hero=ram+0xE000u+0x200u*who;
        const unsigned cls=som_disc_member_class(&disciplines,who);
        const int mage=field&&cls<SOM_DISCIPLINE_COUNT&&som_disc_caster(cls)&&
            hero[0]==1&&(hero[0x182]|hero[0x183])&&hero[0x1E4]==0u;
        if(!mage){mage_swing_prev[who]=hero[0x1C];continue;}
        /* No charge, ever (also while B is held): a charged glove is a
         * kick. The kick still came now and then live (2026-11-22). */
        hero[0x19B]=0;
        /* No weapon gauge either (player, 2026-11-27: "fix that magic still
         * uses the 0/100 stamina meter"): the bolts pay MP instead, so the
         * gauge is kept full, outside the short pause after a refusal. */
        if(frame_number>=no_jab_until[who]&&!(hero[0x1C]&0xA0u))hero[0x1ED]=0;
        /* Cleric has no native basic attack; explicit support spells remain. */
        if(cls==SOM_DISC_CLERIC){
            if(hero[0x1C]==0x20u||hero[0x1C]==0x80u){
                hero[0x1C]=0;hero[0x11]=0;hero[0x30]=0xFF;
                no_jab_until[who]=frame_number+20ul;
            }
            mage_swing_prev[who]=0;continue;
        }
        if(!after){
            /* Never let a charged glove attack execute for a caster. */
            if(hero[0x1C]==0x80u){
                hero[0x1C]=0;hero[0x11]=0;hero[0x30]=0xFF;
            }
            continue;
        }
        if(who)som_mage_ally_throw(ram,who);
        /* One punch, never the kick or the lunge (glove normals 2, 3), on
         * any frame of the swing: the game may pick it after the first. */
        if(hero[0x1C]==0x20u&&(hero[0x11]==2u||hero[0x11]==3u)){
            hero[0x11]=SOM_GLOVE_JAB;hero[0x30]=0xFF;
            fprintf(stderr,"[som-ai] MAGE JAB for %s's kick/lunge\n",som_party_names[who]);
        }
        const int swing=hero[0x1C]==0x20u&&!hero[0x60];
        if(swing&&mage_swing_prev[who]!=0x20u&&who!=som_pad1_member_in(ram)&&(int)who!=(int)som_pad2_member(ram)&&
           som_caster_swing_idle(ram,who,cls)){
            /* the game's ally AI swung at nothing: no punch, the gauge waits */
            hero[0x1C]=0;hero[0x30]=0xFF;
            if(hero[0x1ED]<46u)hero[0x1ED]=46u;
            no_jab_until[who]=frame_number+20ul;
            mage_swing_prev[who]=0;continue;
        }
        /* The bolt costs MP (player, 2026-11-27: "mages projectiles should
         * consume mp"; costs grow with the class level, none left: no
         * attack). A hero with no MP at all (max 0) throws for free. */
        const unsigned mp_cost=!hero[0x187]?0u:disciplines.level[cls]>=25u?3u:disciplines.level[cls]>=10u?2u:1u;
        if(swing&&mage_swing_prev[who]!=0x20u&&hero[0x186]<mp_cost){
            hero[0x1C]=0;hero[0x30]=0xFF;
            if(hero[0x1ED]<46u)hero[0x1ED]=46u;
            no_jab_until[who]=frame_number+20ul;mage_swing_prev[who]=0;
            if((who==som_pad1_member_in(ram)||who==som_pad2_member(ram))&&frame_number-mp_said>=60ul){
                som_overlay_say(&overlay,"^No MP",SOM_MESSAGE_FRAMES/4u);mp_said=frame_number;
                fprintf(stderr,"[som-ai] MAGE BOLT %s refused: MP %u < %u\n",som_party_names[who],
                        (unsigned)hero[0x186],mp_cost);
            }
            continue;
        }
        if(swing&&mage_swing_prev[who]!=0x20u&&som_class_attack(ram,who,cls,map)){
            hero[0x186]=(uint8_t)(hero[0x186]-mp_cost);
            mage_swing_prev[who]=0;continue;
        }
        if(swing&&mage_swing_prev[who]!=0x20u){
            const unsigned spell=som_caster_spell(cls,0u);
            const unsigned element=som_spell_element(spell),damage=som_mage_bolt_damage(hero,cls);
            if(som_bolt_fire(mage_bolts,who,element,(int)som_word(hero+2),(int)som_word(hero+4),
                             hero[0x10],damage,map,frame_number)){
                hero[0x186]=(uint8_t)(hero[0x186]-mp_cost);
                fprintf(stderr,"[som-ai] MAGE BOLT %s %s (%u, %u MP)\n",som_party_names[who],
                        som_class_spell_label(cls,spell),damage,mp_cost);
            }
        }
        /* The native swing is only a trigger, never a physical follow-up. */
        if(swing){
            hero[0x1C]=0;hero[0x11]=0;hero[0x30]=0xFF;
            if(hero[0x1ED]<46u)hero[0x1ED]=46u;
            no_jab_until[who]=frame_number+20ul;
        }
        mage_swing_prev[who]=hero[0x1C];
    }
    if(!after)return;
    if(field)som_class_attack_frame(ram);
    for(unsigned i=0;i<SOM_BOLTS;i++){
        SomBolt *b=&mage_bolts[i];
        if(!b->active)continue;
        if(!field){b->active=0;continue;}
        const int foe=b->burst||b->kind>=SOM_BOLT_RIBBON?-1:som_duel_foe(ram,b->who);
        const int slot=som_bolt_step(b,ram,map,familiar.slot,frame_number);
        if(foe>=0&&b->active&&!b->burst){            /* a duel: the other player's hero */
            const uint8_t *o=ram+0xE000u+0x200u*(unsigned)foe;
            const int ex=(int)som_word(o+2)-b->x,ey=(int)som_word(o+4)-b->y;
            if(b->kind==SOM_BOLT_ORB&&!b->straight&&abs(ex)+abs(ey)<=SOM_ORB_SEEK){
                b->x+=ex>4?4:ex<-4?-4:ex;b->y+=ey>4?4:ey<-4?-4:ey;
            }
            if(abs(ex)<=SOM_BOLT_HIT_X+(b->big?6:0)&&abs(ey)<=SOM_BOLT_HIT_Y+(b->big?6:0)&&!(b->hits&8u)){
                b->hits|=8u;
                if(b->kind!=SOM_BOLT_SPIKE&&b->kind!=SOM_BOLT_WISP)b->burst=frame_number;
                som_duel_hit(ram,b->who,b->damage/2u);
            }
        }
        if(slot>=0){
            const uint8_t *m=ram+SOM_BOLT_MONSTER_BASE+SOM_BOLT_OBJECT*(unsigned)slot;
            monster_hit_frame[slot]=frame_number;monster_hit_who[slot]=b->who%SOM_PARTY_MEMBERS;
            som_judged_hit(ram,b->who,(unsigned)slot);
            if(b->kind==SOM_BOLT_PETAL){som_petal_hit(ram,b,(unsigned)slot);som_psi_land(ram,b,(unsigned)slot);}
            if(b->kind==SOM_BOLT_BALL&&b->move==SOM_JUTSU_SUITON_MARK&&
               som_class_status((uint8_t*)m,0x0004u,60u))
                fprintf(stderr,"[som-ai] SUITON slows monster %d\n",slot);
            if(b->who==0u&&disciplines.selected<SOM_DISCIPLINE_COUNT)
                som_xp_give(som_xp_spell_discipline(disciplines.selected),SOM_XP_SPELL,
                            m[0x180],SOM_XPK_SPELL,"mage bolt hit");
        }
    }
}
/* Turbo can charge for the quick-triggered cast without raising its
 * target. Finish revival only when that cast paid MP and left its pose. */
static void som_revival_frame(uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        SomRevival *revival=&revivals[who];
        if(!revival->deadline)continue;
        uint8_t *caster=ram+0xE000u+0x200u*who;
        uint8_t *target=ram+0xE000u+0x200u*revival->target;
        const unsigned max_hp=som_word(target+0x184);
        if(frame_number>revival->deadline||som_word(ram+0xDC)!=revival->map||
           caster[0]!=1||!som_word(caster+0x182)||!max_hp||som_word(target+0x182)){
            revival->deadline=0;
            continue;
        }
        if(caster[0x170]==0x21u&&caster[0x186]+revival->cost<=revival->mp)
            revival->paid=1;
        if(caster[0x60])continue;
        revival->deadline=0;
        if(!revival->paid)continue;
        target[0x191]&=0x7Fu;
        som_put_word(target+0x182,1u);
        som_put_word(target+0x1F1,0u);
        som_put_word(target+0x1F3,(uint16_t)(max_hp/4u));
        fprintf(stderr,"[som-ai] REVIVIFIER restored %s\n",som_party_names[revival->target]);
    }
}
/* Opted-in reactions come from a paid quick cast leaving its native pose.
 * The sampled impact point is independent of damage or a surviving target. */
static const struct { uint8_t spell,element; } som_environment_spells[]={
    {0x06,SOM_ENV_ICE},{0x07,SOM_ENV_WATER},{0x0B,SOM_ENV_WATER},
    {0x0C,SOM_ENV_FIRE},{0x0D,SOM_ENV_FIRE},{0x0E,SOM_ENV_FIRE},
    {0x10,SOM_ENV_FIRE},{0x11,SOM_ENV_FIRE},{0x13,SOM_ENV_LIGHTNING}
};

static void som_environment_queue(const uint8_t *ram,unsigned who,unsigned spell,unsigned cost,
                                    unsigned target){
    if(!environment_enabled)return;
    SomEnvCast *cast=&environment_casts[who];
    cast->deadline=0;
    if(!cost)return;
    const uint8_t *object=ram+0xE000u+0x200u*target;
    const unsigned x=som_word(object+2)>>4,y=som_word(object+4)>>4;
    if(x>=128u||y>=128u)return;
    for(unsigned i=0;i<sizeof(som_environment_spells)/sizeof(som_environment_spells[0]);i++){
        if(som_environment_spells[i].spell!=spell)continue;
        *cast=(SomEnvCast){frame_number+420u,som_env_map(ram),(uint8_t)spell,
            som_environment_spells[i].element,(uint8_t)cost,ram[0xE186u+0x200u*who],
            0,(uint8_t)x,(uint8_t)y,(uint8_t)((object[0x0B]&0x80u)!=0)};
        break;
    }
}

static void som_environment_frame(void){
    if(!environment.count&&!environment_casts[0].deadline&&
       !environment_casts[1].deadline&&!environment_casts[2].deadline)return;
    const uint8_t *ram=som_live_wram();
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xF1]){
        som_environment_clear();
        return;
    }
    if(ram[0xD0]||ram[0x7D]==1u){
        if(ram[0xD0])memset(environment_casts,0,sizeof(environment_casts));
        return;
    }
    const unsigned map=som_env_map(ram);
    if(environment.count)som_env_tick(&environment,ram,(uint32_t)frame_number);
    for(unsigned who=0;who<3u;who++){
        SomEnvCast *cast=&environment_casts[who];
        if(!cast->deadline)continue;
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        if(frame_number>cast->deadline||map!=cast->map||hero[0]!=1u||
           (hero[0x060]&&hero[0x170]!=cast->spell)){
            cast->deadline=0;
            continue;
        }
        if(hero[0x170]==cast->spell&&hero[0x186]+cast->cost<=cast->mp)cast->paid=1;
        if(hero[0x060])continue;
        if(cast->paid){
            const unsigned changed=som_env_impact(&environment,&environment_masks,ram,cast->element,
                cast->x,cast->y,cast->layer,(uint32_t)frame_number);
            if(changed)fprintf(stderr,"[som-ai] environment cast %u slot %u changed %u cells\n",
                               cast->spell,who,changed);
        }
        cast->deadline=0;
    }
}

/* Turbo's native camera is a 512px streamed BG1 page. An active tile
 * is published only when the lead actor and the native scroll independently
 * agree on the unwrapped viewport. The backend also checks each tile word. */
static int som_environment_render_prepare(void){
    if(!backend_environment_tiles||!environment.count)return 0;
    const uint8_t *ram=som_field_ram();
    if(!ram||som_env_map(ram)!=environment.map)return 0;
    const unsigned who=som_pad1_member_in(ram);
    const uint8_t *hero=ram+0xE000u+who*0x200u;
    if(hero[0]!=1u||(hero[0x0B]&0x80u))return 0;
    const int x0=(int)som_word(hero+2)-(int16_t)som_word(hero+0x20);
    const int y0=(int)som_word(hero+4)-(int16_t)som_word(hero+0x22);
    if(x0<0||y0<0||x0+256>(int)som_word(ram+0xC0)||y0+224>(int)som_word(ram+0xC2)||
       ((unsigned)x0&511u)!=(som_word(ram+0xA8)&511u)||
       ((unsigned)y0&511u)!=(som_word(ram+0xAA)&511u))return 0;

    unsigned visible=0;
    memset(environment_tile_surfaces,0,sizeof(environment_tile_surfaces));
    for(unsigned i=0;i<environment.count;i++){
        const SomEnvCell *cell=&environment.cells[i];
        const unsigned x=cell->key&127u,y=cell->key>>7&127u;
        const int sx=(int)x*16-x0,sy=(int)y*16-y0;
        if(sx<=-16||sy<=-16||sx>=256||sy>=224)continue;
        const unsigned surface=som_env_surface(cell,(uint32_t)frame_number);
        unsigned tile=0;
        uint32_t attrs=0;
        if(!surface||som_env_terrain(ram,environment.map,(int)x,(int)y,cell->key>>14,
                                    &tile,&attrs)==SOM_ENV_UNKNOWN||tile!=cell->tile||attrs!=cell->attrs)
            continue;
        const unsigned index=(y&31u)*32u+(x&31u);
        const uint8_t *words=ram+0x1C000u+tile*8u;
        for(unsigned q=0;q<4u;q++)environment_tile_words[index*4u+q]=(uint16_t)som_word(words+q*2u);
        environment_tile_surfaces[index]=(uint8_t)surface;
        visible++;
    }
    if(visible)backend_environment_tiles(environment_tile_surfaces,environment_tile_words,
        (unsigned)x0,(unsigned)y0);
    return visible!=0;
}

static int som_environment_step(const uint8_t *ram,int x,int y,int tx,int ty,unsigned place){
    if(!environment_enabled||!environment.count)return 1;
    const uint32_t now=(uint32_t)frame_number;
    return som_env_hazard(&environment,ram,tx,ty,place,now)<=
           som_env_hazard(&environment,ram,x,y,place,now);
}

static const char *const som_environment_surfaces[]={
    "clear","burning","scorched","wet","frozen","charged"
};

static int som_environment_command(const char *command){
    if(strncmp(command,"env_",4))return -1;
    const uint8_t *ram=environment_enabled?som_field_ram():NULL;
    if(!ram)return 0;
    som_env_tick(&environment,ram,(uint32_t)frame_number);
    if(!strcmp(command,"env_inspect")){
        fprintf(stderr,"[som-ai] environment map=%u generation=%u cells=%u aoe_hits=%u aoe_misses=%u\n",
            environment.map,environment.generation,environment.count,
            environment_masks.hits,environment_masks.misses);
        for(unsigned i=0;i<environment.count;i++){
            const SomEnvCell *cell=&environment.cells[i];
            const unsigned x=cell->key&127u,y=cell->key>>7&127u;
            const unsigned surface=som_env_surface(cell,(uint32_t)frame_number);
            fprintf(stderr,"[som-ai] environment tile=%u,%u layer=%u surface=%s cost=%u\n",
                x,y,(cell->key>>14)+1u,som_environment_surfaces[surface],
                som_env_hazard(&environment,ram,(int)x*16+8,(int)y*16+8,
                    (cell->key>>14)*0x80u,(uint32_t)frame_number));
        }
        return 1;
    }
    const char *tests=getenv("FLXTR_SOM_TEST_COMMANDS");
    unsigned element,x,y;
    char tail;
    if(!tests||strcmp(tests,"1")||
       sscanf(command,"env_impact_%1u_%3u_%3u%c",&element,&x,&y,&tail)!=3||
       element>=SOM_ENV_ELEMENTS||x>=128u||y>=128u)return 0;
    return som_env_impact(&environment,&environment_masks,ram,element,(int)x,(int)y,0,
                          (uint32_t)frame_number)!=0;
}

/* who: the caster, 0 the boy, 1 the girl, 2 the sprite. The three heroes run
 * the same cast (som-decomp summon-cast.md 2: same script, other pictures);
 * only the sprite's palette index differs (+0x4F 0xCF) and each has her
 * own effect-tile buffer (7E:2000 + who*0x1000). */
static int som_cast_spell_by(uint8_t *ram,unsigned who,unsigned spell){
    if(!ram||who>2u||spell>=SOM_SPELL_COUNT||!som_rom)return 0;
    if(who?!som_ally_idle(ram,who):!som_field_idle(ram))return 0;   /* busy: no cast */
    cast_who=who;
    uint8_t *hero=ram+0xE000u+0x200u*who;
    const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
    /* 0x81 hostile: monster slots; 0x01 ally and 0x00 self: the caster
     * herself (hero slot who, target who+1, as the ring's single-ally choice). */
    /* The 0x40 / 0x10 bits (Defender, Fire Bouquet, Lunar Boost 0x41, Moon
     * Energy 0x51, Burst 0xC1, Dispel 0xD1 in Turbo) read as "may also take
     * everyone": cast on one, as the ring's default single choice
     * (unverified live, 2026-11-22). Remedy's 0xE0 stays refused. */
    const int kind=som_cast_target_kind(row);
    if(kind<0){
        fprintf(stderr,"[som-ai] CAST refused: spell %#04x has unsupported targets\n",spell);
        return 0;
    }
    const int hostile=kind==0x81u;
    char message[64];
    const unsigned cost=row[15];
    if(hostile&&som_duel_foe(ram,who)>=0)return som_duel_cast(ram,who,spell,row);
    if(hero[0x186]<cost){
        snprintf(message,sizeof(message),"^%s: not enough MP|%u/%u",
                 som_spell_name(spell),(unsigned)hero[0x186],cost);
        som_overlay_say(&overlay,message,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] CAST refused: MP %u < %u\n",(unsigned)hero[0x186],cost);
        return 0;
    }
    /* Heals go to the hero with the lowest share of her HP, and not at
     * all when nobody is hurt; other ally spells to the caster. */
    const int heal=som_bolt_heal_spell(spell);
    const int target=hostile?som_cast_target(ram,who):
        heal?som_most_hurt_hero(ram,spell):(int)who;
    if(target<0){
        snprintf(message,sizeof(message),spell==0x21u?"^%s: no fallen ally":
                 heal?"^%s: nobody is hurt":"^%s: no target",
                 som_spell_name(spell));
        som_overlay_say(&overlay,message,SOM_MESSAGE_FRAMES);
        return 0;
    }
    static uint8_t spark[SOM_HERO_EFFECT_BYTES];
    if(!som_expand_effect_tiles(0xD4BA00u,SOM_WEAPON_TILES,spark))return 0;
    const unsigned element=som_spell_element(spell);
    const uint8_t nibbles=hero[0x1C4u+element/2u];
    unsigned level=element%2u?(nibbles&0x0Fu):(nibbles>>4);
    if(level>7u)level=7u;      /* level 8 needs the game's RNG ($D0:4EAC) */
    /* $C0:731F + $C0:001B */
    hero[0x170]=(uint8_t)spell;hero[0x177]=(uint8_t)element;
    hero[0x176]=1;hero[0x178]=(uint8_t)(target+1);hero[0x179]=hero[0x17A]=0;
    hero[0x172]=hero[0x173]=hero[0x174]=0xFF;
    hero[0x171]=(uint8_t)level;
    /* $C1:88C7 */
    hero[0x111]=(uint8_t)level;hero[0x108]=0;
    hero[0x04F]=who==2u?0xCFu:0xCEu;hero[0x01C]=0x40;hero[0x030]=0xFF;hero[0x011]=0x94;
    hero[0x006]=hero[0x007]=hero[0x008]=0;
    hero[0x060]=0x20;
    revivals[who].deadline=0;
    if(spell==0x21u)
        revivals[who]=(SomRevival){frame_number+420u,(unsigned)target,som_word(ram+0xDC),
                                  hero[0x186],cost,0};
    memcpy(ram+SOM_WEAPON_BUF+0x1000u*who+0x800u,spark,sizeof(spark));   /* $C1:8634 */
    if(hostile&&target>=0){
        const uint8_t *m=ram+0xE000u+0x200u*(unsigned)target;
        xp_spell_slot=target;xp_spell_hp=(uint16_t)(m[0x182]|m[0x183]<<8);
        xp_spell_species=m[0x180];xp_spell_frame=frame_number;
    }
    som_environment_queue(ram,who,spell,cost,(unsigned)target);
    fprintf(stderr,"[som-ai] CAST %s %s Lv.%u at %s slot %d (MP %u, cost %u)\n",
            som_party_names[who],som_spell_name(spell),level,hostile?"monster":"hero",target,
            (unsigned)hero[0x186],cost);
    return 1;
}
static int som_cast_spell(uint8_t *ram,unsigned spell){return som_cast_spell_by(ram,0u,spell);}
/* Kage Bunshin clones (src/som_bunshin.h). Explosion damage grows with
 * the Ninjutsu discipline level. */
static unsigned som_bunshin_damage(void){
    return 10u+disciplines.level[2]/2u+(unsigned)som_perk(SOM_EFFECT_CLONE_DAMAGE);
}
static unsigned som_hero_place(const uint8_t *hero){return hero[0x00B];}
static void som_bunshin_explode(uint8_t *ram,int x,int y){
    som_bun_boom(bunshin_booms,x,y,0,frame_number);
    const unsigned hit=som_bun_blast(ram,x,y,som_bunshin_damage(),familiar.slot);
    if(hit)som_xp_give(SOM_DISC_NINJUTSU,SOM_XP_CLONE,0xF0u,SOM_XPK_CLONE,"clone explosion");
    fprintf(stderr,"[som-ai] BUNSHIN explosion at %d,%d: %u monster(s), %u damage\n",
            x,y,hit,som_bunshin_damage());
}
/* Swap the hero into a clone. flee: substitution away from a monster at
 * (fx, fy): the clone is used up and the spot he left explodes. Otherwise
 * the clone takes his old spot. */
static int som_bunshin_swap(uint8_t *ram,int flee,int fx,int fy,int dir_x,int dir_y){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram)return 0;
    uint8_t *hero=ram+0xE000u+0x200u*bunshin_owner;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    if(bunshin.map!=som_bun_u16(ram+0xDC))return 0;
    const unsigned place=som_hero_place(hero);
    SomBunshin eligible=bunshin;
    for(unsigned k=0;k<SOM_BUN_COUNT;k++){
        if(!bunshin.alive[k])continue;
        if(!som_bun_spot_open(ram,bunshin.x[k],bunshin.y[k],place)){
            bunshin.alive[k]=0;eligible.alive[k]=0;
        }else if(!som_bun_path_open(ram,hx,hy,bunshin.x[k],bunshin.y[k],place))
            eligible.alive[k]=0;
    }
    const int i=som_bun_pick(&eligible,hx,hy,flee,fx,fy,dir_x,dir_y);
    if(i<0)return 0; /* never write an unsafe destination to WRAM */
    const int nx=bunshin.x[i],ny=bunshin.y[i];
    hero[2]=(uint8_t)nx;hero[3]=(uint8_t)(nx>>8);
    hero[4]=(uint8_t)ny;hero[5]=(uint8_t)(ny>>8);
    hero[0x006]=hero[0x007]=0;camera_catch_until=frame_number+60ul;
    bunshin.hero_x=nx;bunshin.hero_y=ny;
    bunshin.swap_ready=frame_number+SOM_BUN_SWAP_COOLDOWN;
    som_bun_boom(bunshin_booms,nx,ny,1,frame_number);
    if(flee){
        bunshin.alive[i]=0;
        som_bunshin_explode(ram,hx,hy);
        som_overlay_say(&overlay,"^Kawarimi no Jutsu!",SOM_MESSAGE_FRAMES/2u);
    }else{
        bunshin.x[i]=hx;bunshin.y[i]=hy;
        som_bun_boom(bunshin_booms,hx,hy,1,frame_number);
    }
    som_bun_reform(&bunshin,nx,ny);
    fprintf(stderr,"[som-ai] BUNSHIN %s: hero %d,%d -> clone %d at %d,%d\n",
            flee?"substitution":"swap",hx,hy,i,nx,ny);
    return 1;
}
/* The native cast queue names real actor slots. A decoy has no such
 * slot, so absorb the queued single-target cast and draw its impact at
 * the decoy. The caster keeps its animation and pays the normal MP cost.
 * C8:E6D4 ignores hits once the cast's hit list is full. */
static void som_bunshin_absorb_magic(uint8_t *ram){
    if(bunshin_shunshin)return;
    for(unsigned slot=0;slot<3u;slot++){
        uint8_t *caster=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        if((int)slot==familiar.slot||!som_bun_monster_alive(caster)||
           (caster[0x140]!=0x44u&&caster[0x60]!=0x20u)||
           caster[0x176]!=1u||caster[0x178]!=bunshin_owner+1u||
           caster[0x179]||caster[0x17A]||
           caster[0x172]!=0xFFu||caster[0x173]!=0xFFu||caster[0x174]!=0xFFu)
            continue;
        const unsigned spell=caster[0x170];
        if(spell>=SOM_SPELL_COUNT)continue;
        const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
        if(!row||!(row[8]&0x80u))continue;
        const int x=(int)som_word(caster+2),y=(int)som_word(caster+4);
        int decoy=-1,nearest=0;
        for(unsigned i=0;i<SOM_BUN_COUNT;i++){
            if(!bunshin.alive[i])continue;
            const int distance=abs(bunshin.x[i]-x)+abs(bunshin.y[i]-y);
            if(decoy<0||distance<nearest){decoy=(int)i;nearest=distance;}
        }
        if(decoy<0)return;
        caster[0x172]=0;caster[0x173]=1;caster[0x174]=2;
        caster[0x176]=caster[0x178]=0;
        caster[0x186]=(uint8_t)(caster[0x186]>row[15]?caster[0x186]-row[15]:0);
        bunshin.alive[decoy]=0;
        som_bun_boom(bunshin_booms,bunshin.x[decoy],bunshin.y[decoy],1,frame_number);
        som_overlay_say(&overlay,"^Kage Bunshin|spell absorbed",SOM_MESSAGE_FRAMES/3u);
        fprintf(stderr,"[som-ai] BUNSHIN absorbed %s from enemy slot %u for %s\n",
                som_spell_label(spell),slot,som_party_names[bunshin_owner]);
    }
}
static void som_bunshin_frame(uint8_t *ram){
    if(!ram||!som_bun_alive(&bunshin))return;
    uint8_t *hero=ram+0xE000u+0x200u*bunshin_owner;
    const int field=hero[0]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    const int same_map=som_bun_u16(ram+0xDC)==bunshin.map;
    if(!field||!same_map||frame_number>bunshin.until){
        const int detonate=bunshin_shunshin&&field&&same_map;
        if(same_map)
            for(unsigned i=0;i<SOM_BUN_COUNT;i++)
                if(bunshin.alive[i]){
                    if(detonate)som_bunshin_explode(ram,bunshin.x[i],bunshin.y[i]);
                    else som_bun_boom(bunshin_booms,bunshin.x[i],bunshin.y[i],1,frame_number);
                }
        som_bun_clear(&bunshin);bunshin_shunshin=0;return;
    }
    som_bunshin_absorb_magic(ram);
    if(!som_bun_alive(&bunshin))return;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    som_bun_follow(&bunshin,ram,hx,hy,som_hero_place(hero));
    for(unsigned i=0;i<SOM_BUN_COUNT;i++){
        if(!bunshin.alive[i]||som_bun_toucher(ram,bunshin.x[i],bunshin.y[i],SOM_BUN_TOUCH_X,
                                              SOM_BUN_TOUCH_Y,familiar.slot)<0)continue;
        bunshin.alive[i]=0;
        som_bunshin_explode(ram,bunshin.x[i],bunshin.y[i]);
        som_overlay_say(&overlay,"^Bunshin Daibakuha!",SOM_MESSAGE_FRAMES/2u);
    }
    if(!som_bun_alive(&bunshin)){bunshin_shunshin=0;return;}
    if(bunshin_shunshin){
        /* Shunshin: a monster at the hero sets off every clone at once. */
        if(som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X,SOM_BUN_HERO_TOUCH_Y,familiar.slot)<0)
            return;
        for(unsigned i=0;i<SOM_BUN_COUNT;i++)
            if(bunshin.alive[i])som_bunshin_explode(ram,bunshin.x[i],bunshin.y[i]);
        som_bun_clear(&bunshin);bunshin_shunshin=0;
        som_overlay_say(&overlay,"^Shunshin|Daibakuha!",SOM_MESSAGE_FRAMES/2u);
        return;
    }
    if(frame_number<bunshin.swap_ready)return;
    const int toucher=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X,SOM_BUN_HERO_TOUCH_Y,
                                      familiar.slot);
    if(toucher>=0){
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+(unsigned)toucher*SOM_BUN_OBJECT;
        som_bunshin_swap(ram,1,(int)som_bun_u16(o+2),(int)som_bun_u16(o+4),0,0);
    }
}
static int som_bunshin_booming(void){
    for(unsigned i=0;i<SOM_BUN_BOOMS;i++)
        if(bunshin_booms[i].start&&frame_number-bunshin_booms[i].start<SOM_BUN_BOOM_FRAMES)return 1;
    return 0;
}
/* Clones and explosions on the frame copy; (hero_x, hero_y) = the hero on
 * the base screen. */
static void som_bunshin_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,
                             int hero_x,int hero_y){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    const uint8_t *hero=ram+0xE000u+0x200u*bunshin_owner;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    const uint8_t *vram=backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=SOM_BUN_VRAM_SIZE?
        backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM):NULL;
    if(vram)
        for(unsigned i=0;i<SOM_BUN_COUNT;i++)
            if(bunshin.alive[i])
                som_bun_draw_copy_oam(pixels,width,height,pitch,pixel_format,ram,
                                      oam_shown_valid?oam_shown:ram+0x0800u,vram,bunshin_owner,
                                      bunshin.x[i]-hx,bunshin.y[i]-hy);
    for(unsigned who=0;who<3u;who++){
        SomKawarimi *k=&kawarimi[who];
        if(!k->log)continue;
        const unsigned long age=frame_number-k->log;
        if(age>=SOM_KAWARIMI_LOG_FRAMES||som_bun_u16(ram+0xDC)!=k->map)k->log=0;
        else{
            const uint8_t *o=ram+0xE000u+0x200u*who;
            const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
            som_bun_draw_log(pixels,width,height,pitch,pixel_format,
                k->x-(int)som_word(ram+cam),k->y-(int)som_word(ram+cam+2));
        }
    }
    for(unsigned i=0;i<SOM_BUN_BOOMS;i++){
        SomBoom *b=&bunshin_booms[i];
        if(!b->start)continue;
        const unsigned long age=frame_number-b->start;
        if(age>=SOM_BUN_BOOM_FRAMES){b->start=0;continue;}
        if(b->smoke==2){
            if(age>=10u){b->start=0;continue;}
            /* Tiny amber/copper impact puff, 5-9 native pixels wide. */
            const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
            const int cx=hero_x+b->x-hx,cy=hero_y+b->y-hy-8;
            const int radius=2+(int)age/4;
            const uint32_t hot=som_overlay_color(pixel_format,255,184,64);
            const uint32_t warm=som_overlay_color(pixel_format,218,105,39);
            const uint32_t dark=som_overlay_color(pixel_format,128,55,38);
            for(int dy=-radius;dy<=radius;dy++)for(int dx=-radius;dx<=radius;dx++){
                int d=dx*dx+dy*dy,x=cx+dx,y=cy+dy;
                if(d>radius*radius||x<0||y<0||x>=(int)(width/sx)||y>=(int)(height/sy))continue;
                if(render_budget.tier>=2u&&age>=3u&&(dx||dy)&&((dx+dy)&1))continue;
                if(age>2u&&((unsigned)(dx*7+dy*13+(int)age)&7u)<age/2u)continue;
                uint32_t c=age<3u&&d<=2?hot:age<6u?warm:dark;
                som_overlay_fill(pixels,pitch,pixel_format,(unsigned)x*sx,(unsigned)y*sy,sx,sy,c);
            }
            continue;
        }
        som_bun_draw_boom(pixels,width,height,pitch,pixel_format,
                          hero_x+(b->x-hx),hero_y+(b->y-hy)-8,(unsigned)age,b->smoke);
    }
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1||!som_word(o+0x182)||som_disc_member_class(&disciplines,who)!=3u)continue;
        const uint8_t (*rgb)[3]=som_bolt_rgb[som_spell_element(som_caster_spell(3u,0u))%SOM_BOLT_ELEMENTS];
        const int ox=hero_x+((int)som_word(o+2)-hx),oy=hero_y+((int)som_word(o+4)-hy)-12;
        for(unsigned k=0;k<mage_orbs[who];k++){
            const int8_t *v=som_bolt_ring[(frame_number/5ul+k*3u)&7u];
            som_bolt_dot(pixels,width,height,pitch,pixel_format,ox+v[0]*15/8,oy+v[1]*7/8,2,
                         som_overlay_color(pixel_format,rgb[1][0],rgb[1][1],rgb[1][2]));
            som_bolt_dot(pixels,width,height,pitch,pixel_format,ox+v[0]*15/8,oy+v[1]*7/8,0,
                         som_overlay_color(pixel_format,rgb[0][0],rgb[0][1],rgb[0][2]));
        }
    }
    for(unsigned i=0;i<SOM_BOLTS;i++){
        const SomBolt *b=&mage_bolts[i];
        if(!b->active)continue;
        const int bx=hero_x+(b->x-hx),by=hero_y+(b->y-hy)-10;
        if(b->kind==SOM_BOLT_STAR&&!b->burst){          /* the ROM's shuriken, small and spinning */
            const uint8_t *art=som_rom_at(0xD28400u+SOM_ICON_BYTES*0x7Bu,SOM_ICON_BYTES);
            if(art&&width==256u){
                uint8_t icon[256];som_icon_decode(art,icon);
                som_icon_draw_small(pixels,width,height,pitch,pixel_format,icon,bx-4,by-4,
                                    (unsigned)frame_number&3u);
            }
            continue;
        }
        som_bolt_draw(pixels,width,height,pitch,pixel_format,b,bx,by,frame_number);
    }
}
/* Swordsman bash: see SOM_BASH_LUNGE_FRAMES. */
static int som_bash_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||bash_stage||evade_active||special_stage)return 0;
    uint8_t *hero=SOM_ACT(ram);
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    /* The run's own start conditions ($02:B6CD). */
    if(hero[0x060]||hero[0x01C]||hero[0x00A]||hero[0x01A]||hero[0x01B]||
       (som_word(hero+0x190)&0xC160u))return 0;
    if(hero[0x1ED]){
        som_overlay_say(&overlay,"^Bash|catch your breath",SOM_MESSAGE_FRAMES/2u);
        return 0;
    }
    const unsigned weapon=bash_kick?0u:1u;           /* glove for the kick, else sword */
    const int equipped=som_actor?som_equip_ally_weapon(ram,som_actor,weapon):
        som_equip_weapon(ram,weapon);
    if(equipped!=SOM_EQUIP_OK)return 0;
    bash_stage=SOM_BASH_LUNGE;bash_started=frame_number;
    som_overlay_say(&overlay,bash_kick?"^Flying kick!":"^Bash!",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] %s lunge\n",bash_kick?"FLYING KICK":"BASH");
    return 1;
}
/* Martial Arts' X: see SOM_FLYKICK_LIFT. Returns 1 when it started. */
static int som_flykick_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||som_actor_class()!=SOM_DISC_MARTIAL_ARTS||flykick.active)return 0;
    bash_kick=1;
    if(!som_bash_start(ram)){bash_kick=0;return 0;}
    som_cartwheel_load();
    uint8_t *hero=SOM_ACT(ram);
    const unsigned id=hero[0x180],facing=hero[0x010];
    const unsigned pack_facing=(facing&0x7Fu)==0x02u?2u:facing==0x01u?1u:0u;
    SomWorkEntry entry;
    if(cartwheel_pack&&id>=0x80u&&id<=0x82u&&
       som_work_find(cartwheel_pack,cartwheel_pack_size,SOM_FLYKICK_KIND+id-0x80u,pack_facing,&entry)){
        memset(&flykick,0,sizeof(flykick));
        flykick.active=1;flykick.slot=som_actor;flykick.kind=id;
        flykick.dir=facing==0x82u?3u:pack_facing;
        flykick.start=frame_number;flykick.entry=entry;flykick.own_palette=1;
        flykick.length=som_work_swing_frames(&entry);
        flykick_hid=!(hero[0x0E]&0x80u);
        hero[0x0E]|=0x80u;
    }
    return 1;
}
static void som_flykick_end(uint8_t *ram){
    if(!flykick.active)return;
    if(ram&&flykick_hid)SOM_ACT(ram)[0x00E]&=(uint8_t)~0x80u;
    flykick.active=0;flykick_hid=0;
}
/* Each frame: the jump arc over the run, landing at the strike; the
 * drawing ends with its frames, or with the finisher it started. */
static void som_flykick_frame(uint8_t *ram){
    if(!flykick.active)return;
    const unsigned long t=frame_number-flykick.start;
    if(bash_stage==SOM_BASH_LUNGE){
        const long l=(long)SOM_BASH_LUNGE_FRAMES,k=(long)t;
        flykick.lift=k>=l?SOM_FLYKICK_LIFT/3:(int)(4l*SOM_FLYKICK_LIFT*k*(l-k)/(l*l));
        if(flykick.lift<SOM_FLYKICK_LIFT/3&&k>l/2)flykick.lift=SOM_FLYKICK_LIFT/3;
    }else flykick.lift=0;
    const int game_over=!ram||SOM_ACT(ram)[0x000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F;
    if(game_over||(!bash_stage&&!special_stage&&t>=flykick.length)||t>180ul)som_flykick_end(ram);
}
/* who: the Ninja whose boomerang hit (any hero; player, 2026-11-27:
 * "everything for boy is for girl and sprite too"). One clone at a time. */
static void som_fuma_start(const uint8_t *ram,unsigned slot,unsigned base,unsigned who){
    if(!ram||fuma.active||frame_number<fuma_ready||slot>2u||!base||who>=SOM_PARTY_MEMBERS)return;
    som_cartwheel_load();
    const uint8_t *hero=ram+0xE000u+0x200u*who,*m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const unsigned id=hero[0x180];
    if(!cartwheel_pack||id<0x80u||id>0x82u)return;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    const int mx=(int)som_bun_u16(m+2),my=(int)som_bun_u16(m+4);
    int cx=mx,cy=my;
    unsigned facing,dir;
    if(abs(hx-mx)>=abs(hy-my)){                 /* beside it, facing it */
        const int side=hx>=mx?1:-1;
        cx=mx+side*SOM_FUMA_OFFSET;facing=2u;dir=side>0?3u:2u;
    }else{                                      /* above or below it */
        const int side=hy>=my?1:-1;
        cy=my+side*SOM_FUMA_OFFSET;facing=side>0?0u:1u;dir=facing;
    }
    SomWorkEntry entry;
    if(!som_work_find(cartwheel_pack,cartwheel_pack_size,SOM_FUMA_KIND+id-0x80u,facing,&entry))
        return;
    unsigned level=disciplines.level[SOM_DISC_NINJUTSU];
    const unsigned sword=hero[0x1C0]&0x0Fu;
    if(level>sword)level=sword;
    level+=(unsigned)som_perk_of(who,SOM_EFFECT_FUMA_LEVEL);  /* Fuma Mastery */
    if(level>8u)level=8u;
    unsigned damage=base*(2u+level)/2u;
    if(damage>0xFFu)damage=0xFFu;
    memset(&fuma,0,sizeof(fuma));
    fuma.active=1;fuma.slot=who;fuma.kind=id;fuma.dir=dir;fuma.entry=entry;fuma.own_palette=1;
    fuma.fixed=1;fuma.wx=cx;fuma.wy=cy;
    fuma.start=frame_number+SOM_FUMA_APPEAR;
    const unsigned long swing=som_work_swing_frames(&entry);
    fuma.length=swing+SOM_FUMA_LINGER;
    fuma_strike_at=fuma.start+swing*2ul/3ul;
    fuma_end_at=fuma.start+fuma.length;
    fuma_target=(int)slot;fuma_target_id=m[0x180];fuma_damage=damage;fuma_level=level;
    fuma_struck=0;
    som_bun_boom(bunshin_booms,cx,cy,1,frame_number);
    char text[48];
    snprintf(text,sizeof(text),"^Fuma|shadow strike level %u",level);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] FUMA clone at %d,%d strikes monster %u: level %u, %u damage "
            "(boomerang hit %u, %s)\n",cx,cy,slot,level,damage,base,som_party_names[who]);
}
/* Each frame: the clone's strike lands two thirds into the swing; then it
 * holds its pose and vanishes in smoke. */
static void som_fuma_frame(uint8_t *ram){
    if(!fuma.active)return;
    const int field=ram&&ram[0xE000u+0x200u*(fuma.slot%SOM_PARTY_MEMBERS)]==1&&
                    ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    if(field&&!fuma_struck&&frame_number>=fuma_strike_at){
        fuma_struck=1;
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)fuma_target;
        if(som_bun_monster_alive(m)&&m[0x180]==fuma_target_id){
            /* The boomerang just hit it: Coup de Grace and Last Resort apply. */
            fuma_damage+=som_perk_bonus(fuma.slot%SOM_PARTY_MEMBERS,(unsigned)fuma_target,fuma_damage,"fuma strike");
            monster_hit_frame[fuma_target]=frame_number;monster_hit_who[fuma_target]=fuma.slot%SOM_PARTY_MEMBERS;
            const unsigned pending=m[0x1F1]+fuma_damage;
            m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
            som_xp_give(SOM_DISC_NINJUTSU,SOM_XP_HIT,m[0x180],SOM_XPK_HIT,"fuma strike");
            fprintf(stderr,"[som-ai] FUMA strike: %u damage queued on monster %d\n",
                    fuma_damage,fuma_target);
        }else fprintf(stderr,"[som-ai] FUMA strike missed: monster %d gone\n",fuma_target);
    }
    if(!field||frame_number>=fuma_end_at){
        if(field)som_bun_boom(bunshin_booms,fuma.wx,fuma.wy,1,frame_number);
        fuma.active=0;fuma_target=-1;fuma_ready=frame_number+SOM_FUMA_COOLDOWN;
    }
}
static int som_blink_start_raw(uint8_t *ram,int tx,int ty){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||blink_active||evade_active||bash_stage||special_stage)return 0;
    if(frame_number<blink_ready){
        fprintf(stderr,"[som-ai] BLINK refused: ready in %lu frames\n",blink_ready-frame_number);
        return 0;
    }
    uint8_t *hero=SOM_ACT(ram);
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    const int x0=(int)som_bun_u16(hero+2),y0=(int)som_bun_u16(hero+4);
    if(tx<0||ty<0||abs(tx-x0/16)>SOM_BLINK_RANGE||abs(ty-y0/16)>SOM_BLINK_RANGE){
        fprintf(stderr,"[som-ai] BLINK refused: tile %d,%d out of range\n",tx,ty);
        return 0;
    }
    /* The tile centre first, then nearby spots the hero's box fits in: a
     * tile he walked through can be too narrow at its centre (tile 30,19
     * on map 130 refused again and again, 2026-11-19). */
    static const int near[][2]={{0,0},{0,-4},{0,4},{-4,0},{4,0},{-4,-4},{4,-4},{-4,4},{4,4},
                                {0,-7},{0,7},{-7,0},{7,0}};
    int x=0,y=0,found=0;
    for(unsigned k=0;k<sizeof(near)/sizeof(near[0])&&!found;k++){
        x=tx*16+8+near[k][0];y=ty*16+8+near[k][1];
        const unsigned place=som_hero_place(hero);
        found=som_bun_spot_open(ram,x,y,place)&&som_blink_spot_ok(ram,x,y)&&
              som_move_event_free(ram,x0,y0,x,y,place);
    }
    if(!found){
        fprintf(stderr,"[som-ai] BLINK refused: tile %d,%d is not open ground\n",tx,ty);
        return 0;
    }
    som_blink_go(ram,x,y);
    som_overlay_say(&overlay,"^Blink",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] BLINK from %d,%d to tile %d,%d (%d,%d)\n",x0,y0,tx,ty,x,y);
    return 1;
}
/* The player's Blink (Ninjutsu: A in the X wait): up to SOM_BLINK_DASH_PX
 * along the held direction (else the facing), stopping before the first
 * ground the hero cannot stand on, so it never crosses a wall. */
static int som_blink_dash_raw(uint8_t *ram,int dx,int dy){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||blink_active||evade_active||bash_stage||special_stage)return 0;
    uint8_t *hero=SOM_ACT(ram);
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    if(frame_number<blink_ready){
        char text[48];
        snprintf(text,sizeof(text),"^Blink|ready in %lus",(blink_ready-frame_number+59ul)/60ul);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    (void)som_lock_evasion_direction(&dx,&dy);
    if(!dx&&!dy){
        const unsigned facing=hero[0x010];
        if(facing==0x02u)dx=1;else if(facing==0x82u)dx=-1;else if(facing==0x01u)dy=1;else dy=-1;
    }
    const int x0=(int)som_bun_u16(hero+2),y0=(int)som_bun_u16(hero+4);
    const unsigned place=som_hero_place(hero);
    int reach=0;
    for(int d=8;d<=SOM_BLINK_DASH_PX;d+=8){
        if(!som_bun_path_open(ram,x0,y0,x0+dx*d,y0+dy*d,place)||
           !som_blink_spot_ok(ram,x0+dx*d,y0+dy*d))break;
        reach=d;
    }
    if(reach<24){
        som_overlay_say(&overlay,"^Blink|no room",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    som_blink_go(ram,x0+dx*reach,y0+dy*reach);
    som_overlay_say(&overlay,"^Blink",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] BLINK (X then A) %d px toward %d,%d\n",reach,dx,dy);
    return 1;
}
/* The hidden straight-line travel shared by Blink and the Fuma swap. */
static int som_blink_go(uint8_t *ram,int x,int y){
    uint8_t *hero=SOM_ACT(ram);
    blink_active=1;blink_tx=x;blink_ty=y;
    blink_hid=!(hero[0x0E]&0x80u);
    hero[0x0E]|=0x80u;
    som_bun_boom(bunshin_booms,(int)som_bun_u16(hero+2),(int)som_bun_u16(hero+4),1,frame_number);
    return 1;
}
static int som_fuma_swap(uint8_t *ram){
    if(!ram||!fuma.active||frame_number<fuma.start||blink_active||
       som_actor!=fuma.slot||som_actor_class()!=SOM_DISC_NINJUTSU)return 0;
    uint8_t *hero=SOM_ACT(ram);
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0)return 0;
    const unsigned place=som_hero_place(hero);
    if(!som_bun_spot_open(ram,fuma.wx,fuma.wy,place)||
       !som_move_event_free(ram,(int)som_word(hero+2),(int)som_word(hero+4),fuma.wx,fuma.wy,place)){
        fprintf(stderr,"[som-ai] FUMA swap refused: the clone stands where the hero cannot\n");
        return 0;
    }
    if(!fuma_struck){fuma_strike_at=frame_number;som_fuma_frame(ram);}
    const int x=fuma.wx,y=fuma.wy;
    fuma.active=0;fuma_target=-1;fuma_ready=frame_number+SOM_FUMA_COOLDOWN;
    som_blink_go(ram,x,y);
    blink_is_swap=1;               /* not a Blink: its cooldown is untouched */
    som_overlay_say(&overlay,"^Fuma|swap",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] FUMA swap: hero takes the clone's place at %d,%d\n",x,y);
    return 1;
}
/* Each frame of a blink: SOM_BLINK_SPEED px per axis toward the landing
 * spot, camera along; smoke and the hero back on arrival. */
static void som_blink_frame(uint8_t *ram){
    if(!blink_active)return;
    uint8_t *hero=ram?SOM_ACT(ram):NULL;
    const int field=ram&&hero[0]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    int x=field?(int)som_bun_u16(hero+2):0,y=field?(int)som_bun_u16(hero+4):0;
    if(field){
        const int dx=blink_tx-x,dy=blink_ty-y;
        const int sx=dx>SOM_BLINK_SPEED?SOM_BLINK_SPEED:dx<-SOM_BLINK_SPEED?-SOM_BLINK_SPEED:dx;
        const int sy=dy>SOM_BLINK_SPEED?SOM_BLINK_SPEED:dy<-SOM_BLINK_SPEED?-SOM_BLINK_SPEED:dy;
        if(som_move_event_free(ram,x,y,x+sx,y+sy,som_hero_place(hero))){
            x+=sx;y+=sy;
            som_put_word(hero+2,(uint16_t)x);som_put_word(hero+4,(uint16_t)y);
            hero[0x006]=hero[0x007]=0;
            som_camera_follow_axis(ram,hero,0u,sx,0);som_camera_follow_axis(ram,hero,1u,sy,0);
            if(x!=blink_tx||y!=blink_ty)return;
            som_blink_bring_party(ram);
            som_bun_boom(bunshin_booms,x,y,1,frame_number);
            fprintf(stderr,"[som-ai] BLINK arrived at %d,%d\n",x,y);
        }else fprintf(stderr,"[som-ai] BLINK stopped at a native movement boundary\n");
    }
    if(ram&&blink_hid)SOM_ACT(ram)[0x00E]&=(uint8_t)~0x80u;
    if(!blink_is_swap)                         /* Shadow Step shortens it */
        blink_ready=frame_number+SOM_BLINK_COOLDOWN*(unsigned long)(100-som_perk(
            SOM_EFFECT_BLINK_COOLDOWN_CUT))/100ul;
    blink_active=0;blink_hid=0;blink_is_swap=0;
}
static void som_companion_frame(uint8_t *ram){
    if(!companion.active)return;
    companion.draw.active=0;
    if(familiar.slot<0){
        if(!familiar_carry.valid&&!familiar_pending&&!clone_pending_until){
            companion.active=0;
            fprintf(stderr,"[som-ai] COMPANION gone\n");
        }
        return;                                    /* carried across a map */
    }
    if(!ram||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F)return;
    som_cartwheel_load();
    if(!cartwheel_pack)return;
    const unsigned slot=3u+(unsigned)familiar.slot;
    uint8_t *o=ram+SOM_NPC_OBJECT(slot);
    o[0x0E]|=0x80u;                                /* the monster sprite stays hidden */
    if(!companion.switched_at||(frame_number%SOM_COMPANION_LOOK_FRAMES==0&&
                                frame_number-companion.switched_at>=SOM_COMPANION_SWITCH_FRAMES)){
        const char *why="";
        const unsigned pick=som_companion_pick(ram,slot,&why);
        const int first=!companion.switched_at;
        if(pick!=companion.cls||first){
            companion.switched_at=frame_number;
            companion.cls=pick;
            som_bun_boom(bunshin_booms,(int)som_bun_u16(o+2),(int)som_bun_u16(o+4),1,frame_number);
            fprintf(stderr,"[som-ai] COMPANION %s (%s)\n",som_discipline_names[pick],why);
        }
    }
    const int x=(int)som_bun_u16(o+2),y=(int)som_bun_u16(o+4);
    const int dx=x-companion.px,dy=y-companion.py;
    if(dx||dy){
        if(frame_number-companion.moved_at>SOM_COMPANION_MOVING)companion.walk_start=frame_number;
        companion.moved_at=frame_number;
        if(abs(dx)>=abs(dy)){companion.facing=2u;companion.dir=dx>0?2u:3u;}
        else{companion.facing=dy>0?1u:0u;companion.dir=companion.facing;}
    }
    companion.px=x;companion.py=y;
    if(familiar.last_strike!=companion.strike_seen){   /* she struck: face the target */
        companion.strike_seen=familiar.last_strike;companion.swing_at=frame_number;
        if(familiar.target>=0){
            const uint8_t *t=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)familiar.target;
            const int tx=(int)som_bun_u16(t+2)-x,ty=(int)som_bun_u16(t+4)-y;
            if(abs(tx)>=abs(ty)){companion.facing=2u;companion.dir=tx>0?2u:3u;}
            else{companion.facing=ty>0?1u:0u;companion.dir=companion.facing;}
        }
    }
    const unsigned weapon=som_disc_weapons[companion.cls][0];
    SomWorkEntry swing,walk;
    const int have_swing=som_work_find(cartwheel_pack,cartwheel_pack_size,
                                       SOM_COMPANION_SWING+weapon,companion.facing,&swing);
    if(!som_work_find(cartwheel_pack,cartwheel_pack_size,SOM_COMPANION_WALK,companion.facing,&walk))
        return;
    SomDisciplines as_class=disciplines;as_class.selected=(uint8_t)companion.cls;
    SomNpcWorkState *d=&companion.draw;
    memset(d,0,sizeof(*d));
    d->active=1;d->slot=slot;d->kind=SOM_COMPANION_WALK;d->dir=companion.dir;
    d->profile=som_disc_visual_profile(&as_class);
    if(have_swing&&frame_number-companion.swing_at<som_work_swing_frames(&swing)){
        d->entry=swing;d->start=companion.swing_at;            /* her class weapon */
    }else if(frame_number-companion.moved_at<=SOM_COMPANION_MOVING){
        d->entry=walk;d->start=companion.walk_start;d->no_rest=1;   /* walking */
    }else{
        d->entry=walk;d->start=frame_number;                    /* standing */
    }
}
/* Before each emulated frame: advance the bash. */
static void som_bash_tick(void){
    if(!bash_stage||!backend_retro_get_memory_data)return;
    uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram){bash_stage=SOM_BASH_NONE;return;}
    uint8_t *hero=SOM_ACT(ram);
    const unsigned long t=frame_number-bash_started;
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||t>60ul){
        bash_stage=SOM_BASH_NONE;bash_kick=0;return;
    }
    if(bash_stage==SOM_BASH_LUNGE){
        const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
        const int close=som_bun_toucher(ram,hx,hy,SOM_BASH_REACH,SOM_BASH_REACH,familiar.slot)>=0;
        const int stopped=t>=3ul&&!hero[0x006]&&!hero[0x007];   /* a wall */
        if(t>=SOM_BASH_LUNGE_FRAMES||(t>=2ul&&close)||stopped){
            bash_stage=SOM_BASH_RELEASE;bash_started=frame_number;
        }
    }else if(bash_stage==SOM_BASH_RELEASE){
        /* Releasing A loaded the run gauge E1ED; the swing hits at full. */
        hero[0x1ED]=0;
        const unsigned level=bash_kick?som_combo_effective_level():0u;
        const unsigned hits=combo.hits;
        if(level){                 /* the kick lands as the combo finisher */
            bash_stage=SOM_BASH_NONE;bash_kick=0;
            special_from_ai=flykick_from_ai;
            const int finisher=som_special_start(0,level);
            special_from_ai=0;flykick_from_ai=0;
            if(finisher){
                special_chord=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_X);special_suppress=1;
                char text[64];
                snprintf(text,sizeof(text),"^Flying kick|%u-hit combo, level %u",hits,level);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
                fprintf(stderr,"[som-ai] FLYING KICK finisher: %u hits, level %u\n",hits,level);
                return;
            }
            bash_kick=1;           /* refused: the plain kick */
        }
        bash_stage=SOM_BASH_STRIKE;bash_started=frame_number;
        som_combo_swing(0);
    }else if(t>=SOM_BASH_STRIKE_FRAMES){
        bash_stage=SOM_BASH_NONE;
        fprintf(stderr,"[som-ai] %s strike\n",bash_kick?"FLYING KICK":"BASH");
        bash_kick=0;flykick_from_ai=0;
    }
}
/* Field play, no event, not casting, not in a pose or power attack, not
 * knocked out or held by a status that stops movement: a dodge or jutsu
 * may start. */
static int som_jutsu_free(const uint8_t *ram){
    const uint8_t *hero=SOM_ACT(ram);
    return !(native_move_handoff.frames||hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||
             hero[0x060]||hero[0x01C]==0x40||hero[0x01C]==0x80||
             (som_word(hero+0x190)&0xC160u));
}
/* A shadow clone on each side of the ninja, across his facing (clone,
 * ninja, clone): Kage Bunshin (long-range weapon, on A; swap) and Shunshin
 * (short-range weapon, AI; explosive, bunshin_shunshin). */
static int som_clone_jutsu_raw(uint8_t *ram,const char *jutsu){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    uint8_t *hero=SOM_ACT(ram);
    const unsigned made=som_bun_spawn(&bunshin,ram,(int)som_bun_u16(hero+2),
        (int)som_bun_u16(hero+4),hero[0x010],som_hero_place(hero),frame_number);
    if(!made){
        som_overlay_say(&overlay,"^No room|for shadow clones",SOM_MESSAGE_FRAMES/2u);
        return 0;
    }
    for(unsigned i=0;i<SOM_BUN_COUNT;i++)
        if(bunshin.alive[i])som_bun_boom(bunshin_booms,bunshin.x[i],bunshin.y[i],1,frame_number);
    bunshin_owner=som_actor;
    bunshin_shunshin=!strcmp(jutsu,"Shunshin no Jutsu");
    char title[40];snprintf(title,sizeof(title),"^%s",jutsu);
    som_overlay_say(&overlay,title,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] JUTSU %s: %u clone(s)\n",jutsu,made);
    return 1;
}
/* Cartwheel evade (Martial Arts, Roguecraft; som_disc_dodge .cartwheel):
 * the game's own miss reaction. When a hit on a hero misses, $C0:4E6F
 * stores reaction 0x11 + rnd*3/256 in E1E5 and the hero's next combat tick
 * (within 5 frames) plays pose 0x80|code; 0x93 is the cartwheel (frames
 * 65, 66, 67, 66 upside down, 65: 25 px away from the facing in 25 frames;
 * up/down facings do a handstand). Headless on the real ROM, 2026-11-18:
 * E1E5 = 0x13 with no monster played E01C/E011 = 40/93 and moved the hero
 * 22 px back; the game moves him, so walls and the camera are its own.
 * The combat tick runs on combat maps only ($ED bit 7) and drops the code
 * for the statuses in 0xC570, so the hop is the fallback. */
#define SOM_CARTWHEEL_REACTION 0x13u
#define SOM_CARTWHEEL_POSE 0x93u
#define SOM_CARTWHEEL_FRAMES 30u            /* 25 of pose + tick latency */
#define SOM_CARTWHEEL_CHECK 8u               /* frames to see the pose start */
static int cartwheel_native;
static unsigned cartwheel_fallback;          /* hop frames if the game refuses */
/* Which native dodge plays (its reaction code; pose = code | 0x80), and
 * the facing to give back after a Ukemi: the game's roll travels away from
 * the facing, so a forward Ukemi turns him round for the roll. */
static unsigned native_code;
static int native_restore_facing=-1;
#define SOM_UKEMI_FRAMES 70u                 /* 65 of pose + tick latency */
/* Asks the game for its cartwheel toward (dx, dy): it goes away from the
 * facing, so a sideways one turns the hero to face the other way first. */
/* Native Ukemi pose is not reliably accepted outside the hit-reaction
 * handler. Draw the real tumble on the frontend frame instead of asking
 * the ROM to play the unrelated sideways cartwheel. */
static void som_ukemi_end(uint8_t *ram){
    if(!ukemi_draw.active)return;
    const unsigned o=0xE000u+0x200u*(ukemi_draw.slot<SOM_PARTY_MEMBERS?ukemi_draw.slot:0u);
    if(ram&&ukemi_hid&&som_bun_u16(ram+0xDCu)==ukemi_map&&ram[o]==1u)
        ram[o+0x0Eu]&=(uint8_t)~0x80u;
    ukemi_draw.active=0;ukemi_hid=0;
}
static int som_move_begin_draw(uint8_t *ram,int dx,int dy,unsigned kind_base);
static int som_ukemi_begin_draw(uint8_t *ram,int dx,int dy,unsigned move){
    if(!som_move_begin_draw(ram,dx,dy,SOM_UKEMI_DRAW_KIND))return 0;
    ukemi_draw.pose_duration=ukemi_draw.length/SOM_WORK_TICK_FRAMES;
    ukemi_draw.length=move;
    trail_until=0;
    return 1;
}
static int som_move_begin_draw(uint8_t *ram,int dx,int dy,unsigned kind_base){
    som_cartwheel_load();
    uint8_t *hero=SOM_ACT(ram);
    const unsigned id=hero[0x180u];
    if(!cartwheel_pack||id<0x80u||id>0x82u)return 0;
    const unsigned facing=dx?2u:(dy>0?1u:0u);
    SomWorkEntry entry;
    if(!som_work_find(cartwheel_pack,cartwheel_pack_size,
                      kind_base+id-0x80u,facing,&entry))return 0;
    memset(&ukemi_draw,0,sizeof(ukemi_draw));
    ukemi_draw.active=1;ukemi_draw.slot=som_actor;ukemi_draw.kind=id;
    ukemi_draw.dir=dx<0?3u:dx>0?2u:dy>0?1u:0u;
    ukemi_draw.entry=entry;ukemi_draw.start=frame_number;
    ukemi_draw.length=som_work_swing_frames(&entry);
    ukemi_draw.own_palette=1;
    ukemi_hid=!(hero[0x0Eu]&0x80u);
    hero[0x0Eu]|=0x80u;
    ukemi_map=som_bun_u16(ram+0xDCu);
    return 1;
}
static void som_ukemi_frame(uint8_t *ram){
    if(!ukemi_draw.active)return;
    if(!ram||!evade_active||SOM_ACT(ram)[0x000]!=1u||
       som_bun_u16(ram+0xDCu)!=ukemi_map||
       frame_number-ukemi_draw.start>=ukemi_draw.length)
        som_ukemi_end(ram);
}
/* Up + A: the game's cartwheel facing up goes down; while its pose plays,
 * each frame's step (and any camera scroll with it) is turned the other
 * way, onto open ground only. */
static int cart_flip_y;
static int evade_hop_back;                 /* a string's hop away: a backward jump, facing kept */
static unsigned cart_last_y,cart_last_cam;
static unsigned som_hero_place(const uint8_t *hero);
/* Walls only (terrain 3, layer switches): the full box check refused
 * ground the hero had just cartwheeled over (headless map 130). */
static int som_cart_ground(const uint8_t *ram,int x,int y,unsigned place){
    if(x<0||y<0)return 0;
    const int layer2=(place&0x80u)!=0;
    const unsigned index=(((unsigned)y>>4)&0x7Fu)*128u+(((unsigned)x>>4)&0x7Fu);
    const unsigned id=ram[(layer2?0x14000u:0x10000u)+index];
    const uint8_t *a=ram+(layer2?0x1BC00u:0x1B800u)+id*4u;
    return !(a[0]&8u)&&(a[0]&7u)!=3u;
}
/* During lock-on the player's D-pad has already been translated into the
 * same tangent used by lock-on walking.  Reuse that world direction for
 * every dodge, so pressing a direction with evade/cartwheel/Blink circles
 * the locked enemy while preserving each discipline's own move and art. */
static int som_lock_evasion_direction(int *dx,int *dy){
    if(!dx||!dy||lock_slot<0||lock_who!=som_actor||!lock_dpad_out)return 0;
    const uint16_t left=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT);
    const uint16_t right=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT);
    const uint16_t up=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_UP);
    const uint16_t down=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN);
    *dx=((lock_dpad_out&right)?1:0)-((lock_dpad_out&left)?1:0);
    *dy=((lock_dpad_out&down)?1:0)-((lock_dpad_out&up)?1:0);
    return *dx||*dy;
}
static void som_cart_flip_after(uint8_t *ram){
    if(!cart_flip_y)return;
    uint8_t *hero=ram?SOM_ACT(ram):NULL;
    if(!hero||!evade_active||!cartwheel_native||hero[0]!=1||
       ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]){cart_flip_y=0;return;}
    if(hero[0x011]!=SOM_CARTWHEEL_POSE){
        if(frame_number-evade_started>SOM_CARTWHEEL_CHECK)cart_flip_y=0;   /* over, or refused */
        cart_last_y=som_word(hero+4);cart_last_cam=som_word(ram+0xAA);
        return;
    }
    const int d=(int)som_word(hero+4)-(int)cart_last_y;
    const int c=(int)som_word(ram+0xAA)-(int)cart_last_cam;
    int ny=(int)cart_last_y;
    if(d){
        const int want=(int)cart_last_y-d;
        const int x=(int)som_word(hero+2);
        const unsigned place=som_hero_place(hero);
        if(som_cart_ground(ram,x,want-4,place)&&
           som_move_event_free(ram,x,(int)cart_last_y,x,want,place))ny=want;
        som_put_word(hero+4,(uint16_t)ny);
    }
    if(c){                        /* the game's scroll undone, then his own step's */
        const int full=(int)som_bun_u16(ram+0xC2);
        const int back=c>full/2?c-full:c<-full/2?c+full:c;
        som_camera_shift(ram,1u,-back,hero[0x00B]&0x80u?1u:0u);
    }
    if(d&&ny!=(int)cart_last_y)som_camera_follow_axis(ram,hero,1u,ny-(int)cart_last_y,1);
    cart_last_y=(unsigned)ny;cart_last_cam=som_word(ram+0xAA);
}
static int som_cartwheel_request(uint8_t *ram,int dx,int dy,unsigned code){
    uint8_t *hero=SOM_ACT(ram);
    if(!(ram[0xED]&0x80u)||hero[0x1E5]!=0xFFu||hero[0x01C]==0x40u)return 0;
    if(som_word(hero+0x190)&0xC570u)return 0;
    /* Face away from where he goes, as for left/right: down + A faces up
     * (it went up before, the wrong way; player, 2026-11-21). */
    if(dx)hero[0x010]=dx>0?0x82u:0x02u;
    else if(dy)hero[0x010]=dy>0?0x00u:0x01u;
    hero[0x1E5]=(uint8_t)code;
    return 1;
}
/* The camera during the proxy's own moves (dodges, Ukemi, Blink; player,
 * 2026-11-23: "they should not make the game glitch"). The game's rules,
 * som-decomp C0:D6C8 / D890 / DA6E, with the numbers of Turbo's own code
 * (its window is tighter than the original's 38-C8, 48-B0):
 *   - no scroll at all with $FF set or with word 010E clear (a fixed room);
 *   - the camera moves by the hero's step only when that step leaves him
 *     outside the window x [5B,A3), y [61,94) and goes further out;
 *   - a partner a pad controls (E02C or E08C) is kept on screen, x [9,F7),
 *     y [20,C2); the AI's partners never hold it back;
 *   - the layer he stands on (E00B bit 7) moves by the step, the other by
 *     its parallax mode 0A80 + 0 / 10 / 20 / 30 (0 still, 1 half, 2 the
 *     same, else double), the second layer only with $B9;
 *   - scroll words wrap at 512.
 * Moving it on every step, both layers alike and in fixed rooms, as before,
 * left the hero off-centre for good and showed ground beyond the room.
 * Never more than 15 px a frame: the game streams one tile row and column
 * per frame. */
#define SOM_CAM_LEFT 0x5B
#define SOM_CAM_RIGHT 0xA3
#define SOM_CAM_TOP 0x61
#define SOM_CAM_BOTTOM 0x94
#define SOM_CAM_PARTNER_LEFT 0x09
#define SOM_CAM_PARTNER_RIGHT 0xF7
#define SOM_CAM_PARTNER_TOP 0x20
#define SOM_CAM_PARTNER_BOTTOM 0xC2
#define SOM_CAM_EDGE 0x18                /* a dodge may go this near the screen's edge */
#define SOM_CAM_CATCH_SPEED 4
static int som_camera_locked(const uint8_t *ram){
    return ram[0xFF]||!(ram[0x10E]|ram[0x10F]);
}
static int som_camera_layer2(const uint8_t *hero){return (hero[0x00B]&0x80u)!=0;}
/* The hero's screen position on one axis (0 x, 1 y), the map being a torus. */
static int som_camera_screen(const uint8_t *ram,const uint8_t *hero,int pos,unsigned axis){
    const unsigned cam=(som_camera_layer2(hero)?0xACu:0xA8u)+2u*axis;
    const int size=(int)som_bun_u16(ram+0xC0u+2u*axis);
    int at=pos-(int)som_bun_u16(ram+cam);
    if(at<0&&size)at+=size;
    return at;
}
static void som_camera_shift_layer(uint8_t *ram,unsigned second,unsigned axis,int d){
    if(!d||(second&&!ram[0xB9]))return;
    const unsigned cam=(second?0xACu:0xA8u)+2u*axis,scroll=(second?0xB4u:0xB0u)+2u*axis;
    const int size=(int)som_bun_u16(ram+(second?0xC4u:0xC0u)+2u*axis);
    int c=(int)som_bun_u16(ram+cam)+d;
    if(size){if(c<0)c+=size;else if(c>=size)c-=size;}
    som_put_word(ram+cam,(uint16_t)c);
    som_put_word(ram+scroll,(uint16_t)((som_bun_u16(ram+scroll)+(unsigned)d)&0x1FFu));
}
/* Moves both layers as the game does for a step of the hero's layer. */
static void som_camera_shift(uint8_t *ram,unsigned axis,int d,unsigned layer2){
    if(!d)return;
    som_camera_shift_layer(ram,layer2,axis,d);
    uint8_t *mode=ram+0xA80u+(layer2?0u:0x20u)+0x10u*axis;
    int mag=abs(d);
    if(mode[0]==0)return;
    if(mode[0]==1u){
        if(mag>1)mag/=2;else{mode[1]++;mag=mode[1]&1;}
    }else if(mode[0]!=2u)mag*=2;
    som_camera_shift_layer(ram,!layer2,axis,d<0?-mag:mag);
}
/* A partner on a pad that a scroll of d would take off the screen. */
static int som_camera_partner_out(const uint8_t *ram,const uint8_t *hero,unsigned axis,int d){
    const int low=axis?SOM_CAM_PARTNER_TOP:SOM_CAM_PARTNER_LEFT;
    const int high=axis?SOM_CAM_PARTNER_BOTTOM:SOM_CAM_PARTNER_RIGHT;
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        const uint8_t *o=ram+0xE000u+0x200u*k;
        if(o==hero||!o[0]||(o[0]&0x80u)||!(o[0x02C]|o[0x08C]))continue;
        const int at=som_camera_screen(ram,hero,(int)som_bun_u16(o+2u+2u*axis),axis)-d;
        if(at<low||at>=high)return 1;
    }
    return 0;
}
/* The game's camera for a step d the hero has just taken on one axis. */
static void som_camera_follow_axis(uint8_t *ram,const uint8_t *hero,unsigned axis,int d,int leash){
    if(!d||som_camera_locked(ram))return;
    const int at=som_camera_screen(ram,hero,(int)som_bun_u16(hero+2u+2u*axis),axis);
    const int low=axis?SOM_CAM_TOP:SOM_CAM_LEFT,high=axis?SOM_CAM_BOTTOM:SOM_CAM_RIGHT;
    if(d>0?at<high:at>=low)return;
    if(leash&&som_camera_partner_out(ram,hero,axis,d))return;
    som_camera_shift(ram,axis,d>15?15:d<-15?-15:d,(unsigned)som_camera_layer2(hero));
}
/* May the hero step d on this axis? Not past the screen's edge when the
 * camera may not come along (fixed room, or a partner would be left). */
static int som_camera_step_ok(const uint8_t *ram,const uint8_t *hero,unsigned axis,int d){
    const int size=axis?224:256;
    const int at=som_camera_screen(ram,hero,(int)som_bun_u16(hero+2u+2u*axis)+d,axis);
    const int low=axis?SOM_CAM_TOP:SOM_CAM_LEFT,high=axis?SOM_CAM_BOTTOM:SOM_CAM_RIGHT;
    if(d>0?at<high:at>=low)return 1;
    if(!som_camera_locked(ram)&&!som_camera_partner_out(ram,hero,axis,d))return 1;
    return d>0?at<size-SOM_CAM_EDGE:at>=SOM_CAM_EDGE;
}
/* A jump (a clone swap, Kawarimi) left him outside the window: the camera
 * then walks after him a few px a frame. */
static void som_camera_catch_frame(uint8_t *ram){
    if(!camera_catch_until||!ram)return;
    const uint8_t *hero=SOM_ACT(ram);
    if(frame_number>camera_catch_until||hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||
       som_camera_locked(ram)){camera_catch_until=0;return;}
    int out=0;
    for(unsigned axis=0;axis<2u;axis++){
        const int at=som_camera_screen(ram,hero,(int)som_bun_u16(hero+2u+2u*axis),axis);
        const int low=axis?SOM_CAM_TOP:SOM_CAM_LEFT,high=axis?SOM_CAM_BOTTOM:SOM_CAM_RIGHT;
        int d=at<low?at-low:at>=high?at-high+1:0;
        if(!d)continue;
        if(d>SOM_CAM_CATCH_SPEED)d=SOM_CAM_CATCH_SPEED;else if(d<-SOM_CAM_CATCH_SPEED)d=-SOM_CAM_CATCH_SPEED;
        if(som_camera_partner_out(ram,hero,axis,d))continue;
        som_camera_shift(ram,axis,d,(unsigned)som_camera_layer2(hero));
        out=1;
    }
    if(!out)camera_catch_until=0;
}
/* Blink ends on (x, y): on screen when the camera cannot come along. */
static int som_blink_spot_ok(const uint8_t *ram,int x,int y){
    if(!som_camera_locked(ram))return 1;
    const uint8_t *hero=SOM_ACT(ram);
    const int sx=som_camera_screen(ram,hero,x,0),sy=som_camera_screen(ram,hero,y,1);
    return sx>=SOM_CAM_EDGE&&sx<256-SOM_CAM_EDGE&&sy>=SOM_CAM_EDGE&&sy<224-SOM_CAM_EDGE;
}
/* Blink outran the party: whoever is off the screen when he arrives comes
 * out of the smoke with him (a partner left behind a wall could not follow,
 * and one on a pad would hold the camera). */
static void som_blink_bring_party(uint8_t *ram){
    const uint8_t *hero=SOM_ACT(ram);
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        uint8_t *o=ram+0xE000u+0x200u*k;
        if(o==hero||!o[0]||(o[0]&0x80u))continue;
        const int sx=som_camera_screen(ram,hero,(int)som_bun_u16(o+2),0);
        const int sy=som_camera_screen(ram,hero,(int)som_bun_u16(o+4),1);
        if(sx>=SOM_CAM_PARTNER_LEFT&&sx<SOM_CAM_PARTNER_RIGHT&&
           sy>=SOM_CAM_PARTNER_TOP&&sy<SOM_CAM_PARTNER_BOTTOM)continue;
        memcpy(o+2,hero+2,4);
        o[0x00B]=hero[0x00B];o[0x08E]=hero[0x08E];
        o[0x006]=o[0x007]=0;
        fprintf(stderr,"[som-ai] BLINK brought %s along\n",som_party_names[k]);
    }
}
/* A (and the AI's "evade"): the class's plain dodge hop. A ninja with the
 * long-range weapon (shuriken/boomerang) casts Kage Bunshin instead, and with clones out A swaps
 * him into one. Holding A runs once the evade is over; Down, Down + A arms
 * Kawarimi and L2+X is Shunshin (also AI commands "kawarimi" / "shunshin"). */
static int som_evade_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||evade_active)return 0;
    if(!som_disc_has_dodge(som_actor_class())){
        som_overlay_say(&overlay,"^No evade|this class cannot dodge",SOM_MESSAGE_FRAMES);
        return 0;
    }
    uint8_t *hero=SOM_ACT(ram);
    if(!som_jutsu_free(ram))return 0;
    const int ninja=som_actor_class()==2u;
    if(ninja&&som_actor==fuma.slot&&fuma.active&&frame_number>=fuma.start)return som_fuma_swap(ram);
    if(ninja&&som_actor==bunshin_owner&&som_bun_alive(&bunshin)&&!bunshin_shunshin)
        return som_bunshin_swap(ram,0,0,0,evade_dir_x,evade_dir_y);
    if(ninja&&som_weapon_long_range(hero[0x1E4])&&
       (!som_bun_alive(&bunshin)||som_actor==bunshin_owner))
        return som_clone_jutsu(ram,"Kage Bunshin no Jutsu");
    const SomDodge dodge=som_disc_dodge(som_actor_class(),hero[0x1E4]);
    if(!dodge.speed)return 0;
    /* The held direction, else back from (or, forward: toward) the facing. */
    int dx=evade_dir_x,dy=evade_dir_y;
    const int orbit=som_lock_evasion_direction(&dx,&dy);
    const int pressed_way=(dx||dy)&&!evade_hop_back;
    if(!dx&&!dy){
        const unsigned facing=hero[0x010];
        if(facing==0x02u)dx=1;else if(facing==0x82u)dx=-1;
        else if(facing==0x01u)dy=1;else dy=-1;
        if(!orbit&&!dodge.forward){dx=-dx;dy=-dy;}
    }
    /* Dodge Mastery lengthens the move, not the grace. */
    const unsigned move=dodge.frames+(unsigned)som_perk(SOM_EFFECT_DODGE_FRAMES);
    hop_dx=dx*(int)dodge.speed;hop_dy=dy*(int)dodge.speed;hop_frames_left=move;
    evade_frames=move+SOM_DODGE_GRACE;
    const unsigned facing_before=hero[0x010];
    /* Ukemi classes: the game has no side-view somersault (the cannon
     * flight is the same ball every way), so left and right are the game's
     * own cartwheel is the fallback when the directional roll pack is absent. */
    const int ukemi_class=som_actor_class()==SOM_DISC_NINJUTSU||
                          som_actor_class()==SOM_DISC_BUSHIDO||
                          som_actor_class()==SOM_DISC_MARTIAL_ARTS;    /* monk: Ukemi too */
    const int ukemi_roll=ukemi_class&&som_ukemi_begin_draw(ram,dx,dy,move);
    /* Every cartwheel, forward + A: the
     * game's cartwheel goes away from the facing, so forward it is drawn
     * facing forward instead (he dashes ahead facing where he goes; player,
     * 2026-11-20). */
    /* Left/right while facing up or down too (player, 2026-11-20: "left
     * and right mirrored opposite"): the game's cartwheel only travels away
     * from the facing, so it turned him round and he wheeled away with his
     * back to where he went. Only a backward cartwheel is the game's own. */
    /* Only A alone (or a string's hop back) is a backward jump; with a
     * direction he faces where he goes (player, 2026-11-25). */
    const int backward=!pressed_way&&((dx>0&&facing_before==0x82u)||(dx<0&&facing_before==0x02u));
    const int forward_cart=!ukemi_roll&&(dodge.cartwheel==SOM_REACT_CARTWHEEL||ukemi_class)&&dx&&!backward&&
        som_move_begin_draw(ram,dx,0,SOM_FORWARD_CART_KIND);
    /* Mirrored to the left (player, 2026-11-21: both the cartwheel classes'
     * and Ukemi's faced the wrong way the other way round). */
    if(forward_cart)ukemi_draw.dir=dx<0?3u:2u;
    /* Up/down (cartwheel classes): the game's own cartwheel, its front
     * picture going down and its back picture going up (player, 2026-11-25).
     * It travels away from the facing, so a pressed direction has its motion
     * mirrored after each game frame (som_cart_flip_after); A alone is the
     * game's as it is. Off combat maps the game refuses it: drawn instead. */
    const int start_x=(int)som_word(hero+2),start_y=(int)som_word(hero+4);
    const int reach=(int)move*(int)dodge.speed;
    const int native_cart_safe=som_move_event_free(ram,start_x,start_y,
        start_x+dx*reach,start_y+dy*reach,som_hero_place(hero));
    const int vertical_cart=!dx&&dy&&dodge.cartwheel==SOM_REACT_CARTWHEEL;
    int updown_native=0;
    if(vertical_cart&&!forward_cart&&native_cart_safe&&(!pressed_way||
       som_move_event_free(ram,start_x,start_y,start_x,start_y-dy*reach,som_hero_place(hero)))){
        updown_native=som_cartwheel_request(ram,0,pressed_way?-dy:dy,SOM_REACT_CARTWHEEL);
        cart_flip_y=updown_native&&pressed_way;
        cart_last_y=som_word(hero+4);cart_last_cam=som_word(ram+0xAA);
    }
    const int updown_cart=vertical_cart&&!forward_cart&&!updown_native&&
        (som_move_begin_draw(ram,0,pressed_way?dy:-dy,SOM_FORWARD_CART_KIND)||
         som_move_begin_draw(ram,1,0,SOM_FORWARD_CART_KIND));      /* an older pack: the side */
    if(updown_cart){
        hop_dx=0;hop_dy=dy*(int)SOM_SIDE_CART_SPEED;
        hop_frames_left=SOM_SIDE_CART_FRAMES+(unsigned)som_perk(SOM_EFFECT_DODGE_FRAMES);
        evade_frames=hop_frames_left+SOM_DODGE_GRACE;
    }
    /* A cartwheel to the side goes the game's own distance (about 25 px in
     * 25 frames), not the 54-64 px of the old hop (player: too far). */
    const int side_cart=!ukemi_roll&&dx&&(dodge.cartwheel==SOM_REACT_CARTWHEEL||ukemi_class);
    if(side_cart){
        hop_dx=dx*(int)SOM_SIDE_CART_SPEED;hop_dy=0;
        hop_frames_left=SOM_SIDE_CART_FRAMES+(unsigned)som_perk(SOM_EFFECT_DODGE_FRAMES);
        evade_frames=hop_frames_left+SOM_DODGE_GRACE;
    }
    const unsigned side_move=hop_frames_left;
    cartwheel_native=updown_native||(native_cart_safe&&!ukemi_roll&&!forward_cart&&!updown_cart&&!vertical_cart&&
        (dodge.cartwheel==SOM_REACT_CARTWHEEL||(ukemi_class&&dx))&&
        som_cartwheel_request(ram,dx,dy,SOM_REACT_CARTWHEEL));
    if(ukemi_class&&!ukemi_roll&&!dx)
        fprintf(stderr,"[som-ai] UKEMI roll missing: rebuild som_cartwheel_frames.bin\n");
    native_restore_facing=-1;
    if(cartwheel_native){
        native_code=SOM_REACT_CARTWHEEL;
        cartwheel_fallback=side_cart?side_move:move;hop_frames_left=0;
        evade_frames=(native_code==SOM_REACT_UKEMI?SOM_UKEMI_FRAMES:SOM_CARTWHEEL_FRAMES)+
                     (unsigned)som_perk(SOM_EFFECT_DODGE_FRAMES)+SOM_DODGE_GRACE;
        /* Steering it (forward + A: the cartwheel travels away from the
         * facing) turned him round: he faces the old way again after. */
        if(hero[0x010]!=facing_before&&!(vertical_cart&&pressed_way))native_restore_facing=(int)facing_before;
    }
    /* A drawn pose (tumble, forward / up-down cartwheel) plays to its end:
     * the short move is over sooner, and the hero holds still (the D-pad is
     * hidden while the evade runs) until the last picture. */
    if(ukemi_draw.active&&ukemi_draw.length+1ul>evade_frames)
        evade_frames=(unsigned)ukemi_draw.length+1u;
    hero[0x006]=hero[0x007]=0;
    evade_hp=som_word(hero+0x182);
    evade_active=1;evade_started=frame_number;evade_xp_given=0;
    evade_blink=som_actor_class()==SOM_DISC_MAGIC&&!cartwheel_native;
    if(evade_blink){
        evade_blink_hid=!(hero[0x0E]&0x80u);
        hero[0x0E]|=0x80u;
        som_bun_boom(bunshin_booms,(int)som_bun_u16(hero+2),(int)som_bun_u16(hero+4),1,frame_number);
    }
    char dodge_text[32];snprintf(dodge_text,sizeof(dodge_text),"^%s",
                                 evade_blink?"Blink step":dodge.name);
    som_overlay_say(&overlay,dodge_text,SOM_MESSAGE_FRAMES/2u);
    if(cartwheel_native)
        fprintf(stderr,"[som-ai] EVADE %s as %s: the game's own (pose %02x) toward %d,%d\n",dodge.name,
                som_actor_class()<SOM_DISCIPLINE_COUNT?som_discipline_names[som_actor_class()]:"no class",0x80u|native_code,dx,dy);
    else fprintf(stderr,"[som-ai] EVADE %s as %s: %d,%d px per frame for %u frames\n",
                 dodge.name,som_actor_class()<SOM_DISCIPLINE_COUNT?som_discipline_names[som_actor_class()]:"no class",hop_dx,hop_dy,move);
    return 1;
}
/* AI "kawarimi": arm the substitution for SOM_KAWARIMI_ARM_FRAMES (the
 * classes with a dodge); som_kawarimi_check fires it when a monster touches
 * or hits him before the window closes. */
static int som_kawarimi_arm_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||som_actor>=3u||evade_active||kawarimi[som_actor].armed||kawarimi[som_actor].guard)return 0;
    /* Kawarimi is a ninja skill (player's design, 2026-11-20). */
    if(som_actor_class()!=SOM_DISC_NINJUTSU)return 0;
    if(!som_jutsu_free(ram))return 0;
    const SomDodge dodge=som_disc_dodge(som_actor_class(),SOM_ACT(ram)[0x1E4]);
    if(!dodge.speed)return 0;
    kawarimi[som_actor].armed=frame_number+SOM_KAWARIMI_ARM_FRAMES;
    kawarimi[som_actor].map=som_word(ram+0xDC);
    som_overlay_say(&overlay,"^" SOM_KAWARIMI_NAME "|ready",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] KAWARIMI armed as %s for %lu frames\n",
            som_discipline_names[som_actor_class()],SOM_KAWARIMI_ARM_FRAMES);
    return 1;
}
/* AI "shunshin": ninja with a short-range weapon in hand, no clones out. */
static int som_shunshin_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||evade_active||som_actor_class()!=2u||!som_weapon_short_range(SOM_ACT(ram)[0x1E4]))return 0;
    if(som_bun_alive(&bunshin)||!som_jutsu_free(ram))return 0;
    return som_clone_jutsu(ram,"Shunshin no Jutsu");
}
/* Before each frame while Kawarimi is armed: a monster touching the hero,
 * or a hit queued on him (E059 mask / pending damage E1F1), makes him
 * vanish in smoke and reappear up to speed * frames px away from the
 * monster (Dodge Mastery lengthens it) on open ground, never through a
 * wall; the hit is dropped and a log stands where he was. He then stays
 * untouchable for the move plus SOM_DODGE_GRACE frames. Returns 1 when it
 * fired. */
/* Environmental Kawarimi (src/som_substitution.h): the best world object
 * near the hero that may take his place, or NULL. Each candidate the
 * catalogue allows is checked on the real map: the hero must fit on open
 * ground where it stands (no exit, no other object, no monster there), no
 * wall may lie between, and the hero's own spot must be free for it. */
static SomWorldObject *som_kawarimi_anchor(uint8_t *ram,unsigned who,int x0,int y0,
                                           int toucher,int dx,int dy){
    const unsigned map=som_word(ram+0xDC);
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    const unsigned place=som_hero_place(hero),layer=(place&0x80u)?1u:0u;
    SomWorldObject *near[SOM_WORLD_NEAR_MAX],*best[SOM_SUBST_MAX];
    unsigned n=som_world_gather(&world,map,x0-SOM_SUBST_REACH,y0-SOM_SUBST_REACH,
                                x0+SOM_SUBST_REACH,y0+SOM_SUBST_REACH,near,SOM_WORLD_NEAR_MAX);
    if(n>SOM_WORLD_NEAR_MAX)n=SOM_WORLD_NEAR_MAX;
    if(!n)return NULL;
    int fx=0,fy=0;
    if(toucher>=0){
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+(unsigned)toucher*SOM_BUN_OBJECT;
        fx=(int)som_bun_u16(o+2);fy=(int)som_bun_u16(o+4);
    }
    const unsigned c=som_subst_rank(near,n,map,layer,x0,y0,toucher>=0,fx,fy,dx,dy,best,SOM_SUBST_MAX);
    char buf[48];
    for(unsigned i=0;i<c;i++){
        SomWorldObject *o=best[i];
        const char *why=NULL;
        if(!som_bun_spot_open(ram,(int)o->x,(int)o->y,place))why="no open ground there";
        else if(som_move_event_at(ram,(int)o->x,(int)o->y,place)!=SOM_MOVE_CLEAR)why="an exit or event there";
        else if(!som_bun_path_open(ram,x0,y0,(int)o->x,(int)o->y,place))why="a wall between";
        else if(som_bun_toucher(ram,(int)o->x,(int)o->y,SOM_BUN_HERO_TOUCH_X,SOM_BUN_HERO_TOUCH_Y,
                                familiar.slot)>=0)why="a monster there";
        else if(som_world_blocks(&world,map,layer,x0,y0))why="his spot is taken";
        else{
            o->undrawn=1;                  /* itself does not count */
            const int taken=som_world_blocks(&world,map,layer,(int32_t)o->x,(int32_t)o->y);
            o->undrawn=0;
            if(taken)why="another object there";
        }
        if(!why)return o;
        fprintf(stderr,"[som-ai] KAWARIMI anchor %s %lu refused: %s\n",
                som_world_name(o,buf,sizeof(buf)),(unsigned long)o->id,why);
    }
    return NULL;
}
static int som_kawarimi_one(uint8_t *ram,unsigned who){
    SomKawarimi *k=&kawarimi[who];
    if(!k->armed&&!k->guard)return 0;
    uint8_t *hero=ram+0xE000u+0x200u*who;
    if(k->map!=som_word(ram+0xDC)||!som_word(hero+0x182)||hero[0]!=1||
       som_disc_member_class(&disciplines,who)!=SOM_DISC_NINJUTSU){
        memset(k,0,sizeof(*k));return 0;
    }
    if(k->guard){
        if(frame_number>=k->guard||k->guard-frame_number>300u)k->guard=0;
        else if(ram[0xE4]==1&&ram[0xE6]==0x0F&&!ram[0xD0]){
            hero[0x059]=0;hero[0x1F1]=hero[0x1F2]=0;
            if(som_word(hero+0x182)<k->hp)som_put_word(hero+0x182,(uint16_t)k->hp);
        }
    }
    if(!k->armed)return 0;
    if(frame_number>=k->armed||k->armed-frame_number>SOM_KAWARIMI_ARM_FRAMES){
        k->armed=0;return 0;
    }
    if(who==som_actor&&evade_active)return 0;
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0)return 0;
    const int x0=(int)som_bun_u16(hero+2),y0=(int)som_bun_u16(hero+4);
    const int toucher=som_bun_toucher(ram,x0,y0,SOM_BUN_HERO_TOUCH_X,SOM_BUN_HERO_TOUCH_Y,
                                      familiar.slot);
    const int hit=hero[0x059]||hero[0x1F1]||hero[0x1F2];
    if(toucher<0&&!hit)return 0;
    const SomDodge dodge=som_disc_dodge(SOM_DISC_NINJUTSU,hero[0x1E4]);
    if(!dodge.speed){k->armed=0;return 0;}
    /* Away from the monster on its stronger axis, else back from the facing. */
    int dx=0,dy=0;
    if(toucher>=0){
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+(unsigned)toucher*SOM_BUN_OBJECT;
        const int mx=x0-(int)som_bun_u16(o+2),my=y0-(int)som_bun_u16(o+4);
        if(abs(mx)>=abs(my))dx=mx>=0?1:-1;else dy=my>=0?1:-1;
    }else{
        const unsigned facing=hero[0x010];
        if(facing==0x02u)dx=-1;else if(facing==0x82u)dx=1;
        else if(facing==0x01u)dy=-1;else dy=1;
    }
    const unsigned move=dodge.frames+(unsigned)som_perk_of(who,SOM_EFFECT_DODGE_FRAMES);
    const unsigned place=som_hero_place(hero);
    const int distance=(int)(dodge.speed*move);
    SomWorldObject *anchor=som_kawarimi_anchor(ram,who,x0,y0,toucher,dx,dy);
    int x,y;
    if(anchor){x=(int)anchor->x;y=(int)anchor->y;}
    else{
        const SomMoveSweep step=som_move_sweep(ram,x0,y0,x0+dx*distance,y0+dy*distance,place);
        x=step.x;y=step.y;
    }
    hero[0x059]=0;hero[0x1F1]=hero[0x1F2]=0;
    hero[2]=(uint8_t)x;hero[3]=(uint8_t)(x>>8);hero[4]=(uint8_t)y;hero[5]=(uint8_t)(y>>8);
    hero[0x006]=hero[0x007]=0;camera_catch_until=frame_number+60ul;
    k->armed=0;
    k->guard=frame_number+move+SOM_DODGE_GRACE;
    k->hp=som_word(hero+0x182);
    char anchor_name[48]="";
    if(anchor){
        /* the same object, not a log: it stands where he stood */
        som_world_name(anchor,anchor_name,sizeof(anchor_name));
        som_subst_place(&world,anchor,(int32_t)x0,(int32_t)y0);
        k->x=x0;k->y=y0;k->log=0;
    }else{k->x=x0;k->y=y0;k->log=frame_number?frame_number:1u;}
    som_bun_boom(bunshin_booms,x0,y0,1,frame_number);
    if(x!=x0||y!=y0)som_bun_boom(bunshin_booms,x,y,1,frame_number);
    if(anchor){
        char say[96];snprintf(say,sizeof(say),"^" SOM_KAWARIMI_NAME "!|%s",anchor_name);
        som_overlay_say(&overlay,say,SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] KAWARIMI exchanged with %s %lu: hero %d,%d -> %d,%d, it -> %d,%d\n",
                anchor_name,(unsigned long)anchor->id,x0,y0,x,y,x0,y0);
    }else som_overlay_say(&overlay,"^" SOM_KAWARIMI_NAME "!",SOM_MESSAGE_FRAMES/2u);
    if(toucher>=0)
        som_xp_give(SOM_DISC_NINJUTSU,SOM_XP_DODGE,
                    ram[SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)toucher+0x180u],
                    SOM_XPK_DODGE,"kawarimi");
    fprintf(stderr,"[som-ai] KAWARIMI fired (%s): %d,%d -> %d,%d\n",
            toucher>=0?"touched":"hit",x0,y0,x,y);
    return 1;
}
static int som_kawarimi_check(uint8_t *ram){
    if(!ram)return 0;
    int fired=0;
    for(unsigned who=0;who<3u;who++)fired|=som_kawarimi_one(ram,who);
    return fired;
}
/* Before each frame: carry the dodging hero one step, per axis, onto open
 * ground only (src/som_bunshin.h); a wall ends the travel, not the guard.
 * Records the after-image trail. */
static int som_native_move_begin(const uint8_t *ram,int x,int y,int dx,int dy){
    if(ram[0xF1]||ram[0x52]||(ram[0xE8]&4u)||som_pad1_member_in(ram)!=som_actor||
       !((ram[0xD9]|ram[0xDA])&7u))return 0;
    native_move_handoff.frames=8;
    native_move_handoff.map=som_word(ram+0xDC);
    native_move_handoff.actor=som_actor;
    native_move_handoff.place=SOM_ACT(ram)[0x0B];
    native_move_handoff.x=x;
    native_move_handoff.y=y;
    native_move_handoff.buttons=(uint16_t)((dx<0?1u<<RETRO_DEVICE_ID_JOYPAD_LEFT:
        dx>0?1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT:0u)|(dy<0?1u<<RETRO_DEVICE_ID_JOYPAD_UP:
        dy>0?1u<<RETRO_DEVICE_ID_JOYPAD_DOWN:0u));
    fprintf(stderr,"[som-ai] native movement handoff at %d,%d on map %u\n",
            x,y,native_move_handoff.map);
    return 1;
}

static void som_native_move_after(void){
    if(!native_move_handoff.frames)return;
    const uint8_t *ram=som_field_ram();
    if(!ram||ram[0xF1]||som_word(ram+0xDC)!=native_move_handoff.map||
       som_pad1_member_in(ram)!=native_move_handoff.actor){
        native_move_handoff.frames=0;
        return;
    }
    const uint8_t *hero=ram+0xE000u+0x200u*native_move_handoff.actor;
    const int x=(int)som_word(hero+2),y=(int)som_word(hero+4);
    if(hero[0]!=1||hero[0x0B]!=native_move_handoff.place||
       ((x/16!=native_move_handoff.x/16||y/16!=native_move_handoff.y/16)&&
        som_move_event_at(ram,x,y,hero[0x0B])!=SOM_MOVE_CLEAR)){
        native_move_handoff.frames=0;
        return;
    }
    native_move_handoff.frames--;
}

static void som_hop_step(void){
    if(!backend_retro_get_memory_data)return;
    if(lock_slot>=0){
        uint8_t *locked=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(locked)som_lock_frame(locked);
    }
    {
        uint8_t *locked=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(locked)som_lock_frame2(locked);
    }
    {
        uint8_t *art=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(art)som_weapon_mask_frame(art);
    }
    if(holy_until||bomb_at||mind_until||telekinesis.slot>=0||tk_object||
       mine_live[0]||mine_live[1]||mine_live[2]){
        uint8_t *gear=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(gear)som_class_x_frame(gear);
    }
    if(hundred_until){
        uint8_t *fists=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(fists)som_hundred_frame(fists);
    }
    if(reaper_on){
        uint8_t *rr=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(rr)som_reaper_frame(rr);
    }
    if(kawarimi[0].armed||kawarimi[1].armed||kawarimi[2].armed||
       kawarimi[0].guard||kawarimi[1].guard||kawarimi[2].guard)
        som_kawarimi_check(som_live_wram());
    if(camera_catch_until)som_camera_catch_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(!evade_active)return;
    uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return;
    uint8_t *hero=SOM_ACT(ram);
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){hop_frames_left=0;return;}
    som_evade_shield(ram);
    int x=(int)som_bun_u16(hero+2),y=(int)som_bun_u16(hero+4);
    const unsigned slot=(unsigned)(frame_number%SOM_TRAIL_LENGTH);
    if(cartwheel_native&&cartwheel_fallback&&frame_number-evade_started>=SOM_CARTWHEEL_CHECK){
        if(hero[0x01C]!=0x40u||hero[0x011]!=(0x80u|native_code)){   /* refused or cut */
            if(hero[0x1E5]==native_code)hero[0x1E5]=0xFFu;
            if(native_restore_facing>=0){hero[0x010]=(uint8_t)native_restore_facing;native_restore_facing=-1;}
            cartwheel_native=0;hop_frames_left=cartwheel_fallback;
            evade_frames=(unsigned)(frame_number-evade_started)+cartwheel_fallback+SOM_DODGE_GRACE;
            fprintf(stderr,"[som-ai] EVADE native dodge did not start (pose %02x/%02x): hop\n",
                    hero[0x01C],hero[0x011]);
        }else cartwheel_fallback=0;
    }
    if(!cartwheel_native&&!evade_blink&&!(ukemi_draw.active&&ukemi_draw.pose_duration)){
        if(trail_owner!=som_actor)memset(trail_frame,0,sizeof(trail_frame));
        trail_owner=som_actor;
        trail_x[slot]=x;trail_y[slot]=y;trail_frame[slot]=frame_number;trail_until=frame_number+10u;
    }
    if(!evade_xp_given&&som_actor_class()<SOM_DISCIPLINE_COUNT){
        const int near=som_bun_toucher(ram,x,y,SOM_XP_NEAR_MISS_PX,SOM_XP_NEAR_MISS_PX,familiar.slot);
        if(near>=0){
            evade_xp_given=1;
            som_xp_give(som_actor_class(),SOM_XP_DODGE,
                        ram[0xE600u+0x200u*(unsigned)near+0x180u],SOM_XPK_DODGE,"near miss");
        }
    }
    if(!hop_frames_left)return;
    const unsigned place=som_hero_place(hero);
    const int x0=x,y0=y;
    int handoff_x=0,handoff_y=0;
    if(hop_dx&&som_camera_step_ok(ram,hero,0u,hop_dx)){
        const SomMoveSweep step=som_move_sweep(ram,x,y,x+hop_dx,y,place);
        x=step.x;
        if(step.boundary>=SOM_MOVE_EVENT_TILE)handoff_x=hop_dx;
    }
    if(!handoff_x&&hop_dy&&som_camera_step_ok(ram,hero,1u,hop_dy)){
        const SomMoveSweep step=som_move_sweep(ram,x,y,x,y+hop_dy,place);
        y=step.y;
        if(step.boundary>=SOM_MOVE_EVENT_TILE)handoff_y=hop_dy;
    }
    som_put_word(hero+2,(uint16_t)x);som_put_word(hero+4,(uint16_t)y);
    hero[0x006]=hero[0x007]=0;
    som_camera_follow_axis(ram,hero,0u,x-x0,1);som_camera_follow_axis(ram,hero,1u,y-y0,1);
    if(handoff_x||handoff_y){
        hop_frames_left=0;
        if(som_native_move_begin(ram,x,y,handoff_x,handoff_y)){
            som_evade_blink_end(ram);som_ukemi_end(ram);
            evade_active=0;issen_active=0;cartwheel_native=0;cart_flip_y=0;
        }
    }else{
        if(issen_active)som_issen_cut(ram,x,y);
        hop_frames_left=(x!=x0||y!=y0)?hop_frames_left-1u:0u;
    }
    if(evade_blink&&!hop_frames_left)som_evade_blink_end(ram);
}
static void som_evade_blink_end(uint8_t *ram){
    if(!evade_blink)return;
    evade_blink=0;
    if(!ram)return;
    if(evade_blink_hid)SOM_ACT(ram)[0x00E]&=(uint8_t)~0x80u;
    evade_blink_hid=0;
    som_bun_boom(bunshin_booms,(int)som_bun_u16(SOM_ACT(ram)+0x002),(int)som_bun_u16(SOM_ACT(ram)+0x004),1,frame_number);
}
static void som_issen_cut(uint8_t *ram,int x,int y){
    for(unsigned slot=0;slot<3u;slot++){
        if((int)slot==familiar.slot||(issen_hit&(1u<<slot)))continue;
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        if(!som_bun_monster_alive(m)||
           !som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),x,y,
                         SOM_ISSEN_REACH,SOM_ISSEN_REACH))continue;
        const unsigned damage=16u+2u*disciplines.level[SOM_DISC_BUSHIDO];
        const unsigned pending=m[0x1F1]+damage;
        m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
        issen_hit|=1u<<slot;som_monster_hit((unsigned)slot);
        som_bun_boom(bunshin_booms,(int)som_bun_u16(m+2),(int)som_bun_u16(m+4),1,frame_number);
        fprintf(stderr,"[som-ai] ISSEN cut monster %u for %u\n",slot,damage);
    }
}
static void som_class_damage(uint8_t *ram,unsigned slot,unsigned damage){
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const unsigned pending=m[0x1F1]+damage;
    m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
    som_monster_hit((unsigned)slot);
    som_bun_boom(bunshin_booms,(int)som_bun_u16(m+2),(int)som_bun_u16(m+4),1,frame_number);
}
/* ---- Companion class moves (src/som_ally_moves.h) ----
 * Each companion has her own class energy and AP (not the boy's), so her
 * techniques never empty his bar. Damage goes through the monster's
 * pending-damage byte like the boy's techniques, without his kill credit
 * (perks are his); heals through the hero's queued-heal byte +0x1F3, as
 * the candy does. */
typedef struct {
    SomEnergy en;
    unsigned long ready,dodge_ready,next_hit,spell_ready;
    int dashing,dodging,target,tx,ty,lx,ly;
    unsigned hits_left,amount,dodge_left,cls;
    int ddx,ddy;
} SomAllyTech;
static SomAllyTech ally_tech[2];
static SomEnergy *som_actor_energy(void){
    return som_actor&&som_actor<SOM_PARTY_MEMBERS?&ally_tech[som_actor-1u].en:&energy;
}
static int ally_tech_ready;
#define SOM_ALLY_DODGE_COOLDOWN 150ul
/* Keep-back (player, 2026-11-22: "no one respects long range"): the game's
 * ally AI walks a bow or caster companion into melee. While a monster is
 * within SOM_ALLY_KEEP_PX (x+y) and she is not swinging or casting, the
 * proxy walks her straight away from it SOM_ALLY_KEEP_SPEED px per frame,
 * faster than the AI brings her in, so she hovers at her range. Not while
 * the player drives her. */
#define SOM_ALLY_KEEP_PX 40
#define SOM_ALLY_KEEP_SPEED 2
static int som_ally_keeps_back(unsigned cls){
    return cls<SOM_DISCIPLINE_COUNT&&
        (!som_weapon_short_range(som_disc_weapons[cls][0])||som_disc_caster(cls));
}
static uint8_t *som_ally_obj(uint8_t *ram,unsigned who){return ram+0xE000u+0x200u*who;}
static int som_ally_alive(const uint8_t *o){
    return o[0]==1&&(o[0x184]|o[0x185])&&(o[0x182]|o[0x183]);
}
static void som_ally_hurt(uint8_t *ram,unsigned slot,unsigned damage){
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const unsigned pending=m[0x1F1]+damage;
    m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
    som_bun_boom(bunshin_booms,(int)som_bun_u16(m+2),(int)som_bun_u16(m+4),1,frame_number);
}
static void som_ally_heal(uint8_t *o,unsigned amount){
    const unsigned queued=o[0x1F3]+amount;
    o[0x1F3]=(uint8_t)(queued>0xFFu?0xFFu:queued);
}
/* One step of a carried move (dash or dodge): px toward the goal, only onto
 * open ground. 0 when blocked or there. */
static int som_ally_step(uint8_t *ram,uint8_t *o,int dx,int dy){
    const int x=(int)som_bun_u16(o+2),y=(int)som_bun_u16(o+4);
    if(!dx&&!dy)return 0;
    const unsigned place=som_hero_place(o);
    if(!som_bun_path_open(ram,x,y,x+dx,y+dy,place)||
       !som_environment_step(ram,x,y,x+dx,y+dy,place))return 0;
    som_put_word(o+2,(uint16_t)(x+dx));som_put_word(o+4,(uint16_t)(y+dy));
    return 1;
}
static int som_rescue_threat(const uint8_t *ram,int x,int y,unsigned place){
    int nearest=SOM_TK_RANGE+1;
    for(unsigned slot=0;slot<3u;slot++){
        const uint8_t *enemy=ram+SOM_BUN_MONSTER_BASE+slot*SOM_BUN_OBJECT;
        if((int)slot==familiar.slot||!som_bun_monster_alive(enemy)||
           (enemy[0x0B]&0x80u)!=(place&0x80u))continue;
        const int distance=abs((int)som_word(enemy+2)-x)+abs((int)som_word(enemy+4)-y);
        if(distance<nearest)nearest=distance;
    }
    return nearest;
}
static int som_telekinesis_rescue(uint8_t *ram,unsigned who,int automatic){
    if(!som_tk_field(ram)||frame_number<rescue_ready[who])return 0;
    const uint8_t *caster=som_ally_obj(ram,who);
    if(!som_ally_alive(caster)||caster[0x60]||caster[0x1C]||
       (som_word(caster+0x190)&0xC160u))return 0;
    const int cx=(int)som_word(caster+2),cy=(int)som_word(caster+4);
    const unsigned place=caster[0x0B];
    int picked=-1,land_x=0,land_y=0;
    unsigned lowest=101;
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        const uint8_t *ally=som_ally_obj(ram,k);
        if(k==who||!som_ally_alive(ally)||ally[0x60]||
           (ally[0x0B]&0x83u)!=(place&0x83u))continue;
        const unsigned pct=som_word(ally+0x182)*100u/som_word(ally+0x184);
        if(pct>=lowest||(automatic&&pct>60u))continue;
        const int x=(int)som_word(ally+2),y=(int)som_word(ally+4);
        const int danger=som_rescue_threat(ram,x,y,place);
        if(danger>40||abs(x-cx)+abs(y-cy)>SOM_TK_RANGE)continue;
        static const int spots[][2]={{-28,0},{28,0},{0,-28},{0,28},
                                     {-20,-20},{20,-20},{-20,20},{20,20}};
        int safest=47;
        for(unsigned i=0;i<sizeof(spots)/sizeof(spots[0]);i++){
            const int nx=cx+spots[i][0],ny=cy+spots[i][1];
            const int threat=som_rescue_threat(ram,nx,ny,place);
            if(threat<=safest||threat<danger+24||
               !som_bun_spot_open(ram,nx,ny,place)||
               !som_bun_path_open(ram,x,y,nx,ny,place))continue;
            int occupied=0;
            for(unsigned j=0;j<SOM_PARTY_MEMBERS;j++){
                const uint8_t *other=som_ally_obj(ram,j);
                if(j!=k&&som_ally_alive(other)&&
                   som_bun_near(nx,ny,(int)som_word(other+2),(int)som_word(other+4),12,10))
                    occupied=1;
            }
            if(occupied)continue;
            safest=threat;picked=(int)k;lowest=pct;land_x=nx;land_y=ny;
        }
    }
    if(picked<0)return 0;
    uint8_t *ally=som_ally_obj(ram,(unsigned)picked);
    som_bun_boom(bunshin_booms,(int)som_word(ally+2),(int)som_word(ally+4),1,frame_number);
    som_put_word(ally+2,(uint16_t)land_x);
    som_put_word(ally+4,(uint16_t)land_y);
    ally[0x06]=ally[0x07]=ally[0x08]=0;
    som_bun_boom(bunshin_booms,land_x,land_y,1,frame_number);
    rescue_ready[who]=frame_number+SOM_TK_COOLDOWN;
    char message[48];
    snprintf(message,sizeof(message),"^Telekinesis|%s rescued",som_party_names[picked]);
    som_overlay_say(&overlay,message,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] TELEKINESIS %s blinked %s out of danger\n",
            som_party_names[who],som_party_names[picked]);
    return 1;
}
static int som_clamp_step(int d,int limit){return d>limit?limit:d<-limit?-limit:d;}
static int som_try_revivifier(uint8_t *ram,unsigned who,int switch_class){
    const uint8_t *row=som_rom_at(0xD02AD0u+64u*0x21u,16u);
    uint8_t *caster=som_ally_obj(ram,who);
    if(!row||!som_ally_alive(caster)||caster[0x186]<row[15]||
       (som_word(caster+0x190)&0xC1E0u)||revivals[who].deadline||
       som_most_hurt_hero(ram,0x21u)<0)return 0;
    uint8_t *selected=who?&disciplines.party[who-1u]:&disciplines.selected;
    const uint8_t previous=*selected;
    if(previous!=SOM_DISC_CLERIC&&!switch_class)return 0;
    /* Use Cleric for this cast without replacing the player's saved class. */
    *selected=SOM_DISC_CLERIC;
    const int started=som_cast_spell_by(ram,who,0x21u);
    *selected=previous;
    if(started){
        som_overlay_say(&overlay,"^Cleric|Revivifier",SOM_MESSAGE_FRAMES/3u);
        if(previous!=SOM_DISC_CLERIC)
            fprintf(stderr,"[som-ai] %s switched to Cleric to revive an ally\n",som_party_names[who]);
    }
    return started;
}
#define SOM_ALLY_SPELL_COOLDOWN 120ul
#define SOM_ALLY_SPELL_RANGE 176
/* Autonomous companion casters use the same ROM-backed native cast path as
 * manual players. Heal only when HP is genuinely low; otherwise choose an
 * affordable damaging spell and leave movement/combat state to the native
 * cast scripts. */
static int som_ally_cast_tactic(uint8_t *ram,unsigned who,unsigned cls,
                                unsigned worst_pct,int allow_attack,
                                unsigned long *ready){
    if(!ram||!ready||frame_number<*ready||!som_disc_caster(cls))return 0;
    const uint8_t *caster=som_ally_obj(ram,who);
    if(!som_ally_idle(ram,who)||!caster||caster[0x186]==0u)return 0;
    if(worst_pct<65u&&(cls==SOM_DISC_CLERIC||cls==7u)){
        for(unsigned i=0;i<som_class_spell_count(cls);i++){
            const unsigned spell=som_class_spell(cls,i);
            if(spell!=0x0Bu)continue; /* Cure Water: real HP recovery */
            const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
            if(row&&som_cast_target_kind(row)>=0&&caster[0x186]>=row[15]&&
               som_most_hurt_hero(ram,spell)>=0&&som_cast_spell_by(ram,who,spell)){
                *ready=frame_number+SOM_ALLY_SPELL_COOLDOWN;
                return 1;
            }
        }
    }
    if(!allow_attack)return 0;
    const int target=som_cast_target(ram,who);
    if(target<3||target>=6)return 0;
    const uint8_t *enemy=ram+0xE000u+0x200u*(unsigned)target;
    const int distance=abs((int)som_word(enemy+0x20u)-(int)som_word(caster+0x20u))+
                       abs((int)som_word(enemy+0x22u)-(int)som_word(caster+0x22u));
    if(distance>SOM_ALLY_SPELL_RANGE)return 0;
    int picked=-1;unsigned best=0;
    for(unsigned i=0;i<som_class_spell_count(cls);i++){
        const unsigned spell=som_class_spell(cls,i);
        const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
        if(!row||som_cast_target_kind(row)!=0x81||caster[0x186]<row[15])continue;
        /* Prefer damage per MP while preserving the class's full spell list.
         * The native engine still resolves affinities, status and AoE. */
        const unsigned cost=row[15]?row[15]:1u;
        const unsigned score=((unsigned)row[10]+1u)*64u/cost;
        if(picked<0||score>best){picked=(int)spell;best=score;}
    }
    if(picked>=0&&som_cast_spell_by(ram,who,(unsigned)picked)){
        *ready=frame_number+SOM_ALLY_SPELL_COOLDOWN;
        return 1;
    }
    return 0;
}
static void som_ally_tech_one(uint8_t *ram,unsigned who){
    SomAllyTech *t=&ally_tech[who-1u];
    uint8_t *o=som_ally_obj(ram,who);
    const unsigned cls=som_disc_member_class(&disciplines,who);
    const int manual=som_pad2_member(ram)==who;
    const int manual_move=manual&&(pad2_combo_actor==who||t->dashing||t->hits_left);
    if(cls>=SOM_DISCIPLINE_COUNT||!som_ally_alive(o)||(!manual_move&&(manual||o[0x2C]!=0))||
       som_pad1_member_in(ram)==who){
        if(cls<SOM_DISCIPLINE_COUNT&&som_ally_alive(o)){     /* the player drives her: */
            const int x=(int)som_bun_u16(o+2),y=(int)som_bun_u16(o+4);   /* her bar refills */
            som_energy_tick(&t->en,cls,disciplines.level[cls],x==t->lx&&y==t->ly);
            t->lx=x;t->ly=y;
        }
        if(t->dashing)o[0x0E]&=(uint8_t)~0x80u;
        t->dashing=t->dodging=0;t->hits_left=0;return;
    }
    if(cls!=t->cls){
        if(t->dashing)o[0x0E]&=(uint8_t)~0x80u;
        t->cls=cls;t->hits_left=0;t->dashing=t->dodging=0;t->spell_ready=0;
    }
    if(o[0x60]||o[0x1C]==0x40||o[0x1C]==0x80)return;
    if(!manual&&cls==SOM_DISC_CLERIC&&som_try_revivifier(ram,who,0))return;
    const SomAllyMove *mv=&som_ally_moves[cls];
    const unsigned level=disciplines.level[cls];
    const int x=(int)som_bun_u16(o+2),y=(int)som_bun_u16(o+4);
    som_energy_tick(&t->en,cls,level,x==t->lx&&y==t->ly);
    t->lx=x;t->ly=y;
    const int ordered=!manual&&frame_number<ally_order.until&&
        (som_word(ram+0xDC)&0x1FFu)==ally_order.map;
    const int support=ordered&&ally_order.slot==SOM_ALLY_SUPPORT_SLOT;
    if(support){
        if(t->dashing)o[0x0E]&=(uint8_t)~0x80u;
        t->hits_left=0;t->dashing=t->dodging=0;
        if(mv->kind!=SOM_AM_HEAL&&mv->kind!=SOM_AM_HEAL_ALL)return;
    }
    if(!manual&&cls==SOM_DISC_PSIONICS&&som_energy_can(&t->en,cls,10u,0u)&&
       som_telekinesis_rescue(ram,who,1)){
        som_energy_take(&t->en,cls,10u,0u);
        return;
    }
    if(t->dodging){
        const SomDodge d=som_disc_dodge(cls,0u);
        if(!t->dodge_left||!som_ally_step(ram,o,t->ddx*(int)d.speed,t->ddy*(int)d.speed))t->dodging=0;
        else t->dodge_left--;
        return;
    }
    if(t->dashing){
        const int dx=som_clamp_step(t->tx-x,SOM_ALLY_DASH_SPEED),dy=som_clamp_step(t->ty-y,SOM_ALLY_DASH_SPEED);
        if(som_ally_step(ram,o,dx,dy))return;
        t->dashing=0;                                     /* there, or blocked: cut */
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)t->target;
        if(t->target>=0&&som_bun_monster_alive(m)&&
           som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),x,y,40,40))
            som_ally_hurt(ram,(unsigned)t->target,t->amount);
        o[0x0E]&=(uint8_t)~0x80u;                          /* seen again */
        return;
    }
    if(t->hits_left){
        if(frame_number<t->next_hit)return;
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)t->target;
        if(t->target<0||!som_bun_monster_alive(m)||
           !som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),x,y,mv->reach+16,mv->reach+16)){
            t->hits_left=0;return;
        }
        som_ally_hurt(ram,(unsigned)t->target,t->amount);
        t->hits_left--;t->next_hit=frame_number+SOM_ALLY_HIT_GAP;
        return;
    }
    /* The scene: nearest monster, how many in reach, the most hurt member. */
    int nearest=-1,best=1<<30;unsigned crowd=0;
    for(unsigned slot=0;slot<3u;slot++){
        if((int)slot==familiar.slot)continue;
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        if(!som_bun_monster_alive(m))continue;
        const int d=abs((int)som_bun_u16(m+2)-x)+abs((int)som_bun_u16(m+4)-y);
        if(d<best){best=d;nearest=(int)slot;}
        if(d<=mv->reach)crowd++;
    }
    unsigned worst=100u;int worst_who=-1;
    for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
        const uint8_t *p=som_ally_obj(ram,k);
        if(!som_ally_alive(p))continue;
        const unsigned hp=som_word(p+0x182),max=som_word(p+0x184);
        const unsigned pct=max?hp*100u/max:100u;
        if(pct<worst){worst=pct;worst_who=(int)k;}
    }
    /* Her evade: ranged and caster classes keep their distance; a melee
     * class only when badly hurt (the game's AI must stand close to hit). */
    const unsigned own_pct=som_word(o+0x184)?som_word(o+0x182)*100u/som_word(o+0x184):100u;
    if(!manual&&!support&&nearest>=0&&best<=SOM_ALLY_DODGE_NEAR&&som_ally_dodges(cls)&&frame_number>=t->dodge_ready&&
       (!som_weapon_short_range(som_disc_weapons[cls][0])||som_disc_caster(cls)||own_pct<40u)&&
       som_energy_can(&t->en,cls,0u,SOM_ALLY_DODGE_AP)){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)nearest;
        const int ax=x-(int)som_bun_u16(m+2),ay=y-(int)som_bun_u16(m+4);
        if(abs(ax)>=abs(ay)){t->ddx=ax>=0?1:-1;t->ddy=0;}else{t->ddx=0;t->ddy=ay>=0?1:-1;}
        t->dodging=1;t->dodge_left=som_disc_dodge(cls,0u).frames;
        t->dodge_ready=frame_number+SOM_ALLY_DODGE_COOLDOWN;
        som_energy_take(&t->en,cls,0u,SOM_ALLY_DODGE_AP);
        fprintf(stderr,"[som-ai] ALLY %s %s\n",som_party_names[who],som_disc_dodge(cls,0u).name);
        return;
    }
    if(!manual&&som_ally_cast_tactic(ram,who,cls,worst,!support,&t->spell_ready))return;
    if(!manual&&!support&&!(cls==SOM_DISC_CLERIC&&worst<SOM_ALLY_HEAL_BELOW_PCT+15u)&&
       nearest>=0&&best<SOM_ALLY_KEEP_PX&&som_ally_keeps_back(cls)&&
       o[0x1C]==0&&o[0x60]==0&&som_pad1_member_in(ram)!=who){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)nearest;
        const int ax=x-(int)som_bun_u16(m+2),ay=y-(int)som_bun_u16(m+4);
        const int sx=ax>=0?SOM_ALLY_KEEP_SPEED:-SOM_ALLY_KEEP_SPEED;
        const int sy=ay>=0?SOM_ALLY_KEEP_SPEED:-SOM_ALLY_KEEP_SPEED;
        /* The axis she is closer on first, then the other (a wall behind). */
        if(abs(ax)<=abs(ay)?(som_ally_step(ram,o,0,sy)||som_ally_step(ram,o,sx,0)):
                            (som_ally_step(ram,o,sx,0)||som_ally_step(ram,o,0,sy)))
            return;
    }
    if(ordered&&!support&&(int)ally_order.slot!=familiar.slot){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*ally_order.slot;
        if(som_bun_monster_alive(m)&&m[0x180]==ally_order.identity){
            const int distance=abs((int)som_bun_u16(m+2)-x)+abs((int)som_bun_u16(m+4)-y);
            if(distance<=mv->reach){nearest=(int)ally_order.slot;best=distance;}
        }
    }
    if(frame_number<t->ready||!som_ally_move_fits(mv,nearest>=0?best:-1,worst,crowd)||
       !som_energy_can(&t->en,cls,mv->energy,0u))return;
    t->amount=som_ally_move_amount(mv,level);
    const uint8_t *m=nearest>=0?ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)nearest:NULL;
    const int mx=m?(int)som_bun_u16(m+2):x,my=m?(int)som_bun_u16(m+4):y;
    switch(mv->kind){
    case SOM_AM_AREA:
        for(unsigned slot=0;slot<3u;slot++){
            const uint8_t *e=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if((int)slot!=familiar.slot&&som_bun_monster_alive(e)&&
               som_bun_near((int)som_bun_u16(e+2),(int)som_bun_u16(e+4),x,y,mv->reach,mv->reach))
                som_ally_hurt(ram,slot,t->amount);
        }
        som_bun_boom(bunshin_booms,x,y,0,frame_number);
        break;
    case SOM_AM_MULTI:
        t->target=nearest;t->hits_left=mv->hits;t->next_hit=frame_number;
        break;
    case SOM_AM_DASH:{                     /* to the far side, else the near side */
        const int sx=mx>=x?1:-1,sy=my>=y?1:-1;
        const int horizontal=abs(mx-x)>=abs(my-y);
        int gx=horizontal?mx+sx*20:mx,gy=horizontal?my:my+sy*20;
        if(!som_bun_path_open(ram,x,y,gx,gy,som_hero_place(o))){
            gx=horizontal?mx-sx*20:mx;gy=horizontal?my:my-sy*20;
        }
        if(!som_bun_path_open(ram,x,y,gx,gy,som_hero_place(o)))return;
        t->target=nearest;t->tx=gx;t->ty=gy;t->dashing=1;
        o[0x0E]|=0x80u;                    /* a blur: hidden while she travels */
        som_bun_boom(bunshin_booms,x,y,1,frame_number);
        break;}
    case SOM_AM_BOLT:
        som_bun_blast(ram,mx,my,t->amount,familiar.slot);
        som_bun_boom(bunshin_booms,mx,my,0,frame_number);
        break;
    case SOM_AM_RANGED:{
        unsigned shots=0;
        for(unsigned slot=0;slot<3u&&shots<3u;slot++){
            const uint8_t *e=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if((int)slot!=familiar.slot&&som_bun_monster_alive(e)&&
               abs((int)som_bun_u16(e+2)-x)+abs((int)som_bun_u16(e+4)-y)<=mv->reach){
                som_ally_hurt(ram,slot,t->amount);shots++;
            }
        }
        break;}
    case SOM_AM_HEAL:
        if(worst_who<0)return;
        som_ally_heal(som_ally_obj(ram,(unsigned)worst_who),t->amount);
        som_bun_boom(bunshin_booms,(int)som_bun_u16(som_ally_obj(ram,(unsigned)worst_who)+2),
                     (int)som_bun_u16(som_ally_obj(ram,(unsigned)worst_who)+4),0,frame_number);
        break;
    case SOM_AM_HEAL_ALL:
        for(unsigned k=0;k<SOM_PARTY_MEMBERS;k++){
            uint8_t *member=som_ally_obj(ram,k);
            if(som_ally_alive(member)&&som_word(member+0x182)<som_word(member+0x184))
                som_ally_heal(member,t->amount);
        }
        som_bun_boom(bunshin_booms,x,y,0,frame_number);
        break;
    default:return;
    }
    som_energy_take(&t->en,cls,mv->energy,0u);
    t->ready=frame_number+SOM_ALLY_MOVE_COOLDOWN;
    char text[48];
    snprintf(text,sizeof(text),"^%s|%s",som_party_names[who],mv->name);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] ALLY %s %s (%s %u)\n",som_party_names[who],mv->name,
            mv->kind>=SOM_AM_HEAL?"heal":"damage",t->amount);
}
/* MP recovery is bounded and actor-local. Consume a real Walnut first.
 * Without supplies, recover a small amount at a time instead of becoming
 * permanently inert. No permanent class or equipment changes. */
static int som_nimbus_unlocked(unsigned who){
    return who<3u&&som_disc_member_class(&disciplines,who)==SOM_DISC_MARTIAL_ARTS&&
        som_perk_level(&disciplines,who,SOM_DISC_MARTIAL_ARTS)>=5u;
}
static void som_nimbus_party_frame(uint8_t *ram){
    for(unsigned who=0;who<3u;who++)som_nimbus_tick(ram,who,som_nimbus_unlocked(who));
}
static int som_nimbus_controls(uint8_t *ram,unsigned who,uint16_t current,uint16_t previous){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_MARTIAL_ARTS)return 0;
    const uint16_t shoulders=(1u<<RETRO_DEVICE_ID_JOYPAD_L2)|(1u<<RETRO_DEVICE_ID_JOYPAD_R2);
    const uint16_t mount=shoulders|(1u<<RETRO_DEVICE_ID_JOYPAD_START);
    const uint16_t fire=shoulders|(1u<<RETRO_DEVICE_ID_JOYPAD_B);
    SomNimbus *n=&som_nimbus_party[who];
    if((current&mount)==mount){
        if((previous&mount)!=mount&&som_nimbus_unlocked(who)){
            int result=som_nimbus_toggle(ram,who);
            if(result>0)som_overlay_say(&overlay,result==1?"^Flying Nimbus":"^Nimbus landed",SOM_MESSAGE_FRAMES/3u);
        }
        return 1;
    }
    if(n->active&&(current&fire)==fire){
        if((previous&fire)!=fire&&(!n->fire||frame_number-n->fire>=45ul)){
            n->fire=frame_number?frame_number:1ul;
            const uint8_t *o=ram+0xE000u+0x200u*who;
            const uint8_t *target=som_combo_locked_enemy(ram,who);
            int x=som_word(o+2),y=som_word(o+4);
            if(target&&abs((int)som_word(target+2)-x)+abs((int)som_word(target+4)-y)<=96){
                x=som_word(target+2);y=som_word(target+4);
            }else switch(o[0x10]){case 0:y-=32;break;case 1:y+=32;break;case 2:x+=32;break;default:x-=32;break;}
            som_bun_blast(ram,x,y,16u+2u*som_perk_level(&disciplines,who,SOM_DISC_MARTIAL_ARTS),familiar.slot);
            som_bun_boom(bunshin_booms,x,y,2,frame_number);
        }
        return 1;
    }
    return 0;
}
static int som_companion_ai_owned(const uint8_t *ram,unsigned who){
    if(who==som_pad1_member_in(ram))return 0;
    if(who==som_pad2_member(ram))return gambits.player2&&!som_pad2_buttons();
    return !ram[0xE000u+0x200u*who+0x2C];
}
/* The directional contract (player, 2026-12-04, "P0: absolute directional
 * combat"): "Without lock-on, directional input is absolute."
 *   ABSOLUTE         a hero a pad plays, no lock of its own: the direction
 *                    pressed with the attack, else the facing. Never an enemy.
 *   TARGET_RELATIVE  a hero a pad plays with its own valid lock: the locked
 *                    monster (never another one in its place).
 *   AUTONOMOUS       an AI companion (or the AI playing pad 1): its target.
 * Every attack that sets a hero's facing asks som_direction_mode first. */
static SomDirectionMode som_direction_mode(const uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS)return SOM_DIRECTION_AUTONOMOUS;
    if(who==som_pad1_member_in(ram)&&ring_ai_enabled)return SOM_DIRECTION_AUTONOMOUS;
    if(som_companion_ai_owned(ram,who))return SOM_DIRECTION_AUTONOMOUS;
    return som_combo_locked_enemy(ram,who)?SOM_DIRECTION_TARGET_RELATIVE:SOM_DIRECTION_ABSOLUTE;
}
/* The direction held when the hero's last attack was asked for (B, Y, a
 * string press, a buffered link): kept with the request, never worked out
 * again from where the enemies are. Proxy memory only: a state load clears it. */
static uint16_t attack_dirs[SOM_PARTY_MEMBERS];
static void som_attack_request(unsigned who,uint16_t dirs){
    if(who<SOM_PARTY_MEMBERS)attack_dirs[who]=(uint16_t)(dirs&((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|
        (1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)));
}
/* Facing byte (0 up, 1 down, 2 right, 0x82 left) for held directions; a
 * diagonal takes its horizontal part; none: `facing` unchanged. */
static uint8_t som_dirs_facing(uint16_t dirs,uint8_t facing){
    if(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))return 0x02u;
    if(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))return 0x82u;
    if(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))return 0x01u;
    if(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))return 0x00u;
    return facing;
}
static void som_facing_vector(uint8_t facing,int *ex,int *ey){
    *ex=facing==0x02u?1:facing==0x82u?-1:0;*ey=*ex?0:(facing==0x01u?1:-1);
}
/* ABSOLUTE: the attack faces the requested direction (none: as it faces). */
static void som_direction_apply(const uint8_t *ram,unsigned who,uint8_t *o){
    const SomDirectionMode mode=som_direction_mode(ram,who);
    if(mode==SOM_DIRECTION_ABSOLUTE)o[0x010]=som_dirs_facing(attack_dirs[who],o[0x010]);
    if(test_enabled)fprintf(stderr,"[som-ai] DIRECTION %s %s faces %s\n",som_party_names[who%3u],
        mode==SOM_DIRECTION_ABSOLUTE?"absolute":mode==SOM_DIRECTION_TARGET_RELATIVE?"locked":"autonomous",
        som_facing_name(o[0x010]));
}
static void som_companion_magic(uint8_t *ram,unsigned who){
    uint8_t *o=ram+0xE000u+0x200u*who;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(!som_companion_ai_owned(ram,who)||cls>=SOM_DISCIPLINE_COUNT||
       !som_disc_caster(cls)||!som_ally_alive(o)||som_status_locked(o))return;
    if(o[0x187]&&o[0x186]==0&&som_ally_idle(ram,who)&&
       (frame_number>=companion_mp_ready[who]||companion_mp_ready[who]-frame_number>600ul)){
        if(som_item_take(ram,3u)>=0)o[0x186]=o[0x187];
        else o[0x186]=(uint8_t)(o[0x187]<3u?o[0x187]:3u);
        companion_mp_ready[who]=frame_number+600ul;
    }
    if(!som_ally_idle(ram,who)||!o[0x186]||
       (frame_number<companion_cast_ready[who]&&companion_cast_ready[who]-frame_number<=180ul))return;
    companion_cast_ready[who]=frame_number+90ul;
    const unsigned n=som_class_spell_count(cls);
    for(unsigned i=0;i<n;i++){
        const unsigned spell=som_class_spell(cls,(i+1u)%n);
        const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
        if(!row||!row[15]||row[15]>o[0x186]||som_cast_target_kind(row)<0)continue;
        if(som_cast_target_kind(row)==0x81&&som_cast_target(ram,who)<0)continue;
        if(som_bolt_heal_spell(spell)){
            if(som_most_hurt_hero(ram,spell)<0)continue;
        }else if(som_cast_target_kind(row)!=0x81)continue;
        if(som_cast_spell_by(ram,who,spell)){companion_cast_ready[who]=frame_number+180ul;return;}
    }
}
/* Real class techniques, not synthetic damage substitutes. Stagger the
 * three decision slots; borrow the shared action context only when free.
 * Native casts, player input and ongoing moves retain priority. */
static unsigned long companion_skill_ready[3];
static int som_companion_skill(uint8_t *ram,unsigned who){
    if(!som_companion_ai_owned(ram,who)||som_town_plain(ram)||
       !som_ally_idle(ram,who)||som_actor_busy()||special_suppress)return 0;
    if((frame_number+who*7u)%21u)return 0;
    if(frame_number<companion_skill_ready[who]&&companion_skill_ready[who]-frame_number<=240u)return 0;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(cls>=SOM_DISCIPLINE_COUNT)return 0;
    const uint8_t *o=som_ally_obj(ram,who);
    int near=9999,slot=-1;unsigned crowd=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           ((m[0x0B]^o[0x0B])&0x80u))continue;
        const int d=som_combat_pair(&combat_perception,ram,who,k).manhattan;
        if(d<near){near=d;slot=(int)k;}
        if(d<=64)crowd++;
    }
    if(slot<0||near>112)return 0;
    companion_skill_ready[who]=frame_number+42ul;
    if(som_super_valid(cls)&&(!super_until[who]||frame_number>=super_until[who])&&super_meter[who]>=100u){
        if(som_super_x(ram,who)){companion_skill_ready[who]=frame_number+240ul;return 1;}
    }
    const unsigned keep=som_actor;
    som_actor=who;
    int used=0;
    if(cls==SOM_DISC_NINJUTSU){
        const unsigned pick=gear_throw[cls];
        if(near<=32&&!kawarimi[who].armed&&!kawarimi[who].guard)used=som_kawarimi_arm(ram);
        else if(pick>=3u&&pick<=6u)used=som_ninja_jutsu(ram,who,pick);
        else if(crowd>=2u&&near<=48&&!som_bun_alive(&bunshin))used=som_shunshin_start(ram);
    }else if(cls==SOM_DISC_MARTIAL&&near<=32)used=som_hundred_start(ram);
    else if(cls==SOM_DISC_BUSHIDO&&near<=48)used=som_issen_start(ram);
    else if(cls==SOM_DISC_NECRO&&near<=96&&!reaper_on)used=som_class_move(ram);
    else if(cls==SOM_DISC_PSIONICS){
        if(som_time_owned(&temporal,who))used=som_psi_fracture(ram,who);
        if(!used&&crowd>=2u)used=som_psi_horizon(ram,who);
        if(!used&&near<=80&&familiar.slot<0&&!familiar_carry.valid&&mind_slot<0)used=som_class_x(ram);
        if(!used&&near<=64)used=som_psi_borrow(ram,who);
    }
    if(!som_actor_busy())som_actor=keep;
    if(used)companion_skill_ready[who]=frame_number+240ul;
    return used;
}
static void som_ally_tech_frame(uint8_t *ram){
    if(!ram)return;
    if(ally_order.until&&(som_word(ram+0xDC)&0x1FFu)!=ally_order.map)
        ally_order.until=0;
    if(!ally_tech_ready){
        for(unsigned i=0;i<2u;i++){memset(&ally_tech[i],0,sizeof(ally_tech[i]));
            som_energy_init(&ally_tech[i].en);ally_tech[i].target=-1;ally_tech[i].cls=SOM_DISCIPLINE_NONE;}
        ally_tech_ready=1;
    }
    if(ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return;
    if(ring_ai_enabled&&som_pad1_member_in(ram)==0u&&disciplines.selected==SOM_DISC_PSIONICS&&
       som_energy_can(&energy,SOM_DISC_PSIONICS,10u,0u)&&som_telekinesis_rescue(ram,0u,1))
        som_energy_take(&energy,SOM_DISC_PSIONICS,10u,0u);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_companion_magic(ram,who);
    for(unsigned who=1;who<SOM_PARTY_MEMBERS;who++)
        if(!som_status_locked(ram+0xE000u+0x200u*who)&&!som_companion_skill(ram,who))som_ally_tech_one(ram,who);
    if(ring_ai_enabled){
        const unsigned driver=som_pad1_member_in(ram);
        if(!som_try_revivifier(ram,driver,1)){
            for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
                if(who!=driver&&!som_ally_obj(ram,who)[0x2C]&&som_try_revivifier(ram,who,1))break;
        }
    }
}
static int som_class_move_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    const unsigned d=som_actor_class();
    if(!ram||evade_active||blink_active||hundred_until)return 0;
    if(d==SOM_DISC_NECRO&&reaper_on&&reaper_who==som_actor){reaper_final=1;return 1;}
    if(d==SOM_DISC_NECRO&&disciplines.level[SOM_DISC_NECRO]<SOM_REAPER_LEVEL){
        char text[48];snprintf(text,sizeof(text),"^Grim Reaper|Necromancy Lv%u",SOM_REAPER_LEVEL);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);return 0;
    }
    const char *name=d==SOM_DISC_NECRO?"Grim Reaper":d==SOM_DISC_SWORD?"Whirlwind":d==SOM_DISC_ROGUE?"Shadowstep":
                     d==SOM_DISC_HUNTER?"Grand Cross":d==SOM_DISC_ARTIFICER?"Mine":"Volley";
    if(d==SOM_DISC_ARTIFICER){                 /* a mine where he stands */
        uint8_t *hero=SOM_ACT(ram);
        unsigned free_slot=SOM_MINES;
        for(unsigned i=0;i<SOM_MINES;i++)if(!mine_live[i]){free_slot=i;break;}
        if(free_slot==SOM_MINES||frame_number<class_move_ready){
            som_overlay_say(&overlay,free_slot==SOM_MINES?"^Mines|all set":"^Mine|not ready",
                            SOM_MESSAGE_FRAMES/3u);
            return 0;
        }
        const unsigned me=som_actor%SOM_PARTY_MEMBERS;
        if(!ammo_mines[me]){som_overlay_say(&overlay,"^No mines",SOM_MESSAGE_FRAMES/3u);return 0;}
        ammo_mines[me]--;
        mine_x[free_slot]=(int)som_bun_u16(hero+2);mine_y[free_slot]=(int)som_bun_u16(hero+4);
        mine_map[free_slot]=som_bun_u16(ram+0xDC);mine_live[free_slot]=1;
        class_move_ready=frame_number+SOM_MINE_COOLDOWN;
        som_bun_boom(bunshin_booms,mine_x[free_slot],mine_y[free_slot],1,frame_number);
        {char text[40];snprintf(text,sizeof(text),"^Mine set|%u left",(unsigned)ammo_mines[me]);
         som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);}
        fprintf(stderr,"[som-ai] MINE set at %d,%d, %u left\n",mine_x[free_slot],mine_y[free_slot],
                (unsigned)ammo_mines[me]);
        return 1;
    }
    if(frame_number<class_move_ready){
        char text[40];snprintf(text,sizeof(text),"^%s|not ready",name);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);return 0;
    }
    if(!som_jutsu_free(ram))return 0;
    uint8_t *hero=SOM_ACT(ram);
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    unsigned hit=0;
    if(d==SOM_DISC_NECRO){
        if(!reaper_art.ready){
            size_t size=0;const uint8_t *rom=som_art_rom(&size);
            if(!som_reaper_load(&reaper_art,rom,size)){
                som_overlay_say(&overlay,"^Grim Reaper|not in this ROM",SOM_MESSAGE_FRAMES/3u);return 0;
            }
        }
        reaper_on=1;reaper_struck=0;reaper_start=frame_number;reaper_who=som_actor%SOM_PARTY_MEMBERS;
        reaper_end=frame_number+SOM_REAPER_FRAMES;reaper_next=frame_number+SOM_REAPER_STRIKE;
        reaper_flash=0;reaper_souls=0;reaper_final=0;reaper_x=hx;reaper_y=hy;reaper_map=som_word(ram+0xDC);
        memset(reaper_pending,0,sizeof(reaper_pending));
        class_move_ready=frame_number+SOM_REAPER_COOLDOWN;
        fprintf(stderr,"[som-ai] GRIM REAPER rises over %s\n",som_party_names[reaper_who]);
        char text[48];snprintf(text,sizeof(text),"^Grim Reaper!");
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
        return 1;
    }
    if(d==SOM_DISC_SWORD){
        hit=som_bun_blast(ram,hx,hy,14u+2u*disciplines.level[SOM_DISC_SWORD],familiar.slot);
        for(unsigned slot=0;slot<3u;slot++)if(monster_hit_frame[slot]!=frame_number&&(int)slot!=familiar.slot){
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if(som_bun_monster_alive(m)&&som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),
                                                      hx,hy,SOM_BUN_BLAST_X,SOM_BUN_BLAST_Y))
                som_monster_hit((unsigned)slot);
        }
        static const int ring[4][2]={{-20,0},{20,0},{0,-20},{0,20}};
        for(unsigned k=0;k<4u;k++)som_bun_boom(bunshin_booms,hx+ring[k][0],hy+ring[k][1],1,frame_number);
        class_move_ready=frame_number+SOM_WHIRL_COOLDOWN;
    }else if(d==SOM_DISC_HUNTER){              /* Grand Cross: all around */
        for(unsigned slot=0;slot<3u;slot++){
            if((int)slot==familiar.slot)continue;
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if(!som_bun_monster_alive(m)||
               !som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),hx,hy,
                             SOM_CROSS_RANGE,SOM_CROSS_RANGE))continue;
            som_class_damage(ram,slot,20u+3u*disciplines.level[SOM_DISC_HUNTER]);
            hit++;
        }
        for(int k=-2;k<=2;k++){
            som_bun_boom(bunshin_booms,hx+k*24,hy,0,frame_number);
            if(k)som_bun_boom(bunshin_booms,hx,hy+k*24,0,frame_number);
        }
        class_move_ready=frame_number+SOM_CROSS_COOLDOWN;
    }else if(d==SOM_DISC_ROGUE){
        /* P0 direction: with a lock, only the locked monster; without one,
         * only monsters on the side pressed (else faced), never one behind. */
        const unsigned me=som_actor%SOM_PARTY_MEMBERS;
        const SomDirectionMode mode=som_direction_mode(ram,me);
        const uint8_t *locked=mode==SOM_DIRECTION_TARGET_RELATIVE?som_combo_locked_enemy(ram,me):NULL;
        int ax=0,ay=0;
        if(mode==SOM_DIRECTION_ABSOLUTE)som_facing_vector(som_dirs_facing(attack_dirs[me],hero[0x010]),&ax,&ay);
        int best=-1;long best_d=0;
        for(unsigned slot=0;slot<3u;slot++){
            if((int)slot==familiar.slot)continue;
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if(!som_bun_monster_alive(m))continue;
            if(mode==SOM_DIRECTION_TARGET_RELATIVE&&m!=locked)continue;
            if(ax||ay){
                const int ox=(int)som_bun_u16(m+2)-hx,oy=(int)som_bun_u16(m+4)-hy;
                const int ahead=ox*ax+oy*ay,side=abs(ax?oy:ox);
                if(ahead<=0||side>ahead)continue;              /* a 90-degree cone */
            }
            const long dist=labs((long)som_bun_u16(m+2)-hx)+labs((long)som_bun_u16(m+4)-hy);
            if(dist<=SOM_SHADOW_RANGE&&(best<0||dist<best_d)){best=(int)slot;best_d=dist;}
        }
        if(test_enabled)fprintf(stderr,"[som-ai] SHADOWSTEP %s %s: slot %d\n",som_party_names[me],
                                mode==SOM_DIRECTION_ABSOLUTE?"absolute":mode==SOM_DIRECTION_TARGET_RELATIVE?"locked":"autonomous",
                                best);
        if(best<0){som_overlay_say(&overlay,"^Shadowstep|no target",SOM_MESSAGE_FRAMES/3u);return 0;}
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)best;
        const int mx=(int)som_bun_u16(m+2),my=(int)som_bun_u16(m+4);
        int bx=mx,by=my;
        if(abs(mx-hx)>=abs(my-hy))bx+=mx>=hx?SOM_SHADOW_BEHIND:-SOM_SHADOW_BEHIND;
        else by+=my>=hy?SOM_SHADOW_BEHIND:-SOM_SHADOW_BEHIND;
        if(!som_bun_spot_open(ram,bx,by,som_hero_place(hero))||
           !som_move_event_free(ram,hx,hy,bx,by,som_hero_place(hero))){
            som_overlay_say(&overlay,"^Shadowstep|no room behind it",SOM_MESSAGE_FRAMES/3u);return 0;
        }
        som_blink_go(ram,bx,by);
        backstab_until=frame_number+SOM_BACKSTAB_FRAMES;
        class_move_ready=frame_number+SOM_SHADOW_COOLDOWN;
        hit=1;
    }else{
        som_direction_apply(ram,som_actor%SOM_PARTY_MEMBERS,hero);   /* Volley: where pressed */
        const unsigned facing=hero[0x010];
        int fx=0,fy=0;
        if(facing==0x02u)fx=1;else if(facing==0x82u)fx=-1;else if(facing==0x01u)fy=1;else fy=-1;
        for(unsigned slot=0;slot<3u;slot++){
            if((int)slot==familiar.slot)continue;
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if(!som_bun_monster_alive(m))continue;
            const int ox=(int)som_bun_u16(m+2)-hx,oy=(int)som_bun_u16(m+4)-hy;
            const int ahead=ox*fx+oy*fy,side=abs(fx?oy:ox);
            if(ahead<=0||ahead>SOM_VOLLEY_RANGE||side>16+ahead/3)continue;
            som_class_damage(ram,slot,10u+disciplines.level[SOM_DISC_ARCHER]);
            hit++;
        }
        class_move_ready=frame_number+SOM_VOLLEY_COOLDOWN;
    }
    char text[48];snprintf(text,sizeof(text),"^%s!",name);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] %s: %u target(s)\n",name,hit);
    return 1;
}
/* The Reaper's strike: every monster on screen (in the camera's view of
 * the Necromancer), the weak fall, the rest take a hit that grows with
 * Necromancy; bosses are never reaped at once. Pending damage carries 255 a
 * hit: more comes off the HP directly. */
static void som_reaper_frame(uint8_t *ram){
    if(!reaper_on)return;
    uint8_t *hero=ram+0xE000u+0x200u*reaper_who;
    if(frame_number<reaper_start||frame_number>=reaper_end||ram[0xE4]!=1u||
       ram[0xE6]!=0x0Fu||reaper_map!=som_word(ram+0xDC)||hero[0]!=1||!som_word(hero+0x182)){
        reaper_on=0;return;
    }
    const int hx=som_word(hero+2),hy=som_word(hero+4);
    int target=-1,best=100000;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        unsigned hp=som_word(m+0x182),max=som_word(m+0x184);
        if(reaper_pending[k]){
            if(m[0x180]!=reaper_species[k])reaper_pending[k]=0;
            else if(!hp){
                reaper_pending[k]=0;
                if(reaper_souls<5u){
                    reaper_souls++;reaper_end+=30ul;
                    unsigned mp=hero[0x186]+2u;hero[0x186]=(uint8_t)(mp>hero[0x187]?hero[0x187]:mp);
                    char msg[48];snprintf(msg,sizeof(msg),"^Soul harvested|%u / 5",reaper_souls);
                    som_overlay_say(&overlay,msg,SOM_MESSAGE_FRAMES/3u);
                }
            }
        }
        if((int)k==familiar.slot||!hp||!som_bun_monster_alive(m)||((m[0x0B]^hero[0x0B])&0x80u))continue;
        int d=abs((int)som_word(m+2)-hx)+abs((int)som_word(m+4)-hy);
        if(d>192)continue;
        int score=(int)(max?hp*100u/max:100u)*4+d;
        if(score<best){best=score;target=(int)k;}
    }
    int tx=hx,ty=hy;
    if(target>=0){uint8_t *m=ram+0xE600u+0x200u*(unsigned)target;tx=som_word(m+2);ty=som_word(m+4);}
    int dx=tx-reaper_x,dy=ty-reaper_y;
    reaper_x+=dx>3?3:dx< -3?-3:dx;reaper_y+=dy>3?3:dy< -3?-3:dy;
    if(!reaper_final&&(target<0||frame_number<reaper_next||abs(dx)+abs(dy)>24))return;
    unsigned damage=24u+3u*disciplines.level[SOM_DISC_NECRO]+8u*reaper_souls;
    unsigned threshold=25u+3u*reaper_souls;
    if(reaper_final)damage=60u+6u*disciplines.level[SOM_DISC_NECRO]+20u*reaper_souls;
    for(unsigned k=0;k<3u;k++){
        if(!reaper_final&&(int)k!=target)continue;
        uint8_t *m=ram+0xE600u+0x200u*k;
        unsigned hp=som_word(m+0x182),max=som_word(m+0x184);
        if((int)k==familiar.slot||!hp||!som_bun_monster_alive(m)||((m[0x0B]^hero[0x0B])&0x80u))continue;
        if(abs((int)som_word(m+2)-hx)+abs((int)som_word(m+4)-hy)>192)continue;
        unsigned take=damage<hp?damage:hp;
        if(m[0x180]<0x57u&&max&&hp*100u<=max*threshold)take=hp;
        if(take>255u){som_put_word(m+0x182,(uint16_t)(hp-(take-255u)));take=255u;}
        som_queue_damage(m,take);monster_hit_frame[k]=frame_number;monster_hit_who[k]=reaper_who;
        reaper_pending[k]=1;reaper_species[k]=m[0x180];
        som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),2,frame_number);
    }
    reaper_flash=frame_number;reaper_next=frame_number+75ul;
    if(reaper_final){
        som_cam_finisher_near(ram,reaper_who);
        som_overlay_say(&overlay,"^Deaths Judgment",SOM_MESSAGE_FRAMES/2u);
        reaper_on=0;reaper_final=0;
    }
}
/* L2+X (monk): Hundred Fists. */
static int som_hundred_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||som_actor_class()!=SOM_DISC_MARTIAL||hundred_until||evade_active)return 0;
    if(frame_number<hundred_ready){
        som_overlay_say(&overlay,"^Hundred Fists|not ready",SOM_MESSAGE_FRAMES/3u);return 0;
    }
    if(!som_jutsu_free(ram))return 0;
    hundred_until=frame_number+SOM_HUNDRED_FRAMES;
    hundred_ready=frame_number+SOM_HUNDRED_COOLDOWN;
    som_overlay_say(&overlay,"^Hundred Fists!",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] HUNDRED FISTS\n");
    return 1;
}
static void som_hundred_frame(uint8_t *ram){
    uint8_t *hero=SOM_ACT(ram);
    if(frame_number>=hundred_until||hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){
        hundred_until=0;return;
    }
    if((hundred_until-frame_number)%SOM_HUNDRED_TICK)return;
    const unsigned facing=hero[0x010];
    int dx=0,dy=0;
    if(facing==0x02u)dx=1;else if(facing==0x82u)dx=-1;else if(facing==0x01u)dy=1;else dy=-1;
    const int fx=(int)som_bun_u16(hero+2)+dx*SOM_HUNDRED_AHEAD,
              fy=(int)som_bun_u16(hero+4)+dy*SOM_HUNDRED_AHEAD;
    for(unsigned slot=0;slot<3u;slot++){
        if((int)slot==familiar.slot)continue;
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        if(!som_bun_monster_alive(m)||
           !som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),fx,fy,
                         SOM_HUNDRED_REACH,SOM_HUNDRED_REACH))continue;
        const unsigned damage=3u+disciplines.level[SOM_DISC_MARTIAL]/2u;
        const unsigned pending=m[0x1F1]+damage;
        m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
        som_monster_hit((unsigned)slot);
    }
}
/* L2+X (samurai): Issen, the dash-cut. */
static int som_issen_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||som_actor_class()!=SOM_DISC_BUSHIDO||evade_active)return 0;
    if(frame_number<issen_ready){
        som_overlay_say(&overlay,"^Issen|not ready",SOM_MESSAGE_FRAMES/3u);return 0;
    }
    if(!som_jutsu_free(ram))return 0;
    uint8_t *hero=SOM_ACT(ram);
    const unsigned facing=hero[0x010];
    int dx=0,dy=0;
    if(facing==0x02u)dx=1;else if(facing==0x82u)dx=-1;else if(facing==0x01u)dy=1;else dy=-1;
    hop_dx=dx*SOM_ISSEN_SPEED;hop_dy=dy*SOM_ISSEN_SPEED;hop_frames_left=SOM_ISSEN_FRAMES;
    evade_frames=SOM_ISSEN_FRAMES+SOM_DODGE_GRACE;cartwheel_native=0;cartwheel_fallback=0;
    hero[0x006]=hero[0x007]=0;
    evade_hp=som_word(hero+0x182);
    evade_active=1;evade_started=frame_number;evade_xp_given=0;
    issen_active=1;issen_hit=0;issen_ready=frame_number+SOM_ISSEN_COOLDOWN;
    som_overlay_say(&overlay,"^Issen!",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] ISSEN dash-cut toward %d,%d\n",dx,dy);
    return 1;
}
/* Untouchable without the Barrel status (0x0400 is what item 10, the
 * Barrel, toggles: it shows the hero as a barrel). Before and after every
 * emulated frame of the dodge the hit mask E059 (bit per attacking monster)
 * and the pending damage E1F1/E1F2 are cleared before the combat tick can
 * apply them (som-decomp hit-reactions.md 1-2, rom-combat.md 4.1), and any
 * HP lost anyway is put back. */
static void som_evade_shield(uint8_t *ram){
    uint8_t *hero=SOM_ACT(ram);
    hero[0x059]=0;hero[0x1F1]=hero[0x1F2]=0;
    const unsigned hp=som_word(hero+0x182);
    if(hp>evade_hp)evade_hp=hp;                       /* healed meanwhile */
    else if(hp<evade_hp&&hp){
        hero[0x182]=(uint8_t)evade_hp;hero[0x183]=(uint8_t)(evade_hp>>8);
        fprintf(stderr,"[som-ai] EVADE blocked %u damage\n",evade_hp-hp);
    }
}
/* After each frame: shield, and end the dodge by frame count (the move
 * plus SOM_DODGE_GRACE). */
static void som_evade_tick(void){
    if(!evade_active||!backend_retro_get_memory_data)return;
    uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return;
    const int field=SOM_ACT(ram)[0x000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&
                    ram[0xD0]==0&&ram[0x7D]!=1;
    if(field){
        som_evade_shield(ram);
        if(frame_number-evade_started<evade_frames)return;
    }
    som_evade_blink_end(ram);
    if(native_restore_facing>=0){SOM_ACT(ram)[0x010]=(uint8_t)native_restore_facing;native_restore_facing=-1;}
    som_ukemi_end(ram);
    evade_active=0;hop_frames_left=0;cartwheel_native=0;issen_active=0;
}
/* After-images of the dodge, 4 and 8 frames behind, on even frames only
 * (a flicker reads as translucent; the boy's palette has no colour math). */
static void som_trail_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    if(!trail_until||frame_number>trail_until||(frame_number&1u)||!backend_retro_get_memory_data)return;
    const uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)<SOM_BUN_VRAM_SIZE)return;
    const uint8_t *vram=backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
    const uint8_t *hero=ram+0xE000u+0x200u*trail_owner;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    if(render_budget.tier>=2u)return; /* cosmetic afterimages only */
    for(unsigned back=render_budget.tier?4u:8u;back>=4u;back-=4u){
        if(frame_number<back)continue;
        const unsigned slot=(unsigned)((frame_number-back)%SOM_TRAIL_LENGTH);
        if(!trail_frame[slot]||trail_frame[slot]!=frame_number-back)continue;
        const int dx=trail_x[slot]-hx,dy=trail_y[slot]-hy;
        if(dx||dy)som_bun_draw_copy_oam(pixels,width,height,pitch,pixel_format,ram,
                                        oam_shown_valid?oam_shown:ram+0x0800u,vram,trail_owner,dx,dy);
    }
}
/* Charge the game's actual weapon stage through its normal B input. */
static int som_special_start(unsigned which,unsigned stage){
    if(which>1||som_actor_class()>=SOM_DISCIPLINE_COUNT)return 0;
    return som_special_start_weapon(som_disc_weapons[som_actor_class()][which],stage,0);
}
/* The Monk's glove: every power level, whatever the game has it learned
 * (player, 2026-11-20). E19C is the held weapon's learned level; raised
 * while the monk holds the glove, given back otherwise. */
#define SOM_MONK_GLOVE_LEVELS 8u
static int monk_glove_raised=-1;
static unsigned monk_glove_who;           /* whose level is raised */
static void som_monk_glove_restore(uint8_t *ram){
    uint8_t *o=ram+0xE000u+0x200u*monk_glove_who;
    if(monk_glove_raised>=0&&o[0x1E4]==0u&&o[0x19C]==SOM_MONK_GLOVE_LEVELS)
        o[0x19C]=(uint8_t)monk_glove_raised;
    monk_glove_raised=-1;
}
static void som_monk_glove(uint8_t *ram){
    if(!ram)return;
    if(monk_glove_raised>=0&&monk_glove_who!=som_actor)som_monk_glove_restore(ram);
    /* Plain field play only: menus, dialogs and the inn's save (events,
     * 7E:00D0 set) see the learned level, so it is never saved raised. */
    const int monk_glove=som_actor_class()==SOM_DISC_MARTIAL_ARTS&&SOM_ACT(ram)[0x1E4]==0u&&
                         SOM_ACT(ram)[0x000]==1u&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&ram[0xD0]==0u;
    if(monk_glove){
        if(SOM_ACT(ram)[0x19C]<SOM_MONK_GLOVE_LEVELS){
            if(monk_glove_raised<0){monk_glove_raised=SOM_ACT(ram)[0x19C];monk_glove_who=som_actor;}
            SOM_ACT(ram)[0x19C]=SOM_MONK_GLOVE_LEVELS;
        }
    }else if(monk_glove_raised>=0)som_monk_glove_restore(ram);
}
static int som_special_start_weapon(unsigned weapon,unsigned stage,int quiet){
    if(som_actor_locked(som_live_wram()))return 0;
    if(stage<1||stage>SOM_SEALS_MAX||special_stage||bash_stage||
       (ring_ai_enabled&&!special_from_ai)||som_manual_disciplines||
       som_actor_class()>=SOM_DISCIPLINE_COUNT||
       !backend_retro_get_memory_data)return 0;
    uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||SOM_ACT(ram)[0x000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||ram[0x7D]==1||SOM_ACT(ram)[0x1ED]!=0)return 0;
    if(som_actor&&!som_ally_idle(ram,som_actor))return 0;
    const int equipped=som_actor?som_equip_ally_weapon(ram,som_actor,weapon):
        som_equip_weapon(ram,weapon);
    if(equipped!=SOM_EQUIP_OK)return 0;
    som_monk_glove(ram);
    if(!SOM_ACT(ram)[0x19C]||SOM_ACT(ram)[0x19B]!=0){
        fprintf(stderr,"[som-ai] SPECIAL refused: %s needs charge level %u\n",
                som_weapon_types[weapon],stage);
        return 0;
    }
    if(SOM_ACT(ram)[0x19C]<stage&&quiet)stage=SOM_ACT(ram)[0x19C];   /* a chain finisher: the top learned */
    if(SOM_ACT(ram)[0x19C]<stage){                    /* only the levels learned */
        char text[64];
        snprintf(text,sizeof(text),"^%s level %u|not learned: level %u",
                 som_weapon_types[weapon],stage,(unsigned)SOM_ACT(ram)[0x19C]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        stage=SOM_ACT(ram)[0x19C];
    }
    special_stage=stage;special_weapon=weapon;special_started=frame_number;
    special_release_with_button=0;
    som_combo_clear();
    fprintf(stderr,"[som-ai] SPECIAL charging %s level %u\n",
            som_weapon_types[weapon],stage);
    return 1;
}
/* The B string's weapon by class: the monk's glove, the samurai's katana
 * (player, 2026-11-23: "MONK IT TOTALLY BEST ... SAME RECIPE BUT FOR
 * SAMURAI"; sword power attacks follow the glove's rule, E011 = 4 * stage
 * + class, som-decomp weapons-melee.md 4.1). SOM_NO_WEAPON: no string. */
static unsigned som_string_weapon(unsigned cls){
    return cls==SOM_DISC_NINJUTSU&&styles.selected[cls]==SOM_STYLE_HEAVY?4u:
           cls==SOM_DISC_MARTIAL_ARTS?0u:cls==SOM_DISC_BUSHIDO?1u:
           cls==SOM_DISC_ARCHERY?5u:
           som_blade_string(cls)?som_disc_weapons[cls][0]:SOM_NO_WEAPON;
}
/* Martial Arts' B: a Ninja Storm string with Tekken commands (player,
 * 2026-11-23: "somewhere between Naruto Ninja Storm B+B+B+B+B+B and
 * Tekken's ->-> + B"; command moves are free, "the command is the
 * penalty"). The glove's moves are the game's own: the normal swings
 * (E01C = 0x20, E011 = variant 0-3) and the power attacks of levels 1-7,
 * started the way the game's release does it ($C0:B21C, som-decomp
 * glove-attacks.md 3, 4.1: E01C = 0x80, E006 = E007 = 0, E011 = 4 * level +
 * distance class 0 near / 1 mid / 2 far, 2.2), with no charge.
 *
 *   B B B B   four quick strikes (swing variants 1, 0, 3, 2)
 *   B         the level-1 flurry
 *   B         the finisher, by the direction held at the press:
 *             none level 3, toward the enemy 4, away 2, sideways 5
 *   toward, toward + B   level 7      away, toward + B   level 6
 *
 * Directions are taken against the nearest monster (the facing when none):
 * pressing away turns the hero in SoM, so "back" cannot be the facing. A
 * command needs its two D-pad presses within SOM_MONK_CMD_GAP frames and B
 * within SOM_MONK_CMD_GAP of the second; it starts at once from standing or
 * cancels a string move. A B during a move is kept and starts the next one
 * the frame it ends (the game drops presses during a swing).
 * SOM_MONK_CHAIN_RESET frames after a move without a press start the
 * string over. Damage stage E19B (x(2s+4)/4, 5.2): strikes 0, flurry 1,
 * finishers 2, commands 3. */
#define SOM_MONK_CHAIN_RESET 90ul
#define SOM_MONK_CMD_GAP 15ul
#define SOM_MONK_STRIKES 4u
enum{SOM_MONK_TOWARD=1,SOM_MONK_AWAY=2,SOM_MONK_SIDE=3};
static const uint8_t som_monk_strike_variant[SOM_MONK_STRIKES]={1,0,3,2};
static unsigned monk_chain_step,monk_chain_who;
static int monk_chain_active,monk_chain_queued,monk_chain_queued_cmd;
static unsigned long monk_chain_end;
static unsigned monk_dir_last,monk_dir_prev;       /* SOM_MONK_* of the last D-pad presses */
static unsigned long monk_dir_last_at,monk_dir_prev_at;
/* The nearest monster's direction from the hero as a unit step on its
 * larger axis (the facing when no monster is near), and the near / mid /
 * far class the game uses for the variant. */
static unsigned som_monk_enemy(const uint8_t *ram,const uint8_t *o,int *ex,int *ey){
    const int hx=(int)som_word(o+2),hy=(int)som_word(o+4);
    const unsigned who=(unsigned)(o-(ram+0xE000u))/0x200u;
    const uint8_t *locked=som_combo_locked_enemy(ram,who);
    const SomDirectionMode mode=som_direction_mode(ram,who);
    if(locked&&!som_lock_inside((int)som_word(locked+2)-hx,(int)som_word(locked+4)-hy,som_lock_reach(o)))
        locked=NULL;          /* out of reach: an AI takes the nearest; a player keeps the facing */
    if(locked){
        const int dx=(int)som_word(locked+2)-hx,dy=(int)som_word(locked+4)-hy;
        const unsigned cx=abs(dx)<26?1u:abs(dx)<42?2u:3u;
        const unsigned cy=abs(dy)<24?1u:abs(dy)<40?2u:3u;
        if(abs(dx)>=abs(dy)){*ex=dx>=0?1:-1;*ey=0;}
        else{*ex=0;*ey=dy>=0?1:-1;}
        return (cx>cy?cx:cy)-1u;
    }
    unsigned best=3u;long best_d=-1;
    const unsigned f=o[0x010];
    *ex=f==0x02u?1:f==0x82u?-1:0;*ey=*ex?0:(f==0x01u?1:-1);
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if(!som_bun_monster_alive(m)||!som_word(m+0x182)||(int)k==familiar.slot||
           ((m[0x0B]^o[0x0B])&0x80u))continue;
        const SomCombatPair pair=som_combat_pair(&combat_perception,ram,who,k);
        const int dx=pair.dx,dy=pair.dy;
        if(pair.range_class<best)best=pair.range_class;
        const long d=pair.manhattan;
        if(mode==SOM_DIRECTION_AUTONOMOUS&&d<=160&&(best_d<0||d<best_d)){
            best_d=d;
            if(abs(dx)>=abs(dy)){*ex=dx>=0?1:-1;*ey=0;}else{*ex=0;*ey=dy>=0?1:-1;}
        }
    }
    return best-1u;          /* the range class (animation variant) only: never the direction */
}
/* "Toward" is fixed at the first D-pad press of a run of presses (the
 * nearest enemy, else the facing as it was then): pressing away turns the
 * hero, so with no enemy near the second "away" read as "toward" (headless
 * 2026-11-23). SOM_MONK_REF_FRAMES after the last press it is taken anew. */
#define SOM_MONK_REF_FRAMES 45ul
static int monk_ref_x,monk_ref_y;
static unsigned long monk_ref_at;
static void som_monk_ref(const uint8_t *ram,const uint8_t *o,int *ex,int *ey){
    if(monk_ref_at&&frame_number-monk_ref_at<=SOM_MONK_REF_FRAMES){*ex=monk_ref_x;*ey=monk_ref_y;return;}
    (void)som_monk_enemy(ram,o,ex,ey);
}
static unsigned som_monk_dir_of(const uint8_t *ram,const uint8_t *o,uint16_t dirs){
    const int x=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
    const int y=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
    if(!x&&!y)return 0;
    int ex,ey;som_monk_ref(ram,o,&ex,&ey);
    const int along=x*ex+y*ey;
    return along>0?SOM_MONK_TOWARD:along<0?SOM_MONK_AWAY:SOM_MONK_SIDE;
}
/* Each poll: remember the D-pad presses (for the commands). */
static void som_monk_chain_dirs(const uint8_t *ram,unsigned who,uint16_t pressed_dirs){
    if(!ram||!pressed_dirs)return;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    if(!monk_ref_at||frame_number-monk_ref_at>SOM_MONK_REF_FRAMES)
        (void)som_monk_enemy(ram,o,&monk_ref_x,&monk_ref_y);
    monk_ref_at=frame_number;
    const unsigned d=som_monk_dir_of(ram,o,pressed_dirs);
    if(!d)return;
    monk_dir_prev=monk_dir_last;monk_dir_prev_at=monk_dir_last_at;
    monk_dir_last=d;monk_dir_last_at=frame_number;
}
/* The command the last two D-pad presses make with a B now: 7 toward,
 * toward; 6 away, toward; 9 away, away (the archer's); 0 none. */
#define SOM_CMD_AWAY_AWAY 9u
static unsigned som_monk_command(void){
    if(!monk_dir_last||!monk_dir_prev||frame_number-monk_dir_last_at>SOM_MONK_CMD_GAP||
       monk_dir_last_at-monk_dir_prev_at>SOM_MONK_CMD_GAP)return 0;
    if(monk_dir_last==SOM_MONK_AWAY)return monk_dir_prev==SOM_MONK_AWAY?SOM_CMD_AWAY_AWAY:0u;
    if(monk_dir_last!=SOM_MONK_TOWARD)return 0;
    return monk_dir_prev==SOM_MONK_TOWARD?7u:monk_dir_prev==SOM_MONK_AWAY?6u:0u;
}
/* ---- The Mentalist's string (src/som_mentalist.h) ---- */
#define SOM_PSI_PRESS_FRAMES 20ul         /* the swing starts this soon after the press */
#define SOM_PSI_FINISHER_COST 10u
#define SOM_PSI_COMMAND_COST 15u
static SomEnergy *som_member_energy(unsigned who){
    return who&&who<SOM_PARTY_MEMBERS?&ally_tech[who-1u].en:&energy;
}
static int som_psi_pay(unsigned who,const uint8_t *ram,unsigned cost,const char *what){
    if(energy_free)return 1;
    SomEnergy *e=som_member_energy(who);
    if(!som_energy_can(e,SOM_DISC_PSIONICS,cost,0u)){
        if(who==som_pad1_member_in(ram)){
            char text[48];snprintf(text,sizeof(text),"^Not enough Psi|%s",what);
            som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
        }
        return 0;
    }
    som_energy_take(e,SOM_DISC_PSIONICS,cost,0u);
    return 1;
}
/* Anchor only rewinds position, never HP, MP, inventory or enemy state. */
static int som_psi_anchor_use(uint8_t *ram,unsigned who){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||
       som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)<5u||!som_ally_idle(ram,who))return 0;
    uint8_t *o=ram+0xE000u+0x200u*who;
    SomPsiAnchor *a=&psi_anchor[who];
    const unsigned map=som_word(ram+0xDC),place=som_hero_place(o);
    const int x=som_word(o+2),y=som_word(o+4);
    if(a->until&&frame_number<a->until&&a->map==map&&a->place==place){
        if(!som_bun_spot_open(ram,a->x,a->y,place)||
           !som_bun_path_open(ram,x,y,a->x,a->y,place))return 0;
        som_bun_boom(bunshin_booms,x,y,1,frame_number);
        som_put_word(o+2,(uint16_t)a->x);som_put_word(o+4,(uint16_t)a->y);
        o[6]=o[7]=o[8]=0;
        som_bun_boom(bunshin_booms,a->x,a->y,1,frame_number);
        a->until=0;a->ready=frame_number+300ul;
        som_overlay_say(&overlay,"^Temporal Anchor|Recalled",SOM_MESSAGE_FRAMES/3u);return 1;
    }
    if(frame_number<a->ready||!som_bun_spot_open(ram,x,y,place)||
       !som_psi_pay(who,ram,12u,"Temporal Anchor"))return 0;
    *a=(SomPsiAnchor){frame_number+240ul,0,map,place,x,y};
    som_overlay_say(&overlay,"^Temporal Anchor|4 seconds to recall",SOM_MESSAGE_FRAMES/2u);return 1;
}
/* A short-lived gravity well. Bosses resist displacement. Each target
 * walks toward a distinct point around the focus, never through walls. */
static int som_psi_horizon(uint8_t *ram,unsigned who){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||
       som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)<15u||!som_ally_idle(ram,who))return 0;
    SomPsiHorizon *h=&psi_horizon[who];
    if(h->until||frame_number<h->ready)return 0;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    const uint8_t *target=som_combo_locked_enemy(ram,who);
    int x=som_word(o+2),y=som_word(o+4);
    if(target&&abs((int)som_word(target+2)-x)+abs((int)som_word(target+4)-y)<=96){
        x=som_word(target+2);y=som_word(target+4);
    }else switch(o[0x10]){case 0:y-=32;break;case 1:y+=32;break;case 2:x+=32;break;default:x-=32;break;}
    const unsigned place=som_hero_place(o);
    if(!som_bun_spot_open(ram,x,y,place))return 0;
    unsigned mask=0,ids[3]={0};
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           m[0x180]>=SOM_MIND_BOSS||((m[0x0B]^place)&0x80u)||
           abs((int)som_word(m+2)-x)+abs((int)som_word(m+4)-y)>80)continue;
        mask|=1u<<k;ids[k]=m[0x180];
    }
    if(!mask||!som_psi_pay(who,ram,18u,"Event Horizon"))return 0;
    *h=(SomPsiHorizon){frame_number+60ul,frame_number+360ul,som_word(ram+0xDC),mask,{ids[0],ids[1],ids[2]},place,x,y};
    som_bun_boom(bunshin_booms,x,y,2,frame_number);
    som_overlay_say(&overlay,"^Event Horizon",SOM_MESSAGE_FRAMES/2u);return 1;
}
static void som_psi_horizon_tick(uint8_t *ram,unsigned who){
    SomPsiHorizon *h=&psi_horizon[who];
    if(!h->until)return;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    if(frame_number>=h->until||h->map!=som_word(ram+0xDC)||!som_word(o+0x182)||
       som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS){h->until=0;return;}
    if(frame_number%3u!=who)return;
    static const int dx[3]={-14,14,0},dy[3]={0,0,14};
    for(unsigned k=0;k<3u;k++)if(h->mask&(1u<<k)){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||m[0x180]!=h->id[k]||
           ((m[0x0B]^h->place)&0x80u)){h->mask&=~(1u<<k);continue;}
        if(m[0x1C]||m[0x60])continue;
        const int x=som_word(m+2),y=som_word(m+4),tx=h->x+dx[k],ty=h->y+dy[k];
        const int nx=x+(tx>x?1:tx<x?-1:0),ny=y+(ty>y?1:ty<y?-1:0);
        if(som_bun_spot_open(ram,nx,ny,m[0x0B])){
            som_put_word(m+2,(uint16_t)nx);som_put_word(m+4,(uint16_t)ny);
        }
    }
}
/* Fracture consumes only the caster's own time layers. Other Mentalists
 * and world bullet time remain intact. Damage is bounded per target. */
static int som_psi_fracture(uint8_t *ram,unsigned who){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||
       som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)<20u||!som_ally_idle(ram,who)||
       frame_number<psi_fracture_ready[who])return 0;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    unsigned mask=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           ((m[0x0B]^o[0x0B])&0x80u)||temporal.slot[k].id!=m[0x180]||
           !temporal.layer[k][who].frames||
           som_combat_pair(&combat_perception,ram,who,k).manhattan>112)continue;
        mask|=1u<<k;
    }
    if(!mask||!som_psi_pay(who,ram,20u,"Time Fracture"))return 0;
    for(unsigned k=0;k<3u;k++)if(mask&(1u<<k)){
        uint8_t *m=ram+0xE600u+0x200u*k;
        SomTimeLayer layer=temporal.layer[k][who];
        unsigned damage=12u+disciplines.level[SOM_DISC_PSIONICS]+(100u-layer.speed)/4u+
            (layer.frames>180u?180u:layer.frames)/12u;
        if(m[0x180]>=SOM_MIND_BOSS)damage/=2u;
        som_queue_damage(m,damage);
        som_time_clear_owner(&temporal,k,who,layer.speed);
        psi_fracture_fx[who][k]=(SomPsiTrace){frame_number?frame_number:1ul,som_word(ram+0xDC),m[0x0B],som_word(m+2),som_word(m+4)};
        monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
        som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),2,frame_number);
    }
    psi_fracture_ready[who]=frame_number+360ul;
    som_overlay_say(&overlay,"^Time Fracture",SOM_MESSAGE_FRAMES/2u);return 1;
}
static int som_psi_borrow(uint8_t *ram,unsigned who){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||
       som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)<18u||!som_ally_idle(ram,who)||
       frame_number<psi_borrow_ready[who]||!som_psi_pay(who,ram,15u,"Borrowed Time"))return 0;
    psi_borrow_until[who]=frame_number+180ul;psi_borrow_ready[who]=frame_number+600ul;
    som_overlay_say(&overlay,"^Borrowed Time",SOM_MESSAGE_FRAMES/2u);return 1;
}
static void som_psi_recovery_tick(uint8_t *ram,unsigned who){
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||!som_word(o+0x182)){
        psi_borrow_until[who]=0;return;
    }
    if(psi_borrow_until[who]&&frame_number<psi_borrow_until[who]){
        if(frame_number%4u==0){
            SomPsiTrace *t=&psi_traces[who][(frame_number/4u)%4u];
            *t=(SomPsiTrace){frame_number?frame_number:1ul,som_word(ram+0xDC),o[0x0B],som_word(o+2),som_word(o+4)-o[0x45]-10};
        }
        if(!o[0x1C]&&!o[0x60]&&o[0x1ED]&&frame_number%2u==0)o[0x1ED]--;
    }else psi_borrow_until[who]=0;
    /* Precognition reacts to a nearby enemy's attack wind-up, not damage
     * after the fact. It arms the existing one-hit psychic Mirror. */
    if(som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)<16u||
       frame_number<psi_precog_ready[who]||psi_mirror_until[who]||
       frame_number%6u!=who*2u||som_status_locked(o))return;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           ((m[0x0B]^o[0x0B])&0x80u)||!(m[0x1C]&0xA0u)||
           som_combat_pair(&combat_perception,ram,who,k).manhattan>40)continue;
        if(som_psi_pay(who,ram,8u,"Precognition")){
            psi_mirror_until[who]=frame_number+45ul;psi_precog_ready[who]=frame_number+300ul;
            som_overlay_say(&overlay,"^Precognition",SOM_MESSAGE_FRAMES/4u);
        }
        break;
    }
}
static int som_mind_open(const uint8_t *ram,int x,int y,int tx,int ty,unsigned place){
    const SomMoveSweep sweep=som_move_sweep(ram,x,y,tx,ty,place);
    return sweep.boundary==SOM_MOVE_CLEAR&&
           som_environment_step(ram,x,y,sweep.x,sweep.y,place);
}
static unsigned som_psi_damage(void){
    return 8u+disciplines.level[SOM_DISC_PSIONICS];
}
/* What hero `who`'s petal plants: the string's next step, the finisher by
 * the D-pad held at pad 1's press, or a command. */
static unsigned som_psi_move(uint8_t *ram,unsigned who){
    const uint8_t *o=ram+0xE000u+0x200u*who;
    const int pad=psi_press_at[who]&&frame_number-psi_press_at[who]<=SOM_PSI_PRESS_FRAMES;
    if(pad&&(psi_press_cmd[who]==7u||psi_press_cmd[who]==6u)){
        const unsigned move=psi_press_cmd[who]==7u?SOM_MIND_HOLD_MOVE:SOM_MIND_BETRAY_MOVE;
        psi_press_cmd[who]=0;
        if(som_psi_pay(who,ram,SOM_PSI_COMMAND_COST,som_mind_move_names[move])){
            mind_state.step[who]=0;return move;
        }
    }
    const unsigned step=som_mind_next_step(&mind_state,who,frame_number,SOM_MONK_CHAIN_RESET);
    if(step<=3u)return SOM_MIND_WHISPER;
    if(step==4u)return SOM_MIND_MISDIRECT;
    const unsigned d=pad?som_monk_dir_of(ram,o,psi_press_dirs[who]):
        som_companion_ai_owned(ram,who)?(som_word(o+0x182)*2u<som_word(o+0x184)?SOM_MONK_AWAY:SOM_MONK_TOWARD):0u;
    const unsigned move=d==SOM_MONK_TOWARD?SOM_MIND_PANIC_MOVE:d==SOM_MONK_AWAY?SOM_MIND_MIRROR:
        d==SOM_MONK_SIDE?SOM_MIND_SWAP:SOM_MIND_SLEEP;
    if(!som_psi_pay(who,ram,SOM_PSI_FINISHER_COST,som_mind_move_names[move]))return SOM_MIND_WHISPER;
    if(move==SOM_MIND_MIRROR)psi_mirror_until[who]=frame_number+SOM_MIND_MIRROR_FRAMES;
    return move;
}
/* The petal's move on the monster it landed on. */
static void som_psi_land(uint8_t *ram,const SomBolt *b,unsigned slot){
    if(!b->move||b->move>SOM_MIND_BETRAY_MOVE||slot>2u)return;
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const unsigned who=b->who%SOM_PARTY_MEMBERS;
    const int mx=(int)som_word(m+2),my=(int)som_word(m+4);
    const char *said=NULL;
    int ok=0;
    som_mind_sync(&mind_state,ram,slot);
    switch(b->move){
    case SOM_MIND_WHISPER:
        if(m[0x180]<SOM_MIND_BOSS){som_mind_mark(&mind_state,ram,slot);ok=1;}
        break;
    case SOM_MIND_MISDIRECT:
        ok=som_mind_betray(&mind_state,ram,slot,1u,som_psi_damage(),frame_number,familiar.slot);
        said=ok?"^Misdirection!|it turns on its own":"^Misdirection|no one to turn on";
        break;
    case SOM_MIND_SLEEP:{
        const unsigned chance=40u+15u*mind_state.marks[slot];
        if(m[0x180]<SOM_MIND_BOSS&&class_roll()<chance){
            sleep_at[slot]=frame_number+8ul;sleep_id[slot]=m[0x180];ok=1;
        }
        mind_state.marks[slot]=0;
        said=ok?"^Sleep Paralysis!":"^Sleep Paralysis|it resists";
        break;}
    case SOM_MIND_PANIC_MOVE:{
        const uint8_t *h=ram+0xE000u+0x200u*who;
        ok=som_mind_panic(&mind_state,ram,slot,(int)som_word(h+2),(int)som_word(h+4),frame_number,familiar.slot);
        said=ok?"^Panic!":NULL;
        break;}
    case SOM_MIND_MIRROR:
        if(m[0x180]<SOM_MIND_BOSS)som_mind_mark(&mind_state,ram,slot);
        ok=1;said="^Mirror|the next blow goes astray";
        break;
    case SOM_MIND_SWAP:
        ok=som_mind_swap(&mind_state,ram,slot,som_psi_damage()+4u*mind_state.marks[slot],
                         frame_number,familiar.slot,som_mind_open)>=0;
        said=ok?"^Swap Minds!":"^Swap Minds|no reachable partner";
        break;
    case SOM_MIND_HOLD_MOVE:
        if((int)slot!=familiar.slot&&som_bun_monster_alive(m))
            ok=som_time_apply(&temporal,slot,0u,90u,who,m[0x180],m[0x180]>=SOM_MIND_BOSS);
        said=ok?"^Intrusion: Time Stop":"^Time Stop resisted";
        break;
    case SOM_MIND_BETRAY_MOVE:{
        const unsigned marks=mind_state.marks[slot];
        ok=marks&&som_mind_betray(&mind_state,ram,slot,marks,som_psi_damage(),frame_number,familiar.slot);
        if(ok)mind_state.marks[slot]=0;
        said=ok?"^Intrusion: Betray!":marks?"^Betray|no one to turn on":"^Betray|no marks on it";
        break;}
    }
    /* Domino is a single hop, never recursive. Only marked nearby targets. */
    if(ok&&b->move!=SOM_MIND_WHISPER&&som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)>=12u&&
       frame_number>=psi_domino_ready[who]){
        int next=-1,best=65;
        for(unsigned k=0;k<3u;k++){
            uint8_t *e=ram+0xE600u+0x200u*k;
            if(k==slot||(int)k==familiar.slot||!som_bun_monster_alive(e)||!som_word(e+0x182)||
               e[0x180]>=SOM_MIND_BOSS||((e[0x0B]^m[0x0B])&0x80u))continue;
            som_mind_sync(&mind_state,ram,k);
            if(!mind_state.marks[k])continue;
            const int d=abs((int)som_word(e+2)-mx)+abs((int)som_word(e+4)-my);
            if(d<best){best=d;next=(int)k;}
        }
        if(next>=0&&som_psi_pay(who,ram,6u,"Psychic Domino")){
            uint8_t *e=ram+0xE600u+0x200u*(unsigned)next;
            unsigned speed=som_time_speed(&temporal,slot,m[0x180]);
            if(speed<50u)speed=50u;
            if(speed>=100u)speed=75u;
            som_time_apply(&temporal,(unsigned)next,speed,90u,who,e[0x180],0);
            som_queue_damage(e,(b->damage+2u)/3u);
            monster_hit_frame[next]=frame_number;monster_hit_who[next]=who;
            mind_state.marks[next]--;
            psi_domino_ready[who]=frame_number+120ul;
            som_bun_boom(bunshin_booms,som_word(e+2),som_word(e+4),1,frame_number);
            som_overlay_say(&overlay,"^Psychic Domino",SOM_MESSAGE_FRAMES/3u);
        }
    }
    if(ok&&b->move!=SOM_MIND_WHISPER&&som_perk_level(&disciplines,who,SOM_DISC_PSIONICS)>=10u&&
       !psi_echo[who].at&&som_time_speed(&temporal,slot,m[0x180])<100u&&
       som_psi_pay(who,ram,5u,"Chrono Echo")){
        psi_echo[who]=(SomPsiEcho){frame_number+24ul,som_word(ram+0xDC),slot,m[0x180],(b->damage+1u)/2u};
    }
    if(said)som_overlay_say(&overlay,said,SOM_MESSAGE_FRAMES/2u);
    if(ok&&b->move!=SOM_MIND_WHISPER)som_bun_boom(bunshin_booms,mx,my,1,frame_number);
    fprintf(stderr,"[som-ai] MIND %s %s on monster %u%s (marks %u)\n",som_party_names[who],
            som_mind_move_names[b->move],slot,ok?"":" failed",(unsigned)mind_state.marks[slot]);
}
/* Each frame: the bent minds act. */
static void som_psi_frame(uint8_t *ram){
    if(!ram)return;
    static unsigned map=0x10000u;
    if((som_word(ram+0xDC)&0x1FFu)!=map){           /* a new map: new minds */
        map=som_word(ram+0xDC)&0x1FFu;
        memset(mind_state.effect,0,sizeof(mind_state.effect));
        memset(mind_state.marks,0,sizeof(mind_state.marks));
        memset(psi_mirror_until,0,sizeof(psi_mirror_until));
    }
    for(unsigned who=0;who<3u;who++){
        som_psi_horizon_tick(ram,who);
        som_psi_recovery_tick(ram,who);
        SomPsiAnchor *a=&psi_anchor[who];SomPsiEcho *e=&psi_echo[who];
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(!som_word(o+0x182)||som_disc_member_class(&disciplines,who)!=SOM_DISC_PSIONICS||
           (a->until&&a->map!=som_word(ram+0xDC))){memset(a,0,sizeof(*a));memset(e,0,sizeof(*e));continue;}
        if(a->until&&frame_number>=a->until){a->until=0;a->ready=frame_number+300ul;}
        if(!e->at)continue;
        if(e->map!=som_word(ram+0xDC)||e->slot>=3u){e->at=0;continue;}
        uint8_t *m=ram+0xE600u+0x200u*e->slot;
        if((int)e->slot==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||m[0x180]!=e->id){e->at=0;continue;}
        if(frame_number>=e->at){
            som_queue_damage(m,e->damage);
            monster_hit_frame[e->slot]=frame_number;monster_hit_who[e->slot]=who;
            som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),2,frame_number);
            e->at=0;
        }
    }
    unsigned ended=0;
    const unsigned struck=som_mind_tick(&mind_state,ram,frame_number,familiar.slot,som_mind_open,&ended);
    for(unsigned k=0;k<3u;k++){
        if(struck&(1u<<k)){
            const int t=mind_state.target[k];
            if(t>=0&&t<3){
                const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)t;
                som_bun_boom(bunshin_booms,(int)som_word(o+2),(int)som_word(o+4),1,frame_number);
                fprintf(stderr,"[som-ai] MIND monster %u strikes monster %d\n",k,t);
            }
        }
        if(ended&(1u<<k))fprintf(stderr,"[som-ai] MIND monster %u comes to itself\n",k);
    }
    for(unsigned who=0;who<3u;who++)if(frame_number>=psi_mirror_until[who])psi_mirror_until[who]=0;
}
/* Mirror, after each frame for hero `who`: a monster's blow about to land
 * (pending +0x059 / +0x1F1) is taken off him and lands on the attacker's
 * nearest fellow. 1 = it was turned. */
static int som_psi_mirror_hero(uint8_t *ram,unsigned who){
    if(who>=3u||!psi_mirror_until[who]||frame_number>=psi_mirror_until[who])return 0;
    uint8_t *hero=ram+0xE000u+0x200u*who;
    if(!(hero[0x059]||hero[0x1F1]||hero[0x1F2]))return 0;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    const int foe=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X*2,SOM_BUN_HERO_TOUCH_Y*2,familiar.slot);
    if(foe<0)return 0;
    int to=som_mind_partner(ram,(unsigned)foe,familiar.slot);
    if(to<0)to=foe;                                  /* alone: it hits itself */
    uint8_t *t=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)to;
    unsigned damage=hero[0x1F1]?hero[0x1F1]:som_psi_damage();
    damage+=damage/2u;
    som_queue_damage(t,damage);
    hero[0x059]=0;hero[0x1F1]=hero[0x1F2]=0;
    psi_mirror_until[who]=0;
    monster_hit_frame[to]=frame_number;monster_hit_who[to]=who;
    som_bun_boom(bunshin_booms,(int)som_bun_u16(t+2),(int)som_bun_u16(t+4),1,frame_number);
    som_overlay_say(&overlay,"^Mirror!",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] MIND Mirror: monster %d's blow on %s lands on monster %d for %u\n",
            foe,som_party_names[who],to,damage);
    return 1;
}
/* A move starts from the ground: no speed is left, the height +0x45 neither.
 * The jump scripts only add to the height, so a move that cancels a jump
 * would go on from the air and its own jump higher still (player, 2026-11-25:
 * "stuck in air and looks like dissidia"). */
static void som_string_ground(uint8_t *o){o[0x006]=o[0x007]=o[0x008]=0;o[0x045]=0;}
/* Plays one move: a strike (level 0, swing variant) or a power attack. */
/* A finisher starts (string level 3 and up, a combo finisher): the camera
 * director punches in on the foe it is aimed at (the lock, else the
 * nearest within 120 px). */
static void som_cam_finisher_near(uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS)return;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    const uint8_t *m=som_combo_locked_enemy(ram,who);
    if(!perk_in_intercept){
        /* every finisher passes here: the perks' COMBO_FINISHER */
        int slot=-1;long best=-1;
        for(unsigned k=0;k<3u;k++){
            const uint8_t *e=ram+0xE600u+0x200u*k;
            if(!som_bun_monster_alive(e)||(int)k==familiar.slot)continue;
            if(m&&e!=m)continue;
            const long d=labs((long)som_word(e+2)-(long)som_word(o+2))+labs((long)som_word(e+4)-(long)som_word(o+4));
            if(d<=120&&(best<0||d<best)){best=d;slot=(int)k;}
        }
        som_perk_rt_emit(ram,who,slot,SOM_PEV_COMBO_FINISHER,perk_rt_last_drop,0u);
    }
    if(!m){
        long best=-1;
        for(unsigned k=0;k<3u;k++){
            const uint8_t *e=ram+0xE600u+0x200u*k;
            if(!som_bun_monster_alive(e)||(int)k==familiar.slot)continue;
            const long d=labs((long)som_word(e+2)-(long)som_word(o+2))+labs((long)som_word(e+4)-(long)som_word(o+4));
            if(d<=120&&(best<0||d<best)){best=d;m=e;}
        }
    }
    if(m)som_cam_finisher(&camera,m);
}
static void som_monk_play(uint8_t *ram,uint8_t *o,unsigned level,unsigned variant,unsigned stage,
                          const char *what){
    if(level>=3u&&!perk_in_intercept)som_cam_finisher_near(ram,(unsigned)(o-(ram+0xE000u))/0x200u);
    int ex,ey;
    const unsigned cls=som_monk_enemy(ram,o,&ex,&ey);
    const unsigned me=(unsigned)(o-(ram+0xE000u))/0x200u;
    if(som_direction_mode(ram,me)==SOM_DIRECTION_ABSOLUTE)som_direction_apply(ram,me,o);
    else if(som_combo_locked_enemy(ram,me))
        o[0x010]=ex>0?0x02u:ex<0?0x82u:ey>0?0x01u:0x00u;
    o[0x01C]=level?0x80u:0x20u;
    o[0x011]=(uint8_t)(level?4u*level+cls:variant);
    o[0x19B]=(uint8_t)stage;
    som_string_ground(o);o[0x030]=0xFF;
    if(level){
        char text[32];snprintf(text,sizeof(text),"^%s|level %u",what,level);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/4u);
    }
    fprintf(stderr,"[som-ai] MONK %s level %u (animation %u)\n",what,level,(unsigned)o[0x011]);
}
/* Intercept (src/som_intercept.h): every Monk keeps an independent set of
 * incoming attack windows; only the currently controlled member can spend
 * one with X. */
#define SOM_ICPT_GUARD 12ul
static unsigned long icpt_guard_until[3];
static unsigned icpt_guard_hp[3];
static void som_intercept_frame(uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<3u;who++){
        uint8_t *o=ram+0xE000u+0x200u*who;
        SomIntercept *state=&icpt_party[who];
        if(frame_number<icpt_guard_until[who]&&icpt_guard_until[who]-frame_number<=SOM_ICPT_GUARD){
            o[0x059]=0;o[0x1F1]=o[0x1F2]=0;
            if(o[0]==1&&som_word(o+0x182)&&som_word(o+0x182)<icpt_guard_hp[who])
                som_put_word(o+0x182,(uint16_t)icpt_guard_hp[who]);
        }
        if(som_disc_member_class(&disciplines,who)!=SOM_DISC_MARTIAL||
           !som_ally_alive(o)||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){
            memset(state,0,sizeof(*state));
            for(unsigned k=0;k<3u;k++)state->prev[k]=ram[SOM_ICPT_MONSTERS+SOM_ICPT_OBJECT*k+0x1C];
            continue;
        }
        som_icpt_scan(state,ram,o,frame_number,familiar.slot);
        if(som_companion_ai_owned(ram,who)&&!o[0x1C]&&!o[0x60]&&
           frame_number>=state->locked_until&&som_icpt_target_live(state,ram,o,frame_number,familiar.slot)>=0)
            som_intercept_by(ram,who);
    }
}
static int som_intercept_by(uint8_t *ram,unsigned who){
    if(!ram||who>=3u||som_disc_member_class(&disciplines,who)!=SOM_DISC_MARTIAL)return 0;
    SomIntercept *state=&icpt_party[who];
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(o[0]!=1||o[0x060]||(o[0x191]&0x80u)||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    if(frame_number<state->locked_until)return 0;
    const int k=som_icpt_target_live(state,ram,o,frame_number,familiar.slot);
    if(k<0){                                         /* nothing coming: a whiff */
        state->locked_until=frame_number+SOM_ICPT_WHIFF;state->chain=0;
        som_overlay_say(&overlay,"^Too early",SOM_MESSAGE_FRAMES/5u);
        fprintf(stderr,"[som-ai] INTERCEPT whiff: no attack coming\n");
        return 0;
    }
    uint8_t *m=ram+SOM_ICPT_MONSTERS+SOM_ICPT_OBJECT*(unsigned)k;
    const int perfect=frame_number-state->opened[k]>=SOM_ICPT_PERFECT;
    state->chain=state->last_at&&frame_number>=state->last_at&&frame_number-state->last_at<=SOM_ICPT_CHAIN?(state->chain<999u?state->chain+1u:999u):1u;
    state->last_at=frame_number;state->opened[k]=0;
    /* X takes priority over the current B string; discard stale queued moves. */
    if(monk_chain_who==who){
        monk_chain_active=0;monk_chain_queued=0;monk_chain_queued_cmd=0;
        monk_chain_end=frame_number;
    }
    if(who==som_actor)som_combo_clear();
    if(o[0x1E4]!=0u){if(who)(void)som_equip_ally_weapon(ram,who,0u);else (void)som_equip_weapon_direct(ram,0u);}   /* the strike is the glove's */
    int x,y;uint8_t face;
    som_icpt_stand(o,m,&x,&y,&face);
    som_put_word(o+2,(uint16_t)x);som_put_word(o+4,(uint16_t)y);o[0x010]=face;
    /* The hit staggers it: the game turns the pending damage into its hurt
     * state on its next AI step (at most 5 frames), which ends the attack
     * the game's own way (cutting +0x1C by hand left a Rabite that never
     * attacked again, headless 2026-11-27). Until then the Monk is guarded
     * (som_intercept_frame), so the blow cannot land. */
    if(m[0x1ED]<60u)m[0x1ED]=60u;
    icpt_guard_until[who]=frame_number+SOM_ICPT_GUARD;icpt_guard_hp[who]=som_word(o+0x182);
    const unsigned damage=som_icpt_damage(disciplines.level[SOM_DISC_MARTIAL],perfect,state->chain);
    const unsigned pending=m[0x1F1]+damage;
    m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
    monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
    o[0x059]=0;o[0x1F1]=o[0x1F2]=0;
    const SomIcptMove *mv=&som_icpt_moves[state->next%SOM_ICPT_MOVES];
    state->next=(state->next+1u)%SOM_ICPT_MOVES;
    perk_in_intercept=1;som_monk_play(ram,o,mv->level,0u,perfect?3u:2u,mv->name);perk_in_intercept=0;
    o[0x010]=face;
    som_perk_rt_emit(ram,who,k,SOM_PEV_INTERCEPT,damage,0u);
    som_perk_rt_emit(ram,who,k,SOM_PEV_COUNTER,damage,0u);
    char text[48];
    if(state->chain>1u)snprintf(text,sizeof text,"^%s%s|x%u",perfect?"Perfect ":"",mv->name,state->chain);
    else snprintf(text,sizeof text,"^%s%s",perfect?"Perfect ":"",mv->name);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
    som_bun_boom(bunshin_booms,(int)som_word(m+2),(int)som_word(m+4),perfect?2:1,frame_number);
    if(perfect||state->chain==1u)som_cam_counter(&camera,m);
    fprintf(stderr,"[som-ai] INTERCEPT %s monster %d: %s%s, %u damage, streak %u\n",
            som_party_names[who],k,perfect?"perfect ":"",mv->name,damage,state->chain);
    return 1;
}
static int som_intercept_x(uint8_t *ram){return som_intercept_by(ram,som_actor);}
static int som_monk_ready(const uint8_t *ram,const uint8_t *o,unsigned who,int cancel){
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(o[0]!=1||(o[0x1E4]!=som_string_weapon(cls)&&
       !(cls==SOM_DISC_MARTIAL_ARTS&&o[0x1E4]==3u))||
       o[0x061]||o[0x060]||(o[0x191]&0x80u)||
       ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    if(cancel)return monk_chain_active&&monk_chain_who==who&&(o[0x01C]==0x20u||o[0x01C]==0x80u);
    return !o[0x01C]&&(who?som_ally_idle(ram,who):som_field_idle(ram));
}
/* The archer's string (player, 2026-11-23: "archer needs an overhaul";
 * javelin moves in it "would be nice"). The bow has one shot animation for
 * every stage; the stage E19B at the launch (op FB, frame 21) sets how many
 * arrows fly: 0-2 one, 3-5 two, 6-8 three (som-decomp weapons-ranged.md
 * 3.1). The javelin has a script per stage, some with a lunge and a jump
 * (5.2). So a move holds E19B at its projectile stage until the launch,
 * then sets its own damage stage (the game keeps E19B while the volley
 * flies, x(2s+4)/4). The launcher fires nothing while an earlier volley
 * still flies (E061), so a move waits until the last volley will be gone
 * by its launch. Every archer move first turns to the nearest enemy.
 *
 *   B B B      shots (1 arrow)          B   Double Shot (2 arrows)
 *   B          finisher: none Triple Shot (3), toward Javelin Leap (stage 4,
 *              2 javelins), away Retreat Shot (hop back, 2 arrows),
 *              sideways Javelin Step (stage 3, 2 javelins)
 *   toward, toward + B   Javelin Strike (stage 8, 3 javelins)
 *   away, away + B       Falcon Retreat (hop back, 3 arrows)
 *   away, toward + B     Triple Shot */
typedef struct {
    uint8_t weapon,level,arrows,damage,hop,launch,free;   /* frames from the start */
    const char *name;
} SomArcherMove;
enum{SOM_ARC_SHOT,SOM_ARC_DOUBLE,SOM_ARC_TRIPLE,SOM_ARC_LEAP,SOM_ARC_STEP,
     SOM_ARC_RETREAT,SOM_ARC_FALCON,SOM_ARC_STRIKE};
static const SomArcherMove som_archer_moves[]={
    {5,0,0,0,0,21,43,"shot"},
    {5,3,3,1,0,21,55,"Double Shot"},
    {5,6,6,2,0,21,69,"Triple Shot"},
    {7,4,3,2,0,41,82,"Javelin Leap"},
    {7,3,3,1,0,16,56,"Javelin Step"},
    {5,3,3,1,1,21,55,"Retreat Shot"},
    {5,6,6,2,1,21,69,"Falcon Retreat"},
    {7,8,6,3,0,46,100,"Javelin Strike"},
};
#define SOM_ARCHER_SHOTS 3u
#define SOM_ARCHER_LATENCY 5u     /* the first animation step comes 0-4 frames late */
static int archer_hop_move=-1,archer_moving=-1;
static uint16_t monk_chain_held_dirs;      /* defined with som_monk_chain_press */
static unsigned long archer_launch_at,archer_free_at;
static int som_archer_class(unsigned who){
    return som_disc_member_class(&disciplines,who)==SOM_DISC_ARCHERY;
}
/* The hero can take the next move now (the move's launch comes after the
 * last volley is gone). */
static int som_archer_ready(const uint8_t *ram,const uint8_t *o,unsigned who,unsigned move){
    if(o[0]!=1||o[0x01C]||o[0x060]||(o[0x191]&0x80u)||!(o[0x182]|o[0x183])||
       ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    if(o[0x1E4]!=5u&&o[0x1E4]!=7u)return 0;
    if(who&&!som_ally_idle(ram,who)&&o[0x19B]==0)return 0;
    return !o[0x061]||frame_number+som_archer_moves[move].launch>=archer_free_at;
}
static void som_archer_face(const uint8_t *ram,uint8_t *o){
    /* The nearest live enemy; with none in 160 px, "toward" as the command
     * was read (the hero has turned round pressing away). */
    int near=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if(m[0]!=1||m[0x180]>=0x80||(int)k==familiar.slot||(som_word(m+0x190)&0x8000u))continue;
        near|=labs((long)som_word(m+2)-(long)som_word(o+2))+
              labs((long)som_word(m+4)-(long)som_word(o+4))<=160;
    }
    int ex,ey;
    const unsigned who=(unsigned)(o-(ram+0xE000u))/0x200u;
    if(som_direction_mode(ram,who)!=SOM_DIRECTION_AUTONOMOUS){
        /* A player: the requested direction, or the lock (som_monk_enemy
         * gives the locked monster, or the facing when it is out of reach). */
        if(som_direction_mode(ram,who)==SOM_DIRECTION_ABSOLUTE){som_direction_apply(ram,who,o);return;}
        (void)som_monk_enemy(ram,o,&ex,&ey);
        if(ex||ey)o[0x010]=ex>0?0x02u:ex<0?0x82u:ey>0?0x01u:0x00u;
        som_direction_apply(ram,who,o);              /* logs; a lock out of reach keeps the facing */
        return;
    }else if(near||som_combo_locked_enemy(ram,who))
        (void)som_monk_enemy(ram,o,&ex,&ey);else som_monk_ref(ram,o,&ex,&ey);
    o[0x010]=ex>0?0x02u:ex<0?0x82u:ey>0?0x01u:0x00u;
    som_direction_apply(ram,who,o);                  /* logs "autonomous"; changes nothing */
}
/* Starts `move` (after its hop, if it has one). */
static int som_archer_play(uint8_t *ram,unsigned who,unsigned move,int hop_done){
    uint8_t *o=ram+0xE000u+0x200u*who;
    const SomArcherMove *m=&som_archer_moves[move];
    if(m->hop==2u&&!hop_done)som_direction_apply(ram,who,o);    /* toward: where the player pressed */
    if(m->hop&&!hop_done&&who==som_actor){
        int ex,ey;(void)som_monk_enemy(ram,o,&ex,&ey);
        const int keep_x=evade_dir_x,keep_y=evade_dir_y;
        evade_dir_x=-ex;evade_dir_y=-ey;
        const int hopped=som_evade_start_raw(ram);
        evade_dir_x=keep_x;evade_dir_y=keep_y;
        if(hopped){
            archer_hop_move=(int)move;
            fprintf(stderr,"[som-ai] ARCHER %s: hop back\n",m->name);
            return 1;
        }
    }
    if(!som_archer_ready(ram,o,who,move))return 0;
    if(o[0x1E4]!=m->weapon){
        const int r=who?som_equip_ally_weapon(ram,who,m->weapon):som_equip_weapon(ram,m->weapon);
        if(r==SOM_EQUIP_BUSY)return 0;                                     /* wait */
        if(r!=SOM_EQUIP_OK){
            if(m->weapon!=5u)return som_archer_play(ram,who,SOM_ARC_TRIPLE,1);   /* no javelin */
            return 0;
        }
    }
    /* A retreat hop: the held direction was the retreat, the attack keeps its facing. */
    if(!(m->hop==1u&&som_direction_mode(ram,who)==SOM_DIRECTION_ABSOLUTE))som_archer_face(ram,o);
    const unsigned cls=som_monk_enemy(ram,o,&(int){0},&(int){0});
    if(m->level>=3u)som_cam_finisher_near(ram,who);
    o[0x01C]=m->level?0x80u:0x20u;
    o[0x011]=(uint8_t)(m->level?4u*m->level+cls:0u);
    o[0x19B]=m->arrows;
    som_string_ground(o);o[0x030]=0xFF;
    archer_moving=(int)move;
    archer_launch_at=frame_number+m->launch+SOM_ARCHER_LATENCY;
    archer_free_at=frame_number+m->free+SOM_ARCHER_LATENCY;
    if(move!=SOM_ARC_SHOT){
        char text[32];snprintf(text,sizeof(text),"^%s",m->name);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/4u);
    }
    fprintf(stderr,"[som-ai] ARCHER %s (%s stage %u, animation %u) at frame %lu, step %u\n",m->name,
            m->weapon==7u?"javelin":"bow",(unsigned)m->level,(unsigned)o[0x011],frame_number,
            monk_chain_step);
    return 1;
}
/* The archer's next move of the string, or the command `cmd`. */
static int som_archer_start(uint8_t *ram,unsigned who,uint16_t held_dirs,unsigned cmd){
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(frame_number-monk_chain_end>SOM_MONK_CHAIN_RESET||monk_chain_who!=who)monk_chain_step=0;
    unsigned move,next=monk_chain_step+1u;
    if(cmd){
        move=cmd==7u?SOM_ARC_STRIKE:cmd==SOM_CMD_AWAY_AWAY?SOM_ARC_FALCON:SOM_ARC_TRIPLE;
        next=0;
    }else if(monk_chain_step<SOM_ARCHER_SHOTS)move=SOM_ARC_SHOT;
    else if(monk_chain_step==SOM_ARCHER_SHOTS)move=SOM_ARC_DOUBLE;
    else{
        const unsigned d=som_monk_dir_of(ram,o,held_dirs);
        move=d==SOM_MONK_TOWARD?SOM_ARC_LEAP:d==SOM_MONK_AWAY?SOM_ARC_RETREAT:
             d==SOM_MONK_SIDE?SOM_ARC_STEP:SOM_ARC_TRIPLE;
        next=0;
    }
    if(!som_archer_play(ram,who,move,0))return 0;
    monk_chain_step=next;
    if(cmd)monk_dir_last=monk_dir_prev=0;
    monk_chain_who=who;monk_chain_active=1;monk_chain_queued=0;monk_chain_queued_cmd=0;
    som_combo_clear();
    return 1;
}
/* Each frame of an archer move: its hop, its projectile stage, its end. */
static void som_archer_frame(uint8_t *ram){
    uint8_t *o=ram+0xE000u+0x200u*monk_chain_who;
    if(archer_hop_move>=0){
        if(evade_active)return;
        const int move=archer_hop_move;archer_hop_move=-1;
        if(!som_archer_play(ram,monk_chain_who,(unsigned)move,1)){
            monk_chain_active=0;monk_chain_end=frame_number;
        }
        return;
    }
    if(archer_moving>=0){
        const SomArcherMove *m=&som_archer_moves[archer_moving];
        if(frame_number<=archer_launch_at)o[0x19B]=m->arrows;          /* the count, at launch */
        else if(frame_number==archer_launch_at+1u&&o[0x061])o[0x19B]=m->damage;
    }
    if(o[0]==1&&(o[0x01C]==0x80u||o[0x01C]==0x20u)&&ram[0xE4]==1&&ram[0xD0]==0)return;
    if(archer_moving>=0&&o[0x01C]==0&&!o[0x061])o[0x19B]=0;           /* no volley out */
    if(archer_moving>=0)monk_chain_end=frame_number;     /* the move ended now */
    archer_moving=-1;
    if(monk_chain_queued&&som_archer_class(monk_chain_who)){
        if(som_archer_start(ram,monk_chain_who,monk_chain_held_dirs,(unsigned)monk_chain_queued_cmd))
            return;
        if(o[0x061]&&!o[0x01C])return;                                  /* waits for the volley */
    }
    monk_chain_active=0;monk_chain_end=frame_number;
    monk_chain_queued=0;monk_chain_queued_cmd=0;
}
/* The mixed-weapon strings (player, 2026-11-23: "Ninja, Swordman, WeaponFLow
 * and Rogue need this too"): one table per class, each move with its own
 * weapon, played like the monk's (a swing variant, or the power attack of a
 * level) and, for the bow and javelin, like the archer's (stage until the
 * launch, then the damage stage). hop: the class's dodge first, away from
 * (1) or toward (2) the enemy. extra: a sword wave (a painted light bolt),
 * the rogue's Sleep Flower (its MP; the move itself when it cannot be
 * cast), Shunshin or Kawarimi before the cut (their Chakra; the cut alone
 * when it cannot be paid). */
enum{SOM_BX_NONE,SOM_BX_WAVE,SOM_BX_SLEEP,SOM_BX_SHUNSHIN,SOM_BX_KAWARIMI,SOM_BX_CHAIN_PULL};
#define SOM_BLADE_STEPS 5u
#define SOM_HUNTER_CLOSE 40
#define SOM_HUNTER_FAR 52
#define SOM_BLADE_WAIT 60ul          /* a kept press waits this long for a weapon swap */
#define SOM_BLADE_WAVE_FRAME 8ul
#define SOM_SLEEP_FLOWER 0x1Eu
typedef struct {
    uint8_t weapon,level,variant,arrows,damage,hop,extra,launch,free;
    const char *name;
} SomBladeMove;
typedef struct {
    unsigned cls;
    SomBladeMove step[SOM_BLADE_STEPS];
    SomBladeMove finish[4];                  /* none, toward, away, sideways */
    SomBladeMove toward,away;                /* toward, toward + B; away, toward + B */
} SomBladeString;
static const SomBladeString som_blade_strings[]={
    {SOM_DISC_SWORD,
     {{1,0,1,0,0,0,0,0,0,NULL},{1,0,0,0,0,0,0,0,0,NULL},{1,0,3,0,0,0,0,0,0,NULL},
      {1,0,2,0,0,0,0,0,0,NULL},{2,1,0,1,1,0,0,0,0,"Axe Cleave"}},
     {{1,3,0,2,2,0,SOM_BX_WAVE,0,0,"Saber Wave"},{1,4,0,2,2,0,0,0,0,"Thrust"},
      {1,2,0,2,2,1,0,0,0,"Step-Back Cut"},{1,5,0,2,2,0,0,0,0,"Wide Sweep"}},
     {1,7,0,3,3,0,0,0,0,"Bash Cut"},{1,6,0,3,3,0,0,0,0,"Parry Cut"}},
    {SOM_DISC_NINJUTSU,
     {{0,0,1,0,0,0,0,0,0,NULL},{0,0,0,0,0,0,0,0,0,NULL},{1,0,0,0,0,0,0,0,0,NULL},
      {0,0,3,0,0,0,0,0,0,NULL},{0,1,0,1,1,0,0,0,0,"Taijutsu"}},
     {{6,0,0,0,1,0,0,0,0,"Shuriken"},{1,4,0,2,2,0,0,0,0,"Dash Cut"},
      {6,0,0,0,1,1,0,0,0,"Retreat Shuriken"},{1,5,0,2,2,0,0,0,0,"Shadow Spin"}},
     {1,7,0,3,3,0,SOM_BX_SHUNSHIN,0,0,"Shunshin Cut"},
     {0,6,0,3,3,0,SOM_BX_KAWARIMI,0,0,"Kawarimi Fist"}},
    {SOM_DISC_WEAPON_FLOW,
     {{1,0,1,0,0,0,0,0,0,NULL},{2,0,0,0,0,0,0,0,0,NULL},{3,0,0,0,0,0,0,0,0,NULL},
      {4,0,0,0,0,0,0,0,0,NULL},{7,3,0,3,1,0,0,16,56,"Javelin Step"}},
     {{2,3,0,2,2,0,0,0,0,"Axe Breaker"},{7,4,0,3,2,0,0,41,82,"Javelin Leap"},
      {4,2,0,2,2,0,0,0,0,"Whip Guard"},{3,5,0,2,2,0,0,0,0,"Spear Wheel"}},
     {3,7,0,3,3,0,0,0,0,"Spear Charge"},{5,6,0,6,2,0,0,21,69,"Triple Shot"}},
    {SOM_DISC_ROGUE,
     {{1,0,0,0,0,0,0,0,0,NULL},{1,0,1,0,0,0,0,0,0,NULL},{1,0,0,0,0,0,0,0,0,NULL},
      {1,0,2,0,0,0,0,0,0,NULL},{5,3,0,3,1,0,0,21,55,"Quick Shot"}},
     {{1,3,0,2,2,0,SOM_BX_SLEEP,0,0,"Cruel Cut"},{1,4,0,2,2,0,0,0,0,"Backstab"},
      {5,3,0,3,1,1,0,21,55,"Cartwheel Shot"},{1,5,0,2,2,0,0,0,0,"Side Stab"}},
     {1,7,0,3,3,2,0,0,0,"Slip Past"},{5,6,0,6,2,1,0,21,69,"Smoke Hop"}},
    /* The vampire hunter (2026-11-25): the whip from afar, the silver sword
     * up close, the axe to end it. Up close the string starts at the sword. */
    {SOM_DISC_HUNTER,
     {{4,0,0,0,0,0,0,0,0,NULL},{1,0,1,0,0,0,0,0,0,NULL},{1,0,0,0,0,0,0,0,0,NULL},
      {1,0,3,0,0,0,0,0,0,NULL},{2,1,0,1,1,0,0,0,0,"Axe Chop"}},
     {{2,3,0,2,2,0,0,0,0,"Executioner"},{1,4,0,2,2,0,0,0,0,"Silver Thrust"},
      {6,0,0,0,1,1,0,0,0,"Retreat Cross"},{4,5,0,2,2,0,0,0,0,"Whip Sweep"}},
     {1,7,0,3,3,0,0,0,0,"Dark Lunge"},{4,6,0,3,3,0,0,0,0,"Vampire Lash"}},
};
/* Heavy Ninja: native chain weapon throughout, with directional power poses. */
static const SomBladeString som_kusarigama_string={SOM_DISC_NINJUTSU,
    {{4,0,1,0,0,0,0,0,0,NULL},{4,0,0,0,0,0,0,0,0,NULL},
     {4,0,3,0,0,0,0,0,0,NULL},{4,0,2,0,0,0,0,0,0,NULL},
     {4,1,0,1,1,0,0,0,0,"Chain Flurry"}},
    {{4,3,0,2,2,0,0,0,0,"Reaping Chain"},{4,4,0,2,2,0,0,0,0,"Flying Sickle"},
     {4,2,0,2,2,1,0,0,0,"Retreating Chain"},{4,5,0,2,2,0,0,0,0,"Chain Cyclone"}},
    {4,7,0,3,3,0,SOM_BX_CHAIN_PULL,0,0,"Serpent Pull"},{4,6,0,3,3,0,0,0,0,"Reaper Counter"}};
/* Pull only a live, ordinary field enemy along a collision-checked corridor. */
static void som_chain_pull_step(uint8_t *ram,unsigned who){
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(o[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]||ram[0x7D]==1)return;
    const int hx=som_word(o+2),hy=som_word(o+4);
    const uint8_t *locked=som_combo_locked_enemy(ram,who);
    uint8_t *best=NULL;int dist=97;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           ((m[0x0B]^o[0x0B])&0x80u)||m[0x045]||m[0x060])continue;
        if(locked&&m!=locked)continue;
        const SomCombatPair pair=som_combat_pair(&combat_perception,ram,who,k);
        const int dx=pair.dx,dy=pair.dy,d=pair.manhattan;
        if(d>=dist||d<=20)continue;
        if(!locked&&((o[0x010]==0x02u&&dx<=0)||(o[0x010]==0x82u&&dx>=0)||
           (o[0x010]==0x01u&&dy<=0)||(o[0x010]==0x00u&&dy>=0)))continue;
        best=m;dist=d;
    }
    if(!best)return;
    const int x=som_word(best+2),y=som_word(best+4);
    const int dx=hx-x,dy=hy-y;
    const int n=dist-20<6?dist-20:6;
    const int nx=x+dx*n/dist,ny=y+dy*n/dist;
    const unsigned place=som_hero_place(o);
    if(som_bun_path_open(ram,x,y,nx,ny,place)&&som_bun_path_open(ram,nx,ny,hx,hy,place)){
        som_put_word(best+2,(uint16_t)nx);som_put_word(best+4,(uint16_t)ny);
    }
}
static int som_kusarigama_style(unsigned cls){
    return cls==SOM_DISC_NINJUTSU&&styles.selected[cls]==SOM_STYLE_HEAVY;
}
static const SomBladeMove *blade_move,*blade_hop_move;
static unsigned long blade_launch_at,blade_free_at,blade_started,blade_wait_at;
static int som_finisher_now(void){return blade_move&&blade_move->level>=3u;}
static const SomBladeString *som_blade_of(unsigned cls){
    if(som_kusarigama_style(cls))return &som_kusarigama_string;
    for(unsigned i=0;i<sizeof(som_blade_strings)/sizeof(som_blade_strings[0]);i++)
        if(som_blade_strings[i].cls==cls)return &som_blade_strings[i];
    return NULL;
}
static int som_blade_string(unsigned cls){return som_blade_of(cls)!=NULL;}
/* A B style on another weapon (the ninja's Kusarigama) keeps its own B. */
static int som_string_off(unsigned cls){
    if(!som_blade_string(cls))return 0;
    const SomWeaponStyle *st=som_style_of(&styles,cls,NULL);
    return !som_kusarigama_style(cls)&&st&&st->weapon!=som_disc_weapons[cls][0];
}
/* 1 started, 0 not now (try again), -1 never. */
static int som_blade_play(uint8_t *ram,unsigned who,const SomBladeMove *m,int cancel,int hop_done){
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(o[0]!=1||o[0x060]||(o[0x191]&0x80u)||!(o[0x182]|o[0x183])||
       ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return -1;
    const int cancelled=cancel&&o[0x01C]&&monk_chain_active&&monk_chain_who==who&&
        o[0x1E4]==m->weapon&&!m->hop&&!m->extra&&!o[0x061];
    if(!cancelled&&(o[0x01C]||(who?!som_ally_idle(ram,who):!som_field_idle(ram))))return 0;
    if(o[0x061]&&(!m->launch||frame_number+m->launch<blade_free_at))return 0;
    if(m->hop==2u&&!hop_done)som_direction_apply(ram,who,o);    /* toward: where the player pressed */
    if(m->hop&&!hop_done&&who==som_actor){
        int ex,ey;(void)som_monk_enemy(ram,o,&ex,&ey);
        const int keep_x=evade_dir_x,keep_y=evade_dir_y,sign=m->hop==1u?-1:1;
        evade_dir_x=sign*ex;evade_dir_y=sign*ey;
        evade_hop_back=sign<0;
        const int hopped=som_evade_start_raw(ram);
        evade_hop_back=0;
        evade_dir_x=keep_x;evade_dir_y=keep_y;
        if(hopped){blade_hop_move=m;blade_wait_at=frame_number;return 1;}
    }
    unsigned extra=m->extra;
    if(extra==SOM_BX_SLEEP&&som_cast_spell_by(ram,who,SOM_SLEEP_FLOWER)){
        blade_move=m;blade_started=frame_number;blade_launch_at=0;return 1;
    }
    if(o[0x1E4]!=m->weapon){
        const int r=who?som_equip_ally_weapon(ram,who,m->weapon):som_equip_weapon(ram,m->weapon);
        if(r==SOM_EQUIP_BUSY)return 0;
        if(r!=SOM_EQUIP_OK)return -1;
    }
    if(extra==SOM_BX_SHUNSHIN&&who==som_actor)(void)som_shunshin_start(ram);
    if(extra==SOM_BX_KAWARIMI&&who==som_actor)(void)som_kawarimi_arm(ram);
    /* A retreat hop: the held direction was the retreat, the attack keeps its facing. */
    if(!(m->hop==1u&&som_direction_mode(ram,who)==SOM_DIRECTION_ABSOLUTE))som_archer_face(ram,o);
    const unsigned cls=som_monk_enemy(ram,o,&(int){0},&(int){0});
    if(m->level>=3u)som_cam_finisher_near(ram,who);
    o[0x01C]=m->level?0x80u:0x20u;
    o[0x011]=(uint8_t)(m->level?4u*m->level+cls:m->variant);
    o[0x19B]=m->arrows;
    som_string_ground(o);o[0x030]=0xFF;
    blade_move=m;blade_started=frame_number;
    blade_launch_at=m->launch?frame_number+m->launch+SOM_ARCHER_LATENCY:0;
    blade_free_at=m->launch?frame_number+m->free+SOM_ARCHER_LATENCY:0;
    if(m->name){
        char text[32];snprintf(text,sizeof(text),"^%s",m->name);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/4u);
    }
    fprintf(stderr,"[som-ai] STRING %s: %s (weapon %u level %u, animation %u)\n",
            som_discipline_names[som_disc_member_class(&disciplines,who)],m->name?m->name:"strike",
            (unsigned)m->weapon,(unsigned)m->level,(unsigned)o[0x011]);
    return 1;
}
static int som_blade_start(uint8_t *ram,unsigned who,uint16_t held_dirs,unsigned cmd){
    const SomBladeString *str=som_blade_of(som_disc_member_class(&disciplines,who));
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(!str)return 0;
    if(cmd==SOM_CMD_AWAY_AWAY)cmd=0;
    if(frame_number-monk_chain_end>SOM_MONK_CHAIN_RESET||monk_chain_who!=who)monk_chain_step=0;
    int whip=0;                        /* nobody near enough for sword or axe */
    if(str->cls==SOM_DISC_HUNTER&&!cmd){
        long near=-1;
        for(unsigned k=0;k<3u;k++){
            const uint8_t *e=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
            if((int)k==familiar.slot||!som_bun_monster_alive(e))continue;
            const long d=labs((long)som_word(e+2)-(long)som_word(o+2))+labs((long)som_word(e+4)-(long)som_word(o+4));
            if(near<0||d<near)near=d;
        }
        /* B chooses reach on every strike, not just the opening combo step.
         * With no enemy, keep the selected close-range blade. */
        whip=near>SOM_HUNTER_CLOSE;
        if(!whip&&(!monk_chain_step||monk_chain_step>=4u))monk_chain_step=1u;
    }
    const SomBladeMove *m;unsigned next=monk_chain_step+1u;
    if(cmd){m=cmd==7u?&str->toward:&str->away;next=0;}
    else if(whip){m=&str->step[0];next=1u;}
    else if(monk_chain_step<SOM_BLADE_STEPS)m=&str->step[monk_chain_step];
    else{m=&str->finish[som_monk_dir_of(ram,o,held_dirs)];next=0;}
    if(!monk_chain_active)blade_move=blade_hop_move=NULL;      /* none left from another class */
    int r=som_blade_play(ram,who,m,cmd!=0u,0);
    if(r<0&&o[0x1E4]!=m->weapon&&(o[0x1E4]<5u)){
        /* The weapon is not to be had: the same swing with the one in hand. */
        static SomBladeMove helds[2];
        SomBladeMove *const heldp=&helds[p2_context?1:0];
#define held (*heldp)
        held=*m;held.weapon=o[0x1E4];
        if(held.launch){held.launch=held.free=0;held.arrows=held.damage;}
        held.hop=held.extra=0;
        r=som_blade_play(ram,who,&held,0,1);
#undef held
    }
    if(r<=0)return 0;
    monk_chain_step=next;
    if(cmd)monk_dir_last=monk_dir_prev=0;
    monk_chain_who=who;monk_chain_active=1;monk_chain_queued=0;monk_chain_queued_cmd=0;
    som_combo_clear();
    return 1;
}
static void som_blade_frame(uint8_t *ram){
    uint8_t *o=ram+0xE000u+0x200u*monk_chain_who;
    if(blade_hop_move){
        if(evade_active)return;
        const SomBladeMove *m=blade_hop_move;blade_hop_move=NULL;
        const int r=som_blade_play(ram,monk_chain_who,m,0,1);
        if(r==0&&frame_number-blade_wait_at<=SOM_BLADE_WAIT){blade_hop_move=m;return;}
        if(r<=0){monk_chain_active=0;monk_chain_end=frame_number;}
        return;
    }
    if(blade_move){
        if(blade_move->extra==SOM_BX_CHAIN_PULL&&frame_number>=blade_started+8ul&&
           frame_number<blade_started+24ul&&(o[0x01C]==0x80u||o[0x01C]==0x20u))
            som_chain_pull_step(ram,monk_chain_who);
        if(blade_launch_at){
            if(frame_number<=blade_launch_at)o[0x19B]=blade_move->arrows;
            else if(frame_number==blade_launch_at+1u&&o[0x061])o[0x19B]=blade_move->damage;
        }else if(blade_move->extra==SOM_BX_WAVE&&frame_number==blade_started+SOM_BLADE_WAVE_FRAME)
            (void)som_bolt_fire(mage_bolts,monk_chain_who,7u,(int)som_word(o+2),(int)som_word(o+4),
                                o[0x010],som_mage_bolt_damage(o,som_disc_member_class(&disciplines,monk_chain_who)),
                                som_word(ram+0xDC)&0x1FFu,frame_number);
    }
    if(o[0]==1&&(o[0x01C]==0x80u||o[0x01C]==0x20u)&&ram[0xE4]==1&&ram[0xD0]==0)return;
    if(blade_move){
        if(!o[0x01C]&&!o[0x061])o[0x19B]=0;
        monk_chain_end=blade_wait_at=frame_number;blade_move=NULL;
    }
    if(monk_chain_queued&&som_blade_string(som_disc_member_class(&disciplines,monk_chain_who))){
        if(som_blade_start(ram,monk_chain_who,monk_chain_held_dirs,(unsigned)monk_chain_queued_cmd))return;
        /* The arrow still flies or the swap must wait: the press is kept. */
        if(o[0]==1&&!(o[0x191]&0x80u)&&ram[0xE4]==1&&ram[0xD0]==0&&
           (!o[0x01C]||o[0x01C]==0x20u||o[0x01C]==0x80u)&&frame_number-blade_wait_at<=SOM_BLADE_WAIT)return;
    }
    if(!o[0x01C]&&!o[0x061])o[0x19B]=0;
    monk_chain_active=0;monk_chain_end=frame_number;
    monk_chain_queued=0;monk_chain_queued_cmd=0;
}
/* The next move of the string, or the command `cmd` (6 / 7). */
static int som_monk_chain_start(uint8_t *ram,unsigned who,uint16_t held_dirs,unsigned cmd){
    if(!ram||som_status_locked(ram+0xE000u+0x200u*who))return 0;
    if(som_archer_class(who))return som_archer_start(ram,who,held_dirs,cmd);
    if(som_blade_string(som_disc_member_class(&disciplines,who)))
        return som_blade_start(ram,who,held_dirs,cmd);
    if(cmd==SOM_CMD_AWAY_AWAY)cmd=0;                   /* the archer's command */
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(!som_monk_ready(ram,o,who,cmd!=0u)&&!som_monk_ready(ram,o,who,0))return 0;
    const int spear=som_disc_member_class(&disciplines,who)==SOM_DISC_MARTIAL_ARTS&&o[0x1E4]==3u;
    if(frame_number-monk_chain_end>SOM_MONK_CHAIN_RESET||monk_chain_who!=who)monk_chain_step=0;
    if(cmd){
        const int samurai=som_disc_member_class(&disciplines,who)==SOM_DISC_BUSHIDO;
        som_monk_play(ram,o,cmd,0,3,cmd==7u?(samurai?"Tsubame Gaeshi":spear?"Dragon Thrust":"Rising Chi"):
                                         (samurai?"Hyakuretsu":spear?"Spear Storm":"Fist Storm"));
        monk_chain_step=0;
        monk_dir_last=monk_dir_prev=0;
    }else if(monk_chain_step<SOM_MONK_STRIKES){
        som_monk_play(ram,o,0,som_monk_strike_variant[monk_chain_step],0,spear?"Spear strike":"strike");
        monk_chain_step++;
    }else if(monk_chain_step==SOM_MONK_STRIKES){
        som_monk_play(ram,o,1,0,1,som_disc_member_class(&disciplines,who)==SOM_DISC_BUSHIDO?
                      "Renzoku":spear?"Spear flurry":"flurry");
        monk_chain_step++;
    }else{
        const unsigned d=som_monk_dir_of(ram,o,held_dirs);
        const unsigned level=d==SOM_MONK_TOWARD?4u:d==SOM_MONK_AWAY?2u:d==SOM_MONK_SIDE?5u:3u;
        som_monk_play(ram,o,level,0,2,spear?"Spear finisher":"finisher");
        monk_chain_step=0;
    }
    monk_chain_who=who;monk_chain_active=1;monk_chain_queued=0;monk_chain_queued_cmd=0;
    som_combo_clear();
    return 1;
}
/* A move is playing, or the string is under way and may still go on. */
static int som_monk_in_string(unsigned who){
    return monk_chain_who==who&&(monk_chain_active||
        (monk_chain_step>0u&&frame_number-monk_chain_end<=SOM_MONK_CHAIN_RESET));
}
/* B pressed: a command at once (cancelling a string move), otherwise the
 * next move now, or queued behind the one playing. */
static uint16_t monk_chain_held_dirs;
static int som_monk_chain_press(uint8_t *ram,unsigned who,uint16_t held_dirs){
    if(!ram)return 0;
    unsigned cmd=som_monk_command();
    if(cmd==SOM_CMD_AWAY_AWAY&&!som_archer_class(who))cmd=0;
    monk_chain_held_dirs=held_dirs;
    if(cmd&&som_monk_chain_start(ram,who,held_dirs,cmd))return 1;
    if(monk_chain_active&&monk_chain_who==who){
        monk_chain_queued=1;monk_chain_queued_cmd=(int)cmd;return 1;
    }
    if(som_monk_chain_start(ram,who,held_dirs,cmd))return 1;
    /* The archer's volley still flies (or a weapon swap must wait): the
     * press is kept and fired when it can be. */
    const uint8_t *o=ram+0xE000u+0x200u*who;
    if(som_archer_class(who)&&o[0]==1&&(o[0x061]||o[0x01C])){
        monk_chain_who=who;monk_chain_active=1;monk_chain_queued=1;monk_chain_queued_cmd=(int)cmd;
        return 1;
    }
    return 0;
}
/* Each frame: notice the end of a move and start a queued one. */
static void som_monk_chain_frame(uint8_t *ram){
    if(!ram||!monk_chain_active)return;
    if(som_status_locked(ram+0xE000u+0x200u*monk_chain_who)){
        /* A status took him: the string and its queued press are over. */
        archer_hop_move=-1;archer_moving=-1;blade_hop_move=NULL;blade_move=NULL;
        monk_chain_active=0;monk_chain_end=frame_number;
        monk_chain_queued=0;monk_chain_queued_cmd=0;
        fprintf(stderr,"[som-ai] CHAIN dropped: %s cannot act\n",som_party_names[monk_chain_who%SOM_PARTY_MEMBERS]);
        return;
    }
    if(som_archer_class(monk_chain_who)){som_archer_frame(ram);return;}
    if(som_blade_string(som_disc_member_class(&disciplines,monk_chain_who))){som_blade_frame(ram);return;}
    uint8_t *o=ram+0xE000u+0x200u*monk_chain_who;
    if(o[0]==1&&(o[0x01C]==0x80u||o[0x01C]==0x20u)&&ram[0xE4]==1&&ram[0xD0]==0)return;
    monk_chain_active=0;monk_chain_end=frame_number;
    if(!o[0x01C])o[0x19B]=0;               /* the stage only lives for the move */
    if(monk_chain_queued&&som_string_weapon(som_disc_member_class(&disciplines,monk_chain_who))!=SOM_NO_WEAPON)
        som_monk_chain_start(ram,monk_chain_who,monk_chain_held_dirs,(unsigned)monk_chain_queued_cmd);
    monk_chain_queued=0;monk_chain_queued_cmd=0;
}
/* ---- Twin Arsenal: the Swordsman's cross-weapon transitions ------------
 * (src/som_twin_arsenal.h has the graph). Per hero, independently for P1,
 * P2 and the AI companions: every swing is watched on the real monsters,
 * its end opens a window with the events it made, a press (or the AI)
 * inside it plays the link's move through the string's own som_blade_play
 * (the same weapon switch, art checks and recovery rules as any string
 * move), a missed axe holds presses back. The technique's first hit adds
 * its bonus to that monster's pending damage once. */
#define SOM_ARSENAL_REACH 72          /* px: a hit counts as this hero's */
#define SOM_ARSENAL_LATE 8ul          /* frames after the swing a hit still counts */
#define SOM_ARSENAL_AI_DELAY 6ul
typedef struct {
    uint8_t swinging,weapon,events,links,struck,target,bonus_paid,said_commit;
    uint16_t hp[3],pend[3];uint8_t id[3];int dist[3];
    unsigned long swing_at,end_at,window_until,commit_until;
    const SomArsenalLink *live,*queued;
    uint8_t buffered,buffer_input,buffer_dir;      /* a press made mid-swing, settled at its end */
    uint8_t facing,mode;                           /* the swing's facing; SomDirectionMode at the request */
    uint16_t req_dirs,buffer_dirs;                 /* directions held at the request (never recomputed) */
    unsigned long queued_until,pursue_until;
    uint16_t hold_mask;
} SomArsenalHero;
static SomArsenalHero arsenal[SOM_PARTY_MEMBERS];
/* Plain swings (no link): a buffered press that found none, the AI's opener. */
static const SomArsenalLink som_arsenal_plain[2]={
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_B,SOM_ADIR_ANY,1,0,1,0,0,0,0,SOM_ATECH_NONE,"Rapier strike"},
    {SOM_ARSENAL_ANY_WEAPON,0,SOM_AIN_Y,SOM_ADIR_ANY,2,0,0,0,0,0,0,SOM_ATECH_NONE,"Axe swing"}};
static SomBladeMove arsenal_move[SOM_PARTY_MEMBERS];
static const char *const som_arsenal_event_names[6]={"hit","stagger","knockback","crowd","block","miss"};
static void som_arsenal_events_text(unsigned ev,char *out,size_t n){
    out[0]=0;
    for(unsigned b=0;b<6u;b++)if(ev&(1u<<b)){
        const size_t l=strlen(out);snprintf(out+l,n-l,"%s%s",l?"+":"",som_arsenal_event_names[b]);
    }
}
static int som_arsenal_dist(const uint8_t *o,const uint8_t *m){
    return abs((int)som_word(m+2)-(int)som_word(o+2))+abs((int)som_word(m+4)-(int)som_word(o+4));
}
static int som_arsenal_foe(const uint8_t *ram,const uint8_t *o,unsigned k){
    const uint8_t *m=ram+0xE600u+0x200u*k;
    return (int)k!=familiar.slot&&som_bun_monster_alive(m)&&!((m[0x0B]^o[0x0B])&0x80u);
}
static void som_arsenal_snapshot(const uint8_t *ram,unsigned who){
    SomArsenalHero *a=&arsenal[who];
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        a->hp[k]=som_word(m+0x182);a->pend[k]=m[0x1F1];a->id[k]=m[0x180];
    }
}
static void som_arsenal_guard(unsigned who){
    if(who>=SOM_PARTY_MEMBERS||som_disc_member_class(&disciplines,who)!=SOM_DISC_SWORD)return;
    const uint8_t *ram=som_field_ram();
    if(!ram)return;
    SomArsenalHero *a=&arsenal[who];
    const uint8_t *o=ram+0xE000u+0x200u*who;
    a->events=SOM_AEV_GUARD;a->weapon=o[0x1E4];a->links=0;a->commit_until=0;
    a->window_until=frame_number+SOM_ARSENAL_GUARD_WINDOW;
    int best=-1;a->target=0xFF;a->facing=o[0x010];
    const SomDirectionMode mode=som_direction_mode(ram,who);
    const uint8_t *lock=som_combo_locked_enemy(ram,who);
    for(unsigned k=0;k<3u;k++)if(som_arsenal_foe(ram,o,k)){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if(mode==SOM_DIRECTION_TARGET_RELATIVE){if(m==lock)a->target=(uint8_t)k;continue;}
        if(mode!=SOM_DIRECTION_AUTONOMOUS)continue;      /* a player without a lock: no target */
        const int d=som_arsenal_dist(o,m);
        if(best<0||d<best){best=d;a->target=(uint8_t)k;}
    }
    fprintf(stderr,"[som-ai] ARSENAL %s window: block (%lu frames)\n",som_party_names[who],
            (unsigned long)SOM_ARSENAL_GUARD_WINDOW);
}
static unsigned som_arsenal_rel_dir(const uint8_t *ram,unsigned who,uint16_t dirs){
    const SomArsenalHero *a=&arsenal[who];
    const int x=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
    const int y=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
    if(!x&&!y)return SOM_ADIR_NONE;
    int dx,dy;
    if(som_direction_mode(ram,who)==SOM_DIRECTION_ABSOLUTE||a->target>2u){
        som_facing_vector(a->facing,&dx,&dy);       /* a player without a lock: the attack's facing */
    }else{
        const uint8_t *o=ram+0xE000u+0x200u*who,*m=ram+0xE600u+0x200u*a->target;
        dx=(int)som_word(m+2)-(int)som_word(o+2);dy=(int)som_word(m+4)-(int)som_word(o+4);
    }
    const int along=x*dx+y*dy;
    return along>0?SOM_ADIR_TOWARD:along<0?SOM_ADIR_AWAY:SOM_ADIR_ANY;
}
/* Open: the window waits for this press (P1 and P2 use it). */
static int som_arsenal_window(unsigned who){
    const SomArsenalHero *a=&arsenal[who];
    return frame_number<=a->window_until&&a->links<SOM_ARSENAL_MAX_LINKS&&!a->queued;
}
static void som_arsenal_queue(const uint8_t *ram,unsigned who,const SomArsenalLink *l,uint16_t dirs){
    SomArsenalHero *a=&arsenal[who];
    a->mode=(uint8_t)som_direction_mode(ram,who);a->req_dirs=dirs;
    if(a->mode==SOM_DIRECTION_TARGET_RELATIVE){        /* the lock is the target, never another */
        const uint8_t *lock=som_combo_locked_enemy(ram,who);a->target=0xFF;
        for(unsigned k=0;k<3u;k++)if(ram+0xE600u+0x200u*k==lock)a->target=(uint8_t)k;
    }
    if(l->weakest&&a->mode==SOM_DIRECTION_AUTONOMOUS){
        unsigned low=0xFFFFu;
        for(unsigned k=0;k<3u;k++)if((a->struck&(1u<<k))&&som_arsenal_foe(ram,ram+0xE000u+0x200u*who,k)){
            const unsigned hp=som_word(ram+0xE600u+0x200u*k+0x182);
            if(hp&&hp<low){low=hp;a->target=(uint8_t)k;}
        }
    }
    a->queued=l;a->queued_until=frame_number+SOM_ARSENAL_WINDOW;
    /* A player without a lock: Pursuit advances the way pressed (else the
     * facing) and Iron Needle turns to nobody; with a lock or for the AI,
     * both go to the target. */
    a->pursue_until=(l->pursue||(l->weakest&&a->mode==SOM_DIRECTION_AUTONOMOUS))?
        frame_number+SOM_ARSENAL_PURSUE_PX/3+1:0;
    a->window_until=0;
    char ev[64];som_arsenal_events_text(a->events,ev,sizeof(ev));
    fprintf(stderr,"[som-ai] ARSENAL %s chooses %s (%s %s, link %u)\n",som_party_names[who],l->name,
            som_weapon_types[a->weapon&7u],ev,(unsigned)a->links+1u);
}
/* A press: 1 = the arsenal takes it (the game and the string never see it). */
static int som_arsenal_press(uint8_t *ram,unsigned who,unsigned input,uint16_t dirs,uint16_t bit,uint16_t held){
    if(!ram||who>=SOM_PARTY_MEMBERS)return 0;
    SomArsenalHero *a=&arsenal[who];
    const uint16_t mask=(uint16_t)(1u<<input);
    if(!held){a->hold_mask&=(uint16_t)~mask;return 0;}
    if(!bit)return (a->hold_mask&mask)!=0;            /* a held, taken press stays taken */
    if(frame_number<a->commit_until){
        if(!a->said_commit){
            a->said_commit=1;
            som_overlay_say(&overlay,"^Committed!|the axe missed",SOM_MESSAGE_FRAMES/4u);
            fprintf(stderr,"[som-ai] ARSENAL %s press held back: the axe missed (%lu frames left)\n",
                    som_party_names[who],a->commit_until-frame_number);
        }
        a->hold_mask|=mask;return 1;
    }
    /* Mid-swing: the press is buffered and settled when the swing ends
     * (its hit lands late in the swing): the link its events allow, or a
     * plain swing of that button's weapon. */
    /* B during a sword swing stays the string's own queued cut. */
    if(a->swinging&&(input==SOM_AIN_Y||a->weapon==2u)&&a->links<SOM_ARSENAL_MAX_LINKS&&!a->queued&&!a->buffered){
        a->buffered=1;a->buffer_input=(uint8_t)input;a->buffer_dir=(uint8_t)som_arsenal_rel_dir(ram,who,dirs);
        a->buffer_dirs=dirs;
        a->hold_mask|=mask;
        return 1;
    }
    if(!som_arsenal_window(who))return 0;
    const SomArsenalLink *l=som_arsenal_next(a->weapon,a->events,input,som_arsenal_rel_dir(ram,who,dirs));
    if(!l)return 0;
    som_arsenal_queue(ram,who,l,dirs);
    a->hold_mask|=mask;
    return 1;
}
/* Play a queued link (string context of `who` in force): the pursuit walk
 * first (swept collision, som_ally_step), then the move. */
static void som_arsenal_run(uint8_t *ram,unsigned who){
    SomArsenalHero *a=&arsenal[who];
    const SomArsenalLink *l=a->queued;
    if(!l)return;
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(frame_number>a->queued_until||o[0]!=1||som_status_locked(o)){
        fprintf(stderr,"[som-ai] ARSENAL %s %s lapsed\n",som_party_names[who],l->name);
        a->queued=NULL;return;
    }
    if(a->pursue_until&&frame_number<a->pursue_until&&!o[0x01C]){
        if(a->mode==SOM_DIRECTION_ABSOLUTE){
            /* the way pressed with the request (else the attack's facing),
             * until a foe stands just ahead or the way is blocked */
            o[0x010]=som_dirs_facing(a->req_dirs,o[0x010]);
            int fx,fy;som_facing_vector(o[0x010],&fx,&fy);
            int ahead=0;
            for(unsigned k=0;k<3u;k++)if(som_arsenal_foe(ram,o,k)){
                const uint8_t *m=ram+0xE600u+0x200u*k;
                const int dx=(int)som_word(m+2)-(int)som_word(o+2),dy=(int)som_word(m+4)-(int)som_word(o+4);
                const int along=dx*fx+dy*fy,across=abs(dx*fy)+abs(dy*fx);
                if(along>0&&along<=26&&across<=16)ahead=1;
            }
            if(!ahead&&som_ally_step(ram,o,3*fx,3*fy))return;
        }else if(a->target<3u&&som_arsenal_foe(ram,o,a->target)&&
                 som_arsenal_dist(o,ram+0xE600u+0x200u*a->target)>26){
            const uint8_t *m=ram+0xE600u+0x200u*a->target;
            const int dx=(int)som_word(m+2)-(int)som_word(o+2),dy=(int)som_word(m+4)-(int)som_word(o+4);
            const int sx=abs(dx)>=abs(dy)?(dx>0?3:-3):0,sy=sx?0:(dy>0?3:-3);
            o[0x010]=(uint8_t)(sx>0?0x02u:sx<0?0x82u:sy>0?0x01u:0x00u);
            if(som_ally_step(ram,o,sx,sy))return;          /* still closing in */
        }
        a->pursue_until=0;
    }
    SomBladeMove *mv=&arsenal_move[who];
    memset(mv,0,sizeof(*mv));
    mv->weapon=l->weapon;mv->level=l->level;mv->variant=l->variant;
    mv->arrows=mv->damage=(uint8_t)(l->level>=3u?3u:l->level?2u:0u);
    if(l->weapon==2u&&l->level==1u)mv->arrows=mv->damage=1u;
    mv->hop=l->hop;mv->name=l->name;
    /* The request's own direction (a retreat keeps the facing: its hop
     * reads the held direction as the way back). */
    som_attack_request(who,l->hop==1u?0u:a->req_dirs);
    if(a->mode==SOM_DIRECTION_ABSOLUTE&&a->pursue_until==0&&l->pursue)som_attack_request(who,0u);  /* walked: face where it went */
    const int r=som_blade_play(ram,who,mv,0,0);
    if(r==0)return;                                         /* recovering: next frame */
    a->queued=NULL;
    if(r<0){fprintf(stderr,"[som-ai] ARSENAL %s %s refused\n",som_party_names[who],l->name);return;}
    a->live=l;a->bonus_paid=0;
    if(l->technique!=SOM_ATECH_NONE)a->links++;
    monk_chain_who=who;monk_chain_active=1;monk_chain_step=1u;
    monk_chain_queued=0;monk_chain_queued_cmd=0;
    if(a->links>=2u&&l->technique!=SOM_ATECH_NONE)som_overlay_say(&overlay,"^Crossing Blades!",SOM_MESSAGE_FRAMES/4u);
    fprintf(stderr,"[som-ai] ARSENAL %s plays %s: %s level %u\n",som_party_names[who],l->name,
            som_weapon_types[l->weapon&7u],(unsigned)l->level);
}
/* After each frame: watch every Swordsman's swings and their windows. */
static void som_arsenal_frame(uint8_t *ram){
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        SomArsenalHero *a=&arsenal[who];
        uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1u||som_disc_member_class(&disciplines,who)!=SOM_DISC_SWORD){
            if(a->swinging||a->queued)memset(a,0,sizeof(*a));
            continue;
        }
        const int swing=o[0x01C]&&o[0x01C]!=0x40u;
        if(swing&&!a->swinging){
            a->swinging=1;a->weapon=o[0x1E4];a->events=0;a->struck=0;a->target=0xFF;a->facing=o[0x010];
            a->swing_at=frame_number;a->window_until=0;
            if(!a->live&&!a->queued&&frame_number-a->end_at>SOM_ARSENAL_WINDOW)a->links=0;
            som_arsenal_snapshot(ram,who);
        }
        const int counting=a->swinging||frame_number-a->end_at<=SOM_ARSENAL_LATE;
        if(counting||frame_number<=a->window_until)
        for(unsigned k=0;k<3u;k++){
            uint8_t *m=ram+0xE600u+0x200u*k;
            if(!som_arsenal_foe(ram,o,k)||m[0x180]!=a->id[k]){a->id[k]=m[0x180];a->hp[k]=som_word(m+0x182);a->pend[k]=m[0x1F1];continue;}
            const unsigned hp=som_word(m+0x182),pend=m[0x1F1];
            const unsigned drop=(hp<a->hp[k]?a->hp[k]-hp:0u)+(pend>a->pend[k]?pend-a->pend[k]:0u);
            const int d=som_arsenal_dist(o,m);
            /* Only a monster on the side the swing faces counts as its hit
             * (and gets a technique's bonus): never one behind or beside him
             * that something else hurt (P0 directional combat, 2026-12-04). */
            int fx,fy;som_facing_vector(a->facing,&fx,&fy);
            const int ahead=((int)som_word(m+2)-(int)som_word(o+2))*fx+((int)som_word(m+4)-(int)som_word(o+4))*fy;
            if(counting&&drop&&d<=SOM_ARSENAL_REACH&&ahead>=-8&&!(a->struck&(1u<<k))){
                a->struck|=(uint8_t)(1u<<k);a->dist[k]=d;a->events|=SOM_AEV_HIT;
                if(a->target>2u)a->target=(uint8_t)k;
                if(a->struck&(a->struck-1u))a->events|=SOM_AEV_MULTI;
                if(a->live&&!a->bonus_paid&&a->live->bonus_pct){
                    unsigned bonus=drop*a->live->bonus_pct/100u;if(!bonus)bonus=1u;
                    const unsigned total=m[0x1F1]+bonus;m[0x1F1]=(uint8_t)(total>0xFFu?0xFFu:total);
                    a->bonus_paid=1;
                    fprintf(stderr,"[som-ai] ARSENAL %s %s lands on monster %u: %u + %u\n",
                            som_party_names[who],a->live->name,k,drop,bonus);
                }
            }
            if(a->struck&(1u<<k)){
                if(m[0x01C]==0x40u)a->events|=SOM_AEV_STAGGER;
                if(d-a->dist[k]>=8)a->events|=SOM_AEV_KNOCKBACK;
            }
            a->hp[k]=(uint16_t)som_word(m+0x182);a->pend[k]=m[0x1F1];
        }
        if(!swing&&a->swinging){
            a->swinging=0;a->end_at=frame_number;a->live=NULL;
            if(!(a->events&SOM_AEV_HIT))a->events|=SOM_AEV_WHIFF;
            a->said_commit=0;
            if(som_arsenal_commits(a->weapon,a->events)){
                a->buffered=0;
                a->commit_until=frame_number+SOM_ARSENAL_COMMIT;a->window_until=0;a->links=0;
                fprintf(stderr,"[som-ai] ARSENAL %s committed: the axe missed\n",som_party_names[who]);
            }else if(a->links<SOM_ARSENAL_MAX_LINKS){
                a->window_until=frame_number+SOM_ARSENAL_WINDOW;
                char ev[64];som_arsenal_events_text(a->events,ev,sizeof(ev));
                if(a->events&SOM_AEV_HIT)
                    fprintf(stderr,"[som-ai] ARSENAL %s window: %s %s\n",som_party_names[who],
                            som_weapon_types[a->weapon&7u],ev);
                if(a->buffered){
                    const SomArsenalLink *const plain=som_arsenal_plain;
                    const SomArsenalLink *l=som_arsenal_next(a->weapon,a->events,a->buffer_input,a->buffer_dir);
                    a->buffered=0;
                    som_arsenal_queue(ram,who,l?l:&plain[a->buffer_input&1u],a->buffer_dirs);
                }
            }else{a->window_until=0;a->links=0;}
        }
    }
}
/* An AI companion Swordsman takes the link its window offers (Y first:
 * the rapier's opening into the axe), after a short beat. Same legality as
 * a press: only inside an open window, only a link the graph allows. */
static void som_arsenal_ai(uint8_t *ram,unsigned who){
    SomArsenalHero *a=&arsenal[who];
    if(!som_arsenal_window(who)||frame_number-a->end_at<SOM_ARSENAL_AI_DELAY||
       !(a->events&(SOM_AEV_HIT|SOM_AEV_GUARD)))return;
    const SomArsenalLink *l=som_arsenal_next(a->weapon,a->events,SOM_AIN_Y,SOM_ADIR_NONE);
    if(!l)l=som_arsenal_next(a->weapon,a->events,SOM_AIN_B,SOM_ADIR_NONE);
    if(l)som_arsenal_queue(ram,who,l,0);
}
/* The HUD's hint for hero `who`: "" when no window is open. */
static const char *som_arsenal_hint_for(unsigned who,unsigned *input,int *committed){
    *committed=0;
    if(who>=SOM_PARTY_MEMBERS)return "";
    const SomArsenalHero *a=&arsenal[who];
    if(frame_number<a->commit_until){*committed=1;return "Committed";}
    if(!som_arsenal_window(who))return "";
    return som_arsenal_hint(a->weapon,a->events,input);
}
static void som_string_context(unsigned slot,int reset){
    static __typeof__(monk_chain_step) p2_monk_chain_step[3];
    static __typeof__(monk_chain_who) p2_monk_chain_who[3]={SOM_PARTY_MEMBERS,SOM_PARTY_MEMBERS,SOM_PARTY_MEMBERS};
    static __typeof__(monk_chain_active) p2_monk_chain_active[3];
    static __typeof__(monk_chain_queued) p2_monk_chain_queued[3];
    static __typeof__(monk_chain_queued_cmd) p2_monk_chain_queued_cmd[3];
    static __typeof__(monk_chain_end) p2_monk_chain_end[3];
    static __typeof__(monk_dir_last) p2_monk_dir_last[3];
    static __typeof__(monk_dir_prev) p2_monk_dir_prev[3];
    static __typeof__(monk_dir_last_at) p2_monk_dir_last_at[3];
    static __typeof__(monk_dir_prev_at) p2_monk_dir_prev_at[3];
    static __typeof__(monk_ref_x) p2_monk_ref_x[3];
    static __typeof__(monk_ref_y) p2_monk_ref_y[3];
    static __typeof__(monk_ref_at) p2_monk_ref_at[3];
    static __typeof__(archer_hop_move) p2_archer_hop_move[3]={-1,-1,-1};
    static __typeof__(archer_moving) p2_archer_moving[3]={-1,-1,-1};
    static __typeof__(archer_launch_at) p2_archer_launch_at[3];
    static __typeof__(archer_free_at) p2_archer_free_at[3];
    static __typeof__(monk_chain_held_dirs) p2_monk_chain_held_dirs[3];
    static __typeof__(blade_move) p2_blade_move[3];
    static __typeof__(blade_hop_move) p2_blade_hop_move[3];
    static __typeof__(blade_launch_at) p2_blade_launch_at[3];
    static __typeof__(blade_free_at) p2_blade_free_at[3];
    static __typeof__(blade_started) p2_blade_started[3];
    static __typeof__(blade_wait_at) p2_blade_wait_at[3];
    if(reset){
        p2_monk_chain_step[slot]=0;
        p2_monk_chain_who[slot]=SOM_PARTY_MEMBERS;
        p2_monk_chain_active[slot]=0;
        p2_monk_chain_queued[slot]=0;
        p2_monk_chain_queued_cmd[slot]=0;
        p2_monk_chain_end[slot]=0;
        p2_monk_dir_last[slot]=0;
        p2_monk_dir_prev[slot]=0;
        p2_monk_dir_last_at[slot]=0;
        p2_monk_dir_prev_at[slot]=0;
        p2_monk_ref_x[slot]=0;
        p2_monk_ref_y[slot]=0;
        p2_monk_ref_at[slot]=0;
        p2_archer_hop_move[slot]=-1;
        p2_archer_moving[slot]=-1;
        p2_archer_launch_at[slot]=0;
        p2_archer_free_at[slot]=0;
        p2_monk_chain_held_dirs[slot]=0;
        p2_blade_move[slot]=0;
        p2_blade_hop_move[slot]=0;
        p2_blade_launch_at[slot]=0;
        p2_blade_free_at[slot]=0;
        p2_blade_started[slot]=0;
        p2_blade_wait_at[slot]=0;
        return;
    }
    {__typeof__(monk_chain_step) t=monk_chain_step;monk_chain_step=p2_monk_chain_step[slot];p2_monk_chain_step[slot]=t;}
    {__typeof__(monk_chain_who) t=monk_chain_who;monk_chain_who=p2_monk_chain_who[slot];p2_monk_chain_who[slot]=t;}
    {__typeof__(monk_chain_active) t=monk_chain_active;monk_chain_active=p2_monk_chain_active[slot];p2_monk_chain_active[slot]=t;}
    {__typeof__(monk_chain_queued) t=monk_chain_queued;monk_chain_queued=p2_monk_chain_queued[slot];p2_monk_chain_queued[slot]=t;}
    {__typeof__(monk_chain_queued_cmd) t=monk_chain_queued_cmd;monk_chain_queued_cmd=p2_monk_chain_queued_cmd[slot];p2_monk_chain_queued_cmd[slot]=t;}
    {__typeof__(monk_chain_end) t=monk_chain_end;monk_chain_end=p2_monk_chain_end[slot];p2_monk_chain_end[slot]=t;}
    {__typeof__(monk_dir_last) t=monk_dir_last;monk_dir_last=p2_monk_dir_last[slot];p2_monk_dir_last[slot]=t;}
    {__typeof__(monk_dir_prev) t=monk_dir_prev;monk_dir_prev=p2_monk_dir_prev[slot];p2_monk_dir_prev[slot]=t;}
    {__typeof__(monk_dir_last_at) t=monk_dir_last_at;monk_dir_last_at=p2_monk_dir_last_at[slot];p2_monk_dir_last_at[slot]=t;}
    {__typeof__(monk_dir_prev_at) t=monk_dir_prev_at;monk_dir_prev_at=p2_monk_dir_prev_at[slot];p2_monk_dir_prev_at[slot]=t;}
    {__typeof__(monk_ref_x) t=monk_ref_x;monk_ref_x=p2_monk_ref_x[slot];p2_monk_ref_x[slot]=t;}
    {__typeof__(monk_ref_y) t=monk_ref_y;monk_ref_y=p2_monk_ref_y[slot];p2_monk_ref_y[slot]=t;}
    {__typeof__(monk_ref_at) t=monk_ref_at;monk_ref_at=p2_monk_ref_at[slot];p2_monk_ref_at[slot]=t;}
    {__typeof__(archer_hop_move) t=archer_hop_move;archer_hop_move=p2_archer_hop_move[slot];p2_archer_hop_move[slot]=t;}
    {__typeof__(archer_moving) t=archer_moving;archer_moving=p2_archer_moving[slot];p2_archer_moving[slot]=t;}
    {__typeof__(archer_launch_at) t=archer_launch_at;archer_launch_at=p2_archer_launch_at[slot];p2_archer_launch_at[slot]=t;}
    {__typeof__(archer_free_at) t=archer_free_at;archer_free_at=p2_archer_free_at[slot];p2_archer_free_at[slot]=t;}
    {__typeof__(monk_chain_held_dirs) t=monk_chain_held_dirs;monk_chain_held_dirs=p2_monk_chain_held_dirs[slot];p2_monk_chain_held_dirs[slot]=t;}
    {__typeof__(blade_move) t=blade_move;blade_move=p2_blade_move[slot];p2_blade_move[slot]=t;}
    {__typeof__(blade_hop_move) t=blade_hop_move;blade_hop_move=p2_blade_hop_move[slot];p2_blade_hop_move[slot]=t;}
    {__typeof__(blade_launch_at) t=blade_launch_at;blade_launch_at=p2_blade_launch_at[slot];p2_blade_launch_at[slot]=t;}
    {__typeof__(blade_free_at) t=blade_free_at;blade_free_at=p2_blade_free_at[slot];p2_blade_free_at[slot]=t;}
    {__typeof__(blade_started) t=blade_started;blade_started=p2_blade_started[slot];p2_blade_started[slot]=t;}
    {__typeof__(blade_wait_at) t=blade_wait_at;blade_wait_at=p2_blade_wait_at[slot];p2_blade_wait_at[slot]=t;}
}
static void som_string_swap(int reset){
    som_string_context(0u,reset);
    if(reset){som_string_context(1u,1);som_string_context(2u,1);}
}
/* Bushido's X (and the AI's iai_<3|4>): the katana's charge level
 * straight away, one per SOM_IAI_COOLDOWN_FRAMES. */
static int som_iai_start_raw(unsigned level){
    if(som_actor_locked(som_live_wram()))return 0;
    if(som_actor_class()!=SOM_DISC_BUSHIDO)return 0;
    if(frame_number<iai_ready){
        som_overlay_say(&overlay,"^Iaijutsu|not ready",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    if(!som_special_start(0,level))return 0;
    iai_ready=frame_number+(unsigned long)SOM_IAI_COOLDOWN_FRAMES*
              (unsigned long)(100-som_perk(SOM_EFFECT_IAI_COOLDOWN_CUT))/100ul;   /* Iai Focus */
    special_chord=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_X);special_suppress=1;
    char text[40];snprintf(text,sizeof(text),"^Iaijutsu|level %u",special_stage);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] IAI level %u\n",special_stage);
    return 1;
}
static void som_special_tick(void){
    if(!special_stage||!backend_retro_get_memory_data)return;
    uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||SOM_ACT(ram)[0x000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||SOM_ACT(ram)[0x1E4]!=special_weapon||
       frame_number-special_started>SOM_SPECIAL_TIMEOUT||
       (kusarigama_release_requested&&frame_number-kusarigama_release_at>120ul)){
        fprintf(stderr,"[som-ai] SPECIAL abort: state changed or charge timeout\n");
        special_stage=0;
        special_release_with_button=0;
        kusarigama_attack_active=kusarigama_attack_released=kusarigama_swing_seen=0;
        kusarigama_release_requested=0;
        return;
    }
    /* Skip the hold: once the swing is over and the gauge runs ($C0:B330:
     * E01C, E061, E1ED clear; E01A counting), set the gauge word E01A to
     * the finished stage (counter parked at 44, stage in E01B = E19B),
     * as 90 frames per stage of holding would (som-decomp rom-combat.md
     * 11.3, glove-attacks.md). Releasing B then starts that power attack. */
    if(SOM_ACT(ram)[0x19B]<special_stage&&(SOM_ACT(ram)[0x01A]||SOM_ACT(ram)[0x01B])&&
       !SOM_ACT(ram)[0x01C]&&!SOM_ACT(ram)[0x061]&&!SOM_ACT(ram)[0x1ED]){
        SOM_ACT(ram)[0x01A]=0x2C;SOM_ACT(ram)[0x01B]=(uint8_t)special_stage;SOM_ACT(ram)[0x19B]=(uint8_t)special_stage;
    }
    if(SOM_ACT(ram)[0x19B]>=special_stage){
        /* Hold the sword's charged stance until B is released. */
        if(kusarigama_attack_active&&!kusarigama_release_requested)return;
        fprintf(stderr,"[som-ai] SPECIAL release %s level %u\n",
                som_weapon_types[special_weapon],special_stage);
        if(kusarigama_attack_active)kusarigama_attack_released=1;
        kusarigama_release_requested=0;
        special_stage=0; /* B releases on next emulated frame */
        special_release_with_button=0;
    }
}
/* Next owned weapon after the current one (Y while playing). */
static int som_cycle_weapon(uint8_t *ram){
    if(!ram)return 0;
    const unsigned current=ram[0xE1E4];
    for(unsigned step=1;step<8u;step++){
        const unsigned type=(current+step)%8u;
        if(ram[0xCC54u+type]!=0xFF)return som_equip_weapon(ram,type)==SOM_EQUIP_OK;
    }
    return 0;
}
static int som_give_weapon(uint8_t *ram,unsigned type){
    if(!ram||type>=8u)return 0;
    if(ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){
        fprintf(stderr,"[som-ai] WEAPON refused: not in field play\n");return 0;
    }
    uint8_t *owned=ram+0xCC54u+type;
    if(*owned!=0xFF){
        fprintf(stderr,"[som-ai] WEAPON refused: %s already owned (%#04x)\n",
                som_weapon_types[type],(unsigned)*owned);return 0;
    }
    if(!som_take_undo())return 0;
    *owned=0x00;
    som_overlay_say(&overlay,"^A new weapon appears!",SOM_MESSAGE_FRAMES);
    fprintf(stderr,"[som-ai] WEAPON given: %s (tier 0); undo with undo_spawn\n",
            som_weapon_types[type]);
    return 1;
}
/* Grant both class weapons only when absent (0xFF); never overwrite an
 * owned weapon's tier. No save file is modified directly. */
static unsigned som_class_supply(uint8_t *ram,unsigned discipline){
    if(!ram||discipline>=SOM_DISCIPLINE_COUNT||ram[0xE000]!=1||
       ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return 0;
    unsigned given=0;
    for(unsigned k=0;k<SOM_STYLES_PER_CLASS;k++){      /* a style's own weapon (Kusarigama) */
        const unsigned type=som_weapon_styles[som_style_index(discipline,k)].weapon;
        if(type<8u&&ram[0xCC54u+type]==0xFF){
            ram[0xCC54u+type]=0;given++;
            fprintf(stderr,"[som-ai] CLASS granted missing %s tier 0\n",som_weapon_types[type]);
        }
    }
    {                                               /* the B chain's weapons (Weapon Flow) */
        const uint8_t *steps;const unsigned n=som_b_chain(discipline,&steps);
        for(unsigned k=0;k<n;k++)
            if(steps[k]<8u&&ram[0xCC54u+steps[k]]==0xFF){
                ram[0xCC54u+steps[k]]=0;given++;
                fprintf(stderr,"[som-ai] CLASS granted missing %s tier 0\n",som_weapon_types[steps[k]]);
            }
    }
    if(discipline==SOM_DISC_HUNTER)                  /* the string's sword and axe */
        for(unsigned type=1u;type<=2u;type++)
            if(ram[0xCC54u+type]==0xFF){
                ram[0xCC54u+type]=0;given++;
                fprintf(stderr,"[som-ai] CLASS granted missing %s tier 0\n",som_weapon_types[type]);
            }
    for(unsigned i=0;i<3;i++){
        unsigned type=i<2u?som_disc_weapons[discipline][i]:
            discipline==SOM_DISC_NINJUTSU?0u:som_disc_third_weapon(discipline);
        if(type<8u&&ram[0xCC54u+type]==0xFF){
            ram[0xCC54u+type]=0;
            given++;
            fprintf(stderr,"[som-ai] CLASS granted missing %s tier 0\n",som_weapon_types[type]);
        }
    }
    return given;
}
static void som_class_supply_frame(void){
    if((!class_supply_pending&&!class_equip_pending)||
       disciplines.selected>=SOM_DISCIPLINE_COUNT||
       !backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||ram[0x7D]==1)return;
    if(class_supply_pending){
        unsigned n=som_class_supply(ram,disciplines.selected);
        class_supply_pending=0;
        if(n)som_overlay_say(&overlay,"^Class weapons unlocked!",SOM_MESSAGE_FRAMES);
    }
    if(class_equip_pending&&!som_town_plain(ram)&&(!class_last_equip_attempt||
                             frame_number-class_last_equip_attempt>=120ul)){
        class_last_equip_attempt=frame_number;
        unsigned primary=som_disc_weapons[disciplines.selected][0];
        const int result=som_equip_weapon_direct(ram,primary);
        /* Retry while the hero is busy or the art check is still pending. */
        if(result==SOM_EQUIP_OK||(result==SOM_EQUIP_REFUSED&&weapon_gfx_verified))
            class_equip_pending=0;
    }
}
/* Each companion holds her class's B weapon (casters: bare hands), given
 * once per class choice and session like the boy's; the player may change
 * it in the ring afterwards. Missing class weapons are granted at tier 0. */
static int som_class_weapon_allowed(unsigned cls,unsigned held){
    if(held>=8u)return 0;
    if(som_disc_caster(cls))return held==0u;
    if(held==som_disc_weapons[cls][0]||held==som_disc_weapons[cls][1]||
       held==som_disc_third_weapon(cls))return 1;
    if(cls==SOM_DISC_HUNTER&&(held==1u||held==2u))return 1;
    const uint8_t *steps;const unsigned n=som_b_chain(cls,&steps);
    for(unsigned k=0;k<n;k++)if(steps[k]==held)return 1;
    for(unsigned k=0;k<SOM_STYLES_PER_CLASS;k++)
        if(som_weapon_styles[som_style_index(cls,k)].weapon==held)return 1;
    return 0;
}
static void som_ally_equip_frame(uint8_t *ram){
    if(!ram||!som_rom||
       (ally_equip_tried&&frame_number-ally_equip_tried<60ul))return;
    if(ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1)return;
    if(som_town_plain(ram))return;                  /* bare hands in town */
    ally_equip_tried=frame_number;
    for(unsigned who=1;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        const unsigned cls=som_disc_member_class(&disciplines,who);
        if(cls>=SOM_DISCIPLINE_COUNT){ally_equip_pending&=~(1u<<who);continue;}
        if(o[0]!=1||!(o[0x184]|o[0x185]))continue;          /* not joined yet: later */
        unsigned type=som_disc_weapons[cls][0];
        const SomWeaponStyle *st=som_disc_caster(cls)?NULL:som_style_of(&styles,cls,NULL);
        if(st)type=st->weapon;                  /* her style's weapon (Kusarigama: whip) */
        /* Native companions and the local P2 bot must not retain an off-class
         * weapon after a refused equip or a manual-to-AI handoff. */
        const unsigned held=o[0x1E4];
        const unsigned pad2=som_pad2_member(ram);
        const int ai_owned=who!=som_pad1_member_in(ram)&&
            (who!=pad2||(gambits.player2&&!som_pad2_buttons()));
        if(ai_owned&&!som_class_weapon_allowed(cls,held))
            ally_equip_pending|=1u<<who;
        som_class_supply(ram,cls);
        if(!(ally_equip_pending&(1u<<who)))continue;
        const int result=som_equip_ally_weapon(ram,who,type);
        if(result==SOM_EQUIP_OK)ally_equip_pending&=~(1u<<who);
    }
}
/* ---- Class weapon styles (src/som_weapon_styles.h) ----
 * The class's B weapon is pinned at its top plain tier (som_style_top_tier:
 * the highest row with no stat bonus, which the direct equip can apply),
 * and while a style weapon is in hand its attack +0x198 is the style's:
 * the game's own value minus the row's attack plus som_style_attack. The
 * game rebuilds +0x198 on level-ups and ring equips; a value other than
 * the one written means it did, so the base is read again. */
#define SOM_STYLE_FILE "/home/apps/retroarch/cores/experimental/som_ai_weapon_styles"
static const char *style_file=SOM_STYLE_FILE;
static int style_dirty,style_carry,style_atk_active;
static uint8_t style_written_atk,style_game_atk;
static unsigned long style_saved_frame,style_swing_frame;
static int style_swing_prev,style_cut_pending;
static uint16_t style_cut_hp[3];
static uint8_t style_cut_id[3];
static void som_styles_save(void){
    char line[1400],temp[300];
    if(!som_styles_format(&styles,line,sizeof(line)))return;
    snprintf(temp,sizeof(temp),"%s.tmp",style_file);
    FILE *out=fopen(temp,"w");
    if(!out)return;
    int ok=fprintf(out,"%s\n",line)>0;
    if(fclose(out)!=0)ok=0;
    if(ok)rename(temp,style_file);else unlink(temp);
    style_dirty=0;style_saved_frame=frame_number;
}
static void som_styles_load(void){
    som_gear_load();
    som_styles_init(&styles);
    FILE *in=fopen(style_file,"r");
    if(!in)return;
    char line[1400];
    if(fgets(line,sizeof(line),in)&&!som_styles_parse(&styles,line)){
        som_styles_init(&styles);
        fprintf(stderr,"[som-ai] STYLES file unreadable; starting fresh\n");
    }
    fclose(in);
}
/* The game's name of weapon `type` at `grade`: the ROM's name block (event
 * texts 0x800+, bank $CA; weapons from entry 0x32, som-decomp
 * tools/names.py). Cached; "" without the ROM. */
static const char *som_weapon_name(unsigned type,unsigned grade){
    static char names[72][24];
    static uint8_t done[72];
    if(type>=8u||grade>8u)return "";
    const unsigned i=type*9u+grade;
    if(done[i])return names[i];
    const unsigned ev=0x800u+0x32u+i;
    const uint8_t *p=som_rom_at(0xCA0000u+(ev-0x400u)*2u,2u);
    if(!p)return "";
    const uint8_t *t=som_rom_at(0xCA0000u+(unsigned)(p[0]|p[1]<<8),23u);
    if(!t)return "";
    unsigned n=0;
    for(;n<23u&&t[n];n++){
        const uint8_t c=t[n];
        names[i][n]=c==0x80u?' ':c>=0x81u&&c<=0x9Au?(char)(c-0x20u):
                    c>=0x9Bu&&c<=0xB4u?(char)(c-0x5Au):c>=0xB5u&&c<=0xBEu?(char)(c-0x85u):
                    c==0xBFu?'.':c==0xC2u?'\'':'?';
    }
    names[i][n]=0;done[i]=1;
    return names[i];
}
/* The grade a class weapon is pinned at: the class's choice, or the
 * highest grade below it the direct equip can really apply, art model
 * included (Wingbow and Coral Spear passed the row check but their art did
 * not build, so B/Y switching was refused, 2026-11-20). 0xFF: none. */
static unsigned som_class_weapon_grade(uint8_t *hero,unsigned cls,unsigned slot,unsigned type){
    static uint8_t cache[SOM_DISCIPLINE_COUNT][3];
    static uint8_t known[SOM_DISCIPLINE_COUNT][3];
    if(cls>=SOM_DISCIPLINE_COUNT||slot>2u||som_class_arms[cls][slot].grade>8u)return 0xFFu;
    if(known[cls][slot])return cache[cls][slot];
    unsigned found=0xFFu;
    static SomWeaponModel m;
    for(unsigned g=som_class_arms[cls][slot].grade+1u;g-->0u;){
        const uint8_t *r=som_rom_at(0xD01000u+12u*(type*9u+g),12u);
        if(r&&r[0]==type&&som_weapon_row_plain(r)&&som_weapon_model(hero,type*9u+g,&m)){
            found=g;break;
        }
    }
    if(found!=som_class_arms[cls][slot].grade)
        fprintf(stderr,"[som-ai] CLASS %s: %s grade %u cannot be switched to directly; using %u\n",
                som_discipline_titles[cls],som_weapon_types[type],
                (unsigned)som_class_arms[cls][slot].grade,found);
    cache[cls][slot]=(uint8_t)found;known[cls][slot]=1;
    return found;
}
/* Highest tier of `type` whose row the direct equip can apply. */
static unsigned som_style_top_tier(unsigned type){
    for(unsigned t=9u;t-->0u;){
        const uint8_t *r=som_rom_at(0xD01000u+12u*(type*9u+t),12u);
        if(r&&r[0]==type&&som_weapon_row_plain(r))return t;
    }
    return 0;
}
static unsigned som_style_row_attack(unsigned type,unsigned tier){
    const uint8_t *r=som_rom_at(0xD01000u+12u*(type*9u+tier),12u);
    return r?r[8]:0u;
}
/* Put the game's own attack back (before a direct equip, or with no style). */
static void som_style_restore_attack(uint8_t *hero){
    if(style_atk_active&&hero[0x198]==style_written_atk)hero[0x198]=style_game_atk;
    style_atk_active=0;
}
static const SomWeaponStyle *som_style_held(const uint8_t *ram,unsigned *index){
    if(!ram||disciplines.selected>=SOM_DISCIPLINE_COUNT)return NULL;
    const SomWeaponStyle *st=som_style_of(&styles,disciplines.selected,index);
    return st&&ram[0xE1E4]==st->weapon?st:NULL;
}
/* who: the hero whose class style turns (the player's buttons: the one on pad 1). */
static void som_style_cycle(int to,unsigned who){
    if(who>=SOM_PARTY_MEMBERS)who=0;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(cls>=SOM_DISCIPLINE_COUNT)return;
    if(who){ally_equip_pending|=1u<<who;ally_equip_tried=0;}   /* her style's weapon */
    styles.selected[cls]=(uint8_t)(to>=0?(unsigned)to%SOM_STYLES_PER_CLASS:
                                   (styles.selected[cls]+1u)%SOM_STYLES_PER_CLASS);
    unsigned index;
    const SomWeaponStyle *st=som_style_of(&styles,cls,&index);
    char text[64];
    if(som_disc_caster(cls))                       /* a spell set, not a weapon */
        snprintf(text,sizeof(text),"^%s|B %s Y %s",st->name,
                 som_class_spell_label(cls,som_caster_spell(cls,0)),
                 som_class_spell_label(cls,som_caster_spell(cls,1)));
    else snprintf(text,sizeof(text),"^%s%s%s|Lv%u %s",who?som_party_names[who]:"",who?" ":"",
             st->name,(unsigned)styles.level[index],
             st->speed_pct>100u?"fast":st->reach_bonus>0||st->power_pct>100u?"heavy":"balanced");
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] STYLE %s %s: %s Lv%u (speed %u%%, power %u%%, reach +%d)\n",
            som_party_names[who],som_discipline_names[cls],st->name,(unsigned)styles.level[index],
            (unsigned)st->speed_pct,(unsigned)st->power_pct,(int)st->reach_bonus);
    som_styles_save();
}
static void som_style_give(unsigned species){
    unsigned index;
    uint8_t *ram=backend_retro_get_memory_data?
        (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
    const SomWeaponStyle *st=som_style_held(ram,&index);
    if(!st)return;
    (void)species;
    if(som_style_award(&styles,index,SOM_STYLE_XP_HIT)){
        char text[64];
        snprintf(text,sizeof(text),"^%s|level %u",st->name,(unsigned)styles.level[index]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] STYLE %s level %u\n",st->name,(unsigned)styles.level[index]);
        som_styles_save();
    }else style_dirty=1;
}
/* Before the game's frame: pin the tier, write the attack. */
/* Balance (2026-11-25): the attack value of every weapon a class swings,
 * scaled before the hit lands, so the number on screen is the real one.
 * Combos, speed and stats are not touched. */
/* Super modes: confirmed hits only; Flow rewards distinct weapons. */
static int som_super_valid(unsigned cls){return cls<SOM_DISCIPLINE_COUNT&&cls!=SOM_DISC_NECRO;}
static const char *const super_names[16]={"BERSERK","HUNDRED FISTS","HISATSU","ARCANE ASCENSION","DIVINE INCARNATION","ABYSSAL ASCENSION","DRAGONS DESCENT","DANCE OF STARS","LIMITLESS FLOW","SHADOW DOMINION","MUSHIN","UNLIMITED ARROW WORKS","WILD HUNT","GRIM REAPER","GRAND ARTILLERY","CHRONOSTASIS"};
static const char *const super_finish[16]={"Cataclysm","Rising Dragon","Shadow Execution","Meteor Apocalypse","Heavens Judgment","Event Horizon","Flammies Wrath","Celestial Waltz","Thousand Weapons","Nightfall","Thousand Petal Issen","Celestial Volley","Arrowstorm","Grim Reaper","Grand Bombardment","Temporal Collapse"};
static int som_super_extended(unsigned cls){return cls==1u||cls==2u||cls==3u||cls==4u||cls==5u||cls==7u||cls==9u||cls==10u||cls==11u;}
static void som_super_sync(unsigned who,unsigned cls){
    if(super_class[who]!=cls||frame_number<super_seen[who]){
        super_meter[who]=super_mask[who]=0;super_until[who]=0;
        super_last_weapon[who]=255u;super_class[who]=cls;
    }
    super_seen[who]=frame_number;
}
static void som_super_hit(const uint8_t *ram,unsigned who,int slot,unsigned amount){
    if(!ram||who>=3u||!amount)return;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    som_super_sync(who,cls);
    if(!som_super_valid(cls))return;
    const unsigned w=ram[0xE000u+0x200u*who+0x1E4];
    const unsigned bit=w<8u?1u<<w:0u;
    const unsigned fresh=bit&&!(super_mask[who]&bit);
    super_mask[who]|=bit;
    if(frame_number<super_until[who]){
        if(cls==SOM_DISC_PSIONICS&&slot>=0&&slot<3&&super_mark[who][slot]&&
           super_mark_id[who][slot]==ram[0xE600u+0x200u*(unsigned)slot+0x180]){
            unsigned v=super_echo[who][slot]+(amount+1u)/2u;
            super_echo[who][slot]=v>120u?120u:v;
        }
        return;
    }
    const unsigned gain=som_super_extended(cls)?(cls==11u&&w==5u?16u:12u):(cls==SOM_DISC_ARTIFICER||cls==SOM_DISC_SUMMONING)?12u:cls==SOM_DISC_HUNTER?(w==5u?16u:8u):cls==SOM_DISC_PSIONICS?12u:cls==SOM_DISC_SWORD?10u:(fresh?22u:w!=super_last_weapon[who]?12u:4u);
    super_last_weapon[who]=w;
    const unsigned old=super_meter[who];
    super_meter[who]=old+gain>100u?100u:old+gain;
    if(old<100u&&super_meter[who]==100u)som_overlay_say(&overlay,"^MAX ready|X",SOM_MESSAGE_FRAMES/2u);
}
static unsigned som_super_pct(unsigned who,unsigned cls,unsigned pct){
    if(who>=3u)return pct;
    som_super_sync(who,cls);
    if(!som_super_valid(cls)||frame_number>=super_until[who])return pct;
    unsigned n=0;for(unsigned b=super_mask[who];b;b>>=1)n+=b&1u;
    return pct*(som_super_extended(cls)?(cls==4u||cls==7u?100u:125u):cls==SOM_DISC_SWORD?125u:cls==SOM_DISC_HUNTER?125u:(cls==SOM_DISC_PSIONICS||cls==SOM_DISC_ARTIFICER||cls==SOM_DISC_SUMMONING)?100u:110u+5u*n)/100u;
}
/* Support ultimates use existing impact effects, never allocate a monster slot. */
static void som_super_support_strike(uint8_t *ram,unsigned who,unsigned cls,int final){
    uint8_t *o=ram+0xE000u+0x200u*who;
    const int x=cls==SOM_DISC_ARTIFICER?(int)super_origin_x[who]:(int)som_word(o+2);
    const int y=cls==SOM_DISC_ARTIFICER?(int)super_origin_y[who]:(int)som_word(o+4);
    int best=9999,slot=-1;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||
           ((m[0x0B]^o[0x0B])&0x80u))continue;
        int d=abs((int)som_word(m+2)-x)+abs((int)som_word(m+4)-y);
        if(d>192)continue;
        if(!final&&cls==SOM_DISC_ARTIFICER){if(d<best){best=d;slot=(int)k;}continue;}
        unsigned damage=(final?40u:9u)+(final?3u:1u)*disciplines.level[cls];
        som_queue_damage(m,damage);monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
        som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),final?2:1,frame_number);
    }
    if(slot>=0){
        uint8_t *m=ram+0xE600u+0x200u*(unsigned)slot;
        som_queue_damage(m,14u+disciplines.level[cls]);
        monster_hit_frame[slot]=frame_number;monster_hit_who[slot]=who;
        som_bun_boom(bunshin_booms,x,y,1,frame_number);
        som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),1,frame_number);
    }
}
static void som_super_extended_pulse(uint8_t *ram,unsigned who,unsigned cls,int final){
    uint8_t *o=ram+0xE000u+0x200u*who;
    unsigned lv=disciplines.level[cls];
    if(cls==4u||cls==7u){
        for(unsigned j=0;j<3u;j++){
            uint8_t *h=ram+0xE000u+0x200u*j;
            if(h[0]!=1||!som_word(h+0x182))continue;
            som_queue_heal(h,(final?25u:5u)+lv);
            if(cls==7u&&h[0x186]<h[0x187])h[0x186]++;
        }
    }
    if(cls==3u&&!final&&o[0x186]<o[0x187])o[0x186]++;
    if(!final&&cls!=3u&&cls!=5u&&cls!=11u)return;
    unsigned total=0;
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot||!som_bun_monster_alive(m)||!som_word(m+0x182)||((m[0x0B]^o[0x0B])&0x80u))continue;
        int d=som_combat_pair(&combat_perception,ram,who,k).manhattan;
        if(d>((cls==3u||cls==11u)?192:96))continue;
        unsigned damage=(final?35u:7u)+(final?3u:1u)*lv;
        if(cls==4u&&som_undead(m[0x180]))damage*=2u;
        som_queue_damage(m,damage);monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
        som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),final?2:1,frame_number);
        total+=damage;
    }
    if(cls==5u&&total)som_queue_heal(o,total/5u);
}
static void som_super_support_frame(uint8_t *ram){
    if(!ram)return;
    for(unsigned who=0;who<3u;who++){
        const unsigned cls=som_disc_member_class(&disciplines,who);
        som_super_sync(who,cls);
        if(!som_super_valid(cls))continue;
        if(frame_number>=super_until[who])continue;
        uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1||!som_word(o+0x182)||super_map[who]!=som_word(ram+0xDC)){
            super_until[who]=0;continue;
        }
        if(ram[0xE4]!=1||ram[0xD0]!=0||som_status_locked(o))continue;
        if(frame_number<super_pulse[who])continue;
        super_pulse[who]=frame_number+(cls==SOM_DISC_ARTIFICER?75ul:120ul);
        if(som_super_extended(cls))som_super_extended_pulse(ram,who,cls,0);
        else if(cls==SOM_DISC_ARTIFICER||cls==SOM_DISC_SUMMONING)som_super_support_strike(ram,who,cls,0);
    }
}
static int som_super_x(uint8_t *ram,unsigned who){
    if(who>=3u||!ram)return 0;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    som_super_sync(who,cls);
    if(!som_super_valid(cls))return 0;
    uint8_t *o=ram+0xE000u+0x200u*who;
    if(o[0]!=1||som_status_locked(o)||ram[0xE4]!=1||ram[0xD0]!=0)return 0;
    if(frame_number<super_until[who]){
        unsigned n=0;for(unsigned b=super_mask[who];b;b>>=1)n+=b&1u;
        unsigned damage=30u+3u*disciplines.level[cls]+(cls==SOM_DISC_WEAPON_FLOW?8u*n:20u);
        int x=som_word(o+2),y=som_word(o+4);
        if(cls==SOM_DISC_HUNTER||cls==SOM_DISC_PSIONICS){
            for(unsigned k=0;k<3u;k++){
                uint8_t *m=ram+0xE600u+0x200u*k;
                if((int)k==familiar.slot||!super_mark[who][k]||!som_bun_monster_alive(m)||
                   m[0x180]!=super_mark_id[who][k]||((m[0x0B]^o[0x0B])&0x80u))continue;
                unsigned d=damage+(cls==SOM_DISC_PSIONICS?super_echo[who][k]:15u);
                unsigned p=m[0x1F1]+d;m[0x1F1]=(uint8_t)(p>255u?255u:p);
                monster_hit_frame[k]=frame_number;monster_hit_who[k]=who;
                som_bun_boom(bunshin_booms,som_word(m+2),som_word(m+4),2,frame_number);
                if(cls==SOM_DISC_PSIONICS)som_time_clear_owner(&temporal,k,who,m[0x180]>=0x57u?50u:15u);
            }
        }else if(som_super_extended(cls))som_super_extended_pulse(ram,who,cls,1);
        else if(cls==SOM_DISC_ARTIFICER||cls==SOM_DISC_SUMMONING)som_super_support_strike(ram,who,cls,1);
        else som_bun_blast(ram,x,y,damage,familiar.slot);
        som_cam_finisher_near(ram,who);
        super_until[who]=0;super_meter[who]=super_mask[who]=0;
        char msg[64];snprintf(msg,sizeof(msg),"^%s",super_finish[cls]);som_overlay_say(&overlay,msg,SOM_MESSAGE_FRAMES/2u);
        return 1;
    }
    if(super_meter[who]<100u)return 0;
    super_meter[who]=super_mask[who]=0;super_until[who]=frame_number+480ul;
    super_origin_x[who]=som_word(o+2);super_origin_y[who]=som_word(o+4);
    super_map[who]=som_word(ram+0xDC);super_pulse[who]=frame_number;
    memset(super_mark[who],0,sizeof(super_mark[who]));
    memset(super_echo[who],0,sizeof(super_echo[who]));
    if(cls==SOM_DISC_HUNTER||cls==SOM_DISC_PSIONICS){
        for(unsigned k=0;k<3u;k++){
            const uint8_t *m=ram+0xE600u+0x200u*k;
            if((int)k==familiar.slot||!som_bun_monster_alive(m)||((m[0x0B]^o[0x0B])&0x80u))continue;
            super_mark[who][k]=1;super_mark_id[who][k]=m[0x180];
            if(cls==SOM_DISC_PSIONICS)som_time_apply(&temporal,k,m[0x180]>=0x57u?50u:15u,480u,who,m[0x180],m[0x180]>=0x57u);
        }
    }
    char msg[64];snprintf(msg,sizeof(msg),"^%s",super_names[cls]);som_overlay_say(&overlay,msg,SOM_MESSAGE_FRAMES/2u);
    return 1;
}
static unsigned som_class_attack_pct(unsigned cls){
    return cls==SOM_DISC_WEAPON_FLOW?86u:cls==SOM_DISC_BUSHIDO?130u:100u;
}
/* The girl's and the sprite's attack value, scaled the same way. */
static void som_ally_attack_frame(uint8_t *ram){
    static uint8_t game[3],written[3],active[3];
    for(unsigned who=1;who<SOM_PARTY_MEMBERS;who++){
        uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1){active[who]=0;continue;}
        const unsigned cls=som_disc_member_class(&disciplines,who);
        const unsigned pct=som_super_pct(who,cls,som_class_attack_pct(cls));
        if(active[who]&&o[0x198]!=written[who])active[who]=0;      /* the game set it anew */
        if(pct==100u){
            if(active[who])o[0x198]=game[who];
            active[who]=0;continue;
        }
        if(!active[who])game[who]=o[0x198];
        const unsigned v=game[who]*pct/100u;
        written[who]=(uint8_t)(v>255u?255u:v);active[who]=1;
        o[0x198]=written[who];
    }
}
static void som_style_frame(uint8_t *ram){
    if(!ram||!som_rom)return;
    uint8_t *hero=ram+0xE000u;
    const int field=ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&ram[0x7D]!=1;
    if(!field)return;
    som_ally_attack_frame(ram);
    unsigned index;
    const SomWeaponStyle *any=disciplines.selected<SOM_DISCIPLINE_COUNT?
        som_style_of(&styles,disciplines.selected,&index):NULL;
    (void)any;
    const unsigned cls=disciplines.selected;
    if(cls<SOM_DISCIPLINE_COUNT&&weapon_gfx_verified){
        for(unsigned type=0;type<8u;type++){
            const unsigned slot=som_class_arm_slot(cls,type);
            if(slot>2u)continue;
            const unsigned grade=som_class_weapon_grade(hero,cls,slot,type);
            uint8_t *owned=ram+0xCC54u+type;
            if(grade>8u||*owned==0xFF||(*owned&0x0Fu)==grade||
               (hero[0x1E4]==type&&!som_field_idle(ram)))continue;
            *owned=(uint8_t)((*owned&0xF0u)|grade);
            fprintf(stderr,"[som-ai] CLASS %s: %s pinned at grade %u (%s)\n",
                    som_discipline_titles[cls],som_weapon_types[type],grade,
                    som_weapon_name(type,grade));
            if(hero[0x1E4]==type)som_equip_weapon_row(ram,type,1);   /* the new art */
        }
    }
    /* A caster holds no weapon: the glove goes on as soon as he is free. */
    static unsigned long caster_equip_tried;
    if(cls<SOM_DISCIPLINE_COUNT&&som_disc_caster(cls)&&hero[0x1E4]!=0u&&
       ram[0xCC54u]!=0xFF&&!ring_ai_enabled&&frame_number-caster_equip_tried>=60ul&&
       som_field_idle(ram)){
        caster_equip_tried=frame_number;
        if(som_equip_weapon_direct(ram,0u)==SOM_EQUIP_OK)
            fprintf(stderr,"[som-ai] CLASS %s: bare hands (glove)\n",som_discipline_titles[cls]);
    }
    const SomWeaponStyle *st=som_style_held(ram,&index);
    SomWeaponStyle arm;unsigned arm_level=0;
    if(!st&&cls<SOM_DISCIPLINE_COUNT){
        /* The Y (or X) weapon: class-set stats at the class level. */
        const unsigned slot=som_class_arm_slot(cls,hero[0x1E4]);
        if(slot>0u&&slot<3u&&som_class_arms[cls][slot].grade<=8u){
            arm=(SomWeaponStyle){som_weapon_types[hero[0x1E4]],hero[0x1E4],0,100,
                                 som_class_arms[cls][slot].power_pct,0};
            arm_level=disciplines.level[cls]<SOM_STYLE_MAX_LEVEL?disciplines.level[cls]:
                      SOM_STYLE_MAX_LEVEL;
            st=&arm;
        }
    }
    const unsigned pct=som_super_pct(som_actor,cls,som_class_attack_pct(cls));
    if(!st&&pct==100u){som_style_restore_attack(hero);return;}
    const uint8_t *row=som_rom_at(0xD01000u+12u*hero[0x1E3],12u);
    if(!row||hero[0x1E3]>=72u)return;
    const unsigned game=style_atk_active&&hero[0x198]==style_written_atk?style_game_atk:hero[0x198];
    const unsigned base=game>row[8]?game-row[8]:0u;
    const unsigned want=!st?game:base+som_style_attack(st,arm_level?arm_level:styles.level[index],
        som_style_row_attack(st->weapon,0u),som_style_row_attack(st->weapon,som_style_top_tier(st->weapon)));
    const unsigned scaled=want*pct/100u;
    const uint8_t value=(uint8_t)(scaled>255u?255u:scaled);
    if(!style_atk_active||hero[0x198]!=value){
        style_game_atk=(uint8_t)game;style_written_atk=value;hero[0x198]=value;
        if(!style_atk_active)
            fprintf(stderr,"[som-ai] STYLE %s Lv%u attack %u (game %u)\n",st?st->name:"class weapon",
                    !st?0u:arm_level?arm_level:(unsigned)styles.level[index],(unsigned)value,game);
        style_atk_active=1;
    }
}
/* After the game's frame: the cooldown at the style's speed, and the long
 * cut a heavy style adds past the game's reach. */
static void som_style_after(uint8_t *ram){
    if(!ram)return;
    if(lock_slot>=0)som_lock_frame(ram);
    som_lock_frame2(ram);
    uint8_t *hero=ram+0xE000u;
    unsigned index;
    const SomWeaponStyle *st=som_style_held(ram,&index);
    const int field=ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    if(!st||!field){style_carry=0;style_cut_pending=0;style_swing_prev=0;return;}
    if(st->speed_pct!=100u&&!special_stage)
        hero[0x1ED]=som_style_cooldown(hero[0x1ED],st->speed_pct,&style_carry);
    const int swinging=ram[0xE01C]!=0;
    if(swinging&&!style_swing_prev&&st->reach_bonus>0&&som_weapon_short_range(st->weapon)){
        style_swing_frame=frame_number;style_cut_pending=1;
        for(unsigned i=0;i<3u;i++){
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
            style_cut_hp[i]=som_word(m+0x182);style_cut_id[i]=m[0x180];
        }
    }
    style_swing_prev=swinging;
    if(!style_cut_pending||frame_number-style_swing_frame<SOM_STYLE_CUT_FRAMES)return;
    style_cut_pending=0;
    static const int native[4]={24,28,28,34};      /* som_weapon_ranges.py */
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    for(unsigned i=0;i<3u;i++){
        if((int)i==familiar.slot)continue;
        uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
        if(!som_bun_monster_alive(m)||m[0x180]!=style_cut_id[i]||
           som_word(m+0x182)<style_cut_hp[i])continue;     /* the game's swing got it */
        if(!som_style_in_cut((int)som_bun_u16(m+2)-hx,(int)som_bun_u16(m+4)-hy,hero[0x010],
                             native[st->weapon],st->reach_bonus))continue;
        unsigned damage=perk_last_hit_damage?perk_last_hit_damage:hero[0x198]/2u+1u;
        const unsigned pending=m[0x1F1]+damage;
        m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
        som_monster_hit((unsigned)i);
        fprintf(stderr,"[som-ai] STYLE %s long cut: %u on monster %u\n",st->name,damage,i);
        break;
    }
}
/* ---- Samurai's throw (player's design, 2026-11-19) ----
 * A defensive move: holding block (R2), press the D-pad away from the
 * facing with a monster in contact, and the samurai grabs it and throws it
 * over himself: the monster flies SOM_THROW_FRAMES to the spot
 * SOM_THROW_PX behind him (open ground only, else no throw), lands for
 * pending damage +0x1F1 and is dazed (its attack cooldown +0x1ED held).
 * The game has no grab: the decomp's glove power attacks are all strikes
 * (som-decomp docs/glove-attacks.md), so the proxy moves the monster. */
#define SOM_THROW_FRAMES 12ul
#define SOM_THROW_PX 26
#define SOM_THROW_COOLDOWN 150ul
#define SOM_THROW_DAZE 90u
static int throw_slot=-1,throw_x0,throw_y0,throw_x1,throw_y1;
static unsigned long throw_start,throw_ready;
static unsigned throw_damage;
static int som_throw_back_pressed(const uint8_t *ram,uint16_t pressed){
    unsigned back;
    switch(SOM_ACT(ram)[0x010]){
    case 0x00u: back=RETRO_DEVICE_ID_JOYPAD_DOWN;break;
    case 0x01u: back=RETRO_DEVICE_ID_JOYPAD_UP;break;
    case 0x02u: back=RETRO_DEVICE_ID_JOYPAD_LEFT;break;
    case 0x82u: back=RETRO_DEVICE_ID_JOYPAD_RIGHT;break;
    default: return 0;
    }
    return (pressed&(1u<<back))!=0;
}
static int som_throw_start_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    if(!ram||throw_active||frame_number<throw_ready||som_actor_class()!=SOM_DISC_BUSHIDO||
       SOM_ACT(ram)[0x000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0)return 0;
    const uint8_t *hero=SOM_ACT(ram);
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    const int slot=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X+8,SOM_BUN_HERO_TOUCH_Y+8,
                                   familiar.slot);
    if(slot<0){fprintf(stderr,"[som-ai] THROW refused: no monster in reach\n");return 0;}
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)slot;
    const int mx=(int)som_bun_u16(m+2),my=(int)som_bun_u16(m+4);
    int tx=hx,ty=hy;
    if(abs(mx-hx)>=abs(my-hy))tx=hx+(mx>=hx?-SOM_THROW_PX:SOM_THROW_PX);
    else ty=hy+(my>=hy?-SOM_THROW_PX:SOM_THROW_PX);
    if(!som_bun_spot_open(ram,tx,ty,m[0x0B])||
       !som_move_event_free(ram,mx,my,tx,ty,m[0x0B])){
        fprintf(stderr,"[som-ai] THROW refused: no open ground behind\n");return 0;
    }
    throw_active=1;throw_slot=slot;throw_start=frame_number;
    throw_x0=mx;throw_y0=my;throw_x1=tx;throw_y1=ty;
    throw_damage=hero[0x198]/2u+disciplines.level[SOM_DISC_BUSHIDO]/2u+4u;
    throw_ready=frame_number+SOM_THROW_COOLDOWN;
    som_overlay_say(&overlay,"^Throw!",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] THROW monster %d from %d,%d to %d,%d\n",slot,mx,my,tx,ty);
    return 1;
}
static void som_throw_frame(uint8_t *ram){
    if(!throw_active)return;
    if(!ram||throw_slot<0||SOM_ACT(ram)[0x000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]){
        throw_active=0;return;
    }
    uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)throw_slot;
    if(!som_bun_monster_alive(m)){throw_active=0;return;}
    const unsigned long t=frame_number-throw_start;
    const long k=(long)(t>SOM_THROW_FRAMES?SOM_THROW_FRAMES:t),n=(long)SOM_THROW_FRAMES;
    const int x=throw_x0+(int)((throw_x1-throw_x0)*k/n),y=throw_y0+(int)((throw_y1-throw_y0)*k/n);
    if(!som_move_event_free(ram,(int)som_word(m+2),(int)som_word(m+4),x,y,m[0x0B])){
        throw_active=0;return;
    }
    m[2]=(uint8_t)x;m[3]=(uint8_t)(x>>8);m[4]=(uint8_t)y;m[5]=(uint8_t)(y>>8);
    if(m[0x1ED]<SOM_THROW_DAZE)m[0x1ED]=SOM_THROW_DAZE;
    if(t>=SOM_THROW_FRAMES){
        const unsigned pending=m[0x1F1]+throw_damage;
        m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
        som_monster_hit((unsigned)throw_slot);
        som_xp_give(SOM_DISC_BUSHIDO,SOM_XP_HIT,m[0x180],SOM_XPK_HIT,"throw");
        fprintf(stderr,"[som-ai] THROW landed: %u on monster %d\n",throw_damage,throw_slot);
        throw_active=0;
    }
}
/* Item ring records $7E:CC48 + slot (11 slots, 0xFF = empty): low nibble
 * item id, high nibble twice the count (Turbo carries up to 7). Takes one
 * of item id; the last one empties its slot and the later slots move up,
 * so the ring keeps no gap. Returns the count left, or -1 without one. */
static int som_item_take(uint8_t *ram,unsigned id){
    for(unsigned slot=0;slot<11u;slot++){
        uint8_t *item=ram+0xCC48u+slot;
        if(*item==0xFF||(*item&0x0Fu)!=id)continue;
        const unsigned code=*item>>4;
        if(code<2u||code>14u||(code&1u))return -1;      /* not a verified count */
        if(code>2u){*item=(uint8_t)(*item-0x20u);return (int)(code/2u-1u);}
        for(unsigned k=slot;k+1u<11u;k++)ram[0xCC48u+k]=ram[0xCC48u+k+1u];
        ram[0xCC48u+10u]=0xFF;
        return 0;
    }
    return -1;
}
/* Give one of item id (a found item): onto its stack (up to 7), else the
 * first empty slot. 0 when the ring has no room. */
static int som_item_give(uint8_t *ram,unsigned id){
    if(!ram||id>10u)return 0;
    for(unsigned slot=0;slot<11u;slot++){
        uint8_t *item=ram+0xCC48u+slot;
        if(*item==0xFF||(*item&0x0Fu)!=id)continue;
        const unsigned code=*item>>4;
        if(code<2u||code>12u||(code&1u))return 0;      /* full (7) or not a verified count */
        *item=(uint8_t)(*item+0x20u);
        return 1;
    }
    for(unsigned slot=0;slot<11u;slot++)
        if(ram[0xCC48u+slot]==0xFF){ram[0xCC48u+slot]=(uint8_t)(0x20u|id);return 1;}
    return 0;
}
#define som_world_item_names som_native_item_names
#define SOM_STATUS_POISON 0x2000u
/* How many of ring item id the party carries (0..7). */
static unsigned som_item_count(const uint8_t *ram,unsigned id){
    if(!ram)return 0;
    for(unsigned slot=0;slot<11u;slot++){
        const uint8_t item=ram[0xCC48u+slot];
        if(item!=0xFF&&(item&0x0Fu)==id)return (item>>4)/2u;
    }
    return 0;
}
/* Quick items (left stick). Effects as the ring applies them (som-decomp
 * item effects, som.sqlite dc_item_effects): pending HP heal is the word
 * +0x1F3 (applied capped at 999 and max HP), Royal Jam stores max HP there;
 * Walnut +50 MP through the pending MP heal +0x1F6; the Herb clears poison. */
static const char *const som_quick_names[SOM_QUICK_ITEMS]={"Candy","Chocolate","Royal Jam","Walnut","Medical Herb"};
static const char *const som_quick_short[SOM_QUICK_ITEMS]={"CA","CH","RJ","WN","MH"};
static const uint16_t som_quick_heal[SOM_QUICK_ITEMS]={100u,250u,0xFFFFu,0u,0u};
static int som_quick_use(uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS)return 0;
    const unsigned id=quick_item[who]%SOM_QUICK_ITEMS;
    uint8_t *o=ram+0xE000u+0x200u*who;
    const unsigned hp=som_word(o+0x182),max_hp=som_word(o+0x184);
    char text[48];
    if(o[0]!=1u||!hp||hp>max_hp)return 0;
    const int needed=id<3u?hp<max_hp:id==3u?o[0x186]<o[0x187]:
        ((o[0x190]|o[0x191]<<8)&SOM_STATUS_POISON)!=0;
    if(!needed){
        snprintf(text,sizeof(text),"^%s|not needed",som_quick_names[id]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);return 0;
    }
    const int left=som_item_take(ram,id);
    if(left<0){
        snprintf(text,sizeof(text),"^No %s",som_quick_names[id]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
        fprintf(stderr,"[som-ai] QUICK %s: no %s\n",som_party_names[who],som_quick_names[id]);
        return 0;
    }
    if(id<3u){
        const unsigned pending=som_word(o+0x1F3);
        const unsigned want=som_quick_heal[id]==0xFFFFu?max_hp:pending+som_quick_heal[id];
        som_put_word(o+0x1F3,(uint16_t)(want>999u?999u:want));
    }else if(id==3u){
        const unsigned mp=o[0x1F6]+50u;o[0x1F6]=(uint8_t)(mp>0xFFu?0xFFu:mp);
    }else o[0x191]=(uint8_t)(o[0x191]&~(SOM_STATUS_POISON>>8));
    snprintf(text,sizeof(text),"^%s!|%d left",som_quick_names[id],left);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] QUICK %s uses %s: %d left\n",som_party_names[who],som_quick_names[id],left);
    return 1;
}
/* Per frame, each player's left stick on the hero that pad drives, edges
 * only: Up uses the quick item, Left/Right switch it, Down switches the throw
 * (the GEAR page's Y row, for classes with a choice). Field play only, never
 * while a proxy menu holds the pad. */
static void som_quick_frame(uint8_t *ram){
    static uint8_t previous[2];
    uint8_t now[2]={som_left_stick(0),som_left_stick(1)};
    const int field=ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&ram[0xD0]==0u&&ram[0x7D]!=1u&&
        !ring_ai_enabled&&!som_manual_disciplines&&!menu_hold_until_release;
    for(unsigned seat=0;seat<2u&&field;seat++){
        const uint8_t pressed=(uint8_t)(now[seat]&~previous[seat]);
        if(!pressed)continue;
        const unsigned who=seat?som_pad2_member(ram):som_pad1_member_in(ram);
        if(who>=SOM_PARTY_MEMBERS||ram[0xE000u+0x200u*who]!=1u)continue;
        char text[48];
        if(pressed&SOM_STICK_UP)som_quick_use(ram,who);
        else if(pressed&(SOM_STICK_LEFT|SOM_STICK_RIGHT)){
            quick_item[who]=(uint8_t)((quick_item[who]+((pressed&SOM_STICK_LEFT)?SOM_QUICK_ITEMS-1u:1u))%SOM_QUICK_ITEMS);
            som_gear_save();
            const unsigned id=quick_item[who];
            snprintf(text,sizeof(text),"^%s|%u carried",som_quick_names[id],som_item_count(ram,id));
            som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
            fprintf(stderr,"[som-ai] QUICK %s item: %s (%u)\n",som_party_names[who],som_quick_names[id],
                    som_item_count(ram,id));
        }else if(pressed&SOM_STICK_DOWN){
            const unsigned cls=som_disc_member_class(&disciplines,who),n=som_gear_throw_count(cls);
            if(n>1u){
                gear_throw[cls]=(uint8_t)((gear_throw[cls]+1u)%n);
                som_gear_save();
                snprintf(text,sizeof(text),"^%s",som_gear_throws[cls][gear_throw[cls]]);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
                fprintf(stderr,"[som-ai] QUICK %s throws: %s\n",som_party_names[who],som_gear_throws[cls][gear_throw[cls]]);
            }
        }
    }
    previous[0]=now[0];previous[1]=now[1];
}
/* Ammunition of a hero's class for the HUD: letter and count, -1 none. */
static int som_quick_ammo(unsigned who,unsigned cls,char *letter){
    if(who>=SOM_PARTY_MEMBERS)return -1;
    if(cls==SOM_DISC_NINJUTSU){*letter='S';return shuriken_pouch[who];}
    if(cls==SOM_DISC_ARCHERY){*letter='J';return ammo_javelins[who];}
    if(cls==SOM_DISC_ARTIFICER){*letter='B';return ammo_bombs[who];}
    if(cls==SOM_DISC_HUNTER){*letter='H';return ammo_holy[who];}
    return -1;
}
/* Field play with the party's object active: objects live, hit and block. */
static uint8_t *som_world_ram(void){
    uint8_t *ram=som_live_wram();
    return ram&&ram[0xE000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&ram[0x7D]!=1?ram:NULL;
}
/* Every picture, once, from the player's ROM (som_object_art.h). */
static void som_world_art(void){
    if(barrel_art_tried)return;
    barrel_art_tried=1;
    if(!som_obj_art_barrel(&barrel_art,som_rom_at(SOM_BARREL_ROM,SOM_BARREL_BYTES),SOM_BARREL_FNV))
        fprintf(stderr,"[som-ai] WORLD barrel art not found at %06X (another ROM?): barrels hidden\n",
                SOM_BARREL_ROM);
    if(som_obj_art_chest(&obj_art[SOM_OBJ_KIND_CHEST],som_rom_at(SOM_CHEST_ROM,SOM_CHEST_BYTES),SOM_CHEST_FNV)){
        /* open: the lid (top 8 rows) lifted 4 px over a dark inside */
        chest_open_art=obj_art[SOM_OBJ_KIND_CHEST];
        const int top=SOM_OBJ_ART_H-24;
        memset(chest_open_art.px,0,sizeof(chest_open_art.px));
        for(int y=0;y<24;y++)for(int x=0;x<SOM_OBJ_ART_W;x++){
            const uint8_t v=obj_art[SOM_OBJ_KIND_CHEST].px[top+y][x];
            if(y<8){if(v)chest_open_art.px[top+y-4][x]=v;}
            else chest_open_art.px[top+y][x]=v;
        }
        for(int y=top+4;y<top+8;y++)for(int x=2;x<SOM_OBJ_ART_W-2;x++)
            if(obj_art[SOM_OBJ_KIND_CHEST].px[top+8][x])chest_open_art.px[y][x]=1u;
        som_objart_finish(&chest_open_art);
    }else fprintf(stderr,"[som-ai] WORLD chest art not found at %06X (another ROM?): chests hidden\n",SOM_CHEST_ROM);
    const uint8_t *icons=som_rom_at(SOM_ICON_ROM+96u*SOM_ICON_ITEM_FIRST,SOM_ITEM_ICON_BYTES);
    const uint8_t *colours=som_rom_at(SOM_ICON_COLOURS_ROM+10u*SOM_ICON_COLOUR_FIRST,SOM_ICON_COLOUR_BYTES);
    if(icons&&colours&&som_obj_fnv(icons,SOM_ITEM_ICON_BYTES)==SOM_ICON_FNV){
        for(unsigned i=0;i<SOM_NATIVE_ITEMS;i++)som_obj_art_icon(&item_art[i],icons,colours,i);
    }else fprintf(stderr,"[som-ai] WORLD item icons not found at %06X (another ROM?): items hidden\n",SOM_ICON_ROM);
    som_obj_art_placeholder(&obj_art[SOM_OBJ_KIND_STONE],SOM_OBJ_KIND_STONE);
    som_obj_art_placeholder(&obj_art[SOM_OBJ_KIND_CRATE],SOM_OBJ_KIND_CRATE);
    som_obj_art_placeholder_lit(&obj_art[SOM_OBJ_KIND_CANDLE],SOM_OBJ_KIND_CANDLE,1);
    som_obj_art_placeholder_lit(&candle_dark_art,SOM_OBJ_KIND_CANDLE,0);
    som_obj_art_placeholder_lit(&obj_art[SOM_OBJ_KIND_LANTERN],SOM_OBJ_KIND_LANTERN,1);
    som_obj_art_placeholder_lit(&lantern_dark_art,SOM_OBJ_KIND_LANTERN,0);
    som_obj_art_placeholder_lit(&obj_art[SOM_OBJ_KIND_TORCH],SOM_OBJ_KIND_TORCH,1);
    som_obj_art_placeholder_lit(&torch_dark_art,SOM_OBJ_KIND_TORCH,0);
    som_obj_art_placeholder_lit(&obj_art[SOM_OBJ_KIND_CAMPFIRE],SOM_OBJ_KIND_CAMPFIRE,1);
    som_obj_art_placeholder_lit(&campfire_dark_art,SOM_OBJ_KIND_CAMPFIRE,0);
    som_obj_art_placeholder(&obj_art[SOM_OBJ_KIND_FIREWOOD],SOM_OBJ_KIND_FIREWOOD);
    som_obj_art_placeholder(&obj_art[SOM_OBJ_KIND_BAG],SOM_OBJ_KIND_BAG);
}
static const SomObjArt *som_world_art_of(const SomWorldObject *o){
    som_world_art();
    switch(o->kind){
    case SOM_OBJ_KIND_BARREL:return &barrel_art;
    case SOM_OBJ_KIND_CHEST:return (o->flags&SOM_OBJF_OPEN)&&chest_open_art.ready?&chest_open_art:&obj_art[SOM_OBJ_KIND_CHEST];
    case SOM_OBJ_KIND_ITEM:return &item_art[o->item<SOM_NATIVE_ITEMS?o->item:0u];
    case SOM_OBJ_KIND_CANDLE:return (o->flags&SOM_OBJF_LIT)?&obj_art[o->kind]:&candle_dark_art;
    case SOM_OBJ_KIND_LANTERN:return (o->flags&SOM_OBJF_LIT)?&obj_art[o->kind]:&lantern_dark_art;
    case SOM_OBJ_KIND_TORCH:return (o->flags&SOM_OBJF_LIT)?&obj_art[o->kind]:&torch_dark_art;
    case SOM_OBJ_KIND_CAMPFIRE:return (o->flags&SOM_OBJF_LIT)?&obj_art[o->kind]:&campfire_dark_art;
    default:return o->kind<SOM_OBJ_PLAYABLE_KINDS?&obj_art[o->kind]:&barrel_art;
    }
}
/* Display name: "Candy", "chest", "stone (placeholder)". */
static const char *som_world_name(const SomWorldObject *o,char *buf,size_t cap){
    if(o->kind==SOM_OBJ_KIND_ITEM&&o->item<SOM_NATIVE_ITEMS)return som_native_item_names[o->item];
    const SomObjDef *d=som_obj_def(o->kind);
    snprintf(buf,cap,"%s%s",d->name,d->art==SOM_ART_PLACEHOLDER?" (placeholder)":"");
    return buf;
}
/* A party member as the dispatcher sees them: place, facing, strength.
 * Everyone lifts up to 120 (stones, crates, items); the Monk up to 220
 * (barrels, chests). */
static SomObjActor som_world_actor_of(const uint8_t *ram,unsigned who){
    const uint8_t *h=ram+0xE000u+0x200u*who;
    SomObjActor a;memset(&a,0,sizeof(a));
    a.who=who;a.map=som_word(ram+0xDC);a.layer=(h[0x0B]&0x80u)?1u:0u;
    a.x=(int32_t)som_word(h+2);a.y=(int32_t)som_word(h+4);
    const unsigned f=h[0x10];
    a.dx=f==0x02u?1:f==0x82u?-1:0;a.dy=f==0x01u?1:f==0x00u?-1:0;
    if(!a.dx&&!a.dy)a.dy=1;
    a.strength=som_disc_member_class(&disciplines,who)==SOM_DISC_MARTIAL_ARTS?220u:120u;
    return a;
}
static int som_world_give_item(void *ctx,unsigned item){return som_item_give((uint8_t*)ctx,item);}
/* One action of member `who`, said on screen and in the log. */
static SomObjResult som_world_do(uint8_t *ram,unsigned who,uint32_t id,SomObjAction act,uint32_t target){
    const SomObjActor a=som_world_actor_of(ram,who);
    const SomObjBridge bridge={ram,som_world_give_item};
    SomWorldObject *o=som_world_find(&world,id);
    char name[40]="?",buf[40];
    if(o)snprintf(name,sizeof(name),"%s",som_world_name(o,buf,sizeof(buf)));
    const SomObjResult r=som_object_interact(&world,&a,id,act,target,&bridge);
    char text[80];
    if(r==SOM_OBJ_OK)snprintf(text,sizeof(text),"^%s|%s",name,som_obj_action_names[act]);
    else snprintf(text,sizeof(text),"^%s: %s|%s",name,som_obj_action_names[act],som_obj_result_names[r]);
    if(act!=SOM_OBJACT_THROW||r!=SOM_OBJ_OK)som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    char into[24]="";
    if(target)snprintf(into,sizeof(into)," into %lu",(unsigned long)target);
    fprintf(stderr,"[som-ai] WORLD %s %s object %lu (%s)%s: %s\n",som_party_names[who%3u],
            som_obj_action_names[act],(unsigned long)id,name,into,som_obj_result_names[r]);
    if(r==SOM_OBJ_OK)som_world_touch(&world);
    return r;
}
/* The one interact button (L2 + A): whatever fits now (som_object_context). */
static int som_world_interact(uint8_t *ram,unsigned who){
    if(!ram||who>2u)return 0;
    if(!world_loaded)som_world_file_load();
    const SomObjActor a=som_world_actor_of(ram,who);
    uint32_t id=0,target=0;
    const SomObjAction act=som_object_context(&world,&a,&id,&target);
    if(act==SOM_OBJACT_NONE){
        SomWorldObject *near=som_world_reachable(&world,&a,0);
        if(!near)return 0;
        som_world_do(ram,who,near->id,SOM_OBJACT_PICKUP,0);   /* says why not (too heavy, ...) */
        return 1;
    }
    som_world_do(ram,who,id,act,target);
    return 1;
}
/* Pad 1 through the object layer: L2 + A interacts; B throws what the
 * hero carries (and never swings while carrying). The buttons taken stay
 * hidden from the game and the other moves until released. */
static uint16_t som_world_pad(uint16_t raw){
    const uint16_t a_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_A),b_bit=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_B);
    const uint16_t l2=(uint16_t)(1u<<RETRO_DEVICE_ID_JOYPAD_L2);
    const uint16_t pressed=(uint16_t)(raw&~world_raw_last);
    world_raw_last=raw;
    world_hidden_buttons&=raw;                          /* released: the game gets them back */
    uint8_t *ram=som_world_ram();
    if(!ram||ring_ai_enabled)return (uint16_t)(raw&~world_hidden_buttons);
    const unsigned who=som_pad1_member_in(ram);
    if(who>2u)return (uint16_t)(raw&~world_hidden_buttons);
    if(!world_loaded)som_world_file_load();
    if((raw&l2)&&(pressed&a_bit)&&som_world_interact(ram,who))world_hidden_buttons|=a_bit;
    SomWorldObject *held=som_world_held(&world,who);
    if(held&&(raw&b_bit)){
        world_hidden_buttons|=b_bit;
        if(pressed&b_bit)som_world_do(ram,who,held->id,SOM_OBJACT_THROW,0);
    }
    return (uint16_t)(raw&~world_hidden_buttons);
}
/* Before the emulated frame: where every actor stood (for collision). */
static void som_world_frame_before(void){
    uint8_t *ram=som_world_ram();
    if(!ram){memset(world.pvalid,0,sizeof(world.pvalid));return;}
    if(!world_loaded)som_world_file_load();
    som_world_before(&world,ram);
}
/* Contents of a broken object, once; retried while the ring is full. */
static void som_world_release(uint8_t *ram,SomWorldObject *o){
    if(o->state!=SOM_OBJ_DESTROYED||o->released||o->contents==SOM_OBJ_NONE)return;
    if(!som_item_give(ram,o->contents)){
        if(frame_number-o->broke_at==1ul)som_overlay_say(&overlay,"^No room|in the item ring",SOM_MESSAGE_FRAMES);
        return;
    }
    o->released=1;som_world_touch(&world);
    char text[48];
    snprintf(text,sizeof(text),"^Found|%s",som_world_item_names[o->contents%11u]);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
    fprintf(stderr,"[som-ai] WORLD object %lu gave %s\n",(unsigned long)o->id,som_world_item_names[o->contents%11u]);
}
/* The environment of a thrown object: walls from the map's own tile kinds,
 * monsters from the game's monster slots (never the familiar). */
static int som_world_env_open(void *ctx,int x,int y,unsigned layer){
    const uint8_t *ram=(const uint8_t*)ctx;
    const int w=(int)som_word(ram+0xC0),h=(int)som_word(ram+0xC2);
    if(x<4||y<4||x>w-4||y>h-4)return 0;
    return som_bun_tile_open(ram,x,y,layer?0x80u:0u);
}
static int som_world_env_monster(void *ctx,int x,int y,unsigned layer){
    const uint8_t *ram=(const uint8_t*)ctx;
    for(int slot=0;slot<3;slot++){
        if(slot==familiar.slot)continue;
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+(unsigned)slot*SOM_BUN_OBJECT;
        if(!som_bun_monster_alive(m)||((m[0x0B]&0x80u)?1u:0u)!=layer)continue;
        const int mx=(int)som_word(m+2),my=(int)som_word(m+4);
        if(abs(mx-x)<=12&&y>=my-24&&y<=my+6)return slot;
    }
    return -1;
}
/* Damage a thrown object does: its weight and the thrower's strength
 * (power +0x198), like the Samurai's throw. */
static unsigned som_world_throw_damage(const uint8_t *ram,const SomWorldObject *o,unsigned who){
    const uint8_t *h=ram+0xE000u+0x200u*(who%3u);
    return 2u+som_obj_def(o->kind)->weight/20u+h[0x198]/4u;
}
/* ---- Semantic recognition and population (som_tile_semantics.h,
 * som_population.h): once per map load, from the map the game holds. ---- */
static SomSemIndex sem_index;
static unsigned sem_map=0x10000u,sem_pop_map=0x10000u;
static unsigned long sem_map_frame;
static unsigned long sem_cost_us;                   /* last recognition + population, wall clock */
static unsigned som_sem_tileset(unsigned map){
    const uint8_t *ptr=som_rom_at(0xC87000u+2u*(map&0x1FFu),2u);
    if(!ptr)return 0xFFu;
    const uint8_t *h=som_rom_at(0xC80000u+(unsigned)(ptr[0]|ptr[1]<<8),8u);
    return h?h[2]&0x3Fu:0xFFu;
}
static int som_sem_view(const uint8_t *ram,SomSemMap *m){
    memset(m,0,sizeof(*m));
    m->map=som_word(ram+0xDC)&0x1FFu;
    m->tileset=som_sem_tileset(m->map);
    m->walk_layer=(ram[0xE00B]&0x80u)?2u:1u;
    unsigned w=som_word(ram+0xC0),h=som_word(ram+0xC2);
    if(som_word(ram+0xC4)>w)w=som_word(ram+0xC4);
    if(som_word(ram+0xC6)>h)h=som_word(ram+0xC6);
    m->w=w/16u>128u?128u:w/16u;m->h=h/16u>128u?128u:h/16u;
    m->ids[0]=ram+0x10000u;m->ids[1]=ram+0x14000u;
    m->attr[0]=ram+0x1B800u;m->attr[1]=ram+0x1BC00u;
    return m->tileset!=0xFFu&&m->w&&m->h;
}
static void som_sem_actors(const uint8_t *ram,SomPopActors *act){
    act->count=0;
    for(unsigned k=0;k<SOM_OBJ_ACTORS&&act->count<16u;k++){
        const uint8_t *a=ram+0xE000u+0x200u*k;
        if(a[0]!=1u)continue;
        act->x[act->count]=(int32_t)som_word(a+2);act->y[act->count]=(int32_t)som_word(a+4);act->count++;
    }
}
/* Recognise the map once it has settled (45 frames: actors placed), again
 * only when its pieces change (checked every 30 frames), and populate it. */
static void som_eco_map_entered(unsigned map,const SomSemMap *m);
static void som_world_semantics(uint8_t *ram,unsigned map){
    if(world_repopulate){world_repopulate=0;sem_pop_map=0x10000u;}
    if(map!=sem_map){sem_map=map;sem_map_frame=frame_number;return;}
    if(frame_number-sem_map_frame<45ul)return;
    SomSemMap m;
    const int fresh=sem_index.map!=map||sem_pop_map!=map;
    if(!fresh&&(frame_number%30ul))return;
    if(!som_sem_view(ram,&m))return;
    if(!fresh&&som_sem_checksum(&m)==sem_index.checksum)return;
    struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);
    som_sem_build(&sem_index,&m);
    SomPopActors actors;som_sem_actors(ram,&actors);
    const unsigned profile=som_pop_profile_auto(m.map,m.tileset,som_rom&&som_eco_combat_map(som_rom,som_rom_size,m.map));
    SomPopReport rep;
    som_population_run(&world,&m,&sem_index,profile,world.seed,&actors,&rep);
    if(fresh)som_eco_map_entered(map,&m);
    sem_pop_map=map;
    clock_gettime(CLOCK_MONOTONIC,&t1);
    sem_cost_us=(unsigned long)((t1.tv_sec-t0.tv_sec)*1000000L+(t1.tv_nsec-t0.tv_nsec)/1000L);
    fprintf(stderr,"[som-ai] SEMANTIC map %u tileset %u walk layer %u: %u tables %u counters %u beds %u chairs %u wall feet"
            " (%u anchors, scan %u)\n",m.map,m.tileset,m.walk_layer,som_sem_count(&sem_index,SOM_SEM_TABLE),
            som_sem_count(&sem_index,SOM_SEM_COUNTER),som_sem_count(&sem_index,SOM_SEM_BED),
            som_sem_count(&sem_index,SOM_SEM_CHAIR),som_sem_count(&sem_index,SOM_SEM_WALL_FOOT),
            sem_index.count,sem_index.recognitions);
    fprintf(stderr,"[som-ai] POPULATE map %u profile %s: made %u, kept %u, rolled out %u, refused for paths %u,"
            " full %u (%lu us)\n",m.map,som_pop_names[profile<SOM_POP_COUNT?profile:0],rep.made,rep.kept,
            rep.rolled_out,rep.refused_nav,rep.refused_full,sem_cost_us);
}
/* Burning objects and lit features as lights in the frame's one light scene
 * (som_light.h): the picture and the stealth exposure both read it. The
 * nearest to the lead hero first when there are more than slots left. */
static void som_world_lights(const uint8_t *ram,int ox,int oy,unsigned map){
    if(!world_loaded)return;
    int lx[SOM_OBJ_MAX],ly[SOM_OBJ_MAX];long ld[SOM_OBJ_MAX];uint8_t lp[SOM_OBJ_MAX];unsigned n=0;
    const uint8_t *lead=ram+0xE000u+0x200u*som_pad1_member_in(ram);
    const int hx=(int)som_word(lead+2),hy=(int)som_word(lead+4);
    for(unsigned i=0;i<SOM_OBJ_MAX&&n<SOM_OBJ_MAX;i++){
        const SomWorldObject *o=&world.obj[i];
        if(o->map!=map||!som_obj_shining(&world,o))continue;
        int x=(int)o->x,y=(int)o->y-8;
        if(o->where==SOM_AT_HELD){
            const uint8_t *h=ram+0xE000u+0x200u*(o->holder%3u);
            x=(int)som_word(h+2);y=(int)som_word(h+4)-30;
        }else if(o->where==SOM_AT_FLYING)y-=(int)(o->fz>>4);
        const SomLightPresetDef *p=&som_light_presets[som_obj_def(o->kind)->light];
        const int sx=ox+x,sy=oy+y;
        if(sx<-p->radius||sy<-p->radius||sx>256+p->radius||sy>224+p->radius)continue;   /* cannot reach the view */
        lx[n]=sx;ly[n]=sy;lp[n]=som_obj_def(o->kind)->light;
        ld[n]=(long)(x-hx)*(x-hx)+(long)(y-hy)*(y-hy)+(long)i;n++;
    }
    for(unsigned i=0;i<sem_index.count&&sem_index.map==map&&n<SOM_OBJ_MAX;i++){
        const SomSemAnchor *a=&sem_index.a[i];
        if(!a->light)continue;
        const int x=(int)a->tx*16+(int)a->tw*8,y=(int)a->ty*16+(int)a->th*8;
        lx[n]=ox+x;ly[n]=oy+y;lp[n]=a->light;ld[n]=(long)(x-hx)*(x-hx)+(long)(y-hy)*(y-hy);n++;
    }
    while(light_scene.count<SOM_LIGHT_MAX){
        unsigned best=n;
        for(unsigned i=0;i<n;i++)if(lp[i]&&(best==n||ld[i]<ld[best]))best=i;
        if(best==n)break;
        const SomLightPresetDef *p=&som_light_presets[lp[best]];
        const int flicker=p->flicker?(int)((frame_number/4ul+best*13ul)*2654435761ul>>28)%(p->flicker+1):0;
        som_light_add(&light_scene,lx[best],ly[best],p->radius+flicker,p->r,p->g,p->b);
        lp[best]=0;
    }
}
/* A save loaded: the game passes a load screen (7E:00E4 = 0: the title,
 * the file select, the reload after a game over) and then reaches field
 * play. A map change never sets E4 to 0 (it runs modes 3 and 4, measured
 * 2026-12-02), so this fires once per load and never on a door. */
static void som_world_load_watch(void){
    const uint8_t *ram=som_live_wram();
    if(!ram)return;
    if(ram[0xE4]==0u){world_seen_load_screen=1;return;}
    if(!world_seen_load_screen||ram[0xE000]!=1u||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u)return;
    world_seen_load_screen=0;
    const uint8_t *sram=backend_retro_get_memory_data?(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM):NULL;
    const size_t sram_size=backend_retro_get_memory_size?backend_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM):0;
    const int slot=som_prog_slot_in_play(ram,sram,sram_size);
    som_world_on_load(slot>=0?som_prog_slot_fingerprint(sram,(unsigned)slot):0u);
}
/* After the frame: the game's weapon boxes reach objects, objects block,
 * carried ones follow, thrown ones fly, contents are given, changes saved. */
/* Idle AI companions pick up native items lying beside them (loot,
 * population items) into the ring, twice a second at most. */
#define SOM_GATHER_RADIUS 24
#define SOM_GATHER_REFUSED 16
static uint32_t gather_refused[SOM_GATHER_REFUSED];   /* not tried again on this map (ring full...) */
static unsigned gather_refused_map=0xFFFFu;
static int som_gather_was_refused(uint32_t id){
    for(unsigned i=0;i<SOM_GATHER_REFUSED;i++)if(gather_refused[i]==id)return 1;
    return 0;
}
static void som_world_gather_frame(uint8_t *ram){
    if(ring_ai_enabled||frame_number%30ul!=0ul||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||ram[0x7D]==1)return;
    const unsigned map=som_word(ram+0xDC);
    if(map!=gather_refused_map){memset(gather_refused,0,sizeof(gather_refused));gather_refused_map=map;}
    for(unsigned who=1;who<SOM_PARTY_MEMBERS;who++){
        /* AI-owned, on the map and standing (som_ally_idle: actor present,
         * joined, alive, no swing, no hit reaction, no status lock). An
         * earlier version dropped the presence test after measuring +0x000 = 0
         * on rabites.state, whose "girl" has stats but no actor on the map
         * (not joined yet); in a full party (Link save, 2026-12-04) it is 1. */
        if(!som_companion_ai_owned(ram,who)||!som_ally_idle(ram,who))continue;
        const SomObjActor a=som_world_actor_of(ram,who);
        SomObjActor t;
        const uint32_t id=som_obj_gather_pick(&world,&a,SOM_GATHER_RADIUS,&t);
        if(!id||som_gather_was_refused(id))continue;
        SomWorldObject *o=som_world_find(&world,id);
        char buf[40];const char *name=o?som_world_name(o,buf,sizeof(buf)):"?";
        char keep[40];snprintf(keep,sizeof(keep),"%s",name);
        const SomObjBridge bridge={ram,som_world_give_item};
        const SomObjResult r=som_object_interact(&world,&t,id,SOM_OBJACT_PICKUP,0,&bridge);
        fprintf(stderr,"[som-ai] WORLD %s gathers object %lu (%s): %s\n",som_party_names[who],
                (unsigned long)id,keep,som_obj_result_names[r]);
        if(r!=SOM_OBJ_OK){                              /* once a map; the oldest goes when full */
            memmove(gather_refused+1,gather_refused,sizeof(gather_refused)-sizeof(gather_refused[0]));
            gather_refused[0]=id;
        }
        if(r==SOM_OBJ_OK){
            char text[64];snprintf(text,sizeof(text),"^%s|picked up %s",som_party_names[who],keep);
            som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
            som_world_touch(&world);
        }
        return;                                       /* one a tick */
    }
}
static void som_world_frame_after(void){
    som_world_load_watch();
    uint8_t *ram=som_world_ram();
    if(!ram){memset(world_swings.live,0,sizeof(world_swings.live));som_fx_step(&world_fx,frame_number);return;}
    if(!world_loaded)som_world_file_load();
    const unsigned map=som_word(ram+0xDC);
    if(map!=world_map){
        world_map=map;som_fx_clear(&world_fx);memset(world_swings.live,0,sizeof(world_swings.live));
        som_world_compact(&world,frame_number);
        const SomWorldPaging pg=som_world_enter_map(&world,map);
        if(world_debug||pg.left)
            fprintf(stderr,"[som-ai] WORLD map %u: %u objects archived, %u brought back%s (%u active, %u archived)\n",
                    map,pg.out,pg.in,pg.left?", some left archived: slots full":"",som_world_active_count(&world),world.archived);
        som_world_file_save_due(1);
    }else if(frame_number%60ul==0ul)som_world_compact(&world,frame_number);
    som_world_gather_frame(ram);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *h=ram+0xE000u+0x200u*who;
        if(h[0]==1u)som_world_carry(&world,who,map,(h[0x0B]&0x80u)?1u:0u,(int32_t)som_word(h+2),(int32_t)som_word(h+4));
    }
    som_world_semantics(ram,map);
    som_world_collide(&world,ram,map);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        SomEnvAttack a;
        const unsigned cls=som_disc_member_class(&disciplines,who);
        if(!som_env_attack_of(ram,who,cls,&world_swings,&a))continue;
        if(som_world_held(&world,who))continue;          /* hands full: no swing reaches objects */
        SomWorldObject *hit[4];uint8_t result[4];
        const unsigned n=som_world_attack(&world,map,&a,frame_number,hit,result,4u);
        for(unsigned i=0;i<n&&i<4u;i++){
            SomWorldObject *o=hit[i];
            if(world_debug)
                fprintf(stderr,"[som-ai] WORLD %s (%s, weapon type %u) hit object %lu (%s %s): %s, durability %u/%u\n",
                        som_party_names[who],cls<SOM_DISCIPLINE_COUNT?som_discipline_names[cls]:"no class",
                        (unsigned)a.weapon_type,(unsigned long)o->id,som_material(o->material)->name,
                        som_obj_kind(o->kind)->name,result[i]==SOM_HIT_DESTROYED?"destroyed":
                        result[i]==SOM_HIT_DAMAGED?"damaged":"no effect",
                        (unsigned)o->durability,(unsigned)o->max_durability);
            if(result[i]==SOM_HIT_RESISTED)continue;
            som_bun_boom(bunshin_booms,(int)o->x,(int)o->y-14,2,frame_number);   /* the hit puff */
            if(result[i]==SOM_HIT_DESTROYED){
                const SomObjArt *art=som_world_art_of(o);
                if(art->ready)som_fx_shatter(&world_fx,o,art,frame_number);
                som_cam_impact(&camera,40u,100u);
                fprintf(stderr,"[som-ai] WORLD object %lu (%s) destroyed by %s\n",(unsigned long)o->id,
                        som_obj_kind(o->kind)->name,som_party_names[who]);
            }
        }
    }
    if(som_world_flying(&world,map)){
        const SomObjEnv env={ram,som_world_env_open,som_world_env_monster};
        SomFlightEvent ev[8];
        const unsigned n=som_world_flight_step(&world,map,&env,frame_number,ev,8u);
        for(unsigned i=0;i<n;i++){
            SomWorldObject *o=som_world_find(&world,ev[i].object);
            if(!o)continue;
            const unsigned who=ev[i].thrower%3u;
            if(ev[i].what&SOM_FLY_MONSTER){
                uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)ev[i].monster;
                const unsigned dmg=som_world_throw_damage(ram,o,who);
                const unsigned pending=m[0x1F1]+dmg;
                m[0x1F1]=(uint8_t)(pending>0xFFu?0xFFu:pending);
                som_monster_hit((unsigned)ev[i].monster);
                monster_hit_who[ev[i].monster]=who;           /* the thrower, not the acting hero */
                som_bun_boom(bunshin_booms,(int)som_word(m+2),(int)som_word(m+4)-12,2,frame_number);
                fprintf(stderr,"[som-ai] WORLD %s threw object %lu (%s) at monster %d: %u damage\n",
                        som_party_names[who],(unsigned long)o->id,som_obj_kind(o->kind)->name,ev[i].monster,dmg);
            }
            if(ev[i].what&SOM_FLY_OBJECT){
                SomWorldObject *t=som_world_find(&world,ev[i].struck);
                fprintf(stderr,"[som-ai] WORLD thrown object %lu struck object %lu: %s\n",(unsigned long)o->id,
                        (unsigned long)ev[i].struck,ev[i].struck_result==SOM_HIT_DESTROYED?"destroyed":
                        ev[i].struck_result==SOM_HIT_DAMAGED?"damaged":"no effect");
                if(t&&ev[i].struck_result==SOM_HIT_DESTROYED){
                    const SomObjArt *art=som_world_art_of(t);
                    if(art->ready)som_fx_shatter(&world_fx,t,art,frame_number);
                }
                if(t&&ev[i].struck_result!=SOM_HIT_NONE)som_bun_boom(bunshin_booms,(int)t->x,(int)t->y-12,2,frame_number);
            }
            if(ev[i].what&SOM_FLY_BROKE){
                const SomObjArt *art=som_world_art_of(o);
                if(art->ready)som_fx_shatter(&world_fx,o,art,frame_number);
            }
            if(ev[i].what&SOM_FLY_LANDED)
                fprintf(stderr,"[som-ai] WORLD object %lu (%s) landed at %ld,%ld%s\n",(unsigned long)o->id,
                        som_obj_kind(o->kind)->name,(long)o->x,(long)o->y,
                        (ev[i].what&SOM_FLY_WALL)?" (wall)":"");
        }
    }
    for(unsigned i=0;i<SOM_OBJ_MAX;i++)
        if(world.obj[i].map==map)som_world_release(ram,&world.obj[i]);
    som_fx_step(&world_fx,frame_number);
    som_world_file_save_due(0);
}
/* Draw this map's objects and debris into the native-space frame. */
/* At most this many objects are drawn a frame: carried and flying ones
 * always, then solid ones nearest the pad-1 hero, then the rest nearest
 * him. A9 cost of 16: about 0.5 ms (1 ms HD) against 2 ms (4.5 ms HD) for
 * all 64. An on-screen object left undrawn is marked `undrawn` and does not
 * block (no invisible walls); it can still be hit and picked up. */
#define SOM_OBJ_DRAW_MAX 16u
static unsigned world_culled_logged;
static void som_world_draw(uint8_t *frame,unsigned width,unsigned height,size_t pitch,
                           const uint8_t *depth,unsigned depth_pitch){
    const uint8_t *ram=som_live_wram();
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||!world_loaded)return;
    const unsigned map=som_word(ram+0xDC);
    int any=som_fx_active(&world_fx)!=0;
    for(unsigned i=0;i<SOM_OBJ_MAX&&!any;i++)
        any=world.obj[i].state!=SOM_OBJ_FREE&&world.obj[i].map==map&&world.obj[i].where!=SOM_AT_INSIDE;
    if(!any)return;
    som_world_art();
    SomFxTarget t={frame,width,height,pitch,pixel_format,width>=512u?2u:1u,height>=400u?2u:1u,
                   depth,depth_pitch,NULL,0,0};
    /* the party HUD (portraits in OAM, som_disciplines.h): objects stop at
     * its top row, as the game's own sprites do under the HUD */
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        int px,py;
        if(som_hud_member_portrait(ram,who,&px,&py)&&(t.clip_y==0||py-2<t.clip_y))t.clip_y=py-2;
    }
    const unsigned vw=width/t.sx,vh=height/t.sy;
    /* choose what to draw: on screen, held/flying first, then nearest the hero */
    uint8_t pick[SOM_OBJ_MAX];uint32_t key[SOM_OBJ_MAX];unsigned seen=0;
    const uint8_t *hero=ram+0xE000u+0x200u*som_pad1_member_in(ram);
    const int hx=(int)som_word(hero+2),hy=(int)som_word(hero+4);
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        SomWorldObject *o=&world.obj[i];
        pick[i]=0;o->undrawn=0;
        if(o->state==SOM_OBJ_FREE||o->map!=map||o->where==SOM_AT_INSIDE)continue;
        const unsigned cam=o->layer?0xACu:0xA8u;
        const int fx=(int)(int16_t)(uint16_t)(o->x-(int32_t)som_word(ram+cam));
        const int fy=(int)(int16_t)(uint16_t)(o->y-(int32_t)som_word(ram+cam+2u));
        if(fx<-32||fy<-8||fx>(int)vw+32||fy>(int)vh+80)continue;     /* off screen */
        const int dx=(int)o->x-hx,dy=(int)o->y-hy;
        const uint32_t d=(uint32_t)(dx*dx+dy*dy);
        const uint32_t near=d>0x7FFFFFF0u?0x7FFFFFF0u:d;
        key[i]=(o->where==SOM_AT_HELD||o->where==SOM_AT_FLYING)?0u:
               1u+near+((som_obj_caps(o)&SOM_OBJ_SOLID)?0u:0x80000000u);      /* solid ones first */
        pick[i]=1;seen++;
    }
    if(seen>SOM_OBJ_DRAW_MAX){                           /* drop the farthest until the cap */
        for(unsigned drop=seen-SOM_OBJ_DRAW_MAX;drop;drop--){
            unsigned far=SOM_OBJ_MAX;
            for(unsigned i=0;i<SOM_OBJ_MAX;i++)if(pick[i]&&(far==SOM_OBJ_MAX||key[i]>key[far]))far=i;
            pick[far]=0;world.obj[far].undrawn=1u;
        }
        if(world_culled_logged!=seen){
            world_culled_logged=seen;
            fprintf(stderr,"[som-ai] WORLD %u objects on screen: drawing the nearest %u\n",seen,SOM_OBJ_DRAW_MAX);
        }
    }
    for(unsigned i=0;i<SOM_OBJ_MAX;i++){
        if(!pick[i])continue;
        const SomWorldObject *o=&world.obj[i];
        const unsigned cam=o->layer?0xACu:0xA8u;
        int fx=(int)(int16_t)(uint16_t)(o->x-(int32_t)som_word(ram+cam));
        int fy=(int)(int16_t)(uint16_t)(o->y-(int32_t)som_word(ram+cam+2u));
        const SomObjArt *art=som_world_art_of(o);
        if(o->where==SOM_AT_HELD){                       /* over the carrier's head, in front of all */
            if(som_obj_live(o))som_fx_draw_object(&t,art,o,fx,fy-26,frame_number);
            continue;
        }
        if(o->where==SOM_AT_FLYING){
            if(som_obj_live(o))som_fx_draw_object(&t,art,o,fx,fy-(int)(o->fz>>4),frame_number);
            continue;
        }
        if(som_obj_live(o)){
            /* actors whose feet are lower on screen stand in front of it */
            SomFxBox front[SOM_OBJ_ACTORS];unsigned fronts=0;
            for(unsigned k=0;k<SOM_OBJ_ACTORS;k++){
                const uint8_t *a=ram+0xE000u+0x200u*k;
                if(a[0]!=1u)continue;
                const unsigned acam=(a[0x0B]&0x80u)?0xACu:0xA8u;
                const int ay=(int)(int16_t)(uint16_t)(som_word(a+4)-som_word(ram+acam+2u));
                const int ax=(int)(int16_t)(uint16_t)(som_word(a+2)-som_word(ram+acam));
                if(ay<=fy||ay-48>fy||ax<fx-48||ax>fx+48)continue;
                front[fronts++]=(SomFxBox){ax-16,ay-44,ax+16,ay+8};
            }
            t.front=front;t.fronts=fronts;
            /* on a table or counter: over the native furniture tiles (whose
             * top may be drawn in front of sprites), behind actors only */
            const uint8_t *keep_depth=t.depth;
            if(o->flags&SOM_OBJF_SURFACE)t.depth=NULL;
            som_fx_draw_object(&t,art,o,fx,fy,frame_number);
            t.depth=keep_depth;
            t.front=NULL;t.fronts=0;
        }
        if(world_debug)som_fx_draw_bounds(&t,o,fx,fy,frame_number);
    }
    for(unsigned i=0;i<SOM_FX_MAX;i++){
        const SomFxShatter *f=&world_fx.fx[i];
        if(!f->active||f->map!=map)continue;
        const unsigned cam=f->layer?0xACu:0xA8u;
        const SomWorldObject *o=som_world_find(&world,f->object);
        som_fx_draw_shatter(&t,o?som_world_art_of(o):&barrel_art,f,(int)som_word(ram+cam),(int)som_word(ram+cam+2u),frame_number);
    }
}
/* Where a spawned object goes: "x y" when given (and not -1 -1), else 24 px
 * ahead of the pad-1 hero. */
static int som_world_spot(const uint8_t *ram,long *x,long *y,int given){
    const uint8_t *h=ram+0xE000u+0x200u*som_pad1_member_in(ram);
    if(!given||(*x<0&&*y<0)){
        const int hx=(int)som_word(h+2),hy=(int)som_word(h+4);
        const unsigned f=h[0x10];
        *x=hx+(f==0x02u?24:f==0x82u?-24:0);*y=hy+(f==0x01u?24:f==0x00u?-24:0);
    }
    return *x>=0&&*y>=0&&*x<=0xFFFF&&*y<=0xFFFF;
}
static void som_world_list_line(const SomWorldObject *o){
    static const char *const places[SOM_AT_PLACES]={"ground","held","inside","flying"};
    char buf[40];
    fprintf(stderr,"[som-ai] WORLD object %lu %s %s map %u layer %u at %ld,%ld state %u durability %u/%u contents %u released %u where %s holder %u parent %lu flags %u owner %lu\n",
            (unsigned long)o->id,som_material(o->material)->name,som_world_name(o,buf,sizeof(buf)),(unsigned)o->map,
            (unsigned)o->layer,(long)o->x,(long)o->y,(unsigned)o->state,(unsigned)o->durability,
            (unsigned)o->max_durability,(unsigned)o->contents,(unsigned)o->released,places[o->where%SOM_AT_PLACES],
            (unsigned)o->holder,(unsigned long)o->parent,(unsigned)o->flags,(unsigned long)o->owner);
}
/* World-level commands (Phase E0): world_stats, world_validate,
 * world_inspect [map], world_seed [hex], world_save, world_debug on|off. */
static int som_world_info_command(const char *command){
    if(strncmp(command,"world_",6))return -1;
    if(!world_loaded)som_world_file_load();
    if(!strcmp(command,"world_stats")||!strcmp(command,"world_perf")){
        unsigned here=0,gen=0,destroyed=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&world.obj[i];
            if(o->state==SOM_OBJ_FREE)continue;
            here++;gen+=o->origin!=0;destroyed+=o->state==SOM_OBJ_DESTROYED;
        }
        fprintf(stderr,"[som-ai] WORLD stats: map %u, %u/%u active (%u generated, %u destroyed awaiting compaction), "
                "%u/%u archived, %u/%u placement keys, %lu compacted to keys; index: %u filed, %lu builds, %lu queries; "
                "%lu writes (last %lu us); owner %016llx seed %08lx rom %016llx\n",
                world.active_map,here,SOM_OBJ_MAX,gen,destroyed,world.archived,SOM_WORLD_RECORDS,world.placed_count,
                SOM_POP_KEYS_FULL,world.compacted,world.space.filed,world.space.builds,world.space.queries,
                world_writes,world_write_us,(unsigned long long)world.owner,(unsigned long)world.seed,
                (unsigned long long)world.rom);
        return 1;
    }
    if(!strcmp(command,"world_validate")){
        const int v=som_world_validate(&world);
        fprintf(stderr,"[som-ai] WORLD validate: %s\n",som_wv_names[v]);
        return v==SOM_WV_OK;
    }
    if(!strncmp(command,"world_inspect",13)){
        unsigned map=world.active_map;
        sscanf(command+13," %u",&map);
        unsigned active=0,archived=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++)active+=world.obj[i].state!=SOM_OBJ_FREE&&world.obj[i].map==map;
        for(unsigned i=0;i<world.archived;i++)archived+=world.archive[i].map==map;
        fprintf(stderr,"[som-ai] WORLD map %u: %u active, %u archived%s\n",map,active,archived,
                map==world.active_map?" (loaded)":"");
        return 1;
    }
    if(!strncmp(command,"world_seed",10)){
        unsigned long seed=0;
        if(sscanf(command+10," %lx",&seed)==1&&seed){
            world.seed=(uint32_t)seed;som_world_touch(&world);
            fprintf(stderr,"[som-ai] WORLD seed %08lx: maps not yet populated use it\n",seed);
        }else fprintf(stderr,"[som-ai] WORLD seed %08lx\n",(unsigned long)world.seed);
        return 1;
    }
    if(!strcmp(command,"world_save")){world.dirty=1;som_world_file_save();return 1;}
    /* world_snapshot: what a save to the slot in play does to the world
     * (tests: the save itself needs an inn) */
    if(!strcmp(command,"world_snapshot")){
        const uint8_t *ram=som_live_wram();
        const uint8_t *sram=backend_retro_get_memory_data?(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM):NULL;
        const size_t sram_size=backend_retro_get_memory_size?backend_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM):0;
        const int slot=som_prog_slot_in_play(ram,sram,sram_size);
        if(slot<0){fprintf(stderr,"[som-ai] WORLD snapshot refused: no save in play\n");return 0;}
        som_world_on_save(som_prog_slot_fingerprint(sram,(unsigned)slot));
        return 1;
    }
    if(!strcmp(command,"world_debug on")){world_debug=1;return 1;}
    if(!strcmp(command,"world_debug off")){world_debug=0;return 1;}
    return 0;
}
/* Semantic and population commands (debug, authoring, tests). */
static int som_sem_command(const char *command){
    if(strncmp(command,"tile_",5)&&strncmp(command,"populate_",9))return -1;
    uint8_t *ram=som_live_wram();
    if(!ram)return 0;
    if(!world_loaded)som_world_file_load();
    SomSemMap m;
    if(!som_sem_view(ram,&m)){fprintf(stderr,"[som-ai] TILE no map\n");return 0;}
    if(sem_index.map!=m.map||som_sem_checksum(&m)!=sem_index.checksum)som_sem_build(&sem_index,&m);
    if(!strncmp(command,"tile_inspect",12)){
        const uint8_t *h=ram+0xE000u+0x200u*som_pad1_member_in(ram);
        long x=(long)som_word(h+2),y=(long)som_word(h+4)-4;
        long tx,ty;
        if(sscanf(command+12," %ld %ld",&tx,&ty)==2){x=tx*16+8;y=ty*16+8;}
        const unsigned cx=(unsigned)(x>>4)&127u,cy=(unsigned)(y>>4)&127u;
        fprintf(stderr,"[som-ai] TILE map %u tileset %u walk layer %u cell %u,%u (px %ld,%ld): open %d trigger %d protected %d\n",
                m.map,m.tileset,m.walk_layer,cx,cy,x,y,som_sem_open(&m,cx,cy),som_sem_trigger(&m,cx,cy),
                som_sem_protected(&sem_index,cx,cy));
        for(unsigned l=1;l<=2u;l++){
            const unsigned id=som_sem_id(&m,l,cx,cy);
            const uint8_t *a=m.attr[l-1u]+4u*id,*wd=ram+(l==1u?0x1C000u:0x1C800u)+8u*id;
            char words[64];int k=0;
            for(unsigned q=0;q<4u;q++){
                const unsigned v=(unsigned)(wd[2*q]|wd[2*q+1]<<8);
                k+=snprintf(words+k,sizeof(words)-(size_t)k,"%s%03X/p%u%s%s%s",q?" ":"",v&0x3FFu,(v>>10)&7u,
                            (v&0x2000u)?"!":"",(v&0x4000u)?"h":"",(v&0x8000u)?"v":"");
            }
            fprintf(stderr,"[som-ai] TILE   layer %u id %02X attr %02X %02X %02X %02X chars %s\n",l,id,a[0],a[1],a[2],a[3],words);
        }
        const SomSemAnchor *an=som_sem_at(&sem_index,cx,cy);
        if(an)fprintf(stderr,"[som-ai] TILE   semantic %s (%s) anchor %08lX at %u,%u size %ux%u flags %04X\n",
                      som_sem_names[an->type],an->sig<SOM_SEM_SIGS?som_sem_sigs[an->sig].name:"generic",
                      (unsigned long)an->id,an->tx,an->ty,an->tw,an->th,an->flags);
        else fprintf(stderr,"[som-ai] TILE   semantic unknown (left to the game)\n");
        return 1;
    }
    if(!strcmp(command,"tile_semantics_list")){
        fprintf(stderr,"[som-ai] SEMANTIC map %u tileset %u: %u anchors (%u not kept: index full), scanned %u times\n",
                m.map,m.tileset,sem_index.count,sem_index.dropped,sem_index.recognitions);
        for(unsigned i=0;i<sem_index.count;i++){
            const SomSemAnchor *a=&sem_index.a[i];
            if(a->type==SOM_SEM_WALL_FOOT&&!world_debug)continue;
            fprintf(stderr,"[som-ai] SEMANTIC   %08lX %s (%s) at %u,%u size %ux%u\n",(unsigned long)a->id,
                    som_sem_names[a->type],a->sig<SOM_SEM_SIGS?som_sem_sigs[a->sig].name:"generic",a->tx,a->ty,a->tw,a->th);
        }
        fprintf(stderr,"[som-ai] SEMANTIC   %u wall feet%s\n",som_sem_count(&sem_index,SOM_SEM_WALL_FOOT),
                world_debug?"":" (object_debug on lists them)");
        return 1;
    }
    if(!strcmp(command,"populate_stats")){
        unsigned gen=0,here=0,lit=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&world.obj[i];
            if(o->state==SOM_OBJ_FREE)continue;
            gen+=o->origin!=0;
            if(o->map==m.map){here++;lit+=(o->flags&SOM_OBJF_LIT)!=0;}
        }
        const unsigned profile=som_pop_profile_auto(m.map,m.tileset,som_rom&&som_eco_combat_map(som_rom,som_rom_size,m.map));
        fprintf(stderr,"[som-ai] POPULATE stats: map %u profile %s, %u objects here (%u lit), %u generated in all,"
                " %u placements remembered, last pass %lu us\n",m.map,som_pop_names[profile],here,lit,gen,
                world.placed_count,sem_cost_us);
        return 1;
    }
    char name[24];
    if(!strncmp(command,"populate_map",12)){
        unsigned profile=som_pop_profile_auto(m.map,m.tileset,som_rom&&som_eco_combat_map(som_rom,som_rom_size,m.map));
        if(sscanf(command+12," %23s",name)==1){
            profile=som_pop_named(name);
            if(profile>=SOM_POP_COUNT){fprintf(stderr,"[som-ai] POPULATE unknown profile %s\n",name);return 0;}
        }
        SomPopActors actors;som_sem_actors(ram,&actors);
        SomPopReport rep;
        som_population_run(&world,&m,&sem_index,profile,world.seed,&actors,&rep);
        fprintf(stderr,"[som-ai] POPULATE map %u profile %s: made %u, kept %u, rolled out %u, refused for paths %u, full %u\n",
                m.map,som_pop_names[profile],rep.made,rep.kept,rep.rolled_out,rep.refused_nav,rep.refused_full);
        return 1;
    }
    if(!strcmp(command,"populate_clear_generated")){
        const unsigned n=som_population_clear(&world,m.map,&sem_index);
        fprintf(stderr,"[som-ai] POPULATE map %u: %u generated objects removed, placements forgotten\n",m.map,n);
        return 1;
    }
    return 0;
}
/* The object commands (debug and AI; nothing is placed on a map by default). */
static int som_world_command(const char *command){
    if(strncmp(command,"object_",7))return -1;
    if(!world_loaded)som_world_file_load();
    uint8_t *ram=som_live_wram();
    const unsigned map=ram?som_word(ram+0xDC):0u;
    char text[96],buf[40];
    if(!strncmp(command,"object_spawn",12)){
        /* object_spawn <kind> [x y [item]] | object_spawn item <name|id> [x y] */
        char kind_name[24]={0},item_name[24]={0};long x=-1,y=-1;unsigned contents=SOM_OBJ_NONE,item=SOM_OBJ_NONE;
        int got=sscanf(command+12," %23s",kind_name);
        if(got<1||!som_world_ram())return 0;
        const unsigned kind=som_obj_kind_named(kind_name);
        if(kind>=SOM_OBJ_KINDS){fprintf(stderr,"[som-ai] WORLD no object called %s (object_catalogue lists them)\n",kind_name);return 0;}
        if(!som_obj_kind_playable(kind)){
            snprintf(text,sizeof(text),"^%s|not supported yet",som_obj_def(kind)->name);
            som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
            fprintf(stderr,"[som-ai] WORLD %s is planned, not supported yet\n",som_obj_def(kind)->name);
            return 0;
        }
        int given=0,rel=0;
        if(kind==SOM_OBJ_KIND_ITEM){
            got=sscanf(command+12," %*s %23s %ld %ld",item_name,&x,&y);
            if(got==1&&sscanf(command+12," %*s %*s rel %ld %ld",&x,&y)==2){rel=1;got=3;}
            if(got<1)return 0;
            char *end=NULL;const unsigned long n=strtoul(item_name,&end,10);
            item=end&&!*end?(unsigned)n:som_native_item_named(item_name);
            if(item>=SOM_NATIVE_ITEMS)return 0;
            given=got>=3;
        }else{
            got=sscanf(command+12," %*s %ld %ld %u",&x,&y,&contents);
            if(got<=0&&sscanf(command+12," %*s rel %ld %ld %u",&x,&y,&contents)>=2){
                rel=1;got=sscanf(command+12," %*s rel %ld %ld %u",&x,&y,&contents);
            }
            given=got>=2;
            if(got<3)contents=SOM_OBJ_NONE;
            if(contents!=SOM_OBJ_NONE&&contents>10u)return 0;
        }
        const uint8_t *h=ram+0xE000u+0x200u*som_pad1_member_in(ram);
        if(rel){x+=(long)som_word(h+2);y+=(long)som_word(h+4);}    /* "rel dx dy": from the pad-1 hero */
        if(!som_world_spot(ram,&x,&y,given))return 0;
        SomWorldObject *o=som_world_spawn(&world,kind,map,(h[0x0B]&0x80u)?1u:0u,(int32_t)x,(int32_t)y,contents);
        if(!o){som_overlay_say(&overlay,"^Objects|registry full",SOM_MESSAGE_FRAMES);return 0;}
        if(kind==SOM_OBJ_KIND_ITEM)o->item=(uint8_t)item;
        som_world_art();
        snprintf(text,sizeof(text),"^%s %lu|map %u at %ld,%ld",som_world_name(o,buf,sizeof(buf)),(unsigned long)o->id,map,x,y);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] WORLD spawned %s %lu on map %u layer %u at %ld,%ld contents %u\n",
                som_world_name(o,buf,sizeof(buf)),(unsigned long)o->id,map,(unsigned)o->layer,x,y,contents);
        return 1;
    }
    if(!strcmp(command,"object_catalogue")){
        static const char *const arts[5]={"none","native (Barrel item)","native (dropped chest)",
                                          "native (ring icon)","placeholder"};
        for(unsigned k=0;k<SOM_OBJ_KINDS;k++){
            const SomObjDef *d=som_obj_def(k);
            fprintf(stderr,"[som-ai] WORLD kind %u %s: %s, %s, weight %u, capacity %u, caps %06lX, art %s\n",k,d->name,
                    d->status==SOM_OBJ_PLAYABLE?"playable":"planned (not supported yet)",som_material(d->material)->name,
                    (unsigned)d->weight,(unsigned)d->capacity,(unsigned long)d->caps,arts[d->art%5u]);
        }
        return 1;
    }
    if(!strcmp(command,"object_list")){
        unsigned n=0;
        for(unsigned i=0;i<SOM_OBJ_MAX;i++){
            const SomWorldObject *o=&world.obj[i];
            if(o->state==SOM_OBJ_FREE)continue;
            n++;
            som_world_list_line(o);
        }
        for(unsigned i=0;i<world.archived;i++){
            SomWorldObject o;som_world_unpack(&world.archive[i],&o);
            n++;
            if(world_debug)som_world_list_line(&o);
        }
        if(world.archived&&!world_debug)
            fprintf(stderr,"[som-ai] WORLD %u more archived on other maps (world_debug on lists them)\n",world.archived);
        snprintf(text,sizeof(text),"^Objects|%u in the world",n);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        return 1;
    }
    if(!strncmp(command,"object_inspect ",15)||!strncmp(command,"object_remove ",14)){
        const int inspect=command[7]=='i';
        const unsigned long id=strtoul(command+(inspect?15:14),NULL,10);
        SomWorldObject *o=som_world_find(&world,(uint32_t)id);
        if(!o&&inspect){
            SomWorldObject a;
            if(!som_world_lookup(&world,(uint32_t)id,&a))return 0;
            fprintf(stderr,"[som-ai] WORLD (archived)\n");som_world_list_line(&a);
            return 1;
        }
        if(!o)return 0;
        static const char *const states[4]={"free","intact","damaged","destroyed"};
        snprintf(text,sizeof(text),"^%s %s %lu|%s %u/%u map %u",som_material(o->material)->name,
                 som_world_name(o,buf,sizeof(buf)),id,states[o->state&3u],(unsigned)o->durability,
                 (unsigned)o->max_durability,(unsigned)o->map);
        if(inspect)som_world_list_line(o);
        else{
            som_world_spill(&world,o);                    /* what it held stays in the world */
            som_world_remove(&world,(uint32_t)id);
            snprintf(text,sizeof(text),"^Object %lu|removed",id);
        }
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] WORLD %s\n",text+1);
        return 1;
    }
    if(!strcmp(command,"object_reset_map")){
        const unsigned n=som_world_reset_map(&world,map);
        snprintf(text,sizeof(text),"^Objects reset|%u on map %u",n,map);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        return 1;
    }
    if(!strcmp(command,"object_debug on")){world_debug=1;return 1;}
    if(!strcmp(command,"object_debug off")){world_debug=0;return 1;}
    if(!ram||!som_world_ram())return 0;
    /* object_interact [who]: the L2 + A action of a member (AI, pad 2, tests) */
    if(!strncmp(command,"object_interact",15)){
        unsigned who=som_pad1_member_in(ram);
        sscanf(command+15," %u",&who);
        return who<3u&&som_world_interact(ram,who);
    }
    /* object_do <who> <action> <id> [target]: any action by name */
    if(!strncmp(command,"object_do ",10)){
        unsigned who=0;char act_name[16]={0};unsigned long id=0,target=0;
        if(sscanf(command+10,"%u %15s %lu %lu",&who,act_name,&id,&target)<3||who>2u)return 0;
        for(unsigned i=0;act_name[i];i++)if(act_name[i]=='_')act_name[i]=' ';
        for(unsigned act=1;act<SOM_OBJACTIONS;act++)
            if(!strcmp(act_name,som_obj_action_names[act]))
                return som_world_do(ram,who,(uint32_t)id,(SomObjAction)act,(uint32_t)target)==SOM_OBJ_OK;
        return 0;
    }
    /* object_throw [who]: throw what they carry */
    if(!strncmp(command,"object_throw",12)){
        unsigned who=som_pad1_member_in(ram);
        sscanf(command+12," %u",&who);
        SomWorldObject *h=who<3u?som_world_held(&world,who):NULL;
        return h&&som_world_do(ram,who,h->id,SOM_OBJACT_THROW,0)==SOM_OBJ_OK;
    }
    /* object_insert <id> <container>: debug placement (no reach check) */
    if(!strncmp(command,"object_insert ",14)){
        unsigned long id=0,box=0;
        if(sscanf(command+14,"%lu %lu",&id,&box)!=2)return 0;
        SomWorldObject *o=som_world_find(&world,(uint32_t)id),*b=som_world_find(&world,(uint32_t)box);
        if(!o||!b||!(som_obj_caps(b)&SOM_OBJ_CONTAINER)||som_world_within(&world,b->id,o->id)||
           som_world_children(&world,b->id)>=som_obj_def(b->kind)->capacity)return 0;
        o->where=SOM_AT_INSIDE;o->parent=b->id;o->map=b->map;o->layer=b->layer;o->x=b->x;o->y=b->y;
        som_world_touch(&world);
        fprintf(stderr,"[som-ai] WORLD object %lu put inside %lu\n",id,box);
        return 1;
    }
    /* object_drop_item <item> [who]: one of a ring item into the world */
    if(!strncmp(command,"object_drop_item ",17)){
        char item_name[24]={0};unsigned who=som_pad1_member_in(ram);
        if(sscanf(command+17,"%23s %u",item_name,&who)<1||who>2u)return 0;
        char *end=NULL;const unsigned long n=strtoul(item_name,&end,10);
        const unsigned item=end&&!*end?(unsigned)n:som_native_item_named(item_name);
        if(item>=SOM_NATIVE_ITEMS||som_item_take(ram,item)<0){
            som_overlay_say(&overlay,"^Not in|the item ring",SOM_MESSAGE_FRAMES);return 0;
        }
        const SomObjActor a=som_world_actor_of(ram,who);
        SomWorldObject *o=som_world_put_native(&world,&a,item);
        if(!o){som_item_give(ram,item);som_overlay_say(&overlay,"^Objects|registry full",SOM_MESSAGE_FRAMES);return 0;}
        snprintf(text,sizeof(text),"^%s|put down",som_native_item_names[item]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] WORLD %s put %s from the ring down as object %lu\n",som_party_names[who],
                som_native_item_names[item],(unsigned long)o->id);
        return 1;
    }
    /* object_damage <id> <n>, object_destroy <id>: as if struck */
    if(!strncmp(command,"object_damage ",14)||!strncmp(command,"object_destroy ",15)){
        const int destroy=command[7]=='d'&&command[8]=='e'&&command[9]=='s';
        unsigned long id=0;unsigned n=255;
        if(sscanf(command+(destroy?15:14),destroy?"%lu":"%lu %u",&id,&n)<1)return 0;
        SomWorldObject *o=som_world_find(&world,(uint32_t)id);
        if(!o||!som_obj_live(o))return 0;
        if(n>=o->durability){
            o->durability=0;o->state=SOM_OBJ_DESTROYED;o->broke_at=frame_number;
            if(o->where==SOM_AT_HELD||o->where==SOM_AT_FLYING)o->where=SOM_AT_GROUND;
            som_world_spill(&world,o);
            const SomObjArt *art=som_world_art_of(o);
            if(art->ready&&o->where==SOM_AT_GROUND)som_fx_shatter(&world_fx,o,art,frame_number);
        }else{o->durability=(uint8_t)(o->durability-n);o->state=SOM_OBJ_DAMAGED;o->shake_until=frame_number+SOM_OBJ_SHAKE;}
        som_world_touch(&world);
        som_world_list_line(o);
        return 1;
    }
    /* object_move <id> <x> <y> | object_move <id> rel <dx> <dy> (from the
     * pad-1 hero): debug relocation on this map */
    if(!strncmp(command,"object_move ",12)){
        unsigned long id=0;long x=0,y=0;
        if(sscanf(command+12,"%lu rel %ld %ld",&id,&x,&y)==3){
            const uint8_t *h=ram+0xE000u+0x200u*som_pad1_member_in(ram);
            x+=(long)som_word(h+2);y+=(long)som_word(h+4);
        }else if(sscanf(command+12,"%lu %ld %ld",&id,&x,&y)!=3)return 0;
        if(x<0||y<0||x>SOM_OBJ_COORD_MAX||y>SOM_OBJ_COORD_MAX)return 0;
        SomWorldObject *o=som_world_find(&world,(uint32_t)id);
        if(!o||o->where!=SOM_AT_GROUND)return 0;
        o->map=(uint16_t)map;o->x=(int32_t)x;o->y=(int32_t)y;som_world_touch(&world);
        return 1;
    }
    return 0;
}
#define SOM_ITEM_CANDY 0u
/* Turbo's own order (its name table, 2026-11-23, and som-decomp
 * items-shops.md): 0 Candy, 1 Chocolate, 2 Royal Jam, 3 Walnut, 4 Herb,
 * 5 Cup of Wishes, 6 Magic Rope, 7 Drum. Id 1 for the Herb took Chocolate. */
#define SOM_ITEM_HERB 4u
#define SOM_ITEM_ROPE 6u
static int som_item_field(const uint8_t *ram,const char *what){
    if(ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0xE000]!=1){
        fprintf(stderr,"[som-ai] %s refused: not in field play\n",what);return 0;
    }
    return 1;
}
static int som_use_candy(uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS||!som_item_field(ram,"CANDY"))return 0;
    uint8_t *hero=som_ally_obj(ram,who);
    const unsigned hp=som_word(hero+0x182),max_hp=som_word(hero+0x184);
    if(!som_ally_alive(hero)||hp>max_hp){
        fprintf(stderr,"[som-ai] CANDY refused: %s HP %u/%u\n",som_party_names[who],hp,max_hp);
        return 0;
    }
    const int left=som_item_take(ram,SOM_ITEM_CANDY);
    if(left<0){fprintf(stderr,"[som-ai] CANDY refused: no Candy\n");return 0;}
    som_ally_heal(hero,SOM_CANDY_HEAL);
    fprintf(stderr,"[som-ai] CANDY for %s: %d left, +%u HP queued\n",
            som_party_names[who],left,SOM_CANDY_HEAL);
    return 1;
}
/* "use_herb": Medical Herb on the hero when he is poisoned (status word
 * +0x190 bit 0x2000, som-decomp hit-reactions.md): clears the poison and
 * takes one Herb. Refused when he is not poisoned. */
static int som_use_herb(uint8_t *ram){
    if(!ram||!som_item_field(ram,"HERB"))return 0;
    const unsigned status=ram[0xE190]|ram[0xE191]<<8;
    if(!(status&SOM_STATUS_POISON)){fprintf(stderr,"[som-ai] HERB refused: not poisoned\n");return 0;}
    const int left=som_item_take(ram,SOM_ITEM_HERB);
    if(left<0){fprintf(stderr,"[som-ai] HERB refused: no Medical Herb\n");return 0;}
    ram[0xE191]=(uint8_t)(ram[0xE191]&~(SOM_STATUS_POISON>>8));
    fprintf(stderr,"[som-ai] HERB cured poison without the ring: %d left\n",left);
    return 1;
}
/* "use_rope" (player, 2026-11-23: "AI should use rope to get out ... just
 * load from address from decomp"): the Magic Rope without the ring. The
 * game allows it where $011F bit 0x40 is set and remembers the way out of
 * the dungeon in $0108; script command 0D ($C1:EAB4) changes to map event
 * 0x800 + $0108. The event VM is started on a 0D 00 (leave, END) of the
 * game's own ROM as $C1:E77B / E88D start an event, so the fade, the load
 * and the release are the game's. The rope is not used up (nor by the
 * game: $C0:7212 leaves the count of item 6). */
#define SOM_ROPE_SCRIPT 0xCA90F7u
#define SOM_ROPE_ALLOWED 0x40u
static int som_use_rope(uint8_t *ram){
    if(!ram||!som_item_field(ram,"ROPE"))return 0;
    const uint8_t *script=som_rom_at(SOM_ROPE_SCRIPT,2u);
    int owned=0;
    for(unsigned slot=0;slot<11u;slot++)
        owned|=ram[0xCC48u+slot]!=0xFF&&(ram[0xCC48u+slot]&0x1Fu)==SOM_ITEM_ROPE&&ram[0xCC48u+slot]>=0x20u;
    const unsigned out=som_word(ram+0x108);
    const char *why=!owned?"no Magic Rope":!(ram[0x11F]&SOM_ROPE_ALLOWED)?"not allowed on this map":
        !out||out>=0x400u?"no way out remembered":ram[0xFF]||(ram[0xF1]&0x80u)||ram[0x7D]==1?"game busy":
        !script||script[0]!=0x0D||script[1]!=0x00?"script bytes differ":
        !som_jutsu_free(ram)||evade_active||blink_active||bash_stage||special_stage||throw_active?"hero busy":NULL;
    if(why){fprintf(stderr,"[som-ai] ROPE refused: %s\n",why);return 0;}
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
        ram[0xE006u+0x200u*who]=ram[0xE007u+0x200u*who]=0;
    for(unsigned pad=0;pad<3u;pad++)
        if(ram[0xD9u+pad]&(1u<<som_pad1_member_in(ram)))ram[0xD9u+pad]|=0x80u;
    ram[0xCC]=ram[0xCD]=ram[0xCE]=0;
    ram[0xD1]=(uint8_t)SOM_ROPE_SCRIPT;ram[0xD2]=(uint8_t)(SOM_ROPE_SCRIPT>>8);
    ram[0xD3]=(uint8_t)(SOM_ROPE_SCRIPT>>16);
    ram[0xD0]=1;
    som_overlay_say(&overlay,"^Magic Rope",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] ROPE out of map %u by transition %03x\n",som_word(ram+0xDC)&0x1FFu,out);
    return 1;
}
/* Read-only diagnostic: the core's video RAM (sprite tiles live there, loaded
 * per map for that map's monsters) to SOM_VRAM_FILE for analysis. */
/* Read-only diagnostic: every frame for SOM_PAL_TRACE_FRAMES, the low WRAM
 * (7E:0000-1FFF, where an upload request flag would live) and the hero's
 * palette shadow, to find what makes the game send palettes to CGRAM (it
 * does so only during effects such as dash and block). Written to
 * SOM_PAL_TRACE_FILE when done. */
#define SOM_PAL_TRACE_FILE "/tmp/flxtr-som-paltrace.bin"
#define SOM_PAL_TRACE_FRAMES 480u          /* 8 s */
#define SOM_PAL_TRACE_LOW 0x2000u
static const char *pal_trace_file=SOM_PAL_TRACE_FILE;
static uint8_t *pal_trace;
static unsigned pal_trace_frames;
static int pal_trace_on;
static void som_pal_trace_frame(const uint8_t *ram){
    if(!pal_trace_on||!ram)return;
    /* low WRAM + palette shadow 7EDE00-DFFF + hero object 7EE000-E1FF */
    const size_t record=SOM_PAL_TRACE_LOW+0x400u;
    if(!pal_trace){
        pal_trace=malloc(record*SOM_PAL_TRACE_FRAMES);
        if(!pal_trace){pal_trace_on=0;return;}
    }
    uint8_t *at=pal_trace+record*pal_trace_frames;
    memcpy(at,ram,SOM_PAL_TRACE_LOW);
    memcpy(at+SOM_PAL_TRACE_LOW,ram+0xDE00u,0x200u);
    memcpy(at+SOM_PAL_TRACE_LOW+0x200u,ram+0xE000u,0x200u);
    if(++pal_trace_frames<SOM_PAL_TRACE_FRAMES)return;
    pal_trace_on=0;
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",pal_trace_file);
    FILE *out=fopen(temp,"wb");
    if(out){
        int ok=fwrite(pal_trace,record,SOM_PAL_TRACE_FRAMES,out)==SOM_PAL_TRACE_FRAMES;
        if(fclose(out)!=0)ok=0;
        if(ok)rename(temp,pal_trace_file);else unlink(temp);
        fprintf(stderr,"[som-ai] PALETTE TRACE written (%u frames)\n",SOM_PAL_TRACE_FRAMES);
    }
}
#define SOM_VRAM_FILE "/tmp/flxtr-som-vram.bin"
static const char *vram_file=SOM_VRAM_FILE;
static void som_vram_dump(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return;
    const uint8_t *vram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
    size_t size=backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM);
    if(!vram||!size){fprintf(stderr,"[som-ai] VRAM dump: the core does not expose VRAM\n");return;}
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",vram_file);
    FILE *out=fopen(temp,"wb");
    if(!out)return;
    int ok=fwrite(vram,1,size,out)==size;
    if(fclose(out)!=0)ok=0;
    if(ok&&rename(temp,vram_file)==0)
        fprintf(stderr,"[som-ai] VRAM dump: %lu bytes at frame %lu\n",(unsigned long)size,frame_number);
    else unlink(temp);
}
/* Observe native weapon-ring graphics loading without altering RAM/VRAM.
 * Capture before native weapon change, then 12 frames after. The snapshots
 * include complete WRAM and VRAM so we can find DMA/upload state changes. */
#define SOM_WEAPON_TRACE_DIR "/tmp"
#define SOM_WEAPON_TRACE_FRAMES 12u
static int weapon_trace_on,weapon_trace_busy,weapon_trace_has_prev;
static unsigned weapon_trace_wait,weapon_trace_from,weapon_trace_to;
static uint8_t *weapon_trace_prev_ram,*weapon_trace_prev_vram;
static uint8_t *weapon_trace_before_ram,*weapon_trace_before_vram;
/* Separate per-frame snapshots: keep previous field state for switch detection
 * while recording all frames, including ring/menu frames. */
static uint8_t *weapon_trace_frame_ram,*weapon_trace_frame_vram;
static int weapon_trace_frame_valid;
static unsigned weapon_trace_frame_count,weapon_trace_vram_dumps;
static char weapon_trace_recent_paths[32][128];
static FILE *weapon_trace_timeline;
#define SOM_WEAPON_TRACE_MAX_FRAMES 480u
#define SOM_WEAPON_TRACE_MAX_VRAM_DUMPS 32u
static void som_weapon_trace_timeline_stop(void){
    if(weapon_trace_timeline){fclose(weapon_trace_timeline);weapon_trace_timeline=NULL;}
}
static void som_weapon_trace_timeline_reset(void){
    som_weapon_trace_timeline_stop();
    weapon_trace_frame_valid=0;weapon_trace_frame_count=0;weapon_trace_vram_dumps=0;
    memset(weapon_trace_recent_paths,0,sizeof(weapon_trace_recent_paths));
}
static void som_weapon_trace_timeline_frame(const uint8_t *ram,const uint8_t *vram){
    if(!weapon_trace_frame_ram||!weapon_trace_frame_vram)return;
    if(!weapon_trace_timeline){
        weapon_trace_timeline=fopen("/tmp/flxtr-weapon-timeline.txt","w");
        if(!weapon_trace_timeline)return;
        fprintf(weapon_trace_timeline,
                "frame game_mode ring_state weapon wr_change vr_change vram_snapshot\n");
    }
    unsigned wr=0,vr=0;
    if(weapon_trace_frame_valid){
        for(unsigned i=0;i<SOM_WRAM_SIZE;i++)wr+=ram[i]!=weapon_trace_frame_ram[i];
        for(unsigned i=0;i<0x10000u;i++)vr+=vram[i]!=weapon_trace_frame_vram[i];
    }
    char filename[128]="-";
    if(weapon_trace_frame_valid&&vr){
        /* Retain the most recent 32 VRAM changes, not the first 32.
         * Weapon graphics may load well before the equipment byte changes. */
        unsigned slot=weapon_trace_vram_dumps%SOM_WEAPON_TRACE_MAX_VRAM_DUMPS;
        snprintf(filename,sizeof(filename),"/tmp/flxtr-weapon-frame-%03u.vram",
                 weapon_trace_frame_count);
        FILE *out=fopen(filename,"wb");
        if(out){
            int ok=fwrite(vram,1,0x10000u,out)==0x10000u;
            if(fclose(out)!=0)ok=0;
            if(!ok){unlink(filename);strcpy(filename,"-");}
            else{
                if(weapon_trace_recent_paths[slot][0])
                    unlink(weapon_trace_recent_paths[slot]);
                snprintf(weapon_trace_recent_paths[slot],
                         sizeof(weapon_trace_recent_paths[slot]),"%s",filename);
                weapon_trace_vram_dumps++;
            }
        }else strcpy(filename,"-");
    }
    fprintf(weapon_trace_timeline,"%u %02X %02X %u %u %u %s\n",
            weapon_trace_frame_count,ram[0xE4],ram[0xD0],
            ram[0xE1E4],wr,vr,filename);
    if(weapon_trace_frame_valid&&vr){
        fprintf(weapon_trace_timeline,"VRAM tiles changed:");
        for(unsigned t=0;t<2048u;t++)
            if(memcmp(vram+t*32u,weapon_trace_frame_vram+t*32u,32u))
                fprintf(weapon_trace_timeline," %03X",t);
        fprintf(weapon_trace_timeline,"\n");
    }
    memcpy(weapon_trace_frame_ram,ram,SOM_WRAM_SIZE);
    memcpy(weapon_trace_frame_vram,vram,0x10000u);
    weapon_trace_frame_valid=1;
    weapon_trace_frame_count++;
    fflush(weapon_trace_timeline);
}
static void som_weapon_trace_reset(void){
    weapon_trace_busy=weapon_trace_has_prev=0;weapon_trace_wait=0;
    som_weapon_trace_timeline_reset();
}
static int som_weapon_trace_allocate(void){
    if(!weapon_trace_prev_ram)weapon_trace_prev_ram=malloc(SOM_WRAM_SIZE);
    if(!weapon_trace_prev_vram)weapon_trace_prev_vram=malloc(0x10000u);
    if(!weapon_trace_before_ram)weapon_trace_before_ram=malloc(SOM_WRAM_SIZE);
    if(!weapon_trace_before_vram)weapon_trace_before_vram=malloc(0x10000u);
    if(!weapon_trace_frame_ram)weapon_trace_frame_ram=malloc(SOM_WRAM_SIZE);
    if(!weapon_trace_frame_vram)weapon_trace_frame_vram=malloc(0x10000u);
    return weapon_trace_prev_ram&&weapon_trace_prev_vram&&
           weapon_trace_before_ram&&weapon_trace_before_vram&&
           weapon_trace_frame_ram&&weapon_trace_frame_vram;
}
static void som_weapon_trace_dump(const uint8_t *before_ram,
                                  const uint8_t *before_vram,
                                  const uint8_t *after_ram,
                                  const uint8_t *after_vram){
    static const char *const names[4]={"ram-before","vram-before","ram-after","vram-after"};
    const uint8_t *sources[4]={before_ram,before_vram,after_ram,after_vram};
    const size_t lengths[4]={SOM_WRAM_SIZE,0x10000u,SOM_WRAM_SIZE,0x10000u};
    char path[160];
    for(unsigned i=0;i<4;i++){
        snprintf(path,sizeof(path),SOM_WEAPON_TRACE_DIR "/flxtr-weapon-%s.bin",names[i]);
        FILE *out=fopen(path,"wb");
        if(!out)continue;
        int ok=fwrite(sources[i],1,lengths[i],out)==lengths[i];
        if(fclose(out)!=0)ok=0;
        if(!ok)unlink(path);
    }
    unsigned changes_ram=0,changes_vram=0;
    for(size_t i=0;i<SOM_WRAM_SIZE;i++)changes_ram+=before_ram[i]!=after_ram[i];
    for(size_t i=0;i<0x10000u;i++)changes_vram+=before_vram[i]!=after_vram[i];
    snprintf(path,sizeof(path),SOM_WEAPON_TRACE_DIR "/flxtr-weapon-trace.txt");
    FILE *report=fopen(path,"w");
    if(report){
        fprintf(report,"native weapon switch: %s (%u) -> %s (%u)\\n",
                som_weapon_types[weapon_trace_from],weapon_trace_from,
                som_weapon_types[weapon_trace_to],weapon_trace_to);
        fprintf(report,"WRAM changed bytes: %u; VRAM changed bytes: %u\\n",
                changes_ram,changes_vram);
        fprintf(report,"WRAM byte changes (first 512, hex offsets):\\n");
        unsigned printed=0;
        for(size_t i=0;i<SOM_WRAM_SIZE&&printed<512u;i++)
            if(before_ram[i]!=after_ram[i]){
                fprintf(report,"%05lX %02X -> %02X\\n",
                        (unsigned long)i,before_ram[i],after_ram[i]);printed++;
            }
        fprintf(report,"VRAM changed 32-byte tile blocks (hex tile IDs):\\n");
        for(unsigned t=0;t<2048u;t++)
            if(memcmp(before_vram+t*32u,after_vram+t*32u,32u))
                fprintf(report,"%03X ",t);
        fprintf(report,"\\n");
        fclose(report);
    }
    fprintf(stderr,"[som-ai] WEAPON TRACE native %s -> %s; "
                   "RAM %u VRAM %u changed bytes; /tmp/flxtr-weapon-*\\n",
            som_weapon_types[weapon_trace_from],
            som_weapon_types[weapon_trace_to],changes_ram,changes_vram);
    weapon_trace_on=0;weapon_trace_busy=0;
    som_weapon_trace_timeline_stop();
}
static void som_weapon_trace_frame(void){
    if(!weapon_trace_on||!backend_retro_get_memory_data||
       !backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE||
       backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)<0x10000u||
       !som_weapon_trace_allocate())return;
    const uint8_t *ram=backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    const uint8_t *vram=backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
    if(!ram||!vram)return;
    som_weapon_trace_timeline_frame(ram,vram);
    if(weapon_trace_frame_count>=SOM_WEAPON_TRACE_MAX_FRAMES){
        fprintf(stderr,"[som-ai] WEAPON TRACE timed out after %u frames\n",
                weapon_trace_frame_count);
        weapon_trace_on=0;som_weapon_trace_timeline_stop();return;
    }
    /* Preserve the last field-play frame across the native ring menu.
     * The actual equip byte may change while the menu is open, so comparing
     * consecutive frames would miss that transition entirely. */
    if(ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xE000]!=1)return;
    if(weapon_trace_busy){
        if(++weapon_trace_wait>=SOM_WEAPON_TRACE_FRAMES){
            som_weapon_trace_dump(weapon_trace_before_ram,weapon_trace_before_vram,
                                  ram,vram);
            weapon_trace_has_prev=0;
        }
        return;
    }
    if(weapon_trace_has_prev&&ram[0xE4]==1&&ram[0xE6]==0x0F&&
       ram[0xE000]==1&&ram[0xE1E4]<8u&&
       weapon_trace_prev_ram[0xE1E4]<8u&&
       ram[0xE1E4]!=weapon_trace_prev_ram[0xE1E4]){
        weapon_trace_from=weapon_trace_prev_ram[0xE1E4];
        weapon_trace_to=ram[0xE1E4];
        memcpy(weapon_trace_before_ram,weapon_trace_prev_ram,SOM_WRAM_SIZE);
        memcpy(weapon_trace_before_vram,weapon_trace_prev_vram,0x10000u);
        weapon_trace_busy=1;weapon_trace_wait=0;
        fprintf(stderr,"[som-ai] WEAPON TRACE native switch observed, "
                       "recording 12 more frames\\n");
    }else{
        memcpy(weapon_trace_prev_ram,ram,SOM_WRAM_SIZE);
        memcpy(weapon_trace_prev_vram,vram,0x10000u);
        weapon_trace_has_prev=1;
    }
}
static void som_familiar_dismiss(void);
static uint8_t *undo_state;
static size_t undo_size;
static int undo_ready;
static char *undo_world;                 /* the world at the snapshot (Phase E0: one moment) */
static int som_monster_live(const uint8_t *object){
    uint16_t status=(uint16_t)(object[0x190]|object[0x191]<<8);
    return object[0]==1&&object[0x180]<0x80&&!(status&0x8000u);
}
/* Full emulator snapshot for undo_spawn, taken right before a write. */
static int som_take_undo(void){
    if(!backend_retro_serialize_size||!backend_retro_serialize)return 0;
    size_t size=backend_retro_serialize_size();
    if(size>undo_size){
        uint8_t *grown=realloc(undo_state,size);
        if(!grown){fprintf(stderr,"[som-ai] SPAWN refused: no memory for undo\n");return 0;}
        undo_state=grown;undo_size=size;
    }
    if(!size||!backend_retro_serialize(undo_state,size)){
        fprintf(stderr,"[som-ai] SPAWN refused: undo snapshot failed\n");return 0;
    }
    undo_ready=1;
    free(undo_world);undo_world=NULL;
    if(world_loaded){
        const size_t cap=som_world_text_bound(&world);
        undo_world=(char*)malloc(cap);
        if(undo_world&&!som_world_save_text(&world,undo_world,cap)){free(undo_world);undo_world=NULL;}
    }
    return 1;
}
static int som_clone_enemy(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       !backend_retro_serialize_size||!backend_retro_serialize)return 0;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE){
        fprintf(stderr,"[som-ai] SPAWN refused: WRAM unavailable\n");return 0;
    }
    int source=-1,target=-1;
    for(unsigned slot=0;slot<3;slot++){
        uint8_t *object=ram+SOM_MONSTER_BASE+slot*SOM_OBJECT_SIZE;
        if(som_monster_live(object)){if(source<0)source=(int)slot;}
        else if(object[0]!=1&&target<0)target=(int)slot;
    }
    clone_no_slot=0;
    if(source<0){fprintf(stderr,"[som-ai] SPAWN refused: no live monster to copy\n");return 0;}
    /* Every slot busy (map 130 refills a slot the frame its rabite dies,
     * so a summon used to wait 10 s for nothing): a familiar takes over
     * the farthest other monster of the source's own kind. Its slot holds
     * that kind's art already, so the copy draws exactly like the source
     * (headless 2026-11-23). Not a boss. */
    if(target<0&&familiar_pending){
        const uint8_t *src=ram+SOM_MONSTER_BASE+(unsigned)source*SOM_OBJECT_SIZE;
        const long hx=(long)som_bun_u16(ram+0xE002u),hy=(long)som_bun_u16(ram+0xE004u);
        long far=-1;
        for(unsigned slot=0;slot<3;slot++){
            const uint8_t *o=ram+SOM_MONSTER_BASE+slot*SOM_OBJECT_SIZE;
            if((int)slot==source||!som_monster_live(o)||o[0x180]!=src[0x180]||o[0x180]>=0x57u)
                continue;
            const long d=labs((long)som_bun_u16(o+2u)-hx)+labs((long)som_bun_u16(o+4u)-hy);
            if(d>far){far=d;target=(int)slot;}
        }
        if(target>=0)fprintf(stderr,"[som-ai] SPAWN takes over monster slot %d (%ld px away)\n",
                             target+1,far);
    }
    if(target<0){clone_no_slot=1;return 0;}
    if(!som_take_undo())return 0;
    uint8_t *from=ram+SOM_MONSTER_BASE+(unsigned)source*SOM_OBJECT_SIZE;
    /* The destination's VRAM is stale until the core uploads new tiles.
     * Capture the currently visible source monster before overwriting it. */
    clone_source_art.has_vram=0;
    familiar_is_native_control=0;
    if(familiar_pending){
        som_familiar_save(&clone_source_art,ram,source);
        const uint8_t *source_vram=som_vram();
        if(source_vram)
            som_familiar_capture_vram(&clone_source_art,ram,source_vram,from,
                                      som_bun_u16(ram+0xDCu));
    }
    uint8_t *to=ram+SOM_MONSTER_BASE+(unsigned)target*SOM_OBJECT_SIZE;
    uint8_t keep[sizeof(som_slot_fields)][2];
    for(unsigned i=0;i<sizeof(som_slot_fields);i++){
        keep[i][0]=to[som_slot_fields[i]];keep[i][1]=to[som_slot_fields[i]+1];
    }
    memcpy(to,from,SOM_OBJECT_SIZE);
    for(unsigned i=0;i<sizeof(som_slot_fields);i++){
        to[som_slot_fields[i]]=keep[i][0];to[som_slot_fields[i]+1]=keep[i][1];
    }
    memcpy(ram+SOM_MONSTER_GFX+(unsigned)target*SOM_MONSTER_GFX_SIZE,
           ram+SOM_MONSTER_GFX+(unsigned)source*SOM_MONSTER_GFX_SIZE,SOM_MONSTER_GFX_SIZE);
    memcpy(ram+SOM_MONSTER_PALETTE+(unsigned)target*SOM_MONSTER_PALETTE_SIZE,
           ram+SOM_MONSTER_PALETTE+(unsigned)source*SOM_MONSTER_PALETTE_SIZE,
           SOM_MONSTER_PALETTE_SIZE);
    uint16_t x=(uint16_t)(to[2]|to[3]<<8);x=(uint16_t)(x+32u);
    to[2]=(uint8_t)x;to[3]=(uint8_t)(x>>8);
    last_clone_target=target;
    fprintf(stderr,"[som-ai] SPAWN copied monster id %u from 7E%04X to 7E%04X; undo with undo_spawn\n",
        (unsigned)from[0x180],SOM_MONSTER_BASE+(unsigned)source*SOM_OBJECT_SIZE,
        SOM_MONSTER_BASE+(unsigned)target*SOM_OBJECT_SIZE);
    return 1;
}
/* Living world (EXPERIMENTAL, opt-in): one native NPC walk per command file
 * write. Refused unless the ROM routines were verified at load, the enable
 * marker exists and som_npc_walk_refusal() accepts the live state. */
static const char *npc_command_file=SOM_NPC_COMMAND_FILE;
static const char *npc_enable_file=SOM_NPC_ENABLE_FILE;
static int npc_rom_verified;
static unsigned long npc_last_walk_frame;
static int npc_have_walked;
#define SOM_NPC_MIN_GAP_FRAMES 8u
/* Working villagers (src/som_npc_work.h): frames from the pack file. */
static const char *npc_work_pack_file=SOM_WORK_PACK_FILE;
static uint8_t *npc_work_pack;
static size_t npc_work_pack_size;
static int npc_work_pack_tried;
static SomNpcWorkState npc_work;
/* Reads a whole frame pack (at most 16 MiB) into memory. */
static void som_load_pack_file(const char *path,const char *what,uint8_t **pack,size_t *size){
    FILE *f=fopen(path,"rb");
    if(!f){fprintf(stderr,"[som-ai] %s: no frame pack %s\n",what,path);return;}
    if(fseek(f,0,SEEK_END)==0){
        const long n=ftell(f);
        if(n>10&&n<(16l<<20)&&fseek(f,0,SEEK_SET)==0&&(*pack=malloc((size_t)n))){
            if(fread(*pack,1,(size_t)n,f)==(size_t)n)*size=(size_t)n;
            else{free(*pack);*pack=NULL;}
        }
    }
    fclose(f);
    fprintf(stderr,"[som-ai] %s: frame pack %s (%lu bytes)\n",what,
        *pack?"loaded":"unreadable",(unsigned long)*size);
}
static void som_npc_work_load_pack(void){
    if(npc_work_pack_tried)return;
    npc_work_pack_tried=1;
    som_load_pack_file(npc_work_pack_file,"NPC work",&npc_work_pack,&npc_work_pack_size);
}
static uint8_t *som_npc_ram(size_t *size){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return NULL;
    *size=backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    return (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
}
static int som_npc_work_command(const char *line){
    size_t size=0;
    uint8_t *ram=som_npc_ram(&size);
    if(!strcmp(line,"npc_work_stop")){
        if(npc_work.active&&ram&&size==SOM_WRAM_SIZE){
            som_npc_work_end(&npc_work,ram);
            fprintf(stderr,"[som-ai] NPC WORK stopped\n");
        }
        return 1;
    }
    SomNpcWork work;
    if(!som_npc_parse_work(line,&work)){
        fprintf(stderr,"[som-ai] NPC work refused: malformed command\n");return 0;
    }
    if(!npc_rom_verified){fprintf(stderr,"[som-ai] NPC work refused: ROM routines not verified\n");return 0;}
    if(access(npc_enable_file,F_OK)!=0){fprintf(stderr,"[som-ai] NPC work refused: living world not enabled\n");return 0;}
    if(npc_work.active){fprintf(stderr,"[som-ai] NPC work refused: another villager is working\n");return 0;}
    if(!ram||size!=SOM_WRAM_SIZE)return 0;
    som_npc_work_load_pack();
    SomWorkEntry entry;
    const char *refusal=som_npc_work_refusal(ram,size,&work,npc_work_pack,npc_work_pack_size,&entry);
    if(refusal){fprintf(stderr,"[som-ai] NPC work refused: %s\n",refusal);return 0;}
    som_npc_work_begin(&npc_work,ram,&work,&entry,frame_number);
    fprintf(stderr,"[som-ai] NPC WORK map %u slot %u kind %02X at (%u,%u) dir %u, %u swings (%lu frames)\n",
        work.map,work.slot,work.kind,work.x,work.y,work.dir,work.cycles,npc_work.length);
    return 1;
}
static void som_npc_work_frame(void){
    if(!npc_work.active)return;
    size_t size=0;
    uint8_t *ram=som_npc_ram(&size);
    if(!ram||size!=SOM_WRAM_SIZE){npc_work.active=0;return;}
    const char *why=som_npc_work_tick(&npc_work,ram,frame_number);
    if(why)fprintf(stderr,"[som-ai] NPC WORK ended: %s\n",why);
}
static int som_npc_walk_command(const char *line){
    SomNpcWalk walk;
    if(!som_npc_parse_walk(line,&walk)){
        fprintf(stderr,"[som-ai] NPC refused: malformed command\n");return 0;
    }
    if(npc_work.active&&npc_work.slot==walk.slot){
        fprintf(stderr,"[som-ai] NPC refused: that villager is working\n");return 0;
    }
    if(!npc_rom_verified){fprintf(stderr,"[som-ai] NPC refused: ROM routines not verified\n");return 0;}
    if(access(npc_enable_file,F_OK)!=0){fprintf(stderr,"[som-ai] NPC refused: living world not enabled\n");return 0;}
    if(npc_have_walked&&frame_number<npc_last_walk_frame+SOM_NPC_MIN_GAP_FRAMES){
        fprintf(stderr,"[som-ai] NPC refused: rate limit\n");return 0;
    }
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return 0;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    size_t size=backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
    const char *refusal=som_npc_walk_refusal(ram,size,&walk);
    if(refusal){fprintf(stderr,"[som-ai] NPC refused: %s\n",refusal);return 0;}
    som_npc_apply_walk(ram,&walk);
    npc_have_walked=1;npc_last_walk_frame=frame_number;
    fprintf(stderr,"[som-ai] NPC WALK map %u slot %u kind %02X from (%u,%u) dir %u for %u frames\n",
        walk.map,walk.slot,walk.kind,walk.x,walk.y,walk.dir,walk.frames);
    return 1;
}
static void som_general_raid_command(void);
static void som_check_npc_command(void){
    if(!test_enabled||!game_loaded||!on_turbo||frame_number%SOM_TRIGGER_POLL_FRAMES)return;
    if(access(npc_command_file,F_OK)!=0)return;
    char line[96]={0};
    FILE *input=fopen(npc_command_file,"r");
    if(!input)return;
    int have=fgets(line,sizeof(line),input)!=NULL;
    fclose(input);
    if(unlink(npc_command_file)!=0||!have)return;
    line[strcspn(line,"\r\n")]=0;
    if(!strncmp(line,"npc_work",8))som_npc_work_command(line);
    else if(!strcmp(line,"general_raid"))som_general_raid_command();
    else som_npc_walk_command(line);
}
static int som_undo_spawn(void){
    if(!undo_ready||!backend_retro_unserialize){
        fprintf(stderr,"[som-ai] UNDO refused: no spawn snapshot\n");return 0;
    }
    int ok=backend_retro_unserialize(undo_state,undo_size);
    if(ok){native_move_handoff.frames=0;som_environment_clear();}
    if(ok&&undo_world&&som_world_load_text_ex(&world,undo_world,prog_rom,NULL)){
        som_world_reset_runtime();som_world_touch(&world);
    }
    free(undo_world);undo_world=NULL;
    undo_ready=0;
    familiar.slot=familiar.target=-1;familiar_pending=0;   /* memory is pre-clone */
    familiar_carry.valid=0;
    som_tk_reset(&telekinesis);
    unlink(familiar_file);
    fprintf(stderr,ok?"[som-ai] UNDO restored the pre-spawn snapshot\n":
                      "[som-ai] UNDO failed to restore the snapshot\n");
    return ok;
}
static void som_start_action(SomAction action){
    if(action==SOM_ACT_SNAPSHOT){som_snapshot();return;}
    /* A caster's attack is the glove punch like anyone's: the mage bolt
     * rides on it (som_mage_bolt_frame), AI or player. */
    if(action==SOM_ACT_ATTACK&&!som_disc_caster(disciplines.selected))som_combo_swing(0);
    /* The AI's attack runs the class's B chain only in a fight (a monster
     * within 80 px): cutting grass it keeps the sword it took out (the
     * chain swapped it for the ninja's glove, which cuts nothing, 3 misses
     * per patch, 2026-11-20). */
    uint8_t *chain_ram=backend_retro_get_memory_data?
        (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
    if(action==SOM_ACT_ATTACK&&som_taijutsu_peek()!=SOM_NO_WEAPON&&chain_ram&&
       som_bun_toucher(chain_ram,(int)som_bun_u16(chain_ram+0xE002),(int)som_bun_u16(chain_ram+0xE004),
                       80,80,familiar.slot)>=0){
        uint8_t *ram=chain_ram;
        const unsigned want=som_taijutsu_peek();
        if(ram&&som_equip_weapon_direct(ram,want)==SOM_EQUIP_OK){
            som_taijutsu_advance();
            fprintf(stderr,"[som-ai] TAIJUTSU %s (AI)\n",som_weapon_types[want]);
        }
    }
    active_action=action;
    action_frames=som_action_frames(action);
    armed=1;cancelled=0;completed=0;
    start_frame=frame_number;injected_queries=0;
    fprintf(stderr,"[som-ai] TRIGGERED %s at frame %lu for %u frames\n",
        som_action_name(action),start_frame,action_frames);
}
/* File commands are polled from the emulation thread.
 * A new command may replace an unfinished hold; physical input still wins. */
static void som_auto_tick(void){
    static const SomAction sequence[]={SOM_ACT_RIGHT,SOM_ACT_ATTACK,
        SOM_ACT_DOWN,SOM_ACT_ATTACK,SOM_ACT_LEFT,SOM_ACT_ATTACK,
        SOM_ACT_UP,SOM_ACT_ATTACK};
    if(!autonomous_mode)return;
    if(frame_number>=auto_deadline){
        autonomous_mode=0;
        fprintf(stderr,"[som-ai] AUTO COMPLETE after limited demo\n");
        return;
    }
    if(armed)return;
    /* Delay between actions allows attack recovery and visible stop frames. */
    if(frame_number<start_frame+action_frames+18)return;
    som_start_action(sequence[auto_step%8u]);
    auto_step++;
}
static int som_clone_source(unsigned map){
    return map==128u||map==130u;
}
static int som_clone_command(const char *command){
    if(strncmp(command,"clone_map_",10))return -1;
    if(!som_clones_enabled)return 0;
    const char *action=command+10;
    uint8_t *ram=som_field_ram();
    if(!strcmp(action,"list")){
        for(unsigned i=0;i<SOM_CLONE_COUNT;i++){
            const SomCloneMap *map=&som_clone_maps[i];
            fprintf(stderr,"[som-ai] clone %u %s (template %u)\n",map->id,map->name,map->template_id);
        }
        if(ram){
            const SomCloneMap *map=som_clone_by_id(som_word(ram+0xDC)&0x1ffu);
            if(map){
                char label[64];
                snprintf(label,sizeof(label),"%s|map %u from %u",map->name,map->id,map->template_id);
                som_overlay_say(&overlay,label,SOM_MESSAGE_FRAMES);
            }
        }
        return 1;
    }
    if(!ram||ram[0xFF]||ram[0xF1]||ram[0x52]||som_clone_pending||arena_pending||
       native_move_handoff.frames||evade_active||blink_active||special_stage||bash_stage)return 0;
    const unsigned current=som_word(ram+0xDC)&0x1ffu;
    if(!strcmp(action,"return")){
        if(!som_clone_by_id(current)||!som_clone_source(som_word(ram+0xCE08)&0x1ffu))return 0;
        const unsigned who=som_pad1_member_in(ram);
        uint8_t *hero=ram+0xE000u+who*0x200u;
        if(hero[0]!=1u)return 0;
        som_put_word(ram+0xD4,(uint16_t)(who*0x200u));
        hero[0x4A]=0x80;    /* native C0:B60E / BBD1 return-door request */
        fprintf(stderr,"[som-ai] clone return requested from %u\n",current);
        return 1;
    }
    unsigned id;
    char tail;
    if(!som_clone_source(current)||sscanf(action,"%3u%c",&id,&tail)!=1)return 0;
    const SomCloneMap *map=som_clone_by_id(id);
    if(!map||!som_arena_go(ram,map->arrival,0))return 0;
    som_clone_pending=map;
    som_clone_origin=current;
    som_clone_deadline=frame_number+180u;
    return 1;
}
static void som_clone_after(void){
    if(!som_clones_enabled)return;
    if(!som_clone_pending){
        const uint8_t *field=som_field_ram();
        if(!field||field[0xFF]||field[0xF1])return;
        const unsigned current=som_word(field+0xDC)&0x1ffu;
        if(som_clone_shown==current)return;
        som_clone_shown=current;
        const SomCloneMap *map=som_clone_by_id(current);
        if(map){
            char label[64];
            snprintf(label,sizeof(label),"%s|map %u from %u",map->name,map->id,map->template_id);
            som_overlay_say(&overlay,label,SOM_MESSAGE_FRAMES);
        }
        return;
    }
    uint8_t *ram=som_live_wram();
    if(!ram||frame_number>som_clone_deadline){som_clone_pending=NULL;return;}
    const SomCloneMap *map=som_clone_pending;
    /* C1:E7CF has snapshotted the original world and staged the native
     * arrival. Redirect before the fade completes and C0:B03F loads it. */
    if(ram[0xFF]!=0x40u||ram[0xE8]!=0||som_word(ram+0x10E)!=map->arrival||
       (som_word(ram+0xDC)&0x1ffu)!=map->template_id||
       (som_word(ram+0xCE08)&0x1ffu)!=som_clone_origin)return;
    som_put_word(ram+0xDC,map->id);
    fprintf(stderr,"[som-ai] clone %u %s (template %u), returning to %u\n",
            map->id,map->name,map->template_id,som_clone_origin);
    som_clone_pending=NULL;
}

static int som_handle_command(const char *command){
    if(!command||!*command||!test_enabled||!game_loaded||!on_turbo)return 0;
    const int env_result=som_environment_command(command);
    if(env_result>=0)return env_result;
    const int clone_result=som_clone_command(command);
    if(clone_result>=0)return clone_result;
    if(!strcmp(command,"p2_ai_on")||!strcmp(command,"p2_ai_off")){
        const int want=!strcmp(command,"p2_ai_on");
        if(gambits.player2!=want){gambits.player2=want;som_p2ai_switched();}
        return 1;
    }
    {const int r=som_world_command(command);if(r>=0)return r;}
    {const int r=som_world_info_command(command);if(r>=0)return r;}
    {const int r=som_sem_command(command);if(r>=0)return r;}
    if(!strcmp(command,"ecology_scan")){som_eco_scan_log();return 1;}   /* the encounter table */
    {   /* "ecology_visit <n>": the map of encounter n by the transition whose
         * spawn window holds its general (or the first into the map) */
        unsigned want;
        if(sscanf(command,"ecology_visit %u",&want)==1){
            if(want>=som_eco_n())return 0;
            const SomEcoEncounter *e=&som_eco_encounters[want];
            char go[48];
            if(e->entry!=0xFFFFu)snprintf(go,sizeof(go),"goto_map %u %u",e->map,e->entry);
            else snprintf(go,sizeof(go),"goto_map %u",e->map);
            fprintf(stderr,"[som-ai] ECOLOGY visit #%u: %s\n",want,go);
            return som_handle_command(go);
        }
    }
    {
        /* "goto_map <map> [transition]": the game's own map change (an event
         * script, as Watts' arena does), by the first transition into the map
         * or the one given. Debug and headless tests only. */
        unsigned want,via;
        const int got=sscanf(command,"goto_map %u %u",&want,&via);
        if(got>=1){
            uint8_t *ram=som_live_wram();
            const uint8_t *table=som_rom_at(0xC83000u,0x1000u);
            if(!ram||!table||want>=0x200u)return 0;
            const int t=got==2?(int)via:som_arena_transition_to(table,want,0x400u);
            if(t<0||!som_arena_go(ram,(unsigned)t,0)){
                fprintf(stderr,"[som-ai] GOTO map %u: no transition or not in idle field play\n",want);
                return 0;
            }
            fprintf(stderr,"[som-ai] GOTO map %u by transition %03X\n",want,(unsigned)t);
            return 1;
        }
    }
    if(!strcmp(command,"camera_on")){unlink(camera_off_file);camera_off=0;return 1;}
    if(!strcmp(command,"light_on")){unlink(light_off_file);light_off=0;return 1;}
    if(!strcmp(command,"stealth_snuff")){         /* the darkness classes' Up, Up + X, for tests */
        uint8_t *ram=som_field_ram();
        if(!ram)return 0;
        som_snuff_toggle(ram);
        return 1;
    }
    if(!strcmp(command,"light_off")){
        FILE *off=fopen(light_off_file,"w");
        if(off)fclose(off);
        light_off=1;
        return 1;
    }
    if(!strncmp(command,"light_here",10)&&(command[10]==' '||!command[10])){
        /* light_here <0-90>: this map's darkness; 0 lights it fully again */
        const uint8_t *ram=som_live_wram();
        const long asked=command[10]?strtol(command+11,NULL,10):60L;
        if(!ram)return 0;
        if(asked<0||asked>90){   /* "-5" once became 90 % (2026-12-01) */
            som_overlay_set(&overlay,"Lighting: darkness is 0-90",SOM_MESSAGE_FRAMES/2u);
            return 0;
        }
        const unsigned percent=(unsigned)asked;
        if(!light_maps_loaded)som_light_maps_load();
        const unsigned map=som_bun_u16(ram+0xDCu);
        som_light_map_set(&light_maps,map,percent);
        fprintf(stderr,"[som-ai] LIGHT map %u darkness %u%%\n",map,som_light_map_percent(&light_maps,map));
        char said[48];
        snprintf(said,sizeof(said),"Lighting: map %u|darkness %u%%",map,som_light_map_percent(&light_maps,map));
        som_overlay_set(&overlay,said,SOM_MESSAGE_FRAMES/2u);
        return som_light_maps_save();
    }
    if(!strcmp(command,"camera_off")){
        FILE *off=fopen(camera_off_file,"w");
        if(off)fclose(off);
        camera_off=1;
        return 1;
    }
    if(!strcmp(command,"ai_on")){
        if(!som_write_ring_ai_marker())return 0;
        ring_ai_enabled=1;ring_ai_grace_until=frame_number+30;
        fprintf(stderr,"[som-ai] MANUAL AI START signal ready%s\n",
                direct_transport?" in process":" on disk");
        return 1;
    }
    if(!strcmp(command,"ai_off")){
        ally_order.until=0;
        ring_ai_enabled=0;ring_ai_pending=0;armed=0;cancelled=1;gambits.open=0;
        if(!direct_transport)unlink(ring_ai_file);
        idle_started=1;
        fprintf(stderr,"[som-ai] MANUAL AI STOP\n");
        return 1;
    }
    if(!strcmp(command,"auto_on")){
        autonomous_mode=1;auto_step=0;auto_deadline=frame_number+600;
        start_frame=frame_number>50?frame_number-50:0;action_frames=0;
        fprintf(stderr,"[som-ai] AUTO START: bounded 600-frame movement/attack demo\n");
        return 1;
    }
    if(!strcmp(command,"clone_enemy")||!strcmp(command,"summon_familiar")){
        familiar_pending=!strcmp(command,"summon_familiar");
        if(familiar_pending&&(familiar.slot>=0||familiar_carry.valid)){
            familiar_pending=0;
            fprintf(stderr,"[som-ai] FAMILIAR refused: one is already with you\n");
            return 0;
        }
        if(familiar_pending){
            const uint8_t *ram=backend_retro_get_memory_data?
                (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
            if(!som_summon_allowed(ram)){
                familiar_pending=0;
                som_overlay_say(&overlay,"^Only summoners can summon",SOM_MESSAGE_FRAMES);
                fprintf(stderr,"[som-ai] FAMILIAR refused: the leader is not a summoner\n");
                return 0;
            }
        }
        if(som_clone_enemy()){som_familiar_bind();return 1;}
        if(clone_no_slot){
            clone_pending_until=frame_number+SOM_CLONE_WAIT_FRAMES;
            fprintf(stderr,"[som-ai] SPAWN waiting up to 10 s for a free monster slot\n");
        }else familiar_pending=0;
        return clone_no_slot;
    }
    if(!strcmp(command,"dismiss_familiar")){som_familiar_dismiss();return 1;}
    if(!strcmp(command,"party_release")){ally_order.until=0;return 1;}
    if(!strncmp(command,"party_order_",12)){
        unsigned map,slot,identity;char tail;
        if(sscanf(command+12,"%3u_%1u_%3u%c",&map,&slot,&identity,&tail)!=3||
           map>0x1FFu||slot>SOM_ALLY_SUPPORT_SLOT||identity>=0x80u)return 0;
        const uint8_t *ram=backend_retro_get_memory_data?
            backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
        if(!ram||(som_word(ram+0xDC)&0x1FFu)!=map)return 0;
        ally_order.map=map;ally_order.slot=slot;ally_order.identity=identity;
        ally_order.until=frame_number+SOM_ALLY_ORDER_FRAMES;
        return 1;
    }
    {   /* ally_class_<who 1|2>_<class>: the girl's or the sprite's class. */
        unsigned who=0,cls=0;char tail;
        if(!strncmp(command,"ally_class_",11)&&sscanf(command+11,"%1u_%2u%c",&who,&cls,&tail)==2&&
           who>=1u&&who<=2u&&cls<SOM_DISCIPLINE_COUNT){
            if(!som_disc_may(&disciplines,who,cls))return 0;
            disciplines.party[who-1u]=(uint8_t)cls;disciplines.who=(uint8_t)who;
            som_party_class_saved();
            return 1;
        }
    }
    {
        unsigned cls=som_shinobi[3];char tail;
        if((!strcmp(command,"companion")||
            (!strncmp(command,"companion_",10)&&sscanf(command+10,"%2u%c",&cls,&tail)==1))&&
           cls<SOM_DISCIPLINE_COUNT){
            companion.cls=cls;
            if(companion.active)return 1;               /* a new class for her */
            memset(&companion,0,sizeof(companion));companion.cls=cls;companion.active=1;
            if(familiar.slot>=0||familiar_carry.valid)return 1;    /* she takes it over */
            familiar_pending=1;
            fprintf(stderr,"[som-ai] COMPANION as %s\n",som_discipline_names[cls]);
            if(som_clone_enemy()){som_familiar_bind();return 1;}
            if(clone_no_slot){
                clone_pending_until=frame_number+SOM_CLONE_WAIT_FRAMES;
                return 1;
            }
            familiar_pending=0;companion.active=0;
            fprintf(stderr,"[som-ai] COMPANION refused: no monster to take the shape of\n");
            return 0;
        }
    }
    /* The AI's dodge: the same evade as the player's A. Kawarimi and
     * Shunshin are AI-only jutsu (not on any button yet). */
    if(!strcmp(command,"telekinesis")||!strcmp(command,"pull_chest"))
        return som_telekinesis_cast(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    /* evade_up/down/left/right: the AI's dodge in a direction (an escape
     * goes along its route, not back into the monster behind it). */
    if(!strncmp(command,"evade_",6)){
        const char *d=command+6;
        const int dx=!strcmp(d,"right")?1:!strcmp(d,"left")?-1:0;
        const int dy=!strcmp(d,"down")?1:!strcmp(d,"up")?-1:0;
        if(!dx&&!dy)return 0;
        evade_dir_x=dx;evade_dir_y=dy;
        const int ok=som_evade_start(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
        evade_dir_x=evade_dir_y=0;
        return ok;
    }
    if(!strcmp(command,"evade"))
        return som_evade_start(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    {
        int tx,ty;char tail;
        if(!strncmp(command,"blink_",6)&&sscanf(command+6,"%3d_%3d%c",&tx,&ty,&tail)==2)
            return som_blink_start(backend_retro_get_memory_data?
                (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL,tx,ty);
    }
    /* Headless tests only (FLXTR_SOM_TEST_COMMANDS=1, set by
     * tools/som_headless/run.py; never in the live game): set a discipline's
     * level, e.g. test_level_2_9 = Ninjutsu 9, to exercise the perks. */
    {
        const char *tests=getenv("FLXTR_SOM_TEST_COMMANDS");
        unsigned d,l;char tail;
        if(tests&&!strcmp(tests,"1")&&!strncmp(command,"test_level_",11)&&
           sscanf(command+11,"%2u_%3u%c",&d,&l,&tail)==2&&d<SOM_DISCIPLINE_COUNT&&l>=1u&&l<=100u){
            disciplines.level[d]=(uint16_t)l;
            fprintf(stderr,"[som-ai] TEST %s level %u\n",som_discipline_names[d],l);
            return 1;
        }
    }
    {const int r=som_perk_rt_command(command);if(r>=0)return r;}
    {   /* shuriken_pouch_<n>: every hero's pouch (tests) */
        unsigned n;char tail;
        if(sscanf(command,"shuriken_pouch_%2u%c",&n,&tail)==1&&n<=SOM_POUCH){
            memset(shuriken_pouch,(int)n,sizeof(shuriken_pouch));return 1;
        }
        if(sscanf(command,"ammo_%2u%c",&n,&tail)==1&&n<=SOM_AMMO_JAVELINS){   /* tests: every other kind */
            memset(ammo_javelins,(int)n,3);memset(ammo_bombs,(int)n,3);
            memset(ammo_mines,(int)(n<SOM_AMMO_MINES?n:SOM_AMMO_MINES),3);memset(ammo_holy,(int)n,3);return 1;
        }
    }
    {   /* gear_throw_<class>_<n>: the thrown look (the GEAR page's Y row) */
        unsigned c,n;char tail;
        if(sscanf(command,"gear_throw_%2u_%1u%c",&c,&n,&tail)==2&&c<SOM_DISCIPLINE_COUNT&&n<som_gear_throw_count(c)){
            gear_throw[c]=(uint8_t)n;som_gear_save();return 1;
        }
    }
    if(!strcmp(command,"fuma_swap"))
        return som_fuma_swap(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    if(!strcmp(command,"kawarimi"))
        return som_kawarimi_arm(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    if(!strcmp(command,"shunshin"))
        return som_shunshin_start(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    if(!strcmp(command,"summon_boss"))return som_summon_boss();
    if(!strcmp(command,"vram_dump")){som_vram_dump();return 1;}
    if(!strcmp(command,"weapon_trace")){
        if(!som_weapon_trace_allocate())return 0;
        weapon_trace_on=1;som_weapon_trace_reset();
        som_overlay_say(&overlay,"WEAPON TRACE ON|Equip via native ring",SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] WEAPON TRACE armed; equip via native ring\n");
        return 1;
    }
    /* The AI picks the discipline that fits (bridge som_class_director). */
    /* party_class_W_C: member W (1 girl, 2 sprite) takes class C (look checks). */
    if(!strncmp(command,"party_class_",12)){
        unsigned w=0,c=0;
        if(sscanf(command+12,"%u_%u",&w,&c)!=2||w<1u||w>2u||c>=SOM_DISCIPLINE_COUNT)return 0;
        disciplines.party[w-1u]=(uint8_t)c;
        som_party_class_saved();
        return 1;
    }
    /* class_level_C_N: class C at level N (tests of level-gated moves) */
    if(!strncmp(command,"class_level_",12)){
        unsigned c=0,n=0;
        if(sscanf(command+12,"%u_%u",&c,&n)!=2||c>=SOM_DISCIPLINE_COUNT||n<1u||n>100u)return 0;
        disciplines.level[c]=(uint16_t)n;
        fprintf(stderr,"[som-ai] CLASS %s level %u (test)\n",som_discipline_names[c],n);
        return 1;
    }
    /* class_move: the actor's L2+X class move (Whirlwind ... Grim Reaper) */
    if(!strcmp(command,"class_move")){
        uint8_t *cram=backend_retro_get_memory_data?(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
        const int ok=cram&&som_class_move(cram);
        fprintf(stderr,"[som-ai] CLASS MOVE %s (class %u)\n",ok?"done":"refused",som_actor_class());
        return ok;
    }
    /* creator_open: the ACT menu's debug creator, for the hero pad 1 plays */
    if(!strcmp(command,"creator_open")){som_gambit_result(SOM_GAMBIT_CREATOR);return 1;}
    /* hair_W_S_C: hero W (0 boy, 1 girl, 2 sprite) wears hair style S in
     * colour C (som_hair.h; look checks). */
    if(!strncmp(command,"hair_",5)){
        unsigned w=0,st=0,c=0;
        som_heads_load();
        if(sscanf(command+5,"%u_%u_%u",&w,&st,&c)!=3||w>2u||st>=SOM_OWN_STYLES+head_pack.count||c>=SOM_HAIR_COLOURS)return 0;
        creator_hair[w]=(uint8_t)st;creator_hair_colour[w]=(uint8_t)c;
        {const uint8_t *e=som_hero_head(w);
         fprintf(stderr,"[som-ai] HAIR %s %s%02X %s\n",som_party_names[w],e?"head ":som_own_style_names[st%SOM_OWN_STYLES],
                 e?e[0]:0u,som_hair_colour_names[c]);}
        return 1;
    }
    if(!strncmp(command,"class_",6)){
        char *end=NULL;
        const unsigned long n=!strcmp(command+6,"none")?SOM_DISCIPLINE_NONE:
            strtoul(command+6,&end,10);
        if(n!=SOM_DISCIPLINE_NONE&&(!end||*end||end==command+6||n>=SOM_DISCIPLINE_COUNT))return 0;
        if(!som_disc_may(&disciplines,0u,(unsigned)n))return 0;
        if(disciplines.selected!=n){
            disciplines.selected=(uint8_t)n;
            som_disc_save();som_class_selected();
            if(gambits.debug_messages&&n<SOM_DISCIPLINE_COUNT){
                char text[64];
                snprintf(text,sizeof(text),"^%s|AI chose this class",som_discipline_names[n]);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);
            }
            fprintf(stderr,"[som-ai] DISCIPLINE selected=%lu by the AI (saved)\n",n);
        }
        return 1;
    }
    /* Cast from the party member currently bound to pad 1. */
    if(!strncmp(command,"cast_",5)&&som_rom&&backend_retro_get_memory_data){
        uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(!ram)return 0;
        const unsigned who=som_pad1_member_in(ram);
        const unsigned d=som_disc_member_class(&disciplines,who);
        const int want_attack=!strcmp(command+5,"attack"),want_heal=!strcmp(command+5,"heal");
        if(!strcmp(command+5,"revive"))
            return som_try_revivifier(ram,who,ring_ai_enabled);
        if(!want_attack&&!want_heal&&strcmp(command+5,"buff"))return 0;
        for(unsigned i=0;i<som_class_spell_count(d);i++){
            const unsigned spell=som_class_spell(d,i);
            const uint8_t *row=som_rom_at(0xD02AD0u+64u*spell,16u);
            if(!row)continue;
            const int target_kind=som_cast_target_kind(row);
            const uint8_t *caster=ram+0xE000u+0x200u*who;
            if(target_kind<0||caster[0]!=1u||!som_word(caster+0x182u)||
               caster[0x186u]<row[15])continue;
            /* Skip a spell that cannot affect the current scene; don't let
             * the first matching spell block a later affordable/useful one. */
            if(target_kind==0x81u&&som_cast_target(ram,who)<0)continue;
            if((target_kind==0x01u||target_kind==0u)&&som_bolt_heal_spell(spell)&&
               som_most_hurt_hero(ram,spell)<0)continue;
            const int heal=spell==0x0Bu;    /* Cure Water */
            if(want_attack?row[8]==0x81u:want_heal?heal:(row[8]!=0x81u&&!som_bolt_heal_spell(spell)))
                if(who?som_cast_spell_by(ram,who,spell):som_cast_spell(ram,spell))return 1;
        }
        return 0;
    }
    /* flykick: Martial Arts' flying kick for the AI (as X/Triangle). */
    if(!strcmp(command,"flykick")){
        uint8_t *ram=backend_retro_get_memory_data?
            backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
        flykick_from_ai=1;
        const int ok=som_flykick_start(ram);
        if(!ok)flykick_from_ai=0;
        return ok;
    }
    /* style_<0-2> / style_next: the class's B weapon style (fast,
     * balanced, heavy). throw: Samurai's grab and throw (AI). */
    if(!strncmp(command,"style_",6)){
        if(disciplines.selected>=SOM_DISCIPLINE_COUNT)return 0;
        if(!strcmp(command+6,"next")){som_style_cycle(-1,0);return 1;}
        if(command[6]>='0'&&command[6]<'0'+(int)SOM_STYLES_PER_CLASS&&!command[7]){
            som_style_cycle(command[6]-'0',0);return 1;
        }
        return 0;
    }
    if(!strcmp(command,"throw"))
        return som_throw_start(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    /* iai_3 / iai_4: Bushido's Iaijutsu for the AI (same cooldown). */
    if(!strcmp(command,"iai_3")||!strcmp(command,"iai_4")){
        special_from_ai=1;
        const int ok=som_iai_start(command[4]=='4'?SOM_IAI_HELD_LEVEL:SOM_IAI_LEVEL);
        special_from_ai=0;
        return ok;
    }
    /* special_<1-8>: the primary weapon's charge level, without holding. */
    if(!strncmp(command,"special_",8)&&command[8]>='1'&&command[8]<='8'&&!command[9])
    {
        special_from_ai=1;
        const int ok=som_special_start(0,(unsigned)(command[8]-'0'));
        special_from_ai=0;
        return ok;
    }
    if(!strncmp(command,"equip_",6)){
        for(unsigned t=0;t<8u;t++)
            if(!strcmp(command+6,som_weapon_types[t]))
                return som_equip_weapon(backend_retro_get_memory_data?
                    (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL,t);
    }
    /* Tool-only: apply the preserved device-wide levels to the save in play. */
    if(!strcmp(command,"progress_claim_legacy"))return som_prog_claim_legacy();
    if(!strcmp(command,"next_weapon"))
        return som_cycle_weapon(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    if(!strncmp(command,"give_",5)){
        for(unsigned t=0;t<8u;t++)
            if(!strcmp(command+5,som_weapon_types[t]))
                return som_give_weapon(backend_retro_get_memory_data?
                    (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL,t);
    }
    if(!strcmp(command,"use_candy"))return som_use_candy(som_live_wram(),0u);
    if(!strcmp(command,"use_candy_1"))return som_use_candy(som_live_wram(),1u);
    if(!strcmp(command,"use_candy_2"))return som_use_candy(som_live_wram(),2u);
    if(!strcmp(command,"use_rope"))return som_use_rope(som_live_wram());
    if(!strcmp(command,"use_herb"))
        return som_use_herb(backend_retro_get_memory_data?
            (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL);
    if(!strcmp(command,"pal_trace")){
        pal_trace_frames=0;pal_trace_on=1;
        som_overlay_say(&overlay,"Recording 8 s: move now!",SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] PALETTE TRACE started\n");
        return 1;
    }
    if(!strcmp(command,"undo_spawn"))return som_undo_spawn();
    if(!strcmp(command,"auto_off")){
        autonomous_mode=0;armed=0;
        fprintf(stderr,"[som-ai] AUTO STOP\n");
        return 1;
    }
    if(autonomous_mode){autonomous_mode=0;armed=0;}
    SomAction action=som_parse_action(command);
    if(action==SOM_ACT_NONE){fprintf(stderr,"[som-ai] unknown action %s\n",command);return 0;}
    som_start_action(action);
    return 1;
}
static void som_check_trigger(void){
    if(!test_enabled||!game_loaded||!on_turbo||
       frame_number%SOM_TRIGGER_POLL_FRAMES)return;
    /* A newer action file command replaces an unfinished hold, so the
     * planner can steer continuously instead of tap-wait-tap. */
    if(!armed&&trigger_file&&access(trigger_file,F_OK)==0){
        if(unlink(trigger_file)==0){som_start_action(SOM_ACT_RIGHT);return;}
        fprintf(stderr,"[som-ai] could not consume legacy trigger\n");
    }
    if(access(action_file,F_OK)!=0)return;
    char command[40]={0};
    FILE *input=fopen(action_file,"r");
    if(!input)return;
    int have=fgets(command,sizeof(command),input)!=NULL;
    fclose(input);
    if(unlink(action_file)!=0)return;
    if(!have)return;
    command[strcspn(command,"\r\n")]=0;
    som_handle_command(command);
}

/* Show one message from the SkyLoft bridge. '|' starts the second line. */
static void som_check_message(void){
    if(!test_enabled||!game_loaded||!on_turbo||frame_number%SOM_MESSAGE_POLL_FRAMES)return;
    if(access(message_file,F_OK)!=0)return;
    char text[96]={0};
    FILE *input=fopen(message_file,"r");
    if(!input)return;
    int have=fgets(text,sizeof(text),input)!=NULL;
    fclose(input);
    unlink(message_file);
    if(!have)return;
    const char *content=text+(text[0]=='^');
    if(!strncmp(content,"AI:",3)){
        const char *thought=content+3;
        while(*thought==' ')thought++;
        if(som_overlay_thought(&overlay,thought,SOM_MESSAGE_FRAMES))
            fprintf(stderr,"[som-ai] THOUGHT %s\n",thought);
        return;
    }
    /* Non-thought bridge diagnostics use the ordinary status box and remain
     * opt-in through the AI debug messages setting. */
    if(gambits.debug_messages&&som_overlay_set(&overlay,content,SOM_MESSAGE_FRAMES))
        fprintf(stderr,"[som-ai] DEBUG MESSAGE %s\n",content);
}
RETRO_API bool flxtr_som_ai_command(const char *command){
    return som_handle_command(command)!=0;
}
RETRO_API bool flxtr_som_ai_message(const char *text){
    return test_enabled&&game_loaded&&on_turbo&&text&&
           som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES)!=0;
}
RETRO_API bool flxtr_som_ai_enabled(void){return ring_ai_enabled!=0;}
RETRO_API unsigned flxtr_som_ai_familiar(void){
    return familiar.slot>=0?(unsigned)familiar.slot+1u:0u;
}
RETRO_API void flxtr_som_ai_gambits(char output[SOM_GAMBIT_COUNT+1]){
    if(output)som_gambit_format(&gambits,output);
}
/* The hero's position on the base 256x224 screen (feet), from read-only
 * WRAM. Best source: his own sprite pieces in the OAM shadow (centre x =
 * pieces' middle, feet 3 lines above their bottom; measured against
 * E002/E004 on the Steam Link), which stays right when the camera stops at
 * a room or map edge. The camera offset this implies is remembered for the
 * frames he blinks (no pieces); without one, the old guess: a camera
 * centred on him, clamped to the map size (7E:00C0/00C2). Field mode only. */
static int som_cam_valid;
static long som_cam_x,som_cam_y;
static unsigned som_cam_map;
static int som_hero_screen(int *x,int *y){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    if(ram[0xE000]!=1||ram[0x00E4]!=1||ram[0x00E6]!=0x0F||ram[0x00D0]!=0)return 0;
    long w=ram[0xC0]|ram[0xC1]<<8,h=ram[0xC2]|ram[0xC3]<<8;
    long hx=ram[0xE002]|ram[0xE003]<<8,hy=ram[0xE004]|ram[0xE005]<<8;
    if(w<256||h<224||w>4096||h>4096)return 0;
    const unsigned map=som_bun_u16(ram+0xDC);
    if(som_cam_valid&&som_cam_map!=map)som_cam_valid=0;
    int min_x=1000,max_x=-1000,max_y=-1000;
    for(unsigned i=0;i<128u;i++){
        const uint8_t *e=ram+0x0800u+4u*i;
        if(!som_bun_hero_piece(e,0u))continue;
        int px=(int)(e[0]|(((ram[0x0A00u+i/4u]>>(2u*(i%4u)))&1u)<<8));
        if(px>=256)px-=512;
        if(px<min_x)min_x=px;
        if(px>max_x)max_x=px;
        if((int)e[1]>max_y)max_y=e[1];
    }
    if(max_y>=0){
        const long sx=(min_x+max_x+16)/2,sy=max_y+16-3;
        som_cam_x=hx-sx;som_cam_y=hy-sy;som_cam_valid=1;som_cam_map=map;
        *x=(int)sx;*y=(int)sy;
        return 1;
    }
    if(som_cam_valid){*x=(int)(hx-som_cam_x);*y=(int)(hy-som_cam_y);return 1;}
    hx%=w;hy%=h;
    long cam_x=hx-128,cam_y=hy-112;
    if(cam_x<0)cam_x=0;
    if(cam_x>w-256)cam_x=w-256;
    if(cam_y<0)cam_y=0;
    if(cam_y>h-224)cam_y=h-224;
    *x=(int)(hx-cam_x);*y=(int)(hy-cam_y);
    return 1;
}
/* Frame timing (src/som_perf.h): off unless FLXTR_SOM_PERF=1 or the marker
 * exists. PERF_NOW() is 0 while off, and every PERF_* use checks it. */
#define SOM_PERF_FILE "/tmp/flxtr-som-perf.json"
#define SOM_PERF_MARKER "/tmp/flxtr-som-perf-enable"
#ifndef SOM_PERF_DISABLED
static const char *perf_file=SOM_PERF_FILE,*perf_marker=SOM_PERF_MARKER;
static int perf_on,perf_env=-1;
static SomPerfWindow perf;
static uint64_t perf_last_start,perf_window_start,perf_cb_us;
static unsigned long perf_seq,perf_check;
static struct rusage perf_ru;
#define PERF_NOW() (perf_on?som_perf_now_us():0u)
#define PERF_ADD(phase,t0) do{if(t0)som_perf_add(&perf,(phase),som_perf_now_us()-(t0));}while(0)
static void som_perf_reset(uint64_t now){
    const uint32_t nominal=perf.nominal_us;
    memset(&perf,0,sizeof(perf));perf.nominal_us=nominal;
    perf_window_start=now;getrusage(RUSAGE_SELF,&perf_ru);
}
static double som_perf_tv(const struct timeval *a,const struct timeval *b){
    return (double)(a->tv_sec-b->tv_sec)+(double)(a->tv_usec-b->tv_usec)/1e6;
}
static void som_perf_flush(uint64_t now){
    struct rusage ru;getrusage(RUSAGE_SELF,&ru);
    perf.window_s=(double)(now-perf_window_start)/1e6;
    static char text[4096];
    const int n=som_perf_json(&perf,text,sizeof(text),++perf_seq,
        som_perf_tv(&ru.ru_utime,&perf_ru.ru_utime),som_perf_tv(&ru.ru_stime,&perf_ru.ru_stime),
        ru.ru_minflt-perf_ru.ru_minflt,ru.ru_majflt-perf_ru.ru_majflt,
        ru.ru_nvcsw-perf_ru.ru_nvcsw,ru.ru_nivcsw-perf_ru.ru_nivcsw);
    char temp[300];snprintf(temp,sizeof(temp),"%s.tmp",perf_file);
    int fd=n>0?open(temp,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0644):-1;
    if(fd>=0){
        const int ok=write(fd,text,(size_t)n)==n;
        if(close(fd)==0&&ok)rename(temp,perf_file);else unlink(temp);
    }
    som_perf_reset(now);
}
/* Start of retro_run: enable check, frame interval, window flush. */
static uint64_t som_perf_frame_begin(unsigned long frame){
    if(perf_env<0){const char *e=getenv("FLXTR_SOM_PERF");perf_env=e&&e[0]=='1';}
    if(frame>=perf_check){
        perf_check=frame+SOM_PERF_WINDOW;
        const int want=perf_env||access(perf_marker,F_OK)==0;
        if(want&&!perf_on){perf_last_start=0;som_perf_reset(som_perf_now_us());}
        perf_on=want;
    }
    if(!perf_on)return 0;
    const uint64_t now=som_perf_now_us();
    if(!perf.nominal_us&&backend_retro_get_system_av_info){
        struct retro_system_av_info av;memset(&av,0,sizeof(av));
        backend_retro_get_system_av_info(&av);
        if(av.timing.fps>1.0)perf.nominal_us=(uint32_t)(1e6/av.timing.fps+0.5);
    }
    if(perf_last_start)som_perf_interval(&perf,now-perf_last_start);
    perf_last_start=now;
    if(perf.frames>=SOM_PERF_WINDOW)som_perf_flush(now);
    perf.frames++;
    perf_cb_us=0;
    return now;
}
static void som_perf_frame_end(uint64_t t0,uint64_t core_us){
    if(!t0)return;
    const uint64_t run=som_perf_now_us()-t0;
    som_perf_add(&perf,SOM_PERF_RUN,run);
    som_perf_add(&perf,SOM_PERF_CORE,core_us>perf_cb_us?core_us-perf_cb_us:0);
    som_perf_add(&perf,SOM_PERF_PROXY,run>core_us?run-core_us:0);
}
#else
#define PERF_NOW() 0u
#define PERF_ADD(phase,t0) ((void)(t0))
static uint64_t perf_cb_us;
static uint64_t som_perf_frame_begin(unsigned long frame){(void)frame;return 0;}
static void som_perf_frame_end(uint64_t t0,uint64_t core_us){(void)t0;(void)core_us;}
#endif
/* Opt-in scheduling priority. Measured live on the Steam Link (2026-11-15,
 * 2 x 60 s each): RetroArch's own threads at nice -5 instead of 0 ran the game
 * at 50.1 instead of 48.7 frames/s with the AI decision rate unchanged
 * (3.10 vs 2.97/s). Off unless SOM_PRIORITY_FILE holds -10..-1. Applied at
 * frames 1 and 600 (RetroArch starts its video thread after load_game) to
 * threads named retroarch.exec that are still at nice 0; the SCHED_RR audio
 * thread and helper threads keep theirs. Removing the file takes effect at
 * the next launch. */
#define SOM_PRIORITY_FILE "/home/apps/retroarch/cores/experimental/som_ai_priority"
static const char *priority_file=SOM_PRIORITY_FILE;
static const char *priority_tasks="/proc/self/task";
static int som_priority_wanted(void){
    FILE *in=fopen(priority_file,"r");
    if(!in)return 0;
    int value=0;
    if(fscanf(in,"%d",&value)!=1)value=0;
    fclose(in);
    return value>=-10&&value<=-1?value:0;
}
/* Returns how many threads were changed. */
static int som_priority_apply(int value){
    if(!value)return 0;
    DIR *dir=opendir(priority_tasks);
    if(!dir)return 0;
    int changed=0;
    struct dirent *entry;
    while((entry=readdir(dir))!=NULL){
        char *end=NULL;long tid=strtol(entry->d_name,&end,10);
        if(tid<=0||!end||*end)continue;
        char path[300],name[32]={0};
        snprintf(path,sizeof(path),"%s/%ld/comm",priority_tasks,tid);
        FILE *in=fopen(path,"r");
        if(!in)continue;
        if(!fgets(name,sizeof(name),in))name[0]=0;
        fclose(in);
        name[strcspn(name,"\n")]=0;
        if(strcmp(name,"retroarch.exec"))continue;
        errno=0;
        const int now=getpriority(PRIO_PROCESS,(id_t)tid);
        if(errno||now!=0)continue;
        if(setpriority(PRIO_PROCESS,(id_t)tid,value)==0)changed++;
    }
    closedir(dir);
    return changed;
}
static void som_priority_frame(unsigned long frame){
    if(frame!=1u&&frame!=600u)return;
    const int value=som_priority_wanted();
    const int changed=som_priority_apply(value);
    if(changed)fprintf(stderr,"[som-ai] PRIORITY nice %d on %d RetroArch thread(s)\n",value,changed);
}
/* Soundtrack mixing. The Steam Link has one CPU core that the emulator
 * already fills, so the music is never decoded while it plays: the bridge
 * decodes each arrangement once, at the lowest priority, into a raw stereo
 * s16 file at the core's rate (`greenlink-audio --pcm`), then names that file
 * in SOM_MUSIC_PLAY. Every 30 frames the proxy checks that control file;
 * before each frame it reads what fits into a ~1 s ring (at most 16 KiB, a
 * page-cache read) and loops the file at its end. Every audio batch of the
 * core leaves with the music added. No control file, or an empty ring: the
 * batch passes through untouched. The core's sample rate is published in
 * SOM_MUSIC_RATE_FILE for the bridge. */
#define SOM_MUSIC_PLAY "/tmp/flxtr-som-music.play"
#define SOM_MUSIC_RATE_FILE "/tmp/flxtr-som-audio-rate"
static const char *music_play_file=SOM_MUSIC_PLAY,*music_rate_file=SOM_MUSIC_RATE_FILE;
static retro_audio_sample_batch_t frontend_audio_batch;
static SomMusicRing music_ring;
static int music_fd=-1;
static char music_path[512];
static unsigned long music_check_frame;
static size_t som_audio_batch(const int16_t *data,size_t frames){
    if(!frontend_audio_batch)return frames;
    if(reset_sleep)return frontend_audio_batch(data,frames);
    const uint64_t t0=PERF_NOW();
#ifndef SOM_PERF_DISABLED
    if(t0){
        perf.audio_frames+=frames;
        if(music_fd>=0&&music_ring.count<frames)perf.music_short+=frames-music_ring.count;
    }
#endif
    if(!music_ring.count||!data){
        const size_t r=frontend_audio_batch(data,frames);
        if(t0){const uint64_t d=som_perf_now_us()-t0;PERF_ADD(SOM_PERF_AUDIO,t0);perf_cb_us+=d;}
        return r;
    }
    static int16_t mixed[4096u*2u];
    size_t done=0;
    uint64_t mix_us=0,out_us=0;
    while(done<frames){
        const size_t n=frames-done<4096u?frames-done:4096u;
        const uint64_t m0=PERF_NOW();
        const size_t used=som_mix_apply(&music_ring,mixed,data+2u*done,n);
        (void)used;
        const uint64_t m1=PERF_NOW();
        frontend_audio_batch(mixed,n);
        if(m0){mix_us+=m1-m0;out_us+=som_perf_now_us()-m1;}
#ifndef SOM_PERF_DISABLED
        if(m0)perf.music_frames+=used;
#endif
        done+=n;
    }
#ifndef SOM_PERF_DISABLED
    if(t0){
        som_perf_add(&perf,SOM_PERF_MIX,mix_us);som_perf_add(&perf,SOM_PERF_AUDIO,out_us);
        perf_cb_us+=som_perf_now_us()-t0;
    }
#endif
    return frames;
}
RETRO_API void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb){
    load_backend();
    frontend_audio_batch=cb;
    backend_retro_set_audio_sample_batch(som_audio_batch);
}
static void som_music_stop(void){
    if(music_fd>=0){close(music_fd);music_fd=-1;}
    music_path[0]=0;
    som_mix_reset(&music_ring,music_ring.gain?music_ring.gain:SOM_MIX_GAIN_DEFAULT);
}
/* Follow the control file: a new path switches tracks at once, no file
 * stops the music. */
static void som_music_follow(void){
    char want[512]={0};
    FILE *in=fopen(music_play_file,"r");
    if(in){if(!fgets(want,sizeof(want),in))want[0]=0;fclose(in);}
    want[strcspn(want,"\r\n")]=0;
    if(!want[0]){if(music_path[0]){som_music_stop();fprintf(stderr,"[som-ai] MUSIC mix stopped\n");}return;}
    if(!strcmp(want,music_path)&&music_fd>=0)return;
    struct stat st;
    if(stat(want,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<4){
        fprintf(stderr,"[som-ai] MUSIC mix: %s is not a ready PCM file\n",want);
        som_music_stop();snprintf(music_path,sizeof(music_path),"%s",want);
        return;
    }
    som_music_stop();
    music_fd=open(want,O_RDONLY);
    if(music_fd<0)return;
    snprintf(music_path,sizeof(music_path),"%s",want);
    fprintf(stderr,"[som-ai] MUSIC mixing %s (%ld s)\n",want,
            (long)(st.st_size/4/(32040)));
}
static void som_music_pump(void){
    if(frame_number>=music_check_frame){music_check_frame=frame_number+30u;som_music_follow();}
    if(music_fd<0)return;
    uint8_t chunk[16384];
    const unsigned room=som_mix_free_bytes(&music_ring);
    if(room<4096u)return;                        /* keep reads few and large */
    ssize_t got=read(music_fd,chunk,room<sizeof(chunk)?room:sizeof(chunk));
    if(got==0){                                  /* end of the arrangement: loop */
        lseek(music_fd,0,SEEK_SET);music_ring.partial_bytes=0;
        got=read(music_fd,chunk,room<sizeof(chunk)?room:sizeof(chunk));
    }
    if(got>0)som_mix_push_bytes(&music_ring,chunk,(size_t)got);
    else if(got<0){close(music_fd);music_fd=-1;}
}
static void som_music_publish_rate(void){
    if(!backend_retro_get_system_av_info)return;
    struct retro_system_av_info av;memset(&av,0,sizeof(av));
    backend_retro_get_system_av_info(&av);
    if(av.timing.sample_rate<8000.0||av.timing.sample_rate>96000.0)return;
    char temp[256];snprintf(temp,sizeof(temp),"%s.tmp",music_rate_file);
    FILE *out=fopen(temp,"w");
    if(!out)return;
    fprintf(out,"%ld\n",(long)(av.timing.sample_rate+0.5));
    if(fclose(out)==0)rename(temp,music_rate_file);else unlink(temp);
}
#define SOM_COMBO_LABEL_RISE_PX 40   /* counter top, above the hero's head */
#define SOM_COMBO_LABEL_RISE_PX 40   /* counter top, above the hero's head */
/* Generals (src/som_general.h, EXPERIMENTAL): named elite monsters with a
 * rank and a memory, on only while the marker file exists. */
#define SOM_GENERAL_FILE "/home/apps/retroarch/cores/experimental/som_generals.txt"
#define SOM_GENERAL_ENABLE_FILE "/home/apps/retroarch/cores/experimental/som_ai_generals_enable"
static const char *general_file=SOM_GENERAL_FILE;
static const char *general_enable_file=SOM_GENERAL_ENABLE_FILE;
/* Raids have their own opt-in: the first native-combat raid (2026-11-17)
 * left the screen red; off until that is understood. */
#define SOM_RAID_ENABLE_FILE "/home/apps/retroarch/cores/experimental/som_ai_raids_enable"
static const char *raid_enable_file=SOM_RAID_ENABLE_FILE;
static int raids_on;
/* Wild Kingdom (src/som_ecology.h): on unless this marker exists. */
#define SOM_ECOLOGY_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_ecology_off"
static const char *ecology_off_file=SOM_ECOLOGY_OFF_FILE;
/* Wave B: the generated encounters. Off with this marker; the layout seed
 * (decimal or 0x hex, default 0) is per installation: the compiler runs at
 * ROM load, before a save file is chosen. FLXTR_SOM_ECO_SEED overrides. */
#define SOM_ECOLOGY_GENERATED_OFF_FILE "/home/apps/retroarch/cores/experimental/som_ai_ecology_generated_off"
#define SOM_ECOLOGY_SEED_FILE "/home/apps/retroarch/cores/experimental/som_ai_ecology_seed"
static const char *ecology_generated_off_file=SOM_ECOLOGY_GENERATED_OFF_FILE;
static const char *ecology_seed_file=SOM_ECOLOGY_SEED_FILE;
static uint32_t som_eco_seed_read(void){
    const char *env=getenv("FLXTR_SOM_ECO_SEED");
    char text[32]={0};
    if(env)snprintf(text,sizeof(text),"%s",env);
    else{FILE *f=fopen(ecology_seed_file,"r");if(f){if(!fgets(text,sizeof(text),f))text[0]=0;fclose(f);}}
    return (uint32_t)strtoul(text,NULL,0);
}
static int ecology_on;                  /* switched on for this ROM load */
static unsigned ecology_applied;        /* encounters whose records were patched */
static uint8_t ecology_live[SOM_ECO_MAX];   /* which ones (index in som_eco_encounters) */
static unsigned ecology_generated;      /* made by the compiler at this ROM load */
static uint32_t ecology_seed;
static void som_eco_scan_log(void){                 /* the encounter table, one line each */
    for(unsigned i=0;i<som_eco_n();i++){
        const SomEcoEncounter *e=&som_eco_encounters[i];
        char line[256];int n=snprintf(line,sizeof(line),"[som-ai] ECOLOGY #%u %08lX %s map %u %s (%s %s) at %u,%u entry %03X%s:",
            i,(unsigned long)e->id,e->generated?"generated":"authored",e->map,e->what,som_fac_names[e->faction],
            som_gclass_names[e->gclass],e->camp_tx,e->camp_ty,e->entry,ecology_live[i]?"":" NOT APPLIED");
        for(unsigned k=0;k<e->members&&n>0&&(size_t)n<sizeof(line);k++)
            n+=snprintf(line+n,sizeof(line)-(size_t)n," %u:%02X>%02X%s",e->m[k].index,e->m[k].from_kind,
                        e->m[k].to_kind,e->m[k].role==SOM_ROLE_GENERAL?"*":"");
        fprintf(stderr,"%s\n",line);
    }
    fprintf(stderr,"[som-ai] ECOLOGY scan: %u encounter(s), %u generated, %u applied, seed %lu\n",
            som_eco_n(),ecology_generated,ecology_applied,(unsigned long)ecology_seed);
}
static SomGeneral generals[SOM_GEN_MAX];
static SomGeneralLive generals_live[SOM_GEN_MAX];
static unsigned general_count;
static int generals_on;
static const char *const som_general_events[]={"","ELECTED","DEFEATED","WON","ESCAPED",
    "BACKING AWAY","STANDS ITS GROUND","VANISHED (not a fight; no record)"};
/* Raids (src/som_raid.h): the general carried into Potos; champions. */
static SomRaid raid;
static int raid_forced;
static unsigned raid_visit_map=0xFFFFu;
static int raid_tried;                  /* this visit already had its chance */
static unsigned long raid_field_since;  /* first frame of field mode on this map */
static int som_raid_has_frames(unsigned kind,void *ctx){
    (void)ctx;
    SomWorkEntry entry;
    return npc_work_pack&&som_work_find(npc_work_pack,npc_work_pack_size,kind,2u,&entry);
}
static void som_general_raid_command(void){
    if(!generals_on||!general_count||!raids_on){fprintf(stderr,"[som-ai] RAID refused: raids not enabled\n");return;}
    if(!raid.captured[0]){fprintf(stderr,"[som-ai] RAID refused: %s not captured yet (visit map %u first)\n",
                                  generals[0].name,generals[0].home_map);return;}
    raid_forced=1;
    fprintf(stderr,"[som-ai] RAID forced: starts on this map when there is room\n");
}
/* Captures the general and one of its pack on the home map for a raid. */
static void som_raid_capture(uint8_t *ram,const SomGeneral *g,const SomGeneralLive *l){
    if(l->slot<0||l->away||frame_number-l->elected_at<SOM_RAID_CAPTURE_DELAY)return;
    if(raid.captured[0]&&frame_number-raid.captured_at<SOM_RAID_CAPTURE_EVERY)return;
    const int slots[SOM_RAID_RAIDERS]={l->slot,-1};
    int pack=-1;
    for(int s=0;s<3;s++){
        const uint8_t *o=ram+SOM_GEN_MONSTER_BASE+(unsigned)s*SOM_GEN_OBJECT;
        if(s!=l->slot&&s!=familiar.slot&&som_gen_alive(o)&&o[0x180]==g->species){pack=s;break;}
    }
    for(unsigned k=0;k<SOM_RAID_RAIDERS;k++){
        const int slot=k?pack:slots[0];
        if(slot<0)continue;
        som_familiar_save(&raid.carry[k],ram,slot);
        if(!raid.captured[k])
            fprintf(stderr,"[som-ai] RAID captured %s from slot %d (object, tile buffer, palette)\n",
                k?"pack Rabite":g->name,slot);
        raid.captured[k]=raid.carry[k].valid;
    }
    raid.captured_at=frame_number;
}
static void som_raid_frame(uint8_t *ram){
    SomGeneral *g=&generals[0];SomGeneralLive *l=&generals_live[0];
    const unsigned map=som_gen_map(ram);
    if(map==g->home_map)som_raid_capture(ram,g,l);
    if(raid.active){
        const int end=som_raid_tick(&raid,ram,frame_number);
        if(end!=SOM_RAID_GOING){
            fprintf(stderr,"[som-ai] RAID on map %u %s\n",raid.map,
                    end==SOM_RAID_REPELLED?"REPELLED: every raider is down":"ended: the hero left");
            if(npc_work.active)som_npc_work_end(&npc_work,ram);
            return;
        }
        if(raid.strike_target>=0&&frame_number>=raid.strike_at){
            const int target=raid.strike_target;
            if(som_raid_strike(&raid,ram))
                fprintf(stderr,"[som-ai] CHAMPION slot %u hits raider slot %d for %u\n",
                        raid.strike_npc,target,SOM_RAID_CHAMPION_DAMAGE);
        }
        if(!npc_work.active&&raid.strike_target<0){
            unsigned npc,dir;int target;
            som_npc_work_load_pack();
            if(som_raid_champion(&raid,ram,som_raid_has_frames,NULL,&npc,&dir,&target)){
                const uint8_t *v=ram+SOM_NPC_OBJECT(npc);
                SomNpcWork w={map,npc,v[0x3D],som_npc_u16(ram,SOM_NPC_OBJECT(npc)+2u),
                              som_npc_u16(ram,SOM_NPC_OBJECT(npc)+4u),dir,1u};
                SomWorkEntry entry;
                const char *why=som_npc_work_refusal_ex(ram,SOM_WRAM_SIZE,&w,npc_work_pack,
                                                        npc_work_pack_size,&entry,1);
                if(!why){
                    som_npc_work_begin(&npc_work,ram,&w,&entry,frame_number);
                    raid.strike_target=target;raid.strike_npc=npc;
                    raid.strike_at=frame_number+som_work_swing_frames(&entry)/2u;
                    fprintf(stderr,"[som-ai] CHAMPION slot %u kind %02X swings at raider slot %d\n",
                            npc,w.kind,target);
                }
            }
        }
        return;
    }
    if(map!=raid_visit_map){raid_visit_map=map;raid_tried=0;raid_field_since=0;}
    if(!som_gen_field(ram)){raid_field_since=0;return;}
    if(!raid_field_since)raid_field_since=frame_number;
    if(frame_number-raid_field_since<SOM_RAID_SETTLE_FRAMES)return;   /* the town sets up first */
    if(raid_tried&&!raid_forced)return;        /* one try per visit */
    /* A forced raid (general_raid) may hit any map but the home map. */
    if((raid_forced?map==g->home_map:map!=SOM_RAID_TOWN_MAP)||!raid.captured[0])return;
    raid_tried=1;                              /* the town is up: this is the try */
    if(!raid_forced&&(g->rank<SOM_RAID_MIN_RANK||
       (raid.have_ended&&frame_number-raid.ended_at<SOM_RAID_GAP_FRAMES)))return;
    raid_forced=0;
    const unsigned placed=som_raid_start(&raid,ram);
    if(!placed){fprintf(stderr,"[som-ai] RAID refused: no free monster slot, OBJ palette 5-7 or open spot near the hero\n");return;}
    if(raid.slot[0]>=0){
        som_gen_reset_live(l);
        l->map=map;l->slot=raid.slot[0];l->away=1;l->done=0;l->elected_at=frame_number;
        l->prev_hp=som_gen_u16(ram+SOM_GEN_MONSTER_BASE+(unsigned)raid.slot[0]*SOM_GEN_OBJECT+0x182u);
        l->hero_was_down=som_gen_party_down(ram);
        l->max_hp=som_gen_u16(ram+SOM_GEN_MONSTER_BASE+(unsigned)raid.slot[0]*SOM_GEN_OBJECT+0x184u);
    }
    fprintf(stderr,"[som-ai] RAID %s R%u attacks map %u with %u raider(s): slots %d/%d, palettes %u/%u; combat on (ED %02X)\n",
            g->name,g->rank,map,placed,raid.slot[0],raid.slot[1],raid.palette[0],raid.palette[1],ram[0xED]);
}
#define SOM_GEN_TEXT 24576u          /* up to SOM_GEN_MAX generals of ~250 bytes */
static unsigned som_generals_read(const char *path,SomGeneral *out){
    static char text[SOM_GEN_TEXT];text[0]=0;
    FILE *f=fopen(path,"r");
    if(f){size_t n=fread(text,1,sizeof(text)-1,f);text[n]=0;fclose(f);}
    return som_gen_parse(text,out,SOM_GEN_MAX);
}
static void som_generals_load(void){
    generals_on=access(general_enable_file,F_OK)==0;
    ecology_on=access(ecology_off_file,F_OK)!=0;
    general_count=0;
    for(unsigned i=0;i<SOM_GEN_MAX;i++)som_gen_reset_live(&generals_live[i]);
    if(!generals_on&&!ecology_on)return;
    general_count=som_generals_read(general_file,generals);
    if(!generals_on){                       /* only the encounter generals */
        unsigned n=0;
        for(unsigned i=0;i<general_count;i++)if(generals[i].id)generals[n++]=generals[i];
        general_count=n;
        fprintf(stderr,"[som-ai] GENERALS: %u encounter general(s); legacy generals off\n",general_count);
        return;
    }
    if(!general_count)general_count=som_gen_defaults(&generals[0]);
    som_raid_reset(&raid);raid_forced=0;raid_visit_map=0xFFFFu;raid_tried=0;raid_field_since=0;
    raids_on=access(raid_enable_file,F_OK)==0;
    fprintf(stderr,"[som-ai] GENERALS on: %u (%s R%u, %u encounters); raids %s\n",general_count,
        generals[0].name,generals[0].rank,generals[0].encounters,raids_on?"on":"off");
}
static int som_generals_write(const char *path,const SomGeneral *g,unsigned count){
    static char text[SOM_GEN_TEXT];
    const size_t n=som_gen_format(g,count,text,sizeof(text));
    char temp[512];snprintf(temp,sizeof(temp),"%s.tmp",path);
    FILE *f=fopen(temp,"w");
    if(!f)return 0;
    const int ok=fwrite(text,1,n,f)==n;
    if(fclose(f)!=0||!ok||rename(temp,path)!=0){
        fprintf(stderr,"[som-ai] GENERALS could not save %s\n",path);
        return 0;
    }
    return 1;
}
static void som_generals_save(void){som_generals_write(general_file,generals,general_count);}
/* Encounter generals belong to a save, like the world: written next to the
 * save's world snapshot, restored when that save is loaded. Legacy
 * generals (id 0) stay device-wide as before. */
static void som_generals_on_save(const char *path){
    SomGeneral own[SOM_GEN_MAX];unsigned n=0;
    for(unsigned i=0;i<general_count;i++)if(generals[i].id)own[n++]=generals[i];
    som_generals_write(path,own,n);
}
/* The party entered `map` (first population pass of the visit): an
 * encounter camp gets its supplies (once: keyed world objects, so a broken
 * barrel or a taken item stays gone), and its general an identity. */
static int som_eco_sem_open(const void *ctx,unsigned tx,unsigned ty){return som_sem_open((const SomSemMap*)ctx,tx,ty);}
static void som_eco_encounter_entered(unsigned map,const SomSemMap *m,const SomEcoEncounter *e){
    const unsigned layer=m->walk_layer>=2u?1u:0u;
    unsigned made=0,kept=0,refused=0,moved=0,ntaken=0;
    uint8_t taken[2*SOM_ECO_PROPS];
    for(unsigned i=0;i<e->props;i++){
        const SomEcoProp *p=&e->p[i];
        const uint32_t key=som_eco_prop_key(e,i);
        if(som_world_was_placed(&world,key)){kept++;continue;}
        int32_t x=0,y=0;
        const int where=som_eco_place_prop(e,i,som_eco_sem_open,m,taken,ntaken,&x,&y);
        if(!where){refused++;continue;}
        const unsigned contents=p->kind==SOM_OBJ_KIND_ITEM?SOM_OBJ_NONE:p->item;
        SomWorldObject *o=som_world_spawn_keyed(&world,p->kind,map,layer,x,y,contents,key);
        if(!o){refused++;continue;}
        if(p->kind==SOM_OBJ_KIND_ITEM)o->item=p->item;
        if(p->flags&SOM_ECO_PROP_LIT)o->flags|=SOM_OBJF_LIT;
        o->origin=key;som_world_mark_placed(&world,key);made++;moved+=where==2;
        taken[2*ntaken]=(uint8_t)(x>>4);taken[2*ntaken+1]=(uint8_t)(y>>4);ntaken++;
    }
    const int i=som_gen_for_encounter(generals,&general_count,SOM_GEN_MAX,e,world.seed);
    int successor=0;
    if(i>=0){successor=som_gen_visit(&generals[i],e,world.seed);som_generals_save();}
    fprintf(stderr,"[som-ai] ECOLOGY map %u: %s, %s camp supplies: made %u, kept %u, refused %u (moved %u);"
            " general %s %s (%s, generation %u)%s%s\n",map,e->what,som_fac_names[e->faction],made,kept,refused,moved,
            i>=0?generals[i].name:"-",i>=0?generals[i].title:"",i>=0&&generals[i].status==SOM_GEN_DEAD?"dead":"alive",
            i>=0?generals[i].gen:0u,successor?": a SUCCESSOR took the camp":"",e->generated?" [generated]":"");
}
static void som_eco_map_entered(unsigned map,const SomSemMap *m){
    if(!ecology_applied)return;
    for(const SomEcoEncounter *e=som_eco_for_map(map);e;e=som_eco_next_for_map(map,e))
        if(ecology_live[som_eco_index(e)])som_eco_encounter_entered(map,m,e);
}
/* The encounter generals of this save become `own` (legacy generals stay). */
static void som_generals_replace_own(const SomGeneral *own,unsigned got){
    unsigned n=0;
    for(unsigned i=0;i<general_count;i++)if(!generals[i].id){generals[n]=generals[i];generals_live[n]=generals_live[i];n++;}
    for(unsigned i=0;i<got&&n<SOM_GEN_MAX;i++)if(own[i].id){generals[n]=own[i];som_gen_reset_live(&generals_live[n]);n++;}
    general_count=n;
    som_generals_save();
}
static void som_generals_on_load(const char *path){
    SomGeneral own[SOM_GEN_MAX];
    const unsigned got=path?som_generals_read(path,own):0u;
    som_generals_replace_own(own,got);
    fprintf(stderr,"[som-ai] GENERALS of the loaded save: %u encounter general(s)\n",got);
}
/* The encounter generals as text (som_general.h), for a save state, then
 * the encounters in progress after a "--live" line, one per general:
 *   <id hex> <slot> <map> <done> <max hp> d0..d7 <unknown>
 * The state's RAM holds the general already boosted and tinted: a load
 * re-attaches it from these lines instead of electing (boosting) again. */
#define SOM_GEN_LIVE_MARK "--live\n"
static size_t som_generals_own_text(char *text,size_t cap){
    SomGeneral own[SOM_GEN_MAX];unsigned n=0;
    for(unsigned i=0;i<general_count;i++)if(generals[i].id)own[n++]=generals[i];
    size_t len=som_gen_format(own,n,text,cap);
    if(len+sizeof(SOM_GEN_LIVE_MARK)>cap)return len;
    memcpy(text+len,SOM_GEN_LIVE_MARK,sizeof(SOM_GEN_LIVE_MARK)-1u);len+=sizeof(SOM_GEN_LIVE_MARK)-1u;
    for(unsigned i=0;i<general_count&&len<cap;i++){
        const SomGeneralLive *l=&generals_live[i];
        if(!generals[i].id||(l->slot<0&&!l->done))continue;
        const int w=snprintf(text+len,cap-len,"%08X %d %u %d %u %u %u %u %u %u %u %u %u %u\n",
            (unsigned)generals[i].id,l->slot,l->map,l->done,l->max_hp,l->damage[0],l->damage[1],l->damage[2],
            l->damage[3],l->damage[4],l->damage[5],l->damage[6],l->damage[7],l->unknown_damage);
        if(w<0||(size_t)w>=cap-len)break;
        len+=(size_t)w;
    }
    return len;
}
/* Re-attach the encounters in progress of a save state (lines after "--live"). */
static unsigned som_generals_live_restore(const char *live){
    uint8_t *ram=som_live_wram();
    unsigned got=0;
    for(const char *line=live;line&&*line;line=strchr(line,'\n'),line=line?line+1:NULL){
        unsigned id,map,max,d[8],unknown;int slot,done;
        if(sscanf(line,"%x %d %u %d %u %u %u %u %u %u %u %u %u %u",&id,&slot,&map,&done,&max,
                  &d[0],&d[1],&d[2],&d[3],&d[4],&d[5],&d[6],&d[7],&unknown)!=14)continue;
        for(unsigned i=0;i<general_count;i++){
            if(generals[i].id!=id)continue;
            SomGeneralLive *l=&generals_live[i];
            som_gen_reset_live(l);
            l->map=map;l->done=done;
            if(slot>=0&&slot<3&&ram&&som_gen_map(ram)==map){
                const uint8_t *o=som_gen_object(ram,slot);
                if(som_gen_alive(o)&&o[0x180]==generals[i].species){
                    l->slot=slot;l->max_hp=max;l->prev_hp=som_gen_u16(o+0x182);
                    memcpy(l->damage,d,sizeof(l->damage));l->unknown_damage=unknown;
                    l->elected_at=l->last_tint=frame_number;
                    memcpy(l->tinted,ram+SOM_GEN_PALETTE+(unsigned)slot*0x20u,32);
                    l->hero_was_down=som_gen_party_down(ram);
                    som_fight_general_elected(i);
                    fprintf(stderr,"[som-ai] GENERAL %s re-attached in slot %d from the save state: HP %u/%u\n",
                            generals[i].name,slot,l->prev_hp,max);
                }
            }
            got++;
            break;
        }
    }
    return got;
}
/* Cohorts count distinct native enemies entering the local screen, not frames.
 * Native species promotion avoids mismatched AI scripts and graphics. */
static void som_general_cohort(uint8_t *ram){
    static unsigned map=0xffffu,count;
    static unsigned long last;
    static uint8_t seen[3],kind[3];
    unsigned now=som_gen_map(ram);
    if(now!=map||frame_number<last){map=now;count=0;memset(seen,0,sizeof(seen));}
    last=frame_number;
    if(!som_gen_field(ram)||raid.active)return;
    int candidate=-1,priority=-1;
    for(int k=0;k<3;k++){
        uint8_t *o=som_gen_object(ram,k);
        unsigned id=o[0x180];
        if(k==familiar.slot||!som_gen_alive(o)||!som_gen_u16(o+0x182)||id>=0x54u){seen[k]=0;continue;}
        /* a camp's monster belongs to its encounter (its general is elected by
         * record, a dead one stays dead): never a cohort's captain. Live
         * 2026-12-04: a dead encounter general was promoted again here. */
        if(ecology_applied){
            const SomEcoEncounter *e=NULL;
            if(som_eco_member_of(now&0x1FFu,som_eco_actor_record(ram,(unsigned)k),ecology_live,&e)){seen[k]=0;continue;}
        }
        unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        int x=(int16_t)(som_gen_u16(o+2)-som_gen_u16(ram+cam));
        int y=(int16_t)(som_gen_u16(o+4)-som_gen_u16(ram+cam+2));
        if(x< -32||x>288||y< -32||y>256)continue;
        if(!seen[k]||kind[k]!=id){seen[k]=1;kind[k]=id;if(count<4u)count++;}
        int occupied=0;
        for(unsigned i=0;i<general_count;i++)if(generals_live[i].slot==k)occupied=1;
        if(occupied)continue;
        int weight=id==0x3E||id==0x4E||id==0x52?4:id==0x48||id==0x53||id==0x4D?3:id==0x1F||id==0x50?2:id==0x19||id==0x41||id==0x06||id==0x0B||id==0x0E?1:-1;
        if(weight>priority&&som_gen_u16(o+0x182)==som_gen_u16(o+0x184)){candidate=k;priority=weight;}
    }
    if(count<4u||candidate<0)return;
    for(unsigned i=0;i<general_count;i++)if(generals_live[i].slot>=0)return;
    unsigned id=kind[candidate],i;
    for(i=0;i<general_count;i++)if(!generals[i].id&&generals[i].species==id&&generals[i].home_map==now)break;
    if(i==general_count){
        if(i>=SOM_GEN_MAX)return;
        SomGeneral *g=&generals[i];memset(g,0,sizeof(*g));
        g->species=id;g->home_map=now;g->rank=1;g->nemesis=-1;
        snprintf(g->name,sizeof(g->name),"%s",priority==4?"IMPERIAL GENERAL":priority==3?"SHADOW GENERAL":priority==2?"WOLF GENERAL":(id==0x06||id==0x0B||id==0x0E)?"GOBLIN WARLORD":"ELITE CAPTAIN");
        general_count++;
    }
    SomGeneral *g=&generals[i];SomGeneralLive *l=&generals_live[i];
    som_gen_reset_live(l);l->map=now;
    uint8_t *o=som_gen_object(ram,candidate);
    unsigned hp=som_gen_u16(o+0x184)*(1u+g->rank);if(hp>999u)hp=999u;
    som_gen_put16(o+0x182,hp);som_gen_put16(o+0x184,hp);
    uint8_t *pal=ram+SOM_GEN_PALETTE+(unsigned)candidate*0x20u;
    som_pal_apply(pal,som_gen_tint_profile(g->rank));memcpy(l->tinted,pal,32);
    l->slot=candidate;l->prev_hp=l->max_hp=hp;l->elected_at=l->last_tint=frame_number;
    l->hero_was_down=som_gen_party_down(ram);
    count=0;som_fight_general_elected(i);som_generals_save();
}
/* Command allies using the Mentalist's collision-safe movement callback.
 * Never use betrayal/hold: those effects target hostile monsters for the party. */
/* Optional external Qwen debug bridge. No inference or network calls in core.
 * Atomic response file: frame map slot target order duration (frames).
 * order: 0 flank, 1 pressure, 2 spacing. */
static int som_general_debug_order(const uint8_t *ram,const SomGeneral *g,const SomGeneralLive *l,
                                   unsigned *who,unsigned *order){
    const char *enabled=getenv("FLXTR_SOM_QWEN_DEBUG");
    const char *path=getenv("FLXTR_SOM_QWEN_BRIDGE");
    if(!enabled||strcmp(enabled,"1")||!path||!*path)return 0;
    static unsigned long issued,expires,last;
    static unsigned map,slot,target,mode;
    char req[1024],tmp[1024],res[1024];
    if(strlen(path)>900u)return 0;
    snprintf(req,sizeof(req),"%s.request",path);snprintf(tmp,sizeof(tmp),"%s.tmp",path);
    snprintf(res,sizeof(res),"%s.response",path);
    unsigned now=som_gen_map(ram);
    if(frame_number<last||map!=now||slot!=(unsigned)l->slot){issued=expires=0;map=now;slot=(unsigned)l->slot;}
    last=frame_number;
    FILE *f=fopen(res,"r");
    if(f){
        unsigned long stamp;unsigned m,s,h,o,d;
        int n=fscanf(f,"%lu %u %u %u %u %u",&stamp,&m,&s,&h,&o,&d);fclose(f);unlink(res);
        if(n==6&&issued&&stamp==issued&&m==now&&s==slot&&h<3u&&o<3u&&d>=24u&&d<=180u&&frame_number>=stamp&&frame_number-stamp<=180ul){
            target=h;mode=o;expires=frame_number+d;
            fprintf(stderr,"[som-ai] QWEN DEBUG general order %u target %u\n",o,h);
        }
    }
    if(!issued||frame_number-issued>=180ul){
        f=fopen(tmp,"w");
        if(f){
            fprintf(f,"{\"frame\":%lu,\"map\":%u,\"slot\":%u,\"species\":%u,\"rank\":%u,\"heroes\":[",frame_number,now,slot,g->species,g->rank);
            for(unsigned h=0;h<3u;h++){
                const uint8_t *a=ram+0xE000u+0x200u*h;
                fprintf(f,"%s{\"hp\":%u,\"x\":%u,\"y\":%u,\"habits\":[",h?",":"",som_gen_u16(a+0x182),som_gen_u16(a+2),som_gen_u16(a+4));
                for(unsigned b=0;b<SOM_HABITS;b++)fprintf(f,"%s%u",b?",":"",g->habit[h][b]);
                fprintf(f,"]}");
            }
            fprintf(f,"],\"enemies\":[");
            for(unsigned k=0;k<3u;k++){
                const uint8_t *a=ram+0xE600u+0x200u*k;
                fprintf(f,"%s{\"species\":%u,\"hp\":%u,\"x\":%u,\"y\":%u}",k?",":"",a[0x180],som_gen_u16(a+0x182),som_gen_u16(a+2),som_gen_u16(a+4));
            }
            fprintf(f,"]}\n");
            if(fclose(f)==0&&rename(tmp,req)==0)issued=frame_number;
        }
    }
    if(frame_number>=expires)return 0;
    const uint8_t *a=ram+0xE000u+0x200u*target;
    if(a[0]!=1||!som_gen_u16(a+0x182))return 0;
    *who=target;*order=mode;return 1;
}
static SomTac fight;
static uint8_t general_habit_live[SOM_GEN_MAX][SOM_TAC_HEROES][SOM_HABITS];
static void som_general_orders(uint8_t *ram){
    static unsigned long next[ SOM_GEN_MAX ],epoch[ SOM_GEN_MAX ];
    if(!som_gen_field(ram))return;
    for(unsigned i=0;i<general_count;i++){
        SomGeneralLive *l=&generals_live[i];SomGeneral *g=&generals[i];
        if(l->slot<0||l->slot>=3||l->map!=som_gen_map(ram))continue;
        uint8_t *leader=som_gen_object(ram,l->slot);
        if(!som_gen_alive(leader)||leader[0x180]!=g->species||!som_gen_u16(leader+0x182))continue;
        if(epoch[i]!=l->elected_at){epoch[i]=l->elected_at;next[i]=frame_number;}
        if(frame_number<next[i])continue;
        next[i]=frame_number+24ul;
        unsigned who=0,best=0;
        for(unsigned h=0;h<3u;h++){
            uint8_t *hero=ram+0xE000u+0x200u*h;
            if(hero[0]!=1||!som_gen_u16(hero+0x182)||((hero[0x0B]^leader[0x0B])&0x80u))continue;
            unsigned score=1u+g->habit[h][SOM_HABIT_RANGED]+g->habit[h][SOM_HABIT_RETREAT]+general_habit_live[i][h][SOM_HABIT_RANGED];
            if(score>best){best=score;who=h;}
        }
        if(!best)continue;
        unsigned debug_order=0;
        int debug=som_general_debug_order(ram,g,l,&who,&debug_order);
        uint8_t *hero=ram+0xE000u+0x200u*who;
        int hx=som_gen_u16(hero+2),hy=som_gen_u16(hero+4);
        unsigned block=g->habit[who][SOM_HABIT_BLOCK]+general_habit_live[i][who][SOM_HABIT_BLOCK];
        unsigned ranged=g->habit[who][SOM_HABIT_RANGED]+general_habit_live[i][who][SOM_HABIT_RANGED];
        unsigned rush=g->habit[who][SOM_HABIT_RUSH_IN]+general_habit_live[i][who][SOM_HABIT_RUSH_IN];
        for(int k=0;k<3;k++){
            if(k==l->slot||k==familiar.slot)continue;
            uint8_t *o=som_gen_object(ram,k);
            if(!som_gen_alive(o)||!som_gen_u16(o+0x182)||o[0x180]>=0x54u||o[0x1C]!=0||((o[0x0B]^leader[0x0B])&0x80u))continue;
            int x=som_gen_u16(o+2),y=som_gen_u16(o+4);
            if(abs(x-(int)som_gen_u16(leader+2))+abs(y-(int)som_gen_u16(leader+4))>192)continue;
            int tx=hx,ty=hy;
            if(debug?debug_order==0u:(block>=ranged&&block>=rush)){tx+=k&1?32:-32;ty+=k&1?-24:24;}
            else if(debug?debug_order==2u:rush>ranged){tx+=x>=hx?48:-48;ty+=y>=hy?24:-24;}
            int dx=tx-x,dy=ty-y;
            if(abs(dx)+abs(dy)>24){
                int nx=x+(dx>0?1:dx<0?-1:0),ny=y+(dy>0?1:dy<0?-1:0);
                if(som_mind_open(ram,(int)som_word(o+2),(int)som_word(o+4),nx,ny,o[0x0B])){som_gen_put16(o+2,nx);som_gen_put16(o+4,ny);}
            }
            /* Share remembered player habits with the subordinate tactical AI. */
            SomTacFoe *f=&fight.foe[k];
            if(f->live&&f->species==o[0x180])for(unsigned h=0;h<3u;h++)for(unsigned b=0;b<SOM_HABITS;b++){
                unsigned v=g->habit[h][b]/2u;
                if(f->habit[h][b]<v)f->habit[h][b]=(uint8_t)v;
            }
        }
    }
}
/* Camp members are held to party level + the encounter's band (+2 for the
 * general) so an early camp stays fair; only ever lowered, from the
 * species' own ROM record, once per spawn (the level byte marks it). Only
 * the level, HP and strength are written: the fields the enemy scaling
 * already uses. Runs before the election, so the general's boost starts
 * from the held value. */
static void som_eco_hold_levels(uint8_t *ram){
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    if(!ecology_applied||!som_eco_for_map(map)||!som_rom)return;
    unsigned party=1;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *h=ram+0xE000u+0x200u*who;
        if(h[0]==1u&&som_word(h+0x184)&&h[0x181]<=98u&&h[0x181]>party)party=h[0x181];
    }
    for(unsigned k=0;k<3u;k++){
        uint8_t *o=ram+0xE600u+0x200u*k;
        const SomEcoEncounter *e=NULL;
        const SomEcoMember *mem=(int)k==familiar.slot||o[0]!=1u||!som_word(o+0x184)?NULL:
            som_eco_member_of(map,som_eco_actor_record(ram,k),ecology_live,&e);
        if(!mem||o[0x180]!=mem->to_kind)continue;
        int elected=0;
        for(unsigned i=0;i<general_count;i++)if(generals_live[i].slot==(int)k)elected=1;
        if(elected)continue;
        const unsigned cap=som_eco_level_cap(e,party,mem->role==SOM_ROLE_GENERAL);
        const unsigned level=o[0x181];
        if(!level||level<=cap)continue;
        const unsigned max=som_word(o+0x184),hp=som_word(o+0x182);
        const unsigned nmax=som_eco_scale_down(max,level,cap);
        som_put_word(o+0x184,(uint16_t)nmax);
        som_put_word(o+0x182,(uint16_t)(hp>=max?nmax:som_eco_scale_down(hp,level,cap)));
        o[0x188]=(uint8_t)som_eco_scale_down(o[0x188],level,cap);
        o[0x181]=(uint8_t)cap;
    }
}
/* A defeated encounter general leaves its loot where it fell (keyed world
 * items: once per generation, kept like any other world object). */
static void som_eco_drop_loot(const SomGeneral *g,const SomGeneralLive *l,unsigned gen,unsigned rank,
                              int32_t x,int32_t y,unsigned layer){
    const SomEcoEncounter *e=som_eco_by_id(g->id);
    if(!e||x<=0||y<=0)return;
    uint8_t items[2];
    const unsigned n=som_eco_loot(e,gen,rank,items);
    for(unsigned k=0;k<n;k++){
        const uint32_t key=som_eco_loot_key(e,gen,k);
        if(som_world_was_placed(&world,key))continue;
        SomWorldObject *o=som_world_spawn_keyed(&world,SOM_OBJ_KIND_ITEM,l->map,layer,x+(k?14:0),y+(k?6:0),
                                                SOM_OBJ_NONE,key);
        if(!o)continue;
        o->item=items[k];o->origin=key;som_world_mark_placed(&world,key);
        fprintf(stderr,"[som-ai] LOOT %s dropped %s on map %u at %ld,%ld\n",g->name,
                som_native_item_names[items[k]<SOM_NATIVE_ITEMS?items[k]:0],l->map,(long)o->x,(long)o->y);
    }
}
static void som_generals_frame(void){
    if((!generals_on&&!ecology_applied)||!game_loaded||!on_turbo||!backend_retro_get_memory_data||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(ecology_applied&&som_gen_field(ram))som_eco_hold_levels(ram);
    static int32_t fell_x[SOM_GEN_MAX],fell_y[SOM_GEN_MAX];static uint8_t fell_layer[SOM_GEN_MAX];
    for(unsigned i=0;i<general_count;i++){
        SomGeneral *g=&generals[i];SomGeneralLive *l=&generals_live[i];
        if(l->slot>=0){                                   /* where it stands: its loot falls there */
            const uint8_t *o=ram+SOM_GEN_MONSTER_BASE+(unsigned)l->slot*SOM_GEN_OBJECT;
            if(o[0]==1u){fell_x[i]=(int32_t)som_word(o+2);fell_y[i]=(int32_t)som_word(o+4);
                         fell_layer[i]=(uint8_t)((o[0x0B]&0x80u)?1u:0u);}
        }
        const unsigned gen_before=g->gen,rank_before=g->rank;
        int event=(i==0&&!g->id)||g->id?som_gen_elect(g,l,ram,frame_number,familiar.slot):SOM_GEN_NONE;
        if(event==SOM_GEN_ELECTED)som_fight_general_elected(i);
        if(event==SOM_GEN_NONE)event=som_gen_tick(g,l,ram,frame_number);
        if(event==SOM_GEN_DEFEATED||event==SOM_GEN_WON||event==SOM_GEN_ESCAPED)
            som_fight_general_concluded(i);
        if(event==SOM_GEN_DEFEATED&&g->id&&world_loaded)som_eco_drop_loot(g,l,gen_before,rank_before,
                                                                         fell_x[i],fell_y[i],fell_layer[i]);
        if(event==SOM_GEN_NONE)continue;
        static const char *const weapons[8]={"glove","sword","axe","spear","whip","bow",
            "boomerang","javelin"};
        const char *nemesis=g->nemesis>=0?weapons[g->nemesis]:"none";
        if(event==SOM_GEN_ELECTED&&g->id)
            fprintf(stderr,"[som-ai] GENERAL %s %s (%s %s, generation %u) ELECTED in slot %d on map %u: species %02X, HP %u, nemesis %s\n",
                g->name,g->title,som_fac_names[g->faction<SOM_FAC_COUNT?g->faction:0],
                som_gclass_names[g->gclass<SOM_GCLASS_COUNT?g->gclass:0],g->gen,l->slot,g->home_map,g->species,l->prev_hp,nemesis);
        else if(event==SOM_GEN_ELECTED)
            fprintf(stderr,"[som-ai] GENERAL %s R%u ELECTED in slot %d on map %u: HP %u, bite every %u frames, nemesis %s\n",
                g->name,g->rank,l->slot,g->home_map,l->prev_hp,som_gen_cooldown_cap(g->rank),nemesis);
        else if(event==SOM_GEN_BACKING||event==SOM_GEN_STANDING)
            fprintf(stderr,"[som-ai] GENERAL %s %s (the boy holds the %s that beat it; bite %s)\n",
                g->name,som_general_events[event],nemesis,event==SOM_GEN_BACKING?"recharging":"ready or out of reach");
        else{
            fprintf(stderr,"[som-ai] GENERAL %s %s: now R%u, %u encounters, %u defeats, %u wins, %u escapes, nemesis %s,"
                " %u damage of unknown source%s\n",
                g->name,som_general_events[event],g->rank,g->encounters,g->defeats,g->wins,g->escapes,nemesis,
                l->unknown_damage,g->id&&g->status==SOM_GEN_DEAD?"; DEAD (stays dead; the camp names a successor later)":"");
            som_generals_save();
        }
    }
    if(generals_on)som_general_cohort(ram);
    som_general_orders(ram);
    if(generals_on&&general_count&&(raids_on||raid.active))som_raid_frame(ram);
}
/* Screen position of an on-field general's label (base pixels), 0 if none. */
static int som_general_label_at(const uint8_t *ram,unsigned i,int *x,int *y){
    const SomGeneralLive *l=&generals_live[i];
    if((!generals_on&&!ecology_applied)||l->slot<0||!ram)return 0;
    const uint8_t *o=ram+SOM_GEN_MONSTER_BASE+(unsigned)l->slot*SOM_GEN_OBJECT;
    const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
    *x=(int16_t)(som_gen_u16(o+2)-som_gen_u16(ram+cam));
    *y=(int16_t)(som_gen_u16(o+4)-som_gen_u16(ram+cam+2u))-o[0x45]-30;
    return *x>=0&&*x<256&&*y>=0&&*y<224;
}
static void som_class_guide_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
    if(width<256u*sx||height<224u*sy)return;
    const unsigned cls=som_disc_cursor_class(&disciplines);
    const SomClassGuide *guide=&som_class_guide[cls];
    const SomWeaponStyle *style=som_style_of(&styles,cls,NULL);
    const uint32_t white=som_overlay_color(pixel_format,255,255,255);
    const uint32_t gold=som_overlay_color(pixel_format,255,223,143);
    char line[42];

    som_status_texture_draw(&classes_background,pixels,pitch,pixel_format,sx,sy);
    som_disc_window(pixels,width,height,pitch,pixel_format,4,8,248,39);
    som_disc_window(pixels,width,height,pitch,pixel_format,4,50,248,78);
    som_disc_window(pixels,width,height,pitch,pixel_format,4,131,248,66);
    snprintf(line,sizeof(line),"%s  Lv%u",som_discipline_names[cls],(unsigned)disciplines.level[cls]);
    som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,17,0,gold);
    som_overlay_label(pixels,width,height,pitch,pixel_format,guide->role,12,32,0,white);
    if(som_disc_caster(cls)){
        snprintf(line,sizeof(line),"Bare hands / %s",style->name);
        som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,59,0,gold);
        for(unsigned slot=0;slot<2u;slot++){
            snprintf(line,sizeof(line),"%s %s",slot?"Y":"B Bolt",
                     som_class_spell_label(cls,som_caster_spell(cls,slot)));
            som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,73+(int)slot*14,0,white);
        }
    }else{
        snprintf(line,sizeof(line),"B %s  Power %u%%",style->name,(unsigned)style->power_pct);
        som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,59,0,gold);
        snprintf(line,sizeof(line),"  Speed %u%%  Reach %+d px",(unsigned)style->speed_pct,
                 (int)style->reach_bonus);
        som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,73,0,white);
        for(unsigned slot=1;slot<3u&&som_class_arms[cls][slot].grade<=8u;slot++){
            snprintf(line,sizeof(line),"%c %s  Power %u%%",slot==1u?'Y':'X',
                     som_custom_weapon_name(&styles,cls,slot),(unsigned)som_class_arms[cls][slot].power_pct);
            som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,87+(int)(slot-1u)*14,0,white);
        }
    }
    snprintf(line,sizeof(line),"%s cap %u  |  Base stats unchanged",
             som_energy_name(cls),som_energy_max(disciplines.level[cls]));
    som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,115,0,white);
    const uint8_t *ram=som_live_wram();
    const unsigned partner=som_pad2_member(ram);
    const int pad2_guide=partner<SOM_PARTY_MEMBERS&&ram[0x1808]==partner;
    som_overlay_label(pixels,width,height,pitch,pixel_format,
                      pad2_guide?"Player 2 Moves":"Moves & Combos",12,140,0,gold);
    if(pad2_guide){
        const unsigned role=som_disc_x_role(cls);
        snprintf(line,sizeof(line),"X %s",role==SOM_X_SPELLS?"Cast / hold to cycle":
                 role==SOM_X_THIRD_WEAPON?"Attack with the bow":partner>0u?som_ally_moves[cls].name:"No companion technique");
        som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,154,0,white);
        if(partner>0u){
            snprintf(line,sizeof(line),"L2+X  %s",som_ally_moves[cls].name);
            som_overlay_label(pixels,width,height,pitch,pixel_format,line,12,166,0,white);
        }
        som_overlay_label(pixels,width,height,pitch,pixel_format,"R1 Style   R2 Guard",
                          12,178,0,white);
        som_overlay_label(pixels,width,height,pitch,pixel_format,"L2+R1/L1 Change class",
                          12,190,0,white);
    }else{
        for(unsigned i=0;i<3u;i++)
            som_overlay_label(pixels,width,height,pitch,pixel_format,guide->moves[i],12,154+(int)i*12,0,white);
    }
    som_overlay_label(pixels,width,height,pitch,pixel_format,"Up/Dn Class    A or Select Back",
                      128,206,1,white);

    const unsigned kind=cls==SOM_DISC_MARTIAL?SOM_FLYKICK_KIND:
        cls==SOM_DISC_NINJUTSU||cls==SOM_DISC_BUSHIDO?SOM_UKEMI_DRAW_KIND:
        cls==SOM_DISC_ROGUE||cls==SOM_DISC_SWORD?SOM_FORWARD_CART_KIND:0u;
    if(!kind||pad2_guide)return;
    som_cartwheel_load();
    SomNpcWorkState preview={0};
    const unsigned who=disciplines.who%SOM_PARTY_MEMBERS;
    const unsigned facing=2u;
    if(!som_work_find(cartwheel_pack,cartwheel_pack_size,kind+who,facing,&preview.entry))return;
    preview.active=1;
    preview.no_rest=1;
    preview.profile=som_disc_class_profile(cls);
    const char *move=kind==SOM_FLYKICK_KIND?"Flying Kick":kind==SOM_UKEMI_DRAW_KIND?"Ukemi":"Cartwheel";
    som_overlay_label(pixels,width,height,pitch,pixel_format,move,217,73,1,gold);
    som_npc_work_draw_at(&preview,NULL,frame_number/2ul,221,106,pixels,width,height,pitch,pixel_format);
}

/* FLXTR_SOM_PROF=1: time per stage of the frame drawing, printed every
 * 1200 frames (perf work, 2026-11-27). Off: one branch per mark. */
static int som_prof_on=-1;
static uint64_t som_prof_last,som_prof_sum[9];
static unsigned som_prof_frames;
static const char *const som_prof_names[9]={"plan","copy+text","depthcopy","skins","armour",
    "workers","mask","scale","ui"};
static uint64_t som_prof_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;}
#define SOM_PROF_BEGIN() do{if(som_prof_on<0){const char *e=getenv("FLXTR_SOM_PROF");som_prof_on=e&&!strcmp(e,"1");}\
    if(som_prof_on)som_prof_last=som_prof_now();}while(0)
#define SOM_PROF_MARK(i) do{if(som_prof_on>0){const uint64_t n_=som_prof_now();som_prof_sum[i]+=n_-som_prof_last;som_prof_last=n_;}}while(0)
#define SOM_PROF_END() do{if(som_prof_on>0&&++som_prof_frames>=1200u){\
    uint64_t all=0;for(int i=0;i<9;i++)all+=som_prof_sum[i];\
    fprintf(stderr,"[som-ai] PROF draw %.3f ms/frame:",all/1e6/som_prof_frames);\
    for(int i=0;i<9;i++)fprintf(stderr," %s %.3f",som_prof_names[i],som_prof_sum[i]/1e6/som_prof_frames);\
    fprintf(stderr,"\n");memset(som_prof_sum,0,sizeof(som_prof_sum));som_prof_frames=0;}}while(0)
static void som_video_refresh_inner(const void *data,unsigned width,unsigned height,size_t pitch);
/* The MUSIC page, drawn like the CLASSES page. */
static void som_juke_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format){
    const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
    const unsigned bw=200u*sx,bh=(SOM_JUKE_LINES*10u+8u)*sy;
    if(!pixels||bw+12u*sx>width||bh+12u*sy>height)return;
    const unsigned x0=6u*sx,y0=6u*sy;
    som_overlay_fill(pixels,pitch,format,x0,y0,bw,bh,som_overlay_color(format,245,245,255));
    som_overlay_fill(pixels,pitch,format,x0+sx,y0+sy,bw-2u*sx,bh-2u*sy,
                     som_overlay_color(format,30,18,60));
    char out[33];
    for(unsigned line=0;line<SOM_JUKE_LINES;line++){
        if(!som_juke_line(&jukebox,line,out))break;
        const uint32_t ink=line==1u?som_overlay_color(format,255,214,96):
                           som_overlay_color(format,255,255,255);
        for(unsigned i=0;out[i];i++){
            const unsigned char c=(unsigned char)out[i];
            if(c<32u||c>126u)continue;
            const uint8_t *glyph=som_overlay_font[c-32u];
            for(unsigned row=0;row<7u;row++)for(unsigned col=0;col<5u;col++){
                if(!(glyph[row]&(0x10u>>col)))continue;
                som_overlay_fill(pixels,pitch,format,x0+(5u+i*6u+col)*sx,
                                 y0+(4u+line*10u+row)*sy,sx,sy,ink);
            }
        }
    }
}
/* The PERKS page, drawn like the MUSIC page. */
static void som_perk_menu_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format){
    const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
    const unsigned bw=200u*sx,bh=(SOM_PMENU_LINES*10u+8u)*sy;
    if(!pixels||bw+12u*sx>width||bh+12u*sy>height)return;
    const unsigned x0=6u*sx,y0=6u*sy;
    som_overlay_fill(pixels,pitch,format,x0,y0,bw,bh,som_overlay_color(format,245,245,255));
    som_overlay_fill(pixels,pitch,format,x0+sx,y0+sy,bw-2u*sx,bh-2u*sy,som_overlay_color(format,30,18,60));
    const SomPerkUnlockView v=som_perk_rt_view(som_live_wram(),perk_menu.who%SOM_PARTY_MEMBERS);
    char out[33];
    for(unsigned line=0;line<SOM_PMENU_LINES;line++){
        if(!som_pmenu_line(&perk_rt,&perk_menu,&v,line,out))break;
        uint32_t ink=som_overlay_color(format,255,255,255);
        if(line==1u)ink=som_overlay_color(format,255,214,96);
        else if(line>=2u&&line<2u+SOM_PMENU_ROWS&&out[0]){
            if(out[1]=='*')ink=som_overlay_color(format,140,255,150);
            else if(out[1]=='-')ink=som_overlay_color(format,150,150,170);
            else if(out[1]=='x')ink=som_overlay_color(format,95,90,120);
        }else if(line>=2u+SOM_PMENU_ROWS)ink=som_overlay_color(format,200,210,255);
        for(unsigned i=0;out[i];i++){
            const unsigned char c=(unsigned char)out[i];
            if(c<32u||c>126u)continue;
            const uint8_t *glyph=som_overlay_font[c-32u];
            for(unsigned row=0;row<7u;row++)for(unsigned col=0;col<5u;col++){
                if(!(glyph[row]&(0x10u>>col)))continue;
                som_overlay_fill(pixels,pitch,format,x0+(5u+i*6u+col)*sx,y0+(4u+line*10u+row)*sy,sx,sy,ink);
            }
        }
    }
}
/* The GEAR page, drawn like the PERKS page. */
static void som_gear_menu_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format){
    const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
    const unsigned bw=200u*sx,bh=(SOM_GEAR_LINES*10u+8u)*sy;
    if(!pixels||bw+12u*sx>width||bh+12u*sy>height)return;
    const unsigned x0=6u*sx,y0=6u*sy;
    som_overlay_fill(pixels,pitch,format,x0,y0,bw,bh,som_overlay_color(format,245,245,255));
    som_overlay_fill(pixels,pitch,format,x0+sx,y0+sy,bw-2u*sx,bh-2u*sy,som_overlay_color(format,30,18,60));
    const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS,cls=som_disc_member_class(&disciplines,who);
    char out[33];
    for(unsigned line=0;line<SOM_GEAR_LINES;line++){
        if(!som_gear_line(&gear_menu,&styles,cls,cls<SOM_DISCIPLINE_COUNT?gear_throw[cls]:0u,
                          cls==SOM_DISC_NINJUTSU?(int)shuriken_pouch[who]:-1,line,out))break;
        const uint32_t ink=line==1u?som_overlay_color(format,255,214,96):
                           line>=2u+SOM_GEAR_ROWS?som_overlay_color(format,200,210,255):
                           som_overlay_color(format,255,255,255);
        for(unsigned i=0;out[i];i++){
            const unsigned char c=(unsigned char)out[i];
            if(c<32u||c>126u)continue;
            const uint8_t *glyph=som_overlay_font[c-32u];
            for(unsigned row=0;row<7u;row++)for(unsigned col=0;col<5u;col++){
                if(!(glyph[row]&(0x10u>>col)))continue;
                som_overlay_fill(pixels,pitch,format,x0+(5u+i*6u+col)*sx,y0+(4u+line*10u+row)*sy,sx,sy,ink);
            }
        }
    }
}
/* Every ACT page drawn like the CLASSES page (player, 2026-11-27: "make all
 * menu's similar to class menu inside ACT menu"): the Status screen's
 * background, beveled silver windows and outlined text. A top window holds
 * the page tabs and the page's own header (its line 0), the big window the
 * rest; the cursor row is gold as in the class list. width is 512 here. */
#define SOM_ACT_PAGE_LINES 20u
static const char *const som_act_tabs[5]={"Classes","Perks","Gear","Music","AI"};
static void som_act_page_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,unsigned tab,
                              char lines[SOM_ACT_PAGE_LINES][33],const uint32_t *inks,unsigned n){
    const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
    if(!pixels||width<256u*sx||height<224u*sy)return;
    const uint32_t white=som_overlay_color(pixel_format,255,255,255);
    const uint32_t gold=som_overlay_color(pixel_format,255,223,143);
    const uint32_t dim=som_overlay_color(pixel_format,150,162,158);
    som_status_texture_draw(&classes_background,pixels,pitch,pixel_format,sx,sy);
    som_disc_window(pixels,width,height,pitch,pixel_format,4,4,248,31);
    som_disc_window(pixels,width,height,pitch,pixel_format,4,37,248,163);
    int x=13;
    for(unsigned t=0;t<5u;t++){
        som_overlay_label(pixels,width,height,pitch,pixel_format,som_act_tabs[t],x,10,0,t==tab?gold:dim);
        x+=(int)strlen(som_act_tabs[t])*6+18;
    }
    if(n)som_overlay_label(pixels,width,height,pitch,pixel_format,lines[0],13,22,0,white);
    for(unsigned i=1;i<n&&i<SOM_ACT_PAGE_LINES;i++)
        som_overlay_label(pixels,width,height,pitch,pixel_format,lines[i],13,44+(int)(i-1u)*9,0,inks[i]);
    som_overlay_label(pixels,width,height,pitch,pixel_format,"L1/R1 Page    A Back",128,206,1,white);
}
/* The ink of a list row: gold under the cursor, else the page's own. */
static uint32_t som_act_ink(const char *line,uint32_t ink){
    return line[0]=='>'?som_overlay_color(pixel_format,255,223,143):ink;
}
static void som_act_pages_draw(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    char lines[SOM_ACT_PAGE_LINES][33];
    uint32_t inks[SOM_ACT_PAGE_LINES];
    const uint32_t white=som_overlay_color(pixel_format,255,255,255);
    const uint32_t gold=som_overlay_color(pixel_format,255,223,143);
    const uint32_t note=som_overlay_color(pixel_format,206,236,255);
    const uint32_t dim=som_overlay_color(pixel_format,146,158,154);
    unsigned n=0,tab=0;
    if(jukebox.open){
        tab=3u;
        for(;n<SOM_JUKE_LINES&&n<SOM_ACT_PAGE_LINES&&som_juke_line(&jukebox,n,lines[n]);n++)
            inks[n]=n==1u?gold:n==SOM_JUKE_LINES-1u?note:som_act_ink(lines[n],white);
    }else if(perk_menu.open){
        tab=1u;
        const SomPerkUnlockView v=som_perk_rt_view(som_live_wram(),perk_menu.who%SOM_PARTY_MEMBERS);
        for(;n<SOM_PMENU_LINES&&n<SOM_ACT_PAGE_LINES&&som_pmenu_line(&perk_rt,&perk_menu,&v,n,lines[n]);n++){
            uint32_t ink=white;
            if(n==1u)ink=gold;
            else if(n>=2u&&n<2u+SOM_PMENU_ROWS&&lines[n][0]){
                if(lines[n][1]=='*')ink=som_overlay_color(pixel_format,140,255,150);
                else if(lines[n][1]=='-'||lines[n][1]=='x')ink=dim;
                ink=som_act_ink(lines[n],ink);
            }else if(n>=2u+SOM_PMENU_ROWS)ink=note;
            inks[n]=ink;
        }
    }else if(gear_menu.open){
        tab=2u;
        const unsigned who=gear_menu.who%SOM_PARTY_MEMBERS,cls=som_disc_member_class(&disciplines,who);
        for(;n<SOM_GEAR_LINES&&n<SOM_ACT_PAGE_LINES&&
             som_gear_line(&gear_menu,&styles,cls,cls<SOM_DISCIPLINE_COUNT?gear_throw[cls]:0u,
                           cls==SOM_DISC_NINJUTSU?(int)shuriken_pouch[who]:-1,n,lines[n]);n++)
            inks[n]=n==1u?gold:n>=2u+SOM_GEAR_ROWS?note:som_act_ink(lines[n],white);
    }else if(act_ai){
        tab=4u;
        for(;n<SOM_ACT_PAGE_LINES&&som_gambit_line(&gambits,n,lines[n]);n++)
            inks[n]=som_act_ink(lines[n],som_gambit_line_off(&gambits,n)?dim:white);
    }else return;
    som_act_page_draw(pixels,width,height,pitch,tab,lines,inks,n);
}
/* The heroes' borrowed heads for the frame about to be drawn: the OAM
 * shadow and VRAM now are what the core draws next (oam_shown). */
static void som_heads_prepare(void){
    const unsigned was=head_tiles_used;
    head_tiles_used=0;
    memset(own_on,0,sizeof(own_on));
    if(!backend_set_obj_lookup||!(creator_hair[0]|creator_hair[1]|creator_hair[2])||!on_turbo||!test_enabled){
        if(was&&!sprite_atlas_loaded)backend_set_obj_lookup(NULL);
        return;
    }
    som_heads_load();
    uint8_t *ram=som_live_wram();
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)<0x10000u){
        if(was&&!sprite_atlas_loaded)backend_set_obj_lookup(NULL);
        return;
    }
    const uint8_t *vram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
    memset(head_tiles.has,0,sizeof(head_tiles.has));
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1u||!creator_hair[who])continue;
        const unsigned own_style=som_hero_own_style(who);
        const uint8_t *borrowed_head=som_hero_head(who);
        unsigned prepared_style=0;
        int has_prepared_style=0;
        if(own_style==SOM_OWN_BALD)has_prepared_style=1;
        else if(borrowed_head){
            prepared_style=(unsigned)creator_hair[who]-(unsigned)SOM_OWN_STYLES+1u;
            has_prepared_style=1;
        }
        if(who==0u&&bald_frames.count&&has_prepared_style&&
           som_frames_has_style(&bald_frames,prepared_style)){
            /* These pose-specific bald/head composites are compiled from ROM
             * frames. Gameplay does one keyed lookup; it never aligns or
             * composes the hairstyle here. */
            head_tiles_used+=som_frames_hero(&head_tiles,&bald_frames,who,ram+0x0800u,vram,prepared_style);
            static int dbg=-1;
            if(dbg<0){const char *e=getenv("FLXTR_SOM_HAIR_DEBUG");dbg=e&&!strcmp(e,"1");}
            if(dbg&&frame_number%300u==0u&&som_frames_seen)
                fprintf(stderr,"[som-ai] HAIR frames: pieces %lu, prepared %lu, hair pieces missed %lu\n",
                        som_frames_seen,som_frames_hit,som_frames_miss);
            continue;
        }
        /* the frame itself says which way he faces (the byte lags in turns) */
        static uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
        int x0,y0;
        if(!som_armour_compose(ram+0x0800u,vram,who,img,&x0,&y0))continue;
        const unsigned style=som_hero_own_style(who);
        if(style){
            if(som_hair_style_edit(style,who,(const uint8_t(*)[48])img,x0,y0,&own_eye[who],&own_edit[who])){
                head_tiles_used+=som_heads_edit_tiles(&head_tiles,who,ram+0x0800u,vram,&own_edit[who],own_done[who]);
                own_on[who]=1;
            }
            continue;
        }
        const uint8_t *e=som_hero_head(who);
        if(!e)continue;
        int top=-1,l=48,r=-1,ex=0,ey=0;
        for(int y=0;y<48&&top<0;y++)for(int x=0;x<48;x++)if(img[y][x]){top=y;break;}
        for(int y=top;top>=0&&y<top+6;y++)for(int x=0;x<48;x++)if(img[y][x]){if(x<l)l=x;if(x>r)r=x;}
        const unsigned v=top<0?SOM_VIEW_FRONT:som_hair_view((const uint8_t(*)[48])img,top,(l+r)/2,&ex,&ey);
        const unsigned facing=v==SOM_VIEW_BACK?0x00u:v==SOM_VIEW_FRONT?0x01u:v==SOM_VIEW_RIGHT?0x02u:0x82u;
        const uint8_t *pal=ram+0xDE00u+(128u+((o[0x8B]>>1)&7u)*16u)*2u;
        head_tiles_used+=som_heads_hero(&head_tiles,e,who,facing,ram+0x0800u,vram,pal);
    }
    if(head_tiles_used||sprite_atlas_loaded)backend_set_obj_lookup(som_sprite_lookup);
    else if(was)backend_set_obj_lookup(NULL);
}
static uint64_t perf_video_us;
static void som_frontend_video(const void *data,unsigned width,unsigned height,size_t pitch){
    const uint64_t t0=PERF_NOW();
    frontend_video(data,width,height,pitch);
    if(t0){perf_video_us=som_perf_now_us()-t0;}
}
static void som_video_refresh(const void *data,unsigned width,unsigned height,size_t pitch){
    const uint64_t t0=PERF_NOW();
    perf_video_us=0;
    som_video_refresh_inner(data,width,height,pitch);
#ifndef SOM_PERF_DISABLED
    if(t0){
        const uint64_t all=som_perf_now_us()-t0;
        som_perf_add(&perf,SOM_PERF_VIDEO,perf_video_us);
        som_perf_add(&perf,SOM_PERF_OVERLAY,all>perf_video_us?all-perf_video_us:0);
        perf_cb_us+=all;
    }
#else
    (void)t0;
#endif
}
static int som_portal_place_raw(uint8_t *ram){
    if(!ram||som_actor_class()!=SOM_DISC_ARTIFICER||!som_jutsu_free(ram))return 0;
    const uint8_t *hero=SOM_ACT(ram);
    const unsigned map=som_bun_u16(ram+0xDCu),layer=(hero[0x0B]&0x80u)?1u:0u;
    if(portals.count&&(portals.map!=map||portals.layer!=layer))portals.count=0;
    if(portals.count>=2)portals.count=0;                 /* a third: a new pair */
    const int i=portals.count;
    portals.x[i]=(int)som_bun_u16(hero+2);portals.y[i]=(int)som_bun_u16(hero+4);
    portals.map=map;portals.layer=layer;portals.count=i+1;portals.armed=0;
    som_bun_boom(bunshin_booms,portals.x[i],portals.y[i],1,frame_number);
    som_overlay_say(&overlay,i?"^Portal B|step in to travel":"^Portal A|hold X again for B",
                    SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] PORTAL %c at %d,%d map %u\n",i?'B':'A',portals.x[i],portals.y[i],map);
    return 1;
}
/* Each frame: a hero who steps into one portal comes out of the other. He
 * must have left both first (no bouncing back and forth). */
/* The arena's fights. Phases: 0 wait, 1 sent in, 2 fighting, 3 over. */
static unsigned som_arena_random(void){
    static uint32_t seed=0x5A17u;
    seed=seed*1664525u+1013904223u+(uint32_t)frame_number;
    return seed>>16;
}
static unsigned som_arena_alive(const uint8_t *ram){
    unsigned n=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if((int)k==familiar.slot)continue;
        n+=m[0]==1&&m[0x180]<0x80u&&!(som_word(m+0x190)&0x8000u)&&som_word(m+0x182);
    }
    return n;
}
static void som_arena_heal(uint8_t *ram,unsigned percent){
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        uint8_t *o=ram+0xE000u+0x200u*who;
        const unsigned max=som_word(o+0x184);
        unsigned hp=som_word(o+0x182);
        if(o[0]!=1||!hp)continue;
        hp+=max*percent/100u;
        som_put_word(o+0x182,(uint16_t)(hp>max?max:hp));
    }
}
static void som_arena_clear_list(uint8_t *ram){
    for(unsigned k=0;k<3u;k++)som_arena_list(ram,k,0,0u,16u,12u);
}
static void som_arena_say(const char *text){som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES);}
static void som_arena_waves(uint8_t *ram,int bosses){
    char text[64];
    if(arena_phase==0){
        if(frame_number<arena_at)return;
        if(bosses){
            const int b=som_arena_boss_pick(ram,som_arena_random());
            if(b<0){som_arena_say("No boss beaten yet");arena_phase=3;return;}
            som_arena_clear_list(ram);
            som_arena_list(ram,0u,1,som_arena_bosses[b].id,16u,13u);
            snprintf(text,sizeof(text),"Rematch!");
        }else{
            const uint8_t *records=som_rom_at(0xD01C00u,29u*SOM_ARENA_MONSTERS);
            if(!records){arena_phase=3;return;}
            const unsigned target=som_arena_wave_level(ram[0xE181u]+1u,arena_wave);
            static const uint8_t spots[3][2]={{13,12},{16,13},{19,12}};
            for(unsigned k=0;k<3u;k++)
                som_arena_list(ram,k,1,som_arena_species(records,target,som_arena_random()),spots[k][0],spots[k][1]);
            snprintf(text,sizeof(text),"Wave %u of %u",arena_wave,SOM_ARENA_WAVE_COUNT);
        }
        static const uint8_t refresh[2]={0x09,0x00};
        if(!som_arena_script(ram,refresh,2u))return;
        som_arena_say(text);
        fprintf(stderr,"[som-ai] ARENA %s\n",text);
        arena_phase=1;arena_seen=0;arena_at=frame_number+300ul;
        return;
    }
    if(arena_phase==1){                              /* they come in; nobody comes back */
        const unsigned alive=som_arena_alive(ram);
        if(alive>arena_seen)arena_seen=alive;
        if(arena_seen>=(bosses?1u:3u)||(arena_seen&&frame_number>=arena_at)){
            for(unsigned k=0;k<3u;k++)ram[SOM_ARENA_LIST+16u*k+9u]=0xFF;
            arena_phase=2;arena_at=0;
        }else if(frame_number>=arena_at){arena_phase=0;arena_at=frame_number+60ul;}
        return;
    }
    if(arena_phase!=2)return;
    if(som_arena_alive(ram)){arena_at=0;return;}
    if(!arena_at){arena_at=frame_number+120ul;return;}      /* the last one is falling */
    if(frame_number<arena_at)return;
    const unsigned gold=bosses?1500u:arena_wave==SOM_ARENA_WAVE_COUNT?3000u:100u*arena_wave;
    const uint8_t pay[4]={0x36,(uint8_t)gold,(uint8_t)(gold>>8),0x00};
    if(!som_arena_script(ram,pay,4u))return;
    som_arena_heal(ram,bosses?100u:30u);
    if(bosses)snprintf(text,sizeof(text),"Boss beaten|%u GP",gold);
    else if(arena_wave==SOM_ARENA_WAVE_COUNT)snprintf(text,sizeof(text),"Arena champion!|%u GP",gold);
    else snprintf(text,sizeof(text),"Wave %u cleared|%u GP",arena_wave,gold);
    som_arena_say(text);
    fprintf(stderr,"[som-ai] ARENA %s\n",text);
    if(!bosses&&arena_wave++==SOM_ARENA_WAVE_COUNT)arena_phase=3;
    else{arena_phase=0;arena_at=frame_number+(bosses?600ul:300ul);}
}
/* Player 1's hero against player 2's, best of three; nobody can die. */
static int som_duel_pair(const uint8_t *ram,unsigned pair[2]){
    pair[0]=som_pad1_member_in(ram);pair[1]=som_pad2_member(ram);
    return pair[1]<SOM_PARTY_MEMBERS&&pair[0]!=pair[1];
}
/* The hero `who` fights in a running round, else -1. */
static int som_duel_foe(const uint8_t *ram,unsigned who){
    unsigned pair[2];
    if(!ram||arena_mode!=SOM_ARENA_DUEL||arena_phase!=2||!ram[0xCF00u+SOM_ARENA_KEEP]||
       (som_word(ram+0xDC)&0x1FFu)!=SOM_ARENA_MAP||!som_duel_pair(ram,pair))return -1;
    return who==pair[0]?(int)pair[1]:who==pair[1]?(int)pair[0]:-1;
}
/* `who` hits the other: 0 = he was still reeling or dodging. */
static int som_duel_hit(uint8_t *ram,unsigned who,unsigned damage){
    unsigned pair[2];
    const int foe=som_duel_foe(ram,who);
    if(foe<0||!som_duel_pair(ram,pair))return 0;
    const unsigned i=who==pair[0]?0u:1u;
    uint8_t *b=ram+0xE000u+0x200u*(unsigned)foe;
    if(frame_number<arena_hurt[1u-i]||(evade_active&&(unsigned)foe==som_actor))return 0;
    if(som_guard_up(ram,(unsigned)foe))damage=(damage+1u)/2u;
    if(damage<1u)damage=1u;
    const unsigned hp=som_word(b+0x182);
    arena_hurt[1u-i]=frame_number+18ul;
    fprintf(stderr,"[som-ai] ARENA duel: player %u hits for %u (%u HP)\n",i+1u,damage,hp);
    if(hp>damage){
        som_queue_damage(b,damage);                  /* the game's own number */
        return 1;
    }
    char text[64];
    som_put_word(b+0x182,1u);
    b[0x1F1]=b[0x1F2]=0;
    arena_wins[i]++;
    if(arena_wins[i]>=2u){
        snprintf(text,sizeof(text),"Player %u wins|%u to %u",i+1u,arena_wins[i],arena_wins[1u-i]);
        arena_phase=3;arena_at=frame_number+600ul;
        som_arena_heal(ram,100u);
    }else{
        snprintf(text,sizeof(text),"Player %u takes the round",i+1u);
        arena_phase=0;arena_at=frame_number+240ul;
    }
    memset(mage_bolts,0,sizeof(mage_bolts));
    som_arena_say(text);
    return 1;
}
/* An attack spell in a duel: its MP, and a homing ball of its element. */
static int som_duel_cast(uint8_t *ram,unsigned who,unsigned spell,const uint8_t *row){
    uint8_t *hero=ram+0xE000u+0x200u*who;
    const unsigned element=som_spell_element(spell),nibbles=hero[0x1C4u+element/2u];
    const unsigned level=element%2u?(nibbles&15u):(nibbles>>4);
    /* A hero without MP of his own (the boy) casts by the cooldown alone. */
    static unsigned long ready[SOM_PARTY_MEMBERS];
    const unsigned cost=hero[0x187]?row[15]:0u;
    if(frame_number<ready[who]&&ready[who]-frame_number<=90ul)return 0;
    if(hero[0x186]<cost){
        som_arena_say("Not enough MP");
        return 0;
    }
    const unsigned damage=som_mage_bolt_damage(hero,som_disc_member_class(&disciplines,who))+
        row[10]/2u+4u*level;
    const int slot=som_bolt_fire(mage_bolts,who,element,(int)som_word(hero+2),(int)som_word(hero+4),
                                 hero[0x10],damage,som_word(ram+0xDC)&0x1FFu,frame_number);
    if(slot<=0)return 0;
    mage_bolts[slot-1].kind=SOM_BOLT_ORB;mage_bolts[slot-1].big=1;
    hero[0x186]=(uint8_t)(hero[0x186]-cost);
    ready[who]=frame_number+90ul;
    fprintf(stderr,"[som-ai] ARENA duel: %s casts %s (%u)\n",som_party_names[who],som_spell_name(spell),damage);
    return 1;
}
static void som_arena_duel(uint8_t *ram){
    unsigned pair[2];
    char text[64];
    if(!som_duel_pair(ram,pair)){
        if(arena_phase!=3)som_arena_say("A duel needs player 2|press Start on pad 2");
        arena_phase=3;arena_at=0;return;
    }
    if(arena_phase==3){                              /* he joined, or another match */
        if(arena_at&&frame_number<arena_at)return;
        arena_wins[0]=arena_wins[1]=0;arena_phase=0;arena_at=frame_number+120ul;
    }
    if(arena_phase==0){
        if(frame_number<arena_at)return;
        for(unsigned i=0;i<2u;i++){
            uint8_t *o=ram+0xE000u+0x200u*pair[i];
            som_put_word(o+0x182,som_word(o+0x184));
            o[0x186]=o[0x187];                       /* and the MP for spells */
            arena_struck[i]=0;arena_hurt[i]=0;
        }
        snprintf(text,sizeof(text),"Round %u: fight!",arena_wins[0]+arena_wins[1]+1u);
        som_arena_say(text);
        arena_phase=2;
        return;
    }
    if(arena_phase!=2)return;
    for(unsigned i=0;i<2u&&arena_phase==2;i++){
        uint8_t *a=ram+0xE000u+0x200u*pair[i],*b=ram+0xE000u+0x200u*pair[1u-i];
        if(!a[0x1C])arena_struck[i]=0;               /* one hit per swing */
        const int hit=som_arena_hit(ram,pair[i],pair[1u-i]);
        if(!hit||(hit==2&&arena_struck[i]))continue;
        if(som_duel_hit(ram,pair[i],som_arena_damage(a,b))&&hit==2)arena_struck[i]=1;
    }
}
/* All three down among waves or bosses: back to Watts, no game over. */
static void som_arena_defeat(uint8_t *ram){
    if(!ram||!ram[0xCF00u+SOM_ARENA_KEEP]||arena_pending==2||ram[0xE000]!=1||
       (som_word(ram+0xDC)&0x1FFu)!=SOM_ARENA_MAP||!som_arena_all_down(ram))return;
    som_arena_clear_list(ram);
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if(m[0]==1&&m[0x180]<0x57u)m[0]=0x80;
    }
    if(!som_arena_carry_home(ram,arena_back>=0?(unsigned)arena_back:SOM_ARENA_HOME))return;
    arena_pending=2;arena_phase=3;
    som_arena_say("Beaten!|Watts carries you out");
    fprintf(stderr,"[som-ai] ARENA beaten: home by transition %03X\n",arena_back>=0?(unsigned)arena_back:SOM_ARENA_HOME);
}
/* Watts' arena (som_arena.h): the trip there on a yes, and back when the lead
 * hero stands in the gate and Down is held. */
static void som_arena_frame(uint8_t *ram){
    if(!ram||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0||ram[0x7D]==1){arena_door=0;return;}
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    const uint8_t *table=som_rom_at(0xC83000u,0x1000u);
    if(!table)return;
    const int visiting=ram[0xCF00u+SOM_ARENA_KEEP]!=0;
    if(visiting&&map!=SOM_ARENA_MAP&&(!arena_since||frame_number-arena_since>600ul||arena_pending==2)){
        som_arena_restore(ram);
        if(arena_pending==2){                        /* home: the Magic Rope's spot too */
            ram[0x108]=(uint8_t)arena_rope;ram[0x109]=(uint8_t)(arena_rope>>8);
        }
        arena_pending=0;arena_back=-1;
    }
    if(ram[0xCF00u+SOM_ARENA_FLAG]){
        const unsigned mode=ram[0xCF00u+SOM_ARENA_FLAG]&15u;
        ram[0xCF00u+SOM_ARENA_FLAG]=0;
        const int back=som_arena_transition_to(table,map,som_word(ram+0x10E));
        arena_rope=som_word(ram+0x108);
        if(map!=SOM_ARENA_MAP&&back>=0&&som_arena_go(ram,SOM_ARENA_TRANSITION,1)){
            arena_back=back;arena_pending=1;arena_since=frame_number;
            arena_mode=mode;arena_wave=1;arena_phase=0;arena_at=0;arena_wins[0]=arena_wins[1]=0;
            fprintf(stderr,"[som-ai] ARENA enter from map %u, back by transition %03X\n",map,(unsigned)back);
        }
        return;
    }
    if(map!=SOM_ARENA_MAP){arena_door=0;return;}
    if(!visiting)return;                             /* the story's own visit */
    if(!arena_at&&arena_phase==0)arena_at=frame_number+180ul;
    if(arena_mode==SOM_ARENA_DUEL)som_arena_duel(ram);
    else if(arena_mode)som_arena_waves(ram,arena_mode==SOM_ARENA_BOSSES);
    if(ram[0xD0])return;                             /* a script just started */
    const uint8_t *hero=ram+0xE000u+0x200u*som_pad1_member_in(ram);
    const int gate=som_word(hero+4)/16u>=SOM_ARENA_DOOR_Y&&
        (last_physical_buttons&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN));
    arena_door=gate?arena_door+1u:0u;
    if(arena_door<SOM_ARENA_LEAVE_FRAMES)return;
    arena_door=0;
    if(som_arena_go(ram,arena_back>=0?(unsigned)arena_back:SOM_ARENA_HOME,0)){
        arena_pending=2;
        fprintf(stderr,"[som-ai] ARENA leave by transition %03X\n",arena_back>=0?(unsigned)arena_back:SOM_ARENA_HOME);
    }
}
static void som_portal_frame(uint8_t *ram){
    if(!ram||!portals.count)return;
    const uint8_t *hero=SOM_ACT(ram);
    if(som_bun_u16(ram+0xDCu)!=portals.map||SOM_ACT(ram)[0x000]!=1){portals.count=0;return;}
    if(portals.count<2||blink_active||evade_active||ram[0xD0]!=0)return;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    int inside=-1,far=1;
    for(int i=0;i<2;i++){
        const int d=abs(hx-portals.x[i])>abs(hy-portals.y[i])?abs(hx-portals.x[i]):abs(hy-portals.y[i]);
        if(d<=SOM_PORTAL_ENTER_PX)inside=i;
        if(d<SOM_PORTAL_REARM_PX)far=0;
    }
    if(far){portals.armed=1;return;}
    if(inside<0||!portals.armed||((hero[0x0B]&0x80u)?1u:0u)!=portals.layer)return;
    const int o=1-inside;
    portals.armed=0;
    som_blink_go(ram,portals.x[o],portals.y[o]);
    blink_is_swap=1;                              /* not a Blink: no cooldown */
    fprintf(stderr,"[som-ai] PORTAL travel %c -> %c\n",inside?'B':'A',o?'B':'A');
}
/* Keep native BG3 at its original field scroll. Moving it also moves
 * field message boxes, which previously required destructive framebuffer
 * reconstruction. Migrate saves made with the former 10/20/26 px lift.
 * Do not change scroll in menus, cutscenes or other non-field modes. */
static void som_hud_lift(uint8_t *ram,int menu){
    if(!ram||menu||ram[0xE000]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||
       ram[0xD0]!=0||ram[0x7D]==1||ram[0x41]!=0)return;
    const unsigned old=ram[0x40];
    if(old!=10u&&old!=20u&&old!=26u)return;
    ram[0x40]=0;
    for(unsigned i=0;i<128u;i++){
        uint8_t *e=ram+0x0800u+4u*i;
        const unsigned tile=e[2]|((unsigned)(e[3]&1u)<<8);
        if(tile>=0x1E0u&&tile<=0x1FFu&&e[1]>=196u-old&&e[1]<206u-old)
            e[1]=(uint8_t)(e[1]+old);
    }
}
#define SOM_PANEL_COLUMN 78        /* px: from the portrait to the next one */
#define SOM_PANEL_TOP 160u
#define SOM_PANEL_HEIGHT (SOM_CAM_H-SOM_PANEL_TOP)
#define SOM_PANEL_VITAL_WIDTH 42u
static uint32_t som_hud_portrait_pixels[SOM_PARTY_MEMBERS][16u*16u];
static int som_hud_portrait_valid[SOM_PARTY_MEMBERS];
static int som_hud_portrait_x[SOM_PARTY_MEMBERS]={88,8,168};
static unsigned som_hud_portrait_bytes;
static uint32_t som_hud_portrait_key[SOM_PARTY_MEMBERS];
/* Keep native OAM portrait pixels and palettes intact for the relocated HUD. */
static void som_hud_capture_portraits(const uint8_t *ram,const uint8_t *pixels,
                                     unsigned width,unsigned height,size_t pitch,unsigned bytes){
    if(!ram||!pixels||(width!=256u&&width!=512u)||(height!=224u&&height!=448u))return;
    const unsigned sx=width/256u,sy=height/224u;
    if(som_hud_portrait_bytes&&som_hud_portrait_bytes!=bytes)
        memset(som_hud_portrait_valid,0,sizeof(som_hud_portrait_valid));
    som_hud_portrait_bytes=bytes;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        int x,y;
        if(!som_hud_member_portrait(ram,who,&x,&y)||x<0||x+16>(int)SOM_CAM_W||y+17>(int)SOM_CAM_H)continue;
        som_hud_portrait_x[who]=x;
        for(unsigned py=0;py<16u;py++)for(unsigned px=0;px<16u;px++){
            uint32_t color=0;
            const size_t at=(size_t)(y+1+(int)py)*sy*pitch+(size_t)(x+(int)px)*sx*bytes;
            memcpy(&color,pixels+at,bytes);
            som_hud_portrait_pixels[who][py*16u+px]=color;
        }
        const uint32_t corners[4]={som_hud_portrait_pixels[who][0],som_hud_portrait_pixels[who][15],
            som_hud_portrait_pixels[who][15u*16u],som_hud_portrait_pixels[who][16u*16u-1u]};
        unsigned best=0,best_count=0;
        for(unsigned a=0;a<4u;a++){
            unsigned n=0;for(unsigned b=0;b<4u;b++)n+=corners[a]==corners[b];
            if(n>best_count){best=a;best_count=n;}
        }
        som_hud_portrait_key[who]=corners[best];
        som_hud_portrait_valid[who]=1;
    }
}
/* Party panels, Seiken Densetsu 3 style (player, 2026-11-20): under each
 * member's HUD portrait (tile 0x1E8 + 2*who in palette who + 1, live OAM
 * 2026-11-20: x 8 / 88 / 168), in that member's 80 px column:
 *   class title below the portrait and the native HP/MP rows;
 *   the weapon (boy: class weapon or spell set; companions: their class
 *   move), from the portrait's left edge under it;
 *   a gauge: the class energy bar and the AP pips, no text.
 * The boy draws nothing without a class; so does a companion. */
/* Compact vitals bar used by the minimal relocated HUD. */
static void som_panel_bar(unsigned width,unsigned height,size_t pitch,int x,int y,unsigned w,
                          unsigned have,unsigned max,uint32_t ink){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    if(!max)max=1u;
    if(have>max)have=max;
    som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)x*sx,(unsigned)y*sy,
                     (w+2u)*sx,5u*sy,som_overlay_color(pixel_format,28,32,48));
    if(have)som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+1)*sx,(unsigned)(y+1)*sy,
                             (w*have/max)*sx,3u*sy,ink);
}
static void som_panel_portrait(unsigned width,unsigned height,size_t pitch,int x,int y,unsigned who){
    if(who>=SOM_PARTY_MEMBERS||!som_hud_portrait_valid[who]||
       som_hud_portrait_bytes!=(pixel_format==1?4u:2u))return;
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    for(unsigned py=0;py<16u;py++)for(unsigned px=0;px<16u;px++){
        const uint32_t color=som_hud_portrait_pixels[who][py*16u+px];
        if(color==som_hud_portrait_key[who])continue;
        som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+(int)px)*sx,
                         (unsigned)(y+(int)py)*sy,sx,sy,
                         color);
    }
}
static void som_party_panels(unsigned width,unsigned height,size_t pitch,const uint8_t *ram){
    if(!ram||(width!=256u&&width!=512u)||(height!=224u&&height!=448u))return;
    const unsigned sx=width/256u,sy=height/224u;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        const unsigned maxhp=som_word(o+0x184u);
        if(o[0]!=1u||!maxhp)continue;
        int x=som_hud_portrait_x[who],detected_x,py;
        if(som_hud_member_portrait(ram,who,&detected_x,&py)){
            x=detected_x;som_hud_portrait_x[who]=detected_x;
        }
        if(x<0)x=0;
        if(x+(int)SOM_PANEL_COLUMN>SOM_CAM_W)x=(int)SOM_CAM_W-(int)SOM_PANEL_COLUMN;
        const unsigned cls=som_disc_member_class(&disciplines,who);
        const uint32_t white=som_overlay_color(pixel_format,235,240,250);
        som_panel_portrait(width,height,pitch,x+(int)(SOM_PANEL_COLUMN-16u)/2,161,who);
        const char *title=cls<SOM_DISCIPLINE_COUNT?som_discipline_titles[cls]:"Adventurer";
        const unsigned title_len=(unsigned)strlen(title);
        const int title_x=x+(int)(SOM_PANEL_COLUMN-(title_len*4u-1u))/2;
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,title,title_x,179,18u,white);
        char action[48]="";
        uint32_t action_ink=som_overlay_color(pixel_format,160,185,215);
        if(cls<SOM_DISCIPLINE_COUNT){
            if(som_disc_caster(cls)){
                snprintf(action,sizeof(action),"%s/%s",
                    som_class_attack_name(cls)?som_class_attack_name(cls):
                        som_class_spell_label(cls,som_caster_spell(cls,0)),
                    som_class_spell_label(cls,som_caster_spell(cls,1)));
                action_ink=som_overlay_color(pixel_format,160,195,240);
            }else{
                const unsigned type=o[0x1E4u];
                if(type<8u&&ram[0xCC54u+type]!=0xFF)
                    snprintf(action,sizeof(action),"%s",som_class_weapon_display_name(&styles,cls,type));
            }
        }
        if(cls==SOM_DISC_SWORD){       /* Twin Arsenal: the open window's press */
            unsigned input=SOM_AIN_B;int committed=0;
            const char *hint=som_arsenal_hint_for(who,&input,&committed);
            if(committed){
                snprintf(action,sizeof(action),"COMMITTED");
                action_ink=som_overlay_color(pixel_format,240,92,82);
            }else if(*hint){
                snprintf(action,sizeof(action),"%s:%s",input==SOM_AIN_Y?"Y":"B",hint);
                action_ink=som_overlay_color(pixel_format,255,210,90);
            }
        }
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,action,x+1,185,18u,action_ink);
        unsigned hp=som_word(o+0x182u);if(hp>maxhp)hp=maxhp;
        const unsigned mp=o[0x186u],maxmp=o[0x187u];
        const uint32_t label=som_overlay_color(pixel_format,145,158,178);
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"H",x+1,192,1u,label);
        som_panel_bar(width,height,pitch,x+7,192,SOM_PANEL_VITAL_WIDTH,hp,maxhp,
                      hp*4u<maxhp?som_overlay_color(pixel_format,240,92,82):
                                    som_overlay_color(pixel_format,90,208,128));
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"M",x+1,199,1u,label);
        som_panel_bar(width,height,pitch,x+7,199,SOM_PANEL_VITAL_WIDTH,mp,maxmp,
                      som_overlay_color(pixel_format,88,164,255));
        unsigned energy_have=0,energy_max=1,ap=0,ultimate=0;
        if(cls<SOM_DISCIPLINE_COUNT){
            const SomEnergy *en=who==0u?&energy:&ally_tech[who-1u].en;
            const int fresh=who&&!ally_tech_ready;
            energy_max=som_energy_max(disciplines.level[cls]);
            energy_have=fresh||!en->started[cls]?energy_max:en->energy[cls];
            ap=fresh?SOM_AP_MAX:en->ap;
            if(som_super_valid(cls)&&super_class[who]==cls&&frame_number>=super_seen[who]){
                if(frame_number<super_until[who]){
                    const unsigned long left=super_until[who]-frame_number;
                    ultimate=(unsigned)((left>480ul?480ul:left)*100ul/480ul);
                }else ultimate=super_meter[who]>100u?100u:super_meter[who];
            }
        }
        som_tiny_label(overlay_frame,width,height,pitch,pixel_format,"U",x+1,206,1u,label);
        som_panel_bar(width,height,pitch,x+7,206,SOM_PANEL_VITAL_WIDTH,ultimate,100u,
                      frame_number<super_until[who]?som_overlay_color(pixel_format,255,126,86):
                                                    som_overlay_color(pixel_format,188,132,255));
        /* A slash separates the stacked resource bars from the AP pip well. */
        for(unsigned k=0;k<5u;k++)
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+52+(int)k)*sx,
                             (210u-k)*sy,sx,sy,label);
        som_panel_bar(width,height,pitch,x+7,214,SOM_PANEL_VITAL_WIDTH,energy_have,energy_max,
                      som_overlay_color(pixel_format,72,174,240));
        /* Over the pips (player, 2026-12-04): the stick's directions with
         * what they do. Up arrow = the quick item and its count (Left/Right
         * switch it: the small side ticks); down arrow = the class's
         * ammunition (Down switches the throw where there is a choice). */
        {
            const unsigned id=quick_item[who]%SOM_QUICK_ITEMS,count=som_item_count(ram,id);
            const uint32_t arrow=som_overlay_color(pixel_format,200,205,220);
            for(unsigned r=0;r<3u;r++)          /* up arrow, 5 x 3, rows 204..206 */
                som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+60-(int)r)*sx,(204u+r)*sy,
                                 (1u+2u*r)*sx,sy,arrow);
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+56)*sx,205u*sy,sx,sy,arrow);
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+64)*sx,205u*sy,sx,sy,arrow);
            char text[8];snprintf(text,sizeof(text),"%s%u",som_quick_short[id],count);
            som_tiny_label(overlay_frame,width,height,pitch,pixel_format,text,x+66,203,3u,
                           count?som_overlay_color(pixel_format,255,150,190):label);
            char letter=0;
            const int ammo=som_quick_ammo(who,cls,&letter);
            if(ammo>=0){
                for(unsigned r=0;r<3u;r++)      /* down arrow, rows 209..211 */
                    som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+58+(int)r)*sx,(209u+r)*sy,
                                     (5u-2u*r)*sx,sy,arrow);
                snprintf(text,sizeof(text),"%c%d",letter,ammo);
                som_tiny_label(overlay_frame,width,height,pitch,pixel_format,text,x+66,208,3u,
                               ammo?som_overlay_color(pixel_format,190,215,240):som_overlay_color(pixel_format,240,92,82));
            }
        }
        for(unsigned p=0;p<SOM_AP_MAX;p++)
            som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)(x+56+(int)p*4)*sx,215u*sy,
                             3u*sx,3u*sy,p<ap?som_overlay_color(pixel_format,255,210,90):
                                                    som_overlay_color(pixel_format,65,68,82));
    }
}
/* The highlighted class's weapons, as the ring menu draws them: the icon
 * table D8:FDE2 holds (icon, palette) for the 72 weapons. */
static void som_class_icons(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    const unsigned cls=som_disc_cursor_class(&disciplines);
    if(cls>=SOM_DISCIPLINE_COUNT||som_disc_caster(cls))return;
    for(unsigned slot=0;slot<2u;slot++){
        const unsigned type=som_disc_weapons[cls][slot],grade=som_class_arms[cls][slot].grade;
        if(type>=8u||grade>8u)continue;
        const uint8_t *entry=som_rom_at(0xD8FDE2u+2u*(type*9u+grade),2u);
        const uint8_t *art=entry?som_rom_at(0xD28400u+SOM_ICON_BYTES*entry[0],SOM_ICON_BYTES):NULL;
        uint8_t icon[256];
        if(!art)continue;
        som_icon_decode(art,icon);
        som_icon_draw(pixels,width,height,pitch,pixel_format,icon,78,108+(int)slot*20,0u);
    }
}
/* A saber on hero `who` (hits left +0x19D, spells-non-damage.md 5): the game
 * reloads that hero's five weapon colours, sprite palette 0 colours
 * 1+5*who .. 5+5*who in the CGRAM buffer 7E:0700 (measured: Flame Saber
 * changes +0x069 0x18 -> 0x24 and 7E:0702-070B; the girl's and the sprite's
 * slots follow the same layout, not yet measured). NULL: no saber. */
static const uint8_t *som_saber_colours(const uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS||!ram[0xE000u+0x200u*who+0x19Du])return NULL;
    return ram+0x0702u+10u*who;
}
/* Bushido torso armour (src/som_armour.h): the hero's own sprite pieces are
 * composed from OAM and VRAM and the torso is found per frame by palette
 * index and body band. What each index looks like on screen is learned from
 * the hero's own pixels this frame (the most common framebuffer colour per
 * index: Turbo's colour filter and the class tint sit between the WRAM
 * palette and the screen, so the palette cannot be compared directly). A
 * torso pixel that shows another colour is covered by scenery or another
 * sprite and is left alone. */
/* depth: the core's main-screen depth per pixel (retro_flxtr_main_depth),
 * NULL without the patched core: armour and headgear are drawn on the hero's
 * own layer, hidden where scenery in front of the hero's sprite priority is
 * (player, 2026-11-26: "should be on the same layer as player sprites"). */
/* One hero's armour, headgear and robe on his composed picture img (palette
 * indices, top-left at screen x0, y0): from his game sprites (OAM), or from
 * art the proxy draws for him (Ukemi). */
static void som_armour_hero(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format,const uint8_t *ram,const uint8_t *oam,const uint8_t *vram,
                            const uint8_t *depth,unsigned depth_pitch,unsigned who,
                            uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX],int x0,int y0){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u,bpp=format==1?4u:2u;
    const SomClassLook look=som_class_look(som_disc_member_class(&disciplines,who));
    const SomOutfit *outfit=&som_outfits[look.torso<SOM_OUTFITS?look.torso:SOM_OUTFIT_NONE];
    const unsigned layer=som_owner_sprite_depth(oam,who);
    static uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER];
    const SomArmourGeometry *geom=som_armour_geometry(img,who);
    if(!geom)return;
    const int from=look.torso&&geom->count?geom->from:0;
    do{
        {   /* FLXTR_SOM_ARMOUR_DUMP=1: print the composed hero's palette indices once a second */
            static int dump=-1;
            if(dump<0){const char *e=getenv("FLXTR_SOM_ARMOUR_DUMP");dump=e&&!strcmp(e,"1");}
            if(dump&&frame_number%60u==0u){
                fprintf(stderr,"[som-ai] ARMOUR DUMP hero %u facing %02X pose %04X\n",who,
                        ram[0xE000u+0x200u*who+0x10u],som_word(ram+0xE000u+0x200u*who+0x26u));
                for(int yy=0;yy<SOM_ARMOUR_BOX;yy++){
                    char line[SOM_ARMOUR_BOX+1];int any=0;
                    for(int xx=0;xx<SOM_ARMOUR_BOX;xx++){
                        const unsigned v=img[yy][xx];line[xx]=v?"0123456789ABCDEF"[v]:'.';any|=v!=0;
                    }
                    line[SOM_ARMOUR_BOX]=0;
                    if(any)fprintf(stderr,"[som-ai] ARMOUR %2d %s\n",yy,line);
                }
            }
        }
        const int cx=x0-8,cy=y0-8;
        const unsigned covered=som_armour_cover(oam,vram,who,cx,cy,cover);
#define SOM_IN_FRONT(x,y) ((depth&&depth[(size_t)(y)*depth_pitch+(size_t)(x)]>layer)||\
    (covered&&(x)-cx>=0&&(y)-cy>=0&&(x)-cx<SOM_ARMOUR_COVER&&(y)-cy<SOM_ARMOUR_COVER&&cover[(y)-cy][(x)-cx]))
        /* Geometry is cached; screen colour voting and depth stay live. */
        /* screen colour per index: up to four candidates, majority wins */
        uint32_t cand[16][4];uint16_t votes[16][4];
        memset(votes,0,sizeof(votes));
        for(int y=0;y<SOM_ARMOUR_BOX;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++){
            const unsigned c=img[y][x];
            const int ox=x0+x,oy=y0+y;
            if(!c||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
            uint32_t actual=0;memcpy(&actual,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
            unsigned k=0;
            while(k<4u&&votes[c][k]&&cand[c][k]!=actual)k++;
            if(k<4u){cand[c][k]=actual;votes[c][k]++;}
        }
        uint32_t screen[16];uint8_t known[16];
        for(unsigned c=0;c<16u;c++){
            unsigned best=0;known[c]=0;
            for(unsigned k=1;k<4u;k++)if(votes[c][k]>votes[c][best])best=k;
            if(votes[c][best]>=2u){screen[c]=cand[c][best];known[c]=1;}
        }
        if(look.torso&&geom->count)
        for(int y=from;y<geom->to;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++){
            if(!geom->mask[y][x])continue;
            const int ox=x0+x,oy=y0+y;
            if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
            const unsigned c=img[y][x];
            uint32_t actual=0;memcpy(&actual,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
            if(!known[c]||actual!=screen[c]||SOM_IN_FRONT(ox,oy))continue;  /* covered: leave it */
            const uint8_t *col=geom->mask[y][x]==2u?outfit->layer[SOM_SLOT_TORSO].rgb[(y-from)&1]:   /* sode: banded */
                som_armour_colour(outfit,SOM_SLOT_TORSO,who,c,y-from);
            som_overlay_fill(pixels,pitch,format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,
                             som_overlay_color(format,col[0],col[1],col[2]));
        }
        /* The boy's bandana repainted, and the sash: palette work on his own
         * pixels, so every pose the game draws carries them. */
        SomMonkHead mh;
        if(who==0u&&look.bald&&known[1]&&(known[5]||known[6]||known[7])&&
           som_monk_head(img,ram[0xE000u+0x200u*who+0x10u],&mh)){
            /* the shaved head: drawn art in his own skin shades; the hair it
             * does not cover is cut away (filled with the ground beside the
             * sprite). Decided on the untouched frame, then painted. */
            /* a skin shade this frame does not show borrows its neighbour */
            if(!known[6])screen[6]=known[7]?screen[7]:screen[5];
            if(!known[7])screen[7]=screen[6];
            if(!known[5])screen[5]=screen[6];
            static uint32_t put[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX+16];
            static uint8_t has[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX+16];
            memset(has,0,sizeof(has));
            const int bx=mh.x<0?mh.x:0;              /* art may start left of the box */
            const int top=geom->top;
            const int last=mh.y+mh.h;                /* rows top..last-1 are the head */
            for(int y=top;y<last&&y<SOM_ARMOUR_BOX;y++){
                if(y<0)continue;
                for(int x=bx;x<SOM_ARMOUR_BOX&&x-bx<SOM_ARMOUR_BOX+16;x++){
                    const unsigned c=x>=0?img[y][x]:0u;
                    const char k=som_monk_head_at(&mh,x-mh.x,y-mh.y,frame_number);
                    const int ox=x0+x,oy=y0+y;
                    if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
                    uint32_t actual=0;memcpy(&actual,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
                    if(SOM_IN_FRONT(ox,oy))continue;
                    if(c&&(!known[c]||actual!=screen[c]))continue;      /* covered: leave it */
                    uint32_t v;int cut=0;
                    switch(k){
                    case 'o':v=screen[1];break;
                    case 'H':case 'L':v=screen[7];break;   /* the face's own light, mid, dark */
                    case 'M':v=screen[6];break;
                    case 'D':v=screen[5];break;
                    case 'W':case 'T':v=som_overlay_color(format,250,250,244);break;
                    case 'w':v=som_overlay_color(format,190,192,198);break;
                    case 'R':v=som_overlay_color(format,214,34,42);break;
                    case '_':
                        if((c>=2u&&c<=4u)||(c>=8u&&c<=10u))v=screen[6];
                        else continue;
                        break;
                    default:                         /* '.' or outside the art: cut the game's pixel */
                        if(!c)continue;
                        cut=1;v=0;break;
                    }
                    if(k=='H'&&format==1){            /* the scalp's shine: light skin half way to white */
                        const uint32_t m=v;
                        v=(m&0xFF000000u)|(((m>>16&255u)+255u)/2u<<16)|(((m>>8&255u)+255u)/2u<<8)|(((m&255u)+255u)/2u);
                    }
                    if(cut){                          /* the nearest ground in the row, outside sprite and art */
                        int gx=-1;
                        for(int d=1;d<SOM_ARMOUR_BOX&&gx<0;d++)for(int sgn=-1;sgn<=1&&gx<0;sgn+=2){
                            const int xx=x+sgn*d;
                            if(xx>=0&&xx<SOM_ARMOUR_BOX&&img[y][xx])continue;
                            const char kk=som_monk_head_at(&mh,xx-mh.x,y-mh.y,frame_number);
                            if(kk!=' '&&kk!='.')continue;
                            if(x0+xx<0||x0+xx>=(int)(width/sx))continue;
                            gx=x0+xx;
                        }
                        if(gx<0)continue;
                        memcpy(&v,pixels+(size_t)oy*sy*pitch+(size_t)gx*sx*bpp,bpp);
                    }
                    put[y][x-bx]=v;has[y][x-bx]=1;
                }
            }
            for(int y=0;y<SOM_ARMOUR_BOX;y++)for(int i=0;i<SOM_ARMOUR_BOX+16;i++){
                if(!has[y][i])continue;
                const int ox=x0+i+bx,oy=y0+y;
                for(unsigned yy=0;yy<sy;yy++)for(unsigned xx=0;xx<sx;xx++)
                    memcpy(pixels+((size_t)oy*sy+yy)*pitch+((size_t)ox*sx+xx)*bpp,&put[y][i],bpp);
            }
        }
        if(who==0u&&(look.band||look.sash)){
            const int top=geom->top;
            const int ta=geom->from,tz=geom->to;
            const int torso=look.sash&&geom->torso_valid;
            const unsigned facing=ram[0xE000u+0x200u*who+0x10u];
            /* the Monk's robe: saffron cloth (the shirt's own light, mid and dark),
             * a maroon kasaya over one shoulder between gold hems, a dark sash belt */
            static const uint8_t robe[3][3]={{255,184,60},{232,136,32},{170,84,22}};
            static const uint8_t kasaya[3][3]={{156,34,44},{124,24,36},{86,14,26}};
            static const uint8_t hem[3]={236,196,72},belt[2][3]={{112,60,30},{70,36,18}};
            static const uint8_t plate[4][3]={{0,0,0},{168,176,190},{232,238,246},{84,88,104}};
            int bl=SOM_ARMOUR_BOX,br=-1;                 /* the bandana's columns this frame */
            if(look.band==SOM_BAND_HAGANE&&top>=0)
                for(int y=top;y<top+SOM_BAND_ROWS&&y<SOM_ARMOUR_BOX;y++)
                    for(int x=0;x<SOM_ARMOUR_BOX;x++)
                        if(img[y][x]>=8u&&img[y][x]<=10u){if(x<bl)bl=x;if(x>br)br=x;}
            for(int y=top<0?SOM_ARMOUR_BOX:top;y<SOM_ARMOUR_BOX;y++){
                const int l=geom->solid_left[y]<0?SOM_ARMOUR_BOX:geom->solid_left[y];
                const int r=geom->solid_right[y];
                for(int x=0;x<SOM_ARMOUR_BOX;x++){
                    const unsigned c=img[y][x];
                    if(c<2u)continue;
                    const uint8_t *col=NULL;
                    if(y<top+SOM_BAND_ROWS){
                        col=som_band_colour(look.band,c);
                        if(col&&look.band==SOM_BAND_HAGANE){
                            const int k=som_hagane_plate_at(x,bl,br,facing);
                            if(k)col=plate[k];
                        }
                    }
                    else if(torso&&y>=ta&&y<tz&&c!=15u&&(c<5u||c>7u)){
                        const int k=som_sash_at(x,y-ta,l,r,facing);
                        if(k==2)col=hem;
                        else if(k==1)col=kasaya[c==8u?0:c==9u?1:2];
                        else if(c>=8u&&c<=10u)col=robe[c-8u];
                        else if(c==11u||c==12u)col=belt[c-11u];
                    }
                    else if(torso&&y>=tz&&c>=10u&&c<=12u)col=robe[c==10u?1:2];   /* trousers: the robe's shade */
                    if(!col)continue;
                    const int ox=x0+x,oy=y0+y;
                    if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy))continue;
                    uint32_t actual=0;memcpy(&actual,pixels+(size_t)oy*sy*pitch+(size_t)ox*sx*bpp,bpp);
                    if(!known[c]||actual!=screen[c]||SOM_IN_FRONT(ox,oy))continue;
                    som_overlay_fill(pixels,pitch,format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,
                                     som_overlay_color(format,col[0],col[1],col[2]));
                }
            }
        }
        /* The Necromancer's long robe (player, 2026-11-27: "robes could
         * potentially be made by sprites"): below the torso the gaps between
         * the legs are filled with robe cloth down to the ankles, so the dark
         * trousers and the cloth read as one garment in every pose. A fold
         * runs down the middle of each gap. */
        const int rz=geom->to;
        if(look.robe&&geom->torso_valid){
            const int bottom=geom->bottom;
            const uint32_t cloth=som_overlay_color(format,30,30,38),fold=som_overlay_color(format,58,58,70);
            for(int y=rz>2?rz-2:0;y<=bottom-2;y++){
                const int l=geom->left[y],r=geom->right[y];
                for(int x=l+1;l>=0&&x<r;){
                    if(img[y][x]){x++;continue;}
                    int e=x;while(e<r&&!img[y][e])e++;
                    if(e-x<=8)for(int k=x;k<e;k++){
                        const int ox=x0+k,oy=y0+y;
                        if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy)||SOM_IN_FRONT(ox,oy))continue;
                        som_overlay_fill(pixels,pitch,format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,
                                         k==(x+e-1)/2&&e-x>2?fold:cloth);
                    }
                    x=e;
                }
            }
        }
        {   /* FLXTR_SOM_LOOK_CROP=1: save the painted hero every 10 frames (look checks) */
            static int crop=-1;
            if(crop<0){const char *e=getenv("FLXTR_SOM_LOOK_CROP");crop=e&&!strcmp(e,"1");}
            char fn[96];FILE *f;
            if(crop&&frame_number%10u==0u&&
               snprintf(fn,sizeof fn,"/tmp/flxtr-look-%u-%05lu.ppm",who,(unsigned long)frame_number)>0&&
               (f=fopen(fn,"wb"))!=NULL){
                fprintf(f,"P6 56 56 255\n");
                for(int y=y0-4;y<y0+52;y++)for(int x=x0-4;x<x0+52;x++){
                    uint8_t rgb[3]={0,0,0};
                    if(x>=0&&y>=0&&x<(int)(width/sx)&&y<(int)(height/sy)){
                        uint32_t v=0;memcpy(&v,pixels+(size_t)y*sy*pitch+(size_t)x*sx*bpp,bpp);
                        if(format==1){rgb[0]=(uint8_t)(v>>16);rgb[1]=(uint8_t)(v>>8);rgb[2]=(uint8_t)v;}
                        else{rgb[0]=(uint8_t)((v>>11&31u)<<3);rgb[1]=(uint8_t)((v>>5&63u)<<2);rgb[2]=(uint8_t)((v&31u)<<3);}
                    }
                    fwrite(rgb,1,3,f);
                }
                fclose(f);
            }
        }
        /* An own-hair style's additions beside the hero (no sprite tile of his
         * there to carry them): painted in his live palette, under anything in
         * front of him, like the armour. */
        if(own_on[who]&&ram){
            const SomHairEdit *ed=&own_edit[who];
            const uint8_t *ho=ram+0xE000u+0x200u*who;
            const uint8_t *pal=ram+0xDE00u+(128u+((ho[0x8B]>>1)&7u)*16u)*2u;
            for(int y=0;y<SOM_EDIT_BOX;y++)for(int x=0;x<SOM_EDIT_BOX;x++){
                const uint8_t k=ed->px[y][x];
                if(k==0xFFu||!k||own_done[who][y][x])continue;
                const int ox=ed->x0+x,oy=ed->y0+y;
                if(ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy)||SOM_IN_FRONT(ox,oy))continue;
                const unsigned c=pal[2u*k]|(unsigned)pal[2u*k+1u]<<8;
                som_overlay_fill(pixels,pitch,format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,
                                 som_overlay_color(format,(c&31u)<<3,((c>>5)&31u)<<3,((c>>10)&31u)<<3));
            }
        }
        /* The class's headgear, on top of the head this frame. */
        int kx,ky;
        if(look.head>=0&&som_head_place(img,&kx,&ky)){
            const unsigned facing=ram[0xE000u+0x200u*who+0x10u];
            /* Hagane should sit within the hero's 16-pixel head, rather
             * than stretching past both sides like the larger hats. */
            const int hagane=look.head==SOM_HEAD_NINJA;
            const int head_w=hagane?16:SOM_HEAD_W,head_h=hagane?12:SOM_HEAD_H;
            if(hagane){kx+=(SOM_HEAD_W-head_w)/2;ky+=1;}
            for(int v=0;v<head_h;v++)for(int u=0;u<head_w;u++){
                const int art_u=u*SOM_HEAD_W/head_w,art_v=v*SOM_HEAD_H/head_h;
                const char k=som_head_at((unsigned)look.head,facing,art_u,art_v,frame_number);
                static const uint8_t glint[3]={255,250,226};
                const uint8_t *col=(k=='G'||k=='a')&&som_head_glint(art_u,frame_number)?glint:
                                   som_head_colour((unsigned)look.head,k);
                const int ox=x0+kx+u,oy=y0+ky+v;
                if(!col||ox<0||oy<0||ox>=(int)(width/sx)||oy>=(int)(height/sy)||SOM_IN_FRONT(ox,oy))continue;
                som_overlay_fill(pixels,pitch,format,(unsigned)ox*sx,(unsigned)oy*sy,sx,sy,
                                 som_overlay_color(format,col[0],col[1],col[2]));
            }
        }
        }while(0);
}
static void som_bushido_armour(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,int format,const uint8_t *ram,const uint8_t *oam,const uint8_t *vram,
                               const uint8_t *depth,unsigned depth_pitch){
    if(!pixels||!ram||!oam||!vram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu)return;
    for(unsigned who=0;who<3u;who++){
        if(sprite_atlas_visible&(1u<<who))continue;
        const SomClassLook look=som_class_look(som_disc_member_class(&disciplines,who));
        if((look.head<0&&!look.torso&&!look.robe&&!own_on[who]&&!(who==0u&&(look.band||look.sash)))||ram[0xE000u+0x200u*who]!=1u)continue;
        uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
        int x0,y0;
        if(!som_armour_compose(oam,vram,who,img,&x0,&y0))continue;
        som_armour_hero(pixels,width,height,pitch,format,ram,oam,vram,depth,depth_pitch,who,img,x0,y0);
    }
}
#undef SOM_IN_FRONT
/* This frame's lights in base screen px (som_light.h); 1 when the picture
 * needs the lighting pass. WRAM is a frame ahead of the picture, as for the
 * bolts and blasts, which these follow. */
static int som_light_gather(const uint8_t *ram,int menu){
    som_light_begin(&light_scene);
    for(unsigned who=0;who<3u;who++)stealth.exposure[who]=SOM_LIGHT_ONE;   /* seen unless measured */
    if(light_off<0)light_off=access(light_off_file,F_OK)==0;
    if(!light_maps_loaded)som_light_maps_load();
    const int field=ram&&ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&ram[0xE000]==1u;
    if(menu||!field){
        /* menus and map changes show the plain picture; fade back from it */
        light_scene.ambient=light_scene.target=SOM_LIGHT_ONE;
        return 0;
    }
    /* light_off only hides the lighting: the scene is still built, so the
     * stealth exposure (gameplay) is the same with and without it */
    light_scene.target=som_light_ambient_for(som_light_map_percent(&light_maps,som_bun_u16(ram+0xDCu)));
    int hx,hy;
    if(!som_hero_screen(&hx,&hy)){som_light_step(&light_scene);return 0;}
    const int ox=hx-(int)som_bun_u16(ram+0xE002u),oy=hy-(int)som_bun_u16(ram+0xE004u);
    const unsigned map=som_bun_u16(ram+0xDCu);
    const int dark=light_scene.target<SOM_LIGHT_ONE;
    if(stealth.snuffed&&stealth.snuff_map!=map)stealth.snuffed=0;   /* relit on a new map */
    int lantern[SOM_PARTY_MEMBERS]={-1,-1,-1};
    if(dark&&!stealth.snuffed){
        /* the heroes' lanterns: warm, a slow flicker, the player's widest;
         * the darkness classes shade theirs to stay hidden */
        const unsigned lead=som_pad1_member_in(ram);
        for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
            const uint8_t *o=ram+0xE000u+0x200u*who;
            if(o[0]!=1u||!som_word(o+0x182))continue;
            const int flicker=(int)((frame_number/5ul+who*7ul)*2654435761ul>>29)&3;
            const int shy=som_stealth_class(som_disc_member_class(&disciplines,who));
            lantern[who]=(int)light_scene.count;
            if(shy)som_light_add(&light_scene,ox+(int)som_bun_u16(o+2),oy+(int)som_bun_u16(o+4)-12,
                                 30+flicker,120,95,60);
            else som_light_add(&light_scene,ox+(int)som_bun_u16(o+2),oy+(int)som_bun_u16(o+4)-12,
                               (who==lead?64:46)+flicker,230,190,120);
        }
    }
    for(unsigned i=0;i<SOM_BOLTS;i++){                     /* bolts in their element's colour */
        const SomBolt *b=&mage_bolts[i];
        if(!b->active||b->kind==SOM_BOLT_STAR)continue;
        const uint8_t *c=som_bolt_rgb[b->element%SOM_BOLT_ELEMENTS][0];
        const unsigned long age=b->burst?frame_number-b->burst:0ul;
        const int radius=b->burst?(int)(52ul-age*3ul):(b->big?40:30);
        const unsigned k=dark?256u:150u;                  /* a glow by day, a light at night */
        som_light_add(&light_scene,ox+b->x,oy+b->y-10,radius,c[0]*k>>8,c[1]*k>>8,c[2]*k>>8);
    }
    for(unsigned i=0;i<SOM_BUN_BOOMS;i++){                 /* Kage Bunshin blasts */
        const SomBoom *b=&bunshin_booms[i];
        if(!b->start||b->smoke==1)continue;
        const unsigned long age=frame_number-b->start;
        if(age>=SOM_BUN_BOOM_FRAMES)continue;
        const unsigned heat=(unsigned)(SOM_BUN_BOOM_FRAMES-age);
        if(b->smoke==2)som_light_add(&light_scene,ox+b->x,oy+b->y-8,18,heat*8u,heat*5u,heat*2u);
        else som_light_add(&light_scene,ox+b->x,oy+b->y-8,24+(int)heat*2,heat*12u,heat*8u,heat*3u);
    }
    if(dark&&test_enabled&&on_turbo)som_world_lights(ram,ox,oy,map);   /* candles, lanterns, lit features */
    if(reaper_on){                                         /* the Reaper: violet, white when it strikes */
        const int flash=reaper_flash&&frame_number-reaper_flash<6ul;
        som_light_add(&light_scene,ox+reaper_x,oy+reaper_y-30,flash?96:40,
                      flash?320u:90u,flash?320u:40u,flash?320u:150u);
    }
    for(unsigned i=0;i<SOM_SHADE_MAX;i++){                 /* cast darkness */
        const SomShade *sh=&stealth.shade[i];
        if(sh->map!=map)continue;
        const unsigned w=som_shade_weight(sh,sh->x,sh->y,frame_number);
        if(w)som_light_shade(&light_scene,ox+sh->x,oy+sh->y-8,SOM_SHADE_RADIUS,SOM_SHADE_DEPTH*w>>8);
    }
    /* each hero's exposure: the map's light and every light but their own
     * lantern, dimmed by the pools (som_stealth.h reads it next frame) */
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1u)continue;
        const int px=ox+(int)som_bun_u16(o+2),py=oy+(int)som_bun_u16(o+4)-12;
        unsigned e=light_scene.target;
        for(unsigned i=0;i<light_scene.count;i++){
            const SomLight *l=&light_scene.light[i];
            if((int)i==lantern[who])continue;
            const int dx=px-l->x,dy=py-l->y,r2=l->radius*l->radius,d2=dx*dx+dy*dy;
            if(d2>=r2)continue;
            const unsigned f=(unsigned)(((r2-d2)*256)/r2),w=f*f>>8;
            e+=((l->r+l->g+l->b)/3u)*w>>8;
        }
        stealth.exposure[who]=som_shade_dim(e,som_shade_at(&stealth,map,(int)som_bun_u16(o+2),
                                                           (int)som_bun_u16(o+4),frame_number));
    }
    if(dark)
        for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){   /* a mage's orbs */
            const uint8_t *o=ram+0xE000u+0x200u*who;
            if(o[0]!=1u||!mage_orbs[who]||som_disc_member_class(&disciplines,who)!=3u)continue;
            const uint8_t *c=som_bolt_rgb[som_spell_element(som_caster_spell(3u,0u))%SOM_BOLT_ELEMENTS][0];
            som_light_add(&light_scene,ox+(int)som_bun_u16(o+2),oy+(int)som_bun_u16(o+4)-12,
                          20+6*(int)mage_orbs[who],c[0]/2u,c[1]/2u,c[2]/2u);
        }
    {const int pass=som_light_step(&light_scene);return light_off?0:pass;}
}
static void som_video_refresh_inner(const void *data,unsigned width,unsigned height,size_t pitch){
    if(!frontend_video)return;
    if(reset_sleep){frontend_video(data,width,height,pitch);return;}
    som_status_scroll++;                     /* the menu background drifts */
    /* The naming page after the creator: the chosen game head on the name
     * sprite (base 143, 16, eyes on its row 13). */
    {
        const int slot=on_turbo&&!sprite_creator.active?som_creator_slot(som_live_wram()):-1;
        const uint8_t *head=slot>=0?som_hero_head((unsigned)slot):NULL;
        if(head&&data&&data!=RETRO_HW_FRAME_BUFFER_VALID&&(width==256u||width==512u)&&
           (height==224u||height==448u)&&pixel_format>=0&&pixel_format<=2){
            const size_t row=(size_t)width*(pixel_format==1?4u:2u),size=row*height;
            if(size>overlay_frame_size){
                uint8_t *grown=realloc(overlay_frame,size);
                if(grown){overlay_frame=grown;overlay_frame_size=size;}
            }
            if(size<=overlay_frame_size&&pitch>=row){
                for(unsigned y=0;y<height;y++)memcpy(overlay_frame+(size_t)y*row,(const uint8_t*)data+(size_t)y*pitch,row);
                som_creator_draw_head(overlay_frame,width,height,row,pixel_format,head,(unsigned)slot,
                                      creator_skin[slot],creator_hair_colour[slot],143,16,1,
                                      backend_name_matte?backend_name_matte():NULL);
                som_frontend_video(overlay_frame,width,height,row);
                return;
            }
        }
    }
    if(sprite_creator.active&&(width==256u||width==512u)&&(height==224u||height==448u)&&
       pixel_format>=0&&pixel_format<=2){
        const size_t row=(size_t)width*(pixel_format==1?4u:2u),size=row*height;
        if(size>overlay_frame_size){
            uint8_t *grown=realloc(overlay_frame,size);
            if(grown){overlay_frame=grown;overlay_frame_size=size;}
        }
        if(size<=overlay_frame_size){
            const uint8_t *head=sprite_creator.hair>=SOM_OWN_STYLES?som_head_entry(&head_pack,sprite_creator.hair-SOM_OWN_STYLES):NULL;
            uint8_t *ram=som_live_wram();
            if(creator_debug&&som_creator_slot(ram)<0){
                /* in play: the hero's own sprite (VRAM + OAM), twice the size,
                 * eyes on the preview's eye spot, with the choices on it */
                som_creator_draw(&sprite_creator,overlay_frame,width,height,row,pixel_format,NULL,0,NULL,NULL);
                const unsigned who=creator_debug_who%SOM_PARTY_MEMBERS;
                static uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
                int x0,y0;
                const uint8_t *vram=backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=SOM_BUN_VRAM_SIZE?
                    (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM):NULL;
                if(ram&&vram&&som_armour_compose(ram+0x0800u,vram,who,img,&x0,&y0)){
                    const uint8_t *o=ram+0xE000u+0x200u*who;
                    const uint8_t *pal=ram+0xDE00u+(128u+((o[0x8B]>>1)&7u)*16u)*2u;
                    int ex=0,ey=0,n=0,top=-1;
                    for(int y=0;y<SOM_ARMOUR_BOX;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++){
                        if(img[y][x]&&top<0)top=y;
                        if(img[y][x]==15u&&(top<0||y<top+22)){ex+=x;ey+=y;n++;}
                    }
                    if(n){ex/=n;ey/=n;}else{ex=SOM_ARMOUR_BOX/2;ey=(top<0?0:top)+12;}
                    /* an own-hair style: the same edit as in play, on this picture */
                    if(sprite_creator.hair&&sprite_creator.hair<SOM_OWN_STYLES){
                        static SomHairEdit pe;int eye=own_eye[who];
                        if(som_hair_style_edit(sprite_creator.hair,who,(const uint8_t(*)[48])img,0,0,&eye,&pe)){
                            static uint8_t grown[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
                            memcpy(grown,img,sizeof(grown));
                            for(int y=0;y<SOM_ARMOUR_BOX;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++){
                                const uint8_t v=pe.px[y+SOM_EDIT_MARGIN][x+SOM_EDIT_MARGIN];
                                if(v!=0xFFu)grown[y][x]=v;
                            }
                            memcpy(img,grown,sizeof(grown));
                        }
                    }
                    const unsigned c=sprite_creator.hair_colour,skin=sprite_creator.skin;
                    for(int y=0;y<SOM_ARMOUR_BOX;y++)for(int x=0;x<SOM_ARMOUR_BOX;x++){
                        const unsigned k=img[y][x];
                        if(!k||(head&&k>=2u&&k<=4u))continue;      /* a game head replaces his hair */
                        unsigned r,g,b;
                        if(k>=2u&&k<=4u&&c&&c<SOM_HAIR_COLOURS){r=som_hair_ramps[c][k-2u][0];g=som_hair_ramps[c][k-2u][1];b=som_hair_ramps[c][k-2u][2];}
                        else{
                            unsigned v=pal[2u*k]|(unsigned)pal[2u*k+1u]<<8;
                            if(k>=5u&&k<=7u&&skin&&skin<SOM_CREATOR_SKINS&&som_creator_skins[skin][k-5u]!=0xFFFFu)
                                v=som_creator_skins[skin][k-5u];
                            r=(v&31u)<<3;g=((v>>5)&31u)<<3;b=((v>>10)&31u)<<3;
                        }
                        const int px=38+2*(x-ex+8),py=67+2*(y-ey+12);
                        if(px<14||py<40||px>96||py>176)continue;
                        const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
                        som_overlay_fill(overlay_frame,row,pixel_format,(unsigned)px*sx,(unsigned)py*sy,2u*sx,2u*sy,
                                         som_overlay_color(pixel_format,r,g,b));
                    }
                }
                som_creator_draw_head(overlay_frame,width,height,row,pixel_format,head,who,
                                      sprite_creator.skin,sprite_creator.hair_colour,38,67,2,NULL);
            }else
            som_creator_draw(&sprite_creator,overlay_frame,width,height,row,pixel_format,
                             data!=RETRO_HW_FRAME_BUFFER_VALID&&pitch>=row?data:NULL,pitch,
                             backend_name_matte?backend_name_matte():NULL,head);
            som_frontend_video(overlay_frame,width,height,row);
            return;
        }
    }
    SOM_PROF_BEGIN();
    /* NULL repeats the previous (already decorated) frame; (void*)-1 is a
     * hardware-rendered frame that has no CPU pixels to draw on. */
    const int menu=som_manual_disciplines||
        (ring_ai_enabled&&(gambits.open||disciplines.open));
    const uint8_t *hud_ram=backend_retro_get_memory_data&&
        backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE?
        (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
    const int party_hud_layer=game_loaded&&on_turbo&&hud_ram&&data&&
        hud_ram[0xE4]==1u&&hud_ram[0xE6]==0x0Fu&&
        (width==SOM_CAM_W||width==2u*SOM_CAM_W)&&
        (height==SOM_CAM_H||height==2u*SOM_CAM_H);
    /* Class title next to the HUD portrait, under the HP numbers. Around the
     * hero, field mode only (som_hero_screen): combo counter, shadow clones,
     * explosions and dodge after-images. */
    if(game_loaded&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        som_hud_lift((uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),menu);
    /* Keep the output callback active for the relocated party HUD layer. */
    const char *class_title=party_hud_layer?"":NULL;
    char combo_text[24];som_combo_text_at(&combo,som_combo_effective_level(),combo_text);
    if(menu)combo_text[0]=0;
    const int clones=!menu&&(som_bun_alive(&bunshin)||som_bunshin_booming()||som_bolts_active(mage_bolts)||som_orbs_shown()||
                             som_kawarimi_visible()||frame_number<=trail_until);
    int hero_x=-1,hero_y=-1;
    const int hero_drawn=(combo_text[0]||clones)&&som_hero_screen(&hero_x,&hero_y);
    /* WRAM is one frame ahead of this picture: draw the blade picked last time. */
    static SomMaskDraw weapon_drawn[SOM_PARTY_MEMBERS];
    memcpy(weapon_drawn,weapon_masked,sizeof(weapon_drawn));
    const int blades=weapon_drawn[0].draw.active||weapon_drawn[1].draw.active||weapon_drawn[2].draw.active;
    if(backend_retro_get_memory_data)
        som_weapon_mask_pick((const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    const int worker=(som_psi_fx_active()||som_nimbus_any()||npc_work.active||flykick.active||blades||ukemi_draw.active||companion.draw.active||reaper_on||
                      (fuma.active&&frame_number>=fuma.start))&&!menu;
    int general_x=-1,general_y=-1;unsigned general_shown=0;
    char general_text[40]={0};
    if(!menu&&general_count&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        for(unsigned i=0;i<general_count;i++)
            if(som_general_label_at((const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),
                                    i,&general_x,&general_y)){
                som_gen_label(&generals[i],general_text,sizeof(general_text));
                general_shown=i;
                break;
            }
    int lock_x=-1,lock_y=-1,lock2_x=-1,lock2_y=-1;
    unsigned long lock_age=0,lock2_age=0;
    int mark_x[3]={-1,-1,-1},mark_y[3]={-1,-1,-1},marks_shown=0;
    int warn_x[3]={-1,-1,-1},warn_y[3]={-1,-1,-1};
    if(!menu){
        marks_shown=som_psi_marks(mark_x,mark_y);
        marks_shown+=som_icpt_marks(warn_x,warn_y);
        (void)som_lock_marker(&lock_x,&lock_y);
        lock_age=frame_number-lock_visual_start;
        som_lock_swap(0);(void)som_lock_marker(&lock2_x,&lock2_y);
        lock2_age=frame_number-lock_visual_start;som_lock_swap(0);
    }
    const int draw_classes=som_manual_disciplines&&
        (height==224u||height==448u)&&(width==256u||width==512u);
    const uint8_t *ring_owner_ram=som_live_wram();
    som_hero_pal_update(ring_owner_ram);
    const uint8_t *cam_ram=NULL,*cam_vram=NULL;
    static uint8_t cam_mask[SOM_CAM_W*SOM_CAM_H];
    static uint32_t cam_copy[SOM_CAM_W*SOM_CAM_H];
    static SomCamPixel cam_text[SOM_CAM_W*SOM_CAM_H];
    static unsigned cam_mask_map;
    static int cam_mask_valid;
    unsigned cam_texts=0;
    const unsigned cam_bytes=pixel_format==1?4u:2u;
    if(camera_off<0)camera_off=access(camera_off_file,F_OK)==0;
    const unsigned native_scale=(width==SOM_CAM_W&&height==SOM_CAM_H)?1u:
        (width==2u*SOM_CAM_W&&height==2u*SOM_CAM_H)?2u:0u;
    if(game_loaded&&on_turbo&&ring_owner_ram&&data&&native_scale){
        cam_ram=ring_owner_ram;
        cam_vram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
        const unsigned cam_lead=som_pad1_member_in(cam_ram);
        const uint8_t *cam_target=som_combo_locked_enemy(cam_ram,cam_lead);
        const int cam_slot=cam_target?(int)((cam_target-(cam_ram+0xE600u))/0x200):-1;
        const int shot=som_cam_frame_target(&camera,cam_ram,cam_lead,
                                     menu||portals.count!=0,
                                     !camera_govern.off&&!render_budget.tier,cam_slot);
        if(!camera_native){   /* the time since the last frame belongs to how that one was drawn */
            static int was_hd;
            static float was_ms;
            struct timespec t;
            clock_gettime(CLOCK_MONOTONIC,&t);
            const float ms=(float)(t.tv_sec%1000)*1000.0f+(float)(t.tv_nsec/10000)/100.0f;
            if(som_cam_govern(&camera_govern,was_hd,ms-was_ms))
                fprintf(stderr,"[som-ai] CAMERA hd off: %d -> %d ms/100 per frame\n",
                        (int)(camera_govern.base*100.0f),(int)(camera_govern.hd*100.0f));
            was_ms=ms;was_hd=camera.hd;
            if(camera_govern.hd_n==300u&&camera.hd&&!camera_govern.off){
                camera_govern.hd_n++;
                fprintf(stderr,"[som-ai] CAMERA hd fine: %d -> %d ms/100 per frame\n",
                        (int)(camera_govern.base*100.0f),(int)(camera_govern.hd*100.0f));
            }
        }
        if(shot!=camera_shot){
            camera_shot=shot;
            fprintf(stderr,"[som-ai] CAMERA %s\n",som_shot_names[shot]);
        }
        if(!(cam_ram[0xD0]&0x80u))camera.window=0;
    }else if(data)som_cam_reset(&camera);         /* NULL = the last picture again */
    /* Keep the 5:4 world viewport at neutral zoom as well as during director
     * shots. This transform is independent of camera_off and menu state. */
    int cam_on=game_loaded&&on_turbo&&data&&native_scale!=0u;
    /* Dialogue and native menu text are extracted even without a camera shot:
     * yes/no, shop and money prompts use the same native text path. */
    const int cam_look=cam_vram!=NULL;
    const int hud_mask_reuse=game_loaded&&on_turbo&&hud_ram&&data&&native_scale&&
        som_cam_hud_mask_reusable(cam_mask_valid,cam_mask_map,
                                  som_bun_u16(hud_ram+0xDCu),hud_ram[0xD0]!=0u);
    /* Thrown boomerangs with a look: the last frame's spots are what this
     * picture shows; the shadow holds the next one. */
    static SomThrowSkin skins[9];
    static unsigned skin_count;
    SomThrowSkin skins_now[9];
    const unsigned skins_shown=skin_count;
    memcpy(skins_now,skins,sizeof(skins_now));
    skin_count=0;
    if(ring_owner_ram&&on_turbo&&test_enabled&&ring_owner_ram[0xE4]==1&&ring_owner_ram[0xE6]==0x0F){
        uint8_t look[3],holding[3];
        const uint8_t *live=som_live_wram();
        for(unsigned who=0;who<3u;who++){
            const unsigned cls=som_disc_member_class(&disciplines,who);
            look[who]=cls==SOM_DISC_NINJUTSU?(gear_throw[cls]==1u?SOM_SKIN_FUMA:SOM_SKIN_STAR):
                      cls==SOM_DISC_HUNTER?SOM_SKIN_CROSS:SOM_SKIN_NONE;
            /* player, 2026-11-27: "make ninja hold a shuriken not a chakram" */
            holding[who]=(uint8_t)(cls==SOM_DISC_NINJUTSU&&live&&live[0xE000u+0x200u*who]==1u&&
                                   live[0xE000u+0x200u*who+0x1E4u]==6u);
        }
        if(look[0]||look[1]||look[2])
            skin_count=som_throw_skins_held((uint8_t*)som_live_wram(),look,holding,skins);
    }
    const int classes_icon=!menu&&on_turbo&&som_ring_on_classes(ring_owner_ram)&&
        ring_owner_ram[0x1808]==som_pad1_member_in(ring_owner_ram);
    const int lit=game_loaded&&on_turbo&&test_enabled&&data&&native_scale&&ring_owner_ram&&
        som_light_gather(ring_owner_ram,menu);
    if((!overlay.frames_left&&!menu&&!hero_drawn&&!class_title&&!worker&&!general_text[0]&&lock_x<0&&lock2_x<0&&!marks_shown&&
        !classes_icon&&!cam_look&&!hud_mask_reuse&&!skins_shown&&!lit)||(!data&&!draw_classes)||data==RETRO_HW_FRAME_BUFFER_VALID||
       (pixel_format!=0&&pixel_format!=1&&pixel_format!=2)){
        som_frontend_video(data,width,height,pitch);
        return;
    }
    /* Status uses 512 horizontal pixels even when the underlying ring is
     * 256 pixels wide. Render its background at that resolution directly. */
    const unsigned source_width=width;
    if(draw_classes)width=512u;
    const size_t row=(size_t)width*(pixel_format==1?4u:2u);
    if(!draw_classes&&row>pitch){som_frontend_video(data,width,height,pitch);return;}
    const size_t size=(size_t)height*row;
    if(size>overlay_frame_size){
        uint8_t *grown=realloc(overlay_frame,size);
        if(!grown){som_frontend_video(data,source_width,height,pitch);return;}
        overlay_frame=grown;overlay_frame_size=size;
    }
    if(draw_classes){
        if(jukebox.open||perk_menu.open||gear_menu.open||act_ai)
            som_act_pages_draw(overlay_frame,width,height,row);
        else if(class_guide_open)som_class_guide_draw(overlay_frame,width,height,row);
        else{
            som_disc_draw(overlay_frame,width,height,row,pixel_format,&disciplines,&classes_background);
            som_class_icons(overlay_frame,width,height,row);
        }
        som_frontend_video(overlay_frame,width,height,row);
        return;
    }
    /* Copy only the visible pixels from the core's padded scanlines. */
    SOM_PROF_MARK(0);
    if(row==pitch)memcpy(overlay_frame,data,size);
    else for(unsigned y=0;y<height;y++)
        memcpy(overlay_frame+(size_t)y*row,(const uint8_t*)data+(size_t)y*pitch,row);
    const size_t data_pitch=pitch;
    pitch=row;
    if(party_hud_layer)
        som_hud_capture_portraits(hud_ram,overlay_frame,width,height,pitch,cam_bytes);
    /* The backend provides an already composited frame. Never invent world
     * pixels behind its native UI. Until a clean world layer is exported,
     * retain the original frame whenever a native HUD/window is present. */
    if(cam_look){
        cam_texts=som_cam_save(&camera,cam_ram,cam_vram,oam_shown_valid?oam_shown:cam_ram+0x0800u,overlay_frame,
                               pitch,cam_bytes,native_scale,cam_mask,cam_text,SOM_CAM_W*SOM_CAM_H);
        cam_mask_map=som_bun_u16(cam_ram+0xDCu);
        cam_mask_valid=1;
    }else if(hud_mask_reuse){
        /* Keep invalidating the native HUD across camera-off/menu states and
         * transient VRAM gaps. The earlier fast path skipped this cached-mask
         * case, which caused the original HUD to flash back for a frame. */
        cam_texts=0;
    }else if(hud_ram&&cam_mask_valid&&cam_mask_map!=som_bun_u16(hud_ram+0xDCu))
        cam_mask_valid=0;
    /* The camera director (talk, fight, whacked, idle shots) zooms with the
     * text lifted off and put back unscaled. 9dd8989 turned the zoom off
     * whenever any text was saved, which the field HUD always is: the
     * camera chose its shots but never showed them (player, 2026-11-27:
     * "we had an AI camera director which zoomed in"). The rub takes the
     * texture beside each letter since 275cd3d, so no HUD reflections. */
    /* The baseline aspect transform does not depend on a camera-tracking OAM
     * snapshot; the director can still use WRAM actor positions when present. */
    /* Erase native HUD glyphs/icons from their old positions even at 1x.
     * The saved native textbox pixels are restored last; bottom HUD pixels
     * are intentionally excluded by som_cam_save(). */
    if(cam_look||hud_mask_reuse){
        if(native_scale==2u)som_cam_rub_hd(cam_mask,overlay_frame,pitch,cam_bytes);
        else som_cam_rub(cam_mask,overlay_frame,pitch,cam_bytes);
    }
    SOM_PROF_MARK(1);
    unsigned depth_pitch=0;
    const uint8_t *main_depth=backend_main_depth?backend_main_depth(&depth_pitch):NULL;
    int mask_effects=0;
    /* The untouched frame the depth mask compares with: the core's own frame
     * when the copy has not been changed yet (no camera text rub), so the
     * full-frame copy is only made while zoomed (perf, 2026-11-27). */
    const uint8_t *mask_base=NULL;size_t mask_base_row=pitch;
    if(main_depth&&depth_pitch>=width&&!cam_on){mask_effects=1;mask_base=(const uint8_t*)data;mask_base_row=data_pitch;}
    else if(main_depth&&depth_pitch>=width&&size<=effect_base_size)
        mask_effects=1;
    else if(main_depth&&depth_pitch>=width){
        uint8_t *grown=realloc(effect_base,size);
        if(grown){effect_base=grown;effect_base_size=size;mask_effects=1;}
    }
    if(mask_effects&&!mask_base){memcpy(effect_base,overlay_frame,size);mask_base=effect_base;}
    SOM_PROF_MARK(2);
    if(width==256u)for(unsigned i=0;i<skins_shown;i++){
        if(skins_now[i].kind==SOM_SKIN_STAR||skins_now[i].kind==SOM_SKIN_FUMA){
            const uint8_t *art=som_rom_at(0xD28400u+SOM_ICON_BYTES*0x7Bu,SOM_ICON_BYTES);
            uint8_t icon[256];
            if(!art)continue;
            som_icon_decode(art,icon);
            /* player, 2026-11-27: "fuma shuriken should be size of normal
             * shuriken and shuriken should be very small"; held: still */
            const unsigned turn=skins_now[i].held?0u:(unsigned)(frame_number/2ul)&3u;
            if(skins_now[i].small)
                som_icon_draw_small(overlay_frame,width,height,pitch,pixel_format,icon,
                                    skins_now[i].x-4,skins_now[i].y-4,turn);
            else som_icon_draw(overlay_frame,width,height,pitch,pixel_format,icon,
                               skins_now[i].x-8,skins_now[i].y-8,turn);
        }else som_cross_draw(overlay_frame,width,height,pitch,pixel_format,
                             skins_now[i].x,skins_now[i].y,(unsigned)(frame_number/4ul));
    }
    if(!menu&&on_turbo&&test_enabled&&ring_owner_ram&&oam_shown_valid&&
       backend_retro_get_memory_data&&backend_retro_get_memory_size&&
       backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=SOM_BUN_VRAM_SIZE){
        SOM_PROF_MARK(3);
        som_bushido_armour(overlay_frame,width,height,pitch,pixel_format,ring_owner_ram,oam_shown,
            (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM),
            main_depth&&depth_pitch>=SOM_CAM_W?main_depth:NULL,depth_pitch);
    }
    SOM_PROF_MARK(4);
    if(overlay.speech_bubble&&!hero_drawn)som_hero_screen(&hero_x,&hero_y);
    if(worker){
        size_t ram_size=0;
        const uint8_t *ram=som_npc_ram(&ram_size);
        if(ram&&ram_size==SOM_WRAM_SIZE){
            if(som_psi_fx_active())som_psi_fx_draw(ram,overlay_frame,width,height,pitch,pixel_format);
            for(unsigned rider=0;rider<3u;rider++)if(som_nimbus_party[rider].active){
                const uint8_t *o=ram+0xE000u+0x200u*rider;
                const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
                const int cx=(int16_t)(som_word(o+2)-som_word(ram+cam));
                const int cy=(int16_t)(som_word(o+4)-som_word(ram+cam+2u))-o[0x45]+3;
                const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
                for(int dy=-3;dy<=5;dy++)for(int dx=-18;dx<=18;dx++){
                    const int a=dx*dx+dy*dy*9;
                    const int b=(dx+9)*(dx+9)+(dy+3)*(dy+3)*5;
                    const int d=(dx-8)*(dx-8)+(dy+2)*(dy+2)*5;
                    if(a>260&&b>49&&d>64)continue;
                    const int x=cx+dx,y=cy+dy;
                    if(x<0||y<0||x>=(int)(width/sx)||y>=(int)(height/sy))continue;
                    const uint32_t ink=dy>=3?som_overlay_color(pixel_format,184,115,39):dy>=1?som_overlay_color(pixel_format,244,180,61):som_overlay_color(pixel_format,255,237,145);
                    som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)x*sx,(unsigned)y*sy,sx,sy,ink);
                }
            }
            if(npc_work.active)
                som_npc_work_draw(&npc_work,ram,frame_number,overlay_frame,width,height,pitch,
                                  pixel_format);
            if(flykick.active)
                som_npc_work_draw(&flykick,ram,frame_number,overlay_frame,width,height,pitch,
                                  pixel_format);
            const uint8_t *cover_vram=backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=SOM_BUN_VRAM_SIZE?
                (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM):NULL;
            for(unsigned who=0;blades&&who<SOM_PARTY_MEMBERS;who++)
                if(weapon_drawn[who].draw.active){
                    /* the heroes and monsters drawn over this hero cover his blade too */
                    static uint8_t cover[SOM_ARMOUR_COVER][SOM_ARMOUR_COVER];
                    const uint8_t *o=ram+0xE000u+0x200u*who;
                    const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
                    const int cx=(int16_t)(som_bun_u16(o+2)-som_bun_u16(ram+cam))-SOM_ARMOUR_COVER/2;
                    const int cy=(int16_t)(som_bun_u16(o+4)-som_bun_u16(ram+cam+2u))-SOM_ARMOUR_COVER*3/4;
                    const int has=oam_shown_valid&&cover_vram&&
                        som_armour_cover(oam_shown,cover_vram,who,cx,cy,cover)!=0u;
                    som_weapon_mask_draw(&weapon_drawn[who].draw,ram,overlay_frame,width,height,
                                         pitch,pixel_format,weapon_drawn[who].dx,weapon_drawn[who].dy,
                                         som_saber_colours(ram,who),has?&cover[0][0]:NULL,cx,cy,
                                         SOM_ARMOUR_COVER);
                }
            if(ukemi_draw.active&&
               som_npc_work_draw(&ukemi_draw,ram,frame_number,overlay_frame,width,height,pitch,
                                 pixel_format)&&
               oam_shown_valid&&backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)>=SOM_BUN_VRAM_SIZE){
                /* the tumble is our art, not the game's sprite: dress it too
                 * (player, 2026-11-27: "ukemi has no armor sprites") */
                const unsigned who=ukemi_draw.slot<SOM_PARTY_MEMBERS?ukemi_draw.slot:0u;
                uint8_t img[SOM_ARMOUR_BOX][SOM_ARMOUR_BOX];
                int ux0,uy0;
                if(som_npc_work_compose(&ukemi_draw,ram,frame_number,&img[0][0],SOM_ARMOUR_BOX,&ux0,&uy0))
                    som_armour_hero(overlay_frame,width,height,pitch,pixel_format,ram,oam_shown,
                        (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM),
                        main_depth&&depth_pitch>=SOM_CAM_W?main_depth:NULL,depth_pitch,who,img,ux0,uy0);
            }
            if(reaper_on&&reaper_art.ready){
                /* the Reaper over the Necromancer: it rises for 12 frames, bobs,
                 * flashes when it strikes, and fades in its last 12 frames */
                const unsigned long t=frame_number-reaper_start;
                const uint8_t *o=ram+0xE000u+0x200u*reaper_who;
                const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
                const int ax=(int16_t)(reaper_x-som_bun_u16(ram+cam));
                const int rise=t<12ul?(int)(12ul-t)*2:0;
                const int ay=(int16_t)(reaper_y-som_bun_u16(ram+cam+2u))+rise;
                const unsigned layout=(unsigned)((t/SOM_REAPER_BOB)&1ul);
                const int flash=reaper_flash&&frame_number-reaper_flash<6ul;
                const int fade=frame_number+12ul>=reaper_end;
                const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
                for(int dy=-60;dy<0;dy++)for(int dx=-24;dx<20;dx++){
                    const uint8_t c=som_reaper_at(&reaper_art,layout,dx,dy);
                    if(!c)continue;
                    if(fade&&((dx+dy+(int)t)&1))continue;       /* fading: every other pixel */
                    const int px=ax+dx,py=ay+dy;
                    if(px<0||py<0||px>=(int)(width/sx)||py>=(int)(height/sy))continue;
                    const uint8_t *rgb=reaper_art.rgb[c];
                    som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)px*sx,(unsigned)py*sy,sx,sy,
                                     flash?som_overlay_color(pixel_format,255,255,255):
                                           som_overlay_color(pixel_format,rgb[0],rgb[1],rgb[2]));
                }
            }
            if(fuma.active&&frame_number>=fuma.start)
                som_npc_work_draw(&fuma,ram,frame_number,overlay_frame,width,height,pitch,
                                  pixel_format);
            if(companion.draw.active)
                som_npc_work_draw(&companion.draw,ram,frame_number,overlay_frame,width,height,
                                  pitch,pixel_format);
        }
    }
    if(hero_drawn){
        if(clones){
            som_trail_draw(overlay_frame,width,height,pitch);
            som_bunshin_draw(overlay_frame,width,height,pitch,hero_x,hero_y);
        }
    }
    SOM_PROF_MARK(5);
    if(mask_effects){
        const unsigned owner=hero_drawn&&clones?bunshin_owner:
                             flykick.active?flykick.slot:trail_until?trail_owner:0u;
        const unsigned owner_depth=som_owner_sprite_depth(oam_shown_valid?oam_shown:NULL,owner);
        som_mask_behind_foreground_base(overlay_frame,mask_base,mask_base_row,width,height,pitch,cam_bytes,
                                    main_depth,depth_pitch,owner_depth);
    }
    /* World objects and their debris: after the effects' depth mask (they
     * do their own occlusion), before lighting and the camera, so both
     * light and zoom them like the game's own picture. */
    if(!menu&&on_turbo&&test_enabled)
        som_world_draw(overlay_frame,width,height,pitch,
                       main_depth&&depth_pitch>=SOM_CAM_W?main_depth:NULL,depth_pitch);
    /* Lighting on the world picture only: the HUD was rubbed off above and
     * is composed again, with the native text, after the camera. */
    if(lit){
        som_light_build(&light_scene);
        som_light_apply(&light_scene,overlay_frame,width,height,pitch,pixel_format);
    }
    if(cam_on){
        SOM_PROF_MARK(6);
        som_cam_clamp(&camera);
        const int render_hd=(camera.hd&&!camera_native&&!render_budget.tier)||native_scale==2u;
        const size_t hd_row=2u*SOM_CAM_W*cam_bytes,hd_size=hd_row*2u*SOM_CAM_H;
        uint8_t *hd=NULL;
        if(render_hd&&hd_size>overlay_frame_size){
            hd=realloc(overlay_frame,hd_size);
            if(hd){overlay_frame=hd;overlay_frame_size=hd_size;}
        }
        if(render_hd&&overlay_frame_size>=hd_size){
            if(native_scale==2u)
                som_cam_downsample_hd(overlay_frame,pitch,(uint8_t*)cam_copy,cam_bytes);
            else
                memcpy(cam_copy,overlay_frame,size);
            som_cam_scale_hd(&camera,(const uint8_t*)cam_copy,
                             (size_t)SOM_CAM_W*cam_bytes,overlay_frame,cam_bytes);
            som_cam_composite_ui(overlay_frame,cam_bytes,cam_text,cam_texts,1);
            width=2u*SOM_CAM_W;height=2u*SOM_CAM_H;pitch=hd_row;
        }else{
            som_cam_scale(&camera,overlay_frame,(uint8_t*)cam_copy,pitch,cam_bytes);
            som_cam_composite_ui(overlay_frame,cam_bytes,cam_text,cam_texts,0);
        }
        SOM_PROF_MARK(7);
        som_cam_point(&camera,&hero_x,&hero_y);
        som_cam_point(&camera,&lock_x,&lock_y);
        som_cam_point(&camera,&lock2_x,&lock2_y);
        if(general_x>=0&&general_y>=0){         /* a general zoomed out of view gets no label */
            const float gx=((float)general_x-camera.cx)*camera.zoom+128.0f;
            const float gy=((float)general_y-camera.cy)*camera.zoom*SOM_CAM_54_Y_SCALE+112.0f;
            if(gx<0.0f||gx>255.0f||gy<0.0f||gy>223.0f){general_text[0]=0;general_x=general_y=-1;}
        }
        som_cam_point(&camera,&general_x,&general_y);
        for(unsigned k=0;k<3u;k++)som_cam_point(&camera,&mark_x[k],&mark_y[k]);
        for(unsigned k=0;k<3u;k++)som_cam_point(&camera,&warn_x[k],&warn_y[k]);
        if(width==2u*SOM_CAM_W){                     /* 1.5x is drawn in 512x448 */
            /* not the general's label: som_overlay_label scales base points itself */
            int *pts[]={&hero_x,&hero_y,&lock_x,&lock_y,&lock2_x,&lock2_y,
                        &mark_x[0],&mark_y[0],&mark_x[1],&mark_y[1],&mark_x[2],&mark_y[2],
                        &warn_x[0],&warn_y[0],&warn_x[1],&warn_y[1],&warn_x[2],&warn_y[2]};
            for(unsigned k=0;k<sizeof(pts)/sizeof(pts[0]);k+=2)
                if(*pts[k]>=0){*pts[k]*=2;*pts[k+1]*=2;}
        }
    }
    if(cam_look&&som_cam_bars(&camera)){            /* letterbox for the big moments */
        const unsigned rows=som_cam_bars(&camera)*(height/SOM_CAM_H);
        const uint32_t black=som_overlay_color(pixel_format,0,0,0);
        som_overlay_fill(overlay_frame,pitch,pixel_format,0,0,width,rows,black);
        som_overlay_fill(overlay_frame,pitch,pixel_format,0,height-rows,width,rows,black);
    }
    /* Native-pixel lock acquisition: four cardinal strokes converge, then
     * resolve into a persistent crosshair. No gameplay timing is changed.
     * TODO: replace the procedural reticle with verified native ring cursor art. */
    for(unsigned k=0;k<2u;k++){
        const int cx=k?lock2_x:lock_x,cy=k?lock2_y:lock_y;
        const unsigned long age=k?lock2_age:lock_age;
        if(cx<0||cy<0)continue;
        const int sx=width>=512u?2:1,sy=height>=400u?2:1;
        const int radius=age<12ul?8+(int)(12ul-age)*2:8;
        const uint32_t ink=age>=12ul&&age<15ul?
            som_overlay_color(pixel_format,255,255,255):
            som_overlay_color(pixel_format,255,220,64);
        for(int dy=-radius-6;dy<=radius+6;dy++)
            for(int dx=-radius-6;dx<=radius+6;dx++){
                const int ax=dx<0?-dx:dx,ay=dy<0?-dy:dy;
                const int stroke=(dx==0&&ay>=radius-2&&ay<=radius+5)||
                                 (dy==0&&ax>=radius-2&&ax<=radius+5);
                const int d2=dx*dx+dy*dy;
                if(!stroke&&!(age>=12ul&&d2>=49&&d2<=72))continue;
                const int px=cx+dx*sx,py=cy+dy*sy;
                if(px<0||py<0||px+sx>(int)width||py+sy>(int)height)continue;
                som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)px,(unsigned)py,
                                 (unsigned)sx,(unsigned)sy,ink);
            }
    }
    for(unsigned k=0;k<3u;k++)                   /* the Mentalist's marks: one star each */
        if(mark_x[k]>=0){
            static const char *const stars[4]={"","*","**","***"};
            const unsigned n=mind_state.marks[k]<4u?mind_state.marks[k]:3u;
            som_overlay_label(overlay_frame,width,height,pitch,pixel_format,stars[n],
                              mark_x[k]+14,mark_y[k]+4,1,         /* beside the lock-on reticle */
                              mind_state.effect[k]?som_overlay_color(pixel_format,255,120,255):
                                                   som_overlay_color(pixel_format,200,150,255));
        }
    for(unsigned k=0;k<3u;k++)                   /* Intercept: "!" over an attack coming */
        if(warn_x[k]>=0){
            int late=0;for(unsigned who=0;who<3u;who++)if(icpt_party[who].opened[k]&&frame_number-icpt_party[who].opened[k]>=SOM_ICPT_PERFECT)late=1;
            som_overlay_label(overlay_frame,width,height,pitch,pixel_format,"!",
                              warn_x[k]-2,warn_y[k]-6-(late?2:0),2,
                              late?som_overlay_color(pixel_format,255,60,40):
                                   som_overlay_color(pixel_format,255,200,40));
        }
    som_fight_overlay(overlay_frame,width,height,pitch);
    if(general_text[0])
        som_overlay_label(overlay_frame,width,height,pitch,pixel_format,general_text,
                          general_x,general_y,1,
                          generals[general_shown].rank>=3u?som_overlay_color(pixel_format,255,80,64):
                                               som_overlay_color(pixel_format,255,214,64));
    if(hero_drawn){
        if(combo_text[0])
            som_overlay_label(overlay_frame,width,height,pitch,pixel_format,combo_text,
                              hero_x,hero_y-SOM_COMBO_LABEL_RISE_PX,1,
                              som_overlay_color(pixel_format,255,208,64));
    }
    /* Native dialogue and menus keep their own ordering; the party HUD is
     * composed once, last, on its dedicated bottom layer. */
    if(classes_icon)
        som_ring_classes_title(overlay_frame,width,height,pitch,pixel_format);
    /* Artificer portals: a ring at each (A blue, B orange). */
    if(!menu&&portals.count&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE){
        const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        const unsigned sx=width>=512?2u:1u,sy=height>=400?2u:1u;
        const unsigned cam=portals.layer?0xACu:0xA8u;
        static const int ring[][2]={{-7,0},{-6,-2},{-5,-3},{-3,-4},{0,-4},{3,-4},{5,-3},{6,-2},{7,0},
                                    {6,2},{5,3},{3,4},{0,4},{-3,4},{-5,3},{-6,2}};
        const int pulse=(int)((frame_number/6ul)%2ul);
        for(int i=0;i<portals.count;i++){
            const int cx=(int16_t)(portals.x[i]-(int)som_bun_u16(ram+cam));
            const int cy=(int16_t)(portals.y[i]-(int)som_bun_u16(ram+cam+2u))-2;
            const uint32_t ink=i?som_overlay_color(pixel_format,255,150,40):
                                 som_overlay_color(pixel_format,80,200,255);
            for(unsigned k=0;k<sizeof(ring)/sizeof(ring[0]);k++){
                const int px=cx+ring[k][0]*(pulse?9:8)/8,py=cy+ring[k][1];
                if(px<1||py<1||(unsigned)(px+2)*sx>=width||(unsigned)(py+2)*sy>=height)continue;
                som_overlay_fill(overlay_frame,pitch,pixel_format,(unsigned)px*sx,(unsigned)py*sy,
                                 2u*sx,sy,ink);
            }
        }
    }
    if(overlay.frames_left&&!overlay.speech_bubble){
        som_overlay_draw(overlay_frame,width,height,pitch,pixel_format,&overlay,hero_x,hero_y);
        overlay.frames_left--;
    }
    if(menu){
        /* Any frame size (the TV's, not only 256/512 x 224/448): the ACT
         * pages keep the CLASSES look here too (player, 2026-11-27: "why
         * are not all the panels of the ACT menu like the Classes menu"). */
        const unsigned msx=width>=512u?2u:1u,msy=height>=400u?2u:1u;
        if(som_manual_disciplines&&(jukebox.open||perk_menu.open||gear_menu.open||act_ai)&&
           width>=256u*msx&&height>=224u*msy)
            som_act_pages_draw(overlay_frame,width,height,pitch);
        else if(act_ai)som_gambit_draw(overlay_frame,width,height,pitch,pixel_format,&gambits);
        else if(jukebox.open)som_juke_draw(overlay_frame,width,height,pitch,pixel_format);
        else if(perk_menu.open)som_perk_menu_draw(overlay_frame,width,height,pitch,pixel_format);
        else if(gear_menu.open)som_gear_menu_draw(overlay_frame,width,height,pitch,pixel_format);
        else if(class_guide_open)
            som_class_guide_draw(overlay_frame,width,height,pitch);
        else if(som_manual_disciplines)
            som_disc_draw(overlay_frame,width,height,pitch,pixel_format,&disciplines,&classes_background);
        else som_gambit_draw(overlay_frame,width,height,pitch,pixel_format,&gambits);
    }
    /* The native HUD/dialogue is a transparent UI plane: capture it from the
     * verified BG3/OAM mask before camera work, then put those exact native
     * pixels above all proxy-rendered actors, weapons and combat effects.
     * This is a sparse pixel composite, not a copied screen band, so the
     * camera keeps the entire transformed world visible beneath the UI. */
    if(party_hud_layer)som_party_panels(width,height,pitch,hud_ram);
    /* Thought bubbles belong to the upper character/UI layer: draw them after
     * relocated party panels, then restore native text boxes last. */
    if(overlay.frames_left&&overlay.speech_bubble){
        if(hero_x<0||hero_y<0)(void)som_hero_screen(&hero_x,&hero_y);
        som_overlay_draw(overlay_frame,width,height,pitch,pixel_format,&overlay,hero_x,hero_y);
        overlay.frames_left--;
    }
    if(cam_look&&cam_texts)
        som_cam_composite_ui(overlay_frame,cam_bytes,cam_text,cam_texts,
                             width==2u*SOM_CAM_W&&height==2u*SOM_CAM_H);
    SOM_PROF_MARK(8);
    SOM_PROF_END();
    som_frontend_video(overlay_frame,width,height,pitch);
}
/* Music-free mixing (our core only): Secret of Mana's music is never
 * synthesised, effects keep playing (patches/snes9x2005-flxtr-music-voices). */
static void (*backend_skip_music)(int);
#define SOM_SKIP_MUSIC_MODE 2   /* only effect-owned, effect-keyed voices */
/* Song names (src/som_songs.h): shown when the game starts a song. */
#define SOM_SONG_FILE "/home/apps/retroarch/cores/experimental/som_song_names.tsv"
static const char *song_file=SOM_SONG_FILE;
static SomSongNames song_names;
static unsigned song_last=0x100u;
static void som_song_frame(const uint8_t *ram){
    if(!ram)return;
    const unsigned id=ram[0x1E05];
    if(id==song_last||id>=SOM_SONG_COUNT)return;
    song_last=id;
    char fallback[16],text[64];
    const char *name=som_song_name(&song_names,id,fallback);
    snprintf(text,sizeof(text),"Now playing|%s",name);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] SONG 0x%02X %s (map %u)\n",id,name,
            (unsigned)((ram[0xDC]|ram[0xDD]<<8)&0x1FFu));
}
static bool som_environment(unsigned cmd,void *data){
    bool handled=environment_callback?environment_callback(cmd,data):false;
    if(handled&&cmd==RETRO_ENVIRONMENT_SET_PIXEL_FORMAT&&data)
        pixel_format=(int)*(const enum retro_pixel_format*)data;
    return handled;
}

static unsigned som_debug_layer_mask(const char *name,const char *value){
    if(!value||!*value)return 0x1fu;
    char *end;
    const unsigned long mask=strtoul(value,&end,0);
    if(*value>='0'&&*value<='9'&&end!=value&&!*end&&mask<=0x1fu)return (unsigned)mask;
    fprintf(stderr,"[som-ai] invalid %s; using all native layers\n",name);
    return 0x1fu;
}

static void som_configure_debug_layers(void){
    const char *main_mask=getenv("FLXTR_SOM_DEBUG_MAIN_LAYERS");
    const char *sub_mask=getenv("FLXTR_SOM_DEBUG_SUB_LAYERS");
    if((!main_mask||!*main_mask)&&(!sub_mask||!*sub_mask))return;
    void (*set_layers)(unsigned,unsigned);
    *(void**)(&set_layers)=dlsym(backend,"retro_flxtr_debug_layers");
    if(!set_layers){
        fputs("[som-ai] backend lacks native layer diagnostics\n",stderr);
        return;
    }
    const unsigned main_layers=som_debug_layer_mask("FLXTR_SOM_DEBUG_MAIN_LAYERS",main_mask);
    const unsigned sub_layers=som_debug_layer_mask("FLXTR_SOM_DEBUG_SUB_LAYERS",sub_mask);
    set_layers(main_layers,sub_layers);
    fprintf(stderr,"[som-ai] native debug layers main=0x%02x sub=0x%02x\n",main_layers,sub_layers);
}

static void load_backend(void){
    if(backend)return;
    const char *path=getenv("FLXTR_AI_BASE_CORE");
    if(!path||!*path)path=access(SOM_PROXY_FLXTR_CORE,R_OK)==0?SOM_PROXY_FLXTR_CORE:SOM_PROXY_BASE_CORE;
    fprintf(stderr,"[som-ai] SNES core %s\n",path);
    /* Never allow loading this proxy into itself. */
    if(strstr(path,"som_ai_proxy")){fputs("[som-ai] recursive core path refused\n",stderr);abort();}
    backend=dlopen(path,RTLD_NOW|RTLD_LOCAL);
    if(!backend){fprintf(stderr,"[som-ai] dlopen failed: %s\n",dlerror());abort();}
    som_configure_debug_layers();
    *(void**)(&backend_skip_music)=dlsym(backend,"retro_flxtr_skip_music_voices");
    *(void**)(&backend_main_depth)=dlsym(backend,"retro_flxtr_main_depth");
    *(void**)(&backend_environment_tiles)=dlsym(backend,"retro_flxtr_environment_tiles");
    *(void**)(&backend_set_obj_lookup)=dlsym(backend,"retro_flxtr_set_obj_lookup");
    *(void**)(&backend_set_name_skin)=dlsym(backend,"retro_flxtr_set_name_skin");
    *(void**)(&backend_set_name_hair)=dlsym(backend,"retro_flxtr_set_name_hair");
    *(void**)(&backend_name_matte)=dlsym(backend,"retro_flxtr_name_matte");
    {   /* FLXTR_SOM_NO_DEPTH=1: draw without the core's depth (measuring its cost) */
        const char *off=getenv("FLXTR_SOM_NO_DEPTH");
        if(off&&!strcmp(off,"1"))backend_main_depth=NULL;
    }
#define LOAD_VIDEO() do { \
    *(void**)(&backend_set_video_refresh)=dlsym(backend,"retro_set_video_refresh"); \
    if(!backend_set_video_refresh){fputs("[som-ai] backend lacks retro_set_video_refresh\n",stderr);abort();} \
} while(0)
#define LOAD(name) do { \
    *(void**)(&backend_##name)=dlsym(backend,#name); \
    if(!backend_##name){fprintf(stderr,"[som-ai] backend lacks %s\n",#name);abort();} \
} while(0)
    LOAD_VIDEO();LOAD(retro_set_audio_sample);
    LOAD(retro_set_audio_sample_batch);LOAD(retro_set_controller_port_device);
    LOAD(retro_reset);LOAD(retro_serialize_size);LOAD(retro_serialize);
    LOAD(retro_unserialize);LOAD(retro_cheat_reset);LOAD(retro_cheat_set);
    LOAD(retro_load_game_special);LOAD(retro_get_region);
    LOAD(retro_get_memory_data);LOAD(retro_get_memory_size);
    LOAD(retro_api_version);LOAD(retro_get_system_info);LOAD(retro_get_system_av_info);
#undef LOAD
#undef LOAD_VIDEO
#define LOAD_DIRECT(name) do { \
    *(void**)(&backend_##name)=dlsym(backend,"retro_"#name); \
    if(!backend_##name){fprintf(stderr,"[som-ai] missing retro_%s\n",#name);abort();} \
} while(0)
    LOAD_DIRECT(set_environment);LOAD_DIRECT(set_input_poll);LOAD_DIRECT(set_input_state);
    LOAD_DIRECT(init);LOAD_DIRECT(deinit);LOAD_DIRECT(load_game);LOAD_DIRECT(unload_game);LOAD_DIRECT(run);
#undef LOAD_DIRECT
}
RETRO_API void retro_set_environment(retro_environment_t cb){
    load_backend();environment_callback=cb;backend_set_environment(som_environment);
}
RETRO_API void retro_set_video_refresh(retro_video_refresh_t cb){
    load_backend();frontend_video=cb;backend_set_video_refresh(som_video_refresh);
}
RETRO_API void retro_set_input_poll(retro_input_poll_t cb){
    load_backend();physical_poll=cb;backend_set_input_poll(som_input_poll);
}
RETRO_API void retro_set_input_state(retro_input_state_t cb){
    load_backend();frontend_state=cb;physical_state=som_lead_state;backend_set_input_state(som_input_state);
}
RETRO_API void retro_init(void){
    load_backend();backend_init();
}
RETRO_API void retro_deinit(void){
    som_sprite_close();
    if(backend_deinit)backend_deinit();
    /* RetroArch may call get_system_info again; do not unload an active
     * backend out from under its borrowed system-info string pointers. */
    game_loaded=0;armed=0;
    unlink(wram_file);unlink(wram_temp_file);unlink(hot_file);unlink(ring_ai_file);
    (void)environment_callback;
}
/* EXPERIMENTAL map-record patches, applied to the proxy's in-memory copy of
 * the ROM before the core sees it (the .smc file is never modified). Lines:
 *   patch <offset> <expected> <new>     (hex; offset without a copier header)
 * A line applies only if the ROM byte equals <expected>, so a different ROM
 * build is never altered. Used to turn a map's monster record into a Rabite,
 * which the game then spawns natively (drawing, AI, death and drops). */
#ifndef SOM_ROM_PATCH_FILE
#define SOM_ROM_PATCH_FILE "/home/apps/retroarch/cores/experimental/som_ai_rom_patch.txt"
#endif
static const char *rom_patch_file=SOM_ROM_PATCH_FILE;
static uint8_t *patched_rom;
static size_t som_apply_rom_patches(uint8_t *rom,size_t size){
    FILE *input=fopen(rom_patch_file,"r");
    if(!input)return 0;
    size_t header=size%0x8000u==512u?512u:0u,applied=0;
    char line[96];
    while(fgets(line,sizeof(line),input)){
        unsigned long offset;unsigned expected,value;
        if(sscanf(line,"patch %lx %x %x",&offset,&expected,&value)!=3)continue;
        if(expected>0xFFu||value>0xFFu||offset+header>=size){
            fprintf(stderr,"[som-ai] ROM PATCH skipped (out of range): %s",line);continue;
        }
        uint8_t *byte=rom+header+offset;
        if(*byte!=expected){
            fprintf(stderr,"[som-ai] ROM PATCH skipped at %06lX: found %02X, expected %02X\n",
                offset,(unsigned)*byte,expected);continue;
        }
        *byte=(uint8_t)value;applied++;
        fprintf(stderr,"[som-ai] ROM PATCH %06lX %02X -> %02X (memory only)\n",
            offset,expected,value);
    }
    fclose(input);
    return applied;
}
/* Turbo truncates its fixed configuration descriptors to six. Enable the
 * existing seventh descriptor and let the game handle projection and rotation. */
static int som_enable_classes_ring(uint8_t *rom,size_t size){
    const size_t header=size%0x8000u==512u?512u:0u;
    const size_t builder=header+0x10D1AEu,entries=header+0x18FF08u;
    const size_t icon_base=header+0x128400u,icon_size=96u;
    const uint8_t original_icon=0xACu,classes_icon=(uint8_t)SOM_RING_CLASSES_DESCRIPTOR;
    const uint8_t empty_icon[96]={0};
    const uint8_t expected_code[]={0xAD,0x28,0x18,0xAA,0xA9,0x06,0x00,0x48,0xBF,0x60,0xFD,0xD8};
    const uint8_t expected_entries[]={
        0x09,0x90,0xA9,0x8F,0xAA,0x90,0xAB,0x91,0xAD,0x93,0xAE,0x94,0xAC,0x92
    };
    if(size<entries+sizeof(expected_entries)||
       memcmp(rom+builder,expected_code,sizeof(expected_code))||
       memcmp(rom+entries,expected_entries,sizeof(expected_entries))||
       memcmp(rom+icon_base+classes_icon*icon_size,empty_icon,sizeof(empty_icon))||
       !som_status_texture_load(&classes_background,rom+header,size-header))return 0;
    memcpy(rom+icon_base+classes_icon*icon_size,rom+icon_base+original_icon*icon_size,icon_size);
    rom[entries+sizeof(expected_entries)-2u]=classes_icon;
    rom[builder+5u]=SOM_RING_CONFIG_ENTRIES;
    return 1;
}
RETRO_API bool retro_load_game(const struct retro_game_info *game){
    som_clones_enabled=0;som_clone_pending=NULL;som_clone_shown=0xffffu;
    native_move_handoff.frames=0;
    load_backend();
    som_sprite_open();
    memset(&sprite_creator,0,sizeof(sprite_creator));
    memset(creator_skin,0,sizeof(creator_skin));
    memset(creator_hair,0,sizeof(creator_hair));memset(creator_hair_colour,0,sizeof(creator_hair_colour));
    memset(creator_class,0,sizeof(creator_class));
    creator_debug=0;
    if(backend_set_name_skin)backend_set_name_skin(NULL,0u,0u);
    if(backend_set_name_hair)backend_set_name_hair(NULL);
    sprite_creator_captures=0;
    const char *disable_creator=getenv("FLXTR_SOM_CREATOR_OFF");
    sprite_creator_enabled=!disable_creator||strcmp(disable_creator,"1")!=0;
    const char *native_camera=getenv("FLXTR_SOM_CAMERA_NATIVE");
    camera_native=native_camera&&strcmp(native_camera,"1")==0;
    frame_number=0;classes_ring_enabled=0;ring_hidden=0;start_ring_held=0;start_ring_until=0;cancelled=0;completed=0;armed=0;on_turbo=0;som_cam_valid=0;reset_sleep=0;
    active_action=SOM_ACT_NONE;action_frames=0;som_have_previous_menu=0;
    autonomous_mode=0;auto_step=0;auto_deadline=0;
    lead_swapped=0;pad2_raw=pad2_pressed=pad2_wanted=0;pad2_start_block=0;pad2_actor=pad2_combo_actor=SOM_PARTY_MEMBERS;
    pad2_guard_hp=0;pad2_x_tapped=0;pad2_spell_class=SOM_DISCIPLINE_NONE;
    lock_slot=-1;lock_who=SOM_PARTY_MEMBERS;lock_dpad_out=0;auto_target_ready=0;memset(&lock_sf,0,sizeof(lock_sf));
    som_lock_swap(1);som_string_swap(1);pad2_string_waits=0;pad2_seals=0;
    last_physical_buttons=0;x_tap_armed=x_l2_chord=0;x_cast_at=0;last_attack_frame=0;som_combo_clear();
    special_stage=0;special_weapon=0;special_started=0;
    special_release_with_button=0;
    kusarigama_attack_active=kusarigama_attack_released=kusarigama_swing_seen=0;
    kusarigama_release_requested=0;kusarigama_release_at=0;
    kusarigama_attack_who=0;kusarigama_attack_started=0;
    evade_active=evade_a_hidden=0;a_running=0;a_hold_done=1;dda_down_prev=dda_down_last=0;evade_hp=0;evade_frames=0;trail_until=0;
    cartwheel_native=0;cartwheel_fallback=0;flykick.active=0;flykick_hid=0;bash_kick=0;
    memset(&ukemi_draw,0,sizeof(ukemi_draw));ukemi_hid=0;ukemi_map=0;
    som_energy_init(&energy);
    memset(&portals,0,sizeof(portals));portal_x_used=0;monk_glove_raised=-1;
    som_tk_reset(&telekinesis);telekinesis_ready=0;memset(rescue_ready,0,sizeof(rescue_ready));tk_object=0;
    memset(trail_frame,0,sizeof(trail_frame));seal_mode=0;seal_count=0;x_cycled=0;
    som_bun_clear(&bunshin);bunshin_shunshin=0;memset(bunshin_booms,0,sizeof(bunshin_booms));
    memset(mage_bolts,0,sizeof(mage_bolts));memset(mage_swing_prev,0,sizeof(mage_swing_prev));memset(mage_ally_next,0,sizeof(mage_ally_next));memset(kawarimi,0,sizeof(kawarimi));pad2_down_last=pad2_down_prev=0;
    memset(icpt_party,0,sizeof(icpt_party));memset(icpt_guard_until,0,sizeof(icpt_guard_until));memset(icpt_guard_hp,0,sizeof(icpt_guard_hp));
    evade_dir_x=evade_dir_y=0;bash_stage=SOM_BASH_NONE;bash_started=0;
    hop_dx=hop_dy=0;hop_frames_left=0;
    special_chord=0;special_suppress=0;
    y_weapon_swap=y_weapon_blocked=b_weapon_blocked=x_spell_blocked=0;x_weapon_swap=0;iai_ready=0;
    combo_input_held=0;combo_hold_start=0;combo_hold_tried=0;
    memset(combo_hp,0,sizeof(combo_hp));memset(combo_ids,0,sizeof(combo_ids));
    memset(combo_live,0,sizeof(combo_live));
    test_enabled=0;trigger_file=NULL;start_frame=0;injected_queries=0;
    wram_export_error_logged=0;
    memset(&overlay,0,sizeof(overlay));
    undo_ready=0;
    ring_ai_selector_open=0;ring_ai_pending=0;ring_ai_enabled=0;
    ring_ai_initial_cell=0;ring_ai_grace_until=0;
    switch_holding=switch_spoiled=0;switch_hold_start=0;
    som_disc_init(&disciplines);som_manual_disciplines=0;class_guide_open=0;menu_hold_until_release=0;menu_was_open=0;
    som_disc_load();
    som_styles_load();style_atk_active=0;style_carry=0;style_cut_pending=0;style_swing_prev=0;
    style_dirty=0;style_b_hidden=0;throw_active=0;throw_slot=-1;throw_ready=0;
    taijutsu_step=0;taijutsu_want=SOM_NO_WEAPON;taijutsu_last=0;
    memset(&xp_decay,0,sizeof(xp_decay));xp_dirty=0;xp_saved_frame=0;xp_spell_slot=-1;
    som_prog_preserve_legacy();
    som_mix_reset(&music_ring,SOM_MIX_GAIN_DEFAULT);
    som_music_stop();music_check_frame=0;
    som_fight_configure();
    {const char *perks=getenv("FLXTR_SOM_PERKS");perks_enabled=!(perks&&!strcmp(perks,"0"));}
    /* Inherited perks: loadouts come with the progress record. The pending
     * switch lets SUPPORTED_PENDING_TEST perks be equipped (tests). */
    {
        SomPerkRuntime keep=perk_rt;
        som_prt_init(&perk_rt);
        memcpy(perk_rt.hero,keep.hero,sizeof(perk_rt.hero));
        som_prt_flush(&perk_rt);
        som_time_reset(&temporal);
        const char *pend=getenv("FLXTR_SOM_PERKS_PENDING");
        perk_rt.pending_ok=(pend&&!strcmp(pend,"1"))||access(SOM_PERKS_PENDING_FILE,F_OK)==0;
        perk_feedback_off=access(SOM_PERK_FEEDBACK_OFF_FILE,F_OK)==0;
        memset(perk_rt_weapon,0xFF,sizeof(perk_rt_weapon));
    }
    prog_rom=game&&game->data&&game->size?som_prog_hash((const uint8_t*)game->data,game->size):0;
    som_prog_fresh(&prog,prog_rom);prog_baseline=0;prog_was_field=0;prog_session_first=1;
    memset(prog_seen,0,sizeof(prog_seen));
    /* A previously selected class also receives missing weapons after load. */
    som_class_selected();
    ally_equip_pending=6u;ally_equip_tried=0;memset(town_weapon,0xFF,sizeof(town_weapon));
    som_mind_reset(&mind_state);memset(psi_press_at,0,sizeof(psi_press_at));
    memset(psi_anchor,0,sizeof(psi_anchor));memset(psi_echo,0,sizeof(psi_echo));
    memset(psi_horizon,0,sizeof(psi_horizon));memset(psi_domino_ready,0,sizeof(psi_domino_ready));
    memset(psi_fracture_ready,0,sizeof(psi_fracture_ready));memset(psi_precog_ready,0,sizeof(psi_precog_ready));
    memset(psi_borrow_until,0,sizeof(psi_borrow_until));memset(psi_borrow_ready,0,sizeof(psi_borrow_ready));
    memset(psi_fracture_fx,0,sizeof(psi_fracture_fx));memset(psi_traces,0,sizeof(psi_traces));
    memset(psi_press_cmd,0,sizeof(psi_press_cmd));memset(psi_mirror_until,0,sizeof(psi_mirror_until));
    ally_order.until=0;ally_tech_ready=0;memset(revivals,0,sizeof(revivals));
    weapon_trace_on=0;som_weapon_trace_reset();
    memset(member_pal_have,0,sizeof(member_pal_have));
    som_gambit_load();som_music_genre_load();
    som_generals_load();
    last_input_frame=frame_number;idle_started=0;
    const char *direct=getenv("FLXTR_SOM_AI_DIRECT");
    direct_transport=direct&&direct[0]=='1'&&direct[1]=='\0';
    const char *path=game?game->path:NULL;
    som_auto_state_path_set(path);
    on_turbo=som_rom_is_turbo(path);
    const char *env_option=getenv("FLXTR_SOM_ENVIRONMENT");
    environment_enabled=env_option&&!strcmp(env_option,"1")&&on_turbo&&prog_rom==SOM_TURBO_PROFILE_ROM;
    if(env_option&&!strcmp(env_option,"1")&&!environment_enabled)
        fprintf(stderr,"[som-ai] environment profile unavailable for ROM %016llx\n",
                (unsigned long long)prog_rom);
    som_environment_clear();
    free(patched_rom);patched_rom=NULL;
    struct retro_game_info patched_game;
    const struct retro_game_info *load_info=game;
    npc_have_walked=0;npc_last_walk_frame=0;
    npc_rom_verified=on_turbo&&game&&game->data&&
        som_npc_rom_verified((const uint8_t*)game->data,game->size);
    if(on_turbo)fprintf(stderr,"[som-ai] living-world NPC routines %s\n",
        npc_rom_verified?"verified":"NOT verified; npc_walk disabled");
    if(on_turbo&&game&&game->data&&game->size&&(patched_rom=malloc(game->size))){
        memcpy(patched_rom,game->data,game->size);
        const char *clones=getenv("FLXTR_SOM_MAP_CLONES");
        if(clones&&!strcmp(clones,"1")&&prog_rom==SOM_TURBO_PROFILE_ROM){
            som_clones_enabled=som_clone_add_mountain_guide(patched_rom,game->size);
            if(!som_clones_enabled)
                fprintf(stderr,"[som-ai] Mountain guide ROM layout verification failed\n");
            for(unsigned i=0;i<SOM_CLONE_COUNT;i++){
                if(!som_clones_enabled)break;
                if(som_clone_patch(patched_rom,game->size,&som_clone_maps[i]))continue;
                memcpy(patched_rom,game->data,game->size);
                som_clones_enabled=0;
                fprintf(stderr,"[som-ai] clone table verification failed for map %u\n",
                        som_clone_maps[i].id);
                break;
            }
        }
        const size_t map_patches=som_apply_rom_patches(patched_rom,game->size);
        {   const size_t hdr=game->size%0x8000u==512u?512u:0u;unsigned skipped=0;
            som_eco_reset();ecology_generated=0;
            if(ecology_on&&access(ecology_generated_off_file,F_OK)!=0){
                unsigned maps=0;ecology_seed=som_eco_seed_read();
                ecology_generated=som_eco_compile(patched_rom+hdr,game->size-hdr,ecology_seed,&maps);
                fprintf(stderr,"[som-ai] ECOLOGY compiled %u encounter(s) on %u map(s), seed %lu, layout %08lX"
                        " (fixed per installation at ROM load)\n",ecology_generated,maps,(unsigned long)ecology_seed,
                        (unsigned long)som_eco_layout(patched_rom+hdr,game->size-hdr,ecology_seed));
            }
            ecology_applied=ecology_on?som_eco_apply(patched_rom+hdr,game->size-hdr,&skipped,ecology_live):0u;
            fprintf(stderr,"[som-ai] ECOLOGY %s: %u encounter(s) placed, %u skipped (records differ)\n",
                    ecology_on?"on":"off (marker)",ecology_applied,skipped);
        }
        classes_ring_enabled=som_enable_classes_ring(patched_rom,game->size);
        arena_enabled=som_arena_patch(patched_rom+(game->size%0x8000u==512u?512u:0u),
                                      game->size-(game->size%0x8000u==512u?512u:0u));
        arena_back=-1;arena_door=0;arena_pending=0;arena_since=0;
        fprintf(stderr,"[som-ai] ARENA Watts %s\n",arena_enabled?"sends to the arena":"left as he is (scripts differ)");
        if(map_patches||classes_ring_enabled||arena_enabled||som_clones_enabled||ecology_applied){
            patched_game=*game;patched_game.data=patched_rom;load_info=&patched_game;
        }
    }
    som_rom=on_turbo&&patched_rom?patched_rom:NULL;
    som_rom_size=som_rom?game->size:0;
    weapon_gfx_verified=0;weapon_gfx_last_check=0;equip_notice_frame=0;
    game_loaded=backend_load_game(load_info);
    if(game_loaded&&som_rom){som_weapon_mask_load();som_cartwheel_load();}   /* 0.3 s, not mid-game */
    if(game_loaded&&on_turbo)som_music_publish_rate();
    som_song_load(&song_names,song_file);song_last=0x100u;
    if(backend_skip_music){
        backend_skip_music(game_loaded&&on_turbo?SOM_SKIP_MUSIC_MODE:0);
        if(game_loaded&&on_turbo)
            fprintf(stderr,"[som-ai] MUSIC not synthesised (effects only) to save CPU\n");
    }else if(game_loaded&&on_turbo)
        fprintf(stderr,"[som-ai] MUSIC skip unavailable: stock SNES core\n");
    if(game_loaded&&on_turbo&&net_pad.fd<0){
        if(som_net_pad_open(&net_pad,SOM_NET_PAD_PORT))
            fprintf(stderr,"[som-ai] NETPAD player 2 listening on UDP %u (Tailscale only)\n",
                    SOM_NET_PAD_PORT);
        else fprintf(stderr,"[som-ai] NETPAD unavailable: UDP %u not bound\n",SOM_NET_PAD_PORT);
    }
    /* Selecting this experimental core is explicit opt-in. No injection
     * occurs until the separate one-shot trigger is consumed. A
     * launcher-provided environment variable is not reliable across the
     * greenlink -> greenlink-catalog -> RetroArch process boundary. */
    test_enabled=game_loaded&&on_turbo;
    if(game_loaded&&backend_retro_get_memory_size)
        fprintf(stderr,"[som-ai] VRAM exposed by the core: %lu bytes\n",(unsigned long)
                backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM));
    if(test_enabled){
        trigger_file=getenv("FLXTR_SOM_AI_TRIGGER_FILE");
        if(!trigger_file || !*trigger_file) trigger_file=SOM_TRIGGER_DEFAULT;
        /* Stale files from prior sessions must never cause a new takeover. */
        if(unlink(trigger_file)!=0 && access(trigger_file,F_OK)==0){
            fprintf(stderr,"[som-ai] cannot clear stale trigger; disabled\n");
            test_enabled=0;
        }
        if(test_enabled&&!direct_transport){
            unlink(action_file);unlink(message_file);unlink(record_marker);
            unlink(npc_command_file);
            recording=0;
            unlink(wram_file);unlink(wram_temp_file);unlink(hot_file);unlink(ring_ai_file);
            fprintf(stderr,"[som-ai] READY: legacy %s; actions via %s; read-only WRAM via %s\n",
                trigger_file,action_file,wram_file);
        }else if(test_enabled)fprintf(stderr,"[som-ai] READY: Android in-process transport\n");
    }else fprintf(stderr,"[som-ai] disabled (Turbo filename missing or game failed to load)\n");
    return game_loaded;
}
/* Full auto-state on exit. RetroArch 1.7.6 writes savestates as a task,
 * 4096 bytes per task tick (tasks/task_save.c SAVE_STATE_CHUNK), and quits
 * right after queueing the exit auto-save: every .state.auto on the Steam
 * Link was its first 4096 bytes and never loaded. The proxy serializes the
 * whole state when the game is unloaded (no frame runs in between, so it
 * is the same moment), writes it beside the auto-state and a detached
 * helper renames it into place once RetroArch has exited, after any
 * partial write of its own. FLXTR_SOM_AUTO_STATE=0 turns this off. */
/* retro_serialize*: the core's state, then the progression trailer. A state
 * of exactly the core's size (older states) loads as before and keeps the
 * progression in memory. */
/* The world section of a save state (Phase E0): "SOMWRLD4", the text's
 * length (4 bytes, little-endian), the world as text (som_world_store.h),
 * zero padding to a multiple of 256. It follows the progression trailer and
 * the environment section. Its size follows the world, so a state is only
 * as big as the world in it. */
#define SOM_WORLD_STATE_MAGIC "SOMWRLD4"
static size_t som_world_state_size(void){
    if(!game_loaded||!on_turbo||!test_enabled)return 0;
    if(!world_loaded)som_world_file_load();
    return (12u+som_world_text_bound(&world)+255u)&~(size_t)255u;
}
static int som_world_state_write(uint8_t *out,size_t cap){
    if(cap<12u)return 0;
    memset(out,0,cap);
    world.rom=prog_rom?prog_rom:world.rom;
    const size_t n=som_world_save_text(&world,(char*)out+12,cap-12u);
    if(!n)return 0;
    memcpy(out,SOM_WORLD_STATE_MAGIC,8);
    out[8]=(uint8_t)n;out[9]=(uint8_t)(n>>8);out[10]=(uint8_t)(n>>16);out[11]=(uint8_t)(n>>24);
    return 1;
}
static int som_world_state_at(const uint8_t *p,size_t cap){
    return cap>=12u&&!memcmp(p,SOM_WORLD_STATE_MAGIC,8);
}
/* 1: the state's world is in play now; 0: refused (the world is unchanged). */
static int som_world_state_read(const uint8_t *in,size_t cap){
    if(!som_world_state_at(in,cap))return 0;
    const size_t n=(size_t)in[8]|(size_t)in[9]<<8|(size_t)in[10]<<16|(size_t)in[11]<<24;
    if(n>cap-12u)return 0;
    char *text=som_world_text_buf(n+1u);
    if(!text)return 0;
    memcpy(text,in+12,n);text[n]=0;
    if(!world_loaded)som_world_file_load();
    int why=0;
    if(!som_world_load_text_ex(&world,text,prog_rom,&why)){
        fprintf(stderr,"[som-ai] WORLD the save state's world is %s: world kept as it was\n",som_wl_names[why]);
        return 0;
    }
    som_world_reset_runtime();
    som_world_touch(&world);som_world_file_save();
    fprintf(stderr,"[som-ai] WORLD restored from the save state: %u objects, %u placements\n",
            som_world_active_count(&world)+world.archived,world.placed_count);
    return 1;
}
/* The generals section of a save state (Wild Kingdom): "SOMGENS3", the
 * text's length (4 bytes, little-endian), the encounter generals as text
 * (som_general.h), zero padding to a multiple of 256. It is the last
 * section, after the world, and starts on a 256-byte boundary from the
 * world's start. Written whenever the world is (an empty list is a tag
 * line), so a state without it is an older state: the generals are kept. */
#define SOM_GEN_STATE_MAGIC "SOMGENS3"
static size_t som_generals_state_size(void){
    if(!som_world_state_size()||(!ecology_on&&!generals_on))return 0;
    static char text[SOM_GEN_TEXT];
    return (12u+som_generals_own_text(text,sizeof(text))+255u)&~(size_t)255u;
}
static int som_generals_state_write(uint8_t *out,size_t cap){
    static char text[SOM_GEN_TEXT];
    const size_t n=som_generals_own_text(text,sizeof(text));
    if(cap<12u+n)return 0;
    memset(out,0,cap);
    memcpy(out,SOM_GEN_STATE_MAGIC,8);
    out[8]=(uint8_t)n;out[9]=(uint8_t)(n>>8);out[10]=(uint8_t)(n>>16);out[11]=(uint8_t)(n>>24);
    memcpy(out+12,text,n);
    return 1;
}
/* The generals section after the world section at `world` (0: none). */
static size_t som_generals_state_find(const uint8_t *bytes,size_t size,size_t world){
    if(!world||size-world<12u)return 0;
    const uint8_t *w=bytes+world;
    const size_t n=(size_t)w[8]|(size_t)w[9]<<8|(size_t)w[10]<<16|(size_t)w[11]<<24;
    if(n>size-world-12u)return 0;
    for(size_t at=world+((12u+n+255u)&~(size_t)255u);at+12u<=size;at+=256u)
        if(!memcmp(bytes+at,SOM_GEN_STATE_MAGIC,8))return at;
    return 0;
}
static void som_generals_state_read(const uint8_t *in,size_t cap){
    const size_t n=(size_t)in[8]|(size_t)in[9]<<8|(size_t)in[10]<<16|(size_t)in[11]<<24;
    if(n>cap-12u||n>=SOM_GEN_TEXT){
        fprintf(stderr,"[som-ai] GENERALS of the save state unreadable: generals kept\n");
        return;
    }
    static char text[SOM_GEN_TEXT];
    memcpy(text,in+12,n);text[n]=0;
    char *live=strstr(text,"\n" SOM_GEN_LIVE_MARK);
    if(live){live[1]=0;live+=sizeof(SOM_GEN_LIVE_MARK);}
    SomGeneral own[SOM_GEN_MAX];
    const unsigned got=som_gen_parse(text,own,SOM_GEN_MAX);
    if(!got&&strncmp(text,SOM_GEN_FILE_TAG "\n",sizeof(SOM_GEN_FILE_TAG))){
        fprintf(stderr,"[som-ai] GENERALS of the save state unreadable: generals kept\n");
        return;
    }
    unsigned alive_before=0,alive=0;
    for(unsigned i=0;i<general_count;i++)if(generals[i].id&&generals[i].status==SOM_GEN_ALIVE)alive_before++;
    for(unsigned i=0;i<got;i++)if(own[i].id&&own[i].status==SOM_GEN_ALIVE)alive++;
    som_generals_replace_own(own,got);
    const unsigned attached=live?som_generals_live_restore(live):0u;
    fprintf(stderr,"[som-ai] GENERALS restored from the save state: %u encounter general(s), %u alive (%u before), %u encounter(s) in progress\n",
            got,alive,alive_before,attached);
}
RETRO_API size_t retro_serialize_size(void){
    load_backend();
    const size_t core=backend_retro_serialize_size?backend_retro_serialize_size():0;
    return core?core+SOM_PROG_TRAILER_SIZE+(environment_enabled?SOM_ENV_SAVE_SIZE:0u)+som_world_state_size()+som_generals_state_size():0;
}
RETRO_API bool retro_serialize(void *data,size_t size){
    if(som_clone_pending)return false;
    load_backend();
    if(som_flight.active)som_flight_end(som_live_wram());
    if(som_nimbus_any())som_nimbus_land_all(som_live_wram());
    const size_t core=backend_retro_serialize_size?backend_retro_serialize_size():0;
    if(!core||!data||size<core)return false;
    if(!backend_retro_serialize(data,core))return false;
    if(size>=core+SOM_PROG_TRAILER_SIZE){
        som_prog_from_disc(&prog,&disciplines);som_perk_prog_store(&prog);som_look_store(&prog);
        som_prog_trailer_write(&prog,(uint8_t*)data+core);
        size_t at=core+SOM_PROG_TRAILER_SIZE;
        if(environment_enabled&&size>=core+SOM_PROG_TRAILER_SIZE+SOM_ENV_SAVE_SIZE){
            som_env_save(&environment,prog_rom,(uint32_t)frame_number,(uint8_t*)data+at);
            at+=SOM_ENV_SAVE_SIZE;
        }
        size_t gens=som_generals_state_size();
        if(gens>=size-at)gens=0;
        if(size>at&&!som_world_state_write((uint8_t*)data+at,size-at-gens))
            fprintf(stderr,"[som-ai] WORLD did not fit in the save state\n");
        else if(gens&&!som_generals_state_write((uint8_t*)data+size-gens,gens))
            fprintf(stderr,"[som-ai] GENERALS did not fit in the save state\n");
    }
    return true;
}
/* After a state load: the hidden-weapon bookkeeping (weapon_native_tiles,
 * weapon_tiles_hidden) is proxy memory and not in the state, but the RAM is.
 * A state taken while a weapon style hid a hero's sword holds an all-zero
 * effect buffer, so the art check (som_weapon_gfx_matches) never passed again
 * until a map change made the game reload the art, and no class weapon could
 * be equipped: the Mentalist kept the sword (mentalist_rabites, 2026-12-04;
 * every field matched except the 2048 tile bytes, all zero). For each hero
 * whose actor fields match the ROM model of the weapon it holds: a blank
 * buffer means "hidden by us", the kept copy is the model's tiles (the ROM's
 * own art for that row); a non-blank buffer is the game's art, not hidden.
 * Anything else stays as it was and the check still fails closed. */
static void som_weapon_tiles_reconcile(const uint8_t *ram){
    if(!ram||!som_rom)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        const uint8_t *tiles=ram+SOM_WEAPON_BUF+0x1000u*who;
        int blank=1;
        for(size_t i=0;i<sizeof(weapon_native_tiles[who]);i++)if(tiles[i]){blank=0;break;}
        static SomWeaponModel m;
        const int model=hero[0x1E4]<8u&&som_weapon_model_for(hero,hero[0x1E3],&m,who)&&
            m.type==hero[0x1E4]&&hero[0x068]==m.type&&ram[0xD030u+0x40u*who]==m.graphics&&
            som_word(hero+0x07E)==m.f07e&&som_word(hero+0x06A)==m.f06a;
        if(!blank){weapon_tiles_hidden[who]=0;continue;}
        if(!model){weapon_tiles_hidden[who]=0;continue;}
        memcpy(weapon_native_tiles[who],m.tiles,sizeof(weapon_native_tiles[who]));
        weapon_tiles_hidden[who]=1;
        fprintf(stderr,"[som-ai] WEAPON %s: hidden art in the loaded state, kept copy rebuilt from the ROM (%s)\n",
                som_party_names[who],som_weapon_types[hero[0x1E4]&7u]);
    }
}
RETRO_API bool retro_unserialize(const void *data,size_t size){
    reset_sleep=0;
    som_clone_pending=NULL;som_clone_shown=0xffffu;
    native_move_handoff.frames=0;
    if(som_flight.active)som_flight_end(som_live_wram());
    if(som_nimbus_any())som_nimbus_land_all(som_live_wram());
    ally_order.until=0;
    som_prt_flush(&perk_rt);som_time_reset(&temporal);
    memset(revivals,0,sizeof(revivals));
    memset(attack_dirs,0,sizeof(attack_dirs));      /* no stale directional request after a load */
    memset(arsenal,0,sizeof(arsenal));
    memset(rescue_ready,0,sizeof(rescue_ready));
    load_backend();
    const size_t core=backend_retro_serialize_size?backend_retro_serialize_size():0;
    /* after the progression trailer: [environment] [world], each optional */
    const size_t base=core+SOM_PROG_TRAILER_SIZE;
    const uint8_t *bytes=(const uint8_t*)data;
    size_t world_at=0;
    if(core&&data&&size>base){
        if(som_world_state_at(bytes+base,size-base))world_at=base;
        else if(size>base+SOM_ENV_SAVE_SIZE&&som_world_state_at(bytes+base+SOM_ENV_SAVE_SIZE,size-base-SOM_ENV_SAVE_SIZE))
            world_at=base+SOM_ENV_SAVE_SIZE;
    }
    const int have_environment=size==base+SOM_ENV_SAVE_SIZE||world_at==base+SOM_ENV_SAVE_SIZE;
    if(core&&data&&(size==base||have_environment||world_at)){
        if(!backend_retro_unserialize(data,core))return false;
        som_environment_clear();
        som_weapon_tiles_reconcile(som_live_wram());
        const uint8_t *ram=environment_enabled&&have_environment?som_live_wram():NULL;
        if(ram&&ram[0xE4]==1u&&ram[0xE6]==0x0fu&&!ram[0xF1])
            som_env_load(&environment,ram,prog_rom,(uint32_t)frame_number,
                            (const uint8_t*)data+core+SOM_PROG_TRAILER_SIZE);
        SomProgress loaded;
        if(som_prog_trailer_read((const uint8_t*)data+core,&loaded)==SOM_PROG_OK){
            if(disciplines.classless&&!loaded.classless)som_disc_init_keep();
            prog=loaded;som_prog_to_disc(&prog,&disciplines);som_perk_prog_restore(&prog);
            som_look_restore(&prog,0);
            prog_session_first=0;prog_was_field=1;
            fprintf(stderr,"[som-ai] PROGRESS restored from the save state (slot %u)\n",
                    prog.slot<SOM_PROG_SLOTS?prog.slot+1u:0u);
        }else fprintf(stderr,"[som-ai] PROGRESS trailer of the save state unreadable\n");
        if(world_at){
            const size_t gens_at=som_generals_state_find(bytes,size,world_at);
            som_world_state_read(bytes+world_at,(gens_at?gens_at:size)-world_at);
            if(gens_at)som_generals_state_read(bytes+gens_at,size-gens_at);
            else if(ecology_on||generals_on)
                fprintf(stderr,"[som-ai] GENERALS this save state has none: generals kept\n");
        }
        else if(on_turbo&&test_enabled)
            fprintf(stderr,"[som-ai] WORLD this save state has no world: world kept as it was\n");
        {   /* restored on a load screen: its end is a load */
            const uint8_t *ram=som_live_wram();
            world_seen_load_screen=ram&&ram[0xE4]==0u;
        }
        return true;
    }
    const bool loaded=backend_retro_unserialize&&backend_retro_unserialize(data,size);
    if(loaded){som_environment_clear();som_weapon_tiles_reconcile(som_live_wram());}
    return loaded;
}
static char som_auto_state_path[1024];
static void som_auto_state_path_set(const char *rom){
    som_auto_state_path[0]=0;
    const char *off=getenv("FLXTR_SOM_AUTO_STATE");
    if(!rom||!*rom||(off&&!strcmp(off,"0")))return;
    const char *slash=strrchr(rom,'/'),*dot=strrchr(rom,'.');
    size_t stem=dot&&(!slash||dot>slash)?(size_t)(dot-rom):strlen(rom);
    if(stem+12u>=sizeof(som_auto_state_path))return;
    memcpy(som_auto_state_path,rom,stem);
    memcpy(som_auto_state_path+stem,".state.auto",12u);
}
static int som_save_auto_state(void){
    if(!game_loaded||!som_auto_state_path[0]||!backend_retro_serialize_size||
       !backend_retro_serialize)return 0;
    const size_t size=retro_serialize_size();
    void *data=size?malloc(size):NULL;
    if(!data)return 0;
    char temp[sizeof(som_auto_state_path)+16];
    snprintf(temp,sizeof(temp),"%s.flxtr-full",som_auto_state_path);
    int ok=retro_serialize(data,size);
    FILE *out=ok?fopen(temp,"wb"):NULL;
    ok=out&&fwrite(data,1,size,out)==size;
    if(out){ok=fflush(out)==0&&ok;if(ok)fsync(fileno(out));ok=fclose(out)==0&&ok;}
    free(data);
    if(!ok){
        unlink(temp);
        fprintf(stderr,"[som-ai] AUTO-STATE not written: %s\n",temp);
        return 0;
    }
    const pid_t parent=getpid();
    const pid_t child=fork();
    if(child==0){
        if(fork()!=0)_exit(0);              /* the grandchild is reparented */
        setsid();
        const struct timespec tenth={0,100000000L};
        for(unsigned i=0;i<300u&&kill(parent,0)==0;i++)nanosleep(&tenth,NULL);   /* <= 30 s */
        rename(temp,som_auto_state_path);
        _exit(0);
    }
    if(child>0)waitpid(child,NULL,0);
    else rename(temp,som_auto_state_path);  /* no fork: install now */
    fprintf(stderr,"[som-ai] AUTO-STATE %lu bytes -> %s (after RetroArch exits)\n",
            (unsigned long)size,som_auto_state_path);
    return 1;
}
RETRO_API void retro_unload_game(void){
    environment_enabled=0;som_environment_clear();
    som_clones_enabled=0;som_clone_pending=NULL;som_clone_shown=0xffffu;
    if(som_flight.active)som_flight_end(som_live_wram());
    if(som_nimbus_any())som_nimbus_land_all(som_live_wram());
    som_sprite_close();
    if(npc_work.active){
        size_t ram_size=0;
        uint8_t *ram=som_npc_ram(&ram_size);
        som_npc_work_end(&npc_work,ram&&ram_size==SOM_WRAM_SIZE?ram:NULL);
    }
    som_save_auto_state();
    som_world_file_save_due(1);
    som_xp_flush(1);
    som_net_pad_close(&net_pad);net_pad_was_active=0;
    armed=0;autonomous_mode=0;game_loaded=0;
    ring_ai_enabled=0;ring_ai_pending=0;
    weapon_gfx_verified=0;
    unlink(wram_file);unlink(wram_temp_file);unlink(hot_file);unlink(ring_ai_file);unlink(message_file);
    unlink(familiar_file);familiar.slot=familiar.target=-1;familiar_pending=0;
    familiar_carry.valid=0;familiar_undead=0;last_kill_species=-1;
    som_tk_reset(&telekinesis);telekinesis_ready=0;memset(rescue_ready,0,sizeof(rescue_ready));tk_object=0;
    weapon_trace_on=0;som_weapon_trace_reset();
    unlink(npc_command_file);
    memset(&overlay,0,sizeof(overlay));
    undo_ready=0;
    if(backend_unload_game)backend_unload_game();
}
static void som_familiar_publish(void){
    if(familiar.slot<0){unlink(familiar_file);return;}
    FILE *out=fopen(familiar_file,"w");
    if(!out)return;
    fprintf(out,"%d\n",familiar.slot+1);
    fclose(out);
}
static void som_familiar_bind(void){
    if(!familiar_pending||last_clone_target<0)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    familiar_pending=0;
    familiar.slot=last_clone_target;familiar.target=-1;familiar.last_strike=0;
    familiar.map=ram?(unsigned)(ram[0xDC]|ram[0xDD]<<8):0;
    if(ram){
        som_familiar_tint((uint8_t*)ram+SOM_MONSTER_PALETTE+
                          (unsigned)familiar.slot*SOM_MONSTER_PALETTE_SIZE);
        /* 7E:DFA0 + slot * 0x20 is palette row 5 + slot's shadow; the
         * screen shows 7E:0700 + row * 32 (547ff5e). A native-controlled
         * monster is never repainted, so its tint only showed after a hit
         * flash copied the shadow over (headless 2026-11-23: stayed yellow). */
        if(familiar_is_native_control)
            memcpy((uint8_t*)ram+SOM_MIND_WORKING_ROW(familiar.slot),
                   ram+SOM_MONSTER_PALETTE+(unsigned)familiar.slot*SOM_MONSTER_PALETTE_SIZE,
                   SOM_MONSTER_PALETTE_SIZE);
        som_familiar_save(&familiar_carry,ram,familiar.slot);
        /* Translate the original source monster's captured graphics into
         * the destination slot; never capture the just-cloned target's VRAM. */
        if(!familiar_is_native_control&&clone_source_art.has_vram){
            familiar_carry.has_vram=1;
            familiar_carry.tile_count=clone_source_art.tile_count;
            memcpy(familiar_carry.tile_id,clone_source_art.tile_id,
                   sizeof(familiar_carry.tile_id));
            memcpy(familiar_carry.tile_data,clone_source_art.tile_data,
                   sizeof(familiar_carry.tile_data));
            memcpy(familiar_carry.source_frame_tile,clone_source_art.source_frame_tile,
                   sizeof(familiar_carry.source_frame_tile));
        }
        if(!familiar_is_native_control)
            som_familiar_reapply(&familiar_carry,(uint8_t*)ram,som_vram());
        fprintf(stderr,"[som-ai] FAMILIAR source art: %u native VRAM tiles\n",
                familiar_carry.tile_count);
    }
    som_familiar_publish();
    som_overlay_say(&overlay,"^A familiar joins you!",SOM_MESSAGE_FRAMES);
    fprintf(stderr,"[som-ai] FAMILIAR bound to monster slot %d\n",familiar.slot+1);
    /* A Necromancer's familiar is always one of the undead, whatever raised
     * it (X, the AI's summon_familiar, a re-forming on a new map): the
     * species it was decides which (player, 2026-11-26: "necromancer should
     * only raise undead ... regular monsters that are raised should become
     * this"). */
    if(ram&&!familiar_undead&&!familiar_is_native_control&&som_actor_class()==SOM_DISC_NECRO&&familiar.slot>=0)
        familiar_undead=som_undead_for(ram[0xE600u+0x200u*(unsigned)familiar.slot+0x180u]);
    if(familiar_undead)som_familiar_raise_undead((uint8_t*)ram,familiar.slot);
}
static int som_summon_boss(void){
    if(familiar.slot>=0||familiar_carry.valid){
        fprintf(stderr,"[som-ai] SUMMON refused: a familiar is already with you\n");return 0;
    }
    const uint8_t *ram=backend_retro_get_memory_data?
        (const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM):NULL;
    if(!som_summon_allowed(ram)){
        som_overlay_say(&overlay,"^Only summoners can summon",SOM_MESSAGE_FRAMES);
        fprintf(stderr,"[som-ai] SUMMON refused: the leader is not a summoner\n");return 0;
    }
    FILE *in=fopen(summon_file,"rb");
    if(!in){fprintf(stderr,"[som-ai] SUMMON refused: no %s\n",summon_file);return 0;}
    static SomFamiliarCarry loaded;
    memset(&loaded,0,sizeof(loaded)); /* old packages have no VRAM capture */
    loaded.painted_slot=-1;
    size_t got=fread(loaded.object,1,sizeof(loaded.object),in);
    got+=fread(loaded.tiles,1,sizeof(loaded.tiles),in);
    got+=fread(loaded.palette,1,sizeof(loaded.palette),in);
    int extra=fgetc(in)!=EOF;
    fclose(in);
    if(got!=sizeof(loaded.object)+sizeof(loaded.tiles)+sizeof(loaded.palette)||extra||
       loaded.object[0]!=1||loaded.object[0x180]>=0x80){
        fprintf(stderr,"[som-ai] SUMMON refused: %s is not a monster package\n",summon_file);
        return 0;
    }
    if(!som_take_undo())return 0;
    som_familiar_tint(loaded.palette);
    loaded.valid=1;
    familiar_carry=loaded;familiar_arrived=0;familiar_pending=0;
    som_overlay_say(&overlay,"^A summon answers your call!",SOM_MESSAGE_FRAMES);
    fprintf(stderr,"[som-ai] SUMMON monster id %u is coming; undo with undo_spawn\n",
            (unsigned)loaded.object[0x180]);
    return 1;
}
static uint8_t *som_vram(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_VIDEO_RAM)<0x10000)return NULL;
    return (uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_VIDEO_RAM);
}
/* Runs the familiar each field frame; carries it to the next map. */
static void som_familiar_frame(void){
    if((familiar.slot<0&&!familiar_carry.valid)||!backend_retro_get_memory_data)return;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram||backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    if(ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0){            /* field only */
        familiar_arrived=0;
        return;
    }
    if(familiar.slot<0){                                          /* carried */
        if(!familiar_arrived)familiar_arrived=frame_number;
        if(frame_number-familiar_arrived<SOM_FAMILIAR_SETTLE_FRAMES)return;
        /* A summoned familiar takes the shape of a monster of this map: the
         * clone draws with art this map loaded. Remapping the home map's
         * tiles into a slot of another map drew a shadow and stray pixels
         * (headless 2026-11-23, map 130 -> 131). Where no monster lives
         * (towns) it waits, unseen, for the next map that has one. */
        if(familiar_carry.has_vram){
            if((frame_number-familiar_arrived)%30u)return;
            int live=0;
            for(unsigned k=0;k<3u;k++)
                live|=som_monster_live(ram+SOM_MONSTER_BASE+k*SOM_OBJECT_SIZE)&&
                      ram[SOM_MONSTER_BASE+k*SOM_OBJECT_SIZE+0x180u]<0x57u;
            if(!live)return;
            familiar_carry.valid=0;familiar_pending=1;
            if(som_clone_enemy()){
                som_familiar_bind();
                som_overlay_say(&overlay,"^Your familiar|takes a new shape",SOM_MESSAGE_FRAMES/2u);
                fprintf(stderr,"[som-ai] FAMILIAR re-formed on map %u (slot %d)\n",
                        familiar.map,familiar.slot+1);
                return;
            }
            familiar_pending=0;familiar_carry.valid=1;     /* try again later */
            return;
        }
        int slot=som_familiar_restore(&familiar_carry,ram,som_vram());
        if(slot<0)return;                                         /* wait for a slot */
        familiar.slot=slot;familiar.target=-1;familiar.last_strike=0;
        familiar.map=(unsigned)(ram[0xDC]|ram[0xDD]<<8);
        som_familiar_publish();
        if(familiar_undead)som_familiar_raise_undead(ram,slot);   /* the game loads its undead art here */
        fprintf(stderr,"[som-ai] FAMILIAR followed to map %u (slot %d)\n",familiar.map,slot+1);
        return;
    }
    const unsigned long strike_before=familiar.last_strike;
    int state=som_familiar_tick(&familiar,ram,frame_number);
    if(state==SOM_FAMILIAR_HERE&&familiar.last_strike!=strike_before&&familiar.target>=0)
        som_xp_give(SOM_DISC_SUMMONING,SOM_XP_FAMILIAR,
                    ram[0xE600u+0x200u*(unsigned)familiar.target+0x180u],SOM_XPK_FAMILIAR,
                    "familiar strike");
    if(state==SOM_FAMILIAR_HERE&&!familiar_is_native_control&&!familiar_undead)
        som_familiar_reapply(&familiar_carry,ram,som_vram()); /* own slot only */
    if(state==SOM_FAMILIAR_HERE){
        if(frame_number%60u==0)
            som_familiar_update_object(&familiar_carry,ram,familiar.slot);
        return;
    }
    som_familiar_publish();
    if(state==SOM_FAMILIAR_LEFT_MAP){
        familiar_arrived=0;
        if(familiar_is_native_control){
            familiar_carry.valid=0;
            familiar_is_native_control=0;
            mind_slot=-1;mind_until=0;
        }
        fprintf(stderr,"[som-ai] FAMILIAR follows the hero to the next map\n");
    }else{
        familiar_carry.valid=0;familiar_is_native_control=0;familiar_undead=0;
        fprintf(stderr,"[som-ai] FAMILIAR gone (died)\n");
    }
}
static void som_familiar_dismiss(void){
    if(familiar.slot<0||!backend_retro_get_memory_data)return;
    uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(ram){
        uint8_t *me=ram+SOM_MONSTER_BASE+(unsigned)familiar.slot*SOM_OBJECT_SIZE;
        me[0x182]=1;me[0x183]=0;me[0x1F1]=0xFF;    /* ends through its own death */
    }
    familiar.slot=familiar.target=-1;familiar_pending=0;familiar_carry.valid=0;familiar_undead=0;
    som_familiar_publish();
    fprintf(stderr,"[som-ai] FAMILIAR dismissed\n");
}
/* A clone request made while every slot was busy fires on the first frame
 * a slot is free (the game refills slots about 3 s after a kill). */
static void som_clone_tick(void){
    if(!clone_pending_until)return;
    if(frame_number>clone_pending_until){
        clone_pending_until=0;
        fprintf(stderr,"[som-ai] SPAWN refused: no monster slot came free\n");
        return;
    }
    if(som_clone_enemy()){clone_pending_until=0;som_familiar_bind();return;}
    if(!clone_no_slot){clone_pending_until=0;familiar_pending=0;}
}
/* Use floors from the original species record. WRAM contains the current
 * values on both fresh spawns and save-state loads, so repeated frames
 * and loading a scaled save cannot compound the bonuses. */
static void som_enemy_scale(uint8_t *enemy,const uint8_t *base,unsigned party_level){
    const unsigned level=party_level<97u?party_level+2u:98u;
    const unsigned delta=level>base[0]?level-base[0]:0u;
    if(enemy[0x181]<level)enemy[0x181]=(uint8_t)level;

    const unsigned native_hp=som_word(base+1);
    const unsigned current_max=som_word(enemy+0x184);
    const unsigned hp=som_word(enemy+0x182);
    unsigned target_hp=native_hp+(native_hp+2u)/3u+7u*delta;
    if(target_hp>9999u)target_hp=9999u;
    if(current_max&&hp&&hp<=current_max&&target_hp>current_max){
        som_put_word(enemy+0x182,(uint16_t)((hp*target_hp+current_max-1u)/current_max));
        som_put_word(enemy+0x184,(uint16_t)target_hp);
    }

    /* Combat recalculates attack as strength plus the active weapon row.
     * Raise strength too so switching attack animations keeps the bonus. */
    unsigned strength=base[4]+4u+delta*2u;
    if(strength>99u)strength=99u;
    const uint8_t *weapon=som_rom_at(0xD01000u+12u*enemy[0x1E3],12u);
    if(weapon&&enemy[0x1E3]>=72u){
        unsigned attack=strength+weapon[8];
        if(attack>255u)attack=255u;
        if(enemy[0x198]<attack)enemy[0x198]=(uint8_t)attack;
    }
    if(enemy[0x188]<strength)enemy[0x188]=(uint8_t)strength;
    for(unsigned stat=0;stat<2u;stat++){
        unsigned mind=base[6u+stat]+3u+delta;
        if(mind>99u)mind=99u;
        if(enemy[0x18Bu+stat]<mind)enemy[0x18Bu+stat]=(uint8_t)mind;
    }
    const unsigned defense=som_word(base+9)+2u+delta/2u;
    const unsigned magic_defense=som_word(base+12)+2u+delta/2u;
    if(som_word(enemy+0x1A5)<defense) som_put_word(enemy+0x1A5,(uint16_t)defense);
    if(som_word(enemy+0x1A8)<magic_defense) som_put_word(enemy+0x1A8,(uint16_t)magic_defense);
}

/* Goblin family: recolour warm skin-like shades in native BGR555 OBJ
 * palettes, preserving luminance, outlines, neutral metal and cool cloth.
 * Idempotent: green output no longer matches the warm-colour predicate. */
/* Experimental roaming population: reuse captured native goblin templates.
 * Only reinforce existing hostile maps, never towns or empty peaceful maps. */
static void som_goblin_patrol_frame(void){
    static SomRaid patrol;
    static SomFamiliarCarry bank[3];
    static unsigned initialized,map=0xffffu,tried;
    static unsigned long since,last;
    const char *on=getenv("FLXTR_SOM_GOBLIN_PATROLS");
    if(!on||strcmp(on,"1"))return;
    uint8_t *ram=som_field_ram();
    if(!ram)return;
    unsigned now=som_gen_map(ram);
    if(!initialized||frame_number<last){
        som_raid_reset(&patrol);memset(bank,0,sizeof(bank));
        initialized=1;map=0xffffu;
    }
    last=frame_number;
    if(patrol.active){
        if(raid.active)return;
        som_raid_tick(&patrol,ram,frame_number);return;
    }
    if(now!=map){map=now;tried=0;since=frame_number;}
    if(raid.active||familiar.slot>=0||!som_gen_field(ram))return;
    unsigned hostile=0,free_slots=0;
    for(int k=0;k<3;k++){
        uint8_t *o=som_gen_object(ram,k);
        if(o[0]!=1u){free_slots++;continue;}
        if(!som_gen_alive(o)||!som_gen_u16(o+0x182)||o[0x180]>=0x54u)continue;
        hostile++;
        unsigned id=o[0x180],b=id==6u?0u:id==11u?1u:id==14u?2u:3u;
        if(b<3u&&!bank[b].valid&&som_gen_u16(o+0x182)==som_gen_u16(o+0x184))
            som_familiar_save(&bank[b],ram,k);
    }
    if(tried||!hostile||!free_slots||frame_number-since<180ul)return;
    unsigned b=(now*17u+3u)%3u;
    for(unsigned j=0;j<3u&&!bank[b].valid;j++)b=(b+1u)%3u;
    if(!bank[b].valid)return;
    tried=1;
    /* One reinforcement per visit; leave remaining native slots untouched. */
    som_raid_reset(&patrol);
    patrol.carry[0]=bank[b];patrol.captured[0]=1;
    if(som_raid_start(&patrol,ram))
        fprintf(stderr,"[som-ai] GOBLIN patrol map %u species %02X\n",now,bank[b].object[0x180]);
}
static void som_goblin_appearance_frame(void){
    uint8_t *ram=som_field_ram();
    if(!ram||!som_rom)return;
    const char *off=getenv("FLXTR_SOM_GOBLIN_GREEN");
    if(off&&!strcmp(off,"0"))return;
    for(unsigned k=0;k<3u;k++){
        uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        unsigned species=o[0x180];
        if((species!=0x06u&&species!=0x0Bu&&species!=0x0Eu)||
           (int)k==familiar.slot||!som_bun_monster_alive(o)||!som_word(o+0x182))continue;
        uint8_t *pal=ram+SOM_MONSTER_PALETTE+k*SOM_MONSTER_PALETTE_SIZE;
        for(unsigned j=1;j<16u;j++){
            unsigned v=som_word(pal+2u*j),r=v&31u,g=(v>>5)&31u,b=(v>>10)&31u;
            if(r<8u||r<=g+2u||g<b||r<=b+4u)continue;
            unsigned lum=(2u*r+3u*g+b)/6u;
            unsigned nr=lum*3u/5u,ng=lum+3u,nb=lum*2u/5u;
            if(ng>31u)ng=31u;
            unsigned out=(v&0x8000u)|nr|(ng<<5)|(nb<<10);
            pal[2u*j]=(uint8_t)out;pal[2u*j+1u]=(uint8_t)(out>>8);
        }
    }
}
static void som_enemy_scaling_frame(void){
    uint8_t *ram=som_field_ram();
    if(!ram||!som_rom)return;
    unsigned party_level=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        if(hero[0]==1u&&som_word(hero+0x184)&&hero[0x181]<=98u&&hero[0x181]>party_level)
            party_level=hero[0x181];
    }
    for(unsigned slot=0;slot<3u;slot++){
        uint8_t *enemy=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        const unsigned species=enemy[0x180];
        if(species>=0x54u||(int)slot==familiar.slot||!som_bun_monster_alive(enemy)||
           !som_word(enemy+0x182)||!som_word(enemy+0x184))continue;
        int general=0;
        for(unsigned i=0;i<general_count;i++)
            if(generals_live[i].slot==(int)slot&&
               generals_live[i].map==(som_word(ram+0xDC)&0x1FFu))general=1;
        if(general)continue;
        {   /* camp members are held by som_eco_hold_levels instead */
            const SomEcoMember *mem=ecology_applied?som_eco_member_of(som_word(ram+0xDC)&0x1FFu,
                som_eco_actor_record(ram,slot),ecology_live,NULL):NULL;
            if(mem&&mem->to_kind==species)continue;
        }
        const uint8_t *base=som_rom_at(0xD01C00u+29u*species,29u);
        if(base&&som_word(base+1)&&base[0]<=98u)som_enemy_scale(enemy,base,party_level);
    }
}
/* Fighting-game tactics (src/som_enemy_tactics.h): observe the world, bend
 * the native monster AI's own moves and swing timing. Never controller
 * inputs, forced attacks, damage, teleports or target rewrites.
 * FLXTR_SOM_FIGHT_DIFFICULTY: classic, easy, normal (default), hard, expert;
 * independent of the HP/damage scaling. FLXTR_SOM_FIGHT_DEBUG=1 shows the
 * developer overlay; FLXTR_SOM_FIGHT_ARENA=<archetype> and
 * FLXTR_SOM_FIGHT_RANK=<rank> set every monster in Watts' arena. */
static int fight_debug,fight_arena_rank=-1;
static unsigned long fight_ticks;
static int som_fight_name(const char *s,const char *const *names,unsigned n){
    if(!s||!*s)return -1;
    for(unsigned i=0;i<n;i++){
        const char *a=s,*b=names[i];
        while(*a&&*b&&(*a|0x20)==(*b|0x20)){a++;b++;}
        if(!*a&&!*b)return (int)i;
    }
    return -1;
}
static void som_fight_set_level(unsigned level){
    const int arena=fight.arena_archetype;
    som_tac_reset(&fight,level);fight.arena_archetype=arena;
}
static void som_fight_configure(void){
    fight.arena_archetype=som_fight_name(getenv("FLXTR_SOM_FIGHT_ARENA"),som_arch_names,SOM_ARCH_COUNT);
    fight_arena_rank=som_fight_name(getenv("FLXTR_SOM_FIGHT_RANK"),som_rank_names,SOM_RANKS);
    {const char *env=getenv("FLXTR_SOM_FIGHT_DIFFICULTY");
     char saved[16]={0};
     FILE *in=env&&*env?NULL:fopen(fight_file,"r");
     if(in){if(!fgets(saved,sizeof(saved),in))saved[0]=0;fclose(in);
            saved[strcspn(saved,"\r\n")]=0;}
     som_fight_set_level(som_fight_parse(env&&*env?env:saved[0]?saved:NULL));
     gambits.fight_level=fight.level;}
    {const char *d=getenv("FLXTR_SOM_FIGHT_DEBUG");fight_debug=d&&*d&&strcmp(d,"0");}
    memset(general_habit_live,0,sizeof(general_habit_live));
    fight_ticks=0;
    fprintf(stderr,"[som-ai] FIGHT AI %s%s%s\n",som_fight_names[fight.level],
            fight.arena_archetype>0?", arena trains ":"",
            fight.arena_archetype>0?som_arch_names[fight.arena_archetype]:"");
}
/* Generals rank 1..5 map to Veteran..General; a general that has a nemesis
 * weapon and rank 4 or more is a Nemesis. */
static unsigned som_fight_general_rank(const SomGeneral *g){
    if(g->nemesis>=0&&g->rank>=4u)return SOM_RANK_NEMESIS;
    return g->rank>=SOM_RANK_GENERAL?SOM_RANK_GENERAL:g->rank;
}
/* ---- Darkness classes (som_stealth.h) ---- */
static void som_shade_start(uint8_t *ram){
    if(!som_energy_pay(SOM_SHADE_ENERGY,0u,"darkness"))return;
    const uint8_t *o=SOM_ACT(ram);
    som_shade_cast(&stealth,som_bun_u16(ram+0xDCu),(int)som_bun_u16(o+2),(int)som_bun_u16(o+4),frame_number);
    som_energy_spend(SOM_SHADE_ENERGY,0u);
    som_overlay_set(&overlay,"Darkness",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] DARKNESS cast by hero %u on map %u\n",som_actor,som_bun_u16(ram+0xDCu));
}
static void som_snuff_toggle(uint8_t *ram){
    /* the room's own candles and lanterns near the actor go out too, and stay
     * out (world objects, saved); the party's lanterns can be lit again */
    const uint8_t *act=SOM_ACT(ram);
    const unsigned world_out=world_loaded&&!stealth.snuffed?
        som_world_snuff(&world,som_bun_u16(ram+0xDCu),(int32_t)som_bun_u16(act+2),(int32_t)som_bun_u16(act+4),112):0u;
    if(world_out)fprintf(stderr,"[som-ai] LIGHTS %u put out by hero %u\n",world_out,som_actor);
    if(light_scene.target>=SOM_LIGHT_ONE){
        som_overlay_set(&overlay,world_out?"Lights out":"No lanterns lit here",SOM_MESSAGE_FRAMES/3u);
        return;
    }
    stealth.snuffed=!stealth.snuffed;stealth.snuff_map=som_bun_u16(ram+0xDCu);
    som_overlay_set(&overlay,stealth.snuffed?"Lanterns out":"Lanterns lit",SOM_MESSAGE_FRAMES/3u);
    fprintf(stderr,"[som-ai] LANTERNS %s\n",stealth.snuffed?"out":"lit");
}
/* Unaware monsters keep away from hidden heroes and hold their swing; the
 * first hit on one from hiding doubles. Every hero, not only the boy. */
static void som_stealth_frame(void){
    uint8_t *ram=som_field_ram();
    if(!ram||disciplines.open||som_manual_disciplines){   /* lighting shown or not: same gameplay */
        memset(stealth.unaware,0,sizeof(stealth.unaware));memset(stealth_hidden,0,sizeof(stealth_hidden));
        return;
    }
    const unsigned map=som_bun_u16(ram+0xDCu);
    int hidden[3];
    for(unsigned h=0;h<3u;h++){
        const uint8_t *o=ram+0xE000u+0x200u*h;
        const unsigned cls=som_disc_member_class(&disciplines,h);
        const int valid=o[0]==1u&&som_word(o+0x182);
        /* hysteresis: hide under SOM_STEALTH_HIDE, show again 30 above it */
        const int was=stealth_hidden[h];
        int now=valid&&som_stealth_hidden(&stealth,h,cls,frame_number);
        if(was&&valid&&som_stealth_class(cls)&&frame_number>=stealth.reveal_until[h]&&
           stealth.exposure[h]<SOM_STEALTH_HIDE+30u)now=1;
        if(now!=was){
            stealth_hidden[h]=(uint8_t)now;
            fprintf(stderr,"[som-ai] STEALTH hero %u %s (light %u)\n",h,now?"hidden":"seen",stealth.exposure[h]);
            if(h==som_actor)som_overlay_set(&overlay,now?"Hidden":"Seen",SOM_MESSAGE_FRAMES/4u);
        }
        hidden[h]=now;
    }
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if(!som_tac_foe_ok(m)||(int)k==familiar.slot){stealth.foe_hp[k]=0;stealth.unaware[k]=0;continue;}
        const unsigned hp=som_word(m+0x182);
        const int fx=(int)som_word(m+2),fy=(int)som_word(m+4);
        const int lost=stealth.foe_hp[k]&&hp<stealth.foe_hp[k];
        int d[3],near_hidden=-1,best=0x7FFF;
        for(unsigned h=0;h<3u;h++){
            const uint8_t *o=ram+0xE000u+0x200u*h;
            d[h]=-1;
            if(o[0]!=1u||!som_word(o+0x182)||(o[0x0B]&0x80u)!=(m[0x0B]&0x80u))continue;
            d[h]=som_tac_dist((int)som_word(o+2),(int)som_word(o+4),fx,fy);
            if(hidden[h]&&d[h]<best){best=d[h];near_hidden=(int)h;}
        }
        if(lost&&stealth.unaware[k]&&near_hidden>=0&&best<=64){
            const unsigned bonus=som_stealth_sneak_bonus(stealth.foe_hp[k]-hp);
            som_queue_damage(m,bonus);
            stealth.reveal_until[near_hidden]=frame_number+SOM_STEALTH_REVEAL;
            if((unsigned)near_hidden==som_actor)som_overlay_set(&overlay,"Sneak attack!",SOM_MESSAGE_FRAMES/3u);
            fprintf(stderr,"[som-ai] SNEAK ATTACK hero %d on monster %u +%u\n",near_hidden,k,bonus);
        }
        const int blind=som_shade_at(&stealth,map,fx,fy,frame_number)>128u;
        if(som_stealth_foe(&stealth,k,hidden,d,blind,lost,frame_number)&&!m[0x1C]&&!m[0x1F1]){
            if(m[0x1ED]<SOM_STEALTH_HOLD)m[0x1ED]=SOM_STEALTH_HOLD;      /* raised, never lowered */
            int tgt=-1,tb=0x7FFF;
            for(unsigned h=0;h<3u;h++)if(d[h]>=0&&d[h]<tb){tb=d[h];tgt=(int)h;}
            if(tgt>=0&&(m[6]||m[7])){                                    /* stop only the way toward */
                const uint8_t *o=ram+0xE000u+0x200u*(unsigned)tgt;
                const int vx=(m[6]&0x80u)?-(int)(m[6]&0x7Fu):(int)(m[6]&0x7Fu);
                const int vy=(m[7]&0x80u)?-(int)(m[7]&0x7Fu):(int)(m[7]&0x7Fu);
                const int dx=(int)som_word(o+2)-fx,dy=(int)som_word(o+4)-fy;
                if(vx&&((vx>0)==(dx>0)))m[6]=0;
                if(vy&&((vy>0)==(dy>0)))m[7]=0;
            }
        }
        stealth.foe_hp[k]=(uint16_t)hp;
    }
}
static void som_enemy_fight_frame(void){
    if(fight.level==SOM_FIGHT_CLASSIC)return;
    uint8_t *ram=som_field_ram();
    if(!ram||disciplines.open||som_manual_disciplines){fight.last_frame=0;return;}
    const uint64_t t0=PERF_NOW();
    SomTacHeroExtra extra[SOM_TAC_HEROES];
    memset(extra,0,sizeof(extra));
    for(unsigned who=0;who<SOM_TAC_HEROES;who++){
        const uint8_t *h=ram+0xE000u+0x200u*who;
        static const uint8_t reach[8]={24,28,28,34,48,96,80,80};
        const unsigned weapon=h[0x1E4]&7u;
        const SomWeaponStyle *st=som_style_of(&styles,som_disc_member_class(&disciplines,who),NULL);
        int r=reach[weapon]+(st&&st->weapon==weapon&&st->reach_bonus>0?st->reach_bonus:0);
        extra[who].reach=(uint8_t)(r>255?255:r);
        extra[who].guard=(uint8_t)som_guard_up(ram,who);
        extra[who].evade=(uint8_t)(evade_active&&som_actor==who);
    }
    {unsigned clones=0;for(unsigned i=0;i<SOM_BUN_COUNT;i++)clones+=bunshin.alive[i]?1u:0u;
     if(som_actor<SOM_TAC_HEROES)extra[som_actor].clones=(uint8_t)clones;}
    const unsigned map=som_word(ram+0xDC)&0x1FFu;
    const int arena=map==SOM_ARENA_MAP;
    for(unsigned s=0;s<SOM_TAC_FOES;s++)fight.rank[s]=SOM_RANK_COMMON;
    if(arena&&fight_arena_rank>=0)for(unsigned s=0;s<SOM_TAC_FOES;s++)fight.rank[s]=(uint8_t)fight_arena_rank;
    for(unsigned i=0;i<general_count;i++){
        const SomGeneralLive *l=&generals_live[i];
        if(generals_on&&l->slot>=0&&l->slot<(int)SOM_TAC_FOES)
            fight.rank[l->slot]=(uint8_t)som_fight_general_rank(&generals[i]);
    }
    {const int keep=fight.arena_archetype;
     if(!arena)fight.arena_archetype=-1;
     som_tac_frame(&fight,ram,extra,familiar.slot,frame_number);
     fight.arena_archetype=keep;}
    /* a general's habits, kept for its record when the encounter ends */
    for(unsigned i=0;i<general_count;i++){
        const SomGeneralLive *l=&generals_live[i];
        if(!generals_on||l->slot<0||l->slot>=(int)SOM_TAC_FOES)continue;
        const SomTacFoe *f=&fight.foe[l->slot];
        if(f->live&&f->species==generals[i].species)
            memcpy(general_habit_live[i],f->habit,sizeof(general_habit_live[i]));
    }
    PERF_ADD(SOM_PERF_TACTICS,t0);
    if(fight_debug){
        static uint8_t shown[SOM_TAC_FOES];
        for(unsigned k=0;k<SOM_TAC_FOES;k++){
            const SomTacFoe *f=&fight.foe[k];
            const uint8_t now=f->live?f->action:0xFF;
            if(now==shown[k])continue;
            shown[k]=now;
            if(f->live)fprintf(stderr,"[som-ai] FIGHT slot %u %02X %s %s %s -> %s, P%u %s, %s\n",k,f->species,
                som_arch_names[f->archetype],som_rank_names[f->rank],som_tac_temper(f,f->archetype),
                som_tac_action_names[f->action],f->target<SOM_TAC_HEROES?f->target+1u:0u,
                som_role_names[f->role],f->reason);
        }
    }
    if(fight_debug&&++fight_ticks>=1800u){
        fprintf(stderr,"[som-ai] FIGHT %s: %u decisions, %u native writes so far\n",
                som_fight_names[fight.level],(unsigned)fight.evals,(unsigned)fight.writes);
        fight_ticks=0;
    }
}
/* Bunshin deception (src/som_bunshin_deceive.h): every monster in sight of
 * the clone owner's figures goes for the nearest one; a clone it believes in
 * steers its own hops and holds its swing until it touches it (and the
 * clone explodes, som_bunshin_frame). Runs after the enemy tactics, so a
 * deceived monster follows the clone, not the tactic. */
static SomDeceive deceive;
static int deceive_live;
static int deceive_enabled=-1;            /* FLXTR_SOM_BUNSHIN_DECEIVE=0 turns it off */
static void som_bunshin_deceive_frame(void){
    if(deceive_enabled<0){const char *e=getenv("FLXTR_SOM_BUNSHIN_DECEIVE");deceive_enabled=!(e&&!strcmp(e,"0"));}
    uint8_t *ram=som_field_ram();
    const int on=deceive_enabled&&ram&&som_bun_alive(&bunshin)&&bunshin.map==som_bun_u16(ram+0xDC)&&
                 ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&!bunshin_shunshin;
    if(!on){
        if(deceive_live){som_deceive_clear(&deceive);deceive_live=0;}
        return;
    }
    if(!deceive_live){som_deceive_clear(&deceive);deceive_live=1;}
    const uint8_t *hero=ram+0xE000u+0x200u*bunshin_owner;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    SomDeceiveFigure clone[SOM_DECEIVE_CLONES];
    for(unsigned i=0;i<SOM_DECEIVE_CLONES;i++){
        clone[i].alive=i<SOM_BUN_COUNT&&bunshin.alive[i];
        clone[i].x=bunshin.x[i];clone[i].y=bunshin.y[i];
    }
    for(unsigned s=0;s<SOM_DECEIVE_FOES;s++){
        uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*s;
        if((int)s==familiar.slot||!som_bun_monster_alive(o)){deceive.belief[s]=SOM_DECEIVE_NONE;continue;}
        const int mx=(int)som_bun_u16(o+2),my=(int)som_bun_u16(o+4);
        const int b=som_deceive_decide(&deceive,s,mx,my,hx,hy,clone);
            if((uint8_t)b!=deceive.logged[s]&&b!=SOM_DECEIVE_NONE){
            deceive.logged[s]=(uint8_t)b;
            if(b>=0)fprintf(stderr,"[som-ai] BUNSHIN deceives slot %u (%02X): goes for clone %d at %d,%d\n",
                            s,o[0x180],b,clone[b].x,clone[b].y);
            else fprintf(stderr,"[som-ai] BUNSHIN slot %u (%02X) goes for the real %s\n",
                         s,o[0x180],som_party_names[bunshin_owner]);
        }
        SomDeceiveAct a;
        if(!som_deceive_act(&deceive,s,mx,my,hx,hy,clone,&a))continue;
        som_tac_steer(&fight,o,a.sx,a.sy);
        som_tac_hold_swing(&fight,&fight.foe[s],o,a.hold);
    }
}
/* A newly elected general remembers the heroes (at 3/4 strength). */
static void som_fight_general_elected(unsigned i){
    const SomGeneralLive *l=&generals_live[i];
    if(l->slot<0||l->slot>=(int)SOM_TAC_FOES)return;
    SomTacFoe *f=&fight.foe[l->slot];
    for(unsigned h=0;h<SOM_TAC_HEROES;h++)for(unsigned k=0;k<SOM_HABITS;k++){
        const unsigned v=generals[i].habit[h][k]*3u/4u;
        general_habit_live[i][h][k]=(uint8_t)v;
        if(f->live&&f->species==generals[i].species&&f->habit[h][k]<v)f->habit[h][k]=(uint8_t)v;
    }
}
/* The encounter ended: its habits join the general's long memory. */
static void som_fight_general_concluded(unsigned i){
    for(unsigned h=0;h<SOM_TAC_HEROES;h++)for(unsigned k=0;k<SOM_HABITS;k++){
        const unsigned old=generals[i].habit[h][k]*3u/4u,now=general_habit_live[i][h][k];
        generals[i].habit[h][k]=(uint8_t)(now>old?now:old);
    }
    memset(general_habit_live[i],0,sizeof(general_habit_live[i]));
}
/* Developer overlay: archetype, rank, action, target, role and reason over
 * each monster. Off unless FLXTR_SOM_FIGHT_DEBUG=1. */
static void som_fight_overlay(uint8_t *pixels,unsigned width,unsigned height,size_t pitch){
    if(!fight_debug||fight.level==SOM_FIGHT_CLASSIC||!som_overlay_field()||!backend_retro_get_memory_data||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    const uint32_t ink=som_overlay_color(pixel_format,160,255,200);
    for(unsigned s=0;s<SOM_TAC_FOES;s++){
        char lines[5][40];
        const unsigned n=som_tac_describe(&fight,s,lines,5);
        if(!n)continue;
        const uint8_t *o=ram+SOM_TAC_FOE_BASE+SOM_TAC_OBJECT*s;
        const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        const int x=(int16_t)(som_word(o+2)-som_word(ram+cam))-30;
        int y=(int16_t)(som_word(o+4)-som_word(ram+cam+2u))-o[0x45]-24-(int)n*8;
        if(x<-30||x>=256||y>=224)continue;
        for(unsigned k=0;k<n;k++,y+=8)
            if(y>=0)som_overlay_label(pixels,width,height,pitch,pixel_format,lines[k],x<0?0:x,y,0,ink);
    }
}
/* Clamp native attack displacement, not the animation or its damage stage.
 * Sample before retro_run and constrain the resulting ground position before
 * the next lock/orbit pass. Explicit proxy evades and teleports stay free. */
typedef struct {
    int x,y;
    uint8_t pose,layer,valid,free_move;
} SomComboPosition;
static int som_combo_attack_pose(unsigned pose){return pose==0x20u||pose==0x80u;}
static int som_combo_free_move(unsigned who){
    return who==som_actor&&(evade_active||blink_active||ukemi_draw.active||issen_active);
}
static unsigned som_combo_spacing(const uint8_t *hero,unsigned who){
    /* Leave a gap inside the native melee reach (24/28/28/34 px).
     * Ranged strings get a small collision gap, not an enforced retreat. */
    static const unsigned gap[8]={14,18,18,22,18,16,16,20};
    const unsigned weapon=hero[0x1E4];
    int n=weapon<8u?(int)gap[weapon]:14;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    const SomWeaponStyle *st=som_style_of(&styles,cls,NULL);
    if(st&&st->weapon==weapon&&st->reach_bonus>0)n+=st->reach_bonus/2;
    return (unsigned)n;
}
/* Return the last safe point on the actual movement segment. The original
 * distance is the lower limit if already too close: never push a stationary
 * hero backwards. The radial half-plane also catches a one-frame leap
 * completely through the enemy, even when its endpoint is outside the gap. */
static int som_combo_clamp_segment(int x,int y,int tx,int ty,unsigned gap,int *nx,int *ny){
    const int dx=*nx-x,dy=*ny-y;
    const int steps=abs(dx)>abs(dy)?abs(dx):abs(dy);
    if(!steps)return 0;
    const int64_t rx=(int64_t)x-tx,ry=(int64_t)y-ty;
    const int64_t initial=rx*rx+ry*ry;
    if(!initial)return 0;
    int64_t limit=(int64_t)gap*gap;
    if(initial<limit)limit=initial;
    int sx=x,sy=y;
    for(int i=1;i<=steps;i++){
        const int px=x+(int)((int64_t)dx*i/steps),py=y+(int)((int64_t)dy*i/steps);
        const int64_t ax=(int64_t)px-tx,ay=(int64_t)py-ty;
        if(ax*rx+ay*ry<=0||ax*ax+ay*ay<limit)break;
        sx=px;sy=py;
    }
    if(sx==*nx&&sy==*ny)return 0;
    *nx=sx;*ny=sy;return 1;
}
static unsigned som_combo_positions(const uint8_t *ram,SomComboPosition pos[SOM_PARTY_MEMBERS]){
    memset(pos,0,sizeof(*pos)*SOM_PARTY_MEMBERS);
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]||ram[0x7D]==1u)return 0x10000u;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        if(!som_ally_alive(hero))continue;
        pos[who]=(SomComboPosition){(int)som_word(hero+2),(int)som_word(hero+4),
            hero[0x01C],(uint8_t)(hero[0x0B]&0x80u),1,(uint8_t)som_combo_free_move(who)};
    }
    return som_word(ram+0xDC);
}
static void som_combo_spacing_after(uint8_t *ram,unsigned map,const SomComboPosition pos[SOM_PARTY_MEMBERS]){
    if(!ram||map!=som_word(ram+0xDC)||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]||ram[0x7D]==1u)return;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        uint8_t *hero=ram+0xE000u+0x200u*who;
        const SomComboPosition *p=&pos[who];
        if(!p->valid||p->free_move||som_combo_free_move(who)||!som_ally_alive(hero)||
           p->layer!=(hero[0x0B]&0x80u)||
           (!som_combo_attack_pose(p->pose)&&!som_combo_attack_pose(hero[0x01C])))continue;
        const uint8_t *target=som_combo_locked_enemy(ram,who);
        if(!target)continue;
        int nx=(int)som_word(hero+2),ny=(int)som_word(hero+4);
        /* Native contact owns a step already taken into an event marker. */
        if(som_move_event_at(ram,nx,ny,som_hero_place(hero))>=SOM_MOVE_EVENT_TILE)continue;
        if(!som_combo_clamp_segment(p->x,p->y,(int)som_word(target+2),(int)som_word(target+4),
                                    som_combo_spacing(hero,who),&nx,&ny))continue;
        if(!som_bun_path_open(ram,p->x,p->y,nx,ny,som_hero_place(hero))){nx=p->x;ny=p->y;}
        som_put_word(hero+2,(uint16_t)nx);som_put_word(hero+4,(uint16_t)ny);
    }
}
/* Bullet time (player, 2026-11-27: "on some blocks if lucky give bullet
 * time, especially on very low health ... a monk, samurai and ninjutsu
 * perk"; "but monk and the classes would be fast"): the world slows, the
 * heroes do not. After each frame the monsters lose every other frame of
 * their movement (put back where they stood) and of their attack gauge
 * (+0x1ED counts down half as fast), so they move and strike at half speed
 * while the game, the heroes and the music run as ever. */
/* ---- Inherited perks (src/som_perk_runtime.h, docs/SOM_PERK_ARCHITECTURE.md) ----
 * The proxy reports events where it already sees them (som_perk_hit,
 * som_perks_hero, som_perks_frame, Intercept, finishers) and carries out the
 * runtime's actions here, with the levers it already owns: pending damage
 * +0x1F1 (owed, so bonus damage is never a new hit), HP restore, heals,
 * class energy, the weapon gauge +0x1ED and time (src/som_temporal.h). */
static int som_perk_rt_field(const uint8_t *ram){
    return ram&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
}
static int som_perk_rt_boss(const uint8_t *m){return m[0x180]>=0x57u;}
static int som_perk_rt_alive(const uint8_t *m,int slot){
    return slot!=familiar.slot&&m[0]==1&&m[0x180]<0x80u&&som_word(m+0x182)!=0;
}
static SomEnergy *som_perk_rt_energy(unsigned who){
    return who&&who<SOM_PARTY_MEMBERS?&ally_tech[who-1u].en:&energy;
}
/* Which way a monster faces (+0x10 as for the heroes: 0 up, 1 down, 2 right,
 * 0x82 left), and whether the hero stands on its far side. */
static int som_perk_rt_behind(const uint8_t *o,const uint8_t *m){
    const int dx=(int)som_word(o+2)-(int)som_word(m+2),dy=(int)som_word(o+4)-(int)som_word(m+4);
    switch(m[0x10]&0x83u){
    case 0x00u:return dy>8;            /* faces up, hero below */
    case 0x01u:return dy<-8;           /* faces down, hero above */
    case 0x02u:return dx<-8;           /* faces right, hero left */
    case 0x82u:return dx>8;            /* faces left, hero right */
    default:return 0;
    }
}
static void som_perk_rt_fill(const uint8_t *ram,unsigned who,int slot,unsigned type,unsigned amount,SomPerkEv *ev){
    memset(ev,0,sizeof(*ev));
    ev->type=(uint8_t)type;ev->who=(uint8_t)who;ev->slot=(int8_t)slot;ev->amount=(uint16_t)(amount>0xFFFFu?0xFFFFu:amount);
    ev->frame=(uint32_t)frame_number;
    const uint8_t *o=ram+0xE000u+0x200u*who;
    ev->hp=(uint16_t)som_word(o+0x182);ev->hp_max=(uint16_t)som_word(o+0x184);
    ev->weapon=o[0x1E4];ev->charge=o[0x19B];
    ev->combo=(uint8_t)(who==som_pad1_member_in(ram)?(combo.hits>250u?250u:combo.hits):0u);
    ev->still_frames=perk_rt_still[who];
    const unsigned cls=som_disc_member_class(&disciplines,who);
    if(cls<SOM_DISCIPLINE_COUNT){
        const unsigned max=som_energy_max(disciplines.level[cls]);
        ev->energy_pct=(uint8_t)(max?som_perk_rt_energy(who)->energy[cls]*100u/max:0u);
    }
    uint32_t f=0;
    if(o[0x19B]&&!(o[0x1C]&0xA0u))f|=SOM_PFACT_CHARGING;
    if(temporal.world)f|=SOM_PFACT_BULLET_TIME;
    if(perk_quiet>=SOM_FIGHT_QUIET_FRAMES)f|=SOM_PFACT_OUT_OF_COMBAT;
    if(som_guard_up(ram,who))f|=SOM_PFACT_OWNER_GUARDING;
    if(familiar.slot>=0)f|=SOM_PFACT_FAMILIAR_ALIVE;
    if(som_time_owned(&temporal,who))f|=SOM_PFACT_OWN_TIME_EFFECT;
    const int ox=(int)som_word(o+2),oy=(int)som_word(o+4);
    int close=0;
    for(unsigned k=0;k<3u;k++){
        const uint8_t *e=ram+0xE600u+0x200u*k;
        if(som_perk_rt_alive(e,(int)k)&&abs((int)som_word(e+2)-ox)+abs((int)som_word(e+4)-oy)<=32)close=1;
    }
    if(!close)f|=SOM_PFACT_NO_MONSTER_CLOSE;
    for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++){
        const uint8_t *a=ram+0xE000u+0x200u*w;
        if(w==who||a[0]!=1||!som_word(a+0x182))continue;
        if(som_word(a+0x182)*2u<som_word(a+0x184)&&
           abs((int)som_word(a+2)-ox)+abs((int)som_word(a+4)-oy)<=32)f|=SOM_PFACT_ALLY_LOW_HP_NEAR;
    }
    if(slot>=0&&slot<3){
        const uint8_t *m=ram+0xE600u+0x200u*(unsigned)slot;
        const int mx=(int)som_word(m+2),my=(int)som_word(m+4);
        ev->target_id=m[0x180];ev->target_hp=(uint16_t)som_word(m+0x182);ev->target_max=(uint16_t)som_word(m+0x184);
        const long d=labs((long)(mx-ox))+labs((long)(my-oy));
        ev->dist=(uint16_t)(d>0xFFFF?0xFFFF:d);
        if(perk_rt_mon_state[slot]==0x40u)f|=SOM_PFACT_TARGET_STAGGERED;   /* before this hit */
        if(som_undead(m[0x180]))f|=SOM_PFACT_TARGET_UNDEAD;
        if(som_perk_rt_boss(m))f|=SOM_PFACT_TARGET_BOSS;
        if(ev->hp_max&&ev->target_max>=2u*ev->hp_max)f|=SOM_PFACT_TARGET_LARGE;
        if(perk_rt_attack_end[slot]&&frame_number-perk_rt_attack_end[slot]<=30ul&&m[0x1C]!=0x80u)
            f|=SOM_PFACT_TARGET_RECOVERING;
        const int behind=som_perk_rt_behind(o,m);
        if(behind)f|=SOM_PFACT_BEHIND;
        if(behind&&m[0x1C]!=0x80u)f|=SOM_PFACT_TARGET_UNAWARE;
        const unsigned speed=som_time_speed(&temporal,(unsigned)slot,m[0x180]);
        if(speed<100u)f|=SOM_PFACT_TARGET_SLOWED;
        if(!speed)f|=SOM_PFACT_TARGET_FROZEN;
        int alone=1;
        for(unsigned k=0;k<3u;k++){
            const uint8_t *e=ram+0xE600u+0x200u*k;
            if((int)k==slot||!som_perk_rt_alive(e,(int)k))continue;
            if(abs((int)som_word(e+2)-mx)+abs((int)som_word(e+4)-my)<=64)alone=0;
        }
        if(alone)f|=SOM_PFACT_TARGET_ISOLATED;
        for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++){
            const uint8_t *a=ram+0xE000u+0x200u*w;
            if(w==who||a[0]!=1||!som_word(a+0x182))continue;
            if(abs((int)som_word(a+2)-mx)+abs((int)som_word(a+4)-my)<=48)f|=SOM_PFACT_ALLY_NEAR_TARGET;
        }
        if(familiar.slot>=0&&familiar.slot<3){
            const uint8_t *fm=ram+0xE600u+0x200u*(unsigned)familiar.slot;
            if(abs((int)som_word(fm+2)-mx)+abs((int)som_word(fm+4)-my)<=48)f|=SOM_PFACT_ALLY_NEAR_TARGET;
        }
    }
    ev->facts=f;
}
static void som_perk_rt_emit(const uint8_t *ram,unsigned who,int slot,unsigned type,unsigned amount,unsigned depth){
    if(type==SOM_PEV_ATTACK_HIT&&!depth)som_super_hit(ram,who,slot,amount);
    if(!perks_enabled||!ram||who>=SOM_PARTY_MEMBERS||!perk_rt.hero[who].n)return;   /* bookkeeping too */
    SomPerkEv ev;som_perk_rt_fill(ram,who,slot,type,amount,&ev);
    ev.depth=(uint8_t)depth;
    if(type==SOM_PEV_ENEMY_KILLED&&slot>=0&&slot<3){
        /* the slot now holds the dead marker: judge the monster it was */
        const uint8_t id=perk_rt_species[slot];
        ev.target_id=id;ev.target_hp=0;
        ev.facts&=~(uint32_t)(SOM_PFACT_TARGET_BOSS|SOM_PFACT_TARGET_UNDEAD);
        if(id>=0x57u)ev.facts|=SOM_PFACT_TARGET_BOSS;
        if(som_undead(id))ev.facts|=SOM_PFACT_TARGET_UNDEAD;
    }
    if(som_prt_emit(&perk_rt,&ev)){
        char names[160];size_t n=0;names[0]=0;
        for(unsigned i=0;i<perk_rt.n_fired&&n+30u<sizeof(names);i++){
            const SomPerkDef *d=som_perk_def_by_id(perk_rt.fired_ids[i]);
            n+=(size_t)snprintf(names+n,sizeof(names)-n,"%s%s",i?", ":"",d?d->name:"?");
        }
        fprintf(stderr,"[som-ai] PERK %s %s fires: %s\n",som_party_names[who],som_perk_event_names[type],names);
    }
}
static unsigned som_perk_owe(uint8_t *m,unsigned slot,unsigned amount){
    if(slot>2u||!amount)return 0;
    if(frame_number-perk_owed_at[slot]>90ul)perk_owed[slot]=0;
    const unsigned room=0xFFu-m[0x1F1],added=amount<room?amount:room;
    perk_owed[slot]+=added;perk_owed_at[slot]=frame_number;
    m[0x1F1]=(uint8_t)(m[0x1F1]+added);
    return added;
}
/* The monster an action aims at, from the event's slot. */
static int som_perk_rt_aim(const uint8_t *ram,const SomPerkAction *a,int k,unsigned who){
    if(a->slot<0||a->slot>2)return -1;
    const uint8_t *base=ram+0xE600u+0x200u*(unsigned)a->slot;
    if(a->aim==SOM_PAT_SLOT)return som_perk_rt_alive(base,a->slot)&&base[0x180]==a->target_id?a->slot:-1;
    const int bx=(int)som_word(base+2),by=(int)som_word(base+4);
    const uint8_t *o=ram+0xE000u+0x200u*who;
    const int vx=bx-(int)som_word(o+2),vy=by-(int)som_word(o+4);
    const int radius=a->radius?(int)a->radius:64;
    int best=-1,best_d=0;
    for(int j=0;j<3;j++){
        if(j==a->slot||(k>=0&&j!=k))continue;
        const uint8_t *e=ram+0xE600u+0x200u*(unsigned)j;
        if(!som_perk_rt_alive(e,j))continue;
        const int dx=(int)som_word(e+2)-bx,dy=(int)som_word(e+4)-by,d=abs(dx)+abs(dy);
        if(d>radius)continue;
        if(a->aim==SOM_PAT_BEHIND_IN_LINE){
            if(dx*vx+dy*vy<=0)continue;                      /* not beyond it */
            const long cross=labs((long)dx*vy-(long)dy*vx),len=labs(vx)+labs(vy);
            if(len&&cross/len>16)continue;                   /* off the line */
        }
        if(best<0||d<best_d){best=j;best_d=d;}
    }
    return best;
}
/* own: the hit's own extra damage (part of that attack); anything else is a
 * perk's separate strike, and a kill by it is generated (depth 1). */
static void som_perk_rt_damage(uint8_t *ram,int k,unsigned who,unsigned amount,unsigned perk_id,int own,int quiet){
    uint8_t *m=ram+0xE600u+0x200u*(unsigned)k;
    const unsigned got=som_perk_owe(m,(unsigned)k,amount);
    if(!got)return;
    if(!own)perk_gen_frame[k]=frame_number?frame_number:1ul;
    perk_rt_hit_frame[k]=frame_number;perk_rt_hit_who[k]=who;
    if(!quiet)fprintf(stderr,"[som-ai] PERK+ %s %s: +%u on monster %d\n",som_party_names[who],
                      perk_id&&som_perk_def_by_id(perk_id)?som_perk_def_by_id(perk_id)->name:"bonus",got,k);
}
static void som_perk_rt_actions(uint8_t *ram){
    SomPerkAction act[SOM_PRT_ACTIONS];
    const unsigned n=som_prt_take(&perk_rt,act,SOM_PRT_ACTIONS);
    for(unsigned i=0;i<n;i++){
        const SomPerkAction *a=&act[i];
        const unsigned who=a->who<SOM_PARTY_MEMBERS?a->who:0u;
        uint8_t *o=ram+0xE000u+0x200u*who;
        const SomPerkDef *d=a->perk_id?som_perk_def_by_id(a->perk_id):NULL;
        const char *name=d?d->name:"bonus";
        switch(a->type){
        case SOM_PACT_DAMAGE:{
            const int k=som_perk_rt_aim(ram,a,-1,who);
            if(k>=0)som_perk_rt_damage(ram,k,who,a->amount,a->perk_id,a->bonus,0);
            break;
        }
        case SOM_PACT_REFUND:{
            if(a->slot<0||a->slot>2)break;
            uint8_t *m=ram+0xE600u+0x200u*(unsigned)a->slot;
            if(!som_perk_rt_alive(m,a->slot)||m[0x180]!=a->target_id)break;
            const unsigned hp=som_word(m+0x182),max=som_word(m+0x184);
            som_put_word(m+0x182,(uint16_t)(hp+a->amount>max?max:hp+a->amount));
            break;
        }
        case SOM_PACT_AREA: case SOM_PACT_STAGGER:{
            if(a->slot<0||a->slot>2)break;
            const int area=a->aim==SOM_PAT_AREA;
            for(int k=0;k<3;k++){
                if(!area&&k!=a->slot)continue;
                if(area&&a->exclude&&k==a->slot)continue;
                if(k!=a->slot){
                    SomPerkAction b=*a;b.aim=SOM_PAT_NEAREST_OTHER;
                    if(som_perk_rt_aim(ram,&b,k,who)!=k)continue;
                }else{
                    const uint8_t *m=ram+0xE600u+0x200u*(unsigned)k;
                    if(!som_perk_rt_alive(m,k)||m[0x180]!=a->target_id)continue;
                }
                som_perk_rt_damage(ram,k,who,a->type==SOM_PACT_STAGGER?1u:a->amount,a->perk_id,0,
                                   a->type==SOM_PACT_STAGGER);
                if(a->type==SOM_PACT_STAGGER)
                    fprintf(stderr,"[som-ai] PERK+ %s %s: monster %d staggers\n",som_party_names[who],name,k);
            }
            break;
        }
        case SOM_PACT_HEAL:
            if(o[0]==1&&som_word(o+0x182)&&a->amount){
                som_queue_heal(o,a->amount);
                fprintf(stderr,"[som-ai] PERK+ %s %s: heals %u\n",som_party_names[who],name,a->amount);
            }
            break;
        case SOM_PACT_PARTY_HEAL:
            for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++){
                uint8_t *h=ram+0xE000u+0x200u*w;
                if(h[0]==1&&som_word(h+0x182))som_queue_heal(h,som_word(h+0x184)*a->amount/100u+1u);
            }
            fprintf(stderr,"[som-ai] PERK+ %s %s: party heals %u%%\n",som_party_names[who],name,a->amount);
            break;
        case SOM_PACT_GIVE_BACK:
            if(o[0]==1&&som_word(o+0x182)){
                const unsigned hp=som_word(o+0x182),max=som_word(o+0x184);
                const unsigned now=hp+a->amount>max?max:hp+a->amount;
                som_put_word(o+0x182,(uint16_t)now);
                perk_hero_hp_prev[who]=now;
                fprintf(stderr,"[som-ai] PERK+ %s %s: %u HP given back\n",som_party_names[who],name,now-hp);
            }
            break;
        case SOM_PACT_ENERGY:{
            const unsigned cls=som_disc_member_class(&disciplines,who);
            if(cls>=SOM_DISCIPLINE_COUNT)break;
            SomEnergy *en=som_perk_rt_energy(who);
            const int max=(int)som_energy_max(disciplines.level[cls]);
            int v=(int)en->energy[cls]+(int16_t)a->amount;
            en->energy[cls]=(uint16_t)(v<0?0:v>max?max:v);
            break;
        }
        case SOM_PACT_GAUGE:
            if(o[0x1ED]){
                o[0x1ED]=(uint8_t)(o[0x1ED]-o[0x1ED]*(a->amount>100u?100u:a->amount)/100u);
                fprintf(stderr,"[som-ai] PERK+ %s %s: gauge refilled %u%%\n",som_party_names[who],name,a->amount);
            }
            break;
        case SOM_PACT_BULLET:
            if(!temporal.world){
                som_time_world(&temporal,a->frames);
                som_cam_bullet(&camera,a->frames/2u);
                som_overlay_say(&overlay,"^Bullet Time",SOM_MESSAGE_FRAMES/2u);
                fprintf(stderr,"[som-ai] PERK+ %s %s: bullet time %u frames\n",som_party_names[who],name,a->frames);
            }
            break;
        case SOM_PACT_BULLET_EXTEND:{
            const unsigned got=som_time_world_extend(&temporal,a->frames,a->amount?a->amount:180u);
            if(got)fprintf(stderr,"[som-ai] PERK+ %s %s: bullet time +%u\n",som_party_names[who],name,got);
            break;
        }
        case SOM_PACT_TIME:{
            if(a->slot<0||a->slot>2)break;
            for(int k=0;k<3;k++){
                if(a->aim!=SOM_PAT_AREA&&k!=a->slot)continue;
                const uint8_t *m=ram+0xE600u+0x200u*(unsigned)k;
                if(!som_perk_rt_alive(m,k))continue;
                if(k!=a->slot){SomPerkAction b=*a;b.aim=SOM_PAT_NEAREST_OTHER;if(som_perk_rt_aim(ram,&b,k,who)!=k)continue;}
                else if(m[0x180]!=a->target_id)continue;
                const int boss=som_perk_rt_boss(m);
                const unsigned frames=boss&&a->amount?a->amount:a->frames;
                if(som_time_apply(&temporal,(unsigned)k,a->speed,frames,who,m[0x180],boss))
                    fprintf(stderr,"[som-ai] PERK+ %s %s: monster %d at %u%% speed for %u frames\n",
                            som_party_names[who],name,k,a->speed,frames);
            }
            break;
        }
        case SOM_PACT_EXECUTE:{
            if(a->slot<0||a->slot>2)break;
            uint8_t *m=ram+0xE600u+0x200u*(unsigned)a->slot;
            if(!som_perk_rt_alive(m,a->slot)||m[0x180]!=a->target_id||som_perk_rt_boss(m))break;
            som_put_word(m+0x182,1u);
            som_perk_rt_damage(ram,a->slot,who,1u,a->perk_id,0,1);
            fprintf(stderr,"[som-ai] PERK+ %s %s: monster %d executed\n",som_party_names[who],name,a->slot);
            break;
        }
        case SOM_PACT_SAY:
            if(d&&d->feedback&&*d->feedback&&!perk_feedback_off&&!overlay.frames_left&&
               frame_number-perk_say_at>=90ul){
                char text[24];snprintf(text,sizeof(text),"^%s",d->feedback);
                som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/5u);
                perk_say_at=frame_number;
            }
            break;
        default:break;
        }
    }
}
static SomPerkUnlockView som_perk_rt_view(const uint8_t *ram,unsigned who){
    SomPerkUnlockView v;memset(&v,0,sizeof(v));
    v.level=disciplines.level;v.classless=disciplines.classless;
    v.held=who<3u?disciplines.held[who]:0u;
    v.hero_level=ram?(uint8_t)(ram[0xE000u+0x200u*who+0x181]+1u):1u;
    return v;
}
/* After a load: apply the rules once the heroes are on the field. */
static void som_perk_rt_revalidate(uint8_t *ram){
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const SomPerkUnlockView v=som_perk_rt_view(ram,who);
        const unsigned had=perk_rt.hero[who].n,dropped=som_prt_revalidate(&perk_rt,who,&v);
        if(had)fprintf(stderr,"[som-ai] PERKS %s: %u equipped, %u dropped (locked, unavailable or over capacity %u)\n",
                       som_party_names[who],had-dropped,dropped,som_prt_capacity(v.hero_level));
    }
}
/* A hit the class passives do not see (the lead's B-string moves). */
static void som_perk_rt_credit(uint8_t *ram,unsigned who,unsigned slot,unsigned drop){
    if(slot>2u||who>=SOM_PARTY_MEMBERS)return;
    if(frame_number-perk_owed_at[slot]>90ul)perk_owed[slot]=0;
    const unsigned ours=perk_owed[slot]<drop?perk_owed[slot]:drop;
    perk_owed[slot]-=ours;drop-=ours;
    if(!drop)return;
    perk_slot_drop[slot]=drop;perk_gen_frame[slot]=0;perk_rt_last_drop=drop;
    perk_rt_hit_frame[slot]=frame_number;perk_rt_hit_who[slot]=who;
    som_perk_rt_emit(ram,who,(int)slot,SOM_PEV_ATTACK_HIT,drop,0u);
}
/* Once a frame after the game ran: switches, stillness, monster attack
 * ends, the once-a-second passive, delayed damage, then the actions. */
static void som_perk_rt_frame(uint8_t *ram){
    if(!perks_enabled||!som_perk_rt_field(ram))return;
    if(perk_rt_revalidate){perk_rt_revalidate=0;som_perk_rt_revalidate(ram);}
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1)continue;
        const uint16_t x=som_word(o+2),y=som_word(o+4);
        if(x==perk_rt_x[who]&&y==perk_rt_y[who]){if(perk_rt_still[who]<0xFFFFu)perk_rt_still[who]++;}
        else perk_rt_still[who]=0;
        perk_rt_x[who]=x;perk_rt_y[who]=y;
        if(perk_rt_weapon[who]!=o[0x1E4]){
            if(perk_rt_weapon[who]!=0xFFu){
                /* the switch's monster: the locked one, else the nearest within 48 px */
                int slot=-1,best=49;
                const uint8_t *lock=som_combo_locked_enemy(ram,who);
                for(unsigned k=0;k<3u;k++){
                    const uint8_t *e=ram+0xE600u+0x200u*k;
                    if(!som_perk_rt_alive(e,(int)k))continue;
                    if(lock==e){slot=(int)k;break;}
                    const int d=abs((int)som_word(e+2)-(int)x)+abs((int)som_word(e+4)-(int)y);
                    if(d<best){best=d;slot=(int)k;}
                }
                som_perk_rt_emit(ram,who,slot,SOM_PEV_WEAPON_SWITCH,perk_rt_last_drop,0u);
            }
            else perk_rt.hero[who].weapon=o[0x1E4];
            perk_rt_weapon[who]=o[0x1E4];
        }
        if(frame_number%60ul==who)som_perk_rt_emit(ram,who,-1,SOM_PEV_FRAME_PASSIVE,0u,0u);
    }
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        const int live=som_perk_rt_alive(m,(int)k);
        if(perk_rt_live[k]&&!live&&(int)k!=familiar.slot&&perk_rt_hit_frame[k]&&
           frame_number-perk_rt_hit_frame[k]<=SOM_KILL_CREDIT_FRAMES){
            /* a kill by a perk's own damage is generated: depth 1 */
            som_perk_rt_emit(ram,perk_rt_hit_who[k]%SOM_PARTY_MEMBERS,(int)k,SOM_PEV_ENEMY_KILLED,
                             perk_slot_drop[k],perk_gen_frame[k]?1u:0u);
            perk_rt_hit_frame[k]=0;perk_gen_frame[k]=0;
        }
        perk_rt_live[k]=(uint8_t)live;
        if(live)perk_rt_species[k]=m[0x180];
        if(perk_rt_mon_state[k]==0x80u&&m[0x1C]!=0x80u)perk_rt_attack_end[k]=frame_number;
        perk_rt_mon_state[k]=m[0x1C];
        if(perk_rt_mon_id[k]!=m[0x180]){som_prt_forget_slot(&perk_rt,k);perk_rt_mon_id[k]=m[0x180];}
    }
    som_prt_tick(&perk_rt,(uint32_t)frame_number,temporal.world!=0);
    som_perk_rt_actions(ram);
}
/* Commands (harness and console; the perk menu uses the same calls):
 * perk_equip_W_ID, perk_unequip_W_ID, perk_clear_W, perks_pending_on/off,
 * perk_list. W = hero 0..2, ID = the perk's stable id. */
static int som_perk_rt_command(const char *command){
    unsigned who=0,id=0;char tail;
    uint8_t *ram=som_live_wram();
    if(sscanf(command,"perk_equip_%1u_%5u%c",&who,&id,&tail)==2&&who<SOM_PARTY_MEMBERS){
        const SomPerkUnlockView v=som_perk_rt_view(ram,who);
        const int r=som_prt_equip(&perk_rt,who,id,&v);
        const SomPerkDef *d=som_perk_def_by_id(id);
        fprintf(stderr,"[som-ai] PERKS %s equip %u %s: %s (%u/%u capacity)\n",som_party_names[who],id,
                d?d->name:"?",som_peq_names[r],som_prt_used(&perk_rt,who),som_prt_capacity(v.hero_level));
        return r==SOM_PEQ_OK;
    }
    if(sscanf(command,"perk_unequip_%1u_%5u%c",&who,&id,&tail)==2&&who<SOM_PARTY_MEMBERS){
        const int r=som_prt_unequip(&perk_rt,who,id);
        return r;
    }
    if(sscanf(command,"perk_clear_%1u%c",&who,&tail)==1&&who<SOM_PARTY_MEMBERS){
        som_prt_clear_hero(&perk_rt,who);return 1;
    }
    if(!strcmp(command,"perks_pending_on")||!strcmp(command,"perks_pending_off")){
        perk_rt.pending_ok=!strcmp(command,"perks_pending_on");
        fprintf(stderr,"[som-ai] PERKS pending-test perks %s\n",perk_rt.pending_ok?"allowed":"locked");
        return 1;
    }
    if(!strcmp(command,"perk_list")){
        for(unsigned w=0;w<SOM_PARTY_MEMBERS;w++){
            char line[160];
            som_prt_format(&perk_rt,w,line,sizeof(line));
            fprintf(stderr,"[som-ai] PERKS %s %s",som_party_names[w],line);
        }
        fprintf(stderr,"[som-ai] PERKS events %lu, activations %lu, dropped %lu/%lu, depth %lu, budget %lu\n",
                perk_rt.events,perk_rt.activations,perk_rt.dropped_actions,perk_rt.dropped_delayed,
                perk_rt.skipped_depth,perk_rt.skipped_budget);
        return 1;
    }
    return -1;
}
/* Iron Fist diagnostics (FLXTR_SOM_ROCK_LOG=1): one line when a Monk's
 * stand-in is armed for a new swing and one when the game broke the cell;
 * at most SOM_ROCK_LOG_MAX lines a session. Off in normal play. */
#define SOM_ROCK_LOG_MAX 64u
static void som_iron_fist_log(const uint8_t *ram,const SomMonkRockAlias *armed,unsigned broke){
    static int enabled=-1;
    static unsigned lines;
    static uint32_t last_cell[3];
    if(enabled<0){const char *e=getenv("FLXTR_SOM_ROCK_LOG");enabled=e&&*e&&*e!='0';}
    if(!enabled||!ram||lines>=SOM_ROCK_LOG_MAX)return;
    for(unsigned who=0;who<3u;who++){
        if(!armed->hero[who])continue;
        const SomEnvProbe *p=&armed->probe[who];
        const int done=(broke>>who)&1u;
        unsigned code=0,cell=0;
        for(unsigned i=0;i<p->count&&!cell;i++)
            if(done?ram[p->cell[i]]!=p->tile[i]:
               som_env_native_cuts(p->code[i],armed->stand_in[who])&&
               !som_env_native_cuts(p->code[i],armed->previous[who])){code=p->code[i];cell=p->cell[i];}
        if(!done&&cell==last_cell[who])continue;
        last_cell[who]=done?0u:cell;
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        fprintf(stderr,"[som-ai] ROCK %s %s: weapon type %u (row %u) needs %u for ground %02X at 7F:%04X -> %s\n",
                som_party_names[who],som_discipline_names[som_disc_member_class(&disciplines,who)],
                (unsigned)armed->previous[who],(unsigned)hero[0x1E3u],(unsigned)armed->stand_in[who],
                code,(unsigned)(cell&0xFFFFu),done?"broken by the game":"armed");
        if(++lines>=SOM_ROCK_LOG_MAX)return;
    }
}
static void som_bullet_world(uint8_t *ram){
    static int x[3],y[3];
    static uint8_t id[3];
    static unsigned map=0x10000u;
    if(!ram){som_time_reset(&temporal);map=0x10000u;return;}
    if(map!=som_word(ram+0xDC)){map=som_word(ram+0xDC);memset(id,0xFF,sizeof(id));}
    for(unsigned k=0;k<3u;k++){
        uint8_t *m=ram+0xE600u+0x200u*k;
        if(!som_bun_monster_alive(m)||!som_word(m+0x182)||(int)k==familiar.slot){id[k]=0xFFu;som_time_forget(&temporal,k);continue;}
        /* bullet time alone keeps its own rhythm; per-monster time effects
         * (perks) hold a slot at their own speed (src/som_temporal.h) */
        const int hold=som_time_hold(&temporal,k,m[0x180]);
        if(hold&&id[k]==m[0x180]){
            som_put_word(m+2,(uint16_t)x[k]);som_put_word(m+4,(uint16_t)y[k]);
            if(m[0x1ED]&&m[0x1ED]<0x7Fu)m[0x1ED]++;
        }
        x[k]=(int)som_word(m+2);y[k]=(int)som_word(m+4);id[k]=m[0x180];
    }
    (void)som_time_tick(&temporal);
}
RETRO_API void retro_run(void){
    if(!backend_run)load_backend();
    if(reset_sleep){
        som_reset_sleep_check();
        if(reset_sleep){backend_run();return;}
    }
    if(render_budget_enabled<0){
        const char *e=getenv("FLXTR_SOM_ADAPTIVE_RENDER");
        render_budget_enabled=!(e&&!strcmp(e,"0"));
    }
    const int budget_active=render_budget_enabled&&on_turbo&&test_enabled;
    const uint64_t budget_start=budget_active?som_prof_now():0;
    if(!budget_active)memset(&render_budget,0,sizeof(render_budget));
    const uint64_t perf_t0=som_perf_frame_begin(frame_number);
    som_priority_frame(frame_number);
    if(!direct_transport){
        som_check_trigger();
        som_check_npc_command();
        som_check_message();
    }
    som_npc_work_frame();
    som_clone_tick();
    som_familiar_frame();
    if(test_enabled&&on_turbo){som_enemy_scaling_frame();som_enemy_fight_frame();som_bunshin_deceive_frame();som_stealth_frame();}
    if(on_turbo){som_goblin_patrol_frame();som_goblin_appearance_frame();}
    som_generals_frame();
    /* No automatic hero VRAM caching: old monster-style snapshots garbled art. */
    if(test_enabled&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        som_weapon_gfx_verify_frame((const uint8_t*)
            backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(test_enabled&&on_turbo){
        som_super_support_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        som_town_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        som_class_supply_frame();
        som_ally_equip_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        som_quick_cast_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        som_mage_bolt_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),0);
    }
    if(test_enabled&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE){
        uint8_t *ram=(uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        som_style_frame(ram);
        som_throw_frame(ram);
    }
    if(test_enabled&&on_turbo)som_infinite_mp_frame();
    if(test_enabled&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        som_song_frame((const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(game_loaded&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        som_hero_palette_frame((uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(test_enabled&&on_turbo&&backend_retro_get_memory_data&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE)
        som_bunshin_frame((uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(test_enabled&&on_turbo){
        const uint16_t dpad=(uint16_t)((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|
                                       (1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT));
        if(disciplines.selected<SOM_DISCIPLINE_COUNT)
            som_energy_tick(&energy,disciplines.selected,disciplines.level[disciplines.selected],
                            !(last_physical_buttons&dpad));
        som_bash_tick();
        if(fuma.active)som_fuma_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(blink_active)som_blink_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(arena_enabled)som_arena_defeat(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(arena_enabled)som_arena_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(portals.count)som_portal_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(monk_glove_raised>=0||disciplines.selected==SOM_DISC_MARTIAL_ARTS)
            som_monk_glove(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(companion.active)som_companion_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        som_ally_tech_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if(flykick.active&&backend_retro_get_memory_data)
            som_flykick_frame(backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    }
    if(test_enabled&&on_turbo)som_hop_step();
    if(test_enabled&&on_turbo&&ukemi_draw.active&&backend_retro_get_memory_data)
        som_ukemi_frame((uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(test_enabled&&on_turbo){
        const uint64_t t=PERF_NOW();
        som_music_pump();
        PERF_ADD(SOM_PERF_PUMP,t);
    }
    som_xp_flush(0);
    if(pal_trace_on&&backend_retro_get_memory_data)
        som_pal_trace_frame((const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
    if(test_enabled&&on_turbo&&frame_number%SOM_MESSAGE_POLL_FRAMES==0u)
        recording=access(record_marker,F_OK)==0;
    som_auto_tick();
    if(armed&&!cancelled&&!completed&&game_loaded &&
       frame_number==start_frame+action_frames){
        completed=1;armed=0;
        fprintf(stderr,"[som-ai] COMPLETE %s at frame %lu; button sampled %lu times\n",
                som_action_name(active_action),frame_number,injected_queries);
    }
    const uint64_t perf_core=PERF_NOW();
    guard_hp=0;
    if(backend_retro_get_memory_data&&backend_retro_get_memory_size&&
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==SOM_WRAM_SIZE){
        const uint8_t *shadow=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
        if(shadow){memcpy(oam_shown,shadow+0x0800u,sizeof(oam_shown));oam_shown_valid=1;}
    }
    /* Borrow the live memory pointer once per emulation phase, not a
     * snapshot of its bytes. Every earlier ability's write remains visible.
     * Reacquire after backend_run: a backend may change its allocation. */
    const int turbo_test=test_enabled&&on_turbo;
    uint8_t *pre_ram=turbo_test?som_live_wram():NULL;
    SomComboPosition combo_pos[SOM_PARTY_MEMBERS];
    const unsigned combo_map=som_combo_positions(pre_ram,combo_pos);
    som_hero_pal_update(pre_ram);         /* which OBJ palette each hero uses on this map */
    if(sprite_atlas_loaded)som_sprite_prepare(pre_ram);
    som_heads_prepare();
    if(pre_ram){som_flight_frame(pre_ram);som_nimbus_party_frame(pre_ram);}
    const int environment_draw=environment_enabled&&som_environment_render_prepare();
    uint8_t *rock_ram=pre_ram;
    memset(&monk_rock_frame_alias,0,sizeof(monk_rock_frame_alias));
    if(turbo_test&&pre_ram&&pre_ram[0xE4]==1u&&pre_ram[0xE6]==0x0Fu&&
       pre_ram[0xD0]==0u&&pre_ram[0x7D]!=1u){
        uint8_t monk_slots=0;
        for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)
            if(som_disc_member_class(&disciplines,who)==SOM_DISC_MARTIAL_ARTS)
                monk_slots|=(uint8_t)(1u<<who);
        if(monk_slots)som_monk_rock_alias_begin(rock_ram,monk_slots,&monk_rock_frame_alias);
    }
    const SomMonkRockAlias rock_before=monk_rock_frame_alias;
    if(test_enabled&&on_turbo)som_world_frame_before();
    backend_run();
    som_iron_fist_log(rock_ram,&rock_before,
                      som_monk_rock_alias_end(rock_ram,&monk_rock_frame_alias));
    if(test_enabled&&on_turbo)som_world_frame_after();
    if(environment_draw)backend_environment_tiles(NULL,NULL,0,0);
    som_clone_after();
    if(environment_enabled)som_environment_frame();
    som_native_move_after();
    uint8_t *post_ram=(on_turbo||som_time_active(&temporal))?som_live_wram():NULL;
    if(turbo_test&&post_ram){som_flight_frame(post_ram);som_nimbus_party_frame(post_ram);}
    if(som_time_active(&temporal))som_bullet_world(post_ram);
    if(turbo_test)som_shuriken_throw(post_ram);
    if(turbo_test)som_combo_spacing_after(post_ram,combo_map,combo_pos);
    if(on_turbo)som_auto_target_frame(post_ram);
    som_guard_finish();
    som_pad2_guard_finish();
    if(turbo_test)som_revival_frame(post_ram);
    const uint64_t perf_core_us=perf_core?som_perf_now_us()-perf_core:0;
    if(test_enabled&&on_turbo){som_hit_puffs_frame();som_combo_frame();}
    if(turbo_test&&post_ram)som_arsenal_frame(post_ram);
    if(turbo_test&&post_ram){
        som_mage_bolt_frame(post_ram,1);
        som_style_after(post_ram);
    }
    if(style_dirty&&frame_number-style_saved_frame>=3600ul)som_styles_save();
    if(turbo_test&&post_ram){
        som_perks_frame(post_ram);
        som_whack_frame(post_ram);
    }
    if(turbo_test&&frame_number%30u==0u){som_prog_frame();som_unlock_frame(post_ram);}
    if(turbo_test)som_special_tick();
    if(turbo_test&&post_ram)
    {
        uint8_t *ram=post_ram;
        som_intercept_frame(ram);
        som_arsenal_run(ram,som_pad1_member_in(ram));
        som_monk_chain_frame(ram);
        som_string_swap(0);
        {   const unsigned p2=som_pad2_member(ram);
            if(p2<SOM_PARTY_MEMBERS&&arsenal[p2].queued){
                const unsigned keep=som_actor;som_actor=p2;p2_context=1;
                som_arsenal_run(ram,p2);
                p2_context=0;som_actor=keep;
            }
        }
        if(monk_chain_active&&monk_chain_who<SOM_PARTY_MEMBERS)
            som_pad2_string(ram,monk_chain_who,0,0);
        som_string_swap(0);
        if(ram&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0&&!som_town_plain(ram)){
            static unsigned long next[3];
            static unsigned flow_step[3];
            for(unsigned who=1;who<3u;who++){
                uint8_t *o=ram+0xE000u+0x200u*who;
                const unsigned cls=som_disc_member_class(&disciplines,who);
                som_string_context(who,0);
                som_monk_chain_frame(ram);
                if(who!=som_pad1_member_in(ram)&&who!=som_pad2_member(ram)&&cls==SOM_DISC_SWORD){
                    som_arsenal_ai(ram,who);
                    som_arsenal_run(ram,who);
                }
                if(who!=som_pad1_member_in(ram)&&who!=som_pad2_member(ram)&&
                   o[0]==1&&som_word(o+0x182)&&!som_status_locked(o)&&!o[0x2C]&&
                   !o[0x1C]&&(!next[who]||frame_number>=next[who]||next[who]-frame_number>120ul)){
                    int near=0;
                    for(unsigned k=0;k<3u;k++){
                        const uint8_t *m=ram+0xE600u+0x200u*k;
                        if((int)k!=familiar.slot&&som_bun_monster_alive(m)&&
                           !((m[0x0B]^o[0x0B])&0x80u)&&
                           som_combat_pair(&combat_perception,ram,who,k).manhattan<48)near=1;
                    }
                    if(near&&cls==SOM_DISC_SWORD&&!arsenal[who].queued&&!arsenal[who].swinging&&
                       frame_number>=arsenal[who].commit_until&&!som_arsenal_window(who)){
                        /* The AI Swordsman's opener: a crowd within reach takes the
                         * axe's sweep, a lone foe the rapier's string. */
                        unsigned crowd=0;
                        for(unsigned k=0;k<3u;k++)
                            if(som_arsenal_foe(ram,o,k)&&som_combat_pair(&combat_perception,ram,who,k).manhattan<56)crowd++;
                        if(crowd>=2u){
                            som_arsenal_queue(ram,who,&som_arsenal_plain[1],0);
                            fprintf(stderr,"[som-ai] ARSENAL %s opens on a crowd of %u: axe\n",som_party_names[who],crowd);
                            next[who]=frame_number+30ul;
                        }else if(som_equip_ally_weapon(ram,who,1u)==SOM_EQUIP_OK&&som_monk_chain_press(ram,who,0))
                            next[who]=frame_number+12ul;
                    }else if(near&&cls==SOM_DISC_MARTIAL_ARTS){
                        if(som_equip_ally_weapon(ram,who,o[0x1E4]==3u?3u:0u)==SOM_EQUIP_OK&&
                           som_monk_chain_press(ram,who,0))next[who]=frame_number+8ul;
                    }else if(near&&cls==SOM_DISC_WEAPON_FLOW){
                        const uint8_t *steps;const unsigned n=som_b_chain(cls,&steps);
                        if(n&&som_equip_ally_weapon(ram,who,steps[flow_step[who]%n])==SOM_EQUIP_OK){
                            o[0x1C]=0x20u;o[0x11]=0;o[0x30]=0xFF;
                            flow_step[who]=(flow_step[who]+1u)%n;
                            next[who]=frame_number+30ul;
                        }
                    }
                }
                som_string_context(who,0);
            }
        }
    }
    if(turbo_test&&post_ram&&cart_flip_y)
        som_cart_flip_after(post_ram);
    if(test_enabled&&on_turbo)som_evade_tick();
    if(test_enabled&&on_turbo)som_weapon_trace_frame();
    if(test_enabled&&on_turbo)som_ring_ai_tick();
    som_idle_tick();
    if(!direct_transport&&test_enabled&&on_turbo&&
       frame_number%(ring_ai_enabled||armed?SOM_WRAM_EXPORT_FRAMES:SOM_WRAM_IDLE_EXPORT_FRAMES)==0u){
        const uint64_t t=PERF_NOW();
        const int exported=som_export_wram();
        PERF_ADD(SOM_PERF_WRAM,t);
        if(!exported&&!wram_export_error_logged){
            wram_export_error_logged=1;
            fprintf(stderr,"[som-ai] WRAM export unavailable; live observer disabled\n");
        }
    }
    som_perf_frame_end(perf_t0,perf_core_us);
    if(budget_start){
        const unsigned old=render_budget.tier;
        som_render_budget_sample(&render_budget,(som_prof_now()-budget_start)/1000u);
        if(old!=render_budget.tier)
            fprintf(stderr,"[som-ai] adaptive render tier %u, mean %u us\\n",render_budget.tier,render_budget.ema_us);
    }
    frame_number++;
}

/* ---- New classes' X moves (see SOM_HOLY_AHEAD) ---------------------------- */
static void som_ahead(const uint8_t *hero,int distance,int *x,int *y){
    const unsigned facing=hero[0x010];
    int dx=0,dy=0;
    if(facing==0x02u)dx=1;else if(facing==0x82u)dx=-1;else if(facing==0x01u)dy=1;else dy=-1;
    *x=(int)som_bun_u16(hero+2)+dx*distance;*y=(int)som_bun_u16(hero+4)+dy*distance;
}
/* Acquires a *chest actor*, not a loose object ID or an NPC, leaving
 * its native opening, traps and rewards completely untouched. */
static int som_telekinesis_cast_raw(uint8_t *ram){
    if(som_actor_class()!=SOM_DISC_PSIONICS||!ram||!som_jutsu_free(ram))return 0;
    if(som_telekinesis_rescue(ram,som_actor,0))return 1;
    if(telekinesis.slot>=0){
        som_overlay_say(&overlay,"^Telekinesis|already pulling",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    if(frame_number<telekinesis_ready){
        som_overlay_say(&overlay,"^Telekinesis|recharging",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    if(tk_object){
        som_overlay_say(&overlay,"^Telekinesis|already pulling",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    if(!som_tk_begin_by(&telekinesis,ram,frame_number,som_actor)){
        /* no native chest: the nearest movable world object */
        const uint8_t *hero=ram+0xE000u+0x200u*som_actor;
        const unsigned map=som_bun_u16(ram+0xDC),layer=(hero[0x0B]&0x80u)?1u:0u;
        int ax=0,ay=0;som_ahead(hero,SOM_TK_OBJ_AHEAD,&ax,&ay);     /* delivered in front: in pickup reach */
        const uint32_t id=world_loaded?som_obj_tk_pick(&world,map,layer,ax,ay,SOM_TK_RANGE,SOM_TK_OBJ_STOP):0u;
        SomWorldObject *o=id?som_world_find(&world,id):NULL;
        if(!o){
            som_overlay_say(&overlay,"^Telekinesis|nothing in reach",SOM_MESSAGE_FRAMES/2u);
            return 0;
        }
        tk_object=id;tk_object_start=frame_number;tk_object_source=som_actor;
        telekinesis_ready=frame_number+SOM_TK_COOLDOWN;
        som_bun_boom(bunshin_booms,(int)o->x,(int)o->y,1,frame_number);
        char name[48];som_world_name(o,name,sizeof(name));
        som_overlay_say(&overlay,"^Telekinesis!|pulling",SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] TELEKINESIS pulling object %lu (%s), map %u\n",(unsigned long)id,name,map);
        return 1;
    }
    telekinesis_ready=frame_number+SOM_TK_COOLDOWN;
    const uint8_t *chest=ram+0xE000u+0x200u*(unsigned)telekinesis.slot;
    som_bun_boom(bunshin_booms,(int)som_bun_u16(chest+2u),
                 (int)som_bun_u16(chest+4u),1,frame_number);
    som_overlay_say(&overlay,"^Telekinesis!|pulling treasure",SOM_MESSAGE_FRAMES/2u);
    fprintf(stderr,"[som-ai] TELEKINESIS pulling chest actor %d, map %u\\n",
            telekinesis.slot,telekinesis.map);
    return 1;
}
static void som_mind_release(uint8_t *ram){
    if(mind_slot<0)return;
    if(ram&&familiar.slot==mind_slot){
        memcpy(ram+SOM_MONSTER_PALETTE+(unsigned)mind_slot*SOM_MONSTER_PALETTE_SIZE,mind_palette,
               SOM_MONSTER_PALETTE_SIZE<sizeof(mind_palette)?SOM_MONSTER_PALETTE_SIZE:sizeof(mind_palette));
        memcpy(ram+SOM_MIND_WORKING_ROW(mind_slot),mind_palette,
               SOM_MONSTER_PALETTE_SIZE<sizeof(mind_palette)?SOM_MONSTER_PALETTE_SIZE:sizeof(mind_palette));
        familiar.slot=familiar.target=-1;familiar_carry.valid=0;
        som_familiar_publish();
        som_overlay_say(&overlay,"^The mind is free again",SOM_MESSAGE_FRAMES/2u);
    }
    fprintf(stderr,"[som-ai] MIND CONTROL ends (monster slot %d)\n",mind_slot+1);
    mind_slot=-1;mind_until=0;familiar_is_native_control=0;
}
static int som_class_x_raw(uint8_t *ram){
    if(som_actor_locked(ram))return 0;              /* see SOM_STATUS_LOCKED */
    const unsigned d=som_actor_class();
    if(!ram||d>=SOM_DISCIPLINE_COUNT)return 0;
    /* The binding classes: X again lets the bound one go (no cooldown). */
    const int binder=d==5u||d==SOM_DISC_SUMMONING||d==SOM_DISC_NECRO||d==SOM_DISC_PSIONICS;
    if(binder&&(familiar.slot>=0||familiar_carry.valid||mind_slot>=0)){
        if(mind_slot>=0)som_mind_release(ram);
        else som_familiar_dismiss();
        x_move_ready=frame_number+30ul;                 /* not straight back on the same press */
        som_overlay_say(&overlay,"^Released",SOM_MESSAGE_FRAMES/3u);
        fprintf(stderr,"[som-ai] BIND released by X\n");
        return 1;
    }
    if(frame_number<x_move_ready){
        som_overlay_say(&overlay,"^Not ready",SOM_MESSAGE_FRAMES/3u);return 0;
    }
    if(!som_jutsu_free(ram))return 0;
    uint8_t *hero=SOM_ACT(ram);
    const unsigned me=som_actor%SOM_PARTY_MEMBERS;
    if(d==SOM_DISC_HUNTER){
        if(!ammo_holy[me]){som_overlay_say(&overlay,"^No Holy Water",SOM_MESSAGE_FRAMES/3u);return 0;}
        ammo_holy[me]--;
        som_ahead(hero,SOM_HOLY_AHEAD,&holy_x,&holy_y);
        holy_until=frame_number+SOM_HOLY_FRAMES;x_move_ready=frame_number+SOM_HOLY_COOLDOWN;
        som_bun_boom(bunshin_booms,holy_x,holy_y,0,frame_number);
        char text[40];snprintf(text,sizeof(text),"^Holy Water!|%u left",(unsigned)ammo_holy[me]);
        som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] HOLY WATER at %d,%d, %u left\n",holy_x,holy_y,(unsigned)ammo_holy[me]);
        return 1;
    }
    if(d==SOM_DISC_ARTIFICER){
        if(bomb_at){som_overlay_say(&overlay,"^Bomb|already set",SOM_MESSAGE_FRAMES/3u);return 0;}
        if(!ammo_bombs[me]){som_overlay_say(&overlay,"^No bombs",SOM_MESSAGE_FRAMES/3u);return 0;}
        ammo_bombs[me]--;
        som_ahead(hero,SOM_BOMB_AHEAD,&bomb_x,&bomb_y);
        bomb_at=frame_number+SOM_BOMB_FUSE;x_move_ready=frame_number+SOM_BOMB_COOLDOWN;
        som_bun_boom(bunshin_booms,bomb_x,bomb_y,1,frame_number);
        {char text[40];snprintf(text,sizeof(text),"^Bomb!|%u left",(unsigned)ammo_bombs[me]);
         som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/2u);}
        fprintf(stderr,"[som-ai] BOMB set at %d,%d, %u left\n",bomb_x,bomb_y,(unsigned)ammo_bombs[me]);
        return 1;
    }
    if(familiar.slot>=0||familiar_carry.valid){
        som_overlay_say(&overlay,"^One ally at a time",SOM_MESSAGE_FRAMES/3u);return 0;
    }
    if(d==5u||d==SOM_DISC_SUMMONING){                   /* a familiar: summon / shadow pact */
        familiar_undead=0;
        familiar_pending=1;
        x_move_ready=frame_number+SOM_RAISE_COOLDOWN;
        som_overlay_say(&overlay,d==5u?"^Shadow Pact!":"^Summon!",SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] %s\n",d==5u?"SHADOW PACT":"SUMMON");
        if(som_clone_enemy()){som_familiar_bind();return 1;}
        if(clone_no_slot){clone_pending_until=frame_number+SOM_CLONE_WAIT_FRAMES;return 1;}
        familiar_pending=0;
        som_overlay_say(&overlay,"^Nothing to bind",SOM_MESSAGE_FRAMES/3u);
        return 0;
    }
    if(d==SOM_DISC_NECRO){
        if(!last_kill_frame||frame_number-last_kill_frame>SOM_RAISE_WINDOW){
            som_overlay_say(&overlay,"^Raise Dead|no fresh corpse",SOM_MESSAGE_FRAMES/3u);return 0;
        }
        familiar_pending=1;
        familiar_undead=som_undead_for(last_kill_species);
        x_move_ready=frame_number+SOM_RAISE_COOLDOWN;
        som_overlay_say(&overlay,"^Rise!",SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] RAISE DEAD (species 0x%02X -> %s)\n",
                last_kill_species<0?0u:(unsigned)last_kill_species,som_undead_name(familiar_undead));
        if(som_clone_enemy()){som_familiar_bind();return 1;}
        if(clone_no_slot){clone_pending_until=frame_number+SOM_CLONE_WAIT_FRAMES;return 1;}
        familiar_pending=0;
        return 0;
    }
    if(d==SOM_DISC_PSIONICS){
        const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
        int best=-1;long best_d=0;
        for(unsigned slot=0;slot<3u;slot++){
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
            if((int)slot==familiar.slot||!som_bun_monster_alive(m)||m[0x180]>=0x57u)continue;   /* no bosses */
            const long dist=labs((long)som_bun_u16(m+2)-hx)+labs((long)som_bun_u16(m+4)-hy);
            if(dist<=SOM_MIND_RANGE&&(best<0||dist<best_d)){best=(int)slot;best_d=dist;}
        }
        if(best<0){som_overlay_say(&overlay,"^Mind Control|no mind near",SOM_MESSAGE_FRAMES/3u);return 0;}
        memcpy(mind_palette,ram+SOM_MONSTER_PALETTE+(unsigned)best*SOM_MONSTER_PALETTE_SIZE,
               SOM_MONSTER_PALETTE_SIZE<sizeof(mind_palette)?SOM_MONSTER_PALETTE_SIZE:sizeof(mind_palette));
        familiar_is_native_control=1;clone_source_art.has_vram=0;
        familiar_pending=1;last_clone_target=best;familiar_undead=0;
        som_familiar_bind();
        mind_slot=best;mind_until=frame_number+SOM_MIND_FRAMES;
        x_move_ready=frame_number+SOM_MIND_COOLDOWN;
        som_overlay_say(&overlay,"^Mind Control!|it fights for you",SOM_MESSAGE_FRAMES/2u);
        fprintf(stderr,"[som-ai] MIND CONTROL: monster slot %d for %lu frames\n",best+1,SOM_MIND_FRAMES);
        return 1;
    }
    return 0;
}
static void som_class_x_frame(uint8_t *ram){
    if(tk_object){
        const uint8_t *hero=ram+0xE000u+0x200u*(tk_object_source%3u);
        const SomObjEnv env={ram,som_world_env_open,NULL};
        int ax=0,ay=0;som_ahead(hero,SOM_TK_OBJ_AHEAD,&ax,&ay);
        const int result=!som_tk_field(ram)||hero[0]!=1u||frame_number-tk_object_start>SOM_TK_MAX_FRAMES?-1:
            som_obj_tk_step(&world,tk_object,som_bun_u16(ram+0xDC),(hero[0x0B]&0x80u)?1u:0u,
                            ax,ay,SOM_TK_SPEED,SOM_TK_OBJ_STOP,&env);
        const SomWorldObject *o=som_world_find(&world,tk_object);
        if(result==1&&o&&frame_number%10u==0u)som_bun_boom(bunshin_booms,(int)o->x,(int)o->y,1,frame_number);
        if(result==2){
            som_overlay_say(&overlay,"^In reach",SOM_MESSAGE_FRAMES/2u);
            fprintf(stderr,"[som-ai] TELEKINESIS object %lu delivered to pickup range\n",(unsigned long)tk_object);
        }else if(result<0)fprintf(stderr,"[som-ai] TELEKINESIS object %lu stopped (wall, event or gone)\n",
                                  (unsigned long)tk_object);
        if(result!=1)tk_object=0;
    }
    if(telekinesis.slot>=0){
        const int slot=telekinesis.slot;
        const int result=som_tk_step(&telekinesis,ram,frame_number);
        if(result==1&&frame_number%10u==0u){
            const uint8_t *o=ram+0xE000u+0x200u*(unsigned)slot;
            som_bun_boom(bunshin_booms,(int)som_bun_u16(o+2u),
                         (int)som_bun_u16(o+4u),1,frame_number);
        }
        if(result==2){
            som_overlay_say(&overlay,"^Treasure in reach",SOM_MESSAGE_FRAMES/2u);
            fprintf(stderr,"[som-ai] TELEKINESIS chest delivered to pickup range\\n");
        }else if(result<0)fprintf(stderr,"[som-ai] TELEKINESIS stopped (obstacle or event)\\n");
    }
    const unsigned map=som_bun_u16(ram+0xDC);
    const int field=SOM_ACT(ram)[0x000]==1&&ram[0xE4]==1&&ram[0xE6]==0x0F&&ram[0xD0]==0;
    if(holy_until){
        if(frame_number>=holy_until||!field)holy_until=0;
        else if(!((holy_until-frame_number)%SOM_HOLY_TICK)){
            som_bun_boom(bunshin_booms,holy_x,holy_y,0,frame_number);
            for(unsigned slot=0;slot<3u;slot++){
                if((int)slot==familiar.slot)continue;
                const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
                if(som_bun_monster_alive(m)&&
                   som_bun_near((int)som_bun_u16(m+2),(int)som_bun_u16(m+4),holy_x,holy_y,
                                SOM_HOLY_REACH,SOM_HOLY_REACH))
                    som_class_damage(ram,slot,5u+disciplines.level[SOM_DISC_HUNTER]);
            }
        }
    }
    if(bomb_at&&frame_number>=bomb_at){
        bomb_at=0;
        if(field){
            const unsigned hit=som_bun_blast(ram,bomb_x,bomb_y,
                                             18u+2u*disciplines.level[SOM_DISC_ARTIFICER],familiar.slot);
            som_bun_boom(bunshin_booms,bomb_x,bomb_y,0,frame_number);
            som_bun_boom(bunshin_booms,bomb_x-12,bomb_y-8,0,frame_number);
            som_bun_boom(bunshin_booms,bomb_x+12,bomb_y+8,0,frame_number);
            fprintf(stderr,"[som-ai] BOMB went off: %u monster(s)\n",hit);
        }
    }
    for(unsigned i=0;i<SOM_MINES;i++){
        if(!mine_live[i])continue;
        if(mine_map[i]!=map){mine_live[i]=0;continue;}          /* left behind */
        if(!field)continue;
        if(som_bun_toucher(ram,mine_x[i],mine_y[i],SOM_MINE_TRIGGER,SOM_MINE_TRIGGER,
                           familiar.slot)<0){
            if(!(frame_number%60ul))som_bun_boom(bunshin_booms,mine_x[i],mine_y[i],1,frame_number);
            continue;
        }
        const unsigned hit=som_bun_blast(ram,mine_x[i],mine_y[i],
                                         24u+2u*disciplines.level[SOM_DISC_ARTIFICER],familiar.slot);
        som_bun_boom(bunshin_booms,mine_x[i],mine_y[i],0,frame_number);
        mine_live[i]=0;
        fprintf(stderr,"[som-ai] MINE went off: %u monster(s)\n",hit);
    }
    if(mind_until&&(frame_number>=mind_until||familiar.slot!=mind_slot))som_mind_release(ram);
}

/* ---- Lock-on targeting (the circle: src/som_lock_reach.h) ----------------- */
/* Strafing. The held D-pad splits into a part toward / away from the
 * target and a part across (round it). With an across part the game is
 * given the walking direction along the circle (8-way: its own walk
 * animation and wall stops), and after its frame the hero is pulled back
 * to the radius, at most SOM_LOCK_PULL px a frame, so the walk bends into
 * a circle. The way round is kept while the direction stays held (one
 * held direction circles all the way); a press mostly toward / away is a
 * plain walk, and the radius is then wherever he stands (never under
 * SOM_LOCK_MIN_RADIUS). */
#define SOM_LOCK_PULL 3
#define SOM_LOCK_MIN_RADIUS 20
static int lock_keep_radius,lock_orbit_sign,lock_last_x,lock_last_y;
static unsigned lock_stuck;               /* frames the circling walk went nowhere */
static uint16_t lock_orbit_dirs;
static int som_isqrt(long v){
    long r=0;while((r+1)*(r+1)<=v)r++;return (int)r;
}
static void som_lock_steer(uint8_t *ram,uint16_t dirs){
    lock_orbiting=0;lock_keep_radius=0;lock_dpad_out=0;lock_sf.armed=0;lock_sf.face=0;
    if(!dirs){lock_orbit_dirs=0;lock_orbit_sign=0;}
    if(!ram||lock_slot<0||ring_ai_enabled||evade_active||!dirs)return;
    if(lock_who>=SOM_PARTY_MEMBERS)return;
    const uint8_t *hero=ram+0xE000u+0x200u*lock_who;
    if(hero[0]!=1||hero[0x01C])return;                /* busy: the game ignores the pad */
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)lock_slot;
    const long vx=(long)som_bun_u16(m+2)-(long)som_bun_u16(hero+2);
    const long vy=(long)som_bun_u16(m+4)-(long)som_bun_u16(hero+4);
    const int dist=som_isqrt(vx*vx+vy*vy);
    if(dist<4)return;
    const int x=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?-1:0;
    const int y=(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:(dirs&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?-1:0;
    const long ux=vx*256/dist,uy=vy*256/dist;        /* toward the target, x256 */
    /* The way round is chosen when a direction is pressed and kept while it
     * stays held, so one held direction goes all the way round; a press
     * mostly toward / away is a plain walk that changes the radius. */
    /* Facing the target whatever the walk: the game walks toward it. */
    lock_sf.face=(uint16_t)(1u<<(labs(vx)>=labs(vy)?(vx>0?RETRO_DEVICE_ID_JOYPAD_RIGHT:RETRO_DEVICE_ID_JOYPAD_LEFT):
                                                  (vy>0?RETRO_DEVICE_ID_JOYPAD_DOWN:RETRO_DEVICE_ID_JOYPAD_UP)));
    lock_sf.pre_x=(int)som_bun_u16(hero+2);lock_sf.pre_y=(int)som_bun_u16(hero+4);lock_sf.armed=1;
    if(dirs!=lock_orbit_dirs||!lock_orbit_sign){
        const long r=x*ux+y*uy,t=-x*uy+y*ux;          /* toward / round, x256 */
        lock_orbit_dirs=dirs;
        lock_orbit_sign=labs(t)>=labs(r)?(t>0?1:-1):0;
    }
    if(!lock_orbit_sign){
        /* mostly toward / away: a straight walk (backing off still faces
         * it); the radius becomes wherever he ends up */
        lock_dpad_out=(uint16_t)(dirs&((1u<<RETRO_DEVICE_ID_JOYPAD_UP)|(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN)|
            (1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)));
        lock_orbiting=1;lock_keep_radius=0;
        return;
    }
    const int ts=lock_orbit_sign;
    const long ox=-uy*ts,oy=ux*ts;                    /* along the circle */
    const long ax=labs(ox),ay=labs(oy);
    uint16_t out=0;
    if(ax*5>ay*2)out|=(uint16_t)(1u<<(ox>0?RETRO_DEVICE_ID_JOYPAD_RIGHT:RETRO_DEVICE_ID_JOYPAD_LEFT));
    if(ay*5>ax*2)out|=(uint16_t)(1u<<(oy>0?RETRO_DEVICE_ID_JOYPAD_DOWN:RETRO_DEVICE_ID_JOYPAD_UP));
    /* Blocked on the diagonal (a tree line): slide on one axis, then the
     * other, so he goes along the obstacle instead of standing still. */
    if(lock_stuck>=2u&&(out&(out-1u))){
        const uint16_t h=(uint16_t)(out&((1u<<RETRO_DEVICE_ID_JOYPAD_LEFT)|(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT)));
        const int x_first=ax>=ay;
        out=((lock_stuck/8u)%2u==0u)==x_first?h:(uint16_t)(out&~h);
    }
    lock_dpad_out=out;lock_orbiting=1;lock_keep_radius=1;
}
/* After the game's frame: keep the radius while circling, else take it. */
static void som_lock_orbit_after(uint8_t *ram){
    if(lock_who>=SOM_PARTY_MEMBERS)return;
    uint8_t *hero=ram+0xE000u+0x200u*lock_who;
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)lock_slot;
    const long vx=(long)som_bun_u16(m+2)-(long)som_bun_u16(hero+2);
    const long vy=(long)som_bun_u16(m+4)-(long)som_bun_u16(hero+4);
    const int dist=som_isqrt(vx*vx+vy*vy);
    if(hero[0x01C]||som_combo_free_move(lock_who)){lock_orbiting=0;lock_keep_radius=0;lock_radius=0;lock_sf.armed=0;return;}
    if(lock_orbiting&&lock_sf.armed&&!evade_active){
        lock_sf.armed=0;
        const unsigned place=som_hero_place(hero);
        const int gx=(int)som_bun_u16(hero+2),gy=(int)som_bun_u16(hero+4);
        const int moved=abs(gx-lock_sf.pre_x)>abs(gy-lock_sf.pre_y)?abs(gx-lock_sf.pre_x):abs(gy-lock_sf.pre_y);
        /* The game's step took him onto a door / exit: the game owns it. */
        if(som_move_event_at(ram,gx,gy,place)==SOM_MOVE_CLEAR){
            if(moved>0&&moved<=6)lock_sf.step=moved;
            int step=moved>0&&moved<=6?moved:(lock_sf.step?lock_sf.step:2);
            const int ox=((lock_dpad_out&(1u<<RETRO_DEVICE_ID_JOYPAD_RIGHT))?1:0)-((lock_dpad_out&(1u<<RETRO_DEVICE_ID_JOYPAD_LEFT))?1:0);
            const int oy=((lock_dpad_out&(1u<<RETRO_DEVICE_ID_JOYPAD_DOWN))?1:0)-((lock_dpad_out&(1u<<RETRO_DEVICE_ID_JOYPAD_UP))?1:0);
            if(ox&&oy)step=(step*3+2)/4;               /* diagonal: about the same speed */
            int nx=lock_sf.pre_x+ox*step,ny=lock_sf.pre_y+oy*step;
            if(!som_bun_path_open(ram,lock_sf.pre_x,lock_sf.pre_y,nx,ny,place)){
                /* slide along the wall on one axis */
                if(ox&&som_bun_path_open(ram,lock_sf.pre_x,lock_sf.pre_y,lock_sf.pre_x+ox*step,lock_sf.pre_y,place)){
                    nx=lock_sf.pre_x+ox*step;ny=lock_sf.pre_y;
                }else if(oy&&som_bun_path_open(ram,lock_sf.pre_x,lock_sf.pre_y,lock_sf.pre_x,lock_sf.pre_y+oy*step,place)){
                    nx=lock_sf.pre_x;ny=lock_sf.pre_y+oy*step;
                }else{nx=lock_sf.pre_x;ny=lock_sf.pre_y;}
            }
            som_put_word(hero+2,(uint16_t)nx);som_put_word(hero+4,(uint16_t)ny);
        }
    }
    if(!lock_orbiting||!lock_keep_radius||!lock_radius){
        lock_radius=dist<SOM_LOCK_MIN_RADIUS?SOM_LOCK_MIN_RADIUS:dist;return;
    }
    if(dist<4||hero[0x01C]||evade_active)return;
    const int px=(int)som_bun_u16(hero+2),py=(int)som_bun_u16(hero+4);
    lock_stuck=px==lock_last_x&&py==lock_last_y?lock_stuck+1u:0u;
    lock_last_x=px;lock_last_y=py;
    int pull=dist-lock_radius;                        /* + : too far, step in */
    if(!pull)return;
    if(pull>SOM_LOCK_PULL)pull=SOM_LOCK_PULL;else if(pull<-SOM_LOCK_PULL)pull=-SOM_LOCK_PULL;
    const int hx=(int)som_bun_u16(hero+2)+(int)(vx*pull/dist);
    const int hy=(int)som_bun_u16(hero+4)+(int)(vy*pull/dist);
    if(!som_bun_spot_open(ram,hx,hy,som_hero_place(hero)))return;
    hero[2]=(uint8_t)hx;hero[3]=(uint8_t)(hx>>8);
    hero[4]=(uint8_t)hy;hero[5]=(uint8_t)(hy>>8);
}
static void som_lock_swap(int reset){
    static __typeof__(lock_slot) p2_lock_slot=-1;
    static unsigned long p2_lock_visual_start;
    static __typeof__(lock_identity) p2_lock_identity;
    static __typeof__(lock_who) p2_lock_who=SOM_PARTY_MEMBERS;
    static __typeof__(lock_orbiting) p2_lock_orbiting;
    static __typeof__(lock_radius) p2_lock_radius;
    static __typeof__(lock_dpad_out) p2_lock_dpad_out;
    static __typeof__(lock_map) p2_lock_map;
    static __typeof__(lock_keep_radius) p2_lock_keep_radius;
    static __typeof__(lock_orbit_sign) p2_lock_orbit_sign;
    static __typeof__(lock_last_x) p2_lock_last_x;
    static __typeof__(lock_last_y) p2_lock_last_y;
    static __typeof__(lock_stuck) p2_lock_stuck;
    static __typeof__(lock_orbit_dirs) p2_lock_orbit_dirs;
    static SomLockStrafe p2_lock_sf;
    if(reset){
        memset(&p2_lock_sf,0,sizeof(p2_lock_sf));
        p2_lock_slot=-1;p2_lock_visual_start=0;
        p2_lock_identity=0;
        p2_lock_who=SOM_PARTY_MEMBERS;
        p2_lock_orbiting=0;
        p2_lock_radius=0;
        p2_lock_dpad_out=0;
        p2_lock_map=0;
        p2_lock_keep_radius=0;
        p2_lock_orbit_sign=0;
        p2_lock_last_x=0;
        p2_lock_last_y=0;
        p2_lock_stuck=0;
        p2_lock_orbit_dirs=0;
        return;
    }
    {__typeof__(lock_slot) t=lock_slot;lock_slot=p2_lock_slot;p2_lock_slot=t;}
    {unsigned long t=lock_visual_start;lock_visual_start=p2_lock_visual_start;p2_lock_visual_start=t;}
    {__typeof__(lock_identity) t=lock_identity;lock_identity=p2_lock_identity;p2_lock_identity=t;}
    {__typeof__(lock_who) t=lock_who;lock_who=p2_lock_who;p2_lock_who=t;}
    {__typeof__(lock_orbiting) t=lock_orbiting;lock_orbiting=p2_lock_orbiting;p2_lock_orbiting=t;}
    {__typeof__(lock_radius) t=lock_radius;lock_radius=p2_lock_radius;p2_lock_radius=t;}
    {__typeof__(lock_dpad_out) t=lock_dpad_out;lock_dpad_out=p2_lock_dpad_out;p2_lock_dpad_out=t;}
    {__typeof__(lock_map) t=lock_map;lock_map=p2_lock_map;p2_lock_map=t;}
    {__typeof__(lock_keep_radius) t=lock_keep_radius;lock_keep_radius=p2_lock_keep_radius;p2_lock_keep_radius=t;}
    {__typeof__(lock_orbit_sign) t=lock_orbit_sign;lock_orbit_sign=p2_lock_orbit_sign;p2_lock_orbit_sign=t;}
    {__typeof__(lock_last_x) t=lock_last_x;lock_last_x=p2_lock_last_x;p2_lock_last_x=t;}
    {__typeof__(lock_last_y) t=lock_last_y;lock_last_y=p2_lock_last_y;p2_lock_last_y=t;}
    {__typeof__(lock_stuck) t=lock_stuck;lock_stuck=p2_lock_stuck;p2_lock_stuck=t;}
    {__typeof__(lock_orbit_dirs) t=lock_orbit_dirs;lock_orbit_dirs=p2_lock_orbit_dirs;p2_lock_orbit_dirs=t;}
    {SomLockStrafe t=lock_sf;lock_sf=p2_lock_sf;p2_lock_sf=t;}
}
/* Look up the actor's own lock, including P2 when the P1 context is active.
 * A lock never crosses a map, layer, dead enemy or recycled monster slot. */
static const uint8_t *som_combo_lock_current(const uint8_t *ram,unsigned who){
    if(!ram||who>=SOM_PARTY_MEMBERS||lock_who!=who||lock_slot<0||lock_slot>=3||
       lock_slot==familiar.slot||lock_map!=som_word(ram+0xDC)||ring_ai_enabled)return NULL;
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)lock_slot;
    if(!som_bun_monster_alive(m)||!som_word(m+0x182)||m[0x180]!=lock_identity||
       ((m[0x0B]^hero[0x0B])&0x80u))return NULL;
    return m;
}
static const uint8_t *som_combo_locked_enemy(const uint8_t *ram,unsigned who){
    const uint8_t *m=som_combo_lock_current(ram,who);
    if(m)return m;
    som_lock_swap(0);m=som_combo_lock_current(ram,who);som_lock_swap(0);
    return m;
}
static void som_lock_release(const char *why){
    if(lock_slot<0)return;
    fprintf(stderr,"[som-ai] LOCK off (monster slot %d): %s\n",lock_slot+1,why);
    lock_slot=-1;
    lock_who=SOM_PARTY_MEMBERS;
    lock_orbiting=0;lock_radius=0;lock_dpad_out=0;lock_sf.armed=0;lock_sf.face=0;
}
static int som_lock_acquire(uint8_t *ram,unsigned slot,unsigned who){
    if(!ram||slot>=3u||who>=SOM_PARTY_MEMBERS||(int)slot==familiar.slot)return 0;
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    if(!som_bun_monster_alive(m)||!som_ally_alive(hero))return 0;
    const long d=labs((long)som_bun_u16(m+2)-(long)som_bun_u16(hero+2))+
                 labs((long)som_bun_u16(m+4)-(long)som_bun_u16(hero+4));
    if(!som_lock_inside((int)som_bun_u16(m+2)-(int)som_bun_u16(hero+2),(int)som_bun_u16(m+4)-(int)som_bun_u16(hero+4),
                        som_lock_reach(hero)))return 0;   /* outside the weapon's circle */
    if(lock_slot==(int)slot&&lock_identity==m[0x180]&&lock_who==who)return 1;
    lock_slot=(int)slot;lock_identity=m[0x180];lock_who=who;
    lock_visual_start=frame_number;
    lock_map=som_bun_u16(ram+0xDC);lock_radius=0;
    fprintf(stderr,"[som-ai] LOCK on monster slot %u for %s (%ld px)\n",slot+1u,som_party_names[who],d);
    return 1;
}
static void som_lock_toggle_for(uint8_t *ram,unsigned who){
    if(who>=SOM_PARTY_MEMBERS)return;
    if(lock_slot>=0){
        som_lock_release("let go");
        som_overlay_say(&overlay,"^Lock off",SOM_MESSAGE_FRAMES/4u);
        return;
    }
    if(!ram)return;
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
    int best=-1;long best_d=0;
    for(unsigned slot=0;slot<3u;slot++){
        if((int)slot==familiar.slot)continue;
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
        if(!som_bun_monster_alive(m))continue;
        const int mx=(int)som_bun_u16(m+2)-hx,my=(int)som_bun_u16(m+4)-hy;
        const long dist=(long)mx*mx+(long)my*my;
        if(som_lock_inside(mx,my,som_lock_reach(hero))&&(best<0||dist<best_d)){best=(int)slot;best_d=dist;}
    }
    if(best<0){som_overlay_say(&overlay,"^Nothing in reach",SOM_MESSAGE_FRAMES/4u);return;}
    if(!som_lock_acquire(ram,(unsigned)best,who))return;
    som_overlay_say(&overlay,"^Locked on",SOM_MESSAGE_FRAMES/4u);
    fprintf(stderr,"[som-ai] LOCK on monster slot %d (%ld px)\n",best+1,best_d);
}
static void som_lock_toggle(uint8_t *ram){som_lock_toggle_for(ram,som_pad1_member_in(ram));}
/* While L1 stays held: the monster the lock lost (out of the circle) is
 * locked again when it comes back into reach. Only that one: never a
 * substitute (P0 directional combat). Released L1 forgets it. */
static void som_lock_hold(uint8_t *ram,unsigned who,int held,int *slot,uint8_t *id){
    if(!held||!ram||who>=SOM_PARTY_MEMBERS){*slot=-1;return;}
    if(lock_slot>=0){if(lock_who==who){*slot=lock_slot;*id=lock_identity;}return;}
    if(*slot<0||(frame_number&7ul))return;
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)*slot;
    if(*slot==familiar.slot||!som_bun_monster_alive(m)||m[0x180]!=*id){*slot=-1;return;}
    const uint8_t *hero=ram+0xE000u+0x200u*who;
    if(som_lock_inside((int)som_bun_u16(m+2)-(int)som_bun_u16(hero+2),(int)som_bun_u16(m+4)-(int)som_bun_u16(hero+4),
                       som_lock_reach(hero)))
        (void)som_lock_acquire(ram,(unsigned)*slot,who);
}
static void som_lock_frame(uint8_t *ram){
    if(lock_slot<0||!ram)return;
    if(ring_ai_enabled){som_lock_release("the AI plays");return;}
    if(lock_who>=SOM_PARTY_MEMBERS){som_lock_release("invalid actor");return;}
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)lock_slot;
    if(som_bun_u16(ram+0xDC)!=lock_map){som_lock_release("map changed");return;}
    if(!som_bun_monster_alive(m)||m[0x180]!=lock_identity||lock_slot==familiar.slot){
        som_lock_release("target gone");return;
    }
    uint8_t *hero=ram+0xE000u+0x200u*lock_who;
    if(!som_ally_alive(hero)){som_lock_release("actor unavailable");return;}
    if(hero[0]!=1||ram[0xE4]!=1||ram[0xE6]!=0x0F||ram[0xD0]!=0)return;
    const int dx=(int)som_bun_u16(m+2)-(int)som_bun_u16(hero+2);
    const int dy=(int)som_bun_u16(m+4)-(int)som_bun_u16(hero+4);
    if(!som_lock_inside(dx,dy,som_lock_reach(hero))){som_lock_release("left the circle");return;}
    som_lock_orbit_after(ram);
    /* Not during a dodge or a pose the game is playing on its own. */
    if(som_combo_free_move(lock_who)||hero[0x01C]||som_status_locked(hero))return;
    hero[0x010]=abs(dx)>=abs(dy)?(dx>=0?0x02u:0x82u):(dy>=0?0x01u:0x00u);
}
static void som_lock_frame2(uint8_t *ram){
    som_lock_swap(0);
    if(lock_slot>=0&&(pad2_actor>=SOM_PARTY_MEMBERS||lock_who!=pad2_actor))
        som_lock_release("player 2 gone");
    som_lock_frame(ram);
    som_lock_swap(0);
}
/* "Lock-on is an explicit request for targeting assistance" (player,
 * 2026-12-04, P0 directional combat): a hit given or taken no longer locks a
 * pad's hero on (that lock turned him to face the monster every idle frame
 * and made his attacks target-relative). L1 still locks on. */
static int som_lock_auto(uint8_t *ram,unsigned slot,unsigned who){
    (void)ram;(void)slot;
    if(test_enabled)fprintf(stderr,"[som-ai] LOCK not taken for %s: only L1 locks on\n",som_party_names[who%3u]);
    return 0;
}
/* Screen spots over the monsters with Mentalist marks (or a bent mind);
 * the count shown. */
/* Sparse pixel-art glyphs: bounded work, no allocation, no framebuffer read.
 * World-space before the cinematic crop. Reduced tiers retain state cues. */
static int som_psi_fx_active(void){
    for(unsigned i=0;i<3u;i++)
        if(psi_anchor[i].until||psi_echo[i].at||psi_horizon[i].until||
           psi_borrow_until[i]||psi_mirror_until[i]||temporal.slot[i].frames||mind_state.marks[i])return 1;
    for(unsigned i=0;i<3u;i++)for(unsigned k=0;k<3u;k++)
        if(psi_fracture_fx[i][k].at&&frame_number-psi_fracture_fx[i][k].at<24ul)return 1;
    return 0;
}
typedef struct {void *pixels;unsigned w,h,sx,sy,format;size_t pitch;uint32_t violet,pale,dark;} SomPsiDraw;
static void som_psi_px(const SomPsiDraw *d,int x,int y,uint32_t ink){
    if(x<0||y<0||x>=(int)d->w||y>=(int)d->h)return;
    som_overlay_fill(d->pixels,d->pitch,d->format,(unsigned)x*d->sx,(unsigned)y*d->sy,d->sx,d->sy,ink);
}
static const int8_t som_psi_circle[16][2]={
    {16,0},{15,6},{11,11},{6,15},{0,16},{-6,15},{-11,11},{-15,6},
    {-16,0},{-15,-6},{-11,-11},{-6,-15},{0,-16},{6,-15},{11,-11},{15,-6}};
static void som_psi_ring(const SomPsiDraw *d,int x,int y,int rx,int ry,unsigned phase,unsigned step){
    if(x+rx<0||y+ry<0||x-rx>=(int)d->w||y-ry>=(int)d->h)return;
    for(unsigned i=0;i<16u;i+=step){
        const unsigned k=(i+phase)&15u;
        const int xx=x+som_psi_circle[k][0]*rx/16,yy=y+som_psi_circle[k][1]*ry/16;
        som_psi_px(d,xx,yy,(i&3u)?d->violet:d->pale);
        if(!render_budget.tier)som_psi_px(d,xx+1,yy,d->dark);
    }
}
static void som_psi_xy(const uint8_t *ram,unsigned place,int wx,int wy,int *x,int *y){
    const unsigned cam=(place&0x80u)?0xACu:0xA8u;
    *x=(int16_t)(wx-som_word(ram+cam));*y=(int16_t)(wy-som_word(ram+cam+2u));
}
static void som_psi_fx_draw(const uint8_t *ram,void *pixels,unsigned width,unsigned height,size_t pitch,unsigned format){
    const unsigned sx=width>=512u?2u:1u,sy=height>=400u?2u:1u;
    SomPsiDraw d={pixels,width/sx,height/sy,sx,sy,format,pitch,
        som_overlay_color(format,163,91,239),som_overlay_color(format,231,207,255),
        som_overlay_color(format,68,34,131)};
    const unsigned phase=(unsigned)(frame_number/3ul)&15u,step=render_budget.tier>=2u?4u:render_budget.tier?2u:1u;
    const unsigned map=som_word(ram+0xDC);
    for(unsigned who=0;who<3u;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        const SomPsiAnchor *a=&psi_anchor[who];const SomPsiHorizon *h=&psi_horizon[who];
        const SomPsiEcho *e=&psi_echo[who];
        int x,y;
        if(a->until&&a->map==map&&frame_number<a->until){
            som_psi_xy(ram,a->place,a->x,a->y,&x,&y);
            som_psi_ring(&d,x,y,12,6,phase,step);
            som_psi_px(&d,x,y,d.pale);som_psi_px(&d,x,y-3,d.violet);
        }
        if(h->until&&h->map==map&&frame_number<h->until){
            som_psi_xy(ram,h->place,h->x,h->y,&x,&y);
            som_psi_ring(&d,x,y,23,12,phase,step);
            if(render_budget.tier<2u)som_psi_ring(&d,x,y,14,7,15u-phase,step);
            som_psi_ring(&d,x,y,6,3,phase,2u);
            som_psi_px(&d,x,y,d.dark);
        }
        if(o[0]==1&&som_word(o+0x182)&&(psi_borrow_until[who]>frame_number||psi_mirror_until[who]>frame_number)){
            som_psi_xy(ram,o[0x0B],som_word(o+2),som_word(o+4),&x,&y);
            y-=o[0x45]+10;
            if(psi_borrow_until[who]>frame_number)som_psi_ring(&d,x,y,10,15,phase,step);
            if(psi_mirror_until[who]>frame_number)som_psi_ring(&d,x,y,15,19,15u-phase,step);
        }
        if(e->at&&e->map==map&&e->slot<3u){
            const uint8_t *m=ram+0xE600u+0x200u*e->slot;
            if(m[0x180]==e->id&&som_bun_monster_alive(m)){
                som_psi_xy(ram,m[0x0B],som_word(m+2),som_word(m+4),&x,&y);
                som_psi_ring(&d,x,y-m[0x45]-14,6,6,phase,2u);
            }
        }
    }
    for(unsigned k=0;k<3u;k++){
        const uint8_t *m=ram+0xE600u+0x200u*k;
        if(!temporal.slot[k].frames||!som_bun_monster_alive(m)||m[0x180]!=temporal.slot[k].id||(int)k==familiar.slot)continue;
        int x,y;som_psi_xy(ram,m[0x0B],som_word(m+2),som_word(m+4),&x,&y);
        const unsigned speed=som_time_speed(&temporal,k,m[0x180]);
        som_psi_ring(&d,x,y-m[0x45]-18,8,8,speed?phase:0u,step);
        if(!speed){
            for(int j=-2;j<=2;j++){som_psi_px(&d,x-2,y-m[0x45]-18+j,d.pale);som_psi_px(&d,x+2,y-m[0x45]-18+j,d.pale);}
        }
    }
    /* Fractures expand in discrete pixel-art spokes, never sample framebuffer. */
    for(unsigned who=0;who<3u;who++){
        for(unsigned k=0;k<3u;k++){
            const SomPsiTrace *t=&psi_fracture_fx[who][k];
            if(!t->at||t->map!=map||frame_number-t->at>=24ul)continue;
            const int age=(int)(frame_number-t->at),radius=6+age;
            int x,y;som_psi_xy(ram,t->place,t->x,t->y,&x,&y);
            y-=10;
            som_psi_ring(&d,x,y,radius,radius/2,(unsigned)age/3u,step);
            for(unsigned i=0;i<16u;i+=render_budget.tier?4u:2u){
                const int xx=som_psi_circle[i][0],yy=som_psi_circle[i][1];
                som_psi_px(&d,x+xx*radius/16,y+yy*radius/16,age<8?d.pale:d.violet);
                if(!render_budget.tier)som_psi_px(&d,x+xx*(radius-4)/16,y+yy*(radius-4)/16,d.dark);
            }
        }
        if(render_budget.tier>=2u)continue;
        for(unsigned k=0;k<4u;k+=render_budget.tier?2u:1u){
            const SomPsiTrace *t=&psi_traces[who][k];
            if(!t->at||t->map!=map||frame_number-t->at>=16ul)continue;
            int x,y;som_psi_xy(ram,t->place,t->x,t->y,&x,&y);
            const unsigned age=(unsigned)(frame_number-t->at);
            som_psi_ring(&d,x,y,5,10,0u,age>8?4u:2u);
        }
    }
    /* Connect each unordered pair once. Sparse animated pulses, capped
     * to nearby enemies and never to a recycled or friendly slot. */
    if(render_budget.tier<2u)for(unsigned i=0;i<3u;i++){
        const uint8_t *m=ram+0xE600u+0x200u*i;
        if((int)i==familiar.slot||!mind_state.marks[i]||mind_state.id[i]!=m[0x180]||
           !som_bun_monster_alive(m)||!som_word(m+0x182))continue;
        for(unsigned j=i+1;j<3u;j++){
            const uint8_t *n=ram+0xE600u+0x200u*j;
            if((int)j==familiar.slot||!mind_state.marks[j]||mind_state.id[j]!=n[0x180]||
               !som_bun_monster_alive(n)||!som_word(n+0x182)||((m[0x0B]^n[0x0B])&0x80u)||
               abs((int)som_word(m+2)-(int)som_word(n+2))+abs((int)som_word(m+4)-(int)som_word(n+4))>96)continue;
            int x,y,xx,yy;som_psi_xy(ram,m[0x0B],som_word(m+2),som_word(m+4),&x,&y);
            som_psi_xy(ram,n[0x0B],som_word(n+2),som_word(n+4),&xx,&yy);
            y-=m[0x45]+12;yy-=n[0x45]+12;
            for(unsigned k=0;k<12u;k+=render_budget.tier?2u:1u){
                const unsigned f=(k*8u+(unsigned)(frame_number%8u))%96u;
                som_psi_px(&d,x+(xx-x)*(int)f/96,y+(yy-y)*(int)f/96-((k&1u)?1:0),
                    k%4u==0?d.pale:d.violet);
            }
        }
    }

}
static int som_psi_marks(int x[3],int y[3]){
    if(!backend_retro_get_memory_data||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    int n=0;
    for(unsigned k=0;k<3u;k++){
        x[k]=-1;
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        if((!mind_state.marks[k]&&!mind_state.effect[k])||o[0x180]!=mind_state.id[k]||
           !som_bun_monster_alive(o))continue;
        const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        x[k]=(int16_t)(som_bun_u16(o+2)-som_bun_u16(ram+cam));
        y[k]=(int16_t)(som_bun_u16(o+4)-som_bun_u16(ram+cam+2u))-o[0x45]-12;
        if(x[k]<0||x[k]>=256||y[k]<8||y[k]>=224){x[k]=-1;continue;}
        n++;
    }
    return n;
}
/* Screen spots of the open Intercept windows (the "!" over the monster). */
static int som_icpt_marks(int x[3],int y[3]){
    if(!backend_retro_get_memory_data||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    int n=0;
    for(unsigned k=0;k<3u;k++){
        x[k]=-1;
        if(!icpt_party[0].opened[k]&&!icpt_party[1].opened[k]&&!icpt_party[2].opened[k])continue;
        const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*k;
        const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
        x[k]=(int16_t)(som_bun_u16(o+2)-som_bun_u16(ram+cam));
        y[k]=(int16_t)(som_bun_u16(o+4)-som_bun_u16(ram+cam+2u))-o[0x45]-34;
        if(x[k]<0||x[k]>=256||y[k]<8||y[k]>=224){x[k]=-1;continue;}
        n++;
    }
    return n;
}
static int som_lock_marker(int *x,int *y){
    if(lock_slot<0||!backend_retro_get_memory_data||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return 0;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    const uint8_t *o=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*(unsigned)lock_slot;
    const unsigned cam=(o[0x0B]&0x80u)?0xACu:0xA8u;
    *x=(int16_t)(som_bun_u16(o+2)-som_bun_u16(ram+cam));
    /* The old 34 px rise left the reticle visibly detached from small
     * enemies. Keep the species-specific sprite offset and bring the icon
     * ten logical pixels closer to the target. */
    *y=(int16_t)(som_bun_u16(o+4)-som_bun_u16(ram+cam+2u))-o[0x45]-24;
    if(*x<0||*x>=256||*y<0||*y>=224){*x=-1;return 0;}
    return 1;
}
/* Whose hit took a monster's HP this frame: a hit the proxy queued in the
 * last 30 frames (its own record), else the hero swinging his weapon
 * nearest to it (64 px, a ranged weapon 160 px), else nobody (a spell or
 * something the proxy cannot attribute). */
static int som_hit_credit(const uint8_t *ram,unsigned slot){
    if(slot<3u&&monster_hit_frame[slot]&&frame_number-monster_hit_frame[slot]<=30ul)
        return (int)(monster_hit_who[slot]%SOM_PARTY_MEMBERS);
    const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*slot;
    int best=-1;long best_d=0;
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *o=ram+0xE000u+0x200u*who;
        if(o[0]!=1||!(o[0x1C]&0xA0u))continue;
        const long d=labs((long)som_bun_u16(m+2)-(long)som_bun_u16(o+2))+
                     labs((long)som_bun_u16(m+4)-(long)som_bun_u16(o+4));
        if(d>(som_weapon_long_range(o[0x1E4])?160:64))continue;
        if(best<0||d<best_d){best=(int)who;best_d=d;}
    }
    return best;
}
static void som_auto_target_frame(uint8_t *ram){
    if(!ram||ram[0xE4]!=1u||ram[0xE6]!=0x0Fu||ram[0xD0]!=0u||ram[0x7D]==1u){
        auto_target_ready=0;return;
    }
    const unsigned map=som_bun_u16(ram+0xDC);
    if(!auto_target_ready||map!=auto_target_map){
        auto_target_ready=1;auto_target_map=map;
        for(unsigned i=0;i<3u;i++){
            const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
            auto_target_enemy_hp[i]=(uint16_t)som_word(m+0x182);
            auto_target_enemy_id[i]=m[0x180];auto_target_enemy_live[i]=(uint8_t)som_bun_monster_alive(m);
        }
        for(unsigned i=0;i<SOM_PARTY_MEMBERS;i++)
            auto_target_party_hp[i]=(uint16_t)som_word(ram+0xE000u+0x200u*i+0x182u);
        som_lock_frame(ram);return;
    }
    const unsigned p1=som_pad1_member_in(ram);
    for(unsigned i=0;i<3u;i++){
        const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
        const unsigned hp=som_word(m+0x182);
        const int live=som_bun_monster_alive(m)&&hp>0;
        /* Only the player's own hit locks the player on (player 2026-11-27:
         * "targeting is broken ... faces wrong way"): any HP loss used to
         * lock pad 1's hero, so a companion's spell or bolt on a monster
         * behind him turned him away from his fight. */
        if((familiar.slot<0||(int)i!=familiar.slot)&&live&&
           auto_target_enemy_live[i]&&m[0x180]==auto_target_enemy_id[i]&&
           hp<auto_target_enemy_hp[i]){
            const int who=som_hit_credit(ram,i);
            if(who>=0&&((unsigned)who==p1||(unsigned)who==pad2_actor))
                (void)som_lock_auto(ram,i,(unsigned)who);
        }
        auto_target_enemy_hp[i]=(uint16_t)hp;
        auto_target_enemy_id[i]=m[0x180];auto_target_enemy_live[i]=(uint8_t)live;
    }
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++){
        const uint8_t *hero=ram+0xE000u+0x200u*who;
        const unsigned hp=som_word(hero+0x182);
        /* the heroes the pads play only: the lock is one, and a hurt
         * companion took it from the player */
        if((who==p1||who==pad2_actor)&&
           som_ally_alive(hero)&&auto_target_party_hp[who]&&hp<auto_target_party_hp[who]){
            const int hx=(int)som_bun_u16(hero+2),hy=(int)som_bun_u16(hero+4);
            const int reach=som_lock_reach(hero);
            int best=-1,best_d=0x7FFFFFFF;                 /* inside the circle (checked below), nearest */
            const int touching=som_bun_toucher(ram,hx,hy,SOM_BUN_HERO_TOUCH_X*2,
                                                SOM_BUN_HERO_TOUCH_Y*2,familiar.slot);
            if(touching>=0)best=touching;
            else for(unsigned i=0;i<3u;i++){
                const uint8_t *m=ram+SOM_BUN_MONSTER_BASE+SOM_BUN_OBJECT*i;
                if((int)i==familiar.slot||!som_bun_monster_alive(m)||
                   (m[0x0B]&0x80u)!=(hero[0x0B]&0x80u))continue;
                const SomCombatPair pair=som_combat_pair(&combat_perception,ram,who,i);
                const int mx=pair.dx,my=pair.dy,d=pair.manhattan;
                if(som_lock_inside(mx,my,reach)&&d<best_d){best=(int)i;best_d=d;}
            }
            if(best>=0)(void)som_lock_auto(ram,(unsigned)best,who);
        }
        auto_target_party_hp[who]=(uint16_t)hp;
    }
    som_lock_frame(ram);
}

/* ---- ROM-derived weapon masks (Tanto, Dai Katana, Kusarigama) ---- */
static void som_weapon_mask_load(void){
    if(weapon_mask_tried)return;
    weapon_mask_tried=1;
    if(access(SOM_WEAPON_MASK_CUSTOM_FILE,F_OK)==0)
        som_load_pack_file(SOM_WEAPON_MASK_CUSTOM_FILE,"weapon style masks",
                           &weapon_mask_pack,&weapon_mask_pack_size);
    size_t rom_size=0;
    const uint8_t *rom=som_art_rom(&rom_size);
    SomArtOut art;
    if(!weapon_mask_pack&&rom&&som_art_weapon_masks(rom,rom_size,&art)){
        weapon_mask_pack=art.data;weapon_mask_pack_size=art.n;
        fprintf(stderr,"[som-ai] weapon style masks made from the ROM (%lu bytes)\n",(unsigned long)art.n);
    }
    weapon_mask_generated=weapon_mask_pack!=NULL;
    if(!weapon_mask_pack)
        som_load_pack_file(weapon_mask_file,"weapon style masks",
                           &weapon_mask_pack,&weapon_mask_pack_size);
    if(!weapon_mask_pack||weapon_mask_pack_size<10u||
       memcmp(weapon_mask_pack,"SOMWORK1",8u))return;
    weapon_mask_index=calloc(SOM_LOOKS*SOM_MASK_ROWS*256u,sizeof(*weapon_mask_index));
    if(!weapon_mask_index)return;
    const uint8_t *p=weapon_mask_pack+10u,*end=weapon_mask_pack+weapon_mask_pack_size;
    const unsigned entries=weapon_mask_pack[8]|(unsigned)weapon_mask_pack[9]<<8;
    unsigned count=0;
    for(unsigned e=0;e<entries;e++){
        if(end-p<44)goto malformed;
        const uint8_t *next=p+44u;
        for(unsigned frame=0;frame<p[3];frame++){
            next=som_work_next_frame(next,end);
            if(!next)goto malformed;
        }
        if(p[0]>=0xD4u&&p[0]<0xD4u+SOM_LOOKS&&p[1]>=9u&&p[1]<18u&&p[3]==1u){
            weapon_mask_index[SOM_MASK_AT(p[0]-0xD4u,p[1],p[2])]=
                (uint32_t)(p-weapon_mask_pack)+1u;
            count++;
        }
        p=next;
    }
    fprintf(stderr,"[som-ai] weapon styles: indexed %u masked frames\\n",count);
    return;
malformed:
    free(weapon_mask_index);weapon_mask_index=NULL;
    fprintf(stderr,"[som-ai] weapon style: malformed mask pack ignored\\n");
}
/* -1 = the game's own sword, else SOM_LOOK_*. */
static int som_weapon_mask_mode(const uint8_t *ram,unsigned who){
    if(!weapon_mask_on_checked||frame_number-weapon_mask_on_checked>=120ul){
        weapon_mask_on_checked=frame_number?frame_number:1ul;
        weapon_mask_on=access(SOM_WEAPON_MASK_OFF_FILE,F_OK)!=0&&
            (weapon_mask_generated||access(weapon_mask_on_file,F_OK)==0);
    }
    if(!weapon_mask_on)return -1;
    const uint8_t *actor=ram+0xE000u+0x200u*who;
    if(kusarigama_attack_active&&who==kusarigama_attack_who&&
       som_disc_member_class(&disciplines,who)==SOM_DISC_NINJUTSU&&
       styles.selected[SOM_DISC_NINJUTSU]==SOM_STYLE_HEAVY&&actor[0x1E4]==1u)
        return 2;
    const unsigned cls=som_disc_member_class(&disciplines,who);
    /* Weapon Flow's axe and spear are giants too. */
    if(cls==SOM_DISC_WEAPON_FLOW&&(actor[0x1E4]==2u||actor[0x1E4]==3u))
        return actor[0x1E4]==2u?SOM_LOOK_GIANT_AXE:SOM_LOOK_GIANT_SPEAR;
    /* The Monk's spear is a Bo (player, 2026-11-27): any hero, his Monk class. */
    if(cls==SOM_DISC_MARTIAL&&actor[0x1E4]==3u)return SOM_LOOK_BO;
    if(actor[0x1E4]!=1u)return -1;
    if(cls>=SOM_DISCIPLINE_COUNT){              /* classless: the forged sword held */
        static const uint8_t forged[SOM_MASK_ROWS]={SOM_LOOK_RUSTY,SOM_LOOK_BROAD,SOM_LOOK_HERALD,
            SOM_LOOK_CLAYMORE,SOM_LOOK_EXCALIBUR,SOM_LOOK_KATANA,SOM_LOOK_GIGAS,SOM_LOOK_DRAGON,SOM_LOOK_MANA};
        return actor[0x1E3]>=9u&&actor[0x1E3]<9u+SOM_MASK_ROWS?forged[actor[0x1E3]-9u]:-1;
    }
    const unsigned style=styles.selected[cls]%SOM_STYLES_PER_CLASS;
    switch(cls){                                /* fast, balanced, heavy */
    case SOM_DISC_SWORD:return (int)SOM_LOOK_RAPIER+(int)style;
    case SOM_DISC_WEAPON_FLOW:return (int)SOM_LOOK_ZWEIHANDER+(int)style;
    case SOM_DISC_ROGUE:return (int)SOM_LOOK_DAGGER+(int)style;
    case SOM_DISC_BUSHIDO:return style==SOM_STYLE_FAST?SOM_LOOK_TANTO:
                                 style==SOM_STYLE_HEAVY?SOM_LOOK_DAI:SOM_LOOK_KATANA;
    case SOM_DISC_NINJUTSU:return style==SOM_STYLE_FAST?SOM_LOOK_KUNAI:SOM_LOOK_NINJATO;
    case SOM_DISC_HUNTER:return (int)SOM_LOOK_STAKE+(int)style;   /* close up: stake, silver dagger, kukri */
    default:return -1;
    }
}
/* The pose's picture number is the word at +0x26, halved; +0x24 is its weapon
 * list's header: pieces in the low nibble, bit 7 = in front of the body, bit 6
 * = a swing. Walking and resting poses have a sword too (2026-11-25). */
static unsigned som_mask_pose(const uint8_t *actor){return som_word(actor+0x026u)>>1;}
static int som_mask_shown(const uint8_t *actor,int mode){
    return (actor[0x024u]&(mode==SOM_LOOK_KUSARIGAMA?0x40u:0x0Fu))!=0;
}
static int som_weapon_mask_entry(unsigned mode,unsigned row,unsigned frame,SomWorkEntry *out){
    const unsigned first=mode==SOM_LOOK_GIANT_AXE?18u:
        (mode==SOM_LOOK_GIANT_SPEAR||mode==SOM_LOOK_BO)?27u:9u;   /* the type's tier 0 */
    if(!weapon_mask_index||mode>=SOM_LOOKS||row<first||row>=first+SOM_MASK_ROWS||frame>255u)return 0;
    uint32_t at=weapon_mask_index[SOM_MASK_AT(mode,row-first+9u,frame)];
    /* Every sword has the same shapes: one stored blade, the row's colours. */
    const uint8_t *colours=NULL;
    if(!at){
        at=weapon_mask_index[SOM_MASK_AT(mode,9u,frame)];
        const uint8_t *r=mode!=SOM_LOOK_KUSARIGAMA?som_rom_at(0xD01000u+12u*row,12u):NULL;
        if(r)colours=som_rom_at(0xD1F600u+10u*r[4],10u);
    }
    if(!at)return 0;
    const uint8_t *p=weapon_mask_pack+at-1u;
    out->kind=p[0];out->weapon=p[1];out->facing=p[2];out->frames=p[3];
    for(unsigned i=0;i<20u;i++)out->colours[i]=(uint16_t)(p[4+2u*i]|p[5+2u*i]<<8);
    /* An imported dagger keeps its own colours: only native ones follow. */
    const uint8_t *base=colours?som_rom_at(0xD01000u+12u*first,12u):NULL;
    if(base)base=som_rom_at(0xD1F600u+10u*base[4],10u);
    for(unsigned i=0;base&&i<5u;i++)
        if(out->colours[i]!=((unsigned)(base[2u*i]|base[2u*i+1u]<<8)&0x7FFFu))base=NULL;
    if(colours&&base)for(unsigned i=0;i<10u;i++)
        out->colours[i]=(uint16_t)((colours[2u*(i%5u)]|colours[2u*(i%5u)+1u]<<8)&0x7FFFu);
    out->first=p+44u;
    return 1;
}
/* Only start the hybrid move when the opt-in ROM-derived whip art covers
 * the native sword level-2 frames. An old Bushido-only pack leaves normal
 * Kusarigama whip attacks untouched. */
static int som_kusarigama_art_ready(void){
    if(!weapon_mask_on||!weapon_mask_index)return 0;
    static const unsigned frames[]={171u,172u,173u,174u,175u,176u,177u,178u,179u};
    for(unsigned row=9u;row<18u;row++)for(unsigned f=0;f<sizeof(frames)/sizeof(frames[0]);f++)
        if(weapon_mask_index[SOM_MASK_AT((unsigned)SOM_LOOK_KUSARIGAMA,row,frames[f])])return 1;
    return 0;
}
/* Hide native effects only when a matching mask exists for the current
 * sword row and animation frame. On a missing mask, restore the original
 * effect tiles byte-for-byte, rather than showing an invisible weapon. */
static void som_weapon_mask_hide(uint8_t *ram,unsigned who){
    const uint8_t *actor=ram+0xE000u+0x200u*who;
    const int field=actor[0]==1u&&ram[0xE4u]==1u&&ram[0xE6u]==0x0Fu;
    const int mode=field?som_weapon_mask_mode(ram,who):-1;
    SomWorkEntry entry;
    /* Not shown yet: already hidden, so a swing's first frame has no sword. */
    const int want=mode>=0&&(som_mask_shown(actor,mode)?
        som_weapon_mask_entry((unsigned)mode,actor[0x1E3u],som_mask_pose(actor),&entry):
        weapon_mask_index!=NULL);
    if(!want&&!weapon_tiles_hidden[who])return;
    uint8_t *tiles=ram+SOM_WEAPON_BUF+0x1000u*who,*native=weapon_native_tiles[who];
    const size_t size=sizeof(weapon_native_tiles[who]);
    int blank=1;
    for(size_t i=0;i<size;i++)if(tiles[i]){blank=0;break;}
    if(want){
        if(!blank){
            memcpy(native,tiles,size);
            memset(tiles,0,size);
        }
        weapon_tiles_hidden[who]=1;
    }else{
        if(blank)memcpy(tiles,native,size);
        weapon_tiles_hidden[who]=0;
    }
}
static void som_weapon_mask_frame(uint8_t *ram){
    if(!ram)return;
    som_weapon_mask_load();
    if(kusarigama_attack_active){
        const uint8_t *owner=ram+0xE000u+0x200u*kusarigama_attack_who;
        if(frame_number-kusarigama_attack_started>420ul||
           som_disc_member_class(&disciplines,kusarigama_attack_who)!=SOM_DISC_NINJUTSU||
           styles.selected[SOM_DISC_NINJUTSU]!=SOM_STYLE_HEAVY){
            kusarigama_attack_active=kusarigama_attack_released=kusarigama_swing_seen=0;
        }else if(kusarigama_attack_released&&owner[0x01C])kusarigama_swing_seen=1;
        else if(kusarigama_swing_seen&&!owner[0x01C])
            kusarigama_attack_active=kusarigama_attack_released=kusarigama_swing_seen=0;
    }
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_weapon_mask_hide(ram,who);
}
/* The runtime image is composited using the mask-specific alpha-aware
 * renderer, keeping original hero animation and camera coordinates. */
static void som_weapon_mask_pick_one(const uint8_t *ram,unsigned who){
    SomMaskDraw *m=&weapon_masked[who];
    m->draw.active=0;
    if(!ram||!weapon_tiles_hidden[who])return;
    const uint8_t *actor=ram+0xE000u+0x200u*who;
    const int mode=som_weapon_mask_mode(ram,who);
    SomWorkEntry entry;
    if(mode<0||!som_mask_shown(actor,mode))return;
    const unsigned pose=som_mask_pose(actor);
    if(!som_weapon_mask_entry((unsigned)mode,actor[0x1E3u],pose,&entry)){
        /* The SNES animation may advance after the pre-frame availability
         * check: this frame has no replacement art, the next check restores
         * the game's own. One missing frame no longer ends the session's
         * masks (2026-11-25). */
        static uint32_t told[8];
        const uint32_t key=((uint32_t)actor[0x1E3u]<<9)|pose;
        if(told[key&7u]!=key+1u){
            told[key&7u]=key+1u;
            fprintf(stderr,"[som-ai] weapon mask: row %u frame %u shows the game's own\n",
                    (unsigned)actor[0x1E3u],pose);
        }
        return;
    }
    memset(m,0,sizeof(*m));
    m->draw.active=1;m->draw.slot=(uint8_t)who;m->draw.kind=actor[0x180u];
    m->draw.dir=(actor[0x028u]&0x40u)?3u:2u;
    m->draw.entry=entry;m->draw.start=frame_number;m->draw.length=2u;
    /* The girl and the sprite hold it elsewhere: the game's own per-pose
     * offsets, signed nibbles x (low) and y (high) at D1:[+0x7E + pose]. */
    const uint8_t *offset=who?som_rom_at(0xD10000u+som_word(actor+0x07Eu)+pose,1u):NULL;
    if(offset){
        m->dx=(int)((offset[0]&15u)^8u)-8;
        m->dy=(int)((offset[0]>>4)^8u)-8;
    }
}
static void som_weapon_mask_pick(const uint8_t *ram){
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_weapon_mask_pick_one(ram,who);
}

/* ---- Costs (FlXtR MP/AP): each technique is paid only when it goes off. ---- */
static int som_energy_pay(unsigned e,unsigned ap,const char *what){
    const unsigned cls=som_actor_class();
    if(energy_free||cls>=SOM_DISCIPLINE_COUNT)return 1;
    if(som_energy_can(som_actor_energy(),cls,e,ap))return 1;
    char text[48];
    if(som_actor_energy()->ap<ap)snprintf(text,sizeof(text),"^No AP|%s",what);
    else snprintf(text,sizeof(text),"^Not enough %s|%s needs %u",som_energy_name(cls),what,e);
    som_overlay_say(&overlay,text,SOM_MESSAGE_FRAMES/3u);
    if(frame_number-energy_refused_at>=60ul){
        energy_refused_at=frame_number;
        fprintf(stderr,"[som-ai] ENERGY refused %s: %s %u/%u, AP %u/%u\n",what,som_energy_name(cls),
                (unsigned)som_actor_energy()->energy[cls],e,(unsigned)som_actor_energy()->ap,ap);
    }
    return 0;
}
static void som_energy_spend(unsigned e,unsigned ap){
    if(!energy_free)som_energy_take(som_actor_energy(),som_actor_class(),e,ap);
}
static int som_evade_start(uint8_t *ram){
    if(!som_energy_pay(0u,1u,"evade"))return 0;
    const int ok=som_evade_start_raw(ram);
    if(ok)som_energy_spend(0u,1u);
    return ok;
}
static int som_blink_dash(uint8_t *ram,int dx,int dy){
    if(!som_energy_pay(10u,2u,"blink dash"))return 0;
    const int ok=som_blink_dash_raw(ram,dx,dy);
    if(ok)som_energy_spend(10u,2u);
    return ok;
}
static int som_blink_start(uint8_t *ram,int tx,int ty){
    if(!som_energy_pay(10u,1u,"blink"))return 0;
    const int ok=som_blink_start_raw(ram,tx,ty);
    if(ok)som_energy_spend(10u,1u);
    return ok;
}
static int som_kawarimi_arm(uint8_t *ram){
    if(!som_energy_pay(15u,1u,"kawarimi"))return 0;
    const int ok=som_kawarimi_arm_raw(ram);
    if(ok)som_energy_spend(15u,1u);
    return ok;
}
static int som_shunshin_start(uint8_t *ram){
    if(!som_energy_pay(15u,0u,"shunshin"))return 0;
    const int ok=som_shunshin_start_raw(ram);
    if(ok)som_energy_spend(15u,0u);
    return ok;
}
static int som_issen_start(uint8_t *ram){
    if(!som_energy_pay(20u,0u,"issen"))return 0;
    const int ok=som_issen_start_raw(ram);
    if(ok)som_energy_spend(20u,0u);
    return ok;
}
static int som_hundred_start(uint8_t *ram){
    if(!som_energy_pay(20u,0u,"hundred"))return 0;
    const int ok=som_hundred_start_raw(ram);
    if(ok)som_energy_spend(20u,0u);
    return ok;
}
static int som_class_move(uint8_t *ram){
    if(!som_energy_pay(15u,0u,"class move"))return 0;
    const int ok=som_class_move_raw(ram);
    if(ok)som_energy_spend(15u,0u);
    return ok;
}
static int som_telekinesis_cast(uint8_t *ram){
    if(!som_energy_pay(10u,0u,"telekinesis"))return 0;
    const int ok=som_telekinesis_cast_raw(ram);
    if(ok)som_energy_spend(10u,0u);
    return ok;
}
static int som_class_x(uint8_t *ram){
    if(familiar.slot>=0||familiar_carry.valid||mind_slot>=0)return som_class_x_raw(ram);  /* release: free */
    if(!som_energy_pay(15u,0u,"class x"))return 0;
    const int ok=som_class_x_raw(ram);
    if(ok)som_energy_spend(15u,0u);
    return ok;
}
static int som_flykick_start(uint8_t *ram){
    if(!som_energy_pay(8u,0u,"flykick"))return 0;
    const int ok=som_flykick_start_raw(ram);
    if(ok)som_energy_spend(8u,0u);
    return ok;
}
static int som_clone_jutsu(uint8_t *ram,const char *jutsu){
    /* The clone renderer already uses bunshin_owner's live OAM.
     * Until clone groups become actor-local, do not steal another Ninja's group. */
    if(!ram||som_actor>=3u||(som_bun_alive(&bunshin)&&bunshin_owner!=som_actor))return 0;
    if(!som_energy_pay(15u,0u,"clone jutsu"))return 0;
    const int ok=som_clone_jutsu_raw(ram,jutsu);
    if(ok)som_energy_spend(15u,0u);
    return ok;
}
static int som_throw_start(uint8_t *ram){
    if(!som_energy_pay(8u,0u,"throw"))return 0;
    const int ok=som_throw_start_raw(ram);
    if(ok)som_energy_spend(8u,0u);
    return ok;
}
static int som_bash_start(uint8_t *ram){
    if(!som_energy_pay(5u,0u,"bash"))return 0;
    const int ok=som_bash_start_raw(ram);
    if(ok)som_energy_spend(5u,0u);
    return ok;
}
static int som_iai_start(unsigned level){
    if(!som_energy_pay(10u,0u,"iai"))return 0;
    const int ok=som_iai_start_raw(level);
    if(ok)som_energy_spend(10u,0u);
    return ok;
}
static int som_portal_place(uint8_t *ram){
    if(!som_energy_pay(20u,0u,"portal"))return 0;
    const int ok=som_portal_place_raw(ram);
    if(ok)som_energy_spend(20u,0u);
    return ok;
}
/* Follow pad 1 (Select) once the current proxy move finishes. Native
 * casts and swings already belong to their own actor objects. */
static int som_actor_busy(void){
    return evade_active||flykick.active||blink_active||throw_active||special_stage||
        hundred_until||issen_active||ukemi_draw.active||bash_stage;
}
/* Player 2's evades and charge specials use the acting hero's code: pad 2
 * takes the role while nobody is mid-move, and som_actor_update hands it
 * back to pad 1's hero when the move is over. */
static int som_pad2_borrow(unsigned who){
    if(som_actor==who)return 1;
    if(som_actor_busy()||special_suppress)return 0;
    x_tap_armed=0;x_cast_at=0;som_actor=who;
    return 1;
}
static void som_actor_update(void){
    if(!backend_retro_get_memory_data||!backend_retro_get_memory_size||
       backend_retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)!=SOM_WRAM_SIZE)return;
    const uint8_t *ram=(const uint8_t*)backend_retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    if(!ram)return;
    const unsigned want=som_pad1_member_in(ram);
    if(want==som_actor)return;
    if(som_actor_busy())return;
    special_suppress=0;                 /* a borrowed charge's held chord */
    fprintf(stderr,"[som-ai] ACTOR %s -> %s\n",som_party_names[som_actor%SOM_PARTY_MEMBERS],
            som_party_names[want]);
    x_tap_armed=0;x_cast_at=0;
    som_actor=want;
}
