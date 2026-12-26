/* Headless libretro host for Secret of Mana Ultimate regression runs.
 *
 *   som-harness CORE.so ROM START SCRIPT OUTDIR
 *
 * CORE is the AI proxy (or any libretro core). START is a save state
 * (retro_unserialize) or, ending in .srm, battery SRAM copied into the core
 * before the first frame; "-" for neither. SCRIPT lines (# comments):
 *
 *   frames N                 run N frames, no buttons
 *   hold BTN[,BTN] N         hold buttons for N frames (B Y SELECT START UP
 *                            DOWN LEFT RIGHT A X L R L2 R2 L3 R3)
 *   hold2 BTN[,BTN] N        the same on player 2's pad
 *   holdboth P1 P2 N         both pads in the same N frames (P1/P2: BTN[,BTN]
 *                            or - for none): simultaneous P1/P2 input
 *   stick DIR N              push player 1's left analogue stick UP, DOWN,
 *                            LEFT or RIGHT (full) for N frames, then centre
 *   stick2 DIR N             the same on player 2's pad
 *   touch X Y N              press the picture at base pixel (X, Y) for N frames
 *   cmd TEXT                 flxtr_som_ai_command(TEXT) (proxy only)
 *   shot NAME                write OUTDIR/NAME.ppm of the last frame
 *   peek                     print hero, monster slots and HUD fields
 *   oam                      print OAM entries in the bottom HUD band
 *   save FILE                serialize, write FILE, check it reloads
 *   snapshot FILE            serialize and write FILE only (play goes on undisturbed)
 *   load FILE                unserialize FILE (a state written by `save` earlier in the run)
 *   damage FILE N            load N damaged copies of FILE (cut short, bytes changed in the
 *                            core's own sections after the emulator's): each may be refused
 *                            or loaded, two frames run, the undamaged one must load after
 *   unload                   retro_unload_game (exit-time hooks)
 *   reset                    retro_reset (the console's reset: back to the title)
 *   dump NAME                write OUTDIR/NAME.wram (128 KiB), NAME.sram and NAME.vram
 *   bench N [BTN]            run N frames and report frame timings; BTN[,BTN] held,
 *                            BTN* tapped (6 of 12 frames), walk: round in a square
 *   prof N [BTN]             the same with a 1 ms sampling profile (profile.py names it)
 *   watch NAME               from here on compare every picture with the two before it
 *   watch-end [PX]           report flicker since: pixels that change for one picture and
 *                            change back, black pictures between others, picture size
 *                            changes, jumps in brightness; the worst three pictures go to
 *                            OUTDIR/NAME-1..3.ppm. Fails above PX pixels, or on a black
 *                            picture or a size change (PX left out: only reports)
 *   trace N                  hash visible pixels after each of N frames
 *   audio NAME               from now on record the audio output (raw stereo
 *                            s16) to OUTDIR/NAME.raw
 *   expect-box MIN FRAMES [BTN]  run FRAMES frames (tapping BTN 2 of 30); a text box is open in
 *                            at least MIN pictures. In each the game's own box must be absent
 *                            from VRAM (BG3) and ours complete and on top: every pixel as
 *                            som_text_box.h draws it, whatever was drawn before
 *   expect-text MAX WORDS    run up to MAX frames until a line of the box reads WORDS
 *   no-save                the core must refuse to write a save state here
 *   page-text MAX WORDS      the same, tapping B (2 of 30 frames) to turn the pages
 *   until u8|u16 ADDR OP V MAX [BTN]  run frames until WRAM matches (tap BTN 2 of 30
 *                            frames to page text); fails after MAX frames
 *   until_field MAX [BTN]    the same until the player is in control (E4 1, E6 0F, D0 0, FF 0)
 *   expect u8|u16 ADDR OP V  WRAM (7E/7F offset, hex) compared with V
 *                            (OP: == != < <= > >=); a miss fails the run
 *   expect-moved MIN MAX     hero moved MIN..MAX px (Manhattan) since mark
 *   mark                     remember the hero position for expect-moved
 *   walkto X Y MAX           hold the d-pad toward hero pixel (X, Y) until within
 *                            2 px; fails after MAX frames, on a map change or event
 *   repeat N ... end         run the lines between N times ($N in them is the turn, 1..N;
 *                            not nested), and say how much memory the process holds
 *   talkto SLOT MAX          walk after the person in object slot SLOT and press B until
 *                            they talk (people walk about: no fixed place)
 *   poke ADDR V              write byte V to WRAM (7E/7F offset, hex)
 *   monster SLOT DX DY       move monster SLOT relative to the hero
 *   rock CODE [WHO]          give the tile kinds under a right-facing fist jab
 *                            of hero WHO (0) ground code CODE (0xC2: axe rock) and
 *                            an unused replacement tile (Iron Fist checks)
 *   expect-rock cut|intact   whether the game replaced any of those cells
 *
 * Exit status: 0 all expectations met, 1 an expectation failed, 2 usage or
 * load error. Every line of output starts with "[harness]" so the runner
 * can separate it from the proxy's "[som-ai]" log. No ROM data is written
 * anywhere but OUTDIR. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <sys/time.h>
#include <ucontext.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../src/vendor/libretro.h"
#include "../../src/som_text_box.h"
#ifndef RETRO_DEVICE_ID_JOYPAD_MASK
#define RETRO_DEVICE_ID_JOYPAD_MASK 256
#endif

static void *frame_copy;
static unsigned frame_w,frame_h,pixel_format;
static size_t frame_pitch;
static uint16_t buttons,buttons2;
static int16_t stick_axis[2][2];   /* [port][x,y], left analogue */
static int16_t touch_x,touch_y;static int touch_down;    /* RETRO_DEVICE_POINTER */
static int training;
static const char *outdir=".";

/* The text box as the RAM at this picture says it, followed apart from the core's own copy. */
static SomTextBox box;
static const uint8_t *box_rom;
static size_t box_rom_size;
static void *(*box_mem)(unsigned);
static int box_checked;
static unsigned long box_open,box_wrong,box_native;
static unsigned box_worst,box_worst_x,box_worst_y;
static void box_frame(const void *data,unsigned w,unsigned h,size_t pitch);
/* prof N: like bench N, with the program counter noted every millisecond of
 * its own CPU time; the most seen addresses go to the log, relative to the
 * library they are in. tools/som_headless/profile.py names them. */
