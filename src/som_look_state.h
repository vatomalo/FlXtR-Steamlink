/* The party's looks: loading, palettes and saving. Part of som_ai_proxy.c
 * (after the hair and head packs). look_own is the only copy; look_hair is
 * the hairstyle's place in the packs loaded now, derived from its id. */
#include <dirent.h>
#include "som_gear_load.h"
static unsigned look_load_of[SOM_PARTY_MEMBERS];static SomLoad look_load[SOM_PARTY_MEMBERS];   /* what the worn gear adds up to; of: assets then + 1 */
static SomAppearance party_look[SOM_PARTY_MEMBERS];    /* as worn now: look_own with the occasion's outfit */
static SomAppearance look_own[SOM_PARTY_MEMBERS];      /* the character's look, edited and saved */
static SomWardrobe look_wardrobe[SOM_PARTY_MEMBERS];   /* outfits for occasions, edited and saved */
static SomFoundGear look_found;                        /* clothes the party has found; the equip menu puts them on */
static uint8_t look_first,look_second,look_wearing[SOM_PARTY_MEMBERS];   /* the occasion, what else will do, and what is on */
static uint8_t look_hair[SOM_PARTY_MEMBERS];   /* 0 native, own styles, SOM_OWN_STYLES + n-th ROM head */
static SomLookLibrary look_lib;
static int look_lib_tried;
static SomLookCache look_cache;
#define SOM_LOOK_DIR SOM_DATA_PREFIX "som_looks"           /* more packs: NAME.look */
#define SOM_LOOK_CALIBRATION SOM_LOOK_DIR "/calibration.fix"
#define SOM_LOOK_PRESET SOM_LOOK_DIR "/preset-%u.txt"
#define SOM_LOOK_EXPORT SOM_LOOK_DIR "/export-%s.txt"
#define SOM_LOOK_IMPORT SOM_LOOK_DIR "/import.txt"
static size_t som_look_file(const char *path,char *out,size_t cap){
    FILE *f=fopen(path,"rb");
    if(!f)return 0;
    const size_t n=fread(out,1,cap-1u,f);const int whole=fgetc(f)==EOF;
    fclose(f);
    if(!whole){fprintf(stderr,"[som-ai] LOOKS %s is too big, not read\n",path);return 0;}
    out[n]=0;
    return n;
}
static int som_look_file_write(const char *path,const char *text,size_t n){
    mkdir(SOM_LOOK_DIR,0755);
    return som_data_put(path,text,n);
}
static int som_look_name_order(const void *a,const void *b){return strcmp((const char*)a,(const char*)b);}
static void som_look_load(int again){
    if(look_lib_tried&&!again)return;
    const unsigned revision=look_lib.revision;
    look_lib_tried=1;memset(&look_lib,0,sizeof(look_lib));look_lib.revision=revision;
    som_look_pack_parse(&look_lib,som_look_base);
    static char text[256u*1024u],names[32][64];
    char dir[1024];unsigned n=0;
    DIR *d=opendir(som_data_path(SOM_LOOK_DIR,dir,sizeof(dir)));
    for(struct dirent *e;d&&(e=readdir(d))!=NULL;){
        const size_t len=strlen(e->d_name);
        if(len>5u&&len<sizeof(names[0])&&!strcmp(e->d_name+len-5u,".look")&&n<32u)strcpy(names[n++],e->d_name);
    }
    if(d)closedir(d);
    qsort(names,n,sizeof(names[0]),som_look_name_order);           /* the same order on every system */
    for(unsigned i=0;i<n;i++){
        char path[300];snprintf(path,sizeof(path),"%s/%.63s",SOM_LOOK_DIR,names[i]);
        const unsigned got=som_look_file(path,text,sizeof(text))?som_look_pack_parse(&look_lib,text):0u;
        fprintf(stderr,"[som-ai] LOOKS pack %s: %u assets\n",names[i],got);
    }
    if(som_look_file(SOM_LOOK_CALIBRATION,text,sizeof(text)))som_look_pack_parse(&look_lib,text);
    som_look_heads_apply(&head_pack,&look_lib,head_rigs);
    for(unsigned i=0;i<head_pack.count;i++){
        const uint8_t *e=som_head_entry(&head_pack,i);const unsigned m=som_head_standins(e);
        for(unsigned v=0;v<4u;v++)if(m>>v&1u){
            const SomLookHead *h=som_look_head_of(&look_lib,e[0]);
            fprintf(stderr,"[som-ai] LOOKS head.%02x: no %s view drawn, the other profile stands in%s%s\n",(unsigned)e[0],som_look_view_names[v],
                    h&&h->fringe[0]?" under ":"",h?h->fringe:"");
        }
    }
    for(unsigned i=0;i<look_lib.notes;i++)fprintf(stderr,"[som-ai] LOOKS %s\n",look_lib.note[i]);
    fprintf(stderr,"[som-ai] LOOKS %u assets, %u corrections, %u refused lines\n",look_lib.count,look_lib.fixes,look_lib.errors);
}
static void som_look_dressed(unsigned who){
    look_wearing[who]=(uint8_t)som_wardrobe_pick(&look_wardrobe[who],look_first,look_second);
    party_look[who]=look_own[who];
    if(look_wearing[who])som_dress_put(&look_wardrobe[who].d[look_wearing[who]],&party_look[who]);
    look_load_of[who]=0;
}
/* The only way a look changes. */
static void som_look_set(unsigned who,const SomAppearance *a){
    if(who>=SOM_PARTY_MEMBERS)return;
    som_heads_load();som_look_load(0);
    look_generation[who]+=memcmp(&look_own[who],a,sizeof(*a))!=0;
    look_own[who]=*a;som_look_dressed(who);
    look_hair[who]=(uint8_t)som_creator_hair_at(a,&head_pack);
    if(!look_hair[who]&&strcmp(a->hair,"native"))fprintf(stderr,"[som-ai] LOOKS %s: hairstyle %s is not here, own hair shown\n",som_party_names[who],a->hair);
    for(unsigned s=0;s<SOM_LS_COUNT;s++)if(a->item[s].id[0]&&som_look_find(&look_lib,a->item[s].id)<0)
        fprintf(stderr,"[som-ai] LOOKS %s: item %s is not here, kept but not shown\n",som_party_names[who],a->item[s].id);
}
/* the shaped picture of this frame (som_heads_build), or NULL: the body as the game drew it */
static const SomBodyShaped *body_on[SOM_PARTY_MEMBERS];
static uint8_t look_family[SOM_PARTY_MEMBERS];         /* the animation each hero was last seen in, for a picture nobody checked */
static SomBodyCache body_cache;
static int som_look_shaped(unsigned who){int8_t s[SOM_SH_COUNT];return who<SOM_PARTY_MEMBERS&&som_appearance_shape(&party_look[who],s);}
static const SomBodyShaped *som_look_body(SomBodyCache *cache,const SomAppearance *a,unsigned who,const uint8_t img[SOM_RIG_BOX][SOM_RIG_BOX],
                                          unsigned facing,const uint8_t *pal,unsigned *fit);
