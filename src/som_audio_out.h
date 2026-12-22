/* The proxy's own sound output (Steam Link: RetroArch's sound off).
 *
 * RetroArch's audio path (driver, sinc resampler, rate control) costs about
 * 1.5-2 ms per frame on the Link's single A9 core. With `audio_enable =
 * "false"` RetroArch opens no output at all, so the proxy can open one
 * itself: SDL's "marvell" driver accepts the SNES rate (32040 Hz) directly
 * and the Valve media daemon does the conversion, off our core.
 *
 * The proxy then:
 *   - tells the core that sound is on (som_audio_out_env), so the emulated
 *     effects keep sounding although the frontend said "off";
 *   - queues every batch (effects + music mix) here instead of RetroArch;
 *   - paces the frame loop to this queue (som_audio_out_pace): RetroArch has
 *     no sound to wait for and vsync is off, so without this the game would
 *     run as fast as the CPU allows.
 *
 * SDL is resolved at run time (already loaded by RetroArch on the Link;
 * libSDL2-2.0.so.0 otherwise), so the proxy keeps no link dependency and the
 * tests swap in fakes. No SDL headers: SomSdlSpec is SDL2's SDL_AudioSpec. */
#ifndef FLXTR_SOM_AUDIO_OUT_H
#define FLXTR_SOM_AUDIO_OUT_H
#ifndef _WIN32
#include <dlfcn.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SOM_AUDIO_OUT_LATENCY_MS 128u   /* same buffer RetroArch had on the Link */
#define SOM_AUDIO_OUT_DROP_MS 500u      /* queue longer than this after a stall: drop it */
#define SOM_AUDIO_OUT_MAX_WAIT_US 100000u
#define SOM_SDL_INIT_AUDIO 0x00000010u
#define SOM_SDL_AUDIO_S16LSB 0x8010u

typedef struct {
    int freq; uint16_t format; uint8_t channels, silence; uint16_t samples, padding;
    uint32_t size; void *callback; void *userdata;
} SomSdlSpec;

typedef struct {
    int (*init_subsystem)(uint32_t);
    uint32_t (*open_device)(const char*,int,const SomSdlSpec*,SomSdlSpec*,int);
    void (*pause_device)(uint32_t,int);
    int (*queue)(uint32_t,const void*,uint32_t);
    uint32_t (*queued_bytes)(uint32_t);
    void (*clear)(uint32_t);
    void (*close_device)(uint32_t);
    const char *(*error)(void);
} SomSdlAudioApi;

typedef struct {
    int state;                  /* 0 not tried, 1 playing, -1 unavailable */
    uint32_t dev;
    int rate;                   /* frames per second the device takes */
    unsigned target_frames;     /* queue length the frame loop is held at */
    unsigned drop_frames;
    SomSdlAudioApi api;
    unsigned long frames_out, drops, waits, wait_us;
} SomAudioOut;

/* How long to sleep before the queue is down to the target (0: go on). */
static inline unsigned som_audio_out_wait_us(unsigned queued,unsigned target,int rate){
    if(queued<=target||rate<=0)return 0;
    const uint64_t us=(uint64_t)(queued-target)*1000000u/(unsigned)rate;
    return us<1000u?1000u:us>SOM_AUDIO_OUT_MAX_WAIT_US?SOM_AUDIO_OUT_MAX_WAIT_US:(unsigned)us;
}

/* Frontend flags from RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE as the core
 * should see them while the proxy plays: audio on (bit 1), not hard-disabled
 * (bit 3). */
static inline int som_audio_out_env(int frontend_flags){
    return (frontend_flags|2)&~8;
}