#define PROF_MAX 60000u
static uintptr_t prof_pc[PROF_MAX],prof_lr[PROF_MAX];static volatile unsigned prof_n;
static void prof_tick(int sig,siginfo_t *si,void *u){
    (void)sig;(void)si;const ucontext_t *c=(const ucontext_t*)u;
    if(prof_n>=PROF_MAX)return;
#if defined(__arm__)
    prof_pc[prof_n]=(uintptr_t)c->uc_mcontext.arm_pc;prof_lr[prof_n]=(uintptr_t)c->uc_mcontext.arm_lr;
#elif defined(__x86_64__)
    prof_pc[prof_n]=(uintptr_t)c->uc_mcontext.gregs[REG_RIP];prof_lr[prof_n]=0;
#else
    (void)c;prof_pc[prof_n]=prof_lr[prof_n]=0;
#endif
    prof_n++;
}
static void prof_run(int on){
    struct sigaction sa;memset(&sa,0,sizeof(sa));sa.sa_sigaction=prof_tick;sa.sa_flags=SA_SIGINFO|SA_RESTART;
    struct itimerval t;memset(&t,0,sizeof(t));
    if(on){prof_n=0;sigaction(SIGPROF,&sa,NULL);t.it_interval.tv_usec=t.it_value.tv_usec=1000;}
    setitimer(ITIMER_PROF,&t,NULL);
}
static void prof_report(unsigned long frames){
    fprintf(stderr,"[harness] prof %u samples in %lu frames\n",prof_n,frames);
    for(unsigned i=0;i<prof_n;i++){
        Dl_info d,l;const int ok=dladdr((void*)prof_pc[i],&d)&&d.dli_fname,ol=dladdr((void*)prof_lr[i],&l)&&l.dli_fname;
        const char *f=ok?strrchr(d.dli_fname,'/'):NULL,*g=ol?strrchr(l.dli_fname,'/'):NULL;
        fprintf(stderr,"P %s %lx %s %lx\n",ok?(f?f+1:d.dli_fname):"?",(unsigned long)(prof_pc[i]-(ok?(uintptr_t)d.dli_fbase:0)),
                ol?(g?g+1:l.dli_fname):"?",(unsigned long)(prof_lr[i]-(ol?(uintptr_t)l.dli_fbase:0)));
    }
}
/* ---- consecutive pictures ------------------------------------------------ */
#define WATCH_W 256u
#define WATCH_H 224u
static struct {
    int on;char name[64];uint16_t f[3][WATCH_W*WATCH_H],worst[3][WATCH_W*WATCH_H];
    unsigned have,w,h,worst_px,over,shakes,sizes,blanks;unsigned long n,worst_at,size_at,blank_at,jump_at,repeats;double mean[3],jump;
} watch;
static unsigned long frame;
static void watch_frame(const void *data,unsigned w,unsigned h,size_t pitch){
    if(!watch.on)return;
    watch.n++;
    if(!data){watch.repeats++;return;}
    const unsigned sx=w>=512u?2u:1u,sy=h>=400u?2u:1u;
    if(watch.w&&(w!=watch.w||h!=watch.h)){watch.sizes++;watch.size_at=frame;}
    watch.w=w;watch.h=h;
    memmove(watch.f[0],watch.f[1],2u*sizeof(watch.f[0]));watch.mean[0]=watch.mean[1];watch.mean[1]=watch.mean[2];
    uint16_t *to=watch.f[2];unsigned long sum=0;
    memset(to,0,sizeof(watch.f[2]));
    for(unsigned y=0;y<WATCH_H&&y*sy<h;y++){
        const uint8_t *row=(const uint8_t*)data+(size_t)y*sy*pitch;
        for(unsigned x=0;x<WATCH_W&&x*sx<w;x++){
            unsigned r_,g_,b_;
            if(pixel_format==RETRO_PIXEL_FORMAT_XRGB8888){const uint32_t p=((const uint32_t*)(const void*)row)[x*sx];r_=p>>19&31u;g_=p>>11&31u;b_=p>>3&31u;}
            else{const uint16_t p=((const uint16_t*)(const void*)row)[x*sx];b_=p&31u;
                if(pixel_format==RETRO_PIXEL_FORMAT_RGB565){r_=p>>11&31u;g_=p>>6&31u;}else{r_=p>>10&31u;g_=p>>5&31u;}}
            to[y*WATCH_W+x]=(uint16_t)(r_<<10|g_<<5|b_);sum+=r_+g_+b_;
        }
    }
    watch.mean[2]=(double)sum/(3.0*31.0*WATCH_W*WATCH_H);
    if(watch.have<3u)watch.have++;
    if(watch.have>1u){double d=watch.mean[2]-watch.mean[1];if(d<0)d=-d;if(d>watch.jump){watch.jump=d;watch.jump_at=frame;}}
    if(watch.have<3u)return;
    if(watch.mean[1]<0.002&&watch.mean[0]>0.01&&watch.mean[2]>0.01){watch.blanks++;watch.blank_at=frame-1ul;}
    unsigned px=0;
    for(unsigned i=0;i<WATCH_W*WATCH_H;i++)px+=watch.f[0][i]==watch.f[2][i]&&watch.f[0][i]!=watch.f[1][i];
    if(px>200u){       /* the whole picture moved and came back (a hit's shake, a pan over a pattern): not flicker */
        unsigned still=0,best=0,n=0;
        for(int dy=-4;dy<=4;dy++)for(int dx=-4;dx<=4;dx++){
            unsigned hit=0;n=0;
            for(int y=8;y<152;y+=5)for(int x=8;x<248;x+=5){n++;hit+=watch.f[0][(unsigned)y*WATCH_W+(unsigned)x]==watch.f[1][(unsigned)(y+dy)*WATCH_W+(unsigned)(x+dx)];}
            if(!dx&&!dy)still=hit;else if(hit>best)best=hit;
        }
        if(best>still&&best*2u>n){watch.shakes++;return;}
    }
    watch.over+=px>200u;
    if(px>watch.worst_px){watch.worst_px=px;watch.worst_at=frame-1ul;memcpy(watch.worst,watch.f,sizeof(watch.f));}
}
static int watch_end(long most){
    int bad=0;
    watch.on=0;
    fprintf(stderr,"[harness] watch %s %lu pictures: worst single-picture change %u px (frame %lu), %u pictures over 200 px, %u moved, black %u, size changes %u, "
            "largest brightness step %.3f (frame %lu), repeated %lu\n",watch.name,watch.n,watch.worst_px,watch.worst_at,watch.over,watch.shakes,watch.blanks,watch.sizes,watch.jump,watch.jump_at,watch.repeats);
    if(most>=0&&(long)watch.worst_px>most){bad=1;fprintf(stderr,"[harness] FAIL watch %s: %u px flicker at frame %lu (allowed %ld)\n",watch.name,watch.worst_px,watch.worst_at,most);}
    if(most>=0&&watch.blanks){bad=1;fprintf(stderr,"[harness] FAIL watch %s: a black picture at frame %lu\n",watch.name,watch.blank_at);}
    if(most>=0&&watch.sizes){bad=1;fprintf(stderr,"[harness] FAIL watch %s: the picture size changed %u times, last at frame %lu\n",watch.name,watch.sizes,watch.size_at);}
    for(unsigned k=0;watch.worst_px>200u&&k<3u;k++){
        char path[640];snprintf(path,sizeof(path),"%s/%s-%u.ppm",outdir,watch.name,k+1u);
        FILE *o=fopen(path,"wb");if(!o)continue;
        fprintf(o,"P6\n%u %u\n255\n",WATCH_W,WATCH_H);
        for(unsigned i=0;i<WATCH_W*WATCH_H;i++){const unsigned c=watch.worst[k][i];const uint8_t p[3]={(uint8_t)((c>>10&31u)<<3),(uint8_t)((c>>5&31u)<<3),(uint8_t)((c&31u)<<3)};fwrite(p,1,3,o);}
        fclose(o);fprintf(stderr,"[harness] shot %s %ux%u\n",path,WATCH_W,WATCH_H);
    }
    return !bad;
}
static void video(const void *data,unsigned w,unsigned h,size_t pitch){
    if(!training)box_frame(data,w,h,pitch);
    if(!training&&data!=RETRO_HW_FRAME_BUFFER_VALID)watch_frame(data,w,h,pitch);
    if(training||!data||data==RETRO_HW_FRAME_BUFFER_VALID)return;
    void *copy=realloc(frame_copy,h*pitch);
    if(!copy)return;
    frame_copy=copy;memcpy(frame_copy,data,h*pitch);
    frame_w=w;frame_h=h;frame_pitch=pitch;
}
static FILE *audio_out;
static unsigned long audio_frames;
static void audio(int16_t l,int16_t r){
    if(audio_out){const int16_t f[2]={l,r};fwrite(f,4,1,audio_out);audio_frames++;}
}
static size_t audio_batch(const int16_t *d,size_t n){
    if(audio_out&&d){fwrite(d,4,n,audio_out);audio_frames+=n;}
    return n;
}
static void poll(void){}
static int16_t input(unsigned port,unsigned device,unsigned index,unsigned id){
    if(port<=1u&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_ANALOG&&index==RETRO_DEVICE_INDEX_ANALOG_LEFT)
        return id<=1u?stick_axis[port][id]:0;
    if(!port&&!index&&(device&RETRO_DEVICE_MASK)==RETRO_DEVICE_POINTER)
        return id==RETRO_DEVICE_ID_POINTER_X?touch_x:id==RETRO_DEVICE_ID_POINTER_Y?touch_y:id==RETRO_DEVICE_ID_POINTER_PRESSED?(int16_t)touch_down:0;
    if(port>1u||index||(device&RETRO_DEVICE_MASK)!=RETRO_DEVICE_JOYPAD)return 0;
    const uint16_t now=port?buttons2:buttons;
    if(id==RETRO_DEVICE_ID_JOYPAD_MASK)return (int16_t)now;
    return id<16u&&(now&(1u<<id))?1:0;
}
static bool env(unsigned cmd,void *data){
    switch(cmd){
    case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:pixel_format=*(const unsigned*)data;return true;
    case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
    case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)data=outdir;return true;
    case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
        /* SOM_HARNESS_VIDEO=0: the core runs the game and sound but draws
         * nothing (measures the drawing's share of the core's time) */
        if(getenv("SOM_HARNESS_VIDEO")&&!strcmp(getenv("SOM_HARNESS_VIDEO"),"0")){*(int*)data=2;return true;}
        if(!training)return false;
        *(int*)data=0;return true;
    case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)data=true;return true;
    case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:return true;
    default:return false;
    }
}
static int shot(const char *name){
    if(!frame_copy){fprintf(stderr,"[harness] FAIL shot %s: no frame yet\n",name);return 0;}
    char path[512];snprintf(path,sizeof(path),"%s/%s.ppm",outdir,name);
    FILE *o=fopen(path,"wb");
    if(!o)return 0;
    fprintf(o,"P6\n%u %u\n255\n",frame_w,frame_h);
    for(unsigned y=0;y<frame_h;y++)for(unsigned x=0;x<frame_w;x++){
        const uint8_t *row=(const uint8_t*)frame_copy+y*frame_pitch;
        uint8_t rgb[3];
        if(pixel_format==RETRO_PIXEL_FORMAT_XRGB8888){
            const uint32_t p=((const uint32_t*)(const void*)row)[x];
            rgb[0]=(uint8_t)(p>>16);rgb[1]=(uint8_t)(p>>8);rgb[2]=(uint8_t)p;
        }else{
            const uint16_t p=((const uint16_t*)(const void*)row)[x];
            if(pixel_format==RETRO_PIXEL_FORMAT_RGB565){
                rgb[0]=(uint8_t)(((p>>11)&31u)<<3);rgb[1]=(uint8_t)(((p>>5)&63u)<<2);
                rgb[2]=(uint8_t)((p&31u)<<3);
            }else{
                rgb[0]=(uint8_t)(((p>>10)&31u)<<3);rgb[1]=(uint8_t)(((p>>5)&31u)<<3);
                rgb[2]=(uint8_t)((p&31u)<<3);
            }
        }
        fwrite(rgb,1,3,o);
    }
    fclose(o);
    fprintf(stderr,"[harness] shot %s %ux%u\n",path,frame_w,frame_h);
    return 1;
}
/* The game's own box in VRAM: BG3 rows with 40 opaque pixels side by side. */
static int box_in_vram(const uint8_t *ram,const uint8_t *vram){
    const unsigned map=(ram[0xE8]&1u)?0xB800u:0xB000u,scroll=ram[0x40]|(unsigned)ram[0x41]<<8;
    for(unsigned y=0;y<150u;y++)
        for(unsigned x=0,run=0;x<256u;x++){
            const unsigned by=(y+1u+scroll)&255u,cell=map+2u*(by/8u*32u+x/8u);
            const unsigned w=vram[cell]|(unsigned)vram[cell+1u]<<8;
            const unsigned ty=w&0x8000u?7u-by%8u:by%8u,tx=w&0x4000u?x%8u:7u-x%8u;
            const unsigned at=(0x8000u+(w&1023u)*16u+ty*2u)&0xFFFFu;
            if(!w||!((vram[at]|vram[at+1u])>>tx&1u))run=0;
            else if(++run>=40u)return 1;
        }
    return 0;
}
/* Draws the box over a black and over a white field: where both agree it is
 * the box, and there the picture must have that colour. */
