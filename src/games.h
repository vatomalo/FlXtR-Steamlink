/* Local RetroArch importer; desktop core downloads are explicit user actions. */
#include <dirent.h>
#include <limits.h>
#include <openssl/sha.h>
#include <openssl/evp.h>
#ifndef _WIN32
#include <sys/wait.h>
#endif
#include "windows_archive.h"
#include <fcntl.h>
#include <errno.h>
#define GAME_LIMIT 2048
#include "desktop_retroarch.h"
#include "game_output.h"
#include "rom_core_preferences.h"
#include "rom_cover_preferences.h"
#include "rom_state_preferences.h"
static int game_prepare_cheats(const char *core,const char *rom,const char *key,char *database,size_t cap);
static int game_prepare_state_shadows(const char *rom,const char *key,const char *core);
#define FLXTR_GAME_CONFIG
#include "game_scaling.h"
#undef FLXTR_GAME_CONFIG
#include "platform_process.h"
static const char *games_executable;
static int game_absolute(const char *p){return p&&(p[0]=='/'
#ifdef _WIN32
 ||(isalpha((unsigned char)p[0])&&p[1]==':'&&(p[2]=='/'||p[2]=='\\'))
#endif
 );}
static const char *games_home(void){const char *p=getenv("FLXTR_RETROARCH_HOME");if(p&&game_absolute(p))return p;
#ifdef _WIN32
static char home[PATH_MAX];snprintf(home,sizeof(home),"%s/retroarch",flxtr_win_binary_dir());return home;
#else
return "/home/apps/retroarch";
#endif
}
static int game_file(const char *p){struct stat st;return game_absolute(p)&&!stat(p,&st)&&S_ISREG(st.st_mode)&&!access(p,R_OK);}
/* Side-by-side builds: never replace system cores or a per-ROM choice. */
static int game_bundled_core(const char *current,char *out,size_t cap){
    if(getenv("FLXTR_USE_SYSTEM_CORES"))return 0;
    const char *base=strrchr(current,'/');base=base?base+1:current;
    const char *name=NULL;
    if(!strcmp(base,"snes9x2005_libretro" FLXTR_CORE_EXT))name="snes9x2005_flxtr_libretro" FLXTR_CORE_EXT;
    if(!strcmp(base,"mame2003_plus_libretro" FLXTR_CORE_EXT))name="mame2003_plus_flxtr_libretro" FLXTR_CORE_EXT;
    char cwd[PATH_MAX];if(!name||!getcwd(cwd,sizeof(cwd)))return 0;
    int n=snprintf(out,cap,"%s/cores/%s",cwd,name);
    return n>0&&n<(int)cap&&game_file(out);
}
#include "native_sdl_runtime.h"
static inline void game_native_sdl(void){native_sdl_runtime("Game");}
static json_object *games_read(const char *path){struct stat st;if(stat(path,&st)||st.st_size>8*1024*1024)return NULL;return json_object_from_file(path);}
static const char *game_core(const char *path){
    const char *ext=strrchr(path,'.');if(!ext)return NULL;ext++;
    if(!strcasecmp(ext,"cso")||
       ((!strcasecmp(ext,"iso")||!strcasecmp(ext,"pbp"))&&
        (rom_path_contains(path,"/psp/")||rom_path_contains(path,"/pspiso/"))))return "ppsspp";
    if(!strcasecmp(ext,"nes")||!strcasecmp(ext,"unf")||!strcasecmp(ext,"unif"))return "fceumm";
    if(!strcasecmp(ext,"sfc")||!strcasecmp(ext,"smc"))return "snes9x2005";
    if(!strcasecmp(ext,"gba"))return
#ifdef FLXTR_DESKTOP
        "mgba";
#else
        "gpsp";
#endif
    if(!strcasecmp(ext,"gb")||!strcasecmp(ext,"gbc"))return "gambatte";
    if(!strcasecmp(ext,"md")||!strcasecmp(ext,"gen")||!strcasecmp(ext,"smd")||!strcasecmp(ext,"sms")||!strcasecmp(ext,"gg"))return "picodrive";
    if(!strcasecmp(ext,"cue")||!strcasecmp(ext,"pbp")||!strcasecmp(ext,"chd")||!strcasecmp(ext,"m3u")||
       (!strcasecmp(ext,"iso")&&rom_platform_for_path(path)==5))return
#ifdef FLXTR_DESKTOP
        "mednafen_psx";
#else
        "pcsx_rearmed";
#endif
    if(!strcasecmp(ext,"a26"))return "stella";
    if(!strcasecmp(ext,"zip")){
        /* Neo Geo uses a shared BIOS ZIP alongside game ZIPs. Never launch
         * neogeo.zip itself as a game. Prefer FBNeo when installed. */
        const char *base=strrchr(path,'/');base=base?base+1:path;
        if(!strcasecmp(base,"neogeo.zip"))return NULL;
        if(strcasestr(path,"/neogeo/")||strcasestr(path,"/neo-geo/"))return "fbneo";
        if(strcasestr(path,"/mame/"))return "mame2003_plus";
        if(strcasestr(path,"/nes/"))return "fceumm";
        if(strcasestr(path,"/snes/"))return "snes9x2005";
        if(strcasestr(path,"/gba/"))return "gpsp";
    }return NULL;
}
/* Exact content comparison is used only for equal-size, same-name candidates.
 * Streaming avoids loading large disc images into memory or relying on hashes.
 */
static int game_same_contents(const char *a,const char *b){
    FILE *x=fopen(a,"rb"),*y=fopen(b,"rb");
    if(!x||!y){if(x)fclose(x);if(y)fclose(y);return 0;}
    unsigned char xa[16384],yb[16384];int equal=1;
    for(;;){
        size_t nx=fread(xa,1,sizeof(xa),x),ny=fread(yb,1,sizeof(yb),y);
        if(nx!=ny||memcmp(xa,yb,nx)){equal=0;break;}
        if(nx<sizeof(xa)){
            if(ferror(x)||ferror(y))equal=0;
            break;
        }
    }
    if(fclose(x)||fclose(y))equal=0;
    return equal;
}
static void game_add(json_object *games,const char *rom,const char *core,const char *label){
    if(json_object_array_length(games)>=GAME_LIMIT||!game_file(rom))return;
    /* A ROM can be indexed through playlists and directory scans under aliases.
     * Filter duplicate entries by filesystem identity without deleting ROMs.
     */
    struct stat candidate;
    if(stat(rom,&candidate))return;
    for(size_t i=0;i<(size_t)json_object_array_length(games);i++){
        const char *existing=string(json_object_array_get_idx(games,i),"rom");
        if(!strcmp(existing,rom))return;
        struct stat seen;
        if(stat(existing,&seen))continue;
        /* Windows gives every file the number 0: that says nothing about identity. */
        if(candidate.st_ino&&candidate.st_dev==seen.st_dev&&candidate.st_ino==seen.st_ino)return;
        /* Separate installations or mounts can contain byte-identical ROMs.
         * Match basename and size first, then verify every byte. Preserve
         * differing regions, hacks and revisions rather than title-matching.
         */
        const char *left=strrchr(existing,'/'),*right=strrchr(rom,'/');
        left=left?left+1:existing;right=right?right+1:rom;
        if(candidate.st_size==seen.st_size&&!strcasecmp(left,right)&&
           game_same_contents(existing,rom))return;
    }
    const char *name=strrchr(rom,'/');name=name?name+1:rom;char title[80];clean(title,sizeof(title),label&&*label?label:name);
    if(!label||!*label){char *dot=strrchr(title,'.');if(dot)*dot=0;}
    json_object *g=json_object_new_object();json_object_object_add(g,"title",json_object_new_string(title));
    json_object_object_add(g,"rom",json_object_new_string(rom));json_object_object_add(g,"core",json_object_new_string(core));json_object_array_add(games,g);
}
static void game_infer(json_object *games,const char *rom,const char *label){
    const char *name=game_core(rom);if(!name)return;
    const char *options[12]={name,NULL};int option_count=1;
    const char *alternatives=!strcmp(name,"snes9x2005")?"snes9x2005_flxtr snes9x2005_plus_flxtr snes9x2010 snes9x_next snes9x catsfc":
        !strcmp(name,"fbneo")?"fbalpha2012_neogeo fbalpha2012 mame2003_plus mame2003 mame2000":
        !strcmp(name,"fceumm")?"nestopia quicknes":!strcmp(name,"gambatte")?"gearboy":!strcmp(name,"gpsp")?"mgba":!strcmp(name,"pcsx_rearmed")?"mednafen_psx":
        !strcmp(name,"mednafen_psx")?"pcsx_rearmed":!strcmp(name,"picodrive")?"genesis_plus_gx":"";
    char choices[256];snprintf(choices,sizeof(choices),"%s",alternatives);char *save=NULL;
    for(char *part=strtok_r(choices," ",&save);part&&option_count<11;part=strtok_r(NULL," ",&save))options[option_count++]=part;
    char cwd[PATH_MAX]="",core[PATH_MAX],roots[3][PATH_MAX];if(!getcwd(cwd,sizeof(cwd)))cwd[0]=0;
    roots[0][0]=0;size_t cwd_length=strlen(cwd);if(cwd_length+7<=sizeof(roots[0])){memcpy(roots[0],cwd,cwd_length);strcpy(roots[0]+cwd_length,"/cores");}
    snprintf(roots[1],sizeof(roots[1]),"%s/cores",games_home());
    snprintf(roots[2],sizeof(roots[2]),"%s/.home/.config/retroarch/cores",games_home());
    for(int choice=0;choice<option_count;choice++)for(int root=0;root<3;root++){
        if(!roots[root][0])continue;
        int n=snprintf(core,sizeof(core),"%s/%s_libretro" FLXTR_CORE_EXT,roots[root],options[choice]);
        if(n>0&&n<(int)sizeof(core)&&game_file(core)){game_add(games,rom,core,label);return;}
    }
    /* Keep the ROM discoverable and explain the missing core instead of hiding it. */
    snprintf(core,sizeof(core),"%s/cores/%s_libretro" FLXTR_CORE_EXT,games_home(),name);
    game_add(games,rom,core,label);
}
static void game_playlist(json_object *games,const char *path){
    json_object *root=games_read(path),*items=field(root,"items");
    if(items&&json_object_is_type(items,json_type_array))for(size_t i=0;i<(size_t)json_object_array_length(items)&&i<GAME_LIMIT;i++){
        json_object *g=json_object_array_get_idx(items,i);const char *rom=string(g,"path"),*core=string(g,"core_path"),*label=string(g,"label");
        if(game_file(core))game_add(games,rom,core,label);else game_infer(games,rom,label);
    }
    int parsed=items!=NULL;json_object_put(root);
    /* RetroArch 1.6 also uses six-line playlists. */
    if(parsed)return;
    FILE *f=fopen(path,"r");if(!f)return;char rows[6][PATH_MAX];int n=0;
    while(n<GAME_LIMIT&&fgets(rows[0],sizeof(rows[0]),f)){
        int ok=1;for(int i=1;i<6;i++)if(!fgets(rows[i],sizeof(rows[i]),f)){ok=0;break;}if(!ok)break;
        for(int i=0;i<6;i++)rows[i][strcspn(rows[i],"\r\n")]=0;
        if(game_file(rows[2]))game_add(games,rows[0],rows[2],rows[1]);else game_infer(games,rows[0],rows[1]);n++;
    }fclose(f);
}
static int game_visited;
static void game_scan(json_object *games,const char *path,int depth,int playlists){
    if(depth>5||json_object_array_length(games)>=GAME_LIMIT)return;
    DIR *d=opendir(path);if(!d)return;struct dirent *de;
    while(game_visited<50000&&(de=readdir(d))){
        if(de->d_name[0]=='.')continue;
        game_visited++;
        char file[PATH_MAX];if(snprintf(file,sizeof(file),"%s/%s",path,de->d_name)>=(int)sizeof(file))continue;
        struct stat st;if(lstat(file,&st))continue;
        if(S_ISDIR(st.st_mode))game_scan(games,file,depth+1,playlists);
        else if(S_ISREG(st.st_mode)){
            const char *ext=strrchr(file,'.');
            if(playlists){if(ext&&!strcasecmp(ext,".lpl"))game_playlist(games,file);}
            else game_infer(games,file,NULL);
        }
    }closedir(d);
}
#ifdef FLXTR_DESKTOP
/* The worker runs in the persistent FlXtR data directory. */
static void games_ensure_local_roms(void){
    static const char *const folders[]={"NES","SNES","GB","GBC","GBA","PlayStation","PSP","NeoGeo","Arcade","MegaDrive","N64","Dreamcast","ScummVM","Other"};
    if(mkdir("roms",0700)&&errno!=EEXIST)return;
    for(size_t i=0;i<sizeof(folders)/sizeof(folders[0]);i++){
        char path[128];snprintf(path,sizeof(path),"roms/%s",folders[i]);
        if(mkdir(path,0700)&&errno!=EEXIST)fprintf(stderr,"ROM folder unavailable: %s\n",path);
    }
}
#endif
static json_object *games_import(void){
    json_object *games=json_object_new_array();char path[PATH_MAX];game_visited=0;
    /* Preserve valid explicitly imported entries and their order during migration.
     * Directory rescans add discoveries; they must not erase custom library paths. */
    json_object *previous=games_read("games.json");
    if(previous&&json_object_is_type(previous,json_type_array))for(size_t i=0;i<(size_t)json_object_array_length(previous)&&i<GAME_LIMIT;i++){
        json_object *item=json_object_array_get_idx(previous,i);
        const char *rom=string(item,"rom"),*core=string(item,"core"),*label=string(item,"title");
        if(!game_file(rom))continue;
        if(game_file(core))game_add(games,rom,core,label);
        else if(game_core(rom))game_infer(games,rom,label);
        else if(game_absolute(core))game_add(games,rom,core,label);
    }
    if(previous)json_object_put(previous);

#ifdef FLXTR_DESKTOP
    games_ensure_local_roms();
    const char *custom=getenv("FLXTR_ROM_DIR");
    if(custom&&game_absolute(custom)&&strlen(custom)<sizeof(path)){
        /* An own copy: the Windows getenv reuses its buffers during the scan.
         * Its value also has backslashes; library paths use slashes. */
        strcpy(path,custom);
#ifdef _WIN32
        for(char *p=path;*p;p++)if(*p=='\\')*p='/';
#endif
        for(size_t n=strlen(path);n>3&&path[n-1]=='/';)path[--n]=0;
        char root[PATH_MAX];strcpy(root,path);
        game_scan(games,root,0,0);
    }
#endif
    snprintf(path,sizeof(path),"%s/.home/.config/retroarch",games_home());game_scan(games,path,0,1);
    snprintf(path,sizeof(path),"%s/roms",games_home());game_scan(games,path,0,0);
    game_scan(games,"/mnt/disk/roms",0,0);
    if(getcwd(path,sizeof(path))){size_t n=strlen(path);if(n+6<sizeof(path)){strcpy(path+n,"/roms");game_scan(games,path,0,0);}}
    FILE *f=fopen("games-paths.txt","r");if(f){while(fgets(path,sizeof(path),f)){path[strcspn(path,"\r\n")]=0;if(game_absolute(path))game_scan(games,path,0,0);}fclose(f);}
    if(!json_object_to_file("games.json.next",games))rename("games.json.next","games.json");
    FILE *version=fopen("games-import-version","w");if(version){fputs("3\n",version);fclose(version);}
    return games;
}
#include "rom_core_category.h"
static const char *const local_folders[]={"NES","SNES","GAME BOY","GAME BOY COLOR","GAME BOY ADVANCE","PLAYSTATION","PSP","NEO GEO","ARCADE","OTHER"};
/* Resolve the same per-ROM -> legacy -> platform default -> imported core
 * precedence as the launcher, so changing a core changes its Games folder. */