static inline int som_audio_out_resolve(SomSdlAudioApi *a){
#ifdef _WIN32
    (void)a;return -1;                          /* the frontend plays the sound */
#else
    void *h=dlopen(NULL,RTLD_NOW);              /* the process: RetroArch's SDL2 */
    if(!h||!dlsym(h,"SDL_OpenAudioDevice")){
        h=dlopen("libSDL2-2.0.so.0",RTLD_NOW|RTLD_GLOBAL);
        if(!h)return -1;
    }
#define SOM_SDL_SYM(field,name) *(void**)(&a->field)=dlsym(h,name); if(!a->field)return -1
    SOM_SDL_SYM(init_subsystem,"SDL_InitSubSystem");
    SOM_SDL_SYM(open_device,"SDL_OpenAudioDevice");
    SOM_SDL_SYM(pause_device,"SDL_PauseAudioDevice");
    SOM_SDL_SYM(queue,"SDL_QueueAudio");
    SOM_SDL_SYM(queued_bytes,"SDL_GetQueuedAudioSize");
    SOM_SDL_SYM(clear,"SDL_ClearQueuedAudio");
    SOM_SDL_SYM(close_device,"SDL_CloseAudioDevice");
    SOM_SDL_SYM(error,"SDL_GetError");
#undef SOM_SDL_SYM
    return 0;
#endif
}

/* Open a stereo s16 output at the core's rate. api must be filled (resolve or
 * fakes). Returns 0 when playing. */
static inline int som_audio_out_open(SomAudioOut *o,double rate,unsigned latency_ms){
    if(o->state)return o->state>0?0:-1;
    o->state=-1;
    if(rate<8000.0||rate>96000.0)return -1;
    if(o->api.init_subsystem(SOM_SDL_INIT_AUDIO)!=0){
        fprintf(stderr,"[som-ai] AUDIO own output: SDL audio init failed: %s\n",o->api.error());
        return -1;
    }
    SomSdlSpec want,have;memset(&want,0,sizeof(want));memset(&have,0,sizeof(have));
    want.freq=(int)(rate+0.5);want.format=SOM_SDL_AUDIO_S16LSB;want.channels=2;want.samples=512;
    o->dev=o->api.open_device(NULL,0,&want,&have,0);
    if(!o->dev){
        fprintf(stderr,"[som-ai] AUDIO own output: open %d Hz failed: %s\n",want.freq,o->api.error());
        return -1;
    }
    o->rate=want.freq;   /* allowed_changes 0: SDL converts to the device if it must */
    if(!latency_ms)latency_ms=SOM_AUDIO_OUT_LATENCY_MS;
    o->target_frames=(unsigned)((uint64_t)o->rate*latency_ms/1000u);
    o->drop_frames=(unsigned)((uint64_t)o->rate*SOM_AUDIO_OUT_DROP_MS/1000u);
    if(o->drop_frames<o->target_frames*2u)o->drop_frames=o->target_frames*2u;
    o->api.pause_device(o->dev,0);
    o->state=1;
    fprintf(stderr,"[som-ai] AUDIO own output %d Hz (device %d Hz), %u ms queue\n",
            o->rate,have.freq,latency_ms);
    return 0;
}

static inline void som_audio_out_write(SomAudioOut *o,const int16_t *pcm,size_t frames){
    if(o->state<=0||!pcm||!frames)return;
    if(o->api.queue(o->dev,pcm,(uint32_t)(frames*4u))==0)o->frames_out+=frames;
}

/* Hold the frame loop until the queue is down to the target. A queue far
 * beyond it (the loop stalled: loading, a debugger, a paused frontend) is
 * dropped rather than played late. sleep_us is the clock (usleep; fake in
 * tests). Returns microseconds slept. */
static inline unsigned som_audio_out_pace(SomAudioOut *o,void (*sleep_us)(unsigned)){
    if(o->state<=0)return 0;
    unsigned queued=o->api.queued_bytes(o->dev)/4u,slept=0;
    if(queued>o->drop_frames){o->api.clear(o->dev);o->drops++;return 0;}
    for(;;){
        const unsigned us=som_audio_out_wait_us(queued,o->target_frames,o->rate);
        if(!us||slept>=SOM_AUDIO_OUT_MAX_WAIT_US)break;
        sleep_us(us);slept+=us;
        queued=o->api.queued_bytes(o->dev)/4u;
    }
    if(slept){o->waits++;o->wait_us+=slept;}
    return slept;
}

static inline void som_audio_out_close(SomAudioOut *o){
    if(o->state>0&&o->dev)o->api.close_device(o->dev);
    o->dev=0;o->state=0;
}
#endif
