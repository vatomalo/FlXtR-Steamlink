#ifndef FLXTR_KARAOKE_MIC_MIX_H
#define FLXTR_KARAOKE_MIC_MIX_H
#include <stdint.h>
/* Each SingStar handset is one channel: add both to the centre, so either
 * singer is heard from both speakers. Volume is a percentage. */
static void karaoke_mic_add(int16_t *out,const int16_t *voice,int frames,int volume){
    for(int i=0;i<frames;i++){
        int sung=(voice[i*2]+voice[i*2+1])*volume/100;
        for(int side=0;side<2;side++){
            int value=out[i*2+side]+sung;
            out[i*2+side]=(int16_t)(value>32767?32767:value<-32768?-32768:value);
        }
    }
}
#endif