static void game_effective_core_name(const char *rom,const char *imported,
                                     int id,const char *title,char *out,size_t capacity){
    const char *basename=strrchr(imported,'/');
    basename=basename?basename+1:imported;
    snprintf(out,capacity,"%s",basename);
    char legacy[96]={0};
    FILE *f=fopen("game-cores.tsv","r");
    if(f){
        char row[256],saved_title[80],saved_core[96];int saved_id;
        while(fgets(row,sizeof(row),f)){
            if(sscanf(row,"%d\t%79[^\t]\t%95[^\n]",&saved_id,saved_title,saved_core)==3&&
               saved_id==id&&!strcmp(saved_title,title)&&rom_core_name_valid(saved_core))
                snprintf(legacy,sizeof(legacy),"%s",saved_core);
        }
        fclose(f);
    }
    char key[17];rom_identity(rom,key);
    char selected[96]={0};
    if(rom_core_preference(key,selected,sizeof(selected))){
        snprintf(out,capacity,"%s",selected);return;
    }
    if(legacy[0]){snprintf(out,capacity,"%s",legacy);return;}
    if(rom_platform_core_get(rom_platform_for_path(rom),selected,sizeof(selected)))
        snprintf(out,capacity,"%s",selected);
}
static int local_category(const char *core,const char *rom){
    int category=rom_category_from_core(core,rom);
    if(category)return category;
    if(strcasestr(rom,"/neogeo/")||strcasestr(rom,"/neo-geo/"))return 8;
    if(strcasestr(rom,"/mame/")||strcasestr(rom,"/arcade/"))return 9;
    int platform=rom_platform_for_path(rom);
    const int folders[]={1,2,5,3,0,6,7,9,8};
    if(platform>=0&&platform<ROM_PLATFORM_COUNT){
        int mapped=folders[platform];
        if(platform==3&&strcasestr(rom,".gbc"))return 4;
        if(mapped)return mapped;
    }
    return 10;
}
/* Is there a game set to the Secret of Mana AI core? Then it gets its own
 * folder, first in the list (player, 2026-11-25). */
