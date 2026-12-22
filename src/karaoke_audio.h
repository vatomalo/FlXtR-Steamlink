#ifndef FLXTR_KARAOKE_AUDIO_H
#define FLXTR_KARAOKE_AUDIO_H
/* Adds the microphones to the player's own sound. The Steam Link accepts one
 * PCM output at a time, so a second program cannot play the voices. SDL's
 * queue holds up to three seconds; here the same queue is kept by the player and the
 * voices are mixed in the device callback, after it. Without microphones
 * every call goes straight to SDL. */
#include <SDL.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#include "karaoke_mic_mix.h"

enum { KARAOKE_PCM_BYTES=48000*4*4, KARAOKE_MIC_FRAMES=4800,
       KARAOKE_MIC_SPARE=240, KARAOKE_MIC_SLACK=960 };   /* 5 ms, 20 ms */
static struct {
    int on,fd,volume,ready;
    Uint8 pcm[KARAOKE_PCM_BYTES];Uint32 head,used;
    int16_t voice[KARAOKE_MIC_FRAMES*2];int frames,partial;
} karaoke_audio;

/* Take what the helper has written; keep the newest when it runs ahead. */
static inline void karaoke_audio_read_mic(int wanted){
    for(;;){
        int held=karaoke_audio.frames*4+karaoke_audio.partial;
        int room=(int)sizeof(karaoke_audio.voice)-held;
        if(room<=0){
            int drop=karaoke_audio.frames/2;
            memmove(karaoke_audio.voice,karaoke_audio.voice+drop*2,(size_t)(held-drop*4));
            karaoke_audio.frames-=drop;continue;
        }
        ssize_t got=karaoke_audio.fd<0?0:read(karaoke_audio.fd,(char*)karaoke_audio.voice+held,(size_t)room);
        if(got==0&&karaoke_audio.fd>=0){close(karaoke_audio.fd);karaoke_audio.fd=-1;}
        if(got<=0)break;
        held+=(int)got;karaoke_audio.frames=held/4;karaoke_audio.partial=held%4;
    }
    /* The microphone's clock drifts from the TV's: drop the excess. */
    if(karaoke_audio.frames>wanted+KARAOKE_MIC_SPARE+KARAOKE_MIC_SLACK){
        int drop=karaoke_audio.frames-wanted-KARAOKE_MIC_SPARE;
        memmove(karaoke_audio.voice,karaoke_audio.voice+drop*2,
                (size_t)((karaoke_audio.frames-drop)*4+karaoke_audio.partial));
        karaoke_audio.frames-=drop;
    }
}
static inline void SDLCALL karaoke_audio_callback(void *unused,Uint8 *out,int size){
    (void)unused;
    Uint32 count=karaoke_audio.used<(Uint32)size?karaoke_audio.used:(Uint32)size;
    Uint32 first=KARAOKE_PCM_BYTES-karaoke_audio.head;if(first>count)first=count;
    memcpy(out,karaoke_audio.pcm+karaoke_audio.head,first);
    memcpy(out+first,karaoke_audio.pcm,count-first);
    memset(out+count,0,(size_t)size-count);
    karaoke_audio.head=(karaoke_audio.head+count)%KARAOKE_PCM_BYTES;karaoke_audio.used-=count;

    int frames=size/4;
    karaoke_audio_read_mic(frames);
    if(!karaoke_audio.ready&&karaoke_audio.frames>=frames+KARAOKE_MIC_SPARE)karaoke_audio.ready=1;
    if(!karaoke_audio.ready)return;
    int n=karaoke_audio.frames<frames?karaoke_audio.frames:frames;
    karaoke_mic_add((int16_t*)out,karaoke_audio.voice,n,karaoke_audio.volume);
    karaoke_audio.frames-=n;
    memmove(karaoke_audio.voice,karaoke_audio.voice+n*2,(size_t)(karaoke_audio.frames*4+karaoke_audio.partial));
    if(n<frames)karaoke_audio.ready=0;          /* ran dry: gather a little first */
}
/* Before opening the device. */
static inline void karaoke_audio_prepare(SDL_AudioSpec *wanted,int volume){
    karaoke_audio.on=volume>0;karaoke_audio.volume=volume;karaoke_audio.fd=-1;
    if(karaoke_audio.on){wanted->callback=karaoke_audio_callback;wanted->samples=512;}
}
static inline void karaoke_audio_microphone(SDL_AudioDeviceID device,int fd){
    fcntl(fd,F_SETFL,fcntl(fd,F_GETFL)|O_NONBLOCK);
    SDL_LockAudioDevice(device);karaoke_audio.fd=fd;SDL_UnlockAudioDevice(device);
}
static inline int karaoke_audio_queue(SDL_AudioDeviceID device,const void *data,Uint32 size){
    if(!karaoke_audio.on)return SDL_QueueAudio(device,data,size);
    SDL_LockAudioDevice(device);
    int full=size>KARAOKE_PCM_BYTES-karaoke_audio.used;
    if(!full){
        Uint32 tail=(karaoke_audio.head+karaoke_audio.used)%KARAOKE_PCM_BYTES;
        Uint32 first=KARAOKE_PCM_BYTES-tail;if(first>size)first=size;
        memcpy(karaoke_audio.pcm+tail,data,first);
        memcpy(karaoke_audio.pcm,(const Uint8*)data+first,size-first);
        karaoke_audio.used+=size;
    }
    SDL_UnlockAudioDevice(device);
    return full?SDL_SetError("audio queue is full"):0;
}
static inline Uint32 karaoke_audio_queued(SDL_AudioDeviceID device){
    if(!karaoke_audio.on)return SDL_GetQueuedAudioSize(device);
    SDL_LockAudioDevice(device);Uint32 used=karaoke_audio.used;SDL_UnlockAudioDevice(device);
    return used;
}
static inline void karaoke_audio_clear(SDL_AudioDeviceID device){
    if(!karaoke_audio.on){SDL_ClearQueuedAudio(device);return;}
    SDL_LockAudioDevice(device);karaoke_audio.used=0;SDL_UnlockAudioDevice(device);
}
#endif
