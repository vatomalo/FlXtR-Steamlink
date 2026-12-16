/* FlXtR timed guide data. The media file remains independently playable. */
#ifndef FLXTR_KARAOKE_GUIDE_H
#define FLXTR_KARAOKE_GUIDE_H
#include "phone_media.h"
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

enum { KARAOKE_LYRICS=1, KARAOKE_PITCH=2, KARAOKE_CHORDS=4, KARAOKE_ALL=7 };
#define KARAOKE_GUIDE_HEADER "FLXTR-KARAOKE-1"
#define KARAOKE_GUIDE_LIMIT 4096
#define KARAOKE_CUE_TEXT 384
typedef struct {int start,end,pitch;char kind,text[KARAOKE_CUE_TEXT];} KaraokeCue;
typedef struct {KaraokeCue cues[KARAOKE_GUIDE_LIMIT];int count,features,layers,pinyin;} KaraokeGuide;

static inline int karaoke_guide_has(const KaraokeGuide *guide,int layers){
    return guide->features&guide->layers&layers;
}

/* YouTube uploads with the vocals removed: SkyLoft can make their guides. */
static inline int karaoke_video_title(const char *title){
    static const char *const marks[]={"karaoke","instrumental","off vocal","backing track",
        "sing along","sing-along","minus one","ktv","伴奏","卡拉ok","卡拉ＯＫ","卡拉ｏｋ",
        "カラオケ","노래방","오프보컬"};
    char lower[200];size_t n=0;
    for(;title[n]&&n<sizeof(lower)-1;n++){char c=title[n];lower[n]=(char)(c>='A'&&c<='Z'?c+32:c);}
    lower[n]=0;
    for(size_t i=0;i<sizeof(marks)/sizeof(marks[0]);i++)if(strstr(lower,marks[i]))return 1;
    return 0;
}
static inline int karaoke_guide_path(const char *video,char *out,size_t capacity){
    if(!phone_local_media(video))return 0;
    const char *extension=strrchr(video,'.');
    if(!extension||(strcasecmp(extension,".mp4")&&strcasecmp(extension,".mkv")))return 0;
    int n=snprintf(out,capacity,"%.*s.flxguide",(int)(extension-video),video);
    return n>0&&(size_t)n<capacity&&phone_local_media(out);
}
static inline int karaoke_guide_load(KaraokeGuide *guide,const char *path,int features){
    guide->count=0;guide->features=features&KARAOKE_ALL;guide->layers=0;guide->pinyin=0;
    if(!guide->features)return 0;
    FILE *file=fopen(path,"r");
    if(!file)return 0;
    char line[512];
    if(!fgets(line,sizeof(line),file)||strcspn(line,"\r\n")!=sizeof(KARAOKE_GUIDE_HEADER)-1||
       strncmp(line,KARAOKE_GUIDE_HEADER,sizeof(KARAOKE_GUIDE_HEADER)-1)){
        fclose(file);return 0;
    }
    int previous=-1;
    while(guide->count<KARAOKE_GUIDE_LIMIT&&fgets(line,sizeof(line),file)){
        if(!strchr(line,'\n')&&!feof(file)){
            int c;while((c=fgetc(file))!='\n'&&c!=EOF){}
            continue;
        }
        KaraokeCue cue={0};
        int used=0;
        if(sscanf(line,"%c\t%7d\t%7d\t%n",&cue.kind,&cue.start,&cue.end,&used)!=3||!used||
           cue.start<previous||cue.start<0||cue.end<=cue.start||cue.end>3600000)continue;
        char *value=line+used;
        value[strcspn(value,"\r\n")]=0;
        if(cue.kind=='N'){
            char *end;
            long pitch=strtol(value,&end,10);
            if(end==value||*end||pitch< -48||pitch>67)continue;
            cue.pitch=(int)pitch;
            guide->layers|=KARAOKE_PITCH;
        }else if((cue.kind=='L'||cue.kind=='R'||cue.kind=='C')&&*value){
            size_t length=strlen(value);
            size_t limit=cue.kind=='R'?sizeof(cue.text)-1:cue.kind=='L'?159:80;
            if(length>limit){
                length=limit;
                while(length&&((unsigned char)value[length]&0xc0)==0x80)length--;
            }
            memcpy(cue.text,value,length);
            guide->layers|=cue.kind=='C'?KARAOKE_CHORDS:KARAOKE_LYRICS;
            if(cue.kind=='R')guide->pinyin=1;
        }else continue;
        previous=cue.start;guide->cues[guide->count++]=cue;
    }
    fclose(file);return guide->count;
}
#endif