static int games_have_som_ai(void){
    json_object *games=games_read("games.json");
    int found=0;
    if(games&&json_object_is_type(games,json_type_array)){
        int count=(int)json_object_array_length(games);
        if(count>GAME_LIMIT)count=GAME_LIMIT;
        for(int i=0;i<count&&!found;i++){
            json_object *g=json_object_array_get_idx(games,i);
            char effective[96];
            game_effective_core_name(string(g,"rom"),string(g,"core"),i+1,string(g,"title"),effective,sizeof(effective));
            found=rom_category_from_core(effective,string(g,"rom"))==ROM_CATEGORY_SOM_AI;
        }
    }
    if(games)json_object_put(games);
    return found;
}
static int games_folders(int page){
    const int first=games_have_som_ai();
    total=13;
#ifndef FLXTR_DESKTOP
    total=14;
#endif
#ifdef FLXTR_DESKTOP
    total=14;
#endif
    total+=first;
    for(int at=(page-1)*PAGE_SIZE;at<total&&used<PAGE_SIZE;at++){
        const int slot=at-first;
        if(slot<0){
            Entry *e=&entries[used++];
            strcpy(e->title,"SECRET OF MANA AI");
            strcpy(e->meta,"AI PARTY / A OPEN");
            strcpy(e->kind,"game-folder");
            strcpy(e->poster,"gameart:FlXtR Console|SFC");
            e->id=ROM_CATEGORY_SOM_AI;
            continue;
        }
        if(slot==0){
            Entry *e=&entries[used++];
            strcpy(e->title,"GAMEZ");
            strcpy(e->meta,"PC GAMES / MOONLIGHT / A OPEN");
            strcpy(e->kind,"game-folder");
            strcpy(e->poster,"gameart:FlXtR Console|PC");
            e->id=11;
            continue;
        }
        int i=slot-1;
#ifndef FLXTR_DESKTOP
        if(i==12){
            Entry *e=&entries[used++];strcpy(e->title,"DECEPTIVE DICE");
            strcpy(e->meta,"NATIVE STEAM LINK GAME / A INSTALL OR PLAY");
            strcpy(e->kind,"deceptive-dice");
            strcpy(e->poster,"gameart:Deceptive Dice|ARCADE");continue;
        }
#endif
#ifdef FLXTR_DESKTOP
        i=slot==1?12:slot-2;
        if(i==12){
            Entry *e=&entries[used++];strcpy(e->title,"DOWNLOAD LIBRETRO CORES");
            strcpy(e->meta,"OFFICIAL PLATFORM CORES / RETROARCH REQUIRED");
            strcpy(e->kind,"core-manager");continue;
        }
#endif
        Entry *e=&entries[used++];snprintf(e->title,sizeof(e->title),"%s",i==10?"DOWNLOADS":i==11?"SCUMMVM":local_folders[i]);
        snprintf(e->meta,sizeof(e->meta),"[ %s ] / A OPEN FOLDER",i==10?"DOWNLOADS":local_folders[i]);
        strcpy(e->kind,i==10?"rom-downloads":i==11?"scummvm-launch":"game-folder");e->id=i+1;
        const char *icons[]={"FC","SFC","GB","GBC","GBA","PS","PSP","NEOGEO","ARCADE","MAME","ARCADE","SCUMMVM"};
        snprintf(e->poster,sizeof(e->poster),"gameart:FlXtR Console|%s",icons[i]);
    }
    return 0;
}
static int games_rename_rom(const char *key,const char *title){
    if(!rom_key_valid(key)||!title||!title[0]||strlen(title)>79)return 2;
    for(const unsigned char *p=(const unsigned char*)title;*p;p++)if(*p<32||*p==127)return 2;
    char name[80];snprintf(name,sizeof(name),"%s",title);size_t n=strlen(name);while(n&&name[n-1]==' ')name[--n]=0;
    char *first=name;while(*first==' ')first++;if(!*first)return 2;
    json_object *games=games_read("games.json");int found=0;
    if(games&&json_object_is_type(games,json_type_array))for(size_t i=0;i<(size_t)json_object_array_length(games);i++){
        const char *path=string(json_object_array_get_idx(games,i),"rom");char id[17];rom_identity(path,id);
        if(!strcmp(id,key)){found=1;break;}
    }
    if(games)json_object_put(games);
    if(!found)return 2;
    json_object *names=games_read("rom-names.json");
    if(!names||!json_object_is_type(names,json_type_object)){if(names)json_object_put(names);names=json_object_new_object();}
    json_object_object_add(names,key,json_object_new_string(first));
    int ok=!json_object_to_file("rom-names.json.next",names)&&!rename("rom-names.json.next","rom-names.json");json_object_put(names);
    return ok?0:1;
}
static int games_list_filtered(int page,int refresh,int folder){

    FILE *version=fopen("games-import-version","r");int imported=0;if(version){if(fscanf(version,"%d",&imported)!=1)imported=0;fclose(version);}if(imported!=3)refresh=1;
    if(!access("games-transfer-dirty",F_OK)){rename("games-transfer-dirty","games-transfer-scanning");refresh=1;}
    json_object *games=refresh?NULL:games_read("games.json");
    if(games&&!json_object_is_type(games,json_type_array)){json_object_put(games);games=NULL;}
    if(!games){games=games_import();unlink("games-transfer-scanning");}
    if(!games)return -1;
    int count=(int)json_object_array_length(games),matched=0;
    if(count>GAME_LIMIT)count=GAME_LIMIT;
    for(int i=0;i<count;i++){
        json_object *g=json_object_array_get_idx(games,i);
        if(folder){
            char effective[96];
            game_effective_core_name(string(g,"rom"),string(g,"core"),i+1,string(g,"title"),effective,sizeof(effective));
            if(local_category(effective,string(g,"rom"))!=folder)continue;
        }
        matched++;
    }
    json_object *names=games_read("rom-names.json");
    if(names&&!json_object_is_type(names,json_type_object)){json_object_put(names);names=NULL;}
    total=matched;int skipped=0;
    for(int i=0;i<count&&used<PAGE_SIZE;i++){
        json_object *g=json_object_array_get_idx(games,i);
        if(folder){
            char effective[96];
            game_effective_core_name(string(g,"rom"),string(g,"core"),i+1,string(g,"title"),effective,sizeof(effective));
            if(local_category(effective,string(g,"rom"))!=folder)continue;
        }
        if(skipped++<(page-1)*PAGE_SIZE)continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),string(g,"title"));
        const char *core=string(g,"core"),*base=strrchr(core,'/');clean(e->meta,sizeof(e->meta),base?base+1:core);
        if(!game_file(core))snprintf(e->meta,sizeof(e->meta),"CORE MISSING / %.65s",base?base+1:core);
        const char *rom_path=string(g,"rom");size_t rom_len=strlen(rom_path);
        char identity[17];rom_identity(rom_path,identity);const char *renamed=string(names,identity);
        if(*renamed)clean(e->title,sizeof(e->title),renamed);
        int browse_zip=rom_len>=4&&!strcasecmp(rom_path+rom_len-4,".zip")&&
            !strcasestr(rom_path,"/neogeo/")&&!strcasestr(rom_path,"/neo-geo/")&&
            !strcasestr(rom_path,"/mame/");
        strcpy(e->kind,browse_zip?"game-zip":"game");e->id=i+1;
        {char key[17];rom_identity(rom_path,key);snprintf(e->url,sizeof(e->url),"romid:%s",key);}
        /* Prefer RetroArch's locally downloaded Named_Boxarts thumbnails. */
        const char *rom=string(g,"rom"),*file=strrchr(rom,'/');file=file?file+1:rom;
        /* Artwork classification is independent of the selected launch core. */
        char effective_core[96];
        game_effective_core_name(rom_path,core,i+1,string(g,"title"),effective_core,sizeof(effective_core));
        int core_folder=rom_category_from_core(effective_core,rom_path);
        const char *system=core_folder==1?"Nintendo - Nintendo Entertainment System":
            core_folder==2||core_folder==ROM_CATEGORY_SOM_AI?"Nintendo - Super Nintendo Entertainment System":
            core_folder==3?"Nintendo - Game Boy":
            core_folder==4?"Nintendo - Game Boy Color":
            core_folder==5?"Nintendo - Game Boy Advance":
            core_folder==6?"Sony - PlayStation":
            core_folder==7?"Sony - PlayStation Portable":
            core_folder==8?"SNK - Neo Geo":NULL;
        const char *ext=strrchr(rom,'.');
        if(!system){
        if(strcasestr(rom,"/neogeo/")||strcasestr(rom,"/neo-geo/")||
           strstr(core,"fbneo")||strstr(core,"fbalpha2012")||
           !strncasecmp(e->title,"kof",3)||!strncasecmp(e->title,"mslug",5)||
           !strncasecmp(e->title,"lastbld",7)||!strncasecmp(e->title,"samsho",6)||
           !strncasecmp(e->title,"Samurai Shodown",14)||!strncasecmp(e->title,"Garou",5))
            system="SNK - Neo Geo";
        else if(strstr(core,"fceumm")||strstr(core,"nestopia")||(ext&&!strcasecmp(ext,".nes")))
            system="Nintendo - Nintendo Entertainment System";
        else if(strstr(core,"snes9x")||strstr(core,"bsnes")||(ext&&(!strcasecmp(ext,".sfc")||!strcasecmp(ext,".smc"))))
            system="Nintendo - Super Nintendo Entertainment System";
        else if(strstr(core,"gpsp")||strstr(core,"mgba")||(ext&&!strcasecmp(ext,".gba")))
            system="Nintendo - Game Boy Advance";
        else if(ext&&!strcasecmp(ext,".gbc"))system="Nintendo - Game Boy Color";
        else if(strstr(core,"gambatte")||(ext&&!strcasecmp(ext,".gb")))system="Nintendo - Game Boy";
        else if(strstr(core,"pcsx_rearmed"))system="Sony - PlayStation";
        else if(strstr(core,"ppsspp"))system="Sony - PlayStation Portable";
        else if(strstr(core,"picodrive")||strstr(core,"genesis_plus_gx"))
            system="Sega - Mega Drive - Genesis";
        }
        if(system){
            char stem[128];snprintf(stem,sizeof(stem),"%s",e->title);
            char thumb[PATH_MAX];
            snprintf(thumb,sizeof(thumb),"%s/.home/.config/retroarch/thumbnails/%s/Named_Boxarts/%s.png",games_home(),system,stem);
            if(!game_file(thumb))snprintf(thumb,sizeof(thumb),"%s/thumbnails/%s/Named_Boxarts/%s.png",games_home(),system,stem);
            if(!game_file(thumb)){
                /* ROM-set identity takes precedence over display-title guessing.
                 * Manifest columns: Libretro system, ROM stem ID, canonical title.
                 * This also supports titles supplied by a future CRC/serial DB. */
                const char *art_title=e->title;
                char canonical[128]="";
                char rom_id[128];snprintf(rom_id,sizeof(rom_id),"%s",file);
                char *extension=strrchr(rom_id,'.');if(extension)*extension=0;
                FILE *ids=fopen("game-art-ids.tsv","r");
                if(ids){
                    char line[512];
                    while(fgets(line,sizeof(line),ids)){
                        char *first=strchr(line,'\t');if(!first)continue;
                        *first++=0;char *second=strchr(first,'\t');if(!second)continue;
                        *second++=0;second[strcspn(second,"\r\n")]=0;
                        if(!strcmp(line,system)&&!strcasecmp(first,rom_id)&&
                           *second&&strlen(second)<sizeof(canonical)){
                            snprintf(canonical,sizeof(canonical),"%s",second);break;
                        }
                    }
                    fclose(ids);
                }
                if(canonical[0])art_title=canonical;
                /* Secret of Mana Turbo is a ROM hack: borrow the original
                 * game's cover without changing the game name or launch path. */
                if(strstr(system,"Super Nintendo")&&
                   (!strncasecmp(rom_id,"Secret of Mana Turbo",19)||
                    !strncasecmp(e->title,"Secret of Mana Turbo",19)))
                    art_title="Secret of Mana";
                const char *short_names[]={"kof2002","kof94","lastblad","lastbld2","mslug","mslug2","mslug3","mslug4","mslug5","samsho","samsho2","garou","msword","gng","Pocky&Rocky","SecretofMana","SecretofMana2","SuperMarioAll-Stars+SuperMarioWorld"};
                const char *full_names[]={"The King of Fighters 2002","The King of Fighters '94","The Last Blade","The Last Blade 2","Metal Slug","Metal Slug 2","Metal Slug 3","Metal Slug 4","Metal Slug 5","Samurai Shodown","Samurai Shodown II","Garou - Mark of the Wolves","Magic Sword","Ghosts'n Goblins","Pocky & Rocky","Secret of Mana","Seiken Densetsu 3","Super Mario All-Stars + Super Mario World"};
                for(size_t k=0;k<sizeof(short_names)/sizeof(short_names[0]);k++)
                    if(!canonical[0]&&!strcasecmp(rom_id,short_names[k])){art_title=full_names[k];break;}
                if(strlen(system)+strlen(art_title)+10<sizeof(e->poster))
                    snprintf(e->poster,sizeof(e->poster),"gameart:%s|%s",system,art_title);
            }
            if(game_file(thumb)){
                const char prefix[]="localthumb:";
                size_t length=strlen(thumb);
                if(length<sizeof(e->poster)-sizeof(prefix)){
                    memcpy(e->poster,prefix,sizeof(prefix)-1);
                    memcpy(e->poster+sizeof(prefix)-1,thumb,length+1);
                }
            }
        }
        /* A curated ROM ID is a stronger display alias than the filename.
         * The launch manifest and poster keys stay untouched. */
        {
            char rom_id[128];snprintf(rom_id,sizeof(rom_id),"%s",file);
            char *dot=strrchr(rom_id,'.');if(dot)*dot=0;
            FILE *names=system?fopen("game-art-ids.tsv","r"):NULL;
            if(names){
                char line[512];
                while(fgets(line,sizeof(line),names)){
                    char *first=strchr(line,'\t');if(!first)continue;*first++=0;
                    char *second=strchr(first,'\t');if(!second)continue;*second++=0;
                    second[strcspn(second,"\r\n")]=0;
                    if(!strcmp(line,system)&&!strcasecmp(first,rom_id)&&*second){
                        clean(e->title,sizeof(e->title),second);break;
                    }
                }
                fclose(names);
            }
        }
        /* Game information panel: platform instead of internal .so filename.
         * Keep the original ROM/core mapping and poster key unchanged. */
        if(system){
            const char *platform="RETRO GAME";
            if(strstr(system,"Super Nintendo"))platform="SUPER NINTENDO";
            else if(strstr(system,"Nintendo Entertainment System"))platform="NINTENDO NES";
            else if(strstr(system,"Game Boy Advance"))platform="GAME BOY ADVANCE";
            else if(strstr(system,"Game Boy Color"))platform="GAME BOY COLOR";
            else if(strstr(system,"Game Boy"))platform="GAME BOY";
            else if(strstr(system,"PlayStation Portable"))platform="PLAYSTATION PORTABLE";
            else if(strstr(system,"PlayStation"))platform="PLAYSTATION";
            else if(strstr(system,"Neo Geo"))platform="NEO GEO";
            else if(strstr(system,"Mega Drive"))platform="SEGA GENESIS";
            /* Report the same effective core that placed this title in a folder. */
            const char *shown_core=effective_core;
            const char *core_file=strrchr(shown_core,'/');core_file=core_file?core_file+1:shown_core;
            char core_name[64];snprintf(core_name,sizeof(core_name),"%.63s",core_file);
            FILE *selected=fopen("game-cores.tsv","r");
            if(selected){
                char row[256],saved_title[80],saved_core[96];int selected_id;
                while(fgets(row,sizeof(row),selected)){
                    if(sscanf(row,"%d\t%79[^\t]\t%95[^\n]",&selected_id,saved_title,saved_core)!=3)continue;
                    if(selected_id==e->id){
                        snprintf(core_name,sizeof(core_name),"%.63s",saved_core);
                        break;
                    }
                }
                fclose(selected);
            }
            /* Per-ROM and platform preferences are resolved above. */
            char *core_suffix=strstr(core_name,"_libretro" FLXTR_CORE_EXT);if(core_suffix)*core_suffix=0;
            snprintf(e->meta,sizeof(e->meta),"%s / CORE: %.48s",platform,core_name);
        }
        char *suffix=strrchr(e->title,'.');
        if(suffix&&(!strcasecmp(suffix,".sfc")||!strcasecmp(suffix,".smc")||
                    !strcasecmp(suffix,".nes")||!strcasecmp(suffix,".gba")||
                    !strcasecmp(suffix,".gb")||!strcasecmp(suffix,".gbc")||
                    !strcasecmp(suffix,".iso")||!strcasecmp(suffix,".cue")))
            *suffix=0;
        /* Canonicalize only obvious ROM aliases, never rewrite launch IDs. */
        const char *aliases[][2]={
            {"CHRONOTRIGGER","Chrono Trigger"},
            {"FINALFANTASYIII","Final Fantasy III"},
            {"SUPER MARIO BROS 2","Super Mario Bros. 2"},
            {"SecretofMana","Secret of Mana"},
            {"SecretofMana2","Seiken Densetsu 3"}
        };
        for(size_t k=0;k<sizeof(aliases)/sizeof(aliases[0]);k++)
            if(!strcasecmp(e->title,aliases[k][0])){
                snprintf(e->title,sizeof(e->title),"%s",aliases[k][1]);break;
            }
        char cover_key[17];rom_identity(rom_path,cover_key);
        rom_cover_override(cover_key,e->poster,sizeof(e->poster));
        if(*renamed)clean(e->title,sizeof(e->title),renamed);
        if(!game_file(core))snprintf(e->meta,sizeof(e->meta),"CORE MISSING / %.65s",base?base+1:core);
    }if(names)json_object_put(names);json_object_put(games);return 0;
}
static int games_list(int page,int refresh){return games_list_filtered(page,refresh,0);}
static int games_system(int page,int folder,int order,int genre){
    if(folder==11)return gamez_list(page,genre,order);
    return (folder>=1&&folder<=10)||folder==ROM_CATEGORY_SOM_AI?games_list_filtered(page,0,folder):-1;
}
static int game_pixel_geometry(const char *core,const char *rom,int output,int *width,int *height,int *dw,int *dh,double *aspect){
    char executable[PATH_MAX],system[PATH_MAX],save[PATH_MAX],cwd[PATH_MAX];
    if(!games_executable||!getcwd(cwd,sizeof(cwd)))return -1;
    if(game_absolute(games_executable))snprintf(executable,sizeof(executable),"%s",games_executable);
    else{
        char *base=SDL_GetBasePath();const char *name=strrchr(games_executable,'/');name=name?name+1:games_executable;
        int n=base?snprintf(executable,sizeof(executable),"%s%s",base,name):-1;SDL_free(base);
        if(n<1||n>=(int)sizeof(executable))return -1;
    }
    if(snprintf(system,sizeof(system),"%s/system",cwd)>=(int)sizeof(system)||
       snprintf(save,sizeof(save),"%s/core-probe-cache",cwd)>=(int)sizeof(save))return -1;
    char config[PATH_MAX],candidate[PATH_MAX];
    snprintf(config,sizeof(config),"%s/.home/.config/retroarch/retroarch.cfg",games_home());
    FILE *cfg=fopen(config,"r");
    if(cfg){char row[PATH_MAX+64];
        while(fgets(row,sizeof(row),cfg)){
            char *value=row;while(isspace((unsigned char)*value))value++;
            if(strncmp(value,"system_directory",16))continue;
            value+=16;while(isspace((unsigned char)*value))value++;
            if(*value++!='=')continue;
            while(isspace((unsigned char)*value))value++;
            if(*value++!='"')continue;
            char *end=strchr(value,'"');if(!end||(size_t)(end-value)>=sizeof(candidate))continue;
            memcpy(candidate,value,(size_t)(end-value));candidate[end-value]=0;
            if(game_absolute(candidate))snprintf(system,sizeof(system),"%s",candidate);
        }
        fclose(cfg);
    }
    mkdir(save,0700);
    const char *args[]={executable,"--probe-core",core,rom,system,save,output?"fixed":"native",NULL};
    FlxtrSpawnOptions options={.stdout_path="game-geometry.txt",.stderr_path="game-probe.log",.process_tree=1};
    FlxtrProcess child={0};unlink("game-geometry.txt");
    if(flxtr_process_start(&child,executable,args,&options))return -1;
    int code=1,result=flxtr_process_wait(&child,8000,&code);
    if(result!=1){flxtr_process_stop(&child,1);flxtr_process_wait(&child,2000,NULL);return -1;}
    if(code)return -1;
    FILE *f=fopen("game-geometry.txt","r");if(!f)return -1;
    char line[256];int found=0,sw=0,sh=0;double ratio=0;
    while(fgets(line,sizeof(line),f)){
        int fields=sscanf(line,"FLXTR_GEOMETRY %d %d %d %d %lf",width,height,&sw,&sh,&ratio);
        if(fields>=4){found=1;if(fields<5)ratio=0;}
    }
    if(aspect)*aspect=ratio>0&&ratio<16?ratio:0;
    fclose(f);
    *dw=output?game_output_width(output):sw;*dh=output?output:sh;
    if(!found||*width<1||*height<1||*dw<1||*dh<1||*width>*dw||*height>*dh)return -1;
    return 0;
}
/* Secret of Mana Turbo's core: the standalone SOM Ultimate, or the older
 * proxy that needs a second core beside it. Both read the same settings. */