/* What hero who's gear does for his class cls (som_gear_load.h), worked out when something changed. */
static SomLoadEffect som_gear_effect(unsigned who,unsigned cls){
    static const SomLoadEffect none={0,0,0,100};
    if(who>=SOM_PARTY_MEMBERS||!look_lib.count)return none;
    if(look_load_of[who]!=look_lib.count+1u){look_load[who]=som_load_of(&look_lib,&party_look[who]);look_load_of[who]=look_lib.count+1u;}
    return som_load_effect(&look_load[who],cls);
}
static int som_look_on(unsigned who){return who<SOM_PARTY_MEMBERS&&som_look_active(&look_lib,&party_look[who]);}
static int som_look_colours_set(const SomAppearance *a,unsigned hair){
    return a->skin||a->hair_colour||hair||a->colour[SOM_LC_SKIN].set||a->colour[SOM_LC_HAIR].set||a->colour[SOM_LC_HIGHLIGHT].set;
}
/* The hero's sixteen colours with a look: class cloth first, then hair and
 * skin. orig: the game's own. Play and the preview both come here. */
static void som_look_palette(const SomAppearance *a,unsigned who,unsigned hair,unsigned profile,const uint8_t orig[32],uint8_t out[32]){
    uint8_t tinted[32];
    memcpy(tinted,orig,32);
    if(a->outfit==SOM_OUTFIT_HIDDEN)profile=SOM_PAL_ORIGINAL;
    if(profile!=SOM_PAL_ORIGINAL)som_pal_apply(tinted,profile);
    /* Clothes only: outline, hair and skin keep their colours (the girl's
     * hair is black). */
    memcpy(out,orig,32);
    for(unsigned i=0;i<16u;i++)
        if(som_member_clothes[who]&(1u<<i)){out[2u*i]=tinted[2u*i];out[2u*i+1u]=tinted[2u*i+1u];}
    som_member_hair(out,who);
    if(profile==SOM_PAL_NECRO_BONE)som_pal_necro_body(out,who);
    if(a->colour[SOM_LC_SKIN].set){
        uint8_t r[3][3];som_look_ramp(&a->colour[SOM_LC_SKIN],r);
        for(unsigned i=who?1u:0u;i<3u;i++){const uint16_t v=som_hair_bgr555(r[i]);out[2u*(5u+i)]=(uint8_t)v;out[2u*(5u+i)+1u]=(uint8_t)(v>>8);}
    }else som_creator_tint(out,who,a->skin);
    const uint8_t *e=hair>=SOM_OWN_STYLES?som_head_entry(&head_pack,hair-SOM_OWN_STYLES):NULL;
    if(a->colour[SOM_LC_HAIR].set){
        uint8_t r[3][3];som_look_ramp(&a->colour[SOM_LC_HAIR],r);
        const uint8_t *const rgb[3]={r[0],r[1],r[2]};som_hair_tint_rgb(out,who,rgb);
    }else if(a->hair_colour)som_hair_tint(out,who,a->hair_colour);
    else if(e){                                     /* a game head brings its own hair colour */
        const uint8_t *const rgb[3]={som_head_hair(e,0),som_head_hair(e,1),som_head_hair(e,2)};
        som_hair_tint_rgb(out,who,rgb);
    }
    if(a->colour[SOM_LC_HIGHLIGHT].set){
        const uint8_t rgb[3]={a->colour[SOM_LC_HIGHLIGHT].r,a->colour[SOM_LC_HIGHLIGHT].g,a->colour[SOM_LC_HIGHLIGHT].b};
        const uint16_t v=som_hair_bgr555(rgb);out[8]=(uint8_t)v;out[9]=(uint8_t)(v>>8);
    }
}
/* The weapon's five colours (7E:0702 + 10 per hero), its own shading kept.
 * Only while no element colours the blade. */
