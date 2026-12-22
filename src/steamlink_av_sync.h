/* Audio-master Steam Link scheduler. Only the video worker touches its stream.
 * The main thread feeds PCM and services controls; decoder backpressure cannot
 * block audio. Encoded overflow discards a whole dependency chain until a key
 * frame, never an arbitrary reference frame. No decoded video copies. */
#ifndef FLXTR_STEAMLINK_AV_SYNC_H
#define FLXTR_STEAMLINK_AV_SYNC_H
#include <pthread.h>
#include <stdio.h>
#include "audio_master_clock.h"
#include "karaoke_audio.h"
#define SYNC_VIDEO_PACKETS 256
#define SYNC_VIDEO_BYTES (8*1024*1024)
/* The decoder shows nothing until it holds about 45 frames. Feed those ahead of
 * the sound, and start the sound when the picture moves. */
#define SYNC_LEAD_US 250000
#define SYNC_PREFEED_US 2500000
#define SYNC_START_WAIT_US 3500000
typedef struct {AVPacket *packet;int64_t dts,pts;int reset;} SyncVideoPacket;
/* Renderer position from the SDK's statistics; -1 when unknown. Written and
 * read by the video worker only. */
static int64_t sync_screen_us=-1;
static struct {
    pthread_mutex_t mutex;pthread_t thread;int initialized,threaded,quit,paused,started,eof,error;
    SDL_AudioDeviceID device;AudioMasterClock clock;
    CSLVideoContext *context;CSLVideoStream *stream;AVRational fps;
    int64_t decode_lead;Uint32 pcm_limit;
    SyncVideoPacket queue[SYNC_VIDEO_PACKETS];int head,count,bytes,recover;
    unsigned epoch,underflows,frames,slow,dropped,resets,hardware_ms;int empty,busy,video_hold;
    int64_t last_video,video_frontier,submission_at,maximum_late,pause_at,pause_position;
    int gate,screen_known;                  /* sound waits for the picture */
    int64_t fed_at,fed_dts,screen_first,screen_base,screen_gap;
} av_sync;
static unsigned sync_epoch;
static inline int64_t sync_position_locked(void){
    if(av_sync.paused)return av_sync.pause_position;
    Uint32 queued_bytes=karaoke_audio_queued(av_sync.device);
    int64_t queued=queued_bytes/4;
    int64_t position=audio_master_read_frames_at(&av_sync.clock,queued,48000,av_gettime_relative());
    if(av_sync.started&&!av_sync.eof&&!queued&&position>=av_sync.clock.tail){
        if(!av_sync.empty)av_sync.underflows++;
        av_sync.empty=1;
    }else if(queued)av_sync.empty=0;
    return position;
}
static inline int64_t sync_position(void){
    if(!av_sync.initialized)return 0;
    pthread_mutex_lock(&av_sync.mutex);int64_t p=sync_position_locked();pthread_mutex_unlock(&av_sync.mutex);
    return p;
}
static inline void sync_pause(int pause){
    if(!av_sync.initialized)return;
    pthread_mutex_lock(&av_sync.mutex);
    int64_t now=av_gettime_relative();
    if(pause&&!av_sync.paused){
        av_sync.pause_position=sync_position_locked();av_sync.pause_at=now;
    }else if(!pause&&av_sync.paused&&av_sync.clock.observing){
        av_sync.clock.observed_at+=now-av_sync.pause_at;
    }
    /* The decoder cannot pause: it has shown its queue meanwhile. With a short
     * lead the picture waits there until the sound has caught up. */
    if(!pause&&av_sync.paused&&av_sync.started&&av_sync.decode_lead>SYNC_LEAD_US)
        av_sync.decode_lead=SYNC_LEAD_US;
    av_sync.paused=pause;
    SDL_PauseAudioDevice(av_sync.device,pause||av_sync.video_hold||!av_sync.started);
    pthread_mutex_unlock(&av_sync.mutex);
}
static inline void sync_clear_video_locked(void){
    while(av_sync.count){
        SyncVideoPacket *p=&av_sync.queue[av_sync.head];
        av_sync.bytes-=p->packet->size;av_packet_free(&p->packet);
        av_sync.head=(av_sync.head+1)%SYNC_VIDEO_PACKETS;av_sync.count--;av_sync.dropped++;
    }
}
/* Momentum in SDL's PCM queue can carry sound far ahead of a blocked
 * hardware submission. Hold only after the submitted video timeline falls
 * behind, then resume from the same PCM sample when the decoder responds. */