#define SOM_CORE_ULTIMATE "som_ultimate_libretro" FLXTR_CORE_EXT
#define SOM_CORE_PROXY "som_ai_proxy_libretro" FLXTR_CORE_EXT
static int game_is_som_core(const char *core){
    const char *base=strrchr(core,'/');
    base=base?base+1:core;
    return !strcmp(base,SOM_CORE_ULTIMATE)||!strcmp(base,SOM_CORE_PROXY);
}
/* Secret of Mana Turbo's 2.5D terrain, from GreenLink's ROM settings
 * (settings.cfg som_graphics_25d, read from GreenLink's working directory):
 * 1 on, 0 off. Unset, PC draws 2.5D and the Steam Link leaves the choice to
 * its som_ai_graphics file. The SoM core reads FLXTR_SOM_GRAPHICS first. */
static void game_som_graphics(const char *core){
    if(!game_is_som_core(core))return;
    int value=-1;
    FILE *f=fopen("settings.cfg","r");
    if(f){
        char line[96];
        while(fgets(line,sizeof(line),f))
            if(sscanf(line,"som_graphics_25d=%d",&value)==1)break;
        fclose(f);
    }
    if(value==1)setenv("FLXTR_SOM_GRAPHICS","1",1);
    else if(value==0)setenv("FLXTR_SOM_GRAPHICS","off",1);
#if defined(FLXTR_DESKTOP)||defined(_WIN32)
    else setenv("FLXTR_SOM_GRAPHICS","1",1);
#endif
}
/* GAME SOUND row (settings.cfg som_own_audio=1, Steam Link builds): RetroArch
 * opens no sound output, and the SoM core plays the effects and the music
 * through its own (src/som_audio_out.h) and paces the game to it. */
