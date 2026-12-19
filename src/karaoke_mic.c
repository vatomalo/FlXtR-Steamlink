/* Record the SingStar microphones for the player: 48 kHz stereo 16-bit PCM,
 * one handset per channel, written to standard output. The player adds it to
 * its own sound (karaoke_audio.h). A separate program keeps ALSA and a
 * receiver that comes and goes out of the player. It ends with the player. */
#define _GNU_SOURCE
#include <alsa/asoundlib.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <unistd.h>

enum { RATE=48000, PERIOD=RATE/200 };       /* 5 ms blocks */

static volatile sig_atomic_t stopped;
static void stop(int signal_number){(void)signal_number;stopped=1;}

/* The SingStar receiver's card, or the first other capture device. */
static int find_microphone(char *name,size_t size){
    int card=-1,found=-1;
    while(!snd_card_next(&card)&&card>=0){
        char control[16];snprintf(control,sizeof(control),"hw:%d",card);
        snd_ctl_t *ctl;if(snd_ctl_open(&ctl,control,0)<0)continue;
        snd_ctl_card_info_t *info;snd_ctl_card_info_alloca(&info);
        snd_pcm_info_t *pcm;snd_pcm_info_alloca(&pcm);
        snd_pcm_info_set_device(pcm,0);snd_pcm_info_set_stream(pcm,SND_PCM_STREAM_CAPTURE);
        if(!snd_ctl_card_info(ctl,info)&&!snd_ctl_pcm_info(ctl,pcm)){
            int wireless=strstr(snd_ctl_card_info_get_name(info),"Mic")!=NULL;
            if(found<0||wireless)found=card;
            if(wireless){snd_ctl_close(ctl);break;}
        }
        snd_ctl_close(ctl);
    }
    if(found<0)return 0;
    snprintf(name,size,"plughw:%d,0",found);
    return 1;
}

static snd_pcm_t *open_capture(void){
    char name[24];snd_pcm_t *capture=NULL;
    if(!find_microphone(name,sizeof(name)))return NULL;
    int rc=snd_pcm_open(&capture,name,SND_PCM_STREAM_CAPTURE,0);
    if(rc>=0)rc=snd_pcm_set_params(capture,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,RATE,1,20000);
    if(rc>=0)rc=snd_pcm_start(capture);
    if(rc<0){
        fprintf(stderr,"Microphone %s: %s\n",name,snd_strerror(rc));
        if(capture)snd_pcm_close(capture);
        return NULL;
    }
    fprintf(stderr,"Microphone %s open\n",name);
    return capture;
}

int main(void){
    prctl(PR_SET_PDEATHSIG,SIGTERM);
    if(getppid()==1)return 0;
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGPIPE,SIG_IGN);
    snd_pcm_t *capture=NULL;int16_t block[PERIOD*2];
    while(!stopped){
        if(!capture&&!(capture=open_capture())){sleep(1);continue;}  /* can be plugged in later */
        snd_pcm_sframes_t got=snd_pcm_readi(capture,block,PERIOD);
        if(got==-EPIPE&&snd_pcm_recover(capture,(int)got,1)>=0){snd_pcm_start(capture);continue;}
        if(got<0){snd_pcm_close(capture);capture=NULL;continue;}
        if(got>0&&write(STDOUT_FILENO,block,(size_t)got*4)<0)break;
    }
    if(capture)snd_pcm_close(capture);
    return 0;
}