static inline void sync_video_hold_poll(void){
    if(!av_sync.initialized)return;
    pthread_mutex_lock(&av_sync.mutex);
    if(av_sync.started&&!av_sync.paused&&!av_sync.video_hold&&av_sync.frames&&
       av_sync.submission_at&&av_gettime_relative()-av_sync.submission_at>=180000&&
       sync_position_locked()-av_sync.video_frontier>=120000){
        av_sync.video_hold=1;
        fprintf(stderr,"AV sync: holding audio for the video decoder\n");
        SDL_PauseAudioDevice(av_sync.device,1);
    }
    pthread_mutex_unlock(&av_sync.mutex);
}
static inline void sync_gate_open_locked(int64_t lead,const char *reason){
    av_sync.gate=0;
    if(lead<SYNC_LEAD_US)lead=SYNC_LEAD_US;
    if(lead>SYNC_PREFEED_US)lead=SYNC_PREFEED_US;
    av_sync.decode_lead=lead;
    fprintf(stderr,"Video decode lead: %dms; %s\n",(int)(lead/1000),reason);
}
static inline void sync_audio_start_locked(int force){
    if(av_sync.gate&&!av_sync.started){
        if(force)sync_gate_open_locked(av_sync.frames?av_sync.fed_dts-sync_position_locked():0,"sound started without waiting");
        else if(av_sync.frames)return;      /* the worker is watching the picture */
    }
    if(!av_sync.started&&audio_master_can_start(karaoke_audio_queued(av_sync.device),
                                               av_sync.pcm_limit,av_sync.frames,force)){
        av_sync.started=1;
        if(!av_sync.paused&&!av_sync.video_hold)SDL_PauseAudioDevice(av_sync.device,0);
    }
}
/* Worker only: read the picture's position, and release the sound with it. */
static inline void sync_screen_poll(void){
    unsigned hardware_ms=av_sync.stream?SLVideo_GetQueuedVideoMS(av_sync.stream):0;
    pthread_mutex_lock(&av_sync.mutex);
    av_sync.hardware_ms=hardware_ms;
    int moving=0;
    if(sync_screen_us>0&&av_sync.frames){
        if(!av_sync.screen_known){av_sync.screen_known=1;av_sync.screen_base=sync_screen_us;}
        moving=sync_screen_us>av_sync.screen_base;
        av_sync.screen_gap=av_sync.screen_first+sync_screen_us-av_sync.screen_base-sync_position_locked();
    }
    if(av_sync.gate&&!av_sync.started&&!av_sync.paused&&av_sync.frames){
        int64_t lead=av_sync.fed_dts-sync_position_locked();
        int sound=karaoke_audio_queued(av_sync.device)>=48000u*4u/5u;
        if(moving&&sound)sync_gate_open_locked(lead,"sound started with the picture");
        else if(!av_sync.screen_known&&av_sync.frames>=8&&sound)
            sync_gate_open_locked(SYNC_LEAD_US,"picture position unavailable");
        else if(av_gettime_relative()-av_sync.fed_at>SYNC_START_WAIT_US)
            sync_gate_open_locked(lead,"picture did not move in time");
        if(!av_sync.gate)sync_audio_start_locked(1);
    }
    pthread_mutex_unlock(&av_sync.mutex);
}
static inline void *sync_video_worker(void *unused){
    (void)unused;
    for(;;){
        pthread_mutex_lock(&av_sync.mutex);
        int quit=av_sync.quit,ready=!av_sync.quit&&av_sync.count&&!av_sync.paused;
        SyncVideoPacket item={0};
        if(ready){item=av_sync.queue[av_sync.head];av_sync.head=(av_sync.head+1)%SYNC_VIDEO_PACKETS;
            av_sync.count--;av_sync.bytes-=item.packet->size;av_sync.busy=1;}
        pthread_mutex_unlock(&av_sync.mutex);
        if(quit)break;
        if(!ready){if(av_sync.gate)sync_screen_poll();SDL_Delay(2);continue;}
        int discard=0;
        for(;;){
            pthread_mutex_lock(&av_sync.mutex);
            int64_t master=sync_position_locked();quit=av_sync.quit;
            int pause=av_sync.paused||!av_sync.clock.ready,ending=av_sync.eof;
            int64_t audio_end=av_sync.clock.tail;
            pthread_mutex_unlock(&av_sync.mutex);
            if(quit)break;
            /* Feed decode-order DTS with the configured decode lead. PTS remains diagnostic;
             * B-frame references must keep their encoded ordering. */
            int64_t late=master-item.dts;
            if(late>300000&&!item.reset){
                /* Catch up only when a newer independent decode point already
                 * exists. Otherwise keep the reference chain intact and let
                 * fast submissions recover rather than freezing for a GOP. */
                pthread_mutex_lock(&av_sync.mutex);
                int skip=-1;
                for(int i=0;i<av_sync.count;i++){
                    SyncVideoPacket *p=&av_sync.queue[(av_sync.head+i)%SYNC_VIDEO_PACKETS];
                    if((p->packet->flags&AV_PKT_FLAG_KEY)&&p->dts<=master+100000&&p->dts>item.dts)skip=i;
                }
                if(skip>=0){
                    for(int i=0;i<skip;i++){
                        SyncVideoPacket *p=&av_sync.queue[av_sync.head];
                        av_sync.bytes-=p->packet->size;av_packet_free(&p->packet);
                        av_sync.head=(av_sync.head+1)%SYNC_VIDEO_PACKETS;av_sync.count--;av_sync.dropped++;
                    }
                    av_sync.queue[av_sync.head].reset=1;av_sync.dropped++;discard=1;
                }
                pthread_mutex_unlock(&av_sync.mutex);
                if(discard)break;
            }
            if(ending&&!pause&&item.dts>audio_end+500000){discard=1;break;}
            if(!pause&&item.dts<=master+av_sync.decode_lead)break;
            if(av_sync.gate)sync_screen_poll();
            SDL_Delay(2);
        }
        if(quit||discard){av_packet_free(&item.packet);pthread_mutex_lock(&av_sync.mutex);av_sync.busy=0;pthread_mutex_unlock(&av_sync.mutex);if(quit)break;continue;}
        const int64_t began=av_gettime_relative();
        pthread_mutex_lock(&av_sync.mutex);
        av_sync.submission_at=began;
        pthread_mutex_unlock(&av_sync.mutex);
        if(item.reset){
            SLVideo_FreeStream(av_sync.stream);
            av_sync.stream=SLVideo_CreateStream(av_sync.context,k_ESLVideoFormatH264,0);
            if(av_sync.stream&&av_sync.fps.num>0&&av_sync.fps.den>0)
                SLVideo_SetStreamTargetFramerate(av_sync.stream,av_sync.fps.num,av_sync.fps.den);
            pthread_mutex_lock(&av_sync.mutex);av_sync.resets++;pthread_mutex_unlock(&av_sync.mutex);
        }
        int error=!av_sync.stream||SLVideo_BeginFrame(av_sync.stream,item.packet->size)<0||
            SLVideo_WriteFrameData(av_sync.stream,item.packet->data,item.packet->size)<0||
            SLVideo_SubmitFrame(av_sync.stream)<0;
        int64_t elapsed=av_gettime_relative()-began;
        int64_t threshold=250000;
        if(av_sync.fps.num>0&&av_sync.fps.den>0){
            int64_t triple=3000000LL*av_sync.fps.den/av_sync.fps.num;
            if(triple>threshold)threshold=triple;
        }
        pthread_mutex_lock(&av_sync.mutex);
        av_sync.busy=0;av_sync.submission_at=0;
        if(av_sync.video_hold){
            av_sync.video_hold=0;
            if(!error&&!av_sync.paused)SDL_PauseAudioDevice(av_sync.device,0);
        }
        if(error)av_sync.error=1;
        else{
            if(!av_sync.frames||item.reset||item.pts>av_sync.video_frontier)
                av_sync.video_frontier=item.pts;
            if(!av_sync.frames||item.reset){
                av_sync.fed_at=began;av_sync.screen_first=item.pts;av_sync.screen_known=0;
            }
            av_sync.fed_dts=item.dts;
            av_sync.frames++;av_sync.last_video=item.pts;
            sync_audio_start_locked(0);
            int64_t late=sync_position_locked()-item.pts;
            if(late>av_sync.maximum_late)av_sync.maximum_late=late;
            if(elapsed>=threshold&&av_sync.started)av_sync.slow++;
        }
        pthread_mutex_unlock(&av_sync.mutex);
        av_packet_free(&item.packet);
        if(error)break;
        sync_screen_poll();
    }
    return NULL;
}
static inline int sync_open(SDL_AudioDeviceID device,int samples,CSLVideoContext *context,CSLVideoStream *stream,
                     AVRational fps,int64_t position){
    memset(&av_sync,0,sizeof(av_sync));pthread_mutex_init(&av_sync.mutex,NULL);
    av_sync.initialized=1;av_sync.epoch=++sync_epoch;av_sync.device=device;av_sync.context=context;av_sync.stream=stream;av_sync.fps=fps;
    /* A fixed lead in this file turns the wait for the picture off. */
    int lead_ms=SYNC_PREFEED_US/1000,requested=0;char extra;
    av_sync.gate=1;sync_screen_us=-1;
    FILE *timing=fopen("video-decode-lead-ms","r");
    if(timing){
        if(fscanf(timing,"%d %c",&requested,&extra)==1&&requested>=100&&requested<=2000){lead_ms=requested;av_sync.gate=0;}
        fclose(timing);
    }
    av_sync.decode_lead=(int64_t)lead_ms*1000;
    int reserve_ms=lead_ms+250;if(reserve_ms<500)reserve_ms=500;
    av_sync.pcm_limit=(Uint32)reserve_ms*48000*4/1000;
    if(!av_sync.gate)fprintf(stderr,"Video decode lead: %dms; PCM reserve limit: %dms; audio starts with 200ms PCM and primed video\n",lead_ms,reserve_ms);
    audio_master_reset(&av_sync.clock,position,(int64_t)samples*1000000/48000);
    if(pthread_create(&av_sync.thread,NULL,sync_video_worker,NULL))return -1;
    av_sync.threaded=1;return 0;
}
static inline int sync_video_queue(AVPacket *packet,AVRational time_base,int64_t offset){
    if(packet->size<1||packet->size>SYNC_VIDEO_BYTES)return -1;
    AVPacket *copy=av_packet_clone(packet);if(!copy)return -1;
    /* Hardware consumes Annex B bytes only; do not retain arbitrary demux side
     * data in every queued reference (it is not covered by the payload cap). */
    av_packet_free_side_data(copy);
    int64_t dts=packet->dts!=AV_NOPTS_VALUE?packet->dts:packet->pts;
    int64_t pts=packet->pts!=AV_NOPTS_VALUE?packet->pts:dts;
    pthread_mutex_lock(&av_sync.mutex);
    if(dts==AV_NOPTS_VALUE){
        int64_t duration=av_sync.fps.num>0?1000000LL*av_sync.fps.den/av_sync.fps.num:40000;
        dts=av_sync.count?av_sync.queue[(av_sync.head+av_sync.count-1)%SYNC_VIDEO_PACKETS].dts+duration:sync_position_locked();
        pts=dts;
    }else{
        dts=av_rescale_q(dts,time_base,AV_TIME_BASE_Q)-offset;
        pts=av_rescale_q(pts,time_base,AV_TIME_BASE_Q)-offset;
    }
    if(av_sync.count==SYNC_VIDEO_PACKETS||av_sync.bytes+packet->size>SYNC_VIDEO_BYTES){
        sync_clear_video_locked();av_sync.recover=1;
    }
    int reset=av_sync.recover;
    if(reset&&(!(packet->flags&AV_PKT_FLAG_KEY)||dts<sync_position_locked()-100000)){
        av_sync.dropped++;pthread_mutex_unlock(&av_sync.mutex);av_packet_free(&copy);return 0;
    }
    av_sync.recover=0;
    SyncVideoPacket *p=&av_sync.queue[(av_sync.head+av_sync.count)%SYNC_VIDEO_PACKETS];
    *p=(SyncVideoPacket){copy,dts,pts,reset};av_sync.count++;av_sync.bytes+=packet->size;
    pthread_mutex_unlock(&av_sync.mutex);return 0;
}
static inline void sync_audio_start(int force){
    pthread_mutex_lock(&av_sync.mutex);
    sync_audio_start_locked(force);
    pthread_mutex_unlock(&av_sync.mutex);
}
static inline int sync_audio_queue(const uint8_t *pcm,int samples,int64_t timestamp){
    pthread_mutex_lock(&av_sync.mutex);
    int error=karaoke_audio_queue(av_sync.device,pcm,(Uint32)samples*4);
    if(!error){
        int first=!av_sync.clock.ready;
        audio_master_append(&av_sync.clock,timestamp,samples,48000);
        if(first&&av_sync.paused)av_sync.pause_position=av_sync.clock.position;
    }
    pthread_mutex_unlock(&av_sync.mutex);
    if(!error)sync_audio_start(0);
    return error;
}
static inline CSLVideoStream *sync_close(void){
    if(!av_sync.initialized)return NULL;
    pthread_mutex_lock(&av_sync.mutex);av_sync.quit=1;pthread_mutex_unlock(&av_sync.mutex);
    if(av_sync.threaded)pthread_join(av_sync.thread,NULL);
    sync_clear_video_locked();CSLVideoStream *stream=av_sync.stream;
    pthread_mutex_destroy(&av_sync.mutex);av_sync.initialized=0;return stream;
}
#endif