static int game_som_own_audio(const char *core){
#if defined(FLXTR_DESKTOP)||defined(_WIN32)
    (void)core;return 0;
#else
    if(!game_is_som_core(core))return 0;
    int value=-1;
    FILE *f=fopen("settings.cfg","r");
    if(f){
        char line[96];
        while(fgets(line,sizeof(line),f))
            if(sscanf(line,"som_own_audio=%d",&value)==1)break;
        fclose(f);
    }
    return value==1;
#endif
}
static int games_run(void){
    int id=0,back=-1,start=-1,load=-1,save=-1;FILE *f=fopen("game-request","r");if(!f)return 2;
    int fields=fscanf(f,"%d %d %d %d %d",&id,&back,&start,&load,&save);fclose(f);unlink("game-request");if(fields<1||id<0||id>GAME_LIMIT+1)return 2;
#ifndef FLXTR_DESKTOP
    if(id==GAME_LIMIT+1){
        execl("/bin/sh","sh","./deceptive-dice.sh",(char*)NULL);
        fprintf(stderr,"Deceptive Dice launcher unavailable: %s\n",strerror(errno));return 2;
    }
#endif
    unlink("game-error.txt");
    if(id==0){
        /* Launch the installed ScummVM frontend and its configured games. */
        const char *paths[]={
#ifdef _WIN32
            "scummvm","./scummvm/scummvm.exe",
#else
            "/home/apps/scummvm/scummvm.exec",
            "/home/apps/scummvm/scummvm","/home/apps/scummvm/bin/scummvm",
            "/usr/local/bin/scummvm","/usr/bin/scummvm"
#endif
        };
        for(size_t i=0;i<sizeof(paths)/sizeof(paths[0]);i++){
            if(access(paths[i],X_OK)==0){
#ifndef FLXTR_DESKTOP
                /* Match launching the Steam Link app itself: ScummVM must not
                 * inherit FlXtR's private home or relative asset directory. */
                if(!strncmp(paths[i],"/home/apps/scummvm/",19)){
                    if(mkdir("/home/apps/scummvm/.home",0700)&&errno!=EEXIST)return 2;
                    if(mkdir("/home/apps/scummvm/.home/.config",0700)&&errno!=EEXIST)return 2;
                    if(chdir("/home/apps/scummvm")||
                       setenv("HOME","/home/apps/scummvm/.home",1)||
                       setenv("XDG_CONFIG_HOME","/home/apps/scummvm/.home/.config",1))return 2;
                }
#endif
                execl(paths[i],paths[i],(char*)NULL);
                fprintf(stderr,"ScummVM launch failed: %s (%s)\n",paths[i],strerror(errno));
            }
        }
        fprintf(stderr,"ScummVM executable not found in known installation locations\n");
        return 2;
    }
    json_object *games=games_read("games.json");
    if(!games||!json_object_is_type(games,json_type_array)||id>(int)json_object_array_length(games)){json_object_put(games);return 2;}
    json_object *g=json_object_array_get_idx(games,id-1);const char *rom=string(g,"rom"),*core=string(g,"core");
    /* ROM-specific core selection overrides inferred or playlist defaults.
     * Accept names only, never paths from the TSV, and require an installed
     * readable Libretro shared object. */
    char bundled[PATH_MAX];if(game_bundled_core(core,bundled,sizeof(bundled)))core=bundled;
    char selected_core[PATH_MAX]={0},selected_name[96]={0};
    FILE *choices=fopen("game-cores.tsv","r");
    if(choices){
        char row[256],title[80],name[96];int selected_id;
        while(fgets(row,sizeof(row),choices))
            if(sscanf(row,"%d\t%79[^\t]\t%95[^\n]",&selected_id,title,name)==3&&
               selected_id==id&&!strcmp(title,string(g,"title"))&&rom_core_name_valid(name))
                snprintf(selected_name,sizeof(selected_name),"%s",name);
        fclose(choices);
    }
    char preference_key[17];rom_identity(rom,preference_key);
    /* Priority: per-ROM preference, platform default, original core. */
    if(!rom_core_preference(preference_key,selected_name,sizeof(selected_name))&&!selected_name[0])
        rom_platform_core_get(rom_platform_for_path(rom),selected_name,sizeof(selected_name));
    if(selected_name[0]){
        snprintf(selected_core,sizeof(selected_core),"%s/cores/%s_libretro" FLXTR_CORE_EXT,games_home(),selected_name);
        if(!game_file(selected_core))
            snprintf(selected_core,sizeof(selected_core),"%s/.home/.config/retroarch/cores/%s_libretro" FLXTR_CORE_EXT,games_home(),selected_name);
        if(!game_file(selected_core)){
            char cwd[PATH_MAX];
            if(getcwd(cwd,sizeof(cwd))){
                int n=snprintf(selected_core,sizeof(selected_core),"%s/cores/%s_libretro" FLXTR_CORE_EXT,cwd,selected_name);
                if(n<0||n>=(int)sizeof(selected_core))selected_core[0]=0;
            }
        }
        /* The one experimental AI proxy lives in a separate directory.
         * Only Secret of Mana Turbo can select it; all other games fail
         * closed rather than silently loading a non-SNES wrapper. */
        if(!strcmp(selected_name,"som_ai_proxy")||
           (!strcmp(selected_name,"som_ultimate")&&!game_file(selected_core))){
            const char *base=strrchr(rom,'/');
            base=base?base+1:rom;
            if(strcmp(base,"Secret of Mana, Turbo.smc")){
                fprintf(stderr,"Experimental AI core is restricted to Secret of Mana Turbo\\n");
                json_object_put(games);
                return 2;
            }
            snprintf(selected_core,sizeof(selected_core),
                     "%s/cores/experimental/" SOM_CORE_ULTIMATE,games_home());
            if(game_file(selected_core))fprintf(stderr,"SOM core: SOM Ultimate (standalone)\n");
            else{
                snprintf(selected_core,sizeof(selected_core),
                         "%s/cores/experimental/" SOM_CORE_PROXY,games_home());
                /* never quietly: the log says which core runs and why */
                if(game_file(selected_core))
                    fprintf(stderr,"SOM core: OLD PROXY, because " SOM_CORE_ULTIMATE " is not installed\n");
            }
            if(!game_file(selected_core)){
                fprintf(stderr,"Experimental AI core not installed: %s\\n",selected_core);
                json_object_put(games);
                return 2;
            }
        }
        if(game_file(selected_core))core=selected_core;
    }
#ifndef FLXTR_DESKTOP
    char psp_core_path[PATH_MAX]="",psp_cwd[PATH_MAX];
    if(getcwd(psp_cwd,sizeof(psp_cwd))){int n=snprintf(psp_core_path,sizeof(psp_core_path),"%s/cores/ppsspp_libretro.so",psp_cwd);if(n<0||n>=(int)sizeof(psp_core_path))psp_core_path[0]=0;}
    const char *psp_name=strrchr(core,'/');psp_name=psp_name?psp_name+1:core;
    if(!strcmp(psp_name,"ppsspp_libretro.so")&&(!game_file(core)||!strcmp(core,psp_core_path))&&!access("assets/psp-core.json",R_OK)){
        pid_t child=fork();
        if(!child){execl("/bin/sh","sh","scripts/music-runtime.sh","tools/psp_core.py",(char*)NULL);_exit(127);}
        int status=0;
        if(child<0||waitpid(child,&status,0)!=child||!WIFEXITED(status)||WEXITSTATUS(status)){
            fprintf(stderr,"PSP engine setup failed; installed files were retained\n");json_object_put(games);return 2;
        }
        char cwd[PATH_MAX];if(getcwd(cwd,sizeof(cwd))){
            int n=snprintf(selected_core,sizeof(selected_core),"%s/cores/ppsspp_libretro.so",cwd);
            if(n>0&&n<(int)sizeof(selected_core)&&game_file(selected_core))core=selected_core;
        }
    }
#endif
    if(!game_file(rom)||!game_file(core)){fprintf(stderr,"Game launch: missing ROM or RetroArch core\n");json_object_put(games);return 2;}
    char cheat_database[PATH_MAX]={0};
    int cheats=game_prepare_cheats(core,rom,preference_key,cheat_database,sizeof(cheat_database));
    if(cheats<0){
        FILE *error=fopen("game-error.txt","w");
        if(error){fputs("COULD NOT PREPARE ROM CHEATS / SEE GAME.LOG",error);fclose(error);}
        json_object_put(games);return 2;
    }
    if(strcasestr(core,"neogeo")||strcasestr(rom,"/neogeo/")||strcasestr(rom,"/neo-geo/")){
        char bios[PATH_MAX];snprintf(bios,sizeof(bios),"%s",rom);
        char *slash=strrchr(bios,'/');if(slash)strcpy(slash+1,"neogeo.zip");
        char shared[PATH_MAX],cwd[PATH_MAX];shared[0]=0;
        if(getcwd(cwd,sizeof(cwd))&&snprintf(shared,sizeof(shared),"%s/system/neogeo.zip",cwd)>=(int)sizeof(shared))shared[0]=0;
        if(!game_file(bios)&&!game_file(shared)){
            fprintf(stderr,"Neo Geo BIOS missing: install neogeo.zip in Settings / Game BIOS or next to the ROM\n");
            FILE *error=fopen("game-error.txt","w");if(error){fputs("NEO GEO BIOS MISSING / SETTINGS > GAME BIOS",error);fclose(error);}
            json_object_put(games);return 2;
        }
    }
    char config[PATH_MAX],extra[PATH_MAX],runtime[PATH_MAX],home[PATH_MAX];
    if(!getcwd(extra,sizeof(extra)))return 2;
    size_t n=strlen(extra);if(n+22>=sizeof(extra))return 2;strcpy(extra+n,"/game-runtime.cfg");
    f=fopen(extra,"w");if(!f)return 2;
    fputs("config_save_on_exit = \"false\"\nvideo_fullscreen = \"true\"\nmenu_enable_widgets = \"false\"\nmenu_show_start_screen = \"false\"\nkiosk_mode_enable = \"true\"\nmenu_pause_libretro = \"false\"\ninput_menu_toggle = \"nul\"\ninput_menu_toggle_btn = \"nul\"\ninput_menu_toggle_gamepad_combo = \"0\"\ninput_exit_emulator = \"escape\"\ninput_player1_joypad_index = \"0\"\ninput_player2_joypad_index = \"1\"\n",f);
    int output=GAME_OUTPUT_DEFAULT,view=GAME_FIT,performance=1;
    FILE *display_settings=fopen("settings.cfg","r");
    if(display_settings){char line[96];int height;
        while(fgets(line,sizeof(line),display_settings)){
            if(sscanf(line,"game_output=%d",&height)==1&&game_output_valid(height))output=height;
            if(sscanf(line,"game_view=%d",&height)==1&&game_view_valid(height))view=height;
            if(sscanf(line,"game_performance=%d",&height)==1&&height>=0&&height<3)performance=height;
        }
        fclose(display_settings);
    }
    /* Steam Link: size the native framebuffer itself so the display plane
     * scales the selected output to the whole TV (see game_hw_framebuffer). */
    int hw_w=0,hw_h=0,hw=game_hw_scaler()&&output&&!game_hw_framebuffer(output,&hw_w,&hw_h);
    if(hw){
        char size[32];snprintf(size,sizeof(size),"%dx%d",hw_w,hw_h);
        if(hw_h!=output)fprintf(stderr,"Game output: %dp is not a Steam Link framebuffer size; using %s\n",output,size);
        output=hw_h;setenv("SDL_PE_GFX_RESOLUTION",size,1);
        fprintf(stderr,"Game output: hardware-scaled framebuffer %s (SDL_PE_GFX_RESOLUTION)\n",size);
    }
    if(output){
        fprintf(f,"video_windowed_fullscreen = \"false\"\nvideo_fullscreen_x = \"%d\"\nvideo_fullscreen_y = \"%d\"\n",
            hw?hw_w:game_output_width(output),output);
        fprintf(stderr,"Game output: request %dx%d; core-native rendering remains unchanged\n",game_output_width(output),output);
    }
    else fputs("video_windowed_fullscreen = \"true\"\nvideo_fullscreen_x = \"0\"\nvideo_fullscreen_y = \"0\"\n",f);
    int native_w=0,native_h=0,display_w=hw?hw_w:output?game_output_width(output):0,display_h=output;
    /* Stretch uses a custom full-screen viewport: discover the physical
     * desktop dimensions when output is native, rather than leaving 0x0. */
    if(view==GAME_STRETCH&&!output){
        SDL_DisplayMode dm={0};int started=0;
        if(!(SDL_WasInit(SDL_INIT_VIDEO)&SDL_INIT_VIDEO)){
            if(!SDL_InitSubSystem(SDL_INIT_VIDEO))started=1;
        }
        if((SDL_WasInit(SDL_INIT_VIDEO)&SDL_INIT_VIDEO)&&!SDL_GetCurrentDisplayMode(0,&dm)){
            display_w=dm.w;display_h=dm.h;
        }
        if(started)SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
#ifndef FLXTR_DESKTOP
    if(view==GAME_PIXEL)game_native_sdl();
#endif
    /* Square framebuffer pixels (720p/1080p on a 16:9 TV) keep RetroArch's own
     * scaling. 640x480 stretched to 16:9 needs aspect-corrected viewports. */
    double hw_shape=hw?(double)hw_w/hw_h-GAME_HW_PANEL_ASPECT:0;int hw_aspect=hw&&(hw_shape>0.01||hw_shape<-0.01);
    if(hw_aspect){
        double aspect=0;int x=0,y=0,w=hw_w,h=hw_h,probe_w=hw_w,probe_h=hw_h;
        if(view!=GAME_STRETCH&&game_pixel_geometry(core,rom,output,&native_w,&native_h,&probe_w,&probe_h,&aspect)){
            native_w=native_h=0;aspect=4.0/3.0;
            fprintf(stderr,"Game scaling: geometry probe failed; assuming a 4:3 picture\n");
        }
        if(game_hw_viewport(view,hw_w,hw_h,GAME_HW_PANEL_ASPECT,native_w,native_h,aspect,&x,&y,&w,&h)){
            fclose(f);FILE *error=fopen("game-error.txt","w");
            if(error){fputs("1:1 GEOMETRY UNAVAILABLE OR TOO LARGE / CHOOSE FIT / SEE GAME-PROBE.LOG",error);fclose(error);}
            fprintf(stderr,"1:1 geometry probe failed or picture does not fit selected output\n");
            json_object_put(games);return 2;
        }
        game_hw_scaling_config(f,view,hw_w,hw_h,x,y,w,h);
    }else{
        if(view==GAME_PIXEL&&game_pixel_geometry(core,rom,output,&native_w,&native_h,&display_w,&display_h,NULL)){
            fclose(f);FILE *error=fopen("game-error.txt","w");
            if(error){fputs("1:1 GEOMETRY UNAVAILABLE OR TOO LARGE / CHOOSE FIT / SEE GAME-PROBE.LOG",error);fclose(error);}
            fprintf(stderr,"1:1 geometry probe failed or picture does not fit selected output\n");
            json_object_put(games);return 2;
        }
        game_scaling_config(f,view,native_w,native_h,display_w,display_h);
    }
    /* Profiles affect rendering/synchronization overhead, never the display
     * mode, CPU core implementation, or the emulated game's clock speed. */
    fputs("video_shader_enable = \"false\"\nvideo_filter = \"\"\n"
          "rewind_enable = \"false\"\nrun_ahead_enabled = \"false\"\n"
          "video_frame_delay = \"0\"\n",f);
    if(performance==0){
        fputs("video_threaded = \"true\"\nvideo_hard_sync = \"false\"\n"
              "video_vsync = \"false\"\n",f);
    }else if(performance==2){
        /* Hard GPU synchronization may reduce input latency at a CPU cost. */
        fputs("video_threaded = \"false\"\nvideo_hard_sync = \"true\"\n"
              "video_hard_sync_frames = \"0\"\nvideo_vsync = \"true\"\n",f);
    }else{
        fputs("video_threaded = \"false\"\nvideo_hard_sync = \"false\"\n"
              "video_vsync = \"true\"\n",f);
    }
    fprintf(stderr,"Game performance profile: %d (0=performance 1=balanced 2=low latency)\\n",performance);
    /* Steam Link (one A9 core): heavy scenes miss the frame deadline in
     * bursts of up to ~7 frames (~117 ms), longer than the global 64 ms
     * audio buffer, and every burst crackled. 128 ms rides them out with
     * margin; low latency keeps the global value. */
    if(hw&&performance!=2){
        fputs("audio_latency = \"128\"\n",f);
        fprintf(stderr,"Game audio: 128 ms buffer for the Steam Link\n");
    }
    /* Keep Neo Geo and other working systems on their existing configuration. */
    const char *core_base=strrchr(core,'/');core_base=core_base?core_base+1:core;
    if(!strncmp(core_base,"snes9x",6)||!strncmp(core_base,"mame2003",8)){
        fputs("video_shader_enable = \"false\"\nrewind_enable = \"false\"\nrun_ahead_enabled = \"false\"\nvideo_frame_delay = \"0\"\nvideo_hard_sync = \"false\"\n",f);
    }
    /* FlXtR setting is opt-in; do not change the user's global RetroArch config. */
    { FILE *settings=fopen("settings.cfg","r");int enabled=0;
      if(settings){
          char line[96];
          while(fgets(line,sizeof(line),settings)){
              if(sscanf(line,"game_autostate=%d",&enabled)==1)break;
          }
          fclose(settings);
      }
      fprintf(f,"savestate_auto_save = \"%s\"\nsavestate_auto_load = \"%s\"\n",
          enabled==1?"true":"false",enabled==1?"true":"false");
    }
    if(back>=0&&back<64&&start>=0&&start<64&&back!=start)fprintf(f,"input_enable_hotkey_btn = \"%d\"\ninput_exit_emulator_btn = \"%d\"\n",back,start);
    if(back>=0&&back<64&&load>=0&&load<64&&save>=0&&save<64&&load!=save&&load!=back&&save!=back&&load!=start&&save!=start)
        fprintf(f,"input_load_state_btn = \"%d\"\ninput_save_state_btn = \"%d\"\n",load,save);
    int state_slot=rom_state_slot(preference_key);
    if(state_slot>=0)fprintf(f,"state_slot = \"%d\"\nsavestate_auto_index = \"false\"\n",state_slot);
    fprintf(f,"apply_cheats_after_load = \"%s\"\napply_cheats_after_toggle = \"true\"\n",cheats?"true":"false");
    if(cheats)fprintf(f,"cheat_database_path = \"%s\"\n",cheat_database);
    /* Shared BIOS directory: the UI checks this same location. */
    fprintf(f,"system_directory = \"%.*s/system\"\n",(int)n,extra);
#ifdef FLXTR_DESKTOP
    {
        char data[PATH_MAX];
        if(!getcwd(data,sizeof(data))){fclose(f);return 2;}
        mkdir("system",0700);mkdir("saves",0700);mkdir("states",0700);
        fprintf(f,"savefile_directory = \"%s/saves\"\nsavestate_directory = \"%s/states\"\n",data,data);
    }
#endif
    if(game_som_own_audio(core)){
        fputs("audio_enable = \"false\"\n",f);
        fprintf(stderr,"Game audio: RetroArch sound off, the SoM core plays it\n");
    }
    #if defined(__linux__) && !defined(FLXTR_DESKTOP)
    if(getenv("FLXTR_USE_QUEUED_AUDIO")&&!strcmp(getenv("FLXTR_USE_QUEUED_AUDIO"),"1"))
        fprintf(f,"audio_driver = \"sdl2\"\naudio_out_rate = \"48000\"\naudio_sync = \"true\"\n");
    #endif
    if(fclose(f))return 2;
    if(game_prepare_state_shadows(rom,preference_key,core)){
        FILE *error=fopen("game-error.txt","w");
        if(error){fputs("COULD NOT PROTECT SAVESTATES / SEE STATE-GUARD-PREPARE.LOG",error);fclose(error);}
        json_object_put(games);return 2;
    }
    game_som_graphics(core);
#ifdef FLXTR_DESKTOP
    (void)config;(void)runtime;(void)home;
    unlink("game-error.txt");
    return desktop_run_game(core,rom,extra);
#else
    snprintf(config,sizeof(config),"%s/.home/.config/retroarch/retroarch.cfg",games_home());
    snprintf(runtime,sizeof(runtime),"%s/"
#ifdef _WIN32
        "retroarch.exe"
#else
        "retroarch.exec"
#endif
        ,games_home());
    snprintf(home,sizeof(home),"%s/.home",games_home());
    #ifdef __linux__
    if(getenv("FLXTR_USE_QUEUED_AUDIO")&&!strcmp(getenv("FLXTR_USE_QUEUED_AUDIO"),"1")){
        char cwd[PATH_MAX];
        if(!getcwd(cwd,sizeof(cwd)))return 2;
        int len=snprintf(runtime,sizeof(runtime),"%s/retroarch-audio/retroarch.exec",cwd);
        if(len<0||len>=(int)sizeof(runtime)||!game_file(runtime)||access(runtime,X_OK)){
            fprintf(stderr,"Queued SDL audio frontend missing; build/install retroarch-audio first\n");return 2;
        }
        fprintf(stderr,"Game audio: experimental queued SDL frontend %s\n",runtime);
    }
    #endif
    if(view!=GAME_PIXEL)game_native_sdl();
    /* The Steam Controller receiver adds phantom joysticks that push the real
     * pads off slots 0 and 1, so player 1 has no pad. */
    setenv("SDL_HIDAPI_IGNORE_DEVICES","0x2dc8/0x3106,0x28de/0x1142",1);
    /* Read this from GreenLink's working directory before chdir(games_home())
     * switches to RetroArch's separate data directory. */
    int map_clones=-1;
    FILE *clone_settings=fopen("settings.cfg","r");
    if(clone_settings){
        char line[96];
        while(fgets(line,sizeof(line),clone_settings))
            if(sscanf(line,"som_map_clones=%d",&map_clones)==1)break;
        fclose(clone_settings);
    }
    if(chdir(games_home()))return 2;
    setenv("HOME",home,1);
    /* Explicitly selecting the experimental core is the opt-in.
     * Do not enable injection for a normal Snes9x launch. */
    if(game_is_som_core(core)){
        setenv("FLXTR_SOM_AI_TEST","1",1);
        /* An explicit inherited environment value remains usable when the
         * persistent preference has not been set. */
        if(map_clones==1)setenv("FLXTR_SOM_MAP_CLONES","1",1);
        else if(map_clones==0)unsetenv("FLXTR_SOM_MAP_CLONES");
        /* Avoid quadrupling the gameplay texture during HD camera shots. */
        if(performance==0&&game_hw_scaler())setenv("FLXTR_SOM_CAMERA_NATIVE","1",1);
    }else unsetenv("FLXTR_SOM_AI_TEST");
    fprintf(stderr,"Game launch: core=%s ROM=%s\n",core,rom);
    /* Argument vectors preserve spaces/metacharacters; never execute a playlist as shell text. */
    const char *test=getenv("FLXTR_GAME_TEST_FRAMES");
    if(test&&positive(test,0)>0&&positive(test,0)<=3600)
        execl(runtime,runtime,"--verbose","--config",config,"--appendconfig",extra,"--max-frames",test,"--max-frames-ss","--max-frames-ss-path","/tmp/flxtr-game-test.png","--libretro",core,rom,(char*)NULL);
    else execl(runtime,runtime,"--verbose","--config",config,"--appendconfig",extra,"--libretro",core,rom,(char*)NULL);
    perror("RetroArch runtime");json_object_put(games);return 1;
#endif
}

static json_object *games_archive_manifest(void){
    return games_read(access("archive-games.local.json",R_OK)?"assets/archive-games.json":"archive-games.local.json");
}
static int games_archive_list(int page){
    json_object *list=games_archive_manifest();if(!list||!json_object_is_type(list,json_type_array)){json_object_put(list);return -1;}
    total=(int)json_object_array_length(list);if(total>GAME_LIMIT)total=GAME_LIMIT;
    for(int i=(page-1)*PAGE_SIZE;i<total&&used<PAGE_SIZE;i++){
        json_object *g=json_object_array_get_idx(list,i);Entry *e=&entries[used++];clean(e->title,sizeof(e->title),string(g,"title"));
        clean(e->meta,sizeof(e->meta),string(g,"description"));strcpy(e->kind,"archive-game");e->id=i+1;
        const char *archive_id=string(g,"identifier");
        if(!*string(g,"git_blob_sha1")&&archive_identifier(archive_id))
            snprintf(e->poster,sizeof(e->poster),ARCHIVE "/services/img/%s",archive_id);
    }json_object_put(list);return 0;
}
/* Archive catalog: discovery is metadata-only. Download remains user initiated. */
static const char *game_platform_names[]={"NES","SNES","GAME BOY ADVANCE","PLAYSTATION","PSP","ARCADE"};
static const char *game_platform_queries[]={"NES Nintendo ROM","SNES Super Nintendo ROM","Game Boy Advance GBA ROM","PlayStation PSX game","PSP PlayStation Portable game","Arcade MAME game"};
static int games_platforms(int page){
    total=8;
    for(int i=(page-1)*PAGE_SIZE;i<8&&used<PAGE_SIZE;i++){
        Entry *e=&entries[used++];snprintf(e->title,sizeof(e->title),"%s",i==7?"ROMSGAMES (PHONE)":i==6?"VERIFIED HOMEBREW":game_platform_names[i]);
        strcpy(e->kind,i==7?"rg-source":i==6?"game-curated":"game-platform");e->id=i+1;
        strcpy(e->meta,i==7?"BROWSE / QR DOWNLOAD + PHONE UPLOAD":i==6?"LICENSED DOWNLOADS / A OPEN":"INTERNET ARCHIVE / BROWSE TITLES / A OPEN");
    }return 0;
}
/* BIOS discovery is intentionally separate from the game installer.
 * A search result is not evidence of a lawful or compatible firmware download. */
static int games_bios_search(int page,int bios_id,const char *query){
    if(bios_id<1||bios_id>5)return -1;
    const char *const defaults[]={
        "(title:neogeo OR title:(neo geo)) AND title:bios",
        "(identifier:scph5500* OR title:scph5500)","(identifier:scph5501* OR title:scph5501)","(identifier:scph5502* OR title:scph5502)",
        "(title:gba_bios OR (title:gba AND title:bios) OR (title:(game boy advance) AND title:bios))"};
    char supplied[128];snprintf(supplied,sizeof(supplied),"%s",query);
    char *extension=strrchr(supplied,'.');
    if(extension&&(!strcasecmp(extension,".bin")||!strcasecmp(extension,".zip")))*extension=0;
    const char *term=*query?supplied:defaults[bios_id-1];
    char clean_term[128];size_t n=0;
    for(size_t i=0;term[i]&&n+1<sizeof(clean_term);i++)
        if(isalnum((unsigned char)term[i])||term[i]==' '||term[i]=='-')clean_term[n++]=term[i];
    clean_term[n]=0;
    char *escaped=curl_easy_escape(NULL,*query?clean_term:defaults[bios_id-1],0);if(!escaped)return -1;
    char url[1024];int len=snprintf(url,sizeof(url),ARCHIVE "/advancedsearch.php?q=mediatype%%3Asoftware%%20AND%%20%%28%s%%29%%20AND%%20-access-restricted-item%%3Atrue&fl%%5B%%5D=identifier&fl%%5B%%5D=title&rows=6&page=%d&output=json",escaped,page);
    curl_free(escaped);if(len<0||len>=(int)sizeof(url))return -1;
    json_object *root=archive_json(url);if(!root)return -1;
    json_object *response=field(root,"response"),*docs=field(response,"docs");
    if(!docs||!json_object_is_type(docs,json_type_array)){json_object_put(root);return -1;}
    total=number(response,"numFound");if(total<0)total=0;if(total>12000)total=12000;
    for(size_t i=0;i<(size_t)json_object_array_length(docs)&&used<PAGE_SIZE;i++){
        json_object *doc=json_object_array_get_idx(docs,i);const char *identifier=string(doc,"identifier");
        if(!archive_identifier(identifier))continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),string(doc,"title"));
        if(!*e->title)clean(e->title,sizeof(e->title),identifier);
        snprintf(e->url,sizeof(e->url),ARCHIVE "/details/%s",identifier);
        snprintf(e->poster,sizeof(e->poster),ARCHIVE "/services/img/%s",identifier);
        snprintf(e->meta,sizeof(e->meta),"ARCHIVE RESULT / SOURCE UNVERIFIED");
        strcpy(e->kind,"bios-item");e->id=bios_id;
    }
    json_object_put(root);return 0;
}
static int games_archive_search(int page,int platform,const char *query){
    if(platform<1||platform>6)return -1;
    char term[128];size_t n=0;const char *base=*query?query:game_platform_queries[platform-1];
    for(size_t i=0;base[i]&&n+1<sizeof(term);i++)
        if(isalnum((unsigned char)base[i])||base[i]==' '||base[i]=='-')term[n++]=base[i];
    term[n]=0;
    char *q=curl_easy_escape(NULL,term,0);if(!q)return -1;
    char url[1024];int len=snprintf(url,sizeof(url),ARCHIVE "/advancedsearch.php?q=mediatype%%3Asoftware%%20AND%%20%%28%s%%29%%20AND%%20-access-restricted-item%%3Atrue&fl%%5B%%5D=identifier&fl%%5B%%5D=title&sort%%5B%%5D=downloads%%20desc&rows=6&page=%d&output=json",q,page);
    curl_free(q);if(len<0||len>=(int)sizeof(url))return -1;
    json_object *root=archive_json(url);if(!root)return -1;
    json_object *response=field(root,"response"),*docs=field(response,"docs");
    if(!docs||!json_object_is_type(docs,json_type_array)){json_object_put(root);return -1;}
    total=number(response,"numFound");if(total<0)total=0;if(total>12000)total=12000;
    for(size_t i=0;i<(size_t)json_object_array_length(docs)&&used<PAGE_SIZE;i++){
        json_object *doc=json_object_array_get_idx(docs,i);const char *identifier=string(doc,"identifier");
        if(!archive_identifier(identifier))continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),string(doc,"title"));
        if(!*e->title)clean(e->title,sizeof(e->title),identifier);
        snprintf(e->url,sizeof(e->url),ARCHIVE "/details/%s",identifier);
        snprintf(e->poster,sizeof(e->poster),ARCHIVE "/services/img/%s",identifier);
        snprintf(e->meta,sizeof(e->meta),"%s / A VIEW FILES",game_platform_names[platform-1]);
        strcpy(e->kind,"game-item");e->id=platform;
    }
    json_object_put(root);return 0;
}
static int games_bios_files(int page,const char *identifier,int bios_id){
    if(!archive_identifier(identifier)||bios_id<1||bios_id>5)return -1;
    char url[256];snprintf(url,sizeof(url),ARCHIVE "/metadata/%s",identifier);
    json_object *root=archive_json(url);if(!root)return -1;
    json_object *files=field(root,"files");
    if(!files||!json_object_is_type(files,json_type_array)){json_object_put(root);return -1;}
    const char *names[]={"neogeo.zip","scph5500.bin","scph5501.bin","scph5502.bin","gba_bios.bin"};
    total=0;
    for(size_t i=0;i<(size_t)json_object_array_length(files);i++){
        json_object *f=json_object_array_get_idx(files,i);
        const char *name=string(f,"name"),*digest=string(f,"sha1");
        const char *size_text=string(f,"size");char *size_end=NULL;
        unsigned long long bytes=strtoull(size_text,&size_end,10);
        if(!*size_text||*size_end||!bytes||bytes>16777216)continue;
        const char *base=strrchr(name,'/');base=base?base+1:name;
        const char *ext=strrchr(base,'.');
        int container=ext&&!strcasecmp(ext,".zip")&&strlen(name)<140&&strcasestr(base,"bios")!=NULL;
        if(strlen(name)>160||strchr(name,'\\')||strstr(name,"..")||
           (strcasecmp(base,names[bios_id-1])&&!container)||strlen(digest)!=40)continue;
        int good=1;for(int k=0;k<40;k++)if(!isxdigit((unsigned char)digest[k]))good=0;
        if(!good)continue;
        if(total++<(page-1)*PAGE_SIZE||used==PAGE_SIZE)continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),name);
        snprintf(e->meta,sizeof(e->meta),"SHA1:%s",digest);
        char *escaped=curl_easy_escape(NULL,name,0);
        if(escaped){snprintf(e->url,sizeof(e->url),ARCHIVE "/download/%s/%s",identifier,escaped);curl_free(escaped);}
        strcpy(e->kind,container?"bios-zip":"bios-file");e->id=bios_id;
    }
    json_object_put(root);return 0;
}
static int games_archive_files(int page,const char *identifier,int platform){
    if(!archive_identifier(identifier)||platform<1||platform>6)return -1;
    char url[256];snprintf(url,sizeof(url),ARCHIVE "/metadata/%s",identifier);
    json_object *root=archive_json(url);if(!root)return -1;
    json_object *files=field(root,"files");
    if(!files||!json_object_is_type(files,json_type_array)){json_object_put(root);return -1;}
    total=0;
    for(size_t i=0;i<(size_t)json_object_array_length(files);i++){
        json_object *f=json_object_array_get_idx(files,i);
        const char *name=string(f,"name"),*ext=strrchr(name,'.');
        if(!ext||strchr(name,'/')||strchr(name,'\\')||strlen(name)>512||strlen(name)<5)continue;
        if(strcasecmp(ext,".zip")&&strcasecmp(ext,".nes")&&strcasecmp(ext,".sfc")&&strcasecmp(ext,".smc")&&
           strcasecmp(ext,".gba")&&strcasecmp(ext,".gb")&&strcasecmp(ext,".gbc")&&
           strcasecmp(ext,".chd")&&strcasecmp(ext,".pbp")&&strcasecmp(ext,".iso"))continue;
        if(total++<(page-1)*PAGE_SIZE||used==PAGE_SIZE)continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),name);
        strcpy(e->kind,"game-rom");snprintf(e->meta,sizeof(e->meta),"ARCHIVE FILE / A DOWNLOAD");
        char *escaped=curl_easy_escape(NULL,name,0);if(escaped){
            snprintf(e->url,sizeof(e->url),ARCHIVE "/download/%s/%s",identifier,escaped);
            curl_free(escaped);
        }
        snprintf(e->poster,sizeof(e->poster),ARCHIVE "/services/img/%s",identifier);
        e->id=platform;
    }
    json_object_put(root);return 0;
}
/* Stream large disc images to disk instead of the 16 MiB metadata buffer. */
static size_t game_write(void *ptr,size_t size,size_t count,void *opaque){
    FILE *f=opaque;return fwrite(ptr,size,count,f)*size;
}
/* BusyBox unzip -l archive browser. All member lookups are by index, so UI
 * never constructs a shell command from archive-controlled filenames. */