static void box_frame(const void *data,unsigned w,unsigned h,size_t pitch){
    const uint8_t *ram=box_mem?box_mem(RETRO_MEMORY_SYSTEM_RAM):NULL,*vram=box_mem?box_mem(RETRO_MEMORY_VIDEO_RAM):NULL;
    if(!ram)return;
    som_tb_update(&box,ram);
    if(!box_checked||!data||!som_tb_open(&box))return;
    static uint8_t field[2][512*448*4];
    const unsigned bytes=pixel_format==RETRO_PIXEL_FORMAT_XRGB8888?4u:2u;
    if(!w||!h||(size_t)w*h*bytes>sizeof(field[0]))return;
    box_open++;
    if(vram&&box_in_vram(ram,vram))box_native++;
    memset(field[0],0,sizeof(field[0]));memset(field[1],0xFF,sizeof(field[1]));
    for(int i=0;i<2;i++)som_tb_draw(&box,box_rom,box_rom_size,field[i],w,h,(size_t)w*bytes,(int)pixel_format);
    unsigned wrong=0,first=0,size=0;
    for(unsigned i=0;i<w*h;i++){
        if(memcmp(field[0]+i*bytes,field[1]+i*bytes,bytes))continue;
        size++;
        if(memcmp(field[0]+i*bytes,(const uint8_t*)data+i/w*pitch+i%w*bytes,bytes)&&!wrong++)first=i;
    }
    if(!size&&box.state!=0x50u)wrong=1;      /* open, but nothing to see (its first picture is a dot) */
    if(wrong){box_wrong++;if(wrong>box_worst){box_worst=wrong;box_worst_x=first%w;box_worst_y=first/w;}}
}
static int box_reads(const char *words){
    for(unsigned w=0;w<2u;w++)for(unsigned n=0;w<2u&&n<SOM_TB_LINES&&box.win[w].open;n++){
        char line[SOM_TB_WIDE+1u];
        for(unsigned i=0;i<SOM_TB_WIDE;i++){
            const uint8_t c=box.win[w].line[n].text[i];
            line[i]=c>=0x81u&&c<=0x9Au?(char)('a'+c-0x81):c>=0x9Bu&&c<=0xB4u?(char)('A'+c-0x9B):
                    c>=0xB5u&&c<=0xBEu?(char)('0'+c-0xB5):c==0x80u?' ':c==0xBFu?'.':c==0xC0u?',':
                    c==0xC2u?'\'':c==0xC8u?'!':c==0xCAu?'?':'_';
        }
        line[SOM_TB_WIDE]=0;
        if(box.win[w].line[n].shown==255u&&strstr(line,words))return 1;
    }
    return 0;
}
static unsigned button_mask(char *list){
    static const char *const names[16]={"B","Y","SELECT","START","UP","DOWN","LEFT","RIGHT",
                                        "A","X","L","R","L2","R2","L3","R3"};
    unsigned mask=0;
    for(char *t=strtok(list,",");t;t=strtok(NULL,",")){
        unsigned i=0;
        while(i<16u&&strcmp(t,names[i]))i++;
        if(i==16u){fprintf(stderr,"[harness] FAIL unknown button %s\n",t);return 0xFFFFFFFFu;}
        mask|=1u<<i;
    }
    return mask;
}
static void *need(void *h,const char *s){
    void *p=dlsym(h,s);
    if(!p){fprintf(stderr,"[harness] FAIL core lacks %s\n",s);exit(2);}
    return p;
}
static void *read_file(const char *path,size_t *size){
    FILE *f=fopen(path,"rb");
    if(!f)return NULL;
    fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
    void *data=n>0?malloc((size_t)n):NULL;
    if(data&&fread(data,1,(size_t)n,f)!=(size_t)n){free(data);data=NULL;}
    fclose(f);
    *size=data?(size_t)n:0;
    return data;
}
static unsigned u16(const uint8_t *p){return (unsigned)(p[0]|p[1]<<8);}
static uint32_t rock_cell[8];        /* cells painted by "rock" */
static unsigned rock_cells;
static uint8_t rock_repl;
static int compare(unsigned long a,const char *op,unsigned long b){
    if(!strcmp(op,"=="))return a==b;
    if(!strcmp(op,"!="))return a!=b;
    if(!strcmp(op,"<"))return a<b;
    if(!strcmp(op,"<="))return a<=b;
    if(!strcmp(op,">"))return a>b;
    if(!strcmp(op,">="))return a>=b;
    return -1;
}

typedef struct {
    const uint8_t *ram;
    unsigned map,base,identity,lowest_hp,corpse,party_down;
} BossWatch;

/* Sample every emulated frame so the death frame is seen before a slot
 * disappears or the game starts the victory event. */
static void training_input(void (*run)(void),BossWatch *watch,unsigned mask,unsigned frames){
    buttons=(uint16_t)mask;
    for(unsigned i=0;i<frames&&watch->lowest_hp;i++){
        run();
        for(unsigned i=0;i<3u;i++)
            if(!u16(watch->ram+0xE182u+0x200u*i))watch->party_down|=1u<<i;
        const uint8_t *boss=watch->ram+watch->base;
        if((u16(watch->ram+0xDC)&0x1FFu)!=watch->map)continue;
        const unsigned hp=u16(boss+0x182);
        if(boss[0x180]==watch->identity){
            if(!hp||(boss[0x191]&0x80u))watch->lowest_hp=0;
            else if(hp<watch->lowest_hp)watch->lowest_hp=hp;
        }else if(boss[0x180]>=0xF9u&&!hp){
            /* The ordinary death handler can replace the object ID with
             * its corpse/drop ID on the same frame as the lethal hit. */
            watch->corpse=boss[0x180];
            watch->lowest_hp=0;
        }
    }
    buttons=0;
}

static unsigned training_driver(const uint8_t *ram){
    const unsigned binding=ram[0xD9]&7u;
    return binding&4u?2u:binding&2u?1u:binding&1u?0u:3u;
}

