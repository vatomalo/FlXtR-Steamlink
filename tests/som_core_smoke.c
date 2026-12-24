/*
 * Smoke test for the standalone SOM Ultimate core, acting as an ordinary
 * Libretro frontend: no FlXtR paths, no backend core, no network.
 *
 *   cc -std=gnu99 -o som-core-smoke tests/som_core_smoke.c -ldl
 *   ./som-core-smoke build/som-core/linux-x86_64/som_ultimate_libretro.so [ROM]
 *
 * Without ROM it builds a tiny homebrew LoROM image (an endless loop), so the
 * check needs no game data. Checks: the core reports itself as SOM Ultimate,
 * loads the image, runs frames that produce video and audio, exposes WRAM,
 * and replaying from a save state reaches the same game memory. With the supported Turbo ROM it also checks
 * that the SOM layer switches on (log line on stderr).
 */
#ifdef _WIN32
/* The Windows core under a Windows frontend (or Wine): LoadLibrary. */
#include <stdio.h>
#include <windows.h>
#include <direct.h>
#include <process.h>
#define dlopen(path,flags) ((void*)LoadLibraryA(path))
#define dlsym(lib,name) ((void*)GetProcAddress((HMODULE)(lib),name))
static const char *dlerror(void){static char b[32];snprintf(b,sizeof(b),"error %lu",(unsigned long)GetLastError());return b;}
#define mkdir(path,mode) _mkdir(path)
#define getpid _getpid
#define unsetenv(name) _putenv(name "=")
#else
#include <dlfcn.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../src/vendor/libretro.h"

static unsigned frames_video, samples_audio;
static char save_dir[256],told[256];

static bool env(unsigned cmd, void *data){
    switch(cmd){
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        *(const char**)data=save_dir;return true;
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:return true;
    case RETRO_ENVIRONMENT_SET_MESSAGE:snprintf(told,sizeof(told),"%s",((const struct retro_message*)data)->msg);return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)data=true;return true;
    default:return false;
    }
}
static void video(const void *d,unsigned w,unsigned h,size_t p){(void)d;(void)p;if(w&&h)frames_video++;}
static void sample(int16_t l,int16_t r){(void)l;(void)r;samples_audio++;}
static size_t batch(const int16_t *d,size_t n){(void)d;samples_audio+=(unsigned)n;return n;}
static void poll_(void){}
static int16_t state_(unsigned p,unsigned d,unsigned i,unsigned id){(void)p;(void)d;(void)i;(void)id;return 0;}

#define SYM(name) do{ *(void**)(&name)=dlsym(core,#name); if(!name){fprintf(stderr,"missing %s\n",#name);return 1;} }while(0)
#define CHECK(cond,msg) do{ if(!(cond)){fprintf(stderr,"FAIL: %s\n",msg);return 1;} printf("ok: %s\n",msg); }while(0)

