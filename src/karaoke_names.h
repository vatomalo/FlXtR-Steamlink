#ifndef FLXTR_KARAOKE_NAMES_H
#define FLXTR_KARAOKE_NAMES_H
/* Names for local karaoke videos, whose file names must be ASCII:
 * karaoke-names.tsv (file name without extension, tab, name), the guest
 * setlist (video ID, tab, name), or else the file name made readable. */
#include <stdio.h>
#include <string.h>

static int karaoke_name_lookup(const char *table,const char *key,char *out,size_t size){
    FILE *file=fopen(table,"r");if(!file)return 0;
    char line[512];int found=0;
    while(!found&&fgets(line,sizeof(line),file)){
        char *name=strchr(line,'\t');if(!name)continue;
        *name++=0;name[strcspn(name,"\t\r\n")]=0;
        if(strcmp(line,key)||!*name)continue;
        size_t n=strlen(name);
        if(n>=size){n=size-1;while(n&&((unsigned char)name[n]&0xc0)==0x80)n--;}
        memcpy(out,name,n);out[n]=0;found=1;
    }
    fclose(file);return found;
}
static void karaoke_name(const char *file,char *out,size_t size){
    char base[128];snprintf(base,sizeof(base),"%.127s",file);
    char *dot=strrchr(base,'.');if(dot)*dot=0;
    if(karaoke_name_lookup("karaoke-names.tsv",base,out,size))return;
    if(!strncmp(base,"karaoke-yt-",11)&&karaoke_name_lookup("karaoke-setlist.tsv",base+11,out,size))return;
    const char *start=strncmp(base,"karaoke-",8)||!base[8]?base:base+8;
    size_t length=strlen(start);if(length>=size)length=size-1;
    memcpy(out,start,length);out[length]=0;
    if(strncmp(base,"karaoke-yt-",11))
        for(char *c=out;*c;c++)if(*c=='_'||*c=='-')*c=' ';
}
#endif