/* Downloaded ZIP library: only regular ZIP files inside the dedicated directory. */
static int downloaded_zip_path(int id,char *out,size_t cap){
    DIR *dir=opendir("downloads");if(!dir)return -1;
    struct dirent *entry;int count=0,found=-1;
    while((entry=readdir(dir))){
        const char *name=entry->d_name;size_t len=strlen(name);
        if(len<5||strcasecmp(name+len-4,".zip")||strchr(name,'/'))continue;
        char path[PATH_MAX];int n=snprintf(path,sizeof(path),"downloads/%s",name);
        struct stat st;
        if(n<0||n>=(int)sizeof(path)||lstat(path,&st)||!S_ISREG(st.st_mode))continue;
        if(++count==id){if(snprintf(out,cap,"%s",path)<(int)cap)found=0;break;}
    }
    closedir(dir);return found;
}
static int downloaded_zip_list(int page){
    DIR *dir=opendir("downloads");if(!dir)return 0;
    struct dirent *entry;int index=0;total=0;
    while((entry=readdir(dir))){
        const char *name=entry->d_name;size_t len=strlen(name);
        if(len<5||strcasecmp(name+len-4,".zip"))continue;
        char path[PATH_MAX];int n=snprintf(path,sizeof(path),"downloads/%s",name);
        struct stat st;
        if(n<0||n>=(int)sizeof(path)||lstat(path,&st)||!S_ISREG(st.st_mode))continue;
        index++;total++;
        if(total<=(page-1)*PAGE_SIZE||used>=PAGE_SIZE)continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),name);
        snprintf(e->meta,sizeof(e->meta),"DOWNLOADED ZIP / A BROWSE / Y DELETE");
        strcpy(e->kind,"download-zip");e->id=index;
    }
    closedir(dir);return 0;
}
static int downloaded_zip_delete(int id){
    char path[PATH_MAX];
    if(downloaded_zip_path(id,path,sizeof(path)))return -1;
    if(unlink(path))return -1;
    fprintf(stderr,"Deleted downloaded ZIP: %s\n",path);
    return downloaded_zip_list(1);
}
static int zip_members(const char *path,int page,int extract_index);
static int zip_game_by_id(int game_id,int page,int member_id){
    if(game_id<0){char relative[PATH_MAX],path[PATH_MAX],cwd[PATH_MAX];
        if(downloaded_zip_path(-game_id,relative,sizeof(relative))||!getcwd(cwd,sizeof(cwd)))return -1;
        int n=snprintf(path,sizeof(path),"%s/%s",cwd,relative);
        if(n<0||n>=(int)sizeof(path))return -1;
        return zip_members(path,page,member_id);
    }
    json_object *games=games_read("games.json");
    if(!games||!json_object_is_type(games,json_type_array)||
       game_id<1||game_id>(int)json_object_array_length(games)){
        json_object_put(games);return -1;
    }
    const char *source=string(json_object_array_get_idx(games,game_id-1),"rom");
    char path[PATH_MAX];
    int n=snprintf(path,sizeof(path),"%s",source);
    json_object_put(games);
    if(n<0||n>=(int)sizeof(path))return -1;
    return zip_members(path,page,member_id);
}
static int zip_members(const char *path,int page,int extract_index){
    if(!game_absolute(path)||!game_file(path)||strcasecmp(path+strlen(path)-4,".zip"))return -1;
#ifdef _WIN32
    FILE *in=flxtr_archive_listing(path);int code=0;if(!in)return -1;
#else
    int pipes[2];if(pipe(pipes))return -1;
    pid_t pid=fork();
    if(pid<0){close(pipes[0]);close(pipes[1]);return -1;}
    if(pid==0){close(pipes[0]);dup2(pipes[1],STDOUT_FILENO);close(pipes[1]);
        execlp("unzip","unzip","-l",path,(char*)NULL);_exit(127);}
    close(pipes[1]);FILE *in=fdopen(pipes[0],"r");
    if(!in){close(pipes[0]);waitpid(pid,NULL,0);return -1;}
#endif
    char line[2048],member[1024];int index=0,found=0;total=0;
    while(fgets(line,sizeof(line),in)){
        unsigned long long size=0;char date[32],timepart[32];
        if(sscanf(line," %llu %31s %31s %1023[^\n]",&size,date,timepart,member)!=4)continue;
        const char *ext=strrchr(member,'.');
        if(!ext||member[0]=='/'||strstr(member,"..")||strchr(member,'\\')||strpbrk(member,"\r\t")||
            (strcasecmp(ext,".nes")&&strcasecmp(ext,".sfc")&&strcasecmp(ext,".smc")&&
             strcasecmp(ext,".gba")&&strcasecmp(ext,".gb")&&strcasecmp(ext,".gbc")&&
             strcasecmp(ext,".md")&&strcasecmp(ext,".gen")&&strcasecmp(ext,".bin")&&
             strcasecmp(ext,".a26")&&strcasecmp(ext,".cue")))continue;
        if(size==0||size>128ULL*1024*1024)continue;
        index++;total++;
        if(extract_index){
            if(index!=extract_index)continue;
            found=1;break;
        }
        if(total<=(page-1)*PAGE_SIZE||used>=PAGE_SIZE)continue;
        Entry *e=&entries[used++];clean(e->title,sizeof(e->title),member);
        strcpy(e->kind,"zip-member");e->id=index;
        snprintf(e->meta,sizeof(e->meta),"ZIP ROM / %llu BYTES / A EXTRACT",size);
    }
    fclose(in);
#ifndef _WIN32
    int code=0;waitpid(pid,&code,0);
#endif
    if(extract_index&&!found)return -1;
    if(!extract_index)return WIFEXITED(code)&&WEXITSTATUS(code)==0?0:-1;
    /* Route ROMs by their extension, retaining their actual filename.
     * Ambiguous .bin entries use the parent ZIP's console directory. */
    const char *ext=strrchr(member,'.');
    const char *folder=NULL;
    if(!strcasecmp(ext,".nes"))folder="NES";
    else if(!strcasecmp(ext,".sfc")||!strcasecmp(ext,".smc"))folder="SNES";
    else if(!strcasecmp(ext,".gba"))folder="GBA";
    else if(!strcasecmp(ext,".gb"))folder="GB";
    else if(!strcasecmp(ext,".gbc"))folder="GBC";
    else if(!strcasecmp(ext,".md")||!strcasecmp(ext,".gen"))folder="MegaDrive";
    else if(!strcasecmp(ext,".a26"))folder="Atari2600";
    else if(!strcasecmp(ext,".cue")||!strcasecmp(ext,".bin"))folder="PlayStation";
    if(!folder)return -1;
    const char *base=strrchr(member,'/');base=base?base+1:member;
    if(!*base||strlen(base)>240||base[0]=='.')return -1;
    for(const unsigned char *p=(const unsigned char*)base;*p;p++)
        if(*p<32||*p==127||*p=='/'||*p=='\\')return -1;
    /* Save under the RetroArch ROM tree that the importer already scans. */
    char directory[PATH_MAX],dest[PATH_MAX],tmp[PATH_MAX];
#ifdef FLXTR_DESKTOP
    games_ensure_local_roms();
    int n=snprintf(directory,sizeof(directory),"roms/%s",folder);
#else
    int n=snprintf(directory,sizeof(directory),"%s/roms/%s",games_home(),folder);
#endif
    if(n<0||n>=(int)sizeof(directory))return -1;
    char root[PATH_MAX];
#ifdef FLXTR_DESKTOP
    n=snprintf(root,sizeof(root),"roms");
#else
    n=snprintf(root,sizeof(root),"%s/roms",games_home());
#endif
    if(n<0||n>=(int)sizeof(root))return -1;
    if(mkdir(root,0700)&&errno!=EEXIST)return -1;
    if(mkdir(directory,0700)&&errno!=EEXIST)return -1;
    n=snprintf(dest,sizeof(dest),"%s/%s",directory,base);
    if(n<0||n>=(int)sizeof(dest))return -1;
    n=snprintf(tmp,sizeof(tmp),"%s.next",dest);
    if(n<0||n>=(int)sizeof(tmp))return -1;
    if(access(dest,F_OK)==0){
        fprintf(stderr,"ZIP ROM already exists, refusing overwrite: %s\n",dest);
        return games_list(1,1);
    }
    int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL,0600);if(fd<0)return -1;
