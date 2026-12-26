/* Playing together, part of som_ai_proxy.c. The host plays as always; its
 * finished picture and sound go to the guest, the guest's pad comes back as
 * pad 2 (som_net_pad.h). The guest's own game stands still meanwhile, its
 * save is not touched. Two copies of the game side by side were tried on
 * paper first: classes, camera, light and panels are not in a save state, so
 * they would drift apart; the picture cannot. */
static SomNetPad net_pad;static SomAudioOut audio_out;static uint64_t som_now_ms(void);static uint64_t som_prof_now(void);
static retro_input_state_t frontend_real;
static SonLink online={FLXTR_INVALID_SOCKET,FLXTR_INVALID_SOCKET,0,0,0,0,0,0,0,"","",NULL,NULL,0,0,0,0,0,0,0,0};
static SonMenu online_menu;static int online_ready;
static SonPicture *online_picture;static uint8_t *online_bytes;
static retro_video_refresh_t online_video;
static retro_audio_sample_batch_t online_audio;
static SonSound online_sound;
static int16_t online_heard[16384];static size_t online_heard_n;static int online_flowing;
static unsigned long online_frames,online_shown,online_pictures,online_skipped,online_since;
static uint64_t online_us,online_size;static unsigned online_leave,online_on;static uint16_t online_pad;
#if defined(__arm__)
#define SOM_ONLINE_EVERY 2u                 /* one core: every second picture */
#else
#define SOM_ONLINE_EVERY 1u
#endif
static int som_online_busy(void){return online.stage!=SON_OFF&&online.stage!=SON_FAILED;}
static int som_online_guest(void){return online.stage==SON_ON&&!online.host;}
static void som_online_file(int save){
    char path[1024];if(!som_data_path("som_online.txt",path,sizeof(path)))return;
    if(save){
        char a[24],s[24];son_menu_plain(online_menu.address,a,sizeof(a));son_menu_plain(online_menu.server,s,sizeof(s));
        FILE *f=fopen(path,"w");if(f){fprintf(f,"address=%s\nserver=%s\n",a,s);fclose(f);}
        return;
    }
    char text[256];FILE *f=fopen(path,"r");if(!f)return;
    const size_t n=fread(text,1,sizeof(text)-1u,f);fclose(f);text[n]=0;(void)son_menu_read(&online_menu,text);
}
static uint16_t som_online_port(void){const char *e=getenv("FLXTR_SOM_ONLINE_PORT");const long v=e?strtol(e,NULL,10):0;return v>0&&v<65536?(uint16_t)v:(uint16_t)SON_PORT;}
/* This machine's address for a friend: Tailscale's if there is one, else the home network's. */
static uint32_t som_online_tail_ip(void){
    if(getenv("FLXTR_TAILSCALE_DIR"))return 0;                 /* tests: FlXtR's, not this machine's */
#ifndef _WIN32
    struct ifaddrs *all=NULL;uint32_t ip=0;
    if(getifaddrs(&all))return 0;
    for(const struct ifaddrs *i=all;i&&!ip;i=i->ifa_next)
        if(i->ifa_addr&&i->ifa_addr->sa_family==AF_INET){
            const uint32_t v=ntohl(((const struct sockaddr_in*)(const void*)i->ifa_addr)->sin_addr.s_addr);
            if(son_tailnet(v))ip=v;
        }
    freeifaddrs(all);return ip;
#else
    return 0;
#endif
}
/* FlXtR's own Tailscale, where FlXtR runs (tools/tailscale_link.py): its folder, or "". */
static const char *som_online_tail_dir(void){
    static char dir[512];static int known;
    if(!known){
        const char *e=getenv("FLXTR_TAILSCALE_DIR");known=1;
        if(e)(void)mkdir(e,0700);
        snprintf(dir,sizeof(dir),"%s",e&&*e?e:"/home/apps/greenlink/tailscale");
        if(access(dir,F_OK))dir[0]=0;
    }
    return dir;
}
static int som_online_tail_file(const char *name,char *out,size_t size){
    char path[600];out[0]=0;
    if(!som_online_tail_dir()[0])return 0;
    snprintf(path,sizeof(path),"%s/%s",som_online_tail_dir(),name);
    FILE *f=fopen(path,"r");if(!f)return 0;
    if(!fgets(out,(int)size,f))out[0]=0;
    fclose(f);out[strcspn(out,"\r\n")]=0;return out[0]!=0;
}
static char online_mine[24],online_tail[33];static int online_socks;static unsigned long online_looked;
static void som_online_look(int now){
    if(!now&&online_looked&&frame_number-online_looked<120ul)return;
    online_looked=frame_number?frame_number:1ul;
    const uint32_t tail=som_online_tail_ip();char line[128];
    online_socks=0;online_mine[0]=0;
    if(tail){
        snprintf(online_mine,sizeof(online_mine),"%u.%u.%u.%u",(unsigned)(tail>>24),(unsigned)(tail>>16&255u),(unsigned)(tail>>8&255u),(unsigned)(tail&255u));
        snprintf(online_tail,sizeof(online_tail),"connected");
    }else if(som_online_tail_file("status.txt",line,sizeof(line))){
        if(sscanf(line,"CONNECTED %15[0-9.]",online_mine)==1){online_socks=1;snprintf(online_tail,sizeof(online_tail),"connected (FlXtR)");}
        else snprintf(online_tail,sizeof(online_tail),"%.30s",line);
    }else snprintf(online_tail,sizeof(online_tail),som_online_tail_dir()[0]?"B: connect":"not on this device");
    if(!online_mine[0]&&flxtr_lan_ipv4(online_mine,sizeof(online_mine)))online_mine[0]=0;
}
/* FlXtR's Tailscale wants a sign-in: its address as a QR code, over the page. 1: drawn. */
static int som_online_sign_in(uint8_t *pixels,unsigned width,unsigned height,size_t pitch,unsigned sx,unsigned sy){
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(16)];static char shown[300];char url[300];
    if(!som_online_tail_file("auth-url.txt",url,sizeof(url))||strncmp(url,"https://login.tailscale.com/",28))return 0;
    if(strcmp(url,shown)){
        uint8_t temp[sizeof(qr)];
        if(!qrcodegen_encodeText(url,temp,qr,qrcodegen_Ecc_MEDIUM,1,16,qrcodegen_Mask_AUTO,true))return 0;
        snprintf(shown,sizeof(shown),"%s",url);
    }
    const int n=qrcodegen_getSize(qr),m=(n+8)*3<=140?3:2,x0=(256-(n+8)*m)/2,y0=52;
    const uint32_t white=som_overlay_color(pixel_format,255,255,255),black=som_overlay_color(pixel_format,0,0,0);
    const unsigned px=pixel_format==1?4u:2u;
    for(int y=0;y<(n+8)*m*(int)sy;y++)for(int x=0;x<(n+8)*m*(int)sx;x++){
        const unsigned X=(unsigned)x0*sx+(unsigned)x,Y=(unsigned)y0*sy+(unsigned)y;
        if(X>=width||Y>=height)continue;
        const uint32_t c=qrcodegen_getModule(qr,x/(int)sx/m-4,y/(int)sy/m-4)?black:white;
        if(px==4u)memcpy(pixels+Y*pitch+X*4u,&c,4);else{const uint16_t c16=(uint16_t)c;memcpy(pixels+Y*pitch+X*2u,&c16,2);}
    }
    return 1;
}
static void som_online_open(void){
    if(!online_ready){online_ready=1;son_menu_init(&online_menu);som_online_file(0);}
    online_menu.open=1;online_menu.edit=0;online_menu.note[0]=0;som_online_look(1);
}
static void som_online_state(char out[33]){
    out[0]=0;
    if(online.stage==SON_WAITING)snprintf(out,33,"Waiting for a friend");
    else if(online.stage==SON_ROOM&&online.host&&strlen(online.room)==6u)snprintf(out,33,"Room %s, waiting",online.room);
    else if(online.stage==SON_ON)snprintf(out,33,"Playing together");
    else if(som_online_busy())snprintf(out,33,"Calling...");
}
static void som_online_press(uint16_t pressed){
    char plain[24];uint32_t ip=0;uint16_t port=0;const uint64_t now=som_now_ms();
    const int r=son_menu_press(&online_menu,pressed,som_online_busy());
    if(r==SON_P_CLOSED){disciplines.open=0;som_manual_disciplines=0;return;}
    if(r==SON_P_SAVE)som_online_file(1);
    else if(r==SON_P_STOP){son_bye(&online);snprintf(online_menu.note,sizeof(online_menu.note),"Stopped");}
    else if(r==SON_P_TAIL){
        char path[600];FILE *f=NULL;const int there=!strncmp(online_tail,"connected",9);
        if(!there&&som_online_tail_dir()[0]){snprintf(path,sizeof(path),"%s/request",som_online_tail_dir());f=fopen(path,"w");}
        if(f){fputs("connect\n",f);fclose(f);snprintf(online_menu.note,sizeof(online_menu.note),"FlXtR gets and starts it...");}
        else snprintf(online_menu.note,sizeof(online_menu.note),there?"Already connected":"Install it from tailscale.com");
        som_online_look(1);
    }else if(r==SON_P_HOST)(void)son_listen(&online,som_online_port(),now);
    else if(r==SON_P_JOIN||r==SON_P_ROOM||r==SON_P_ENTER){
        const int server=r!=SON_P_JOIN;
        son_menu_plain(server?online_menu.server:online_menu.address,plain,sizeof(plain));
        if(!son_address(plain,server?(uint16_t)SON_RELAY_PORT:som_online_port(),&ip,&port)||!ip)snprintf(online_menu.note,sizeof(online_menu.note),server?"Set the server first":"Set the address first");
        else{som_online_look(1);(void)son_call(&online,ip,port,!server?NULL:r==SON_P_ROOM?"":online_menu.code,r==SON_P_ROOM,online_socks&&son_tailnet(ip),now);}
    }
    if(online.stage==SON_FAILED&&online.why[0]&&!online_menu.note[0]){snprintf(online_menu.note,sizeof(online_menu.note),"%.32s",online.why);son_close(&online);}
}
/* Tests: online_host, online_join_IP, online_room_IP:PORT, online_enter_IP:PORT_CODE, online_stop. */
static int som_online_command(const char *c){
    char at[32]="",code[8]="";uint32_t ip;uint16_t port;const uint64_t now=som_now_ms();
    if(!strcmp(c,"host")){const int ok=son_listen(&online,som_online_port(),now);if(ok)fprintf(stderr,"[som-ai] ONLINE waiting on port %u\n",(unsigned)som_online_port());return ok;}
    if(!strncmp(c,"tail_",5)&&getenv("FLXTR_TAILSCALE_DIR")){                    /* a made-up FlXtR, for act_net_tailscale */
        char path[600];const int on=!strcmp(c+5,"on");
        snprintf(path,sizeof(path),"%s/%s",som_online_tail_dir(),on?"status.txt":"auth-url.txt");
        FILE *f=fopen(path,"w");if(!f)return 0;
        fputs(on?"CONNECTED 100.64.1.2 - REMOTE CONTINUE ON TV READY\n":"https://login.tailscale.com/a/0123456789abcdef\n",f);fclose(f);
        if(on){snprintf(path,sizeof(path),"%s/auth-url.txt",som_online_tail_dir());(void)remove(path);}
        return 1;
    }
    if(!strcmp(c,"stop")){son_bye(&online);return 1;}
    if(sscanf(c,"join_%31[0-9.:]",at)==1)return son_address(at,som_online_port(),&ip,&port)&&son_call(&online,ip,port,NULL,0,0,now);
    if(sscanf(c,"room_%31[0-9.:]",at)==1)return son_address(at,SON_RELAY_PORT,&ip,&port)&&son_call(&online,ip,port,"",1,0,now);
    if(sscanf(c,"enter_%31[0-9.:]_%7[A-Z]",at,code)==2)return son_address(at,SON_RELAY_PORT,&ip,&port)&&son_call(&online,ip,port,code,0,0,now);
    return 0;
}
static SomPadLine online_line;                     /* host: the guest's buttons */
static void som_online_forget(void){memset(&online_line,0,sizeof(online_line));online_heard_n=0;online_flowing=0;online_leave=0;online_pad=0;if(online_picture)son_reset(online_picture);memset(&online_sound,0,sizeof(online_sound));}
/* Once a frame on both sides: the line, and its beginnings and ends. */
static void som_online_tick(void){
    if(online.stage==SON_OFF&&!online_on)return;
    if(!online_picture){
        online_picture=calloc(1,sizeof(*online_picture));online_bytes=malloc(SON_VIDEO_MAX);
        if(!online_picture||!online_bytes){free(online_picture);free(online_bytes);online_picture=NULL;online_bytes=NULL;son_fail(&online,"No memory");}
    }
    const uint64_t now=som_now_ms();son_tick(&online,now);
    static char told[8];
    if(online.host&&strcmp(told,online.room)){snprintf(told,sizeof(told),"%s",online.room);if(told[0])fprintf(stderr,"[som-ai] ONLINE room %s\n",told);}
    if(online.stage==SON_ON&&!online_on){
        online_on=online.host?1u:2u;som_online_forget();online_since=frame_number;online_frames=online_shown=online_pictures=online_skipped=0;online_us=online_size=0;
        fprintf(stderr,"[som-ai] ONLINE playing together (%s, %s)\n",online.host?"host":"guest",online.relay?"through the server":online.socks?"Tailscale":"direct");
        if(online.host)som_overlay_say(&overlay,"Your friend is here|START there joins",SOM_MESSAGE_FRAMES);
    }else if(online_on&&online.stage!=SON_ON){
        fprintf(stderr,"[som-ai] ONLINE over: %s; %lu pictures, %lu left out, %lu bytes and %lu us each\n",online.why[0]?online.why:"stopped",online_pictures,online_skipped,
                (unsigned long)(online_size/(online_pictures?online_pictures:1u)),(unsigned long)(online_us/(online_pictures?online_pictures:1u)));
        som_overlay_say(&overlay,online_on==2u?"Back in your own game":"Your friend left",SOM_MESSAGE_FRAMES);online_on=0;
        if(net_pad.owner_ip==0x7F000001u&&net_pad.owner_port==0)net_pad.owner_ip=0;
        som_online_forget();
    }
    if(online.stage==SON_FAILED){
        snprintf(online_menu.note,sizeof(online_menu.note),"%.32s",online.why);
        fprintf(stderr,"[som-ai] ONLINE %s\n",online.why);son_close(&online);
    }
    if(online.stage!=SON_ON||!online.host)return;
    const uint8_t *b;size_t n;unsigned kind;
    while((kind=son_hear(&online,&b,&n,now))!=0u){
        if(kind==SON_M_PAD&&n==2u){
            net_pad.owner_ip=0x7F000001u;net_pad.owner_port=0;net_pad.last_ms=now;
            som_pad_line_told(&online_line,(uint16_t)((b[0]|b[1]<<8)&~(1u<<RETRO_DEVICE_ID_JOYPAD_SELECT)));
        }
        son_heard(&online,n);
    }
    net_pad.buttons=som_pad_line_frame(&online_line);
}
static void som_online_send_picture(const void *data,unsigned w,unsigned h,size_t pitch){
    if(online.stage!=SON_ON||!online.host||!online_picture||!data)return;
    if(online_frames++%SOM_ONLINE_EVERY)return;
    if(son_waiting(&online)>49152u){online_skipped++;return;}          /* the line is slow: the next one, not a queue */
    const uint64_t t=som_prof_now();
    if(!son_take(online_picture,data,w,h,pitch,(unsigned)pixel_format))return;
    const size_t n=son_encode(online_picture,online_bytes,SON_VIDEO_MAX);
    if(n&&!son_say(&online,SON_M_VIDEO,online_bytes,n,som_now_ms())){son_reset(online_picture);return;}
    online_us+=(som_prof_now()-t)/1000u;online_size+=n;online_pictures++;
}
static void som_online_send_sound(const int16_t *data,size_t frames){
    static uint8_t packed[6u+2048u];
    if(online.stage!=SON_ON||!online.host||!data)return;
    for(size_t at=0;at<frames;){
        const size_t n=frames-at<2048u?frames-at:2048u,size=son_sound_pack(&online_sound,data+2u*at,n,packed);
        (void)son_say(&online,SON_M_SOUND,packed,size,som_now_ms());at+=n;
    }
}
static void som_online_video(const void *data,unsigned w,unsigned h,size_t pitch){som_online_send_picture(data,w,h,pitch);online_video(data,w,h,pitch);}
static size_t som_online_audio(const int16_t *data,size_t frames){som_online_send_sound(data,frames);return online_audio(data,frames);}
static void som_online_present(void){
    static uint32_t *out;const SonPicture *p=online_picture;
    if(!out)out=malloc((size_t)SON_MAX_W*SON_MAX_H*4u);
    if(!out||!online_video||!p->w)return;
    const size_t size=pixel_format==1?4u:2u,pitch=p->w*size,all=(size_t)p->w*p->h;
    if(pixel_format==1)for(size_t i=0;i<all;i++){const uint32_t c=p->last[i],r=c>>11,g=c>>5&63u,b=c&31u;out[i]=(r<<3|r>>2)<<16|(g<<2|g>>4)<<8|(b<<3|b>>2);}
    else if(pixel_format==2)memcpy(out,p->last,all*2u);
    else{uint16_t *o=(uint16_t*)(void*)out;for(size_t i=0;i<all;i++){const uint16_t c=p->last[i];o[i]=(uint16_t)((c>>1&0x7FE0u)|(c&31u));}}
    if(online_shown<300ul)som_overlay_label((uint8_t*)out,p->w,p->h,pitch,pixel_format,"L3 + R3: leave",128,8,1,som_overlay_color(pixel_format,255,255,255));
    online_video(out,p->w,p->h,pitch);online_shown++;
}
/* The guest's frame, in place of its own game's. 1: done. */
static int som_online_guest_frame(void){
    if(!som_online_guest()||!online_picture)return 0;
    const uint64_t now=som_now_ms();uint16_t pad=0;int fresh=0;
    frame_number++;
    if(physical_poll)physical_poll();
    for(unsigned id=0;frontend_real&&id<16u;id++)if(frontend_real(0,RETRO_DEVICE_JOYPAD,0,id))pad|=(uint16_t)(1u<<id);
    const uint16_t both=(1u<<RETRO_DEVICE_ID_JOYPAD_L3)|(1u<<RETRO_DEVICE_ID_JOYPAD_R3);
    if(online_leave<=30u)online_leave=(pad&both)==both?online_leave+1u:0u;
    if(online_leave>30u&&!pad){                        /* let go first: those presses are not for the own game */
        son_bye(&online);snprintf(online_menu.note,sizeof(online_menu.note),"Stopped");menu_hold_until_release=1;}
    if(pad!=online_pad||!(frame_number&3ul)){const uint8_t b[2]={(uint8_t)pad,(uint8_t)(pad>>8)};if(son_say(&online,SON_M_PAD,b,2,now))online_pad=pad;}
    som_online_tick();
    const uint8_t *b;size_t n;unsigned kind;
    while((kind=son_hear(&online,&b,&n,now))!=0u){
        if(kind==SON_M_VIDEO){
            if(!son_decode(online_picture,b,n)){son_lost(&online,"The picture is broken",now);break;}
            fresh=1;online_pictures++;online_size+=n;
        }else if(kind==SON_M_SOUND){
            if(online_heard_n+n>sizeof(online_heard)/4u){                 /* too far behind: nearer to now */
                const size_t keep=1600u;memmove(online_heard,online_heard+2u*(online_heard_n-keep),keep*4u);online_heard_n=keep;
            }
            if(online_heard_n+n<=sizeof(online_heard)/4u)online_heard_n+=son_sound_unpack(b,n,online_heard+2u*online_heard_n,sizeof(online_heard)/4u-online_heard_n);
        }
        son_heard(&online,n);
    }
    if(!som_online_guest())return 0;                                       /* over: back to the own game */
    (void)fresh;som_online_present();
    static int16_t quiet[1068];const size_t want=534u;
    if(online_heard_n>=1600u)online_flowing=1;
    if(online_heard_n<want)online_flowing=0;
    const int16_t *play=online_flowing?online_heard:quiet;
    if(audio_out.state>0)som_audio_out_write(&audio_out,play,want);else if(online_audio)online_audio(play,want);
    if(online_flowing){online_heard_n-=want;memmove(online_heard,online_heard+2u*want,online_heard_n*4u);}
    return 1;
}