static int train_boss(const struct retro_game_info *info,const void *start,size_t size,
                      bool (*load)(const struct retro_game_info *),void (*unload)(void),
                      bool (*restore)(const void *,size_t),void (*run)(void),
                      void *(*mem)(unsigned),bool (*command)(const char *)){
    enum { RANGED_SUPPORT=6, SPELL_SUPPORT=7, CLASS_Y_RANGE=8, CLASS_X_RANGE=9,
           STRATEGIES=10, ATTEMPTS_PER_HERO=18, STEPS=350 };
    static const unsigned order[STRATEGIES]={
        CLASS_Y_RANGE,CLASS_X_RANGE,RANGED_SUPPORT,SPELL_SUPPORT,0,1,2,3,4,5
    };
    const unsigned select=1u<<RETRO_DEVICE_ID_JOYPAD_SELECT;
    const unsigned attack=1u<<RETRO_DEVICE_ID_JOYPAD_B;
    const unsigned secondary=1u<<RETRO_DEVICE_ID_JOYPAD_Y;
    const unsigned third=1u<<RETRO_DEVICE_ID_JOYPAD_X;
    const unsigned technique=(1u<<RETRO_DEVICE_ID_JOYPAD_L2)|(1u<<RETRO_DEVICE_ID_JOYPAD_X);
    const unsigned guard=1u<<RETRO_DEVICE_ID_JOYPAD_R2;
    const uint8_t *ram=mem(RETRO_MEMORY_SYSTEM_RAM);
    const unsigned map=u16(ram+0xDC)&0x1FFu;
    int target=-1;
    for(unsigned slot=0;slot<3u;slot++){
        const uint8_t *boss=ram+0xE600u+0x200u*slot;
        if(boss[0]==1&&boss[0x180]<0x80u&&u16(boss+0x182)&&u16(boss+0x184)>=200u){
            if(target<0||u16(boss+0x184)>u16(ram+0xE784u+0x200u*(unsigned)target))
                target=(int)slot;
        }
    }
    if(target<0){
        fputs("[training] No live boss in the starting save.\n",stderr);
        return 2;
    }
    const unsigned boss_base=0xE600u+0x200u*(unsigned)target;
    const unsigned identity=ram[boss_base+0x180],initial_hp=u16(ram+boss_base+0x182);
    int values[3][STRATEGIES]={{0}};
    unsigned trials[3][STRATEGIES]={{0}},winners=0;
    fprintf(stderr,"[training] Boss %#x on map %u, starting HP %u\n",identity,map,initial_hp);

    for(unsigned attempt=0;attempt<3u*ATTEMPTS_PER_HERO;attempt++){
        const unsigned who=attempt%3u;
        if((winners&(1u<<who))&&trials[who][CLASS_Y_RANGE]&&trials[who][CLASS_X_RANGE])continue;
        if(attempt){
            unload(); /* The training runner disables proxy exit autosave. */
            if(!load(info)||!restore(start,size))return 2;
            ram=mem(RETRO_MEMORY_SYSTEM_RAM);
        }
        BossWatch watch={ram,map,boss_base,identity,initial_hp,0,0};
        unsigned strategy=order[0];
        for(unsigned step=1;step<STRATEGIES;step++){
            const unsigned j=order[step];
            if((!trials[who][j]&&trials[who][strategy])||
               (trials[who][j]&&trials[who][strategy]&&values[who][j]>values[who][strategy]))
                strategy=j;
        }
        const unsigned retry=trials[who][strategy]++;
        const int ranged=strategy>=RANGED_SUPPORT;
        if(strategy==RANGED_SUPPORT||strategy==SPELL_SUPPORT){
            char fighter[24];
            const unsigned discipline=strategy==RANGED_SUPPORT?11u:3u;
            if(who)snprintf(fighter,sizeof(fighter),"ally_class_%u_%u",who,discipline);
            else snprintf(fighter,sizeof(fighter),"class_%u",discipline);
            const char *cleric=who==1u?"ally_class_2_4":"ally_class_1_4";
            if(!command||!command(fighter)||!command(cleric))return 2;
            training_input(run,&watch,0,1);  /* grant and equip the class weapons */
        }
        for(unsigned tries=0;tries<4u&&training_driver(ram)!=who;tries++){
            training_input(run,&watch,select,2);
            training_input(run,&watch,0,4);
        }
        if(training_driver(ram)!=who){
            fprintf(stderr,"[training] Cannot select party member %u from this save.\n",who);
            return 2;
        }
        unsigned commanded=0,next_candy=0;
        for(unsigned step=0;step<STEPS&&watch.lowest_hp;step++){
            const uint8_t *boss=ram+boss_base;
            if((u16(ram+0xDC)&0x1FFu)!=map||boss[0x180]!=identity)break;
            const unsigned hp=u16(boss+0x182);
            if(!hp||boss[0]!=1)break;
            if(command&&step>=next_candy){
                unsigned endangered=3u,lowest=36u;
                for(unsigned i=0;i<3u;i++){
                    const uint8_t *ally=ram+0xE000u+0x200u*i;
                    const unsigned hp_now=u16(ally+0x182),max_hp=u16(ally+0x184);
                    const unsigned pct=hp_now&&max_hp?hp_now*100u/max_hp:100u;
                    if(pct<lowest){lowest=pct;endangered=i;}
                }
                if(endangered<3u){
                    const char *candy=endangered==0u?"use_candy":endangered==1u?"use_candy_1":"use_candy_2";
                    next_candy=step+(command(candy)?25u:80u);
                }
            }
            const unsigned driver=training_driver(ram);
            if(driver>=3u)break;
            const uint8_t *hero=ram+0xE000u+0x200u*driver;
            if(!u16(hero+0x182)){
                int alive=0;
                for(unsigned k=0;k<3u;k++)
                    alive|=u16(ram+0xE182u+0x200u*k)!=0;
                if(!alive)break;
                training_input(run,&watch,select,2);
                training_input(run,&watch,0,4);
                continue;
            }
            if(hero[0x60]||hero[0x1C]){
                training_input(run,&watch,0,5);
                continue;
            }
            const int dx=(int)u16(boss+2)-(int)u16(hero+2);
            const int dy=(int)u16(boss+4)-(int)u16(hero+4);
            const unsigned horizontal=abs(dx)>=abs(dy);
            const unsigned facing=horizontal?(dx>=0?2u:0x82u):(dy>=0?1u:0u);
            const unsigned direction=1u<<(horizontal?(dx>=0?RETRO_DEVICE_ID_JOYPAD_RIGHT:RETRO_DEVICE_ID_JOYPAD_LEFT):
                                                         (dy>=0?RETRO_DEVICE_ID_JOYPAD_DOWN:RETRO_DEVICE_ID_JOYPAD_UP));
            const unsigned distance=(unsigned)(abs(dx)+abs(dy));
            const unsigned reach=ranged?95u:(strategy==2u||strategy==4u)?42u:18u;
            if(ranged&&distance<36u){
                const unsigned away=1u<<(horizontal?
                    (dx>=0?RETRO_DEVICE_ID_JOYPAD_LEFT:RETRO_DEVICE_ID_JOYPAD_RIGHT):
                    (dy>=0?RETRO_DEVICE_ID_JOYPAD_UP:RETRO_DEVICE_ID_JOYPAD_DOWN));
                const unsigned x=u16(hero+2),y=u16(hero+4);
                training_input(run,&watch,away,5u);
                if(x!=u16(hero+2)||y!=u16(hero+4))continue;
            }
            if(ranged&&strategy!=SPELL_SUPPORT&&distance<=reach&&abs(horizontal?dy:dx)>12){
                const unsigned strafe=1u<<(horizontal?
                    (dy>=0?RETRO_DEVICE_ID_JOYPAD_DOWN:RETRO_DEVICE_ID_JOYPAD_UP):
                    (dx>=0?RETRO_DEVICE_ID_JOYPAD_RIGHT:RETRO_DEVICE_ID_JOYPAD_LEFT));
                const unsigned x=u16(hero+2),y=u16(hero+4);
                training_input(run,&watch,strafe,4u);
                if(x!=u16(hero+2)||y!=u16(hero+4))continue;
            }
            if(distance>reach||hero[0x10]!=facing){
                training_input(run,&watch,direction,distance>reach?5+retry%4u:1u);
                continue;
            }
            const unsigned phase=commanded++%4u;
            const unsigned move=strategy==CLASS_Y_RANGE?secondary:strategy==CLASS_X_RANGE?third:
                strategy==SPELL_SUPPORT?(hero[0x186]>=3u?secondary:attack):
                strategy==RANGED_SUPPORT||strategy==0u?attack:strategy==1u?secondary:
                strategy==2u?technique:strategy==3u?(phase?attack:guard):
                strategy==4u?(phase?secondary:technique):(phase?attack:technique);
            training_input(run,&watch,move,move==guard?10u:2u);
            training_input(run,&watch,0,5+retry%5u);
        }
        const unsigned best_hp=watch.lowest_hp;
        if(watch.corpse)fprintf(stderr,"[training] Target became corpse %#x on map %u\n",watch.corpse,map);
        unsigned survivors=0,knockouts=0;
        for(unsigned i=0;i<3u;i++){
            survivors+=u16(ram+0xE182u+0x200u*i)!=0;
            knockouts+=(watch.party_down&(1u<<i))!=0;
        }
        const int won=!best_hp&&commanded&&survivors==3u;
        if(won)winners|=1u<<who;
        const int score=(int)(initial_hp-best_hp)+(int)survivors*40-(int)knockouts*20;
        values[who][strategy]=(values[who][strategy]*(int)retry+score)/(int)(retry+1u);
        fprintf(stderr,"[training] Attempt %u hero %u strategy %u boss HP %u/%u, %u inputs, %u/3 alive, %u KO%s\n",
                attempt+1u,who,strategy,best_hp,initial_hp,commanded,
                survivors,knockouts,won?" WON":"");
        if(winners==7u&&trials[0][CLASS_X_RANGE]&&trials[1][CLASS_X_RANGE]&&
           trials[2][CLASS_X_RANGE])return 0;
    }
    fprintf(stderr,"[training] Win mask %#x after the attempt limit\n",winners);
    return 1;
}