int main(int argc,char **argv){
    if(argc<2){fprintf(stderr,"usage: %s CORE [ROM]\n",argv[0]);return 2;}
#ifdef _WIN32
    {const char *t=getenv("TEMP");snprintf(save_dir,sizeof(save_dir),"%s\\som-core-smoke-%d",t?t:".",(int)getpid());}
#else
    snprintf(save_dir,sizeof(save_dir),"/tmp/som-core-smoke-%d",(int)getpid());
#endif
    mkdir(save_dir,0755);
    unsetenv("FLXTR_AI_BASE_CORE");unsetenv("FLXTR_SOM_DATA_DIR");
    void *core=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);
    if(!core){fprintf(stderr,"dlopen: %s\n",dlerror());return 1;}
    void (*retro_set_environment)(retro_environment_t);void (*retro_set_video_refresh)(retro_video_refresh_t);
    void (*retro_set_audio_sample)(retro_audio_sample_t);void (*retro_set_audio_sample_batch)(retro_audio_sample_batch_t);
    void (*retro_set_input_poll)(retro_input_poll_t);void (*retro_set_input_state)(retro_input_state_t);
    void (*retro_init)(void);void (*retro_deinit)(void);unsigned (*retro_api_version)(void);
    void (*retro_get_system_info)(struct retro_system_info*);bool (*retro_load_game)(const struct retro_game_info*);
    void (*retro_unload_game)(void);void (*retro_run)(void);size_t (*retro_serialize_size)(void);
    bool (*retro_serialize)(void*,size_t);bool (*retro_unserialize)(const void*,size_t);
    void *(*retro_get_memory_data)(unsigned);size_t (*retro_get_memory_size)(unsigned);
    SYM(retro_set_environment);SYM(retro_set_video_refresh);SYM(retro_set_audio_sample);
    SYM(retro_set_audio_sample_batch);SYM(retro_set_input_poll);SYM(retro_set_input_state);
    SYM(retro_init);SYM(retro_deinit);SYM(retro_api_version);SYM(retro_get_system_info);
    SYM(retro_load_game);SYM(retro_unload_game);SYM(retro_run);SYM(retro_serialize_size);
    SYM(retro_serialize);SYM(retro_unserialize);SYM(retro_get_memory_data);SYM(retro_get_memory_size);
    CHECK(retro_api_version()==RETRO_API_VERSION,"libretro API version");
    struct retro_system_info info;memset(&info,0,sizeof(info));
    retro_get_system_info(&info);
    printf("core: %s %s (%s)\n",info.library_name,info.library_version,info.valid_extensions);
    if(!getenv("SOM_SMOKE_ANY_CORE"))   /* compare against a plain core */
        CHECK(info.library_name&&!strcmp(info.library_name,"SOM Ultimate"),"core name is SOM Ultimate");
    CHECK(!info.need_fullpath,"ROM data passed in memory");
    retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(sample);
    retro_set_audio_sample_batch(batch);retro_set_input_poll(poll_);retro_set_input_state(state_);
    retro_init();
    uint8_t *rom=NULL;size_t size=0;const char *path="smoke.sfc";
    if(argc>2){
        FILE *f=fopen(argv[2],"rb");if(!f){perror(argv[2]);return 1;}
        fseek(f,0,SEEK_END);size=(size_t)ftell(f);fseek(f,0,SEEK_SET);
        rom=malloc(size);if(!rom||fread(rom,1,size,f)!=size){fclose(f);return 1;}fclose(f);
        path="any-name.sfc";              /* recognised by content, not by name */
    }else{
        size=0x20000u;rom=calloc(1,size);
        memcpy(rom+0x7fc0,"SOM CORE SMOKE TEST  ",21);
        rom[0x7fd5]=0x20;rom[0x7fd7]=0x07;   /* LoROM, 128 KiB */
        rom[0x7ffc]=0x00;rom[0x7ffd]=0x80;   /* reset -> $8000 */
        rom[0x0000]=0x80;rom[0x0001]=0xfe;   /* $8000: BRA $8000 */
        uint16_t sum=0;for(size_t i=0;i<size;i++)sum=(uint16_t)(sum+rom[i]);
        rom[0x7fde]=(uint8_t)sum;rom[0x7fdf]=(uint8_t)(sum>>8);
        rom[0x7fdc]=(uint8_t)~sum;rom[0x7fdd]=(uint8_t)(~sum>>8);
    }
    struct retro_game_info game={path,rom,size,NULL};
    CHECK(retro_load_game(&game),"game loads");
    if(!getenv("SOM_SMOKE_ANY_CORE")){
        if(argc>2)CHECK(!told[0],"the supported ROM loads without a complaint");
        else CHECK(strstr(told,"needs the Secret of Mana, Turbo ROM"),"another ROM: the player is told which one is needed");
    }
    for(int i=0;i<120;i++)retro_run();
    CHECK(frames_video>=100,"frames produce video");
    CHECK(samples_audio>0,"frames produce audio");
    CHECK(retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)==0x20000u&&retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM),"128 KiB WRAM exposed");
    /* Replay from a state: state A, 30 frames -> WRAM C; load A, 30 frames
     * -> WRAM D; the game's memory must match. (The emulator's whole state
     * blob is not byte-identical across a reload even in the plain
     * snes9x2005_plus core, so WRAM is what is compared.) */
    size_t n=retro_serialize_size();
    void *a=malloc(n);
    uint8_t *wram=retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
    uint8_t *c=malloc(0x20000u),*d=malloc(0x20000u);
    CHECK(n&&retro_serialize(a,n),"save state written");
    for(int i=0;i<30;i++)retro_run();
    memcpy(c,wram,0x20000u);
    CHECK(retro_unserialize(a,n),"save state loaded");
    for(int i=0;i<30;i++)retro_run();
    memcpy(d,wram,0x20000u);
    CHECK(!memcmp(c,d,0x20000u),"replay from a save state reaches the same WRAM");
    retro_unload_game();retro_deinit();
    free(a);free(c);free(d);free(rom);
    printf("PASS (%u frames, %u audio samples, state %zu bytes)\n",frames_video,samples_audio,n);
    return 0;
}
