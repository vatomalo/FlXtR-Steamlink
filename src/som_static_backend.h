/*
 * SOM Ultimate standalone core: the built-in SNES backend.
 *
 * scripts/build-som-core.sh compiles the pinned snes9x2005_plus source with
 * every patches/snes9x2005-*.patch into one relocatable object and renames
 * each of its retro_* symbols to s9x_retro_* (objcopy --redefine-syms), so
 * the emulator's libretro API and the proxy's never collide. The proxy then
 * resolves the backend from this table instead of dlopen/dlsym, and a linker
 * version script exports only the proxy's retro_* API.
 *
 * Only included when SOM_STATIC_BACKEND is defined.
 */
#ifndef SOM_STATIC_BACKEND_H
#define SOM_STATIC_BACKEND_H
#include <string.h>

#ifndef SOM_CORE_VERSION
#define SOM_CORE_VERSION "0.0.0-dev"
#endif

/* Prototypes do not matter here: every entry is cast back to its real type
 * by the proxy, exactly as it does with a dlsym result. */
#define SOM_S9X_SYMBOLS(X) \
    X(retro_set_environment) X(retro_set_video_refresh) X(retro_set_audio_sample) \
    X(retro_set_audio_sample_batch) X(retro_set_input_poll) X(retro_set_input_state) \
    X(retro_set_controller_port_device) X(retro_init) X(retro_deinit) \
    X(retro_api_version) X(retro_get_system_info) X(retro_get_system_av_info) \
    X(retro_reset) X(retro_run) X(retro_serialize_size) X(retro_serialize) \
    X(retro_unserialize) X(retro_cheat_reset) X(retro_cheat_set) X(retro_load_game) \
    X(retro_load_game_special) X(retro_unload_game) X(retro_get_region) \
    X(retro_get_memory_data) X(retro_get_memory_size) \
    X(retro_flxtr_skip_music_voices) X(retro_flxtr_main_depth) X(retro_flxtr_rom) \
    X(retro_flxtr_graphics_compose) X(retro_flxtr_environment_tiles) \
    X(retro_flxtr_set_obj_lookup) X(retro_flxtr_set_obj_own) X(retro_flxtr_ppu) X(retro_flxtr_set_name_skin) \
    X(retro_flxtr_set_name_hair) X(retro_flxtr_name_matte) X(retro_flxtr_debug_layers)

#define SOM_S9X_DECLARE(name) extern void s9x_##name(void);
SOM_S9X_SYMBOLS(SOM_S9X_DECLARE)
#undef SOM_S9X_DECLARE

typedef struct { const char *name; void (*fn)(void); } SomStaticSymbol;
#define SOM_S9X_ENTRY(name) { #name, s9x_##name },
static const SomStaticSymbol som_static_backend_table[] = {
    SOM_S9X_SYMBOLS(SOM_S9X_ENTRY)
};
#undef SOM_S9X_ENTRY

static void *som_static_backend_sym(const char *name){
    for(size_t i=0;i<sizeof(som_static_backend_table)/sizeof(som_static_backend_table[0]);i++)
        if(!strcmp(som_static_backend_table[i].name,name)){
            void *out;
            void (*fn)(void)=som_static_backend_table[i].fn;
            memcpy(&out,&fn,sizeof(out));
            return out;
        }
    return NULL;
}
#endif