static uint8_t look_weapon_orig[SOM_PARTY_MEMBERS][10],look_weapon_put[SOM_PARTY_MEMBERS][10],look_weapon_have[SOM_PARTY_MEMBERS];
static void som_look_weapon_frame(uint8_t *ram,unsigned who){
    uint8_t *now=ram+0x0702u+10u*who;
    const SomLookColour *c=&party_look[who].colour[SOM_LC_WEAPON];
    const int on=c->set&&ram[0xE000u+0x200u*who]==1u&&!ram[0xE000u+0x200u*who+0x19Du]&&ram[0xE4]==1u;
    if(look_weapon_have[who]&&!memcmp(now,look_weapon_put[who],10)){
        if(!on){memcpy(now,look_weapon_orig[who],10);look_weapon_have[who]=0;return;}
    }else look_weapon_have[who]=0;                  /* the game wrote fresh colours */
    if(!on)return;
    if(!look_weapon_have[who]){memcpy(look_weapon_orig[who],now,10);look_weapon_have[who]=1;}
    int lo=256,hi=-1,luma[5];uint8_t ramp[3][3];
    for(unsigned i=0;i<5u;i++){
        uint8_t rgb[3];som_look_pal_rgb(look_weapon_orig[who],i,rgb);luma[i]=som_look_luma(rgb);
        if(luma[i]<lo)lo=luma[i];
        if(luma[i]>hi)hi=luma[i];
    }
    som_look_ramp(c,ramp);
    for(unsigned i=0;i<5u;i++){
        uint8_t rgb[3];som_look_ramp_at((const uint8_t(*)[3])ramp,hi>lo?(luma[i]-lo)*256/(hi-lo):128,rgb);
        const uint16_t v=som_hair_bgr555(rgb);
        now[2u*i]=look_weapon_put[who][2u*i]=(uint8_t)v;now[2u*i+1u]=look_weapon_put[who][2u*i+1u]=(uint8_t)(v>>8);
    }
}
/* ---- with the save: beside the progress record, and in save states ------- */
#define SOM_LOOK_PARTY_TEXT 28672u         /* looks, outfits and found gear; som_look_test: the longest fits */
static size_t som_look_party_text(char *out,size_t cap){
    const size_t n=som_party_looks_format(look_own,out,cap),all=n?som_wardrobe_format(look_wardrobe,out,cap,n):0u;
    if(n&&!all)out[n]=0;
    const size_t worn=all?all:n,found=worn?som_found_format(&look_found,out,cap,worn):0u;
    if(worn&&!found)out[worn]=0;
    return found?found:worn;
}
/* After the looks and outfits were read: what the party owns. */
static void som_look_found_read(const char *text,SomAppearance a[SOM_PARTY_MEMBERS]){
    const int record=som_found_parse(text,&look_found);
    if(!record)som_found_adopt(&look_found,a,look_wardrobe);
    const unsigned gone=som_gear_once(a,look_wardrobe);
    if(gone)fprintf(stderr,"[som-ai] GEAR %u pieces were on two heroes: the first keeps them, all are still in the bag\n",gone);
    if(!record&&look_found.n)fprintf(stderr,"[som-ai] GEAR a save from before gear was found: the %u things worn there are kept\n",look_found.n);
}
#define SOM_LOOK_SAVE_DIR "/home/apps/retroarch/cores/experimental/som_ai_progress"
static void som_look_saved(const char *dir,uint64_t owner){
    static char text[SOM_LOOK_PARTY_TEXT];char path[300];
    const size_t n=som_look_party_text(text,sizeof(text));
    snprintf(path,sizeof(path),"%s/%016llx.look",dir,(unsigned long long)owner);
    if(!som_data_put(path,text,n))fprintf(stderr,"[som-ai] LOOKS write failed: %s\n",path);
}
/* 1: the save's look file was read. */
static int som_look_loaded(const char *dir,uint64_t owner){
    static char text[SOM_LOOK_PARTY_TEXT];char path[300];
    snprintf(path,sizeof(path),"%s/%016llx.look",dir,(unsigned long long)owner);
    if(!som_look_file(path,text,sizeof(text)))return 0;
    SomAppearance a[SOM_PARTY_MEMBERS];
    if(som_party_looks_parse(text,a)!=7u){fprintf(stderr,"[som-ai] LOOKS %s is damaged: the older record is used\n",path);return 0;}
    (void)som_wardrobe_parse(text,look_wardrobe);som_look_found_read(text,a);
    for(unsigned who=0;who<SOM_PARTY_MEMBERS;who++)som_look_set(who,&a[who]);
    return 1;
}
