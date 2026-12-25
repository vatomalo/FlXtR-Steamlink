/* What became of every frame, and of everybody dressed in it. Part of
 * som_ai_proxy.c. Always counted (a few bytes a frame), so a report from play
 * says which path took a hero's looks away, instead of somebody guessing.
 *
 * Two stages dress a hero: his tiles while the emulator draws (hair, build:
 * "tiles") and paint on the finished picture (clothes, headgear: "paint").
 * A frame he is on the screen of, customised, without a stage he needs is a
 * reversion; dressed, not dressed and dressed again within SOM_LG_BLIP frames
 * is a flicker. The look itself is only lost when its generation changes
 * without anybody asking (look_generation, som_look_set). */
enum { SOM_LG_OK,SOM_LG_NOT_NEEDED,SOM_LG_NO_LOOKUP,SOM_LG_NOT_FIELD,SOM_LG_DARK,SOM_LG_NO_OAM,SOM_LG_NO_VRAM,SOM_LG_NO_PICTURE,
       SOM_LG_NO_HEAD,SOM_LG_NO_RIG,SOM_LG_NO_BODY,SOM_LG_PALETTE,SOM_LG_MENU,SOM_LG_PASSED,SOM_LG_ATLAS,SOM_LG_REASONS };
static const char *const som_lg_names[SOM_LG_REASONS]={"ok","not needed","no sprite lookup","not the field","dimmed screen","no sprite table","no video memory",
    "no composed picture","hairstyle missing","no rig","no body","another palette","menu open","frame passed on raw","sprite atlas"};