static uint32_t som_roll(uint32_t x){x^=x<<13;x^=x>>17;return x^x<<5;}
/* What the process holds, in KiB (Linux; 0 elsewhere). */
static unsigned long resident_kib(void){
    unsigned long kib=0;char row[128];FILE *f=fopen("/proc/self/status","r");
    if(!f)return 0;
    while(fgets(row,sizeof(row),f))if(sscanf(row,"VmRSS: %lu",&kib)==1)break;
    fclose(f);return kib;
}
static double elapsed_ms(struct timespec begin,struct timespec end){
    return (end.tv_sec-begin.tv_sec)*1e3+(end.tv_nsec-begin.tv_nsec)/1e6;
}
static int compare_ms(const void *a,const void *b){
    const double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
static uint32_t frame_hash(void){
    uint32_t hash=2166136261u;
    const size_t width=(size_t)frame_w*(pixel_format==RETRO_PIXEL_FORMAT_XRGB8888?4u:2u);
    for(unsigned y=0;y<frame_h;y++){
        const uint8_t *row=(const uint8_t*)frame_copy+(size_t)y*frame_pitch;
        for(size_t x=0;x<width;x++)hash=(hash^row[x])*16777619u;
    }
    return hash;
}

/* SOM_HARNESS_REALTIME=1: sixty frames a second, for two games that talk (online_pair.py);
 * a larger number: that many (a slow host). */
static void (*core_run)(void);
static void run_realtime(void){
    static struct timespec next;struct timespec now;
    core_run();
    clock_gettime(CLOCK_MONOTONIC,&now);
    if(!next.tv_sec||now.tv_sec-next.tv_sec>1)next=now;
    static long step;if(!step){const char *e=getenv("SOM_HARNESS_REALTIME");const long v=e?atol(e):1;step=v>1&&v<=60?1000000000/v:16666667;}
    next.tv_nsec+=step;if(next.tv_nsec>=1000000000){next.tv_nsec-=1000000000;next.tv_sec++;}
    clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&next,NULL);
}
int main(int argc,char **argv){
    if(argc!=6){
        fputs("[harness] usage: som-harness CORE.so ROM START|- SCRIPT OUTDIR\n",stderr);
        return 2;
    }
    training=!strcmp(argv[4],"--train-boss");
    if(training&&setenv("FLXTR_SOM_AUTO_STATE","0",1))return 2;
    outdir=argv[5];
    void *h=dlopen(argv[1],RTLD_NOW);
    if(!h){fprintf(stderr,"[harness] FAIL dlopen: %s\n",dlerror());return 2;}
    void(*set_env)(retro_environment_t)=need(h,"retro_set_environment");
    void(*set_video)(retro_video_refresh_t)=need(h,"retro_set_video_refresh");
    void(*set_audio)(retro_audio_sample_t)=need(h,"retro_set_audio_sample");
    void(*set_batch)(retro_audio_sample_batch_t)=need(h,"retro_set_audio_sample_batch");
    void(*set_poll)(retro_input_poll_t)=need(h,"retro_set_input_poll");
    void(*set_input)(retro_input_state_t)=need(h,"retro_set_input_state");
    void(*init)(void)=need(h,"retro_init");
    bool(*load_game)(const struct retro_game_info*)=need(h,"retro_load_game");
    void(*unload_game)(void)=need(h,"retro_unload_game");
    void(*reset)(void)=need(h,"retro_reset");
    core_run=need(h,"retro_run");
    void(*run)(void)=getenv("SOM_HARNESS_REALTIME")?run_realtime:core_run;
    void(*av_info)(struct retro_system_av_info*)=need(h,"retro_get_system_av_info");
    bool(*serialize)(void*,size_t)=need(h,"retro_serialize");
    bool(*unserialize)(const void*,size_t)=need(h,"retro_unserialize");
    size_t(*serialize_size)(void)=need(h,"retro_serialize_size");
    void*(*mem)(unsigned)=need(h,"retro_get_memory_data");
    size_t(*mem_size)(unsigned)=need(h,"retro_get_memory_size");
    bool(*command)(const char*)=(bool(*)(const char*))dlsym(h,"flxtr_som_ai_command");
    set_env(env);init();
    set_video(video);set_audio(audio);set_batch(audio_batch);set_poll(poll);set_input(input);
    size_t rom_size=0;
    void *rom=read_file(argv[2],&rom_size);
    if(!rom){fprintf(stderr,"[harness] FAIL cannot read ROM %s\n",argv[2]);return 2;}
    box_rom=(const uint8_t*)rom+(rom_size%0x8000u==512u?512u:0u);box_rom_size=rom_size-(rom_size%0x8000u==512u?512u:0u);
    box_mem=mem;
    struct retro_game_info info={argv[2],rom,rom_size,NULL};
    if(!load_game(&info)){fputs("[harness] FAIL retro_load_game refused the ROM\n",stderr);return 2;}
    if(strcmp(argv[3],"-")){
        size_t n=0;void *start=read_file(argv[3],&n);
        if(!start){fprintf(stderr,"[harness] FAIL cannot read %s\n",argv[3]);return 2;}
        if(strstr(argv[3],".srm")){
            if(training){free(start);return 2;}
            const size_t cap=mem_size(RETRO_MEMORY_SAVE_RAM);
            if(!cap||!mem(RETRO_MEMORY_SAVE_RAM)){fputs("[harness] FAIL no SRAM\n",stderr);return 2;}
            memcpy(mem(RETRO_MEMORY_SAVE_RAM),start,n<cap?n:cap);
            fprintf(stderr,"[harness] SRAM %zu bytes\n",n);
        }else if(!unserialize(start,n)){
            fprintf(stderr,"[harness] FAIL state of %zu bytes refused (core wants %zu)\n",
                    n,serialize_size());
            return 2;
        }else fprintf(stderr,"[harness] state %zu bytes loaded\n",n);
        if(training){
            const int code=train_boss(&info,start,n,load_game,unload_game,unserialize,run,mem,command);
            free(start);
            return code;
        }
        free(start);
    }
    if(training)return 2;
    FILE *script=fopen(argv[4],"r");
    if(!script){fprintf(stderr,"[harness] FAIL cannot read script %s\n",argv[4]);return 2;}
    char line[256];unsigned long line_no=0;int failures=0,mark_x=0,mark_y=0;
    unsigned long turns=0,turn=0,turn_line=0,rss_start=0,turn_frame=0;long turn_at=0;
    while(fgets(line,sizeof(line),script)){
        line_no++;
        line[strcspn(line,"\r\n")]=0;
        if(!line[0]||line[0]=='#')continue;
        for(char *at;turn&&(at=strstr(line,"$N"))!=NULL&&strlen(line)+20u<sizeof(line);){
            char number[24];const int w=snprintf(number,sizeof(number),"%lu",turn);
            memmove(at+w,at+2,strlen(at+2)+1u);memcpy(at,number,(size_t)w);}
        uint8_t *ram=(uint8_t*)mem(RETRO_MEMORY_SYSTEM_RAM);
        char a[64]={0},b[200]={0},op[4]={0};unsigned long k=0,v=0,addr=0;
        if(sscanf(line,"frames %lu",&k)==1){for(unsigned long i=0;i<k;i++){run();frame++;}}
        else if((sscanf(line,"bench %lu",&k)==1||sscanf(line,"prof %lu",&k)==1)&&k){
            const int prof=line[0]=='p';
            /* bench|prof N [BTN[,BTN]]: held; BTN* taps it, 6 frames of 12; "walk" goes round in a square */
            a[0]=0;(void)sscanf(line,"%*s %*u %63s",a);const int walk=!strcmp(a,"walk"),tap=strchr(a,'*')!=NULL;
            if(tap)*strchr(a,'*')=0;
            const unsigned held=a[0]&&!walk?button_mask(a):0u;if(held==0xFFFFFFFFu)return 2;
            char side[4][8]={"UP","RIGHT","DOWN","LEFT"};unsigned sides[4];for(unsigned i=0;i<4u;i++)sides[i]=button_mask(side[i]);
            if(k>SIZE_MAX/sizeof(double))return 2;
            double *samples=malloc(k*sizeof(*samples));
            if(!samples)return 2;
            double *cpu=malloc(k*sizeof(*cpu));struct timespec cb,ce;if(!cpu)return 2;     /* our own time: the rest of a slow frame belonged to other programs */
            struct timespec begin,end;
            struct retro_system_av_info av={0};
            av_info(&av);
            const double deadline=av.timing.fps>0 ? 1000.0/av.timing.fps : 0;
            double total=0;
            unsigned long misses=0;
            if(prof)prof_run(1);
            clock_gettime(CLOCK_THREAD_CPUTIME_ID,&cb);
            clock_gettime(CLOCK_MONOTONIC,&begin);
            for(unsigned long i=0;i<k;i++){
                buttons=(uint16_t)(walk?sides[i/20u%4u]:tap&&i%12u>=6u?0u:held);
                run();frame++;
                clock_gettime(CLOCK_MONOTONIC,&end);
                samples[i]=elapsed_ms(begin,end);
                clock_gettime(CLOCK_THREAD_CPUTIME_ID,&ce);cpu[i]=elapsed_ms(cb,ce);cb=ce;
                total+=samples[i];
                if(deadline>0&&samples[i]>deadline)misses++;
                begin=end;
            }
            buttons=0;
            if(prof){prof_run(0);prof_report(k);}
            const double mean=total/k;
            double variance=0;
            for(unsigned long i=0;i<k;i++){
                const double delta=samples[i]-mean;
                variance+=delta*delta;
            }
            {char line[200];unsigned len=0;                    /* which frames were the slow ones: wall/own */
             for(unsigned long i=0,shown=0;i<k&&shown<10u;i++)if(samples[i]>1.6*mean){shown++;len+=(unsigned)snprintf(line+len,sizeof(line)-len," %lu:%.0f/%.0f",i,samples[i],cpu[i]);}
             if(len)fprintf(stderr,"[harness] slow frames (wall/own ms)%s\n",line);}
            qsort(samples,k,sizeof(*samples),compare_ms);qsort(cpu,k,sizeof(*cpu),compare_ms);
            fprintf(stderr,"[harness] bench %lu frames %.1f ms: %.3f ms/frame (%.1f fps)\n",
                    k,total,total/k,1000.0*k/total);
            fprintf(stderr,"[harness] frame time ms p50=%.3f p95=%.3f p99=%.3f max=%.3f\n",
                    samples[(k-1)/2],samples[k-1-k/20],samples[k-1-k/100],samples[k-1]);
            {double sum=0;for(unsigned long i=0;i<k;i++)sum+=cpu[i];
             fprintf(stderr,"[harness] own time ms mean=%.3f p50=%.3f p95=%.3f p99=%.3f max=%.3f\n",sum/k,cpu[k/2],cpu[k*95/100],cpu[k*99/100],cpu[k-1]);free(cpu);}
            fprintf(stderr,"[harness] deadline ms=%.3f misses=%lu variance_ms2=%.6f\n",
                    deadline,misses,variance/k);
            free(samples);
        }
        else if(!strncmp(line,"watch ",6)&&sscanf(line,"watch %63s",a)==1){memset(&watch,0,sizeof(watch));snprintf(watch.name,sizeof(watch.name),"%s",a);watch.on=1;}
        else if(!strncmp(line,"watch-end",9)){long most=-1;(void)sscanf(line+9,"%ld",&most);if(!watch_end(most))failures++;}
        else if(sscanf(line,"trace %lu",&k)==1){
            for(unsigned long i=0;i<k;i++){
                run();frame++;
                fprintf(stderr,"[harness] trace %lu %ux%u %08x\n",frame,frame_w,frame_h,(unsigned)frame_hash());
            }
        }
        else if(sscanf(line,"hold %63s %lu",a,&k)==2){
            const unsigned m=button_mask(a);
            if(m==0xFFFFFFFFu)return 2;
            buttons=(uint16_t)m;
            for(unsigned long i=0;i<k;i++){run();frame++;}
            buttons=0;
        }else if(sscanf(line,"hold2 %63s %lu",a,&k)==2){
            const unsigned m=button_mask(a);
            if(m==0xFFFFFFFFu)return 2;
            buttons2=(uint16_t)m;
            for(unsigned long i=0;i<k;i++){run();frame++;}
            buttons2=0;
        }else if(sscanf(line,"holdboth %63s %63s %lu",a,b,&k)==3){
            const unsigned m1=strcmp(a,"-")?button_mask(a):0u,m2=strcmp(b,"-")?button_mask(b):0u;
            if(m1==0xFFFFFFFFu||m2==0xFFFFFFFFu)return 2;
            buttons=(uint16_t)m1;buttons2=(uint16_t)m2;
            for(unsigned long i=0;i<k;i++){run();frame++;}
            buttons=buttons2=0;
        }else if(sscanf(line,"stick %63s %lu",a,&k)==2||sscanf(line,"stick2 %63s %lu",a,&k)==2){
            const unsigned port=!strncmp(line,"stick2",6);
            int16_t x=0,y=0;
            if(!strcmp(a,"UP"))y=-32767;else if(!strcmp(a,"DOWN"))y=32767;
            else if(!strcmp(a,"LEFT"))x=-32767;else if(!strcmp(a,"RIGHT"))x=32767;
            else{fprintf(stderr,"[harness] FAIL stick direction %s\n",a);return 2;}
            stick_axis[port][0]=x;stick_axis[port][1]=y;
            for(unsigned long i=0;i<k;i++){run();frame++;}
            stick_axis[port][0]=stick_axis[port][1]=0;
        }else if(sscanf(line,"touch %63s %63s %lu",a,b,&k)==3){
            touch_x=(int16_t)((atoi(a)*2+1)*0x7FFF/256-0x7FFF);touch_y=(int16_t)((atoi(b)*2+1)*0x7FFF/224-0x7FFF);touch_down=1;
            for(unsigned long i=0;i<k;i++){run();frame++;}
            touch_down=0;
        }else if(!strncmp(line,"cmd ",4)){
            if(!command){fputs("[harness] FAIL core is not the AI proxy\n",stderr);return 2;}
            fprintf(stderr,"[harness] cmd %s -> %d\n",line+4,command(line+4));
        }else if(sscanf(line,"shot %199s",b)==1){if(!shot(b))failures++;}
        else if(sscanf(line,"snapshot %199s",b)==1){
            const size_t z=serialize_size();void *buf=calloc(1,z?z:1);
            const int ok=z&&serialize(buf,z);
            FILE *o=ok?fopen(b,"wb"):NULL;
            const int wrote=o&&fwrite(buf,1,z,o)==z;
            if(o)fclose(o);
            fprintf(stderr,"[harness] snapshot %s %zu bytes serialize %d\n",b,z,ok);
            if(!ok||!wrote)failures++;
            free(buf);
        }else if(sscanf(line,"save %199s",b)==1){
            const size_t z=serialize_size();void *buf=calloc(1,z?z:1);
            const int ok=z&&serialize(buf,z);
            FILE *o=ok?fopen(b,"wb"):NULL;
            if(o){fwrite(buf,1,z,o);fclose(o);}
            const int back=ok&&unserialize(buf,z);
            fprintf(stderr,"[harness] save %s %zu bytes serialize %d reload %d\n",b,z,ok,back);
            if(!ok||!back||!o)failures++;
            free(buf);
        }else if(!strcmp(line,"no-save")){
            const size_t z=serialize_size();void *buf=calloc(1,z?z:1);
            const int ok=buf&&z&&serialize(buf,z);
            fprintf(stderr,"[harness] %s save state %s\n",ok?"FAIL":"ok",ok?"written":"refused");
            if(ok)failures++;
            free(buf);
        }else if(sscanf(line,"load %199s",b)==1){
            FILE *in=fopen(b,"rb");
            long z=-1;void *buf=NULL;
            if(in&&!fseek(in,0,SEEK_END)&&(z=ftell(in))>0&&!fseek(in,0,SEEK_SET)&&(buf=malloc((size_t)z))&&
               fread(buf,1,(size_t)z,in)!=(size_t)z)z=-1;
            if(in)fclose(in);
            const int ok=z>0&&buf&&unserialize(buf,(size_t)z);
            fprintf(stderr,"[harness] load %s %ld bytes %s\n",b,z,ok?"ok":"FAILED");
            if(!ok)failures++;
            free(buf);
        }else if(sscanf(line,"damage %199s %lu",b,&k)==2&&k){
            size_t z=0;uint8_t *good=read_file(b,&z);size_t from=0;unsigned long took=0,again=0;
            for(size_t i=0;good&&i+8u<z;i++)if(!memcmp(good+i,"SOMSTAT2",8)){from=i;break;}
            uint32_t roll=2463534242u;
            for(unsigned long i=0;good&&from&&i<k;i++){
                const size_t room=z-from,near=i%4u==3u&&room>256u?256u:room;size_t len=z;
                roll=som_roll(roll);
                if(i%4u==0u)len=from+roll%room;
                uint8_t *bad=malloc(len);if(!bad)break;                  /* exactly its length: a read past it shows under ASAN */
                memcpy(bad,good,len);
                if(i%4u)for(unsigned n=1u+roll%(i%4u==1u?4u:400u);n;n--){roll=som_roll(roll);bad[from+roll%near]^=(uint8_t)(1u+(roll>>24)%255u);}
                if(bad&&unserialize(bad,len))took++;
                free(bad);run();run();frame+=2;
                if(unserialize(good,z))again++;
                run();frame++;
            }
            fprintf(stderr,"[harness] damage %s: %lu tried, %lu loaded, the good one %lu times\n",b,k,took,again);
            if(!good||!from||again!=k)failures++;
            free(good);
        }else if(sscanf(line,"audio %199s",b)==1){
            char path[512];snprintf(path,sizeof(path),"%s/%s.raw",outdir,b);
            if(audio_out)fclose(audio_out);
            audio_out=fopen(path,"wb");audio_frames=0;
            fprintf(stderr,"[harness] audio recording to %s\n",path);
        }else if(sscanf(line,"dump %199s",b)==1){
            const unsigned ids[3]={RETRO_MEMORY_SYSTEM_RAM,RETRO_MEMORY_SAVE_RAM,RETRO_MEMORY_VIDEO_RAM};
            const char *ext[3]={"wram","sram","vram"};
            for(unsigned i=0;i<3u;i++){
                if(!mem_size(ids[i]))continue;
                char path[512];snprintf(path,sizeof(path),"%s/%s.%s",outdir,b,ext[i]);
                FILE *o=fopen(path,"wb");
                if(o&&mem(ids[i]))fwrite(mem(ids[i]),1,mem_size(ids[i]),o);
                if(o)fclose(o);
                fprintf(stderr,"[harness] dump %s %zu bytes\n",path,mem_size(ids[i]));
            }
        }else if(!strcmp(line,"unload")){unload_game();fputs("[harness] unloaded\n",stderr);break;}
        else if(!strcmp(line,"reset")){reset();fputs("[harness] reset\n",stderr);}
        else if(!strcmp(line,"mark")){mark_x=(int)u16(ram+0xE002);mark_y=(int)u16(ram+0xE004);}
        else if(sscanf(line,"walkto %li %li %lu",(long*)&v,(long*)&addr,&k)==3){
            /* walkto X Y MAX: hold the pad toward hero 0's pixel (X, Y) until it
             * is within 2 px on both axes (closed loop, plain d-pad input; the
             * route's corners are the scenario's job). Fails after MAX frames
             * or when the map changes or an event takes control first. */
            const long tx=(long)v,ty=(long)addr;
            const unsigned map0=u16(ram+0xDC);
            unsigned long n=0;int ok=0;
            for(;n<=k;n++){
                const long dx=tx-(long)u16(ram+0xE002),dy=ty-(long)u16(ram+0xE004);
                if(labs(dx)<=2&&labs(dy)<=2){ok=1;break;}
                if(n==k||u16(ram+0xDC)!=map0||ram[0xD0]!=0u)break;
                buttons=(uint16_t)((dx>2?1u<<7:dx<-2?1u<<6:0u)|(dy>2?1u<<5:dy<-2?1u<<4:0u));
                run();frame++;
            }
            buttons=0;
            fprintf(stderr,"[harness] %s line %lu: walkto %ld,%ld after %lu frames (hero %u,%u map %u)\n",
                    ok?"ok":"FAIL",line_no,tx,ty,n,u16(ram+0xE002),u16(ram+0xE004),u16(ram+0xDC));
            failures+=!ok;
        }
        else if(sscanf(line,"talkto %lu %lu",&v,&k)==2&&v>=3u&&v<16u){
            /* talkto SLOT MAX: walk after the person in object slot SLOT, who
             * may walk too, face them and press B until the talk begins. */
            unsigned long n=0;const uint8_t *o=ram+0xE000u+0x200u*v;
            for(;n<k&&!ram[0xD0]&&o[0]==1u;n++){
                const long dx=(long)u16(o+2)-(long)u16(ram+0xE002),dy=(long)u16(o+4)-(long)u16(ram+0xE004);
                const int beside=labs(dx)>=labs(dy);
                const uint16_t way=beside?(dx>0?1u<<7:1u<<6):(dy>0?1u<<5:1u<<4);
                const int near=beside?labs(dx)<=22&&labs(dy)<=6:labs(dy)<=22&&labs(dx)<=6;
                /* first in line with them, then along that line */
                const uint16_t line_up=beside?(labs(dy)>4?(dy>0?1u<<5:1u<<4):0u):(labs(dx)>4?(dx>0?1u<<7:1u<<6):0u);
                buttons=near?(n%30u<2u?way:n%30u>=6u&&n%30u<8u?1u:0u):(uint16_t)(way|line_up);
                run();frame++;
            }
            buttons=0;const int ok=ram[0xD0]!=0u;
            fprintf(stderr,"[harness] %s line %lu: talkto slot %lu after %lu frames\n",ok?"ok":"FAIL",line_no,v,n);
            failures+=!ok;
        }
        else if(sscanf(line,"poke %lx %li",&addr,(long*)&v)==2){
            if(addr>=0x20000u||v>0xFFu){
                fprintf(stderr,"[harness] FAIL line %lu: bad poke\n",line_no);return 2;
            }
            ram[addr]=(uint8_t)v;
            fprintf(stderr,"[harness] poke 7E:%04lX = %02lX\n",addr,v);
        }
        else if(sscanf(line,"rock %li %lu",(long*)&v,&k)>=1&&v<=0xFFu){
            const unsigned long who=sscanf(line,"rock %li %lu",(long*)&v,&k)==2&&k<3u?k:0u;
            const uint8_t *h=ram+0xE000u+0x200u*who;
            /* hero 0's tile kinds under a fist jab's weapon box to the
             * right (12-16 px ahead, 15 up, +-8 probe corners) get ground
             * code V and a replacement tile id not used near the hero */
            const unsigned hx=u16(h+2),hy=u16(h+4);
            const unsigned layer=(h[0x0B]&0x80u)?1u:0u;
            const uint32_t tiles=0x10000u+layer*0x4000u,attrs=0x1B800u+layer*0x400u;
            uint8_t near[256]={0};
            for(int dy=-6;dy<=6;dy++)for(int dx=-6;dx<=6;dx++){
                const int tx=(int)(hx>>4)+dx,ty=(int)(hy>>4)+dy;
                if(tx>=0&&tx<128&&ty>=0&&ty<128)near[ram[tiles+(unsigned)ty*128u+(unsigned)tx]]=1;
            }
            unsigned repl=1;while(repl<256u&&near[repl])repl++;
            rock_cells=0;rock_repl=(uint8_t)repl;
            for(int bx=12;bx<=16;bx+=4)for(int cx=-8;cx<=8;cx+=16)for(int cy=-8;cy<=8;cy+=16){
                const uint32_t cell=tiles+((hy-15u+(unsigned)cy)>>4)*128u+((hx+(unsigned)(bx+cx))>>4);
                int seen=0;for(unsigned i=0;i<rock_cells;i++)seen|=rock_cell[i]==cell;
                if(seen||rock_cells>=8u)continue;
                rock_cell[rock_cells++]=cell;
                if(rock_cells==1u&&repl<256u){   /* the replacement walks like this floor */
                    ram[attrs+repl*4u]=ram[attrs+ram[cell]*4u];ram[attrs+repl*4u+1u]=ram[attrs+ram[cell]*4u+1u];
                    ram[attrs+repl*4u+2u]=0;ram[attrs+repl*4u+3u]=0;
                }
                ram[attrs+ram[cell]*4u+2u]=(uint8_t)v;ram[attrs+ram[cell]*4u+3u]=rock_repl;
            }
            fprintf(stderr,"[harness] rock code %02lX ahead of hero %lu (weapon type %u) on %u cells, replacement %02X\n",
                    v,who,h[0x68],rock_cells,repl);
        }else if(sscanf(line,"expect-rock %199s",b)==1){
            unsigned cut=0;
            for(unsigned i=0;i<rock_cells;i++)cut+=ram[rock_cell[i]]==rock_repl;
            const int want_cut=!strcmp(b,"cut"),ok=rock_cells&&(want_cut?cut>0u:cut==0u);
            fprintf(stderr,"[harness] %s line %lu: rock %s (%u of %u cells replaced)\n",
                    ok?"ok":"FAIL",line_no,cut?"cut":"intact",cut,rock_cells);
            failures+=!ok;
        }
        else if(sscanf(line,"expect-moved %lu %lu",&k,&v)==2){
            const unsigned long moved=(unsigned long)(abs((int)u16(ram+0xE002)-mark_x)+
                                                      abs((int)u16(ram+0xE004)-mark_y));
            const int ok=moved>=k&&moved<=v;
            fprintf(stderr,"[harness] %s line %lu: hero moved %lu px (want %lu..%lu)\n",
                    ok?"ok":"FAIL",line_no,moved,k,v);
            failures+=!ok;
        }else if(sscanf(line,"expect-box %lu %lu",&v,&k)==2){
            char tap[64]="";
            const uint16_t press=sscanf(line,"expect-box %lu %lu %63s",&v,&k,tap)==3?(uint16_t)button_mask(tap):0;
            box_open=box_wrong=box_native=0;box_worst=0;box_checked=1;
            for(unsigned long i=0;i<k;i++){buttons=i%30u<2u?press:0;run();frame++;}
            buttons=0;box_checked=0;
            const int ok=box_open>=v&&!box_wrong&&!box_native;
            fprintf(stderr,"[harness] %s line %lu: text box open in %lu of %lu pictures (want %lu), wrong in %lu, the game's own in %lu",
                    ok?"ok":"FAIL",line_no,box_open,k,v,box_wrong,box_native);
            if(box_wrong)fprintf(stderr," (worst: %u pixels, first at %u,%u)",box_worst,box_worst_x,box_worst_y);
            fprintf(stderr," %ux%u\n",frame_w,frame_h);
            failures+=!ok;
        }else if(sscanf(line,"expect-text %lu %63[^\n]",&k,a)==2||sscanf(line,"page-text %lu %63[^\n]",&k,a)==2){
            unsigned long i=0;char tap[]="B";
            const uint16_t press=line[0]=='p'?(uint16_t)button_mask(tap):0;
            while(!box_reads(a)&&i<k){buttons=i%30u<2u?press:0;run();frame++;i++;}
            buttons=0;
            const int ok=box_reads(a);
            fprintf(stderr,"[harness] %s line %lu: text box reads \"%s\" after %lu frames\n",ok?"ok":"FAIL",line_no,a,i);
            failures+=!ok;
        }else if(!strncmp(line,"until",5)){
            /* until <u8|u16> <addr> <op> <value> <max frames> [BUTTON]
             * until_field <max frames> [BUTTON]   (player in control: E4 1, E6 0F, D0 0, FF 0)
             * Runs frames until the condition holds; with BUTTON, taps it (2 of
             * every 30 frames) to page text. Fails at the limit. */
            char btn[64]="";unsigned long most=0;int field=0;
            if(sscanf(line,"until_field %lu %63s",&most,btn)>=1)field=1;
            else if(sscanf(line,"until %3s %lx %3s %li %lu %63s",a,&addr,op,(long*)&v,&most,btn)<5||
                    (strcmp(a,"u8")&&strcmp(a,"u16"))||addr+1u>=0x20000u){
                fprintf(stderr,"[harness] FAIL line %lu: bad until\n",line_no);return 2;
            }
            const unsigned m=btn[0]?button_mask(btn):0u;
            if(m==0xFFFFFFFFu)return 2;
            unsigned long n=0;int ok=0;
            for(;n<=most;n++){
                if(field)ok=ram[0xE4]==1u&&ram[0xE6]==0x0Fu&&ram[0xD0]==0u&&ram[0xFF]==0u;
                else{const unsigned long got=!strcmp(a,"u16")?u16(ram+addr):ram[addr];ok=compare(got,op,v)==1;}
                if(ok||n==most)break;
                buttons=(uint16_t)(m&&n%30u<2u?m:0u);
                run();frame++;
            }
            buttons=0;
            fprintf(stderr,"[harness] %s line %lu: until %s after %lu frames\n",ok?"ok":"FAIL",line_no,field?"field":"condition",n);
            failures+=!ok;
        }else if(sscanf(line,"expect %3s %lx %3s %li",a,&addr,op,(long*)&v)==4){
            const int wide=!strcmp(a,"u16");
            if((strcmp(a,"u8")&&!wide)||addr+1u>=0x20000u){
                fprintf(stderr,"[harness] FAIL line %lu: bad expect\n",line_no);return 2;
            }
            const unsigned long got=wide?u16(ram+addr):ram[addr];
            const int ok=compare(got,op,v);
            if(ok<0){fprintf(stderr,"[harness] FAIL line %lu: bad operator %s\n",line_no,op);return 2;}
            fprintf(stderr,"[harness] %s line %lu: %s 7E:%04lX = %lu, want %s %lu\n",
                    ok?"ok":"FAIL",line_no,a,addr,got,op,v);
            failures+=!ok;
        }else if(!strcmp(line,"peek")){
            fprintf(stderr,"[harness] f%lu hero %u,%u face %02x pose %02x/%02x status %04x "
                    "hp %u gauge %u weapon %u map %u mode %u/%02x event %02x hits %02x/%02x/%02x\n",
                    frame,u16(ram+0xE002),u16(ram+0xE004),ram[0xE010],ram[0xE01C],ram[0xE011],
                    u16(ram+0xE190),u16(ram+0xE182),ram[0xE1ED],ram[0xE1E4],u16(ram+0xDC),
                    ram[0xE4],ram[0xE6],ram[0xD0],ram[0xE05A],ram[0xE25A],ram[0xE45A]);
            for(unsigned s=0;s<3u;s++){
                const uint8_t *o=ram+0xE600u+0x200u*s;
                fprintf(stderr,"[harness]   monster %u active %u id %02x at %u,%u hp %u pending %u last %02x mask %02x\n",
                        s,o[0],o[0x180],u16(o+2),u16(o+4),u16(o+0x182),o[0x1F1],o[0x1F0],o[0x59]);
            }
        }else if(!strcmp(line,"oam")){
            for(unsigned i=0;i<128u;i++){
                const uint8_t *e=ram+0x0800u+4u*i;
                const unsigned hb=(ram[0x0A00u+i/4u]>>(2u*(i%4u)))&3u;
                if(e[1]>=176u&&e[1]<0xE0u)
                    fprintf(stderr,"[harness] oam %u x %u y %u tile %03x attr %02x large %u\n",
                            i,e[0]|((hb&1u)<<8),e[1],e[2]|((e[3]&1u)<<8),e[3],hb>>1);
            }
        }else if(sscanf(line,"hero %lu %63s %199s",&k,a,b)==3&&k>=1u&&k<3u){
            /* hero K dx dy: put party member K at the boy's position + (dx, dy) */
            uint8_t *o=ram+0xE000u+0x200u*k;
            const int x=(int)u16(ram+0xE002)+atoi(a),y=(int)u16(ram+0xE004)+atoi(b);
            o[2]=(uint8_t)x;o[3]=(uint8_t)(x>>8);o[4]=(uint8_t)y;o[5]=(uint8_t)(y>>8);
            fprintf(stderr,"[harness] hero %lu placed at %d,%d\n",k,x,y);
        }else if(sscanf(line,"monster %lu %63s %199s",&k,a,b)==3&&k<3u){
            uint8_t *o=ram+0xE600u+0x200u*k;
            const int x=(int)u16(ram+0xE002)+atoi(a),y=(int)u16(ram+0xE004)+atoi(b);
            o[2]=(uint8_t)x;o[3]=(uint8_t)(x>>8);o[4]=(uint8_t)y;o[5]=(uint8_t)(y>>8);
            fprintf(stderr,"[harness] monster %lu placed at %d,%d (active %u id %02x)\n",
                    k,x,y,o[0],o[0x180]);
        }else if(sscanf(line,"repeat %lu",&k)==1&&k&&!turn){
            turns=k;turn=1;turn_at=ftell(script);turn_line=line_no;turn_frame=frame;rss_start=resident_kib();
        }else if(!strcmp(line,"end")&&turn){
            fprintf(stderr,"[harness] turn %lu of %lu done: %lu frames, %lu KiB, %d failure(s)\n",turn,turns,frame-turn_frame,resident_kib(),failures);
            if(turn==1u)rss_start=resident_kib();             /* the first turn fills caches; growth counts from there */
            turn_frame=frame;
            if(turn<turns&&!failures){turn++;fseek(script,turn_at,SEEK_SET);line_no=turn_line;}
            else{turn=0;fprintf(stderr,"[harness] memory %lu KiB at start, %lu KiB at end\n",rss_start,resident_kib());}
        }else{fprintf(stderr,"[harness] FAIL line %lu: unknown command: %s\n",line_no,line);return 2;}
    }
    fclose(script);
    if(audio_out){fclose(audio_out);fprintf(stderr,"[harness] audio %lu frames\n",audio_frames);}
    fprintf(stderr,"[harness] done at frame %lu, %d failure(s)\n",frame,failures);
    return failures?1:0;
}
