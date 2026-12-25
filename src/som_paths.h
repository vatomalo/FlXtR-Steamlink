#ifndef FLXTR_SOM_PATHS_H
#define FLXTR_SOM_PATHS_H
/* Every art pack, setting and progress file has a fixed Steam Link path. On a
 * device without that folder (Android) FLXTR_SOM_DATA_DIR names a writable one
 * and the same file names are used there; unset, nothing changes. Include
 * after the system headers and before any file access. */
#include "som_win32_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#define SOM_DATA_PREFIX "/home/apps/retroarch/cores/experimental/"
/* The standalone core in any other frontend: when FLXTR_SOM_DATA_DIR is unset
 * and the Steam Link folder is missing, retro_load_game sets this to
 * <frontend save directory>/som-ultimate (som_data_dir_choose). */
static char som_data_dir_fallback[768];
static inline const char *som_data_path(const char *path,char *out,size_t size){
    const char *dir=getenv("FLXTR_SOM_DATA_DIR");
    if(!dir||!*dir)dir=som_data_dir_fallback;
    const size_t n=sizeof(SOM_DATA_PREFIX)-1u;
    if(!path||!dir||!*dir||strncmp(path,SOM_DATA_PREFIX,n))return path;
    const int len=snprintf(out,size,"%s/%s",dir,path+n);
    return len>0&&(size_t)len<size?out:path;
}
static inline FILE *som_data_fopen(const char *path,const char *mode){
    char b[1024];return fopen(som_data_path(path,b,sizeof(b)),mode);
}
static inline int som_data_access(const char *path,int mode){
    char b[1024];return access(som_data_path(path,b,sizeof(b)),mode);
}
static inline int som_data_unlink(const char *path){
    char b[1024];return unlink(som_data_path(path,b,sizeof(b)));
}
#ifdef _WIN32
__declspec(dllimport) int __stdcall MoveFileExA(const char *,const char *,unsigned long);
#endif
/* Replaces what is at `to` in one step, on every system: Windows' own rename
 * refuses a file that exists, so records there were never written again. */
static inline int som_data_rename(const char *from,const char *to){
    char a[1024],b[1024];
    from=som_data_path(from,a,sizeof(a));to=som_data_path(to,b,sizeof(b));
#ifdef _WIN32
    return MoveFileExA(from,to,1u|8u)?0:-1;       /* replace existing, write through */
#else
    return rename(from,to);
#endif
}
/* A small file, whole or not at all: written beside it, on the disk, then put
 * in its place. Whatever interrupts this, `path` is the old or the new one. */
static inline int som_data_put(const char *path,const char *text,size_t n){
    char temp[1024];
    if(!n||snprintf(temp,sizeof(temp),"%s.tmp",path)>=(int)sizeof(temp))return 0;
    FILE *f=som_data_fopen(temp,"wb");
    if(!f)return 0;
    int ok=fwrite(text,1,n,f)==n&&fflush(f)==0;
    if(ok)ok=fsync(fileno(f))==0;
    ok=fclose(f)==0&&ok;
    if(ok)ok=som_data_rename(temp,path)==0;
    if(!ok)som_data_unlink(temp);
    return ok;
}
static inline int som_data_mkdir(const char *path,mode_t mode){
    char b[1024];return mkdir(som_data_path(path,b,sizeof(b)),mode);
}
/* Pick the fallback data folder once, before any file is read. save_dir is
 * the frontend's save directory (may be NULL). Returns the folder in use or
 * NULL when the fixed Steam Link folder (or FLXTR_SOM_DATA_DIR) applies. */
static inline const char *som_data_dir_choose(const char *save_dir){
    const char *env=getenv("FLXTR_SOM_DATA_DIR");
    som_data_dir_fallback[0]='\0';
    if(env&&*env)return NULL;
    struct stat st;
    if(stat(SOM_DATA_PREFIX,&st)==0&&S_ISDIR(st.st_mode))return NULL;
    if(!save_dir||!*save_dir)return NULL;
    const int len=snprintf(som_data_dir_fallback,sizeof(som_data_dir_fallback),"%s/som-ultimate",save_dir);
    if(len<=0||(size_t)len>=sizeof(som_data_dir_fallback)){som_data_dir_fallback[0]='\0';return NULL;}
    mkdir(som_data_dir_fallback,0755);
    return som_data_dir_fallback;
}
#define fopen som_data_fopen
#define access som_data_access
#define unlink som_data_unlink
#define rename som_data_rename
#undef mkdir
#define mkdir som_data_mkdir
#endif