#ifdef _WIN32
    code=flxtr_archive_extract(path,member,fd,128*1024*1024)?256:0;close(fd);struct stat st;
#else
    pid=fork();if(pid<0){close(fd);unlink(tmp);return -1;}
    if(pid==0){dup2(fd,STDOUT_FILENO);close(fd);execlp("unzip","unzip","-p",path,member,(char*)NULL);_exit(127);}
    close(fd);waitpid(pid,&code,0);struct stat st;
#endif
    if(!WIFEXITED(code)||WEXITSTATUS(code)!=0||stat(tmp,&st)||st.st_size==0||st.st_size>128*1024*1024||link(tmp,dest)){
        unlink(tmp);return -1;
    }
    unlink(tmp);
    fprintf(stderr,"ZIP ROM extracted: %s\n",dest);
    return games_list(1,1);
}
/* Progress is written independently of the catalog result stream. */
static int game_download_progress(void *ctx,double total,double done,
                                  double upload_total,double upload_done){
    (void)ctx;(void)upload_total;(void)upload_done;
    static double last_done=-1;
    static time_t last_time;
    time_t now=time(NULL);
    if(done==last_done&&now==last_time)return 0;
    if(now==last_time&&total>0&&done<total)return 0;
    FILE *f=fopen("catalog-cache/download-progress.next","w");
    if(f){
        fprintf(f,"%lld %lld\n",(long long)done,(long long)total);
        if(!fclose(f))rename("catalog-cache/download-progress.next","catalog-cache/download-progress");
    }
    last_done=done;last_time=now;
    return 0;
}
#if LIBCURL_VERSION_NUM >= 0x072000
static int game_download_xfer(void *ctx,curl_off_t total,curl_off_t done,curl_off_t ut,curl_off_t ud){
    return game_download_progress(ctx,(double)total,(double)done,(double)ut,(double)ud);
}
#endif
static int games_archive_file_download(const char *item,const char *name,int platform){
    fprintf(stderr,"Archive ROM request: item=%.128s filename=%.180s platform=%d\n",item?item:"(null)",name?name:"(null)",platform);
    if(!archive_identifier(item)||!name||!*name||strlen(name)>512||
       strchr(name,'/')||strchr(name,'\\')||strstr(name,"..")||strpbrk(name,"\r\n\t"))return -1;
    const char *extension=strrchr(name,'.');
    if(!extension|| (strcasecmp(extension,".zip")&&strcasecmp(extension,".nes")&&
        strcasecmp(extension,".sfc")&&strcasecmp(extension,".smc")&&
        strcasecmp(extension,".gba")&&strcasecmp(extension,".gb")&&
        strcasecmp(extension,".gbc")&&strcasecmp(extension,".chd")&&
        strcasecmp(extension,".pbp")&&strcasecmp(extension,".iso")))return -1;
    char *escaped=curl_easy_escape(NULL,name,0);if(!escaped)return -1;
    char url[1024];int n=snprintf(url,sizeof(url),ARCHIVE "/download/%s/%s",item,escaped);curl_free(escaped);
    if(n<0||n>=(int)sizeof(url)){fprintf(stderr,"Archive download URL exceeds buffer\n");return -1;}
    mkdir("roms",0700);
    mkdir("downloads",0700);
    const char *folder[]={"","NES","SNES","GBA","PlayStation","PSP","MAME"};
    if(platform<1||platform>6)return -1;
    char rom_dir[80];snprintf(rom_dir,sizeof(rom_dir),"%s",!strcasecmp(extension,".zip")?"downloads":"roms");
    if(strcasecmp(extension,".zip"))snprintf(rom_dir,sizeof(rom_dir),"roms/%s",folder[platform]);
    mkdir(rom_dir,0700);
    /* Archive names may exceed the filesystem's 255-byte component limit.
     * Keep a recognizable prefix and extension, plus a stable full-name hash. */
    unsigned long hash=2166136261UL;
    for(const unsigned char *p=(const unsigned char*)name;*p;p++)
        hash=((hash^*p)*16777619UL)&0xffffffffUL;
    char prefix[65];size_t j=0;
    for(const unsigned char *p=(const unsigned char*)name;*p&&j<60;p++){
        unsigned char c=*p;
        prefix[j++]=(isalnum(c)||c=='-'||c=='_')?(char)c:'_';
    }
    prefix[j]=0;
    char target[400],tmp[420];
    n=snprintf(target,sizeof(target),"%s/%.64s-%s-%08lx%s",rom_dir,item,prefix,hash,extension);
    if(n<0||n>=(int)sizeof(target))return -1;
    n=snprintf(tmp,sizeof(tmp),"%s.next",target);
    if(n<0||n>=(int)sizeof(tmp))return -1;
    FILE *f=fopen(tmp,"wb");if(!f){fprintf(stderr,"Archive ROM file open failed: %s (%s)\n",tmp,strerror(errno));return -1;}
    CURL *c=curl_easy_init();if(!c){fclose(f);unlink(tmp);return -1;}
    curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);
