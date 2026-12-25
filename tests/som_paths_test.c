/* Small files are replaced whole: an interrupted or failed write leaves the old one. */
#include <assert.h>
#include <dirent.h>
#include "../src/som_paths.h"
static void is(const char *path,const char *want){
    char b[64]={0};FILE *f=fopen(path,"rb");assert(f);const size_t n=fread(b,1,63,f);fclose(f);
    assert(n==strlen(want)&&!memcmp(b,want,n));
}
int main(void){
    char dir[]="/tmp/som-paths-XXXXXX",path[96],temp[104];
    assert(mkdtemp(dir));
    snprintf(path,sizeof(path),"%s/a.look",dir);snprintf(temp,sizeof(temp),"%s.tmp",path);
    assert(som_data_put(path,"one",3));is(path,"one");
    assert(som_data_put(path,"second",6));is(path,"second");               /* over an existing file */
    assert(access(temp,F_OK)!=0);
    assert(!som_data_put(path,"",0));is(path,"second");
    /* killed while writing: a half temp file is beside a whole old one, and does not disturb the next write */
    FILE *f=fopen(temp,"wb");assert(f&&fwrite("sec",1,3,f)==3&&!fclose(f));is(path,"second");
    assert(som_data_put(path,"third",5));is(path,"third");
    /* the temp file cannot be made: the old file stands */
    assert(!mkdir(temp,0755)&&!som_data_put(path,"never",5));is(path,"third");assert(!rmdir(temp));
    /* the disk is full */
    if(access("/dev/full",W_OK)==0){assert(!symlink("/dev/full",temp)&&!som_data_put(path,"full",4));is(path,"third");}
    snprintf(temp,sizeof(temp),"rm -rf %s",dir);assert(!system(temp));
    puts("som_paths_test ok");
    return 0;
}