enum { SOM_FP_NONE,SOM_FP_COMPOSED,SOM_FP_RAW,SOM_FP_REPEAT,SOM_FP_PANEL,SOM_FP_PATHS };
static const char *const som_fp_names[SOM_FP_PATHS]={"none","composed","raw","repeated","panel"};
#define SOM_LG_BLIP 6ul
static struct {
    uint8_t path,tiles[3],paint[3],on_screen;                     /* this frame */
    uint8_t was_path,was_context;unsigned was_w,was_h,was_lit,lit,context;
    unsigned long path_since,frames,paths[SOM_FP_PATHS],path_blips,size_changes,light_blips,light_since;
    unsigned long tile_n[3][SOM_LG_REASONS],paint_n[3][SOM_LG_REASONS],reverted[3],blips[3],dressed_at[3],bare_at[3],shown[3];
    uint8_t bare[3];unsigned lines;
    unsigned long rig_exact,rig_cut,torn,rig_lost,rig_searches,rig_candidates;
} ledger;
static unsigned long look_generation[3];
#define SOM_LG_SAY(...) do{if(ledger.lines<80u){ledger.lines++;fprintf(stderr,__VA_ARGS__);}}while(0)
static void som_ledger_begin(void){
    ledger.path=SOM_FP_NONE;ledger.on_screen=0;ledger.lit=0;
    memset(ledger.tiles,SOM_LG_NO_LOOKUP,3u);memset(ledger.paint,SOM_LG_PASSED,3u);
}
/* on: heroes on the screen; tiles, paint: who needs which stage. */
static void som_ledger_end(unsigned on,unsigned need_tiles,unsigned need_paint,unsigned bright,unsigned map,unsigned width,unsigned height){
    ledger.frames++;ledger.paths[ledger.path]++;
    if(ledger.path==SOM_FP_REPEAT)return;                       /* the last picture again: nothing changed */
    if(ledger.path!=ledger.was_path){
        if(bright&&ledger.frames-ledger.path_since<=SOM_LG_BLIP&&ledger.frames>SOM_LG_BLIP){
            ledger.path_blips++;SOM_LG_SAY("[som-ai] LEDGER flicker: %lu frame(s) %s between others, now %s (context %u, map %u, light %u/15)\n",
                ledger.frames-ledger.path_since,som_fp_names[ledger.was_path],som_fp_names[ledger.path],ledger.context,map,bright);
        }
        ledger.path_since=ledger.frames;ledger.was_path=ledger.path;
    }
    if(width!=ledger.was_w||height!=ledger.was_h){
        if(ledger.was_w){ledger.size_changes++;SOM_LG_SAY("[som-ai] LEDGER picture size %ux%u -> %ux%u\n",ledger.was_w,ledger.was_h,width,height);}
        ledger.was_w=width;ledger.was_h=height;
    }
    if((ledger.lit!=0u)!=(ledger.was_lit!=0u)){
        if(bright&&ledger.frames-ledger.light_since<=SOM_LG_BLIP&&ledger.frames>SOM_LG_BLIP){ledger.light_blips++;SOM_LG_SAY("[som-ai] LEDGER lighting %s for %lu frame(s) (map %u)\n",ledger.was_lit?"on":"off",ledger.frames-ledger.light_since,map);}
        ledger.light_since=ledger.frames;ledger.was_lit=ledger.lit;
    }
    for(unsigned w=0;w<3u;w++){
        if(!bright||!(on>>w&1u)||!((need_tiles|need_paint)>>w&1u)||ledger.path==SOM_FP_PANEL)continue;
        const unsigned t=need_tiles>>w&1u?ledger.tiles[w]:SOM_LG_NOT_NEEDED,p=need_paint>>w&1u?ledger.paint[w]:SOM_LG_NOT_NEEDED;
        ledger.shown[w]++;ledger.tile_n[w][t]++;ledger.paint_n[w][p]++;
        const int bare=t>SOM_LG_NOT_NEEDED||p>SOM_LG_NOT_NEEDED;
        ledger.reverted[w]+=(unsigned)bare;
        if(bare!=(int)ledger.bare[w]){
            if(bare){
                ledger.bare_at[w]=ledger.frames;
                SOM_LG_SAY("[som-ai] LEDGER %s not dressed: tiles %s, paint %s (frame %lu, context %u, map %u, light %u/15, look %lu)\n",
                    som_party_names[w],som_lg_names[t],som_lg_names[p],frame_number,ledger.context,map,bright,look_generation[w]);
            }else if(ledger.frames-ledger.bare_at[w]<=SOM_LG_BLIP)ledger.blips[w]++;
            ledger.bare[w]=(uint8_t)bare;
        }
    }
}
static void som_ledger_print(void){
    fprintf(stderr,"[som-ai] LEDGER %lu frames:",ledger.frames);
    for(unsigned i=1;i<SOM_FP_PATHS;i++)fprintf(stderr," %s %lu",som_fp_names[i],ledger.paths[i]);
    fprintf(stderr,"; path flickers %lu, light flickers %lu, size changes %lu\n",ledger.path_blips,ledger.light_blips,ledger.size_changes);
    fprintf(stderr,"[som-ai] LEDGER rigs: exact %lu, cut %lu, torn frames %lu, unknown %lu; searches %lu, candidates %lu\n",
            ledger.rig_exact,ledger.rig_cut,ledger.torn,ledger.rig_lost,ledger.rig_searches,ledger.rig_candidates);
    for(unsigned w=0;w<3u;w++){
        if(!ledger.shown[w])continue;
        fprintf(stderr,"[som-ai] LEDGER %s: shown %lu, not dressed %lu, flickers %lu, look generation %lu;",som_party_names[w],ledger.shown[w],ledger.reverted[w],ledger.blips[w],look_generation[w]);
        for(unsigned r=2;r<SOM_LG_REASONS;r++){
            if(ledger.tile_n[w][r])fprintf(stderr," tiles/%s %lu",som_lg_names[r],ledger.tile_n[w][r]);
            if(ledger.paint_n[w][r])fprintf(stderr," paint/%s %lu",som_lg_names[r],ledger.paint_n[w][r]);
        }
        fputc('\n',stderr);
    }
}
static void som_ledger_reset(void){memset(&ledger,0,sizeof(ledger));}