#if LIBCURL_VERSION_NUM >= 0x072000
    curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,game_download_xfer);
#else
    curl_easy_setopt(c,CURLOPT_PROGRESSFUNCTION,game_download_progress);
#endif
    curl_easy_setopt(c,CURLOPT_PROGRESSDATA,NULL);
    curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
    curl_easy_setopt(c,CURLOPT_MAXREDIRS,4L);curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,game_write);
    curl_easy_setopt(c,CURLOPT_WRITEDATA,f);curl_easy_setopt(c,CURLOPT_FAILONERROR,1L);
    curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,10L);curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1024L);
    curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,45L);
    curl_easy_setopt(c,CURLOPT_CAINFO,FLXTR_CA_BUNDLE);
    curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
#if LIBCURL_VERSION_NUM >= 0x075500
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS_STR,"https");
#else
    curl_easy_setopt(c,CURLOPT_PROTOCOLS,CURLPROTO_HTTPS);curl_easy_setopt(c,CURLOPT_REDIR_PROTOCOLS,CURLPROTO_HTTPS);
#endif
    fprintf(stderr,"Archive ROM starting HTTPS transfer to %s\n",target);
    CURLcode rc=curl_easy_perform(c);long http=0;curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&http);
    curl_easy_cleanup(c);int failed=fclose(f)!=0||rc!=CURLE_OK||http!=200;
    struct stat st;if(stat(tmp,&st)||st.st_size<=0)failed=1;
    if(!failed&&rename(tmp,target))failed=1;
    if(failed){unlink(tmp);fprintf(stderr,"Archive ROM download failed: HTTP %ld, curl %d (%s), file %s\n",http,(int)rc,curl_easy_strerror(rc),name);return -1;}
    fprintf(stderr,"Archive ROM downloaded: %s\n",target);
    /* Download completion is not contingent on a compatible installed core.
     * The user can choose a core later; the archive transfer itself succeeded. */
    return games_list(1,1);
}
static int games_archive_download(int id){
    json_object *list=games_archive_manifest();
    if(!list||!json_object_is_type(list,json_type_array)||id<1||id>(int)json_object_array_length(list)){json_object_put(list);return -1;}
    json_object *g=json_object_array_get_idx(list,id-1);
    const char *item=string(g,"identifier"),*name=string(g,"file"),*sha=string(g,"sha256");
    const char *blob=string(g,"git_blob_sha1");
    const char *revision="50293559a496a3e20382fbf6a2e84b70ec622f88";
    int github=*blob!=0;
    if(!archive_identifier(item)||!game_core(name)||strlen(name)>160||strchr(name,'/')||strchr(name,'\\')||strchr(name,'\n')||strchr(name,'\t')||
       (github?strlen(blob)!=40:strlen(sha)!=64)){json_object_put(list);return -1;}
    for(const char *p=github?blob:sha;*p;p++)if(!isxdigit((unsigned char)*p)){json_object_put(list);return -1;}
    char url[1024];
    if(github){
        /* Only fetch pinned, redistributable Homebrew Hub database artifacts.
         * Caller-controlled URLs are deliberately not accepted. */
        if(snprintf(url,sizeof(url),"https://raw.githubusercontent.com/gbdev/database/%s/entries/%s/%s",revision,item,name)>=(int)sizeof(url)){json_object_put(list);return -1;}
    }else{
        char *escaped=curl_easy_escape(NULL,name,0);if(!escaped){json_object_put(list);return -1;}
        int n=snprintf(url,sizeof(url),ARCHIVE "/download/%s/%s",item,escaped);curl_free(escaped);
        if(n<0||n>=(int)sizeof(url)){json_object_put(list);return -1;}
    }
    Buffer data={NULL,0,16*1024*1024};int rc=fetch(url,&data);
    unsigned char digest[32];char hex[65];
    if(!rc){
        if(github){
            /* Git blob SHA-1 authenticates exact file contents at the pinned revision. */
            EVP_MD_CTX *ctx=EVP_MD_CTX_create();char header[64];int h=snprintf(header,sizeof(header),"blob %zu",data.length);
            if(!ctx||!EVP_DigestInit_ex(ctx,EVP_sha1(),NULL)||
               !EVP_DigestUpdate(ctx,header,(size_t)h+1)||
               !EVP_DigestUpdate(ctx,data.data,data.length)||!EVP_DigestFinal_ex(ctx,digest,NULL)){
                EVP_MD_CTX_destroy(ctx);free(data.data);json_object_put(list);return -1;
            }
            EVP_MD_CTX_destroy(ctx);
            for(int i=0;i<20;i++)snprintf(hex+2*i,3,"%02x",digest[i]);
            if(strcasecmp(hex,blob))rc=-1;
        }else{
            SHA256((unsigned char*)data.data,data.length,digest);
            for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",digest[i]);
            if(strcasecmp(hex,sha))rc=-1;
        }
    }
    if(!rc){
        mkdir("roms",0700);char path[400],tmp[420];snprintf(path,sizeof(path),"roms/%s-%s",item,name);snprintf(tmp,sizeof(tmp),"%s.next",path);
        FILE *f=fopen(tmp,"wb");if(!f)rc=-1;else{if(fwrite(data.data,1,data.length,f)!=data.length)rc=-1;if(fclose(f))rc=-1;if(!rc&&rename(tmp,path))rc=-1;if(rc)unlink(tmp);}
    }
    if(rc)fprintf(stderr,"Game download failed (HTTP, integrity verification, destination or size limit); item %d\n",id);
    else fprintf(stderr,"Game downloaded and verified; refresh local games to see playable ROMs (a matching RetroArch core is required)\n");
    free(data.data);json_object_put(list);return rc?rc:games_list(1,1);
}
