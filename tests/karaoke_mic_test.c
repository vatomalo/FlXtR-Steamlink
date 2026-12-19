/* The player's PCM queue with microphones mixed in, without a sound device. */
#include "../src/karaoke_audio.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#undef main

int main(void){
    const int16_t voice[]={1000,0, 0,-2000, 30000,30000, -32768,-32768};
    int16_t out[8]={10,20, 0,0, 100,-100, -5,5};
    karaoke_mic_add(out,voice,4,100);
    assert(out[0]==1010&&out[1]==1020&&out[2]==-2000&&out[4]==32767&&out[6]==-32768);

    SDL_AudioSpec wanted={0};
    karaoke_audio_prepare(&wanted,0);
    assert(!wanted.callback&&!karaoke_audio.on);
    karaoke_audio_prepare(&wanted,100);
    assert(wanted.callback==karaoke_audio_callback);

    /* Music comes out unchanged and in order across the ring's end. */
    static int16_t block[4096*2],heard[512*2];int16_t next=0,expected=0;
    for(int round=0;round<400;round++){
        while(karaoke_audio_queued(1)<48000){
            for(int i=0;i<4096*2;i++)block[i]=next++;
            assert(!karaoke_audio_queue(1,block,sizeof(block)));
        }
        karaoke_audio_callback(NULL,(Uint8*)heard,sizeof(heard));
        for(int i=0;i<512*2;i++)assert(heard[i]==expected++);
    }
    static Uint8 huge[KARAOKE_PCM_BYTES];
    assert(karaoke_audio_queue(1,huge,sizeof(huge))<0);
    karaoke_audio_clear(1);assert(!karaoke_audio_queued(1));

    /* Voices wait for one block and a little spare, then play over silence. */
    int ends[2];assert(!pipe(ends));karaoke_audio_microphone(1,ends[0]);
    for(int i=0;i<4096;i++){block[i*2]=100;block[i*2+1]=0;}
    assert(write(ends[1],block,512*4)==512*4);
    karaoke_audio_callback(NULL,(Uint8*)heard,sizeof(heard));assert(!heard[0]);
    assert(write(ends[1],block,512*4+2)==512*4+2);          /* split sample */
    karaoke_audio_callback(NULL,(Uint8*)heard,sizeof(heard));
    assert(heard[0]==100&&heard[1]==100&&heard[1023]==100);
    assert(write(ends[1],(char*)block+2,2)==2);
    /* A helper that runs ahead must not build up delay. */
    assert(write(ends[1],block,4096*4)==4096*4);
    karaoke_audio_callback(NULL,(Uint8*)heard,sizeof(heard));
    assert(heard[0]==100&&heard[1]==100);
    assert(karaoke_audio.frames<=512+KARAOKE_MIC_SPARE+KARAOKE_MIC_SLACK);
    /* It ends: music goes on. */
    close(ends[1]);
    for(int i=0;i<6;i++)karaoke_audio_callback(NULL,(Uint8*)heard,sizeof(heard));
    assert(karaoke_audio.fd==-1&&!heard[0]);
    puts("PASS: player queue and microphone mixing");
    return 0;
}
